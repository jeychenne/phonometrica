// Phonometrica — Kaldi-compatible log mel filterbank, the front end of the speaker embedding model.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// It reproduces torchaudio.compliance.kaldi.fbank without dither and without the energy term: frames that fit entirely
// in the signal (snip_edges), DC removal, pre-emphasis, a window function, zero padding to a power of two, power
// spectrum, triangular filters on the mel scale 1127 ln(1 + f/700), and the log of each energy floored at the float
// epsilon. Independent of Qt and ggml.
//
// tools/test_fbank.cpp compares it with torchaudio (reference files from tools/speaker_reference.py).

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
