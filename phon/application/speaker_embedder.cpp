/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header. The network is the WeSpeaker ResNet34 described in tools/convert_speaker_model.py, whose      *
 * forward() is the reference implementation; keep the two in step. Batch normalisation is folded into the            *
 * convolutions at conversion time, so the network is made of:                                                         *
 *   - 3x3 convolutions with padding 1 (ggml_conv_2d_direct, which keeps the kernel in f32 and bounds the im2col       *
 *     buffer), ReLU and residual blocks, with a 1x1 shortcut convolution where the stride or the width changes;       *
 *   - statistics pooling over time: mean and standard deviation (unbiased variance + epsilon) for each channel and    *
 *     frequency row, flattened channel-major and concatenated;                                                        *
 *   - one linear layer.                                                                                               *
 * Tensors are laid out [time, frequency, channels, batch] (ggml's [W, H, C, N]).                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/application/speaker_embedder.hpp>
#include <phon/application/speech_cpu.hpp>
#include <phon/application/fbank.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <thread>

#if PHON_WITH_WHISPER
#include <ggml.h>
#include <ggml-alloc.h>
#include <ggml-backend.h>
#include <ggml-cpu.h>
#include <gguf.h>
#endif

namespace phonometrica {

#if PHON_WITH_WHISPER

namespace {

struct Conv
{
	ggml_tensor *w = nullptr, *b = nullptr;
	int stride = 1;
};

struct Block
{
	Conv conv1, conv2, shortcut;   // shortcut.w is null when the block's input is added as is
};

constexpr int graph_size = 2048;

// Largest number of windows in one graph: the batch only has to amortise the graph, since each convolution is
// already a large matrix product for one window; the cap keeps the activations within a few hundred megabytes.
constexpr size_t max_batch = 8;

} // namespace

struct SpeakerEmbedder::Impl
{
	gguf_context *gguf = nullptr;
	ggml_context *weights = nullptr;
	ggml_backend_t backend = nullptr;
	ggml_backend_buffer_t buffer = nullptr;
	ggml_gallocr_t galloc = nullptr;
	int threads = 4;

	std::string name, license;
	FbankOptions fbank_options;
	std::unique_ptr<Fbank> fbank;
	int dimension = 0;
	float pooling_eps = 1e-7f;
	double window = 1.5, step = 0.75;
	size_t min_frames = 1;

	Conv conv1;
	std::vector<Block> blocks;
	ggml_tensor *seg_w = nullptr, *seg_b = nullptr;

	const std::function<bool()> *cancelled = nullptr;

	~Impl()
	{
		if (galloc) ggml_gallocr_free(galloc);
		if (buffer) ggml_backend_buffer_free(buffer);
		if (backend) ggml_backend_free(backend);
		if (weights) ggml_free(weights);
		if (gguf) gguf_free(gguf);
	}

	ggml_tensor *tensor(const std::string &n, bool required = true)
	{
		auto *t = ggml_get_tensor(weights, n.c_str());
		if (!t && required)
			throw std::runtime_error("the speaker model has no tensor '" + n + "'");
		if (t && t->type != GGML_TYPE_F32)
			throw std::runtime_error("unsupported storage type for tensor '" + n + "' in the speaker model");
		return t;
	}

	int64_t key(const char *k, bool required = true)
	{
		int64_t id = gguf_find_key(gguf, k);
		if (id < 0 && required)
			throw std::runtime_error(std::string("the speaker model has no key '") + k + "'");
		return id;
	}

	uint32_t u32(const char *k) { return gguf_get_val_u32(gguf, key(k)); }
	float f32(const char *k) { return gguf_get_val_f32(gguf, key(k)); }
	bool boolean(const char *k) { return gguf_get_val_bool(gguf, key(k)); }

	std::string str(const char *k, bool required = false)
	{
		auto id = key(k, required);
		return (id < 0) ? std::string() : std::string(gguf_get_val_str(gguf, id));
	}

	std::vector<int> int_array(const char *k)
	{
		auto id = key(k);
		size_t n = gguf_get_arr_n(gguf, id);
		std::vector<int> v(n);
		auto type = gguf_get_arr_type(gguf, id);
		const void *data = gguf_get_arr_data(gguf, id);
		for (size_t i = 0; i < n; i++)
		{
			switch (type)
			{
				case GGUF_TYPE_INT32:  v[i] = static_cast<const int32_t *>(data)[i]; break;
				case GGUF_TYPE_UINT32: v[i] = int(static_cast<const uint32_t *>(data)[i]); break;
				case GGUF_TYPE_INT64:  v[i] = int(static_cast<const int64_t *>(data)[i]); break;
				default: throw std::runtime_error(std::string("unexpected type for key ") + k);
			}
		}
		return v;
	}

	Conv conv(const std::string &prefix, int stride, int in, int out, int kernel, bool required = true)
	{
		Conv c;
		c.w = tensor(prefix + ".weight", required);
		if (!c.w)
			return c;
		c.b = tensor(prefix + ".bias");
		c.stride = stride;
		if (c.w->ne[0] != kernel || c.w->ne[1] != kernel || c.w->ne[2] != in || c.w->ne[3] != out || c.b->ne[0] != out)
			throw std::runtime_error("unexpected shape of tensor '" + prefix + ".weight' in the speaker model");
		return c;
	}

	void load(const std::string &path)
	{
		gguf_init_params params = { /*no_alloc*/ true, /*ctx*/ &weights };
		gguf = gguf_init_from_file(path.c_str(), params);
		if (!gguf)
			throw std::runtime_error("cannot read the speaker model '" + path + "' (not a GGUF file?)");

		std::string arch = str("general.architecture");
		if (arch != "speaker")
			throw std::runtime_error("'" + path + "' is not a speaker model (architecture: '" + arch + "')");
		std::string network = str("speaker.network", true);
		if (network != "resnet34")
			throw std::runtime_error("unsupported speaker model network '" + network + "'");

		name = str("general.name");
		license = str("general.license");
		dimension = int(u32("speaker.embedding_length"));
		pooling_eps = f32("speaker.pooling_eps");
		window = f32("speaker.window");
		step = f32("speaker.step");

		auto &o = fbank_options;
		o.sample_rate = u32("speaker.sample_rate");
		o.sample_scale = f32("speaker.sample_scale");
		o.num_mel_bins = int(u32("speaker.num_mel_bins"));
		o.frame_length = f32("speaker.frame_length");
		o.frame_shift = f32("speaker.frame_shift");
		o.preemphasis = f32("speaker.preemphasis");
		o.remove_dc = boolean("speaker.remove_dc");
		o.low_freq = f32("speaker.low_freq");
		o.high_freq = f32("speaker.high_freq");
		auto window_type = str("speaker.window_type", true);
		if (window_type == "hamming") o.window = FbankOptions::Window::Hamming;
		else if (window_type == "hanning") o.window = FbankOptions::Window::Hann;
		else if (window_type == "povey") o.window = FbankOptions::Window::Povey;
		else throw std::runtime_error("unsupported window type '" + window_type + "' in the speaker model");
		if (!boolean("speaker.snip_edges") || str("speaker.feature_norm", true) != "mean" ||
		    str("speaker.pooling", true) != "mean_std")
			throw std::runtime_error("unsupported front end or pooling in the speaker model");
		fbank = std::make_unique<Fbank>(o);

		auto nblocks = int_array("speaker.blocks");
		auto channels = int_array("speaker.channels");
		auto strides = int_array("speaker.strides");
		if (nblocks.empty() || nblocks.size() != channels.size() || nblocks.size() != strides.size())
			throw std::runtime_error("inconsistent layer parameters in the speaker model");

		conv1 = conv("conv1", 1, 1, channels[0], 3);
		int in = channels[0];
		int rows = o.num_mel_bins;
		for (size_t L = 0; L < nblocks.size(); L++)
		{
			for (int b = 0; b < nblocks[L]; b++)
			{
				const int stride = b == 0 ? strides[L] : 1;
				const int out = channels[L];
				auto p = "layer" + std::to_string(L + 1) + "." + std::to_string(b) + ".";
				Block block;
				block.conv1 = conv(p + "conv1", stride, in, out, 3);
				block.conv2 = conv(p + "conv2", 1, out, out, 3);
				const bool needs_shortcut = stride != 1 || in != out;
				block.shortcut = conv(p + "shortcut", stride, in, out, 1, needs_shortcut);
				blocks.push_back(block);
				in = out;
				rows = (rows - 1) / stride + 1;
			}
		}
		seg_w = tensor("seg1.weight");
		seg_b = tensor("seg1.bias");
		if (seg_w->ne[0] != 2 * int64_t(in) * rows || seg_w->ne[1] != dimension || seg_b->ne[0] != dimension)
			throw std::runtime_error("unexpected shape of the output layer of the speaker model");

		// Shortest input whose pooled length is at least 2 (the standard deviation needs two values).
		for (min_frames = 1;; min_frames++)
		{
			size_t t = min_frames;
			for (auto &blk : blocks)
				t = (t - 1) / size_t(blk.conv1.stride) + 1;
			if (t >= 2) break;
		}

		require_speech_cpu();
		backend = ggml_backend_cpu_init();
		if (!backend)
			throw std::runtime_error("cannot initialise the ggml CPU backend");
		buffer = ggml_backend_alloc_ctx_tensors(weights, backend);
		if (!buffer)
			throw std::runtime_error("not enough memory to load the speaker model");

		// std::ifstream on a UTF-8 path: 64-bit offsets and non-ASCII file names on every platform.
		std::ifstream f(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
		if (!f)
			throw std::runtime_error("cannot open '" + path + "'");
		const size_t data_offset = gguf_get_data_offset(gguf);
		std::vector<char> tmp;
		for (int64_t i = 0; i < gguf_get_n_tensors(gguf); i++)
		{
			const char *n = gguf_get_tensor_name(gguf, i);
			ggml_tensor *t = ggml_get_tensor(weights, n);
			const size_t size = ggml_nbytes(t);
			f.seekg(std::streamoff(data_offset + gguf_get_tensor_offset(gguf, i)));
			char *dst = static_cast<char *>(t->data);
			if (!ggml_backend_buffer_is_host(buffer))
			{
				tmp.resize(size);
				dst = tmp.data();
			}
			if (!f.read(dst, std::streamsize(size)))
				throw std::runtime_error("cannot read tensor '" + std::string(n) + "' from '" + path + "'");
			if (dst == tmp.data())
				ggml_backend_tensor_set(t, tmp.data(), 0, size);
		}

		galloc = ggml_gallocr_new(ggml_backend_get_default_buffer_type(backend));
	}

	// ggml_conv_2d_direct rather than ggml_conv_2d, which converts the input to f16, or an explicit f32 im2col and
	// matrix product, which was 10 % slower and needs the whole im2col matrix in memory.
	ggml_tensor *apply(ggml_context *ctx, const Conv &c, ggml_tensor *x)
	{
		const int pad = int(c.w->ne[0] / 2);
		ggml_tensor *y = ggml_conv_2d_direct(ctx, c.w, x, c.stride, c.stride, pad, pad, 1, 1);
		return ggml_add(ctx, y, ggml_reshape_4d(ctx, c.b, 1, 1, c.b->ne[0], 1));
	}

	// Graph for `batch` windows of `frames` frames. Returns the embeddings [dimension, batch]; *input is the
	// [frames, bins, 1, batch] input tensor.
	ggml_tensor *build(ggml_context *ctx, int frames, int batch, ggml_tensor **input)
	{
		ggml_tensor *x = ggml_new_tensor_4d(ctx, GGML_TYPE_F32, frames, fbank->bins(), 1, batch);
		ggml_set_name(x, "input");
		ggml_set_input(x);
		*input = x;

		x = ggml_relu(ctx, apply(ctx, conv1, x));
		for (auto &blk : blocks)
		{
			ggml_tensor *y = apply(ctx, blk.conv2, ggml_relu(ctx, apply(ctx, blk.conv1, x)));
			ggml_tensor *sc = blk.shortcut.w ? apply(ctx, blk.shortcut, x) : x;
			x = ggml_relu(ctx, ggml_add(ctx, y, sc));
		}

		// Statistics pooling over time (ne0).
		const int64_t T = x->ne[0], rows = x->ne[1] * x->ne[2];
		ggml_tensor *mean = ggml_mean(ctx, x);                                                   // [1, H, C, N]
		ggml_tensor *dev = ggml_sub(ctx, x, mean);
		ggml_tensor *var = ggml_sum_rows(ctx, ggml_sqr(ctx, dev));
		ggml_tensor *sd = ggml_sqrt(ctx, ggml_scale_bias(ctx, var, 1.0f / float(T - 1), pooling_eps));
		ggml_tensor *stats = ggml_concat(ctx, ggml_reshape_2d(ctx, mean, rows, batch),
		                                 ggml_reshape_2d(ctx, sd, rows, batch), 0);              // [2 H C, N]

		ggml_tensor *out = ggml_add(ctx, ggml_mul_mat(ctx, seg_w, stats), seg_b);              // [D, N]
		ggml_set_name(out, "embeddings");
		ggml_set_output(out);
		return out;
	}

	// Embeddings of `batch` windows of `frames` frames; `features` holds them as [frames, bins, batch].
	std::vector<float> run(const std::vector<float> &features, int frames, int batch)
	{
		ggml_init_params ip = { ggml_tensor_overhead() * graph_size + ggml_graph_overhead_custom(graph_size, false),
		                        nullptr, true };
		ggml_context *ctx = ggml_init(ip);
		if (!ctx) throw std::runtime_error("cannot allocate the computation graph");
		struct Guard { ggml_context *c; ~Guard() { ggml_free(c); } } guard{ ctx };

		ggml_cgraph *gf = ggml_new_graph_custom(ctx, graph_size, false);
		ggml_tensor *input = nullptr;
		ggml_tensor *out = build(ctx, frames, batch, &input);
		ggml_build_forward_expand(gf, out);

		if (!ggml_gallocr_alloc_graph(galloc, gf))
			throw std::runtime_error("not enough memory to run the speaker model");
		ggml_backend_tensor_set(input, features.data(), 0, features.size() * sizeof(float));

		ggml_backend_cpu_set_n_threads(backend, threads);
		ggml_backend_cpu_set_abort_callback(backend, [](void *data) -> bool {
			auto *fn = static_cast<const std::function<bool()> *>(data);
			return fn && *fn && (*fn)();
		}, const_cast<std::function<bool()> *>(cancelled));

		auto status = ggml_backend_graph_compute(backend, gf);
		ggml_backend_cpu_set_abort_callback(backend, nullptr, nullptr);
		if (status == GGML_STATUS_ABORTED)
			throw std::runtime_error("cancelled");
		if (status != GGML_STATUS_SUCCESS)
			throw std::runtime_error("the speaker model failed to run");

		std::vector<float> result(size_t(dimension) * size_t(batch));
		ggml_backend_tensor_get(out, result.data(), 0, result.size() * sizeof(float));
		return result;
	}
};

bool SpeakerEmbedder::available() { return true; }

SpeakerEmbedder::SpeakerEmbedder(const std::string &path, int threads) : m(std::make_unique<Impl>())
{
	if (threads <= 0)
	{
		threads = int(std::thread::hardware_concurrency());
		if (threads <= 0) threads = 4;
		threads = std::min(threads, 8);
	}
	m->threads = threads;
	m->load(path);
}

SpeakerEmbedder::~SpeakerEmbedder() = default;

int SpeakerEmbedder::dimension() const { return m->dimension; }
int SpeakerEmbedder::sample_rate() const { return int(m->fbank_options.sample_rate); }
double SpeakerEmbedder::window() const { return m->window; }
double SpeakerEmbedder::step() const { return m->step; }
const std::string &SpeakerEmbedder::name() const { return m->name; }
const std::string &SpeakerEmbedder::license() const { return m->license; }

size_t SpeakerEmbedder::min_window() const
{
	return m->fbank->frame_size() + (m->min_frames - 1) * m->fbank->frame_step();
}

std::vector<float> SpeakerEmbedder::embed(std::span<const float> samples,
                                          std::span<const std::pair<size_t, size_t>> windows,
                                          const std::function<bool()> &cancelled)
{
	const size_t D = size_t(m->dimension);
	const int bins = m->fbank->bins();
	std::vector<float> out(windows.size() * D, 0.0f);

	// Windows grouped by number of frames, in order of appearance.
	std::map<size_t, std::vector<size_t>> groups;
	for (size_t i = 0; i < windows.size(); i++)
	{
		auto [start, end] = windows[i];
		if (end > samples.size() || start >= end || end - start < min_window())
			throw std::invalid_argument("invalid window for speaker embedding");
		groups[m->fbank->frame_count(end - start)].push_back(i);
	}

	m->cancelled = cancelled ? &cancelled : nullptr;
	std::vector<float> feats, input;
	for (auto &[frames, indices] : groups)
	{
		const size_t T = frames;
		for (size_t first = 0; first < indices.size(); first += max_batch)
		{
			if (cancelled && cancelled())
				throw std::runtime_error("cancelled");
			const size_t n = std::min(max_batch, indices.size() - first);
			input.assign(n * T * size_t(bins), 0.0f);
			for (size_t k = 0; k < n; k++)
			{
				auto [start, end] = windows[indices[first + k]];
				m->fbank->compute(samples.subspan(start, end - start), feats);
				Fbank::subtract_mean(feats, bins);
				// [frames, bins] row-major to the model's [time, frequency] layout (time varies fastest).
				float *dst = input.data() + k * T * size_t(bins);
				for (size_t t = 0; t < T; t++)
					for (size_t b = 0; b < size_t(bins); b++)
						dst[b * T + t] = feats[t * size_t(bins) + b];
			}
			auto emb = m->run(input, int(T), int(n));
			for (size_t k = 0; k < n; k++)
			{
				const float *v = emb.data() + k * D;
				double norm = 0;
				for (size_t j = 0; j < D; j++) norm += double(v[j]) * v[j];
				norm = std::sqrt(norm);
				float *dst = out.data() + indices[first + k] * D;
				for (size_t j = 0; j < D; j++) dst[j] = norm > 0 ? float(v[j] / norm) : 0.0f;
			}
		}
	}
	return out;
}

#else // !PHON_WITH_WHISPER

struct SpeakerEmbedder::Impl {};

bool SpeakerEmbedder::available() { return false; }

SpeakerEmbedder::SpeakerEmbedder(const std::string &, int)
{
	throw std::runtime_error("This build of Phonometrica does not include the ggml runtime needed for speaker "
	                         "separation. Rebuild with -DWITH_WHISPER=ON.");
}

SpeakerEmbedder::~SpeakerEmbedder() = default;
int SpeakerEmbedder::dimension() const { return 0; }
int SpeakerEmbedder::sample_rate() const { return 16000; }
double SpeakerEmbedder::window() const { return 0; }
double SpeakerEmbedder::step() const { return 0; }
size_t SpeakerEmbedder::min_window() const { return 0; }
const std::string &SpeakerEmbedder::name() const { static std::string s; return s; }
const std::string &SpeakerEmbedder::license() const { return name(); }
std::vector<float> SpeakerEmbedder::embed(std::span<const float>, std::span<const std::pair<size_t, size_t>>,
                                          const std::function<bool()> &)
{
	return {};
}

#endif // PHON_WITH_WHISPER


// Model-independent part of the speaker separation; the embeddings come from the model when it is available.
std::vector<SpeakerTurn> find_speaker_turns(SpeakerEmbedder &embedder, std::span<const float> samples,
                                            const std::vector<SpeechDetector::Region> &regions, int k,
                                            double min_turn, const std::function<bool(double)> &progress)
{
	const double rate = embedder.sample_rate();
	auto all = make_speaker_windows(regions, embedder.window(), embedder.step());

	// Windows in samples; a window cut short by the end of the samples is dropped if it gets too short.
	std::vector<std::pair<double, double>> windows;
	std::vector<std::pair<size_t, size_t>> spans;
	for (auto &w : all)
	{
		auto start = size_t(std::max(0.0, std::round(w.first * rate)));
		auto end = std::min(samples.size(), size_t(std::max(0.0, std::round(w.second * rate))));
		if (end > start && end - start >= embedder.min_window())
		{
			windows.push_back(w);
			spans.emplace_back(start, end);
		}
	}

	std::vector<SpeakerTurn> turns;
	if (spans.empty())
	{
		for (auto &r : regions)
			turns.push_back({ r.start, r.end, 0 });
		return turns;
	}

	// Embeddings by blocks, to report progress; the last 5 % are for the clustering.
	const size_t D = size_t(embedder.dimension()), block = 64;
	std::vector<float> emb;
	emb.reserve(spans.size() * D);
	// Reports the fraction done; true if the caller asks to cancel.
	auto cancelled = [&]() { return progress && !progress(0.95 * double(emb.size() / D) / double(spans.size())); };
	for (size_t first = 0; first < spans.size(); first += block)
	{
		if (cancelled())
			throw std::runtime_error("cancelled");
		const size_t n = std::min(block, spans.size() - first);
		auto part = embedder.embed(samples, std::span(spans.data() + first, n));
		emb.insert(emb.end(), part.begin(), part.end());
	}
	if (cancelled())
		throw std::runtime_error("cancelled");

	auto labels = cluster_speakers(emb, int(D), k);
	turns = make_turns(regions, windows, labels, min_turn);
	if (progress && !progress(1.0))
		throw std::runtime_error("cancelled");
	return turns;
}

} // namespace phonometrica
