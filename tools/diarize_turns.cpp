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
 * Purpose: speaker turns from the embeddings of the speaker separation spike, to compare the C++ clustering and turns *
 * (phon/application/speaker_clustering.cpp) with the Python reference (development tool).                            *
 *                                                                                                                     *
 *     python tools/diarize_spike.py dump --model resnet34 --out DIR                                                   *
 *     diarize_turns DIR [min_turn]                                                                                    *
 *     python tools/diarize_spike.py eval --model resnet34 --min-turn 0.5 --by-k --cpp-turns DIR                       *
 *                                                                                                                     *
 * For each recording of DIR/index.txt, recomputes the windows from the speech regions (they must be those of the      *
 * spike), clusters the embeddings, compares the labels with the spike's (agreement under the best permutation of the  *
 * speakers), and writes DIR/NAME.turns.tsv (start, end, speaker), which the spike scores.                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>
#include <phon/application/speaker_clustering.hpp>

using namespace phonometrica;

template<typename T>
static std::vector<T> read_raw(const std::string &path)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	if (!in)
	{
		std::fprintf(stderr, "cannot read %s\n", path.c_str());
		std::exit(2);
	}
	std::vector<T> out(size_t(in.tellg()) / sizeof(T));
	in.seekg(0);
	in.read(reinterpret_cast<char *>(out.data()), std::streamsize(out.size() * sizeof(T)));
	return out;
}

// Share of labels that agree under the best permutation of the speakers.
static double agreement(const std::vector<int> &a, const std::vector<int> &b, int k)
{
	if (a.empty())
		return 1;
	std::vector<int> perm(static_cast<size_t>(k));
	std::iota(perm.begin(), perm.end(), 0);
	size_t best = 0;
	do
	{
		size_t same = 0;
		for (size_t i = 0; i < a.size(); i++)
			same += a[i] < k && perm[size_t(a[i])] == b[i];
		best = std::max(best, same);
	} while (std::next_permutation(perm.begin(), perm.end()));
	return double(best) / double(a.size());
}

int main(int argc, char *argv[])
{
	if (argc < 2 || argc > 3)
	{
		std::fprintf(stderr, "usage: diarize_turns DIR [min_turn]\n");
		return 2;
	}
	const std::string dir = argv[1];
	const double min_turn = argc == 3 ? std::atof(argv[2]) : 0.5;
	std::ifstream index(dir + "/index.txt");
	std::string line;
	size_t total = 0, same = 0, files = 0, window_mismatch = 0;
	double worst = 1, slowest = 0, total_time = 0;
	std::string worst_name, slowest_name;
	while (std::getline(index, line))
	{
		std::istringstream fields(line);
		std::string name;
		int k = 0;
		size_t n = 0, dim = 0;
		if (!(fields >> name >> k >> n >> dim))
			continue;
		auto emb = read_raw<float>(dir + "/" + name + ".emb");
		auto raw_win = read_raw<double>(dir + "/" + name + ".win");
		auto raw_reg = read_raw<double>(dir + "/" + name + ".regions");
		auto py = read_raw<int32_t>(dir + "/" + name + ".pylabels");

		std::vector<SpeechDetector::Region> regions;
		for (size_t i = 0; i + 1 < raw_reg.size(); i += 2)
			regions.push_back({ raw_reg[i], raw_reg[i + 1] });
		std::vector<std::pair<double, double>> windows;
		for (size_t i = 0; i + 1 < raw_win.size(); i += 2)
			windows.emplace_back(raw_win[i], raw_win[i + 1]);

		auto mine = make_speaker_windows(regions, 1.5, 0.75);
		bool same_windows = mine.size() == windows.size();
		for (size_t i = 0; same_windows && i < mine.size(); i++)
			same_windows = std::abs(mine[i].first - windows[i].first) < 1e-9 &&
			               std::abs(mine[i].second - windows[i].second) < 1e-9;
		window_mismatch += !same_windows;

		auto t0 = std::chrono::steady_clock::now();
		std::vector<int> labels = (dim > 0) ? cluster_speakers(emb, int(dim), k) : std::vector<int>();
		auto turns = make_turns(regions, windows, labels, min_turn);
		double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		total_time += elapsed;
		if (elapsed > slowest) { slowest = elapsed; slowest_name = name; }

		double agree = agreement(labels, std::vector<int>(py.begin(), py.end()), k);
		same += size_t(std::lround(agree * double(labels.size())));
		total += labels.size();
		if (agree < worst) { worst = agree; worst_name = name; }
		files++;

		std::ofstream out(dir + "/" + name + ".turns.tsv");
		for (auto &t : turns)
			out << t.start << '\t' << t.end << '\t' << t.speaker << '\n';
		std::printf("%-10s K=%d %5zu windows  agreement %6.2f%%  %s  %.2f s\n", name.c_str(), k, n, 100 * agree,
		            same_windows ? "windows ok" : "WINDOWS DIFFER", elapsed);
	}
	std::printf("\n%zu files, %zu windows: labels agree on %.3f%% (worst %.2f%% for %s); windows differ in %zu files; "
	            "clustering and turns %.1f s in all, slowest %.2f s (%s)\n", files, total,
	            100.0 * double(same) / double(std::max<size_t>(1, total)), 100 * worst, worst_name.c_str(),
	            window_mismatch, total_time, slowest, slowest_name.c_str());
	return window_mismatch == 0 ? 0 : 1;
}
