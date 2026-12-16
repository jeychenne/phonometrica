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
 * Created: 11/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Spectral shape measures from a power spectrum: the four spectral moments (centre of gravity, spread,      *
 *          skewness, kurtosis) and spectral flatness (Wiener entropy). The moments treat the power spectrum as a      *
 *          probability distribution over frequency; flatness is the ratio of the geometric to the arithmetic mean of   *
 *          the power, in dB (0 dB for a flat spectrum, lower for a peaky one). The power spectrum is that of a single  *
 *          window or the average of several overlapping windows (Welch's method).                                     *
 *                                                                                                                     *
 *          This module is Qt-free and belongs to the application layer.                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SPECTRAL_MOMENTS_HPP
#define PHONOMETRICA_SPECTRAL_MOMENTS_HPP

#include <cmath>
#include <vector>
#include <phon/array.hpp>
#include <phon/application/sound.hpp>
#include <phon/analysis/signal_processing.hpp>

namespace phonometrica {

/// The four spectral moments.
struct SpectralMoments
{
	double cog      = std::nan("");   ///< Centre of gravity (1st moment), in Hz
	double spread   = std::nan("");   ///< Standard deviation (2nd moment), in Hz
	double skewness = std::nan("");   ///< Skewness (3rd moment), dimensionless
	double kurtosis = std::nan("");   ///< Excess kurtosis (4th moment), dimensionless
};

/// Compute spectral moments from a linear power spectrum.
///
/// @param power           Linear power values (not dB), one per frequency bin.
///                         Indices are 0-based.
/// @param bin_count       Number of bins in @p power.
/// @param freq_resolution Frequency spacing between consecutive bins (Hz).
/// @param min_freq        Lower bound of the frequency range to consider (Hz).
/// @param max_freq        Upper bound of the frequency range to consider (Hz).
///
/// @return The four spectral moments. If the total power in the range is zero
///         (silence), all moments are NaN.
SpectralMoments compute_spectral_moments(const double *power, intptr_t bin_count,
                                         double freq_resolution,
                                         double min_freq, double max_freq);

/// Convenience overload for std::vector.
inline SpectralMoments compute_spectral_moments(const std::vector<double> &power,
                                                double freq_resolution,
                                                double min_freq, double max_freq)
{
	return compute_spectral_moments(power.data(), static_cast<intptr_t>(power.size()),
	                                freq_resolution, min_freq, max_freq);
}

/// Compute the spectral flatness (Wiener entropy) of a linear power spectrum: the ratio of the geometric mean to
/// the arithmetic mean of the power in [min_freq, max_freq], in dB (10 log10 of the ratio).
///
/// The value is 0 dB for a perfectly flat spectrum and goes down as the power concentrates in fewer bins. The
/// periodogram of white noise is not flat (each bin fluctuates around the true level): from a single window, its
/// expected flatness is about -2.5 dB; averaging frames (Welch's method) brings it closer to 0 dB.
///
/// @return The flatness in dB; NaN if the range holds fewer than two bins or no power (silence), -inf if a bin in
///         the range has no power while others do.
double compute_spectral_flatness(const double *power, intptr_t bin_count, double freq_resolution,
                                 double min_freq, double max_freq);

/// Convert a flatness in dB to the linear ratio of the geometric to the arithmetic mean, between 0 and 1 (-inf dB
/// gives 0, NaN stays NaN).
inline double flatness_to_ratio(double flatness_db)
{
	return std::pow(10.0, flatness_db / 10.0);
}

/// Convenience overload for std::vector.
inline double compute_spectral_flatness(const std::vector<double> &power, double freq_resolution,
                                        double min_freq, double max_freq)
{
	return compute_spectral_flatness(power.data(), static_cast<intptr_t>(power.size()), freq_resolution,
	                                 min_freq, max_freq);
}

/// The four spectral moments and spectral flatness.
struct SpectralShape : SpectralMoments
{
	double flatness = std::nan("");   ///< Spectral flatness (Wiener entropy), in dB
};

/// A one-sided linear power spectrum.
struct PowerSpectrum
{
	std::vector<double> power;        ///< One value per bin, from 0 Hz to the Nyquist frequency
	double freq_resolution = 0;       ///< Spacing between bins (Hz)
	double min_freq = 0;              ///< Range requested, clipped to [0, Nyquist] (Hz)
	double max_freq = 0;

	bool empty() const { return power.empty(); }
};

/// Compute the power spectrum around a time point in a sound file.
///
/// With one frame, the analysis window lasts @p window_duration and is centred on @p time. With several frames
/// (Welch's method), the frames last @p window_duration each, overlap by half and are centred together on @p time,
/// so that they span window_duration * (frames + 1) / 2; their power spectra are averaged. The window (or the span
/// of the frames) is moved inside the file when it runs past either end, and shortened if the file is too short.
/// Each frame is pre-emphasised (if @p preemph > 0) and weighted with the window function before its FFT.
///
/// @param sound           The sound file.
/// @param channel         Channel to analyse (0 = average, 1..N = specific).
/// @param time            Centre of the analysis (seconds).
/// @param window_duration Duration of one analysis window (seconds).
/// @param window_type     Window function to apply before the FFT.
/// @param min_freq        Lower bound of the frequency range (Hz). 0 = DC.
/// @param max_freq        Upper bound of the frequency range (Hz). 0 = Nyquist.
/// @param preemph         Pre-emphasis threshold frequency (Hz). 0 = disabled.
/// @param frames          Number of frames to average (1 = a single window).
///
/// @return The power spectrum, empty if the window is too short to analyse.
PowerSpectrum compute_power_spectrum_at(const Handle<Sound> &sound, int channel, double time,
                                        double window_duration, speech::WindowType window_type,
                                        double min_freq, double max_freq, double preemph, int frames = 1);

/// Compute the spectral moments and the spectral flatness at a time point in a sound file. This is the function used
/// by manual measurement (sound/annotation view), acoustic queries and scripts. See compute_power_spectrum_at() for
/// the parameters. The result is all NaN if the window is too short.
SpectralShape compute_spectral_shape_at(const Handle<Sound> &sound, int channel, double time,
                                        double window_duration, speech::WindowType window_type,
                                        double min_freq, double max_freq, double preemph, int frames = 1);

/// Compute the spectral moments at a time point in a sound file (see compute_spectral_shape_at()).
SpectralMoments compute_spectral_moments_at(const Handle<Sound> &sound,
                                            int channel,
                                            double time,
                                            double window_duration,
                                            speech::WindowType window_type,
                                            double min_freq,
                                            double max_freq,
                                            double preemph,
                                            int frames = 1);

} // namespace phonometrica

#endif // PHONOMETRICA_SPECTRAL_MOMENTS_HPP
