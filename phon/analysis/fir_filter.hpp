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
 * Purpose: linear-phase FIR filters (low-pass, high-pass, band-pass, band-stop) designed with the Kaiser window       *
 * method, and a streaming FFT convolver (overlap-save) that compensates the filter's delay, so that the filtered      *
 * signal is exactly aligned with the input and has the same length (zero phase shift).                                *
 *                                                                                                                     *
 * Design (Oppenheim & Schafer, Discrete-Time Signal Processing, §7.6): the number of taps and the window's shape (β)   *
 * follow from the stopband attenuation A (dB) and the transition width Δf (Hz):                                       *
 *                                                                                                                     *
 *     N = ceil((A - 7.95) / (2.285 · 2π Δf / fs)) + 1, made odd                                                       *
 *     β = 0.1102 (A - 8.7)                               if A > 50                                                    *
 *       = 0.5842 (A - 21)^0.4 + 0.07886 (A - 21)         if 21 <= A <= 50                                             *
 *       = 0                                              otherwise                                                    *
 *                                                                                                                     *
 * A cutoff frequency is the middle of its transition band, where the gain is -6 dB. The low-pass kernel is a windowed *
 * sinc; the other types derive from it (δ is a unit impulse at the kernel's centre): high-pass = δ - LP(fc),          *
 * band-pass = LP(f2) - LP(f1), band-stop = δ - band-pass. The window is designed for a little more than the requested *
 * attenuation (1.5 dB, 7 dB for bands, whose two edges' ripples add up), so that the attenuation is reached           *
 * everywhere in the stopband(s). Several filters applied in a row are merged into one kernel by convolving them.      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FIR_FILTER_HPP
#define PHONOMETRICA_FIR_FILTER_HPP

#include <complex>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace phonometrica { namespace speech {

enum class FilterType
{
	LowPass,
	HighPass,
	BandPass,
	BandStop
};

struct FilterSpec
{
	FilterType type = FilterType::LowPass;

	// Cutoff frequency (Hz) for low-pass and high-pass filters; lower edge of the band for band-pass and band-stop.
	double f1 = 0;

	// Upper edge of the band (Hz), for band-pass and band-stop filters only.
	double f2 = 0;

	// Width of the transition band(s) in Hz. 0 chooses default_transition_width().
	double transition = 0;

	// Minimum attenuation in the stopband(s), in dB.
	double attenuation = 80;
};

// Name of a filter type, as used in scripts and in the GUI ("low-pass", "high-pass", "band-pass", "band-stop").
const char *filter_type_name(FilterType type);

// Default transition width: 100 Hz (Praat's default smoothing for its band filters), narrowed so that the transition
// band(s) fit between 0 Hz, the edges of the band and the Nyquist frequency.
double default_transition_width(const FilterSpec &spec, double sample_rate);

// Check that a filter can be built at this sample rate: frequencies inside (0, Nyquist), f1 < f2 for bands, the
// transition band(s) inside [0, Nyquist] and not overlapping, a reasonable attenuation and number of taps. Throws a
// phonometrica::error with a message suitable for the user otherwise.
void validate_filter(const FilterSpec &spec, double sample_rate);

// Number of taps of the filter (odd).
intptr_t filter_length(const FilterSpec &spec, double sample_rate);

// Design the kernel (impulse response) of a filter. Validates the specification first.
std::vector<double> design_filter(const FilterSpec &spec, double sample_rate);

// Design the kernel of a cascade of filters: the convolution of their kernels. Empty if `specs` is empty.
std::vector<double> design_filters(std::span<const FilterSpec> specs, double sample_rate);

// Magnitude response (dB) of a kernel at the given frequencies (Hz), evaluated exactly (not on an FFT grid). Values
// are floored at -200 dB.
std::vector<double> frequency_response_db(std::span<const double> kernel, double sample_rate,
                                          std::span<const double> frequencies);

// Description of a filter for the user, e.g. "band-pass 80–8000 Hz".
std::string describe_filter(const FilterSpec &spec);


// Streaming convolution of a signal with an odd-length kernel, by FFT (overlap-save). The kernel's delay
// ((length - 1) / 2 samples) is compensated: after finish(), exactly as many samples have been produced as were
// pushed, and output sample n is aligned with input sample n. The signal is taken to be zero outside the input.
class FirConvolver final
{
public:

	explicit FirConvolver(std::vector<double> kernel);

	// Filter `n` more input samples, appending the output available so far to `out`.
	void push(const double *in, intptr_t n, std::vector<double> &out);

	// End of input: append the remaining output to `out`.
	void finish(std::vector<double> &out);

	intptr_t kernel_size() const { return intptr_t(m_kernel_size); }

private:

	void process_block(std::vector<double> &out);

	void deliver(const double *y, intptr_t n, std::vector<double> &out);

	size_t m_kernel_size;
	size_t m_fft_size;
	size_t m_block_size;              // new samples per FFT: m_fft_size - m_kernel_size + 1
	std::vector<std::complex<double>> m_spectrum;   // FFT of the kernel, scaled by 1 / m_fft_size
	std::vector<double> m_buffer;     // m_kernel_size - 1 samples of history, then the block being filled
	std::vector<std::complex<double>> m_work;
	std::vector<double> m_result;
	size_t m_fill;                    // number of new samples in the block being filled
	intptr_t m_to_skip;               // output samples still to drop (the kernel's delay)
	intptr_t m_input_count = 0;
	intptr_t m_output_count = 0;
};

}} // namespace phonometrica::speech

#endif // PHONOMETRICA_FIR_FILTER_HPP
