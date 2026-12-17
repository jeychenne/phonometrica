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
 * Created: 14/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: PSIS-LOO (Pareto Smoothed Importance Sampling Leave-One-Out cross-validation).                             *
 *                                                                                                                     *
 * Algorithm reference (published mathematical specifications):                                                        *
 *   Vehtari, A., Gelman, A. & Gabry, J. (2017). Practical Bayesian model evaluation using leave-one-out               *
 *     cross-validation and WAIC. Statistics and Computing 27(5), 1413-1432.                                           *
 *   Vehtari, A., Simpson, D., Gelman, A., Yao, Y. & Gabry, J. (2024). Pareto smoothed importance sampling. Journal of *
 *     Machine Learning Research 25(72), 1-58. (the weak prior on k, the threshold min(1 - 1/log10(S), 0.7))           *
 *   Zhang, J. & Stephens, M.A. (2009). A new and efficient estimation method for the generalized Pareto distribution. *
 *     Technometrics 51(3), 316-325.                                                                                   *
 *                                                                                                                     *
 * Credits: gpdfit, gpd_quantile, psis_tail_length, pareto_k_threshold and the smoothing of the weights in             *
 * compute_loo_from_loglik are adapted from the R package loo, version 2.8.0 (gpdfit, lx, adjust_k_wip, qgpd,          *
 * n_pareto, do_psis_i, psis_smooth_tail, ps_khat_threshold, pointwise_loo_calcs), by Aki Vehtari, Jonah Gabry, Måns   *
 * Magnusson, Yuling Yao, Paul-Christian Bürkner, Topi Paananen and Andrew Gelman (Copyright (C) the authors;          *
 * https://CRAN.R-project.org/package=loo). loo is distributed under the GNU General Public License, version 3 or later*
 * ("GPL (>= 3)"), and those portions are included here under the same terms. Validated against loo 2.8.0.             *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.6 (Anthropic), based  *
 * on published statistical literature and reference R implementations.                                                *
 * All AI-assisted logic has been manually audited, refactored, and validated against a diverse suite of datasets and  *
 * reference R packages to ensure mathematical accuracy and implementation integrity.                                  *
 * While every effort has been made to ensure reliability, this software is provided without a guarantee of being      *
 * bug-free. In the event that discrepancies or errors are discovered, the author will do his best to address them.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PSIS_HPP
#define PHONOMETRICA_PSIS_HPP

#include <cmath>
#include <vector>
#include <algorithm>
#include <limits>
#include <numeric>
#include <utility>
#include <phon/analysis/model.hpp>

namespace phonometrica::stats {


// =====================================================================
// Generalized Pareto distribution
// =====================================================================
//
// Shape k and scale sigma of the generalized Pareto distribution
//
//   F(z) = 1 - (1 + k z / sigma)^(-1/k)
//
// from M exceedances over a threshold, sorted in ascending order, by the
// empirical Bayes estimator of Zhang & Stephens (2009). The shape is then
// shrunk towards 0.5 with the weight of 10 observations, loo's weakly
// informative prior, which steadies it when the tail is short. Unlike the
// estimators based on moments or L-moments, this one exists for k >= 1.
// k is infinite when it cannot be computed, for example when more than a
// quarter of the exceedances are zero because the largest one exceeds them
// by more than the range of a double.
//
// Adapted from gpdfit, lx and adjust_k_wip of the R package loo, version
// 2.8.0 (GNU GPL version 3 or later; see the header).
inline std::pair<double, double> gpdfit(const double *x, intptr_t M)
{
	const double inf = std::numeric_limits<double>::infinity();
	constexpr double PRIOR = 3;
	const double x_max = x[M - 1];
	const double x_star = x[(intptr_t) std::floor(M / 4.0 + 0.5) - 1];   // the first quartile
	if (!(x_star > 0) || !std::isfinite(x_max)) return {inf, inf};

	const intptr_t grid = 30 + (intptr_t) std::floor(std::sqrt((double) M));
	std::vector<double> theta(grid), l_theta(grid);
	double l_max = -inf;
	for (intptr_t j = 0; j < grid; j++)
	{
		theta[j] = 1.0 / x_max + (1.0 - std::sqrt((double) grid / (j + 0.5))) / PRIOR / x_star;
		// The profile log-likelihood at theta.
		const double a = -theta[j];
		double k = 0;
		for (intptr_t i = 0; i < M; i++) k += std::log1p(a * x[i]);
		k /= (double) M;
		l_theta[j] = (double) M * (std::log(a / k) - k - 1.0);
		if (std::isnan(l_theta[j])) return {inf, inf};
		l_max = std::max(l_max, l_theta[j]);
	}

	// The mean of theta, weighted by that likelihood.
	double sum_w = 0, theta_hat = 0;
	for (intptr_t j = 0; j < grid; j++)
	{
		const double w = std::exp(l_theta[j] - l_max);
		sum_w += w;
		theta_hat += w * theta[j];
	}
	theta_hat /= sum_w;

	double k = 0;
	for (intptr_t i = 0; i < M; i++) k += std::log1p(-theta_hat * x[i]);
	k /= (double) M;
	const double sigma = -k / theta_hat;
	constexpr double PRIOR_N = 10, PRIOR_K = 0.5;
	k = (k * (double) M + PRIOR_N * PRIOR_K) / ((double) M + PRIOR_N);
	if (std::isnan(k)) return {inf, inf};
	return {k, sigma};
}

// The quantile function (adapted from qgpd of loo).
inline double gpd_quantile(double p, double k, double sigma)
{
	if (k == 0) return -sigma * std::log1p(-p);
	return sigma * std::expm1(-k * std::log1p(-p)) / k;
}

// Number of weights in the tail that is smoothed, for S independent draws
// (adapted from n_pareto of loo).
inline intptr_t psis_tail_length(intptr_t S)
{
	return (intptr_t) std::ceil(std::min(0.2 * (double) S, 3.0 * std::sqrt((double) S)));
}

// The value of k above which the estimate from S draws is not reliable
// (adapted from ps_khat_threshold of loo): 0.67 for 1000 draws.
inline double pareto_k_threshold(intptr_t S)
{
	return std::min(1.0 - 1.0 / std::log10((double) S), 0.7);
}


// =====================================================================
// PSIS-LOO computation from a pointwise log-likelihood matrix
// =====================================================================
//
// loglik_matrix: n_obs × S row-major matrix, where
//   loglik_matrix[i * S + s] = log p(y_i | theta^(s))
//
// For each observation i, with the draws taken as independent:
//   1. The importance ratios are r_s = 1 / p(y_i | theta^(s)), divided by
//      the largest one.
//   2. The generalized Pareto distribution is fitted to the largest ratios
//      (psis_tail_length): to the ratios themselves, not to their
//      logarithms, whose tail is exponential whatever the shape of the tail
//      of the ratios (audit A6-F2).
//   3. They are replaced by the expected order statistics of the fitted
//      distribution, truncated at the largest raw ratio.
//   4. elpd_loo_i = log(sum_s w_s p(y_i | theta^(s))) with the normalised
//      weights w.
// The tail is left as it is, and k is infinite, when it has fewer than 5
// values, when its values are all the same, or when no shape can be fitted.
//
// Steps 1 to 4 are adapted from do_psis_i, psis_smooth_tail and
// pointwise_loo_calcs of loo 2.8.0 (GNU GPL version 3 or later; see the
// header).
//
// Populates model.loo_ic, model.p_loo, model.se_loo, model.elpd_loo_i,
// model.pareto_k, model.pareto_k_threshold.

inline void compute_loo_from_loglik(Model &model, const std::vector<double> &loglik_matrix,
                                     intptr_t n, intptr_t S)
{
	const double inf = std::numeric_limits<double>::infinity();
	constexpr intptr_t MIN_TAIL = 5;
	const intptr_t M = psis_tail_length(S);
	if (S <= M || n < 1) return;   // leave the LOO fields as NaN

	std::vector<double> elpd_loo(n);
	std::vector<double> pk(n);

	// Scratch buffers (reused across observations).
	std::vector<double> lw(S), exc(M);
	std::vector<intptr_t> order(S);

	for (intptr_t i = 0; i < n; i++)
	{
		const double *row = loglik_matrix.data() + i * S;

		double min_ll = inf;
		for (intptr_t s = 0; s < S; s++) min_ll = std::min(min_ll, row[s]);
		pk[i] = inf;
		if (min_ll == -inf)
		{
			// A draw that gives the observation no probability at all.
			elpd_loo[i] = -inf;
			continue;
		}

		// 1. Log ratios, relative to the largest.
		for (intptr_t s = 0; s < S; s++) lw[s] = min_ll - row[s];

		// 2. The tail: the M largest, sorted, over the next largest.
		if (M >= MIN_TAIL)
		{
			std::iota(order.begin(), order.end(), (intptr_t) 0);
			auto less = [&](intptr_t a, intptr_t b) { return lw[a] < lw[b]; };
			std::nth_element(order.begin(), order.begin() + (S - M - 1), order.end(), less);
			const double cutoff = std::exp(lw[order[S - M - 1]]);
			std::sort(order.begin() + (S - M), order.end(), less);
			const double lowest = lw[order[S - M]], highest = lw[order[S - 1]];
			if (std::abs(highest - lowest) >= std::numeric_limits<double>::epsilon() / 100)
			{
				for (intptr_t j = 0; j < M; j++) exc[j] = std::exp(lw[order[S - M + j]]) - cutoff;
				auto [k, sigma] = gpdfit(exc.data(), M);
				// 3. Smoothed, truncated at the largest raw ratio (0 on this scale).
				if (std::isfinite(k) && sigma > 0)
				{
					pk[i] = k;
					for (intptr_t j = 0; j < M; j++)
					{
						const double p = ((double) j + 0.5) / (double) M;
						lw[order[S - M + j]] = std::min(std::log(gpd_quantile(p, k, sigma) + cutoff), 0.0);
					}
				}
			}
		}

		// 4. elpd_loo_i, from sums on the log scale.
		double max_lw = -inf, max_v = -inf;
		for (intptr_t s = 0; s < S; s++)
		{
			max_lw = std::max(max_lw, lw[s]);
			max_v = std::max(max_v, lw[s] + row[s]);
		}
		double sum_w = 0, sum_v = 0;
		for (intptr_t s = 0; s < S; s++)
		{
			sum_w += std::exp(lw[s] - max_lw);
			sum_v += std::exp(lw[s] + row[s] - max_v);
		}
		elpd_loo[i] = (max_v + std::log(sum_v)) - (max_lw + std::log(sum_w));
	}

	// Aggregate.
	double total_elpd_loo = 0;
	for (intptr_t i = 0; i < n; i++)
		total_elpd_loo += elpd_loo[i];

	double loo_ic_val = -2.0 * total_elpd_loo;

	// p_loo = lppd - elpd_loo (effective number of parameters).
	// lppd was already computed by WAIC; if unavailable, compute from scratch.
	double p_loo_val = std::isnan(model.lppd) ? 0.0 : (model.lppd - total_elpd_loo);

	// SE(LOO-IC) = 2 * sqrt(n * Var_i(elpd_loo_i))
	double mean_elpd = total_elpd_loo / n;
	double var_elpd = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double d = elpd_loo[i] - mean_elpd;
		var_elpd += d * d;
	}
	var_elpd /= (n - 1);

	model.loo_ic = loo_ic_val;
	model.p_loo  = p_loo_val;
	model.se_loo = 2.0 * std::sqrt(static_cast<double>(n) * var_elpd);

	// Store per-observation values.
	model.pareto_k_threshold = pareto_k_threshold(S);
	model.elpd_loo_i.resize(n);
	model.pareto_k.resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		model.elpd_loo_i[i] = elpd_loo[i];
		model.pareto_k[i] = pk[i];
	}
}


} // namespace phonometrica::stats

#endif // PHONOMETRICA_PSIS_HPP
