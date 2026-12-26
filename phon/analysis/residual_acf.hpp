/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Created: 26/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: autocorrelation function of the residuals of a GAM, within the series (trajectories) of the data when they *
 * are known: a pair of residuals that belong to two series says nothing about the correlation within a series.        *
 *                                                                                                                     *
 * With one series, the definition is that of R's stats::acf() (R Core Team, GPL-2 or later; the formula is            *
 * reimplemented, no R code is used): the sum of the products over the n - k pairs is divided by n. With several       *
 * series, the sum over the n_k pairs of a lag that belong to the same series is divided by n_k: with n, the value of  *
 * a lag would be multiplied by the proportion of the pairs that are left, about 1 - k/L for series of L rows. The     *
 * mean and the variance are those of all residuals. The means of the series are not subtracted, since they would bias *
 * the correlations of short series downwards.                                                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_RESIDUAL_ACF_HPP
#define PHONOMETRICA_RESIDUAL_ACF_HPP

#include <algorithm>
#include <cmath>
#include <vector>
#include <phon/array.hpp>

namespace phonometrica::stats {

struct ResidualAcf
{
	std::vector<double> value;   // correlation at lag 0, 1, 2...
	std::vector<double> bound;   // 95% bound of white noise at each lag: 1.96 / sqrt(number of pairs), as plot.acf() with one series
	intptr_t series = 0;
};

// `starts`: 0-based positions of the first residual of each series (position 0 always starts one). The lags are those of
// acf(), 0 to 10 log10(n), as long as the series have enough pairs: at least 30, except at lag 1. Empty without variance.
inline ResidualAcf residual_acf(const Array<double> &r, const std::vector<intptr_t> &starts)
{
	ResidualAcf out;
	const intptr_t n = r.size();
	if (n < 3) return out;

	std::vector<intptr_t> first(1, 0);
	for (auto i : starts) if (i > 0 && i < n) first.push_back(i);
	std::sort(first.begin(), first.end());
	first.erase(std::unique(first.begin(), first.end()), first.end());
	out.series = (intptr_t) first.size();
	first.push_back(n);

	double mean = 0, c0 = 0;
	for (intptr_t i = 0; i < n; i++) mean += r[i];
	mean /= (double) n;
	for (intptr_t i = 0; i < n; i++) c0 += (r[i] - mean) * (r[i] - mean);
	if (!(c0 > 0)) return out;

	const intptr_t max_lag = std::min<intptr_t>(n - 1, (intptr_t) std::floor(10.0 * std::log10((double) n)));
	for (intptr_t k = 0; k <= max_lag; k++)
	{
		double sum = 0;
		intptr_t pairs = 0;
		for (size_t s = 0; s + 1 < first.size(); s++)
		{
			for (intptr_t i = first[s]; i + k < first[s + 1]; i++) sum += (r[i] - mean) * (r[i + k] - mean);
			pairs += std::max<intptr_t>(0, first[s + 1] - first[s] - k);
		}
		const bool one = out.series == 1;
		if (!one && (pairs == 0 || (k > 1 && pairs < 30))) break;
		const double divisor = one ? (double) n : (double) pairs;
		out.value.push_back((sum / divisor) / (c0 / (double) n));
		out.bound.push_back(1.96 / std::sqrt(divisor));
	}
	return out;
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_RESIDUAL_ACF_HPP
