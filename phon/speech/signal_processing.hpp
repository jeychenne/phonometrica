/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 1997-2005  Kåre Sjölander <kare@speech.kth.se>                                                        *
 * Copyright (C) 2019-2026 Julien Eychenne <jeychenne@gmail.com>                                                       *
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
 * Created: 31/03/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: signal processing routines.                                                                                *
 *                                                                                                                     *
 * Note: This file contains code derived from the Snack Sound Toolkit. See file BSD.txt. The latest version can be     *
 * found at http://www.speech.kth.se/snack/.                                                                           *
 * The Praat pitch tracker, the resampling for LPC analysis, the intensity analysis and the Gaussian window are derived*
 * from Praat, by Paul Boersma (GNU GPL 3 or later): see praat_pitch.cpp and signal_processing.cpp.                    *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.6 (Anthropic), based  *
 * on published statistical literature and reference R implementations.                                                *
 * All AI-assisted logic has been manually audited, refactored, and validated against a diverse suite of datasets and  *
 * reference R packages to ensure mathematical accuracy and implementation integrity.                                  *
 * While every effort has been made to ensure reliability, this software is provided without a guarantee of being      *
 * bug-free. In the event that discrepancies or errors are discovered, the author will do his best to address them.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_PROCESSING_HPP
#define PHONOMETRICA_SIGNAL_PROCESSING_HPP

#include <cmath>
#include <complex>
#include <vector>
#include <span>
#include <phon/array.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica { namespace speech {

enum class WindowType
{
    Bartlett,
    Blackman,
    Gaussian,
    Hamming,
    Hann,
    Kaiser,
    Rectangular
};

enum class PitchTracker
{
	Harvest,
	Reaper,
	Rapt,
	Swipe,
	Praat
};

class FFT
{
public:

	FFT(intptr_t nfft);

	~FFT();

	Array<std::complex<double>> &process(const Array<double> &data);

private:

	void *impl;

	intptr_t nfft;

	Array<double> input;
	Array<std::complex<double>> output;
};


Array<double> create_window(intptr_t N, intptr_t fftlen, WindowType type);

// Intensity analysis, derived from Praat's Sound: To Intensity (Sound_to_Intensity.cpp, by Paul Boersma).
//
// The window is a Kaiser window (beta = 2 pi^2 + 0.5, close to a Gaussian) whose physical duration is 6.4 / min_pitch,
// which gives an effective duration of 3.2 / min_pitch: periodicity at or above min_pitch is smoothed out of the
// contour. Its length is odd (2h + 1 samples, centred on sample h). The window is cached per thread, since point
// measurements in a concordance request the same one many times.
const std::vector<double> &get_intensity_window(int samplerate, double min_pitch);

// Default time step of an intensity contour: a quarter of the effective window duration, as in Praat.
inline double default_intensity_time_step(double min_pitch) { return 0.8 / min_pitch; }

// Intensity (dB, 10 log10(power / 4e-10), i.e. relative to the auditory threshold of 2e-5 Pa) of the frame centred on
// samples[centre]. The power is the window-weighted mean of the squared signal: sum(x^2 w) / sum(w), the window being
// applied once (to the power, not to the signal). With subtract_mean, the mean of the frame is removed first, so that
// a DC offset does not count as sound. The window is clipped to the available samples. Returns 0 for digital silence.
double get_intensity(std::span<const double> samples, intptr_t centre, std::span<const double> window,
                     bool subtract_mean = true);


// Calculate LPC coefficients from a speech frame.
std::vector<double> get_lpc_coefficients(const Array<double> &frame, int npole);

// Get formant frequencies and bandwidths from a set of LPC coefficients.
bool get_formants(const std::vector<double> &lpc_coeffs, double Fs, std::vector<double> &freqs, std::vector<double> &bw);

Array<std::complex<double>> specgram(const Array<double> &data, int nfft, intptr_t noverlap, intptr_t window_size, WindowType window_type = WindowType::Hann);

Array<double> medfilt1(const Array<double> &signal, int n);

// `reference_peak` (Praat's tracker only): the largest absolute deviation from the mean of the recording that `input`
// is part of, to which the silence threshold is relative, as when Praat analyses the whole recording. If it is 0, the
// peak of `input` is used.
std::vector<double> get_pitch(PitchTracker algorithm, const Array<double> &input, double sample_rate, double min_pitch, double max_pitch, double time_step, double voicing_threshold, double octave_jump_cost = 0.35, double voicing_cost = 0.14, double silence_threshold = 0.03, double octave_cost = 0.01, bool use_gaussian = false, double reference_peak = 0.0);

// Where the frames returned by get_pitch() lie: frame k is centred at first_offset + k * step seconds after the first
// input sample. The step is the time step as each tracker applies it: Praat's tracker keeps `time_step` exactly (frame
// k starts at the sample nearest to k * time_step), but the SPTK trackers truncate it to whole samples, so frame times
// must be computed from `step`, not from `time_step`, over a long stretch.
struct PitchFrameTiming
{
	double first_offset = 0;
	double step = 0;
};
PitchFrameTiming get_pitch_frame_timing(PitchTracker algorithm, double sample_rate, double min_pitch, double time_step,
                                        bool use_gaussian = false);

// Length in samples of the analysis window of get_pitch_praat() (even, as in Praat).
int praat_pitch_window_length(double sample_rate, double min_pitch, bool use_gaussian);

// Praat-style raw autocorrelation pitch tracker.
// If `use_gaussian` is false (default), a 3-period Hanning window is used, matching Praat's default `To Pitch...`
// command. If true, a 6-period Gaussian window is used, matching Praat's "very accurate" mode.
//
// If `out_strengths` is non-null, it is populated with one entry per output frame: the normalised
// autocorrelation peak (the "corrected r" of Boersma 1993) of the Viterbi-chosen candidate at that
// frame, or 0.0 if the chosen candidate is the unvoiced one. This is the quantity that HNR is
// derived from: HNR_dB = 10 * log10(r / (1 - r)). Used by the voice-quality kernel.
std::vector<double> get_pitch_praat(const Array<double> &input, double sample_rate, double min_pitch, double max_pitch, double time_step, double voicing_threshold, double octave_jump_cost = 0.35, double voicing_cost = 0.14, double silence_threshold = 0.03, double octave_cost = 0.01, bool use_gaussian = false, std::vector<double> *out_strengths = nullptr, double reference_peak = 0.0);

// Apply pre-emphasis for formant analysis.
void pre_emphasis(Array<double> &data, double Fs, double threshold);

// Windowed sinc interpolation, ported from Praat (Paul Boersma; see the .cpp file): the value of `y` at the real index
// `x`, counted from 1, from at most `max_depth` samples on each side, with a raised-cosine window of half-width
// max_depth + 0.5 samples.
double interpolate_sinc(std::span<const double> y, double x, intptr_t max_depth);

// Resampling for LPC analysis, ported from Praat (Paul Boersma; see the .cpp file): low-pass filter `x` (sampled at
// `rate`) at `new_rate` / 2 with Praat's FFT brick-wall filter, then compute the `count` samples at
// `first_time + k / new_rate` by Praat's windowed sinc interpolation (depth 50). Times are relative to x[0], which is at
// time 0; output samples outside the input are 0.
Array<double> resample_for_lpc(std::span<const double> x, double rate, double new_rate, double first_time,
                               intptr_t count);

void apply_gaussian_window(std::span<double> win, size_t N);

}} // namespace phonometrica::speech

#endif // PHONOMETRICA_SIGNAL_PROCESSING_HPP
