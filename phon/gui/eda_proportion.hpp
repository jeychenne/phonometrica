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
 * Purpose: data behind the Proportion plot of the Explore tab: the proportion of successes of a binary variable in    *
 * each cell (facet × group × category), with its 95% Wilson interval. With units (e.g. speakers), the proportion of   *
 * each unit is computed first, and the cell holds their mean with a Student t interval, cut at 0 and 1. The           *
 * computation has no GUI dependency, so that it can be tested on its own.                                             *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_PROPORTION_HPP
#define PHONOMETRICA_GUI_EDA_PROPORTION_HPP

#include <vector>

#include <phon/gui/eda_stats.hpp>

namespace phonometrica::eda {

// The values of a binary variable: it is binary if it has exactly two distinct values, the larger of which is the
// success.
struct BinaryValues
{
	int count = 0;   // number of distinct finite values, counted up to 3
	double failure = std::numeric_limits<double>::quiet_NaN();
	double success = std::numeric_limits<double>::quiet_NaN();

	bool valid() const { return count == 2; }
};

BinaryValues binary_values(const std::vector<double> &y);

struct ProportionInput
{
	// Category, group and facet of each row, as in BarInput: negative leaves the row out, and an empty group (facet)
	// means a single one.
	std::vector<int> category;
	std::vector<int> group;
	std::vector<int> facet;
	int category_count = 0;
	int group_count = 1;
	int facet_count = 1;

	// The binary variable, one value per row (NaN: the row is left out), and the value that counts as a success.
	std::vector<double> y;
	double success = 1;

	// The unit of each row (e.g. the speaker). Empty: the rows are the observations. A negative index leaves the row out.
	std::vector<int> unit;
};

struct ProportionCell
{
	int n = 0;              // number of rows
	int k = 0;              // number of successes
	int units = 0;          // number of units (0 without units)
	double p = 0;           // k / n, or the mean of the proportions of the units; NaN if n == 0
	double lower = 0;       // Wilson interval, or Student t interval of the mean of the units (NaN with a single unit)
	double upper = 0;
};

struct ProportionResult
{
	// cells[facet][group][category]
	std::vector<std::vector<std::vector<ProportionCell>>> cells;

	// tracks[facet][group]: the proportions of each unit, empty without units.
	std::vector<std::vector<std::vector<UnitTrack>>> tracks;
};

ProportionResult compute_proportions(const ProportionInput &input, double level = 0.95);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_PROPORTION_HPP
