/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * Portions of this file are derived from Praat's Sound_to_Formant.cpp (the placement and windowing of formant frames) *
 * and Sampled.cpp (Sampled_getValueAtX: reading a pitch contour between two frames).                                  *
 *     Praat: doing phonetics by computer. Copyright (C) 1992-2026 Paul Boersma.                                       *
 *     https://github.com/praat/praat — licensed under the GNU General Public License v3 or later.                     *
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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <mutex>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <span>
#if PHON_WINDOWS
#include <windows.h>
#endif
#include <sndfile.h>
//#include <iostream>
#include <phon/runtime.hpp>
#include <phon/application/bindings.hpp>

#include <phon/engine/types/table.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/signal_analysis.hpp>
#include <phon/application/resampler.hpp>
#include <phon/application/annotation_ops.hpp>
#include <phon/application/signal_functions.hpp>
#include <phon/analysis/speech_utils.hpp>
#include <phon/analysis/fast_track.hpp>
#include <phon/analysis/statistics.hpp>
#include <phon/third_party/swipe/swipe.h>
#include <phon/utils/matrix.hpp>

#if PHON_MACOS
const int BUFFER_SIZE = 4096;
#else
const int BUFFER_SIZE = 2048;
#endif

namespace phonometrica {

Array<String> Sound::the_supported_sound_formats;
Array<String> Sound::the_common_sound_formats;
Signal<const String&, const String&, int> Sound::start_loading;
Signal<int> Sound::update_loading;

// Set while open_quietly() runs on this thread: load() then reports no progress.
static thread_local bool t_quiet_loading = false;


Sound::Sound(Directory *parent, String path) :
		Document(parent, std::move(path))
{
    if (has_path()) {
        auto h = handle();
        m_sample_rate = h.samplerate();
        m_nchannel = h.channels();
        m_nframes = h.frames();
        m_duration = double(m_nframes) / m_sample_rate;
    }
}

void Sound::set_sound_formats()
{
	SF_FORMAT_INFO format_info;
	std::set<String> temp;
	int count;

	sf_command(nullptr, SFC_GET_SIMPLE_FORMAT_COUNT, &count, sizeof(int));

	for (int k = 0; k < count; k++) {
		format_info.format = k;
		sf_command(nullptr, SFC_GET_SIMPLE_FORMAT, &format_info, sizeof(format_info));
		temp.emplace(format_info.extension);
	}

	for (auto &format : temp) {
		the_supported_sound_formats.emplace_back(format);
	}

	// it seems that "oga" is the default extension for OGG files in libsndfile
	if (the_supported_sound_formats.contains("oga") && ! the_supported_sound_formats.contains("ogg")) {
		the_supported_sound_formats.emplace_back("ogg");
	}

	the_common_sound_formats.emplace_back("wav");
	the_common_sound_formats.emplace_back("flac");
	the_common_sound_formats.emplace_back("aiff");
}

const Array<String> &Sound::supported_sound_formats()
{
	return the_supported_sound_formats;
}

const Array<String> &Sound::common_sound_formats()
{
	return the_common_sound_formats;
}

void Sound::open_quietly()
{
	struct Quiet
	{
		Quiet() { t_quiet_loading = true; }
		~Quiet() { t_quiet_loading = false; }
	} quiet;

	open();
}

void Sound::load()
{
    m_pitch_peaks.clear();
    auto h = handle();

    // A missing/wrong path or an undecodable file yields a libsndfile handle with no
    // channels and no sample rate. Fail with a clear error here instead of allocating an
    // empty buffer and (previously) spinning forever in the progress loop below, which
    // froze the whole UI because load() runs on the GUI thread.
    if (h.channels() < 1 || h.samplerate() < 1) {
        throw error("File '%' is missing or is not a valid audio file", path());
    }

    h.seek(0, SEEK_SET);

    m_data = Array<float>((intptr_t) m_nframes, (intptr_t) m_nchannel);
    // Clamp to at least 1: when m_nframes < 100, size_t(m_nframes / 100) is 0, which turns
    // each "while (accumulator >= slice)" below into an infinite loop (an unsigned value is
    // always >= 0 and subtracting 0 never makes progress).
    // Progress is reported only when loading on the GUI's behalf: a worker thread of a query must neither call into the
    // GUI nor build Strings from this sound's path (see open_quietly()).
    bool report = !t_quiet_loading;
    auto slice = report ? std::max<size_t>(size_t(1), size_t(m_nframes / 100)) : std::numeric_limits<size_t>::max();
    if (report)
    {
        auto msg = String::format("Reading file %s from disk...", this->label().data());
        start_loading(msg, "Loading data", 100);
    }
    size_t accumulator = 0;
    int counter = 1;

    if (m_nchannel == 1)
    {
        auto ptr = m_data.begin();
        auto end = m_data.end();

        while (ptr < end)
        {
            auto count = h.readf(ptr, BUFFER_SIZE);  // readf(float*) overload
            if (count == 0) break; // stop on a short/truncated read instead of spinning forever
            ptr += count * m_nchannel;
            accumulator += count;
            while (accumulator >= slice)
            {
                update_loading(counter++);
                accumulator -= slice;
            }
        }
    }
    else
    {
        Array<float> buffer;
        buffer.resize(BUFFER_SIZE * m_nchannel);
        auto ptr = buffer.begin();
        intptr_t count = 1;
        intptr_t ioffset = 0;

        while (count != 0)
        {
            count = (intptr_t) h.readf(ptr, BUFFER_SIZE);
            auto p = ptr;
            for (intptr_t i = 0; i < count; ++i)
            {
                for (intptr_t j = 0; j < m_nchannel; j++) {
                    m_data(ioffset+i, j) = *p++;
                }
            }
            ioffset += count;
            accumulator += count;
            while (accumulator >= slice)
            {
                update_loading(counter++);
                accumulator -= slice;
            }
        }
    }
    h.seek(0, SEEK_SET);
}

void Sound::write()
{

}

bool Sound::supports_format(const String &format)
{
	// Strip leading dot.
	std::string_view fmt(format.data() + 1, format.size() - 1);

	for (auto &f : the_supported_sound_formats) {
		if (f == fmt) {
			return true;
		}
	}

	return false;
}

String Sound::extension_for(Format fmt)
{
	switch (fmt)
	{
		case Format::WAV:  return String(".wav");
		case Format::AIFF: return String(".aiff");
		case Format::FLAC: return String(".flac");
		case Format::OGG:  return String(".ogg");
#ifdef SF_FORMAT_MPEG
		case Format::MP3:  return String(".mp3");
#endif
	}
	return String(".wav");
}

Sound::Format Sound::parse_format(const String &name)
{
	// Normalize: lowercase, strip leading dot if present.
	String norm = name.to_lower();
	if (!norm.empty() && norm.first() == '.') {
		norm = norm.right(norm.size() - 1);
	}

	// Map to Format. We accept the common aliases libsndfile itself uses
	// (e.g. "aif" for AIFF, "oga" for OGG) so that names obtained from
	// supported_sound_formats() round-trip cleanly.
	Format fmt;
	String canonical;  // canonical extension for the runtime check below
	if (norm == "wav") {
		fmt = Format::WAV;
		canonical = "wav";
	}
	else if (norm == "aiff" || norm == "aif" || norm == "aifc") {
		fmt = Format::AIFF;
		canonical = "aiff";
	}
	else if (norm == "flac") {
		fmt = Format::FLAC;
		canonical = "flac";
	}
	else if (norm == "ogg" || norm == "oga") {
		fmt = Format::OGG;
		canonical = "ogg";
	}
#ifdef SF_FORMAT_MPEG
	else if (norm == "mp3") {
		fmt = Format::MP3;
		canonical = "mp3";
	}
#endif
	else {
		throw error("[Argument error] Unknown sound format: \"%\". Expected one of: "
		            "\"wav\", \"aiff\", \"flac\", \"ogg\", \"mp3\".", name);
	}

	// Runtime check: does the libsndfile this binary is linked against
	// actually support the format we just mapped to? The compile-time
	// SF_FORMAT_MPEG guard only confirms the headers know about MPEG;
	// the actual library may have been built without mpg123/LAME.
	bool runtime_ok = false;
	for (auto &f : the_supported_sound_formats) {
		if (f == canonical) { runtime_ok = true; break; }
	}
	if (!runtime_ok) {
		throw error("[I/O error] The bundled libsndfile does not support "
		            "writing \"%\" files on this system.", name);
	}

	return fmt;
}

Array<String> Sound::supported_sound_format_names()
{
	SF_FORMAT_INFO info;
	int count;
	Array<String> formats;

	sf_command(nullptr, SFC_GET_SIMPLE_FORMAT_COUNT, &count, sizeof(int));

	for (int k = 0; k < count; k++)
	{
		info.format = k;
		sf_command(nullptr, SFC_GET_SIMPLE_FORMAT, &info, sizeof(info));
		formats.append(info.name);
	}

	return formats;
}

String Sound::rtaudio_version()
{
	return String(RtAudio::getVersion());
}

String Sound::libsndfile_version()
{
	String sf_version;
	char buffer[128] ;

	sf_command(nullptr, SFC_GET_LIB_VERSION, buffer, sizeof(buffer)) ;
	sf_version = buffer;

	return sf_version.split("-")[1];
}

SndfileHandle Sound::handle() const
{
	if (m_handle) {
		return m_handle;
	}

#if PHON_WINDOWS
	auto wpath = m_path.to_wide();
	m_handle = SndfileHandle(wpath.data());
#else
	m_handle = SndfileHandle(m_path.data());
#endif

	return m_handle;
}

void Sound::convert(const String &path, int sample_rate, Sound::Format fmt)
{
	// Delegate to the free function in annotation_ops, which handles
	// multichannel sources, per-channel resampling, and format-aware
	// subtype selection. The earlier in-method implementation here was
	// mono-only and hardcoded PCM_32, so we drop it.
	convert_sound(*this, path, fmt, sample_rate);
}

Array<double>
Sound::get_formants(int channel, const Array<double> &times, int nformant, double nyquist_frequency, double window_size,
                    int lpc_order)
{
	Array<double> result(nformant, 2, 0.0);

	for (auto t : times)
	{
		auto tmp = get_formants(channel, t, nformant, nyquist_frequency, window_size, lpc_order);
		for (intptr_t i = 0; i < nformant; i++)
		{
			for (intptr_t j = 0; j < 2; j++)
			{
				result(i, j) += tmp(i, j);
			}
		}
	}

	for (intptr_t i = 0; i < nformant; i++)
	{
		for (intptr_t j = 0; j < 2; j++)
		{
			result(i, j) /= times.size();
		}
	}

	return result;
}

Array<double>
Sound::get_formants(int channel, double time, int nformant, double nyquist_frequency, double window_size, int lpc_order)
{
	open();
	Array<double> result(nformant, 2, std::nan(""));

	// The Gaussian window spans twice the nominal window size, and must lie within the file.
	const int nframe_orig = int(ceil(2 * window_size * this->sample_rate()));
	auto first_sample = this->time_to_frame(time) - nframe_orig / 2;
	auto last_sample = first_sample + nframe_orig;
	if (first_sample < 1) {
		throw error("File '%': time point % is too close to the beginning of the file", path(), time);
	}
	if (last_sample > this->channel_size()) {
		throw error("File '%': time point % is too close to the end of the file", path(), time);
	}

	auto frames = get_formant_frames(channel, std::vector<double>{ time }, nyquist_frequency, window_size, lpc_order);
	const auto &frame = frames.front();
	for (int k = 0; k < nformant && k < int(frame.size()); k++)
	{
		result(k, 0) = frame[size_t(k)].first;
		result(k, 1) = frame[size_t(k)].second;
	}

	return result;
}

std::vector<std::vector<std::pair<double,double>>>
Sound::get_formant_frames(int channel, const std::vector<double> &times, double ceiling, double window_size, int lpc_order)
{
	using namespace speech;
	open();

	std::vector<std::vector<std::pair<double,double>>> result(times.size());
	if (times.empty()) return result;

	const double sr = this->sample_rate();
	const double Fs = 2 * ceiling;
	const double physical_window = 2 * window_size; // the Gaussian window spans twice the nominal length

	// The analysis follows Praat's Sound_to_Formant_burg (fon/Sound_to_Formant.cpp in Praat, by Paul Boersma, GNU GPL 3
	// or later): the sound is resampled at twice the ceiling with Praat's filter (see speech::resample_for_lpc) and
	// pre-emphasised from 50 Hz, and each frame takes the Gaussian-windowed samples around the analysis time as Praat
	// does. Only the stretch that the frames need is resampled, with a margin that keeps the edge effects of the filter
	// away from them. The LPC coefficients come from Burg's method (librosa's implementation) and the formants from
	// their roots.
	const double margin = 0.05;
	const double t_from = *std::min_element(times.begin(), times.end()) - physical_window / 2 - margin;
	const double t_to = *std::max_element(times.begin(), times.end()) + physical_window / 2 + margin;
	auto k_from = intptr_t(std::floor(t_from * sr)); // 0-based sample k is at time k / sr
	auto k_to = intptr_t(std::ceil(t_to * sr));
	Array<double> input(k_to - k_from + 1, 0.0);
	for (intptr_t k = std::max<intptr_t>(k_from, 0); k <= k_to && k < m_nframes; k++) {
		input[k - k_from] = get_sample(channel, k + 1);
	}

	Array<double> signal;
	double t_origin = double(k_from) / sr; // time of signal[0]
	if (Fs == sr)
	{
		signal = std::move(input);
	}
	else
	{
		// The resampled samples lie where Praat puts those of the whole recording: it places sample i (1-based) of the
		// recording at (i - 0.5) / sr and the first of the round(duration * Fs) resampled samples at
		// (duration - (n - 1) / Fs) / 2. Phonometrica places sample i at (i - 1) / sr, hence the shift of half a sample.
		const double duration = double(m_nframes) / sr;
		const double n_new = std::round(duration * Fs);
		const double x1 = 0.5 * (duration - (n_new - 1) / Fs) - 0.5 / sr;
		auto j_from = intptr_t(std::ceil((t_from - x1) * Fs));
		auto j_to = intptr_t(std::floor((t_to - x1) * Fs));
		t_origin = x1 + double(j_from) / Fs;
		signal = resample_for_lpc(std::span<const double>(input.data(), size_t(input.size())), sr, Fs,
		                          t_origin - double(k_from) / sr, j_to - j_from + 1);
	}
	pre_emphasis(signal, Fs, 50);

	// Praat's frame: floor(window * Fs) samples (the last one dropped if that is odd), from the sample after the one
	// at or before the analysis time, minus half of them.
	auto nwin = intptr_t(std::floor(physical_window * Fs));
	const intptr_t half = nwin / 2;
	if (2 * half < lpc_order + 2) return result;
	auto win = create_window(nwin, nwin, WindowType::Gaussian);
	Array<double> buffer(2 * half, 0.0);
	const double lowest_freq = 50.0;
	const double highest_freq = Fs / 2 - lowest_freq;

	for (size_t i = 0; i < times.size(); i++)
	{
		auto left = intptr_t(std::floor((times[i] - t_origin) * Fs));
		auto start = left + 1 - half;
		for (intptr_t j = 0; j < 2 * half; j++)
		{
			intptr_t k = start + j;
			buffer[j] = (k >= 0 && k < signal.size()) ? signal[k] * win[j] : 0.0;
		}

		auto coeffs = get_lpc_coefficients(buffer, lpc_order);
		std::vector<double> freqs, bw;
		if (!speech::get_formants(coeffs, Fs, freqs, bw)) continue;

		auto &frame = result[i];
		for (size_t k = 0; k < freqs.size(); k++)
		{
			if (freqs[k] > lowest_freq && freqs[k] < highest_freq) {
				frame.emplace_back(freqs[k], bw[k]);
			}
		}
	}

	return result;
}

// After Praat's Sampled_getValueAtX (fon/Sampled.cpp, by Paul Boersma, GNU GPL 3 or later).
double Sound::get_pitch_contour_value(const PitchContour &contour, double time)
{
	const auto &f0 = contour.values;
	const auto n = intptr_t(f0.size());
	if (n == 0 || !(contour.time_step > 0)) {
		return 0;
	}
	double rindex = (time - contour.first_time) / contour.time_step;
	auto ileft = intptr_t(std::floor(rindex));
	double phase = rindex - double(ileft);
	intptr_t inear = ileft, ifar = ileft + 1;
	if (phase >= 0.5)
	{
		inear = ileft + 1;
		ifar = ileft;
		phase = 1.0 - phase;
	}
	if (inear < 0 || inear >= n || !(f0[size_t(inear)] > 0)) {
		return 0;
	}
	double nearer = f0[size_t(inear)];
	if (ifar < 0 || ifar >= n || !(f0[size_t(ifar)] > 0)) {
		return nearer;
	}

	return nearer + phase * (f0[size_t(ifar)] - nearer);
}

std::pair<double, double> Sound::channel_peaks(int channel) const
{
	// Queries measure sounds from several threads.
	static std::mutex mutex;
	{
		std::lock_guard<std::mutex> lock(mutex);
		auto it = m_pitch_peaks.find(channel);
		if (it != m_pitch_peaks.end()) return it->second;
	}

	auto peaks_of = [](auto samples) {
		double mean = 0;
		for (auto x : samples) mean += double(x);
		mean /= double(std::max<size_t>(samples.size(), 1));
		double deviation = 0, absolute = 0;
		for (auto x : samples)
		{
			deviation = std::max(deviation, std::abs(double(x) - mean));
			absolute = std::max(absolute, std::abs(double(x)));
		}
		return std::make_pair(deviation, absolute);
	};
	std::pair<double, double> peaks { 0.0, 0.0 };
	if (m_nframes > 0)
	{
		if (channel == 0)
		{
			auto data = average_channels();
			peaks = peaks_of(std::span<const double>(data.data(), size_t(data.size())));
		}
		else
		{
			peaks = peaks_of(channel_view(channel));
		}
	}

	std::lock_guard<std::mutex> lock(mutex);
	m_pitch_peaks[channel] = peaks;
	return peaks;
}

double Sound::pitch_reference_peak(int channel) const
{
	return channel_peaks(channel).first;
}

double Sound::absolute_peak(int channel) const
{
	return channel_peaks(channel).second;
}

double Sound::get_pitch(int channel, speech::PitchTracker method, double time, double min_pitch, double max_pitch, double threshold,
                        double octave_jump_cost, double voicing_cost, double silence_threshold, double octave_cost,
                        bool use_gaussian, double context)
{
	open();
	// Place the frames so that one of them is centred on `time`, with `context` seconds of frames (rounded up to whole
	// steps) on each side, clipped to the file. Near the start, the stretch begins a whole number of steps later, so
	// that the frames stay on the same grid.
	const double time_step = 0.01;
	auto timing = speech::get_pitch_frame_timing(method, sample_rate(), min_pitch, time_step, use_gaussian);
	const double half = std::ceil(std::max(context, 0.0) / timing.step) * timing.step;
	double start = time - timing.first_offset - half;
	if (start < 0) {
		start += std::ceil(-start / timing.step) * timing.step;
	}
	double end = time + timing.first_offset + half;
	auto contour = get_pitch_contour(channel, method, start, end, min_pitch, max_pitch, threshold, octave_jump_cost,
	                                 voicing_cost, silence_threshold, octave_cost, time_step, use_gaussian);

	return get_pitch_contour_value(contour, time);
}

double Sound::get_mean_pitch(int channel, speech::PitchTracker method, double t1, double t2, double min_pitch, double max_pitch, double threshold,
                             double octave_jump_cost, double voicing_cost, double silence_threshold, double octave_cost,
                             double time_step, bool use_gaussian)
{
	open();
	auto first_sample = time_to_frame(t1);
	auto last_sample = time_to_frame(t2);
	auto input = get_channel(channel, first_sample, last_sample);
	double peak = (method == speech::PitchTracker::Praat) ? pitch_reference_peak(channel) : 0.0;
	auto f0 = speech::get_pitch(method, input, sample_rate(), min_pitch, max_pitch, time_step, threshold,
	                             octave_jump_cost, voicing_cost, silence_threshold, octave_cost, use_gaussian, peak);
	double total = 0;
	int n = 0;

	for (auto value : f0)
	{
		if (value > 0)
		{
			total += value;
			n++;
		}
	}

	return total / n;
}

double Sound::get_pitch(int channel, double time, const PitchParams &p)
{
	return get_pitch(channel, p.algorithm, time, p.min_pitch, p.max_pitch, p.voicing_threshold, p.octave_jump_cost,
	                 p.voicing_cost, p.silence_threshold, p.octave_cost, p.use_gaussian);
}

double Sound::get_mean_pitch(int channel, double t1, double t2, const PitchParams &p)
{
	return get_mean_pitch(channel, p.algorithm, t1, t2, p.min_pitch, p.max_pitch, p.voicing_threshold,
	                      p.octave_jump_cost, p.voicing_cost, p.silence_threshold, p.octave_cost, p.time_step,
	                      p.use_gaussian);
}

Sound::PitchContour Sound::get_pitch_contour(int channel, speech::PitchTracker method, double t1, double t2,
                                             double min_pitch, double max_pitch, double threshold,
                                             double octave_jump_cost, double voicing_cost, double silence_threshold,
                                             double octave_cost, double time_step, bool use_gaussian)
{
	open();
	if (!(time_step > 0)) {
		throw error("Invalid time step for the pitch contour: % s", time_step);
	}
	t1 = std::max(t1, 0.0);
	t2 = std::min(t2, duration());
	PitchContour contour;
	if (!(t2 > t1)) {
		return contour;
	}
	auto first_sample = time_to_frame(t1);
	auto last_sample = time_to_frame(t2);
	auto input = get_channel(channel, first_sample, last_sample);
	double peak = (method == speech::PitchTracker::Praat) ? pitch_reference_peak(channel) : 0.0;
	contour.values = speech::get_pitch(method, input, sample_rate(), min_pitch, max_pitch, time_step, threshold,
	                                   octave_jump_cost, voicing_cost, silence_threshold, octave_cost, use_gaussian,
	                                   peak);
	auto timing = speech::get_pitch_frame_timing(method, sample_rate(), min_pitch, time_step, use_gaussian);
	contour.first_time = frame_to_time(first_sample) + timing.first_offset;
	contour.time_step = timing.step;

	return contour;
}

// Intensity of `count` frames centred at first_time + k * time_step. The samples they need are read in one block,
// clipped to the file; frames near the edges use the part of the window that falls inside the file, as Praat does.
static std::vector<double> intensity_frames(const Sound &sound, int channel, double first_time, intptr_t count,
                                            double time_step, double min_pitch)
{
	std::vector<double> values;
	if (count <= 0) return values;

	const int fs = sound.sample_rate();
	const auto &window = speech::get_intensity_window(fs, min_pitch);
	const auto h = intptr_t(window.size() / 2);
	const intptr_t nframes = sound.channel_size();
	// 1-based index of the centre sample of frame k (sample 1 is at time 0). Each centre is computed from its own
	// time rather than by adding a rounded step, so frames do not drift.
	auto centre_of = [&](intptr_t k) {
		return (intptr_t) std::llround((first_time + double(k) * time_step) * fs) + 1;
	};

	const intptr_t first = std::max<intptr_t>(centre_of(0) - h, 1);
	const intptr_t last = std::min<intptr_t>(centre_of(count - 1) + h, nframes);
	if (last < first) return values;
	auto samples = sound.get_channel(channel, first, last);
	std::span<const double> data(samples.raw_data(), size_t(samples.size()));

	values.reserve(size_t(count));
	for (intptr_t k = 0; k < count; k++) {
		values.push_back(speech::get_intensity(data, centre_of(k) - first, window));
	}

	return values;
}

double Sound::default_intensity_min_pitch()
{
	try {
		auto value = Settings::get_number("intensity", "minimum_pitch");
		if (value > 0) return value;
	}
	catch (...) { }

	return 75.0;
}

double Sound::get_intensity(int channel, double time, double min_pitch)
{
	open();
	if (time < 0 || time > duration()) {
		throw error("File '%': time point % is outside the file", path(), time);
	}
	if (min_pitch <= 0) {
		throw error("Invalid minimum pitch for intensity: % Hz", min_pitch);
	}
	auto values = intensity_frames(*this, channel, time, 1, 0.0, min_pitch);
	if (values.empty()) {
		throw error("File '%': cannot measure intensity at time %", path(), time);
	}
	return values.front();
}

double Sound::get_mean_intensity(int channel, double t1, double t2, double min_pitch, double time_step)
{
	open();
	if (min_pitch <= 0) {
		throw error("Invalid minimum pitch for intensity: % Hz", min_pitch);
	}
	if (time_step <= 0) {
		time_step = speech::default_intensity_time_step(min_pitch);
	}

	auto k0 = (intptr_t) std::ceil(t1 / time_step);
	auto k1 = (intptr_t) std::floor(t2 / time_step);
	if (k1 < k0) {
		return get_intensity(channel, (t1 + t2) / 2, min_pitch);
	}

	// Average the power, not the dB values, as Praat's "Get mean" does by default ("energy").
	auto values = intensity_frames(*this, channel, double(k0) * time_step, k1 - k0 + 1, time_step, min_pitch);
	if (values.empty()) {
		return get_intensity(channel, (t1 + t2) / 2, min_pitch);
	}
	double energy = 0.0;
	for (double dB : values) energy += std::pow(10.0, dB / 10.0);

	return 10.0 * std::log10(energy / double(values.size()));
}

Sound::IntensityContour Sound::get_intensity_contour(int channel, double from, double to, double min_pitch,
                                                     double time_step)
{
	open();
	if (min_pitch <= 0) {
		throw error("Invalid minimum pitch for intensity: % Hz", min_pitch);
	}
	if (time_step <= 0) {
		time_step = speech::default_intensity_time_step(min_pitch);
	}

	// Take one frame on each side beyond [from, to], so that the drawn line reaches the edges of the view.
	auto last_frame = (intptr_t) std::floor(duration() / time_step);
	auto k0 = std::max<intptr_t>((intptr_t) std::floor(from / time_step), 0);
	auto k1 = std::min<intptr_t>((intptr_t) std::ceil(to / time_step), last_frame);

	IntensityContour contour;
	contour.first_time = double(k0) * time_step;
	contour.time_step = time_step;
	contour.values = intensity_frames(*this, channel, contour.first_time, k1 - k0 + 1, time_step, min_pitch);

	return contour;
}

// Runs a voice-quality analysis of [t1, t2], `analyse(samples, from, to, context, origin)`, where `from` and `to` are the
// interval relative to the first sample, which is at time `origin`. What it finds must not depend on how much signal is
// analysed, nor on what is displayed, and should be what Praat finds from the pitch and pulses of the whole recording:
//   - The first glottal pulse of a voiced stretch is sought in its middle, and the others follow from it. The whole of the
//     voiced stretches that the interval touches is therefore analysed, however far they extend: starting with 0.25 s on
//     each side, the signal is widened on the side where a stretch is cut off.
//   - The pitch frames are those of Praat's To Pitch on the whole recording, which centres its frames in it.
//   - The thresholds are relative to the whole channel.
template<class Analysis>
auto Sound::analyse_voiced_stretches(int channel, double t1, double t2, const speech::VoicePitchOptions &opts,
                                     Analysis &&analyse) const
{
	const double dt = opts.time_step, f0_min = opts.f0_min;
	const double sr = sample_rate();
	const double frame_offset = speech::get_pitch_frame_timing(speech::PitchTracker::Praat, sr, f0_min, dt,
	                                                           opts.use_gaussian).first_offset;
	// Praat's window is 3 periods of the minimum pitch long, 6 with a Gaussian window.
	const double window = (opts.use_gaussian ? 6.0 : 3.0) / f0_min;
	const double nframes = std::max(1.0, std::floor((duration() - window) / dt) + 1);
	// Praat places the first sample at half a sample, Phonometrica at 0.
	const double first_frame = 0.5 * (duration() - (nframes - 1) * dt) - 0.5 / sr;
	// The tracker starts each frame at the nearest sample. For the frames to be the same samples wherever the analysed
	// signal starts, it must start a whole number of samples after the first frame: every `unit` frames (2 at 22050 Hz,
	// where a time step is 220.5 samples; at most 100, since a time step is 10 ms and the sampling rate an integer).
	int unit = 1;
	while (unit < 100 && std::abs(unit * dt * sr - std::round(unit * dt * sr)) > 1e-6) unit++;

	speech::SignalContext context;
	context.pitch_reference_peak = pitch_reference_peak(channel);
	context.signal_peak = absolute_peak(channel);
	double pad_left = 0.25, pad_right = 0.25;
	for (;;)
	{
		const double steps = unit * std::floor((t1 - pad_left + frame_offset - first_frame) / (unit * dt));
		const double t_lo = std::max(0.0, first_frame + std::max(steps, 0.0) * dt - frame_offset);
		const double t_hi = std::min(duration(), t2 + pad_right);
		const auto first = time_to_frame(t_lo);
		const auto last = time_to_frame(t_hi);
		if (last - first < 2) {
			throw error("File '%': the interval [%, %] is too short for a voice analysis", path(), t1, t2);
		}
		context.more_before = steps > 0;
		context.more_after = t_hi < duration();
		const auto samples = get_channel(channel, first, last);
		const double origin = frame_to_time(first);
		auto result = analyse(std::span<const double>(samples.data(), size_t(samples.size())),
		                      std::max(0.0, t1 - origin), t2 - origin, context, origin);
		if (!result.cut_at_start && !result.cut_at_end) {
			return result;
		}
		if (result.cut_at_start) pad_left *= 2;
		if (result.cut_at_end) pad_right *= 2;
	}
}

speech::VoicePitchOptions Sound::default_voice_pitch_options()
{
	try {
		return PitchParams::from_settings().voice_pitch_options();
	}
	catch (...) {
		return {};
	}
}

speech::VoiceReport Sound::compute_voice_report(int channel, double t1, double t2, double f0_min, double f0_max)
{
	speech::VoicePitchOptions opts;
	opts.f0_min = f0_min;
	opts.f0_max = f0_max;
	return compute_voice_report(channel, t1, t2, opts);
}

speech::VoiceReport Sound::compute_voice_report(int channel, double t1, double t2, const speech::VoicePitchOptions &opts)
{
	open();

	if (t1 < 0.0 || t2 <= t1 || t2 > duration()) {
		throw error("Sound::compute_voice_report: invalid time range [%, %] for sound of duration %",
		            t1, t2, duration());
	}
	if (!(opts.f0_min > 0.0) || !(opts.f0_max > opts.f0_min)) {
		throw error("Sound::compute_voice_report: invalid F0 range [%, %] Hz", opts.f0_min, opts.f0_max);
	}

	return analyse_voiced_stretches(channel, t1, t2, opts,
		[&](std::span<const double> samples, double from, double to, const speech::SignalContext &context, double) {
			return speech::compute_voice_report(samples, sample_rate(), opts, from, to, context);
		});
}

std::vector<double> Sound::get_glottal_pulses(int channel, double t1, double t2, double f0_min, double f0_max) const
{
	speech::VoicePitchOptions opts;
	opts.f0_min = f0_min;
	opts.f0_max = f0_max;
	return get_glottal_pulses(channel, t1, t2, opts);
}

std::vector<double> Sound::get_glottal_pulses(int channel, double t1, double t2,
                                              const speech::VoicePitchOptions &opts) const
{
	t1 = std::max(t1, 0.0);
	t2 = std::min(t2, duration());
	if (!(t2 > t1)) return {};

	return analyse_voiced_stretches(channel, t1, t2, opts,
		[&](std::span<const double> samples, double from, double to, const speech::SignalContext &context, double origin) {
			auto pulses = speech::compute_glottal_pulses(samples, sample_rate(), opts, from, to, context);
			for (double &t : pulses.times) t += origin;
			return pulses;
		}).times;
}

speech::WindowType Sound::get_window_type(const String &name)
{
	auto key = name.to_lower();
	if (key == "gaussian")    return speech::WindowType::Gaussian;
	if (key == "hann")        return speech::WindowType::Hann;
	if (key == "hamming")     return speech::WindowType::Hamming;
	if (key == "blackman")    return speech::WindowType::Blackman;
	if (key == "bartlett")    return speech::WindowType::Bartlett;
	if (key == "kaiser")      return speech::WindowType::Kaiser;
	if (key == "rectangular") return speech::WindowType::Rectangular;

	throw error("Invalid window type: \"%\" (expected Gaussian, Hann, Hamming, Blackman, Bartlett, Kaiser or "
	            "Rectangular)", name);
}

void Sound::default_spectral_level_settings(speech::WindowType &window_type, double &preemphasis)
{
	window_type = speech::WindowType::Gaussian;
	preemphasis = 50.0;
	try
	{
		String category("spectrogram");
		preemphasis = Settings::get_number(category, "preemphasis_threshold");
		window_type = get_window_type(Settings::get_string(category, "window_type"));
	}
	catch (...) { }
}

double Sound::get_spectral_level(int channel, double t1, double t2, double frequency, speech::WindowType window_type,
                                 double preemphasis)
{
	open();
	if (!(frequency >= 0) || frequency > sample_rate() / 2.0) {
		throw error("Invalid frequency for spectral level: % Hz (the Nyquist frequency is % Hz)", frequency,
		            sample_rate() / 2.0);
	}
	t1 = std::max(t1, 0.0);
	t2 = std::min(t2, duration());
	// The same samples as Spectrum::compute takes for [t1, t2].
	auto first_sample = std::max<intptr_t>(time_to_frame(t1), 1);
	auto last_sample = std::min<intptr_t>(time_to_frame(t2), nframes());
	if (last_sample <= first_sample) {
		throw error("File '%': the analysis window [%, %] is too short", path(), t1, t2);
	}

	auto segment = get_channel(channel, first_sample, last_sample);
	if (preemphasis > 0) {
		speech::pre_emphasis(segment, sample_rate(), preemphasis);
	}
	const intptr_t N = segment.size();
	auto window = speech::create_window(N, N, window_type);
	for (intptr_t i = 0; i < N; i++) {
		segment[i] *= window[i];
	}

	return speech::spectral_density_db(std::span<const double>(segment.data(), size_t(N)), sample_rate(), frequency);
}

Sound::HarmonicSettings Sound::default_harmonic_settings()
{
	HarmonicSettings s;
	try
	{
		auto p = PitchParams::from_settings();
		s.pitch_method = p.algorithm;
		s.min_pitch = p.min_pitch;
		s.max_pitch = p.max_pitch;
		s.voicing_threshold = p.voicing_threshold;
		s.octave_jump_cost = p.octave_jump_cost;
		s.voicing_cost = p.voicing_cost;
		s.silence_threshold = p.silence_threshold;
		s.octave_cost = p.octave_cost;
		s.use_gaussian = p.use_gaussian;
		s.time_step = p.time_step;
	}
	catch (...) { }
	try
	{
		String category("formants");
		s.max_formant = Settings::get_number(category, "max_frequency");
		s.formant_window = Settings::get_number(category, "window_size");
		s.lpc_order = (int) Settings::get_number(category, "lpc_order");
	}
	catch (...) { }

	return s;
}

speech::HarmonicAmplitudes Sound::get_raw_harmonics(int channel, double time, const HarmonicSettings &settings)
{
	open();
	if (time < 0 || time > duration()) {
		throw error("File '%': time point % is outside the file", path(), time);
	}
	if (!(settings.periods >= 2)) {
		throw error("Invalid number of periods for H1-H2: % (it must be at least 2)", settings.periods);
	}

	double f0 = get_pitch(channel, settings.pitch_method, time, settings.min_pitch, settings.max_pitch,
	                      settings.voicing_threshold, settings.octave_jump_cost, settings.voicing_cost,
	                      settings.silence_threshold, settings.octave_cost, settings.use_gaussian);
	if (!(f0 > 0)) {
		return {};
	}

	// A window of `periods` pitch periods centred on `time`.
	const double sr = sample_rate();
	const double half = settings.periods / f0 / 2;
	if (time - half < 0) {
		throw error("File '%': time point % is too close to the beginning of the file", path(), time);
	}
	if (time + half > duration()) {
		throw error("File '%': time point % is too close to the end of the file", path(), time);
	}
	auto first_sample = std::max<intptr_t>(time_to_frame(time - half), 1);
	auto last_sample = std::min<intptr_t>(first_sample + (intptr_t) std::llround(2 * half * sr) - 1, nframes());
	auto segment = get_channel(channel, first_sample, last_sample);

	return speech::measure_harmonics(std::span<const double>(segment.data(), size_t(segment.size())), sr, f0);
}

speech::HarmonicAmplitudes Sound::get_harmonics(int channel, double time, const HarmonicSettings &settings)
{
	auto h = get_raw_harmonics(channel, time, settings);
	if (std::isnan(h.h1h2)) {
		return h;
	}

	// The correction needs F1 and F2: without them (e.g. too close to the edges of the file for the formant
	// tracker's window), only the raw values are reported.
	try
	{
		auto formants = get_formants(channel, time, 2, settings.max_formant, settings.formant_window,
		                             settings.lpc_order);
		speech::correct_harmonics(h, formants(0, 0), formants(0, 1), formants(1, 0), formants(1, 1), sample_rate());
	}
	catch (std::exception &) { }

	return h;
}

speech::HarmonicAmplitudes Sound::get_mean_harmonics(int channel, double t1, double t2,
                                                     const HarmonicSettings &settings)
{
	open();
	if (t1 < 0 || t2 < t1 || t2 > duration()) {
		throw error("File '%': invalid time window [%, %]", path(), t1, t2);
	}
	if (!(settings.time_step > 0)) {
		throw error("Invalid time step for H1-H2: % s", settings.time_step);
	}

	std::vector<double> times;
	for (double t = t1; t <= t2 + 1e-9; t += settings.time_step) {
		times.push_back(std::min(t, t2));
	}
	if (times.size() < 2) {
		times.assign(1, (t1 + t2) / 2);
	}

	// Raw values frame by frame. Only frames whose analysis window (`periods` periods of their own f0) lies inside
	// [t1, t2] are kept: a frame at the edge of a vowel would otherwise take in the neighbouring consonant, which can
	// shift the mean by a dB or more (Praat, which measures each period between two pulses of the interval, never does
	// that). Unvoiced frames, and frames whose window does not fit in the file, are skipped too.
	const double tolerance = 1.0 / sample_rate();
	std::vector<speech::HarmonicAmplitudes> frames;
	std::vector<double> voiced_times;
	frames.reserve(times.size());
	for (double t : times)
	{
		try
		{
			auto h = get_raw_harmonics(channel, t, settings);
			if (!std::isfinite(h.h1h2)) continue;
			const double half = settings.periods / h.f0 / 2;
			if (t - half < t1 - tolerance || t + half > t2 + tolerance) continue;
			frames.push_back(h);
			voiced_times.push_back(t);
		}
		catch (std::exception &) { }
	}

	// An interval too short to hold a whole window (e.g. a short vowel at a low f0) is measured at its midpoint, so
	// that it still gets a value, even though the window then extends beyond the interval.
	if (frames.empty())
	{
		const double mid = (t1 + t2) / 2;
		try
		{
			auto h = get_raw_harmonics(channel, mid, settings);
			if (std::isfinite(h.h1h2)) {
				frames.push_back(h);
				voiced_times.push_back(mid);
			}
		}
		catch (std::exception &) { }
	}

	// The formants of all the voiced frames in one pass, which resamples the signal once rather than once per frame.
	if (!voiced_times.empty())
	{
		try
		{
			auto formants = get_formant_frames(channel, voiced_times, settings.max_formant, settings.formant_window,
			                                   settings.lpc_order);
			for (size_t i = 0; i < frames.size(); i++)
			{
				if (formants[i].size() >= 2)
				{
					speech::correct_harmonics(frames[i], formants[i][0].first, formants[i][0].second,
					                          formants[i][1].first, formants[i][1].second, sample_rate());
				}
			}
		}
		catch (std::exception &) { }
	}

	return speech::average_harmonics(frames);
}

void Sound::initialize(Runtime &rt)
{
	using namespace bindings;

	// ── Fields (old sound_get_field dispatcher) ─────────────────────────

	rt.add_field<Sound>("path", [](const Sound &sound) -> String {
		return sound.path();
	});
	rt.add_field<Sound>("duration", [](Sound &sound) -> double {
		return sound.duration();
	});
	rt.add_field<Sound>("nchannel", [](Sound &sound) -> intptr_t {
		return intptr_t(sound.nchannel());
	});
	rt.add_field<Sound>("sample_rate", [](Sound &sound) -> intptr_t {
		return intptr_t(sound.sample_rate());
	});

	// ── Local helpers ───────────────────────────────────────────────────

	// Elementwise map over a numeric array (the script-visible "Array" class).
	// The result keeps the input's shape (e.g. mapping over an nformant-by-2
	// matrix from get_formants must not flatten it).
	auto apply_fn = [](const NumArray &a, auto &&f) -> NumArray {
		NumArray src = a.contiguous();
		intptr_t dims[PHON_MAX_RANK];
		for (int k = 0; k < src.rank(); ++k) {
			dims[k] = src.dim(k);
		}
		NumArray out = NumArray::make(src.rank(), dims);
		double *d = out.detach();
		const double *s = src.data() + src.offset();
		for (intptr_t i = 0; i < src.size(); ++i) {
			d[i] = f(s[i]);
		}
		return out;
	};

	// Pack a VoiceReport into a Table whose keys match the GUI report
	// layout. Doubles that came back NaN are stored as NaN; scripting
	// callers can detect them with the standard `x != x` idiom since
	// NaN compares unequal to itself. num_pulses is an integer so it
	// round-trips through arithmetic and comparisons without surprises.
	auto pack_voice_report = [](const speech::VoiceReport &r) -> Table {
		Table table;
		auto set = [&table](const char *k, Variant v) {
			table.set(Variant::make(String(k)), std::move(v));
		};

		set("num_pulses",       Variant::make<int64_t>(r.num_pulses));
		set("mean_period",      Variant::make(r.mean_period));
		set("voiced_frame_fraction", Variant::make(r.voiced_frame_fraction));
		set("mean_f0",          Variant::make(r.mean_f0));

		set("jitter_local",     Variant::make(r.jitter_local));
		set("jitter_local_abs", Variant::make(r.jitter_local_abs));
		set("jitter_rap",       Variant::make(r.jitter_rap));
		set("jitter_ppq5",      Variant::make(r.jitter_ppq5));
		set("jitter_ddp",       Variant::make(r.jitter_ddp));

		set("shimmer_local",    Variant::make(r.shimmer_local));
		set("shimmer_local_db", Variant::make(r.shimmer_local_db));
		set("shimmer_apq3",     Variant::make(r.shimmer_apq3));
		set("shimmer_apq5",     Variant::make(r.shimmer_apq5));
		set("shimmer_apq11",    Variant::make(r.shimmer_apq11));

		set("hnr",              Variant::make(r.hnr));

		return table;
	};

	// ── Options Tables for acoustic queries ────────────────────────────
	//
	// Each *_opts overload below takes a trailing `options as Table`. The
	// three parse helpers start from per-category defaults in Settings and
	// let the caller override whatever keys they care about. Validation is
	// strict: any unknown key is a hard error rather than a silent default
	// — typos like "min_picth" would otherwise leave the user wondering
	// why their override had no effect.
	//
	// Numeric values convert through to<double> so callers can write
	// `lpc_order = 10` or `lpc_order = 10.0` interchangeably. Strings
	// (method) and booleans (use_gaussian) are strict on type.

	struct PitchOpts {
		String method;
		double min_pitch;
		double max_pitch;
		double threshold;
		double octave_jump_cost;
		double voicing_cost;
		double silence_threshold;
		double octave_cost;
		double time_step;       // only consumed by get_mean_pitch and get_pitch_contour
		bool   use_gaussian;
		double context = Sound::default_pitch_context; // only consumed by get_pitch
	};

	auto load_pitch_defaults = []() -> PitchOpts {
		String cat("pitch_tracking");
		PitchOpts o;
		o.method            = Settings::get_string(cat, "method");
		o.min_pitch         = Settings::get_number(cat, "minimum_pitch");
		o.max_pitch         = Settings::get_number(cat, "maximum_pitch");
		o.threshold         = Settings::get_number(cat, "voicing_threshold");
		o.octave_jump_cost  = Settings::get_number(cat, "octave_jump_cost");
		o.voicing_cost      = Settings::get_number(cat, "voicing_cost");
		o.silence_threshold = Settings::get_number(cat, "silence_threshold");
		o.octave_cost       = Settings::get_number(cat, "octave_cost");
		o.time_step         = Settings::get_number(cat, "time_step");
		o.use_gaussian      = Settings::get_boolean(cat, "use_gaussian");
		return o;
	};

	auto option_key = [](Isolate &iso, const Variant &k, const char *what) -> String {
		try
		{
			return k.to<String>();
		}
		catch (std::exception &)
		{
			iso.raise(String::format("[Type error] %s options Table: keys must be strings", what), 0);
		}
	};

	auto parse_pitch_options = [load_pitch_defaults, option_key](Isolate &iso, const Table &tab, bool allow_time_step) -> PitchOpts {
		PitchOpts o = load_pitch_defaults();
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, allow_time_step ? "get_mean_pitch" : "get_pitch");
			Variant v = tab.get(k);
			if      (key == "method")            { o.method            = v.to<String>(); }
			else if (key == "min_pitch")         { o.min_pitch         = v.to<double>(); }
			else if (key == "max_pitch")         { o.max_pitch         = v.to<double>(); }
			else if (key == "threshold")         { o.threshold         = v.to<double>(); }
			else if (key == "octave_jump_cost")  { o.octave_jump_cost  = v.to<double>(); }
			else if (key == "voicing_cost")      { o.voicing_cost      = v.to<double>(); }
			else if (key == "silence_threshold") { o.silence_threshold = v.to<double>(); }
			else if (key == "octave_cost")       { o.octave_cost       = v.to<double>(); }
			else if (key == "use_gaussian")      { o.use_gaussian      = v.to<bool>(); }
			else if (key == "time_step" && allow_time_step) { o.time_step = v.to<double>(); }
			else if (key == "context" && !allow_time_step) { o.context = v.to<double>(); }
			else {
				if (allow_time_step) {
					iso.raise(String::format(
					    "[Value error] get_mean_pitch options: unknown key \"%s\". "
					    "Supported keys: \"method\", \"min_pitch\", \"max_pitch\", \"threshold\", "
					    "\"octave_jump_cost\", \"voicing_cost\", \"silence_threshold\", "
					    "\"octave_cost\", \"time_step\", \"use_gaussian\".", key.data()), 0);
				} else {
					iso.raise(String::format(
					    "[Value error] get_pitch options: unknown key \"%s\". "
					    "Supported keys: \"method\", \"min_pitch\", \"max_pitch\", \"threshold\", "
					    "\"octave_jump_cost\", \"voicing_cost\", \"silence_threshold\", "
					    "\"octave_cost\", \"use_gaussian\", \"context\".", key.data()), 0);
				}
			}
		}
		return o;
	};

	// Options of the formant functions. The keys are those of the formant query (see conc/query_script.cpp), with
	// "nyquist" kept as the old name of "max_frequency". The interval functions (get_mean_formants,
	// get_formant_track) also take a time step and the automatic ceiling (Fast Track), which needs an interval.
	struct FormantOpts {
		intptr_t nformant;
		double   max_frequency;
		double   window_size;
		intptr_t lpc_order;
		double   time_step = 0.01;
		bool     automatic = false;
		double   max_freq_low = 5000;   // the query editor's defaults
		double   max_freq_high = 7000;
		int      fast_track_steps = 20;
		int      fast_track_coefficients = 5;
		bool     fast_track_smooth = true;
	};

	auto parse_formant_options = [option_key](Isolate &iso, const Table &tab, const char *fn, bool interval) -> FormantOpts {
		String cat("formants");
		FormantOpts o;
		o.nformant      = (intptr_t) Settings::get_number(cat, "number_of_formants");
		o.max_frequency = Settings::get_number(cat, "max_frequency");
		o.window_size   = Settings::get_number(cat, "window_size");
		o.lpc_order     = (intptr_t) Settings::get_number(cat, "lpc_order");
		try { o.time_step = Settings::get_number(cat, "time_step"); } catch (...) { }

		auto fail = [&](const String &msg) {
			iso.raise(String::format("[Value error] %s options: %s", fn, msg.data()), 0);
		};
		auto number = [&](const String &key, const Variant &v) -> double {
			if (!v.is_number()) fail(String::format("\"%s\" must be a number", key.data()));
			double x = v.to<double>();
			if (!(x > 0) || !std::isfinite(x)) fail(String::format("\"%s\" must be a positive number", key.data()));
			return x;
		};
		auto integer = [&](const String &key, const Variant &v, int lo, int hi) -> int {
			double x = v.is_number() ? v.to<double>() : -1;
			if (x != std::floor(x) || x < lo || x > hi) {
				fail(String::format("\"%s\" must be an integer between %d and %d", key.data(), lo, hi));
			}
			return (int) x;
		};
		auto boolean = [&](const String &key, const Variant &v) -> bool {
			if (!v.is_bool()) fail(String::format("\"%s\" must be true or false", key.data()));
			return v.to<bool>();
		};

		bool manual_key = false, auto_key = false;
		String manual_name, auto_name;
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, fn);
			Variant v = tab.get(k);
			if      (key == "nformant")    { o.nformant = integer(key, v, 1, 10); }
			else if (key == "max_frequency" || key == "nyquist") { o.max_frequency = number(key, v); manual_key = true; manual_name = key; }
			else if (key == "window_size") { o.window_size = number(key, v); }
			else if (key == "lpc_order")   { o.lpc_order = integer(key, v, 2, 50); manual_key = true; manual_name = key; }
			else if (interval && key == "time_step") { o.time_step = number(key, v); }
			else if (interval && key == "automatic") { o.automatic = boolean(key, v); }
			else if (interval && key == "max_freq_low") { o.max_freq_low = number(key, v); auto_key = true; auto_name = key; }
			else if (interval && key == "max_freq_high") { o.max_freq_high = number(key, v); auto_key = true; auto_name = key; }
			else if (interval && key == "fast_track_steps") { o.fast_track_steps = integer(key, v, 2, 200); auto_key = true; auto_name = key; }
			else if (interval && key == "fast_track_coefficients") { o.fast_track_coefficients = integer(key, v, 0, 20); auto_key = true; auto_name = key; }
			else if (interval && key == "fast_track_smooth") { o.fast_track_smooth = boolean(key, v); auto_key = true; auto_name = key; }
			else if (!interval && key == "automatic") {
				fail("the automatic ceiling needs an interval: use get_mean_formants or get_formant_track");
			}
			else if (interval) {
				fail(String::format("unknown key \"%s\". Supported keys: \"nformant\", \"max_frequency\", \"window_size\", "
				                    "\"lpc_order\", \"time_step\", \"automatic\", \"max_freq_low\", \"max_freq_high\", "
				                    "\"fast_track_steps\", \"fast_track_coefficients\", \"fast_track_smooth\".", key.data()));
			}
			else {
				fail(String::format("unknown key \"%s\". Supported keys: \"nformant\", \"max_frequency\", "
				                    "\"window_size\", \"lpc_order\".", key.data()));
			}
		}
		if (o.automatic && manual_key) {
			fail(String::format("\"%s\" applies only when \"automatic\" is false: the automatic method chooses the "
			                    "ceiling between \"max_freq_low\" and \"max_freq_high\"", manual_name.data()));
		}
		if (!o.automatic && auto_key) {
			fail(String::format("\"%s\" applies only when \"automatic\" is true", auto_name.data()));
		}
		if (o.automatic && !(o.max_freq_high > o.max_freq_low)) {
			fail("\"max_freq_high\" must be greater than \"max_freq_low\"");
		}
		return o;
	};

	// Formants every `time_step` from t1 to t2, as the sound view's Mean formants places its frames. Each frame is
	// measured as get_formants does at that time; a frame whose analysis window does not fit in the file is NaN. With
	// the automatic ceiling, Fast Track chooses the ceiling over [t1, t2] as the formant query does, and, with
	// fast_track_smooth, the frequencies of the formants it models come from its smooth tracks.
	struct FormantTrack {
		std::vector<double> times;
		Array<double> values;   // frames x (2 * nformant): F1..Fn, then B1..Bn
		double ceiling = 0;
	};

	auto measure_formant_track = [](Sound &sound, int channel, double t1, double t2, const FormantOpts &o) -> FormantTrack {
		if (!(t2 > t1)) throw error("the end time (%) must be greater than the start time (%)", t2, t1);
		sound.open();
		FormantTrack track;
		const double eps = o.time_step * 1e-6;
		for (double t = t1; t <= t2 + eps; t += o.time_step) track.times.push_back(t);
		if (track.times.empty()) track.times.push_back((t1 + t2) / 2);

		auto nf = (int) o.nformant;
		auto nt = (intptr_t) track.times.size();
		track.values = Array<double>(nt, 2 * nf, std::nan(""));

		double ceiling = o.max_frequency;
		int lpc_order = (int) o.lpc_order;
		speech::FastTrackResult ft;
		if (o.automatic)
		{
			speech::FastTrackSettings fs;
			fs.lowest_ceiling = o.max_freq_low;
			fs.highest_ceiling = o.max_freq_high;
			fs.nsteps = o.fast_track_steps;
			fs.ncoeff = o.fast_track_coefficients;
			fs.nformant = std::clamp(nf, 3, 4);
			fs.window_size = o.window_size;
			ft = speech::fast_track(sound, channel, t1, t2, fs);
			lpc_order = fs.lpc_order;
			ceiling = ft.ok ? ft.ceiling() : std::nan("");
			track.ceiling = ceiling;
			if (!ft.ok) return track;
		}
		else
		{
			track.ceiling = ceiling;
		}

		const bool smooth = o.automatic && o.fast_track_smooth;
		for (intptr_t k = 0; k < nt; k++)
		{
			double t = track.times[size_t(k)];
			Array<double> data;
			try { data = sound.get_formants(channel, t, nf, ceiling, o.window_size, lpc_order); }
			catch (std::exception &) { continue; } // the window does not fit in the file
			if (smooth)
			{
				auto &model = ft.best();
				int modelled = std::min<int>(nf, int(model.coefficients.size()));
				for (int i = 0; i < modelled; i++) data(i, 0) = model.predict(i, t);
			}
			for (int i = 0; i < nf; i++)
			{
				track.values(k, i) = data(i, 0);
				track.values(k, nf + i) = data(i, 1);
			}
		}
		return track;
	};

	struct VoiceReportOpts {
		double f0_min;
		double f0_max;
	};

	auto parse_voice_report_options = [option_key](Isolate &iso, const Table &tab) -> VoiceReportOpts {
		// Defaults match Sound::compute_voice_report (Praat's voice-report
		// defaults). There is no Settings category for the voice report at
		// the moment, so these are inlined rather than read from Settings.
		VoiceReportOpts o { 75.0, 600.0 };
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, "get_voice_report");
			Variant v = tab.get(k);
			if      (key == "f0_min") { o.f0_min = v.to<double>(); }
			else if (key == "f0_max") { o.f0_max = v.to<double>(); }
			else {
				iso.raise(String::format(
				    "[Value error] get_voice_report options: unknown key \"%s\". "
				    "Supported keys: \"f0_min\", \"f0_max\".", key.data()), 0);
			}
		}
		return o;
	};

	// ── Intensity ───────────────────────────────────────────────────────

	// Options of get_intensity / get_mean_intensity: "min_pitch" (Hz) and, for the mean, "time_step" (s, 0 = 0.8 /
	// min_pitch). Missing keys fall back to the intensity settings.
	auto parse_intensity_options = [option_key](Isolate &iso, const Table &tab, bool allow_time_step,
	                                            double &min_pitch, double &time_step) {
		const char *what = allow_time_step ? "get_mean_intensity" : "get_intensity";
		min_pitch = Sound::default_intensity_min_pitch();
		time_step = 0;
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, what);
			Variant v = tab.get(k);
			if (key == "min_pitch") { min_pitch = v.to<double>(); }
			else if (allow_time_step && key == "time_step") { time_step = v.to<double>(); }
			else {
				iso.raise(String::format("[Value error] %s options: unknown key \"%s\". Supported keys: %s.", what,
				                         key.data(), allow_time_step ? "\"min_pitch\", \"time_step\"" : "\"min_pitch\""), 0);
			}
		}
	};
	auto check_time = [](Sound &sound, double time) {
		sound.open();
		if (time < 0 || time > sound.duration()) {
			throw error("File '%': invalid time %", sound.path(), time);
		}
	};
	auto check_window = [](Sound &sound, double t1, double t2) {
		sound.open();
		if (t1 < 0 || t1 > t2 || t2 > sound.duration()) {
			throw error("File '%': invalid time window [%, %]", sound.path(), t1, t2);
		}
	};

	rt.add_function("get_intensity", [check_time](Isolate &iso, Sound &sound, intptr_t channel, double time) -> double {
		return guarded(iso, [&] {
			check_time(sound, time);
			return sound.get_intensity((int) channel, time, Sound::default_intensity_min_pitch());
		});
	});
	rt.add_function("get_intensity",
	                [check_time, parse_intensity_options](Isolate &iso, Sound &sound, intptr_t channel, double time,
	                                                      const Table &options) -> double {
		double min_pitch, time_step;
		parse_intensity_options(iso, options, false, min_pitch, time_step);
		return guarded(iso, [&] {
			check_time(sound, time);
			return sound.get_intensity((int) channel, time, min_pitch);
		});
	});
	rt.add_function("get_mean_intensity",
	                [check_window](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> double {
		return guarded(iso, [&] {
			check_window(sound, t1, t2);
			return sound.get_mean_intensity((int) channel, t1, t2, Sound::default_intensity_min_pitch());
		});
	});
	rt.add_function("get_mean_intensity",
	                [check_window, parse_intensity_options](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                        double t2, const Table &options) -> double {
		double min_pitch, time_step;
		parse_intensity_options(iso, options, true, min_pitch, time_step);
		return guarded(iso, [&] {
			check_window(sound, t1, t2);
			return sound.get_mean_intensity((int) channel, t1, t2, min_pitch, time_step);
		});
	});

	// Intensity frames over [t1, t2], on the grid anchored at time 0 that the sound view uses: a Table with "times"
	// and "values" (dB), like get_pitch_contour.
	auto intensity_contour = [check_window](Sound &sound, int channel, double t1, double t2, double min_pitch,
	                                        double time_step) -> Table {
		check_window(sound, t1, t2);
		auto c = sound.get_intensity_contour(channel, t1, t2, min_pitch, time_step);
		std::vector<double> times, values;
		for (size_t k = 0; k < c.values.size(); k++)
		{
			double t = c.first_time + double(k) * c.time_step;
			if (t < t1 - 1e-9 || t > t2 + 1e-9) continue;
			times.push_back(t);
			values.push_back(c.values[k]);
		}
		auto n = intptr_t(times.size());
		NumArray tt = NumArray::make_1d(n), vv = NumArray::make_1d(n);
		double *pt = tt.detach(), *pv = vv.detach();
		for (intptr_t k = 0; k < n; k++) { pt[k] = times[size_t(k)]; pv[k] = values[size_t(k)]; }
		Table table;
		table.set(Variant::make(String("times")), Variant::make(std::move(tt)));
		table.set(Variant::make(String("values")), Variant::make(std::move(vv)));
		return table;
	};
	rt.add_function("get_intensity_contour",
	                [intensity_contour](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> Table {
		return guarded(iso, [&] {
			return intensity_contour(sound, (int) channel, t1, t2, Sound::default_intensity_min_pitch(), 0);
		});
	});
	rt.add_function("get_intensity_contour",
	                [intensity_contour, parse_intensity_options](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                             double t2, const Table &options) -> Table {
		double min_pitch, time_step;
		parse_intensity_options(iso, options, true, min_pitch, time_step);
		return guarded(iso, [&] { return intensity_contour(sound, (int) channel, t1, t2, min_pitch, time_step); });
	});

	// get_spectrogram(sound, channel, t1, t2 [, options]): the spectrogram as data, analysed as the sound view's: a
	// Table with "times" (frames every time_step from t1 to t2), "frequencies" (the FFT bins from 0 Hz to the
	// ceiling) and "levels" (dB, one row per time and one column per frequency; NaN where the window does not fit).
	// Options: "time_step" (0.002 s), "window_size", "max_frequency", "preemphasis", "window_type" (spectrogram
	// settings by default).
	auto spectrogram = [check_window](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2,
	                                  const Table *options) -> Table {
		check_window(sound, t1, t2);
		if (!(t2 > t1)) throw error("get_spectrogram: the end time (%) must be greater than the start time (%)", t2, t1);
		auto params = SpectrogramParams::from_settings(sound.sample_rate() / 2.0);
		double time_step = 0.002;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String key = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				auto number = [&](double lo) {
					if (!v.is_number() || v.is_bool() || !(v.to<double>() > lo))
						iso.raise(String::format("[Value error] get_spectrogram: \"%s\" must be a number greater than %g", key.data(), lo), 0);
					return v.to<double>();
				};
				if (key == "time_step") time_step = number(0);
				else if (key == "window_size") params.window_length = number(0);
				else if (key == "max_frequency") params.max_freq = std::min(number(0), sound.sample_rate() / 2.0);
				else if (key == "preemphasis") params.preemph_threshold = number(-1);
				else if (key == "window_type")
				{
					if (!v.is<String>()) iso.raise(String("[Type error] get_spectrogram: \"window_type\" must be a string"), 0);
					params.window_type = Sound::get_window_type(v.to<String>());
				}
				else iso.raise(String::format("[Value error] get_spectrogram options: unknown key \"%s\". Supported keys: "
				                              "\"time_step\", \"window_size\", \"max_frequency\", \"preemphasis\", "
				                              "\"window_type\".", key.data()), 0);
			}
		}
		std::vector<double> times;
		const double eps = time_step * 1e-6;
		for (double t = t1; t <= t2 + eps; t += time_step) times.push_back(t);
		if (times.size() > 200000) throw error("get_spectrogram: too many frames (%): use a larger time_step", times.size());

		SpectrogramKernel kernel;
		std::vector<double> freqs;
		auto levels = kernel.compute_frames(sound, int(channel), params, times, freqs);
		auto vec = [](const std::vector<double> &v) {
			NumArray a = NumArray::make_1d(intptr_t(v.size()));
			double *p = a.detach();
			for (size_t i = 0; i < v.size(); i++) p[i] = v[i];
			return a;
		};
		Table table;
		table.set(Variant::make(String("times")), Variant::make(vec(times)));
		table.set(Variant::make(String("frequencies")), Variant::make(vec(freqs)));
		table.set(Variant::make(String("levels")), Variant::make(to_numarray(levels)));
		return table;
	};
	rt.add_function("get_spectrogram", [spectrogram](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> Table {
		return guarded(iso, [&] { return spectrogram(iso, sound, channel, t1, t2, nullptr); });
	});
	rt.add_function("get_spectrogram", [spectrogram](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2,
	                                                 const Table &options) -> Table {
		return guarded(iso, [&] { return spectrogram(iso, sound, channel, t1, t2, &options); });
	});

	// ── Glottal pulses and samples ──────────────────────────────────────

	// The pulses that the voice report uses (Praat's "To PointProcess (periodic, cc)"), with its pitch range.
	auto glottal_pulses = [check_window](Sound &sound, int channel, double t1, double t2, double f0_min,
	                                     double f0_max) -> NumArray {
		check_window(sound, t1, t2);
		if (!(f0_min > 0) || !(f0_max > f0_min)) throw error("get_glottal_pulses: invalid pitch range [%, %]", f0_min, f0_max);
		auto pulses = sound.get_glottal_pulses(channel, t1, t2, f0_min, f0_max);
		NumArray result = NumArray::make_1d(intptr_t(pulses.size()));
		double *p = result.detach();
		for (size_t k = 0; k < pulses.size(); k++) p[k] = pulses[k];
		return result;
	};
	rt.add_function("get_glottal_pulses",
	                [glottal_pulses](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> NumArray {
		return guarded(iso, [&] { return glottal_pulses(sound, (int) channel, t1, t2, 75, 600); });
	});
	rt.add_function("get_glottal_pulses",
	                [glottal_pulses, parse_voice_report_options](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                             double t2, const Table &options) -> NumArray {
		auto o = parse_voice_report_options(iso, options);
		return guarded(iso, [&] { return glottal_pulses(sound, (int) channel, t1, t2, o.f0_min, o.f0_max); });
	});

	// Samples of a channel (0 = the average of the channels), as numbers between -1 and 1.
	auto samples = [](Sound &sound, intptr_t channel, intptr_t first, intptr_t last) -> NumArray {
		sound.open();
		if (channel < 0 || channel > sound.nchannel()) {
			throw error("get_samples: channel % does not exist (the sound has % channels)", channel, sound.nchannel());
		}
		if (last < first) return NumArray::make_1d(0);
		auto data = sound.get_channel((int) channel, first, last);
		NumArray result = NumArray::make_1d(data.size());
		double *p = result.detach();
		for (intptr_t k = 0; k < data.size(); k++) p[k] = data[k];
		return result;
	};
	rt.add_function("get_samples", [samples](Isolate &iso, Sound &sound, intptr_t channel) -> NumArray {
		return guarded(iso, [&] {
			sound.open();
			return samples(sound, channel, 1, sound.channel_size());
		});
	});
	rt.add_function("get_samples",
	                [samples, check_window](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> NumArray {
		return guarded(iso, [&] {
			check_window(sound, t1, t2);
			auto first = std::clamp<intptr_t>(sound.time_to_frame(t1), 1, sound.channel_size());
			auto last = std::clamp<intptr_t>(sound.time_to_frame(t2), 1, sound.channel_size());
			return samples(sound, channel, first, last);
		});
	});

	// get_zero_crossing(snd, ch, time): the time of the zero crossing nearest to `time` (interpolated between the two
	// samples, as in Praat), or NaN if the signal never crosses zero. Channel 0 is the average of the channels.
	rt.add_function("get_zero_crossing", [check_time](Isolate &iso, Sound &sound, intptr_t channel, double time) -> double {
		return guarded(iso, [&] {
			check_time(sound, time);
			if (channel < 0 || channel > sound.nchannel())
				throw error("get_zero_crossing: channel % does not exist (the sound has % channels)", channel, sound.nchannel());
			return sound.nearest_zero_crossing((int) channel, time);
		});
	});

	// ── Voice report ────────────────────────────────────────────────────

	rt.add_function("get_voice_report",
	                [pack_voice_report](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> Table {
		return guarded(iso, [&] {
			return pack_voice_report(sound.compute_voice_report((int) channel, t1, t2));
		});
	});
	rt.add_function("get_voice_report",
	                [pack_voice_report, parse_voice_report_options](Isolate &iso, Sound &sound, intptr_t channel,
	                                                                double t1, double t2, const Table &options) -> Table {
		auto o = parse_voice_report_options(iso, options);
		return guarded(iso, [&] {
			return pack_voice_report(sound.compute_voice_report((int) channel, t1, t2, o.f0_min, o.f0_max));
		});
	});

	// ── Pitch ───────────────────────────────────────────────────────────

	// A voiceless frame is a missing value (NaN) in scripts, as an undefined formant and as in the pitch queries. The
	// trackers and the methods of Sound represent it by 0.
	auto voiced_or_nan = [](double f0) -> double { return f0 > 0 ? f0 : std::nan(""); };

	rt.add_function("get_pitch", [voiced_or_nan](Isolate &iso, Sound &sound, intptr_t channel, double time) -> double {
		return guarded(iso, [&] {
			return voiced_or_nan(sound.get_pitch((int) channel, time, PitchParams::from_settings()));
		});
	});
	rt.add_function("get_pitch",
	                [parse_pitch_options, voiced_or_nan](Isolate &iso, Sound &sound, intptr_t channel, double time,
	                                                     const Table &options) -> double {
		auto o = parse_pitch_options(iso, options, /*allow_time_step*/ false);
		return guarded(iso, [&] {
			auto m = Sound::get_pitch_tracker(o.method);
			if (!(o.context >= 0)) {
				throw error("Invalid pitch context: % s (must be 0 or more)", o.context);
			}
			return voiced_or_nan(sound.get_pitch((int) channel, m, time, o.min_pitch, o.max_pitch, o.threshold,
			                                     o.octave_jump_cost, o.voicing_cost, o.silence_threshold,
			                                     o.octave_cost, o.use_gaussian, o.context));
		});
	});
	rt.add_function("get_mean_pitch",
	                [](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2) -> double {
		return guarded(iso, [&] {
			return sound.get_mean_pitch((int) channel, t1, t2, PitchParams::from_settings());
		});
	});
	rt.add_function("get_mean_pitch",
	                [parse_pitch_options](Isolate &iso, Sound &sound, intptr_t channel, double t1, double t2,
	                                      const Table &options) -> double {
		auto o = parse_pitch_options(iso, options, /*allow_time_step*/ true);
		return guarded(iso, [&] {
			auto m = Sound::get_pitch_tracker(o.method);
			return sound.get_mean_pitch((int) channel, m, t1, t2, o.min_pitch, o.max_pitch, o.threshold,
			                            o.octave_jump_cost, o.voicing_cost, o.silence_threshold,
			                            o.octave_cost, o.time_step, o.use_gaussian);
		});
	});

	// Table with "times" and "values" (NaN = voiceless), two Arrays of the same length.
	auto pack_pitch_contour = [voiced_or_nan](const Sound::PitchContour &c) -> Table {
		auto n = intptr_t(c.values.size());
		NumArray times = NumArray::make_1d(n);
		NumArray values = NumArray::make_1d(n);
		double *pt = times.detach();
		double *pv = values.detach();
		for (intptr_t k = 0; k < n; k++)
		{
			pt[k] = c.first_time + double(k) * c.time_step;
			pv[k] = voiced_or_nan(c.values[size_t(k)]);
		}
		Table table;
		table.set(Variant::make(String("times")), Variant::make(std::move(times)));
		table.set(Variant::make(String("values")), Variant::make(std::move(values)));
		return table;
	};
	rt.add_function("get_pitch_contour",
	                [load_pitch_defaults, pack_pitch_contour](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                          double t2) -> Table {
		return guarded(iso, [&] {
			auto o = load_pitch_defaults();
			auto m = Sound::get_pitch_tracker(o.method);
			return pack_pitch_contour(sound.get_pitch_contour((int) channel, m, t1, t2, o.min_pitch, o.max_pitch,
			                          o.threshold, o.octave_jump_cost, o.voicing_cost, o.silence_threshold,
			                          o.octave_cost, o.time_step, o.use_gaussian));
		});
	});
	rt.add_function("get_pitch_contour",
	                [parse_pitch_options, pack_pitch_contour](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                          double t2, const Table &options) -> Table {
		auto o = parse_pitch_options(iso, options, /*allow_time_step*/ true);
		return guarded(iso, [&] {
			auto m = Sound::get_pitch_tracker(o.method);
			return pack_pitch_contour(sound.get_pitch_contour((int) channel, m, t1, t2, o.min_pitch, o.max_pitch,
			                          o.threshold, o.octave_jump_cost, o.voicing_cost, o.silence_threshold,
			                          o.octave_cost, o.time_step, o.use_gaussian));
		});
	});

	// ── Formants ────────────────────────────────────────────────────────

	rt.add_function("get_formants",
	                [](Isolate &iso, Sound &sound, intptr_t channel, double time) -> NumArray {
		return guarded(iso, [&] {
			String category("formants");
			intptr_t nformant = (intptr_t) Settings::get_number(category, "number_of_formants");
			double nyquist = Settings::get_number(category, "max_frequency");
			double win_size = Settings::get_number(category, "window_size");
			intptr_t lpc_order = (intptr_t) Settings::get_number(category, "lpc_order");
			sound.open();
			return to_numarray(sound.get_formants((int) channel, time, nformant, nyquist, win_size, lpc_order));
		});
	});
	rt.add_function("get_formants",
	                [parse_formant_options](Isolate &iso, Sound &sound, intptr_t channel, double time,
	                                        const Table &options) -> NumArray {
		auto o = parse_formant_options(iso, options, "get_formants", false);
		return guarded(iso, [&] {
			sound.open();
			return to_numarray(sound.get_formants((int) channel, time, o.nformant, o.max_frequency, o.window_size,
			                                      o.lpc_order));
		});
	});

	// Mean of the frames of get_formant_track, formant by formant, leaving out the frames where a formant is
	// undefined. Same shape as get_formants: nformant rows (F1, F2...), frequency and bandwidth.
	auto mean_formants = [measure_formant_track](Sound &sound, int channel, double t1, double t2,
	                                             const FormantOpts &o) -> NumArray {
		auto track = measure_formant_track(sound, channel, t1, t2, o);
		auto nf = (intptr_t) o.nformant;
		Array<double> result(nf, 2, std::nan(""));
		for (intptr_t j = 0; j < 2 * nf; j++)
		{
			double sum = 0;
			intptr_t n = 0;
			for (intptr_t k = 0; k < track.values.nrow(); k++)
			{
				double x = track.values(k, j);
				if (std::isfinite(x)) { sum += x; n++; }
			}
			if (n > 0) result(j % nf, j / nf) = sum / double(n);
		}
		return to_numarray(result);
	};
	rt.add_function("get_mean_formants",
	                [parse_formant_options, mean_formants](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                       double t2) -> NumArray {
		auto o = parse_formant_options(iso, Table(), "get_mean_formants", true);
		return guarded(iso, [&] { return mean_formants(sound, (int) channel, t1, t2, o); });
	});
	rt.add_function("get_mean_formants",
	                [parse_formant_options, mean_formants](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                       double t2, const Table &options) -> NumArray {
		auto o = parse_formant_options(iso, options, "get_mean_formants", true);
		return guarded(iso, [&] { return mean_formants(sound, (int) channel, t1, t2, o); });
	});

	// A Table with "times", "F1"... "Fn" and "B1"... "Bn" (Arrays, NaN where undefined) and "ceiling" (the ceiling
	// used, which the automatic method chooses; NaN if it failed).
	auto formant_track = [measure_formant_track](Sound &sound, int channel, double t1, double t2,
	                                             const FormantOpts &o) -> Table {
		auto track = measure_formant_track(sound, channel, t1, t2, o);
		auto nt = (intptr_t) track.times.size();
		auto nf = (intptr_t) o.nformant;
		Table table;
		NumArray times = NumArray::make_1d(nt);
		double *pt = times.detach();
		for (intptr_t k = 0; k < nt; k++) pt[k] = track.times[size_t(k)];
		table.set(Variant::make(String("times")), Variant::make(std::move(times)));
		for (intptr_t j = 0; j < 2 * nf; j++)
		{
			NumArray col = NumArray::make_1d(nt);
			double *pc = col.detach();
			for (intptr_t k = 0; k < nt; k++) pc[k] = track.values(k, j);
			auto name = String::format("%c%d", j < nf ? 'F' : 'B', int(j % nf) + 1);
			table.set(Variant::make(name), Variant::make(std::move(col)));
		}
		table.set(Variant::make(String("ceiling")), Variant::make(track.ceiling));
		return table;
	};
	rt.add_function("get_formant_track",
	                [parse_formant_options, formant_track](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                       double t2) -> Table {
		auto o = parse_formant_options(iso, Table(), "get_formant_track", true);
		return guarded(iso, [&] { return formant_track(sound, (int) channel, t1, t2, o); });
	});
	rt.add_function("get_formant_track",
	                [parse_formant_options, formant_track](Isolate &iso, Sound &sound, intptr_t channel, double t1,
	                                                       double t2, const Table &options) -> Table {
		auto o = parse_formant_options(iso, options, "get_formant_track", true);
		return guarded(iso, [&] { return formant_track(sound, (int) channel, t1, t2, o); });
	});

	// ── Spectral level ──────────────────────────────────────────────────

	// Options of get_spectral_level: "window_type" and "preemphasis" (Hz, 0 = none) default to the spectrogram
	// settings, as in the FFT spectrum view; "window_size" (s, point measurement only) defaults to 0.025.
	struct SpectralLevelOpts {
		double window_size = 0.025;
		speech::WindowType window_type = speech::WindowType::Gaussian;
		double preemphasis = 50;
	};

	auto parse_spectral_level_options = [option_key](Isolate &iso, const Table &tab, bool allow_window_size)
	        -> SpectralLevelOpts {
		SpectralLevelOpts o;
		Sound::default_spectral_level_settings(o.window_type, o.preemphasis);
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, "get_spectral_level");
			Variant v = tab.get(k);
			if (key == "window_type") {
				try {
					o.window_type = Sound::get_window_type(v.to<String>());
				}
				catch (std::exception &e) {
					iso.raise(String::format("[Value error] get_spectral_level options: %s", e.what()), 0);
				}
			}
			else if (key == "preemphasis") { o.preemphasis = v.to<double>(); }
			else if (allow_window_size && key == "window_size") { o.window_size = v.to<double>(); }
			else {
				iso.raise(String::format("[Value error] get_spectral_level options: unknown key \"%s\". Supported "
				                         "keys: %s\"window_type\", \"preemphasis\".", key.data(),
				                         allow_window_size ? "\"window_size\", " : ""), 0);
			}
		}
		return o;
	};

	// Frame of `window_size` seconds centred on `time`, clipped to the file.
	auto spectral_level_at = [check_time](Sound &sound, intptr_t channel, double time, double frequency,
	                                      const SpectralLevelOpts &o) -> double {
		check_time(sound, time);
		if (!(o.window_size > 0)) {
			throw error("Invalid window size for spectral level: % s", o.window_size);
		}
		return sound.get_spectral_level((int) channel, time - o.window_size / 2, time + o.window_size / 2, frequency,
		                                o.window_type, o.preemphasis);
	};

	rt.add_function("get_spectral_level",
	                [parse_spectral_level_options, spectral_level_at](Isolate &iso, Sound &sound, intptr_t channel,
	                                                                  double time, double frequency) -> double {
		auto o = parse_spectral_level_options(iso, Table(), true);
		return guarded(iso, [&] { return spectral_level_at(sound, channel, time, frequency, o); });
	});
	rt.add_function("get_spectral_level",
	                [parse_spectral_level_options, spectral_level_at](Isolate &iso, Sound &sound, intptr_t channel,
	                                                                  double time, double frequency,
	                                                                  const Table &options) -> double {
		auto o = parse_spectral_level_options(iso, options, true);
		return guarded(iso, [&] { return spectral_level_at(sound, channel, time, frequency, o); });
	});
	rt.add_function("get_spectral_level",
	                [parse_spectral_level_options, check_window](Isolate &iso, Sound &sound, intptr_t channel,
	                                                             double t1, double t2, double frequency) -> double {
		auto o = parse_spectral_level_options(iso, Table(), false);
		return guarded(iso, [&] {
			check_window(sound, t1, t2);
			return sound.get_spectral_level((int) channel, t1, t2, frequency, o.window_type, o.preemphasis);
		});
	});
	rt.add_function("get_spectral_level",
	                [parse_spectral_level_options, check_window](Isolate &iso, Sound &sound, intptr_t channel,
	                                                             double t1, double t2, double frequency,
	                                                             const Table &options) -> double {
		auto o = parse_spectral_level_options(iso, options, false);
		return guarded(iso, [&] {
			check_window(sound, t1, t2);
			return sound.get_spectral_level((int) channel, t1, t2, frequency, o.window_type, o.preemphasis);
		});
	});

	// ── H1-H2 ───────────────────────────────────────────────────────────

	// Options of the H1-H2 functions. The pitch keys are those of get_pitch, the formant keys those of get_formants;
	// "periods" is the length of the analysis window in pitch periods and "time_step" (mean only) the spacing of the
	// frames. Missing keys fall back to the pitch and formant settings.
	auto parse_harmonic_options = [option_key](Isolate &iso, const Table &tab, const char *what, bool allow_time_step)
	        -> Sound::HarmonicSettings {
		auto o = Sound::default_harmonic_settings();
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, what);
			Variant v = tab.get(k);
			if (key == "method") {
				try {
					o.pitch_method = Sound::get_pitch_tracker(v.to<String>());
				}
				catch (std::exception &e) {
					iso.raise(String::format("[Value error] %s options: %s", what, e.what()), 0);
				}
			}
			else if (key == "min_pitch")   { o.min_pitch = v.to<double>(); }
			else if (key == "max_pitch")   { o.max_pitch = v.to<double>(); }
			else if (key == "threshold")   { o.voicing_threshold = v.to<double>(); }
			else if (key == "nyquist")     { o.max_formant = v.to<double>(); }
			else if (key == "window_size") { o.formant_window = v.to<double>(); }
			else if (key == "lpc_order")   { o.lpc_order = (int) v.to<double>(); }
			else if (key == "periods")     { o.periods = v.to<double>(); }
			else if (allow_time_step && key == "time_step") { o.time_step = v.to<double>(); }
			else {
				iso.raise(String::format(
				    "[Value error] %s options: unknown key \"%s\". Supported keys: \"method\", \"min_pitch\", "
				    "\"max_pitch\", \"threshold\", \"nyquist\", \"window_size\", \"lpc_order\", \"periods\"%s.",
				    what, key.data(), allow_time_step ? ", \"time_step\"" : ""), 0);
			}
		}
		return o;
	};

	// Pack HarmonicAmplitudes into a Table (NaN for undefined values, as in get_voice_report).
	auto pack_harmonics = [](const speech::HarmonicAmplitudes &h) -> Table {
		Table table;
		auto set = [&table](const char *k, Variant v) {
			table.set(Variant::make(String(k)), std::move(v));
		};
		set("f0",             Variant::make(h.f0));
		set("h1",             Variant::make(h.h1));
		set("h2",             Variant::make(h.h2));
		set("h1h2",           Variant::make(h.h1h2));
		set("h1_frequency",   Variant::make(h.h1_frequency));
		set("h2_frequency",   Variant::make(h.h2_frequency));
		set("f1",             Variant::make(h.f1));
		set("b1",             Variant::make(h.b1));
		set("f2",             Variant::make(h.f2));
		set("b2",             Variant::make(h.b2));
		set("h1_corrected",   Variant::make(h.h1_corrected));
		set("h2_corrected",   Variant::make(h.h2_corrected));
		set("h1h2_corrected", Variant::make(h.h1h2_corrected));
		set("voiced_frames",  Variant::make<int64_t>(h.voiced_frames));
		return table;
	};

	// Register `name` at a time point and `mean_name` over an interval, each with and without options, returning
	// `pick(HarmonicAmplitudes)`.
	auto add_harmonic_functions = [&rt, parse_harmonic_options](const char *name, const char *mean_name, auto pick) {
		rt.add_function(name, [parse_harmonic_options, pick, name](Isolate &iso, Sound &sound, intptr_t channel,
		                                                            double time) {
			auto o = parse_harmonic_options(iso, Table(), name, false);
			return guarded(iso, [&] { return pick(sound.get_harmonics((int) channel, time, o)); });
		});
		rt.add_function(name, [parse_harmonic_options, pick, name](Isolate &iso, Sound &sound, intptr_t channel,
		                                                            double time, const Table &options) {
			auto o = parse_harmonic_options(iso, options, name, false);
			return guarded(iso, [&] { return pick(sound.get_harmonics((int) channel, time, o)); });
		});
		rt.add_function(mean_name, [parse_harmonic_options, pick, mean_name](Isolate &iso, Sound &sound,
		                                                                      intptr_t channel, double t1, double t2) {
			auto o = parse_harmonic_options(iso, Table(), mean_name, true);
			return guarded(iso, [&] { return pick(sound.get_mean_harmonics((int) channel, t1, t2, o)); });
		});
		rt.add_function(mean_name, [parse_harmonic_options, pick, mean_name](Isolate &iso, Sound &sound,
		                                                                      intptr_t channel, double t1, double t2,
		                                                                      const Table &options) {
			auto o = parse_harmonic_options(iso, options, mean_name, true);
			return guarded(iso, [&] { return pick(sound.get_mean_harmonics((int) channel, t1, t2, o)); });
		});
	};

	add_harmonic_functions("get_h1h2", "get_mean_h1h2",
	                       [](const speech::HarmonicAmplitudes &h) -> double { return h.h1h2; });
	add_harmonic_functions("get_h1h2_corrected", "get_mean_h1h2_corrected",
	                       [](const speech::HarmonicAmplitudes &h) -> double { return h.h1h2_corrected; });
	add_harmonic_functions("get_harmonic_amplitudes", "get_mean_harmonic_amplitudes",
	                       [pack_harmonics](const speech::HarmonicAmplitudes &h) -> Table { return pack_harmonics(h); });

	// ── Frequency-scale conversions ─────────────────────────────────────

	rt.add_function("hertz_to_bark", [](double f) -> double { return speech::hertz_to_bark(f); });
	rt.add_function("hertz_to_bark", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double f) { return speech::hertz_to_bark(f); });
	});
	rt.add_function("bark_to_hertz", [](double z) -> double { return speech::bark_to_hertz(z); });
	rt.add_function("bark_to_hertz", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double z) { return speech::bark_to_hertz(z); });
	});
	rt.add_function("hertz_to_erb", [](double f) -> double { return speech::hertz_to_erb(f); });
	rt.add_function("hertz_to_erb", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double f) { return speech::hertz_to_erb(f); });
	});
	rt.add_function("erb_to_hertz", [](double e) -> double { return speech::erb_to_hertz(e); });
	rt.add_function("erb_to_hertz", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double e) { return speech::erb_to_hertz(e); });
	});
	rt.add_function("hertz_to_mel", [](double f) -> double { return speech::hertz_to_mel(f); });
	rt.add_function("hertz_to_mel", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double f) { return speech::hertz_to_mel(f); });
	});
	rt.add_function("mel_to_hertz", [](double m) -> double { return speech::mel_to_hertz(m); });
	rt.add_function("mel_to_hertz", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double m) { return speech::mel_to_hertz(m); });
	});
	rt.add_function("hertz_to_semitones", [](double f) -> double { return speech::hertz_to_semitones(f); });
	rt.add_function("hertz_to_semitones", [](double f, double ref) -> double { return speech::hertz_to_semitones(f, ref); });
	rt.add_function("hertz_to_semitones", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double f) { return speech::hertz_to_semitones(f); });
	});
	rt.add_function("hertz_to_semitones", [apply_fn](const NumArray &a, double ref) -> NumArray {
		return apply_fn(a, [ref](double f) { return speech::hertz_to_semitones(f, ref); });
	});
	rt.add_function("semitones_to_hertz", [](double st) -> double { return speech::semitones_to_hertz(st); });
	rt.add_function("semitones_to_hertz", [](double st, double ref) -> double { return speech::semitones_to_hertz(st, ref); });
	rt.add_function("semitones_to_hertz", [apply_fn](const NumArray &a) -> NumArray {
		return apply_fn(a, [](double st) { return speech::semitones_to_hertz(st); });
	});
	rt.add_function("semitones_to_hertz", [apply_fn](const NumArray &a, double ref) -> NumArray {
		return apply_fn(a, [ref](double st) { return speech::semitones_to_hertz(st, ref); });
	});

	// ── Format conversion ───────────────────────────────────────────────
	//
	// convert(sound, output_path, format)            -> keep source sample rate
	// convert(sound, output_path, format, samplerate)
	//
	// `format` is a case-insensitive string: "wav", "aiff", "flac", "ogg",
	// or "mp3" (the last requires a libsndfile build with MPEG support).
	// Channel count is preserved; sample-rate conversion uses r8brain.

	// convert(sound, format, out_path [, options]): the output path last, as in every function that writes a file;
	// option "sample_rate".
	rt.add_function("convert", [](Isolate &iso, Sound &sound, const String &format_str, const String &out_path) {
		guarded(iso, [&] {
			auto fmt = Sound::parse_format(format_str);
			SoundProcessingReport report;
			convert_sound(sound, out_path, fmt, /*target_sample_rate=*/0, &report);
			warn_if_clipped(iso, report, out_path);
			return 0;
		});
	});
	rt.add_function("convert",
	                [](Isolate &iso, Sound &sound, const String &format_str, const String &out_path, const Table &options) {
		double sr_d = 0;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			auto v = options.get(k);
			if (!k.is<String>() || k.to<String>() != "sample_rate")
				iso.raise(String("[Value error] convert options: the only key is \"sample_rate\""), 0);
			if (!v.is_number()) iso.raise(String("[Type error] convert: \"sample_rate\" must be a number"), 0);
			sr_d = v.to<double>();
		}
		guarded(iso, [&] {
			if (!(sr_d > 0) || sr_d != std::floor(sr_d)) {
				throw error("[Argument error] Sample rate must be a positive integer, got %", sr_d);
			}
			auto fmt = Sound::parse_format(format_str);
			SoundProcessingReport report;
			convert_sound(sound, out_path, fmt, (int) sr_d, &report);
			warn_if_clipped(iso, report, out_path);
			return 0;
		});
	});

	// ── Processing: sample rate, channels, filters, amplitude ───────────
	//
	// Each function writes a new file at `out_path` (format from its
	// extension) and returns it as a Sound, which is not added to the
	// project. See process_sound() in annotation_ops.hpp. If samples are
	// clipped, a warning is printed in the console.
	//
	//   resample(sound, rate, out_path)
	//   convert_to_mono(sound, out_path)            mean of the channels
	//   extract_channel(sound, channel, out_path)   one channel, from 1
	//   low_pass_filter(sound, cutoff, out_path [, options])
	//   high_pass_filter(sound, cutoff, out_path [, options])
	//   band_pass_filter(sound, f1, f2, out_path [, options])
	//   band_stop_filter(sound, f1, f2, out_path [, options])
	//   remove_dc_offset(sound, out_path)
	//   remove_hum(sound, frequency, out_path [, options])   option "max_frequency" (default 1000 Hz)
	//
	// The output path comes after the arguments of the operation and before the options, as in every function that
	// writes a file.
	//
	// Filter options: "transition" (width of the transition band in Hz;
	// default 100 Hz, narrowed to fit) and "attenuation" (in the stopband,
	// in dB; default 80).

	auto run_processing = [](Isolate &iso, Sound &sound, const String &out_path, const SoundProcessing &processing) -> Handle<Sound> {
		auto fmt = sound_format_from_path(out_path);
		SoundProcessingReport report;
		auto result = process_sound(sound, out_path, fmt, processing, &report);
		warn_if_clipped(iso, report, out_path);
		return result;
	};

	rt.add_function("resample", [run_processing](Isolate &iso, Sound &sound, double rate, const String &out_path) -> Handle<Sound> {
		return guarded(iso, [&] {
			if (!(rate > 0) || rate != std::floor(rate) || rate > 1e6) {
				throw error("[Argument error] Sample rate must be a positive integer, got %", rate);
			}
			SoundProcessing processing;
			processing.sample_rate = int(rate);
			return run_processing(iso, sound, out_path, processing);
		});
	});

	rt.add_function("convert_to_mono", [run_processing](Isolate &iso, Sound &sound, const String &out_path) -> Handle<Sound> {
		return guarded(iso, [&] {
			SoundProcessing processing;
			processing.channels = SoundProcessing::Channels::Average;
			return run_processing(iso, sound, out_path, processing);
		});
	});

	rt.add_function("extract_channel", [run_processing](Isolate &iso, Sound &sound, intptr_t channel, const String &out_path) -> Handle<Sound> {
		return guarded(iso, [&] {
			SoundProcessing processing;
			processing.channels = SoundProcessing::Channels::Select;
			processing.channel = int(std::clamp<intptr_t>(channel, -1, 1 << 20));
			return run_processing(iso, sound, out_path, processing);
		});
	});

	auto parse_filter_options = [option_key](Isolate &iso, const Table &tab, speech::FilterSpec &spec, const char *what) {
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, what);
			Variant v = tab.get(k);
			if      (key == "transition")  { spec.transition  = v.to<double>(); }
			else if (key == "attenuation") { spec.attenuation = v.to<double>(); }
			else {
				iso.raise(String::format("[Value error] %s options: unknown key \"%s\". "
				                         "Supported keys: \"transition\", \"attenuation\".", what, key.data()), 0);
			}
		}
	};

	auto add_filter_function = [&rt, run_processing, parse_filter_options](const char *name, speech::FilterType type) {
		const bool band = (type == speech::FilterType::BandPass || type == speech::FilterType::BandStop);
		auto filter = [run_processing, type](Isolate &iso, Sound &sound, const String &out_path, double f1, double f2,
		                                     const speech::FilterSpec &options) {
			speech::FilterSpec spec = options;
			spec.type = type;
			spec.f1 = f1;
			spec.f2 = f2;
			SoundProcessing processing;
			processing.filters.push_back(spec);
			return run_processing(iso, sound, out_path, processing);
		};

		if (band)
		{
			rt.add_function(name, [filter](Isolate &iso, Sound &sound, double f1, double f2, const String &out_path) -> Handle<Sound> {
				return guarded(iso, [&] { return filter(iso, sound, out_path, f1, f2, speech::FilterSpec()); });
			});
			rt.add_function(name, [filter, parse_filter_options, name](Isolate &iso, Sound &sound, double f1, double f2,
			                                                           const String &out_path, const Table &opts) -> Handle<Sound> {
				speech::FilterSpec options;
				parse_filter_options(iso, opts, options, name);
				return guarded(iso, [&] { return filter(iso, sound, out_path, f1, f2, options); });
			});
		}
		else
		{
			rt.add_function(name, [filter](Isolate &iso, Sound &sound, double cutoff, const String &out_path) -> Handle<Sound> {
				return guarded(iso, [&] { return filter(iso, sound, out_path, cutoff, 0, speech::FilterSpec()); });
			});
			rt.add_function(name, [filter, parse_filter_options, name](Isolate &iso, Sound &sound, double cutoff,
			                                                           const String &out_path, const Table &opts) -> Handle<Sound> {
				speech::FilterSpec options;
				parse_filter_options(iso, opts, options, name);
				return guarded(iso, [&] { return filter(iso, sound, out_path, cutoff, 0, options); });
			});
		}
	};

	add_filter_function("low_pass_filter", speech::FilterType::LowPass);
	add_filter_function("high_pass_filter", speech::FilterType::HighPass);
	add_filter_function("band_pass_filter", speech::FilterType::BandPass);
	add_filter_function("band_stop_filter", speech::FilterType::BandStop);

	// ── Restoration ─────────────────────────────────────────────────────

	rt.add_function("remove_dc_offset", [run_processing](Isolate &iso, Sound &sound, const String &out_path) -> Handle<Sound> {
		return guarded(iso, [&] {
			SoundProcessing processing;
			processing.remove_dc_offset = true;
			return run_processing(iso, sound, out_path, processing);
		});
	});

	auto remove_hum = [run_processing](Isolate &iso, Sound &sound, const speech::HumSpec &hum, const String &out_path) {
		return guarded(iso, [&] {
			SoundProcessing processing;
			processing.hum = hum;
			return run_processing(iso, sound, out_path, processing);
		});
	};

	rt.add_function("remove_hum", [remove_hum](Isolate &iso, Sound &sound, double frequency, const String &out_path) -> Handle<Sound> {
		speech::HumSpec hum;
		hum.frequency = frequency;
		return remove_hum(iso, sound, hum, out_path);
	});

	rt.add_function("remove_hum", [remove_hum, option_key](Isolate &iso, Sound &sound, double frequency, const String &out_path,
	                                                       const Table &opts) -> Handle<Sound> {
		speech::HumSpec hum;
		hum.frequency = frequency;
		List keys = opts.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			const String key = option_key(iso, k, "remove_hum");
			if (key == "max_frequency") { hum.max_frequency = opts.get(k).to<double>(); }
			else {
				iso.raise(String::format("[Value error] remove_hum options: unknown key \"%s\". "
				                         "Supported key: \"max_frequency\".", key.data()), 0);
			}
		}
		return remove_hum(iso, sound, hum, out_path);
	});

	// ── Amplitude ───────────────────────────────────────────────────────
	//
	//   change_level(sound, db, out_path)          multiply by 10^(db/20)
	//   scale_peak(sound, peak, out_path)          peak absolute value (1 = full scale)
	//   scale_intensity(sound, db, out_path)       intensity in dB, as in Praat

	auto add_gain_function = [&rt, run_processing](const char *name, GainSpec::Mode mode) {
		rt.add_function(name, [run_processing, mode](Isolate &iso, Sound &sound, double value, const String &out_path) -> Handle<Sound> {
			return guarded(iso, [&] {
				SoundProcessing processing;
				processing.gain.mode = mode;
				processing.gain.value = value;
				return run_processing(iso, sound, out_path, processing);
			});
		});
	};
	add_gain_function("change_level", GainSpec::Mode::Decibels);
	add_gain_function("scale_peak", GainSpec::Mode::Peak);
	add_gain_function("scale_intensity", GainSpec::Mode::Intensity);
}

double Sound::max_value() const
{
    return static_cast<double>(*std::max_element(m_data.begin(), m_data.end()));
}

double Sound::min_value() const
{
    return static_cast<double>(*std::min_element(m_data.begin(), m_data.end()));
}

const Array<float> &Sound::data() const
{
	return m_data;
}

Array<float> &Sound::data()
{
	return m_data;
}

double Sound::frame_to_time(intptr_t index) const
{
	return double(--index) / sample_rate();
}

intptr_t Sound::time_to_frame(double time) const
{
	auto s = (intptr_t) round(time * sample_rate()) + 1;
	return std::min<intptr_t>(s, m_handle.frames());
}

std::span<const float> Sound::channel_view(int n) const
{
	assert(n <= nchannel());
	auto start = m_data.data() + (n-1) * channel_size();

	return { start, start + channel_size() };
}

std::span<const float> Sound::channel_view(int n, intptr_t first_sample, intptr_t last_sample) const
{
    assert(n >= 1 && n <= m_nchannel);
    assert(first_sample >= 1 && last_sample <= m_nframes);
    auto base = m_data.data() + (n-1) * m_nframes;
    return { base + first_sample - 1, base + last_sample };
}

Array<double> Sound::get_channel(int n, intptr_t first_sample, intptr_t last_sample) const
{
    assert(first_sample >= 1 && first_sample <= m_nframes);
    assert(last_sample >= first_sample && last_sample <= m_nframes);

    if (n == 0)
    {
        return average_channels(first_sample, last_sample);
    }

    auto view = channel_view(n, first_sample, last_sample);
    Array<double> result;
    result.reserve(view.size());

    for (auto sample : view) {
        result.append(static_cast<double>(sample));
    }

    return result;
}

Array<double> Sound::average_channels(intptr_t first_frame, intptr_t last_frame) const
{
    if (last_frame < 0) last_frame = m_nframes;
    assert(first_frame >= 1);
    auto len = last_frame - first_frame + 1;
    Array<double> result(len, 0.0);

    for (intptr_t i = 0; i < len; i++)
    {
        double value = 0.0;
        for (intptr_t j = 0; j < m_nchannel; j++) {
            // first_frame is a 1-based frame number; the data matrix is 0-based.
            value += m_data(first_frame - 1 + i, j);
        }
        result[i] = value / m_nchannel;
    }

    return result;
}

double Sound::nearest_zero_crossing(int channel, double time) const
{
	const intptr_t n = m_nframes;
	if (n < 2) return std::nan("");

	// 0-based sample k is at time k / sample_rate.
	const double sr = sample_rate();
	std::span<const float> view;
	if (channel >= 1) view = channel_view(channel);
	auto sample = [&](intptr_t k) -> double {
		return (channel >= 1) ? double(view[k]) : get_sample(0, k + 1);
	};

	// Crossing time between samples k and k+1, or -1 if they have the same sign.
	auto crossing = [&](intptr_t k) -> double {
		double a = sample(k), b = sample(k + 1);
		if ((a < 0) == (b < 0)) return -1;
		double frac = (a == b) ? 0.0 : a / (a - b);
		return (double(k) + frac) / sr;
	};

	double best = std::nan("");
	double best_dist = std::numeric_limits<double>::infinity();
	auto consider = [&](intptr_t k) {
		double t = crossing(k);
		if (t < 0) return;
		double dist = std::abs(t - time);
		if (dist < best_dist) { best_dist = dist; best = t; }
	};

	// Walk outwards from the sample pair that contains `time`, checking one pair on each side per step, and stop
	// once every unchecked pair is farther away than the best crossing found so far.
	intptr_t k0 = std::clamp<intptr_t>(intptr_t(std::floor(time * sr)), 0, n - 2);
	for (intptr_t d = 0; ; d++)
	{
		intptr_t left = k0 - d, right = k0 + d;
		if (left < 0 && right > n - 2) break;
		// The nearest point of pair (left, left+1) is at least (k0 - left - 1) samples from `time`; same on the right.
		if ((double(d) - 1) / sr > best_dist) break;
		if (left >= 0) consider(left);
		if (d > 0 && right <= n - 2) consider(right);
	}

	return best;
}

double Sound::get_sample(int channel, intptr_t index) const
{
    assert(index >= 1 && index <= m_nframes);

    if (channel == 0)
    {
        double value = 0.0;
        for (intptr_t j = 0; j < m_nchannel; ++j) {
            // index is a 1-based frame number; the data matrix is 0-based.
            value += m_data(index - 1, j);
        }
        return value / m_nchannel;
    }

    return static_cast<double>(m_data(index - 1, channel - 1));
}

speech::PitchTracker Sound::get_pitch_tracker(const String &name)
{
	if (name == "harvest") {
		return speech::PitchTracker::Harvest;
	}
	else if (name == "rapt") {
		return speech::PitchTracker::Rapt;
	}
	else if (name == "reaper") {
		return speech::PitchTracker::Reaper;
	}
	else if (name == "swipe") {
		return speech::PitchTracker::Swipe;
	}
	else if (name == "praat") {
		return speech::PitchTracker::Praat;
	}

	throw error("Invalid pitch tracking method : %", name);
}


} // namespace phonometrica
