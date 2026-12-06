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

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
