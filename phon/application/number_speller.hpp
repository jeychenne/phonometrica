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
 * Purpose: spells out numbers in words with the CLDR rules ("spellout" rule-based number format), the same rules and  *
 * the same results as ICU's RuleBasedNumberFormat, without ICU. One interpreter for every language: what is specific *
 * to a language is in the rules, which are data (phon/application/data/number_rules.dat, written by                   *
 * tools/dump_number_rules.cpp from ICU's copy of CLDR, embedded in the library).                                      *
 *                                                                                                                     *
 * A locale has several rule sets: e.g. for French "%spellout-numbering-year" (1936 -> "dix-neuf-cent trente-six"),    *
 * "%spellout-cardinal-masculine" (1936 -> "mille neuf cent trente-six"), "%spellout-ordinal-feminine" (1 ->           *
 * "première"), etc. Regional variants have their own rules (fr_BE and fr_CH say "septante", "nonante").               *
 *                                                                                                                     *
 * Not supported: negative numbers, and decimals whose fractional part is spelled out as a fraction (Russian "две     *
 * целых пять десятых") rather than digit by digit ("deux virgule cinq"); format_decimal() returns nothing for them.  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_NUMBER_SPELLER_HPP
#define PHONOMETRICA_NUMBER_SPELLER_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace phonometrica {

class NumberSpeller final
{
public:
	// Locales with rules, e.g. "fr", "fr_BE", "fr_CH", sorted.
	static std::vector<std::string> available_locales();

	// Locales of `language`, an ISO 639 code such as "fr" (as whisper gives it): the language itself, then its
	// regional variants (fr, fr_BE, fr_CH). Empty if there are no rules for the language.
	static std::vector<std::string> locales_of_language(std::string_view language);

	// The rules of `locale`, one of available_locales(). Throws std::invalid_argument if there are none.
	explicit NumberSpeller(std::string_view locale);

	// Rules given as text, in the format of the data file (rule sets as "%name:" lines, one rule per line ending with
	// ';'), with the plural rules they use, if any. Throws std::invalid_argument if the rules cannot be read.
	NumberSpeller(std::string_view rules, std::string_view cardinal_plurals, std::string_view ordinal_plurals);

	NumberSpeller(NumberSpeller &&) noexcept;
	NumberSpeller &operator=(NumberSpeller &&) noexcept;
	~NumberSpeller();

	// The public rule sets that spell out numbers ("%spellout-..."), in the order of the rules.
	std::vector<std::string> rule_sets() const;

	// `n` (>= 0) spelled out with `rule_set`, or nothing if the rules cannot spell it out. Some rules write very
	// large numbers with digits: the result may contain digits. Throws std::invalid_argument for an unknown rule set.
	std::optional<std::string> format(std::string_view rule_set, int64_t n) const;

	// The decimal number with integral part `integral` (>= 0) and fractional digits `fraction` (e.g. "05" for x.05),
	// or nothing if the rules cannot spell it out digit by digit.
	std::optional<std::string> format_decimal(std::string_view rule_set, int64_t integral,
	                                          std::string_view fraction) const;

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NUMBER_SPELLER_HPP
