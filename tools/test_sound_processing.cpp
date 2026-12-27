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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of sound processing (phon/analysis/fir_filter.cpp and process_sound in                       *
 * phon/application/annotation_ops.cpp):                                                                               *
 *                                                                                                                     *
 *   * the filter design: gain in the passband, at the cutoff (-6 dB) and in the stopband, for the four types and for  *
 *     a cascade; the validation of impossible specifications;                                                         *
 *   * the streaming convolver: identical to a direct convolution whatever the size of the chunks it is fed, aligned  *
 *     with its input (no delay) and of the same length;                                                               *
 *   * process_sound on synthetic stereo files: mixing to mono, picking a channel, resampling down and up, filtering   *
 *     (sines that must be kept are kept in phase, the others removed), clipping, cancellation, errors;               *
 *   * the gain stage of process_sound: change of level, peak and intensity scaling (measured after the other steps);  *
 *   * anonymize_sound (silence, tone, formula, low-pass; ramps; merged spans), find_labelled_spans and                *
 *     anonymize_annotation on a TextGrid;                                                                             *
 *   * the script functions, by running test/sound/test_sound_processing.phon with the sounds injected as globals.    *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <random>
#include <string>
#include <vector>
#include <sndfile.hh>
#include <phon/runtime.hpp>
#include <fstream>
#include <phon/application/annotation_ops.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/analysis/fir_filter.hpp>

using namespace phonometrica;
using namespace phonometrica::speech;
namespace fs = std::filesystem;

#ifndef PHON_SOURCE_DIR
#define PHON_SOURCE_DIR "."
#endif

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static void check_near(double value, double expected, double tolerance, const std::string &what)
{
	char buffer[256];
	std::snprintf(buffer, sizeof buffer, "%s (%.4g vs %.4g)", what.c_str(), value, expected);
	check(std::isfinite(value) && std::abs(value - expected) <= tolerance, buffer);
}

static double response(const std::vector<double> &h, double rate, double f)
{
	double freqs[] = { f };
	return frequency_response_db(h, rate, freqs)[0];
}

// Largest and smallest gain (dB) over [f1, f2].
static std::pair<double,double> range_db(const std::vector<double> &h, double rate, double f1, double f2)
{
	std::vector<double> freqs;
	for (int i = 0; i <= 400; i++)
		freqs.push_back(f1 + (f2 - f1) * i / 400.0);
	auto r = frequency_response_db(h, rate, freqs);
	return { *std::min_element(r.begin(), r.end()), *std::max_element(r.begin(), r.end()) };
}

static bool throws(const std::function<void()> &f)
{
	try { f(); } catch (std::exception &) { return true; }
	return false;
}

static void test_design()
{
	std::printf("── filter design ──\n");
	const double rate = 16000;

	FilterSpec lp { FilterType::LowPass, 1000, 0, 100, 80 };
	auto h = design_filter(lp, rate);
	check(h.size() % 2 == 1, "kernels have an odd length");
	check(std::equal(h.begin(), h.end(), h.rbegin()), "kernels are symmetric (linear phase)");
	auto pass = range_db(h, rate, 0, 950);
	check(pass.first > -0.01 && pass.second < 0.01, "low-pass: flat passband below 950 Hz");
	check_near(response(h, rate, 1000), -6.02, 0.1, "low-pass: -6 dB at the cutoff");
	check(range_db(h, rate, 1050, 8000).second < -79, "low-pass: at least 80 dB down from 1050 Hz");

	FilterSpec hp { FilterType::HighPass, 300, 0, 100, 80 };
	h = design_filter(hp, rate);
	check(range_db(h, rate, 0, 250).second < -79, "high-pass: at least 80 dB down below 250 Hz");
	check_near(response(h, rate, 300), -6.02, 0.1, "high-pass: -6 dB at the cutoff");
	pass = range_db(h, rate, 350, 8000);
	check(pass.first > -0.01 && pass.second < 0.01, "high-pass: flat passband above 350 Hz");

	FilterSpec bp { FilterType::BandPass, 500, 2000, 100, 60 };
	h = design_filter(bp, rate);
	check(range_db(h, rate, 0, 450).second < -59, "band-pass: 60 dB down below the band");
	check(range_db(h, rate, 2050, 8000).second < -59, "band-pass: 60 dB down above the band");
	pass = range_db(h, rate, 550, 1950);
	check(pass.first > -0.02 && pass.second < 0.02, "band-pass: flat inside the band");

	FilterSpec bs { FilterType::BandStop, 45, 55, 8, 60 };
	h = design_filter(bs, rate);
	check(range_db(h, rate, 49, 51).second < -59, "band-stop (hum notch): 60 dB down at 49-51 Hz");
	pass = range_db(h, rate, 60, 8000);
	check(pass.first > -0.02 && pass.second < 0.02, "band-stop: flat above the notch");
	check_near(response(h, rate, 0), 0, 0.02, "band-stop: unit gain at DC");

	FilterSpec cascade[] = { hp, lp };
	h = design_filters(cascade, rate);
	check(h.size() == design_filter(hp, rate).size() + design_filter(lp, rate).size() - 1,
	      "cascade: the kernels are convolved");
	pass = range_db(h, rate, 350, 950);
	check(pass.first > -0.02 && pass.second < 0.02, "cascade high-pass 300 + low-pass 1000: flat in between");
	check(range_db(h, rate, 0, 250).second < -79 && range_db(h, rate, 1050, 8000).second < -79,
	      "cascade: both stopbands");

	// Default transition: 100 Hz, narrowed to fit.
	check_near(default_transition_width({ FilterType::HighPass, 50 }, rate), 50, 1e-12, "default transition for a 50 Hz high-pass");
	check_near(default_transition_width({ FilterType::LowPass, 7980 }, rate), 20, 1e-9, "default transition near Nyquist");
	check_near(default_transition_width({ FilterType::BandStop, 49, 51 }, rate), 2, 1e-12, "default transition for a narrow band");
	check_near(response(design_filter({ FilterType::HighPass, 50 }, rate), rate, 50), -6.02, 0.1,
	           "a filter with default settings works");

	check(throws([&] { design_filter({ FilterType::LowPass, 8000 }, rate); }), "cutoff at Nyquist is an error");
	check(throws([&] { design_filter({ FilterType::LowPass, -1 }, rate); }), "negative cutoff is an error");
	check(throws([&] { design_filter({ FilterType::BandPass, 2000, 1000 }, rate); }), "inverted band is an error");
	check(throws([&] { design_filter({ FilterType::HighPass, 50, 0, 200 }, rate); }),
	      "transition band below 0 Hz is an error");
	check(throws([&] { design_filter({ FilterType::BandPass, 1000, 1100, 200 }, rate); }),
	      "overlapping transition bands are an error");
	check(throws([&] { design_filter({ FilterType::LowPass, 1000, 0, 0.001 }, rate); }),
	      "an absurdly narrow transition band is an error");
	check(throws([&] { design_filter({ FilterType::LowPass, 1000, 0, 100, 5 }, rate); }),
	      "an attenuation below 20 dB is an error");
}

static void test_hum_filter()
{
	std::printf("── hum filter ──\n");
	for (double rate : { 16000.0, 44100.0 })
	{
		for (double f0 : { 50.0, 60.0 })
		{
			HumSpec hum { f0, 1000 };
			const int count = hum_notch_count(hum, rate);
			auto what = [&](const std::string &s) {
				return std::to_string(int(f0)) + " Hz at " + std::to_string(int(rate)) + " Hz: " + s;
			};
			check(count == int(1000 / f0), what("harmonics up to 1000 Hz included"));
			auto h = design_hum_filter(hum, rate);
			check(h.size() % 2 == 1 && std::equal(h.begin(), h.end(), h.rbegin()), what("odd length, symmetric"));
			double notch = -200, edge = 0, lo = 0, hi = -200;
			for (int k = 1; k <= count; k++)
			{
				notch = std::max(notch, range_db(h, rate, k * f0 - 1, k * f0 + 1).second);
				edge = std::max(edge, std::abs(response(h, rate, k * f0 + 3) + 6.02));
				auto between = range_db(h, rate, k * f0 + 5, (k + 1) * f0 - 5);
				lo = std::min(lo, between.first);
				hi = std::max(hi, between.second);
			}
			auto rest = range_db(h, rate, count * f0 + 5, rate / 2);
			auto low = range_db(h, rate, 0, f0 - 5);
			check(notch < -59, what("60 dB down within 1 Hz of each harmonic (" + std::to_string(notch) + ")"));
			check(edge < 0.1, what("-6 dB at 3 Hz from each harmonic"));
			check(std::min({ lo, rest.first, low.first }) > -0.02 && std::max({ hi, rest.second, low.second }) < 0.02,
			      what("flat everywhere else"));
		}
	}

	check(hum_notch_count({ 60, 5000 }, 8000) == 66, "no notch too close to the Nyquist frequency");
	check(hum_notch_count({ 50, 50 }, 8000) == 1, "the fundamental alone");
	check(throws([&] { design_hum_filter({ 5, 1000 }, 16000); }), "a hum at 5 Hz is an error");
	check(throws([&] { design_hum_filter({ 9000, 10000 }, 16000); }), "a hum above the Nyquist frequency is an error");
	check(throws([&] { design_hum_filter({ 60, 50 }, 16000); }), "a highest harmonic below the hum is an error");
	check(throws([&] { design_hum_filter({ std::nan(""), 1000 }, 16000); }), "nan is an error");

	FilterSpec lp { FilterType::LowPass, 3000 };
	auto h = convolve_kernels(design_filter(lp, 16000), design_hum_filter({ 50, 1000 }, 16000));
	check(response(h, 16000, 100) < -59 && response(h, 16000, 4000) < -79 && std::abs(response(h, 16000, 1525)) < 0.02,
	      "hum filter + low-pass in one kernel");
}

static void test_convolver()
{
	std::printf("── convolver ──\n");
	std::mt19937 gen(42);
	std::normal_distribution<double> noise;
	std::vector<double> x(20000);
	for (auto &v : x) v = noise(gen);

	for (size_t taps : { size_t(3), size_t(101), size_t(5001) })
	{
		std::vector<double> h(taps);
		for (auto &v : h) v = noise(gen);
		const size_t d = (taps - 1) / 2;

		// Direct convolution, delay compensated: y[n] = sum_k h[k] x[n + d - k].
		std::vector<double> expected(x.size(), 0.0);
		for (size_t n = 0; n < x.size(); n++)
		{
			double sum = 0;
			for (size_t k = 0; k < taps; k++)
			{
				auto i = intptr_t(n + d) - intptr_t(k);
				if (i >= 0 && i < intptr_t(x.size())) sum += h[k] * x[size_t(i)];
			}
			expected[n] = sum;
		}

		for (size_t chunk : { size_t(1), size_t(777), size_t(20000) })
		{
			FirConvolver conv(h);
			std::vector<double> y;
			for (size_t i = 0; i < x.size(); i += chunk)
				conv.push(x.data() + i, intptr_t(std::min(chunk, x.size() - i)), y);
			conv.finish(y);
			double err = 0;
			if (y.size() == expected.size())
				for (size_t n = 0; n < y.size(); n++) err = std::max(err, std::abs(y[n] - expected[n]));
			check(y.size() == x.size() && err < 1e-9,
			      "convolver with " + std::to_string(taps) + " taps, chunks of " + std::to_string(chunk) +
			      ": same length, equal to the direct convolution");
		}
	}

	FirConvolver empty(std::vector<double>{ 0.0, 1.0, 0.0 });
	std::vector<double> y;
	empty.finish(y);
	check(y.empty(), "no input, no output");
}

// Interleaved frames of `channels` sines (one per channel) of the given frequencies and amplitude.
static void write_sound(const fs::path &path, int rate, double duration, const std::vector<double> &freqs, double amplitude,
                        int subtype = SF_FORMAT_PCM_16)
{
	const int channels = int(freqs.size());
	SndfileHandle out(path.string().c_str(), SFM_WRITE, SF_FORMAT_WAV | subtype, channels, rate);
	auto n = size_t(duration * rate);
	std::vector<double> frames(n * channels);
	for (size_t i = 0; i < n; i++)
		for (int c = 0; c < channels; c++)
			frames[i * channels + c] = amplitude * std::sin(2 * M_PI * freqs[c] * double(i) / rate);
	out.writef(frames.data(), sf_count_t(n));
}

static std::vector<double> read_channel(const String &path, int channel, int *rate = nullptr, int *channels = nullptr)
{
	SndfileHandle in(path.data());
	std::vector<double> frames(size_t(in.frames()) * in.channels());
	in.readf(frames.data(), in.frames());
	if (rate) *rate = in.samplerate();
	if (channels) *channels = in.channels();
	std::vector<double> x(size_t(in.frames()));
	for (size_t i = 0; i < x.size(); i++) x[i] = frames[i * in.channels() + size_t(channel - 1)];
	return x;
}

// Largest difference between `x` and a sine over the middle of the signal (away from the edge transients).
static double sine_error(const std::vector<double> &x, double rate, double freq, double amplitude)
{
	double err = 0;
	for (size_t i = x.size() / 4; i < 3 * x.size() / 4; i++)
		err = std::max(err, std::abs(x[i] - amplitude * std::sin(2 * M_PI * freq * double(i) / rate)));
	return err;
}

static void test_process(const fs::path &dir, Handle<Sound> stereo)
{
	std::printf("── process_sound ──\n");
	const double rate = 44100, quantum = 2.0 / 32768;   // PCM_16 rounding, twice over
	auto out = [&](const char *name) { return String((dir / name).string().c_str()); };
	auto wav = Sound::Format::WAV;

	SoundProcessing p;
	p.channels = SoundProcessing::Channels::Average;
	auto mono = process_sound(*stereo, out("mono.wav"), wav, p);
	int r = 0, nc = 0;
	auto x = read_channel(mono->path(), 1, &r, &nc);
	auto left = read_channel(stereo->path(), 1), right = read_channel(stereo->path(), 2);
	double err = 0;
	for (size_t i = 0; i < x.size(); i++) err = std::max(err, std::abs(x[i] - (left[i] + right[i]) / 2));
	check(nc == 1 && r == 44100 && x.size() == left.size() && err <= quantum, "mono: mean of the channels");

	p = {};
	p.channels = SoundProcessing::Channels::Select;
	p.channel = 2;
	auto ch2 = process_sound(*stereo, out("ch2.wav"), wav, p);
	x = read_channel(ch2->path(), 1, &r, &nc);
	check(nc == 1 && x == right, "extract channel 2: identical samples");

	p.channel = 3;
	check(throws([&] { process_sound(*stereo, out("ch3.wav"), wav, p); }) && !fs::exists(dir / "ch3.wav"),
	      "extract channel 3 of a stereo sound is an error, no file left");

	// Low-pass at 1 kHz of the mean of 440 Hz (left) and 3000 Hz (right): the 440 Hz sine, at half the amplitude and
	// in phase (no delay).
	p = {};
	p.channels = SoundProcessing::Channels::Average;
	p.filters.push_back({ FilterType::LowPass, 1000 });
	auto lp = process_sound(*stereo, out("lp.wav"), wav, p);
	x = read_channel(lp->path(), 1);
	check(x.size() == left.size(), "filtering keeps the length");
	check_near(sine_error(x, rate, 440, 0.2), 0, 5e-4, "low-pass 1000 Hz keeps 440 Hz in phase, removes 3000 Hz");

	// Same with a band-stop around 3 kHz on both channels: left untouched, right silenced.
	p = {};
	p.filters.push_back({ FilterType::BandStop, 2500, 3500 });
	auto bs = process_sound(*stereo, out("bs.wav"), wav, p);
	check_near(sine_error(read_channel(bs->path(), 1), rate, 440, 0.4), 0, 5e-4, "band-stop 2500-3500 Hz keeps 440 Hz");
	check_near(sine_error(read_channel(bs->path(), 2), rate, 0, 0), 0, 5e-4, "band-stop 2500-3500 Hz removes 3000 Hz");

	// Resampling down to 16 kHz with a band-pass (run after resampling) and mixing: 440 Hz at half amplitude.
	p = {};
	p.channels = SoundProcessing::Channels::Average;
	p.sample_rate = 16000;
	p.filters.push_back({ FilterType::BandPass, 300, 600 });
	auto down = process_sound(*stereo, out("down.wav"), wav, p);
	x = read_channel(down->path(), 1, &r, &nc);
	check(r == 16000 && nc == 1, "resampled to 16 kHz mono");
	check(intptr_t(x.size()) == intptr_t(std::ceil(double(left.size()) * 16000 / 44100)), "resampling keeps the duration");
	check_near(sine_error(x, 16000, 440, 0.2), 0, 1e-3, "resample + band-pass + mono: 440 Hz in phase");

	// A cutoff above the Nyquist frequency of the new rate is refused.
	p.filters = { { FilterType::LowPass, 10000 } };
	check(throws([&] { process_sound(*stereo, out("bad.wav"), wav, p); }), "low-pass above the new Nyquist is an error");

	// Up to 48 kHz, filters first.
	p = {};
	p.sample_rate = 48000;
	p.filters.push_back({ FilterType::HighPass, 1000 });
	auto up = process_sound(*stereo, out("up.wav"), wav, p);
	x = read_channel(up->path(), 2, &r, &nc);
	check(r == 48000 && nc == 2, "resampled to 48 kHz stereo");
	check_near(sine_error(x, 48000, 3000, 0.4), 0, 1e-3, "high-pass 1000 Hz + upsampling keeps 3000 Hz in phase");
	check_near(sine_error(read_channel(up->path(), 1), 48000, 0, 0), 0, 1e-3, "and removes 440 Hz");

	// Plain conversion keeps the samples.
	auto copy = convert_sound(*stereo, out("copy.wav"), wav, 0);
	check(read_channel(copy->path(), 1) == left, "convert_sound without resampling copies the samples");

	// Suffix for file names.
	p = {};
	p.sample_rate = 16000;
	p.channels = SoundProcessing::Channels::Average;
	p.filters = { { FilterType::BandPass, 80, 8000 } };
	check(processing_suffix(p, 44100) == "16k_mono_bp80-8000", "suffix: 16k_mono_bp80-8000");
	p = {};
	p.sample_rate = 22050;
	p.channels = SoundProcessing::Channels::Select;
	p.channel = 2;
	check(processing_suffix(p, 44100) == "22.05k_ch2", "suffix: 22.05k_ch2");
	check(processing_suffix(SoundProcessing(), 44100).empty() && !SoundProcessing().changes_signal(44100),
	      "nothing to do: empty suffix");

	// Cancellation removes the file.
	p = {};
	p.filters = { { FilterType::LowPass, 1000 } };
	int calls = 0;
	p.progress = [&](double) { return ++calls < 3; };
	bool cancelled = false;
	try { process_sound(*stereo, out("cancel.wav"), wav, p); }
	catch (ProcessingCancelled &) { cancelled = true; }
	check(cancelled && !fs::exists(dir / "cancel.wav"), "cancelling stops and removes the file");

	// Progress reaches 1.
	double last = 0;
	p.progress = [&](double f) { last = f; return true; };
	process_sound(*stereo, out("progress.wav"), wav, p);
	check_near(last, 1, 1e-12, "progress reaches 1");

	check(throws([&] { process_sound(*stereo, stereo->path(), wav, p); }), "writing over the source is an error");
}

static void test_clipping(const fs::path &dir)
{
	std::printf("── clipping ──\n");
	// A square wave at 0.97 of full scale: low-pass filtering makes it ring (Gibbs), beyond full scale.
	const int rate = 16000;
	std::vector<float> square(rate);
	for (size_t i = 0; i < square.size(); i++)
		square[i] = ((i / 40) % 2 == 0) ? 0.97f : -0.97f;
	auto in_path = dir / "square.wav";
	{
		SndfileHandle out(in_path.string().c_str(), SFM_WRITE, SF_FORMAT_WAV | SF_FORMAT_PCM_16, 1, rate);
		out.writef(square.data(), sf_count_t(square.size()));
	}
	auto sound = Handle<Sound>::make(nullptr, String(in_path.string().c_str()));
	sound->open();

	SoundProcessing p;
	p.filters = { { FilterType::LowPass, 2000 } };
	SoundProcessingReport report;
	auto out = process_sound(*sound, String((dir / "square_lp.wav").string().c_str()), Sound::Format::WAV, p, &report);
	check(report.peak > 1 && report.clipped_samples > 0, "overshoot beyond full scale is reported (" +
	      std::to_string(report.clipped_samples) + " samples, peak " + std::to_string(report.peak) + ")");

	// Clipped, not wrapped around: next to a positive peak there is no large negative sample.
	auto x = read_channel(out->path(), 1);
	bool wrapped = false;
	for (size_t i = 1; i < x.size(); i++)
		if (std::abs(x[i] - x[i - 1]) > 1.5) wrapped = true;
	check(!wrapped, "samples beyond full scale are clipped, not wrapped around");

	// Float output keeps them.
	auto float_path = dir / "square_float.wav";
	{
		SndfileHandle out(float_path.string().c_str(), SFM_WRITE, SF_FORMAT_WAV | SF_FORMAT_FLOAT, 1, rate);
		out.writef(square.data(), sf_count_t(square.size()));
	}
	auto float_sound = Handle<Sound>::make(nullptr, String(float_path.string().c_str()));
	float_sound->open();
	auto float_out = process_sound(*float_sound, String((dir / "square_float_lp.wav").string().c_str()),
	                               Sound::Format::WAV, p, &report);
	x = read_channel(float_out->path(), 1);
	check(report.clipped_samples == 0 && *std::max_element(x.begin(), x.end()) > 1,
	      "32-bit float output keeps the overshoot, nothing clipped");
}

static void test_restoration(const fs::path &dir)
{
	std::printf("── DC offset and hum ──\n");
	const double quantum = 2.0 / 32768;
	const int rate = 44100;
	const size_t n = 6 * rate;
	auto out = [&](const char *name) { return String((dir / name).string().c_str()); };
	auto wav = Sound::Format::WAV;

	// Two channels with different offsets. The left one also has a hum at 50 Hz, whose frequency is slightly off, with
	// harmonics; 440 and 3010 Hz stand for the voice.
	auto voice = [&](size_t i, int c) { return 0.2 * std::sin(2 * M_PI * (c == 0 ? 440 : 3010) * double(i) / rate); };
	auto path = dir / "hum.wav";
	{
		SndfileHandle file(path.string().c_str(), SFM_WRITE, SF_FORMAT_WAV | SF_FORMAT_PCM_16, 2, rate);
		std::vector<double> frames(2 * n);
		for (size_t i = 0; i < n; i++)
		{
			double hum = 0;
			for (int k = 1; k <= 10; k++) hum += 0.05 / k * std::sin(2 * M_PI * 50.05 * k * double(i) / rate + k);
			frames[2 * i] = voice(i, 0) + 0.1 + hum;
			frames[2 * i + 1] = voice(i, 1) - 0.05;
		}
		file.writef(frames.data(), sf_count_t(n));
	}
	auto src = Handle<Sound>::make(nullptr, String(path.string().c_str()));
	auto left = read_channel(src->path(), 1), right = read_channel(src->path(), 2);
	auto mean = [](const std::vector<double> &x) {
		double sum = 0;
		for (double v : x) sum += v;
		return sum / double(x.size());
	};

	SoundProcessing p;
	p.remove_dc_offset = true;
	check(p.changes_signal(rate) && processing_suffix(p, rate) == "nodc", "suffix: nodc");
	double last = 0;
	bool monotonic = true;
	p.progress = [&](double f) { monotonic &= (f >= last && f <= 1); last = f; return true; };
	auto centered = process_sound(*src, out("nodc.wav"), wav, p);
	auto x = read_channel(centered->path(), 1), y = read_channel(centered->path(), 2);
	const double m1 = mean(left), m2 = mean(right);
	double err = 0;
	for (size_t i = 0; i < x.size(); i++)
		err = std::max({ err, std::abs(x[i] - (left[i] - m1)), std::abs(y[i] - (right[i] - m2)) });
	check(x.size() == n && err <= quantum, "each channel loses its own mean, and nothing else");
	check(monotonic && last == 1, "the progress goes from 0 to 1");
	p.progress = nullptr;
	// Rounding to 16 bits can move the mean of a periodic signal by up to half a step.
	check_near(mean(x), 0, 0.5 / 32768, "the left channel is centered on zero, to within the rounding to 16 bits");
	check_near(mean(y), 0, 0.5 / 32768, "the right channel is centered on zero, to within the rounding to 16 bits");
	{
		// Without this rounding, nothing is left.
		auto float_path = dir / "offset_float.wav";
		{
			SndfileHandle file(float_path.string().c_str(), SFM_WRITE, SF_FORMAT_WAV | SF_FORMAT_FLOAT, 1, rate);
			file.writef(left.data(), sf_count_t(left.size()));
		}
		auto exact = process_sound(*Handle<Sound>::make(nullptr, String(float_path.string().c_str())), out("nodc_float.wav"), wav, p);
		check_near(mean(read_channel(exact->path(), 1)), 0, 1e-8, "in floating point, the mean is zero");
	}

	// With a peak, measured after the offset is removed.
	p.channels = SoundProcessing::Channels::Select;
	p.channel = 2;
	p.gain = { GainSpec::Mode::Peak, 0.5 };
	last = 0;
	monotonic = true;
	p.progress = [&](double f) { monotonic &= (f >= last && f <= 1); last = f; return true; };
	auto scaled = process_sound(*src, out("nodc_peak.wav"), wav, p);
	x = read_channel(scaled->path(), 1);
	double peak_pos = *std::max_element(x.begin(), x.end()), peak_neg = -*std::min_element(x.begin(), x.end());
	check_near(peak_pos, 0.5, 1e-3, "offset, then peak at 0.5: maximum");
	check_near(peak_neg, 0.5, 1e-3, "offset, then peak at 0.5: minimum");
	check(monotonic && last == 1, "three passes: the progress never goes back");

	int calls = 0;
	p.progress = [&](double) { return ++calls < 2; };
	bool cancelled = false;
	try { process_sound(*src, out("cancel_dc.wav"), wav, p); }
	catch (ProcessingCancelled &) { cancelled = true; }
	check(cancelled && !fs::exists(dir / "cancel_dc.wav"), "cancelling while the offset is measured removes the file");

	// Hum, at the original rate and with resampling in both directions.
	for (int new_rate : { 0, 16000, 48000 })
	{
		p = {};
		p.remove_dc_offset = true;
		p.hum = HumSpec { 50, 1000 };
		p.sample_rate = new_rate;
		const int r = new_rate ? new_rate : rate;
		auto clean = process_sound(*src, out("nohum.wav"), wav, p);
		x = read_channel(clean->path(), 1);
		y = read_channel(clean->path(), 2);
		auto label = " (" + std::to_string(r) + " Hz)";
		check_near(sine_error(x, r, 440, 0.2), 0, 1e-3, "the hum is removed, the voice kept in phase" + label);
		check_near(sine_error(y, r, 3010, 0.2), 0, 1e-3, "the other channel is not modified" + label);
		if (new_rate == 0)
		{
			check(processing_suffix(p, rate) == "nodc_nohum50", "suffix: nodc_nohum50");
			// The filter lacks context at both ends of the file.
			for (double t : { 0.0, 0.1, 0.2, 0.3, 0.4, 0.5 })
			{
				double e = 0;
				for (size_t i = size_t(t * rate); i < size_t((t + 0.1) * rate); i++) e = std::max(e, std::abs(x[i] - voice(i, 0)));
				std::printf("   largest error from %.1f to %.1f s: %.5f\n", t, t + 0.1, e);
			}
		}
	}

	p = {};
	p.hum = HumSpec { 9000, 10000 };
	p.sample_rate = 16000;
	check(throws([&] { process_sound(*src, out("bad_hum.wav"), wav, p); }) && !fs::exists(dir / "bad_hum.wav"),
	      "a hum above the new Nyquist frequency is an error, no file left");
}

static void test_gain(const fs::path &dir, Handle<Sound> stereo)
{
	std::printf("── gain ──\n");
	const double quantum = 2.0 / 32768;
	auto out = [&](const char *name) { return String((dir / name).string().c_str()); };
	auto wav = Sound::Format::WAV;
	auto left = read_channel(stereo->path(), 1), right = read_channel(stereo->path(), 2);

	SoundProcessing p;
	p.gain = { GainSpec::Mode::Decibels, 6 };
	auto louder = process_sound(*stereo, out("louder.wav"), wav, p);
	auto x = read_channel(louder->path(), 1);
	const double k = std::pow(10.0, 6.0 / 20);
	double err = 0;
	for (size_t i = 0; i < x.size(); i++) err = std::max(err, std::abs(x[i] - k * left[i]));
	check(x.size() == left.size() && err <= 2 * quantum, "+6 dB multiplies the samples by 1.995");
	check(processing_suffix(p, 44100) == "+6dB", "suffix of a change of level: " + std::string(processing_suffix(p, 44100).data()));

	p.gain = { GainSpec::Mode::Peak, 0.9 };
	double last = 0;
	bool monotonic = true;
	p.progress = [&](double f) { monotonic &= (f >= last); last = f; return true; };
	auto peak = process_sound(*stereo, out("peak.wav"), wav, p);
	x = read_channel(peak->path(), 1);
	auto y = read_channel(peak->path(), 2);
	double m = 0;
	for (size_t i = 0; i < x.size(); i++) m = std::max({ m, std::abs(x[i]), std::abs(y[i]) });
	check_near(m, 0.9, 2 * quantum, "peak scaled to 0.9");
	check(monotonic && std::abs(last - 1) < 1e-12, "two passes: progress goes up to 1");

	p = {};
	p.gain = { GainSpec::Mode::Intensity, 70 };
	auto soft = process_sound(*stereo, out("soft.wav"), wav, p);
	x = read_channel(soft->path(), 1);
	y = read_channel(soft->path(), 2);
	double sum2 = 0;
	for (size_t i = 0; i < x.size(); i++) sum2 += x[i] * x[i] + y[i] * y[i];
	check_near(intensity_db(sum2 / double(2 * x.size())), 70, 0.01, "intensity scaled to 70 dB");

	// Measured after the other steps: the mean of two sines of 0.4 has a peak below 0.8, scaled to 0.5.
	p.channels = SoundProcessing::Channels::Average;
	p.sample_rate = 16000;
	p.gain = { GainSpec::Mode::Peak, 0.5 };
	auto mono = process_sound(*stereo, out("mono_peak.wav"), wav, p);
	int r = 0;
	x = read_channel(mono->path(), 1, &r);
	m = 0;
	for (double v : x) m = std::max(m, std::abs(v));
	check(r == 16000, "gain with resampling: 16 kHz");
	check_near(m, 0.5, 2 * quantum, "peak measured after mixing and resampling");

	p = {};
	p.gain = { GainSpec::Mode::Peak, 0 };
	check(throws([&] { process_sound(*stereo, out("bad.wav"), wav, p); }), "a null peak is an error");
	p.gain = { GainSpec::Mode::Decibels, 300 };
	check(throws([&] { process_sound(*stereo, out("bad.wav"), wav, p); }), "+300 dB is an error");
	check_near(GainSpec { GainSpec::Mode::Peak, 0.5 }.factor(0, 0), 1, 0, "silence is left alone");
}

static void test_anonymize(const fs::path &dir, Handle<Sound> stereo)
{
	std::printf("── anonymize_sound ──\n");
	using Method = AnonymizationSpec::Method;
	const double rate = 44100, quantum = 2.0 / 32768;
	auto out = [&](const char *name) { return String((dir / name).string().c_str()); };
	auto wav = Sound::Format::WAV;
	auto left = read_channel(stereo->path(), 1), right = read_channel(stereo->path(), 2);

	// normalize_spans: sorted, clipped, empty ones dropped, overlapping and close ones merged.
	TimeSpan raw[] = { { 1, 1.2 }, { 0.5, 1.1 }, { 3, 3 }, { 1.205, 1.5 }, { 1.9, 5 } };
	auto norm = normalize_spans(raw, 2.0, 0.01);
	check(norm.size() == 2 && norm[0].start == 0.5 && norm[0].end == 1.5 && norm[1].start == 1.9 && norm[1].end == 2.0,
	      "normalize_spans sorts, clips, drops and merges");

	// Silence over [0.5, 0.7] with 10 ms ramps outside it.
	TimeSpan spans[] = { { 0.5, 0.7 } };
	AnonymizationSpec spec;
	spec.method = Method::Silence;
	spec.ramp = 0.01;
	auto silent = anonymize_sound(*stereo, spans, spec, out("anon_silence.wav"), wav);
	int r = 0, nc = 0;
	auto x = read_channel(silent->path(), 1, &r, &nc);
	auto y = read_channel(silent->path(), 2);
	check(r == 44100 && nc == 2 && x.size() == left.size(), "same rate, channels and length");
	double inside = 0, outside = 0;
	for (size_t i = 0; i < x.size(); i++)
	{
		double t = double(i) / rate;
		if (t >= 0.5 && t <= 0.7) inside = std::max({ inside, std::abs(x[i]), std::abs(y[i]) });
		else if (t < 0.49 || t > 0.71) outside = std::max({ outside, std::abs(x[i] - left[i]), std::abs(y[i] - right[i]) });
	}
	check(inside == 0, "silence: the span is all zeros");
	check(outside <= quantum, "silence: the signal outside the span and its ramps is untouched");
	size_t n = 22050 - 100;   // 100 samples before the span, within the ramp
	double w = 0.5 - 0.5 * std::cos(M_PI * (double(n) / rate - 0.49) / 0.01);
	check_near(x[n], (1 - w) * left[n], quantum, "silence: raised-cosine ramp before the span");

	// Tone at -20 dB FS.
	spec.method = Method::Tone;
	spec.tone_frequency = 1000;
	spec.tone_level = -20;
	auto tone = anonymize_sound(*stereo, spans, spec, out("anon_tone.wav"), wav);
	x = read_channel(tone->path(), 1);
	y = read_channel(tone->path(), 2);
	double err = 0;
	for (size_t i = 22050; i <= 30870; i++)
	{
		double expected = 0.1 * std::sin(2 * M_PI * 1000 * double(i) / rate);
		err = std::max({ err, std::abs(x[i] - expected), std::abs(y[i] - expected) });
	}
	check(err <= quantum, "tone: a 1000 Hz sine of amplitude 0.1 in both channels");

	// Formulas of x and t.
	spec.method = Method::Formula;
	spec.formula = "0.25 * x";
	auto scaled = anonymize_sound(*stereo, spans, spec, out("anon_formula_x.wav"), wav);
	x = read_channel(scaled->path(), 2);
	err = 0;
	for (size_t i = 22050; i <= 30870; i++) err = std::max(err, std::abs(x[i] - 0.25 * right[i]));
	check(err <= quantum, "formula of x: 0.25 * x");
	spec.formula = "0.2 * sin(2*pi*250*t)";
	auto sine = anonymize_sound(*stereo, spans, spec, out("anon_formula_t.wav"), wav);
	x = read_channel(sine->path(), 1);
	err = 0;
	for (size_t i = 22050; i <= 30870; i++) err = std::max(err, std::abs(x[i] - 0.2 * std::sin(2 * M_PI * 250 * double(i) / rate)));
	check(err <= quantum, "formula of t: 0.2 * sin(2*pi*250*t)");

	// Low-pass at 1000 Hz over [0.5, 1.0]: 440 Hz (left) stays, 3000 Hz (right) goes.
	TimeSpan long_span[] = { { 0.5, 1.0 } };
	spec.method = Method::LowPass;
	spec.cutoff = 1000;
	auto muffled = anonymize_sound(*stereo, long_span, spec, out("anon_lowpass.wav"), wav);
	x = read_channel(muffled->path(), 1);
	y = read_channel(muffled->path(), 2);
	double kept = 0, removed = 0;
	for (size_t i = size_t(0.55 * rate); i < size_t(0.95 * rate); i++)
	{
		kept = std::max(kept, std::abs(x[i] - left[i]));
		removed = std::max(removed, std::abs(y[i]));
	}
	check(kept <= 2 * quantum, "low-pass: the 440 Hz sine is kept, in phase");
	check(removed < 1e-3, "low-pass: the 3000 Hz sine is removed");
	outside = 0;
	for (size_t i = 0; i < y.size(); i++)
	{
		double t = double(i) / rate;
		if (t < 0.49 || t > 1.01) outside = std::max(outside, std::abs(y[i] - right[i]));
	}
	check(outside <= quantum, "low-pass: the signal outside the span is untouched");

	// Errors and cancellation.
	spec.method = Method::Tone;
	spec.tone_frequency = 30000;
	check(throws([&] { anonymize_sound(*stereo, spans, spec, out("bad.wav"), wav); }), "a tone above the Nyquist frequency is an error");
	spec.method = Method::Formula;
	spec.formula = "sin(2*pi*y)";
	check(throws([&] { anonymize_sound(*stereo, spans, spec, out("bad.wav"), wav); }), "an unknown variable is an error");
	spec.method = Method::Silence;
	check(throws([&] { anonymize_sound(*stereo, spans, spec, stereo->path(), wav); }), "writing over the source is an error");
	int calls = 0;
	bool cancelled = false;
	try { anonymize_sound(*stereo, spans, spec, out("cancel.wav"), wav, [&](double) { return ++calls < 3; }); }
	catch (ProcessingCancelled &) { cancelled = true; }
	check(cancelled && !fs::exists(dir / "cancel.wav"), "cancelling stops and removes the file");
	check(parse_anonymization_method("low-pass") == Method::LowPass && parse_anonymization_method("beep") == Method::Tone &&
	      throws([] { parse_anonymization_method("blur"); }), "method names");

	std::printf("── labelled spans and annotation ──\n");
	auto tg_path = dir / "anon.TextGrid";
	{
		std::ofstream tg(tg_path);
		tg << "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 2\ntiers? <exists>\nsize = 4\nitem []:\n";
		auto tier = [&](int index, const char *name, std::vector<std::tuple<double,double,const char*>> iv) {
			tg << "    item [" << index << "]:\n        class = \"IntervalTier\"\n        name = \"" << name
			   << "\"\n        xmin = 0\n        xmax = 2\n        intervals: size = " << iv.size() << "\n";
			for (size_t i = 0; i < iv.size(); i++)
				tg << "        intervals [" << i + 1 << "]:\n            xmin = " << std::get<0>(iv[i]) << "\n            xmax = "
				   << std::get<1>(iv[i]) << "\n            text = \"" << std::get<2>(iv[i]) << "\"\n";
		};
		tier(1, "words", { { 0, 0.5, "hello" }, { 0.5, 0.7, "Julien" }, { 0.7, 1.2, "from" }, { 1.2, 1.5, "Sherbrooke" }, { 1.5, 2, "" } });
		tier(2, "anon", { { 0, 0.5, "" }, { 0.5, 0.7, "x" }, { 0.7, 1.2, " " }, { 1.2, 1.5, "x" }, { 1.5, 2, "" } });
		tier(3, "sentence", { { 0, 1, "hello Julien" }, { 1, 2, "from Sherbrooke" } });
		tg << "    item [4]:\n        class = \"TextTier\"\n        name = \"tones\"\n        xmin = 0\n        xmax = 2\n"
		      "        points: size = 2\n        points [1]:\n            number = 0.6\n            mark = \"H*\"\n"
		      "        points [2]:\n            number = 1.8\n            mark = \"L%\"\n";
	}
	auto annot = Handle<Annotation>::make(nullptr, String(tg_path.string().c_str()));
	annot->open();
	check(annot->layer_count() == 4, "test TextGrid read");

	auto marks = find_labelled_spans(*annot, 1, LabelMatch::NonEmpty, "");
	check(marks.size() == 2 && marks[0].start == 0.5 && marks[1].end == 1.5, "non-empty labels (blank ones excluded)");
	check(find_labelled_spans(*annot, 1, LabelMatch::Equals, "x").size() == 2, "labels equal to x");
	check(find_labelled_spans(*annot, 0, LabelMatch::Contains, "brook").size() == 1, "labels containing brook");
	check(find_labelled_spans(*annot, 0, LabelMatch::Regex, "^[A-Z]").size() == 2, "labels matching ^[A-Z]");
	check(find_labelled_spans(*annot, 0, LabelMatch::Equals, "julien").empty(), "matching is case-sensitive");
	check(throws([&] { find_labelled_spans(*annot, 3, LabelMatch::NonEmpty, ""); }), "an instant layer is an error");
	check(throws([&] { find_labelled_spans(*annot, 7, LabelMatch::NonEmpty, ""); }), "a missing layer is an error");
	check(throws([&] { find_labelled_spans(*annot, 0, LabelMatch::Regex, "("); }), "an invalid pattern is an error");

	auto labels = [](const String &path, intptr_t layer) {
		auto a = Handle<Annotation>::make(nullptr, path);
		a->open();
		std::vector<std::string> list;
		for (auto &ev : a->layers()[layer].events) list.emplace_back(ev.text.data(), size_t(ev.text.size()));
		return list;
	};

	intptr_t masked = 0;
	auto masked_copy = anonymize_annotation(*annot, marks, LabelMasking::Inside, "xxx", 1, out("anon_inside.TextGrid"),
	                                   Annotation::Type::Undefined, &masked);
	check(masked_copy->is_textgrid() && masked == 3, "inside: Julien, Sherbrooke and H* replaced (" + std::to_string(masked) + ")");
	auto words = labels(out("anon_inside.TextGrid"), 0);
	check(words.size() == 5 && words[0] == "hello" && words[1] == "xxx" && words[3] == "xxx" && words[4].empty(),
	      "inside: the words of the parts are replaced, the others and empty labels are kept");
	check(labels(out("anon_inside.TextGrid"), 1)[1] == "x", "the layer of the marks is kept as it is");
	check(labels(out("anon_inside.TextGrid"), 2)[0] == "hello Julien", "inside: a longer interval is kept");
	check(labels(out("anon_inside.TextGrid"), 3)[0] == "xxx", "inside: an instant in a part is replaced");

	anonymize_annotation(*annot, marks, LabelMasking::Overlapping, "", -1, out("anon_overlap.TextGrid"),
	                     Annotation::Type::Undefined, &masked);
	check(masked == 7, "overlapping, every layer: 7 labels replaced (" + std::to_string(masked) + ")");
	check(labels(out("anon_overlap.TextGrid"), 2)[1].empty(), "overlapping: a longer interval is replaced");

	anonymize_annotation(*annot, marks, LabelMasking::Keep, "xxx", 1, out("anon_keep.TextGrid"),
	                     Annotation::Type::Undefined, &masked);
	check(masked == 0 && labels(out("anon_keep.TextGrid"), 0)[1] == "Julien", "keep: nothing replaced");
}

int main(int argc, char **argv)
{
	try
	{
		test_design();
		test_hum_filter();
		test_convolver();

		// Documents are classes of the scripting engine: they need it to be created.
		Runtime rt;
		{
			Table phon_namespace;
			phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
			rt.add_global("phon", Variant::make(phon_namespace));
		}
		Project::preinitialize(rt);
		Project::create(rt);
		Project::initialize(rt); // the script functions
		Sound::set_sound_formats();
		Settings::initialize(&rt, String(argc > 0 ? argv[0] : ""));

		auto dir = fs::temp_directory_path() / "phon_test_sound_processing";
		fs::remove_all(dir);
		fs::create_directories(dir);

		// Stereo, 44.1 kHz, 2 s: 440 Hz on the left, 3000 Hz on the right, both at 0.4.
		auto stereo_path = dir / "stereo.wav";
		write_sound(stereo_path, 44100, 2.0, { 440, 3000 }, 0.4);
		auto stereo = Handle<Sound>::make(nullptr, String(stereo_path.string().c_str()));
		stereo->open();

		test_process(dir, stereo);
		test_clipping(dir);
		test_restoration(dir);
		test_gain(dir, stereo);
		test_anonymize(dir, stereo);

		std::printf("── script functions ──\n");
		rt.add_global("stereo", Variant::make(stereo));
		rt.add_global("out_dir", Variant::make(String(dir.string().c_str())));
		String script = String(PHON_SOURCE_DIR) + String("/test/sound/test_sound_processing.phon");
		try
		{
			rt.do_file(script);
			check(true, "test/sound/test_sound_processing.phon");
		}
		catch (std::exception &e)
		{
			std::printf("%s\n", e.what());
			check(false, "test/sound/test_sound_processing.phon");
		}

		fs::remove_all(dir);
	}
	catch (std::exception &e)
	{
		std::printf("unexpected error: %s\n", e.what());
		return 1;
	}

	if (g_failures)
	{
		std::printf("%d check(s) failed\n", g_failures);
		return 1;
	}
	std::printf("all tests passed\n");
	return 0;
}
