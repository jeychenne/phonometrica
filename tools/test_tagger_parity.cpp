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
 * Purpose: check the C++ part-of-speech tagger (Tagger, TextEncoder) against the treebanks and against PyTorch.       *
 *                                                                                                                     *
 *     test_tagger_parity MODEL.gguf TESTDIR [REFDIR]                                                                  *
 *                                                                                                                     *
 * TESTDIR is written by tools/train_tagger.py --write-tests, REFDIR by tools/tagger_reference.py. Prints:             *
 *   1. tokenisation round trip: for every sentence of roundtrip.tsv, the words of its text (PronunciationDictionary:: *
 *      words()) split by Tagger::tokenize() against the treebank's tokens; the differences are listed;               *
 *   2. WordPiece: the ids of TextEncoder::subwords() against Hugging Face's for every line of wordpiece.tsv;          *
 *   3. with REFDIR: the labels and scores of the C++ model against PyTorch's on the same token streams;              *
 *   4. end to end, for every evaluation set in TESTDIR (rhap_test.tsv...): words from the sentences' text, tokenised  *
 *      and tagged in C++, against the treebank (a gold token whose sentence is tokenised differently counts as an    *
 *      error unless it is matched by a longest common subsequence).                                                   *
 * Returns 1 if the round trip is below 99.5 %, a WordPiece id differs or fewer than 99.9 % of labels agree.          *
 * Not run by ctest: it needs the model and the test files.                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <phon/application/pronunciation.hpp>
#include <phon/application/tagger.hpp>
#include <phon/application/text_encoder.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

static std::vector<std::string> split(const std::string &s, char sep)
{
	std::vector<std::string> out;
	size_t pos = 0;
	while (true)
	{
		auto i = s.find(sep, pos);
		out.push_back(s.substr(pos, i == std::string::npos ? std::string::npos : i - pos));
		if (i == std::string::npos) break;
		pos = i + 1;
	}
	return out;
}

static std::string joined(const std::vector<std::string> &v, const char *sep = " ")
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++) { if (i) out += sep; out += v[i]; }
	return out;
}

static void append_cp(std::string &out, uint32_t cp)
{
	if (cp < 0x80) out += char(cp);
	else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
	else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
	else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
}

// Python's "unicode_escape" encoding, decoded.
static std::string unescape(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++)
	{
		if (s[i] != '\\' || i + 1 == s.size()) { out += s[i]; continue; }
		char c = s[++i];
		int digits = c == 'x' ? 2 : c == 'u' ? 4 : c == 'U' ? 8 : 0;
		if (digits)
		{
			append_cp(out, uint32_t(std::stoul(s.substr(i + 1, size_t(digits)), nullptr, 16)));
			i += size_t(digits);
		}
		else if (c == 'n') out += '\n';
		else if (c == 't') out += '\t';
		else if (c == 'r') out += '\r';
		else out += c;
	}
	return out;
}

// Longest common subsequence of two token lists: number of pairs, and for each item of b, the index in a or -1.
static std::vector<long> align(const std::vector<std::string> &a, const std::vector<std::string> &b)
{
	const size_t n = a.size(), m = b.size();
	std::vector<std::vector<int>> d(n + 1, std::vector<int>(m + 1, 0));
	for (size_t i = n; i-- > 0;)
		for (size_t j = m; j-- > 0;)
			d[i][j] = a[i] == b[j] ? d[i + 1][j + 1] + 1 : std::max(d[i + 1][j], d[i][j + 1]);
	std::vector<long> out(m, -1);
	size_t i = 0, j = 0;
	while (i < n && j < m)
	{
		if (a[i] == b[j]) { out[j] = long(i); i++; j++; }
		else if (d[i + 1][j] >= d[i][j + 1]) i++;
		else j++;
	}
	return out;
}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: test_tagger_parity MODEL.gguf TESTDIR [REFDIR]\n");
		return 2;
	}
	const fs::path testdir = argv[2];
	Tagger tagger;
	Tagger::Options opts;
	opts.model_path = argv[1];
	auto t0 = std::chrono::steady_clock::now();
	tagger.prepare(opts);
	auto t1 = std::chrono::steady_clock::now();
	auto *enc = tagger.encoder();
	std::printf("model: %s, weights %s, %zu UPOS, %zu feature and %zu lemma labels, loaded in %.2f s\n",
	            enc->name().c_str(), enc->weight_type().c_str(), tagger.upos_labels().size(),
	            tagger.feature_labels().size(), tagger.lemma_rules().size(), std::chrono::duration<double>(t1 - t0).count());
	bool ok = true;

	// 1. Tokenisation round trip.
	{
		std::ifstream in(testdir / "roundtrip.tsv");
		std::string line;
		long total = 0, same = 0;
		std::vector<std::string> diffs;
		while (std::getline(in, line))
		{
			auto f = split(line, '\t');
			if (f.size() < 3) continue;
			total++;
			std::vector<std::string> got;
			for (auto &w : alignment::PronunciationDictionary::words(f[1]))
				for (auto &t : tagger.tokenize(w)) got.push_back(t);
			auto gold = f[2].empty() ? std::vector<std::string>() : split(f[2], ' ');
			if (got == gold) { same++; continue; }
			// Show only the differing stretch.
			size_t a = 0;
			while (a < got.size() && a < gold.size() && got[a] == gold[a]) a++;
			size_t bg = got.size(), bo = gold.size();
			while (bg > a && bo > a && got[bg - 1] == gold[bo - 1]) { bg--; bo--; }
			std::vector<std::string> x(got.begin() + long(a), got.begin() + long(bg)), y(gold.begin() + long(a), gold.begin() + long(bo));
			diffs.push_back(f[0] + ": " + (x.empty() ? "(nothing)" : joined(x)) + " -> " + (y.empty() ? "(nothing)" : joined(y)));
		}
		double rate = 100.0 * double(same) / double(std::max(1L, total));
		std::printf("\n1. round trip: %ld / %ld sentences identical (%.2f%%)\n", same, total, rate);
		for (auto &d : diffs) std::printf("   %s\n", d.c_str());
		if (rate < 99.5) ok = false;
	}

	// 2. WordPiece ids.
	{
		std::ifstream in(testdir / "wordpiece.tsv");
		std::string line;
		long total = 0, same = 0;
		while (std::getline(in, line))
		{
			auto f = split(line, '\t');
			if (f.size() < 2) continue;
			total++;
			auto token = unescape(f[0]);
			auto ids = enc->subwords(token);
			std::vector<std::string> got;
			for (int id : ids) got.push_back(std::to_string(id));
			if (joined(got) == f[1]) { same++; continue; }
			std::printf("   WordPiece differs for '%s': %s (Hugging Face: %s)\n", f[0].c_str(), joined(got).c_str(), f[1].c_str());
		}
		std::printf("\n2. WordPiece: %ld / %ld tokens with identical ids\n", same, total);
		if (same != total) ok = false;
	}

	// 3. Labels and scores against PyTorch.
	if (argc > 3)
	{
		std::ifstream index(fs::path(argv[3]) / "index.txt");
		std::string name;
		while (index >> name)
		{
			std::ifstream in(fs::path(argv[3]) / (name + ".tsv"));
			std::ifstream bin(fs::path(argv[3]) / (name + ".logits"), std::ios::binary);
			const size_t nl = tagger.upos_labels().size() + tagger.feature_labels().size() + tagger.lemma_rules().size();
			std::vector<std::vector<std::string>> docs;
			std::vector<std::vector<std::vector<std::string>>> ref;
			std::string line;
			while (std::getline(in, line))
			{
				auto f = split(line, '\t');
				if (f[0] == "D") { docs.emplace_back(); ref.emplace_back(); }
				else if (f[0] == "T" && f.size() >= 5 && !docs.empty()) { docs.back().push_back(f[1]); ref.back().push_back({ f[2], f[3], f[4] }); }
			}
			long tokens = 0, upos = 0, feats = 0, lemma = 0, all = 0;
			double worst = 0, worst_rel = 0;
			double secs = 0;
			std::vector<float> rl(nl);
			for (size_t d = 0; d < docs.size(); d++)
			{
				std::vector<std::vector<float>> logits;
				auto s0 = std::chrono::steady_clock::now();
				auto labels = tagger.label(docs[d], {}, {}, &logits);
				secs += std::chrono::duration<double>(std::chrono::steady_clock::now() - s0).count();
				for (size_t i = 0; i < docs[d].size(); i++)
				{
					tokens++;
					bool u = labels[i].upos == ref[d][i][0], f = labels[i].feats == ref[d][i][1], l = labels[i].lemma == ref[d][i][2];
					upos += u; feats += f; lemma += l; all += u && f && l;
					bin.read(reinterpret_cast<char *>(rl.data()), std::streamsize(nl * sizeof(float)));
					double scale = 0;
					for (size_t k = 0; k < nl; k++) scale = std::max(scale, std::fabs(double(rl[k])));
					for (size_t k = 0; k < nl && k < logits[i].size(); k++)
					{
						double diff = std::fabs(double(rl[k]) - double(logits[i][k]));
						worst = std::max(worst, diff);
						worst_rel = std::max(worst_rel, diff / std::max(1.0, scale));
					}
				}
			}
			auto pct = [&](long x) { return 100.0 * double(x) / double(std::max(1L, tokens)); };
			std::printf("\n3. %s: %ld tokens; labels identical to PyTorch: UPOS %.3f%%, features %.3f%%, lemma %.3f%%, all three "
			            "%.3f%%; largest |logit difference| %.4g (relative to the largest logit %.4g); %.1f s\n",
			            name.c_str(), tokens, pct(upos), pct(feats), pct(lemma), pct(all), worst, worst_rel, secs);
			if (pct(all) < 99.9) ok = false;
		}
	}

	// 4. End to end.
	for (auto set : { "rhap_dev", "rhap_test", "ps_dev", "ps_test", "conv_test", "vlog_test", "court_test" })
	{
		std::ifstream in(testdir / (std::string(set) + ".tsv"));
		if (!in) continue;
		struct Sentence { std::string text; std::vector<std::vector<std::string>> gold; };
		std::vector<std::pair<std::string, std::vector<Sentence>>> docs;
		std::string line;
		while (std::getline(in, line))
		{
			auto f = split(line, '\t');
			if (f[0] == "S" && f.size() >= 4)
			{
				if (docs.empty() || docs.back().first != f[1]) docs.emplace_back(f[1], std::vector<Sentence>());
				docs.back().second.push_back({ f[3], {} });
			}
			else if (f[0] == "T" && f.size() >= 5 && !docs.empty())
				docs.back().second.back().gold.push_back({ f[1], f[2], f[3], f[4] });
		}
		long tokens = 0, upos = 0, feats = 0, lemma = 0, words = 0;
		double secs = 0;
		for (auto &[doc, sentences] : docs)
		{
			std::vector<std::string> stream;
			std::vector<size_t> starts;
			for (auto &s : sentences)
			{
				starts.push_back(stream.size());
				for (auto &w : alignment::PronunciationDictionary::words(s.text))
				{
					words++;
					for (auto &t : tagger.tokenize(w)) stream.push_back(t);
				}
			}
			starts.push_back(stream.size());
			auto s0 = std::chrono::steady_clock::now();
			auto labels = tagger.label(stream);
			secs += std::chrono::duration<double>(std::chrono::steady_clock::now() - s0).count();
			for (size_t k = 0; k < sentences.size(); k++)
			{
				std::vector<std::string> got(stream.begin() + long(starts[k]), stream.begin() + long(starts[k + 1]));
				std::vector<std::string> gold;
				for (auto &g : sentences[k].gold) gold.push_back(g[0]);
				auto match = align(got, gold);
				for (size_t j = 0; j < gold.size(); j++)
				{
					tokens++;
					if (match[j] < 0) continue;
					auto &p = labels[starts[k] + size_t(match[j])];
					auto &g = sentences[k].gold[j];
					upos += p.upos == g[1];
					lemma += p.lemma == g[2];
					feats += p.feats == g[3];
				}
			}
		}
		auto pct = [&](long x) { return 100.0 * double(x) / double(std::max(1L, tokens)); };
		std::printf("\n4. end to end %s: %ld gold tokens, %ld words; UPOS %.3f%%, features %.3f%%, lemma %.3f%%; "
		            "%.1f s (%.0f words/s)\n", set, tokens, words, pct(upos), pct(feats), pct(lemma), secs,
		            double(words) / std::max(1e-9, secs));
	}

	std::printf("\n%s\n", ok ? "PASSED" : "FAILED");
	return ok ? 0 : 1;
}
