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
 * Purpose: the numbers written with digits in a text, and the ways each one may have been said, in words: every      *
 * spelling of the CLDR rules of the language and of its regional variants (number_speller.hpp). For "1936" in French:  *
 * "mille neuf cent trente-six" (cardinal), "dix-neuf-cent trente-six" (year), "mille neuf cent trente-sixième"        *
 * (ordinal); for "92", also "nonante-deux" (fr_BE, fr_CH); for "06", "zéro six" (digit by digit, for numbers written *
 * with a leading zero or five digits or more). Which one was said is for the audio to decide (the Transcriber scores  *
 * them with whisper).                                                                                                  *
 *                                                                                                                     *
 * A number is a run of decimal digits of any script, not preceded by a letter or a digit, with groups of three        *
 * digits separated by '.', ',' or a space ("1 000", "1,000", "1.000"), an optional decimal part ("2,5", "2.5"), and   *
 * the letters attached to it ("4e", "1st", "14h"). Several readings are given when the separators are ambiguous     *
 * ("1.000": a thousand, or one point zero zero zero). Letters attached to a number are dropped (ordinals: "4e" ->    *
 * "quatrième" is one of the readings) or kept as a separate word ("14h" -> "quatorze h").                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_NUMBER_READINGS_HPP
#define PHONOMETRICA_NUMBER_READINGS_HPP

#include <string>
#include <string_view>
#include <vector>
#include <phon/application/number_speller.hpp>

namespace phonometrica {

// A number written with digits in a text.
struct WrittenNumber
{
	// Bytes of the number in the text: its digits, separators and the letters attached to it.
	size_t start = 0, end = 0;

	// Its readings in words, without duplicates. Empty if the rules cannot spell it out.
	std::vector<std::string> readings;
};

class NumberReadings final
{
public:
	// Readings in `language`, an ISO 639 code such as "fr" (as whisper gives it), and its regional variants.
	explicit NumberReadings(std::string_view language);

	// False if there are no rules for the language: find() then finds the numbers but gives them no readings.
	bool available() const { return !m_spellers.empty(); }

	// The numbers written with digits in `text`, in order.
	std::vector<WrittenNumber> find(std::string_view text) const;

	// The readings of one number as written, e.g. "1936", "4e", "2,5" (empty if it is not a number).
	std::vector<std::string> readings(std::string_view number) const;

private:
	std::vector<NumberSpeller> m_spellers;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NUMBER_READINGS_HPP
