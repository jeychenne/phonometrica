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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header. The graph follows Hugging Face's Wav2Vec2ForCTC:                                               *
 *   - feature encoder: 1-D convolutions, each followed by a layer norm over channels (or, for "group" models, a      *
 *     group norm on the first layer only) and GELU;                                                                   *
 *   - feature projection: layer norm and linear layer;                                                                *
 *   - convolutional positional embedding: grouped 1-D convolution (ggml has no grouped convolution, so each group     *
 *     is an im2col and a matrix product), "same" padding, GELU, added to the input;                                   *
 *   - transformer encoder, pre-norm ("stable layer norm", XLS-R) or post-norm (base models);                          *
 *   - linear CTC head, then a log softmax computed in double precision.                                               *
 * Tensors are laid out channels first (ne0 = channels, ne1 = time) except where a convolution needs time first.      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/application/wav2vec2.hpp>
#include <phon/application/speech_cpu.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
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

struct ConvLayer
{
	ggml_tensor *w = nullptr, *b = nullptr, *norm_w = nullptr, *norm_b = nullptr;
	int kernel = 0, stride = 0, channels = 0;
};

struct EncoderLayer
{
	ggml_tensor *q_w, *q_b, *k_w, *k_b, *v_w, *v_b, *o_w, *o_b;
	ggml_tensor *norm1_w, *norm1_b, *norm2_w, *norm2_b;
	ggml_tensor *ff_in_w, *ff_in_b, *ff_out_w, *ff_out_b;
};

constexpr int graph_size = 8192;

} // namespace

struct Wav2Vec2::Impl
{
	gguf_context *gguf = nullptr;
	ggml_context *weights = nullptr;
	ggml_backend_t backend = nullptr;
	ggml_backend_buffer_t buffer = nullptr;
	ggml_gallocr_t galloc = nullptr;
	int threads = 4;

	std::string name, license, weight_type;
	std::vector<std::string> vocab;
	int blank = 0, sample_rate = 16000;
	int hidden = 0, heads = 0, layers_n = 0, pos_kernel = 0, pos_groups = 0;
	float eps = 1e-5f;
	bool stable = true, group_norm = false, do_normalize = true;

	std::vector<ConvLayer> conv;
	ggml_tensor *fp_norm_w, *fp_norm_b, *fp_w, *fp_b, *pos_w, *pos_b, *enc_norm_w, *enc_norm_b, *lm_w, *lm_b;
	std::vector<EncoderLayer> layers;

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
			throw std::runtime_error("the model file has no tensor '" + n + "'");
		return t;
	}

	int64_t key(const char *k, bool required = true)
	{
		int64_t id = gguf_find_key(gguf, k);
		if (id < 0 && required)
			throw std::runtime_error(std::string("the model file has no key '") + k + "'");
		return id;
	}

	uint32_t u32(const char *k) { return gguf_get_val_u32(gguf, key(k)); }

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

	std::string str(const char *k)
	{
		auto id = key(k, false);
		return (id < 0) ? std::string() : std::string(gguf_get_val_str(gguf, id));
	}

	bool boolean(const char *k, bool fallback)
	{
		auto id = key(k, false);
		return (id < 0) ? fallback : gguf_get_val_bool(gguf, id);
	}

	void load(const std::string &path)
	{
		gguf_init_params params = { /*no_alloc*/ true, /*ctx*/ &weights };
		gguf = gguf_init_from_file(path.c_str(), params);
		if (!gguf)
			throw std::runtime_error("cannot read the acoustic model '" + path + "' (not a GGUF file?)");

		std::string arch = str("general.architecture");
		if (arch != "wav2vec2")
			throw std::runtime_error("'" + path + "' is not a wav2vec2 model (architecture: '" + arch + "')");

		name = str("general.name");
		license = str("general.license");
		hidden = int(u32("wav2vec2.hidden_size"));
		heads = int(u32("wav2vec2.num_heads"));
		layers_n = int(u32("wav2vec2.num_layers"));
		pos_kernel = int(u32("wav2vec2.pos_conv_kernel"));
		pos_groups = int(u32("wav2vec2.pos_conv_groups"));
		eps = gguf_get_val_f32(gguf, key("wav2vec2.layer_norm_eps"));
		sample_rate = int(u32("wav2vec2.sample_rate"));
		blank = int(u32("wav2vec2.blank_id"));
		stable = boolean("wav2vec2.stable_layer_norm", true);
		do_normalize = boolean("wav2vec2.do_normalize", true);
		group_norm = str("wav2vec2.feat_extract_norm") == "group";

		auto vid = key("wav2vec2.vocab");
		for (size_t i = 0; i < gguf_get_arr_n(gguf, vid); i++)
			vocab.emplace_back(gguf_get_arr_str(gguf, vid, i));

		auto dims = int_array("wav2vec2.conv_dim");
		auto kernels = int_array("wav2vec2.conv_kernel");
		auto strides = int_array("wav2vec2.conv_stride");
		if (dims.size() != kernels.size() || dims.size() != strides.size() || dims.empty())
			throw std::runtime_error("inconsistent convolution parameters in the model file");
		if (hidden % heads != 0 || hidden % pos_groups != 0)
			throw std::runtime_error("inconsistent model dimensions");

		for (size_t i = 0; i < dims.size(); i++)
		{
			ConvLayer c;
			auto p = "fe.conv." + std::to_string(i);
			c.w = tensor(p + ".weight");
			c.b = tensor(p + ".bias", false);
			c.norm_w = tensor("fe.norm." + std::to_string(i) + ".weight", false);
			c.norm_b = tensor("fe.norm." + std::to_string(i) + ".bias", false);
			c.kernel = kernels[i]; c.stride = strides[i]; c.channels = dims[i];
			conv.push_back(c);
		}
		fp_norm_w = tensor("fp.norm.weight"); fp_norm_b = tensor("fp.norm.bias");
		fp_w = tensor("fp.proj.weight"); fp_b = tensor("fp.proj.bias");
		pos_w = tensor("enc.pos_conv.weight"); pos_b = tensor("enc.pos_conv.bias");
		enc_norm_w = tensor("enc.norm.weight"); enc_norm_b = tensor("enc.norm.bias");
		lm_w = tensor("lm_head.weight"); lm_b = tensor("lm_head.bias");
		weight_type = ggml_type_name(fp_w->type);

		for (int i = 0; i < layers_n; i++)
		{
			auto p = "enc.layers." + std::to_string(i) + ".";
			EncoderLayer L;
			L.q_w = tensor(p + "attn.q.weight"); L.q_b = tensor(p + "attn.q.bias");
			L.k_w = tensor(p + "attn.k.weight"); L.k_b = tensor(p + "attn.k.bias");
			L.v_w = tensor(p + "attn.v.weight"); L.v_b = tensor(p + "attn.v.bias");
			L.o_w = tensor(p + "attn.o.weight"); L.o_b = tensor(p + "attn.o.bias");
			L.norm1_w = tensor(p + "norm1.weight"); L.norm1_b = tensor(p + "norm1.bias");
			L.norm2_w = tensor(p + "norm2.weight"); L.norm2_b = tensor(p + "norm2.bias");
			L.ff_in_w = tensor(p + "ff.in.weight"); L.ff_in_b = tensor(p + "ff.in.bias");
			L.ff_out_w = tensor(p + "ff.out.weight"); L.ff_out_b = tensor(p + "ff.out.bias");
			layers.push_back(L);
		}
		if (int(vocab.size()) != int(lm_w->ne[1]))
			throw std::runtime_error("the vocabulary does not match the output layer of the model");

		// Allocate the weights on the CPU backend and read them from the file.
		require_speech_cpu();
		backend = ggml_backend_cpu_init();
		if (!backend)
			throw std::runtime_error("cannot initialise the ggml CPU backend");
		buffer = ggml_backend_alloc_ctx_tensors(weights, backend);
		if (!buffer)
			throw std::runtime_error("not enough memory to load the acoustic model");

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
			const size_t offset = data_offset + gguf_get_tensor_offset(gguf, i);
			f.seekg(std::streamoff(offset));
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

	ggml_tensor *norm(ggml_context *ctx, ggml_tensor *x, ggml_tensor *w, ggml_tensor *b, float e)
	{
		x = ggml_norm(ctx, x, e);
		return ggml_add(ctx, ggml_mul(ctx, x, w), b);
	}

	ggml_tensor *linear(ggml_context *ctx, ggml_tensor *x, ggml_tensor *w, ggml_tensor *b)
	{
		return ggml_add(ctx, ggml_mul_mat(ctx, w, x), b);
	}

	// Graph for `n` samples. Returns the logits [vocab, frames]; *input is the [n, 1] input tensor.
	ggml_tensor *build(ggml_context *ctx, int n, ggml_tensor **input)
	{
		ggml_tensor *x = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, n, 1);
		ggml_set_name(x, "input");
		ggml_set_input(x);
		*input = x;

		// Feature encoder. x is [time, channels] going into each convolution.
		ggml_tensor *h = nullptr;
		int in_channels = 1;
		for (size_t i = 0; i < conv.size(); i++)
		{
			const auto &c = conv[i];
			ggml_tensor *cols = ggml_im2col(ctx, c.w, x, c.stride, 0, 0, 0, 1, 0, false, GGML_TYPE_F32);
			ggml_tensor *y = ggml_mul_mat(ctx, ggml_reshape_2d(ctx, c.w, c.kernel * in_channels, c.channels),
			                              ggml_reshape_2d(ctx, cols, cols->ne[0], cols->ne[1]));   // [C, T]
			if (c.b) y = ggml_add(ctx, y, c.b);
			const bool last = (i + 1 == conv.size());

			if (group_norm)
			{
				// Group norm with one group per channel, on the first layer only: normalise each channel over time.
				ggml_tensor *t = ggml_cont(ctx, ggml_transpose(ctx, y));                                  // [T, C]
				if (i == 0)
				{
					t = ggml_norm(ctx, t, 1e-5f);
					t = ggml_mul(ctx, t, ggml_reshape_2d(ctx, c.norm_w, 1, c.channels));
					t = ggml_add(ctx, t, ggml_reshape_2d(ctx, c.norm_b, 1, c.channels));
				}
				t = ggml_gelu_erf(ctx, t);
				x = t;
				if (last) h = ggml_cont(ctx, ggml_transpose(ctx, t));
			}
			else
			{
				if (c.norm_w) y = norm(ctx, y, c.norm_w, c.norm_b, 1e-5f);
				y = ggml_gelu_erf(ctx, y);
				if (last) h = y;
				else x = ggml_cont(ctx, ggml_transpose(ctx, y));
			}
			in_channels = c.channels;
		}

		// Feature projection.
		h = norm(ctx, h, fp_norm_w, fp_norm_b, eps);
		h = linear(ctx, h, fp_w, fp_b);                                                                  // [D, T]
		const int64_t T = h->ne[1];

		// Positional embedding: grouped convolution, one im2col + matrix product per group.
		ggml_tensor *ht = ggml_cont(ctx, ggml_transpose(ctx, h));                                       // [T, D]
		const int cg = hidden / pos_groups;
		ggml_tensor *pos = nullptr;
		for (int g = 0; g < pos_groups; g++)
		{
			ggml_tensor *xg = ggml_view_2d(ctx, ht, T, cg, ht->nb[1], size_t(g) * size_t(cg) * ht->nb[1]);
			ggml_tensor *kg = ggml_view_3d(ctx, pos_w, pos_kernel, cg, cg, pos_w->nb[1], pos_w->nb[2],
			                               size_t(g) * size_t(cg) * pos_w->nb[2]);
			ggml_tensor *cols = ggml_im2col(ctx, kg, xg, 1, 0, pos_kernel / 2, 0, 1, 0, false, GGML_TYPE_F32);
			ggml_tensor *yg = ggml_mul_mat(ctx, ggml_reshape_2d(ctx, kg, pos_kernel * cg, cg),
			                               ggml_reshape_2d(ctx, cols, cols->ne[0], cols->ne[1]));   // [cg, T(+1)]
			yg = ggml_view_2d(ctx, yg, cg, T, yg->nb[1], 0);   // "same" padding: drop the extra frame
			pos = pos ? ggml_concat(ctx, pos, yg, 0) : ggml_cont(ctx, yg);
		}
		pos = ggml_gelu_erf(ctx, ggml_add(ctx, pos, pos_b));
		h = ggml_add(ctx, h, pos);
		if (!stable)
			h = norm(ctx, h, enc_norm_w, enc_norm_b, eps);

		const int hd = hidden / heads;
		const float scale = 1.0f / std::sqrt(float(hd));
		for (auto &L : layers)
		{
			ggml_tensor *res = h;
			ggml_tensor *a = stable ? norm(ctx, h, L.norm1_w, L.norm1_b, eps) : h;
			ggml_tensor *q = ggml_scale(ctx, linear(ctx, a, L.q_w, L.q_b), scale);
			ggml_tensor *k = linear(ctx, a, L.k_w, L.k_b);
			ggml_tensor *v = linear(ctx, a, L.v_w, L.v_b);
			q = ggml_cont(ctx, ggml_permute(ctx, ggml_reshape_3d(ctx, q, hd, heads, T), 0, 2, 1, 3));    // [hd, T, H]
			k = ggml_cont(ctx, ggml_permute(ctx, ggml_reshape_3d(ctx, k, hd, heads, T), 0, 2, 1, 3));    // [hd, T, H]
			v = ggml_cont(ctx, ggml_permute(ctx, ggml_reshape_3d(ctx, v, hd, heads, T), 1, 2, 0, 3));    // [T, hd, H]
			ggml_tensor *kq = ggml_soft_max_ext(ctx, ggml_mul_mat(ctx, k, q), nullptr, 1.0f, 0.0f);      // [Tk, Tq, H]
			ggml_tensor *o = ggml_mul_mat(ctx, v, kq);                                                   // [hd, T, H]
			o = ggml_cont(ctx, ggml_permute(ctx, o, 0, 2, 1, 3));                                        // [hd, H, T]
			o = linear(ctx, ggml_reshape_2d(ctx, o, hidden, T), L.o_w, L.o_b);
			h = ggml_add(ctx, res, o);

			if (stable)
			{
				ggml_tensor *f = norm(ctx, h, L.norm2_w, L.norm2_b, eps);
				f = linear(ctx, ggml_gelu_erf(ctx, linear(ctx, f, L.ff_in_w, L.ff_in_b)), L.ff_out_w, L.ff_out_b);
				h = ggml_add(ctx, h, f);
			}
			else
			{
				h = norm(ctx, h, L.norm1_w, L.norm1_b, eps);
				ggml_tensor *f = linear(ctx, ggml_gelu_erf(ctx, linear(ctx, h, L.ff_in_w, L.ff_in_b)), L.ff_out_w, L.ff_out_b);
				h = norm(ctx, ggml_add(ctx, h, f), L.norm2_w, L.norm2_b, eps);
			}
		}
		if (stable)
			h = norm(ctx, h, enc_norm_w, enc_norm_b, eps);

		ggml_tensor *logits = linear(ctx, h, lm_w, lm_b);                                               // [V, T]
		ggml_set_name(logits, "logits");
		ggml_set_output(logits);
		return logits;
	}

	// Log posteriors for one window of (already normalised) samples.
	std::vector<float> run(const float *samples, int n, int *frames)
	{
		ggml_init_params ip = { ggml_tensor_overhead() * graph_size + ggml_graph_overhead_custom(graph_size, false),
		                        nullptr, true };
		ggml_context *ctx = ggml_init(ip);
		if (!ctx) throw std::runtime_error("cannot allocate the computation graph");
		struct Guard { ggml_context *c; ~Guard() { ggml_free(c); } } guard{ ctx };

		ggml_cgraph *gf = ggml_new_graph_custom(ctx, graph_size, false);
		ggml_tensor *input = nullptr;
		ggml_tensor *logits = build(ctx, n, &input);
		ggml_build_forward_expand(gf, logits);

		if (!ggml_gallocr_alloc_graph(galloc, gf))
			throw std::runtime_error("not enough memory to run the acoustic model");
		ggml_backend_tensor_set(input, samples, 0, size_t(n) * sizeof(float));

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
			throw std::runtime_error("the acoustic model failed to run");

		const int V = int(logits->ne[0]), T = int(logits->ne[1]);
		std::vector<float> raw(size_t(V) * size_t(T));
		ggml_backend_tensor_get(logits, raw.data(), 0, raw.size() * sizeof(float));

		for (int t = 0; t < T; t++)
		{
			float *row = raw.data() + size_t(t) * V;
			double mx = row[0];
			for (int v = 1; v < V; v++) mx = std::max(mx, double(row[v]));
			double sum = 0;
			for (int v = 0; v < V; v++) sum += std::exp(double(row[v]) - mx);
			double lse = mx + std::log(sum);
			for (int v = 0; v < V; v++) row[v] = float(double(row[v]) - lse);
		}
		*frames = T;
		return raw;
	}

	int frame_count(size_t n) const
	{
		long len = long(n);
		for (auto &c : conv)
		{
			if (len < c.kernel) return 0;
			len = (len - c.kernel) / c.stride + 1;
		}
		return int(len);
	}

	int total_stride() const
	{
		int s = 1;
		for (auto &c : conv) s *= c.stride;
		return s;
	}
};

bool Wav2Vec2::available() { return true; }

Wav2Vec2::Wav2Vec2(const std::string &path, int threads) : m(std::make_unique<Impl>())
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

Wav2Vec2::~Wav2Vec2() = default;

int Wav2Vec2::frame_count(size_t n) const { return m->frame_count(n); }
const std::vector<std::string> &Wav2Vec2::vocabulary() const { return m->vocab; }
int Wav2Vec2::blank() const { return m->blank; }
int Wav2Vec2::sample_rate() const { return m->sample_rate; }
const std::string &Wav2Vec2::name() const { return m->name; }
const std::string &Wav2Vec2::license() const { return m->license; }
const std::string &Wav2Vec2::weight_type() const { return m->weight_type; }

std::vector<float> Wav2Vec2::log_posteriors(std::span<const float> samples, int *frames,
                                            const std::function<bool()> &cancelled)
{
	const int total = m->frame_count(samples.size());
	*frames = total;
	const int V = int(m->vocab.size());
	if (total <= 0)
		return {};

	std::vector<float> x(samples.begin(), samples.end());
	if (m->do_normalize)
	{
		double mean = 0, var = 0;
		for (float v : x) mean += v;
		mean /= double(x.size());
		for (float v : x) var += (v - mean) * (v - mean);
		var /= double(x.size());
		const double sd = std::sqrt(var + 1e-7);
		for (auto &v : x) v = float((v - mean) / sd);
	}

	m->cancelled = cancelled ? &cancelled : nullptr;
	const int hop = m->total_stride();
	const size_t window = size_t(std::max(1.0, m_max_window) * m->sample_rate) / size_t(hop) * size_t(hop);

	if (x.size() <= window)
	{
		int T = 0;
		auto out = m->run(x.data(), int(x.size()), &T);
		*frames = T;
		return out;
	}

	// Overlapping windows: each window starts on a frame boundary, and only its central frames are kept.
	const size_t overlap = size_t(m->sample_rate) / size_t(hop) * size_t(hop);     // 1 s on each side
	const size_t step = window - 2 * overlap;
	const int skip = int(overlap / size_t(hop));
	std::vector<float> out(size_t(total) * size_t(V), 0.0f);
	for (size_t start = 0;; start += step)
	{
		const size_t end = std::min(x.size(), start + window);
		int T = 0;
		auto part = m->run(x.data() + start, int(end - start), &T);
		const int offset = int(start / size_t(hop));
		const bool first = (start == 0), last = (end == x.size());
		const int from = first ? 0 : skip;
		const int to = last ? T : std::max(from, T - skip);
		for (int t = from; t < to && offset + t < total; t++)
			std::copy_n(part.data() + size_t(t) * V, V, out.data() + size_t(offset + t) * V);
		if (last) break;
	}
	return out;
}

#else // !PHON_WITH_WHISPER

struct Wav2Vec2::Impl {};

bool Wav2Vec2::available() { return false; }

Wav2Vec2::Wav2Vec2(const std::string &, int)
{
	throw std::runtime_error("This build of Phonometrica does not include the ggml runtime needed for forced "
	                         "alignment. Rebuild with -DWITH_WHISPER=ON.");
}

Wav2Vec2::~Wav2Vec2() = default;
int Wav2Vec2::frame_count(size_t) const { return 0; }
const std::vector<std::string> &Wav2Vec2::vocabulary() const { static std::vector<std::string> v; return v; }
int Wav2Vec2::blank() const { return 0; }
int Wav2Vec2::sample_rate() const { return 16000; }
const std::string &Wav2Vec2::name() const { static std::string s; return s; }
const std::string &Wav2Vec2::license() const { return name(); }
const std::string &Wav2Vec2::weight_type() const { return name(); }
std::vector<float> Wav2Vec2::log_posteriors(std::span<const float>, int *frames, const std::function<bool()> &)
{
	*frames = 0;
	return {};
}

#endif // PHON_WITH_WHISPER

} // namespace phonometrica
