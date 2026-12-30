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
 * Purpose: data behind the paths of a formant chart (Path by): the mean position of each group in the vowel space at  *
 * each time point, or at each level of a variable (an age group, a decade...), in order. The two formants are averaged*
 * over the same observations and the same time points, with the rules of the Trajectory plot (see eda_trajectory.hpp):*
 * one value per series, then per unit. The computation has no GUI dependency, so that it can be tested on its own.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_PATH_HPP
#define PHONOMETRICA_GUI_EDA_PATH_HPP

#include <cstdint>
#include <vector>

#include <phon/gui/eda_trajectory.hpp>

namespace phonometrica::eda {

inline constexpr double PATH_TIME_TOLERANCE = 0.005;

struct PathInput
{
	// One entry per row; NaN marks a missing value. A row needs its three values.
	std::vector<double> time;   // a number, or the position of a level if `categorical`
	std::vector<double> x;
	std::vector<double> y;
	bool categorical = false;

	// As in TrajectoryInput: series (e.g. the token), group, facet and unit (e.g. the speaker) of each row.
	std::vector<intptr_t> series;
	std::vector<int> group;
	std::vector<int> facet;
	int group_count = 1;
	int facet_count = 1;
	std::vector<int> unit;
};

// A point of the central path: the mean (or median) of each formant.
struct PathPoint
{
	double time = 0;     // time point, center of the time bin, or position of the level
	int n = 0;           // number of series (or rows, without series) with a value here
	int units = 0;       // number of units with a value here (0 without units)
	double x = 0;
	double y = 0;
	double length = 0;   // length of the path up to this point: the sum of the distances between successive points
};

// The path of a series, with its source rows, or the mean path of a unit, which has none.
struct PathTrack
{
	std::vector<double> x;
	std::vector<double> y;
	std::vector<intptr_t> rows;
	int unit = -1;
};

struct PathCell
{
	std::vector<PathPoint> points;   // those that have a value
	std::vector<PathTrack> tracks;
};

struct PathResult
{
	std::vector<std::vector<PathCell>> cells;   // cells[facet][group]
	bool has_series = false;
	bool moving = false;    // the series have several time points: they can be aligned, and drawn as tracks
	bool binned = false;
	int grid_size = 0;
	int point_count = 0;    // number of rows used
};

// The time is aligned over all the rows of a series that have one, including those without formants, so that a missing
// measurement at the onset does not shift the other ones. Time points that differ by less than PATH_TIME_TOLERANCE of the
// range are the same one: with times rounded to the millisecond, the tokens would otherwise be measured at slightly
// different normalized times, and the path would go back and forth between them.
//
// If time does not vary within the series (e.g. the year of birth of the speaker), or is categorical, the alignment of
// the options is ignored, and the only tracks are those of the units. The bins are ignored if time is categorical.
PathResult compute_paths(const PathInput &input, TrajectoryOptions options);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_PATH_HPP
