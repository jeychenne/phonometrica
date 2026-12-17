/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * Portions of this file are derived from Praat's Pitch_to_PointProcess.cpp, Sampled.cpp, PointProcess.cpp,            *
 * VoiceAnalysis.cpp and AmplitudeTier.cpp: glottal pulses (To PointProcess (cc)), periods, jitter, amplitudes,        *
 * shimmer, and the averaging of F0 and HNR, as in Praat's voice report.                                               *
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
 * Created: 16/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <vector>
#include <phon/array.hpp>
#include <phon/error.hpp>
#include <phon/analysis/voice_quality.hpp>
#include <phon/analysis/signal_processing.hpp>

namespace phonometrica::speech {

namespace {

constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

// The glottal pulses, periods, jitter, amplitudes, shimmer and mean F0 and HNR below are ported from Praat
// (https://www.praat.org), by Paul Boersma, distributed under the GNU General Public License, version 3 or later:
//   - Sound_Pitch_to_PointProcess_cc, Sound_findExtremum, findExtremum_3, Sound_findMaximumCorrelation and
//     Pitch_getVoicedIntervalAfter (fon/Pitch_to_PointProcess.cpp), Sampled_getValueAtX (fon/Sampled.cpp);
//   - PointProcess_getWindowPoints, PointProcess_isPeriod and PointProcess_getMeanPeriod (fon/PointProcess.cpp),
//     PointProcess_getJitter_* and the period limits of the voice report (fon/VoiceAnalysis.cpp);
//   - Sound_getHannWindowedRms, PointProcess_Sound_to_AmplitudeTier_period and AmplitudeTier_getShimmer_*
//     (fon/AmplitudeTier.cpp);
//   - Sampled_getMean, with interpolation (fon/Sampled.cpp), which Pitch_getMean and Pitch_getMeanStrength use.
// With them, Phonometrica's voice report agrees with Praat's. Times are in seconds from the first sample, which is at
// time 0 (Praat puts it at half a sample, which shifts every time by the same amount).


// ── Pitch contour, as Praat's Pitch reads it ──────────────────────────

// Frame i (0-based) of the tracker's contour is centred at first + i · step (see get_pitch_frame_timing).
struct FrameGrid
{
	double first;
	double step;

	double time(intptr_t i) const { return first + static_cast<double>(i) * step; }
};

inline FrameGrid pitch_frame_grid(double sample_rate, const HnrOptions &o)
{
	auto timing = get_pitch_frame_timing(PitchTracker::Praat, sample_rate, o.f0_min, o.time_step, o.use_gaussian);
	return { timing.first_offset, timing.step };
}

// Sampled_getMean, with interpolation: the mean from lo to hi of the curve that joins the values of the frames, NaN if it
// is defined nowhere there. The curve is undefined where the nearer frame is (NaN) and flat up to half a step from a frame
// whose neighbour is undefined or does not exist. The frames inside the interval count for a whole step, those at its two
// ends for the part of the step that it covers.
double mean_over(const std::vector<double> &values, const FrameGrid &grid, double lo, double hi)
{
	const auto n = static_cast<intptr_t>(values.size());
	if (n == 0 || !(hi > lo)) return NaN;
	auto value = [&](intptr_t i) { return (i >= 0 && i < n) ? values[size_t(i)] : NaN; };
	auto defined = [](double x) { return !std::isnan(x); };

	// The interval in steps from the first frame: frame i is at i. The curve extends half a step beyond the end frames.
	const double a = (lo - grid.first) / grid.step, b = (hi - grid.first) / grid.step;
	const intptr_t first = std::max<intptr_t>(static_cast<intptr_t>(std::ceil(a)), 0);
	const intptr_t last = std::min<intptr_t>(static_cast<intptr_t>(std::floor(b)), n - 1);
	double sum = 0.0, range = 0.0;

	if (first <= last)
	{
		for (intptr_t i = first; i <= last; ++i) {
			if (defined(value(i))) {
				range += 1.0;
				sum += value(i);
			}
		}
		// Each end frame was counted for half a step beyond it: replace it with the `phase` steps that the interval covers
		// between the end frame and its neighbour outside.
		auto correct_end = [&](double inside, double outside, double phase) {
			if (defined(inside)) {
				range -= 0.5;
				sum -= 0.5 * inside;
				if (defined(outside)) {
					range += phase;
					sum += phase * (inside + 0.5 * phase * (outside - inside));
				}
				else {
					phase = std::min(phase, 0.5);
					range += phase;
					sum += phase * inside;
				}
			}
			else if (defined(outside) && phase > 0.5) {
				range += phase - 0.5;
				sum += (phase - 0.5) * outside;
			}
		};
		if (a > -0.5) correct_end(value(first), value(first - 1), static_cast<double>(first) - a);
		if (b < static_cast<double>(n) - 0.5) correct_end(value(last), value(last + 1), b - static_cast<double>(last));
	}
	else if (first == last + 1)
	{
		// The interval lies between two frames.
		const double left = value(last), right = value(first);
		double p1 = a - static_cast<double>(last), p2 = b - static_cast<double>(last);
		if (defined(left) && defined(right)) {
			range = p2 - p1;
			sum = range * (left + 0.5 * (p1 + p2) * (right - left));
		}
		else if (defined(left) && p1 < 0.5) {
			range = std::min(p2, 0.5) - p1;
			sum = range * left;
		}
		else if (defined(right) && p2 > 0.5) {
			range = p2 - std::max(p1, 0.5);
			sum = range * right;
		}
	}

	return range > 0.0 ? sum / range : NaN;
}

struct Contour
{
	const std::vector<double> &f0;   // 0 = unvoiced
	FrameGrid grid;
	double xmin, xmax;               // time domain (that of the sound)

	intptr_t size() const { return static_cast<intptr_t>(f0.size()); }
	bool voiced(intptr_t i) const { return f0[size_t(i)] > 0.0; }

	// Pitch_getValueAtTime (linear), after Sampled_getValueAtX: NaN if the nearer frame is unvoiced or does not exist,
	// the nearer frame's value if the farther one is unvoiced or does not exist, the interpolation otherwise.
	double value(double t) const
	{
		if (!(t >= xmin && t <= xmax)) return NaN;
		const double ireal = (t - grid.first) / grid.step;
		const auto ileft = static_cast<intptr_t>(std::floor(ireal));
		double phase = ireal - static_cast<double>(ileft);
		intptr_t inear = ileft, ifar = ileft + 1;
		if (phase >= 0.5) {
			inear = ileft + 1;
			ifar = ileft;
			phase = 1.0 - phase;
		}
		if (inear < 0 || inear >= size() || !voiced(inear)) return NaN;
		const double fnear = f0[size_t(inear)];
		if (ifar < 0 || ifar >= size() || !voiced(ifar)) return fnear;
		return fnear + phase * (f0[size_t(ifar)] - fnear);
	}

	// Pitch_getVoicedIntervalAfter: the first voiced stretch whose frames start at or after `after`.
	bool voiced_interval_after(double after, double &tleft, double &tright) const
	{
		auto ileft = static_cast<intptr_t>(std::ceil((after - grid.first) / grid.step));
		if (ileft >= size()) return false;
		if (ileft < 0) ileft = 0;
		while (ileft < size() && !voiced(ileft)) ++ileft;
		if (ileft >= size()) return false;
		intptr_t iright = ileft;
		while (iright < size() && voiced(iright)) ++iright;
		--iright;
		tleft = grid.time(ileft) - 0.5 * grid.step;   // the whole frame is considered voiced
		tright = grid.time(iright) + 0.5 * grid.step;
		if (tleft >= xmax - 0.5 * grid.step) return false;
		tleft = std::max(tleft, xmin);
		tright = std::min(tright, xmax);
		return true;
	}
};


// ── Glottal pulses (Sound_Pitch_to_PointProcess_cc) ───────────────────

// findExtremum_3: position (1-based, within the n samples from `first`) of the extremum with the larger absolute value,
// refined by parabolic interpolation; 0 if there are no samples.
double find_extremum_3(std::span<const double> x, intptr_t first, intptr_t n)
{
	if (n <= 0) return 0.0;
	if (n == 1) return 1.0;
	const double *c = x.data() + first - 1;   // c[1] .. c[n]
	if (n == 2) {
		const double xleft = std::abs(c[1]), xright = std::abs(c[2]);
		return xleft > xright ? 1.0 : xleft < xright ? 2.0 : 1.5;
	}
	intptr_t imin = 1, imax = 1;
	double minimum = c[1], maximum = c[1];
	for (intptr_t i = 2; i <= n; ++i) {
		if (c[i] < minimum) { minimum = c[i]; imin = i; }
		if (c[i] > maximum) { maximum = c[i]; imax = i; }
	}
	if (minimum == maximum) return 0.5 * (static_cast<double>(n) + 1.0);
	const intptr_t iextr = std::abs(minimum) > std::abs(maximum) ? imin : imax;
	if (iextr == 1) return 1.0;
	if (iextr == n) return static_cast<double>(n);
	const double mid = c[iextr], left = c[iextr - 1], right = c[iextr + 1];
	return static_cast<double>(iextr) + 0.5 * (right - left) / (2 * mid - left - right);
}

// Sound_findExtremum (maxima and minima).
double find_extremum(std::span<const double> x, double fs, double tmin, double tmax)
{
	const auto nx = static_cast<intptr_t>(x.size());
	const intptr_t imin = std::max<intptr_t>(0, static_cast<intptr_t>(std::floor(tmin * fs)));
	const intptr_t imax = std::min<intptr_t>(static_cast<intptr_t>(std::ceil(tmax * fs)), nx - 1);
	const double iext = find_extremum_3(x, imin, imax - imin + 1);
	if (iext != 0.0) return (static_cast<double>(imin) + iext - 1.0) / fs;
	return 0.5 * (tmin + tmax);
}

// Sound_findMaximumCorrelation: the time between tmin2 and tmax2 where the signal is most similar to the signal at t1
// (windows of `window` seconds). Returns the correlation (-1 if no maximum was found), the time in `tout` and the
// largest absolute sample of the best window in `peak`.
double find_maximum_correlation(std::span<const double> x, double fs, double t1, double window, double tmin2,
                                double tmax2, double &tout, double &peak)
{
	const auto nx = static_cast<intptr_t>(x.size());
	const double half = 0.5 * window;
	auto nearest = [fs](double t) { return static_cast<intptr_t>(std::floor(t * fs + 0.5)); };
	const intptr_t ileft1 = nearest(t1 - half), iright1 = nearest(t1 + half);
	const auto ileft2min = static_cast<intptr_t>(std::floor((tmin2 - half) * fs));
	const auto ileft2max = static_cast<intptr_t>(std::ceil((tmax2 - half) * fs));
	double best = -1.0, r1_best = NaN, r3_best = NaN, ir = NaN;
	double r1 = 0.0, r2 = 0.0, r3 = 0.0;
	peak = 0.0;
	for (intptr_t ileft2 = ileft2min; ileft2 <= ileft2max; ++ileft2)
	{
		long double norm1 = 0.0, norm2 = 0.0, product = 0.0;
		double local_peak = 0.0;
		for (intptr_t i1 = ileft1, i2 = ileft2; i1 <= iright1; ++i1, ++i2)
		{
			if (i1 < 0 || i1 >= nx || i2 < 0 || i2 >= nx) continue;
			const double a1 = x[size_t(i1)], a2 = x[size_t(i2)];
			norm1 += a1 * a1;
			norm2 += a2 * a2;
			product += a1 * a2;
			local_peak = std::max(local_peak, std::abs(a2));
		}
		r1 = r2;
		r2 = r3;
		r3 = (norm1 == 0.0 || norm2 == 0.0) ? 0.0 : static_cast<double>(product / std::sqrt(norm1 * norm2));
		if (r2 > best && r2 >= r1 && r2 >= r3) {
			r1_best = r1;
			best = r2;
			r3_best = r3;
			ir = static_cast<double>(ileft2 - 1);
			peak = local_peak;
		}
	}
	if (best > -1.0)
	{
		double height = NaN;
		const double d2r = (best - r1_best) + (best - r3_best);
		if (d2r != 0.0) {
			const double dr = 0.5 * (r3_best - r1_best);
			height = best + 0.5 * dr * dr / d2r;
			ir += dr / d2r;
		}
		const double peak_time = t1 + (ir - static_cast<double>(ileft1)) / fs;
		if (peak_time >= tmin2 && peak_time <= tmax2) {
			tout = peak_time;
			if (!std::isnan(height)) best = height;
		}
		else {
			// Fall back on the expected position: the geometric mean of the distances to the ends of the range.
			const double middle = std::sqrt((tmin2 - t1) * (tmax2 - t1));
			tout = (tmin2 < t1) ? t1 - middle : t1 + middle;
			if (r3 > best) best = r3;
		}
	}
	return best;
}

// Sound_Pitch_to_PointProcess_cc: for each voiced stretch of the contour, the first pulse is the extremum nearest to
// its middle; the others are found period by period, backwards then forwards, where the waveform is most similar to
// that of the previous pulse.
std::vector<double> pulses_cc(std::span<const double> x, double fs, const Contour &pitch, double global_peak)
{
	std::vector<double> points;
	double t = pitch.xmin;
	double added_right = -1e308;
	double tleft, tright;
	while (pitch.voiced_interval_after(t, tleft, tright))
	{
		const double tmiddle = 0.5 * (tleft + tright);
		const double f0middle = pitch.value(tmiddle);
		if (std::isnan(f0middle)) {
			t = tright;
			continue;
		}
		double tmax = find_extremum(x, fs, tmiddle - 0.5 / f0middle, tmiddle + 0.5 / f0middle);
		points.push_back(tmax);
		const double tsave = tmax;

		for (;;)
		{
			const double f0 = pitch.value(tmax);
			if (std::isnan(f0)) break;
			double peak;
			const double correlation = find_maximum_correlation(x, fs, tmax, 1.0 / f0, tmax - 1.25 / f0,
			                                                    tmax - 0.8 / f0, tmax, peak);
			if (correlation == -1.0) tmax -= 1.0 / f0;   // this one period will drop out
			if (tmax < tleft) {
				if (correlation > 0.7 && peak > 0.023333 * global_peak && tmax - added_right > 0.8 / f0)
					points.push_back(tmax);
				break;
			}
			if (correlation > 0.3 && (peak == 0.0 || peak > 0.01 * global_peak)) {
				if (tmax - added_right > 0.8 / f0)   // do not fill in a short originally unvoiced interval twice
					points.push_back(tmax);
			}
		}

		tmax = tsave;
		for (;;)
		{
			const double f0 = pitch.value(tmax);
			if (std::isnan(f0)) break;
			double peak;
			const double correlation = find_maximum_correlation(x, fs, tmax, 1.0 / f0, tmax + 0.8 / f0,
			                                                    tmax + 1.25 / f0, tmax, peak);
			if (correlation == -1.0) tmax += 1.0 / f0;
			if (tmax > tright) {
				if (correlation > 0.7 && peak > 0.023333 * global_peak) {
					points.push_back(tmax);
					added_right = tmax;
				}
				break;
			}
			if (correlation > 0.3 && (peak == 0.0 || peak > 0.01 * global_peak)) {
				points.push_back(tmax);
				added_right = tmax;
			}
		}
		t = tright;
	}
	// A PointProcess keeps its points sorted, without duplicates.
	std::sort(points.begin(), points.end());
	points.erase(std::unique(points.begin(), points.end()), points.end());
	return points;
}

double absolute_peak(std::span<const double> x)
{
	double peak = 0.0;
	for (double v : x) peak = std::max(peak, std::abs(v));
	return peak;
}


// ── Periods and jitter (PointProcess.cpp, VoiceAnalysis.cpp) ──────────

// The pulses t[first .. last] that lie in a time window (PointProcess_getWindowPoints). Neighbours outside the window
// still count when deciding whether an interval is a period, as in Praat.
struct PulseWindow
{
	std::span<const double> t;
	intptr_t first = 0, last = -1;   // inclusive; empty if last < first

	intptr_t size() const { return last - first + 1; }
};

PulseWindow window_points(std::span<const double> t, double tmin, double tmax)
{
	PulseWindow w;
	w.t = t;
	w.first = std::lower_bound(t.begin(), t.end(), tmin) - t.begin();          // first point >= tmin
	w.last = (std::upper_bound(t.begin(), t.end(), tmax) - t.begin()) - 1;     // last point <= tmax
	return w;
}

PulseWindow whole(std::span<const double> t)
{
	PulseWindow w;
	w.t = t;
	w.first = 0;
	w.last = static_cast<intptr_t>(t.size()) - 1;
	return w;
}

inline bool no_period_limits(const PeriodFilter &f) { return f.period_floor == f.period_ceiling; }

inline double ratio(double a, double b) { return a > b ? a / b : b / a; }

// PointProcess_isPeriod: is the interval from point i to point i + 1 a period?
bool is_period(std::span<const double> t, intptr_t i, const PeriodFilter &f)
{
	const auto nt = static_cast<intptr_t>(t.size());
	const intptr_t j = i + 1;
	if (i < 0 || j >= nt) return false;
	if (no_period_limits(f)) return true;
	const double interval = t[size_t(j)] - t[size_t(i)];
	if (interval <= 0.0 || interval < f.period_floor || interval > f.period_ceiling) return false;
	if (std::isnan(f.max_period_factor) || f.max_period_factor < 1.0) return true;
	const double previous = (i <= 0) ? NaN : t[size_t(i)] - t[size_t(i - 1)];
	const double next = (j >= nt - 1) ? NaN : t[size_t(j + 1)] - t[size_t(j)];
	double previous_factor = (previous > 0.0) ? interval / previous : NaN;
	double next_factor = (next > 0.0) ? interval / next : NaN;
	if (std::isnan(previous_factor) && std::isnan(next_factor)) return true;   // no neighbours: this is a period
	if (previous_factor > 0.0 && previous_factor < 1.0) previous_factor = 1.0 / previous_factor;
	if (next_factor > 0.0 && next_factor < 1.0) next_factor = 1.0 / next_factor;
	if (previous_factor > f.max_period_factor && next_factor > f.max_period_factor) return false;
	return true;
}

double mean_period(const PulseWindow &w, const PeriodFilter &f)
{
	long double sum = 0.0;
	intptr_t n = 0;
	for (intptr_t i = w.first; i < w.last; ++i) {
		if (is_period(w.t, i, f)) {
			sum += w.t[size_t(i + 1)] - w.t[size_t(i)];
			++n;
		}
	}
	return n > 0 ? static_cast<double>(sum / n) : NaN;
}

inline bool in_range(double p, const PeriodFilter &f) { return p >= f.period_floor && p <= f.period_ceiling; }

// Sum of |p1 - p2| over consecutive valid period pairs and the number of periods left (PointProcess_getJitter_local).
bool local_jitter_sum(const PulseWindow &w, const PeriodFilter &f, long double &sum, intptr_t &nperiods)
{
	nperiods = w.size() - 1;
	if (nperiods < 2) return false;
	sum = 0.0;
	for (intptr_t i = w.first + 1; i < w.last; ++i)
	{
		const double p1 = w.t[size_t(i)] - w.t[size_t(i - 1)], p2 = w.t[size_t(i + 1)] - w.t[size_t(i)];
		if (no_period_limits(f) || (in_range(p1, f) && in_range(p2, f) && ratio(p1, p2) <= f.max_period_factor))
			sum += std::abs(p1 - p2);
		else
			--nperiods;
	}
	return nperiods >= 2;
}

double jitter_local_w(const PulseWindow &w, const PeriodFilter &f)
{
	long double sum;
	intptr_t n;
	if (!local_jitter_sum(w, f, sum, n)) return NaN;
	return static_cast<double>(sum / (n - 1)) / mean_period(w, f);
}

double jitter_local_abs_w(const PulseWindow &w, const PeriodFilter &f)
{
	long double sum;
	intptr_t n;
	if (!local_jitter_sum(w, f, sum, n)) return NaN;
	return static_cast<double>(sum / (n - 1));
}

double jitter_rap_w(const PulseWindow &w, const PeriodFilter &f)
{
	intptr_t n = w.size() - 1;
	if (n < 3) return NaN;
	long double sum = 0.0;
	for (intptr_t i = w.first + 2; i < w.last; ++i)
	{
		const double p1 = w.t[size_t(i - 1)] - w.t[size_t(i - 2)];
		const double p2 = w.t[size_t(i)] - w.t[size_t(i - 1)];
		const double p3 = w.t[size_t(i + 1)] - w.t[size_t(i)];
		if (no_period_limits(f) || (in_range(p1, f) && in_range(p2, f) && in_range(p3, f)
		    && ratio(p1, p2) <= f.max_period_factor && ratio(p2, p3) <= f.max_period_factor))
			sum += std::abs(p2 - (p1 + p2 + p3) / 3.0);
		else
			--n;
	}
	if (n < 3) return NaN;
	return static_cast<double>(sum / (n - 2)) / mean_period(w, f);
}

double jitter_ppq5_w(const PulseWindow &w, const PeriodFilter &f)
{
	intptr_t n = w.size() - 1;
	if (n < 5) return NaN;
	long double sum = 0.0;
	for (intptr_t i = w.first + 5; i <= w.last; ++i)
	{
		double p[5];
		for (int k = 0; k < 5; ++k) p[k] = w.t[size_t(i - 4 + k)] - w.t[size_t(i - 5 + k)];
		bool ok = no_period_limits(f);
		if (!ok) {
			ok = true;
			for (int k = 0; k < 5; ++k) ok = ok && in_range(p[k], f);
			for (int k = 0; k < 4; ++k) ok = ok && ratio(p[k], p[k + 1]) <= f.max_period_factor;
		}
		if (ok)
			sum += std::abs(p[2] - (p[0] + p[1] + p[2] + p[3] + p[4]) / 5.0);
		else
			--n;
	}
	if (n < 5) return NaN;
	return static_cast<double>(sum / (n - 4)) / mean_period(w, f);
}


// ── Amplitudes and shimmer (AmplitudeTier.cpp) ────────────────────────

// Sound_getHannWindowedRms: RMS around tmid, in a Hann window that extends widthLeft before tmid and widthRight after
// it. NaN if fewer than 3 samples fall in it.
double hann_windowed_rms(std::span<const double> x, double fs, double tmid, double width_left, double width_right)
{
	const auto nx = static_cast<intptr_t>(x.size());
	const intptr_t imin = std::max<intptr_t>(0, static_cast<intptr_t>(std::ceil((tmid - width_left) * fs)));
	const intptr_t imax = std::min<intptr_t>(nx - 1, static_cast<intptr_t>(std::floor((tmid + width_right) * fs)));
	if (imax - imin + 1 < 3) return NaN;
	long double sum = 0.0, window_sum = 0.0;
	for (intptr_t i = imin; i <= imax; ++i)
	{
		const double t = static_cast<double>(i) / fs;
		const double width = t < tmid ? width_left : width_right;
		const double window = 0.5 + 0.5 * std::cos(M_PI * (t - tmid) / width);
		const double v = x[size_t(i)] * window;
		sum += v * v;
		window_sum += window * window;
	}
	return std::sqrt(static_cast<double>(sum / window_sum));
}

struct AmplitudePoint
{
	double t, a;
};

// PointProcess_Sound_to_AmplitudeTier_period: the amplitude at each pulse of the window whose two periods are valid.
// Returns false if the window has fewer than 3 pulses (Praat: "Too few pulses").
bool amplitude_points(const PulseWindow &w, std::span<const double> x, double fs, const PeriodFilter &f,
                      std::vector<AmplitudePoint> &points)
{
	points.clear();
	if (w.size() < 3) return false;
	for (intptr_t i = w.first + 1; i < w.last; ++i)
	{
		const double p1 = w.t[size_t(i)] - w.t[size_t(i - 1)], p2 = w.t[size_t(i + 1)] - w.t[size_t(i)];
		if (no_period_limits(f) || (in_range(p1, f) && in_range(p2, f) && ratio(p1, p2) <= f.max_period_factor))
		{
			const double a = hann_windowed_rms(x, fs, w.t[size_t(i)], 0.2 * p1, 0.2 * p2);
			if (a > 0.0) points.push_back({ w.t[size_t(i)], a });
		}
	}
	return true;
}

// Mean amplitude of all points but the last, as in Praat's shimmer measures.
double shimmer_denominator(const std::vector<AmplitudePoint> &A)
{
	if (A.size() < 2) return NaN;
	long double sum = 0.0;
	for (size_t i = 0; i + 1 < A.size(); ++i) sum += A[i].a;
	return static_cast<double>(sum / static_cast<long double>(A.size() - 1));
}

// Do the K points from A[i] on have valid periods and amplitude ratios?
bool amplitude_run_ok(const std::vector<AmplitudePoint> &A, size_t i, size_t K, const AmplitudeFilter &f)
{
	for (size_t k = i + 1; k < i + K; ++k)
	{
		const double p = A[k].t - A[k - 1].t;
		if (!no_period_limits(f.period) && !in_range(p, f.period)) return false;
		if (ratio(A[k - 1].a, A[k].a) > f.max_amplitude_factor) return false;
	}
	return true;
}

// Shimmer local (relative, or in dB) and the K-point amplitude perturbation quotients.
double shimmer_from_points(const std::vector<AmplitudePoint> &A, const AmplitudeFilter &f, size_t K, bool dB)
{
	if (A.size() < K) return NaN;
	long double numerator = 0.0;
	intptr_t n = 0;
	for (size_t i = 0; i + K <= A.size(); ++i)
	{
		if (!amplitude_run_ok(A, i, K, f)) continue;
		if (K == 2) {
			numerator += dB ? std::abs(std::log10(A[i].a / A[i + 1].a)) : std::abs(A[i].a - A[i + 1].a);
		}
		else {
			long double sum = 0.0;
			for (size_t k = i; k < i + K; ++k) sum += A[k].a;
			numerator += std::abs(A[i + K / 2].a - static_cast<double>(sum / K));
		}
		++n;
	}
	if (n < 1) return NaN;
	const double mean_deviation = static_cast<double>(numerator / n);
	if (dB) return 20.0 * mean_deviation;
	const double denominator = shimmer_denominator(A);
	if (!(denominator != 0.0)) return NaN;
	return mean_deviation / denominator;
}

double shimmer_w(const PulseWindow &w, std::span<const double> x, double fs, const AmplitudeFilter &f, size_t K,
                 bool dB)
{
	std::vector<AmplitudePoint> A;
	if (!amplitude_points(w, x, fs, f.period, A)) return NaN;
	return shimmer_from_points(A, f, K, dB);
}

} // anonymous namespace


// ── Pitch and glottal pulses ──────────────────────────────────────────

namespace {

// The pitch track and the pulses that every voice-quality measure of an interval derives from.
struct VoiceAnalysis
{
	std::vector<double> f0, strengths;
	FrameGrid grid { 0.0, 0.0 };
	std::vector<double> pulses;
	bool cut_at_start = false, cut_at_end = false;   // if either is set, the pulses were not computed
};

// One pass of Praat's To Pitch (raw autocorrelation) with the voice-report defaults, then To PointProcess (cc).
// [lo, hi] is the interval of interest, in seconds from the start of the samples.
VoiceAnalysis analyse_voice(std::span<const double> samples, double sample_rate, double f0_min, double f0_max,
                            double lo, double hi, const SignalContext &context)
{
	HnrOptions hopts;
	hopts.f0_min = f0_min;
	hopts.f0_max = f0_max;

	VoiceAnalysis a;
	Array<double> input(samples.data(), static_cast<intptr_t>(samples.size()));
	a.f0 = get_pitch_praat(
		input, sample_rate,
		hopts.f0_min, hopts.f0_max, hopts.time_step,
		hopts.voicing_threshold,
		hopts.octave_jump_cost, hopts.voicing_cost,
		hopts.silence_threshold, hopts.octave_cost,
		hopts.use_gaussian, &a.strengths, context.pitch_reference_peak);
	a.grid = pitch_frame_grid(sample_rate, hopts);
	const Contour pitch { a.f0, a.grid, 0.0, static_cast<double>(samples.size()) / sample_rate };

	// Are the voiced stretches at the two ends of the interval complete? Those within reach of a pulse that could fall in
	// the interval count. A stretch is taken as complete if it ends at least 0.1 s before the end of the samples, where
	// the tracker's decisions no longer depend on the edge.
	const double reach = 1.25 / f0_min;
	const auto margin = static_cast<intptr_t>(std::ceil(0.1 / a.grid.step));
	const intptr_t last = pitch.size() - 1;
	auto frame_near = [&](double t) {
		auto i = static_cast<intptr_t>(std::floor((t - a.grid.first) / a.grid.step + 0.5));
		return std::clamp<intptr_t>(i, 0, std::max<intptr_t>(last, 0));
	};
	intptr_t i = frame_near(lo - reach), j = frame_near(hi + reach);
	while (i >= 0 && i <= last && pitch.voiced(i)) --i;
	while (j <= last && pitch.voiced(j)) ++j;
	// i and j are now the unvoiced frames that bound the stretches.
	a.cut_at_start = context.more_before && i < margin;
	a.cut_at_end = context.more_after && j > last - margin;

	if (!a.cut_at_start && !a.cut_at_end) {
		a.pulses = pulses_cc(samples, sample_rate, pitch,
		                     context.signal_peak > 0.0 ? context.signal_peak : absolute_peak(samples));
	}
	return a;
}

} // anonymous namespace

GlottalPulses compute_glottal_pulses(std::span<const double> samples, double sample_rate, double f0_min, double f0_max,
                                     double interval_start_s, double interval_end_s, const SignalContext &context)
{
	if (samples.empty() || sample_rate <= 0.0) {
		throw error("compute_glottal_pulses: empty input or invalid sample rate");
	}
	if (f0_min <= 0.0 || f0_max <= f0_min) {
		throw error("compute_glottal_pulses: invalid F0 range");
	}
	auto a = analyse_voice(samples, sample_rate, f0_min, f0_max, interval_start_s, interval_end_s, context);
	GlottalPulses result;
	result.cut_at_start = a.cut_at_start;
	result.cut_at_end = a.cut_at_end;
	const PulseWindow w = window_points(a.pulses, interval_start_s, interval_end_s);
	if (w.size() > 0) {
		result.times.assign(a.pulses.begin() + w.first, a.pulses.begin() + w.last + 1);
	}
	return result;
}


// ── Jitter family ─────────────────────────────────────────────────────

double jitter_local(std::span<const double> pulses, PeriodFilter f)     { return jitter_local_w(whole(pulses), f); }
double jitter_local_abs(std::span<const double> pulses, PeriodFilter f) { return jitter_local_abs_w(whole(pulses), f); }
double jitter_rap(std::span<const double> pulses, PeriodFilter f)       { return jitter_rap_w(whole(pulses), f); }
double jitter_ppq5(std::span<const double> pulses, PeriodFilter f)      { return jitter_ppq5_w(whole(pulses), f); }

double jitter_ddp(std::span<const double> pulses, PeriodFilter f)
{
	const double rap = jitter_rap(pulses, f);
	return std::isnan(rap) ? NaN : 3.0 * rap;
}


// ── Shimmer family ────────────────────────────────────────────────────

double shimmer_local(std::span<const double> pulses, std::span<const double> samples, double sample_rate,
                     AmplitudeFilter f)
{
	return shimmer_w(whole(pulses), samples, sample_rate, f, 2, false);
}

double shimmer_local_db(std::span<const double> pulses, std::span<const double> samples, double sample_rate,
                        AmplitudeFilter f)
{
	return shimmer_w(whole(pulses), samples, sample_rate, f, 2, true);
}

double shimmer_apq3(std::span<const double> pulses, std::span<const double> samples, double sample_rate,
                    AmplitudeFilter f)
{
	return shimmer_w(whole(pulses), samples, sample_rate, f, 3, false);
}

double shimmer_apq5(std::span<const double> pulses, std::span<const double> samples, double sample_rate,
                    AmplitudeFilter f)
{
	return shimmer_w(whole(pulses), samples, sample_rate, f, 5, false);
}

double shimmer_apq11(std::span<const double> pulses, std::span<const double> samples, double sample_rate,
                     AmplitudeFilter f)
{
	return shimmer_w(whole(pulses), samples, sample_rate, f, 11, false);
}


// ── HNR ───────────────────────────────────────────────────────────────

namespace {

// Convert the per-frame chosen-path strength r to HNR in dB.
// r = 0 marks unvoiced frames (or numerical floor); we map to NaN.
// r clamps to [eps, 1 - eps] to keep the logarithm finite.
inline double r_to_hnr_db(double r)
{
	if (!(r > 0.0)) return NaN;          // unvoiced or non-finite
	constexpr double eps = 1e-12;
	if (r >= 1.0 - eps) r = 1.0 - eps;   // saturated periodicity
	if (r <  eps)       r = eps;
	return 10.0 * std::log10(r / (1.0 - r));
}

// Wrap samples in an Array<double> for the existing `get_pitch_praat` API,
// which takes Array by const ref. Array owns its storage so a copy is
// unavoidable here without a deeper refactor of the pitch tracker.
inline Array<double> samples_to_array(std::span<const double> samples)
{
	return Array<double>(samples.data(), static_cast<intptr_t>(samples.size()));
}

} // anonymous namespace


double hnr_mean_db(std::span<const double> samples, double sample_rate, HnrOptions opts)
{
	if (samples.empty() || sample_rate <= 0.0) return NaN;

	Array<double> input = samples_to_array(samples);
	std::vector<double> strengths;
	(void) get_pitch_praat(input, sample_rate,
	                       opts.f0_min, opts.f0_max, opts.time_step,
	                       opts.voicing_threshold,
	                       opts.octave_jump_cost, opts.voicing_cost,
	                       opts.silence_threshold, opts.octave_cost,
	                       opts.use_gaussian, &strengths);

	double sum = 0.0;
	intptr_t n = 0;
	for (double r : strengths) {
		double db = r_to_hnr_db(r);
		if (std::isnan(db)) continue;
		sum += db;
		++n;
	}
	if (n == 0) return NaN;
	return sum / static_cast<double>(n);
}

std::vector<double> hnr_contour(std::span<const double> samples, double sample_rate, HnrOptions opts)
{
	std::vector<double> out;
	if (samples.empty() || sample_rate <= 0.0) return out;

	Array<double> input = samples_to_array(samples);
	std::vector<double> strengths;
	(void) get_pitch_praat(input, sample_rate,
	                       opts.f0_min, opts.f0_max, opts.time_step,
	                       opts.voicing_threshold,
	                       opts.octave_jump_cost, opts.voicing_cost,
	                       opts.silence_threshold, opts.octave_cost,
	                       opts.use_gaussian, &strengths);

	out.reserve(strengths.size());
	for (double r : strengths) out.push_back(r_to_hnr_db(r));
	return out;
}


// ── Aggregate voice report ────────────────────────────────────────────

VoiceReport compute_voice_report(std::span<const double> samples,
                                 double sample_rate,
                                 double f0_min,
                                 double f0_max,
                                 double interval_start_s,
                                 double interval_end_s,
                                 const SignalContext &context)
{
	VoiceReport r;

	if (samples.empty() || sample_rate <= 0.0) return r;
	if (f0_min <= 0.0 || f0_max <= f0_min)      return r;

	// Effective interval window. Default (interval_end_s < 0) means "report on
	// the whole samples"; otherwise the tracker runs on the full buffer (so it
	// has padding context) but the voice-quality tally is restricted to
	// [interval_start_s, interval_end_s].
	const double samples_end = static_cast<double>(samples.size()) / sample_rate;
	const bool   has_interval = (interval_end_s >= 0.0);
	const double crop_lo = has_interval ? std::max(0.0,           interval_start_s) : 0.0;
	const double crop_hi = has_interval ? std::min(samples_end,   interval_end_s)   : samples_end;
	if (crop_hi <= crop_lo) return r;

	// Everything derives from one pitch track: the pulses, mean F0, the fraction of voiced frames and HNR.
	const VoiceAnalysis analysis = analyse_voice(samples, sample_rate, f0_min, f0_max, crop_lo, crop_hi, context);
	r.cut_at_start = analysis.cut_at_start;
	r.cut_at_end = analysis.cut_at_end;
	if (r.cut_at_start || r.cut_at_end) return r;
	const std::vector<double> &f0_contour = analysis.f0, &strengths = analysis.strengths, &all_pulses = analysis.pulses;
	const FrameGrid grid = analysis.grid;

	// The measures are restricted to the pulses inside [crop_lo, crop_hi], but the pulses just outside it still count
	// as neighbours when deciding whether an interval is a period, as in Praat's voice report.
	const PulseWindow w = window_points(all_pulses, crop_lo, crop_hi);
	r.num_pulses = std::max<intptr_t>(0, w.size());

	// Praat's voice report: periods between 0.8 / ceiling and 1.25 / floor.
	PeriodFilter pf;
	pf.period_floor   = 0.8 / f0_max;
	pf.period_ceiling = 1.25 / f0_min;
	AmplitudeFilter af;
	af.period = pf;

	if (w.size() >= 2) {
		r.mean_period = mean_period(w, pf);
	}
	r.jitter_local     = jitter_local_w(w, pf);
	r.jitter_local_abs = jitter_local_abs_w(w, pf);
	r.jitter_rap       = jitter_rap_w(w, pf);
	r.jitter_ppq5      = jitter_ppq5_w(w, pf);
	r.jitter_ddp       = std::isnan(r.jitter_rap) ? NaN : 3.0 * r.jitter_rap;

	std::vector<AmplitudePoint> A;
	if (amplitude_points(w, samples, sample_rate, pf, A))
	{
		r.shimmer_local    = shimmer_from_points(A, af, 2, false);
		r.shimmer_local_db = shimmer_from_points(A, af, 2, true);
		r.shimmer_apq3     = shimmer_from_points(A, af, 3, false);
		r.shimmer_apq5     = shimmer_from_points(A, af, 5, false);
		r.shimmer_apq11    = shimmer_from_points(A, af, 11, false);
	}

	// Mean F0 and HNR, from the same pitch track: their contours averaged over the interval, unvoiced frames excluded.
	const auto nframes = static_cast<intptr_t>(f0_contour.size());
	std::vector<double> f0_values(f0_contour.size(), NaN), hnr_values(f0_contour.size(), NaN);
	for (intptr_t i = 0; i < nframes; ++i)
	{
		if (f0_contour[size_t(i)] > 0.0)
		{
			f0_values[size_t(i)] = f0_contour[size_t(i)];
			hnr_values[size_t(i)] = r_to_hnr_db(strengths[size_t(i)]);
		}
	}
	r.mean_f0 = mean_over(f0_values, grid, crop_lo, crop_hi);
	r.hnr = mean_over(hnr_values, grid, crop_lo, crop_hi);

	// Fraction of voiced frames, among those whose centre falls inside the interval.
	const intptr_t frame_lo = std::max<intptr_t>(static_cast<intptr_t>(std::ceil((crop_lo - grid.first) / grid.step)), 0);
	const intptr_t frame_hi = std::min<intptr_t>(static_cast<intptr_t>(std::floor((crop_hi - grid.first) / grid.step)),
	                                             nframes - 1);
	if (frame_lo <= frame_hi)
	{
		intptr_t voiced_frames = 0;
		for (intptr_t i = frame_lo; i <= frame_hi; ++i) {
			if (strengths[size_t(i)] > 0.0) ++voiced_frames;
		}
		r.voiced_frame_fraction = static_cast<double>(voiced_frames) / static_cast<double>(frame_hi - frame_lo + 1);
	}

	return r;
}

} // namespace phonometrica::speech
