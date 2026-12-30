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
 * Purpose: data behind the bar charts of the Explore tab: the number of rows in each cell (facet × group × category), *
 * or, with a numeric variable, its mean in each cell with the standard deviation, the standard error and a Student t *
 * confidence interval. Shares (for 100 % bars) are the count of a cell over the count of its category in its facet.  *
 * With units (e.g. speakers), the means are those of the units' own means. The computation has no GUI dependency, so  *
 * that it can be tested on its own.                                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_BARS_HPP
#define PHONOMETRICA_GUI_EDA_BARS_HPP

#include <utility>
#include <vector>

#include <phon/gui/eda_stats.hpp>

namespace phonometrica::eda {

// What the error bars of a bar of means show.
enum class ErrorBar
{
	CI,   // confidence interval of the mean (Student t)
	SE,   // mean ± 1 standard error
	SD,   // mean ± 1 standard deviation
	None
};

struct BarInput
{
	// Category (X level) of each row, in [0, category_count); negative leaves the row out.
	std::vector<int> category;
	int category_count = 0;

	// Group and facet index of each row (see TrajectoryInput): empty means a single group (facet); a negative index
	// leaves the row out.
	std::vector<int> group;
	std::vector<int> facet;
	int group_count = 1;
	int facet_count = 1;

	// The numeric variable whose mean is taken, one value per row (NaN: the row is left out). Empty: bars of counts.
	std::vector<double> y;

	// The unit of each row (e.g. the speaker), for bars of means: the rows of each unit are averaged first, and the
	// statistics are those of the units' means, so that every unit has the same weight. Empty: the rows are the
	// observations. A negative index leaves the row out.
	std::vector<int> unit;
};

struct BarCell
{
	int n = 0;            // number of rows (with a value, for means)
	int units = 0;        // number of units (0 without units)
	double share = 0;     // n over the total of the category in the facet, in [0, 1]; NaN if that total is 0
	double mean = 0;      // the statistics of y (NaN when they cannot be computed: no value, or a single one for the others)
	double sd = 0;
	double se = 0;
	double lower = 0;     // confidence interval of the mean
	double upper = 0;
};

struct BarResult
{
	// cells[facet][group][category]
	std::vector<std::vector<std::vector<BarCell>>> cells;
	bool means = false;   // true if the bars are means of y

	// tracks[facet][group]: the means of each unit, empty without units.
	std::vector<std::vector<std::vector<UnitTrack>>> tracks;
};

BarResult compute_bars(const BarInput &input, double level = 0.95);

// The bounds of the error bar of a cell, (NaN, NaN) if it has none.
std::pair<double, double> error_bounds(const BarCell &cell, ErrorBar kind);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_BARS_HPP
