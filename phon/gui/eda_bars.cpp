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
#include <cmath>
#include <limits>

#include <phon/gui/eda_bars.hpp>

namespace phonometrica::eda {

namespace {

constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

} // namespace


BarResult compute_bars(const BarInput &input, double level)
{
	BarResult result;
	result.means = !input.y.empty();
	const int nf = std::max(1, input.facet.empty() ? 1 : input.facet_count);
	const int ng = std::max(1, input.group.empty() ? 1 : input.group_count);
	const int nc = std::max(0, input.category_count);
	result.cells.assign(size_t(nf), std::vector<std::vector<BarCell>>(size_t(ng), std::vector<BarCell>(size_t(nc))));

	result.tracks.assign(size_t(nf), std::vector<std::vector<UnitTrack>>(size_t(ng)));
	const bool pooled = result.means && !input.unit.empty();

	// The observations of each cell: the rows, or the means of the units.
	std::vector<std::vector<std::vector<std::vector<double>>>> values;
	if (result.means)
		values.assign(size_t(nf), std::vector<std::vector<std::vector<double>>>(size_t(ng),
		              std::vector<std::vector<double>>(size_t(nc))));
	UnitMeans unit_means(nc);

	for (size_t r = 0; r < input.category.size(); r++)
	{
		int c = input.category[r];
		int f = input.facet.empty() ? 0 : (r < input.facet.size() ? input.facet[r] : -1);
		int g = input.group.empty() ? 0 : (r < input.group.size() ? input.group[r] : -1);
		int u = !pooled ? 0 : (r < input.unit.size() ? input.unit[r] : -1);
		if (c < 0 || c >= nc || f < 0 || f >= nf || g < 0 || g >= ng || u < 0) continue;
		if (result.means)
		{
			double y = (r < input.y.size()) ? input.y[r] : NaN;
			if (!std::isfinite(y)) continue;
			if (pooled) unit_means.add(f, g, u, c, y);
			else values[size_t(f)][size_t(g)][size_t(c)].push_back(y);
		}
		result.cells[size_t(f)][size_t(g)][size_t(c)].n++;
	}
	if (pooled)
	{
		for (int f = 0; f < nf; f++)
		{
			for (int g = 0; g < ng; g++)
			{
				auto &tracks = result.tracks[size_t(f)][size_t(g)];
				tracks = unit_means.tracks(f, g);
				for (size_t c = 0; c < size_t(nc); c++)
				{
					values[size_t(f)][size_t(g)][c] = unit_values(tracks, c);
					result.cells[size_t(f)][size_t(g)][c].units = int(values[size_t(f)][size_t(g)][c].size());
				}
			}
		}
	}

	for (size_t f = 0; f < size_t(nf); f++)
	{
		for (size_t c = 0; c < size_t(nc); c++)
		{
			int total = 0;
			for (size_t g = 0; g < size_t(ng); g++)
				total += result.cells[f][g][c].n;
			for (size_t g = 0; g < size_t(ng); g++)
			{
				auto &cell = result.cells[f][g][c];
				cell.share = (total > 0) ? double(cell.n) / total : NaN;
				MeanStatistics s;
				if (result.means) s = mean_statistics(values[f][g][c], level);
				cell.mean = s.mean;
				cell.sd = s.sd;
				cell.se = s.se;
				cell.lower = s.lower;
				cell.upper = s.upper;
			}
		}
	}
	return result;
}

std::pair<double, double> error_bounds(const BarCell &cell, ErrorBar kind)
{
	switch (kind)
	{
	case ErrorBar::CI:
		return { cell.lower, cell.upper };
	case ErrorBar::SE:
		return { cell.mean - cell.se, cell.mean + cell.se };
	case ErrorBar::SD:
		return { cell.mean - cell.sd, cell.mean + cell.sd };
	case ErrorBar::None:
		break;
	}
	return { NaN, NaN };
}

} // namespace phonometrica::eda
