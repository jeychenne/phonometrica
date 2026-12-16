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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cstdint>
#include <optional>
#include <phon/application/number_readings.hpp>
#include <phon/engine/types/regex.hpp>

namespace phonometrica {

// Digits, groups of three after a separator, a decimal part, and the letters attached. Group 1 is the number, group 2
// the letters. The separators are '.', ',', a space, a no-break space and a narrow no-break space.
static const char *number_pattern =
	R"((?<![\p{L}\p{N}])(\p{Nd}+(?:[., \x{A0}\x{202F}]\p{Nd}{3})*(?:[.,]\p{Nd}+)?)(\p{L}*))";

static const Regex &number_regex()
{
	static const Regex re{ String(number_pattern) };
	return re;
}

static bool has_number(const std::string &s)
{
	static const Regex re{ String(R"(\p{N})") };
	return re.match(String(s.data(), intptr_t(s.size()))).has_match();
}

// Decode the UTF-8 character at `s[i]` (valid UTF-8, as matched by the regex), advancing `i`.
static uint32_t next_char(std::string_view s, size_t &i)
{
	const auto b = static_cast<unsigned char>(s[i]);
	int len = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
	uint32_t c = len == 1 ? b : len == 2 ? (b & 0x1F) : len == 3 ? (b & 0x0F) : (b & 0x07);
	for (int k = 1; k < len && i + size_t(k) < s.size(); k++)
		c = (c << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3F);
	i += size_t(len);
	return c;
}

// Value of a decimal digit, or -1. The digits of a script are 10 consecutive code points; these are the zeros of the
// scripts whisper may write digits in.
static int digit_value(uint32_t c)
{
	static const uint32_t zeros[] = { 0x30, 0x660, 0x6F0, 0x7C0, 0x966, 0x9E6, 0xA66, 0xAE6, 0xB66, 0xBE6, 0xC66,
	                                  0xCE6, 0xD66, 0xDE6, 0xE50, 0xED0, 0xF20, 0x1040, 0x1090, 0x17E0, 0x1810,
	                                  0x1946, 0x19D0, 0x1B50, 0xA8D0, 0xA900, 0xFF10 };
	for (uint32_t z : zeros)
		if (c >= z && c < z + 10) return int(c - z);
	return -1;
}

// Without soft hyphens (German "ein­hundert") and zero-width spaces (Thai), which whisper does not write.
static std::string clean(std::string s)
{
	for (const char *invisible : { "\xC2\xAD", "\xE2\x80\x8B" })
	{
		size_t pos;
		while ((pos = s.find(invisible)) != std::string::npos)
			s.erase(pos, std::char_traits<char>::length(invisible));
	}
	while (!s.empty() && s.back() == ' ') s.pop_back();
	while (!s.empty() && s.front() == ' ') s.erase(0, 1);
	return s;
}

NumberReadings::NumberReadings(std::string_view language)
{
	for (auto &locale : NumberSpeller::locales_of_language(language))
		m_spellers.emplace_back(locale);
}

std::vector<WrittenNumber> NumberReadings::find(std::string_view text) const
{
	std::vector<WrittenNumber> result;
	const String subject(text.data(), intptr_t(text.size()));
	intptr_t from = 0;
	while (from < subject.size())
	{
		Match m = number_regex().match(subject, from);
		if (!m) break;
		WrittenNumber number;
		number.start = size_t(m.group_byte_start(0));
		number.end = size_t(m.group_byte_end(0));
		number.readings = readings(text.substr(number.start, number.end - number.start));
		result.push_back(std::move(number));
		from = std::max(m.group_byte_end(0), m.group_byte_start(0) + 1);
	}
	return result;
}

std::vector<std::string> NumberReadings::readings(std::string_view written) const
{
	const String subject(written.data(), intptr_t(written.size()));
	Match m = number_regex().match(subject, intptr_t(0));
	if (!m || m.group_byte_start(0) != 0 || m.group_byte_end(0) != intptr_t(written.size()) || m_spellers.empty())
		return {};

	const std::string_view number = written.substr(0, size_t(m.group_byte_end(1)));
	const std::string suffix(written.substr(size_t(m.group_byte_start(2))));

	// Runs of digits (as ASCII digits) and the separators between them.
	std::vector<std::string> runs(1);
	std::vector<uint32_t> separators;
	for (size_t i = 0; i < number.size();)
	{
		uint32_t c = next_char(number, i);
		int d = digit_value(c);
		if (d >= 0)
			runs.back() += char('0' + d);
		else if (runs.back().empty())
			return {};
		else
		{
			separators.push_back(c);
			runs.emplace_back();
		}
	}
	if (runs.back().empty() || std::any_of(runs.begin(), runs.end(), [](auto &r) { return r.empty(); }))
		return {};

	// Interpretations: an integer (the separators group thousands), and/or a decimal (the last separator is the
	// decimal mark, the others group thousands).
	struct Interpretation { std::string integral, fraction; };
	std::vector<Interpretation> interpretations;
	auto thousands = [&](size_t n_runs) {
		// Runs [0, n_runs) form an integer: same separator everywhere, groups of three after the first.
		for (size_t k = 1; k < n_runs; k++)
			if (runs[k].size() != 3 || separators[k - 1] != separators[0]) return false;
		return true;
	};
	if (thousands(runs.size()))
	{
		std::string all;
		for (auto &r : runs) all += r;
		interpretations.push_back({ all, {} });
	}
	if (runs.size() >= 2 && (separators.back() == '.' || separators.back() == ',') && thousands(runs.size() - 1) &&
	    (runs.size() == 2 || separators.front() != separators.back()))
	{
		std::string integral;
		for (size_t k = 0; k + 1 < runs.size(); k++) integral += runs[k];
		interpretations.push_back({ integral, runs.back() });
	}

	std::vector<std::string> result;
	auto add = [&](std::optional<std::string> reading) {
		if (!reading) return;
		std::string r = clean(std::move(*reading));
		if (r.empty() || has_number(r)) return;
		if (std::find(result.begin(), result.end(), r) == result.end())
			result.push_back(std::move(r));
	};

	for (auto &in : interpretations)
	{
		if (in.integral.size() > 18) continue;
		const int64_t integral = std::stoll(in.integral);
		for (auto &speller : m_spellers)
		{
			for (auto &set : speller.rule_sets())
				add(in.fraction.empty() ? speller.format(set, integral)
				                        : speller.format_decimal(set, integral, in.fraction));
		}

		// Digit by digit (phone numbers, codes: "zéro six"), with the language's own rules, for numbers written with
		// a leading zero or with five digits or more; years and quantities are never read that way.
		if (in.fraction.empty() && in.integral.size() >= 2 && (in.integral[0] == '0' || in.integral.size() >= 5))
		{
			auto &speller = m_spellers.front();
			auto sets = speller.rule_sets();
			if (sets.empty()) continue;
			std::string set = std::find(sets.begin(), sets.end(), "%spellout-numbering") != sets.end()
			                  ? std::string("%spellout-numbering") : sets.front();
			std::string digits;
			bool ok = true;
			for (char d : in.integral)
			{
				auto word = speller.format(set, d - '0');
				if (!word) { ok = false; break; }
				if (!digits.empty()) digits += ' ';
				digits += *word;
			}
			if (ok) add(digits);
		}
	}

	// Letters attached to the number: dropped (an ordinal is among the readings: "4e" -> "quatrième"), or kept as a
	// word of their own ("14h" -> "quatorze h").
	if (!suffix.empty())
	{
		const size_t n = result.size();
		for (size_t k = 0; k < n; k++)
		{
			std::string r = result[k] + " " + suffix;
			if (std::find(result.begin(), result.end(), r) == result.end())
				result.push_back(std::move(r));
		}
	}

	return result;
}

} // namespace phonometrica
