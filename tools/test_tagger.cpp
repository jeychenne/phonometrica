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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the part-of-speech tagger without a model (phon/application/tagger.cpp): words -> tokens with the  *
 * rules of the French model (as tools/train_tagger.py derives them from the treebanks), lemma rules, windows, and     *
 * tag() on a small layer with a stub in place of the model. The tagger with its model is checked by                   *
 * tools/test_tagger_parity.cpp.                                                                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include <phon/application/pronunciation.hpp>
#include <phon/application/tagger.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static std::string str(const String &s) { return std::string(s.data(), size_t(s.size())); }

static std::string joined(const std::vector<std::string> &v)
{
	std::string out;
	for (auto &s : v) { if (!out.empty()) out += ' '; out += s; }
	return out;
}

// The rules of the French model (tagger.tokenizer.* in tagger-fr-camembertv2-v1-f16.gguf).
static Tagger::Rules french_rules()
{
	Tagger::Rules r;
	for (auto s : { "c'", "d'", "j'", "jusqu'", "l'", "lorsqu'", "m'", "n'", "presqu'", "puisqu'", "qu'", "quoiqu'",
	                "s'", "t'" })
		r.elisions.insert(s);
	for (auto s : { "-ce", "-ci", "-elle", "-elles", "-en", "-eux", "-il", "-ils", "-je", "-la", "-le", "-les", "-leur",
	                "-lui", "-là", "-moi", "-nous", "-on", "-t-elle", "-t-elles", "-t-en", "-t-il", "-t-ils", "-t-on",
	                "-toi", "-tu", "-vous", "-y" })
		r.enclitics.insert(s);
	r.exceptions = {
		{ "c'est-à-dire", { "c'est-à-dire" } }, { "celui-là", { "celui-là" } }, { "ceux-là", { "ceux-là" } },
		{ "grand-chose", { "grand", "-chose" } }, { "l'on", { "l'on" } }, { "là-même", { "là", "-même" } },
		{ "rendez-vous", { "rendez-vous" } }, { "celui-ci", { "celui-ci" } }, { "celle-ci", { "celle-ci" } },
		{ "ceux-ci", { "ceux-ci" } }, { "celles-ci", { "celles-ci" } }, { "celle-là", { "celle-là" } },
		{ "celles-là", { "celles-là" } },
	};
	return r;
}

int main()
{
	auto rules = french_rules();
	auto tok = [&](const std::string &w) { return joined(Tagger::tokenize(w, rules)); };
	auto expect = [&](const std::string &word, const std::string &tokens) {
		auto got = tok(word);
		check(got == tokens, word + " -> " + tokens + (got == tokens ? "" : "   (got: " + got + ")"));
	};

	// Elided forms are split after the apostrophe.
	expect("l'homme", "l' homme");
	expect("qu'il", "qu' il");
	expect("jusqu'à", "jusqu' à");
	expect("c'était", "c' était");
	expect("lorsqu'on", "lorsqu' on");
	expect("puisqu'elle", "puisqu' elle");
	expect("L'Homme", "L' Homme");
	expect("j'", "j'");                         // truncated: nothing after the apostrophe
	expect("o'takey", "o'takey");               // not an elided form
	// Enclitics are split before the hyphen.
	expect("est-ce", "est -ce");
	expect("Est-ce", "Est -ce");
	expect("a-t-il", "a -t-il");
	expect("moment-là", "moment -là");
	expect("vas-y", "vas -y");
	expect("dis-moi", "dis -moi");
	expect("dis-moi-le", "dis -moi -le");
	expect("donnerait-on", "donnerait -on");
	expect("va-t-en", "va -t-en");
	// Both, recursively.
	expect("qu'est-ce", "qu' est -ce");
	expect("n'est-ce", "n' est -ce");
	expect("s'est-il", "s' est -il");
	expect("d'aujourd'hui", "d' aujourd'hui");
	// Lexicalised forms stay whole.
	for (auto w : { "aujourd'hui", "quelqu'un", "c'est-à-dire", "C'est-à-dire", "peut-être", "là-bas", "celui-là",
	                "ceux-là", "celle-ci", "dix-huit", "grands-parents", "l'on", "rendez-vous", "arc-en-ciel",
	                "vingt-et-un", "au-dessus", "vis-à-vis" })
		expect(w, w);
	// Exceptions with a split of their own.
	expect("grand-chose", "grand -chose");
	expect("là-même", "là -même");
	// Contractions stay whole (their labels are joint labels of the model).
	for (auto w : { "du", "au", "aux", "des", "auquel" })
		expect(w, w);
	// Truncated words are tagged as they come.
	expect("c'e~", "c' e~");

	// English: hyphenated words are split after the hyphens, except after some prefixes and in words with digits.
	{
		Tagger::Rules en;
		en.split_hyphens = true;
		en.prefixes = { "co-", "e-" };
		en.exceptions = { { "t-shirt", { "t-shirt" } } };
		auto english = [&](const std::string &word, const std::string &tokens) {
			auto got = joined(Tagger::tokenize(word, en));
			check(got == tokens, "English: " + word + " -> " + tokens + (got == tokens ? "" : "   (got: " + got + ")"));
		};
		english("twenty-five", "twenty- five");
		english("Mother-in-law", "Mother- in- law");
		english("Co-worker", "Co-worker");
		english("co-worker-like", "co-worker- like");
		english("T-shirt", "T-shirt");
		english("555-1234", "555-1234");
		english("th-", "th-");
		english("-ish", "-ish");
		english("a--b", "a- -b");
		english("don't", "don't");
		english("it's", "it's");
	}

	// Words come from PronunciationDictionary::words(): punctuation is dropped, the typographic apostrophe becomes
	// ASCII, and a colon separates words.
	{
		std::vector<std::string> tokens;
		for (auto &w : alignment::PronunciationDictionary::words("L’homme, euh: qu'est-ce qu'il a dit-il ?"))
			for (auto &t : Tagger::tokenize(w, rules)) tokens.push_back(t);
		check(joined(tokens) == "L' homme euh qu' est -ce qu' il a dit -il", "words then tokens: " + joined(tokens));
	}

	// Lemma rules.
	check(Tagger::apply_lemma_rule("L2:moi", "Je") == "moi", "lemma rule L2:moi on Je");
	check(Tagger::apply_lemma_rule("K0:", "Grenoble") == "Grenoble", "lemma rule K0: on Grenoble");
	check(Tagger::apply_lemma_rule("L0:", "Grenoble") == "grenoble", "lemma rule L0: on Grenoble");
	check(Tagger::apply_lemma_rule("L1:e+le", "du") == "de+le", "lemma rule L1:e+le on du");
	check(Tagger::apply_lemma_rule("L1:e", "La") == "le", "lemma rule L1:e on La");
	check(Tagger::apply_lemma_rule("L1:er", "Mangé") == "manger", "lemma rule L1:er on Mangé (2-byte character)");
	check(Tagger::apply_lemma_rule("K5:x", "ab") == "x", "lemma rule removing more characters than the form has");
	check(Tagger::apply_lemma_rule("bogus", "ab") == "ab", "invalid lemma rule leaves the form");
	check(Tagger::join({ "DET", "NOUN" }) == "DET+NOUN" && Tagger::join({ "ADP+DET" }) == "ADP+DET", "join labels");

	// Lexicon: the lemma of a training form comes from its most frequent rule (entries as in the French model).
	{
		std::vector<std::string> model_rules = { "K0:", "L0:", "L1:", "L4:être", "L1:vre", "L6:être" };
		auto lexicon = Tagger::parse_lexicon({ "sommes\tAUX\tL6:être\t4", "faudrait\tVERB\tL6:lloir\t2",
		                                       "suivez\tVERB\tL2:re\t1", "nouvelle\tADJ\tL3:au\t3",
		                                       "suis\tVERB\tL4:être\t6\tL1:vre\t1", "amie\tNOUN\tL0:\t4\tL1:\t4",
		                                       "malformed\tNOUN\tL0:", "du\tADP+DET\tL1:e+le\t50" }, model_rules);
		check(lexicon.size() == 7, "lexicon: 7 entries, the malformed line skipped");
		check(lexicon.at("suis\tVERB")[1].index == 4 && lexicon.at("suivez\tVERB")[0].index == -1,
		      "lexicon: rules indexed in the model's rules, -1 for unknown ones");
		Tagger tagger;
		tagger.set_lexicon(lexicon);
		auto lemma = [&](const char *form, const char *upos, const char *predicted, std::function<float(int)> score = {}) {
			return Tagger::apply_lemma_rule(tagger.lemma_rule(form, upos, predicted, score), form);
		};
		check(lemma("sommes", "AUX", "L2:") == "être", "lexicon: sommes/AUX -> être, not the predicted soêtre");
		check(lemma("faudrait", "VERB", "L4:voir") == "falloir", "lexicon: faudrait/VERB -> falloir");
		check(lemma("suivez", "VERB", "L2:er") == "suivre", "lexicon: suivez/VERB -> suivre (a rule the model lacks)");
		check(lemma("nouvelle", "ADJ", "L1:") == "nouveau", "lexicon: nouvelle/ADJ -> nouveau");
		check(lemma("Sommes", "AUX", "K0:") == "être", "lexicon: the form is looked up in lower case");
		check(lemma("du", "ADP+DET", "K0:") == "de+le", "lexicon: joint labels");
		check(lemma("suis", "VERB", "L1:vre", [](int r) { return r == 4 ? 10.f : 0.f; }) == "être",
		      "lexicon: the most frequent rule wins over a higher score");
		check(lemma("amie", "NOUN", "K0:", [](int r) { return r == 2 ? 1.f : 0.f; }) == "ami" &&
		      lemma("amie", "NOUN", "K0:", [](int r) { return r == 1 ? 1.f : 0.f; }) == "amie",
		      "lexicon: the score breaks ties");
		check(lemma("sommes", "VERB", "L2:er") == "sommer", "lexicon: another UPOS takes the predicted rule");
		check(lemma("prenez", "VERB", "L2:dre") == "prendre", "lexicon: an unknown form takes the predicted rule");

		// Fallback lexicon (written French): only for pairs the lexicon lacks, before the predicted rule.
		tagger.set_fallback_lexicon(Tagger::parse_lexicon({ "suiviez\tVERB\tL4:vre\t2", "preniez\tVERB\tL3:dre\t3",
		                                                    "avions\tVERB\tL4:oir\t9", "gentilles\tADJ\tL3:\t5",
		                                                    "sommes\tAUX\tL6:sommer\t1", "nouvelles\tADJ\tL4:au\t2\tL1:\t2" },
		                                                  model_rules));
		check(lemma("suiviez", "VERB", "L2:er") == "suivre", "fallback: suiviez/VERB -> suivre");
		check(lemma("Preniez", "VERB", "L2:re") == "prendre", "fallback: Preniez/VERB -> prendre (lower case)");
		check(lemma("avions", "VERB", "L3:oir") == "avoir", "fallback: avions/VERB -> avoir");
		check(lemma("gentilles", "ADJ", "L2:") == "gentil", "fallback: gentilles/ADJ -> gentil");
		check(lemma("sommes", "AUX", "L2:") == "être", "fallback: the lexicon comes first");
		check(lemma("avions", "NOUN", "L1:") == "avion", "fallback: another UPOS takes the predicted rule");
		check(lemma("nouvelles", "ADJ", "K0:", [](int r) { return r == 2 ? 1.f : 0.f; }) == "nouvelle",
		      "fallback: the score breaks ties");
		Tagger only_fallback;
		only_fallback.set_fallback_lexicon(tagger.fallback_lexicon());
		check(Tagger::apply_lemma_rule(only_fallback.lemma_rule("avions", "VERB", "L1:"), "avions") == "avoir",
		      "fallback without a lexicon");
	}

	// Windows: 96 tokens every 64; a token is labelled by the window where it is furthest from the edges.
	{
		std::vector<int> ones(200, 1);
		auto w = Tagger::windows(ones, 96, 64, 256);
		check(w.size() == 3 && w[0].begin == 0 && w[0].end == 96 && w[1].begin == 64 && w[1].end == 160 &&
		      w[2].begin == 128 && w[2].end == 200, "windows of 96 tokens every 64");
		auto o = Tagger::owners(200, w);
		check(o[0] == 0 && o[79] == 0 && o[80] == 1 && o[143] == 1 && o[144] == 2 && o[199] == 2, "owners of tokens");
		std::vector<int> tens(96, 10);
		auto c = Tagger::windows(tens, 96, 64, 256);
		bool fits = true;
		size_t covered = 0;
		for (auto &x : c) { fits = fits && (x.end - x.begin) * 10 + 2 <= 256; covered += x.end - x.begin; }
		check(c.size() == 4 && fits && covered == 96, "windows over 256 subwords are cut, no token is lost");
		auto one = Tagger::windows(std::vector<int>{ 300 }, 96, 64, 256);
		check(one.size() == 1 && one[0].begin == 0 && one[0].end == 1, "a single long token keeps its window");
		check(Tagger::windows({}, 96, 64, 256).empty(), "no window for no token");
	}

	// tag() with a stub in place of the model: each token is labelled by its position in the stream.
	{
		Tagger tagger;
		tagger.set_rules(rules);
		std::vector<std::string> seen;
		tagger.set_labeler([&](const std::vector<std::string> &tokens) {
			seen = tokens;
			std::vector<Tagger::Labels> out;
			for (size_t i = 0; i < tokens.size(); i++)
				out.push_back({ "T" + std::to_string(i), "lemma" + std::to_string(i), i == 1 ? "_" : "F=" + std::to_string(i) });
			return out;
		});
		Layer source("ortho", false);
		source.add_interval(0.0, 1.0, "");
		source.add_interval(1.0, 2.0, "L'homme, est-ce du pain ?");
		source.add_interval(2.0, 2.5, "  ");
		source.add_interval(2.5, 3.0, "...");
		source.add_interval(3.0, 4.0, "aujourd'hui");
		Tagger::Options opts;
		opts.features = true;
		auto result = tagger.tag(source, opts);
		check(joined(seen) == "L' homme est -ce du pain aujourd'hui", "stream of tokens: " + joined(seen));
		check(result.words == 5, "words tagged: " + std::to_string(result.words));
		check(result.layers.size() == 3 && str(result.layers[0].label) == "pos" && str(result.layers[1].label) == "lemma" &&
		      str(result.layers[2].label) == "morph", "layers pos, lemma, morph");
		if (result.layers.size() == 3)
		{
			auto &pos = result.layers[0];
			bool same = pos.events.size() == source.events.size();
			for (intptr_t i = 0; same && i < pos.events.size(); i++)
				same = pos.events[i].start == source.events[i].start && pos.events[i].end == source.events[i].end;
			check(same && !pos.has_instants, "same events as the source");
			check(str(pos.events[0].text).empty() && str(pos.events[2].text).empty() && str(pos.events[3].text).empty(),
			      "empty events and events without words have empty labels");
			check(str(pos.events[1].text) == "T0+T1 T2+T3 T4 T5", "labels of words: " + str(pos.events[1].text));
			check(str(pos.events[4].text) == "T6", "labels across events: " + str(pos.events[4].text));
			check(str(result.layers[1].events[1].text) == "lemma0+lemma1 lemma2+lemma3 lemma4 lemma5",
			      "lemmas: " + str(result.layers[1].events[1].text));
			check(str(result.layers[2].events[1].text) == "F=0+_ F=2+F=3 F=4 F=5",
			      "features: " + str(result.layers[2].events[1].text));
		}
		opts.pos = opts.lemma = false;
		opts.features = false;
		bool threw = false;
		try { tagger.tag(source, opts); } catch (std::exception &) { threw = true; }
		check(threw, "nothing asked: error");
		Layer instants("points", true);
		instants.add_instant(1.0, "bonjour");
		threw = false;
		opts.pos = true;
		try { tagger.tag(instants, opts); } catch (std::exception &) { threw = true; }
		check(threw, "instant layer: error");
	}

	std::printf("%s\n", g_failures ? "SOME TESTS FAILED" : "all tests passed");
	return g_failures ? 1 : 0;
}
