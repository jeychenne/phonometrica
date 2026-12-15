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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of speaker separation without a model (phon/application/speaker_clustering.cpp): windows    *
 * in the speech regions, clustering of synthetic embeddings, and speaker turns from the labels of the windows.        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#include <phon/application/speaker_clustering.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool close(double a, double b, double tol = 1e-9)
{
	return std::abs(a - b) <= tol;
}

using Regions = std::vector<SpeechDetector::Region>;
using Windows = std::vector<std::pair<double, double>>;

// ---------------------------------------------------------------------------------------------------------------------

static void test_windows()
{
	Regions regions = { { 0.0, 0.3 }, { 1.0, 2.0 }, { 10.0, 13.0 }, { 20.0, 23.2 } };
	auto w = make_speaker_windows(regions, 1.5, 0.75);
	check(w.size() == 1 + 3 + 4, "windows: none in a short region, one in a region of 1 s, 3 and 4 in longer ones");
	if (w.size() != 8)
		return;
	check(close(w[0].first, 1.0) && close(w[0].second, 2.0), "a region no longer than the window is one window");
	check(close(w[1].first, 10.0) && close(w[2].first, 10.75) && close(w[3].first, 11.5) && close(w[3].second, 13.0),
	      "windows every 0.75 s, the last one ending at the end of the region");
	check(close(w[6].first, 21.5) && close(w[7].first, 21.7) && close(w[7].second, 23.2),
	      "an extra window ends at the end of the region when the step does not reach it");
	bool threw = false;
	try { make_speaker_windows(regions, 1.5, 0); } catch (std::invalid_argument &) { threw = true; }
	check(threw, "a step of 0 is refused");
}

// ---------------------------------------------------------------------------------------------------------------------

// Synthetic embeddings: one random unit centre per speaker, and noisy unit vectors around it. `truth` gives the speaker
// of each embedding.
static std::vector<float> synthetic(const std::vector<int> &truth, int dim, double noise, uint32_t seed)
{
	std::mt19937 gen(seed);
	std::normal_distribution<double> normal(0.0, 1.0);
	int k = 0;
	for (int t : truth) k = std::max(k, t + 1);
	std::vector<std::vector<double>> centres(static_cast<size_t>(k), std::vector<double>(static_cast<size_t>(dim)));
	for (auto &c : centres)
	{
		double norm = 0;
		for (auto &v : c) { v = normal(gen); norm += v * v; }
		for (auto &v : c) v /= std::sqrt(norm);
	}
	std::vector<float> out;
	for (int t : truth)
	{
		std::vector<double> v(static_cast<size_t>(dim));
		double norm = 0;
		for (int j = 0; j < dim; j++)
		{
			v[size_t(j)] = centres[size_t(t)][size_t(j)] + noise * normal(gen);
			norm += v[size_t(j)] * v[size_t(j)];
		}
		for (auto x : v) out.push_back(float(x / std::sqrt(norm)));
	}
	return out;
}

// Speakers taking turns of random lengths, as in a conversation; numbered by first appearance.
static std::vector<int> conversation(int n, int k, uint32_t seed)
{
	std::mt19937 gen(seed);
	std::vector<int> truth;
	int speaker = 0, next_new = 1;
	while (int(truth.size()) < n)
	{
		int len = 3 + int(gen() % 12);
		for (int i = 0; i < len && int(truth.size()) < n; i++)
			truth.push_back(speaker);
		int other = int(gen() % uint32_t(std::min(k, next_new + 1)));
		if (other == speaker) other = (speaker + 1) % std::min(k, next_new + 1);
		if (other == next_new && next_new < k) next_new++;
		speaker = other;
	}
	return truth;
}

static int errors(const std::vector<int> &a, const std::vector<int> &b)
{
	int n = 0;
	for (size_t i = 0; i < a.size(); i++)
		n += a[i] != b[i];
	return n;
}

static void test_clustering()
{
	const int dim = 32;
	for (int k : { 2, 3, 4 })
	{
		auto truth = conversation(240, k, 10 + uint32_t(k));
		auto emb = synthetic(truth, dim, 0.15, 20 + uint32_t(k));
		auto labels = cluster_speakers(emb, dim, k);
		check(labels.size() == truth.size() && errors(labels, truth) == 0,
		      std::to_string(k) + " well-separated speakers found exactly, numbered by first appearance");
	}

	// Noisy embeddings (the noise is about twice as long as the speaker's direction): a sanity check, at most 10 %
	// wrong (18 of 300 when written); agreement with the reference implementation is checked on real embeddings by
	// tools/diarize_turns.cpp. The same input gives the same result twice.
	auto truth = conversation(300, 3, 7);
	auto emb = synthetic(truth, dim, 0.35, 8);
	auto a = cluster_speakers(emb, dim, 3);
	auto b = cluster_speakers(emb, dim, 3);
	check(errors(a, truth) <= 30, "noisy embeddings: " + std::to_string(errors(a, truth)) + " errors in 300 windows");
	check(a == b, "the same input gives the same labels");

	// More windows than the spectral clustering takes: the others go to the nearest centroid.
	auto big_truth = conversation(1500, 2, 3);
	auto big = synthetic(big_truth, dim, 0.2, 4);
	auto big_labels = cluster_speakers(big, dim, 2);
	check(errors(big_labels, big_truth) == 0, "1,500 windows (more than 1,000): all assigned correctly");

	auto one = cluster_speakers(emb, dim, 1);
	check(std::all_of(one.begin(), one.end(), [](int l) { return l == 0; }), "k = 1: a single speaker");
	std::vector<float> three(emb.begin(), emb.begin() + 3 * dim);
	check(cluster_speakers(three, dim, 4) == std::vector<int>({ 0, 1, 2 }), "k >= n: one speaker per window");
	check(cluster_speakers({}, dim, 2).empty(), "no window, no label");
	bool threw = false;
	try { cluster_speakers(std::span(emb.data(), size_t(dim) + 1), dim, 2); } catch (std::invalid_argument &) { threw = true; }
	check(threw, "embeddings that are not a whole number of rows are refused");
}

// ---------------------------------------------------------------------------------------------------------------------

static bool covers(const std::vector<SpeakerTurn> &turns, const Regions &regions)
{
	// Sorted, touching within each region, exactly covering it.
	size_t t = 0;
	for (auto &r : regions)
	{
		if (t >= turns.size() || turns[t].start != r.start)
			return false;
		while (t + 1 < turns.size() && turns[t + 1].start < r.end)
		{
			if (turns[t].end != turns[t + 1].start || turns[t].end <= turns[t].start)
				return false;
			t++;
		}
		if (turns[t].end != r.end)
			return false;
		t++;
	}
	return t == turns.size();
}

static void test_turns()
{
	// Overlapping windows: the change of speaker falls between the centres of the last window of one speaker and the
	// first of the other (frames covered by both go to the nearest centre; the exact tie to the lower label).
	Regions region = { { 0.0, 6.0 } };
	Windows w;
	for (int i = 0; i < 7; i++)
		w.emplace_back(0.75 * i, 0.75 * i + 1.5);
	std::vector<int> labels = { 0, 0, 0, 1, 1, 1, 1 };
	auto turns = make_turns(region, w, labels, 0.5);
	check(turns.size() == 2 && turns[0].speaker == 0 && turns[1].speaker == 1 && close(turns[0].end, 2.63, 1e-6),
	      "voting: the change of speaker is halfway between the centres (2.63 s)");
	check(covers(turns, region), "the turns tile the region and touch at the change of speaker");

	turns = make_turns(region, w, labels, 3.0);
	check(turns.size() == 1 && turns[0].speaker == 1, "min_turn 3 s: the shorter run joins its only neighbour");

	// Non-overlapping windows: runs of 1.6, 0.3 and 2.1 s; the short run goes to the longer neighbour.
	Regions r4 = { { 0.0, 4.0 } };
	Windows w3 = { { 0.0, 1.6 }, { 1.6, 1.9 }, { 1.9, 4.0 } };
	turns = make_turns(r4, w3, std::vector<int>({ 0, 1, 2 }), 0.5);
	check(turns.size() == 2 && turns[0].speaker == 0 && close(turns[0].end, 1.6, 1e-6) && turns[1].speaker == 2,
	      "a short run joins the longer neighbour (right)");
	Windows w3b = { { 0.0, 2.1 }, { 2.1, 2.4 }, { 2.4, 4.0 } };
	turns = make_turns(r4, w3b, std::vector<int>({ 0, 1, 2 }), 0.5);
	check(turns.size() == 2 && turns[0].speaker == 0 && close(turns[0].end, 2.4, 1e-6) && turns[1].speaker == 2,
	      "a short run joins the longer neighbour (left)");
	Windows w3c = { { 0.0, 1.8 }, { 1.8, 2.2 }, { 2.2, 4.0 } };
	turns = make_turns(r4, w3c, std::vector<int>({ 0, 1, 2 }), 0.5);
	check(turns.size() == 2 && turns[0].speaker == 0 && close(turns[0].end, 2.2, 1e-6),
	      "neighbours of equal length: the short run joins the left one");
	turns = make_turns(r4, w3, std::vector<int>({ 0, 1, 2 }), 0.0);
	check(turns.size() == 3, "min_turn 0: every run is kept");

	// Two runs of the same speaker separated by a short run are merged into one turn.
	Windows w5 = { { 0.0, 1.0 }, { 1.0, 1.2 }, { 1.2, 4.0 } };
	turns = make_turns(r4, w5, std::vector<int>({ 0, 1, 0 }), 0.5);
	check(turns.size() == 1 && turns[0].speaker == 0 && covers(turns, r4), "runs of one speaker on both sides merge");

	// A region that no window overlaps takes the speaker of the nearest window; a frame that no window covers, that of
	// the nearest centre.
	Regions two = { { 0.0, 2.0 }, { 2.5, 2.8 }, { 10.0, 10.3 } };
	Windows w2 = { { 0.0, 1.5 }, { 0.5, 2.0 } };
	turns = make_turns(two, w2, std::vector<int>({ 0, 1 }), 0.5);
	check(turns.size() == 4 && turns[2].speaker == 1 && turns[3].speaker == 1 && covers(turns, two),
	      "regions without a window take the speaker of the nearest window");
	Regions gap = { { 0.0, 4.0 } };
	Windows partial = { { 0.0, 1.5 } };
	turns = make_turns(gap, partial, std::vector<int>({ 0 }), 0.5);
	check(turns.size() == 1 && turns[0].speaker == 0 && covers(turns, gap), "frames without a window are covered too");

	// Region boundaries are kept exactly, even when they are not on the 10 ms grid.
	Regions odd = { { 0.123, 1.457 }, { 1.457, 3.0 } };
	Windows wo = { { 0.123, 1.457 }, { 1.5, 3.0 } };
	turns = make_turns(odd, wo, std::vector<int>({ 0, 1 }), 0.5);
	check(covers(turns, odd), "turns start and end exactly at the region boundaries");

	check(make_turns(region, Windows(), std::vector<int>(), 0.5).empty(), "no window, no turn");
	bool threw = false;
	try { make_turns(region, w, std::vector<int>({ 0 }), 0.5); } catch (std::invalid_argument &) { threw = true; }
	check(threw, "one label per window is required");
}

// ---------------------------------------------------------------------------------------------------------------------

static void test_pipeline()
{
	// Regions of a conversation between 2 speakers who alternate every region: windows, embeddings, labels, turns.
	Regions regions;
	std::vector<int> region_speaker;
	double t = 0.5;
	for (int i = 0; i < 40; i++)
	{
		double len = 1.0 + (i * 7 % 5);
		regions.push_back({ t, t + len });
		region_speaker.push_back(i % 2);
		t += len + 0.4;
	}
	auto windows = make_speaker_windows(regions, 1.5, 0.75);
	std::vector<int> truth;
	for (auto &w : windows)
		for (size_t r = 0; r < regions.size(); r++)
			if (w.first >= regions[r].start && w.second <= regions[r].end) { truth.push_back(region_speaker[r]); break; }
	auto emb = synthetic(truth, 32, 0.2, 99);
	auto labels = cluster_speakers(emb, 32, 2);
	auto turns = make_turns(regions, windows, labels, 0.5);
	bool right = turns.size() == regions.size();
	for (size_t i = 0; right && i < turns.size(); i++)
		right = turns[i].speaker == region_speaker[i];
	check(right && covers(turns, regions), "2 alternating speakers: one turn per region, each with the right speaker");
}

int main()
{
	test_windows();
	test_clustering();
	test_turns();
	test_pipeline();
	std::printf("\n%s\n", g_failures == 0 ? "speaker clustering: all tests passed" : "speaker clustering: SOME TESTS FAILED");
	return g_failures == 0 ? 0 : 1;
}
