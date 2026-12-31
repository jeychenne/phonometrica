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
 * Purpose: statistics shared by the plots of the Explore tab that summarize observations by category (bars of means,  *
 * means, proportions): the mean of a sample with its Student t interval, and the values of the units (e.g. the        *
 * speakers) over which the observations are averaged first when the plot is pooled.                                   *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_STATS_HPP
#define PHONOMETRICA_GUI_EDA_STATS_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <tuple>
#include <vector>

#include <boost/math/distributions/students_t.hpp>

namespace phonometrica::eda {

// Deterministic jitter in [-1, 1] (SplitMix64), so that the points do not move when the plot is redrawn.
inline double jitter(std::uint64_t key)
{
	std::uint64_t z = key + 0x9E3779B97F4A7C15ULL;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	z ^= z >> 31;
	return double(z >> 11) / double(1ULL << 53) * 2.0 - 1.0;
}

// The mean of a sample. The statistics that cannot be computed are NaN: all of them for an empty sample, all but the
// mean for a single value.
struct MeanStatistics
{
	double mean = std::numeric_limits<double>::quiet_NaN();
	double sd = std::numeric_limits<double>::quiet_NaN();
	double se = std::numeric_limits<double>::quiet_NaN();
	double lower = std::numeric_limits<double>::quiet_NaN();   // Student t interval of the mean
	double upper = std::numeric_limits<double>::quiet_NaN();
};

inline MeanStatistics mean_statistics(const std::vector<double> &v, double level)
{
	MeanStatistics s;
	if (v.empty()) return s;
	const double n = double(v.size());
	double sum = 0;
	for (double y : v) sum += y;
	s.mean = sum / n;
	if (v.size() < 2) return s;
	double ss = 0;
	for (double y : v) ss += (y - s.mean) * (y - s.mean);
	s.sd = std::sqrt(ss / (n - 1));
	s.se = s.sd / std::sqrt(n);
	boost::math::students_t dist(n - 1);
	double half = boost::math::quantile(dist, 0.5 + std::clamp(level, 0.0, 0.9999) / 2.0) * s.se;
	s.lower = s.mean - half;
	s.upper = s.mean + half;
	return s;
}

// The values of one unit (e.g. one speaker) in a facet and a group: its mean in each category, NaN in those where it
// has no observation.
struct UnitTrack
{
	int unit = 0;
	std::vector<double> y;
};

// Averages the observations of each unit within each facet, group and category.
class UnitMeans
{
public:

	explicit UnitMeans(int category_count) : m_category_count(size_t(category_count)) { }

	void add(int facet, int group, int unit, int category, double y)
	{
		auto &sums = m_sums[{ facet, group, unit }];
		sums.resize(m_category_count);
		sums[size_t(category)].first += y;
		sums[size_t(category)].second++;
	}

	// The tracks of a facet and a group, in the order of the units.
	std::vector<UnitTrack> tracks(int facet, int group) const
	{
		std::vector<UnitTrack> result;
		for (auto it = m_sums.lower_bound({ facet, group, 0 }); it != m_sums.end(); ++it)
		{
			if (std::get<0>(it->first) != facet || std::get<1>(it->first) != group) break;
			UnitTrack track;
			track.unit = std::get<2>(it->first);
			for (auto &[sum, n] : it->second)
				track.y.push_back(n > 0 ? sum / n : std::numeric_limits<double>::quiet_NaN());
			result.push_back(std::move(track));
		}
		return result;
	}

private:

	size_t m_category_count;
	std::map<std::tuple<int, int, int>, std::vector<std::pair<double, int>>> m_sums;
};

// The values of the units in a category: those of the units that have one.
inline std::vector<double> unit_values(const std::vector<UnitTrack> &tracks, size_t category)
{
	std::vector<double> values;
	for (auto &track : tracks)
		if (!std::isnan(track.y[category])) values.push_back(track.y[category]);
	return values;
}

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_STATS_HPP
