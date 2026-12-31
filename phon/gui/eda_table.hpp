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
 * Purpose: the data behind the heatmaps of the Explore tab: a table of two categorical variables, with the number of  *
 * observations of each cell, their percentages of the row and of the column, and the mean of a numeric variable.      *
 * With units (e.g. speakers), the mean of a cell is that of the units' own means. The computation has no GUI          *
 * dependency, so that it can be tested on its own.                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_TABLE_HPP
#define PHONOMETRICA_GUI_EDA_TABLE_HPP

#include <vector>

namespace phonometrica::eda {

// What the cells of the table show.
enum class CellValue
{
	Count,
	RowPercent,      // the count over the total of its row in the panel, from 0 to 100
	ColumnPercent,   // likewise for its column
	Mean             // the mean of a numeric variable
};

struct TableInput
{
	// Row and column of each observation; a negative index leaves it out.
	std::vector<int> row;
	std::vector<int> column;
	int row_count = 0;
	int column_count = 0;

	// Facet of each observation: each facet has a table of its own, with the same rows and columns. Empty: a single one.
	std::vector<int> facet;
	int facet_count = 1;

	// The numeric variable whose mean is taken (NaN: the observation is left out). Empty: no means.
	std::vector<double> value;

	// The unit of each observation (e.g. the speaker), for means: the observations of each unit are averaged first in each
	// cell, so that every unit has the same weight. Empty: no units. A negative index leaves the observation out.
	std::vector<int> unit;
};

// A statistic that cannot be computed is NaN: all of them, but the count, in a cell without observations.
struct TableCell
{
	int n = 0;               // number of observations (with a value, for means)
	int units = 0;           // number of units (0 without units)
	double row_percent = 0;
	double column_percent = 0;
	double mean = 0;
	double sd = 0;           // of the observations, or of the units' means

	double value(CellValue kind) const;
};

struct TableResult
{
	// cells[facet][row][column]
	std::vector<std::vector<std::vector<TableCell>>> cells;
	int count = 0;   // number of observations used

	// The smallest and the largest value of the cells that have observations, over the facets (NaN if there are none).
	double minimum(CellValue kind) const;
	double maximum(CellValue kind) const;
};

TableResult compute_table(const TableInput &input);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_TABLE_HPP
