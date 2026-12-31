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

	// Tokens with other numbers of points: they are interpolated at the time points of most of the data.
	{
		TrajectoryInput in;
		auto add = [&](intptr_t series, const std::vector<double> &x, const std::vector<double> &y) {
			for (size_t i = 0; i < x.size(); i++)
			{
				in.x.push_back(x[i]);
				in.y.push_back(y[i]);
				in.series.push_back(series);
			}
		};
		add(0, {0, 1, 2, 3, 4}, {10, 12, 14, 12, 10});
		add(1, {5, 6, 7, 8, 9}, {20, 22, 24, 22, 20});
		add(2, {0, 1, 3, 4}, {30, 32, 32, 30});      // no measurement in the middle: nothing is interpolated there
		add(3, {0, 1, 2, 3}, {40, 43, 46, 40});      // times 0, 1/3, 2/3, 1
		add(4, {2}, {50});                           // a single point is at 0
		TrajectoryOptions opt;
		opt.alignment = TimeAlignment::Normalized;
		auto res = compute_trajectories(in, opt);
		auto &m = res.cells[0][0].mean;
		check(!res.binned && res.grid_size == 5 && m.size() == 5 && close(m[1].x, 0.25) && close(m[3].x, 0.75),
		      "incomplete tracks: time points of most of the data");
		if (m.size() == 5)
		{
			check(m[0].n == 5 && m[1].n == 4 && m[2].n == 3 && m[4].n == 4, "incomplete tracks: number of tracks at each point");
			check(close(m[0].centre, 30) && close(m[1].centre, (12 + 22 + 32 + 42.25) / 4) && close(m[2].centre, (14 + 24 + 44.5) / 3)
			      && close(m[3].centre, (12 + 22 + 32 + 44.5) / 4) && close(m[4].centre, 25), "incomplete tracks: means");
		}
		check(res.cells[0][0].traces[3].x.size() == 4 && close(res.cells[0][0].traces[3].x[1], 1.0 / 3), "incomplete tracks: traces as measured");

		in.unit = std::vector<int>(in.x.size(), 0);
		for (size_t i = 10; i < in.unit.size(); i++) in.unit[i] = 1;
		res = compute_trajectories(in, opt);
		auto &pooled = res.cells[0][0].mean;
		check(pooled.size() == 5 && pooled[1].units == 2 && close(pooled[1].centre, ((12 + 22) / 2.0 + (32 + 42.25) / 2) / 2),
		      "incomplete tracks: units");

		// From the onset, the times are not stretched: nothing is interpolated.
		in.unit.clear();
		opt.alignment = TimeAlignment::FromOnset;
		res = compute_trajectories(in, opt);
		check(res.grid_size == 5 && res.cells[0][0].mean[4].n == 3, "incomplete tracks from the onset: measured points only");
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

	// Units: the mean track of each unit, then the mean of the units. (R: aggregate(y ~ unit + x, d, mean), then t.test()
	// and median() at each time.) Units 0 to 3 have 5, 2, 2 and 1 series; one series of unit 1 lacks the last point, and
	// the only one of unit 3 the first.
	{
		TrajectoryInput in;
		in.series = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9};
		in.unit = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3};
		in.x = {0, 0.5, 1, 0, 0.5, 1, 0, 0.5, 1, 0, 0.5, 1, 0, 0.5, 1, 0, 0.5, 0, 0.5, 1, 0, 0.5, 1, 0, 0.5, 1, 0.5, 1};
		in.y = {131.4, 124, 136.5, 117.9, 125.1, 135.3, 123.7, 129.4, 140.8, 130.9, 131.8, 153.6, 131.4, 131.6, 149.5,
		        137.3, 140.5, 135, 149.9, 159.2, 153.5, 166.5, 163.1, 156.4, 160.9, 173.8, 170.1, 183.6};
		struct Expected { double x; int n, units; double mean, sd, lower, upper, median; };
		const Expected expected[] = {
			{ 0, 9, 3, 139.386666666667, 14.2239246810904, 104.052478957274, 174.72085437606, 136.15 },
			{ 0.5, 10, 4, 151.845, 18.872804949627, 121.81415580886, 181.87584419114, 154.45 },
			{ 1, 9, 4, 163.5975, 16.9459343698324, 136.632736887573, 190.562263112427, 163.825 },
		};
		auto res = compute_trajectories(in, {});
		TrajectoryOptions opt;
		opt.statistic = TrajectoryStatistic::Median;
		auto med = compute_trajectories(in, opt);
		bool counts = true, values = true;
		for (size_t k = 0; k < 3; k++)
		{
			auto &e = expected[k];
			auto &m = res.cells[0][0].mean[k];
			counts = counts && close(m.x, e.x) && m.n == e.n && m.units == e.units;
			values = values && close(m.centre, e.mean, 1e-12) && close(m.sd, e.sd, 1e-12) && close(m.lower, e.lower, 1e-12)
			         && close(m.upper, e.upper, 1e-12) && close(med.cells[0][0].mean[k].centre, e.median, 1e-12);
		}
		check(counts, "units: number of series and of units at each time");
		check(values, "units: mean, SD, interval and median, as in R");
		auto &traces = res.cells[0][0].traces;
		check(traces.size() == 4 && traces[0].unit == 0 && traces[0].rows.empty() && close(traces[0].y[0], 127.06),
		      "units: the traces are the mean tracks of the units");
		check(traces.size() == 4 && traces[3].x == std::vector<double>({0.5, 1.0}), "units: a missing time point is left out");
		check(close(res.trace_y_min, 127.06) && close(res.trace_y_max, 183.6), "units: range of the mean tracks");

		// Without series, the rows of a unit are averaged.
		TrajectoryInput rows;
		rows.x = {0, 0, 0};
		rows.y = {10, 20, 45};
		rows.unit = {0, 0, 1};
		auto averaged = compute_trajectories(rows, {});
		auto &m = averaged.cells[0][0].mean[0];
		check(m.n == 3 && m.units == 2 && close(m.centre, 30), "units without series");
	}

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
