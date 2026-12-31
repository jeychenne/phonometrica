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
 * Purpose: Rate of a binary variable against a numeric one, for the Explore tab's plots of proportions with a         *
 * numeric X: proportions at each value of X or in bins with the same number of observations, and simple logistic      *
 * regression of each group. The bins are also used by the Effects tab. The computation has no GUI dependency, so      *
 * that it can be tested on its own.                                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_LOGISTIC_HPP
#define PHONOMETRICA_GUI_EDA_LOGISTIC_HPP

#include <vector>

#include <phon/gui/eda_proportion.hpp>

namespace phonometrica::eda {

// The bins of a numeric variable. With bins = 0, there is one bin per value if there are at most BIN_MAX_VALUES of them (the
// steps of a continuum), and BIN_DEFAULT_COUNT bins otherwise. Bins have the same number of observations, except that
// observations with the same value are always in the same bin: there may then be fewer bins than requested.
inline constexpr int BIN_MAX_VALUES = 20;
inline constexpr int BIN_DEFAULT_COUNT = 10;

struct NumericBins
{
	std::vector<int> index;   // the bin of each row, -1 if its value is not finite
	std::vector<double> from;   // the smallest and the largest values in each bin
	std::vector<double> to;
	bool binned = false;        // false: one bin per value

	int count() const { return int(from.size()); }
};

NumericBins numeric_bins(const std::vector<double> &x, int bins);

// The logistic regression of a binary variable on a numeric one.
struct LogisticCurve
{
	enum class Status
	{
		Empty,        // no observation
		Fitted,
		OneOutcome,   // only successes or only failures
		Constant,     // a single value of x
		Separated     // successes and failures do not overlap along x: the slope is infinite
	};

	Status status = Status::Empty;
	int n = 0;
	double intercept = std::numeric_limits<double>::quiet_NaN();   // in log-odds
	double slope = std::numeric_limits<double>::quiet_NaN();       // in log-odds per unit of x
	std::vector<double> x;       // a regular grid over the range of the observations, with the
	std::vector<double> p;       // probability of a success, and its Wald interval, computed in log-odds
	std::vector<double> lower;
	std::vector<double> upper;

	bool fitted() const { return status == Status::Fitted; }

	// The value of x for which the probability is 0.5 (it may be outside the data).
	double midpoint() const { return -intercept / slope; }
};

LogisticCurve fit_logistic(const std::vector<double> &x, const std::vector<bool> &success, double level = 0.95, int grid_size = 100);

struct RateInput
{
	// As in ProportionInput, with a number in place of the category of each row (NaN: the row is left out).
	std::vector<double> x;
	std::vector<double> y;
	double success = 1;
	std::vector<int> group;
	std::vector<int> facet;
	int group_count = 1;
	int facet_count = 1;
	std::vector<int> unit;

	int bins = 0;            // see numeric_bins(): the bins are common to all the groups and facets
	bool logistic = false;   // fit the curves
};

struct RateResult
{
	NumericBins bins;
	ProportionResult proportions;   // the categories are the bins

	// Position along X of each cell, x[facet][group][bin]: the mean of its observations, or that of the means of its units.
	std::vector<std::vector<std::vector<double>>> x;

	// The same for the tracks of the units, track_x[facet][group][track][bin].
	std::vector<std::vector<std::vector<UnitTrack>>> track_x;

	// curves[facet][group]: over the observations, whatever their unit. Empty unless requested.
	std::vector<std::vector<LogisticCurve>> curves;
};

RateResult compute_rates(const RateInput &input, double level = 0.95);

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_LOGISTIC_HPP
