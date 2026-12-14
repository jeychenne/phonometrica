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
 * Purpose: test of the Kaldi log mel filterbank (phon/application/fbank.cpp), the front end of the speaker model.     *
 *                                                                                                                     *
 *     test_fbank TEST_DATA_DIR [REFERENCE_DIR]                                                                        *
 *                                                                                                                     *
 * Without a reference folder (ctest): frame counts, a pure tone, silence, independence of the frames, mean            *
 * subtraction, and TEST_DATA_DIR/vowel_f500_1500_2500.fbank, the torchaudio filterbank of vowel_f500_1500_2500.wav    *
 * (float32, frames x 80, from tools/speaker_reference.py). With a reference folder from tools/speaker_reference.py,   *
 * also every sound of its index.txt. The filterbank must be within 1e-3 of torchaudio.                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>
#include <sndfile.h>
#include <phon/application/fbank.hpp>

using namespace phonometrica;

static int g_failures = 0;
static constexpr double tolerance = 1e-3;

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

static bool read_wav(const std::string &path, std::vector<float> &out)
{
	SF_INFO info{};
	SNDFILE *f = sf_open(path.c_str(), SFM_READ, &info);
	if (!f)
		return false;
	bool ok = info.channels == 1 && info.samplerate == 16000;
	if (ok)
	{
		out.resize(size_t(info.frames));
		ok = sf_readf_float(f, out.data(), info.frames) == info.frames;
	}
	sf_close(f);
	return ok;
}

static double max_diff(const std::vector<float> &a, const std::vector<float> &b)
{
	if (a.size() != b.size())
		return INFINITY;
	double d = 0;
	for (size_t i = 0; i < a.size(); i++)
		d = std::max(d, std::abs(double(a[i]) - double(b[i])));
	return d;
}

static std::string fmt(const char *format, double x)
{
	char buf[64];
	std::snprintf(buf, sizeof buf, format, x);
	return buf;
}

static void compare(const Fbank &fbank, const std::string &name, const std::vector<float> &samples,
                    const std::vector<float> &reference)
{
	std::vector<float> features;
	fbank.compute(samples, features);
	size_t frames = fbank.frame_count(samples.size());
	check(reference.size() == frames * 80, name + ": " + std::to_string(frames) + " frames, as torchaudio");
	double d = max_diff(features, reference);
	check(d <= tolerance, name + ": max |diff| with torchaudio " + fmt("%.2e", d));
}

static void model_free_checks(const Fbank &fbank)
{
	check(fbank.bins() == 80 && fbank.frame_size() == 400 && fbank.frame_step() == 160,
	      "80 bins, frames of 400 samples every 160");
	check(fbank.frame_count(0) == 0 && fbank.frame_count(399) == 0, "no frame in a signal shorter than one frame");
	check(fbank.frame_count(400) == 1 && fbank.frame_count(559) == 1 && fbank.frame_count(560) == 2,
	      "frames that fit entirely in the signal (snip_edges)");

	// Silence: every energy is floored at the float epsilon.
	std::vector<float> silence(1600, 0.0f), features;
	fbank.compute(silence, features);
	const float floor = std::log(std::numeric_limits<float>::epsilon());
	bool all_floor = !features.empty();
	for (float v : features)
		all_floor = all_floor && v == floor;
	check(all_floor, "silence gives log(float epsilon) everywhere");

	// A 1 kHz tone: the largest energy is in the filter centred nearest to 1 kHz.
	std::vector<float> tone(8000);
	for (size_t i = 0; i < tone.size(); i++)
		tone[i] = float(0.3 * std::sin(2 * std::numbers::pi * 1000.0 * double(i) / 16000.0));
	fbank.compute(tone, features);
	auto mel = [](double f) { return 1127.0 * std::log(1.0 + f / 700.0); };
	double lo = mel(20), delta = (mel(8000) - lo) / 81;
	int expected = int(std::lround((mel(1000) - lo) / delta)) - 1;
	int best = 0;
	for (int b = 1; b < 80; b++)
		if (features[size_t(10 * 80 + b)] > features[size_t(10 * 80 + best)])
			best = b;
	check(std::abs(best - expected) <= 1, "1 kHz tone peaks in filter " + std::to_string(best) + " (expected " +
	      std::to_string(expected) + ")");

	// Frames are independent: the filterbank of a stretch starting on the frame grid is a slice of the whole.
	std::vector<float> whole, part;
	fbank.compute(tone, whole);
	std::vector<float> stretch(tone.begin() + 1600, tone.begin() + 5000);
	fbank.compute(stretch, part);
	std::vector<float> slice(whole.begin() + 10 * 80, whole.begin() + 10 * 80 + long(part.size()));
	check(max_diff(part, slice) == 0, "a stretch starting on the frame grid gives a slice of the whole");

	// Mean subtraction.
	Fbank::subtract_mean(whole, 80);
	double worst = 0;
	size_t nframe = whole.size() / 80;
	for (size_t b = 0; b < 80; b++)
	{
		double m = 0;
		for (size_t f = 0; f < nframe; f++)
			m += whole[f * 80 + b];
		worst = std::max(worst, std::abs(m / double(nframe)));
	}
	check(worst < 1e-4, "subtract_mean leaves each bin with a zero mean");
}

int main(int argc, char *argv[])
{
	if (argc < 2 || argc > 3)
	{
		std::fprintf(stderr, "usage: test_fbank TEST_DATA_DIR [REFERENCE_DIR]\n");
		return 2;
	}
	Fbank fbank;
	model_free_checks(fbank);

	std::string data = argv[1];
	std::vector<float> samples, reference;
	bool ok = read_wav(data + "/vowel_f500_1500_2500.wav", samples) &&
	          read_raw(data + "/vowel_f500_1500_2500.fbank", reference);
	check(ok, "read the test vowel and its torchaudio filterbank");
	if (ok)
		compare(fbank, "vowel_f500_1500_2500", samples, reference);

	if (argc == 3)
	{
		std::string dir = argv[2];
		std::ifstream index(dir + "/index.txt");
		check(bool(index), "read " + dir + "/index.txt");
		std::string line;
		while (std::getline(index, line))
		{
			std::istringstream fields(line);
			std::string name;
			size_t nsample = 0, nframe = 0;
			if (!(fields >> name >> nsample >> nframe))
				continue;
			bool read = read_raw(dir + "/" + name + ".pcm", samples) && read_raw(dir + "/" + name + ".fbank", reference);
			check(read && samples.size() == nsample && reference.size() == nframe * 80, name + ": read the reference");
			if (read)
				compare(fbank, name, samples, reference);
		}
	}

	std::printf("\n%s\n", g_failures == 0 ? "fbank: all tests passed" : "fbank: SOME TESTS FAILED");
	return g_failures == 0 ? 0 : 1;
}
