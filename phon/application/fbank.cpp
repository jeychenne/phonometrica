/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <phon/application/fbank.hpp>
#include <phon/third_party/pocketfft-cpp/pocketfft_hdronly.h>

namespace phonometrica {

static double mel_scale(double f)
{
	return 1127.0 * std::log(1.0 + f / 700.0);
}

Fbank::Fbank(const FbankOptions &options) :
	m_options(options), m_bins(options.num_mel_bins)
{
	const double sr = options.sample_rate;
	if (sr <= 0 || m_bins < 1)
		throw std::invalid_argument("invalid filterbank options");
	m_frame_size = size_t(std::lround(sr * options.frame_length));
	m_frame_step = size_t(std::lround(sr * options.frame_shift));
	if (m_frame_size < 2 || m_frame_step < 1)
		throw std::invalid_argument("invalid filterbank frame length or shift");
	m_fft_size = 1;
	while (m_fft_size < m_frame_size)
		m_fft_size *= 2;

	// Window function, symmetric (torch's periodic=False).
	m_window.resize(m_frame_size);
	const double a = 2 * std::numbers::pi / double(m_frame_size - 1);
	for (size_t i = 0; i < m_frame_size; i++)
	{
		const double hann = 0.5 - 0.5 * std::cos(a * double(i));
		switch (options.window)
		{
			case FbankOptions::Window::Hamming: m_window[i] = 0.54 - 0.46 * std::cos(a * double(i)); break;
			case FbankOptions::Window::Hann: m_window[i] = hann; break;
			case FbankOptions::Window::Povey: m_window[i] = std::pow(hann, 0.85); break;
		}
	}

	// Triangular filters, equally spaced on the mel scale between low_freq and high_freq. Weights are computed for the
	// FFT bins 0 .. fft_size/2 - 1; the Nyquist bin gets no weight, as in Kaldi.
	const double nyquist = sr / 2;
	const double high = options.high_freq <= 0 ? options.high_freq + nyquist : options.high_freq;
	if (options.low_freq < 0 || options.low_freq >= high || high > nyquist)
		throw std::invalid_argument("invalid filterbank frequency range");
	// The weights are computed in single precision, as in Kaldi and torchaudio: the lowest filters cover one or two FFT
	// bins, so the rounding of their weights shows in the log energies (up to 3e-4 with double-precision weights).
	const double mel_low = mel_scale(options.low_freq);
	const double delta = (mel_scale(high) - mel_low) / (m_bins + 1);
	const size_t nfft_bins = m_fft_size / 2;
	const float bin_width = float(sr / double(m_fft_size));
	m_filters.resize(size_t(m_bins));
	for (int b = 0; b < m_bins; b++)
	{
		const float left = float(mel_low) + float(b) * float(delta);
		const float center = float(mel_low) + float(b + 1) * float(delta);
		const float right = float(mel_low) + float(b + 2) * float(delta);
		auto &filter = m_filters[size_t(b)];
		bool started = false;
		for (size_t k = 0; k < nfft_bins; k++)
		{
			const float mel = 1127.0f * std::log(1.0f + bin_width * float(k) / 700.0f);
			const float w = std::max(0.0f, std::min((mel - left) / (center - left), (right - mel) / (right - center)));
			if (w > 0)
			{
				if (!started)
				{
					filter.first = k;
					started = true;
				}
				filter.weights.resize(k - filter.first + 1, 0.0);
				filter.weights.back() = w;
			}
		}
	}
}

size_t Fbank::frame_count(size_t n) const
{
	return n < m_frame_size ? 0 : 1 + (n - m_frame_size) / m_frame_step;
}

void Fbank::compute(std::span<const float> samples, std::vector<float> &out) const
{
	const size_t nframe = frame_count(samples.size());
	out.assign(nframe * size_t(m_bins), 0.0f);
	if (nframe == 0)
		return;

	const double scale = m_options.sample_scale;
	const double pre = m_options.preemphasis;
	const double floor = std::numeric_limits<float>::epsilon();
	const size_t nspec = m_fft_size / 2 + 1;
	std::vector<double> frame(m_frame_size), padded(m_fft_size, 0.0), power(nspec);
	std::vector<std::complex<double>> spectrum(nspec);
	const pocketfft::shape_t shape{ m_fft_size };
	const pocketfft::stride_t stride_in{ sizeof(double) }, stride_out{ sizeof(std::complex<double>) };

	for (size_t f = 0; f < nframe; f++)
	{
		const float *x = samples.data() + f * m_frame_step;
		double mean = 0;
		for (size_t i = 0; i < m_frame_size; i++)
		{
			frame[i] = double(x[i]) * scale;
			mean += frame[i];
		}
		if (m_options.remove_dc)
		{
			mean /= double(m_frame_size);
			for (auto &v : frame)
				v -= mean;
		}
		// Pre-emphasis within the frame, the first sample being its own predecessor; then the window.
		for (size_t i = m_frame_size; i-- > 0;)
		{
			const double prev = frame[i == 0 ? 0 : i - 1];
			padded[i] = (frame[i] - pre * prev) * m_window[i];
		}

		pocketfft::r2c(shape, stride_in, stride_out, 0, pocketfft::FORWARD, padded.data(), spectrum.data(), 1.0);
		for (size_t k = 0; k < nspec; k++)
			power[k] = std::norm(spectrum[k]);

		float *row = out.data() + f * size_t(m_bins);
		for (int b = 0; b < m_bins; b++)
		{
			const auto &filter = m_filters[size_t(b)];
			double e = 0;
			for (size_t j = 0; j < filter.weights.size(); j++)
				e += filter.weights[j] * power[filter.first + j];
			row[b] = float(std::log(std::max(e, floor)));
		}
	}
}

void Fbank::subtract_mean(std::span<float> features, int bins)
{
	if (bins <= 0 || features.empty())
		return;
	const size_t nb = size_t(bins), nframe = features.size() / nb;
	std::vector<double> mean(nb, 0.0);
	for (size_t f = 0; f < nframe; f++)
		for (size_t b = 0; b < nb; b++)
			mean[b] += features[f * nb + b];
	for (auto &m : mean)
		m /= double(nframe);
	for (size_t f = 0; f < nframe; f++)
		for (size_t b = 0; b < nb; b++)
			features[f * nb + b] = float(features[f * nb + b] - mean[b]);
}

} // namespace phonometrica
