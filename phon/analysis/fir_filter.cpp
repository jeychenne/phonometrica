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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <phon/analysis/fir_filter.hpp>
#include <phon/error.hpp>
#include <phon/third_party/pocketfft-cpp/pocketfft_hdronly.h>

namespace phonometrica { namespace speech {

namespace {

// Beyond about a million taps, a filter takes too much memory and time to be useful: such a narrow transition band
// is a mistake (e.g. 0.01 Hz instead of 10 Hz).
constexpr intptr_t MAX_TAPS = intptr_t(1) << 20;

constexpr double MIN_ATTENUATION = 20;
constexpr double MAX_ATTENUATION = 150;

// Notches of the hum filter: distance (Hz) between the center and the -6 dB points, width of the transition bands, and
// attenuation. The gain is back to 1 at HUM_HALF_WIDTH + HUM_TRANSITION / 2 from the center.
constexpr double HUM_HALF_WIDTH = 3;
constexpr double HUM_TRANSITION = 4;
constexpr double HUM_ATTENUATION = 60;
constexpr double HUM_REACH = HUM_HALF_WIDTH + HUM_TRANSITION / 2;

// Lowest frequency of the hum: the signal between two notches must be left alone.
constexpr double MIN_HUM_FREQUENCY = 20;

std::string hz(double f)
{
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%g Hz", f);
	return buffer;
}

bool is_band(FilterType type)
{
	return type == FilterType::BandPass || type == FilterType::BandStop;
}

// Modified Bessel function of the first kind, order 0, by its power series (which converges quickly for the values of
// β used here, below 15). std::cyl_bessel_i is not available with every standard library.
double bessel_i0(double x)
{
	double sum = 1, term = 1, q = x * x / 4;
	for (int k = 1; k < 500; k++)
	{
		term *= q / (double(k) * double(k));
		sum += term;
		if (term < sum * 1e-17) break;
	}
	return sum;
}

double kaiser_beta(double attenuation)
{
	if (attenuation > 50) return 0.1102 * (attenuation - 8.7);
	if (attenuation >= 21) return 0.5842 * std::pow(attenuation - 21, 0.4) + 0.07886 * (attenuation - 21);
	return 0;
}

// Attenuation the window is designed for. Kaiser's formulas are approximations, about 1 dB optimistic; and a band
// filter is the difference of two low-pass filters, whose ripples can add up and lose up to 6 dB. The margins make
// sure that the attenuation asked for is reached everywhere in the stopband(s), at the cost of a few more taps.
double design_attenuation(const FilterSpec &spec)
{
	return spec.attenuation + (is_band(spec.type) ? 7.0 : 1.5);
}

double transition_of(const FilterSpec &spec, double sample_rate)
{
	return spec.transition > 0 ? spec.transition : default_transition_width(spec, sample_rate);
}

// Number of taps of a Kaiser-window filter with the given attenuation and transition width, made odd so that the
// delay is a whole number of samples and that high-pass and band-stop filters (type I) are possible.
intptr_t kaiser_length(double attenuation, double transition, double sample_rate)
{
	double dw = 2 * M_PI * transition / sample_rate;
	double n = std::ceil((attenuation - 7.95) / (2.285 * dw)) + 1;
	if (!(n < double(MAX_TAPS))) return MAX_TAPS + 1;
	auto len = std::max<intptr_t>(3, intptr_t(n));
	if (len % 2 == 0) len++;
	return len;
}

// Windowed sinc with cutoff `fc` (Hz). It is not normalised to unit gain at DC: that would move the whole response
// by up to the ripple, which the high-pass and band-stop filters derived from it would then double.
std::vector<double> low_pass(double fc, const std::vector<double> &window, double sample_rate)
{
	const auto len = window.size();
	const double m = double(len - 1) / 2;
	const double w = 2 * fc / sample_rate;   // cutoff as a fraction of the Nyquist frequency
	std::vector<double> h(len);
	for (size_t n = 0; n < len; n++)
	{
		double x = double(n) - m;
		double sinc = (x == 0) ? 1.0 : std::sin(M_PI * w * x) / (M_PI * w * x);
		h[n] = w * sinc * window[n];
	}
	return h;
}

std::vector<double> kaiser_window(size_t len, double attenuation)
{
	const double beta = kaiser_beta(attenuation);
	const double i0_beta = bessel_i0(beta);
	std::vector<double> window(len);
	for (size_t n = 0; n < len; n++)
	{
		double r = 2.0 * double(n) / double(len - 1) - 1.0;
		window[n] = bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0_beta;
	}
	return window;
}

size_t next_power_of_two(size_t n)
{
	size_t p = 1;
	while (p < n) p <<= 1;
	return p;
}

} // namespace


const char *filter_type_name(FilterType type)
{
	switch (type)
	{
		case FilterType::LowPass:  return "low-pass";
		case FilterType::HighPass: return "high-pass";
		case FilterType::BandPass: return "band-pass";
		case FilterType::BandStop: return "band-stop";
	}
	return "";
}

double default_transition_width(const FilterSpec &spec, double sample_rate)
{
	const double nyquist = sample_rate / 2;
	double tw = 100;
	if (is_band(spec.type))
	{
		tw = std::min({ tw, spec.f1, nyquist - spec.f2, spec.f2 - spec.f1 });
	}
	else
	{
		tw = std::min({ tw, spec.f1, nyquist - spec.f1 });
	}
	return tw;
}

void validate_filter(const FilterSpec &spec, double sample_rate)
{
	const double nyquist = sample_rate / 2;
	const std::string name = filter_type_name(spec.type);

	if (!(sample_rate > 0))
		throw error("[Argument error] Invalid sample rate");

	auto check_frequency = [&](double f, const char *what) {
		if (!(f > 0 && f < nyquist))
		{
			throw error("[Argument error] The " + std::string(what) + " of the " + name + " filter (" + hz(f) +
			            ") must lie between 0 Hz and the Nyquist frequency (" + hz(nyquist) + ")");
		}
	};

	if (is_band(spec.type))
	{
		check_frequency(spec.f1, "lower frequency");
		check_frequency(spec.f2, "upper frequency");
		if (!(spec.f1 < spec.f2))
		{
			throw error("[Argument error] The lower frequency of the " + name + " filter (" + hz(spec.f1) +
			            ") must be below its upper frequency (" + hz(spec.f2) + ")");
		}
	}
	else
	{
		check_frequency(spec.f1, "cutoff frequency");
	}

	if (!(spec.attenuation >= MIN_ATTENUATION && spec.attenuation <= MAX_ATTENUATION))
	{
		char buffer[128];
		std::snprintf(buffer, sizeof buffer, "[Argument error] The stopband attenuation must lie between %g and %g dB",
		              MIN_ATTENUATION, MAX_ATTENUATION);
		throw error(std::string(buffer));
	}

	if (spec.transition < 0 || std::isnan(spec.transition))
		throw error("[Argument error] The transition width must be positive (or 0 for the default)");

	const double tw = transition_of(spec, sample_rate);
	if (!(tw > 0))
		throw error("[Argument error] There is no room for a transition band in the " + name + " filter");

	const double low = spec.f1;
	const double high = is_band(spec.type) ? spec.f2 : spec.f1;
	if (low - tw / 2 < 0)
	{
		throw error("[Argument error] The transition band of the " + name + " filter (" + hz(tw) + " wide, centered on " +
		            hz(low) + ") extends below 0 Hz: use a narrower transition band");
	}
	if (high + tw / 2 > nyquist)
	{
		throw error("[Argument error] The transition band of the " + name + " filter (" + hz(tw) + " wide, centered on " +
		            hz(high) + ") extends beyond the Nyquist frequency (" + hz(nyquist) +
		            "): use a narrower transition band");
	}
	if (is_band(spec.type) && tw > spec.f2 - spec.f1)
	{
		throw error("[Argument error] The transition bands of the " + name + " filter (" + hz(tw) +
		            " wide) overlap: the band is only " + hz(spec.f2 - spec.f1) + " wide. Use a narrower transition band");
	}

	if (kaiser_length(design_attenuation(spec), tw, sample_rate) > MAX_TAPS)
	{
		throw error("[Argument error] The transition band of the " + name + " filter (" + hz(tw) +
		            ") is too narrow for this sample rate: use a wider transition band or a lower attenuation");
	}
}

intptr_t filter_length(const FilterSpec &spec, double sample_rate)
{
	return kaiser_length(design_attenuation(spec), transition_of(spec, sample_rate), sample_rate);
}

std::vector<double> design_filter(const FilterSpec &spec, double sample_rate)
{
	validate_filter(spec, sample_rate);

	const auto len = size_t(filter_length(spec, sample_rate));
	const auto window = kaiser_window(len, design_attenuation(spec));

	const size_t centre = (len - 1) / 2;
	std::vector<double> h;

	switch (spec.type)
	{
		case FilterType::LowPass:
			h = low_pass(spec.f1, window, sample_rate);
			break;
		case FilterType::HighPass:
			h = low_pass(spec.f1, window, sample_rate);
			for (auto &v : h) v = -v;
			h[centre] += 1;
			break;
		case FilterType::BandPass:
		case FilterType::BandStop:
		{
			h = low_pass(spec.f2, window, sample_rate);
			auto lower = low_pass(spec.f1, window, sample_rate);
			for (size_t n = 0; n < len; n++) h[n] -= lower[n];
			if (spec.type == FilterType::BandStop)
			{
				for (auto &v : h) v = -v;
				h[centre] += 1;
			}
			break;
		}
	}

	// Rounding makes the two halves differ in the last bits; make the kernel exactly symmetric (linear phase).
	for (size_t n = 0; n < centre; n++)
	{
		double v = (h[n] + h[len - 1 - n]) / 2;
		h[n] = h[len - 1 - n] = v;
	}

	return h;
}

std::vector<double> design_filters(std::span<const FilterSpec> specs, double sample_rate)
{
	std::vector<double> kernel;
	for (auto &spec : specs)
		kernel = convolve_kernels(kernel, design_filter(spec, sample_rate));
	return kernel;
}

std::vector<double> convolve_kernels(const std::vector<double> &a, const std::vector<double> &b)
{
	if (a.empty()) return b;
	if (b.empty()) return a;
	std::vector<double> out(a.size() + b.size() - 1, 0.0);
	FirConvolver conv(b.size() % 2 == 1 ? b : a);
	const auto &x = (b.size() % 2 == 1) ? a : b;
	// Full convolution, not the delay-compensated one: pad the input with the kernel's length and shift back.
	std::vector<double> padded(out.size(), 0.0);
	auto shift = (conv.kernel_size() - 1) / 2;
	std::copy(x.begin(), x.end(), padded.begin() + shift);
	std::vector<double> result;
	result.reserve(out.size());
	conv.push(padded.data(), intptr_t(padded.size()), result);
	conv.finish(result);
	return result;
}

void validate_hum_filter(const HumSpec &spec, double sample_rate)
{
	const double nyquist = sample_rate / 2;

	if (!(sample_rate > 0))
		throw error("[Argument error] Invalid sample rate");
	if (!(spec.frequency >= MIN_HUM_FREQUENCY && spec.frequency + HUM_REACH <= nyquist))
	{
		throw error("[Argument error] The frequency of the hum (" + hz(spec.frequency) + ") must lie between " +
		            hz(MIN_HUM_FREQUENCY) + " and " + hz(nyquist - HUM_REACH));
	}
	if (!(spec.max_frequency >= spec.frequency))
	{
		throw error("[Argument error] The highest harmonic (" + hz(spec.max_frequency) +
		            ") cannot be below the frequency of the hum (" + hz(spec.frequency) + ")");
	}
	if (kaiser_length(HUM_ATTENUATION + 7, HUM_TRANSITION, sample_rate) > MAX_TAPS)
		throw error("[Argument error] The sample rate is too high to remove the hum");
}

int hum_notch_count(const HumSpec &spec, double sample_rate)
{
	// The tolerance keeps a harmonic that falls exactly on the limit.
	const double limit = std::min(spec.max_frequency, sample_rate / 2 - HUM_REACH);
	return int(std::floor(limit / spec.frequency + 1e-9));
}

std::vector<double> design_hum_filter(const HumSpec &spec, double sample_rate)
{
	validate_hum_filter(spec, sample_rate);

	const double attenuation = HUM_ATTENUATION + 7;   // the same margin as for the band filters
	const auto len = size_t(kaiser_length(attenuation, HUM_TRANSITION, sample_rate));
	const size_t centre = (len - 1) / 2;
	const int count = hum_notch_count(spec, sample_rate);

	// A band-pass filter around f is a low-pass filter multiplied by 2 cos(2πft): all the bands share the same one.
	auto h = low_pass(HUM_HALF_WIDTH, kaiser_window(len, attenuation), sample_rate);
	for (size_t n = 0; n <= centre; n++)
	{
		const double w = 2 * M_PI * spec.frequency * double(n) / sample_rate;
		double sum = 0;
		for (int k = 1; k <= count; k++) sum += std::cos(w * k);
		double v = -2 * sum * h[centre + n];
		h[centre + n] = h[centre - n] = v;
	}
	h[centre] += 1;

	return h;
}

std::vector<double> frequency_response_db(std::span<const double> kernel, double sample_rate,
                                          std::span<const double> frequencies)
{
	std::vector<double> result;
	result.reserve(frequencies.size());

	for (double f : frequencies)
	{
		// Sum of h[n] e^{-iωn}, the exponential being advanced by multiplication (accurate enough in double precision
		// for a million taps, and much faster than calling cos and sin for each tap).
		const double w = 2 * M_PI * f / sample_rate;
		const std::complex<double> step(std::cos(w), -std::sin(w));
		std::complex<double> z(1, 0), sum(0, 0);
		for (size_t n = 0; n < kernel.size(); n++)
		{
			sum += kernel[n] * z;
			z *= step;
			// Renormalise now and then, so that rounding errors do not make |z| drift away from 1.
			if ((n & 1023) == 1023) z /= std::abs(z);
		}
		double mag = std::abs(sum);
		result.push_back(mag > 1e-10 ? 20 * std::log10(mag) : -200.0);
	}

	return result;
}

std::string describe_filter(const FilterSpec &spec)
{
	char buffer[128];
	if (is_band(spec.type))
		std::snprintf(buffer, sizeof buffer, "%s %g–%g Hz", filter_type_name(spec.type), spec.f1, spec.f2);
	else
		std::snprintf(buffer, sizeof buffer, "%s %g Hz", filter_type_name(spec.type), spec.f1);
	return buffer;
}


//----------------------------------------------------------------------------------------------------------------------

FirConvolver::FirConvolver(std::vector<double> kernel)
{
	if (kernel.empty() || kernel.size() % 2 == 0)
		throw error("[Internal error] A FIR kernel must have an odd number of taps");

	m_kernel_size = kernel.size();
	m_fft_size = next_power_of_two(std::max<size_t>(4096, 2 * m_kernel_size));
	m_block_size = m_fft_size - m_kernel_size + 1;
	m_to_skip = intptr_t(m_kernel_size - 1) / 2;
	m_fill = 0;

	m_buffer.assign(m_fft_size, 0.0);
	m_result.assign(m_fft_size, 0.0);
	m_work.assign(m_fft_size / 2 + 1, {});
	m_spectrum.assign(m_fft_size / 2 + 1, {});

	std::vector<double> padded(m_fft_size, 0.0);
	std::copy(kernel.begin(), kernel.end(), padded.begin());
	pocketfft::shape_t shape { m_fft_size };
	pocketfft::stride_t stride_real { sizeof(double) };
	pocketfft::stride_t stride_complex { sizeof(std::complex<double>) };
	pocketfft::r2c(shape, stride_real, stride_complex, 0, true, padded.data(), m_spectrum.data(),
	               1.0 / double(m_fft_size));
}

void FirConvolver::push(const double *in, intptr_t n, std::vector<double> &out)
{
	m_input_count += n;
	const size_t history = m_kernel_size - 1;

	while (n > 0)
	{
		auto count = std::min<size_t>(size_t(n), m_block_size - m_fill);
		std::copy(in, in + count, m_buffer.begin() + intptr_t(history + m_fill));
		m_fill += count;
		in += count;
		n -= intptr_t(count);

		if (m_fill == m_block_size)
			process_block(out);
	}
}

void FirConvolver::finish(std::vector<double> &out)
{
	// The last (kernel_size - 1) / 2 output samples need that many samples after the end of the input: zeros.
	const size_t history = m_kernel_size - 1;
	auto zeros = intptr_t(history / 2);

	while (m_output_count < m_input_count)
	{
		auto count = std::min<size_t>(size_t(zeros), m_block_size - m_fill);
		std::fill(m_buffer.begin() + intptr_t(history + m_fill), m_buffer.begin() + intptr_t(history + m_fill + count), 0.0);
		m_fill += count;
		zeros -= intptr_t(count);

		if (m_fill == m_block_size || zeros == 0)
		{
			// A partial block is padded with zeros; only its first m_fill outputs are used.
			std::fill(m_buffer.begin() + intptr_t(history + m_fill), m_buffer.end(), 0.0);
			process_block(out);
		}
		if (zeros == 0 && m_fill == 0 && m_output_count < m_input_count)
		{
			// Can only happen if the arithmetic above is wrong; avoid an endless loop.
			assert(false);
			break;
		}
	}
}

void FirConvolver::process_block(std::vector<double> &out)
{
	pocketfft::shape_t shape { m_fft_size };
	pocketfft::stride_t stride_real { sizeof(double) };
	pocketfft::stride_t stride_complex { sizeof(std::complex<double>) };

	pocketfft::r2c(shape, stride_real, stride_complex, 0, true, m_buffer.data(), m_work.data(), 1.0);
	for (size_t k = 0; k < m_work.size(); k++)
		m_work[k] *= m_spectrum[k];
	pocketfft::c2r(shape, stride_complex, stride_real, 0, false, m_work.data(), m_result.data(), 1.0);

	// With overlap-save, the first kernel_size - 1 outputs are corrupted by circular wrap-around; the next ones are
	// the linear convolution of the new samples.
	const size_t history = m_kernel_size - 1;
	deliver(m_result.data() + history, intptr_t(m_fill), out);

	// Keep the last kernel_size - 1 input samples as the history of the next block.
	std::copy(m_buffer.begin() + intptr_t(m_fill), m_buffer.begin() + intptr_t(m_fill + history), m_buffer.begin());
	m_fill = 0;
}

void FirConvolver::deliver(const double *y, intptr_t n, std::vector<double> &out)
{
	auto skip = std::min(n, m_to_skip);
	y += skip;
	n -= skip;
	m_to_skip -= skip;
	n = std::min(n, m_input_count - m_output_count);
	if (n <= 0) return;
	out.insert(out.end(), y, y + n);
	m_output_count += n;
}

}} // namespace phonometrica::speech
