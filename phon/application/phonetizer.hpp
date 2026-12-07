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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: conversion of orthographic transcriptions into phonemic ones (grapheme-to-phoneme conversion), with a      *
 * pronunciation dictionary (MFA format) and/or espeak-ng. The result is an interval layer with the same boundaries    *
 * as the source, which the user can check and correct, and then align as a phonemic transcription (ForcedAligner,     *
 * Input::Phones): words are separated by spaces, and phones of several letters are written with tie bars (d͡ʒ), so    *
 * that the aligner reads back the same phones. No acoustic model is needed.                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PHONETIZER_HPP
#define PHONOMETRICA_PHONETIZER_HPP

#include <string>
#include <unordered_map>
#include <vector>
#include <phon/string.hpp>
#include <phon/runtime.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/pronunciation.hpp>

namespace phonometrica {

class Phonetizer final
{
public:

	enum class Input
	{
		Dictionary,   // pronunciation dictionary, and espeak-ng for missing words if a language is set
		Espeak        // espeak-ng only
	};

	struct Options
	{
		Input input = Input::Dictionary;

		// Pronunciation dictionary (MFA format), for Input::Dictionary. Of a word's pronunciations, the most likely one
		// is used.
		String dictionary_path;

		// The user's own entries (same format), checked first; the file need not exist. Shared with forced alignment.
		String user_dictionary_path;

		// espeak-ng language code (e.g. "fr-fr"): required by Input::Espeak; with Input::Dictionary, used for words
		// missing from the dictionaries if not empty.
		String language;

		// Label of the layer to create.
		String layer = "ipa";
	};

	struct Result
	{
		Layer layer;
		int converted = 0;                 // non-empty intervals
		std::vector<String> unknown;       // words that could not be converted (lowercased, unique, in order)
	};

	// Script function phonetize(annot, layer[, options]).
	static void initialize(Runtime &rt);

	// Options saved by the "Phonetize transcription" dialog, used as defaults by scripts.
	static Options saved_options();

	// Words that cannot be converted are written between these marks (*word*), which the aligner reports as unknown
	// symbols, so that they are corrected before alignment.
	static constexpr const char *unknown_mark = "*";

	// Load the dictionaries and check espeak-ng. Throws if something is missing.
	void prepare(const Options &opts);

	// Phonemic transcription of a text: words separated by spaces, one for each word of the text as split by
	// PronunciationDictionary::words(), so that orthographic words can label them. Words pronounced by espeak-ng are
	// pronounced together, in context, and the liaison consonants it inserts are written in parentheses (le(z) ami),
	// as optional phones. Words that cannot be converted are added to `unknown` (if not null) and written between
	// unknown_mark.
	String convert(const String &text, std::vector<String> *unknown = nullptr) const;

	// Convert every interval of `source` (an interval layer). Calls prepare() itself.
	Result convert(const Layer &source, const Options &opts);

private:

	// Pronunciation of a word from the user's entries or the dictionary (most likely one), or empty.
	std::string dictionary_phones(const std::string &word) const;

	// espeak-ng's pronunciation of each word of a text, pronounced together, written as in the result.
	std::vector<std::string> espeak_phones(const std::vector<std::string> &words) const;

	alignment::PronunciationDictionary m_dictionary;
	alignment::PronunciationDictionary m_user_dictionary;
	String m_dictionary_path, m_user_dictionary_path;
	Input m_input = Input::Dictionary;
	std::string m_language;
	mutable std::unordered_map<std::string, std::vector<std::string>> m_espeak_cache;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PHONETIZER_HPP
