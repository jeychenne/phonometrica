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
 * Created: 13/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: WAIC (Watanabe-Akaike Information Criterion) computation.                                                  *
 *                                                                                                                     *
 * WAIC is a fully observation-level Bayesian model comparison criterion, asymptotically                               *
 * equivalent to leave-one-out cross-validation.                                                                       *
 *                                                                                                                     *
 * Algorithm reference (published mathematical specification):                                                         *
 *   Gelman, A., Hwang, J. & Vehtari, A. (2014). Understanding predictive information                                  *
 *     criteria for Bayesian models. Statistics and Computing 24(6), 997-1016.                                         *
 *   Vehtari, A., Gelman, A. & Gabry, J. (2017). Practical Bayesian model evaluation                                   *
 *     using leave-one-out cross-validation and WAIC. Statistics and Computing 27(5),                                  *
 *     1413-1432.                                                                                                      *
 *                                                                                                                     *
 * Credits: the formulas of the publications above (lppd, p_WAIC as the variance of the pointwise log-likelihood, SE = *
 * sqrt(n var)); validated against the R package loo, version 2.8.0 (Aki Vehtari, Jonah Gabry et al.; GNU GPL version  *
 * 3 or later), whose code is not used.                                                                                *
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

#ifndef PHONOMETRICA_WAIC_HPP
#define PHONOMETRICA_WAIC_HPP

#include <cmath>
#include <limits>
#include <vector>
#include <algorithm>
#include <phon/statistics/model.hpp>
#include <phon/statistics/log_gamma.hpp>
#include <phon/statistics/family.hpp>
#include <phon/statistics/student_bounds.hpp>

namespace phonometrica::stats {

// =====================================================================
// Scalar pointwise log-likelihood: log p(y_i | mu_i, dispersion)
// =====================================================================

// Gaussian: log N(y | mu, sigma)
inline double pointwise_loglik_gaussian(double y, double mu, double sigma)
{
	double r = (y - mu) / sigma;
	return -0.5 * std::log(2 * M_PI) - std::log(sigma) - 0.5 * r * r;
}

// Binomial (Bernoulli only): y log(mu) + (1-y) log(1-mu)
//
// This assumes y ∈ {0, 1} (Bernoulli). Phonometrica's binomial GLM pipeline
// (binomial_loglik, binomial_variance in family.hpp) is likewise Bernoulli-only
// — it does NOT support Binomial(n, p) with n > 1 (count-of-successes-out-of-trials
// or proportion-with-weights). If that support is ever added, this kernel must
// be updated to y*log(μ) + (n_i − y)*log(1 − μ) and pointwise_loglik(..., const Model&)
// must be extended to pass the trials/weight per observation.
inline double pointwise_loglik_binomial(double y, double mu)
{
	mu = std::clamp(mu, 1e-10, 1.0 - 1e-10);
	return y * std::log(mu) + (1.0 - y) * std::log(1.0 - mu);
}

// The same from the linear predictor, accurate for every eta: an observation at
// odds with an offset can have log(mu) or log(1-mu) far below the -23 of the
// bounds above.
inline double pointwise_loglik_binomial_eta(double y, double eta)
{
	return y * eta - (eta > 0 ? eta + std::log1p(std::exp(-eta)) : std::log1p(std::exp(eta)));
}

// Poisson: y log(mu) - mu - lgamma(y+1)
inline double pointwise_loglik_poisson(double y, double mu)
{
	mu = std::max(mu, detail::LOG_LINK_MU_MIN);
	return y * std::log(mu) - mu - log_gamma(y + 1.0);
}

// Negative binomial (NB2): log f(y | mu, theta)
// (The density of family.hpp, accurate for every θ: audit A1-F3.)
inline double pointwise_loglik_negbin(double y, double mu, double theta)
{
	return detail::negbin_logpdf(y, std::max(mu, detail::LOG_LINK_MU_MIN), theta);
}

// Beta: log f(y | mu, phi), as in family.hpp (μ clamped to [1e-10, 1 − 1e-10],
// y used as it is: audit A1-F5).
inline double pointwise_loglik_beta(double y, double mu, double phi)
{
	return detail::beta_logpdf(y, mu, phi);
}

// Student t: log f(y | mu, sigma, nu)
inline double pointwise_loglik_student(double y, double mu, double sigma, double nu)
{
	double r = y - mu;
	double log_const = log_gamma(0.5 * (nu + 1.0)) - log_gamma(0.5 * nu)
	                   - 0.5 * std::log(nu * M_PI * sigma * sigma);
	return log_const - 0.5 * (nu + 1.0) * std::log1p(r * r / (nu * sigma * sigma));
}


// Dispatch pointwise log-likelihood for a given model family.
// The Model provides the family name and dispersion parameters.
inline double pointwise_loglik(double y, double mu, const Model &m)
{
	if (m.family == "gaussian")
		return pointwise_loglik_gaussian(y, mu, std::max(m.rse, 1e-150));
	if (m.family == "binomial")
		return pointwise_loglik_binomial(y, mu);
	if (m.family == "poisson")
		return pointwise_loglik_poisson(y, mu);
	if (m.family == "negbin")
		return pointwise_loglik_negbin(y, mu, std::max(m.theta, 1e-10));
	if (m.family == "beta")
		return pointwise_loglik_beta(y, mu, std::max(m.phi, 1e-10));
	if (m.family == "student")
		return pointwise_loglik_student(y, mu, std::max(m.sigma, 1e-150), std::max(m.nu, NU_MIN));
	return 0.0;
}

// Overload with explicit dispersion for grid points where dispersion varies with theta.
// disp[0] = sigma/theta/phi, disp[1] = nu (Student only).
inline double pointwise_loglik(double y, double mu, const String &family,
                               const double *disp)
{
	if (family == "gaussian")
		return pointwise_loglik_gaussian(y, mu, std::max(disp[0], 1e-150));
	if (family == "binomial")
		return pointwise_loglik_binomial(y, mu);
	if (family == "poisson")
		return pointwise_loglik_poisson(y, mu);
	if (family == "negbin")
		return pointwise_loglik_negbin(y, mu, std::max(disp[0], 1e-10));
	if (family == "beta")
		return pointwise_loglik_beta(y, mu, std::max(disp[0], 1e-10));
	if (family == "student")
		return pointwise_loglik_student(y, mu, std::max(disp[0], 1e-150), std::max(disp[1], NU_MIN));
	return 0.0;
}

// Both at a linear predictor eta whose mean mu is given too: the binomial
// family from eta, the others from mu.
inline double pointwise_loglik_at(double y, double eta, double mu, const Model &m)
{
	return m.family == "binomial" ? pointwise_loglik_binomial_eta(y, eta) : pointwise_loglik(y, mu, m);
}

inline double pointwise_loglik_at(double y, double eta, double mu, const String &family, const double *disp)
{
	return family == "binomial" ? pointwise_loglik_binomial_eta(y, eta) : pointwise_loglik(y, mu, family, disp);
}


// =====================================================================
// WAIC computation from a pointwise log-likelihood matrix
// =====================================================================
//
// loglik_matrix: n_obs × S row-major matrix, where
//   loglik_matrix[i * S + s] = log p(y_i | theta^(s))
//
// Populates model.waic, model.p_waic, model.lppd, model.se_waic,
// model.elpd_i, model.p_waic_i.
//
// log_weight (optional, S values): the draws are not draws of the posterior
// but of another density q, and log_weight[s] is log(posterior / q) at draw
// s, up to a constant (-inf for a draw that does not count). The mean and
// the variance over the draws are then weighted ones, with the weights
// normalised to sum to 1; the variance is divided by 1 - sum(w^2), which is
// (S - 1)/S for equal weights.

inline void compute_waic_from_loglik(Model &model, const std::vector<double> &loglik_matrix,
                                     intptr_t n, intptr_t S, const double *log_weight = nullptr)
{
	// Per-observation lppd and p_waic components.
	std::vector<double> lppd_i(n);
	std::vector<double> pwaic_i(n);

	// Normalised weights of the draws, if any.
	std::vector<double> w;
	double w_sq = 0;
	if (log_weight)
	{
		w.resize((size_t) S);
		double mx = -std::numeric_limits<double>::infinity(), sum = 0;
		for (intptr_t s = 0; s < S; s++) mx = std::max(mx, log_weight[s]);
		for (intptr_t s = 0; s < S; s++) sum += (w[(size_t) s] = std::exp(log_weight[s] - mx));
		for (intptr_t s = 0; s < S; s++)
		{
			w[(size_t) s] /= sum;
			w_sq += w[(size_t) s] * w[(size_t) s];
		}
	}

	for (intptr_t i = 0; i < n; i++)
	{
		const double *row = loglik_matrix.data() + i * S;

		if (log_weight)
		{
			double max_ll = -1e300;
			for (intptr_t s = 0; s < S; s++)
				if (w[(size_t) s] > 0) max_ll = std::max(max_ll, row[s]);
			double sum_exp = 0, mean_ll = 0;
			for (intptr_t s = 0; s < S; s++)
			{
				if (!(w[(size_t) s] > 0)) continue;
				sum_exp += w[(size_t) s] * std::exp(row[s] - max_ll);
				mean_ll += w[(size_t) s] * row[s];
			}
			lppd_i[i] = max_ll + std::log(sum_exp);
			double var_ll = 0;
			for (intptr_t s = 0; s < S; s++)
			{
				if (!(w[(size_t) s] > 0)) continue;
				const double d = row[s] - mean_ll;
				var_ll += w[(size_t) s] * d * d;
			}
			pwaic_i[i] = var_ll / std::max(1.0 - w_sq, 1e-300);
			continue;
		}

		// lppd_i = log( (1/S) sum_s exp(loglik_is) )
		//        = log_sum_exp(loglik_is) - log(S)
		double max_ll = -1e300;
		for (intptr_t s = 0; s < S; s++)
			max_ll = std::max(max_ll, row[s]);

		double sum_exp = 0;
		for (intptr_t s = 0; s < S; s++)
			sum_exp += std::exp(row[s] - max_ll);

		lppd_i[i] = max_ll + std::log(sum_exp) - std::log(static_cast<double>(S));

		// p_waic_i = Var_s(loglik_is)
		double mean_ll = 0;
		for (intptr_t s = 0; s < S; s++)
			mean_ll += row[s];
		mean_ll /= S;

		double var_ll = 0;
		for (intptr_t s = 0; s < S; s++)
		{
			double d = row[s] - mean_ll;
			var_ll += d * d;
		}
		var_ll /= (S - 1);  // sample variance

		pwaic_i[i] = var_ll;
	}

	// Aggregate.
	double total_lppd = 0;
	double total_pwaic = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		total_lppd += lppd_i[i];
		total_pwaic += pwaic_i[i];
	}

	double waic_val = -2.0 * (total_lppd - total_pwaic);

	// SE(WAIC) = sqrt(n * Var_i(2 * (lppd_i - pwaic_i)))
	std::vector<double> elpd_i(n);
	double mean_elpd = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		elpd_i[i] = 2.0 * (lppd_i[i] - pwaic_i[i]);
		mean_elpd += elpd_i[i];
	}
	mean_elpd /= n;

	double var_elpd = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double d = elpd_i[i] - mean_elpd;
		var_elpd += d * d;
	}
	var_elpd /= (n - 1);  // sample variance

	model.waic    = waic_val;
	model.p_waic  = total_pwaic;
	model.lppd    = total_lppd;
	model.se_waic = std::sqrt(static_cast<double>(n) * var_elpd);

	// Store per-observation elpd for proper SE(ΔWAIC) in model comparison, and
	// the contributions to p_waic, which tell when WAIC is unreliable.
	model.elpd_i.resize(n);
	model.p_waic_i.resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		model.elpd_i[i] = lppd_i[i] - pwaic_i[i];
		model.p_waic_i[i] = pwaic_i[i];
	}
}


} // namespace phonometrica::stats

#endif // PHONOMETRICA_WAIC_HPP
