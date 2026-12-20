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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: Sound file.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SOUND_HPP
#define PHONOMETRICA_SOUND_HPP

#if PHON_WINDOWS
#include <windows.h>
#define ENABLE_SNDFILE_WINDOWS_PROTOTYPES 1
#endif

#include <cmath>
#include <unordered_map>
#include <utility>
#include <sndfile.hh>
#include <phon/application/vfs.hpp>
#include <phon/third_party/rtaudio/RtAudio.h>
#include <phon/utils/matrix.hpp>
#include <phon/array.hpp>
#include <phon/utils/slice.hpp>
#include <phon/utils/signal.hpp>
#include <phon/analysis/signal_processing.hpp>
#include <phon/analysis/voice_quality.hpp>
#include <phon/analysis/harmonics.hpp>


namespace phonometrica {

struct PitchParams; // signal_analysis.hpp

class Runtime;
class Object;


class Sound final : public Document
{
public:

	String class_name() const override { return "Sound"; }

	enum class Format
	{
		WAV  = SF_FORMAT_WAV,
		AIFF = SF_FORMAT_AIFF,
		FLAC = SF_FORMAT_FLAC,
		OGG  = SF_FORMAT_OGG,
#ifdef SF_FORMAT_MPEG
		MP3  = SF_FORMAT_MPEG
#endif
	};

	// Map an output format to an extension (with leading dot), e.g. ".wav".
	static String extension_for(Format fmt);

	// Parse a format name ("wav", "mp3", …) into a Format. Case-insensitive.
	// Leading dots are stripped. Throws if the name is unknown or the build's
	// libsndfile lacks support for the requested format.
	static Format parse_format(const String &name);

	Sound(Directory *parent, String path);

	static void set_sound_formats();

	static const Array<String> &supported_sound_formats();

	static const Array<String> &common_sound_formats();

	static Array<String> supported_sound_format_names();

	static String rtaudio_version();

	static String libsndfile_version();

	static bool supports_format(const String &format);

	static speech::PitchTracker get_pitch_tracker(const String &name);

	double max_value() const;

	double min_value() const;

    const Array<float> &data() const;

    Array<float> &data();

    SndfileHandle handle() const;

    // Convert this sound to `path` in `fmt`, optionally resampling. Pass
    // sample_rate <= 0 (or equal to the source rate) to skip resampling.
    // Channel count is preserved. Delegates to the free function in
    // annotation_ops.hpp; the method is kept for back-compat with older
    // callers and for symmetry with extract_sound_slice/concatenate_sounds.
    void convert(const String &path, int sample_rate, Format fmt);

    // Seconds of signal tracked on each side of a point by get_pitch().
    static constexpr double default_pitch_context = 0.2;

    // F0 (Hz) at `time`, or 0 if the sound is unvoiced there. The pitch is tracked over `context` seconds on each side
    // of `time` (clipped to the file), with a frame centred on `time`, so that the voicing decision and the choice
    // between candidates take the neighbouring frames into account. With Praat's tracker, the silence threshold is
    // relative to the loudest point of the whole channel, as when Praat analyses the whole recording. Near the edges of
    // the file, where no frame can be centred on `time`, the value follows Praat's rule for reading a contour between
    // two frames (see get_pitch_contour_value).
    double get_pitch(int channel, speech::PitchTracker method, double time, double min_pitch, double max_pitch, double threshold,
                     double octave_jump_cost = 0.35, double voicing_cost = 0.14, double silence_threshold = 0.03, double octave_cost = 0.01,
                     bool use_gaussian = false, double context = default_pitch_context);

    // Same, with all the pitch settings (PitchParams::from_settings()), so that the value is on the displayed contour.
    double get_pitch(int channel, double time, const PitchParams &params);

    // Largest absolute deviation from the mean of a channel (0 = average of the channels): the reference of the pitch
    // tracker's silence threshold. Computed once per channel.
    double pitch_reference_peak(int channel) const;

    // Largest absolute sample of a channel (0 = average of the channels), the reference of the glottal-pulse
    // thresholds (as in Praat's To PointProcess (cc)). Computed once per channel.
    double absolute_peak(int channel) const;

	// Pitch contour of [t1, t2] (clipped to the file), tracked over the whole stretch at once. Value k (0 = unvoiced) is
	// at first_time + k * time_step, the centre of the tracker's frame k; time_step is the step as the tracker applies
	// it. Empty if the stretch is shorter than one analysis window. With Praat's tracker, the silence threshold is
	// relative to the loudest point of the whole channel (see pitch_reference_peak).
	struct PitchContour
	{
		double first_time = 0;
		double time_step = 0;
		std::vector<double> values;
	};
	PitchContour get_pitch_contour(int channel, speech::PitchTracker method, double t1, double t2, double min_pitch,
	                               double max_pitch, double threshold, double octave_jump_cost, double voicing_cost,
	                               double silence_threshold, double octave_cost, double time_step, bool use_gaussian);

	// Value of a contour at `time`, following Praat's rule (Sampled_getValueAtX with linear interpolation): 0 (unvoiced)
	// if the nearer frame is unvoiced or does not exist, the nearer frame's value if the farther one is unvoiced or does
	// not exist, the linear interpolation of the two otherwise.
	static double get_pitch_contour_value(const PitchContour &contour, double time);

	double get_mean_pitch(int channel, speech::PitchTracker method, double t1, double t2, double min_pitch, double max_pitch, double threshold,
	                      double octave_jump_cost = 0.35, double voicing_cost = 0.14, double silence_threshold = 0.03, double octave_cost = 0.01,
	                      double time_step = 0.01, bool use_gaussian = false);

	// Same, with all the pitch settings.
	double get_mean_pitch(int channel, double t1, double t2, const PitchParams &params);

	// Intensity follows Praat's Sound: To Intensity (see speech::get_intensity). min_pitch sets the window: 6.4 /
	// min_pitch long, with an effective duration of 3.2 / min_pitch. Lower values give smoother contours. The window
	// is clipped at the edges of the file.

	// Intensity (dB) of the frame centred on `time`.
	double get_intensity(int channel, double time, double min_pitch);

	// Mean intensity (dB) over [t1, t2], averaged in energy as Praat's default does: frames are taken every
	// time_step seconds (0 = 0.8 / min_pitch) on a grid anchored at time 0, and the mean is taken over their power,
	// not their dB values. If no frame falls in [t1, t2], returns the intensity at the midpoint.
	double get_mean_intensity(int channel, double t1, double t2, double min_pitch, double time_step = 0);

	// Intensity contour covering [from, to]. Frames are centred on multiples of the time step (0 = 0.8 / min_pitch),
	// starting at time 0, so that scrolling does not move them, and frame k is at first_time + k * time_step.
	struct IntensityContour
	{
		double first_time = 0;
		double time_step = 0;
		std::vector<double> values;
	};
	IntensityContour get_intensity_contour(int channel, double from, double to, double min_pitch, double time_step = 0);

	// The minimum pitch of the intensity settings (75 Hz by default, as in Praat's sound editor).
	static double default_intensity_min_pitch();

	Array<double> get_formants(int channel, double time, int nformant, double nyquist_frequency, double window_size, int lpc_order);

	Array<double> get_formants(int channel, const Array<double> &times, int nformant, double nyquist_frequency, double window_size, int lpc_order);

	// Burg formant analysis of several frames at once, organised like Praat's "To Formant (burg)": the span covering
	// all the frames is resampled to 2 * `ceiling` and pre-emphasised (from 50 Hz) once, then each frame is analysed
	// with a Gaussian window of physical length 2 * `window_size` and LPC order `lpc_order`. For each time, returns
	// every formant found between 50 Hz and `ceiling` - 50 Hz as (frequency, bandwidth) pairs in ascending frequency.
	// Samples outside the file are taken as silence.
	std::vector<std::vector<std::pair<double,double>>>
	get_formant_frames(int channel, const std::vector<double> &times, double ceiling, double window_size, int lpc_order);

	// Window function from its name, as in the spectrogram settings ("Gaussian", "Hann", "Hamming", "Blackman",
	// "Bartlett", "Kaiser", "Rectangular"). Case-insensitive; throws on an unknown name.
	static speech::WindowType get_window_type(const String &name);

	// Spectral level (dB) at `frequency` Hz of the frame [t1, t2], clipped to the file: the frame is pre-emphasised
	// from `preemphasis` Hz (0 = none), windowed with `window_type` over its whole length, and its power spectral
	// density is evaluated exactly at `frequency` (see speech::spectral_density_db). This is the analysis of the FFT
	// spectrum view, so the value lies on the curve it draws.
	double get_spectral_level(int channel, double t1, double t2, double frequency, speech::WindowType window_type,
	                          double preemphasis);

	// The window type and pre-emphasis of the spectrogram settings, which the FFT spectrum view also uses.
	static void default_spectral_level_settings(speech::WindowType &window_type, double &preemphasis);

	// Parameters of the H1-H2 measurements: the pitch tracker gives f0, the formant tracker F1 and F2 (with their
	// bandwidths) for the correction, and H1 and H2 are measured in a Hann window of `periods` pitch periods.
	struct HarmonicSettings
	{
		speech::PitchTracker pitch_method = speech::PitchTracker::Praat;
		double min_pitch = 75;
		double max_pitch = 600;
		double voicing_threshold = 0.45;
		// Only used by the Praat tracker.
		double octave_jump_cost = 0.35;
		double voicing_cost = 0.14;
		double silence_threshold = 0.03;
		double octave_cost = 0.01;
		bool use_gaussian = false;
		double max_formant = 5500;       // the formant tracker's ceiling (Hz), its "max_frequency" setting
		double formant_window = 0.025;   // the formant tracker's window size (s)
		int lpc_order = 10;
		double periods = 4;              // length of the analysis window, in pitch periods
		double time_step = 0.01;         // spacing of the frames averaged by get_mean_harmonics (s)
	};

	// Settings of the pitch and formant trackers (time_step is the pitch tracker's).
	static HarmonicSettings default_harmonic_settings();

	// H1, H2 and H1-H2, raw and corrected for F1 and F2 (H1*, H2*, H1*-H2*), at `time`. Everything is NaN if the
	// frame is unvoiced, and the corrected values are NaN if the formants cannot be measured. Throws if the analysis
	// window does not fit in the file.
	speech::HarmonicAmplitudes get_harmonics(int channel, double time, const HarmonicSettings &settings);

	// The raw part of get_harmonics (f0, H1, H2, H1-H2), without the formant correction.
	speech::HarmonicAmplitudes get_raw_harmonics(int channel, double time, const HarmonicSettings &settings);

	// Mean of get_harmonics over frames every settings.time_step seconds from t1 to t2, keeping only the voiced frames
	// whose analysis window lies inside [t1, t2] (if none does, the midpoint of the interval is measured). The
	// formants of all the frames are measured in one pass (get_formant_frames), which is much faster than frame by
	// frame. Reads no settings, so it can run on several threads at once.
	speech::HarmonicAmplitudes get_mean_harmonics(int channel, double t1, double t2, const HarmonicSettings &settings);

	// Compute the full voice-quality battery (jitter, shimmer, HNR, pulse
	// summary) over the half-open time interval [t1, t2). When channel == 0,
	// the per-frame mean across channels is analysed (the "average" view).
	// The options are those of the pitch tracker (Praat's); f0_min and f0_max
	// also bound the period filter. The defaults are Praat's voice report's.
	speech::VoiceReport compute_voice_report(int channel, double t1, double t2,
	                                         const speech::VoicePitchOptions &opts);
	speech::VoiceReport compute_voice_report(int channel, double t1, double t2,
	                                         double f0_min = 75.0, double f0_max = 600.0);

	// The options of the pitch tracker with which the program runs the voice report and shows the glottal pulses, from
	// the pitch settings, so that they agree with the pitch contour on display: the pitch range, and, if the settings use
	// Praat's tracker, its thresholds, costs and window. The time step stays 0.01 s, the step of Praat's voice report
	// on whose frames the analyses are placed. Praat's defaults where the settings are not valid.
	static speech::VoicePitchOptions default_voice_pitch_options();

	// Times of the glottal pulses in [t1, t2] (clipped to the file), in a channel (0 = average of the channels): those that
	// compute_voice_report uses, wherever the interval starts and ends. The sound must be open.
	std::vector<double> get_glottal_pulses(int channel, double t1, double t2,
	                                       const speech::VoicePitchOptions &opts) const;
	std::vector<double> get_glottal_pulses(int channel, double t1, double t2, double f0_min = 75.0,
	                                       double f0_max = 600.0) const;

	static void initialize(Runtime &rt);

	Array<double> get_channel(int n, intptr_t first_sample, intptr_t last_sample) const;

    double duration() const { return m_duration; }

    int sample_rate() const { return m_sample_rate; }

    intptr_t nframes() const { return m_nframes; }

    int nchannel() const { return m_nchannel; }

    intptr_t channel_size() const { return m_nframes; }

    intptr_t size() const { return m_nframes * m_nchannel; }

    bool is_mono() const { return m_nchannel == 1; }

	double frame_to_time(intptr_t index) const;

	intptr_t time_to_frame(double time) const;

	double get_sample(int channel, intptr_t index) const;

	// Time (s) of the zero crossing nearest to `time` in the given channel (1-based; 0 = average of all channels),
	// or NaN if the signal never crosses zero (e.g. digital silence). A crossing lies between two consecutive samples
	// of opposite sign (zero counts as positive) and its time is interpolated linearly between them, as in Praat.
	double nearest_zero_crossing(int channel, double time) const;



    std::span<const float> channel_view(int n) const;

    std::span<const float> channel_view(int n, intptr_t first_sample, intptr_t last_sample) const;

	// Progress while a file is read from disk, for the GUI. Not emitted by open_quietly().
	static Signal<const String&, const String&, int> start_loading;

	static Signal<int> update_loading;

	// Like open(), but without emitting start_loading and update_loading: for the threads that load several sounds at
	// once (see Query::load_sounds), which must not reach the GUI. Different sounds can be opened from different threads.
	void open_quietly();

private:

	void load() override;

	void write() override;

	Array<double> average_channels(intptr_t first_frame = 1, intptr_t last_frame = -1) const;

	static Array<String> the_supported_sound_formats, the_common_sound_formats;

    Array<float> m_data;

    mutable SndfileHandle m_handle;

    // Reference peak of the pitch tracker, per channel (see pitch_reference_peak).
    // Per channel: largest deviation from the mean, largest absolute sample.
    mutable std::unordered_map<int, std::pair<double, double>> m_pitch_peaks;

    std::pair<double, double> channel_peaks(int channel) const;

    template<class Analysis>
    auto analyse_voiced_stretches(int channel, double t1, double t2, const speech::VoicePitchOptions &opts,
                                  Analysis &&analyse) const;

    // Cached metadata:
    int m_sample_rate = 0;
    int m_nchannel = 0;
    intptr_t m_nframes = 0;
    double m_duration = 0.0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SOUND_HPP
