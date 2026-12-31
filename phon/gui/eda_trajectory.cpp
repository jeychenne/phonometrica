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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <tuple>
#include <utility>

#include <boost/math/distributions/binomial.hpp>
#include <boost/math/distributions/students_t.hpp>

#include <phon/gui/eda_trajectory.hpp>

namespace phonometrica::eda {

namespace {

constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

// One series' points before sorting, or the loose points of a cell when there are no series.
struct Point
{
	double x, y;
	intptr_t row;
};

void extend(double v, double &lo, double &hi)
{
	if (!std::isfinite(v)) return;
	if (std::isnan(lo) || v < lo) lo = v;
	if (std::isnan(hi) || v > hi) hi = v;
}

// Quantile of sorted values, by linear interpolation between the two nearest (type 7 in R).
double quantile(const std::vector<double> &v, double p)
{
	double idx = p * double(v.size() - 1);
	size_t lo = size_t(std::floor(idx));
	if (lo + 1 >= v.size()) return v[lo];
	double frac = idx - double(lo);
	return v[lo] * (1.0 - frac) + v[lo + 1] * frac;
}

// Distribution-free interval of the median of n sorted values: [x(k), x(n-k+1)] (1-based order statistics) with
// the largest k such that P(B <= k-1) <= (1-level)/2, B ~ Binomial(n, 1/2), so that the coverage is at least the
// level. Returns false when no such k exists (too few values).
bool median_interval(const std::vector<double> &v, double level, double &lower, double &upper)
{
	const size_t n = v.size();
	if (n < 2) return false;
	boost::math::binomial_distribution<double> b(double(n), 0.5);
	double alpha2 = (1.0 - level) / 2.0;
	size_t k = 0;
	while (k + 1 <= n / 2 && boost::math::cdf(b, double(k)) <= alpha2)
		k++;
	if (k == 0) return false;
	lower = v[k - 1];
	upper = v[n - k];
	return true;
}

// A set of time points, as one bit per distinct time.
using TimeSet = std::uint64_t;
constexpr size_t MAX_TIMES = 64;

// The time points of the central track if the times are proportions of the series, given those of each series.
//
// A series that lacks its first or last points is stretched to times of its own: with 9 points, k/8 becomes k/7. If every
// distinct time were kept, some of them would be averages over a few series, and the central track would jump each time the
// series change. The time points are those of a kind of series instead: the one whose times account for the largest number of
// points, including those of the series that only lack some of these times. The series that have other times are interpolated.
TimeSet common_times(const std::vector<TimeSet> &series_times)
{
	std::map<TimeSet, size_t> counts;   // number of points of the series that have these times
	for (TimeSet times : series_times) counts[times] += size_t(std::popcount(times));
	TimeSet best = 0;
	size_t best_count = 0;
	for (auto &[times, _] : counts)
	{
		size_t count = 0;
		for (auto &[other, n] : counts)
			if ((other & ~times) == 0) count += n;
		if (count > best_count || (count == best_count && std::popcount(times) > std::popcount(best)))
		{
			best = times;
			best_count = count;
		}
	}
	return best;
}

} // namespace


TrajectoryResult compute_trajectories(const TrajectoryInput &input, const TrajectoryOptions &options)
{
	TrajectoryResult result;
	result.x_min = result.x_max = NaN;
	result.trace_y_min = result.trace_y_max = NaN;
	result.mean_y_min = result.mean_y_max = NaN;

	const size_t nrow = std::min(input.x.size(), input.y.size());
	const int nfacet = std::max(1, input.facet.empty() ? 1 : input.facet_count);
	const int ngroup = std::max(1, input.group.empty() ? 1 : input.group_count);
	result.has_series = !input.series.empty();
	result.cells.assign(size_t(nfacet), std::vector<TrajectoryCell>(size_t(ngroup)));

	// ── Rows into series (or loose points per cell) ──────────────────────────────────────────────────────────────────
	// points[f][g] holds one vector per series (a single one without series).
	std::vector<std::vector<std::vector<std::vector<Point>>>> points(
	    static_cast<size_t>(nfacet), std::vector<std::vector<std::vector<Point>>>(static_cast<size_t>(ngroup)));
	std::map<std::tuple<int, int, int, intptr_t>, size_t> series_index;
	// The unit of each vector of points[f][g]. Without series, the loose points of each unit are in a vector of their own.
	const bool pooled = !input.unit.empty();
	std::vector<std::vector<std::vector<int>>> units(
	    static_cast<size_t>(nfacet), std::vector<std::vector<int>>(static_cast<size_t>(ngroup)));

	for (size_t r = 0; r < nrow; r++)
	{
		double x = input.x[r], y = input.y[r];
		if (!std::isfinite(x) || !std::isfinite(y)) continue;
		int f = input.facet.empty() ? 0 : (r < input.facet.size() ? input.facet[r] : -1);
		int g = input.group.empty() ? 0 : (r < input.group.size() ? input.group[r] : -1);
		int u = !pooled ? 0 : (r < input.unit.size() ? input.unit[r] : -1);
		if (f < 0 || f >= nfacet || g < 0 || g >= ngroup || u < 0) continue;

		auto &cell_points = points[size_t(f)][size_t(g)];
		intptr_t id = 0;
		if (result.has_series) id = (r < input.series.size()) ? input.series[r] : -1;
		auto [it, added] = series_index.emplace(std::make_tuple(f, g, u, id), cell_points.size());
		if (added)
		{
			cell_points.emplace_back();
			units[size_t(f)][size_t(g)].push_back(u);
		}
		const size_t k = it->second;
		cell_points[k].push_back({x, y, intptr_t(r)});
		result.point_count++;
	}

	// ── Alignment and sorting ────────────────────────────────────────────────────────────────────────────────────────
	std::vector<double> all_x;
	all_x.reserve(size_t(result.point_count));
	for (auto &facet_points : points)
	{
		for (auto &cell_points : facet_points)
		{
			for (auto &pts : cell_points)
			{
				if (result.has_series && options.alignment != TimeAlignment::AsIs && !pts.empty())
				{
					auto [lo_it, hi_it] = std::minmax_element(pts.begin(), pts.end(),
					                                          [](const Point &a, const Point &b) { return a.x < b.x; });
					double lo = lo_it->x, span = hi_it->x - lo_it->x;
					for (auto &pt : pts)
					{
						pt.x -= lo;
						if (options.alignment == TimeAlignment::Normalized)
							pt.x = (span > 0) ? pt.x / span : 0.0;
					}
				}
				std::stable_sort(pts.begin(), pts.end(), [](const Point &a, const Point &b) { return a.x < b.x; });
				for (auto &pt : pts)
				{
					all_x.push_back(pt.x);
					extend(pt.x, result.x_min, result.x_max);
					// With units, the traces are their mean tracks, computed below.
					if (!pooled) extend(pt.y, result.trace_y_min, result.trace_y_max);
				}
			}
		}
	}
	if (all_x.empty()) return result;

	// ── Time grid ────────────────────────────────────────────────────────────────────────────────────────────────────
	// Exact time points when there are few distinct values (e.g. measurements at fixed percentages of the
	// duration), equal-width bins otherwise. Values closer than a tiny tolerance are taken as equal, so that
	// rounding in the alignment does not split a time point in two.
	std::sort(all_x.begin(), all_x.end());
	const double range = result.x_max - result.x_min;
	const double tol = std::max(1e-9 * std::max(1.0, std::abs(range)), options.tolerance * range);
	std::vector<double> distinct;
	for (double v : all_x)
	{
		if (distinct.empty() || v - distinct.back() > tol)
			distinct.push_back(v);
	}

	std::vector<double> grid;
	if (options.bins <= 0 && int(distinct.size()) <= options.max_exact_points)
	{
		grid = distinct;
	}
	else
	{
		result.binned = true;
		int nbins = (options.bins > 0) ? options.bins : options.default_bins;
		if (range <= 0) nbins = 1;
		double width = (range > 0) ? range / nbins : 1.0;
		for (int b = 0; b < nbins; b++)
			grid.push_back(result.x_min + (b + 0.5) * width);
	}
	result.grid_size = int(grid.size());

	auto grid_index = [&](double x) -> size_t {
		if (!result.binned)
		{
			auto it = std::lower_bound(grid.begin(), grid.end(), x - tol);
			return std::min(size_t(it - grid.begin()), grid.size() - 1);
		}
		if (range <= 0) return 0;
		double t = (x - result.x_min) / range * double(grid.size());
		return std::min(size_t(std::max(0.0, std::floor(t))), grid.size() - 1);
	};

	// The time shown for each point of the grid.
	std::vector<double> grid_time = grid;
	if (!result.binned && options.tolerance > 0)
	{
		std::vector<std::pair<double, int>> sums(grid.size());
		for (double v : all_x)
		{
			auto &sum = sums[grid_index(v)];
			sum.first += v;
			sum.second++;
		}
		for (size_t k = 0; k < grid.size(); k++) grid_time[k] = sums[k].first / sums[k].second;
	}

	// The averages of a series at the grid points where it has values: (grid point, mean).
	auto series_means = [&](const std::vector<Point> &pts) {
		std::vector<std::pair<size_t, double>> means;
		std::vector<double> sums(grid.size(), 0.0);
		std::vector<int> counts(grid.size(), 0);
		for (auto &pt : pts)
		{
			const size_t k = grid_index(pt.x);
			sums[k] += pt.y;
			counts[k]++;
		}
		for (size_t k = 0; k < grid.size(); k++)
			if (counts[k] > 0) means.emplace_back(k, sums[k] / counts[k]);
		return means;
	};

	// Proportions: the grid points that are kept.
	const bool proportions = result.has_series && !result.binned && grid.size() <= MAX_TIMES
	                         && (options.proportions || options.alignment == TimeAlignment::Normalized);
	std::vector<size_t> kept;
	TimeSet kept_set = 0;
	auto time_set = [](const std::vector<std::pair<size_t, double>> &means) {
		TimeSet set = 0;
		for (auto &[k, y] : means) set |= TimeSet(1) << k;
		return set;
	};
	if (proportions)
	{
		std::vector<TimeSet> series_times;
		for (auto &facet_points : points)
			for (auto &cell_points : facet_points)
				for (auto &pts : cell_points) series_times.push_back(time_set(series_means(pts)));
		kept_set = common_times(series_times);
		for (size_t k = 0; k < grid.size(); k++)
			if (kept_set >> k & 1) kept.push_back(k);
	}
	// The values of a series in the central track: (index of the time point, value). There is at most one per time point, so that
	// every series has the same weight.
	auto series_values = [&](const std::vector<Point> &pts) {
		auto means = series_means(pts);
		if (!proportions) return means;
		std::vector<std::pair<size_t, double>> values;
		const bool interpolated = (time_set(means) & ~kept_set) != 0;
		size_t next = 0;   // first point of the series that is not before the time point
		for (size_t i = 0; i < kept.size(); i++)
		{
			while (next < means.size() && means[next].first < kept[i]) next++;
			if (next == means.size()) break;
			auto &[k, y] = means[next];
			if (k == kept[i])
			{
				values.emplace_back(i, y);
			}
			else if (interpolated && next > 0)   // between two points of the series, never beyond them
			{
				auto &[k0, y0] = means[next - 1];
				const double t0 = grid_time[k0], t1 = grid_time[k];
				values.emplace_back(i, y0 + (y - y0) * (grid_time[kept[i]] - t0) / (t1 - t0));
			}
		}
		return values;
	};

	// ── Central value and interval, per cell ─────────────────────────────────────────────────────────────────────────
	std::vector<double> times = grid_time;
	if (proportions)
	{
		times.clear();
		for (size_t k : kept) times.push_back(grid_time[k]);
		result.grid_size = int(times.size());
	}

	const double p = 0.5 + std::clamp(options.level, 0.0, 0.9999) / 2.0;
	const size_t ng = times.size();
	for (size_t f = 0; f < size_t(nfacet); f++)
	{
		for (size_t g = 0; g < size_t(ngroup); g++)
		{
			auto &cell = result.cells[f][g];
			// The values at each grid point: one per series (its average there), or one per row without series.
			std::vector<std::vector<double>> values(ng);
			// With units, the sum and the number of those values, for each unit at each grid point.
			std::map<int, std::vector<std::pair<double, int>>> unit_sums;
			std::vector<int> n_values(ng, 0);

			for (size_t i = 0; i < points[f][g].size(); i++)
			{
				auto &pts = points[f][g][i];
				std::vector<std::pair<double, int>> *sums = nullptr;
				if (pooled)
				{
					sums = &unit_sums[units[f][g][i]];
					sums->resize(ng);
				}
				auto add_value = [&](size_t k, double y) {
					n_values[k]++;
					if (!sums) { values[k].push_back(y); return; }
					(*sums)[k].first += y;
					(*sums)[k].second++;
				};
				if (result.has_series)
				{
					for (auto &[k, y] : series_values(pts)) add_value(k, y);
					if (pooled) continue;

					TrajectoryTrace trace;
					trace.x.reserve(pts.size());
					trace.y.reserve(pts.size());
					trace.rows.reserve(pts.size());
					for (auto &pt : pts)
					{
						trace.x.push_back(pt.x);
						trace.y.push_back(pt.y);
						trace.rows.push_back(pt.row);
					}
					cell.traces.push_back(std::move(trace));
				}
				else
				{
					for (auto &pt : pts)
						add_value(grid_index(pt.x), pt.y);
				}
			}

			// The mean track of each unit, at the time points where it has a value.
			for (auto &[unit, sums] : unit_sums)
			{
				TrajectoryTrace trace;
				trace.unit = unit;
				for (size_t k = 0; k < ng; k++)
				{
					if (sums[k].second == 0) continue;
					double y = sums[k].first / sums[k].second;
					trace.x.push_back(times[k]);
					trace.y.push_back(y);
					values[k].push_back(y);
					extend(y, result.trace_y_min, result.trace_y_max);
				}
				cell.traces.push_back(std::move(trace));
			}

			cell.mean.resize(ng);
			for (size_t k = 0; k < ng; k++)
			{
				auto &m = cell.mean[k];
				auto &v = values[k];
				m.x = times[k];
				m.n = n_values[k];
				m.units = pooled ? int(v.size()) : 0;
				m.centre = m.sd = m.q1 = m.q3 = m.lower = m.upper = NaN;
				if (v.empty()) continue;

				std::sort(v.begin(), v.end());
				double sum = 0;
				for (double y : v) sum += y;
				double mean = sum / double(v.size());
				if (v.size() >= 2)
				{
					double ss = 0;
					for (double y : v) ss += (y - mean) * (y - mean);
					m.sd = std::sqrt(ss / double(v.size() - 1));
				}
				m.q1 = quantile(v, 0.25);
				m.q3 = quantile(v, 0.75);

				if (options.statistic == TrajectoryStatistic::Median)
				{
					m.centre = quantile(v, 0.5);
					double lo, hi;
					if (median_interval(v, options.level, lo, hi))
					{
						m.lower = lo;
						m.upper = hi;
					}
				}
				else
				{
					m.centre = mean;
					if (v.size() >= 2)
					{
						boost::math::students_t dist(double(v.size() - 1));
						double half = boost::math::quantile(dist, p) * m.sd / std::sqrt(double(v.size()));
						m.lower = mean - half;
						m.upper = mean + half;
					}
				}
				extend(m.centre, result.mean_y_min, result.mean_y_max);
				extend(m.lower, result.mean_y_min, result.mean_y_max);
				extend(m.upper, result.mean_y_min, result.mean_y_max);
			}
		}
	}

	return result;
}

} // namespace phonometrica::eda
