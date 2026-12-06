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
 * Purpose: LOESS smoother for the scatter plots of the Explore tab: local polynomial regression of y on x with        *
 * tricube weights over the nearest span × n points, as R's loess(y ~ x, span, degree, surface = "direct",            *
 * statistics = "exact"), with a confidence band. The fit, its standard error and the residual scale match R's: the   *
 * scale is sqrt(RSS / one.delta), one.delta = n - 2 tr(L) + tr(L'L), L the smoother matrix (R's default statistics  *
 * = "approximate" approximates one.delta from tr(L), which changes the standard errors in the fourth digit). The     *
 * degrees of freedom of the t quantile are one.delta rather than R's one.delta² / two.delta, which needs (L'L)² at a *
 * cost in n³: the difference in the quantile is negligible. With many points, the residual scale is estimated from  *
 * a regular subsample of them.                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_EDA_LOESS_HPP
#define PHONOMETRICA_GUI_EDA_LOESS_HPP

#include <vector>

namespace phonometrica::eda {

struct LoessOptions
{
	double span = 0.75;      // fraction of the points in each local fit, in (0, 1]
	int degree = 2;          // degree of the local polynomials: 1 or 2
	int grid = 100;          // number of points at which the curve is evaluated, over the range of x
	double level = 0.95;     // confidence level of the band
	int max_points_for_scale = 2000;   // above this many points, the residual scale is estimated from a subsample
};

struct LoessCurve
{
	bool valid = false;           // false if there are too few points (or distinct x values) to fit
	std::vector<double> x;        // evaluation points, increasing
	std::vector<double> fit;
	std::vector<double> se;       // standard error of the fit
	std::vector<double> lower;    // confidence band
	std::vector<double> upper;
	double residual_scale = 0;
	double one_delta = 0;         // n - 2 tr(L) + tr(L'L), the residual degrees of freedom
	double trace_hat = 0;         // tr(L), as R's trace.hat
};

// Fit y on x (non-finite pairs are left out). `at`, if not empty, gives the evaluation points instead of the grid.
LoessCurve loess(const std::vector<double> &x, const std::vector<double> &y, const LoessOptions &options = {},
                 const std::vector<double> &at = {});

} // namespace phonometrica::eda

#endif // PHONOMETRICA_GUI_EDA_LOESS_HPP
