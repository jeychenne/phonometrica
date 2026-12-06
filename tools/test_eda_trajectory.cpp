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
 * Purpose: headless test of the data behind the Trajectory plot of the Explore tab (phon/gui/eda_trajectory.cpp):    *
 * tracks per series, time alignment, exact and binned time grids, and the mean with its Student t interval computed  *
 * over series.                                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <phon/gui/eda_trajectory.hpp>

using namespace phonometrica::eda;

static int g_failures = 0;
static const double NaN = std::numeric_limits<double>::quiet_NaN();

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool close(double a, double b, double eps = 1e-9)
{
	return std::abs(a - b) <= eps * std::max(1.0, std::abs(b));
}

int main()
{
	// Three series measured at 3 normalized time points, in two groups: series 10 and 11 in group 0, 12 in group 1.
	// Rows come in no particular order, and one row has a missing value.
	{
		TrajectoryInput in;
		//          series 10         series 11         series 12     missing
		in.x =      {0.5, 0.0, 1.0,   0.0, 0.5, 1.0,   0.0, 0.5, 1.0,  0.5};
		in.y =      {200, 100, 300,   120, 220, 320,   500, 600, 700,  NaN};
		in.series = {10,  10,  10,    11,  11,  11,    12,  12,  12,   11};
		in.group =  {0,   0,   0,     0,   0,   0,     1,   1,   1,    0};
		in.group_count = 2;
		auto res = compute_trajectories(in, {});

		check(res.has_series && !res.binned && res.grid_size == 3, "exact grid of 3 time points");
		check(res.point_count == 9, "missing value left out");
		check(res.cells.size() == 1 && res.cells[0].size() == 2, "one facet, two groups");
		auto &g0 = res.cells[0][0];
		check(g0.traces.size() == 2 && res.cells[0][1].traces.size() == 1, "one trace per series");
		check(g0.traces[0].x == std::vector<double>({0.0, 0.5, 1.0}), "trace sorted by time");
		check(g0.traces[0].rows == std::vector<intptr_t>({1, 0, 2}), "trace keeps source rows");
		check(g0.mean.size() == 3 && g0.mean[0].n == 2 && close(g0.mean[0].centre, 110), "mean over series");
		// sd of {100, 120} = 14.142..., t(0.975, 1) = 12.7062..., half width = t * sd / sqrt(2) = 127.062
		check(close(g0.mean[0].upper - g0.mean[0].centre, 12.706204736174705 * 10.0, 1e-6), "Student t interval");
		auto &g1 = res.cells[0][1];
		check(g1.mean[1].n == 1 && close(g1.mean[1].centre, 600) && std::isnan(g1.mean[1].lower),
		      "single series: mean without interval");
		check(close(res.x_min, 0) && close(res.x_max, 1) && close(res.trace_y_min, 100) && close(res.trace_y_max, 700),
		      "ranges of the points");
	}

	// A series measured more densely weighs no more than the others: series 1 has three values in the bin, series 2
	// has one.
	{
		TrajectoryInput in;
		in.x = {0.0, 0.0, 0.0, 0.0};
		in.y = {10, 10, 10, 30};
		in.series = {1, 1, 1, 2};
		auto res = compute_trajectories(in, {});
		check(res.cells[0][0].mean[0].n == 2 && close(res.cells[0][0].mean[0].centre, 20), "series averaged first");
	}

	// Without series: no traces, each row is an observation.
	{
		TrajectoryInput in;
		in.x = {0.0, 0.0, 0.0, 0.0};
		in.y = {10, 10, 10, 30};
		auto res = compute_trajectories(in, {});
		check(!res.has_series && res.cells[0][0].traces.empty(), "no series, no traces");
		check(res.cells[0][0].mean[0].n == 4 && close(res.cells[0][0].mean[0].centre, 15), "rows as observations");
	}

	// Alignment: series measured in absolute time (s), at different times and durations.
	{
		TrajectoryInput in;
		in.x = {1.00, 1.10, 1.20,   5.00, 5.05, 5.10};
		in.y = {1, 2, 3,            4, 5, 6};
		in.series = {0, 0, 0, 1, 1, 1};

		TrajectoryOptions opt;
		opt.alignment = TimeAlignment::FromOnset;
		auto res = compute_trajectories(in, opt);
		check(close(res.cells[0][0].traces[0].x.front(), 0) && close(res.cells[0][0].traces[1].x.back(), 0.1),
		      "alignment from onset");

		opt.alignment = TimeAlignment::Normalized;
		res = compute_trajectories(in, opt);
		auto &t = res.cells[0][0].traces;
		check(close(t[0].x[1], 0.5) && close(t[1].x[2], 1.0), "normalized alignment");
		check(!res.binned && res.grid_size == 3 && res.cells[0][0].mean[1].n == 2,
		      "normalized points fall on the same grid");
	}

	// Many distinct time values: equal-width bins.
	{
		TrajectoryInput in;
		for (int i = 0; i < 200; i++)
		{
			in.x.push_back(i / 199.0);
			in.y.push_back(i);
			in.series.push_back(i % 4);
		}
		auto res = compute_trajectories(in, {});
		check(res.binned && res.grid_size == 20, "automatic binning into 20 bins");
		check(close(res.cells[0][0].mean[0].x, 0.025), "bin centre");
		int total = 0;
		for (auto &m : res.cells[0][0].mean) total += m.n;
		check(total == 20 * 4, "each series in each bin once");

		TrajectoryOptions opt;
		opt.bins = 5;
		res = compute_trajectories(in, opt);
		check(res.binned && res.grid_size == 5 && res.cells[0][0].mean.back().n == 4, "explicit number of bins");
	}

	// Facets and dropped rows: the grid is shared by every cell.
	{
		TrajectoryInput in;
		in.x = {0, 1, 0, 1, 2};
		in.y = {1, 2, 3, 4, 5};
		in.series = {0, 0, 1, 1, 2};
		in.facet = {0, 0, 1, 1, -1};
		in.facet_count = 2;
		auto res = compute_trajectories(in, {});
		check(res.cells.size() == 2 && res.point_count == 4, "facets, row without facet left out");
		check(res.grid_size == 2 && res.cells[1][0].mean.size() == 2 && close(res.cells[1][0].mean[1].centre, 4),
		      "grid shared across facets");
	}

	// Median: robust to an outlying series (e.g. a pitch doubling), with an order-statistic interval.
	{
		TrajectoryInput in;
		for (int s = 0; s < 10; s++)
		{
			in.x.push_back(0.0);
			in.y.push_back(s < 9 ? s + 1 : 1000);
			in.series.push_back(s);
		}
		TrajectoryOptions opt;
		opt.statistic = TrajectoryStatistic::Median;
		auto res = compute_trajectories(in, opt);
		auto &m = res.cells[0][0].mean[0];
		check(m.n == 10 && close(m.centre, 5.5), "median of the series");
		// n = 10 at 95%: P(B <= 1) = 11/1024 <= 0.025 < P(B <= 2), so the interval is [x(2), x(9)].
		check(close(m.lower, 2) && close(m.upper, 9), "order-statistic interval of the median");
		check(close(m.q1, 3.25) && close(m.q3, 7.75), "quartiles (type 7)");
		check(close(res.mean_y_max, 9), "range of the median and its interval");

		opt.statistic = TrajectoryStatistic::Mean;
		res = compute_trajectories(in, opt);
		check(close(res.cells[0][0].mean[0].centre, 104.5), "mean pulled by the outlier");

		// Too few values for a 95% interval of the median (fewer than 6).
		in.x.resize(5);
		in.y.resize(5);
		in.series.resize(5);
		opt.statistic = TrajectoryStatistic::Median;
		res = compute_trajectories(in, opt);
		check(close(res.cells[0][0].mean[0].centre, 3) && std::isnan(res.cells[0][0].mean[0].lower),
		      "median without interval for 5 values");
	}

	// Nothing to plot.
	{
		TrajectoryInput in;
		in.x = {NaN};
		in.y = {1};
		auto res = compute_trajectories(in, {});
		check(res.point_count == 0 && res.grid_size == 0 && std::isnan(res.x_min), "empty input");
	}

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
