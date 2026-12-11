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
 * Purpose: Speech-to-text transcription using whisper.cpp. Produces a Layer of time-aligned interval events from a    *
 * Sound. Only compiled when CMake option WITH_WHISPER is enabled (PHON_WITH_WHISPER=1).                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TRANSCRIBER_HPP
#define PHONOMETRICA_TRANSCRIBER_HPP

#include <functional>
#include <vector>
#include <phon/string.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/speech_detector.hpp>

namespace phonometrica {

// A text token of whisper's output (special tokens left out): the index of the whisper segment it belongs to, its text
// (a leading space marks the start of a word) and its times in seconds.
struct TranscriptToken
{
	int segment;
	String text;
	double start, end;
};

struct TranscriptWord
{
	double start, end;
	String text;
};

// Group whisper's tokens into words, in order. A token starts a new word if its text starts with a space or if it is
// the first token of a segment; punctuation-only tokens are appended to the previous word. The words are trimmed.
Array<TranscriptWord> group_tokens_into_words(const std::vector<TranscriptToken> &tokens);

class Transcriber final
{
public:

	struct Options
	{
		// Path to a ggml whisper model file (e.g. ggml-base.bin).
		String model_path;

		// ISO 639-1 language code (e.g. "en", "fr"). Empty or "auto" triggers automatic detection.
		String language;

		// Number of threads for inference. 0 means use hardware concurrency (bounded).
		int n_threads = 0;

		// Label assigned to the output layer.
		String layer_label = "transcription";

		// Pause detection. With the Silero method, only the speech regions are passed to whisper
		// (timestamps are mapped back to the original audio), which reduces text hallucinated in
		// pauses. With the intensity method, whisper transcribes the whole sound and the regions
		// are only used to split the transcription and build the pause layer.
		bool detect_pauses = false;
		SpeechDetector::Options pauses;

		// With pause detection, give the transcription layer one interval per speech region (the
		// words said between two pauses) instead of one per whisper segment, which can span many
		// pauses. Each word is placed in the region its timestamps fall in, and silent intervals
		// get pauses.silence_label.
		bool split_at_pauses = true;

		// With pause detection, also produce a speech/silence layer (see pause_layer()), labelled
		// with pauses.speech_label and pauses.silence_label.
		bool pause_layer = false;

		// Label assigned to the speech/silence layer.
		String pause_layer_label = "pauses";
	};

	// Information about the last call to transcribe().
	struct Stats
	{
		// Number of speech regions found by pause detection (0 if it was off).
		int speech_regions = 0;

		// Total duration of the speech regions, in seconds.
		double speech_duration = 0.0;
	};

	// Progress feedback. Return false from the callback to request cancellation.
	using ProgressCallback = std::function<bool(int percent, const String &message)>;

	// Sink for whisper + ggml diagnostic messages. Receives one message per call (trailing
	// newlines stripped). Installed globally via set_log_sink(); a null sink silences all
	// whisper/ggml output, including its default stderr fallback.
	using LogSink = std::function<void(const String &message)>;

	// Install a process-global log sink. Thread-safe to call from any thread. The sink is
	// itself invoked on whichever thread whisper/ggml chooses — typically the inference
	// thread. Callers routing to GUI widgets must marshal to the GUI thread themselves.
	static void set_log_sink(LogSink sink);

	// False when Phonometrica is built without whisper.cpp (WITH_WHISPER=OFF).
	static bool available();

	Transcriber();
	~Transcriber();

	Transcriber(const Transcriber &) = delete;
	Transcriber &operator=(const Transcriber &) = delete;

	// Transcribe `sound` and return a single interval Layer: one event per whisper segment, or
	// one per speech region with Options::split_at_pauses. Stretches of the sound not covered
	// by any segment (leading/trailing audio, pauses) are filled with empty intervals (or
	// silence-labelled ones when splitting at pauses) so the layer spans the whole sound.
	// Throws on model load failure or inference failure. The sound is loaded (via open())
	// if not already in memory — hence the non-const reference.
	Layer transcribe(Sound &sound, const Options &opts, ProgressCallback progress = {});

	// Statistics for the last transcribe() call.
	const Stats &last_stats() const { return m_stats; }

	// Speech/silence layer from the last transcribe() call, spanning the whole sound like the
	// transcription layer. Only filled when Options::detect_pauses and Options::pause_layer
	// were both set; check has_pause_layer() first.
	bool has_pause_layer() const { return m_has_pause_layer; }
	const Layer &pause_layer() const { return m_pause_layer; }

	// Produce a 16 kHz mono float buffer from an arbitrary Sound (downmix + resample), as
	// whisper and the Silero speech detector expect. The sound is loaded if needed.
	static Array<float> prepare_samples(Sound &sound);

private:

	Stats m_stats;
	Layer m_pause_layer;
	bool m_has_pause_layer = false;

	// Opaque pointer to the whisper context; void* to keep whisper.h out of our header.
	void *m_ctx = nullptr;

	// Path of the currently loaded model (so we can reuse if the same model is requested twice).
	String m_loaded_model;

	void load_model(const String &path);
	void free_model();
};

} // namespace phonometrica

#endif // PHONOMETRICA_TRANSCRIBER_HPP
