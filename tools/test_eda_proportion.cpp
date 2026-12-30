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
 * Purpose: headless test of the data behind the Proportion plot of the Explore tab (phon/gui/eda_proportion.cpp):     *
 * counts, Wilson intervals, and means of the proportions of the units (e.g. the speakers).                            *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <phon/gui/eda_proportion.hpp>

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
	// The two values of a binary variable.
	{
		auto b = binary_values({1, NaN, 0, 1, 1});
		check(b.valid() && b.failure == 0 && b.success == 1, "binary variable coded 0/1");
		b = binary_values({1, 2, 2});
		check(b.valid() && b.success == 2, "the larger value is the success");
		check(binary_values({1, 1}).count == 1 && !binary_values({1, 1}).valid(), "a single value");
		check(binary_values({0, 1, 2, 3}).count == 3, "more than two values");
		check(binary_values({}).count == 0, "no value");
	}

	// Wilson intervals. (R: prop.test(k, n, correct = FALSE)$conf.int)
	{
		ProportionInput in;
		for (int i = 0; i < 20; i++) { in.category.push_back(0); in.y.push_back(i < 7 ? 1 : 0); }
		for (int i = 0; i < 5; i++) { in.category.push_back(1); in.y.push_back(0); }
		in.category.push_back(1);
		in.y.push_back(NaN);
		in.category_count = 3;
		auto res = compute_proportions(in);
		auto &c = res.cells[0][0];
		check(c[0].n == 20 && c[0].k == 7 && close(c[0].p, 0.35), "counts and proportion");
		check(close(c[0].lower, 0.181191824101082, 1e-12) && close(c[0].upper, 0.567145723314764, 1e-12), "Wilson interval, as in R");
		check(c[1].n == 5 && c[1].k == 0 && std::abs(c[1].lower) < 1e-12 && close(c[1].upper, 0.434482464783175, 1e-12),
		      "Wilson interval of a proportion of 0; missing value left out");
		check(c[2].n == 0 && std::isnan(c[2].p) && std::isnan(c[2].lower), "empty cell");
		check(c[0].units == 0 && res.tracks[0][0].empty(), "no units");
	}

	// Groups and facets.
	{
		ProportionInput in;
		in.category = {0, 0, 0, 0};
		in.group = {0, 1, 1, -1};
		in.facet = {0, 0, 1, 0};
		in.y = {2, 1, 2, 2};
		in.success = 2;
		in.category_count = 1;
		in.group_count = in.facet_count = 2;
		auto res = compute_proportions(in);
		check(res.cells[0][0][0].k == 1 && res.cells[0][1][0].n == 1 && res.cells[0][1][0].k == 0 && res.cells[1][1][0].k == 1
		      && res.cells[1][0][0].n == 0, "cells per facet and group");
	}

	// Units: the means of the units' proportions, with a Student t interval cut at 0 and 1.
	// (R: aggregate(k ~ unit + category + group, d, mean), then t.test() on the values of each cell.) Six units with 2 to
	// 14 rows; unit 1 has no row in category 2, where group 1 has a single unit.
	{
		ProportionInput in;
		in.unit = {2, 4, 0, 3, 5, 3, 2, 2, 2, 0, 0, 1, 4, 2, 5, 0, 3, 2, 4, 1, 2, 4, 0, 1, 2, 2, 2, 3, 2, 4, 4, 4, 4, 2, 2,
		        2, 4, 0, 3, 4, 0};
		in.category = {0, 1, 1, 1, 0, 2, 2, 1, 1, 1, 2, 1, 0, 0, 1, 2, 2, 0, 1, 0, 1, 1, 0, 0, 2, 1, 2, 0, 2, 0, 0, 0, 2, 0, 0,
		        1, 1, 1, 1, 0, 1};
		in.group = {1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 1,
		        0, 1, 1, 1, 1, 0};
		in.y = {1, 1, 0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1,
		        1, 1, 1, 0, 1, 0};
		in.category_count = 3;
		in.group_count = 2;
		struct Expected { int g, c, n, units; double p, sd, lower, upper; };
		const Expected expected[] = {
			{ 0, 0, 5, 3, 0.555555555555556, 0.509175077217316, 0, 1 },
			{ 0, 1, 9, 6, 0.666666666666667, 0.516397779494322, 0.124740432502177, 1 },
			{ 0, 2, 7, 4, 0.75, 0.288675134594813, 0.29065344224073, 1 },
			{ 1, 0, 10, 5, 0.45, 0.447213595499958, 0, 1 },
			{ 1, 1, 8, 4, 0.333333333333333, 0.471404520791032, 0, 1 },
			{ 1, 2, 2, 1, 0.5, NaN, NaN, NaN },
		};
		auto same = [](double a, double b) { return (std::isnan(a) && std::isnan(b)) || close(a, b, 1e-12); };
		auto res = compute_proportions(in);
		bool counts = true, values = true;
		for (auto &e : expected)
		{
			auto &cell = res.cells[0][size_t(e.g)][size_t(e.c)];
			counts = counts && cell.n == e.n && cell.units == e.units;
			values = values && same(cell.p, e.p) && same(cell.lower, e.lower) && same(cell.upper, e.upper);
		}
		check(counts, "units: number of rows and of units per cell");
		check(values, "units: mean proportion and interval, as in R");
		check(res.tracks[0][0].size() == 6 && std::isnan(res.tracks[0][0][1].y[2]), "units: a line per unit, with a gap");
	}

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nAll checks passed\n");
	return g_failures ? 1 : 0;
}
