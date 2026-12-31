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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

#include <phon/gui/eda_stats.hpp>
#include <phon/gui/eda_table.hpp>

namespace phonometrica::eda {

namespace {

constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

// The smallest value of the cells that have observations, or with sign = -1, the opposite of the largest one.
double extreme(const TableResult &table, CellValue kind, double sign)
{
	double result = NaN;
	for (auto &facet : table.cells)
		for (auto &row : facet)
			for (auto &cell : row)
			{
				const double v = sign * cell.value(kind);
				if (cell.n > 0 && !std::isnan(v) && !(v >= result)) result = v;
			}
	return result;
}

} // namespace


double TableCell::value(CellValue kind) const
{
	switch (kind)
	{
	case CellValue::Count:         return n;
	case CellValue::RowPercent:    return row_percent;
	case CellValue::ColumnPercent: return column_percent;
	case CellValue::Mean:          return mean;
	}
	return NaN;
}

double TableResult::minimum(CellValue kind) const
{
	return extreme(*this, kind, 1);
}

double TableResult::maximum(CellValue kind) const
{
	return -extreme(*this, kind, -1);
}

TableResult compute_table(const TableInput &input)
{
	TableResult result;
	const int nf = std::max(1, input.facet.empty() ? 1 : input.facet_count);
	const int nr = std::max(0, input.row_count);
	const int nc = std::max(0, input.column_count);
	const bool means = !input.value.empty();
	const bool pooled = means && !input.unit.empty();
	result.cells.assign(size_t(nf), std::vector<std::vector<TableCell>>(size_t(nr), std::vector<TableCell>(size_t(nc))));

	// The observations of each cell (facet, row, column), or those of each of its units.
	std::map<std::tuple<int, int, int>, std::map<int, std::pair<double, int>>> units;
	std::map<std::tuple<int, int, int>, std::vector<double>> values;

	for (size_t i = 0; i < input.row.size() && i < input.column.size(); i++)
	{
		const int r = input.row[i], c = input.column[i];
		const int f = input.facet.empty() ? 0 : (i < input.facet.size() ? input.facet[i] : -1);
		const int u = !pooled ? 0 : (i < input.unit.size() ? input.unit[i] : -1);
		if (r < 0 || r >= nr || c < 0 || c >= nc || f < 0 || f >= nf || u < 0) continue;
		if (means)
		{
			const double v = (i < input.value.size()) ? input.value[i] : NaN;
			if (!std::isfinite(v)) continue;
			if (pooled)
			{
				auto &unit = units[{ f, r, c }][u];
				unit.first += v;
				unit.second++;
			}
			else values[{ f, r, c }].push_back(v);
		}
		result.cells[size_t(f)][size_t(r)][size_t(c)].n++;
		result.count++;
	}
	for (auto &[position, cell] : units)
		for (auto &[u, unit] : cell) values[position].push_back(unit.first / unit.second);

	for (int f = 0; f < nf; f++)
	{
		auto &table = result.cells[size_t(f)];
		std::vector<int> row_totals(size_t(nr), 0), column_totals(size_t(nc), 0);
		for (size_t r = 0; r < size_t(nr); r++)
			for (size_t c = 0; c < size_t(nc); c++)
			{
				row_totals[r] += table[r][c].n;
				column_totals[c] += table[r][c].n;
			}
		for (int r = 0; r < nr; r++)
			for (int c = 0; c < nc; c++)
			{
				auto &cell = table[size_t(r)][size_t(c)];
				const int in_row = row_totals[size_t(r)], in_column = column_totals[size_t(c)];
				cell.row_percent = (in_row > 0) ? 100.0 * cell.n / in_row : NaN;
				cell.column_percent = (in_column > 0) ? 100.0 * cell.n / in_column : NaN;
				MeanStatistics s;
				auto it = values.find({ f, r, c });
				if (it != values.end())
				{
					s = mean_statistics(it->second, 0.95);
					if (pooled) cell.units = int(it->second.size());
				}
				cell.mean = s.mean;
				cell.sd = s.sd;
			}
	}
	return result;
}

} // namespace phonometrica::eda
