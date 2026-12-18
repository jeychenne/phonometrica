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
 * Purpose: from text to phones for forced alignment, independent of Qt and ggml.                                      *
 *   - PhoneMapper maps phone symbols (IPA) onto the inventory of the acoustic model, with substitutions for symbols   *
 *     the model lacks, and splits phonemic transcriptions written without spaces into phones.                         *
 *   - PronunciationDictionary reads dictionaries in the plain-text format of the Montreal Forced Aligner (one         *
 *     "word phones" entry per line, optionally with probability columns) and turns orthographic text into words with  *
 *     their alternative pronunciations.                                                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PRONUNCIATION_HPP
#define PHONOMETRICA_PRONUNCIATION_HPP

#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include <phon/application/alignment.hpp>

namespace phonometrica::alignment {

// Canonical form used to compare phone symbols: precomposed nasal vowels (ã, õ, ẽ...) are decomposed into a base
// letter and U+0303, typographic apostrophes become ', and ':' becomes the length mark.
std::string canonical_symbol(const std::string &s);

// Lowercase a UTF-8 string (ASCII, Latin-1 Supplement, Latin Extended-A, Greek and Cyrillic basic ranges).
std::string utf8_lower(const std::string &s);


class PhoneMapper final
{
public:

	// `vocabulary[i]` is the symbol of token i. Special tokens (written <...>) are never matched.
	PhoneMapper(const std::vector<std::string> &vocabulary, int blank);

	// Substitutions for symbols missing from the espeak inventory of the default model.
	static const std::vector<std::pair<std::string, std::string>> &default_substitutions();

	// Add or override a substitution (both sides are phone symbols; `to` may be several tokens, e.g. "d z").
	void add_substitution(const std::string &from, const std::string &to);

	// Tokens for one phone label; empty if it cannot be mapped. A label is one phone: it is never split into
	// letters, and maps to several tokens only through the substitution table, or at its tie bars if the model does
	// not know it as a whole (a͡ɪ -> a ɪ). A label of the phone map gives its first token sequence.
	std::vector<int> map(const std::string &label) const;

	// Every token sequence a label may be aligned with: those of the phone map, or the one map() gives (none if the
	// label cannot be mapped).
	std::vector<std::vector<int>> map_all(const std::string &label) const;

	// Set the tokens and alternatives of `phone` from its label. Returns false if the label cannot be mapped.
	bool assign(Phone &phone) const;

	// Phone map: token sequences for a label, used instead of what the model's vocabulary and the substitutions would
	// give. The first sequence is the phone's tokens, the others its alternatives (Phone::alternatives): for each
	// occurrence, the aligner keeps the sequence that fits the audio best, and the phone keeps its label. A label the
	// model does not know becomes usable. Tuned to an acoustic model and a variety of speech, e.g. Quebec French
	// ɜ -> a | aɪ | ɛ.
	void set_override(const std::string &label, std::vector<std::vector<int>> sequences);
	void clear_overrides() { m_overrides.clear(); }
	size_t override_count() const { return m_overrides.size(); }

	// Read a phone map (replacing the current one): one entry per line, a label, then spaces or a tab, then token
	// sequences separated by "|", each a list of model symbols separated by spaces (e.g. "ɜ<TAB>a | aɪ | a ɛ").
	// Empty lines and lines starting with # are ignored; a later entry for a label replaces an earlier one. Symbols
	// are read like dictionary phones (substitutions apply, the phone map does not). Returns false and fills `errors`
	// (one message per faulty line, with its number) if a line cannot be read; the other lines are still used.
	bool load_phone_map(const std::string &text, std::vector<std::string> &errors);

	// Split a phonemic transcription written without spaces (e.g. "pəti") into phones: one phone per letter, with
	// the combining diacritics and modifier letters that follow it (ɑ̃, tʰ, aː); a tie bar joins two letters into
	// one phone (t͡ʃ). Syllable and stress marks (. ˈ ˌ ‿ | -) are ignored. Returns false and fills `unknown` with the symbols that could not be
	// mapped if the transcription contains any.
	bool split(const std::string &text, Pronunciation &out, std::vector<std::string> *unknown = nullptr) const;

	// Parse a pronunciation: phones separated by spaces (as in MFA dictionaries) or, without spaces, split as by
	// split(). With `spaced_symbols` (dictionary entries), the text is always read as symbols separated by spaces, so
	// that a single unknown symbol such as "fp" is reported rather than split into letters. A phone in parentheses,
	// e.g. "p (ə) t i" or "p(ə)ti", is optional, and the result lists every variant (at most 64); `omitted` (if not
	// null) then gives the number of optional groups each variant leaves out. Returns false if a symbol is unknown.
	bool parse(const std::string &text, std::vector<Pronunciation> &variants,
	           std::vector<std::string> *unknown = nullptr, bool spaced_symbols = false,
	           std::vector<int> *omitted = nullptr) const;

	// Map one phone produced by a grapheme-to-phoneme converter (espeak-ng) onto the inventory: the phone itself if
	// map() knows it, otherwise the longest known pieces from left to right (e.g. "eɪɚ" -> "eɪ" "ɚ"), where a piece is
	// a letter with its diacritics and modifier letters. Returns false if some piece cannot be mapped; `pieces` then
	// holds what could be mapped and `unknown` the rest.
	bool segment(const std::string &phone, std::vector<std::string> &pieces,
	             std::vector<std::string> *unknown = nullptr) const;

	int blank() const { return m_blank; }
	int vocabulary_size() const { return int(m_vocabulary.size()); }
	const std::string &symbol(int token) const { return m_vocabulary[size_t(token)]; }

private:

	std::vector<int> map_canonical(const std::string &s) const;

	std::vector<std::string> m_vocabulary;
	std::unordered_map<std::string, int> m_index;              // canonical symbol -> token
	std::unordered_map<std::string, std::string> m_substitutions;
	std::unordered_map<std::string, std::vector<std::vector<int>>> m_overrides;   // canonical label -> sequences
	int m_blank;
};


class PronunciationDictionary final
{
public:

	struct Entry
	{
		std::string pronunciation;   // phones separated by spaces
		double probability = 1.0;    // pronunciation probability (1 if the file has none)
	};

	// Read a dictionary file (UTF-8). Lines are "word<TAB>phones" or "word<TAB>prob<TAB>...<TAB>phones" (MFA's
	// format with probabilities); spaces are accepted instead of tabs. Empty lines and lines starting with # or ;
	// are skipped. Throws std::runtime_error if the file cannot be read.
	void load(const std::string &path);
	void load_text(const std::string &text);

	void add(const std::string &word, const std::string &pronunciation, double probability = 1.0);

	// Entries for a word (lowercased and canonicalised), or null.
	const std::vector<Entry> *find(const std::string &word) const;

	size_t size() const { return m_entries.size(); }

	// Largest number of words in an entry: multi-word expressions are written with underscores between their words
	// (parce_que), as in MFA dictionaries.
	int max_words() const { return m_max_words; }
	bool empty() const { return m_entries.empty(); }

	// Key under which a word is stored and looked up.
	static std::string key(const std::string &word);

	// Split orthographic text into words: whitespace and punctuation separate words (also without a space, as in
	// "affaire,euh"); apostrophes, hyphens and slashes stay inside words and are dropped at their edges.
	static std::vector<std::string> words(const std::string &text);

	// Look a word up; if it is missing, try splitting it after apostrophes (l'homme -> l' homme) and at hyphens.
	// Returns the parts, each with its entries, or an empty vector if some part is unknown.
	std::vector<std::pair<std::string, const std::vector<Entry> *>> lookup(const std::string &word) const;

	// Format one dictionary line (word, tab, phones).
	static std::string format_line(const std::string &word, const std::string &pronunciation);

private:

	std::vector<std::pair<std::string, const std::vector<Entry> *>> lookup_parts_hyphen(const std::string &word) const;

	std::unordered_map<std::string, std::vector<Entry>> m_entries;
	int m_max_words = 1;
};


// Log prior added for each optional phone (in parentheses) that a pronunciation variant leaves out. Without it, the
// aligner leaves optional phones out too often: an optional phone needs at least one frame of evidence, its absence
// none. On the ALEC recordings (spontaneous Quebec French, two annotators), with optional schwas, liaison consonants
// and final liquids, the model realised 29% of them against about 47% for the annotators, and agreed with them at
// kappa 0.51 and 0.39; with this bias, 39% realised, kappa 0.66 and 0.44 (two annotators between themselves: 0.56).
// Chosen on the same recordings.
constexpr double optional_phone_bias = 2.0;

// Pronunciations of the words of a text that are in no dictionary (e.g. espeak-ng, which pronounces the text in
// context): given all the words of the text (as PronunciationDictionary::words() splits it), returns for each word its
// alternative pronunciations, each with phones separated by spaces and optional phones in parentheses; none if the
// word cannot be pronounced.
using Pronouncer = std::function<std::vector<std::vector<std::string>>(const std::vector<std::string> &words)>;

// Turn orthographic text into words with their pronunciations, using `dict` (and `extra`, entries supplied by the
// user for out-of-vocabulary words, checked first). Variants get a log prior from their probability relative to the
// most likely one, and lose optional_phone_bias for each optional phone they leave out.
// Consecutive words that make up a multi-word expression of a dictionary (parce que -> parce_que; parce qu'il ->
// parce_qu' + il), longest first, become one entry labelled as in the text with underscores (Parce_que), whose parts
// are its words if the dictionary has them all (see WordEntry::parts); the expression keeps only the pronunciations
// that are not those of its words in sequence, so that the words are aligned one by one unless the expression is
// reduced. A word of the text written with underscores is read the same way. Words found in neither are
// pronounced by `fallback` if there is one (dictionary entries always take precedence over it), which is called at
// most once, with all the words of the text. Words that cannot be pronounced are returned in `oov` (lowercased, unique, in order) and the
// result is then empty.
std::vector<WordEntry> words_from_text(const std::string &text, const PronunciationDictionary &dict,
                                       const PronunciationDictionary *extra, const PhoneMapper &mapper,
                                       std::vector<std::string> &oov, std::vector<std::string> *unknown_symbols,
                                       const Pronouncer *fallback = nullptr);

// Write the phones of a word as one string that PhoneMapper::split() reads back as the same phones: phones of
// several letters get tie bars between their letters (dʒ -> d͡ʒ, aɪ -> a͡ɪ); diacritics and modifier letters stay with
// their letter (ɑ̃, iː). Phones that already have tie bars are kept as they are.
std::string join_phones(const std::vector<std::string> &phones);

// Split a pronunciation (phones separated by spaces, as in a dictionary) into phones, without optional markers:
// "p (ə) t i" gives p ə t i.
std::vector<std::string> pronunciation_phones(const std::string &pronunciation);

// Words of a phonemic transcription: the items separated by whitespace.
std::vector<std::string> phonemic_words(const std::string &text);

// Turn a phonemic transcription into words: whitespace separates words, and each word is split into phones by
// PhoneMapper::parse(). Returns an empty vector and fills `unknown_symbols` if some symbol is unknown. If `labels` has
// one item per word of the text (phonemic_words()), word i is labelled labels[i] instead of its phones (orthographic
// words for the word layer); otherwise it is ignored.
std::vector<WordEntry> words_from_phones(const std::string &text, const PhoneMapper &mapper,
                                         std::vector<std::string> &unknown_symbols,
                                         const std::vector<std::string> *labels = nullptr);

} // namespace phonometrica::alignment

#endif // PHONOMETRICA_PRONUNCIATION_HPP
