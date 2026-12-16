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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the spectral level and H1-H2 measurements (phon/analysis/harmonics.cpp and the Sound      *
 * methods built on it), on synthetic signals whose harmonic amplitudes are known:                                     *
 *                                                                                                                     *
 *   * the kernel: the formant boost of Iseli & Alwan against the analogue resonator, H1 and H2 of a sum of sines      *
 *     (also with a mistuned f0), the spectral level of a sine in closed form;                                         *
 *   * the Sound methods, on a vowel-like harmonic complex filtered by known formants, through the real pitch and      *
 *     formant trackers: the raw H1-H2 is that of the filtered harmonics and the corrected H1*-H2* that of the source; *
 *   * spectral flatness: the kernel on known power spectra, then white noise, the vowel and the sine through the     *
 *     Sound path, with one frame and with Welch averaging;                                                            *
 *   * the script functions, by running test/sound/test_spectral_measures.phon with the sounds injected as globals.    *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/analysis/harmonics.hpp>
#include <phon/application/spectral_moments.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

#ifndef PHON_SOURCE_DIR
#define PHON_SOURCE_DIR "."
#endif

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static void check_near(double value, double expected, double tolerance, const std::string &what)
{
	char buffer[256];
	std::snprintf(buffer, sizeof buffer, "%s (%.3f vs %.3f)", what.c_str(), value, expected);
	check(std::isfinite(value) && std::abs(value - expected) <= tolerance, buffer);
}

// 16-bit mono WAV. Samples are scaled by `scale` before quantisation.
static constexpr double scale = 32000.0 / 32768.0;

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

// Sum of sines a_k sin(2 pi k f0 t + phi_k), k = 1..amplitudes.size().
static std::vector<double> harmonics(double f0, const std::vector<double> &amplitudes, double rate, double duration)
{
	std::vector<double> x(size_t(duration * rate));
	for (size_t n = 0; n < x.size(); n++)
	{
		double t = double(n) / rate;
		double sum = 0;
		for (size_t k = 0; k < amplitudes.size(); k++)
			sum += amplitudes[k] * std::sin(2 * M_PI * double(k + 1) * f0 * t + 0.7 * double(k * k));
		x[n] = sum;
	}
	return x;
}

static void test_kernel()
{
	using namespace speech;
	std::printf("── kernel ──\n");

	// The boost is 0 dB at DC (unit-gain normalisation), and close to the analogue resonator's elsewhere when the
	// formant is well below Nyquist: |H(f)| = F^2 / sqrt((F^2 - f^2)^2 + (B f)^2). They differ by about 0.1 dB near
	// the formant, which is the digital resonator's own shape, not an error.
	check_near(formant_boost_db(0, 500, 80, 16000), 0.0, 1e-9, "boost at DC is 0 dB");
	auto analogue = [](double f, double F, double B) {
		return 20 * std::log10(F * F / std::sqrt(std::pow(F * F - f * f, 2) + std::pow(B * f, 2)));
	};
	for (double f : { 110.0, 220.0, 500.0, 900.0 })
	{
		check_near(formant_boost_db(f, 500, 80, 44100), analogue(f, 500, 80), 0.2,
		           "boost of F1 = 500 Hz, B1 = 80 Hz at " + std::to_string(int(f)) + " Hz matches the analogue");
	}
	check(std::isnan(formant_boost_db(100, 500, 0, 16000)), "boost with a null bandwidth is NaN");
	check(std::isnan(formant_boost_db(100, std::nan(""), 80, 16000)), "boost with an undefined formant is NaN");

	// H1 and H2 of a sum of sines, at 16 kHz: 0.5 and 0.2, i.e. -6.02 and -13.98 dB.
	const double rate = 16000;
	auto x = harmonics(150, { 0.5, 0.2, 0.1, 0.05 }, rate, 0.2);
	auto segment = std::span<const double>(x).subspan(800, size_t(std::lround(4 / 150.0 * rate)));
	auto h = measure_harmonics(segment, rate, 150);
	check_near(h.h1, 20 * std::log10(0.5), 0.05, "H1 of a 0.5 sine");
	check_near(h.h2, 20 * std::log10(0.2), 0.05, "H2 of a 0.2 sine");
	check_near(h.h1h2, 20 * std::log10(0.5 / 0.2), 0.05, "H1-H2");
	// The peaks may lie a little off the harmonics, where the skirts of the neighbouring harmonics add up.
	check_near(h.h1_frequency, 150, 2, "H1 found at f0");
	check_near(h.h2_frequency, 300, 2, "H2 found at 2 f0");
	check(std::isnan(h.h1h2_corrected), "nothing is corrected before correct_harmonics");

	// A mistuned f0 (2 % off) moves the window length and the search ranges, but the peaks are still found.
	auto segment2 = std::span<const double>(x).subspan(800, size_t(std::lround(4 / 147.0 * rate)));
	auto h2 = measure_harmonics(segment2, rate, 147);
	check_near(h2.h1h2, 20 * std::log10(0.5 / 0.2), 0.15, "H1-H2 with f0 off by 2 %");

	// Too short a window (1.5 periods) or no f0: undefined.
	check(std::isnan(measure_harmonics(segment.subspan(0, 160), rate, 150).h1h2), "H1-H2 undefined below 2 periods");
	check(std::isnan(measure_harmonics(segment, rate, 0).h1h2), "H1-H2 undefined without f0");

	// The correction subtracts the boost at each harmonic.
	correct_harmonics(h, 500, 80, 1500, 100, rate);
	double c1 = formant_boost_db(h.h1_frequency, 500, 80, rate) + formant_boost_db(h.h1_frequency, 1500, 100, rate);
	double c2 = formant_boost_db(h.h2_frequency, 500, 80, rate) + formant_boost_db(h.h2_frequency, 1500, 100, rate);
	check_near(h.h1_corrected, h.h1 - c1, 1e-9, "H1* = H1 minus the boost of F1 and F2");
	check_near(h.h2_corrected, h.h2 - c2, 1e-9, "H2* = H2 minus the boost of F1 and F2");
	check_near(h.h1h2_corrected, h.h1h2 - c1 + c2, 1e-9, "H1*-H2*");

	// Averaging skips undefined frames.
	HarmonicAmplitudes unvoiced;
	auto mean = average_harmonics({ h, unvoiced, h2 });
	check(mean.voiced_frames == 2, "two voiced frames out of three");
	check_near(mean.h1h2, (h.h1h2 + h2.h1h2) / 2, 1e-9, "mean H1-H2 over the voiced frames");
	check_near(mean.h1h2_corrected, h.h1h2_corrected, 1e-9, "mean H1*-H2* over the frames that have it");

	// Spectral level of a sine of amplitude A over N samples, rectangular window, at its frequency (an integer number
	// of cycles, so that the negative frequency does not leak): 2 |A N / 2|^2 / (fs N) = A^2 N / (2 fs).
	auto sine = harmonics(1000, { 0.3 }, rate, 0.1);
	double expected = 10 * std::log10(0.3 * 0.3 * double(sine.size()) / (2 * rate));
	check_near(spectral_density_db(sine, rate, 1000), expected, 1e-6, "spectral level of a sine in closed form");
}

static void test_flatness_kernel()
{
	std::printf("── flatness kernel ──\n");
	// 10 bins of 100 Hz: 0, 100, ..., 900 Hz.
	std::vector<double> flat(10, 3.0);
	check_near(compute_spectral_flatness(flat, 100, 0, 900), 0.0, 1e-12, "a flat spectrum is 0 dB");
	// Power 1 and 4 at 200 and 300 Hz: geometric mean 2, arithmetic mean 2.5.
	std::vector<double> two = { 9, 9, 1, 4, 9, 9, 9, 9, 9, 9 };
	check_near(compute_spectral_flatness(two, 100, 200, 300), 10 * std::log10(0.8), 1e-12,
	           "flatness of {1, 4} is 10 log10(2 / 2.5)");
	// The range is inclusive and rounds inwards: [150, 350] Hz holds the same two bins.
	check_near(compute_spectral_flatness(two, 100, 150, 350), 10 * std::log10(0.8), 1e-12,
	           "the range takes the bins inside it");
	check(std::isnan(compute_spectral_flatness(two, 100, 200, 250)), "a single bin is NaN");
	check(std::isnan(compute_spectral_flatness(std::vector<double>(10, 0.0), 100, 0, 900)), "silence is NaN");
	std::vector<double> hole = { 1, 1, 0, 1 };
	check(compute_spectral_flatness(hole, 100, 0, 300) == -std::numeric_limits<double>::infinity(),
	      "a bin without power among others is -inf");
	check_near(flatness_to_ratio(10 * std::log10(0.8)), 0.8, 1e-12, "the ratio of a flatness in dB");
	check(flatness_to_ratio(-std::numeric_limits<double>::infinity()) == 0, "-inf dB is a ratio of 0");
	// Scale does not matter.
	std::vector<double> scaled = two;
	for (double &p : scaled) p *= 1e-6;
	check_near(compute_spectral_flatness(scaled, 100, 0, 900), compute_spectral_flatness(two, 100, 0, 900), 1e-9,
	           "flatness does not depend on the scale of the power");
}

int main(int argc, char **argv)
{
	try
	{
		test_kernel();
		test_flatness_kernel();

		// Documents are classes of the scripting engine: they need it to be created. Settings are seeded with
		// an empty table (filled with the defaults), so that the user's own preferences play no part.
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

		auto dir = fs::temp_directory_path() / "phon_test_harmonics";
		fs::create_directories(dir);

		// A vowel-like harmonic complex at 16 kHz: f0 = 110 Hz, a source falling at 12 dB/octave (1/k^2), filtered by
		// formants at 500, 1500, 2500 and 3500 Hz (gains from the resonator model the correction assumes). The raw
		// H1-H2 is that of the filtered amplitudes; the corrected one should come back to the source's, 12.04 dB, up
		// to the small boost of F3 and F4 (which the correction leaves alone) and the formant tracker's error.
		const uint32_t rate = 16000;
		const double f0 = 110;
		const double F[] = { 500, 1500, 2500, 3500 };
		const double B[] = { 80, 100, 150, 200 };
		std::vector<double> amplitudes;
		for (int k = 1; k * f0 < 5000; k++)
		{
			double gain_db = 0;
			for (int i = 0; i < 4; i++)
				gain_db += speech::formant_boost_db(k * f0, F[i], B[i], rate);
			amplitudes.push_back(1.0 / double(k * k) * std::pow(10.0, gain_db / 20));
		}
		auto vowel = harmonics(f0, amplitudes, rate, 1.0);
		double peak = 0;
		for (double s : vowel) peak = std::max(peak, std::abs(s));
		for (double &s : vowel) s *= 0.8 / peak;
		auto vowel_path = dir / "vowel.wav";
		writeWav(vowel_path, vowel, rate);
		const double h1h2_raw = 20 * std::log10(amplitudes[0] / amplitudes[1]);
		const double h1h2_src = 20 * std::log10(4.0);

		// A 0.3 sine at 1000 Hz for 0.6 s, then silence: in the 0.1 s window [0.25, 0.35] (1601 samples), its level is
		// A^2 N / (2 fs), as in the kernel test, with the amplitude scaled as written to the file.
		auto sine = harmonics(1000, { 0.3 }, rate, 1.0);
		std::fill(sine.begin() + 6 * rate / 10, sine.end(), 0.0);
		auto sine_path = dir / "sine.wav";
		writeWav(sine_path, sine, rate);
		const double A = 0.3 * scale;
		const double sine_level = 10 * std::log10(A * A * 1601.0 / (2.0 * rate));

		// Gaussian white noise (fixed seed), well below clipping.
		std::vector<double> noise(rate);
		{
			std::mt19937 gen(20261216);
			std::normal_distribution<double> normal(0.0, 0.15);
			for (double &s : noise) s = normal(gen);
		}
		auto noise_path = dir / "noise.wav";
		writeWav(noise_path, noise, rate);

		auto vowel_sound = Handle<Sound>::make(nullptr, String(vowel_path.string().c_str()));
		vowel_sound->open();
		auto sine_sound = Handle<Sound>::make(nullptr, String(sine_path.string().c_str()));
		sine_sound->open();
		auto noise_sound = Handle<Sound>::make(nullptr, String(noise_path.string().c_str()));
		noise_sound->open();

		std::printf("── Sound methods ──\n");
		auto settings = Sound::default_harmonic_settings();
		auto h = vowel_sound->get_harmonics(1, 0.5, settings);
		check_near(h.f0, f0, 1, "f0 of the vowel");
		check_near(h.h1h2, h1h2_raw, 0.3, "raw H1-H2 of the vowel");
		check_near(h.h1h2_corrected, h1h2_src, 0.5, "corrected H1*-H2* recovers the source");
		check_near(h.f1, 500, 50, "F1 used for the correction");
		auto mh = vowel_sound->get_mean_harmonics(1, 0.3, 0.7, settings);
		check(mh.voiced_frames >= 35, "mean over 0.3-0.7 s uses the voiced frames (" +
		      std::to_string(mh.voiced_frames) + ")");
		check_near(mh.h1h2, h1h2_raw, 0.3, "mean raw H1-H2");
		// The mean only uses frames whose window lies inside the interval. Flanked by a signal with the same f0 but a
		// very different spectrum (H1-H2 = 26 dB on each side), the mean over exactly the vowel, [0.4, 0.55] (a short
		// vowel, as in speech), must stay that of the vowel: frames at the edges used to take in the flanks and pull the
		// mean up.
		{
			std::vector<double> flanked(rate);
			for (size_t n = 0; n < flanked.size(); n++)
			{
				double t = double(n) / rate;
				if (t >= 0.4 && t < 0.55)
				{
					flanked[n] = vowel[n];
				}
				else
				{
					flanked[n] = 0.6 * std::sin(2 * M_PI * f0 * t) + 0.03 * std::sin(2 * M_PI * 2 * f0 * t);
				}
			}
			auto flanked_path = dir / "flanked.wav";
			writeWav(flanked_path, flanked, rate);
			auto flanked_sound = Handle<Sound>::make(nullptr, String(flanked_path.string().c_str()));
			flanked_sound->open();
			auto fh = flanked_sound->get_mean_harmonics(1, 0.4, 0.55, settings);
			check_near(fh.h1h2, h1h2_raw, 0.2, "mean H1-H2 ignores the signal around the interval");
			// An interval shorter than the window still gets a value, measured at its midpoint.
			auto short_h = vowel_sound->get_mean_harmonics(1, 0.49, 0.51, settings);
			check(short_h.voiced_frames == 1 && std::abs(short_h.h1h2 - h1h2_raw) < 0.3,
			      "an interval shorter than the window is measured at its midpoint");
		}

		double level = sine_sound->get_spectral_level(1, 0.25, 0.35, 1000, speech::WindowType::Rectangular, 0);
		check_near(level, sine_level, 0.05, "spectral level of the sine file");
		// 40 periods of 110 Hz last 0.36 s: at 0.1 s, the window starts before the file.
		auto wide = settings;
		wide.periods = 40;
		bool threw = false;
		try { vowel_sound->get_harmonics(1, 0.1, wide); } catch (std::exception &) { threw = true; }
		check(threw, "H1-H2 whose window starts before the file is an error");

		std::printf("── spectral flatness of sounds ──\n");
		{
			using speech::WindowType;
			// White noise: the periodogram of one window fluctuates around the true (flat) level, so its expected
			// flatness is -10 log10(e) gamma = -2.5 dB; averaging frames brings it towards 0 dB. Average over 20
			// time points to keep the test robust to the noise of the estimate itself.
			auto mean_flatness = [&](const Handle<Sound> &snd, WindowType wt, int frames) {
				double sum = 0;
				int n = 0;
				for (double t = 0.2; t < 0.8; t += 0.03, n++)
					sum += compute_spectral_shape_at(snd, 1, t, 0.025, wt, 300, 7500, 0, frames).flatness;
				return sum / n;
			};
			const double gamma_db = -10 * std::log10(std::exp(1.0)) * 0.5772156649;
			double one = mean_flatness(noise_sound, WindowType::Hann, 1);
			double eight = mean_flatness(noise_sound, WindowType::Hann, 8);
			check_near(one, gamma_db, 0.5, "white noise, one frame: about -2.5 dB");
			check(eight > one + 1.5 && eight < 0 && eight > -1.0,
			      "white noise, 8 frames: closer to 0 dB (" + std::to_string(eight) + ")");
			auto v = compute_spectral_shape_at(vowel_sound, 1, 0.5, 0.025, WindowType::Hann, 300, 5000, 0, 1);
			check(v.flatness < -10, "the vowel is far from flat (" + std::to_string(v.flatness) + " dB)");
			auto v8 = compute_spectral_shape_at(vowel_sound, 1, 0.5, 0.025, WindowType::Hann, 300, 5000, 0, 8);
			check(v8.flatness < -10, "averaging does not make the vowel flat (" + std::to_string(v8.flatness) + " dB)");
			auto sn = compute_spectral_shape_at(sine_sound, 1, 0.3, 0.025, WindowType::Hann, 300, 7500, 0, 1);
			check(sn.flatness < v.flatness, "a sine is peakier than the vowel (" + std::to_string(sn.flatness) + " dB)");
			// The moments of the shape are those of compute_spectral_moments_at, and one frame is the old analysis.
			auto m = compute_spectral_moments_at(vowel_sound, 1, 0.5, 0.025, WindowType::Hann, 300, 5000, 0);
			check(m.cog == v.cog && m.spread == v.spread && m.skewness == v.skewness && m.kurtosis == v.kurtosis,
			      "spectral shape and spectral moments agree");
			check_near(v8.cog, v.cog, 150, "averaging frames leaves the COG of a stationary vowel nearly unchanged");
			// Near the end of the file, the span of the frames is moved inside it.
			auto end = compute_spectral_shape_at(noise_sound, 1, 0.995, 0.025, WindowType::Hann, 300, 7500, 0, 8);
			check(std::isfinite(end.flatness), "frames near the end of the file are moved inside it");
			bool threw = false;
			try { compute_spectral_shape_at(noise_sound, 1, 0.5, 0.025, WindowType::Hann, 300, 7500, 0, 0); }
			catch (std::exception &) { threw = true; }
			check(threw, "zero frames is an error");
		}

		std::printf("── script functions ──\n");
		rt.add_global("vowel", Variant::make(vowel_sound));
		rt.add_global("sine", Variant::make(sine_sound));
		rt.add_global("noise", Variant::make(noise_sound));
		rt.add_global("h1h2_raw", Variant::make(h1h2_raw));
		rt.add_global("h1h2_src", Variant::make(h1h2_src));
		rt.add_global("sine_level", Variant::make(sine_level));
		String script = String(PHON_SOURCE_DIR) + String("/test/sound/test_spectral_measures.phon");
		try
		{
			rt.do_file(script);
			check(true, "test/sound/test_spectral_measures.phon");
		}
		catch (std::exception &e)
		{
			std::printf("%s\n", e.what());
			check(false, "test/sound/test_spectral_measures.phon");
		}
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
	std::printf("all checks passed\n");
	return 0;
}
