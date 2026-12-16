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
 * Purpose: stops whisper from writing symbols, so that amounts, percentages and so on are written in words ("20 pour  *
 * cent" rather than "20 %", "5 euros" rather than "5 €"): the part-of-speech tagger and the forced aligner work on    *
 * words. Decimal digits are allowed: whisper writes numbers reliably with digits, and makes up words for those it has *
 * hardly ever seen in words (years); they are written in words afterwards (number_readings.hpp). Nothing here is      *
 * specific to a language. Independent of whisper, so it is compiled in every build and tested on its own              *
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

	// Set to -infinity the logits of the tokens that would write a blocked character after `previous`, the ids of the
	// tokens written so far in the current segment. Ids outside the vocabulary (timestamps, etc.) are ignored.
	void apply(std::span<const int> previous, float *logits);

	// True if `token` would write a blocked character after `previous`.
	bool blocks(std::span<const int> previous, int token);

	// True if the complete characters of `text` include a blocked one: a number other than a decimal digit ("½", "²",
	// Roman numeral characters), a symbol (currency, mathematics, "°", "♪", etc.), or one of % ‰ ‱ # & @ * § ¶ / \ _
	// † ‡ • ′ ″. Invalid bytes and an incomplete character at the end are ignored.
	bool has_blocked_char(std::string_view text) const;

	// Number of tokens blocked whatever comes before them.
	size_t blocked_count() const { return m_blocked.size(); }

	// Tokens blocked whatever comes before them, and tokens with a decimal digit (which whisper may write; they are
	// written in words afterwards).
	const std::vector<int> &blocked_tokens() const { return m_blocked; }
	const std::vector<int> &digit_tokens() const { return m_digits; }

private:
	// The bytes of the incomplete character at the end of `previous`, if any.
	std::string pending(std::span<const int> previous) const;

	// The fragments that would complete a blocked character after `pending`.
	const std::vector<int> &blocked_fragments(const std::string &pending);

	std::vector<std::string> m_vocabulary;
	Regex m_regex;
	std::vector<int> m_blocked;    // tokens blocked whatever comes before them
	std::vector<int> m_digits;     // tokens with a decimal digit
	std::vector<int> m_fragments;  // tokens that are not valid UTF-8 on their own
	std::unordered_map<std::string, std::vector<int>> m_fragment_cache;  // pending bytes -> blocked fragments
};

} // namespace phonometrica

#endif // PHONOMETRICA_SYMBOL_FILTER_HPP
