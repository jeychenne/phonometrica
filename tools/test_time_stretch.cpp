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
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the time stretcher used for slower playback (phon/application/time_stretch.cpp): a       *
 * harmonic tone played at another speed keeps its pitch and its level and lasts as long as it should, the playhead    *
 * follows the source, and playback stops at the end of the range.                                                     *
 *                                                                                                                     *
 * With a path to a sound file and a speed as arguments, it writes the stretched sound next to it instead (to listen   *
 * to the result): test_time_stretch input.wav 0.6                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/time_stretch.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static void writeWav(const fs::path &path, const std::vector<double> &samples, uint32_t rate)
{
	uint32_t data_size = uint32_t(samples.size() * 2);
	std::ofstream out(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char *>(&v), 2); };
	out << "RIFF"; u32(36 + data_size); out << "WAVE";
	out << "fmt "; u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
	out << "data"; u32(data_size);
	for (double s : samples)
		u16(uint16_t(int16_t(std::lround(std::clamp(s, -1.0, 1.0) * 32000))));
}

// Stretch the samples [start, end) of a sound, numbered from 1, at a speed; also records the playhead after each block.
static std::vector<double> stretch(const Sound &sound, double speed, int64_t start, int64_t end,
                                   std::vector<int64_t> *positions = nullptr)
{
	TimeStretcher stretcher;
	stretcher.prepare(&sound);
	stretcher.set_speed(speed);
	stretcher.start(start, end);
	std::vector<double> out, left(512), right(512);
	while (!stretcher.finished())
	{
		auto n = stretcher.render(left.data(), right.data(), 512);
		out.insert(out.end(), left.begin(), left.begin() + n);
		if (positions)
			positions->push_back(stretcher.position());
		if (n == 0)
			break;
	}
	return out;
}

// Frequency from upward zero crossings, over [from, to).
static double frequency(const std::vector<double> &x, size_t from, size_t to, double rate)
{
	size_t first = 0, last = 0, count = 0;
	for (size_t i = from + 1; i < to; i++)
	{
		if (x[i - 1] < 0 && x[i] >= 0)
		{
			if (count == 0) first = i;
			last = i;
			count++;
		}
	}
	return count > 1 ? (count - 1) * rate / double(last - first) : 0;
}

static double rms(const std::vector<double> &x, size_t from, size_t to)
{
	double sum = 0;
	for (size_t i = from; i < to; i++)
		sum += x[i] * x[i];
	return std::sqrt(sum / double(to - from));
}

int main(int argc, char **argv)
{
	// Documents are classes of the scripting engine: they need it to be created.
	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	if (argc == 3)
	{
		auto sound = Handle<Sound>::make(nullptr, String(argv[1]));
		sound->open();
		double speed = std::atof(argv[2]);
		auto out = stretch(*sound, speed, 1, sound->nframes() + 1);
		auto path = fs::path(argv[1]);
		auto target = path.parent_path() / (path.stem().string() + "_x" + argv[2] + ".wav");
		writeWav(target, out, uint32_t(sound->sample_rate()));
		std::printf("Wrote %s (%.2f s)\n", target.string().c_str(), out.size() / double(sound->sample_rate()));
		return 0;
	}

	// A 200 Hz tone with harmonics, like a steady vowel: 1 second at 16 kHz.
	const uint32_t rate = 16000;
	const double f0 = 200;
	std::vector<double> tone(rate);
	for (size_t i = 0; i < tone.size(); i++)
	{
		double t = double(i) / rate;
		tone[i] = 0.5 * std::sin(2 * M_PI * f0 * t) + 0.25 * std::sin(2 * M_PI * 2 * f0 * t) + 0.12 * std::sin(2 * M_PI * 3 * f0 * t);
	}
	auto dir = fs::temp_directory_path() / "phon_test_time_stretch";
	fs::create_directories(dir);
	auto wav = dir / "tone.wav";
	writeWav(wav, tone, rate);
	auto sound = Handle<Sound>::make(nullptr, String(wav.string().c_str()));
	sound->open();
	auto original = std::vector<double>(tone.begin(), tone.end());
	double f_original = frequency(original, 0, original.size(), rate);
	double level = rms(original, 0, original.size());

	for (double speed : { 0.5, 0.75, 1.5 })
	{
		std::vector<int64_t> positions;
		auto out = stretch(*sound, speed, 1, sound->nframes() + 1, &positions);
		double expected = tone.size() / speed;
		char label[64];
		std::snprintf(label, sizeof label, "speed %.2f: ", speed);
		std::string at = label;

		check(std::fabs(out.size() - expected) < 0.03 * rate, at + "lasts the expected time");
		// Leave out the fade-in of the first frame and the fade-out of the last one.
		size_t from = size_t(0.05 * rate), to = out.size() - size_t(0.05 * rate);
		double f = frequency(out, from, to, rate);
		check(std::fabs(f - f_original) < 0.01 * f_original, at + "keeps the pitch (" + std::to_string(int(std::lround(f))) + " Hz)");
		bool steady = true;
		for (size_t i = from; i + 800 < to; i += 800)
			steady &= std::fabs(rms(out, i, i + 800) / level - 1.0) < 0.12;
		check(steady, at + "keeps the level (every 50 ms)");
		bool monotonic = true;
		for (size_t i = 1; i < positions.size(); i++)
			monotonic &= positions[i] >= positions[i - 1];
		check(monotonic && positions.back() == int64_t(tone.size()) + 1, at + "the playhead moves forward to the end");
		// After each block, the playhead is where the output so far takes the source, within a frame (30 ms).
		double worst = 0;
		for (size_t i = 0; i < positions.size(); i++)
		{
			double expected_position = 1 + std::min(double(tone.size()), double((i + 1) * 512) * speed);
			worst = std::max(worst, std::fabs(double(positions[i]) - expected_position));
		}
		check(worst <= 0.03 * rate, at + "the playhead follows the source (within " + std::to_string(int(std::lround(worst * 1000 / rate))) + " ms)");
	}

	// A range: playback stops at its end, and nothing from outside it is heard.
	{
		auto out = stretch(*sound, 0.6, int64_t(0.25 * rate) + 1, int64_t(0.5 * rate) + 1);
		check(std::fabs(out.size() - 0.25 * rate / 0.6) < 0.03 * rate, "range: plays only the range, slowed down");
	}

	fs::remove_all(dir);
	std::printf("%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
