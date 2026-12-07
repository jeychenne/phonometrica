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
 * Purpose: spectral level at a frequency, and the amplitudes of the first two harmonics (H1, H2).                     *
 *                                                                                                                     *
 *   * The spectral level is the power spectral density of a windowed frame, evaluated exactly at the requested        *
 *     frequency (a DFT at one frequency rather than an FFT sampled on bins). It is on the same scale as the FFT       *
 *     spectrum (see Spectrum), so a value read here matches the curve of the spectrum view.                           *
 *   * H1 and H2 are the amplitudes of the spectral peaks found near f0 and 2 f0 in a Hann-windowed frame of a few     *
 *     pitch periods, in dB relative to a sine of amplitude 1: a component a sin(2 pi f t) measures 20 log10(a).       *
 *   * H1* and H2* are H1 and H2 corrected for the boost of the first two formants, following Iseli & Alwan (2004)     *
 *     and Iseli, Shue & Alwan (2007), as in VoiceSauce: each formant is modelled as a digital resonator with unit     *
 *     gain at DC, and its gain at the harmonic is subtracted.                                                         *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_HARMONICS_HPP
#define PHONOMETRICA_HARMONICS_HPP

#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace phonometrica::speech {

// Power spectral density (dB) of a frame that has already been windowed, at `frequency` (Hz):
//
//     10 log10(2 |X(f)|^2 / (fs N)),   X(f) = sum_n x[n] exp(-2 pi i f n / fs)
//
// where N is the length of the frame. This is the normalisation of Spectrum (one-sided spectrum), so that the value
// lies on the curve of the FFT spectrum view. Digital silence gives -3000 dB (power floored at 1e-300).
double spectral_density_db(std::span<const double> frame, double sample_rate, double frequency);

// Amplitude (dB re 1) of a sinusoidal component at `frequency` in a frame windowed by a window whose samples sum to
// `window_sum`: 20 log10(2 |X(f)| / window_sum). A component a sin(2 pi f t) gives 20 log10(a) when it is resolved.
double sinusoid_amplitude_db(std::span<const double> frame, double window_sum, double sample_rate, double frequency);

struct SpectralPeak
{
	double frequency = std::numeric_limits<double>::quiet_NaN(); // Hz
	double amplitude = std::numeric_limits<double>::quiet_NaN(); // dB re 1, as sinusoid_amplitude_db
};

// Highest point of sinusoid_amplitude_db over [lo, hi] Hz: a grid search, refined by golden-section search around the
// best grid point.
SpectralPeak find_spectral_peak(std::span<const double> frame, double window_sum, double sample_rate,
                                double lo, double hi);

// Gain (dB) at `frequency` of a formant at `formant` Hz with bandwidth `bandwidth` Hz, modelled as a digital
// resonator with unit gain at DC (Iseli & Alwan 2004):
//
//     r = exp(-pi B / fs),  wx = 2 pi F / fs,  w = 2 pi f / fs
//     boost = 20 log10(1 - 2 r cos(wx) + r^2)
//           - 10 log10(1 - 2 r cos(wx + w) + r^2) - 10 log10(1 - 2 r cos(wx - w) + r^2)
//
// Returns NaN if any argument is not a positive finite number (f may be 0).
double formant_boost_db(double frequency, double formant, double bandwidth, double sample_rate);

// Amplitudes of the first two harmonics, raw and corrected for the first two formants. All fields are NaN when
// undefined: everything is NaN in an unvoiced frame, and the corrected values (and the formants) are NaN when the
// formants could not be measured.
struct HarmonicAmplitudes
{
	static constexpr double nan = std::numeric_limits<double>::quiet_NaN();

	double f0 = nan;            // Hz, from the pitch tracker
	double h1_frequency = nan;  // Hz, where the peak near f0 was found
	double h2_frequency = nan;  // Hz, where the peak near 2 f0 was found
	double h1 = nan;            // dB re 1
	double h2 = nan;            // dB re 1
	double h1h2 = nan;          // H1 - H2 (dB)

	double f1 = nan, b1 = nan;  // Hz, from the formant tracker
	double f2 = nan, b2 = nan;  // Hz
	double h1_corrected = nan;  // H1*: H1 minus the boost of F1 and F2 at h1_frequency (dB)
	double h2_corrected = nan;  // H2*: H2 minus the boost of F1 and F2 at h2_frequency (dB)
	double h1h2_corrected = nan; // H1* - H2* (dB)

	// Number of voiced frames that contributed (1 or 0 for a single frame; see average_harmonics).
	intptr_t voiced_frames = 0;
};

// Measure H1 and H2 in `segment`, a stretch of signal centred on the time of measurement that spans a few periods of
// `f0` (the caller chooses how many; 4 is a good default). The mean is removed, a Hann window is applied over the
// whole segment, and the peaks are searched within +/- `tolerance` (relative) of f0 and 2 f0. Only the raw fields are
// filled (f0, h1, h2, their frequencies, h1h2); the corrected ones are left NaN. Returns all NaN if f0 is not
// positive or the segment is too short to resolve the harmonics (less than 2 periods).
HarmonicAmplitudes measure_harmonics(std::span<const double> segment, double sample_rate, double f0,
                                     double tolerance = 0.1);

// Fill the formant and corrected fields of `h` from the frequencies and bandwidths of F1 and F2, using
// formant_boost_db at the frequencies of the two peaks. Leaves them NaN if the raw values or the formants are not
// defined.
void correct_harmonics(HarmonicAmplitudes &h, double f1, double b1, double f2, double b2, double sample_rate);

// Mean of several frames: each field is averaged (in dB) over the frames where it is defined, and voiced_frames is
// the number of frames whose raw values are defined.
HarmonicAmplitudes average_harmonics(const std::vector<HarmonicAmplitudes> &frames);

} // namespace phonometrica::speech

#endif // PHONOMETRICA_HARMONICS_HPP
