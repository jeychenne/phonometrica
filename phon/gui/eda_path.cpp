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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see eda_path.hpp.                                                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>
#include <utility>

#include <phon/gui/eda_path.hpp>

namespace phonometrica::eda {

// Align the time of each series; returns false, and leaves the time as it is, if it does not vary within any of them.
static bool align_series(const PathInput &input, TimeAlignment alignment, std::vector<double> &time)
{
	auto at = [](const std::vector<int> &index, size_t r) { return r < index.size() ? index[r] : 0; };
	auto key = [&](size_t r) {
		return std::make_tuple(at(input.facet, r), at(input.group, r), at(input.unit, r), input.series[r]);
	};
	std::map<std::tuple<int, int, int, intptr_t>, std::pair<double, double>> range;
	const size_t nrow = std::min(time.size(), input.series.size());
	bool moving = false;
	for (size_t r = 0; r < nrow; r++)
	{
		if (!std::isfinite(time[r])) continue;
		auto [it, added] = range.emplace(key(r), std::make_pair(time[r], time[r]));
		auto &[lo, hi] = it->second;
		lo = std::min(lo, time[r]);
		hi = std::max(hi, time[r]);
		if (hi > lo) moving = true;
	}
	if (!moving || alignment == TimeAlignment::AsIs) return moving;
	for (size_t r = 0; r < nrow; r++)
	{
		if (!std::isfinite(time[r])) continue;
		auto [lo, hi] = range[key(r)];
		time[r] -= lo;
		if (alignment == TimeAlignment::Normalized) time[r] = (hi > lo) ? time[r] / (hi - lo) : 0.0;
	}
	return true;
}

PathResult compute_paths(const PathInput &input, TrajectoryOptions options)
{
	PathResult result;
	const size_t nrow = std::min({ input.time.size(), input.x.size(), input.y.size() });

	// Two trajectories over the same rows, hence over the same series, units and time points.
	TrajectoryInput in;
	in.x.assign(input.time.begin(), input.time.begin() + (std::ptrdiff_t) nrow);
	result.has_series = !input.series.empty();
	result.moving = result.has_series && !input.categorical && align_series(input, options.alignment, in.x);
	options.proportions = result.moving && options.alignment == TimeAlignment::Normalized;
	options.alignment = TimeAlignment::AsIs;
	for (size_t r = 0; r < nrow; r++)
		if (!std::isfinite(input.x[r]) || !std::isfinite(input.y[r]))
			in.x[r] = std::numeric_limits<double>::quiet_NaN();
	in.series = input.series;
	in.group = input.group;
	in.facet = input.facet;
	in.group_count = input.group_count;
	in.facet_count = input.facet_count;
	in.unit = input.unit;

	if (result.moving) options.tolerance = PATH_TIME_TOLERANCE;
	if (input.categorical)
	{
		// Every level is a point.
		options.bins = 0;
		options.max_exact_points = std::numeric_limits<int>::max();
	}

	in.y = input.x;
	auto tx = compute_trajectories(in, options);
	in.y = input.y;
	auto ty = compute_trajectories(in, options);

	result.binned = tx.binned;
	result.grid_size = tx.grid_size;
	result.point_count = tx.point_count;
	const bool has_tracks = result.moving || !input.unit.empty();
	result.cells.resize(tx.cells.size());
	for (size_t f = 0; f < tx.cells.size(); f++)
	{
		result.cells[f].resize(tx.cells[f].size());
		for (size_t g = 0; g < tx.cells[f].size(); g++)
		{
			auto &cx = tx.cells[f][g];
			auto &cy = ty.cells[f][g];
			auto &cell = result.cells[f][g];
			for (size_t k = 0; k < cx.mean.size(); k++)
			{
				if (cx.mean[k].n == 0) continue;
				PathPoint pt;
				pt.time = cx.mean[k].x;
				pt.n = cx.mean[k].n;
				pt.units = cx.mean[k].units;
				pt.x = cx.mean[k].centre;
				pt.y = cy.mean[k].centre;
				if (!cell.points.empty())
				{
					auto &previous = cell.points.back();
					pt.length = previous.length + std::hypot(pt.x - previous.x, pt.y - previous.y);
				}
				cell.points.push_back(pt);
			}
			if (!has_tracks) continue;
			for (size_t t = 0; t < cx.traces.size(); t++)
			{
				PathTrack track;
				track.x = std::move(cx.traces[t].y);
				track.y = std::move(cy.traces[t].y);
				track.rows = std::move(cx.traces[t].rows);
				track.unit = cx.traces[t].unit;
				cell.tracks.push_back(std::move(track));
			}
		}
	}
	return result;
}

} // namespace phonometrica::eda
