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
 * Created: 15/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: stops whisper from writing symbols and most punctuation, so that the text can be tagged and aligned word   *
 * by word. Symbols are never written: amounts and percentages come out in words ("20 pour cent" rather than "20 %",   *
 * "5 euros" rather than "5 €"). The only punctuation left is the comma, the full stop and the question mark (and      *
 * their forms in other scripts), with apostrophes and hyphens inside words ("l'homme", "peut-être"): no ellipsis,     *
 * exclamation mark, colon, quotes, brackets or dashes. Decimal digits are allowed: whisper writes numbers reliably    *
 * with digits, and makes up words for those it has hardly ever seen in words (years); they are written in words       *
 * afterwards (number_readings.hpp). Nothing here is specific to a language, except that Greek writes its question     *
 * mark as a semicolon. Independent of whisper, so it is compiled in every build and tested on its own                 *
 * (tools/test_symbol_filter.cpp).                                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SYMBOL_FILTER_HPP
#define PHONOMETRICA_SYMBOL_FILTER_HPP

#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <phon/engine/types/regex.hpp>

namespace phonometrica {

class SymbolFilter final
{
public:
	// `vocabulary` holds the bytes of each text token, indexed by token id. Whisper's tokens are byte-level: a few
	// thousand are fragments of a UTF-8 character (e.g. "£" with no space before it is written as two tokens).
	explicit SymbolFilter(std::vector<std::string> vocabulary);

	// Greek writes its question mark as a semicolon, which is otherwise blocked.
	void set_greek(bool value) { m_greek = value; }

	// Set to -infinity the logits of the tokens that are blocked after `previous`, the ids of the tokens written so
	// far in the current window. Ids outside the vocabulary (timestamps, etc.) are ignored.
	void apply(std::span<const int> previous, float *logits);

	// True if `token` is blocked after `previous`. A token is blocked if:
	// - it would write a blocked character (see has_blocked_char());
	// - it would write a hyphen or a middle dot that is not between two letters, an apostrophe that does not follow a
	//   letter, or a comma, full stop or question mark that follows another one or a hyphen, or starts the window
	//   ("...", "?!" and ", ," cannot be written);
	// - it writes a semicolon and the language is not Greek.
	// The punctuation rules apply to whole characters: a character written over several tokens is only checked for
	// blocked characters.
	bool blocks(std::span<const int> previous, int token);

	// True if the complete characters of `text` include a blocked one: a number other than a decimal digit ("½", "²",
	// Roman numeral characters), a symbol (currency, mathematics, "°", "♪", etc.), or a punctuation mark other than
	// the comma, the full stop, the question mark, the semicolon (Greek question mark), their forms in other scripts
	// ("、", "。", "，", "？", "،", "؟", "।"...), apostrophes (' ’ ʼ), the hyphen and the middle dot (Catalan
	// "l·l"). Invalid bytes and an incomplete character at the end are ignored.
	bool has_blocked_char(std::string_view text) const;

	// Number of tokens blocked whatever comes before them.
	size_t blocked_count() const { return m_blocked.size(); }

	// Tokens blocked whatever comes before them, and tokens with a decimal digit (which whisper may write; they are
	// written in words afterwards).
	const std::vector<int> &blocked_tokens() const { return m_blocked; }
	const std::vector<int> &digit_tokens() const { return m_digits; }

private:
	// What comes before the next token.
	struct Context
	{
		std::string pending;    // bytes of an incomplete character at the end, if any
		bool after_letter;      // the last character is a letter
		bool after_joiner;      // the last character is a hyphen or a middle dot
		bool stop_forbidden;    // the last character that is not a space is a comma, full stop, question mark or
		                        // hyphen, or nothing has been written yet
	};

	Context context(std::span<const int> previous) const;

	// The fragments that would complete a blocked character after `pending`.
	const std::vector<int> &blocked_fragments(const std::string &pending);

	// Kinds of tokens, as bit flags.
	enum : unsigned char
	{
		Fragment     = 1,   // not valid UTF-8 on its own
		Semicolon    = 2,   // writes a semicolon
		StartsJoiner = 4,   // starts with a hyphen or a middle dot
		StartsApos   = 8,   // starts with an apostrophe
		StartsStop   = 16,  // its first character other than a space is a comma, full stop or question mark
		StartsOther  = 32,  // does not start with a letter
		Blocked      = 64   // blocked whatever comes before it
	};

	std::vector<std::string> m_vocabulary;
	Regex m_regex;                 // blocked characters
	Regex m_sequence;              // punctuation in the wrong place within a token
	std::vector<unsigned char> m_kinds;
	std::vector<int> m_blocked;    // tokens blocked whatever comes before them
	std::vector<int> m_digits;     // tokens with a decimal digit
	std::vector<int> m_fragments;  // tokens that are not valid UTF-8 on their own
	std::vector<int> m_semicolons, m_starts_joiner, m_starts_apos, m_starts_stop, m_starts_other;
	std::unordered_map<std::string, std::vector<int>> m_fragment_cache;  // pending bytes -> blocked fragments
	bool m_greek = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SYMBOL_FILTER_HPP
