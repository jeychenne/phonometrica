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
 * Purpose: headless test of the data behind the heatmaps of the Explore tab (phon/gui/eda_table.cpp), against         *
 * prop.table() and tapply() in R 4.                                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <phon/gui/eda_table.hpp>

using namespace phonometrica::eda;

static int g_failures = 0;
static const double NaN = std::numeric_limits<double>::quiet_NaN();

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

// The cells of a facet, row by row, are the expected ones (NaN: no value).
static bool same(const TableResult &res, double (*value)(const TableCell &), const std::vector<double> &expected, size_t facet = 0)
{
	std::vector<double> found;
	for (auto &row : res.cells[facet])
		for (auto &cell : row) found.push_back(value(cell));
	if (found.size() != expected.size()) return false;
	for (size_t i = 0; i < found.size(); i++)
	{
		if (std::isnan(found[i]) != std::isnan(expected[i])) return false;
		if (std::abs(found[i] - expected[i]) > 1e-9 * std::max(1.0, std::abs(expected[i]))) return false;
	}
	return true;
}

int main()
{
	// d <- data.frame(row = (i*i + i%/%7) %% 3, col = (i*7 + i%/%5) %% 4, facet = i%/%30, unit = (i%/%3) %% 5,
	//                 y = 100 + (i*37) %% 50 + i/10)   with i <- 0:59, without the rows of the cell (1, 2)
	TableInput in;
	in.row_count = 3;
	in.column_count = 4;
	std::vector<int> facet, unit;
	std::vector<double> y;
	for (int i = 0; i < 60; i++)
	{
		const int r = (i * i + i / 7) % 3, c = (i * 7 + i / 5) % 4;
		if (r == 1 && c == 2) continue;
		in.row.push_back(r);
		in.column.push_back(c);
		facet.push_back(i / 30);
		unit.push_back((i / 3) % 5);
		y.push_back(100 + (i * 37) % 50 + i / 10.0);
	}
	auto n = [](const TableCell &c) { return double(c.n); };
	auto units = [](const TableCell &c) { return double(c.units); };
	auto by_row = [](const TableCell &c) { return c.row_percent; };
	auto by_column = [](const TableCell &c) { return c.column_percent; };
	auto mean = [](const TableCell &c) { return c.mean; };
	auto sd = [](const TableCell &c) { return c.sd; };

	auto res = compute_table(in);
	// table(row, col), prop.table(., 1) and prop.table(., 2)
	check(res.count == int(y.size()) && same(res, n, { 9, 4, 4, 5, 7, 3, 0, 4, 8, 5, 4, 3 }), "counts");
	check(same(res, by_row, { 100. * 9 / 22, 100. * 4 / 22, 100. * 4 / 22, 100. * 5 / 22, 50, 21.4285714285714, 0, 28.5714285714286,
	                          40, 25, 20, 15 }), "percentages of the rows");
	check(same(res, by_column, { 37.5, 100. / 3, 50, 41.6666666666667, 29.1666666666667, 25, 0, 100. / 3, 100. / 3,
	                             41.6666666666667, 50, 25 }), "percentages of the columns");
	check(res.minimum(CellValue::Count) == 3 && res.maximum(CellValue::Count) == 9
	      && res.minimum(CellValue::RowPercent) == 15 && res.maximum(CellValue::RowPercent) == 50,
	      "range of the values, without the empty cells");
	check(std::isnan(res.minimum(CellValue::Mean)) && std::isnan(res.cells[0][0][0].mean), "no means without a variable");

	// tapply(y, list(row, col), mean) and sd
	in.value = y;
	in.value.push_back(NaN);
	in.row.push_back(1);      // the only observation of the empty cell has no value
	in.column.push_back(2);
	res = compute_table(in);
	check(same(res, n, { 9, 4, 4, 5, 7, 3, 0, 4, 8, 5, 4, 3 }), "a missing value is left out");
	check(same(res, mean, { 127.5111111111111, 125.925, 128.325, 128.8, 134.8714285714286, 124.3, NaN, 125.1, 121.8875, 130.4, 122.7,
	                        131.2666666666667 }), "means");
	check(same(res, sd, { 17.2716852424, 19.7246672976, 18.1538563396, 8.92048204975, 13.3321308982, 21, NaN, 17.1804152065,
	                      15.2914016456, 13.2353692808, 12.7213730915, 21.3326822817 }), "standard deviations");
	check(std::abs(res.minimum(CellValue::Mean) - 121.8875) < 1e-9 && std::abs(res.maximum(CellValue::Mean) - 134.8714285714286) < 1e-9,
	      "range of the means");

	// The means of the units first: aggregate(y ~ unit + row + col, d, mean)
	in.unit = unit;
	in.unit.push_back(0);
	res = compute_table(in);
	check(same(res, units, { 4, 3, 3, 3, 4, 3, 0, 3, 4, 3, 3, 3 }), "number of units");
	check(same(res, mean, { 126.975, 127.55, 127.783333333333, 131.266666666667, 131.404166666667, 124.3, NaN, 126.183333333333,
	                        119.991666666667, 128.3, 123.783333333333, 131.266666666667 }), "means of the units");
	check(same(res, sd, { 11.9619187424, 21.7413776012, 4.41823871394, 10.7072794553, 12.8842738984, 21, NaN, 14.2529236767,
	                      13.5490706255, 9.31061222477, 11.8594196036, 21.3326822817 }), "standard deviations of the units' means");
	in.unit.clear();

	// Facets: a table each.
	in.facet = facet;
	in.facet.push_back(0);
	in.facet_count = 2;
	res = compute_table(in);
	check(same(res, by_row, { 45.4545454545455, 9.09090909090909, 18.1818181818182, 27.2727272727273, 57.1428571428571,
	                          14.2857142857143, 0, 28.5714285714286, 100. / 3, 44.4444444444444, 11.1111111111111, 11.1111111111111 }),
	      "percentages within a facet");
	check(same(res, mean, { 135.225, 130.8, 115.45, 124.35, 132.933333333333, 134.8, NaN, 124.35, 124.34, 116.3, 127.033333333333,
	                        142.85 }, 1), "means within a facet");
	check(std::abs(res.minimum(CellValue::Mean) - 103.3) < 1e-9 && std::abs(res.maximum(CellValue::Mean) - 142.85) < 1e-9,
	      "range over the facets");

	// Rows left out, and a row of the table without observations.
	{
		TableInput t;
		t.row = { 0, 0, -1, 5 };
		t.column = { 0, 1, 0, 0 };
		t.row_count = 2;
		t.column_count = 2;
		auto r = compute_table(t);
		check(r.count == 2 && same(r, by_row, { 50, 50, NaN, NaN }) && same(r, by_column, { 100, 100, 0, 0 }),
		      "rows left out, and an empty row");
		check(compute_table({}).count == 0 && std::isnan(compute_table({}).maximum(CellValue::Count)), "no data");
	}

	std::printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
