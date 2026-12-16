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
 * Purpose: development tool (not built by CMake; ICU is not needed at run time). Writes the CLDR rules that spell out *
 * numbers ("spellout" rule-based number format rules, and the plural rules they use), as ICU has them, to the data    *
 * file read by phon/application/number_speller.cpp, and the output of ICU itself, to test our interpreter against.    *
 *                                                                                                                     *
 *   g++ -std=c++17 -O2 tools/dump_number_rules.cpp -o dump_number_rules $(pkg-config --cflags --libs icu-i18n zlib)  *
 *   ./dump_number_rules phon/application/data/number_rules.dat [--text RULES.txt]                                    *
 *   ./dump_number_rules --reference REFERENCE.tsv [LOCALE...]                                                        *
 *                                                                                                                     *
 * The data file is the text of every locale with spellout rules, compressed with zlib and preceded by its length      *
 * (4 bytes, little endian). In the text, each locale starts with "@locale NAME" and "@decimal SEPARATOR" (which of *
 * the rules "x.x" and "x,x" spells out decimals when there are both), followed by "@cardinal RULES" and/or            *
 * "@ordinal RULES" (plural rules without their samples) if its spellout rules use them, then its spellout rules as    *
 * ICU writes them (rule sets as "%name:" lines, one rule per line ending with ';').                                    *
 *                                                                                                                     *
 * The reference file has one line per locale, public rule set and number (integers, and a few decimals for rule sets *
 * that spell out decimals): locale, rule set, number, text, separated by tabs. Without locales, all are written.      *
 *                                                                                                                     *
 * The rules come from CLDR through ICU's data, under the Unicode License v3 (dist/licenses/Unicode-3.0.txt).          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <unicode/dcfmtsym.h>
#include <unicode/locid.h>
#include <unicode/plurrule.h>
#include <unicode/rbnf.h>
#include <unicode/ures.h>
#include <unicode/uversion.h>
#include <zlib.h>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace icu;

static std::string utf8(const UnicodeString &s)
{
	std::string out;
	s.toUTF8String(out);
	return out;
}

// Every locale with its own spellout rules (ICU falls back to the parent locale's rules for the others).
static std::map<std::string, Locale> spellout_locales()
{
	std::map<std::string, Locale> result;
	int32_t n = 0;
	const Locale *locales = Locale::getAvailableLocales(n);
	for (int i = 0; i < n; i++)
	{
		UErrorCode status = U_ZERO_ERROR;
		RuleBasedNumberFormat f(URBNF_SPELLOUT, locales[i], status);
		if (U_FAILURE(status)) continue;
		std::string actual = f.getLocale(ULOC_ACTUAL_LOCALE, status).getName();
		if (U_FAILURE(status) || actual.empty() || actual == "root") continue;
		result.emplace(actual, Locale(actual.c_str()));
	}
	return result;
}

// Plural rules of `locale` without their samples ("@integer ...", "@decimal ...").
static std::string plural_rules(const Locale &locale, UPluralType type)
{
	UErrorCode status = U_ZERO_ERROR;
	std::unique_ptr<PluralRules> rules(PluralRules::forLocale(locale, type, status));
	if (U_FAILURE(status)) return {};
	std::string text = utf8(rules->getRules()), out;
	bool in_samples = false;
	for (char c : text)
	{
		if (c == '@') in_samples = true;
		else if (c == ';') in_samples = false;
		if (!in_samples) out += c;
	}
	// Drop the spaces left before each ';' by the samples.
	std::string clean;
	for (char c : out)
	{
		if (c == ';')
			while (!clean.empty() && clean.back() == ' ') clean.pop_back();
		clean += c;
	}
	while (!clean.empty() && clean.back() == ' ') clean.pop_back();
	return clean;
}

// ICU's getRules() writes the rules from their parsed form, which loses one distinction: in a rule that spells out
// decimals ("x.x:"), the fractional part ">>>" (digits without spaces: Chinese "三点零五") is written as ">%set>", like
// ">>" (digits separated by spaces). The source rules, in ICU's data, have it: put ">>>" back where they do.
static std::string restore_fraction_tokens(const Locale &locale, const std::string &rules)
{
	UErrorCode status = U_ZERO_ERROR;
	UResourceBundle *bundle = ures_open(U_ICUDATA_NAME "-rbnf", locale.getName(), &status);
	UResourceBundle *all = ures_getByKey(bundle, "RBNFRules", nullptr, &status);
	UResourceBundle *spellout = ures_getByKey(all, "SpelloutRules", nullptr, &status);
	std::set<std::string> triple;  // "set\tdescriptor" of the fraction rules written with ">>>"
	if (U_SUCCESS(status))
	{
		std::string set;
		for (int32_t i = 0; i < ures_getSize(spellout); i++)
		{
			int32_t length = 0;
			const UChar *s = ures_getStringByIndex(spellout, i, &length, &status);
			std::string line = utf8(UnicodeString(s, length));
			if (!line.empty() && line[0] == '%' && line.back() == ':')
				set = line.substr(0, line.size() - 1);
			size_t colon = line.find(':');
			if (colon != std::string::npos && line.find(">>>", colon) != std::string::npos)
			{
				std::string d = line.substr(0, colon);
				if (d == "x.x" || d == "x,x" || d == "0.x" || d == "0,x")
					triple.insert(set + "\t" + d);
			}
		}
	}
	ures_close(spellout);
	ures_close(all);
	ures_close(bundle);

	std::string out, set;
	size_t pos = 0;
	while (pos < rules.size())
	{
		size_t eol = rules.find('\n', pos);
		if (eol == std::string::npos) eol = rules.size();
		std::string line = rules.substr(pos, eol - pos);
		pos = eol + 1;
		if (!line.empty() && line[0] == '%' && line.back() == ':')
			set = line.substr(0, line.size() - 1);
		size_t colon = line.find(':');
		if (colon != std::string::npos && triple.count(set + "\t" + line.substr(0, colon)))
		{
			const std::string token = ">" + set + ">";
			size_t at = line.rfind(token);
			if (at != std::string::npos)
				line.replace(at, token.size(), ">>>");
		}
		out += line;
		out += '\n';
	}
	return out;
}

static int write_data(const std::string &path, const std::string &text_path)
{
	std::string text = "# CLDR spellout rules from ICU " U_ICU_VERSION ", written by tools/dump_number_rules.cpp\n";
	int count = 0;
	for (auto &[name, locale] : spellout_locales())
	{
		UErrorCode status = U_ZERO_ERROR;
		RuleBasedNumberFormat f(URBNF_SPELLOUT, locale, status);
		std::string rules = restore_fraction_tokens(locale, utf8(f.getRules()));
		text += "@locale " + name + "\n";
		DecimalFormatSymbols symbols(locale, status);
		text += "@decimal " + utf8(symbols.getSymbol(DecimalFormatSymbols::kDecimalSeparatorSymbol)) + "\n";
		if (rules.find("$(cardinal,") != std::string::npos)
			text += "@cardinal " + plural_rules(locale, UPLURAL_TYPE_CARDINAL) + "\n";
		if (rules.find("$(ordinal,") != std::string::npos)
			text += "@ordinal " + plural_rules(locale, UPLURAL_TYPE_ORDINAL) + "\n";
		text += rules;
		if (!rules.empty() && rules.back() != '\n') text += '\n';
		count++;
	}

	if (!text_path.empty())
		std::ofstream(text_path, std::ios::binary) << text;

	uLongf size = compressBound(uLong(text.size()));
	std::vector<unsigned char> z(size);
	if (compress2(z.data(), &size, reinterpret_cast<const Bytef *>(text.data()), uLong(text.size()), 9) != Z_OK)
	{
		std::fprintf(stderr, "compression failed\n");
		return 1;
	}
	std::ofstream out(path, std::ios::binary);
	const uint32_t n = uint32_t(text.size());
	const unsigned char header[4] = { uint8_t(n), uint8_t(n >> 8), uint8_t(n >> 16), uint8_t(n >> 24) };
	out.write(reinterpret_cast<const char *>(header), 4);
	out.write(reinterpret_cast<const char *>(z.data()), std::streamsize(size));
	std::printf("%d locales, %zu bytes of rules, %lu bytes compressed (ICU %s)\n", count, text.size(),
	            (unsigned long) size, U_ICU_VERSION);
	return 0;
}

static std::vector<int64_t> reference_integers()
{
	std::set<int64_t> n;
	for (int64_t i = 0; i <= 130; i++) n.insert(i);
	for (int64_t i : std::initializer_list<int64_t>{ 140, 150, 171, 180, 190, 199, 200, 201, 202, 210, 221, 250, 280, 300, 333, 400, 481, 500, 555,
	                   600, 700, 777, 800, 880, 900, 999, 1000, 1001, 1002, 1010, 1011, 1021, 1100, 1101, 1200, 1500,
	                   1789, 1800, 1900, 1914, 1936, 1945, 1977, 1980, 1999, 2000, 2001, 2005, 2010, 2019, 2024, 2100,
	                   2222, 3000, 4000, 5000, 10000, 11000, 21000, 22000, 80000, 100000, 101000, 200000, 999999,
	                   1000000, 1000001, 2000000, 3500000, 21000000, 1000000000, 2000000000, 1000000000000 })
		n.insert(i);
	return { n.begin(), n.end() };
}

static int write_reference(const std::string &path, const std::set<std::string> &only)
{
	std::ofstream out(path, std::ios::binary);
	const auto integers = reference_integers();
	const std::vector<double> decimals = { 0.5, 2.5, 3.05, 12.75, 1.125 };
	size_t lines = 0;

	for (auto &[name, locale] : spellout_locales())
	{
		if (!only.empty() && !only.count(name)) continue;
		UErrorCode status = U_ZERO_ERROR;
		RuleBasedNumberFormat f(URBNF_SPELLOUT, locale, status);
		for (int32_t r = 0; r < f.getNumberOfRuleSetNames(); r++)
		{
			std::string set = utf8(f.getRuleSetName(r));
			if (set.rfind("%spellout", 0) != 0) continue;
			UErrorCode st = U_ZERO_ERROR;
			f.setDefaultRuleSet(f.getRuleSetName(r), st);
			for (int64_t n : integers)
			{
				UnicodeString s;
				f.format(n, s);
				out << name << '\t' << set << '\t' << n << '\t' << utf8(s) << '\n';
				lines++;
			}
			for (double d : decimals)
			{
				UnicodeString s;
				f.format(d, s);
				char buf[32];
				std::snprintf(buf, sizeof buf, "%g", d);
				out << name << '\t' << set << '\t' << buf << '\t' << utf8(s) << '\n';
				lines++;
			}
		}
	}
	std::printf("%zu reference lines\n", lines);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc >= 3 && std::string(argv[1]) == "--reference")
	{
		std::set<std::string> only(argv + 3, argv + argc);
		return write_reference(argv[2], only);
	}
	if (argc == 2 || (argc == 4 && std::string(argv[2]) == "--text"))
		return write_data(argv[1], argc == 4 ? argv[3] : "");

	std::fprintf(stderr, "usage: dump_number_rules OUT.dat [--text RULES.txt]\n"
	                     "       dump_number_rules --reference REFERENCE.tsv [LOCALE...]\n");
	return 2;
}
