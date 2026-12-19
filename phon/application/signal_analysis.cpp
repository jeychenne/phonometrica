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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <mutex>
#include <complex>
#include <phon/third_party/pocketfft-cpp/pocketfft_hdronly.h>
#include <phon/application/signal_analysis.hpp>
#include <phon/application/settings.hpp>

namespace phonometrica {

// ─────────────────────────────────────────────────
//  Spectrogram
// ─────────────────────────────────────────────────

SpectrogramParams SpectrogramParams::from_settings(double nyquist)
{
	using namespace speech;

	String category("spectrogram");
	SpectrogramParams p;
	p.max_freq = (std::min)(Settings::get_number(category, "frequency_range"), nyquist);
	p.window_length = Settings::get_number(category, "window_size");
	p.dynamic_range = (int) Settings::get_number(category, "dynamic_range");
	p.preemph_threshold = Settings::get_number(category, "preemphasis_threshold");

	String win = Settings::get_string(category, "window_type");
	if (win == "Bartlett")
		p.window_type = WindowType::Bartlett;
	else if (win == "Blackman")
		p.window_type = WindowType::Blackman;
	else if (win == "Gaussian")
		p.window_type = WindowType::Gaussian;
	else if (win == "Hamming")
		p.window_type = WindowType::Hamming;
	else if (win == "Hann")
		p.window_type = WindowType::Hann;
	else if (win == "Rectangular")
		p.window_type = WindowType::Rectangular;
	else
	{
		Settings::set_value(category, "window_type", "Gaussian");
		p.window_type = WindowType::Gaussian;
	}

	return p;
}

// In-place pre-emphasis on a raw buffer (mirrors speech::pre_emphasis without requiring an Array<double>).
static void apply_pre_emphasis(double *data, intptr_t n, double sample_rate, double threshold)
{
	if (n < 2 || threshold <= 0.0 || sample_rate <= 0.0) return;
	const double alpha = std::exp(-2.0 * M_PI * threshold / sample_rate);
	for (auto i = n - 1; i >= 1; i--) {
		data[i] -= alpha * data[i - 1];
	}
}

Matrix<double> SpectrogramKernel::compute(const Sound &sound, int channel, const SpectrogramParams &params, int w,
                                          int h, double window_start, double window_duration, double &out_min_dB,
                                          double &out_max_dB)
{
	using namespace speech;

	out_min_dB = 1e9;
	out_max_dB = -1e9;

	if (w <= 0 || h <= 0) {
		return Matrix<double>(0, 0);
	}

	auto sample_rate = sound.sample_rate();
	auto nyquist_frequency = double(sample_rate) / 2;
	auto analysis_window_duration = params.window_length;

	// Praat uses a Gaussian-like window which is twice as long as a regular window.
	if (params.window_type == WindowType::Gaussian) {
		analysis_window_duration *= 2;
	}

	auto nframe = int(ceil(sample_rate * analysis_window_duration));
	if (nframe % 2 == 1) {
		nframe++;
	}

	int nfft = 256;
	while (nfft < nframe) nfft *= 2;
	auto half_nfft = nfft / 2;

	std::vector<double> amplitude(half_nfft, 0.0);

	// Rebuild the window function only when the FFT parameters change (i.e. after a settings change), not on every
	// scroll.
	if (nframe != m_nframe || nfft != m_nfft || params.window_type != m_window_type)
	{
		m_window = create_window(nframe, nfft, params.window_type);
		m_nframe = nframe;
		m_nfft = nfft;
		m_window_type = params.window_type;

		m_weight = 0;
		for (double x : m_window) m_weight += x * x;
	}

	double k1 = 1.0 / (sample_rate * m_weight); // at DC and Nyquist frequencies.
	double k2 = 2.0 / (sample_rate * m_weight); // at other frequencies.

	// Get audio data. We get a bit more data before and after the window so that we can calculate frames at the edge.
	auto slice_duration = window_duration / w;
	auto offset = (slice_duration - analysis_window_duration) / 2;
	auto first_sample = sound.time_to_frame(window_start + offset);
	auto last_sample = sound.time_to_frame(window_start + (w - 1) * slice_duration + offset) + nframe + 1;

	if (first_sample < 1) {
		first_sample = 1;
	}
	auto total_sample_count = sound.channel_size();
	if (last_sample > total_sample_count) {
		last_sample = total_sample_count;
	}
	if (last_sample < first_sample) {
		return Matrix<double>(0, 0);
	}

	// An (w x h) matrix: rows = horizontal pixels (time), cols = vertical pixels (frequency).
	Matrix<double> raster(w, h);
	raster.setZero(w, h);

	// Fill the reusable audio buffer from the sound's raw float data.
	auto sample_count = last_sample - first_sample + 1;
	m_audio.resize(sample_count);

	if (channel == 0)
	{
		// Average across channels.
		int nchan = sound.nchannel();
		std::fill(m_audio.begin(), m_audio.end(), 0.0);
		for (int c = 1; c <= nchan; c++)
		{
			auto view = sound.channel_view(c, first_sample, last_sample);
			for (intptr_t i = 0; i < sample_count; i++)
				m_audio[i] += view[i];
		}
		double inv_nchan = 1.0 / nchan;
		for (intptr_t i = 0; i < sample_count; i++)
			m_audio[i] *= inv_nchan;
	}
	else
	{
		auto view = sound.channel_view(channel, first_sample, last_sample);
		for (intptr_t i = 0; i < sample_count; i++)
			m_audio[i] = view[i];
	}

	apply_pre_emphasis(m_audio.data(), sample_count, sample_rate, params.preemph_threshold);

	std::vector<double> input(nfft, 0.0);
	std::vector<std::complex<double>> output(half_nfft + 1, std::complex<double>(0, 0));

	// pocketfft setup — constant across all frames.
	pocketfft::shape_t shape{static_cast<size_t>(nfft)};
	pocketfft::stride_t stride_in{sizeof(double)};
	pocketfft::stride_t stride_out{sizeof(std::complex<double>)};

	for (intptr_t x = 0; x < w; x++)
	{
		auto t = window_start + x * slice_duration + offset;
		auto from_sample = sound.time_to_frame(t) - first_sample;
		auto to_sample = from_sample + nframe;

		if (from_sample < 0 || to_sample >= sample_count)
		{
			// Can't compute FFT — outside the bounds. Mark as NaN (rendered as the lowest level).
			for (int j = 0; j < h; j++) {
				raster(x, j) = std::nan("");
			}
			continue;
		}

		auto *src = m_audio.data() + from_sample;

		// Apply window and fill FFT input buffer.
		for (intptr_t j = 0; j < nframe; j++)
		{
			input[j] = src[j] * m_window[j];
		}
		for (intptr_t j = nframe; j < nfft; j++) {
			input[j] = 0;
		}

		pocketfft::r2c(shape, stride_in, stride_out, {0}, true, input.data(), output.data(), 1.0);

		// Convert to power spectral density in dB.
		for (int y = 0; y < half_nfft; y++)
		{
			double re = output[y].real();
			double im = output[y].imag();
			double a = re * re + im * im;
			double k = (y == 0 || y == half_nfft - 1) ? k1 : k2;
			a = k * a / nfft;
			constexpr double Iref = 4.0e-10;
			double dB = 10.0 * log10(a / Iref);
			amplitude[y] = dB;
		}

		// Map amplitude bins to raster rows with linear interpolation, tracking min/max dB inline.
		double ceiling_bin = params.max_freq * half_nfft / nyquist_frequency;
		for (intptr_t y = 0; y < h; y++)
		{
			double freq = double((y + 1) * ceiling_bin) / (h - 1.0);
			int bin = int(freq);
			double amp;

			if (bin >= half_nfft - 1)
			{
				amp = amplitude[half_nfft - 1];
			}
			else
			{
				double a1 = amplitude[bin];
				double a2 = amplitude[bin + 1];
				amp = a1 + (a2 - a1) * (freq - bin);
			}

			raster(x, y) = amp;

			if (amp > out_max_dB) out_max_dB = amp;
			if (amp < out_min_dB) out_min_dB = amp;
		}
	}

	return raster;
}


Array<double> SpectrogramKernel::compute_frames(const Sound &sound, int channel, const SpectrogramParams &params,
                                               const std::vector<double> &times, std::vector<double> &frequencies)
{
	using namespace speech;

	auto sample_rate = sound.sample_rate();
	auto nyquist_frequency = double(sample_rate) / 2;
	auto analysis_window_duration = params.window_length;
	// Praat uses a Gaussian-like window which is twice as long as a regular window (as in compute()).
	if (params.window_type == WindowType::Gaussian) analysis_window_duration *= 2;

	auto nframe = int(ceil(sample_rate * analysis_window_duration));
	if (nframe % 2 == 1) nframe++;
	int nfft = 256;
	while (nfft < nframe) nfft *= 2;
	auto half_nfft = nfft / 2;

	if (nframe != m_nframe || nfft != m_nfft || params.window_type != m_window_type)
	{
		m_window = create_window(nframe, nfft, params.window_type);
		m_nframe = nframe;
		m_nfft = nfft;
		m_window_type = params.window_type;
		m_weight = 0;
		for (double x : m_window) m_weight += x * x;
	}
	double k1 = 1.0 / (sample_rate * m_weight); // at DC and Nyquist frequencies
	double k2 = 2.0 / (sample_rate * m_weight); // at other frequencies

	// Bins from 0 Hz to the ceiling.
	double bin_width = nyquist_frequency / half_nfft;
	auto nbin = intptr_t(std::floor(std::min(params.max_freq, nyquist_frequency) / bin_width)) + 1;
	nbin = std::min<intptr_t>(nbin, half_nfft);
	frequencies.resize(size_t(nbin));
	for (intptr_t b = 0; b < nbin; b++) frequencies[size_t(b)] = double(b) * bin_width;

	auto nt = intptr_t(times.size());
	Array<double> result(nt, nbin, std::nan(""));
	if (nt == 0) return result;

	// One span of audio covering every frame, pre-emphasised once, as compute() does.
	auto half = analysis_window_duration / 2;
	auto total = sound.channel_size();
	auto first_sample = std::max<intptr_t>(1, sound.time_to_frame(times.front() - half));
	auto last_sample = std::min<intptr_t>(total, sound.time_to_frame(times.back() - half) + nframe + 1);
	if (last_sample < first_sample) return result;
	auto sample_count = last_sample - first_sample + 1;
	m_audio.assign(size_t(sample_count), 0.0);
	if (channel == 0)
	{
		int nchan = sound.nchannel();
		for (int c = 1; c <= nchan; c++)
		{
			auto view = sound.channel_view(c, first_sample, last_sample);
			for (intptr_t i = 0; i < sample_count; i++) m_audio[size_t(i)] += view[i];
		}
		for (auto &x : m_audio) x /= nchan;
	}
	else
	{
		auto view = sound.channel_view(channel, first_sample, last_sample);
		for (intptr_t i = 0; i < sample_count; i++) m_audio[size_t(i)] = view[i];
	}
	apply_pre_emphasis(m_audio.data(), sample_count, sample_rate, params.preemph_threshold);

	std::vector<double> input(nfft, 0.0);
	std::vector<std::complex<double>> output(half_nfft + 1);
	pocketfft::shape_t shape{static_cast<size_t>(nfft)};
	pocketfft::stride_t stride_in{sizeof(double)};
	pocketfft::stride_t stride_out{sizeof(std::complex<double>)};

	for (intptr_t k = 0; k < nt; k++)
	{
		auto t = times[size_t(k)] - half;
		if (t < 0) continue;
		auto from_sample = sound.time_to_frame(t) - first_sample;
		auto to_sample = from_sample + nframe;
		if (from_sample < 0 || to_sample >= sample_count || sound.time_to_frame(t) + nframe > total) continue;

		auto *src = m_audio.data() + from_sample;
		for (intptr_t j = 0; j < nframe; j++) input[j] = src[j] * m_window[j];
		for (intptr_t j = nframe; j < nfft; j++) input[j] = 0;
		pocketfft::r2c(shape, stride_in, stride_out, {0}, true, input.data(), output.data(), 1.0);

		for (intptr_t b = 0; b < nbin; b++)
		{
			double re = output[b].real(), im = output[b].imag();
			double a = re * re + im * im;
			double kk = (b == 0 || b == half_nfft - 1) ? k1 : k2;
			a = kk * a / nfft;
			constexpr double Iref = 4.0e-10;
			result(k, b) = 10.0 * log10(a / Iref);
		}
	}
	return result;
}


// ─────────────────────────────────────────────────
//  Pitch
// ─────────────────────────────────────────────────

PitchParams PitchParams::from_settings()
{
	String category("pitch_tracking");
	PitchParams p;
	auto method = Settings::get_string(category, "method");
	p.min_pitch = Settings::get_number(category, "minimum_pitch");
	p.max_pitch = Settings::get_number(category, "maximum_pitch");
	p.time_step = Settings::get_number(category, "time_step");
	p.voicing_threshold = Settings::get_number(category, "voicing_threshold");

	if (method == "harvest")
		p.algorithm = speech::PitchTracker::Harvest;
	else if (method == "rapt")
		p.algorithm = speech::PitchTracker::Rapt;
	else if (method == "reaper")
		p.algorithm = speech::PitchTracker::Reaper;
	else if (method == "swipe")
		p.algorithm = speech::PitchTracker::Swipe;
	else
		p.algorithm = speech::PitchTracker::Praat; // the default, also for an unknown method

	// Praat-specific parameters (read always, used only by Praat).
	try { p.octave_jump_cost = Settings::get_number(category, "octave_jump_cost"); } catch (...) {}
	try { p.voicing_cost = Settings::get_number(category, "voicing_cost"); } catch (...) {}
	try { p.silence_threshold = Settings::get_number(category, "silence_threshold"); } catch (...) {}
	try { p.octave_cost = Settings::get_number(category, "octave_cost"); } catch (...) {}
	try { p.use_gaussian = Settings::get_boolean(category, "use_gaussian"); } catch (...) {}

	return p;
}

speech::VoicePitchOptions PitchParams::voice_pitch_options() const
{
	speech::VoicePitchOptions opts;
	if (min_pitch > 0 && max_pitch > min_pitch)
	{
		opts.f0_min = min_pitch;
		opts.f0_max = max_pitch;
	}
	if (algorithm == speech::PitchTracker::Praat)
	{
		opts.voicing_threshold = voicing_threshold;
		opts.silence_threshold = silence_threshold;
		opts.octave_cost = octave_cost;
		opts.octave_jump_cost = octave_jump_cost;
		opts.voicing_cost = voicing_cost;
		opts.use_gaussian = use_gaussian;
	}

	return opts;
}

std::vector<double> compute_pitch(const Sound &sound, int channel, intptr_t first_sample, intptr_t last_sample,
                                  const PitchParams &p)
{
	// The trackers from third-party libraries were not written with threads in mind: run one at a time. The default
	// tracker is our own and needs no such care (queries already run it in parallel).
	static std::mutex third_party_trackers;
	std::unique_lock<std::mutex> lock(third_party_trackers, std::defer_lock);
	if (p.algorithm != speech::PitchTracker::Praat)
		lock.lock();

	auto input = sound.get_channel(channel, first_sample, last_sample);
	// The silence threshold is relative to the whole channel, so that what is voiced does not depend on the stretch.
	double peak = (p.algorithm == speech::PitchTracker::Praat) ? sound.pitch_reference_peak(channel) : 0.0;
	return speech::get_pitch(p.algorithm, input, sound.sample_rate(), p.min_pitch, p.max_pitch, p.time_step,
	                         p.voicing_threshold, p.octave_jump_cost, p.voicing_cost, p.silence_threshold,
	                         p.octave_cost, p.use_gaussian, peak);
}


// ─────────────────────────────────────────────────
//  Intensity
// ─────────────────────────────────────────────────

IntensityParams IntensityParams::from_settings()
{
	String category("intensity");
	IntensityParams p;
	p.min_dB = Settings::get_number(category, "minimum_intensity");
	p.max_dB = Settings::get_number(category, "maximum_intensity");
	p.time_step = Settings::get_number(category, "time_step");
	p.min_pitch = Sound::default_intensity_min_pitch();
	return p;
}



// ─────────────────────────────────────────────────
//  Formants
// ─────────────────────────────────────────────────

FormantTrackingParams FormantTrackingParams::from_settings()
{
	String category("formants");
	FormantTrackingParams p;
	p.nformant = (int) Settings::get_number(category, "number_of_formants");
	p.window_length = Settings::get_number(category, "window_size");
	p.lpc_order = (int) Settings::get_number(category, "lpc_order");
	p.max_freq = Settings::get_number(category, "max_frequency");
	p.time_step = Settings::get_number(category, "time_step");
	return p;
}

} // namespace phonometrica
