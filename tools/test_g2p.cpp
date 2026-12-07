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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of grapheme-to-phoneme conversion with espeak-ng (phon/application/g2p.hpp) and of the mapping of its *
 * phones onto the inventory of the default acoustic model (facebook/wav2vec2-xlsr-53-espeak-cv-ft). No model is       *
 * needed: its vocabulary is copied below.                                                                             *
 *                                                                                                                     *
 *     test_g2p DATA_DIR                          run the tests (DATA_DIR contains espeak-ng-data)                     *
 *     test_g2p DATA_DIR --stats LANG WORDS.txt   phonemize one word per line (or the first field of a dictionary)     *
 *                                                and report how espeak-ng's phones map onto the model's inventory     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <phon/application/g2p.hpp>
#include <phon/application/pronunciation.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

// Vocabulary of facebook/wav2vec2-xlsr-53-espeak-cv-ft (vocab.json, in token order; token 0 is the blank).
static const char *model_vocabulary = R"(
<pad> <s> </s> <unk> n s t ə l a i k d m ɛ ɾ e ɪ p o ɐ z ð f j v b ɹ ʁ ʊ iː r w ʌ u ɡ æ aɪ ʃ h ɔ ɑː 
ŋ ɚ eɪ β uː y ɑ̃ oʊ ᵻ eː θ aʊ ts oː ɔ̃ ɣ ɜ ɑ dʒ əl x ɜː ç ʒ tʃ ɔː ɑːɹ ɛ̃ ʎ ɔːɹ ʋ aː ɕ œ ø oːɹ ɲ yː 
ʔ iə i5 s. tɕ ?? nʲ ɛː œ̃ ɭ ɔø ʑ tʲ ɨ ɛɹ ts. rʲ ɪɹ ɭʲ i.5 ɔɪ q sʲ u5 ʊɹ iɜ a5 iɛ5 øː ʕ ja əɜ th ɑ5 
oɪ dʲ ə5 tɕh ts.h mʲ ɯ dʑ vʲ e̞ tʃʲ ei5 o5 onɡ5 ɑu5 iɑ5 ai5 aɪɚ kh ə1 ʐ i2 ʉ ħ t[ aɪə ʲ ju ə2 u2 oɜ 
pː iɛɜ ou5 y5 uɜ tː uo5 d[ uoɜ tsh ɑɜ ɵ i̪5 uei5 ɟ aɜ ɑɨ i.ɜ eʊ o2 ɐ̃ ä pʲ kʲ n̩ ɒ ph ɑu2 uɨ əɪ ɫ ɬ 
yɜ bʲ ɑ2 s̪ aiɜ χ ɐ̃ʊ̃ 1 ə4 yæɜ a2 ɨː t̪ iouɜ ũ onɡɜ aɨ iɛ2 ɔɨ ɑuɜ o̞ ei2 iou2 c kː y2 ɖ oe dˤ yɛɜ 
əʊ S ɡʲ onɡ2 u" eiɜ ʈ ɯᵝ iou5 dZ r̝̊ i.2 tS s^ ʝ yə5 iɑɜ uə5 pf ɨu iɑ2 ou2 ər2 fʲ ai2 r̝ uəɜ ɳ əɨ 
ua5 uɪ ɽ bː yu5 uo2 yɛ5 l̩ ɻ ərɜ ʂ i̪2 ouɜ uaɜ a. a.ː yæ5 dː r̩ ee ɪu ər5 i̪ɜ æi u: i.ː t^ o1 ɪ^ ai 
ueiɜ æː ɛɪ eə i. ɴ ie ua2 ɑ1 o4 tʃː o: ɑ: u1 N i̪1 au yæ2 u. qː yəɜ y: kʰ tʃʰ iʊ sx õ uo tʰ uai5 
bʰ u.ː uə2 ʊə d^ s̪ː yiɜ dʰ r. oe: i1 ɟː yu2 nʲʲ i̪4 uei2 tsʲ ɸ ĩ ɑ4 t̪ː eɑ u4 e: tsː ʈʰ ɡʰ ɯɯ dʒʲ 
ʂʲ X ɵː uaiɜ tɕʲ ã t^ː ẽː yɛ2 cː i.1 ɛʊ dˤdˤ dʒː i4 ɡː yi ɕʲ ɟʰ pʰ dʑʲ yuɜ ua1 ua4 æiː ɐɐ ui iou1 
ʊː a1 iou4 cʰ iɛ1 yə2 ɖʰ ẽ ʒʲ ää ər4 iːː ɪː iɑ1 ər1 œː øi ɪuː cʰcʰ əː1 iː1 ũ kʰː o̞o̞ xʲ ou1 iɛ4 
e̞e̞ y1 dzː dʲʲ dʰː ɯᵝɯᵝ lː uo1 i.4 i: yɛ5ʲ a4 
)";

static std::vector<std::string> vocabulary()
{
	std::vector<std::string> v;
	std::istringstream in(model_vocabulary);
	std::string t;
	while (in >> t) v.push_back(t);
	return v;
}

static std::string join(const std::vector<std::string> &phones, const char *sep = " ")
{
	std::string s;
	for (auto &p : phones) { if (!s.empty()) s += sep; s += p; }
	return s;
}

static void expect(const std::string &word, const std::string &lang, const std::string &expected)
{
	std::string got;
	try { got = join(g2p::phonemize(word, lang)); }
	catch (std::exception &e) { got = std::string("exception: ") + e.what(); }
	check(got == expected, lang + " " + word + " -> " + got + (got == expected ? "" : "  (expected " + expected + ")"));
}

static void test_languages()
{
	auto langs = g2p::languages();
	auto has = [&](const char *code) { return std::any_of(langs.begin(), langs.end(), [&](auto &l) { return l.code == code; }); };
	check(langs.size() > 90, "more than 90 languages (" + std::to_string(langs.size()) + ")");
	check(has("fr-fr") && has("en-us") && has("en-gb") && has("de") && has("es") && has("pt-br"), "fr-fr, en-gb, en-us, de, es, pt-br listed");
	check(g2p::language_name("fr-fr") == "French (France)", "name of fr-fr is French (France) (" + g2p::language_name("fr-fr") + ")");
	check(g2p::language_name("fr") == "French (France)" && g2p::language_name("en") == "English (Great Britain)" &&
	      g2p::language_name("EN-US") == "English (America)", "other codes: fr -> French (France), en -> English (Great Britain), EN-US");
	check(!g2p::has_language("xx-nope"), "unknown language not listed");
	bool thrown = false;
	try { g2p::phonemize("test", "xx-nope"); } catch (std::runtime_error &) { thrown = true; }
	check(g2p::has_language("fr") && g2p::has_language("en"), "has_language accepts other codes");
	check(thrown, "unknown language throws");
	check(!g2p::version().empty(), "version " + g2p::version());
}

static void test_words()
{
	expect("bonjour", "fr", "b ɔ̃ ʒ u ʁ");
	expect("chat", "fr", "ʃ a");
	expect("oiseau", "fr", "w a z o");
	expect("enfant", "fr", "ɑ̃ f ɑ̃");
	expect("Paris", "fr", "p a ʁ i");
	expect("l'homme", "fr", "l ɔ m");
	expect("cat", "en-us", "k æ t");
	expect("hello", "en-us", "h ə l oʊ");
	expect("judge", "en-us", "dʒ ʌ dʒ");
	expect("butter", "en-us", "b ʌ ɾ ɚ");
	expect("thought", "en", "θ ɔː t");

	// Language switches such as "(en)week-end(fr)" are removed, numbers are spelled out as one pronunciation.
	auto wk = g2p::phonemize("week-end", "fr");
	bool clean = !wk.empty() && std::none_of(wk.begin(), wk.end(), [](auto &p) { return p.find('(') != std::string::npos || p.find(')') != std::string::npos; });
	check(clean, "fr week-end: no language switch marks (" + join(wk) + ")");
	auto n = g2p::phonemize("123", "fr");
	check(n.size() > 6, "fr 123 spelled out (" + join(n) + ")");
	check(g2p::phonemize(",", "fr").empty(), "punctuation gives no phones");

	// No stress marks, no separators, no liaison hyphens in phones.
	auto all = g2p::phonemize(std::vector<std::string>{ "international", "photographie", "beautiful", "understand" }, "fr");
	bool marks = false;
	for (auto &w : all) for (auto &p : w)
		marks |= p.find("ˈ") != std::string::npos || p.find("ˌ") != std::string::npos || p.find('_') != std::string::npos ||
		         p.find('-') != std::string::npos || p.empty();
	check(!marks && all.size() == 4, "no stress marks, separators or empty phones");

	// In context, French liaison appears (les amis: l e z a m i).
	auto ctx = g2p::phonemize_text("les amis", "fr");
	std::string flat;
	for (auto &w : ctx) flat += join(w, "") + " ";
	check(flat.find('z') != std::string::npos, "liaison in context: " + flat);
}

static std::string context_of(const g2p::WordPhones &w)
{
	std::string s;
	for (size_t i = 0; i < w.context.size(); i++) s += w.sandhi[i] ? "(" + w.context[i] + ")" : w.context[i];
	return s;
}

static void test_context()
{
	// Single-letter words are read as letter names on their own, not in context.
	auto r = g2p::phonemize_in_context({ "il", "y", "a" }, "fr-fr");
	check(r.size() == 3 && context_of(r[1]) == "i" && r[1].isolation.empty() && context_of(r[0]) == "il" &&
	      context_of(r[2]) == "a", "fr il y a: y -> i in context, no isolated form (" +
	      (r.size() == 3 ? context_of(r[0]) + " " + context_of(r[1]) + " " + context_of(r[2]) : "") + ")");
	// Liaison: the consonant goes to the first word, marked as sandhi.
	r = g2p::phonemize_in_context({ "les", "amis" }, "fr-fr");
	check(r.size() == 2 && context_of(r[0]) == "le(z)" && context_of(r[1]) == "ami" && join(r[0].isolation, "") == "le",
	      "fr les amis: le(z) ami (" + (r.size() == 2 ? context_of(r[0]) + " " + context_of(r[1]) : "") + ")");
	// Words espeak-ng groups differently: est-ce que gives two words in its output, three here.
	r = g2p::phonemize_in_context({ "est-ce", "que", "tu", "viens" }, "fr-fr");
	bool all = r.size() == 4;
	for (auto &w : r) all = all && !w.context.empty();
	check(all, "fr est-ce que tu viens: every word has phones (" +
	      (all ? context_of(r[0]) + " " + context_of(r[1]) + " " + context_of(r[2]) + " " + context_of(r[3]) : "") + ")");
	// Reduced function words in English, letter names in Slavic languages.
	r = g2p::phonemize_in_context({ "a", "cat" }, "en-us");
	check(r.size() == 2 && context_of(r[0]) != "eɪ" && r[0].isolation.empty(),
	      "en a cat: a is not its letter name (" + (r.size() == 2 ? context_of(r[0]) : "") + ")");
	r = g2p::phonemize_in_context({ "w", "domu" }, "pl");
	check(r.size() == 2 && r[0].context.size() == 1, "pl w domu: w is one consonant (" +
	      (r.size() == 2 ? context_of(r[0]) + " " + context_of(r[1]) : "") + ")");
	r = g2p::phonemize_in_context({ "в", "доме" }, "ru");
	check(r.size() == 2 && r[0].context.size() == 1, "ru в доме: в is one consonant (" +
	      (r.size() == 2 ? context_of(r[0]) + " " + context_of(r[1]) : "") + ")");
	check(g2p::phonemize_in_context({}, "fr-fr").empty(), "no words, no phones");
}

static void test_mapping()
{
	auto vocab = vocabulary();
	check(vocab.size() == 392 && vocab[0] == "<pad>", "model vocabulary has 392 tokens");
	alignment::PhoneMapper mapper(vocab, 0);

	const std::vector<std::string> fr = { "bonjour", "chat", "oiseau", "enfant", "brun", "un", "huit", "gare", "fille",
	                                      "agneau", "peut-être", "aujourd'hui", "parking", "pneu", "jeune", "jeûne" };
	const std::vector<std::string> en = { "cat", "hello", "judge", "butter", "thought", "church", "measure", "sing",
	                                      "the", "bird", "fire", "hour", "boy", "car", "door", "poor", "near", "cure" };
	for (auto &[lang, words] : std::vector<std::pair<std::string, std::vector<std::string>>>{ { "fr", fr }, { "en-us", en }, { "en", en } })
	{
		std::vector<std::string> unknown, split;
		for (auto &w : words)
			for (auto &p : g2p::phonemize(w, lang))
			{
				std::vector<std::string> pieces;
				mapper.segment(p, pieces, &unknown);
				if (pieces.size() > 1) split.push_back(p + "=" + join(pieces, "+"));
			}
		check(unknown.empty(), lang + ": every phone maps onto the model" + (unknown.empty() ? "" : " (unknown: " + join(unknown) + ")"));
		if (!split.empty()) std::printf("    %s: split %s\n", lang.c_str(), join(split).c_str());
	}

	// Round trip through the phonetizer's output format: the joined word, read back by the aligner's phonemic mode,
	// gives the same tokens as the phones themselves.
	int same = 0, total = 0;
	std::vector<std::string> diffs;
	for (auto &[lang, words] : std::vector<std::pair<std::string, std::vector<std::string>>>{ { "fr", fr }, { "en-us", en }, { "nl", { "huis", "blauw", "leuk" } } })
		for (auto &w : words)
		{
			auto phones = g2p::phonemize(w, lang);
			std::vector<int> direct;
			for (auto &p : phones)
			{
				std::vector<std::string> pieces;
				mapper.segment(p, pieces);
				for (auto &x : pieces) for (int k : mapper.map(x)) direct.push_back(k);
			}
			std::vector<alignment::Pronunciation> v;
			std::vector<int> read;
			if (mapper.parse(alignment::join_phones(phones), v) && v.size() == 1)
				for (auto &ph : v[0]) read.insert(read.end(), ph.tokens.begin(), ph.tokens.end());
			total++;
			if (read == direct && !read.empty()) same++;
			else diffs.push_back(lang + ":" + w + "=" + alignment::join_phones(phones));
		}
	check(same == total, "phonetizer format read back as the same tokens (" + std::to_string(same) + "/" +
	      std::to_string(total) + (diffs.empty() ? "" : ", differ: " + join(diffs)) + ")");

	// Segmentation of phones the model lacks.
	std::vector<std::string> pieces, unknown;
	bool ok = mapper.segment("eɪɚ", pieces, &unknown);
	check(ok && join(pieces) == "eɪ ɚ", "segment eɪɚ -> " + join(pieces));
	pieces.clear();
	ok = mapper.segment("aɪ", pieces);
	check(ok && join(pieces) == "aɪ", "segment aɪ -> " + join(pieces));
	pieces.clear();
	ok = mapper.segment("a☃", pieces, &unknown);
	check(!ok && join(pieces) == "a" && join(unknown) == "☃", "segment a☃ -> " + join(pieces) + ", unknown " + join(unknown));
}

static void test_threads()
{
	const std::vector<std::string> words = { "bonjour", "maison", "hello", "world", "chat", "dog", "international",
	                                         "aujourd'hui", "thought", "123" };
	const std::vector<std::string> langs = { "fr", "en-us", "de" };
	std::map<std::pair<std::string, std::string>, std::vector<std::string>> reference;
	for (auto &l : langs) for (auto &w : words) reference[{ l, w }] = g2p::phonemize(w, l);

	std::atomic<int> mismatches{ 0 }, errors{ 0 }, calls{ 0 };
	std::vector<std::thread> threads;
	for (int t = 0; t < 8; t++)
	{
		threads.emplace_back([&, t]() {
			for (int i = 0; i < 150; i++)
			{
				auto &l = langs[size_t(t + i) % langs.size()];
				auto &w = words[size_t(t * 7 + i) % words.size()];
				try
				{
					if (g2p::phonemize(w, l) != reference[{ l, w }]) mismatches++;
					if (i % 25 == 0) g2p::languages();
				}
				catch (std::exception &) { errors++; }
				calls++;
			}
		});
	}
	for (auto &th : threads) th.join();
	check(calls == 1200 && mismatches == 0 && errors == 0,
	      "8 threads x 150 calls in 3 languages: same results as one thread (" + std::to_string(mismatches.load()) +
	      " mismatches, " + std::to_string(errors.load()) + " errors)");
}

// How the phones of a word list map onto the model's inventory.
static int stats(const std::string &lang, const std::string &path)
{
	std::ifstream in(path);
	if (!in) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); return 2; }
	auto vocab = vocabulary();
	alignment::PhoneMapper mapper(vocab, 0);
	std::map<std::string, std::pair<int, std::string>> phones; // phone -> count, mapping
	std::string line;
	int nwords = 0, empty = 0;
	while (std::getline(in, line))
	{
		std::istringstream ls(line);
		std::string word;
		if (!(ls >> word)) continue;
		auto ph = g2p::phonemize(word, lang);
		nwords++;
		if (ph.empty()) empty++;
		for (auto &p : ph)
		{
			auto &e = phones[p];
			if (e.first++ > 0) continue;
			std::vector<std::string> pieces, unknown;
			bool ok = mapper.segment(p, pieces, &unknown);
			auto tokens = mapper.map(p);
			std::string how;
			if (!ok) how = "UNKNOWN " + join(unknown);
			else if (pieces.size() > 1) how = "split " + join(pieces, " + ");
			else if (tokens.size() == 1 && mapper.symbol(tokens[0]) == p) how = "direct";
			else
			{
				std::vector<std::string> t;
				for (int k : tokens) t.push_back(mapper.symbol(k));
				how = "-> " + join(t, " + ");
			}
			e.second = how;
		}
	}
	std::printf("%s: %d words (%d without phones), %zu distinct phones\n", lang.c_str(), nwords, empty, phones.size());
	long total = 0, direct = 0;
	for (auto &[p, e] : phones) { total += e.first; if (e.second == "direct") direct += e.first; }
	std::printf("phone tokens mapped directly: %.2f%%\n", total ? 100.0 * double(direct) / double(total) : 0.0);
	for (auto &[p, e] : phones)
		if (e.second != "direct") std::printf("  %-8s %7d  %s\n", p.c_str(), e.first, e.second.c_str());
	return 0;
}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: test_g2p DATA_DIR [--stats LANG WORDS.txt]\n");
		return 2;
	}
	if (!g2p::set_data_directory(argv[1]))
	{
		std::fprintf(stderr, "no espeak-ng-data in %s\n", argv[1]);
		return 2;
	}
	try
	{
		if (argc == 5 && std::string(argv[2]) == "--stats")
			return stats(argv[3], argv[4]);
		test_languages();
		test_words();
		test_context();
		test_mapping();
		test_threads();
	}
	catch (std::exception &e)
	{
		std::printf("exception: %s\n", e.what());
		return 1;
	}
	std::printf(g_failures ? "\n%d test(s) FAILED\n" : "\nall tests passed\n", g_failures);
	return g_failures ? 1 : 0;
}
