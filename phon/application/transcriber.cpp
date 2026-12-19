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
#include <array>
#include <cctype>
#include <limits>
#include <phon/application/transcriber.hpp>
#include <phon/application/number_readings.hpp>
#include <phon/application/speaker_embedder.hpp>
#include <phon/application/symbol_filter.hpp>

#if PHON_WITH_WHISPER

#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <whisper.h>
#include <ggml.h>
#include <phon/error.hpp>
#include <phon/application/resampler.hpp>
#include <phon/application/speech_cpu.hpp>
#include <phon/engine/types/regex.hpp>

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
	double scale = 1.0;   // whisper's share of the progress bar
	const std::atomic<bool> *cancel_flag = nullptr;   // see Transcriber::set_cancel_flag()
	// Called before whisper encodes a window: the previous window's results are complete, and the encoder's output
	// for it is still in the state.
	std::function<void(whisper_state *)> on_window = {};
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
	if (!(*state->cb)(int(progress * state->scale), "Transcribing..."))
		state->cancelled = true;
}

// What the decoder may write: the symbol filter, and a bonus for filler words when hesitations are kept.
struct DecodeHooks
{
	SymbolFilter *filter;
	std::vector<whisper_token> fillers;
	float bonus = 0.0f;
};

static void on_logits(struct whisper_context *ctx, struct whisper_state *state, const whisper_token_data *tokens,
                      int n_tokens, float *logits, void *user_data)
{
	std::vector<int> previous(size_t(std::max(n_tokens, 0)));
	for (int i = 0; i < n_tokens; i++)
		previous[size_t(i)] = tokens[i].id;
	auto *hooks = static_cast<DecodeHooks *>(user_data);
	// The language is known here even when it is detected: Greek writes its question mark as a semicolon.
	static const int greek = whisper_lang_id("el");
	hooks->filter->set_greek(whisper_full_lang_id_from_state(state) == greek);
	hooks->filter->apply(previous, logits);

	// No bonus within 3 text tokens of a filler, which would make whisper write fillers in a row ("uh uh uh",
	// "uh huh. uh huh. uh huh"): it can still write them, but on its own.
	if (hooks->fillers.empty()) return;
	const whisper_token eot = whisper_token_eot(ctx);
	int seen = 0;
	for (size_t i = previous.size(); i-- > 0 && seen < 3;)
	{
		if (previous[i] >= eot) continue;  // timestamps
		if (std::find(hooks->fillers.begin(), hooks->fillers.end(), previous[i]) != hooks->fillers.end()) return;
		seen++;
	}
	for (whisper_token id : hooks->fillers)
		logits[id] += hooks->bonus;
}

// Called by whisper each time the encoder or the decoder has run: returns true to abort.
static bool cancel_requested(void *flag)
{
	auto *cancel = static_cast<const std::atomic<bool> *>(flag);
	return cancel && cancel->load(std::memory_order_relaxed);
}

static bool on_encoder_abort(struct whisper_context *, struct whisper_state *wstate, void *user_data)
{
	// whisper's contract: return FALSE to abort. So we return true to continue, and only
	// flip to false if the user has requested cancellation.
	auto *state = static_cast<ProgressState *>(user_data);
	if (!state) return true;                  // no state — always continue
	if (cancel_requested(const_cast<std::atomic<bool> *>(state->cancel_flag)))
		state->cancelled = true;
	if (!state->cancelled && state->on_window)
		state->on_window(wstate);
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


// A whisper segment: its times and its text tokens (special tokens left out), in seconds on the original timeline
// (whisper maps them back when VAD is on). The number writer replaces the tokens of numbers by those of their words.
struct SegmentToken
{
	std::string text;
	double start, end;
	int id = -1;  // whisper's token, or -1 for the words of a number
};

struct Segment
{
	double start, end;
	std::vector<SegmentToken> tokens;

	std::string text() const
	{
		std::string s;
		for (auto &t : tokens) s += t.text;
		return s;
	}
};

// With VAD, whisper transcribes the speech regions put end to end: each one but the last is followed by
// `samples_overlap` seconds of the sound after it and by 0.1 s of silence. Its own token times are mapped back to the
// sound, but not those it finds with DTW: this rebuilds the timeline as whisper.cpp does (whisper_vad, v1.9.6) and maps
// times the way it maps its own (whisper_map_token_time_segment_aware).
class VadTimeline
{
public:
	VadTimeline(whisper_context *ctx, int n_samples, float overlap_seconds)
	{
		auto to_samples = [](int64_t cs) { return int((double(cs) / 100.0) * WHISPER_SAMPLE_RATE + 0.5); };
		auto to_cs = [](int samples) { return int64_t((double(samples) / WHISPER_SAMPLE_RATE) * 100.0 + 0.5); };
		const int n = whisper_full_n_vad_segments(ctx);
		const int overlap = int(overlap_seconds * WHISPER_SAMPLE_RATE);
		const int silence = int(0.1 * WHISPER_SAMPLE_RATE);
		int offset = 0;
		for (int i = 0; i < n; i++)
		{
			Span span{ whisper_full_get_vad_segment_t0(ctx, i), whisper_full_get_vad_segment_t1(ctx, i), 0, 0 };
			int start = std::min(to_samples(span.orig_start), n_samples - 1);
			int end = std::min(to_samples(span.orig_end), n_samples - 1);
			const int length = end - start;
			if (i + 1 < n) end = std::min(end + overlap, n_samples - 1);
			if (end - start <= 0) continue;
			span.vad_start = to_cs(offset);
			span.vad_end = to_cs(offset + length);
			m_spans.push_back(span);
			offset += end - start;
			if (i + 1 < n) offset += silence;
		}
	}

	// Seconds on the sound's timeline of `t`, on whisper's (in units of 10 ms).
	double to_sound(int64_t t) const
	{
		if (m_spans.empty()) return double(t) / 100.0;
		if (t <= m_spans.front().vad_start) return double(m_spans.front().orig_start) / 100.0;
		if (t >= m_spans.back().vad_end) return double(m_spans.back().orig_end) / 100.0;
		for (size_t i = 0; i < m_spans.size(); i++)
		{
			const auto &s = m_spans[i];
			if (t >= s.vad_start && t <= s.vad_end)
			{
				const int64_t vd = s.vad_end - s.vad_start, od = s.orig_end - s.orig_start;
				return double(vd <= 0 ? s.orig_start : s.orig_start + (t - s.vad_start) * od / vd) / 100.0;
			}
			if (i + 1 < m_spans.size() && t > s.vad_end && t < m_spans[i + 1].vad_start)
			{
				const int64_t mid = (s.vad_end + m_spans[i + 1].vad_start) / 2;
				return double(t <= mid ? s.orig_end : m_spans[i + 1].orig_start) / 100.0;
			}
		}
		return double(t) / 100.0;
	}

private:
	struct Span { int64_t orig_start, orig_end, vad_start, vad_end; };
	std::vector<Span> m_spans;
};

// Timestamps are in units of 10 ms. Tokens have their DTW times when whisper computed them (see alignment_heads()): a
// token starts at its DTW time and ends where the next one of the segment starts.
static std::vector<Segment> collect_segments(whisper_context *ctx, const VadTimeline &timeline)
{
	std::vector<Segment> segments;
	const whisper_token eot = whisper_token_eot(ctx);
	const int n_seg = whisper_full_n_segments(ctx);

	for (int i = 0; i < n_seg; i++)
	{
		Segment seg{ whisper_full_get_segment_t0(ctx, i) / 100.0, whisper_full_get_segment_t1(ctx, i) / 100.0, {} };
		const int n_tok = whisper_full_n_tokens(ctx, i);
		std::vector<int64_t> dtw;
		for (int j = 0; j < n_tok; j++)
		{
			if (whisper_full_get_token_id(ctx, i, j) >= eot)
				continue; // special token (timestamps, end of text, ...)

			const char *txt = whisper_full_get_token_text(ctx, i, j);
			if (!txt || !*txt) continue;

			seg.tokens.push_back(SegmentToken{ txt, whisper_full_get_token_t0(ctx, i, j) / 100.0,
			                                   whisper_full_get_token_t1(ctx, i, j) / 100.0,
			                                   whisper_full_get_token_id(ctx, i, j) });
			dtw.push_back(whisper_full_get_token_data(ctx, i, j).t_dtw);
		}

		if (std::all_of(dtw.begin(), dtw.end(), [](int64_t t) { return t >= 0; }))
		{
			for (size_t k = 0; k < seg.tokens.size(); k++)
				seg.tokens[k].start = timeline.to_sound(dtw[k]);
			for (size_t k = 0; k < seg.tokens.size(); k++)
			{
				const double next = k + 1 < seg.tokens.size() ? seg.tokens[k + 1].start : seg.end;
				seg.tokens[k].end = std::max(next, seg.tokens[k].start);
			}
		}
		segments.push_back(std::move(seg));
	}
	return segments;
}

// Transcription layer with one interval per whisper segment.
static Layer layer_from_segments(const std::vector<Segment> &segments, double duration, const String &label)
{
	Layer layer(label, false);
	double previous_end = 0.0;

	for (auto &seg : segments)
	{
		String text(seg.text());
		// Whisper prepends a leading space to most segments; trim it.
		text.rtrim();
		text.ltrim();
		append_tiled(layer, previous_end, seg.start, seg.end, duration, text);
	}
	finish_tiled(layer, previous_end, duration);

	return layer;
}

// Words of the transcription, from whisper's tokens. Word times are less precise than pause boundaries (DTW times are
// typically off by about a hundred ms, whisper's own by a few hundred ms, see alignment_heads()), so placing the words
// in speech regions (place_words) gives far better boundaries than whisper's own segments, which often span many
// pauses.
static Array<TranscriptWord> collect_words(const std::vector<Segment> &segments)
{
	std::vector<TranscriptToken> tokens;
	for (size_t i = 0; i < segments.size(); i++)
		for (auto &t : segments[i].tokens)
			tokens.push_back(TranscriptToken{ int(i), String(t.text), t.start, t.end });
	return group_tokens_into_words(tokens);
}

// ---------------------------------------------------------------------------------------------------------------------
// Numbers in words. Whisper writes numbers with digits ("en 1936"), which neither the part-of-speech tagger nor the
// forced aligner can use, and which do not say how the number was pronounced. Each number is replaced by one of its
// readings (number_readings.hpp: every spelling of the CLDR rules of the language and of its regional variants): the
// one whisper finds most likely, on the audio and with the text of its window, in the place of the digits. Whisper is
// not stopped from writing digits instead, because it then makes up words for numbers it has hardly ever seen in
// words, such as years.
//
// The readings are scored right after a window is transcribed, before whisper encodes the next one (and after
// whisper_full for the last one), so that the encoder's output for the window is still there: scoring costs a few
// decoder steps per reading, and nothing else.

// Replace bytes [start, end) of the segment's text (a number) by the words of `reading`. The tokens it overlaps are
// replaced by one token per word, which share their time span in proportion to their length; what these tokens had
// before and after the number (a leading space, a comma) is kept.
static void replace_number(Segment &seg, size_t start, size_t end, const std::string &reading)
{
	size_t offset = 0, first = SIZE_MAX, last = 0, first_offset = 0, last_end = 0;
	for (size_t i = 0; i < seg.tokens.size(); i++)
	{
		const size_t len = seg.tokens[i].text.size();
		if (offset + len > start && offset < end)
		{
			if (first == SIZE_MAX) { first = i; first_offset = offset; }
			last = i;
			last_end = offset + len;
		}
		offset += len;
	}
	if (first == SIZE_MAX) return;

	const std::string left = seg.tokens[first].text.substr(0, start - first_offset);
	const std::string right = seg.tokens[last].text.substr(seg.tokens[last].text.size() - (last_end - end));
	const double t0 = seg.tokens[first].start, t1 = seg.tokens[last].end;

	std::vector<std::string> words;
	for (size_t i = 0; i < reading.size();)
	{
		size_t j = reading.find(' ', i);
		if (j == std::string::npos) j = reading.size();
		if (j > i) words.push_back(reading.substr(i, j - i));
		i = j + 1;
	}
	if (words.empty()) return;

	size_t total = 0;
	for (auto &w : words) total += w.size();
	std::vector<SegmentToken> replacement;
	double t = t0;
	for (size_t k = 0; k < words.size(); k++)
	{
		std::string text = (k == 0 ? left : std::string(" ")) + words[k] + (k + 1 == words.size() ? right : "");
		double t_end = k + 1 == words.size() ? t1 : t + (t1 - t0) * double(words[k].size()) / double(total);
		replacement.push_back(SegmentToken{ std::move(text), t, t_end });
		t = t_end;
	}
	seg.tokens.erase(seg.tokens.begin() + long(first), seg.tokens.begin() + long(last) + 1);
	seg.tokens.insert(seg.tokens.begin() + long(first), replacement.begin(), replacement.end());
}

// Log probabilities of token sequences after a prefix, with whisper's decoder on the encoder's output of a window.
//
// Texts are tokenized as the model was trained: byte-level BPE, in which a token's id is its merge rank (whisper's
// vocabulary comes from tiktoken), after splitting the text into words, numbers, punctuation and spaces. Whisper.cpp's
// own tokenizer matches the longest tokens instead, and its split treats non-ASCII letters as punctuation: the model
// may never have produced its tokens (" vin" + "gt", " n" + "ée"), whose probability then says more about the tokens
// than about the words. The tokens of digits and symbols are left out when the decoder's output is normalized: the
// readings are scored as whisper would write the number if it had to write it in words.
class ReadingScorer
{
public:
	ReadingScorer(whisper_context *ctx, int threads, const std::vector<int> &masked) :
		m_ctx(ctx), m_threads(threads), m_masked(masked),
		m_split(String(R"('s|'t|'re|'ve|'m|'ll|'d| ?\p{L}+| ?\p{N}+| ?[^\s\p{L}\p{N}]+|\s+(?!\S)|\s+)"))
	{
		m_vocab = whisper_n_vocab(ctx);
		const int eot = whisper_token_eot(ctx);
		m_is_masked.assign(size_t(m_vocab), false);
		for (int id : m_masked) m_is_masked[size_t(id)] = true;
		for (int id = 0; id < eot; id++)
		{
			const char *t = whisper_token_to_str(ctx, id);
			if (t && *t) m_ranks.emplace(t, id);  // the first id of a duplicate is kept
		}
	}

	bool is_masked(whisper_token id) const { return id >= 0 && id < m_vocab && m_is_masked[size_t(id)]; }

	// Byte-level BPE.
	std::vector<whisper_token> tokenize(const std::string &text) const
	{
		std::vector<whisper_token> tokens;
		const String subject(text.data(), intptr_t(text.size()));
		intptr_t from = 0;
		while (from < subject.size())
		{
			Match m = m_split.match(subject, from);
			if (!m || m.group_byte_end(0) <= from) break;
			bpe(text.substr(size_t(m.group_byte_start(0)), size_t(m.group_byte_end(0) - m.group_byte_start(0))),
			    tokens);
			from = m.group_byte_end(0);
		}
		return tokens;
	}

	// Decode `prefix` (from the start of the decoder's input) in `state`; the next sequences are scored after it.
	bool start(whisper_state *state, const std::vector<whisper_token> &prefix)
	{
		m_state = state;
		m_path.clear();
		m_logprobs.clear();
		m_cumulative.clear();
		m_started = !prefix.empty() && int(prefix.size()) < whisper_n_text_ctx(m_ctx) && decode(prefix, 0);
		if (m_started)
		{
			m_n_past = int(prefix.size());
			m_logprobs.push_back(log_softmax(prefix.size() - 1));
			m_cumulative.push_back(0.0);
		}
		return m_started;
	}

	// Log probability of the first token of `tokens` after the prefix (to score the likeliest sequences first).
	double first(const std::vector<whisper_token> &tokens) const
	{
		if (!m_started || tokens.empty()) return -std::numeric_limits<double>::infinity();
		return m_logprobs.front()[size_t(tokens.front())];
	}

	// Log probability of `tokens` after the prefix; -infinity as soon as it falls below `bound` (log probabilities
	// only go down). The decoder's state is kept along the tokens that the next sequence has in common with this one.
	double score(const std::vector<whisper_token> &tokens, double bound = -std::numeric_limits<double>::infinity())
	{
		const double fail = -std::numeric_limits<double>::infinity();
		if (!m_started || tokens.empty()) return fail;

		// m_logprobs[k] is the output after the first k tokens of m_path, m_cumulative[k] their score.
		size_t common = 0;
		while (common < tokens.size() && common < m_path.size() && tokens[common] == m_path[common]) common++;
		common = std::min(common, m_logprobs.size() - 1);
		m_path.resize(common);
		m_logprobs.resize(common + 1);
		m_cumulative.resize(common + 1);

		for (size_t k = common; k < tokens.size(); k++)
		{
			const double total = m_cumulative[k] + m_logprobs[k][size_t(tokens[k])];
			if (total < bound) return fail;
			if (k + 1 == tokens.size()) return total;
			if (m_n_past + int(k) + 1 >= whisper_n_text_ctx(m_ctx) || !decode({ tokens[k] }, m_n_past + int(k)))
				return fail;
			m_path.push_back(tokens[k]);
			m_logprobs.push_back(log_softmax(0));
			m_cumulative.push_back(total);
		}
		return fail;
	}

private:
	whisper_context *m_ctx;
	whisper_state *m_state = nullptr;
	int m_threads;
	int m_vocab = 0;
	std::vector<int> m_masked;
	std::vector<bool> m_is_masked;
	std::unordered_map<std::string, int> m_ranks;
	Regex m_split;
	bool m_started = false;
	int m_n_past = 0;
	std::vector<whisper_token> m_path;
	std::vector<std::vector<float>> m_logprobs;
	std::vector<double> m_cumulative;

	int rank(const std::string &bytes) const
	{
		auto it = m_ranks.find(bytes);
		return it == m_ranks.end() ? -1 : it->second;
	}

	// Merge the adjacent parts whose concatenation has the lowest rank, until none can be merged.
	void bpe(const std::string &piece, std::vector<whisper_token> &out) const
	{
		const int whole = rank(piece);
		if (whole >= 0) { out.push_back(whole); return; }

		std::vector<std::string> parts;
		for (char c : piece) parts.emplace_back(1, c);
		while (parts.size() > 1)
		{
			int best = -1;
			size_t at = 0;
			for (size_t i = 0; i + 1 < parts.size(); i++)
			{
				int r = rank(parts[i] + parts[i + 1]);
				if (r >= 0 && (best < 0 || r < best)) { best = r; at = i; }
			}
			if (best < 0) break;
			parts[at] += parts[at + 1];
			parts.erase(parts.begin() + long(at) + 1);
		}
		for (auto &p : parts)
		{
			int r = rank(p);
			if (r >= 0) out.push_back(r);
		}
	}

	bool decode(const std::vector<whisper_token> &tokens, int n_past)
	{
		return whisper_decode_with_state(m_ctx, m_state, tokens.data(), int(tokens.size()), n_past, m_threads) == 0;
	}

	// Log-softmax of the decoder's output after the token at `row` of the last decode (whisper only computes the
	// logits of the last token, but stores them at its row), without the masked tokens.
	std::vector<float> log_softmax(size_t row) const
	{
		float *logits = whisper_get_logits_from_state(m_state) + row * size_t(m_vocab);
		for (int id : m_masked)
			logits[id] = -std::numeric_limits<float>::infinity();
		float max = -std::numeric_limits<float>::infinity();
		for (int i = 0; i < m_vocab; i++) max = std::max(max, logits[i]);
		double sum = 0;
		for (int i = 0; i < m_vocab; i++) sum += std::exp(double(logits[i] - max));
		const float lse = max + float(std::log(sum));
		std::vector<float> out(static_cast<size_t>(m_vocab));
		for (int i = 0; i < m_vocab; i++) out[size_t(i)] = logits[i] - lse;
		return out;
	}
};

// Chooses the reading of each number, window by window during transcription (see above), then writes them.
class NumberWriter
{
public:
	NumberWriter(whisper_context *ctx, const SymbolFilter &filter, int threads) : m_ctx(ctx), m_threads(threads)
	{
		m_masked = filter.blocked_tokens();
		m_masked.insert(m_masked.end(), filter.digit_tokens().begin(), filter.digit_tokens().end());
	}

	// Score the numbers of the segments transcribed since the last call: those of the window whose encoder output is
	// in `state`.
	void score_window(whisper_state *state)
	{
		m_state = state;
		const int n_segments = whisper_full_n_segments_from_state(state);
		if (n_segments <= m_done || !load_readings(state))
		{
			m_done = std::max(m_done, n_segments);
			return;
		}
		try
		{
			score(state, m_done, n_segments);
		}
		catch (std::exception &)
		{
			// A number that could not be scored gets its first reading.
		}
		m_done = n_segments;
	}

	// Text tokens in the model's own tokenization.
	std::vector<whisper_token> tokenize(const std::string &text) { return scorer().tokenize(text); }

	// The tokens whisper is given before each window (see Transcriber::transcribe()): readings are scored after them.
	void set_prompt(std::vector<whisper_token> prompt) { m_prompt = std::move(prompt); }

	// The last window, after whisper_full.
	void finish()
	{
		if (m_state) score_window(m_state);
	}

	// Write the numbers of `segments` in words: the chosen readings, or the first one.
	void write(std::vector<Segment> &segments) const
	{
		if (!m_readings || !m_readings->available()) return;
		for (size_t s = 0; s < segments.size(); s++)
		{
			auto numbers = m_readings->find(segments[s].text());
			for (size_t k = numbers.size(); k-- > 0;)
			{
				auto &n = numbers[k];
				if (n.readings.empty()) continue;
				auto it = m_choices.find({ int(s), n.start });
				replace_number(segments[s], n.start, n.end, it != m_choices.end() ? it->second : n.readings.front());
			}
		}
	}

private:
	whisper_context *m_ctx;
	whisper_state *m_state = nullptr;
	int m_threads;
	std::vector<int> m_masked;
	std::unique_ptr<ReadingScorer> m_scorer;
	std::optional<NumberReadings> m_readings;
	int m_done = 0;  // segments already scored
	std::map<std::pair<int, size_t>, std::string> m_choices;  // (segment, byte of the number) -> reading
	std::vector<whisper_token> m_prompt;

	// The readings of the transcription's language, known once whisper has transcribed a window.
	bool load_readings(whisper_state *state)
	{
		if (!m_readings)
		{
			const int lang_id = whisper_full_lang_id_from_state(state);
			const char *lang = lang_id >= 0 ? whisper_lang_str(lang_id) : nullptr;
			m_readings.emplace(lang ? lang : "");
		}
		return m_readings->available();
	}

	void score(whisper_state *state, int first_segment, int n_segments)
	{
		const whisper_token eot = whisper_token_eot(m_ctx);
		const whisper_token sot = whisper_token_sot(m_ctx);
		const int lang_id = whisper_full_lang_id_from_state(state);

		// The window's tokens as whisper wrote them (timestamps included), and where the text tokens of each segment
		// are in it, with their bytes.
		// Whisper writes timestamps in pairs (the end of a segment and the start of the next one) but only keeps the
		// first one: the second one is put back, as the same time.
		struct TextToken { size_t pos; std::string text; };
		const whisper_token beg = whisper_token_beg(m_ctx);
		std::vector<whisper_token> window = m_prompt;
		window.insert(window.end(), { sot, whisper_token_lang(m_ctx, lang_id), whisper_token_transcribe(m_ctx) });
		std::vector<std::vector<TextToken>> text_tokens;
		for (int s = first_segment; s < n_segments; s++)
		{
			text_tokens.emplace_back();
			const int n_tok = whisper_full_n_tokens_from_state(state, s);
			if (s > first_segment && n_tok > 0 && window.back() >= beg &&
			    whisper_full_get_token_id_from_state(state, s, 0) < beg)
				window.push_back(window.back());
			for (int j = 0; j < n_tok; j++)
			{
				const whisper_token id = whisper_full_get_token_id_from_state(state, s, j);
				if (id == eot || id == sot) continue;
				if (id < eot)
				{
					const char *t = whisper_full_get_token_text_from_state(m_ctx, state, s, j);
					if (!t || !*t) continue;
					text_tokens.back().push_back(TextToken{ window.size(), t });
				}
				window.push_back(id);
			}
		}

		for (int s = first_segment; s < n_segments; s++)
		{
			const auto &tokens = text_tokens[size_t(s - first_segment)];
			std::string text;
			std::vector<size_t> offsets;
			for (auto &t : tokens) { offsets.push_back(text.size()); text += t.text; }

			for (auto &number : m_readings->find(text))
			{
				if (number.readings.size() < 2) continue;

				// The text tokens the number overlaps.
				size_t first = SIZE_MAX, last = 0;
				for (size_t i = 0; i < tokens.size(); i++)
					if (offsets[i] + tokens[i].text.size() > number.start && offsets[i] < number.end)
					{
						if (first == SIZE_MAX) first = i;
						last = i;
					}
				if (first == SIZE_MAX) continue;

				// Before it: the window's tokens up to the first one, and what that token has before the number. The
				// space before the number goes with the number.
				std::string left = tokens[first].text.substr(0, number.start - offsets[first]);
				bool space = false;
				while (!left.empty() && left.back() == ' ') { left.pop_back(); space = true; }
				std::vector<whisper_token> prefix(window.begin(), window.begin() + long(tokens[first].pos));
				auto left_tokens = scorer().tokenize(left);
				prefix.insert(prefix.end(), left_tokens.begin(), left_tokens.end());

				// After it: what the last token has after the number, then whisper's next tokens (a few, up to the
				// next digit or symbol).
				const std::string right = tokens[last].text.substr(number.end - offsets[last]);
				std::vector<whisper_token> after;
				for (size_t p = tokens[last].pos + 1; p < window.size() && after.size() < 4; p++)
				{
					if (scorer().is_masked(window[p])) break;
					after.push_back(window[p]);
				}

				auto &sc = scorer();
				if (!sc.start(state, prefix)) continue;

				// The likeliest first, so that the others can be given up early.
				std::vector<std::vector<whisper_token>> sequences;
				std::vector<std::pair<double, size_t>> order;
				for (size_t r = 0; r < number.readings.size(); r++)
				{
					auto seq = sc.tokenize((space ? " " : "") + number.readings[r] + right);
					seq.insert(seq.end(), after.begin(), after.end());
					order.emplace_back(-sc.first(seq), r);
					sequences.push_back(std::move(seq));
				}
				std::sort(order.begin(), order.end());
				double bound = -std::numeric_limits<double>::infinity();
				size_t best = SIZE_MAX;
				for (auto &[neg_first, r] : order)
				{
					double score = sc.score(sequences[r], bound);
					if (score > bound) { bound = score; best = r; }
				}
				if (best != SIZE_MAX)
					m_choices[{ s, number.start }] = number.readings[best];
			}
		}
	}

	ReadingScorer &scorer()
	{
		if (!m_scorer)
			m_scorer = std::make_unique<ReadingScorer>(m_ctx, m_threads, m_masked);
		return *m_scorer;
	}
};

// Whisper was trained on transcriptions that leave out hesitations and smooth repetitions out: it writes them more
// often when it is given, before each window, a few words in that style (as if it were the end of the previous
// window). The fluent prompt has repetitions and discourse words but no fillers; the hesitant one has fillers too, and
// the filler words that are one token in the model's vocabulary get a bonus when they are decoded. Both lower whisper's
// word error rate on conversations: on a 10-minute PFC interview in French, from 25.0 % to 22.8 % (fluent) and 20.6 %
// (hesitant: 111 "euh" written, 52 of them aligned with one of the 112 of the reference transcription, most of the
// others a word away or unmarked there); on 5 minutes of the Buckeye corpus in English, from 17.6 % to 15.9 % and
// 15.4 % (whose reference leaves the interviewer out). Only French and English were measured.
struct SpokenStyle
{
	const char *language;
	const char *fluent;
	const char *hesitant;
	std::array<const char *, 6> fillers;  // written without a space before them; the empty ones are ignored
	float bonus;                          // added to the logits of the fillers (see below)
};

// Non-ASCII letters are written as UTF-8 bytes, whatever the compiler's execution character set.
static const SpokenStyle spoken_styles[] = {
	{ "en", "So, I, I think that, you know, it's, it's, like, yeah.",
	  "Um, so, uh, I, I think that, um, you know, it's, it's, uh, like, hmm, yeah.",
	  { "um", "uh", "Um", "Uh", "", "" }, 4.0f },
	{ "fr", "Alors, je, je pense que, bon, c'est, c'est, comment dire, voil\xC3\xA0, quoi.",
	  "Euh, alors, euh, je, je pense que, euh, bon, c'est, c'est, euh, comment dire, hum, voil\xC3\xA0.",
	  { "euh", "Euh", "", "", "", "" }, 5.0f },
	{ "de", "Also, ich, ich glaube, dass, na ja, das ist, das ist, wie soll ich sagen, genau.",
	  "\xC3\x84hm, also, \xC3\xA4h, ich, ich glaube, dass, \xC3\xA4h, na ja, das ist, das ist, \xC3\xA4hm, wie soll ich sagen, "
	  "hm, genau.",
	  { "\xC3\xA4h", "\xC3\xA4hm", "\xC3\x84h", "\xC3\x84hm", "", "" }, 4.0f },
	{ "es", "Bueno, yo, yo creo que, pues, es, es, c\xC3\xB3mo te digo, o sea, no?",
	  "Eh, bueno, eh, yo, yo creo que, mm, pues, es, es, eh, c\xC3\xB3mo te digo, o sea, no?",
	  { "eh", "Eh", "mm", "", "", "" }, 4.0f },
	{ "it", "Allora, io, io penso che, insomma, \xC3\xA8, \xC3\xA8, come dire, ecco.",
	  "Ehm, allora, eh, io, io penso che, ehm, insomma, \xC3\xA8, \xC3\xA8, eh, come dire, mh, ecco.",
	  { "eh", "ehm", "Eh", "Ehm", "", "" }, 4.0f },
	{ "pt", "Ent\xC3\xA3o, eu, eu acho que, tipo, \xC3\xA9, \xC3\xA9, como \xC3\xA9 que eu digo, pronto.",
	  "Hum, ent\xC3\xA3o, ahn, eu, eu acho que, hum, tipo, \xC3\xA9, \xC3\xA9, ahn, como \xC3\xA9 que eu digo, pronto.",
	  { "hum", "ahn", "Hum", "Ahn", "", "" }, 4.0f },
	{ "nl", "Nou, ik, ik denk dat, ja, het is, het is, hoe zeg je dat, dus.",
	  "Eh, nou, uh, ik, ik denk dat, eh, ja, het is, het is, uhm, hoe zeg je dat, dus.",
	  { "eh", "uh", "uhm", "Eh", "Uh", "" }, 4.0f },
};

// The bonus is added to the logits of the fillers with Options::keep_hesitations. Tried on French: 2 (few fillers), 4,
// 5 and 6 (about as many fillers as each other, 5 best placed); on English: 4, and 5 (twice as many fillers, many of
// them in a row). Languages that were not measured get 4.

static const SpokenStyle *spoken_style(std::string_view language)
{
	for (auto &style : spoken_styles)
		if (language == style.language) return &style;
	return nullptr;
}

// The alignment heads of OpenAI's model that the model file is, or a version of (fine-tuned, quantized), from the
// dimensions in its header; none for other models (distilled ones, for instance), whose words then get whisper's own
// times. Whisper.cpp computes word times from these heads' cross-attention with dynamic time warping (DTW), which places
// words far better than its own estimates: on a 17-minute interview in Québec French, the median error on the start of
// a word was 0.13 s, against 0.36 s, and 1.7 % of the words fell in the wrong speech region, against 16.6 % (whisper's
// own times are early, and more so once hesitations are kept). It makes the transcription about 25 % slower.
static std::optional<whisper_alignment_heads_preset> alignment_heads(const String &path)
{
	std::ifstream in(std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(path.data()), size_t(path.size()))),
	                 std::ios::binary);
	uint32_t magic = 0;
	int32_t hp[11] = {};
	if (!in.read(reinterpret_cast<char *>(&magic), 4) || magic != 0x67676d6c ||
	    !in.read(reinterpret_cast<char *>(hp), sizeof hp))
		return std::nullopt;

	const int n_vocab = hp[0], n_audio_state = hp[2], n_text_layer = hp[8], n_mels = hp[9];
	const bool english = n_vocab == 51864;
	switch (n_audio_state)
	{
		case 384:  return n_text_layer == 4 ? std::optional(english ? WHISPER_AHEADS_TINY_EN : WHISPER_AHEADS_TINY) : std::nullopt;
		case 512:  return n_text_layer == 6 ? std::optional(english ? WHISPER_AHEADS_BASE_EN : WHISPER_AHEADS_BASE) : std::nullopt;
		case 768:  return n_text_layer == 12 ? std::optional(english ? WHISPER_AHEADS_SMALL_EN : WHISPER_AHEADS_SMALL) : std::nullopt;
		case 1024: return n_text_layer == 24 ? std::optional(english ? WHISPER_AHEADS_MEDIUM_EN : WHISPER_AHEADS_MEDIUM) : std::nullopt;
		case 1280:
			// large-v1 and large-v2 have the same dimensions: v2 is the more common one.
			if (n_text_layer == 32) return n_mels == 128 ? WHISPER_AHEADS_LARGE_V3 : WHISPER_AHEADS_LARGE_V2;
			if (n_text_layer == 4 && n_mels == 128) return WHISPER_AHEADS_LARGE_V3_TURBO;
			return std::nullopt;
		default:   return std::nullopt;
	}
}

Transcriber::Transcriber() = default;

Transcriber::~Transcriber()
{
	free_model();
}

static String speaker_model_error()
{
	return "Speaker separation needs a speaker model";
}

void Transcriber::free_model()
{
	if (m_ctx)
	{
		whisper_free(static_cast<whisper_context *>(m_ctx));
		m_ctx = nullptr;
	}
	m_symbol_filter.reset();
	m_loaded_model.clear();
}

void Transcriber::load_model(const String &path)
{
	if (m_ctx && m_loaded_model == path)
		return;

	require_speech_cpu();
	free_model();

	whisper_context_params cparams = whisper_context_default_params();
	// Keep GPU off by default for portability; can be exposed in Options later if needed.
	cparams.use_gpu = false;
	// Word times from the cross-attention of the heads that follow the alignment (DTW), which flash attention does
	// not give access to.
	if (auto heads = alignment_heads(path))
	{
		cparams.flash_attn = false;
		cparams.dtw_token_timestamps = true;
		cparams.dtw_aheads_preset = *heads;
	}

	auto *ctx = whisper_init_from_file_with_params(path.data(), cparams);
	if (!ctx)
		throw error("Could not load whisper model from '%'", path);

	// Text tokens come before the end-of-text token; the others (timestamps, language, etc.) write nothing.
	std::vector<std::string> vocabulary;
	const int n_text = whisper_token_eot(ctx);
	vocabulary.reserve(size_t(n_text));
	for (int id = 0; id < n_text; id++)
		vocabulary.emplace_back(whisper_token_to_str(ctx, id));

	m_ctx = ctx;
	m_loaded_model = path;
	m_symbol_filter = std::make_unique<SymbolFilter>(std::move(vocabulary));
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
	const bool speakers = opts.n_speakers > 1;
	if (speakers && !opts.detect_pauses)
		throw error("Speaker separation needs pause detection");
	if (speakers && opts.speaker_model_path.empty())
		throw error(speaker_model_error());

	auto *cancel_flag = const_cast<std::atomic<bool> *>(m_cancel);
	auto stop_if_cancelled = [cancel_flag]() {
		if (cancel_requested(cancel_flag))
			throw error("Transcription cancelled by user");
	};

	load_model(opts.model_path);
	stop_if_cancelled();
	if (speakers && (!m_embedder || m_embedder_path != opts.speaker_model_path))
	{
		m_embedder.reset();
		m_embedder = std::make_unique<SpeakerEmbedder>(std::string(opts.speaker_model_path.data()), opts.n_threads);
		m_embedder_path = opts.speaker_model_path;
	}

	auto samples = prepare_samples(sound);
	stop_if_cancelled();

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

	wparams.abort_callback           = cancel_requested;
	wparams.abort_callback_user_data = cancel_flag;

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
	m_speaker_layers.clear();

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

	// Word times are needed to place each word in the speech region (or speaker turn) it was said in.
	if (opts.detect_pauses && (opts.split_at_pauses || speakers))
		wparams.token_timestamps = true;

	auto *ctx = static_cast<whisper_context *>(m_ctx);

	// The prompt depends on the language: if it is to be detected, whisper detects it first, on the same audio it
	// would detect it on (the first 30 seconds, of speech only with Silero), at the cost of one more window.
	if (std::string_view(wparams.language) == "auto")
	{
		auto detect = wparams;
		detect.detect_language = true;
		if (whisper_full(ctx, detect, sample_ptr, n_samples) == 0 && whisper_full_lang_id(ctx) >= 0)
			wparams.language = whisper_lang_str(whisper_full_lang_id(ctx));
		stop_if_cancelled();
	}

	// The prompt is given before every window (see SpokenStyle), in the model's own tokenization, and the readings of
	// numbers are scored after it too.
	NumberWriter numbers(ctx, *m_symbol_filter, threads);
	DecodeHooks hooks{ m_symbol_filter.get(), {}, 0.0f };
	std::vector<whisper_token> prompt;
	if (auto *style = spoken_style(wparams.language))
	{
		prompt = numbers.tokenize(opts.keep_hesitations ? style->hesitant : style->fluent);
		wparams.prompt_tokens = prompt.data();
		wparams.prompt_n_tokens = int(prompt.size());
		wparams.carry_initial_prompt = true;
		std::vector<whisper_token> context = { whisper_token_prev(ctx) };
		context.insert(context.end(), prompt.begin(), prompt.end());
		numbers.set_prompt(std::move(context));

		if (opts.keep_hesitations)
		{
			for (const char *filler : style->fillers)
			{
				if (!*filler) continue;
				auto tokens = numbers.tokenize(std::string(" ") + filler);
				if (tokens.size() == 1) hooks.fillers.push_back(tokens.front());
			}
			hooks.bonus = style->bonus;
		}
	}

	// With speaker separation, whisper reports 0-90 % and the separation 90-100 %.
	ProgressState pstate{ progress ? &progress : nullptr, false, speakers ? 0.9 : 1.0, cancel_flag };
	wparams.progress_callback           = on_progress;
	wparams.progress_callback_user_data = &pstate;
	wparams.new_segment_callback        = on_new_segment;
	wparams.new_segment_callback_user_data = &pstate;
	wparams.encoder_begin_callback      = on_encoder_abort;
	wparams.encoder_begin_callback_user_data = &pstate;
	pstate.on_window = [&numbers](whisper_state *state) { numbers.score_window(state); };
	wparams.logits_filter_callback           = on_logits;
	wparams.logits_filter_callback_user_data = &hooks;

	int rc = whisper_full(ctx, wparams, sample_ptr, n_samples);

	stop_if_cancelled();
	if (pstate.cancelled)
		throw error("Transcription cancelled by user");

	if (rc != 0)
		throw error("Whisper failed during inference (code %)", intptr_t(rc));

	const double duration = sound.duration();

	// The readings of the numbers of the last window are chosen, then the numbers are written in words.
	numbers.finish();
	const VadTimeline timeline(ctx, n_samples, wparams.vad ? wparams.vad_params.samples_overlap : 0.0f);
	auto segments = collect_segments(ctx, timeline);
	numbers.write(segments);

	// Speech regions: with Silero, those whisper's own VAD pass found (on the original timeline, in units of 10 ms).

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

	if (!opts.detect_pauses)
		return layer_from_segments(segments, duration, opts.layer_label);

	// With the intensity method, the speech regions come from a separate analysis.
	if (!use_silero)
		regions = SpeechDetector::find_speech_regions(sound, pauses);

	m_stats.speech_regions  = int(regions.size());
	m_stats.speech_duration = SpeechDetector::total_duration(regions);

	if (opts.pause_layer)
	{
		m_pause_layer = SpeechDetector::make_layer(regions, duration, opts.pause_layer_label,
		                                           pauses.speech_label, pauses.silence_label);
		m_has_pause_layer = true;
	}

	if (speakers)
	{
		auto report = [&](double fraction) {
			return !progress || progress(90 + int(10 * fraction), "Separating speakers...");
		};
		std::vector<SpeakerTurn> turns;
		try
		{
			turns = find_speaker_turns(*m_embedder, std::span<const float>(samples.data(), size_t(samples.size())),
			                           regions, opts.n_speakers, 0.5, report);
		}
		catch (std::runtime_error &e)
		{
			if (std::string(e.what()) == "cancelled")
				throw error("Transcription cancelled by user");
			throw;
		}
		std::vector<SpeechDetector::Region> spans;
		for (auto &t : turns)
			spans.push_back({ t.start, t.end });
		auto texts = place_words(collect_words(segments), spans);
		m_speaker_layers = make_speaker_layers(turns, opts.n_speakers, texts, duration, opts.layer_label,
		                                       opts.speaker_prefix, pauses.silence_label, &m_stats.speaker_durations);
		return m_speaker_layers.front();
	}

	if (opts.split_at_pauses)
	{
		auto texts = place_words(collect_words(segments), regions);
		return SpeechDetector::make_layer(regions, duration, opts.layer_label, String(), pauses.silence_label, &texts);
	}

	return layer_from_segments(segments, duration, opts.layer_label);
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

Array<String> place_words(const Array<TranscriptWord> &words, const std::vector<SpeechDetector::Region> &spans)
{
	Array<String> texts(intptr_t(spans.size()), String());
	if (spans.empty())
		return texts;

	for (auto &w : words)
	{
		if (w.text.empty()) continue;

		const double mid = (w.start + w.end) / 2;
		// The span starting at or before the midpoint, then the nearer of it and the next one.
		auto it = std::upper_bound(spans.begin(), spans.end(), mid,
		                           [](double t, const SpeechDetector::Region &r) { return t < r.start; });
		size_t best = 0;
		double best_dist = std::numeric_limits<double>::max();
		const size_t i = size_t(it - spans.begin());
		for (size_t k : { i == 0 ? size_t(0) : i - 1, i })
		{
			if (k >= spans.size()) continue;
			const auto &r = spans[k];
			const bool last = (k + 1 == spans.size());
			const bool inside = r.start <= mid && (mid < r.end || (last && mid <= r.end));
			const double dist = inside ? 0.0 : std::min(std::abs(mid - r.start), std::abs(mid - r.end));
			if (dist < best_dist) { best_dist = dist; best = k; }
		}

		auto &t = texts[intptr_t(best)];
		if (!t.empty()) t.append(" ");
		t.append(w.text);
	}

	return texts;
}

std::vector<Layer> make_speaker_layers(const std::vector<SpeakerTurn> &turns, int k, const Array<String> &texts,
                                       double duration, const String &stem, const String &prefix,
                                       const String &silence_label, std::vector<double> *speech)
{
	// Speech time of each speaker; the new order is by decreasing time, ties by first appearance (old number).
	std::vector<double> time(size_t(std::max(k, 0)), 0.0);
	for (auto &t : turns)
		if (t.speaker >= 0 && t.speaker < k)
			time[size_t(t.speaker)] += t.end - t.start;
	std::vector<int> order(time.size());
	for (size_t i = 0; i < order.size(); i++) order[i] = int(i);
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return time[size_t(a)] > time[size_t(b)]; });

	std::vector<SpeechDetector::Region> spans;
	for (auto &t : turns)
		spans.push_back({ t.start, t.end });

	std::vector<Layer> layers;
	if (speech) speech->clear();
	for (size_t rank = 0; rank < order.size(); rank++)
	{
		const int who = order[rank];
		Array<String> own(intptr_t(turns.size()), String());
		for (size_t j = 0; j < turns.size(); j++)
			if (turns[j].speaker == who && intptr_t(j) < texts.size())
				own[intptr_t(j)] = texts[intptr_t(j)];
		String label = stem;
		label.append(" - ");
		label.append(prefix);
		label.append(String::convert(intptr_t(rank + 1)));
		layers.push_back(SpeechDetector::make_layer(spans, duration, label, String(), silence_label, &own));
		if (speech) speech->push_back(time[size_t(who)]);
	}
	return layers;
}

} // namespace phonometrica
