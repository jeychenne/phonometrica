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
 * Purpose: grapheme-to-phoneme conversion with espeak-ng (phon/third_party/espeak-ng), independent of Qt. Used by     *
 * forced alignment to pronounce words that have no dictionary entry, or whole transcriptions when there is no         *
 * dictionary. The acoustic model of the aligner was trained on espeak phonemizations, so the phones produced here     *
 * are, for the most part, symbols of its inventory.                                                                   *
 *                                                                                                                     *
 * espeak-ng keeps global state (the current voice, its dictionary...), so every call is serialised by a mutex. All    *
 * functions are thread-safe. Without WITH_ESPEAK, available() returns false and the other functions throw.            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_G2P_HPP
#define PHONOMETRICA_G2P_HPP

#include <string>
#include <vector>

namespace phonometrica::g2p {

struct Language
{
	std::string code;   // espeak-ng language code (lowercase), e.g. "fr-fr", "en-us", "pt-br"
	std::string name;   // English name, e.g. "French (France)", "English (America)"
};

// True if Phonometrica was built with espeak-ng.
bool available();

// Directory that contains the espeak-ng-data folder. Set it before the first conversion; it can be changed later.
// Returns false (and keeps the previous directory) if `dir` has no compiled espeak-ng-data in it.
bool set_data_directory(const std::string &dir);

// The directory set by set_data_directory(), or, if none was set, the one named by the environment variable
// PHON_ESPEAK_DATA if it is valid; empty otherwise.
std::string data_directory();

// True if `dir` contains compiled espeak-ng data (espeak-ng-data/phontab).
bool is_data_directory(const std::string &dir);

// Languages available in the data directory, sorted by name. Throws std::runtime_error if espeak-ng cannot be
// initialised.
std::vector<Language> languages();

// Wherever a language code is expected, case is ignored, and espeak-ng's other codes for a language are accepted as
// on its command line: "fr" selects French (France), "en" English (Great Britain).

// True if `code` names one of languages(). False (rather than an exception) if espeak-ng cannot be initialised.
bool has_language(const std::string &code);

// Name of a language code ("French (France)" for "fr-fr"), or the code itself if it is unknown.
std::string language_name(const std::string &code);

// Phones of a word, in IPA without stress marks, in espeak-ng's segmentation (multi-letter phones such as "aɪ" or
// "dʒ" are one item). Numbers and abbreviations are spelled out: if espeak-ng reads the word as several words, their
// phones are concatenated. Empty if espeak-ng produces nothing (e.g. punctuation). Throws std::runtime_error if the
// language is unknown or espeak-ng cannot be initialised.
std::vector<std::string> phonemize(const std::string &word, const std::string &language);

// Same as phonemize() for each word (one lock for the whole list).
std::vector<std::vector<std::string>> phonemize(const std::vector<std::string> &words, const std::string &language);

// Phones of a text in context, grouped by the words espeak-ng outputs (which need not match the words of the text:
// "est-ce que" gives two). Useful to inspect cross-word effects such as French liaison.
std::vector<std::vector<std::string>> phonemize_text(const std::string &text, const std::string &language);

// Pronunciation of one word of a text, in context and on its own.
struct WordPhones
{
	// Phones of the word in the text (espeak-ng's sandhi: elision, reduced function words, liaison...).
	std::vector<std::string> context;

	// For each phone of `context`: true if espeak-ng inserted it between this word and the next one, as a liaison
	// consonant. Such phones are variable in speech.
	std::vector<bool> sandhi;

	// Phones of the word on its own; empty for a single-letter word, which espeak-ng reads on its own as the name of
	// the letter (French "y", Russian "в", Czech "v"...).
	std::vector<std::string> isolation;
};

// Phonemize the words of a text together, so that espeak-ng applies its rules across words, and give each word its
// share of the result. The text is phonemized as a whole and aligned, phone by phone, with the words phonemized one by
// one (which gives the boundaries between words); a phone espeak-ng inserts between two words belongs to the first
// one. A word whose phones disappear in context keeps its isolated form. Same exceptions as phonemize().
std::vector<WordPhones> phonemize_in_context(const std::vector<std::string> &words, const std::string &language);

// Version of espeak-ng (e.g. "1.52.0"), or empty.
std::string version();

} // namespace phonometrica::g2p

#endif // PHONOMETRICA_G2P_HPP
