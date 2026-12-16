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
 * Purpose: headless test of the filter that stops whisper from writing symbols and most punctuation                   *
 * (phon/application/symbol_filter.cpp), on a small byte-level vocabulary with fragments of UTF-8 characters.          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <phon/application/symbol_filter.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

// Token ids of the test vocabulary.
enum Token
{
	Cinq, VingtCinq, Five, TwentyFive, Euro, SpaceEuro, Percent, Hyphen, Apostrophe, Dot, LAccent, Pound, Degree,
	Lead2,      // "\xC2": first byte of U+0080..U+00BF ("£", "©", "«", no-break space...)
	PoundTail,  // "\xA3": completes "£"
	CopyTail,   // "\xA9": completes "©"
	GuilTail,   // "\xAB": completes "«"
	Lead3,      // "\xE2"
	Middle,     // "\x82"
	EuroTail,   // "\xAC": completes "€" after "\xE2\x82"
	EuroEnd,    // "\x82\xAC": completes "€" after "\xE2"
	DashEnd,    // "\x80\x93": completes "–" after "\xE2"
	EAcuteLead, // "\xC3"
	EAcuteTail, // "\xA9": completes "é" after "\xC3" (same bytes as CopyTail)
	A5,         // "a5": a whole token with a digit in it
	Comma, SpaceQuestion, Ellipsis, Dots, Exclamation, SpaceHyphen, SpaceDash, Semicolon, SpaceHomme, Homme,
	HyphenEtre, ApostropheS, Er, IdeoStop, Count
};

static std::vector<std::string> vocabulary()
{
	std::vector<std::string> v(Count);
	v[Cinq] = " cinq";
	v[VingtCinq] = " vingt-cinq";
	v[Five] = "5";
	v[TwentyFive] = " 25";
	v[Euro] = "\xE2\x82\xAC";
	v[SpaceEuro] = " \xE2\x82\xAC";
	v[Percent] = " %";
	v[Hyphen] = "-";
	v[Apostrophe] = "'";
	v[Dot] = ".";
	v[LAccent] = " l\xC3\xA0";
	v[Pound] = " \xC2\xA3";
	v[Degree] = "\xC2\xB0";
	v[Lead2] = "\xC2";
	v[PoundTail] = "\xA3";
	v[CopyTail] = "\xA9";
	v[GuilTail] = "\xAB";
	v[Lead3] = "\xE2";
	v[Middle] = "\x82";
	v[EuroTail] = "\xAC";
	v[EuroEnd] = "\x82\xAC";
	v[DashEnd] = "\x80\x93";
	v[EAcuteLead] = "\xC3";
	v[EAcuteTail] = "\xA9";
	v[A5] = "a5";
	v[Comma] = ",";
	v[SpaceQuestion] = " ?";
	v[Ellipsis] = "...";
	v[Dots] = "..";
	v[Exclamation] = "!";
	v[SpaceHyphen] = " -";
	v[SpaceDash] = " \xE2\x80\x93";
	v[Semicolon] = ";";
	v[SpaceHomme] = " homme";
	v[Homme] = "homme";
	v[HyphenEtre] = "-\xC3\xAAtre";
	v[ApostropheS] = "'s";
	v[Er] = " \xE4\xBA\x8C";  // Chinese "two", a letter
	v[IdeoStop] = "\xE3\x80\x82";
	return v;
}

static void test_characters(const SymbolFilter &f)
{
	check(!f.has_blocked_char("5") && !f.has_blocked_char(" 1990"), "ASCII digits are not blocked");
	check(!f.has_blocked_char("\xD9\xA3"), "Arabic-Indic digit three is not blocked");
	check(f.has_blocked_char("\xC2\xBD") && f.has_blocked_char("\xC2\xB2"), "1/2 and superscript 2 are blocked");
	check(f.has_blocked_char("\xE2\x85\xAB"), "Roman numeral twelve (U+216B) is blocked");
	check(f.has_blocked_char("\xE2\x82\xAC") && f.has_blocked_char("$") && f.has_blocked_char("\xC2\xA3") &&
	      f.has_blocked_char("\xC2\xA5") && f.has_blocked_char("\xE2\x82\xB9"), "currency symbols are blocked");
	check(f.has_blocked_char("%") && f.has_blocked_char("\xE2\x80\xB0"), "percent and per mille are blocked");
	check(f.has_blocked_char("\xC2\xB0") && f.has_blocked_char("\xE2\x99\xAA") && f.has_blocked_char("+") &&
	      f.has_blocked_char("="), "degree, musical note, plus and equals are blocked");
	check(f.has_blocked_char("#") && f.has_blocked_char("&") && f.has_blocked_char("@") && f.has_blocked_char("/") &&
	      f.has_blocked_char("*") && f.has_blocked_char("\\") && f.has_blocked_char("_") &&
	      f.has_blocked_char("\xC2\xA7"), "# & @ / * \\ _ and the section sign are blocked");

	check(!f.has_blocked_char(" vingt-cinq") && !f.has_blocked_char(" l'homme") && !f.has_blocked_char(".") &&
	      !f.has_blocked_char(",") && !f.has_blocked_char(" ?") && !f.has_blocked_char(";"),
	      "words, hyphens, apostrophes, commas, full stops, question marks and semicolons are not blocked");
	check(!f.has_blocked_char("\xC3\xA9t\xC3\xA9") && !f.has_blocked_char("\xE2\x80\x99") &&
	      !f.has_blocked_char("col\xC2\xB7legi"), "accented letters, curly apostrophe and middle dot pass");
	check(!f.has_blocked_char("\xE3\x80\x82") && !f.has_blocked_char("\xE3\x80\x81") &&
	      !f.has_blocked_char("\xEF\xBC\x9F") && !f.has_blocked_char("\xD8\x9F") &&
	      !f.has_blocked_char("\xE0\xA5\xA4"), "ideographic, fullwidth, Arabic and Devanagari stops pass");
	check(f.has_blocked_char("!") && f.has_blocked_char(":") && f.has_blocked_char("\"") &&
	      f.has_blocked_char("(") && f.has_blocked_char("]") && f.has_blocked_char("\xC2\xBF"),
	      "exclamation mark, colon, quotes, brackets and inverted question mark are blocked");
	check(f.has_blocked_char("\xC2\xAB") && f.has_blocked_char("\xC2\xBB") && f.has_blocked_char("\xE2\x80\xA6") &&
	      f.has_blocked_char("\xE2\x80\x93") && f.has_blocked_char("\xE2\x80\x94"),
	      "guillemets, ellipsis, en dash and em dash are blocked");
	check(!f.has_blocked_char("\xE4\xBA\x8C\xE5\x8D\x81"), "Chinese numerals are words (letters), not blocked");
	check(!f.has_blocked_char("\xC2") && !f.has_blocked_char("\xA3") && !f.has_blocked_char("\xE2\x82"),
	      "fragments of a character are not blocked on their own");
	check(f.has_blocked_char("\xFF" "%") && !f.has_blocked_char("\xFF" "a"), "invalid bytes are skipped");
}

static void test_tokens(SymbolFilter &f)
{
	using Ids = std::vector<int>;
	const Ids none;

	check(!f.blocks(none, Five) && !f.blocks(none, TwentyFive) && !f.blocks(none, A5),
	      "tokens with a digit are not blocked");
	check(f.blocks(none, Euro) && f.blocks(none, SpaceEuro) && f.blocks(none, Percent) && f.blocks(none, Pound) &&
	      f.blocks(none, Degree), "tokens of currency symbols, percent and degree are blocked");
	check(!f.blocks(none, Cinq) && !f.blocks(none, VingtCinq) && !f.blocks(none, LAccent) && !f.blocks(none, Homme),
	      "word tokens are not blocked");
	check(f.blocks(none, Ellipsis) && f.blocks(none, Dots) && f.blocks(none, Exclamation) &&
	      f.blocks(none, SpaceHyphen) && f.blocks(none, SpaceDash), "\"...\", \"..\", \"!\", \" -\" and \" \u2013\" are blocked");
	check(f.blocked_count() == 10, "10 whole tokens are blocked in the test vocabulary");

	check(f.blocks(Ids{ Cinq, Lead2 }, PoundTail), "\"\\xA3\" after \"\\xC2\" (pound sign) is blocked");
	check(f.blocks(Ids{ Lead2 }, CopyTail), "\"\\xA9\" after \"\\xC2\" (copyright sign) is blocked");
	check(f.blocks(Ids{ Lead2 }, GuilTail), "\"\\xAB\" after \"\\xC2\" (guillemet) is blocked");
	check(!f.blocks(Ids{ EAcuteLead }, EAcuteTail), "\"\\xA9\" after \"\\xC3\" (e acute) is not blocked");
	check(!f.blocks(none, PoundTail) && !f.blocks(Ids{ Cinq }, PoundTail), "a stray continuation byte is not blocked");
	check(f.blocks(Ids{ Lead3, Middle }, EuroTail), "euro sign over three tokens is blocked");
	check(f.blocks(Ids{ Lead3 }, EuroEnd), "euro sign over two tokens is blocked");
	check(f.blocks(Ids{ Lead3 }, DashEnd), "en dash over two tokens is blocked");
	check(f.blocks(Ids{ Lead2, 1000000, -1 }, PoundTail), "timestamps and other ids outside the vocabulary are skipped");
	check(!f.blocks(Ids{ Lead2, PoundTail }, PoundTail), "nothing is pending after a complete character");

	// Punctuation in context.
	const Ids cinq{ Cinq }, dot{ Dot }, question{ Cinq, SpaceQuestion }, hyphen{ Cinq, Hyphen };
	check(!f.blocks(cinq, Hyphen) && !f.blocks(hyphen, Homme) && !f.blocks(cinq, HyphenEtre),
	      "a hyphen between two letters is allowed (\"peut-\u00eatre\")");
	check(f.blocks(none, Hyphen) && f.blocks(dot, Hyphen) && f.blocks(Ids{ Cinq, Comma }, HyphenEtre),
	      "a hyphen at the start or after punctuation is blocked");
	check(f.blocks(hyphen, SpaceHomme) && f.blocks(hyphen, Dot) && f.blocks(hyphen, Hyphen) &&
	      f.blocks(hyphen, TwentyFive), "after a hyphen, only a letter can follow");
	check(!f.blocks(cinq, Apostrophe) && !f.blocks(cinq, ApostropheS), "an apostrophe after a letter is allowed");
	check(f.blocks(none, Apostrophe) && f.blocks(dot, ApostropheS) && f.blocks(Ids{ SpaceHomme, SpaceQuestion }, Apostrophe),
	      "an apostrophe at the start or after punctuation is blocked");
	check(!f.blocks(cinq, Dot) && !f.blocks(cinq, Comma) && !f.blocks(cinq, SpaceQuestion),
	      "comma, full stop and question mark after a word are allowed");
	check(!f.blocks(Ids{ TwentyFive }, Dot) && !f.blocks(Ids{ Five }, Comma), "a decimal point after a digit is allowed");
	check(f.blocks(dot, Dot) && f.blocks(question, Dot) && f.blocks(Ids{ Cinq, Comma }, SpaceQuestion) &&
	      f.blocks(Ids{ Cinq, Dot, 1000000 }, Comma), "no stop after another one (\"..\", \"?.\", \", ?\")");
	check(f.blocks(none, Dot) && f.blocks(none, SpaceQuestion) && f.blocks(hyphen, Comma),
	      "no stop at the start of the window or after a hyphen");
	check(!f.blocks(Ids{ Er }, IdeoStop) && f.blocks(Ids{ Er, IdeoStop }, IdeoStop), "ideographic full stop after a word only");
	check(f.blocks(cinq, Semicolon), "a semicolon is blocked");
	f.set_greek(true);
	check(!f.blocks(cinq, Semicolon) && f.blocks(dot, Semicolon) && f.blocks(Ids{ Cinq, Semicolon }, Dot),
	      "in Greek, the semicolon is a question mark");
	f.set_greek(false);

	// apply() must block exactly the tokens that blocks() reports, for every context.
	const std::vector<Ids> contexts = { none, Ids{ Cinq }, Ids{ Lead2 }, Ids{ EAcuteLead }, Ids{ Lead3 },
	                                    Ids{ Lead3, Middle }, Ids{ Cinq, Lead2, 1000000 }, dot, question, hyphen,
	                                    Ids{ Cinq, Comma, 1000000 }, Ids{ Er, IdeoStop }, Ids{ TwentyFive } };
	bool same = true;
	for (int round = 0; round < 4; round++)  // rounds 2 and 4 use the cached fragments, 3 and 4 are in Greek
	{
		f.set_greek(round >= 2);
		for (const auto &previous : contexts)
		{
			std::vector<float> logits(Count, 1.0f);
			f.apply(previous, logits.data());
			for (int id = 0; id < Count; id++)
				same = same && (std::isinf(logits[size_t(id)]) == f.blocks(previous, id));
		}
	}
	f.set_greek(false);
	check(same, "apply() blocks exactly the tokens that blocks() reports, before and after caching");
}

int main()
{
	SymbolFilter filter(vocabulary());
	test_characters(filter);
	test_tokens(filter);
	std::printf("\n%s\n", g_failures == 0 ? "symbol filter: all tests passed" : "symbol filter: SOME TESTS FAILED");
	return g_failures == 0 ? 0 : 1;
}
