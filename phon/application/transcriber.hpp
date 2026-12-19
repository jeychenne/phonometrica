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

#include <atomic>
#include <functional>
#include <memory>
#include <vector>
#include <phon/string.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/speech_detector.hpp>
#include <phon/application/speaker_clustering.hpp>

namespace phonometrica {

class SpeakerEmbedder;
class SymbolFilter;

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

// Text of each span: each word goes to the span containing the midpoint of its timestamps (spans are [start, end), the
// last one including its end), or to the nearest span; the words of a span are joined with spaces, and a span without
// words gets an empty text. Spans must be sorted and must not overlap; they may touch (speaker turns).
Array<String> place_words(const Array<TranscriptWord> &words, const std::vector<SpeechDetector::Region> &spans);

// One transcription layer per speaker (PLAN-diarization.md, section 7). `turns` are the speaker turns (speakers 0..k-1,
// numbered by first appearance), `texts` the text of each turn. Speakers are renumbered by decreasing speech time (ties
// by first appearance); layer i is labelled "<stem> - <prefix><i + 1>" and tiles [0, duration]: one interval per turn
// of speaker i with its text, an empty interval for each turn of another speaker, and `silence_label` between speech
// regions. `speech`, if given, receives the speech time of each speaker in the new order.
std::vector<Layer> make_speaker_layers(const std::vector<SpeakerTurn> &turns, int k, const Array<String> &texts,
                                       double duration, const String &stem, const String &prefix,
                                       const String &silence_label, std::vector<double> *speech = nullptr);

class Transcriber final
{
public:

	struct Options
	{
		// Path to a ggml whisper model file (e.g. ggml-base.bin).
		String model_path;

		// ISO 639-1 language code (e.g. "en", "fr"). Empty or "auto" triggers automatic detection.
		String language;

		// Keep hesitations: whisper writes fillers ("euh", "um") where it hears them, as well as repetitions. When
		// false, it still writes repetitions and discourse words more faithfully than it would on its own, but no
		// fillers. Only in English, French, German, Spanish, Italian, Portuguese and Dutch; elsewhere, whisper writes
		// what it would on its own.
		bool keep_hesitations = true;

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

		// Number of speakers. With 2 or more, speech is attributed to that many speakers (see SpeakerEmbedder) and
		// transcribe() returns one transcription layer per speaker (see speaker_layers()). Requires pause detection.
		int n_speakers = 1;

		// GGUF speaker embedding model, required when n_speakers > 1.
		String speaker_model_path;

		// Name of speaker i (from 1) in layer labels: "<layer_label> - <speaker_prefix><i>", e.g.
		// "transcription - Speaker 1".
		String speaker_prefix = "Speaker ";

		// A copy that shares no string with this one, for a transcription on another thread: strings are reference
		// counted without synchronization, so two threads must not hold copies of the same one. Every string above
		// must be listed here.
		Options detached() const
		{
			Options copy = *this;
			for (auto *s : { &copy.model_path, &copy.language, &copy.layer_label, &copy.pause_layer_label,
			                 &copy.speaker_model_path, &copy.speaker_prefix, &copy.pauses.vad_model_path,
			                 &copy.pauses.speech_label, &copy.pauses.silence_label })
				s->unshare();
			return copy;
		}
	};

	// Information about the last call to transcribe().
	struct Stats
	{
		// Number of speech regions found by pause detection (0 if it was off).
		int speech_regions = 0;

		// Total duration of the speech regions, in seconds.
		double speech_duration = 0.0;

		// With several speakers: the speech time of each speaker, in seconds, speaker 1 first.
		std::vector<double> speaker_durations;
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
	// one per speech region with Options::split_at_pauses. With Options::n_speakers > 1, the
	// layer of speaker 1 (see speaker_layers() for all of them). Stretches of the sound not covered
	// by any segment (leading/trailing audio, pauses) are filled with empty intervals (or
	// silence-labelled ones when splitting at pauses) so the layer spans the whole sound.
	// Numbers are written in words, in the reading whisper finds most likely on the audio
	// (number_readings.hpp), and whisper may not write symbols or punctuation other than commas,
	// full stops and question marks (symbol_filter.hpp), so that the text can be tagged and aligned.
	// Throws on model load failure or inference failure. The sound is loaded (via open())
	// if not already in memory — hence the non-const reference.
	Layer transcribe(Sound &sound, const Options &opts, ProgressCallback progress = {});

	// Cancel transcribe() from another thread by setting `flag`, which must outlive the call (null: none). It is checked
	// each time the encoder or the decoder has run (about once per word), more often than the progress callback is called.
	// transcribe() then throws.
	void set_cancel_flag(const std::atomic<bool> *flag) { m_cancel = flag; }

	// Statistics for the last transcribe() call.
	const Stats &last_stats() const { return m_stats; }

	// Speech/silence layer from the last transcribe() call, spanning the whole sound like the
	// transcription layer. Only filled when Options::detect_pauses and Options::pause_layer
	// were both set; check has_pause_layer() first.
	bool has_pause_layer() const { return m_has_pause_layer; }
	const Layer &pause_layer() const { return m_pause_layer; }

	// Transcription layers of the speakers from the last transcribe() call, speaker 1 (the one who speaks most) first.
	// Only filled when Options::n_speakers > 1; check has_speaker_layers() first.
	bool has_speaker_layers() const { return !m_speaker_layers.empty(); }
	const std::vector<Layer> &speaker_layers() const { return m_speaker_layers; }

	// The rest of this block is defined in speech_tools.cpp, shared by Speech > Transcribe and the script function
	// transcribe.

	// Folder of the downloaded models (speaker embedding...), and the path of a model in it ("" if missing).
	static String model_directory();
	static String installed_model(const String &file_name);

	// File of the speaker embedding model in the model folder.
	static const char *speaker_model_file() { return "speaker-resnet34-f32.gguf"; }

	// The settings the Transcribe dialog last saved ("transcribe/..." and the pause detection widget's), with its
	// defaults; one speaker.
	static Options saved_options();

	// A new annotation bound to `sound` with the layers of a transcription: one transcription layer, or one per
	// speaker (speaker 1 first), then the speech/silence layer if there is one. `segments`, if given, receives the
	// number of labelled transcription intervals.
	static Handle<Annotation> make_annotation(const Handle<Sound> &sound, const Layer &result,
	                                          const std::vector<Layer> &speaker_layers, const Layer *pause_layer,
	                                          const Options &opts, int *segments = nullptr);

	// The script functions transcribe() and find_silences().
	static void initialize(Runtime &rt);

	// Produce a 16 kHz mono float buffer from an arbitrary Sound (downmix + resample), as
	// whisper and the Silero speech detector expect. The sound is loaded if needed.
	static Array<float> prepare_samples(Sound &sound);

private:

	const std::atomic<bool> *m_cancel = nullptr;

	Stats m_stats;
	Layer m_pause_layer;
	bool m_has_pause_layer = false;
	std::vector<Layer> m_speaker_layers;

	// Speaker embedding model, kept between calls.
	std::unique_ptr<SpeakerEmbedder> m_embedder;
	String m_embedder_path;

	// Opaque pointer to the whisper context; void* to keep whisper.h out of our header.
	void *m_ctx = nullptr;

	// Path of the currently loaded model (so we can reuse if the same model is requested twice).
	String m_loaded_model;

	// Blocks the tokens of symbols in the loaded model's vocabulary.
	std::unique_ptr<SymbolFilter> m_symbol_filter;

	void load_model(const String &path);
	void free_model();
};

} // namespace phonometrica

#endif // PHONOMETRICA_TRANSCRIBER_HPP
