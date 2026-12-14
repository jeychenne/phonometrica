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
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: check of the ggml port of the speaker embedding model against the original (onnxruntime).                 *
 *                                                                                                                     *
 *     test_speaker_embedder MODEL.gguf REFERENCE_DIR [THREADS]                                                        *
 *                                                                                                                     *
 * REFERENCE_DIR is written by tools/speaker_reference.py. For every window of every sound, the embedding must have a  *
 * cosine similarity of at least 0.999 with the reference. Also checks that the order of the windows does not change   *
 * the result, that invalid windows are refused, and reports the speed. Needs a model, so it is built on demand        *
 * (target test_speaker_embedder) and not run by ctest.                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <phon/application/speaker_embedder.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

template<typename T>
static bool read_raw(const std::string &path, std::vector<T> &out)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	if (!in)
		return false;
	auto size = size_t(in.tellg());
	out.resize(size / sizeof(T));
	in.seekg(0);
	in.read(reinterpret_cast<char *>(out.data()), std::streamsize(out.size() * sizeof(T)));
	return bool(in);
}

static std::string fmt(const char *format, double x)
{
	char buf[64];
	std::snprintf(buf, sizeof buf, format, x);
	return buf;
}

int main(int argc, char *argv[])
{
	if (argc < 3 || argc > 4)
	{
		std::fprintf(stderr, "usage: test_speaker_embedder MODEL.gguf REFERENCE_DIR [THREADS]\n");
		return 2;
	}
	if (!SpeakerEmbedder::available())
	{
		std::fprintf(stderr, "this build has no ggml runtime\n");
		return 2;
	}
	const int threads = argc == 4 ? std::atoi(argv[3]) : 0;
	SpeakerEmbedder embedder(argv[1], threads);
	const size_t D = size_t(embedder.dimension());
	check(D == 256 && embedder.sample_rate() == 16000, "256-dimensional embeddings of 16 kHz audio");
	check(std::abs(embedder.window() - 1.5) < 1e-6 && std::abs(embedder.step() - 0.75) < 1e-6,
	      "window 1.5 s and step 0.75 s from the model file");
	std::printf("model: %s (%s), shortest window %zu samples\n", embedder.name().c_str(), embedder.license().c_str(),
	            embedder.min_window());

	std::string dir = argv[2];
	std::ifstream index(dir + "/index.txt");
	check(bool(index), "read " + dir + "/index.txt");
	std::string line;
	double total_audio = 0, total_time = 0;
	size_t total_windows = 0;
	double worst = 1;
	while (std::getline(index, line))
	{
		std::istringstream fields(line);
		std::string name;
		size_t nsample = 0, nframe = 0, nwin = 0, dim = 0;
		if (!(fields >> name >> nsample >> nframe >> nwin >> dim))
			continue;
		std::vector<float> samples, reference;
		std::vector<int64_t> raw_windows;
		bool read = read_raw(dir + "/" + name + ".pcm", samples) && read_raw(dir + "/" + name + ".win", raw_windows) &&
		            read_raw(dir + "/" + name + ".emb", reference);
		check(read && samples.size() == nsample && raw_windows.size() == 2 * nwin && reference.size() == nwin * dim &&
		      dim == D, name + ": read the reference");
		if (!read)
			continue;
		std::vector<std::pair<size_t, size_t>> windows;
		for (size_t i = 0; i < nwin; i++)
			windows.emplace_back(size_t(raw_windows[2 * i]), size_t(raw_windows[2 * i + 1]));

		auto t0 = std::chrono::steady_clock::now();
		auto emb = embedder.embed(samples, windows);
		double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		total_time += elapsed;
		total_windows += nwin;
		total_audio += double(nsample) / 16000.0;

		double min_cos = 1, max_norm_err = 0;
		for (size_t i = 0; i < nwin; i++)
		{
			double dot = 0, norm = 0;
			for (size_t j = 0; j < D; j++)
			{
				dot += double(emb[i * D + j]) * reference[i * D + j];
				norm += double(emb[i * D + j]) * emb[i * D + j];
			}
			min_cos = std::min(min_cos, dot);
			max_norm_err = std::max(max_norm_err, std::abs(std::sqrt(norm) - 1));
		}
		worst = std::min(worst, min_cos);
		check(max_norm_err < 1e-5, name + ": embeddings are L2-normalised");
		check(min_cos >= 0.999, name + ": " + std::to_string(nwin) + " windows, min cosine with onnxruntime " +
		      fmt("%.7f", min_cos));

		// The same windows in reverse order give the same embeddings (batching does not mix windows).
		std::vector<std::pair<size_t, size_t>> reversed(windows.rbegin(), windows.rend());
		auto emb2 = embedder.embed(samples, reversed);
		double max_diff = 0;
		for (size_t i = 0; i < nwin; i++)
			for (size_t j = 0; j < D; j++)
				max_diff = std::max(max_diff, std::abs(double(emb2[(nwin - 1 - i) * D + j]) - emb[i * D + j]));
		check(max_diff < 1e-5, name + ": the order of the windows does not change the result " +
		      fmt("(max |diff| %.1e)", max_diff));
	}

	// Invalid windows.
	std::vector<float> noise(16000, 0.01f);
	auto refused = [&](std::pair<size_t, size_t> w) {
		try { embedder.embed(noise, std::span(&w, 1)); }
		catch (std::invalid_argument &) { return true; }
		return false;
	};
	check(refused({ 0, 16001 }) && refused({ 100, 100 }) && refused({ 0, embedder.min_window() - 1 }),
	      "windows outside the samples, empty or too short are refused");
	std::pair<size_t, size_t> shortest(0, embedder.min_window());
	auto e = embedder.embed(noise, std::span(&shortest, 1));
	check(e.size() == D && std::isfinite(e[0]), "the shortest window gives a finite embedding");

	// Cancellation.
	bool cancelled = false;
	try { embedder.embed(noise, std::span(&shortest, 1), [] { return true; }); }
	catch (std::runtime_error &) { cancelled = true; }
	check(cancelled, "cancellation throws");

	std::printf("\n%zu windows in %.2f s (%.1f ms per window, %.0fx real time over %.1f s of audio), worst cosine %.7f\n",
	            total_windows, total_time, 1000 * total_time / double(std::max<size_t>(1, total_windows)),
	            total_audio / std::max(1e-9, total_time), total_audio, worst);
	std::printf("%s\n", g_failures == 0 ? "speaker embedder: all tests passed" : "speaker embedder: SOME TESTS FAILED");
	return g_failures == 0 ? 0 : 1;
}
