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
 * Created: 15/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the interpreter of the CLDR rules that spell out numbers                                  *
 * (phon/application/number_speller.cpp) against ICU's own output, written by tools/dump_number_rules.cpp --reference: *
 *                                                                                                                     *
 *     test_number_speller REFERENCE.tsv                                                                               *
 *                                                                                                                     *
 * Every line (locale, rule set, number, text) must give the same text, except where ICU writes digits (very large    *
 * numbers in some rule sets, which are never used) and decimals that the interpreter does not spell out (fractions). *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <phon/application/number_readings.hpp>
#include <phon/application/number_speller.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool has_digit(const std::string &s)
{
	for (char c : s)
		if (c >= '0' && c <= '9') return true;
	return false;
}

static void test_reference(const std::string &path)
{
	std::ifstream in(path);
	check(bool(in), "read " + path);
	if (!in) return;

	std::map<std::string, std::unique_ptr<NumberSpeller>> spellers;
	size_t compared = 0, digits = 0, unsupported = 0, mismatches = 0;
	std::string line;
	while (std::getline(in, line))
	{
		size_t t1 = line.find('\t'), t2 = line.find('\t', t1 + 1), t3 = line.find('\t', t2 + 1);
		if (t3 == std::string::npos) continue;
		std::string locale = line.substr(0, t1), set = line.substr(t1 + 1, t2 - t1 - 1);
		std::string number = line.substr(t2 + 1, t3 - t2 - 1), expected = line.substr(t3 + 1);

		auto &speller = spellers[locale];
		if (!speller)
			speller = std::make_unique<NumberSpeller>(locale);

		std::optional<std::string> result;
		size_t dot = number.find('.');
		if (dot == std::string::npos)
			result = speller->format(set, std::stoll(number));
		else
			result = speller->format_decimal(set, std::stoll(number.substr(0, dot)), number.substr(dot + 1));

		// ICU writes digits of the locale's script ("٢٫٥"), the interpreter ASCII digits.
		if (has_digit(expected) || (result && has_digit(*result))) { digits++; continue; }
		if (!result && dot != std::string::npos) { unsupported++; continue; }
		compared++;
		if (!result || *result != expected)
		{
			if (++mismatches <= 30)
				std::printf("  %s %s %s: expected \"%s\", got \"%s\"\n", locale.c_str(), set.c_str(), number.c_str(),
				            expected.c_str(), result ? result->c_str() : "(nothing)");
		}
	}
	std::printf("  %zu compared, %zu written with digits by ICU, %zu decimals not supported, %zu mismatches\n",
	            compared, digits, unsupported, mismatches);
	check(compared > 0 && mismatches == 0, "the interpreter gives the same text as ICU for every number compared");
}

static void test_examples()
{
	NumberSpeller fr("fr"), ch("fr_CH"), en("en");
	check(fr.format("%spellout-cardinal-masculine", 1936) == "mille neuf cent trente-six", "fr: 1936 (cardinal)");
	check(fr.format("%spellout-numbering-year", 1936) == "dix-neuf-cent trente-six", "fr: 1936 (year)");
	check(fr.format("%spellout-ordinal-masculine", 4) == "quatrième", "fr: 4 (ordinal)");
	check(fr.format_decimal("%spellout-cardinal-masculine", 2, "05") == "deux virgule zéro cinq", "fr: 2.05");
	check(ch.format("%spellout-cardinal-masculine", 92) == "nonante-deux", "fr_CH: 92");
	check(en.format("%spellout-numbering-year", 1936) == "nineteen thirty-six", "en: 1936 (year)");
	check(en.format("%spellout-ordinal", 21) == "twenty-first", "en: 21 (ordinal)");

	auto locales = NumberSpeller::locales_of_language("fr");
	check(locales.size() == 3 && locales[0] == "fr", "the locales of French are fr, then its regional variants");
	check(NumberSpeller::locales_of_language("xx").empty(), "no locales for an unknown language");
	check(NumberSpeller::locales_of_language("tl") == std::vector<std::string>{ "fil" } &&
	      NumberSpeller::locales_of_language("no").size() == 2, "whisper's codes for Tagalog and Norwegian");

	// Plural forms: Russian thousands.
	NumberSpeller ru("ru");
	check(ru.format("%spellout-cardinal-masculine", 2000) == "две тысячи" &&
	      ru.format("%spellout-cardinal-masculine", 5000) == "пять тысяч", "ru: plural forms of thousands");
}

static bool contains(const std::vector<std::string> &v, const std::string &s)
{
	for (auto &x : v)
		if (x == s) return true;
	return false;
}

static std::string join(const std::vector<std::string> &v)
{
	std::string out;
	for (auto &x : v) out += (out.empty() ? "" : " | ") + x;
	return out;
}

static void test_readings()
{
	NumberReadings fr("fr");
	check(fr.available() && !NumberReadings("xx").available(), "readings are available for French, not for xx");

	auto r = fr.readings("1936");
	std::printf("  1936: %s\n", join(r).c_str());
	check(contains(r, "mille neuf cent trente-six") && contains(r, "dix-neuf-cent trente-six") &&
	      !contains(r, "un neuf trois six"), "1936: cardinal and year readings, not digit by digit");
	check(contains(fr.readings("75005"), "sept cinq zéro zéro cinq"), "75005: digit by digit too (five digits)");
	check(contains(fr.readings("92"), "nonante-deux") && contains(fr.readings("92"), "quatre-vingt-douze"),
	      "92: readings of France and of Belgium/Switzerland");
	r = fr.readings("4e");
	check(contains(r, "quatrième") && contains(r, "quatre e"), "4e: ordinal, and the letter kept as a word");
	check(contains(fr.readings("2,5"), "deux virgule cinq"), "2,5 is a decimal");
	r = fr.readings("1.000");
	check(contains(r, "mille") && contains(r, "un virgule zéro zéro zéro") == false && contains(r, "un"),
	      "1.000: a thousand, or 1.0 (trailing zeros are not spelled out)");
	check(contains(fr.readings("1 000"), "mille"), "1 000 (space) is a thousand");
	check(contains(fr.readings("06"), "zéro six") && contains(fr.readings("06"), "six"), "06: digit by digit, or six");
	check(fr.readings("abc").empty() && fr.readings("12 34").empty(), "not numbers");
	check(contains(NumberReadings("de").readings("21"), "einundzwanzig"), "de: soft hyphens are removed");
	check(contains(NumberReadings("ar").readings("\xD9\xA3"), NumberReadings("ar").readings("3").front()),
	      "Arabic-Indic digits are read like ASCII digits");

	auto found = fr.find("Il est n\xC3\xA9 en 1977, il avait 20 ans en 14. COVID19 et 4e.");
	check(found.size() == 4, "find: 4 numbers (not the digits attached to a word)");
	if (found.size() == 4)
	{
		std::string text = "Il est n\xC3\xA9 en 1977, il avait 20 ans en 14. COVID19 et 4e.";
		check(text.substr(found[0].start, found[0].end - found[0].start) == "1977" &&
		      text.substr(found[3].start, found[3].end - found[3].start) == "4e", "find: the bytes of each number");
	}
}

int main(int argc, char **argv)
{
	test_examples();
	test_readings();
	if (argc > 1)
		test_reference(argv[1]);
	std::printf("\n%s\n", g_failures == 0 ? "number speller: all tests passed" : "number speller: SOME TESTS FAILED");
	return g_failures == 0 ? 0 : 1;
}
