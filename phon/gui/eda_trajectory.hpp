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
 * Purpose: data behind the Trajectory plot of the Explore tab: one track per series (e.g. the f0 or formant values    *
 * of one match of a concordance in long layout, over time), and the mean track of each group with a confidence      *
 * interval. The computation has no GUI dependency, so that it can be tested on its own.                              *
 *                                                                                                                     *
 * The central track (mean or median) is computed over series, not over rows: within each time point (or time bin),  *
 * the values of a series are first averaged, then the mean or median of those series values is taken. A series       *
 * measured more densely (e.g. a longer token measured every 5 ms) thus weighs no more than the others. Without        *
 * series, each row counts as one observation. The interval of the mean is a Student t interval; that of the median   *
 * is the distribution-free interval between two order statistics, whose coverage (from the binomial distribution)    *
 * is at least the requested level. The median is robust to tracking errors such as pitch halving or doubling.        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_TRAJECTORY_HPP
#define PHONOMETRICA_GUI_EDA_TRAJECTORY_HPP

#include <cstdint>
#include <vector>

namespace phonometrica::eda {

// How the time values of each series are aligned before plotting.
enum class TimeAlignment
{
	AsIs,        // time values as they are
	FromOnset,   // time since the first point of the series
	Normalized   // time rescaled to [0, 1] within the series
};

struct TrajectoryInput
{
	// One entry per row; NaN marks a missing value (the row is then left out).
	std::vector<double> x;
	std::vector<double> y;

	// Series id of each row (rows sharing an id form one track). Empty: no series, so no tracks are built and each
	// row counts as one observation for the mean.
	std::vector<intptr_t> series;

	// Group and facet index of each row, in [0, group_count) and [0, facet_count). Empty: every row is in group 0
	// (resp. facet 0). A negative index leaves the row out.
	std::vector<int> group;
	std::vector<int> facet;
	int group_count = 1;
	int facet_count = 1;

	// Unit of each row (e.g. the speaker). At each time point, the values of the series of a unit are averaged, then
	// the central value is taken over the units, so that every unit has the same weight; the traces are the mean tracks
	// of the units. Empty: no units. A negative index leaves the row out.
	std::vector<int> unit;
};

// The central value drawn at each time point.
enum class TrajectoryStatistic
{
	Mean,
	Median
};

struct TrajectoryOptions
{
	TimeAlignment alignment = TimeAlignment::AsIs;   // ignored without series
	TrajectoryStatistic statistic = TrajectoryStatistic::Mean;
	int bins = 0;                // number of time bins for the mean; 0 = automatic
	double level = 0.95;         // confidence level of the interval of the mean or median
	int max_exact_points = 50;   // automatic: exact time points if there are at most this many distinct values...
	int default_bins = 20;       // ... and this many equal-width bins otherwise

	// Exact time points: values closer than this fraction of the range of the time are the same time point, whose time is
	// their mean. By default, only values that are equal but for the rounding of the alignment are merged.
	double tolerance = 0;

	// The times are proportions of each series. The central track then has the time points of most of the data, where the series
	// that were measured at other proportions are interpolated (see common_times). Always the case with TimeAlignment::Normalized;
	// for callers that normalize the time themselves. It has no effect with bins.
	bool proportions = false;
};

struct TrajectoryTrace
{
	// Points sorted by time, with the source row of each. The mean track of a unit has no source rows.
	std::vector<double> x;
	std::vector<double> y;
	std::vector<intptr_t> rows;
	int unit = -1;
};

struct TrajectoryMeanPoint
{
	double x = 0;       // time point, or centre of the time bin
	int n = 0;          // number of series (or rows, without series) with a value here
	int units = 0;      // number of units with a value here (0 without units); the statistics are those of the units
	double centre = 0;  // mean or median (see TrajectoryOptions::statistic); NaN when n == 0
	double sd = 0;      // standard deviation, NaN with fewer than 2 values
	double q1 = 0;      // quartiles (as R's quantile type 7), NaN when n == 0
	double q3 = 0;
	// Interval of the centre, NaN when it cannot be computed: fewer than 2 values for the mean, too few for an
	// interval at the requested level for the median (6 for 95%).
	double lower = 0;
	double upper = 0;
};

struct TrajectoryCell
{
	std::vector<TrajectoryTrace> traces;
	// The central track: one entry per point of the shared time grid (the same in every cell), so cells can be
	// compared directly.
	std::vector<TrajectoryMeanPoint> mean;
};

struct TrajectoryResult
{
	// cells[facet][group]
	std::vector<std::vector<TrajectoryCell>> cells;

	bool has_series = false;
	bool binned = false;   // true if the mean is computed over time bins rather than exact time points
	int grid_size = 0;     // number of points of the time grid
	int point_count = 0;   // number of rows used

	// Range of the plotted values (NaN if there are none): all the points, and the central track with its interval.
	double x_min, x_max;
	double trace_y_min, trace_y_max;
	double mean_y_min, mean_y_max;
};

TrajectoryResult compute_trajectories(const TrajectoryInput &input, const TrajectoryOptions &options);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_TRAJECTORY_HPP
