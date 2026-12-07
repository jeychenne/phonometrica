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
 * Purpose: see harmonics.hpp.                                                                                         *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <complex>
#include <phon/analysis/harmonics.hpp>

namespace phonometrica::speech {

// X(f) = sum_n x[n] exp(-2 pi i f n / fs). The phasor is advanced by multiplication; over a few thousand samples the
// rounding error stays far below anything that shows in dB.
static std::complex<double> dft_at(std::span<const double> frame, double sample_rate, double frequency)
{
	const double omega = 2.0 * M_PI * frequency / sample_rate;
	const std::complex<double> step = std::polar(1.0, -omega);
	std::complex<double> phasor(1.0, 0.0), sum(0.0, 0.0);
	for (double x : frame)
	{
		sum += x * phasor;
		phasor *= step;
	}
	return sum;
}

double spectral_density_db(std::span<const double> frame, double sample_rate, double frequency)
{
	const auto N = double(frame.size());
	if (N == 0 || sample_rate <= 0) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	auto X = dft_at(frame, sample_rate, frequency);
	double power = std::norm(X) / (sample_rate * N);
	// One-sided spectrum: every frequency but DC and Nyquist is doubled, as in Spectrum.
	if (frequency > 0 && frequency < sample_rate / 2) {
		power *= 2.0;
	}
	return 10.0 * std::log10(std::max(power, 1e-300));
}

double sinusoid_amplitude_db(std::span<const double> frame, double window_sum, double sample_rate, double frequency)
{
	if (frame.empty() || window_sum <= 0 || sample_rate <= 0) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	double amplitude = 2.0 * std::abs(dft_at(frame, sample_rate, frequency)) / window_sum;
	return 20.0 * std::log10(std::max(amplitude, 1e-150));
}

SpectralPeak find_spectral_peak(std::span<const double> frame, double window_sum, double sample_rate,
                                double lo, double hi)
{
	SpectralPeak peak;
	if (!(lo > 0) || !(hi > lo) || frame.empty()) {
		return peak;
	}
	auto level = [&](double f) { return sinusoid_amplitude_db(frame, window_sum, sample_rate, f); };

	// Grid search first, so that the refinement starts next to the highest point even if the range is not unimodal.
	// In practice it is: H1-H2 searches within 10 % of a harmonic, inside the main lobe of a window of a few periods,
	// so a coarse grid is enough.
	constexpr int ngrid = 10;
	const double step = (hi - lo) / ngrid;
	double best_f = lo, best_level = -std::numeric_limits<double>::infinity();
	for (int k = 0; k <= ngrid; k++)
	{
		double f = lo + k * step;
		double value = level(f);
		if (value > best_level) {
			best_level = value;
			best_f = f;
		}
	}

	// Golden-section search for the maximum within one grid step on each side (clipped to [lo, hi]).
	double a = std::max(lo, best_f - step), b = std::min(hi, best_f + step);
	const double ratio = (std::sqrt(5.0) - 1.0) / 2.0;
	double c = b - ratio * (b - a), d = a + ratio * (b - a);
	double fc = level(c), fd = level(d);
	for (int it = 0; it < 40 && (b - a) > 1e-3; it++)
	{
		if (fc > fd) {
			b = d; d = c; fd = fc;
			c = b - ratio * (b - a);
			fc = level(c);
		}
		else {
			a = c; c = d; fc = fd;
			d = a + ratio * (b - a);
			fd = level(d);
		}
	}
	double f = (a + b) / 2;
	double value = level(f);
	if (value >= best_level) {
		peak.frequency = f;
		peak.amplitude = value;
	}
	else {
		peak.frequency = best_f;
		peak.amplitude = best_level;
	}

	return peak;
}

double formant_boost_db(double frequency, double formant, double bandwidth, double sample_rate)
{
	if (!std::isfinite(frequency) || frequency < 0 || !(formant > 0) || !(bandwidth > 0) || !(sample_rate > 0) ||
	    !std::isfinite(formant) || !std::isfinite(bandwidth)) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	const double r = std::exp(-M_PI * bandwidth / sample_rate);
	const double wx = 2.0 * M_PI * formant / sample_rate;
	const double w = 2.0 * M_PI * frequency / sample_rate;
	const double a = r * r + 1.0 - 2.0 * r * std::cos(wx + w);
	const double b = r * r + 1.0 - 2.0 * r * std::cos(wx - w);
	const double dc = r * r + 1.0 - 2.0 * r * std::cos(wx); // normalises the gain to 1 (0 dB) at DC

	return 20.0 * std::log10(dc) - 10.0 * std::log10(a) - 10.0 * std::log10(b);
}

HarmonicAmplitudes measure_harmonics(std::span<const double> segment, double sample_rate, double f0, double tolerance)
{
	HarmonicAmplitudes h;
	if (!(f0 > 0) || !(sample_rate > 0) || !(tolerance > 0) || tolerance >= 0.5) {
		return h;
	}
	const auto N = segment.size();
	// The Hann window's main lobe is 4 / T wide: below two periods, H1 and H2 would merge. One sample of slack, since
	// a window of exactly two periods may be a sample short once rounded to whole samples.
	if (double(N + 1) / sample_rate * f0 < 2.0 || 2.0 * f0 * (1.0 + tolerance) >= sample_rate / 2) {
		return h;
	}

	double mean = 0;
	for (double x : segment) mean += x;
	mean /= double(N);

	std::vector<double> frame(N);
	double window_sum = 0;
	for (size_t n = 0; n < N; n++)
	{
		// Hann window over the whole segment, sampled at the middle of each sample so that it is symmetric.
		double w = 0.5 * (1.0 - std::cos(2.0 * M_PI * (double(n) + 0.5) / double(N)));
		frame[n] = (segment[n] - mean) * w;
		window_sum += w;
	}

	auto p1 = find_spectral_peak(frame, window_sum, sample_rate, f0 * (1.0 - tolerance), f0 * (1.0 + tolerance));
	auto p2 = find_spectral_peak(frame, window_sum, sample_rate, 2.0 * f0 * (1.0 - tolerance),
	                             2.0 * f0 * (1.0 + tolerance));
	if (std::isnan(p1.amplitude) || std::isnan(p2.amplitude)) {
		return h;
	}

	h.f0 = f0;
	h.h1_frequency = p1.frequency;
	h.h2_frequency = p2.frequency;
	h.h1 = p1.amplitude;
	h.h2 = p2.amplitude;
	h.h1h2 = h.h1 - h.h2;
	h.voiced_frames = 1;

	return h;
}

void correct_harmonics(HarmonicAmplitudes &h, double f1, double b1, double f2, double b2, double sample_rate)
{
	if (std::isnan(h.h1) || std::isnan(h.h2)) {
		return;
	}
	double c11 = formant_boost_db(h.h1_frequency, f1, b1, sample_rate);
	double c12 = formant_boost_db(h.h1_frequency, f2, b2, sample_rate);
	double c21 = formant_boost_db(h.h2_frequency, f1, b1, sample_rate);
	double c22 = formant_boost_db(h.h2_frequency, f2, b2, sample_rate);
	if (std::isnan(c11) || std::isnan(c12) || std::isnan(c21) || std::isnan(c22)) {
		return;
	}

	h.f1 = f1; h.b1 = b1;
	h.f2 = f2; h.b2 = b2;
	h.h1_corrected = h.h1 - c11 - c12;
	h.h2_corrected = h.h2 - c21 - c22;
	h.h1h2_corrected = h.h1_corrected - h.h2_corrected;
}

HarmonicAmplitudes average_harmonics(const std::vector<HarmonicAmplitudes> &frames)
{
	HarmonicAmplitudes result;
	auto mean = [&frames](double HarmonicAmplitudes::*field) {
		double sum = 0;
		intptr_t n = 0;
		for (auto &h : frames)
		{
			double x = h.*field;
			if (std::isfinite(x)) {
				sum += x;
				n++;
			}
		}
		return n > 0 ? sum / double(n) : std::numeric_limits<double>::quiet_NaN();
	};

	for (auto field : { &HarmonicAmplitudes::f0, &HarmonicAmplitudes::h1_frequency,
	                    &HarmonicAmplitudes::h2_frequency, &HarmonicAmplitudes::h1, &HarmonicAmplitudes::h2,
	                    &HarmonicAmplitudes::h1h2, &HarmonicAmplitudes::f1, &HarmonicAmplitudes::b1,
	                    &HarmonicAmplitudes::f2, &HarmonicAmplitudes::b2, &HarmonicAmplitudes::h1_corrected,
	                    &HarmonicAmplitudes::h2_corrected, &HarmonicAmplitudes::h1h2_corrected })
	{
		result.*field = mean(field);
	}
	for (auto &h : frames)
	{
		if (std::isfinite(h.h1h2)) {
			result.voiced_frames++;
		}
	}

	return result;
}

} // namespace phonometrica::speech
