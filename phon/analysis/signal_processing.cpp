/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 1992-2008,2010-2012,2014-2020 Paul Boersma                                                            *
 * Copyright (C) 1997-2005  Kåre Sjölander <kare@speech.kth.se>                                                        *
 * Copyright (C) 2019-2026 Julien Eychenne <jeychenne@gmail.com>                                                       *
 *                                                                                                                     *
 * Portions of this file are derived from Praat: the resampling of sounds for LPC analysis, from Sound.cpp             *
 * (Sound_resample: anti-aliasing filter) and NUMinterpol.cpp (NUM_interpolate_sinc); the intensity analysis, from     *
 * Sound_to_Intensity.cpp; and the Gaussian window, from Sound_to_Pitch.cpp.                                           *
 *     Praat: doing phonetics by computer. Copyright (C) 1992-2026 Paul Boersma.                                       *
 *     https://github.com/praat/praat — licensed under the GNU General Public License v3 or later.                     *
 *                                                                                                                     *
 * The LPC analysis (lpc_burg) is translated from librosa (Copyright (c) 2013-2026, librosa development team; ISC      *
 * License): see file ISC-librosa.txt, which reproduces librosa's notice and licence. https://librosa.org              *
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

#include <cstdlib>
#include <memory>
#include <algorithm>
#include <numeric> // std::iota
#include <phon/definitions.hpp>
#include <phon/third_party/pocketfft-cpp/pocketfft_hdronly.h>
#include <phon/analysis/signal_processing.hpp>
#include <phon/third_party/sptk4/include/SPTK/analysis/pitch_extraction_by_harvest.h>
#include <phon/third_party/sptk4/include/SPTK/analysis/pitch_extraction_by_reaper.h>
#include <phon/third_party/sptk4/include/SPTK/analysis/pitch_extraction_by_rapt.h>
#include <phon/third_party/swipe/swipe.h>
#include <phon/third_party/Eigen/unsupported/Eigen/Polynomials>

namespace phonometrica {
namespace speech {


/**
 * Compute the zeroeth order modified Bessel function of the first kind I0(x).
 * This is a clean-room implementation based on the power series expansion,
 * optimized for the numerical ranges typically seen in Kaiser window calculations.
 */
static double zeroethOrderBessel(double x)
{
	const double x_abs = std::abs(x);

	// For very small x, I0(x) approaches 1.0 quickly.
	if (x_abs < 1e-10) {
		return 1.0;
	}

	// Power series expansion
	// I0(x) = 1 + sum_{k=1}^inf [ (x^2 / 4)^k / (k!)^2 ]
	// We compute this iteratively to avoid calculating factorials directly.

	double sum = 1.0;
	double term = 1.0;
	double x_half_sq = (x * x) / 4.0;

	for (int k = 1; k <= 100; ++k) {
		term *= x_half_sq / (k * k);
		sum += term;

		// Convergence check: stop if the term is insignificantly small
		// compared to the total sum (machine epsilon).
		if (term < (sum * 1e-16)) {
			break;
		}
	}

	return sum;
}

Array<double> create_window(intptr_t N, intptr_t fftlen, WindowType type)
{
    Array<double> result(fftlen, 0.0);
    intptr_t i;

    if (N > fftlen)
	    N = fftlen;

	double *win = result.data();

	switch (type)
    {
    case WindowType::Rectangular:
    {
        for (i = 0; i < N; i++)
            win[i] = (double) 1.0;
    }
        break;
    case WindowType::Hann:
    {
        for (i = 0; i < N; i++)
            win[i] = (double) (0.5 * (1.0 - cos(i * 2.0 * M_PI / (N - 1))));
    }
        break;
    case WindowType::Bartlett:
    {
        for (i = 0; i < N / 2; i++)
            win[i] = (double) (((2.0 * i) / (N - 1)));
        for (i = N / 2; i < N; i++)
            win[i] = (double) (2.0 * (1.0 - ((double) i / (N - 1))));
    }
        break;
    case WindowType::Blackman:
    {
        for (i = 0; i < N; i++)
            win[i] = (double) ((0.42 - 0.5 * cos(i * 2.0 * M_PI / (N - 1))
                                + 0.08 * cos(i * 4.0 * M_PI / (N - 1))));
    }
        break;
    case WindowType::Gaussian:
    {
		// apply_gaussian_window uses *= so we must seed with 1.0 first;
		// otherwise the zero-initialized array stays zero.
		for (i = 0; i < N; i++)
			win[i] = 1.0;
		apply_gaussian_window(result, N);
    }
	    break;
    case WindowType::Hamming:
    {
        for (i = 0; i < N; i++)
            win[i] = (double) (0.54 - 0.46 * cos(i * 2.0 * M_PI / (N - 1)));
    }
	    break;
	case WindowType::Kaiser:
	{
		// Beta 5.5 - 6.0 is the "sweet spot" for speech/phonetics.
		// It provides better side-lobe rejection than Hamming (-43dB) without the strong blurring of Blackman.
		const double beta = 5.5;
		const double inv_i0_beta = 1.0 / zeroethOrderBessel(beta);
		const double M_minus_1 = static_cast<double>(N - 1);

		for (i = 0; i < N; i++) {
			// Calculate the normalized index centered at 0: range [-1, 1]
			// Handle the N=1 case to avoid division by zero
			double term = (M_minus_1 > 0) ? (2.0 * i / M_minus_1) - 1.0 : 0.0;

			double argument = beta * std::sqrt(std::max(0.0, 1.0 - (term * term)));
			win[i] = zeroethOrderBessel(argument) * inv_i0_beta;
		}
	}
		break;
    }

    return result;
}

const std::vector<double> &get_intensity_window(int samplerate, double min_pitch)
{
	struct Cache { int samplerate = 0; double min_pitch = 0; std::vector<double> window; };
	thread_local Cache cache;
	if (cache.samplerate == samplerate && cache.min_pitch == min_pitch && !cache.window.empty()) {
		return cache.window;
	}

	// Same construction as Praat (Sound_to_Intensity.cpp, by Paul Boersma): half = 3.2 / min_pitch, h = floor(half * fs) samples on each side,
	// w(i) = I0(beta * sqrt(1 - x^2)) with x = i / (half * fs).
	const double half_duration = 3.2 / min_pitch;
	const auto h = (intptr_t) std::floor(half_duration * samplerate);
	const double beta = 2 * M_PI * M_PI + 0.5;
	std::vector<double> window(2 * h + 1);
	for (intptr_t i = -h; i <= h; i++)
	{
		double x = double(i) / samplerate / half_duration;
		double root = 1.0 - x * x;
		window[i + h] = (root <= 0.0) ? 0.0 : zeroethOrderBessel(beta * std::sqrt(root));
	}

	cache.samplerate = samplerate;
	cache.min_pitch = min_pitch;
	cache.window = std::move(window);

	return cache.window;
}

// One frame of Praat's Sound_to_Intensity (fon/Sound_to_Intensity.cpp, by Paul Boersma, GNU GPL 3 or later).
double get_intensity(std::span<const double> samples, intptr_t centre, std::span<const double> window, bool subtract_mean)
{
	const auto h = intptr_t(window.size() / 2);
	const auto n = intptr_t(samples.size());
	const intptr_t first = std::max<intptr_t>(centre - h, 0);
	const intptr_t last = std::min<intptr_t>(centre + h, n - 1);
	if (last < first) {
		return 0.0;
	}

	double mean = 0.0;
	if (subtract_mean)
	{
		for (intptr_t i = first; i <= last; i++) mean += samples[i];
		mean /= double(last - first + 1);
	}

	double sum_xw = 0.0, sum_w = 0.0;
	for (intptr_t i = first; i <= last; i++)
	{
		double x = samples[i] - mean;
		double w = window[i - centre + h];
		sum_xw += x * x * w;
		sum_w += w;
	}
	if (sum_w <= 0.0) {
		return 0.0;
	}

	constexpr double Iref = 4.0e-10;
	double power = sum_xw / sum_w;
	double dB = 10 * std::log10(power / Iref);

	return std::isfinite(dB) ? dB : 0.0;
}

// Credits: https://stackoverflow.com/a/12399290
template <typename T>
static std::vector<size_t> sort_indices(const std::vector<T> &v) {

	// initialize original index locations
	std::vector<size_t> idx(v.size());
	std::iota(idx.begin(), idx.end(), 0);

	// sort indexes based on comparing values in v
	sort(idx.begin(), idx.end(), [&v](size_t i1, size_t i2) {return v[i1] < v[i2];});

	return idx;
}

// This function is a C++ translation of the function __lpc() in librosa (librosa/core/audio.py).
// Copyright (c) 2013-2026, librosa development team. ISC License: see file ISC-librosa.txt.
static std::vector<double> lpc_burg(const Array<double> &x, int order)
{
    // This implementation follows the description of Burg's algorithm given in
    // section III of Marple's paper referenced in the following paper:
    //            A New Autoregressive Spectrum Analysis Algorithm.
	//           IEEE Transactions on Accoustics, Speech, and Signal Processing
	//           vol 28, no. 4, 1980.
    //
    // We use the Levinson-Durbin recursion to compute AR coefficients for each
    // increasing model order by using those from the last. We maintain two
    // arrays and then flip them each time we increase the model order so that
    // we may use all the coefficients from the previous order while we compute
    // those for the new one. These two arrays hold ar_coeffs for order M and
    // order M-1.  (Corresponding to a_{M,k} and a_{M-1,k} in eqn 5)
	std::vector<double> ar_coeffs(order + 1, 0.0);
    ar_coeffs[0] = 1.0;
    std::vector<double> ar_coeffs_prev(order + 1, 0.0);
    ar_coeffs_prev[0] = 1.0;

    // These two arrays hold the forward and backward prediction error. They
    // correspond to f_{M-1,k} and b_{M-1,k} in eqns 10, 11, 13 and 14 of
    // Marple. First they are used to compute the reflection coefficient at
    // order M from M-1 then are re-used as f_{M,k} and b_{M,k} for each
    // iteration of the below loop
    std::vector<double> fwd_pred_error(x.begin()+1, x.end());
    std::vector<double> bwd_pred_error(x.begin(), x.end()-1);

    // DEN_{M} from eqn 16 of Marple.
    auto den = std::inner_product(fwd_pred_error.begin(), fwd_pred_error.end(), fwd_pred_error.begin(), 0.0) +
    		std::inner_product(bwd_pred_error.begin(), bwd_pred_error.end(), bwd_pred_error.begin(), 0.0);

    for (int i = 0; i < order; i++)
	{
		if (den <= 0)
		{
#ifdef PHON_DEBUG
			PHON_LOG("Potential numerical error in LPC analysis: input ill-conditioned?\n");
#endif
			for (size_t k = 0; k < ar_coeffs.size(); k++) {
				ar_coeffs[k] = 0;
			}
			return ar_coeffs;
		}

		// Eqn 15 of Marple, with fwd_pred_error and bwd_pred_error
		// corresponding to f_{M-1,k+1} and b{M-1,k} and the result as a_{M,M}
		// reflect_coeff = dtype(-2) * np.dot(bwd_pred_error, fwd_pred_error) / dtype(den)
		auto reflect_coeff = -2 * std::inner_product(bwd_pred_error.begin(), bwd_pred_error.end(), fwd_pred_error.begin(), 0.0) / den;

		// Now we use the reflection coefficient and the AR coefficients from
		// the last model order to compute all of the AR coefficients for the
		// current one.  This is the Levinson-Durbin recursion described in
		// eqn 5.
		// Note 1: We don't have to care about complex conjugates as our signals
		// are all real-valued
		// Note 2: j counts 1..order+1, i-j+1 counts order..0
		// Note 3: The first element of ar_coeffs* is always 1, which copies in
		// the reflection coefficient at the end of the new AR coefficient array
		// after the preceding coefficients
		std::swap(ar_coeffs_prev, ar_coeffs);
		for (int j = 1; j < i + 2; j++) {
			ar_coeffs[j] = ar_coeffs_prev[j] + reflect_coeff * ar_coeffs_prev[i - j + 1];
		}

		// Update the forward and backward prediction errors corresponding to
		// eqns 13 and 14.  We start with f_{M-1,k+1} and b_{M-1,k} and use them
		// to compute f_{M,k} and b_{M,k}
		auto fwd_pred_error_tmp = fwd_pred_error;
		for (size_t k = 0; k < fwd_pred_error.size(); k++) {
			fwd_pred_error[k] = fwd_pred_error[k] + reflect_coeff * bwd_pred_error[k];
		}
		for (size_t k = 0; k < bwd_pred_error.size(); k++) {
			bwd_pred_error[k] = bwd_pred_error[k] + reflect_coeff * fwd_pred_error_tmp[k];
		}

		// SNIP - we are now done with order M and advance. M-1 <- M

		// Compute DEN_{M} using the recursion from eqn 17.
		//
		// reflect_coeff = a_{M-1,M-1}      (we have advanced M)
		// den =  DEN_{M-1}                 (rhs)
		// bwd_pred_error = b_{M-1,N-M+1}   (we have advanced M)
		// fwd_pred_error = f_{M-1,k}       (we have advanced M)
		// den <- DEN_{M}                   (lhs)
		//

		auto q = 1.0 - reflect_coeff * reflect_coeff;
		den = q * den - bwd_pred_error.back() * bwd_pred_error.back() - fwd_pred_error.front() * fwd_pred_error.front();

		// Shift up forward error.
		//
		// fwd_pred_error <- f_{M-1,k+1}
		// bwd_pred_error <- b_{M-1,k}
		//
		// N.B. We do this after computing the denominator using eqn 17 but
		// before using it in the numerator in eqn 15.
		fwd_pred_error.erase(fwd_pred_error.begin());
		bwd_pred_error.pop_back();
	}

    return ar_coeffs;
}

std::vector<double> get_lpc_coefficients(const Array<double> &x, int order)
{
	return lpc_burg(x, order);
}

// Formant estimation partly based on
// https://www.mathworks.com/help/signal/ug/formant-estimation-with-lpc-coefficients.html
bool get_formants(const std::vector<double> &lpc_coeffs, double Fs, std::vector<double> &freqs, std::vector<double> &bw)
{
	constexpr double M_2PI = 2 * M_PI;
	auto coeffs = Eigen::VectorXd::Map(lpc_coeffs.data(), lpc_coeffs.size());
	Eigen::PolynomialSolver<double, Eigen::Dynamic> solver;
	solver.compute(coeffs);
	auto &root_candidates =  solver.roots();

	std::vector<double> angz;
	std::vector<std::complex<double>> roots;

	for (auto z : root_candidates)
	{
		if (z.imag() >= 0)
		{
			// Make sure all roots lie within the unit circle.
			if (std::abs(z) > 1) {
				z = std::complex<double>(1.0, 0.0) / std::conj(z);
			}
			roots.push_back(z);
		}
	}

	for (auto z : roots)
	{
		double angle = atan2(z.imag(), z.real());
		double f = angle * (Fs / M_2PI);
		freqs.push_back(f);
	}

	auto indices = sort_indices(freqs);
	std::sort(freqs.begin(), freqs.end());

	for (auto i : indices)
	{
		// From eqn (2) in:
		//     Snell, Roy C & Fausto Milinazzo. 1993. Formant location from LPC analysis data.
		//     IEEE transactions on Speech and Audio Processing 1(2). 129–134.
		double b = -log(std::abs(roots[i])) * (Fs/M_PI);
		bw.push_back(b);
	}

	return true;
}

Array<std::complex<double>> specgram(const Array<double> &data, int nfft, intptr_t noverlap, intptr_t window_size, WindowType window_type)
{
	if (window_type == WindowType::Gaussian) {
		window_size *= 2;
	}

	auto nrow = nfft / 2 + 1;
	auto ncol = (data.size() - noverlap) / (window_size - noverlap);

	Array<std::complex<double>> result(nrow, ncol, {0.0, 0.0});
	std::vector<double> input(nfft, 0.0);
	std::vector<std::complex<double>> output(nfft / 2 + 1, std::complex<double>(0, 0));

	pocketfft::shape_t shape{static_cast<size_t>(nfft)};
	pocketfft::stride_t stride_in{sizeof(double)};
	pocketfft::stride_t stride_out{sizeof(std::complex<double>)};

	auto len = data.size();
	auto win = create_window(window_size, nfft, window_type);
	intptr_t j = 0;

	for (intptr_t k = 0; k + window_size < len; k += noverlap)
	{
		auto sample = data.begin() + k;
		auto buffer = input.begin();

		for (intptr_t n = 0; n < window_size; n++) {
			*buffer++ = *sample++ * win[n];
		}
		for (intptr_t n = window_size; n < nfft; n++) {
			*buffer++ = 0.0;
		}
		pocketfft::r2c(shape, stride_in, stride_out, {0}, true,
		               input.data(), output.data(), 1.0);
		auto z = output.begin();

		for (intptr_t i = 0; i < nrow; i++) {
			result(i,j) = *z++;
		}
		j++;
	}
	assert(j == result.ncol());

	return result;
}

std::vector<double> get_pitch(PitchTracker algorithm, const Array<double> &input, double sample_rate, double min_pitch, double max_pitch, double time_step, double voicing_threshold, double octave_jump_cost, double voicing_cost, double silence_threshold, double octave_cost, bool use_gaussian, double reference_peak)
{
	if (algorithm == PitchTracker::Praat)
	{
		return get_pitch_praat(input, sample_rate, min_pitch, max_pitch, time_step, voicing_threshold, octave_jump_cost, voicing_cost, silence_threshold, octave_cost, use_gaussian, nullptr, reference_peak);
	}

	if (algorithm == PitchTracker::Swipe)
	{
		// Swipe algorithm
		vector vec;
		vec.x = (int) input.size();
		vec.v = const_cast<double*>(input.data());

		auto tmp = swipe(vec, sample_rate, min_pitch, max_pitch, voicing_threshold, time_step);
		std::vector<double> result(tmp.v, tmp.v + tmp.x);
		std::free(tmp.v);

		return result;
	}

	// From SPTK
	//if t is raised, the number of voiced frames increase in RAPT, REAPER, DIO, and Harvest
	//if t is dropped, the number of voiced frames increase in SWIPE
	// Voicing thresholds:
	//   - RAPT: -0.6 <= T <= 0.7 (default: 0.0)
	//   - SWIPE: 0.2 <= T <=> 0.5 (default: 0.3)
	//   - REAPER: -0.5 <= T <=> 1.6 (default: 0.9)
	//   - Harvest: 0.0 <= T <= 0.2 (default: 0.01)

	std::vector<double> waveform(input.begin(), input.end()), f0;
	bool needs_scaling = true; // REAPER and RAPT need values scaled to 16 bits
	int frame_shift = static_cast<int>(time_step * sample_rate);
	std::unique_ptr<sptk::PitchExtractionInterface> tracker;

	if (algorithm == PitchTracker::Harvest)
	{
		tracker = std::make_unique<sptk::PitchExtractionByHarvest>(frame_shift, sample_rate, min_pitch, max_pitch, voicing_threshold);
		needs_scaling = false;
	}
	else if (algorithm == PitchTracker::Reaper)
	{
		tracker = std::make_unique<sptk::PitchExtractionByReaper>(frame_shift, sample_rate, min_pitch, max_pitch, voicing_threshold);
	}
	else
	{
		tracker = std::make_unique<sptk::PitchExtractionByRapt>(frame_shift, sample_rate, min_pitch, max_pitch, voicing_threshold);
	}

	if (needs_scaling)
	{
		for (auto &sample : waveform) {
			sample *= 32768;
		}
	}

	if (!tracker->Get(waveform, &f0, nullptr, nullptr))
	{
		throw error("Pitch tracking failed\n");
	}

	return f0;
}

PitchFrameTiming get_pitch_frame_timing(PitchTracker algorithm, double sample_rate, double min_pitch, double time_step,
                                        bool use_gaussian)
{
	PitchFrameTiming timing;
	if (algorithm == PitchTracker::Praat)
	{
		// Frame k covers the N input samples from the one nearest to k * time_step: its centre is (N - 1) / 2 samples
		// after that, give or take half a sample.
		int N = praat_pitch_window_length(sample_rate, min_pitch, use_gaussian);
		timing.first_offset = 0.5 * double(N - 1) / sample_rate;
		timing.step = std::max(time_step, 1.0 / sample_rate);
	}
	else if (algorithm == PitchTracker::Swipe)
	{
		// SWIPE evaluates the pitch strength at multiples of the time step, from 0.
		timing.step = time_step;
	}
	else
	{
		// SPTK's trackers centre frame k on sample k * frame_shift, with the shift truncated to whole samples.
		timing.step = double(static_cast<int>(time_step * sample_rate)) / sample_rate;
	}

	return timing;
}

//---------------------------------------------------------------------------------------------------------------------

FFT::FFT(intptr_t length) : nfft(length), input(length, 0.0), output(length, std::complex<double>(0, 0))
{
	// No plan needed — pocketfft is stateless.
	impl = nullptr;
}

FFT::~FFT()
{
	// Nothing to free — pocketfft is header-only and stateless.
}

Array<std::complex<double>> &FFT::process(const Array<double> &data)
{
	auto len = (std::min<intptr_t>)(data.size(), nfft);
	auto sample = data.begin();
	auto buffer = input.begin();

	for (intptr_t n = 0; n < len; n++) {
		*buffer++ = *sample++;
	}
	// Pad with zeros if the data is shorter than nfft.
	for (intptr_t n = len; n < nfft; n++) {
		*buffer++ = 0.0;
	}

	// pocketfft r2c produces nfft/2+1 complex values.
	pocketfft::shape_t shape{static_cast<size_t>(nfft)};
	pocketfft::stride_t stride_in{sizeof(double)};
	pocketfft::stride_t stride_out{sizeof(std::complex<double>)};
	pocketfft::r2c(shape, stride_in, stride_out, {0}, true,
	               input.data(), output.data(), 1.0);

	return output;
}

/// Pre-emphasis filter.
///
/// Standard first-order FIR high-pass filter that increases the spectral
/// slope by +6 dB/octave above the given threshold frequency.
///
/// Algorithm (from published description):
///   alpha = exp(-2 * pi * threshold * dt)
///   data[i] = data[i] - alpha * data[i-1]
///
// ── Resampling for LPC analysis ──────────────────────────────────────
//
// The two functions below are ported from Praat (https://www.praat.org), by Paul Boersma, distributed under the GNU
// General Public License, version 3 or later: Sound_resample() in fon/Sound.cpp (the anti-aliasing filter) and
// NUM_interpolate_sinc() in melder/NUMinterpol.cpp (raised-cosine windowed sinc interpolation). Praat's formant
// analysis (Sound_to_Formant_burg) resamples the sound in this way before the LPC analysis; using the same filter
// makes Phonometrica's formant bandwidths agree with Praat's (an anti-aliasing filter with a transition band, such as
// r8brain's, changes the poles of weakly determined frames).

namespace {

// Praat's anti-aliasing filter: the signal is padded with 1000 zeros on each side, transformed, and every Fourier
// component at or above upfactor * nfft (in the layout of Praat's NUMrealft: DC, Nyquist, then the real and
// imaginary parts of each frequency) is set to zero, as is the Nyquist component.
std::vector<double> praat_lowpass(std::span<const double> x, double upfactor)
{
	constexpr intptr_t pad = 1000;
	const auto n = intptr_t(x.size());
	intptr_t nfft = 1;
	while (nfft < n + 2 * pad) nfft *= 2;
	std::vector<double> data(size_t(nfft), 0.0);
	std::copy(x.begin(), x.end(), data.begin() + pad);

	std::vector<std::complex<double>> spectrum(size_t(nfft / 2 + 1));
	pocketfft::shape_t shape { size_t(nfft) };
	pocketfft::stride_t stride_real { sizeof(double) };
	pocketfft::stride_t stride_complex { sizeof(std::complex<double>) };
	pocketfft::r2c(shape, stride_real, stride_complex, { 0 }, true, data.data(), spectrum.data(), 1.0);

	// 1-based index i of NUMrealft: i = 1 is DC, i = 2 the Nyquist component, i = 2k + 1 and 2k + 2 the real and
	// imaginary parts of component k. Praat zeroes i >= floor(upfactor * nfft), and i = 2.
	const auto cut = intptr_t(std::floor(upfactor * double(nfft)));
	for (intptr_t k = 1; k < nfft / 2; k++)
	{
		double re = spectrum[size_t(k)].real(), im = spectrum[size_t(k)].imag();
		if (2 * k + 1 >= cut) re = 0.0;
		if (2 * k + 2 >= cut) im = 0.0;
		spectrum[size_t(k)] = { re, im };
	}
	spectrum[size_t(nfft / 2)] = 0.0;
	if (cut <= 1) spectrum[0] = 0.0;

	pocketfft::c2r(shape, stride_complex, stride_real, { 0 }, false, spectrum.data(), data.data(), 1.0 / double(nfft));
	return std::vector<double>(data.begin() + pad, data.begin() + pad + n);
}

// Praat's NUM_interpolate_sinc: the value at the real (1-based) index x of y, by sinc interpolation over at most
// `max_depth` samples on each side, with a raised-cosine window of half-width max_depth + 0.5 samples. The sines and
// cosines are updated by recurrence, as in Praat.
double interpolate_sinc(std::span<const double> y, double x, intptr_t max_depth)
{
	const auto size = intptr_t(y.size());
	if (size < 1) return std::nan("");
	if (x < 1) return y[0];
	if (x > double(size)) return y[size_t(size - 1)];
	const auto midleft = intptr_t(std::floor(x)), midright = midleft + 1;
	auto at = [&y](intptr_t i) { return y[size_t(i - 1)]; };
	if (x == double(midleft)) return at(midleft);
	max_depth = std::min(max_depth, midright - 1);
	max_depth = std::min(max_depth, size - midleft);
	if (max_depth <= 0) return at(intptr_t(std::floor(x + 0.5)));
	if (max_depth == 1) return at(midleft) + (x - double(midleft)) * (at(midright) - at(midleft));
	if (max_depth == 2)
	{
		const double yl = at(midleft), yr = at(midright);
		const double dyl = 0.5 * (yr - at(midleft - 1)), dyr = 0.5 * (at(midright + 1) - yl);
		const double fil = x - double(midleft), fir = double(midright) - x;
		return yl * fir + yr * fil - fil * fir * (0.5 * (dyr - dyl) + (fil - 0.5) * (dyl + dyr - 2 * (yr - yl)));
	}
	const intptr_t left = midright - max_depth, right = midleft + max_depth;
	const double depth = double(max_depth) + 0.5;
	const double step = M_PI / depth, sin_step = std::sin(step), cos_step = std::cos(step);
	double result = 0.0;
	{
		double phase = M_PI * (x - double(midleft));
		double half_sin = 0.5 * std::sin(phase);
		double window_phase = phase / depth;
		double sin_w = std::sin(window_phase), cos_w = std::cos(window_phase);
		for (intptr_t i = midleft; i >= left; i--)
		{
			result += at(i) * (half_sin / phase * (1.0 + cos_w));
			phase += M_PI;
			half_sin = -half_sin;
			const double next_sin = cos_w * sin_step + sin_w * cos_step;
			const double next_cos = cos_w * cos_step - sin_w * sin_step;
			sin_w = next_sin;
			cos_w = next_cos;
		}
	}
	{
		double phase = M_PI * (double(midright) - x);
		double half_sin = 0.5 * std::sin(phase);
		double window_phase = phase / depth;
		double sin_w = std::sin(window_phase), cos_w = std::cos(window_phase);
		for (intptr_t i = midright; i <= right; i++)
		{
			result += at(i) * (half_sin / phase * (1.0 + cos_w));
			phase += M_PI;
			half_sin = -half_sin;
			const double next_sin = cos_w * sin_step + sin_w * cos_step;
			const double next_cos = cos_w * cos_step - sin_w * sin_step;
			sin_w = next_sin;
			cos_w = next_cos;
		}
	}
	return result;
}

} // namespace

Array<double> resample_for_lpc(std::span<const double> x, double rate, double new_rate, double first_time,
                               intptr_t count)
{
	Array<double> output(std::max<intptr_t>(count, 0), 0.0);
	if (x.empty() || count <= 0) return output;
	const double upfactor = new_rate / rate;
	std::vector<double> filtered;
	std::span<const double> source = x;
	if (upfactor < 1.0)
	{
		filtered = praat_lowpass(x, upfactor);
		source = filtered;
	}
	const auto n = double(x.size());
	for (intptr_t k = 0; k < count; k++)
	{
		const double index = (first_time + double(k) / new_rate) * rate + 1.0;   // 1-based
		output[k] = (index < 1.0 || index > n) ? 0.0 : interpolate_sinc(source, index, 50);
	}
	return output;
}

void pre_emphasis(Array<double> &data, double Fs, double threshold)
{
	const auto n = data.size();
	auto x = data.data();
	if (n < 2 || threshold <= 0.0 || Fs <= 0.0) return;

	const double alpha = std::exp(-2.0 * M_PI * threshold / Fs);

	// Process backwards to avoid needing a temporary buffer.
	for (auto i = n - 1; i >= 1; i--) {
		x[i] -= alpha * x[i - 1];
	}
}

/// Edge-corrected Gaussian window for spectral analysis.
///
/// Fills win[0..N-1] with a truncated Gaussian taper defined as:
///
///   w(t) = [G(t) - G_edge] / [1 - G_edge]
///
/// where G(t) = exp(-alpha * t^2), t = 2*(n - center)/(N+1) maps each
/// sample to approximately [-1, 1], and G_edge = exp(-alpha) is the
/// uncorrected value at the window boundary.  Subtracting G_edge and
/// renormalising forces the window to reach exactly zero at the edges,
/// preventing spectral leakage from truncated Gaussian tails.
///
/// alpha = 12 yields a -3 dB bandwidth of sqrt(2*12*ln(2)) / pi ≈ 1.2983
/// divided by the window duration, matching the Gaussian window used in Praat.
	void apply_gaussian_window(std::span<double> win, size_t N)
{
	if (N == 0) return;

	constexpr double alpha = 12.0;
	const double edge = std::exp(-alpha);
	const double scale = 1.0 / (1.0 - edge);
	const double half_span = 0.5 * static_cast<double>(N + 1);

	for (size_t n = 0; n < N; n++)
	{
		// Normalised distance from centre: t ∈ approximately [-1, 1].
		double t = (static_cast<double>(n) + 1.0 - half_span) / half_span;
		win[n] = (std::exp(-alpha * t * t) - edge) * scale;
	}
}

}} // namespace phonometrica::speech
