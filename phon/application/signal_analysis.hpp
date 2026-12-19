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
 * Purpose: Analysis parameters read from the settings (spectrogram, pitch, intensity) and the spectrogram kernel,     *
 *          shared by the signal views and by figures, so that both show the same analysis.                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_ANALYSIS_HPP
#define PHONOMETRICA_SIGNAL_ANALYSIS_HPP

#include <vector>
#include <phon/application/sound.hpp>
#include <phon/analysis/signal_processing.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica {

// Spectrogram settings (category "spectrogram").
struct SpectrogramParams
{
	double window_length = 0.005;      // duration of the analysis window (seconds)
	double max_freq = 5000;            // highest frequency shown (Hz), at most the Nyquist frequency
	double preemph_threshold = 50;     // pre-emphasis threshold (Hz)
	int dynamic_range = 70;            // dB
	speech::WindowType window_type = speech::WindowType::Gaussian;

	// Read from the settings; `nyquist` caps the frequency range. Throws if a setting is missing.
	static SpectrogramParams from_settings(double nyquist);

	bool operator==(const SpectrogramParams &) const = default;
};

// Computes spectrogram rasters. It keeps the analysis window and the audio buffer between calls, so that a view which
// recomputes its spectrogram at each scroll does not rebuild them every time.
class SpectrogramKernel
{
public:

	// A (w × h) matrix of dB values: rows are time columns, evenly spread over [start, start + duration], and columns
	// are frequencies from 0 to params.max_freq. Columns whose analysis window falls outside the sound are NaN.
	// min_dB and max_dB receive the extremes of the raster. `channel` is 0 for the average of all channels.
	Matrix<double> compute(const Sound &sound, int channel, const SpectrogramParams &params, int w, int h,
	                       double start, double duration, double &min_dB, double &max_dB);

	// The same analysis (window, pre-emphasis, power spectral density in dB) as data rather than pixels: one row per
	// time in `times`, the analysis window centred on it, and one column per FFT bin from 0 Hz to params.max_freq,
	// whose frequencies are put in `frequencies`. Rows whose window falls outside the sound are NaN. For
	// get_spectrogram() in scripts.
	Array<double> compute_frames(const Sound &sound, int channel, const SpectrogramParams &params,
	                             const std::vector<double> &times, std::vector<double> &frequencies);

private:

	Array<double> m_window;
	int m_nframe = 0;
	int m_nfft = 0;
	speech::WindowType m_window_type = speech::WindowType::Gaussian;
	double m_weight = 0; // sum of squared window values
	std::vector<double> m_audio;
};

// Pitch tracking settings (category "pitch_tracking").
struct PitchParams
{
	speech::PitchTracker algorithm = speech::PitchTracker::Praat;
	double min_pitch = 70;
	double max_pitch = 500;
	double time_step = 0.01;
	double voicing_threshold = 0.9;
	// Only used by the Praat tracker.
	double octave_jump_cost = 0.35;
	double voicing_cost = 0.14;
	double silence_threshold = 0.03;
	double octave_cost = 0.01;
	bool use_gaussian = false;

	// Read from the settings. Throws if a required setting is missing; the Praat-specific ones fall back to their
	// defaults.
	static PitchParams from_settings();

	// The options of the voice report and the glottal pulses, which always use Praat's tracker: the pitch range (Praat's
	// default range if it is not valid), and, if these settings are for Praat's tracker, its thresholds, costs and window
	// (Praat's defaults otherwise, since those of the other trackers mean something else). The time step stays that of
	// Praat's voice report (0.01 s), on whose frames the voice analyses are placed.
	speech::VoicePitchOptions voice_pitch_options() const;
};

// Pitch over samples [first_sample, last_sample] (1-based) of `channel` (0 = average of all channels): value k is at
// time (first_sample - 1) / sample_rate + k * time_step; values that are not finite or not positive are unvoiced.
// May be called from any thread: the third-party trackers, which were not written for threads, run one at a time.
std::vector<double> compute_pitch(const Sound &sound, int channel, intptr_t first_sample, intptr_t last_sample,
                                  const PitchParams &params);

// Intensity settings (category "intensity").
struct IntensityParams
{
	double min_dB = 50;
	double max_dB = 100;
	double time_step = 0;  // 0 = automatic
	double min_pitch = 75;

	// Time step actually used: the setting, or 0.8 / minimum pitch when it is 0 (automatic).
	double effective_time_step() const
	{
		return (time_step > 0) ? time_step : speech::default_intensity_time_step(min_pitch);
	}

	// Read from the settings. Throws if a setting is missing.
	static IntensityParams from_settings();
};

// Formant tracking settings (category "formants").
struct FormantTrackingParams
{
	int nformant = 4;
	double max_freq = 5500;        // ceiling of the analysis (Hz)
	double window_length = 0.025;  // seconds
	double time_step = 0.01;       // seconds
	int lpc_order = 10;

	// Read from the settings. Throws if a setting is missing.
	static FormantTrackingParams from_settings();
};

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_ANALYSIS_HPP
