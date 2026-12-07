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
 * Purpose: forced alignment of an annotation. Each non-empty interval of a source layer holds a transcription, either *
 * phonemic (phones in IPA, words separated by spaces) or orthographic (words looked up in a pronunciation dictionary  *
 * in MFA's format). The sound under each interval is run through a wav2vec2 phone recogniser (Wav2Vec2), and the      *
 * transcription is aligned to it (phon/application/alignment.hpp). The result is a word layer and a phone layer that  *
 * tile the whole sound, plus optionally an instant layer marking phones whose confidence is low, for review.          *
 *                                                                                                                     *
 * Requires WITH_WHISPER for the acoustic model; without it, align() throws.                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FORCED_ALIGNER_HPP
#define PHONOMETRICA_FORCED_ALIGNER_HPP

#include <functional>
#include <memory>
#include <vector>
#include <phon/string.hpp>
#include <phon/runtime.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/alignment.hpp>
#include <phon/application/pronunciation.hpp>

namespace phonometrica {

class Wav2Vec2;

class ForcedAligner final
{
public:

	enum class Input
	{
		Phones,       // phonemic transcription
		Dictionary    // orthographic transcription + pronunciation dictionary
	};

	struct Options
	{
		// GGUF acoustic model written by tools/convert_wav2vec2.py.
		String model_path;

		// Number of threads (0: number of cores, at most 8).
		int threads = 0;

		Input input = Input::Dictionary;

		// Pronunciation dictionary (MFA format), for Input::Dictionary.
		String dictionary_path;

		// Extra dictionary entries (same format), checked before the main dictionary: pronunciations entered for
		// out-of-vocabulary words. Optional; the file need not exist.
		String user_dictionary_path;

		// Labels of the layers to create.
		String word_layer = "words";
		String phone_layer = "phones";
		String review_layer = "check";

		// Label given to pauses and to stretches outside the source intervals (empty by default).
		String pause_label;

		// Allow pauses between words.
		bool pauses = true;

		// Create an instant layer with one instant on each phone whose confidence is below the threshold. On the ALEC
		// benchmark, 0.001 flags about 10% of the phones, 35% of which have a boundary more than 50 ms off (against
		// 24% of the other phones): confidence is a weak indicator.
		bool mark_low_confidence = true;
		double confidence_threshold = 0.001;

		// Skip intervals that contain unknown words or symbols instead of failing.
		bool skip_unknown = true;

		alignment::Params params;
	};

	// One interval that could not be aligned.
	struct Problem
	{
		double start = 0;
		double end = 0;
		String text;
		String message;
	};

	struct Result
	{
		Layer words;
		Layer phones;
		Layer review;           // empty unless Options::mark_low_confidence
		int aligned = 0;        // intervals aligned
		int low_confidence = 0; // phones marked for review
		std::vector<Problem> problems;
		double audio_seconds = 0;
		double compute_seconds = 0;
	};

	// Words and symbols that are missing for a set of transcriptions.
	struct Missing
	{
		std::vector<String> words;     // out-of-vocabulary words (lowercased), in order of appearance
		std::vector<String> symbols;   // phone symbols the model does not know
	};

	using ProgressCallback = std::function<bool(int percent, const String &message)>;

	static bool available();

	// Script functions: align(annot, layer[, options]).
	static void initialize(Runtime &rt);

	// Options saved by the "Align transcription" dialog (model, dictionaries, layer names...), used as defaults by
	// scripts. Without Qt, the defaults of Options.
	static Options saved_options();

	ForcedAligner();
	~ForcedAligner();

	ForcedAligner(const ForcedAligner &) = delete;
	ForcedAligner &operator=(const ForcedAligner &) = delete;

	// Load the model (if it is not the one already loaded) and the dictionaries named in `opts`.
	void prepare(const Options &opts);

	// Words and symbols in `texts` that cannot be aligned with the current model and dictionaries. Call prepare()
	// first.
	Missing find_missing(const std::vector<String> &texts) const;

	// Add a pronunciation for a word, used by the following calls to align(). With `save`, also append it to
	// Options::user_dictionary_path. Returns false (and leaves everything unchanged) if the pronunciation contains
	// a symbol the model does not know; `unknown` then lists them.
	bool add_pronunciation(const String &word, const String &pronunciation, bool save,
	                       std::vector<String> *unknown = nullptr);

	// Phone symbols the model knows (for help in dialogs).
	std::vector<String> inventory() const;

	// Align every non-empty interval of `source` (an interval layer of an annotation of `sound`). Calls prepare()
	// itself. Throws if the model or dictionary cannot be loaded, or if alignment is cancelled.
	Result align(Sound &sound, const Layer &source, const Options &opts, ProgressCallback progress = {});

	// Align a single stretch of 16 kHz samples (seconds relative to the start of `samples`); used by align() and the
	// tests. Throws std::runtime_error on failure.
	alignment::Result align_chunk(std::span<const float> samples, const String &text, const Options &opts,
	                              const std::function<bool()> &cancelled = {});

	// Words of a transcription (exposed for tests).
	std::vector<alignment::WordEntry> words_for(const String &text, const Options &opts, String *error) const;

private:

	std::unique_ptr<Wav2Vec2> m_model;
	std::unique_ptr<alignment::PhoneMapper> m_mapper;
	alignment::PronunciationDictionary m_dictionary;
	alignment::PronunciationDictionary m_user_dictionary;
	String m_model_path, m_dictionary_path, m_user_dictionary_path;
	Input m_input = Input::Dictionary;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FORCED_ALIGNER_HPP
