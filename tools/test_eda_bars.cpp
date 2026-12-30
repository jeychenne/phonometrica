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
 * Purpose: headless test of the data behind the bar charts of the Explore tab (phon/gui/eda_bars.cpp): counts and    *
 * shares per cell, and means with their standard deviation, standard error and Student t interval.                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <phon/gui/eda_bars.hpp>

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
	// Counts and shares: 2 categories × 2 groups, one row left out (no group).
	{
		BarInput in;
		in.category = {0, 0, 0, 1, 1, 1, 0};
		in.group =    {0, 0, 1, 1, 1, 1, -1};
		in.category_count = 2;
		in.group_count = 2;
		auto res = compute_bars(in);
		auto &f = res.cells[0];
		check(!res.means && f[0][0].n == 2 && f[1][0].n == 1 && f[0][1].n == 0 && f[1][1].n == 3, "counts per cell");
		check(close(f[0][0].share, 2.0 / 3) && close(f[1][0].share, 1.0 / 3) && close(f[1][1].share, 1.0),
		      "shares within each category");
		check(close(f[0][1].share, 0.0), "empty cell has a zero share");
	}

	// Shares are computed within each facet.
	{
		BarInput in;
		in.category = {0, 0, 0};
		in.group = {0, 1, 1};
		in.facet = {0, 0, 1};
		in.category_count = 1;
		in.group_count = 2;
		in.facet_count = 2;
		auto res = compute_bars(in);
		check(close(res.cells[0][0][0].share, 0.5) && close(res.cells[1][1][0].share, 1.0) &&
		      close(res.cells[1][0][0].share, 0.0), "shares per facet");
	}

	// Means: category 0 has {1, 2, 3, 4}, category 1 has {10} and a missing value.
	{
		BarInput in;
		in.category = {0, 0, 0, 0, 1, 1};
		in.category_count = 2;
		in.y = {1, 2, 3, 4, 10, NaN};
		auto res = compute_bars(in);
		auto &c0 = res.cells[0][0][0];
		auto &c1 = res.cells[0][0][1];
		double sd = std::sqrt(5.0 / 3.0);
		check(res.means && c0.n == 4 && close(c0.mean, 2.5) && close(c0.sd, sd), "mean and SD");
		check(close(c0.se, sd / 2), "standard error");
		// t(0.975, 3) = 3.182446305284263
		check(close(c0.upper - c0.mean, 3.182446305284263 * sd / 2, 1e-9), "Student t interval");
		check(c1.n == 1 && close(c1.mean, 10) && std::isnan(c1.sd) && std::isnan(c1.lower),
		      "single value: mean without spread, missing value left out");

		auto [lo, hi] = error_bounds(c0, ErrorBar::SE);
		check(close(lo, 2.5 - sd / 2) && close(hi, 2.5 + sd / 2), "SE error bar");
		std::tie(lo, hi) = error_bounds(c0, ErrorBar::SD);
		check(close(lo, 2.5 - sd) && close(hi, 2.5 + sd), "SD error bar");
		std::tie(lo, hi) = error_bounds(c0, ErrorBar::None);
		check(std::isnan(lo) && std::isnan(hi), "no error bar");
	}

	// Negative means (e.g. residuals) are kept as they are.
	{
		BarInput in;
		in.category = {0, 0};
		in.category_count = 1;
		in.y = {-3, -1};
		auto res = compute_bars(in);
		check(close(res.cells[0][0][0].mean, -2), "negative mean");
	}

	// Units: the means of the units' means.
	// (R: aggregate(y ~ unit + category + group, d, mean), then t.test() on the values of each cell.) Six units with 2 to
	// 14 rows; unit 1 has no row in category 2, where group 1 has a single unit.
	{
		BarInput in;
		in.unit = {2, 4, 0, 3, 5, 3, 2, 2, 2, 0, 0, 1, 4, 2, 5, 0, 3, 2, 4, 1, 2, 4, 0, 1, 2, 2, 2, 3, 2, 4, 4, 4, 4, 2, 2,
		        2, 4, 0, 3, 4, 0};
		in.category = {0, 1, 1, 1, 0, 2, 2, 1, 1, 1, 2, 1, 0, 0, 1, 2, 2, 0, 1, 0, 1, 1, 0, 0, 2, 1, 2, 0, 2, 0, 0, 0, 2, 0, 0,
		        1, 1, 1, 1, 0, 1};
		in.group = {1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1,
		        0, 1, 1, 1, 1, 0};
		in.y = {110.2, 129.6, 80.7, 109, 97.9, 109.5, 127, 114.9, 111.1, 87.6, 96, 116.1, 127.6, 90.1, 112.3, 110.5,
		        121.3, 79.9, 133.8, 97.3, 108.2, 142.9, 85.7, 118.2, 128.7, 110.6, 119.5, 71.7, 120.6, 117.2, 140.8,
		        126.7, 150, 112.8, 90.5, 126.9, 135.8, 88, 98.5, 112.9, 89.3};
		in.category_count = 3;
		in.group_count = 2;
		struct Expected { int g, c, n, units; double mean, sd, lower, upper; };
		const Expected expected[] = {
			{ 0, 0, 5, 3, 114.133333333333, 16.9394017997488, 72.0535265080859, 156.213140158581 },
			{ 0, 1, 9, 6, 113.541666666667, 15.7409788979805, 97.0225224042753, 130.060810929058 },
			{ 0, 2, 7, 4, 123.325, 19.8252574594464, 91.7785913234433, 154.871408676557 },
			{ 1, 0, 10, 5, 94.575, 17.3093002458216, 73.0826650506637, 116.067334949336 },
			{ 1, 1, 8, 4, 107.045833333333, 20.1540335775359, 74.9762684856369, 139.11539818103 },
			{ 1, 2, 2, 1, 123.25, NaN, NaN, NaN },
		};
		auto same = [](double a, double b) { return (std::isnan(a) && std::isnan(b)) || close(a, b, 1e-12); };
		auto res = compute_bars(in);
		bool counts = true, values = true;
		for (auto &e : expected)
		{
			auto &cell = res.cells[0][size_t(e.g)][size_t(e.c)];
			counts = counts && cell.n == e.n && cell.units == e.units;
			values = values && same(cell.mean, e.mean) && same(cell.sd, e.sd) && same(cell.lower, e.lower) && same(cell.upper, e.upper);
			values = values && same(cell.se, e.sd / std::sqrt(double(e.units)));
		}
		check(counts, "units: number of rows and of units per cell");
		check(values, "units: mean, SD, SE and interval, as in R");
		bool gap = false;
		for (auto &track : res.tracks[0][0])
			if (track.unit == 1) gap = std::isnan(track.y[2]) && !std::isnan(track.y[1]);
		check(gap && res.tracks[0][0].size() == 6, "units: a line per unit, with a gap for a missing category");

		// One row per unit and cell: the same as without units.
		BarInput one;
		one.category = {0, 0, 0};
		one.category_count = 1;
		one.y = {1, 2, 4};
		auto plain = compute_bars(one).cells[0][0][0];
		one.unit = {2, 0, 1};
		auto units = compute_bars(one).cells[0][0][0];
		check(close(plain.mean, units.mean, 1e-15) && close(plain.lower, units.lower, 1e-14) && plain.units == 0 && units.units == 3,
		      "units: with a row each, the statistics of the rows");

		one.unit = {0, 0, -1};
		auto left_out = compute_bars(one).cells[0][0][0];
		check(left_out.n == 2 && left_out.units == 1 && close(left_out.mean, 1.5), "units: a row without a unit is left out");
	}

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
