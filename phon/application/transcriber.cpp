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
 * Created: 17/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cctype>
#include <phon/application/transcriber.hpp>

#if PHON_WITH_WHISPER

#include <limits>
#include <mutex>
#include <thread>
#include <whisper.h>
#include <ggml.h>
#include <phon/error.hpp>
#include <phon/application/resampler.hpp>

namespace phonometrica {

// whisper.h already defines WHISPER_SAMPLE_RATE as a macro (16000). We use that directly
// rather than shadowing it with our own constant.

// ---------------------------------------------------------------------------------------
// Log sink plumbing.
//
// whisper and ggml each have their own global log_set() hook. We install a single C shim
// for both, which reads a std::function kept here. The function is protected by a mutex
// to allow set_log_sink() to be called from any thread without races against in-flight
// log writes. Each message arrives with its trailing '\n' intact — we forward it as-is
// so sinks that append line-by-line (e.g. OutputPanel::appendText, which uses insertText
// and does NOT add newlines) keep their line structure.

static std::mutex s_log_mutex;
static Transcriber::LogSink s_log_sink;  // null = drop silently

static void phon_whisper_log_cb(ggml_log_level /*level*/, const char *text, void * /*ud*/)
{
	if (!text || !*text) return;

	// Grab a copy of the sink under the lock so the caller can reset it concurrently.
	Transcriber::LogSink sink;
	{
		std::lock_guard<std::mutex> lk(s_log_mutex);
		sink = s_log_sink;
	}
	if (!sink) return;

	sink(String(text));
}

bool Transcriber::available() { return true; }

void Transcriber::set_log_sink(Transcriber::LogSink sink)
{
	{
		std::lock_guard<std::mutex> lk(s_log_mutex);
		s_log_sink = std::move(sink);
	}
	// Install (or re-install) the C callback. whisper and ggml each take their own.
	whisper_log_set(&phon_whisper_log_cb, nullptr);
	ggml_log_set   (&phon_whisper_log_cb, nullptr);
}

// ---------------------------------------------------------------------------------------

// Progress callback state passed to whisper via the user_data void*. We keep it here
// (and not in the class) so that only the C ABI shims see it.
struct ProgressState
{
	Transcriber::ProgressCallback *cb;
	bool cancelled;
};

static void on_new_segment(struct whisper_context *, struct whisper_state *,
                           int /*n_new*/, void *user_data)
{
	// Could be used for streaming updates. For now, progress_callback is enough.
	(void) user_data;
}

static void on_progress(struct whisper_context *, struct whisper_state *,
                        int progress, void *user_data)
{
	auto *state = static_cast<ProgressState *>(user_data);
	if (!state || !state->cb) return;
	if (!(*state->cb)(progress, "Transcribing..."))
		state->cancelled = true;
}

static bool on_encoder_abort(struct whisper_context *, struct whisper_state *, void *user_data)
{
	// whisper's contract: return FALSE to abort. So we return true to continue, and only
	// flip to false if the user has requested cancellation.
	auto *state = static_cast<ProgressState *>(user_data);
	if (!state) return true;                  // no state — always continue
	return !state->cancelled;                 // continue unless cancelled
}


// Interval layers produced here tile the whole sound: every stretch not covered by an
// interval is filled with an empty one. append_tiled() adds [start, end] after the last
// interval, clamping it to the previous end and to the sound duration and skipping it if
// nothing is left; finish_tiled() closes the layer up to the end of the sound.
static void append_tiled(Layer &layer, double &previous_end, double start, double end,
                         double duration, const String &text)
{
	if (end > duration)       end = duration;
	if (start < previous_end) start = previous_end;
	if (end <= start)
		return; // degenerate interval; skip rather than corrupt the layer invariants

	if (start > previous_end)
		layer.add_interval(previous_end, start, String());

	layer.add_interval(start, end, text);
	previous_end = end;
}

static void finish_tiled(Layer &layer, double previous_end, double duration)
{
	if (previous_end < duration)
		layer.add_interval(previous_end, duration, String());
}


// Transcription layer with one interval per whisper segment. Segment times are mapped back
// to the original timeline by whisper when VAD is on. Timestamps are in units of 10 ms.
static Layer layer_from_segments(whisper_context *ctx, double duration, const String &label)
{
	Layer layer(label, false);
	double previous_end = 0.0;
	const int n_seg = whisper_full_n_segments(ctx);

	for (int i = 0; i < n_seg; i++)
	{
		const char *txt = whisper_full_get_segment_text(ctx, i);
		String text(txt ? txt : "");
		// Whisper prepends a leading space to most segments; trim it.
		text.rtrim();
		text.ltrim();

		append_tiled(layer, previous_end, whisper_full_get_segment_t0(ctx, i) / 100.0,
		             whisper_full_get_segment_t1(ctx, i) / 100.0, duration, text);
	}
	finish_tiled(layer, previous_end, duration);

	return layer;
}

// Text of each speech region: each word is placed in the region containing the midpoint of
// its timestamps (or the nearest one), and a region's text is the words placed in it.
// Whisper's word timestamps are rough (typically off by a few hundred ms), but pause
// boundaries are precise, so snapping words to speech regions gives far better boundaries
// than whisper's own segments, which often span many pauses. Regions in which no word lands
// get an empty text. `regions` must be sorted and non-overlapping.
static Array<String> split_words_at_pauses(whisper_context *ctx, const std::vector<SpeechDetector::Region> &regions)
{
	// Token times are mapped back to the original timeline by whisper (10 ms units).
	std::vector<TranscriptToken> tokens;
	const whisper_token eot = whisper_token_eot(ctx);
	const int n_seg = whisper_full_n_segments(ctx);

	for (int i = 0; i < n_seg; i++)
	{
		const int n_tok = whisper_full_n_tokens(ctx, i);
		for (int j = 0; j < n_tok; j++)
		{
			if (whisper_full_get_token_id(ctx, i, j) >= eot)
				continue; // special token (timestamps, end of text, ...)

			const char *txt = whisper_full_get_token_text(ctx, i, j);
			if (!txt || !*txt) continue;

			tokens.push_back(TranscriptToken{ i, String(txt), whisper_full_get_token_t0(ctx, i, j) / 100.0,
			                                  whisper_full_get_token_t1(ctx, i, j) / 100.0 });
		}
	}
	auto words = group_tokens_into_words(tokens);

	Array<String> texts(intptr_t(regions.size()), String());
	if (regions.empty())
		return texts;

	for (auto &w : words)
	{
		if (w.text.empty()) continue;

		const double mid = (w.start + w.end) / 2;
		size_t best = 0;
		double best_dist = std::numeric_limits<double>::max();

		for (size_t k = 0; k < regions.size(); k++)
		{
			const auto &r = regions[k];
			double dist = (mid < r.start) ? r.start - mid : (mid > r.end ? mid - r.end : 0.0);
			if (dist < best_dist) { best_dist = dist; best = k; }
			if (dist == 0.0 || r.start > mid) break; // regions are sorted
		}

		auto &t = texts[intptr_t(best)];
		if (!t.empty()) t.append(" ");
		t.append(w.text);
	}

	return texts;
}

Transcriber::Transcriber() = default;

Transcriber::~Transcriber()
{
	free_model();
}

void Transcriber::free_model()
{
	if (m_ctx)
	{
		whisper_free(static_cast<whisper_context *>(m_ctx));
		m_ctx = nullptr;
	}
	m_loaded_model.clear();
}

void Transcriber::load_model(const String &path)
{
	if (m_ctx && m_loaded_model == path)
		return;

	free_model();

	whisper_context_params cparams = whisper_context_default_params();
	// Keep GPU off by default for portability; can be exposed in Options later if needed.
	cparams.use_gpu = false;

	auto *ctx = whisper_init_from_file_with_params(path.data(), cparams);
	if (!ctx)
		throw error("Could not load whisper model from '%'", path);

	m_ctx = ctx;
	m_loaded_model = path;
}

Array<float> Transcriber::prepare_samples(Sound &sound)
{
	// Sound documents in Phonometrica are loaded lazily — picking a sound from the
	// project doesn't populate its PCM buffer. open() is a no-op if already loaded.
	sound.open();

	const int nchan = sound.nchannel();
	const int in_rate = sound.sample_rate();
	const intptr_t nframes = sound.nframes();

	// Downmix to mono (sum and average) as doubles for the resampler.
	Array<double> mono(nframes, 0.0);

	if (nchan == 1)
	{
		auto view = sound.channel_view(1);
		for (intptr_t i = 0; i < nframes; i++)
			mono[i] = double(view[i]);
	}
	else
	{
		const double scale = 1.0 / double(nchan);
		for (int c = 1; c <= nchan; c++)
		{
			auto view = sound.channel_view(c);
			for (intptr_t i = 0; i < nframes; i++)
				mono[i] += double(view[i]) * scale;
		}
	}

	// Resample if needed.
	Array<double> resampled;
	if (in_rate == WHISPER_SAMPLE_RATE)
	{
		resampled = std::move(mono);
	}
	else
	{
		std::span<double> in_span(mono.data(), (size_t) mono.size());
		resampled = resample(in_span, double(in_rate), double(WHISPER_SAMPLE_RATE));
	}

	// Convert to float for whisper; clip defensively.
	Array<float> out(resampled.size(), 0.0f);
	for (intptr_t i = 0; i < resampled.size(); i++)
	{
		double v = resampled[i];
		if (v > 1.0) v = 1.0;
		else if (v < -1.0) v = -1.0;
		out[i] = float(v);
	}
	return out;
}

Layer Transcriber::transcribe(Sound &sound, const Options &opts, ProgressCallback progress)
{
	load_model(opts.model_path);

	auto samples = prepare_samples(sound);

	// Flatten to a raw float* that whisper can read.
	const int n_samples = int(samples.size());
	const float *sample_ptr = samples.data();

	whisper_full_params wparams = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);

	int threads = opts.n_threads;
	if (threads <= 0)
	{
		threads = int(std::thread::hardware_concurrency());
		if (threads <= 0) threads = 4;
		if (threads > 8) threads = 8;
	}
	wparams.n_threads = threads;

	wparams.print_realtime   = false;
	wparams.print_progress   = false;
	wparams.print_timestamps = false;
	wparams.print_special    = false;
	wparams.translate        = false;
	wparams.single_segment   = false;
	wparams.no_context       = true;
	wparams.suppress_blank   = true;

	if (!opts.language.empty() && opts.language != "auto")
	{
		// whisper holds a pointer to this string; `opts` outlives the call.
		wparams.language = opts.language.data();
	}
	else
	{
		wparams.language = "auto";
	}

	m_stats = Stats();
	m_pause_layer = Layer();
	m_has_pause_layer = false;

	const auto &pauses = opts.pauses;
	const bool use_silero = opts.detect_pauses && pauses.method == SpeechDetector::Method::Silero;

	if (use_silero)
	{
		if (pauses.vad_model_path.empty())
			throw error("Pause detection is enabled but no voice activity detection model was provided");

		// whisper holds a pointer to this string; `opts` outlives the call.
		wparams.vad            = true;
		wparams.vad_model_path = pauses.vad_model_path.data();
		wparams.vad_params     = whisper_vad_default_params();
		wparams.vad_params.threshold               = pauses.vad_threshold;
		wparams.vad_params.min_speech_duration_ms  = pauses.vad_min_speech_ms;
		wparams.vad_params.min_silence_duration_ms = pauses.vad_min_silence_ms;
		wparams.vad_params.speech_pad_ms           = pauses.vad_padding_ms;
	}

	// Word times are needed to place each word in the speech region it was said in.
	if (opts.detect_pauses && opts.split_at_pauses)
		wparams.token_timestamps = true;

	ProgressState pstate{ progress ? &progress : nullptr, false };
	wparams.progress_callback           = on_progress;
	wparams.progress_callback_user_data = &pstate;
	wparams.new_segment_callback        = on_new_segment;
	wparams.new_segment_callback_user_data = &pstate;
	wparams.encoder_begin_callback      = on_encoder_abort;
	wparams.encoder_begin_callback_user_data = &pstate;

	auto *ctx = static_cast<whisper_context *>(m_ctx);
	int rc = whisper_full(ctx, wparams, sample_ptr, n_samples);

	if (pstate.cancelled)
		throw error("Transcription cancelled by user");

	if (rc != 0)
		throw error("Whisper failed during inference (code %)", intptr_t(rc));

	const double duration = sound.duration();

	if (!opts.detect_pauses)
		return layer_from_segments(ctx, duration, opts.layer_label);

	// Speech regions: with Silero, those whisper's own VAD pass found (on the original
	// timeline, in units of 10 ms); with the intensity method, a separate analysis.
	std::vector<SpeechDetector::Region> regions;
	if (use_silero)
	{
		const int n_vad = whisper_full_n_vad_segments(ctx);
		for (int i = 0; i < n_vad; i++)
		{
			regions.push_back({ whisper_full_get_vad_segment_t0(ctx, i) / 100.0,
			                    whisper_full_get_vad_segment_t1(ctx, i) / 100.0 });
		}
		regions = SpeechDetector::normalize(std::move(regions), duration);
	}
	else
	{
		regions = SpeechDetector::find_speech_regions(sound, pauses);
	}

	m_stats.speech_regions  = int(regions.size());
	m_stats.speech_duration = SpeechDetector::total_duration(regions);

	Layer layer;
	if (opts.split_at_pauses)
	{
		auto texts = split_words_at_pauses(ctx, regions);
		layer = SpeechDetector::make_layer(regions, duration, opts.layer_label, String(), pauses.silence_label, &texts);
	}
	else
	{
		layer = layer_from_segments(ctx, duration, opts.layer_label);
	}

	if (opts.pause_layer)
	{
		m_pause_layer = SpeechDetector::make_layer(regions, duration, opts.pause_layer_label,
		                                           pauses.speech_label, pauses.silence_label);
		m_has_pause_layer = true;
	}

	return layer;
}

} // namespace phonometrica

#else // !PHON_WITH_WHISPER

#include <phon/error.hpp>

namespace phonometrica {

Transcriber::Transcriber() = default;
Transcriber::~Transcriber() = default;
void Transcriber::free_model() {}
void Transcriber::load_model(const String &) {}
void Transcriber::set_log_sink(Transcriber::LogSink) {}
bool Transcriber::available() { return false; }
Array<float> Transcriber::prepare_samples(Sound &) { return {}; }

Layer Transcriber::transcribe(Sound &, const Options &, ProgressCallback)
{
	throw error("This build of Phonometrica does not include whisper support. "
	            "Rebuild with -DWITH_WHISPER=ON to enable transcription.");
}

} // namespace phonometrica

#endif // PHON_WITH_WHISPER


// Grouping whisper's tokens into words needs no model: it is compiled in every build, so that it can be tested.

namespace phonometrica {

Array<TranscriptWord> group_tokens_into_words(const std::vector<TranscriptToken> &tokens)
{
	Array<TranscriptWord> words;
	int segment = -1;

	for (auto &tok : tokens)
	{
		const char *txt = tok.text.data();
		if (tok.text.empty()) continue;

		// Punctuation-only tokens (e.g. " ?" in French, which whisper writes with a leading
		// space) belong to the previous word, and their times are not reliable.
		bool punctuation = true;
		for (const char *c = txt; *c; c++)
		{
			auto u = static_cast<unsigned char>(*c);
			if (u >= 0x80 || std::isalnum(u)) { punctuation = false; break; }
		}

		// Whisper's segments end at word boundaries, but some models (e.g. fine-tuned ones) start a
		// segment with a token that has no leading space: the first token of a segment still starts a
		// new word, or it would be glued to the last word of the previous segment ("euh" + "qui").
		const bool new_segment = (tok.segment != segment);
		segment = tok.segment;

		if (punctuation && !words.empty())
		{
			words.last().text.append(txt);
		}
		else if (txt[0] == ' ' || new_segment || words.empty())
		{
			words.append(TranscriptWord{ tok.start, tok.end, tok.text });
		}
		else
		{
			auto &w = words.last();
			w.end = std::max(w.end, tok.end);
			w.text.append(txt);
		}
	}

	for (auto &w : words)
	{
		w.text.rtrim();
		w.text.ltrim();
	}

	return words;
}

} // namespace phonometrica
