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

#include <boost/math/distributions/students_t.hpp>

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

	// Sums for the means; values kept for the standard deviation (two passes, for accuracy).
	std::vector<std::vector<std::vector<std::vector<double>>>> values;
	if (result.means)
		values.assign(size_t(nf), std::vector<std::vector<std::vector<double>>>(size_t(ng),
		              std::vector<std::vector<double>>(size_t(nc))));

	for (size_t r = 0; r < input.category.size(); r++)
	{
		int c = input.category[r];
		int f = input.facet.empty() ? 0 : (r < input.facet.size() ? input.facet[r] : -1);
		int g = input.group.empty() ? 0 : (r < input.group.size() ? input.group[r] : -1);
		if (c < 0 || c >= nc || f < 0 || f >= nf || g < 0 || g >= ng) continue;
		if (result.means)
		{
			double y = (r < input.y.size()) ? input.y[r] : NaN;
			if (!std::isfinite(y)) continue;
			values[size_t(f)][size_t(g)][size_t(c)].push_back(y);
		}
		result.cells[size_t(f)][size_t(g)][size_t(c)].n++;
	}

	const double p = 0.5 + std::clamp(level, 0.0, 0.9999) / 2.0;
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
				cell.mean = cell.sd = cell.se = cell.lower = cell.upper = NaN;
				if (!result.means || cell.n == 0) continue;

				const auto &v = values[f][g][c];
				double sum = 0;
				for (double y : v) sum += y;
				cell.mean = sum / cell.n;
				if (cell.n < 2) continue;
				double ss = 0;
				for (double y : v) ss += (y - cell.mean) * (y - cell.mean);
				cell.sd = std::sqrt(ss / (cell.n - 1));
				cell.se = cell.sd / std::sqrt(double(cell.n));
				boost::math::students_t dist(double(cell.n - 1));
				double half = boost::math::quantile(dist, p) * cell.se;
				cell.lower = cell.mean - half;
				cell.upper = cell.mean + half;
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
