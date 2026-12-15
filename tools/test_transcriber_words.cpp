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
 * pauses. No model is needed: the tokens are given as whisper would return them. Also the placement of words in      *
 * speech regions or speaker turns (place_words), speech/silence layers with touching regions                          *
 * (SpeechDetector::make_layer) and the transcription layers of several speakers (make_speaker_layers).                *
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

	// Words placed in touching spans (speaker turns): the span containing the midpoint, a boundary belonging to the
	// span that starts there, the end of the last span included, and words outside every span to the nearest one.
	{
		Array<TranscriptWord> words;
		words.append(TranscriptWord{ 0.0, 0.4, String("a") });    // mid 0.2: first span
		words.append(TranscriptWord{ 0.8, 1.2, String("b") });    // mid 1.0: on the boundary, second span
		words.append(TranscriptWord{ 1.5, 2.1, String("c") });    // mid 1.8: second span
		words.append(TranscriptWord{ 2.9, 3.1, String("d") });    // mid 3.0: end of the last span
		words.append(TranscriptWord{ 2.0, 2.4, String("e") });    // mid 2.2: in the pause, nearer the second span
		words.append(TranscriptWord{ 4.0, 5.0, String("f") });    // mid 4.5: after every span
		std::vector<SpeechDetector::Region> spans = { { 0.1, 1.0 }, { 1.0, 2.0 }, { 2.5, 3.0 } };
		auto texts = place_words(words, spans);
		check(texts.size() == 3 && texts[0] == "a" && texts[1] == "b c e" && texts[2] == "d f",
		      "words go to the span of their midpoint (touching spans), or to the nearest span");
		check(place_words(words, {}).empty(), "no span, no text");
	}

	// Speech/silence layer with touching regions: no empty interval between them.
	{
		std::vector<SpeechDetector::Region> regions = { { 0.5, 1.0 }, { 1.0, 2.0 }, { 3.0, 4.0 } };
		auto layer = SpeechDetector::make_layer(regions, 5.0, String("x"), String("s"), String("p"));
		bool ok = layer.events.size() == 6;
		const double bounds[] = { 0.0, 0.5, 1.0, 2.0, 3.0, 4.0, 5.0 };
		for (intptr_t i = 0; ok && i < 6; i++)
			ok = layer.events[i].start == bounds[i] && layer.events[i].end == bounds[i + 1];
		check(ok && layer.events[1].text == "s" && layer.events[2].text == "s" && layer.events[3].text == "p",
		      "touching regions give touching intervals, silences in between");
	}

	// Layers of 3 speakers: one interval per turn of the speaker, empty intervals for the turns of the others, the
	// silence label between regions; speakers renumbered by decreasing speech time, ties by first appearance.
	{
		// Region [0.5, 4]: speaker 0 for 0.5 s, speaker 1 for 3 s. Region [5, 7]: speaker 2 for 1 s, then speaker 0
		// for 1 s. Speech times: 0 -> 1.5 s, 1 -> 3 s, 2 -> 1 s, so the order is 1, 0, 2.
		std::vector<SpeakerTurn> turns = { { 0.5, 1, 0 }, { 1, 4, 1 }, { 5, 6, 2 }, { 6, 7, 0 } };
		Array<String> texts;
		texts.append(String("un")); texts.append(String("deux trois")); texts.append(String("quatre"));
		texts.append(String("cinq"));
		std::vector<double> speech;
		auto layers = make_speaker_layers(turns, 3, texts, 8.0, String("transcription"), String("Speaker "),
		                                  String("_"), &speech);
		check(layers.size() == 3 && layers[0].label == "transcription - Speaker 1" &&
		      layers[2].label == "transcription - Speaker 3", "one layer per speaker, named after the stem");
		check(speech == std::vector<double>({ 3.0, 1.5, 1.0 }), "speakers ordered by decreasing speech time");
		bool tiles = true;
		for (auto &l : layers)
		{
			tiles = tiles && l.events.size() == 7 && l.events[0].start == 0 && l.events.last().end == 8.0;
			for (intptr_t i = 1; tiles && i < l.events.size(); i++)
				tiles = l.events[i].start == l.events[i - 1].end;
		}
		check(tiles, "every layer tiles the sound, with the same boundaries");
		auto text_of = [](const Layer &l) {
			std::string s;
			for (auto &e : l.events) { s += std::string(e.text.data(), size_t(e.text.size())); s += '|'; }
			return s;
		};
		check(text_of(layers[0]) == "_||deux trois|_|||_|", "speaker 1 (most speech): its turn, the others empty");
		check(text_of(layers[1]) == "_|un||_||cinq|_|", "speaker 2: two turns, separated by a pause, stay two intervals");
		check(text_of(layers[2]) == "_|||_|quatre||_|", "speaker 3 (least speech)");

		std::vector<SpeakerTurn> tie = { { 0, 1, 0 }, { 1, 2, 1 } };
		Array<String> t2; t2.append(String("a")); t2.append(String("b"));
		auto tied = make_speaker_layers(tie, 2, t2, 2.0, String("t"), String("S"), String(), &speech);
		check(text_of(tied[0]) == "a||" && tied[1].label == "t - S2", "equal speech time: order of first appearance");
		auto silent = make_speaker_layers(tie, 3, t2, 2.0, String("t"), String("S"), String(), &speech);
		check(silent.size() == 3 && speech[2] == 0 && text_of(silent[2]) == "||",
		      "a speaker without a turn gets a layer without text");
	}

	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d FAILURE(S)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
