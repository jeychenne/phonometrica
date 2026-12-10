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
#include <phon/application/annotation_ops.hpp>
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

int main(int argc, char **argv)
{
	try
	{
		test_design();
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
