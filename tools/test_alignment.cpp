/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the core of forced alignment (phon/application/alignment.cpp, pronunciation.cpp) with     *
 * synthetic CTC posteriors and synthetic sounds: Viterbi over a lattice (CTC topology, repeated tokens, variants,    *
 * optional phones, multi-token phones, optional pauses), segmentation of blank stretches, tiling of the chunk,        *
 * refinement at a spectral change, phone symbol mapping, MFA dictionaries and text-to-words conversion.               *
 * No acoustic model is needed.                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
#include <phon/application/alignment.hpp>
#include <phon/application/pronunciation.hpp>

using namespace phonometrica::alignment;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

// Vocabulary: 0 = blank, then single letters.
static const std::vector<std::string> vocab = { "<pad>", "<s>", "</s>", "<unk>", "a", "b", "c", "d", "z", "i", "t",
                                                "ʁ", "ɡ", "ə", "p", "ɑ̃", "y", "s", "ɛ", "l", "o", "m", "tʃ" };
static int tok(const std::string &s)
{
	for (size_t i = 0; i < vocab.size(); i++) if (vocab[i] == s) return int(i);
	throw std::runtime_error("no token " + s);
}

// Posteriors where each frame is dominated by one token (probability p), the rest shared by the others.
struct Synth
{
	int T, V;
	std::vector<float> lp;
	Synth(int T, int V) : T(T), V(V), lp(size_t(T) * V) { for (int t = 0; t < T; t++) set(t, 0); }
	void set(int t, int token, double p = 0.9)
	{
		double rest = (1 - p) / (V - 1);
		for (int v = 0; v < V; v++) lp[size_t(t) * V + v] = float(std::log(v == token ? p : rest));
	}
	void set_range(int t0, int t1, int token) { for (int t = t0; t < t1; t++) set(t, token); }
	Posteriors view() const { return { lp.data(), T, V }; }
};

static Phone ph(const std::string &s) { return { s, { tok(s) } }; }

static WordEntry word(const std::string &label, std::vector<std::vector<std::string>> prons)
{
	WordEntry w;
	w.label = label;
	for (auto &p : prons)
	{
		Pronunciation pr;
		for (auto &s : p) pr.push_back(ph(s));
		w.pronunciations.push_back(pr);
	}
	return w;
}

static std::string labels(const Result &r)
{
	std::string s;
	for (auto &seg : r.segments) { if (!s.empty()) s += ' '; s += seg.pause ? "_" : seg.label; }
	return s;
}

static bool tiles(const Result &r, double duration)
{
	if (r.segments.empty() || r.segments.front().start != 0.0 || std::fabs(r.segments.back().end - duration) > 1e-9)
		return false;
	for (size_t i = 0; i + 1 < r.segments.size(); i++)
		if (r.segments[i].end != r.segments[i + 1].start || r.segments[i].end < r.segments[i].start) return false;
	return true;
}

static void test_basic()
{
	// 50 frames = 1 s. Tokens: a at 10-12, b at 20, c at 30-31; blank elsewhere.
	Synth s(50, int(vocab.size()));
	s.set_range(10, 13, tok("a"));
	s.set(20, tok("b"));
	s.set_range(30, 32, tok("c"));
	std::vector<float> audio(16000, 0.1f);

	auto lat = Lattice::from_words({ word("abc", { { "a", "b", "c" } }) }, false, false);
	Params prm;
	prm.refine = false;
	prm.split = 0.5;
	auto r = align(s.view(), audio, lat, 0, prm);
	check(labels(r) == "_ a b c _", "basic: phones found in order with leading/trailing stretches (" + labels(r) + ")");
	check(tiles(r, 1.0), "basic: segments tile the chunk");
	// a: tokens 10..12, gap 13..19 (7 frames) split in half -> b starts at 16.5 frames = 0.33 s.
	check(near(r.segments[1].start, 5 * 0.02, 1e-9), "basic: leading blank stretch split at 0.5 (a starts at 0.10 s)");
	check(near(r.segments[2].start, 16.5 * 0.02, 1e-9), "basic: blank gap split at 0.5 (b starts at 0.33 s)");
	check(near(r.segments[3].start, 25.5 * 0.02, 1e-9), "basic: c starts at 0.51 s");
	check(near(r.segments[3].end, (32 + 0.5 * 18) * 0.02, 1e-9), "basic: trailing blank stretch split at 0.5");
	check(r.segments[1].confidence > 0.85, "basic: confident phone has confidence near 0.9");
	check(r.words.size() == 1 && near(r.words[0].start, r.segments[1].start, 1e-12) &&
	      near(r.words[0].end, r.segments[3].end, 1e-12), "basic: the word spans its phones");

	prm.split = 1.0;
	auto r1 = align(s.view(), audio, lat, 0, prm);
	check(near(r1.segments[2].start, 20 * 0.02, 1e-9), "split=1: phone starts at its first token frame");
	prm.split = 0.0;
	auto r0 = align(s.view(), audio, lat, 0, prm);
	check(labels(r0) == "a b c _" && near(r0.segments[0].end, 13 * 0.02, 1e-9),
	      "split=0: phone ends after its last token frame (" + labels(r0) + ")");
	prm.split = 0.5;
	prm.offset = 0.01;
	auto ro = align(s.view(), audio, lat, 0, prm);
	check(near(ro.segments[2].start, 16.5 * 0.02 + 0.01, 1e-9), "offset is added to every boundary");
}

static void test_repeated_tokens()
{
	// "a a": the two tokens must be separated by a blank. Posterior: a at 5-8, blank 9, a 10-13.
	Synth s(20, int(vocab.size()));
	s.set_range(5, 9, tok("a"));
	s.set_range(10, 14, tok("a"));
	std::vector<float> audio(6400, 0.1f);
	auto lat = Lattice::from_words({ word("aa", { { "a", "a" } }) }, false, false);
	Params prm; prm.refine = false; prm.split = 0.5;
	auto r = align(s.view(), audio, lat, 0, prm);
	check(labels(r) == "_ a a _", "repeated tokens: two phones (" + labels(r) + ")");
	check(r.segments.size() == 4 && near(r.segments[2].start, 9.5 * 0.02, 1e-9),
	      "repeated tokens: boundary in the blank between them");

	// Without a blank between them, "a a" cannot be aligned with a single run of a: the path must insert a blank.
	Synth s2(20, int(vocab.size()));
	s2.set_range(5, 14, tok("a"));
	auto r2 = align(s2.view(), audio, lat, 0, prm);
	check(labels(r2) == "_ a a", "repeated tokens: still two phones when the model gives one long run (" +
	      labels(r2) + ")");
}

static void test_variants()
{
	// Word with pronunciations "p t i" and "p ə t i"; the posteriors contain a schwa.
	Synth s(40, int(vocab.size()));
	s.set_range(5, 7, tok("p"));
	s.set_range(10, 13, tok("ə"));
	s.set_range(16, 18, tok("t"));
	s.set_range(22, 26, tok("i"));
	std::vector<float> audio(12800, 0.1f);
	Params prm; prm.refine = false; prm.split = 0.5;

	auto lat = Lattice::from_words({ word("petit", { { "p", "t", "i" }, { "p", "ə", "t", "i" } }) }, false, false);
	auto r = align(s.view(), audio, lat, 0, prm);
	check(labels(r) == "_ p ə t i _", "variants: the variant with schwa is chosen (" + labels(r) + ")");

	// Same word, posteriors without schwa.
	Synth s2(40, int(vocab.size()));
	s2.set_range(5, 7, tok("p"));
	s2.set_range(16, 18, tok("t"));
	s2.set_range(22, 26, tok("i"));
	auto r2 = align(s2.view(), audio, lat, 0, prm);
	check(labels(r2) == "_ p t i _", "variants: the variant without schwa is chosen (" + labels(r2) + ")");

	// A strong prior against a variant overrides weak acoustic evidence for it.
	Synth s3(40, int(vocab.size()));
	s3.set_range(5, 7, tok("p"));
	s3.set(11, tok("ə"), 0.3);
	s3.set_range(16, 18, tok("t"));
	s3.set_range(22, 26, tok("i"));
	auto w = word("petit", { { "p", "t", "i" }, { "p", "ə", "t", "i" } });
	w.log_priors = { 0.0, -20.0 };
	auto r3 = align(s3.view(), audio, Lattice::from_words({ w }, false, false), 0, prm);
	check(labels(r3) == "_ p t i _", "variants: pronunciation prior is applied (" + labels(r3) + ")");

	// Multi-token phone: one phone "dz" made of the tokens d and z.
	Synth s4(30, int(vocab.size()));
	s4.set_range(5, 7, tok("d"));
	s4.set_range(8, 10, tok("z"));
	s4.set_range(15, 18, tok("i"));
	WordEntry dz;
	dz.label = "dzi";
	dz.pronunciations = { { Phone{ "dz", { tok("d"), tok("z") } }, ph("i") } };
	auto r4 = align(s4.view(), std::vector<float>(9600, 0.1f), Lattice::from_words({ dz }, false, false), 0, prm);
	check(labels(r4) == "_ dz i _", "multi-token phone is one segment (" + labels(r4) + ")");
	check(r4.segments.size() == 4 && near(r4.segments[2].start, 12.5 * 0.02, 1e-9),
	      "multi-token phone ends after its last token");
}

static void test_pauses()
{
	// Two words "ab" and "cd" separated by 0.4 s of silence. 60 frames = 1.2 s.
	const int T = 60;
	Synth s(T, int(vocab.size()));
	s.set_range(3, 5, tok("a"));
	s.set_range(9, 11, tok("b"));
	s.set_range(40, 42, tok("c"));
	s.set_range(46, 48, tok("d"));
	std::vector<float> audio(size_t(T) * 320 + 80);
	for (size_t i = 0; i < audio.size(); i++)
	{
		double t = double(i) / 16000;
		bool speech = (t < 0.3) || (t > 0.75);
		audio[i] = speech ? float(0.3 * std::sin(2 * M_PI * 220 * t)) : float(1e-4 * std::sin(2 * M_PI * 50 * t));
	}
	Params prm; prm.refine = false;
	auto lat = Lattice::from_words({ word("ab", { { "a", "b" } }), word("cd", { { "c", "d" } }) }, true, true);
	auto r = align(s.view(), audio, lat, 0, prm);
	check(labels(r) == "_ a b _ c d _", "pauses: a pause is inserted between the words (" + labels(r) + ")");
	bool ok = false;
	for (auto &seg : r.segments)
		if (seg.pause && seg.start > 0.25 && seg.start < 0.4 && seg.end > 0.7 && seg.end < 0.85) ok = true;
	check(ok, "pauses: the pause covers the silent stretch");
	check(tiles(r, double(audio.size()) / 16000), "pauses: segments tile the chunk");
	check(r.words.size() == 2 && r.words[0].label == "ab" && r.words[1].label == "cd", "pauses: two words");

	// Pauses are not allowed inside a word.
	auto lat2 = Lattice::from_words({ word("abcd", { { "a", "b", "c", "d" } }) }, true, true);
	auto r2 = align(s.view(), audio, lat2, 0, prm);
	check(labels(r2) == "_ a b c d _", "pauses: none inside a word (" + labels(r2) + ")");

	// Pause shorter than the minimum duration is not inserted.
	prm.pause_min_frames = 40;
	auto r3 = align(s.view(), audio, lat, 0, prm);
	check(labels(r3) == "_ a b c d _", "pauses: none shorter than the minimum (" + labels(r3) + ")");
}

// Pause in a noisy recording: the "silence" is noise only 12 dB below the speech, and must still be found, with its
// edges where the intensity drops and rises.
static void test_noisy_pause()
{
	const int T = 60;
	Synth s(T, int(vocab.size()));
	s.set_range(3, 5, tok("a"));
	s.set_range(9, 11, tok("b"));
	s.set_range(40, 42, tok("c"));
	s.set_range(46, 48, tok("d"));
	std::vector<float> audio(size_t(T) * 320 + 80);
	uint32_t seed = 12345;
	auto noise = [&]() { seed = seed * 1664525u + 1013904223u; return (double(seed >> 8) / double(1 << 24)) * 2 - 1; };
	const double p0 = 0.313, p1 = 0.783;   // the model puts c at 0.80 s, shortly after speech resumes
	for (size_t i = 0; i < audio.size(); i++)
	{
		double t = double(i) / 16000;
		double speech = 0.3 * std::sin(2 * M_PI * 220 * t);
		double bg = 0.3 * std::pow(10.0, -12.0 / 20.0) * std::sqrt(3.0) * noise() / std::sqrt(2.0);
		audio[i] = float((t >= p0 && t < p1) ? bg : speech + 0.1 * bg);
	}
	Params prm; prm.refine = false;
	auto lat = Lattice::from_words({ word("ab", { { "a", "b" } }), word("cd", { { "c", "d" } }) }, true, true);
	auto r = align(s.view(), audio, lat, 0, prm);
	check(labels(r) == "_ a b _ c d _", "noisy pause: found 12 dB below speech (" + labels(r) + ")");
	const Segment *pause = nullptr;
	for (auto &seg : r.segments)
		if (seg.pause && seg.start > 0.1 && seg.end < 1.1) pause = &seg;
	// The intensity is measured over 15 ms, so a crossing can be a few milliseconds off the true change.
	check(pause && near(pause->start, p0, 0.015) && near(pause->end, p1, 0.015),
	      "noisy pause: edges where the intensity changes (" +
	      (pause ? std::to_string(pause->start) + "-" + std::to_string(pause->end) : std::string("none")) + ")");

	// Levels given by the caller (as for a whole recording) are used instead of those of the chunk: with a noise
	// floor far below this chunk's noise, the noise no longer counts as silence and no pause is found between words.
	Params quiet = prm;
	quiet.noise_floor_db = -90;
	quiet.speech_level_db = 10;
	auto r2 = align(s.view(), audio, lat, 0, quiet);
	check(labels(r2) == "_ a b c d _", "noisy pause: caller's levels are used (" + labels(r2) + ")");

	// A silence shorter than min_pause is given back to the neighbouring phones.
	std::vector<float> audio2(size_t(T) * 320 + 80);
	for (size_t i = 0; i < audio2.size(); i++)
	{
		double t = double(i) / 16000;
		audio2[i] = float((t >= 0.40 && t < 0.48) ? 1e-4 * std::sin(2 * M_PI * 50 * t) : 0.3 * std::sin(2 * M_PI * 220 * t));
	}
	Synth s2(T, int(vocab.size()));
	s2.set_range(17, 19, tok("a"));
	s2.set_range(19, 20, tok("b"));
	s2.set_range(24, 26, tok("c"));
	s2.set_range(26, 27, tok("d"));
	Params shortp; shortp.refine = false; shortp.pause_min_frames = 2;
	auto r3 = align(s2.view(), audio2, lat, 0, shortp);
	bool inner_pause = false;
	for (size_t i = 1; i + 1 < r3.segments.size(); i++) inner_pause = inner_pause || r3.segments[i].pause;
	check(!inner_pause, "short pause: given back to the neighbouring phones (" + labels(r3) + ")");
	shortp.min_pause = 0.0;
	auto r4 = align(s2.view(), audio2, lat, 0, shortp);
	inner_pause = false;
	for (size_t i = 1; i + 1 < r4.segments.size(); i++) inner_pause = inner_pause || r4.segments[i].pause;
	check(inner_pause, "short pause: kept without a minimum (" + labels(r4) + ")");

	auto lv = recording_levels(audio);
	check(lv.first < lv.second - 10, "levels: noise floor well below speech level");
	check(near(percentile({ 1, 2, 3, 4 }, 50), 2.5, 1e-12) && near(percentile({ 5 }, 95), 5, 1e-12),
	      "levels: percentile interpolates like numpy");
}

static void test_errors()
{
	Synth s(3, int(vocab.size()));
	auto lat = Lattice::from_words({ word("abcd", { { "a", "b", "c", "d" } }) }, false, false);
	bool threw = false;
	try { align(s.view(), std::vector<float>(960), lat, 0, Params()); } catch (std::runtime_error &) { threw = true; }
	check(threw, "errors: too many phones for the chunk throws");
	check(lat.min_frames() == 4, "errors: min_frames counts tokens");
	threw = false;
	try { Lattice l; l.add_node(); l.add_node(); l.add_pause(1, 0); } catch (std::invalid_argument &) { threw = true; }
	check(threw, "errors: arcs must follow node order");
}

static void test_refinement()
{
	// 1 s: 300 Hz tone up to 0.513 s, then a tone at 2500 Hz. The spectral change is at 0.513 s.
	std::vector<float> audio(16000);
	for (size_t i = 0; i < audio.size(); i++)
	{
		double t = double(i) / 16000;
		audio[i] = float(0.3 * std::sin(2 * M_PI * (t < 0.513 ? 300 : 2500) * t));
	}
	int nfr = 0;
	auto cep = mfcc(audio, &nfr);
	check(nfr == 201, "refinement: one MFCC frame every 5 ms");
	auto change = spectral_change(cep, nfr, 4);
	Params prm;
	auto moved = refine_boundaries({ 0.50 }, change, 0.005, prm, 0.0, 1.0);
	// Log-spectral features change as soon as the window reaches the new sound, so the detected change is a few
	// milliseconds early for an onset.
	check(near(moved[0], 0.513, 0.012), "refinement: boundary moves to the spectral change (" +
	      std::to_string(moved[0]) + ")");
	auto far = refine_boundaries({ 0.40 }, change, 0.005, prm, 0.0, 1.0);
	check(far[0] >= 0.37 && far[0] <= 0.43, "refinement: boundary stays within the search window");
	auto ordered = refine_boundaries({ 0.505, 0.51 }, change, 0.005, prm, 0.0, 1.0);
	check(ordered[1] - ordered[0] >= prm.min_duration - 1e-9, "refinement: boundaries stay ordered and apart");
}

static void test_mapper()
{
	PhoneMapper m(vocab, 0);
	check(m.map("a") == std::vector<int>{ tok("a") }, "mapper: known symbol");
	check(m.map("ʀ") == std::vector<int>{ tok("ʁ") }, "mapper: ʀ is substituted by ʁ");
	check(m.map("g") == std::vector<int>{ tok("ɡ") }, "mapper: ASCII g is the IPA ɡ");
	check(m.map("ã") == std::vector<int>{ tok("ɑ̃") }, "mapper: precomposed ã maps to ɑ̃");
	check(m.map("dz") == std::vector<int>{ tok("d"), tok("z") }, "mapper: dz is two tokens");
	check(m.map("t͡ʃ") == std::vector<int>{ tok("tʃ") }, "mapper: tie bar is ignored");
	check(m.map("aː") == std::vector<int>{ tok("a") }, "mapper: unknown length mark is dropped");
	check(m.map("ʔ").empty(), "mapper: unknown symbol gives no tokens");

	Pronunciation p;
	check(m.split("pəti", p) && p.size() == 4 && p[1].label == "ə", "mapper: split pəti into 4 phones");
	p.clear();
	check(m.split("ˈpa.ʁi", p) && p.size() == 4, "mapper: stress and syllable marks are ignored");
	p.clear();
	check(m.split("t͡ʃa", p) && p.size() == 2 && p[0].tokens == std::vector<int>{ tok("tʃ") },
	      "mapper: tie bar joins two letters into one phone");
	p.clear();
	check(m.split("pɑ̃", p) && p.size() == 2 && p[1].label == "ɑ̃", "mapper: combining tilde stays with its vowel");
	p.clear();
	std::vector<std::string> unknown;
	check(!m.split("aʔa", p, &unknown) && unknown.size() == 1 && unknown[0] == "ʔ", "mapper: unknown symbols reported");

	std::vector<Pronunciation> vars;
	check(m.parse("p (ə) t i", vars) && vars.size() == 2 && vars[0].size() == 3 && vars[1].size() == 4,
	      "mapper: optional phone in a spaced pronunciation");
	check(m.parse("p(ə)ti", vars) && vars.size() == 2, "mapper: optional phone in an unspaced pronunciation");
	check(m.parse("tʃ a", vars) && vars.size() == 1 && vars[0].size() == 2, "mapper: spaced phones are kept whole");
}

static void test_dictionary()
{
	PhoneMapper m(vocab, 0);
	PronunciationDictionary d;
	d.load_text("# comment\n"
	            "petit\t0.99\t0.18\t0.96\t1.0\tp ə t i\n"
	            "petit\t0.02\t0.04\t0.81\t1.04\tp t i\n"
	            "l'\t0.99\t0.01\t2.53\t0.84\tl\n"
	            "homme\to m\n"
	            "arc  a ʁ c\n"
	            "ciel\ts i ɛ l\n"
	            "Paris\tp a ʁ i\r\n");
	check(d.size() == 6, "dictionary: entries loaded (MFA format with and without probabilities)");
	auto *e = d.find("PETIT");
	check(e && e->size() == 2 && near((*e)[0].probability, 0.99, 1e-9) && (*e)[1].pronunciation == "p t i",
	      "dictionary: variants and probabilities, case-insensitive lookup");
	check(d.find("paris") != nullptr, "dictionary: CRLF line endings");

	auto w = PronunciationDictionary::words("« Le petit, l’homme... »  (arc-en-ciel)");
	check(w.size() == 4 && w[0] == "Le" && w[1] == "petit" && w[2] == "l'homme" && w[3] == "arc-en-ciel",
	      "dictionary: punctuation stripped, apostrophes normalised");
	auto parts = d.lookup("l'homme");
	check(parts.size() == 2 && parts[0].first == "l'" && parts[1].first == "homme", "dictionary: split after apostrophe");
	check(d.lookup("arc-en-ciel").empty(), "dictionary: missing hyphen part makes the word unknown");
	d.add("en", "ɑ̃");
	check(d.lookup("arc-en-ciel").size() == 3, "dictionary: split at hyphens");

	std::vector<std::string> oov, unknown;
	auto words = words_from_text("Le petit homme", d, nullptr, m, oov, &unknown);
	check(words.empty() && oov.size() == 1 && oov[0] == "le", "text: out-of-vocabulary word reported");
	PronunciationDictionary extra;
	extra.add("le", "l (ə)");
	oov.clear();
	words = words_from_text("Le petit homme", d, &extra, m, oov, &unknown);
	check(oov.empty() && words.size() == 3, "text: user entries cover OOV words");
	check(words.size() == 3 && words[0].pronunciations.size() == 2, "text: optional phone gives two variants");
	check(words.size() == 3 && words[1].pronunciations.size() == 2 && near(words[1].log_priors[0], 0.0, 1e-12) &&
	      words[1].log_priors[1] < -3.0, "text: priors relative to the most likely pronunciation");

	unknown.clear();
	auto pw = words_from_phones("lə pəti ɔm", m, unknown);
	check(pw.empty() && unknown.size() == 1 && unknown[0] == "ɔ", "phones: unknown symbol reported");
	unknown.clear();
	pw = words_from_phones("lə pəti om", m, unknown);
	check(pw.size() == 3 && pw[1].pronunciations[0].size() == 4, "phones: words split into phones");

	check(PronunciationDictionary::format_line(" ʁ ", "") == "ʁ\t", "dictionary: line formatting");

	// Symbols that are not phones (SPPAS's "fp" for a filled pause) are reported, not split into letters.
	check(m.map("fp").empty(), "mapper: an unknown multi-letter symbol is not split into letters");
	std::vector<Pronunciation> v2;
	std::vector<std::string> bad;
	check(!m.parse("fp", v2, &bad, true) && bad.size() == 1 && bad[0] == "fp",
	      "mapper: dictionary symbols are read whole (fp is unknown)");
	check(m.parse("pəti", v2) && v2.size() == 1 && v2[0].size() == 4, "mapper: typed pronunciations may omit spaces");
	PronunciationDictionary sp;
	sp.load_text("euh\t0.99\t0.57\t2.22\t0.76\tfp\npetit\tp ə t i\n");
	oov.clear(); unknown.clear();
	auto ws = words_from_text("euh petit", sp, nullptr, m, oov, &unknown);
	check(ws.empty() && unknown.size() == 1 && unknown[0] == "fp", "text: unknown dictionary symbol reported (fp)");

	auto w2 = PronunciationDictionary::words("affaire,euh là.Euh 3.5 c'es/ (rire)");
	check(w2.size() == 7 && w2[0] == "affaire" && w2[1] == "euh" && w2[2] == "là" && w2[3] == "Euh" && w2[4] == "3.5" &&
	      w2[5] == "c'es" && w2[6] == "rire", "dictionary: punctuation inside a token separates words");
}

// A grapheme-to-phoneme fallback (espeak-ng in the application) for words found in no dictionary.
static void test_fallback()
{
	PhoneMapper m(vocab, 0);
	PronunciationDictionary d;
	d.load_text("petit\tp ə t i\nl'\tl\nhomme\to m\n");
	PronunciationDictionary extra;
	extra.add("petit", "p t i");   // the user's entry overrides the dictionary...
	std::vector<std::string> asked;
	int calls = 0;
	auto one = [](const std::string &w) -> std::vector<std::string> {
		if (w == "Le") return { "l ə" };
		if (w == "petit" || w == "homme") return { "z z z" };   // ...and the dictionary overrides the fallback
		if (w == "chat") return { "tʃ a" };
		if (w == "zut") return { "z ʏ t" };                     // substitution: ʏ -> y
		if (w == "ouf") return { "u f" };                       // u, f: not in the test vocabulary
		if (w == "les") return { "l o (z)", "l ɛ" };            // in context with a liaison, and on its own
		return {};
	};
	Pronouncer g2p = [&](const std::vector<std::string> &words) {
		calls++;
		std::vector<std::vector<std::string>> out;
		for (auto &w : words) { out.push_back(one(w)); }
		return out;
	};
	auto asked_for = [&](const std::vector<WordEntry> &ws) {
		asked.clear();
		for (auto &w : ws) if (w.label == "Le" || w.label == "chat") asked.push_back(w.label);
	};
	std::vector<std::string> oov, unknown;
	auto words = words_from_text("Le petit l'homme chat", d, &extra, m, oov, &unknown, &g2p);
	asked_for(words);
	check(oov.empty() && unknown.empty() && words.size() == 5, "fallback: words missing from the dictionaries pronounced");
	check(calls == 1 && asked.size() == 2 && asked[0] == "Le" && asked[1] == "chat",
	      "fallback: called once for the whole text, used for words in no dictionary");
	calls = 0;
	words_from_text("petit homme", d, nullptr, m, oov, &unknown, &g2p);
	check(calls == 0, "fallback: not called when every word is in the dictionary");
	check(words.size() == 5 && words[0].label == "Le" && words[0].pronunciations[0].size() == 2,
	      "fallback: pronunciation parsed as phones separated by spaces");
	check(words.size() == 5 && words[1].pronunciations.size() == 1 && words[1].pronunciations[0].size() == 3,
	      "fallback: the user's entry takes precedence over the dictionary");
	check(words.size() == 5 && words[2].label == "l'" && words[3].label == "homme",
	      "fallback: dictionary split after an apostrophe takes precedence");
	check(words.size() == 5 && words[4].pronunciations[0].size() == 2 && words[4].pronunciations[0][0].tokens.size() == 1,
	      "fallback: multi-letter phone kept whole (tʃ)");

	oov.clear(); unknown.clear();
	words = words_from_text("zut", d, nullptr, m, oov, &unknown, &g2p);
	check(words.size() == 1 && words[0].pronunciations[0].size() == 3, "fallback: substitutions apply");
	oov.clear(); unknown.clear();
	words = words_from_text("ouf chat", d, nullptr, m, oov, &unknown, &g2p);
	check(words.empty() && oov.empty() && unknown.size() == 2, "fallback: unknown symbols reported, interval not aligned");
	oov.clear(); unknown.clear();
	auto lw = words_from_text("les", d, nullptr, m, oov, &unknown, &g2p);
	// l o z, l o (prior -optional_phone_bias), l ɛ: three variants.
	bool ok = lw.size() == 1 && lw[0].pronunciations.size() == 3;
	if (ok)
	{
		double with_z = 1, without_z = 1;
		for (size_t k = 0; k < 3; k++)
		{
			if (lw[0].pronunciations[k].size() == 3) with_z = lw[0].log_priors[k];
			else if (lw[0].pronunciations[k][1].label == "o") without_z = lw[0].log_priors[k];
		}
		ok = near(with_z, 0.0, 1e-12) && near(without_z, -optional_phone_bias, 1e-12);
	}
	check(ok, "fallback: alternatives, optional liaison with the bias towards realisation");
	oov.clear(); unknown.clear();
	words = words_from_text("hum chat", d, nullptr, m, oov, &unknown, &g2p);
	check(words.empty() && oov.size() == 1 && oov[0] == "hum", "fallback: word it cannot pronounce reported as unknown");

	// segment(): phones a converter produces that the model lacks are split into known pieces.
	std::vector<std::string> pieces, bad;
	check(m.segment("tʃa", pieces, &bad) && pieces.size() == 2 && pieces[0] == "tʃ" && pieces[1] == "a",
	      "segment: longest known pieces (tʃa -> tʃ a)");
	pieces.clear();
	check(!m.segment("aw", pieces, &bad) && pieces.size() == 1 && bad.size() == 1 && bad[0] == "w",
	      "segment: unknown piece reported");
}

// Phonemic text written by the phonetizer: multi-letter phones get tie bars, and read back as the same phones.
static void test_tie_bars()
{
	PhoneMapper m(vocab, 0);
	check(join_phones({ "tʃ", "a", "ɑ̃", "t͡ʃ" }) == "t͡ʃaɑ̃t͡ʃ", "join: tie bar between the letters of a phone, not after a diacritic");
	check(join_phones({}).empty() && join_phones({ "a", "b" }) == "ab", "join: single letters unchanged");
	std::vector<Pronunciation> v;
	check(m.parse(join_phones({ "tʃ", "a", "ɑ̃" }), v) && v.size() == 1 && v[0].size() == 3 && v[0][0].tokens.size() == 1 &&
	      v[0][0].tokens[0] == tok("tʃ"), "join: read back as the same phones");
	// A tied phone the model does not know as a whole is aligned as its parts (no "ab" token in the vocabulary).
	auto t = m.map("a͡b");
	check(t.size() == 2 && t[0] == tok("a") && t[1] == tok("b"), "map: unknown tied phone -> its parts");
	check(m.map("ab").empty(), "map: untied unknown symbol is still not split into letters");
	check(m.map("a͡w").empty(), "map: tied phone with an unknown part is unknown");
	// Orthographic labels for the words of a phonemic transcription: used only with one label per word.
	std::vector<std::string> unk, labels = { "le", "petit" };
	auto lw = words_from_phones("lə pəti", m, unk, &labels);
	auto opt = words_from_phones("p(ə)ti", m, unk);
	check(opt.size() == 1 && opt[0].pronunciations.size() == 2 && opt[0].log_priors.size() == 2 &&
	      near(std::max(opt[0].log_priors[0], opt[0].log_priors[1]), 0.0, 1e-12) &&
	      near(std::min(opt[0].log_priors[0], opt[0].log_priors[1]), -optional_phone_bias, 1e-12),
	      "phones: an optional phone left out costs optional_phone_bias");
	check(lw.size() == 2 && lw[0].label == "le" && lw[1].label == "petit" && lw[1].pronunciations[0].size() == 4,
	      "phones: orthographic word labels");
	labels = { "le" };
	lw = words_from_phones("lə pəti", m, unk, &labels);
	check(lw.size() == 2 && lw[0].label == "lə", "phones: labels ignored if the counts differ");
	check(phonemic_words(" lə  pəti ").size() == 2, "phonemic_words");
	auto ph = pronunciation_phones("p (ə) t i");
	check(ph.size() == 4 && ph[1] == "ə", "pronunciation_phones: optional marks removed");
}

static void test_phone_map()
{
	PhoneMapper m(vocab, 0);
	std::vector<std::string> errors;
	check(m.load_phone_map("\xEF\xBB\xBF# Quebec French\nɜ\ta | ɛ | a ɛ\n\nɑ  a\nɛ\to\n", errors) && errors.empty(),
	      "phone map: read (byte order mark, comment, tab or spaces)");
	check(m.override_count() == 3, "phone map: three labels");
	check(m.map("ɜ") == std::vector<int>{ tok("a") }, "phone map: a label the model lacks maps to its first sequence");
	check(m.map_all("ɜ") == std::vector<std::vector<int>>{ { tok("a") }, { tok("ɛ") }, { tok("a"), tok("ɛ") } },
	      "phone map: every sequence, in order");
	check(m.map("ɛ") == std::vector<int>{ tok("o") }, "phone map: overrides a symbol the model knows");
	check(m.map("a") == std::vector<int>{ tok("a") }, "phone map: other symbols unchanged");

	Pronunciation p;
	check(m.split("pɜl", p) && p.size() == 3 && p[1].label == "ɜ" && p[1].tokens == std::vector<int>{ tok("a") } &&
	      p[1].alternatives.size() == 2, "phone map: split gives the phone its alternatives and keeps its label");
	std::vector<Pronunciation> v;
	check(m.parse("p ɜ l", v, nullptr, true) && v.size() == 1 && v[0][1].alternatives.size() == 2,
	      "phone map: dictionary pronunciations get alternatives");

	PronunciationDictionary d;
	d.load_text("pèle\tp ɜ l\n");
	std::vector<std::string> oov, unknown;
	auto ws = words_from_text("pèle", d, nullptr, m, oov, &unknown);
	check(ws.size() == 1 && ws[0].pronunciations.size() == 1 && ws[0].pronunciations[0][1].alternatives.size() == 2,
	      "phone map: words from a dictionary carry the alternatives");

	errors.clear();
	PhoneMapper bad(vocab, 0);
	check(!bad.load_phone_map("ɜ\ta | ʔ\nɑ\na\to\n", errors) && errors.size() == 2 &&
	      errors[0].find("line 1") == 0 && errors[0].find("ʔ") != std::string::npos && errors[1].find("line 2") == 0,
	      "phone map: unknown tokens and missing sequences reported with their line");
	check(bad.map("a") == std::vector<int>{ tok("o") } && bad.map("ɜ").empty(),
	      "phone map: the faulty line is ignored, the others are used");
	m.load_phone_map("", errors);
	check(m.override_count() == 0 && m.map("ɛ") == std::vector<int>{ tok("ɛ") }, "phone map: an empty map clears it");

	// Alignment: the phone is aligned with whichever sequence fits, and keeps its label.
	PhoneMapper qc(vocab, 0);
	errors.clear();
	qc.load_phone_map("ɜ\ta | ɛ\n", errors);
	Pronunciation pron;
	qc.split("pɜl", pron);
	WordEntry w;
	w.label = "pèle";
	w.pronunciations.push_back(pron);
	auto lat = Lattice::from_words({ w }, false, false);
	check(lat.arcs().size() == 4, "phone map: one arc per alternative (" + std::to_string(lat.arcs().size()) + " arcs)");

	Synth s(50, int(vocab.size()));
	s.set(10, tok("p"));
	s.set_range(20, 23, tok("ɛ"));
	s.set(30, tok("l"));
	std::vector<float> audio(16000, 0.1f);
	Params prm;
	prm.refine = false;
	auto r = align(s.view(), audio, lat, 0, prm);
	const Segment *vowel = nullptr;
	for (auto &seg : r.segments) if (seg.label == "ɜ") vowel = &seg;
	check(labels(r) == "_ p ɜ l _", "phone map: phone layer keeps the label (" + labels(r) + ")");
	check(vowel && lat.arcs()[size_t(vowel->arc)].phone.tokens == std::vector<int>{ tok("ɛ") } &&
	      vowel->confidence > 0.85, "phone map: the alternative that fits the audio is used");

	Synth s2(50, int(vocab.size()));
	s2.set(10, tok("p"));
	s2.set_range(20, 23, tok("a"));
	s2.set(30, tok("l"));
	auto r2 = align(s2.view(), audio, lat, 0, prm);
	vowel = nullptr;
	for (auto &seg : r2.segments) if (seg.label == "ɜ") vowel = &seg;
	check(vowel && lat.arcs()[size_t(vowel->arc)].phone.tokens == std::vector<int>{ tok("a") },
	      "phone map: and the first sequence when it fits better");
}

// Multi-word expressions of the dictionary (parce_que), written with underscores as in MFA dictionaries.
static void test_multiword()
{
	PhoneMapper m(vocab, 0);
	PronunciationDictionary d;
	d.load_text("parce\tp a ʁ s\n"
	            "que\tc ə\n"
	            "qu'\tc\n"
	            "il\ti l\n"
	            "il\ti\n"
	            "parce_que\tp a ʁ s c ə\n"
	            "parce_que\tp a s c ə\n"
	            "parce_qu'\tp a s c\n"
	            "a_contrario\ta c o\n"
	            "tout_à_fait\tt a b ɛ\n");
	check(d.max_words() == 3, "multi-word: longest expression in the dictionary");

	std::vector<std::string> oov, unknown;
	auto ws = words_from_text("Parce que", d, nullptr, m, oov, &unknown);
	check(ws.size() == 1 && ws[0].label == "Parce_que" && ws[0].source == 0 && ws[0].span == 2,
	      "multi-word: consecutive words make up an expression, labelled as in the text");
	check(ws.size() == 1 && ws[0].pronunciations.size() == 1 && ws[0].pronunciations[0].size() == 5,
	      "multi-word: the pronunciation of the words in sequence is left to the words");
	check(ws.size() == 1 && ws[0].parts.size() == 2 && ws[0].parts[0].label == "Parce" && ws[0].parts[1].source == 1,
	      "multi-word: the words of the expression are its parts");

	ws = words_from_text("a contrario", d, nullptr, m, oov, &unknown);
	check(oov.empty() && ws.size() == 1 && ws[0].parts.empty() && ws[0].pronunciations.size() == 1,
	      "multi-word: an expression whose words are not all in the dictionary has no parts");

	ws = words_from_text("parce qu'il que", d, nullptr, m, oov, &unknown);
	check(ws.size() == 3 && ws[0].label == "parce_qu'" && ws[0].span == 2 && ws[1].label == "il" && ws[1].source == 1 &&
	      ws[2].label == "que" && ws[2].source == 2, "multi-word: an expression may end at an apostrophe (parce_qu' il)");

	ws = words_from_text("parce_que", d, nullptr, m, oov, &unknown);
	check(ws.size() == 1 && ws[0].span == 1 && ws[0].parts.size() == 2 && ws[0].parts[1].source == 0,
	      "multi-word: an expression written with underscores in the text");

	d.add("tout", "t o");
	d.add("à", "a");
	d.add("fait", "b ɛ");
	ws = words_from_text("tout à fait", d, nullptr, m, oov, &unknown);
	check(ws.size() == 1 && ws[0].span == 3 && ws[0].parts.size() == 3, "multi-word: three words");

	PronunciationDictionary plain;
	plain.load_text("de\td ə\nrien\tʁ i ɛ\nde_rien\td ə ʁ i ɛ\n");
	ws = words_from_text("de rien", plain, nullptr, m, oov, &unknown);
	check(ws.size() == 2 && ws[0].label == "de" && ws[0].parts.empty() && ws[1].label == "rien",
	      "multi-word: an expression with no reduced pronunciation is aligned word by word");

	// Lattice: the expression as one word, or its words one by one.
	ws = words_from_text("parce que", d, nullptr, m, oov, &unknown);
	auto lat = Lattice::from_words(ws, true, true);
	check(lat.words().size() == 3 && lat.word_sources()[0] == std::pair(0, 2) && lat.word_sources()[2] == std::pair(1, 1),
	      "multi-word: the lattice has the expression and its words");
	std::vector<float> audio(16000, 0.1f);
	Params prm; prm.refine = false;
	{
		Synth s(50, int(vocab.size()));   // p a s c ə: reduced
		s.set_range(5, 7, tok("p")); s.set_range(10, 13, tok("a")); s.set_range(16, 19, tok("s"));
		s.set_range(23, 25, tok("c")); s.set_range(28, 31, tok("ə"));
		auto r = align(s.view(), audio, lat, 0, prm);
		check(labels(r) == "_ p a s c ə _" && r.words.size() == 1 && r.words[0].label == "parce_que",
		      "multi-word: a reduced pronunciation is aligned as one word (" + labels(r) + ")");
	}
	{
		Synth s(50, int(vocab.size()));   // p a ʁ s c ə: the words
		s.set_range(5, 7, tok("p")); s.set_range(10, 13, tok("a")); s.set_range(15, 17, tok("ʁ"));
		s.set_range(19, 21, tok("s")); s.set_range(25, 27, tok("c")); s.set_range(30, 33, tok("ə"));
		auto r = align(s.view(), audio, lat, 0, prm);
		check(labels(r) == "_ p a ʁ s c ə _" && r.words.size() == 2 && r.words[0].label == "parce" &&
		      r.words[1].label == "que", "multi-word: a full pronunciation is aligned word by word (" + labels(r) + ")");
	}
}

int main()
{
	test_basic();
	test_repeated_tokens();
	test_variants();
	test_pauses();
	test_noisy_pause();
	test_errors();
	test_refinement();
	test_mapper();
	test_dictionary();
	test_fallback();
	test_tie_bars();
	test_phone_map();
	test_multiword();
	if (g_failures) std::printf("\n%d check(s) FAILED\n", g_failures);
	else std::printf("\nall checks passed\n");
	return g_failures ? 1 : 0;
}
