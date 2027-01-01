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
 * Created: 28/10/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: routines for statistical analysis.                                                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_STATISTICS_HPP
#define PHONOMETRICA_STATISTICS_HPP

#include <span>
#include <phon/array.hpp>

namespace phonometrica { namespace stats {

enum class Alternative
{
	TwoTailed,
	Greater,
	Less
};

double sum(const Array<double> &x);

Array<double> sum(const Array<double> &x, intptr_t dim);

double mean(const Array<double> &x);

Array<double> mean(const Array<double> &x, int dim);

double maximum(const Array<double> &x);

double minimum(const Array<double> &x);

double sample_variance(const Array<double> &x);

double covariance(const Array<double> &x, const Array<double> &y);

double pearson_correlation(const Array<double> &x, const Array<double> &y);

Array<double> sample_variance(const Array<double> &x, int dim);

double stdev(const Array<double> &vector);

Array<double> stdev(const Array<double> &x, int dim);

// One-sample t-test
double t_statistic1(const Array<double> &x, double mu);

// Two-sample t-test
double t_statistic2(const Array<double> &x, const Array<double> &y);

double f_statistic(const Array<double> &x, const Array<double> &y);

// Pearson's chi-squared test
std::tuple<double,double,double> chi2_test(const Array<double> &data);

// Student's one-sample t-test
std::tuple<double, double, double> student_ttest1(const Array<double> &x, double mu, Alternative alt = Alternative::TwoTailed);

// Student's two-sample t-test (equal variance)
std::tuple<double, double, double>
student_ttest2(const Array<double> &x, const Array<double> &y, Alternative alt = Alternative::TwoTailed);

// Welch's two-sample t-test (unequal variance)
std::tuple<double, double, double>
welch_ttest2(const Array<double> &x, const Array<double> &y, Alternative alt = Alternative::TwoTailed);


std::tuple<double,double,double,double>
f_test(const Array<double> &x, const Array<double> &y, Alternative alt = Alternative::TwoTailed);

// Fleiss' Kappa for inter-rater agreement.
// `ratings` is an n by k matrix, with n observations and k categories. Each (n,k) cell represents the number of raters
// that assigned observation n to category k. `n` is the number of raters.
double kappa_fleiss(const Array<double> &ratings, intptr_t n);

// Agreement between two raters who each gave one category to the same items. Undefined values are NaN.
struct CohenKappa final
{
	intptr_t n = 0;        // number of items
	double agreement;      // observed proportion of agreement (NaN if there is no item)
	double expected;       // proportion of agreement expected by chance (same)
	double kappa;          // NaN if there is no item, or if both raters gave a single category to all the items
	double se;             // standard error of Fleiss, Cohen & Everitt (1969); NaN if kappa is, 0 if agreement is perfect
};

// Cohen's kappa. `first` and `second` hold the categories that the two raters gave to each item, as numbers from 0 to
// `categories` - 1. Memory is proportional to the number of items and categories, not to the size of the table: the
// categories can be the words of a transcription.
CohenKappa cohen_kappa(std::span<const intptr_t> first, std::span<const intptr_t> second, intptr_t categories);

}} // namespace phonometrica::stats

#endif // PHONOMETRICA_STATISTICS_HPP
