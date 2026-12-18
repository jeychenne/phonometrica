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
 * Requires WITH_WHISPER for the acoustic model; without it, align() throws. Words with no dictionary entry can be     *
 * pronounced by espeak-ng (phon/application/g2p.hpp) if Phonometrica was built WITH_ESPEAK.                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FORCED_ALIGNER_HPP
#define PHONOMETRICA_FORCED_ALIGNER_HPP

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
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
		Dictionary,   // orthographic transcription + pronunciation dictionary (+ espeak-ng for missing words)
		Espeak        // orthographic transcription pronounced by espeak-ng, with no dictionary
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

		// Phone map (see alignment::PhoneMapper::load_phone_map()): which model tokens each phone label is aligned
		// with, with alternatives, for every kind of input. Empty: none. Callers that let the user choose a dictionary
		// offer default_phone_map() for it.
		String phone_map_path;
		// Extra dictionary entries (same format), checked before the main dictionary: pronunciations entered for
		// out-of-vocabulary words. Optional; the file need not exist. Used by Input::Dictionary and Input::Espeak.
		String user_dictionary_path;

		// espeak-ng language code (e.g. "fr-fr", "en-us"; see g2p::languages()). Required by Input::Espeak. With
		// Input::Dictionary, if it is not empty, espeak-ng suggests a pronunciation for the words found in neither
		// dictionary (find_missing()), and pronounces them during alignment if espeak_fallback is true. Dictionary
		// entries, and the user's own, always take precedence.
		String language;

		// Input::Dictionary with a language: pronounce missing words with espeak-ng (true), or only suggest their
		// pronunciation, for the user to check (false: words left without a pronunciation are not aligned).
		bool espeak_fallback = true;

		// Input::Phones: name of an orthographic interval layer whose words label the word layer (empty: the IPA
		// words). Used by callers (dialogs, scripts) to find the layer passed to align(); see align().
		String word_labels;

		// Names of interval layers with one item per word of the transcription, separated by spaces (the layers made by
		// Tagger: part of speech, lemma, features), whose items are copied onto the aligned words, in a layer with the
		// intervals of the word layer for each (named "<word_layer>-<name>"). Used by callers (dialogs, scripts) to find
		// the layers passed to align(); see align().
		std::vector<String> tag_layers;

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
		int labelled = 0;       // intervals whose words are labelled with orthographic words
		std::vector<Problem> label_mismatches;  // aligned intervals that kept their IPA words (word counts differ)
		std::vector<Layer> tags;                // one per tag layer given to align(), with the intervals of `words`
		int tagged = 0;                         // aligned intervals whose words got their tags
		std::vector<Problem> tag_mismatches;    // aligned intervals whose words did not (item counts differ)
		double audio_seconds = 0;
		double compute_seconds = 0;

		// The layers to add to the annotation, in order: words, tags, phones and, with `review`, the phones to check.
		std::vector<Layer> layers(bool review) const;
	};

	// Words and symbols that are missing for a set of transcriptions.
	struct Missing
	{
		std::vector<String> words;     // out-of-vocabulary words (lowercased), in order of appearance
		std::vector<String> suggestions; // espeak-ng's pronunciation of each word (empty strings without a language)
		std::vector<String> symbols;   // phone symbols the model does not know
	};

	using ProgressCallback = std::function<bool(int percent, const String &message)>;

	static bool available();

	// True if espeak-ng can be used: Phonometrica was built with it (WITH_ESPEAK) and its language data was found
	// (next to the executable, see espeak_data_directory() in forced_aligner.cpp, or in the directory named by the
	// environment variable PHON_ESPEAK_DATA).
	static bool espeak_available();

	// The phone map that goes with a dictionary: a file with the same name and the extension .phonemap in the same
	// folder (quebec_french.dict -> quebec_french.phonemap), if there is one; otherwise an empty string.
	static String default_phone_map(const String &dictionary_path);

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
	// first. When espeak-ng pronounces missing words (Input::Espeak, or Input::Dictionary with espeak_fallback), only
	// the words it cannot pronounce are listed; with Input::Dictionary and a language but no fallback, words missing
	// from the dictionaries are listed with espeak-ng's suggestions.
	Missing find_missing(const std::vector<String> &texts) const;

	// espeak-ng's pronunciation of a word in the language given to prepare(), as phones of the model separated by
	// spaces; empty if there is no language or espeak-ng produces nothing.
	String suggest_pronunciation(const String &word) const;

	// Add a pronunciation for a word, used by the following calls to align(). With `save`, also append it to
	// Options::user_dictionary_path. Returns false (and leaves everything unchanged) if the pronunciation contains
	// a symbol the model does not know; `unknown` then lists them.
	bool add_pronunciation(const String &word, const String &pronunciation, bool save,
	                       std::vector<String> *unknown = nullptr);

	// Phone symbols the model knows (for help in dialogs).
	std::vector<String> inventory() const;

	// Align every non-empty interval of `source` (an interval layer of an annotation of `sound`). Calls prepare()
	// itself. Throws if the model or dictionary cannot be loaded, or if alignment is cancelled. With Input::Phones and
	// `word_labels` (an orthographic interval layer), the words of each interval are labelled with the orthographic
	// words of the intervals of `word_labels` whose midpoint lies in it, if there are as many as IPA words; otherwise
	// the interval keeps its IPA words and is listed in Result::label_mismatches. With `tags` (interval layers with one
	// item per word of the transcription, such as those made by Tagger), Result::tags has one layer per tag layer with
	// the intervals of the word layer: the words of an interval get the items of the intervals of the tag layer whose
	// midpoint lies in it, in order, if there are as many items as words; otherwise they are left empty and the
	// interval is listed in Result::tag_mismatches. Pauses are labelled as in the word layer.
	Result align(Sound &sound, const Layer &source, const Options &opts, ProgressCallback progress = {},
	             const Layer *word_labels = nullptr, const std::vector<const Layer *> &tags = {});

	// Align a single stretch of 16 kHz samples (seconds relative to the start of `samples`); used by align() and the
	// tests. Throws std::runtime_error on failure.
	// `labels`: orthographic words for the word layer (Input::Phones), used if there is one per IPA word. `sources`, if
	// not null, receives for each word of the lattice (alignment::WordSegment::word) the index of the first word of the
	// text it comes from and the number of words it covers (see alignment::Lattice::word_sources()).
	alignment::Result align_chunk(std::span<const float> samples, const String &text, const Options &opts,
	                              const std::function<bool()> &cancelled = {},
	                              const std::vector<std::string> *labels = nullptr,
	                              std::vector<std::pair<int, int>> *sources = nullptr);

	// Words of a transcription (exposed for tests).
	std::vector<alignment::WordEntry> words_for(const String &text, const Options &opts, String *error,
	                                            const std::vector<std::string> *labels = nullptr) const;

private:

	// espeak-ng's pronunciations of the words of a text, pronounced together (see alignment::Pronouncer), cached.
	std::vector<std::vector<std::string>> pronounce(const std::vector<std::string> &words) const;

	// The dictionary to use for the current input (an empty one for Input::Espeak).
	const alignment::PronunciationDictionary &dictionary() const;

	std::unique_ptr<Wav2Vec2> m_model;
	std::unique_ptr<alignment::PhoneMapper> m_mapper;
	alignment::PronunciationDictionary m_dictionary;
	alignment::PronunciationDictionary m_user_dictionary;
	String m_model_path, m_dictionary_path, m_user_dictionary_path, m_phone_map_path;
	Input m_input = Input::Dictionary;
	std::string m_language;
	alignment::Pronouncer m_pronouncer;
	bool m_fallback = false;   // m_pronouncer is used for words missing from the dictionaries
	mutable std::unordered_map<std::string, std::vector<std::vector<std::string>>> m_g2p_cache;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FORCED_ALIGNER_HPP
