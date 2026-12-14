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
 * Purpose: Kaldi-compatible log mel filterbank, the front end of the speaker embedding model. It reproduces           *
 * torchaudio.compliance.kaldi.fbank without dither and without the energy term: frames that fit entirely in the       *
 * signal (snip_edges), DC removal, pre-emphasis, a window function, zero padding to a power of two, power spectrum,   *
 * triangular filters on the mel scale 1127 ln(1 + f/700), and the log of each energy floored at the float epsilon.    *
 * Independent of Qt and ggml.                                                                                         *
 *                                                                                                                     *
 * tools/test_fbank.cpp compares it with torchaudio (reference files from tools/speaker_reference.py).                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FBANK_HPP
#define PHONOMETRICA_FBANK_HPP

#include <cstddef>
#include <span>
#include <vector>

namespace phonometrica {

struct FbankOptions
{
	enum class Window { Hamming, Hann, Povey };

	double sample_rate = 16000;
	double sample_scale = 32768;   // samples are multiplied by this before analysis (16-bit range)
	int num_mel_bins = 80;
	double frame_length = 0.025;   // seconds
	double frame_shift = 0.010;    // seconds
	Window window = Window::Hamming;
	double preemphasis = 0.97;
	bool remove_dc = true;
	double low_freq = 20;
	double high_freq = 0;          // <= 0: offset from the Nyquist frequency, as in Kaldi
};

class Fbank final
{
public:
	explicit Fbank(const FbankOptions &options = {});

	int bins() const { return m_bins; }

	// Frame length and shift in samples.
	size_t frame_size() const { return m_frame_size; }
	size_t frame_step() const { return m_frame_step; }

	// Number of frames for a signal of `n` samples: frames that fit entirely in the signal, 0 if it is shorter than
	// one frame.
	size_t frame_count(size_t n) const;

	// Log mel energies of the samples, row-major (frame_count(samples.size()) x bins()). `out` is resized.
	void compute(std::span<const float> samples, std::vector<float> &out) const;

	// Subtract from each bin its mean over the frames (`features` is row-major, frames x bins).
	static void subtract_mean(std::span<float> features, int bins);

private:
	struct Filter
	{
		size_t first = 0;               // first FFT bin with a non-zero weight
		std::vector<double> weights;
	};

	FbankOptions m_options;
	int m_bins;
	size_t m_frame_size;
	size_t m_frame_step;
	size_t m_fft_size;
	std::vector<double> m_window;
	std::vector<Filter> m_filters;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FBANK_HPP
