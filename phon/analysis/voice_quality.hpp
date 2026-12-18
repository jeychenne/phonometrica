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
 * Created: 16/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: voice-quality kernel.                                                                                      *
 *                                                                                                                     *
 *   * Glottal-pulse detection via Praat-style Sound_Pitch_to_PointProcess_cc.                                          *
 *   * Jitter family: local (relative), local absolute, RAP, PPQ5, DDP.                                                *
 *   * Shimmer family: local (relative), local dB, APQ3, APQ5, APQ11.                                                  *
 *   * HNR derived from the Viterbi-chosen normalised autocorrelation strength of                                      *
 *     the Praat-style pitch tracker (Boersma 1993).                                                                   *
 *                                                                                                                     *
 * The pulses, jitter, shimmer and means are derived from Praat, by Paul Boersma (GNU GPL 3 or later): see the .cpp.   *
 * Defaults mirror Praat's "Voice report".                                                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_VOICE_QUALITY_HPP
#define PHONOMETRICA_VOICE_QUALITY_HPP

#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace phonometrica::speech {

// ── Filter options for jitter and shimmer measures ────────────────────
//
// Periods T_i = t_{i+1} - t_i computed from a sequence of glottal-closure
// instants (GCIs) are filtered before being entered into any jitter or
// shimmer aggregate, as in Praat. Defaults match Praat's "Voice report"
// with a 75-600 Hz pitch range. A floor equal to the ceiling (e.g. both 0)
// accepts every interval as a period.

struct PeriodFilter
{
	// Reject periods outside [period_floor, period_ceiling] seconds.
	// Praat's voice report uses 0.8 / ceiling and 1.25 / floor.
	double period_floor   = 0.8 / 600.0;
	double period_ceiling = 1.25 / 75.0;

	// Reject pair (T_i, T_{i+1}) when max/min > max_period_factor.
	double max_period_factor = 1.3;
};

struct AmplitudeFilter
{
	PeriodFilter period;
	// Reject pair (A_i, A_{i+1}) when max/min > max_amplitude_factor.
	double max_amplitude_factor = 1.6;
};


// ── Signal context ────────────────────────────────────────────────────
// What the voice-quality functions need to know about the recording that
// their samples are a stretch of, to give the values that Praat gives when
// it analyses the whole recording. The defaults are for samples that are the
// whole recording. Sound::compute_voice_report and Sound::get_glottal_pulses
// take care of all this.
struct SignalContext
{
	// References of the pitch tracker's silence threshold (largest deviation
	// from the mean, see get_pitch_praat) and of the pulse thresholds (largest
	// absolute sample) in the recording. 0 = those of the samples.
	double pitch_reference_peak = 0.0;
	double signal_peak = 0.0;

	// Is there more signal before and after the samples? The first pulse of a
	// voiced stretch is sought in its middle and the others follow from it, so
	// that the pulses of a stretch that is cut off can sit on other peaks than
	// those of the whole stretch, which changes shimmer a lot. If a voiced
	// stretch that the interval touches runs up to the edge of the samples and
	// there is more signal there, nothing is computed: the result only says
	// so (cut_at_start, cut_at_end), and the caller should pass more signal.
	bool more_before = false;
	bool more_after = false;
};


// ── Pitch tracker of the voice analyses ───────────────────────────────
// The settings of the Praat-style autocorrelation tracker (Boersma 1993) from
// which the glottal pulses, the voice report and HNR derive. The defaults are
// Praat's (To Pitch, and its voice report): 75-600 Hz, 0.01 s, Hanning window.
// f0_min and f0_max also bound the periods that jitter and shimmer accept
// (0.8 / f0_max to 1.25 / f0_min).
struct VoicePitchOptions
{
	double f0_min            = 75.0;
	double f0_max            = 600.0;
	double time_step         = 0.01;
	double voicing_threshold = 0.45;
	double silence_threshold = 0.03;
	double octave_cost       = 0.01;
	double octave_jump_cost  = 0.35;
	double voicing_cost      = 0.14;
	bool   use_gaussian      = false;

	bool operator==(const VoicePitchOptions &) const = default;
};


// ── Glottal-pulse detection (Praat-style) ─────────────────────────────
// The glottal pulses of [interval_start_s, interval_end_s], in seconds from
// the start of `samples`. The F0 contour is tracked with the Praat-style
// autocorrelation tracker (Boersma 1993); the pulses are then placed as
// Praat's Sound_Pitch_to_PointProcess_cc does: in each voiced stretch, the
// first pulse is the extremum nearest to its middle, and the others are
// found period by period, backwards and forwards, where the waveform is most
// similar to that of the previous pulse (cross-correlation over one period,
// with parabolic interpolation). They are the pulses that
// compute_voice_report uses.
// Throws on invalid input or invalid F0 range.
struct GlottalPulses
{
	std::vector<double> times;
	bool cut_at_start = false, cut_at_end = false;   // see SignalContext
};

GlottalPulses compute_glottal_pulses(std::span<const double> samples, double sample_rate, const VoicePitchOptions &opts,
                                     double interval_start_s, double interval_end_s, const SignalContext &context = {});


// ── Jitter family ─────────────────────────────────────────────────────
//
// All measures take a sequence of GCI times produced by
// `compute_glottal_pulses`. They apply the PeriodFilter before
// aggregating.
//
// Definitions follow Praat's PointProcess voice-quality routines:
//
//   jitter_local      : mean |T_{i+1} - T_i| / mean T_i
//                       (relative, multiply by 100 for "percent")
//   jitter_local_abs  : mean |T_{i+1} - T_i| in seconds
//   jitter_rap        : mean |T_i - mean(T_{i-1}, T_i, T_{i+1})| / mean T_i
//                       (3-point relative average perturbation)
//   jitter_ppq5       : 5-point version of rap
//   jitter_ddp        : difference-of-differences-of-periods.
//                       Exactly 3 × jitter_rap (the classic identity).
//
// Returns NaN if fewer than the minimum number of valid periods or
// windows is available for the measure.

double jitter_local    (std::span<const double> pulses, PeriodFilter f = {});
double jitter_local_abs(std::span<const double> pulses, PeriodFilter f = {});
double jitter_rap      (std::span<const double> pulses, PeriodFilter f = {});
double jitter_ppq5     (std::span<const double> pulses, PeriodFilter f = {});
double jitter_ddp      (std::span<const double> pulses, PeriodFilter f = {});


// ── Shimmer family ────────────────────────────────────────────────────
// Shimmer measures take both GCI times and the source samples, and follow
// Praat's AmplitudeTier routines. The amplitude at a pulse is the RMS in a
// Hann window extending 0.2 period on each side of it, and is only taken
// at pulses whose two adjacent periods are valid.
//   shimmer_local    : mean |A_{i+1} - A_i| / mean A_i
//   shimmer_local_db : mean |20 · log10(A_{i+1} / A_i)| in dB
//   shimmer_apq3     : 3-point amplitude perturbation quotient
//   shimmer_apq5     : 5-point amplitude perturbation quotient
//   shimmer_apq11    : 11-point amplitude perturbation quotient
// Filtering rejects pairs whose periods are out of range, or whose
// amplitude ratio exceeds max_amplitude_factor. Returns NaN if fewer
// than the minimum number of valid pairs or windows is available.

double shimmer_local   (std::span<const double> pulses,
                        std::span<const double> samples, double sample_rate,
                        AmplitudeFilter f = {});

double shimmer_local_db(std::span<const double> pulses,
                        std::span<const double> samples, double sample_rate,
                        AmplitudeFilter f = {});

double shimmer_apq3    (std::span<const double> pulses,
                        std::span<const double> samples, double sample_rate,
                        AmplitudeFilter f = {});

double shimmer_apq5    (std::span<const double> pulses,
                        std::span<const double> samples, double sample_rate,
                        AmplitudeFilter f = {});

double shimmer_apq11   (std::span<const double> pulses,
                        std::span<const double> samples, double sample_rate,
                        AmplitudeFilter f = {});


// ── HNR (Harmonics-to-Noise Ratio) ────────────────────────────────────
//
// HNR is derived from the per-frame normalised-autocorrelation peak r
// along the Viterbi path of the Praat-style pitch tracker (Boersma 1993):
//
//   HNR_dB(frame) = 10 · log10( r / (1 - r) )   for r in (0, 1)
//
// Frames whose chosen candidate is the unvoiced candidate are excluded
// (their HNR is NaN in the contour, and they do not contribute to the
// mean).

// Mean HNR across voiced frames, in dB. NaN if no voiced frames.
double hnr_mean_db(std::span<const double> samples, double sample_rate,
                   VoicePitchOptions opts = {});

// Per-frame HNR contour. NaN entries mark unvoiced frames. Frame i is
// centred at first_offset + i · step, as given by
// speech::get_pitch_frame_timing(PitchTracker::Praat, sample_rate,
// opts.f0_min, opts.time_step, opts.use_gaussian).
std::vector<double> hnr_contour(std::span<const double> samples, double sample_rate,
                                VoicePitchOptions opts = {});


// ── Aggregate voice report ────────────────────────────────────────────
//
// One-shot computation of the full voice-quality battery on a single
// channel of speech. The Praat-style pitch tracker is run once and its
// output (F0 contour + per-frame strengths) is shared across pulse
// derivation, jitter, shimmer, mean F0, voicing fraction, and HNR.
// Every measure inherits the same single voicing decision.
//
// All double fields are NaN when the underlying measure is undefined
// (typically not enough valid pulses or no voiced frames). num_pulses
// is always populated (it is the count of derived pulses from the
// Praat-style contour); the GUI and scripting bindings rely on a zero
// count to surface a single "no pulses found" message rather than ten
// NaNs.
//
// Field order is kept close to the layout of the GUI report so a
// scripting-side dump matches what the user sees in the output panel.

struct VoiceReport
{
	// Glottal pulses (Praat-derived from the F0 contour via
	// Sound_Pitch_to_PointProcess_cc). num_pulses counts pulses within
	// voiced runs; mean_period is the mean of consecutive in-range
	// periods (rejects periods that span an unvoiced gap, so partial
	// voicing still yields a meaningful value provided the contour
	// produces at least one pair of consecutive voiced frames within
	// the configured F0 range).
	intptr_t num_pulses     = 0;
	double   mean_period    = std::numeric_limits<double>::quiet_NaN();  // seconds

	// Fraction of voiced frames in the Praat-style pitch contour, from which the
	// pulses, mean F0 and HNR derive. Deliberately not 1 - Praat's "fraction of
	// locally unvoiced frames", which counts a frame as voiced if any of its
	// candidates is strong enough, even if the contour is unvoiced there: the
	// report must agree with its contour. In [0, 1]; NaN only when the pitch
	// tracker cannot produce any frames (e.g. the input is shorter than one
	// analysis window). 0 means the entire interval is voiceless; 1 means
	// fully voiced.
	double   voiced_frame_fraction = std::numeric_limits<double>::quiet_NaN();

	// Mean F0: the mean of the F0 contour over the interval, interpolated
	// between frames, unvoiced parts excluded (Praat's "Mean pitch"). NaN only
	// when no part of the interval is voiced. Will differ slightly from
	// 1/mean_period in general
	// (arithmetic vs harmonic mean over different sampling grids); both
	// values are reported so the user can choose which one to use.
	double   mean_f0        = std::numeric_limits<double>::quiet_NaN();  // Hz

	// Jitter family (all relative, except jitter_local_abs which is in seconds)
	double   jitter_local     = std::numeric_limits<double>::quiet_NaN();
	double   jitter_local_abs = std::numeric_limits<double>::quiet_NaN();
	double   jitter_rap       = std::numeric_limits<double>::quiet_NaN();
	double   jitter_ppq5      = std::numeric_limits<double>::quiet_NaN();
	double   jitter_ddp       = std::numeric_limits<double>::quiet_NaN();

	// Shimmer family (all relative, except shimmer_local_db which is in dB)
	double   shimmer_local    = std::numeric_limits<double>::quiet_NaN();
	double   shimmer_local_db = std::numeric_limits<double>::quiet_NaN();
	double   shimmer_apq3     = std::numeric_limits<double>::quiet_NaN();
	double   shimmer_apq5     = std::numeric_limits<double>::quiet_NaN();
	double   shimmer_apq11    = std::numeric_limits<double>::quiet_NaN();

	// Harmonics-to-noise ratio (dB): mean over the interval, as for mean_f0
	double   hnr              = std::numeric_limits<double>::quiet_NaN();

	// Not measures: if either is set, nothing was computed because more signal is needed (see SignalContext).
	bool     cut_at_start = false;
	bool     cut_at_end   = false;
};

// Compute the full voice report on `samples` (one channel). A single
// Praat-style pitch tracking pass drives everything: pulses are derived
// from the F0 contour, and jitter/shimmer/mean F0/voicing fraction/HNR
// all consume the same shared output. The single pass means there is no
// inconsistency between which intervals each measure considers voiced.
//
// `interval_start_s` and `interval_end_s` (in seconds, measured from the
// start of `samples`) restrict the reported measures to a sub-window of
// the input. The pitch tracker still runs on the full `samples` so it has
// adequate context for its voicing decisions — typically the caller has
// padded the buffer around a user-selected interval to escape the
// short-input edge-effect failure mode of autocorrelation tracking. Only
// pulses and frames whose time falls inside [interval_start_s,
// interval_end_s] are tallied; jitter/shimmer/mean-period are computed
// on the filtered pulse list, the voicing fraction over the filtered
// frame range, and mean F0 and HNR over the interpolated contours between
// the two times, as in Praat (the pulses just outside the window still
// count as neighbours when deciding whether an interval is a period).
// The default (interval_end_s < 0) skips cropping entirely — for callers
// that already pass the exact analysis window they want reported.
//
// `samples` is usually a stretch of a longer recording: see SignalContext.
VoiceReport compute_voice_report(std::span<const double> samples,
                                 double sample_rate,
                                 const VoicePitchOptions &opts = {},
                                 double interval_start_s = 0.0,
                                 double interval_end_s   = -1.0,
                                 const SignalContext &context = {});

} // namespace phonometrica::speech

#endif // PHONOMETRICA_VOICE_QUALITY_HPP
