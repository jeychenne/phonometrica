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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>

#include <boost/math/distributions/normal.hpp>

#include <phon/gui/eda_proportion.hpp>

namespace phonometrica::eda {

BinaryValues binary_values(const std::vector<double> &y)
{
	BinaryValues result;
	double first = 0, second = 0;
	for (double v : y)
	{
		if (!std::isfinite(v)) continue;
		if (result.count == 0) { first = v; result.count = 1; }
		else if (result.count == 1 && v != first) { second = v; result.count = 2; }
		else if (result.count == 2 && v != first && v != second) { result.count = 3; break; }
	}
	if (result.valid())
	{
		result.failure = std::min(first, second);
		result.success = std::max(first, second);
	}
	return result;
}

ProportionResult compute_proportions(const ProportionInput &input, double level)
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
	ProportionResult result;
	const int nf = std::max(1, input.facet.empty() ? 1 : input.facet_count);
	const int ng = std::max(1, input.group.empty() ? 1 : input.group_count);
	const int nc = std::max(0, input.category_count);
	const bool pooled = !input.unit.empty();
	result.cells.assign(size_t(nf), std::vector<std::vector<ProportionCell>>(size_t(ng),
	                    std::vector<ProportionCell>(size_t(nc))));
	result.tracks.assign(size_t(nf), std::vector<std::vector<UnitTrack>>(size_t(ng)));

	UnitMeans unit_means(nc);
	for (size_t r = 0; r < input.category.size(); r++)
	{
		int c = input.category[r];
		int f = input.facet.empty() ? 0 : (r < input.facet.size() ? input.facet[r] : -1);
		int g = input.group.empty() ? 0 : (r < input.group.size() ? input.group[r] : -1);
		int u = !pooled ? 0 : (r < input.unit.size() ? input.unit[r] : -1);
		double y = (r < input.y.size()) ? input.y[r] : NaN;
		if (c < 0 || c >= nc || f < 0 || f >= nf || g < 0 || g >= ng || u < 0 || !std::isfinite(y)) continue;
		const bool success = (y == input.success);
		auto &cell = result.cells[size_t(f)][size_t(g)][size_t(c)];
		cell.n++;
		if (success) cell.k++;
		if (pooled) unit_means.add(f, g, u, c, success ? 1.0 : 0.0);
	}

	const double z = boost::math::quantile(boost::math::normal(), 0.5 + std::clamp(level, 0.0, 0.9999) / 2.0);
	for (int f = 0; f < nf; f++)
	{
		for (int g = 0; g < ng; g++)
		{
			auto &tracks = result.tracks[size_t(f)][size_t(g)];
			if (pooled) tracks = unit_means.tracks(f, g);
			for (size_t c = 0; c < size_t(nc); c++)
			{
				auto &cell = result.cells[size_t(f)][size_t(g)][c];
				cell.p = cell.lower = cell.upper = NaN;
				if (cell.n == 0) continue;
				if (pooled)
				{
					const auto values = unit_values(tracks, c);
					const auto s = mean_statistics(values, level);
					cell.units = int(values.size());
					cell.p = s.mean;
					if (values.size() < 2) continue;
					cell.lower = std::max(0.0, s.lower);
					cell.upper = std::min(1.0, s.upper);
					continue;
				}
				const double n = cell.n;
				const double phat = cell.k / n;
				const double denom = 1.0 + z * z / n;
				const double center = (phat + z * z / (2.0 * n)) / denom;
				const double half = z * std::sqrt(phat * (1 - phat) / n + z * z / (4.0 * n * n)) / denom;
				cell.p = phat;
				cell.lower = center - half;
				cell.upper = center + half;
			}
		}
	}
	return result;
}

} // namespace phonometrica::eda
