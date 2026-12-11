/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 *                                                                                                                     *
 * Created: 11/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the grouping of whisper's tokens into words (group_tokens_into_words in                   *
 * phon/application/transcriber.cpp), which places the words in the pause intervals when a transcription is split at   *
 * pauses. No model is needed: the tokens are given as whisper would return them.                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <string>
#include <vector>
#include <phon/application/transcriber.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static std::string joined(const Array<TranscriptWord> &words)
{
	std::string s;
	for (auto &w : words)
	{
		if (!s.empty()) s += '|';
		s += std::string(w.text.data(), size_t(w.text.size()));
	}
	return s;
}

int main()
{
	// Words made of several tokens, punctuation attached to the previous word.
	{
		std::vector<TranscriptToken> tokens = {
			{ 0, String(" Je"), 0.0, 0.2 }, { 0, String(" suis"), 0.2, 0.4 }, { 0, String(" née"), 0.4, 0.6 },
			{ 0, String(" à"), 0.6, 0.7 }, { 0, String(" Qué"), 0.7, 0.9 }, { 0, String("bec"), 0.9, 1.1 },
			{ 0, String("."), 1.1, 1.1 }, { 0, String(" Vrai"), 1.2, 1.4 }, { 0, String(" ?"), 1.4, 1.5 },
		};
		auto words = group_tokens_into_words(tokens);
		check(joined(words) == "Je|suis|née|à|Québec.|Vrai ?", "tokens without a leading space continue the word");
		check(words.size() == 6 && words[4].start == 0.7 && words[4].end == 1.1, "a word spans the times of its tokens");
	}

	// A segment that starts with a token without a leading space (as some fine-tuned models write them) starts a
	// new word: it used to be glued to the last word of the previous segment ("euhqui").
	{
		std::vector<TranscriptToken> tokens = {
			{ 0, String(" le"), 0.0, 0.2 }, { 0, String(" truc"), 0.2, 0.5 }, { 0, String(" euh"), 0.5, 0.8 },
			{ 1, String("qui"), 1.5, 1.7 }, { 1, String(" permet"), 1.7, 2.0 },
			{ 2, String("hm"), 3.0, 3.2 }, { 3, String("puis"), 4.0, 4.2 },
		};
		auto words = group_tokens_into_words(tokens);
		check(joined(words) == "le|truc|euh|qui|permet|hm|puis", "the first token of a segment starts a new word");
		check(words.size() == 7 && words[2].end == 0.8 && words[3].start == 1.5, "the times of the two words stay apart");
	}

	// Punctuation at the start of a segment still goes with the previous word.
	{
		std::vector<TranscriptToken> tokens = { { 0, String(" Bon"), 0.0, 0.3 }, { 1, String("..."), 0.3, 0.4 },
		                                        { 1, String(" alors"), 0.5, 0.8 } };
		check(joined(group_tokens_into_words(tokens)) == "Bon...|alors", "punctuation that starts a segment ends the previous word");
	}

	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d FAILURE(S)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
