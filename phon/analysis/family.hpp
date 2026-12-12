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
 * Created: 30/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: GLM family abstraction (link function, inverse link, log-likelihood, variance function).                   *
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

#ifndef PHONOMETRICA_FAMILY_HPP
#define PHONOMETRICA_FAMILY_HPP

#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>
#include <boost/math/special_functions/digamma.hpp>
#include <boost/math/special_functions/trigamma.hpp>
#include <boost/math/special_functions/polygamma.hpp>
#include <cfloat>
#include <phon/string.hpp>
#include <phon/utils/matrix.hpp>
#include <phon/analysis/student_bounds.hpp>

namespace phonometrica::stats {

// GLM family: encapsulates the distributional assumption and link function.
// Each family provides:
//   - linkinv:  inverse link function, maps linear predictor η to mean μ
//   - loglik:   log-likelihood contribution given y and μ (summed over observations)
//   - variance: variance function V(μ), needed for IWLS and covariance estimation
//   - link:     link function, maps μ to η (used less often, but needed for initialization)
//   - mu_eta:   derivative of inverse link dμ/dη, needed for generalized IWLS weights
//
// std::function is used rather than plain function pointers so that families with
// extra parameters (e.g. negative binomial θ, beta φ) can capture them via lambdas.

struct Family
{
	String name;      // "gaussian", "binomial", "poisson", "negbin", "beta", "student"
	String link_name; // "identity", "logit", "log"

	// Overdispersion parameter for negative binomial (θ > 0).
	// Unused (0) for other families.
	double theta = 0;

	// Precision parameter for beta regression (φ > 0).
	// Unused (0) for other families.
	double phi = 0;

	// Scale parameter for Student t regression (σ > 0).
	// Unused (0) for other families.
	double sigma = 0;

	// Degrees-of-freedom parameter for Student t regression (ν > 0).
	// Controls tail heaviness; ν → ∞ reduces to Gaussian.
	// Unused (0) for other families.
	double nu = 0;

	// Inverse link: μ = g⁻¹(η)
	// Maps the linear predictor to the mean of the response.
	std::function<ColVector<double>(const ColVector<double> &eta)> linkinv;

	// Link: η = g(μ)
	// Maps the mean of the response to the linear predictor.
	std::function<ColVector<double>(const ColVector<double> &mu)> link;

	// Log-likelihood: sum over observations of log f(y | μ)
	// For Gaussian, includes the constant terms.
	std::function<double(const ColVector<double> &y, const ColVector<double> &mu)> loglik;

	// Variance function: V(μ)
	// Returns a vector of per-observation variances as a function of the mean.
	// For Gaussian: V(μ) = 1; for Binomial: V(μ) = μ(1-μ); for Poisson: V(μ) = μ;
	// for NB: V(μ) = μ + μ²/θ; for Beta: V(μ) = μ(1-μ)/(1+φ);
	// for Student: V(μ) = 1 (identity link, weights handled via custom_weights).
	std::function<ColVector<double>(const ColVector<double> &mu)> variance;

	// Derivative of inverse link: dμ/dη.
	// For identity: 1; for logit: μ(1-μ); for log: μ.
	// Used for generalized IWLS weights: w_i = (dμ/dη)² / V(μ).
	std::function<ColVector<double>(const ColVector<double> &mu)> mu_eta;

	// Deviance residuals: d(y, μ)
	// Returns the vector of signed deviance residuals.
	std::function<ColVector<double>(const ColVector<double> &y, const ColVector<double> &mu)> deviance_residuals;

	// Optional custom IWLS weights for non-standard families (Student t, beta).
	// Takes (y, mu) and returns per-observation weights.  When set, replaces
	// the standard (dμ/dη)² / V(μ) weight computation in PIRLS.
	// Student t:  w_i = (ν + 1) / (ν σ² + (y_i − μ_i)²)  (EM/IRLS weight).
	// Beta:       w_i = φ² [μ(1−μ)]² [ψ′(μφ) + ψ′((1−μ)φ)]  (Fisher information in η).
	std::function<ColVector<double>(const ColVector<double> &y, const ColVector<double> &mu)> custom_weights;

	// Optional score in η, ∂ℓ_i/∂η_i, for families that are not exponential
	// dispersion families in μ (beta).  When set, the PIRLS working response
	// is z = η + score / w, with w = custom_weights, so that the fixed point
	// of the iteration solves the score equations of the family itself.
	// When unset, z = η + (y − μ)/(dμ/dη), which is the score divided by the
	// weight only for exponential dispersion families (and for Student t,
	// whose EM weight times the residual is its score).
	std::function<ColVector<double>(const ColVector<double> &y, const ColVector<double> &mu)> score_eta;

	// Optional observed information in η, −∂²ℓ_i/∂η_i², for the Laplace
	// log-determinant (beta, negative binomial).  Can be negative for single
	// observations (beta); the
	// engine uses it when Z'W_obs Z + D⁻¹ is positive definite and falls back
	// to custom_weights otherwise.  Student t has its own observed-weight path
	// (student_laplace_weights) and leaves this unset.
	std::function<ColVector<double>(const ColVector<double> &y, const ColVector<double> &mu)> observed_weights;

	// Optional log-likelihood and inner-loop quantities computed from η rather
	// than from μ = g⁻¹(η) (binomial). For the logit link, μ and 1 − μ cannot
	// both be represented accurately once |η| is large (1 − μ is formed as
	// 1 − 1/(1 + e^{−η}), which loses every digit beyond η ≈ 36.7), so the
	// Bernoulli log-likelihood, its score y − μ and its weight dμ/dη are
	// computed from η in forms that are accurate for every η, and no clamp is
	// put on μ or on η (audit A1-F7). The engines call loglik_at() and
	// working_at() below, which use these when they are set and the μ-based
	// functions otherwise, so that every fitting path (IRLS, both phases of
	// the mixed-model engine, the GAM and Bayesian paths) evaluates the same
	// function in the same way.
	//   loglik_eta(y, η):              Σ ℓ_i
	//   derivs_eta(y, η, score, w):    score_i = ∂ℓ_i/∂η_i = y_i − μ_i,
	//                                  w_i = −∂²ℓ_i/∂η_i² = dμ/dη (Fisher and
	//                                  observed information: canonical link)
	std::function<double(const ColVector<double> &y, const ColVector<double> &eta)> loglik_eta;
	std::function<void(const ColVector<double> &y, const ColVector<double> &eta,
	                   ColVector<double> *score, ColVector<double> *weight)> derivs_eta;

	// Log-likelihood at η (μ = g⁻¹(η) given as well): loglik_eta when the
	// family has it, loglik(y, μ) otherwise.
	double loglik_at(const ColVector<double> &y, const ColVector<double> &eta, const ColVector<double> &mu) const
	{
		return loglik_eta ? loglik_eta(y, eta) : loglik(y, mu);
	}

	// Third derivative of per-observation log-likelihood w.r.t. linear predictor η.
	// Returns ℓ'''(η_i) for each observation.  Used by the simplified Laplace
	// correction (Tierney-Kadane skewness adjustment) in INLA grid integration.
	//
	// For Gaussian: identically zero (no correction needed).
	// For other families: captures the skewness of the log-likelihood surface.
	//
	// Reference: Rue, Martino & Chopin (2009), Section 3.2.2.
	std::function<ColVector<double>(const ColVector<double> &y, const ColVector<double> &mu,
	                             const ColVector<double> &eta)> loglik_d3;

	// Factory methods for supported families.
	static Family gaussian();
	static Family binomial();
	static Family poisson();
	static Family negbin(double theta);
	static Family beta(double phi);
	static Family student(double sigma, double nu);

	// Look up a family by name. Throws if not found.
	// For "negbin", creates with theta=1 (caller should set theta afterwards).
	// For "beta", creates with phi=1 (caller should set phi afterwards).
	// For "student", creates with sigma=1, nu=5 (caller should update).
	static Family from_name(const String &name);

	// Returns true if this family has extra parameters that must be estimated
	// beyond the standard fixed-effects coefficients and variance components.
	bool has_dispersion_param() const { return name == "negbin" || name == "beta" || name == "student"; }

	// Number of extra dispersion/scale parameters to append to the outer
	// optimization vector:  0 for standard families, 1 for NB/beta, 2 for Student t.
	int n_dispersion_params() const
	{
		if (name == "negbin" || name == "beta") return 1;
		if (name == "student") return 2;
		return 0;
	}
};

// ---------------------------------------------------------------------------
// Inline implementations of family-specific functions
// ---------------------------------------------------------------------------

// Upper bound on θ in the frequentist fits (mixed_model.cpp, the Laplace
// engine of the models with and without random effects, both phases; and
// penalized_glm for GAMs). When the counts are not overdispersed the NB2
// likelihood increases with θ all the way to the Poisson limit and θ̂ is
// infinite; the fit then stops on this bound, which is a fit of the Poisson
// limit: it is reported as converged, with a warning and well_identified =
// false (audit A1-F3). At θ = 1e6 the NB2 variance μ + μ²/θ differs from the
// Poisson variance by μ/1e6. The Bayesian fits keep θ unbounded: its prior
// keeps it finite.
inline constexpr double NB_THETA_MAX = 1e6;
inline const double LOG_NB_THETA_MAX = std::log(NB_THETA_MAX);

// Warning of a frequentist negative binomial fit whose θ̂ is on NB_THETA_MAX
// (the same wording in every engine). `max_mu` is the largest fitted mean:
// at θ = NB_THETA_MAX the variance μ + μ²/θ exceeds the Poisson variance μ by
// the factor 1 + μ/θ, which is negligible for counts of a few units but not
// for means of 1e3 or more, so the warning gives it rather than calling the
// model the Poisson one.
inline String negbin_theta_bound_warning(double max_mu)
{
	return String::format(
		"The dispersion parameter theta is at its upper limit (theta = %g): the counts show no evidence of "
		"overdispersion, so theta is not estimated. At this value the variance mu + mu^2/theta exceeds the "
		"Poisson variance mu by a factor of at most 1 + %.2g (at the largest fitted mean, %.4g); the fit is that "
		"close to a Poisson fit, and a Poisson model is the natural alternative.",
		NB_THETA_MAX, max_mu / NB_THETA_MAX, max_mu);
}

namespace detail {

// --- Gaussian (identity link) ---

inline ColVector<double> gaussian_linkinv(const ColVector<double> &eta)
{
	return eta; // identity
}

inline ColVector<double> gaussian_link(const ColVector<double> &mu)
{
	return mu; // identity
}

inline double gaussian_loglik(const ColVector<double> &y, const ColVector<double> &mu)
{
	// -n/2 * log(2π) - n/2 * log(σ²) - RSS/(2σ²)
	// For model comparison purposes, we compute the profile log-likelihood
	// where σ² = RSS/n (MLE estimate).
	intptr_t n = y.size();
	double rss = (y - mu).squaredNorm();
	double sigma2 = rss / n;
	if (sigma2 <= 0) sigma2 = 1e-300;
	return -0.5 * n * (std::log(2 * M_PI) + std::log(sigma2) + 1.0);
}

inline ColVector<double> gaussian_variance(const ColVector<double> &mu)
{
	return ColVector<double>::Ones(mu.size()); // V(μ) = 1
}

inline ColVector<double> gaussian_mu_eta(const ColVector<double> &mu)
{
	return ColVector<double>::Ones(mu.size()); // dμ/dη = 1 for identity link
}

inline ColVector<double> gaussian_deviance_residuals(const ColVector<double> &y, const ColVector<double> &mu)
{
	return y - mu; // for Gaussian, deviance residuals = raw residuals
}

// --- Binomial (logit link) ---

inline ColVector<double> binomial_linkinv(const ColVector<double> &eta)
{
	// μ = 1 / (1 + exp(-η))
	return 1.0 / (1.0 + (-eta.array()).exp());
}

inline ColVector<double> binomial_link(const ColVector<double> &mu)
{
	// η = log(μ / (1 - μ))
	// Clamp to avoid log(0)
	auto clamped = mu.array().max(1e-10).min(1.0 - 1e-10);
	return (clamped / (1.0 - clamped)).log();
}

// log(1 + e^x), accurate for every x (no overflow, no loss for x ≪ 0).
inline double log1pexp(double x)
{
	return x > 0 ? x + std::log1p(std::exp(-x)) : std::log1p(std::exp(x));
}

// Bernoulli log-likelihood from μ: Σ y log μ + (1 − y) log(1 − μ), with no
// clamp. Exact where μ and 1 − μ are representable, which is not the case
// once |η| is large: the engines evaluate the binomial log-likelihood from η
// (binomial_loglik_eta, through Family::loglik_at); this form is kept for
// callers that only have μ.
inline double binomial_loglik(const ColVector<double> &y, const ColVector<double> &mu)
{
	double ll = 0;
	for (intptr_t i = 0; i < y.size(); i++)
	{
		const double yi = y[i], mi = mu[i];
		if (yi != 0) ll += yi * std::log(mi);
		if (yi != 1) ll += (1.0 - yi) * std::log1p(-mi);
	}
	return ll;
}

// Bernoulli log-likelihood from η (logit link):
//   ℓ = y log μ + (1 − y) log(1 − μ),  log μ = −log(1 + e^{−η}),  log(1 − μ) = −log(1 + e^{η}),
// accurate for every η (audit A1-F7).
inline double binomial_loglik_eta(const ColVector<double> &y, const ColVector<double> &eta)
{
	double ll = 0;
	for (intptr_t i = 0; i < y.size(); i++)
	{
		const double yi = y[i], e = eta[i];
		if (yi != 0) ll -= yi * log1pexp(-e);
		if (yi != 1) ll -= (1.0 - yi) * log1pexp(e);
	}
	return ll;
}

// Score y − μ and weight dμ/dη = μ(1 − μ) of the Bernoulli log-likelihood,
// from η: with t = e^{−|η|}, dμ/dη = t/(1 + t)², and of μ and 1 − μ the one
// that is below ½ is t/(1 + t), the other 1/(1 + t). Both are accurate for
// every η (μ(1 − μ) formed from μ loses precision from η ≈ 20 and is 0 from
// η ≈ 36.8, for positive η only).
inline void binomial_derivs_eta(const ColVector<double> &y, const ColVector<double> &eta,
                                ColVector<double> *score, ColVector<double> *weight)
{
	const intptr_t n = y.size();
	if (score) score->resize(n);
	if (weight) weight->resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		const double e = eta[i];
		const double t = std::exp(-std::abs(e));
		const double small = t / (1.0 + t), large = 1.0 / (1.0 + t);
		const double mu = e >= 0 ? large : small, one_minus_mu = e >= 0 ? small : large;
		if (score) (*score)[i] = y[i] * one_minus_mu - (1.0 - y[i]) * mu;
		if (weight) (*weight)[i] = small * large;
	}
}

inline ColVector<double> binomial_variance(const ColVector<double> &mu)
{
	// V(μ) = μ(1-μ)
	return (mu.array() * (1.0 - mu.array())).matrix();
}

inline ColVector<double> binomial_mu_eta(const ColVector<double> &mu)
{
	// dμ/dη = μ(1-μ) for logit link
	return (mu.array() * (1.0 - mu.array())).matrix();
}

inline ColVector<double> binomial_deviance_residuals(const ColVector<double> &y, const ColVector<double> &mu)
{
	intptr_t n = y.size();
	ColVector<double> dr(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double yi = y[i];
		double mi = std::clamp(mu[i], 1e-10, 1.0 - 1e-10);
		double d = 0;
		if (yi > 0) d += yi * std::log(yi / mi);
		if (yi < 1) d += (1 - yi) * std::log((1 - yi) / (1 - mi));
		dr[i] = (yi >= mi ? 1.0 : -1.0) * std::sqrt(2 * d);
	}
	return dr;
}

// --- Poisson (log link) ---

inline ColVector<double> poisson_linkinv(const ColVector<double> &eta)
{
	return eta.array().exp();
}

inline ColVector<double> poisson_link(const ColVector<double> &mu)
{
	return mu.array().max(1e-10).log();
}

inline double poisson_loglik(const ColVector<double> &y, const ColVector<double> &mu)
{
	// sum( y*log(μ) - μ - lgamma(y+1) )
	intptr_t n = y.size();
	double ll = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double mi = std::max(mu[i], 1e-10);
		ll += y[i] * std::log(mi) - mi - std::lgamma(y[i] + 1.0);
	}
	return ll;
}

inline ColVector<double> poisson_variance(const ColVector<double> &mu)
{
	return mu; // V(μ) = μ
}

inline ColVector<double> poisson_mu_eta(const ColVector<double> &mu)
{
	return mu; // dμ/dη = μ for log link
}

inline ColVector<double> poisson_deviance_residuals(const ColVector<double> &y, const ColVector<double> &mu)
{
	intptr_t n = y.size();
	ColVector<double> dr(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double yi = y[i];
		double mi = std::max(mu[i], 1e-10);
		double d = 0;
		if (yi > 0) d += yi * std::log(yi / mi);
		d -= (yi - mi);
		dr[i] = (yi >= mi ? 1.0 : -1.0) * std::sqrt(std::max(2.0 * d, 0.0));
	}
	return dr;
}

// --- Negative binomial (log link, NB2 parameterisation) ---
//
// y ~ NB(μ, θ)  where V(μ) = μ + μ²/θ
//
// log f(y|μ,θ) = lgamma(y+θ) - lgamma(θ) - lgamma(y+1)
//              + θ log(θ/(θ+μ)) + y log(μ/(θ+μ))
//
// The log link (η = log μ) is NOT the canonical link for NB, so
// the IWLS weights differ from V(μ): w = μ²/V(μ) = μθ/(θ+μ).

inline ColVector<double> negbin_linkinv(const ColVector<double> &eta)
{
	return eta.array().exp(); // same as Poisson
}

inline ColVector<double> negbin_link(const ColVector<double> &mu)
{
	return mu.array().max(1e-10).log(); // same as Poisson
}

// Terms of Loader's saddle-point expansions (Loader 2000, "Fast and accurate
// computation of binomial probabilities"; R's nmath stirlerr.c, bd0.c), used
// to evaluate the NB2 log-density accurately for every θ.
//
// stirlerr(n) = log Γ(n + 1) − (n + ½) log n + n − ½ log 2π, the error of
// Stirling's formula, for n > 0.
inline double stirlerr(double n)
{
	constexpr double LN_SQRT_2PI = 0.918938533204672741780329736406;
	if (n <= 15.0)
		return std::lgamma(n + 1.0) - (n + 0.5) * std::log(n) + n - LN_SQRT_2PI;
	constexpr double S0 = 1.0 / 12.0, S1 = 1.0 / 360.0, S2 = 1.0 / 1260.0, S3 = 1.0 / 1680.0, S4 = 1.0 / 1188.0;
	const double nn = n * n;
	if (n > 500) return (S0 - S1 / nn) / n;
	if (n > 80) return (S0 - (S1 - S2 / nn) / nn) / n;
	if (n > 35) return (S0 - (S1 - (S2 - S3 / nn) / nn) / nn) / n;
	return (S0 - (S1 - (S2 - (S3 - S4 / nn) / nn) / nn) / nn) / n;
}

// bd0(x, M) = x log(x/M) + M − x ≥ 0, the deviance term, with d = x − M given
// by the caller in a form computed without cancellation. When x and M are
// close, a series in v = d/(x + M) (R's bd0) avoids the cancellation of
// x log(x/M) against x − M.
inline double bd0(double x, double M, double d)
{
	if (std::abs(d) < 0.1 * (x + M))
	{
		double v = d / (x + M);
		double s = d * v;
		if (std::abs(s) < DBL_MIN) return s;
		double ej = 2.0 * x * v;
		v *= v;
		for (int j = 1; j < 1000; j++)
		{
			ej *= v;
			const double s1 = s + ej / (double) (2 * j + 1);
			if (s1 == s) return s1;
			s = s1;
		}
		return s;
	}
	return x * std::log(x / M) - d;
}

// NB2 log-density of one observation, log f(y; μ, θ) = log Γ(y + θ) − log Γ(θ)
// − log Γ(y + 1) + θ log(θ/(θ + μ)) + y log(μ/(θ + μ)), accurate for every
// θ > 0 (audit A1-F3). Written as written above, the gamma terms are a
// difference of numbers of size θ log θ, which loses ε·θ log θ (about 1e-4
// at θ = 1e10, of order 1 at θ = 1e14), and θ log(θ/(θ + μ)) → −μ needs
// log1p. Instead, with n = y + θ and the binomial form of the density
// (y + θ trials, θ "successes" of probability θ/(θ + μ); as R's dnbinom_mu,
// which goes through dbinom_raw):
//
//   log f = stirlerr(n) − stirlerr(θ) − stirlerr(y) − bd0(θ, nθ/(θ + μ))
//           − bd0(y, nμ/(θ + μ)) − ½ log(1 + y/θ) − ½ log(2πy),     y > 0,
//   log f = −θ log(1 + μ/θ),                                          y = 0,
//
// where the two deviations θ − nθ/(θ + μ) = θ(μ − y)/(θ + μ) and its
// opposite are computed in that form, so that nothing cancels for large θ:
// the expression tends to the Poisson log-density −stirlerr(y) − bd0(y, μ) −
// ½ log 2πy, which is used at θ = ∞. (R's own dnbinom switches to an
// approximation that drops the μ²/2θ term when y < 1e-10 θ, which is off by
// up to 5e-3 there; this form needs no switch.) Absolute error below 1e-12
// for θ from 1e-3 to 1e15 and y, μ up to 1e6, against 300-bit arithmetic.
inline double negbin_logpdf(double y, double mu, double theta)
{
	constexpr double LN_2PI = 1.83787706640934548356065947281;
	if (!(theta < std::numeric_limits<double>::infinity()))
	{
		// Poisson limit.
		if (y == 0) return -mu;
		return -stirlerr(y) - bd0(y, mu, y - mu) - 0.5 * (LN_2PI + std::log(y));
	}
	if (y == 0)
		return theta < mu ? theta * std::log(theta / (theta + mu)) : -theta * std::log1p(mu / theta);
	const double n = y + theta, r = theta + mu;
	const double d = theta * ((mu - y) / r);          // θ − nθ/(θ + μ) = −(y − nμ/(θ + μ))
	const double m_theta = theta * (n / r);          // nθ/(θ + μ)
	const double m_y = mu * (n / r);                 // nμ/(θ + μ)
	return stirlerr(n) - stirlerr(theta) - stirlerr(y) - bd0(theta, m_theta, d) - bd0(y, m_y, -d)
	       - 0.5 * std::log1p(y / theta) - 0.5 * (LN_2PI + std::log(y));
}

inline double negbin_loglik(const ColVector<double> &y, const ColVector<double> &mu, double theta)
{
	intptr_t n = y.size();
	double ll = 0;
	for (intptr_t i = 0; i < n; i++)
		ll += negbin_logpdf(y[i], std::max(mu[i], 1e-10), theta);
	return ll;
}

inline ColVector<double> negbin_variance(const ColVector<double> &mu, double theta)
{
	// V(μ) = μ + μ²/θ
	return (mu.array() + mu.array().square() / theta).matrix();
}

inline ColVector<double> negbin_mu_eta(const ColVector<double> &mu)
{
	return mu; // dμ/dη = μ for log link (same as Poisson)
}

inline ColVector<double> negbin_deviance_residuals(const ColVector<double> &y, const ColVector<double> &mu, double theta)
{
	intptr_t n = y.size();
	ColVector<double> dr(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double yi = y[i];
		double mi = std::max(mu[i], 1e-10);
		double d = 0;
		if (yi > 0) {
			d += yi * std::log(yi / mi);
		}
		// (y + θ) log((y + θ)/(μ + θ)), with log1p so that it stays accurate
		// for large θ (it tends to y − μ).
		d -= (yi + theta) * std::log1p((yi - mi) / (mi + theta));
		dr[i] = (yi >= mi ? 1.0 : -1.0) * std::sqrt(std::max(2.0 * d, 0.0));
	}
	return dr;
}

// --- Profile θ (NB dispersion) given (y, μ) ---
//
// At a fixed mean structure, the NB conditional log-likelihood
//
//   log L(θ) = Σ_i [lgamma(y_i + θ) − lgamma(θ) − lgamma(y_i + 1)
//                  + θ log(θ/(θ+μ_i)) + y_i log(μ_i/(θ+μ_i))]
//
// has a unique finite maximiser only when the data are overdispersed
// (Var(y) > E[y]); otherwise log L is monotone increasing in θ toward
// the Poisson-limit asymptote and the iteration is driven to the upper
// clamp 1e6.  This matches MASS::glm.nb's behaviour.
//
// Score and Hessian:
//   dL/dθ   = Σ [ψ(y_i+θ) − ψ(θ) + log(θ/(θ+μ_i)) + (μ_i − y_i)/(θ+μ_i)]
//   d²L/dθ² = Σ [ψ'(y_i+θ) − ψ'(θ) + μ_i/(θ(θ+μ_i)) + (y_i − μ_i)/(θ+μ_i)²]
//
// We work in the unconstrained τ = log θ parameterisation:
//   S(τ) = θ · dL/dθ
//   H(τ) = θ² · d²L/dθ² + θ · dL/dθ
//
// **Critical numerical note.** Past the maximiser, the NB log-lik approaches
// the Poisson asymptote from above; the τ-space Hessian flips sign there
// (the function becomes locally convex even though it's still decreasing).
// A pure Newton step on dL/dθ = 0 in this region inverts and walks θ off to
// the upper clamp.  We protect against this with a sign-of-curvature check
// (use Newton when H_τ < 0, gradient ascent otherwise) followed by a
// backtracking line search that only accepts steps which actually increase L.
// Without these guards the iteration is unsafe when initialised far above
// the optimum.  Validated against MASS::glm.nb on overdispersed synthetic
// data (n = 1000): converges to MASS's reference θ to ~10 digits from any
// reasonable starting value.
//
// `theta_init` is typically the previous iteration's θ (warm start) or a
// method-of-moments estimate ŷ²/(Var(y) − ŷ).
inline double profile_negbin_theta(const ColVector<double> &y,
                                    const ColVector<double> &mu,
                                    double theta_init,
                                    int max_iter = 50,
                                    double tol = 1e-9)
{
	constexpr double THETA_LOW  = 1e-3;
	constexpr double THETA_HIGH = 1e6;

	double theta = std::clamp(theta_init, THETA_LOW, THETA_HIGH);
	double L = negbin_loglik(y, mu, theta);
	const intptr_t n = y.size();

	for (int it = 0; it < max_iter; it++)
	{
		const double psi_t  = boost::math::digamma(theta);
		const double psip_t = boost::math::trigamma(theta);

		double dL_dt = 0;
		double d2L_dt2 = 0;

		for (intptr_t i = 0; i < n; i++)
		{
			const double yi = y[i];
			const double mi = std::max(mu[i], 1e-10);
			const double tm = theta + mi;

			dL_dt   += boost::math::digamma(yi + theta) - psi_t
			         + std::log(theta / tm)
			         + (mi - yi) / tm;

			d2L_dt2 += boost::math::trigamma(yi + theta) - psip_t
			         + mi / (theta * tm)
			         + (yi - mi) / (tm * tm);
		}

		const double S_tau = theta * dL_dt;
		const double H_tau = theta * theta * d2L_dt2 + theta * dL_dt;

		if (std::abs(S_tau) < tol) break;

		// Newton when locally concave (right sign for a maximum); fall
		// back to gradient ascent otherwise.  See header comment above
		// for why this matters past the maximum.
		double step;
		if (std::isfinite(H_tau) && H_tau < 0)
		{
			step = -S_tau / H_tau;
			step = std::clamp(step, -2.0, 2.0);
		}
		else
		{
			step = (S_tau > 0) ? +0.5 : -0.5;
		}

		// Backtracking line search: only accept a step that increases L.
		const double tau = std::log(theta);
		double theta_new = theta;
		double L_new = L;
		for (int bt = 0; bt < 25; bt++)
		{
			theta_new = std::clamp(std::exp(tau + step), THETA_LOW, THETA_HIGH);
			L_new = negbin_loglik(y, mu, theta_new);
			if (std::isfinite(L_new) && L_new > L) break;
			step *= 0.5;
			if (std::abs(step) < 1e-13) break;
		}

		if (!std::isfinite(L_new) || L_new <= L) break;  // line search exhausted
		theta = theta_new;
		L = L_new;
	}

	return theta;
}

// --- Beta (logit link, Ferrari & Cribari-Neto 2004 parameterisation) ---
//
// y ~ Beta(μφ, (1-μ)φ)  where φ > 0 is the precision parameter.
//
// E[Y] = μ,  Var(Y) = μ(1-μ) / (1+φ)
//
// log f(y|μ,φ) = lgamma(φ) - lgamma(μφ) - lgamma((1-μ)φ)
//              + (μφ - 1) log(y) + ((1-μ)φ - 1) log(1 - y)
//
// The logit link (η = log(μ/(1-μ))) is the standard link for beta regression.
// dμ/dη = μ(1-μ), same as binomial logit.
//
// The beta family is not an exponential dispersion family in μ, so the
// generic IWLS quantities (dμ/dη)²/V(μ) = (1+φ)μ(1−μ) and (y − μ)/(dμ/dη)
// are those of a quasi-likelihood with variance function μ(1−μ), not of
// this log-likelihood.  The family therefore carries its own (see
// beta_eta_derivs): with m = μ(1−μ), a = μφ, b = (1−μ)φ,
// y* = log(y/(1−y)) and μ* = ψ(a) − ψ(b),
//
//   score     ∂ℓ/∂η        = φ (y* − μ*) m
//   Fisher    E[−∂²ℓ/∂η²]  = φ² m² [ψ′(a) + ψ′(b)]            (IWLS weight)
//   observed  −∂²ℓ/∂η²     = φ² m² [ψ′(a) + ψ′(b)] − φ (y* − μ*) m (1 − 2μ)
//
// (E[y*] = μ*, so the Fisher weight is the expectation of the observed one.)
//
// Mathematical reference:
//   Ferrari, S. L. P. & Cribari-Neto, F. (2004). Beta regression for modelling
//   rates and proportions. Journal of Applied Statistics, 31(7), 799–815.

// Link and inverse link are the same as binomial logit.

// The response enters through log y and log(1 − y) of the data as given
// (as betareg and glmmTMB do): every y strictly between 0 and 1 is accepted
// (fit() refuses 0 and 1, and warns when some responses are within 1e-8 of a
// bound), and y is not clamped (audit A1-F5: it used to be clamped to
// [1e-10, 1 − 1e-10], so that the fit was that of altered data). μ is
// clamped to [1e-10, 1 − 1e-10], here and in the derivatives below, so that
// the shapes μφ and (1 − μ)φ stay positive.
inline double beta_logpdf(double y, double mu, double phi)
{
	const double mi = std::clamp(mu, 1e-10, 1.0 - 1e-10);
	const double a = mi * phi;           // shape1
	const double b = (1.0 - mi) * phi;   // shape2
	return std::lgamma(phi) - std::lgamma(a) - std::lgamma(b)
	       + (a - 1.0) * std::log(y) + (b - 1.0) * std::log(1.0 - y);
}

inline double beta_loglik(const ColVector<double> &y, const ColVector<double> &mu, double phi)
{
	intptr_t n = y.size();
	double ll = 0;
	for (intptr_t i = 0; i < n; i++)
		ll += beta_logpdf(y[i], mu[i], phi);
	return ll;
}

// Score, Fisher weight and observed weight of the beta log-likelihood on the
// logit scale (see the block comment above).  μ is clamped to
// [1e-10, 1 − 1e-10] exactly as in beta_loglik, so that the score is the
// derivative of the log-likelihood the engine evaluates; y is not clamped.
// Any of the three output pointers may be null.
//
// The outer optimisers can try values of φ for which μφ or (1 − μ)φ
// underflows to 0 (log φ → −∞) or overflows; ψ and ψ′ then return a
// non-finite value instead of throwing, as lgamma does in beta_loglik, and
// the inner solvers reject the point as they do a non-finite log-likelihood.
inline void beta_eta_derivs(const ColVector<double> &y, const ColVector<double> &mu, double phi,
                            ColVector<double> *score, ColVector<double> *fisher, ColVector<double> *observed)
{
	namespace bp = boost::math::policies;
	using nothrow = bp::policy<bp::domain_error<bp::ignore_error>, bp::pole_error<bp::ignore_error>,
	                           bp::overflow_error<bp::ignore_error>, bp::evaluation_error<bp::ignore_error>>;
	const nothrow pol;
	intptr_t n = y.size();
	if (score) score->resize(n);
	if (fisher) fisher->resize(n);
	if (observed) observed->resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double mi = std::clamp(mu[i], 1e-10, 1.0 - 1e-10);
		double yi = y[i];
		double a = mi * phi, b = (1.0 - mi) * phi, m = mi * (1.0 - mi);
		double dl_dmu = phi * (std::log(yi) - std::log1p(-yi)
		                       - boost::math::digamma(a, pol) + boost::math::digamma(b, pol));
		double w = phi * phi * m * m * (boost::math::trigamma(a, pol) + boost::math::trigamma(b, pol));
		if (score) (*score)[i] = dl_dmu * m;
		if (fisher) (*fisher)[i] = w;
		if (observed) (*observed)[i] = w - dl_dmu * m * (1.0 - 2.0 * mi);
	}
}

inline ColVector<double> beta_variance(const ColVector<double> &mu, double phi)
{
	// V(μ) = μ(1-μ) / (1+φ)
	return (mu.array() * (1.0 - mu.array()) / (1.0 + phi)).matrix();
}

inline ColVector<double> beta_deviance_residuals(const ColVector<double> &y, const ColVector<double> &mu, double phi)
{
	// Signed deviance residuals:
	//   d_i = sign(y_i - μ_i) * sqrt(2 * [loglik_sat_i - loglik_i])
	// where the saturated model has μ = y.
	intptr_t n = y.size();
	ColVector<double> dr(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double mi = std::clamp(mu[i], 1e-10, 1.0 - 1e-10);
		double yi = y[i];

		// Saturated: μ = y
		double a_sat = yi * phi, b_sat = (1.0 - yi) * phi;
		double ll_sat = std::lgamma(phi) - std::lgamma(a_sat) - std::lgamma(b_sat)
		                + (a_sat - 1.0) * std::log(yi) + (b_sat - 1.0) * std::log(1.0 - yi);

		// Fitted
		double a_fit = mi * phi, b_fit = (1.0 - mi) * phi;
		double ll_fit = std::lgamma(phi) - std::lgamma(a_fit) - std::lgamma(b_fit)
		                + (a_fit - 1.0) * std::log(yi) + (b_fit - 1.0) * std::log(1.0 - yi);

		double d = 2.0 * (ll_sat - ll_fit);
		dr[i] = (yi >= mi ? 1.0 : -1.0) * std::sqrt(std::max(d, 0.0));
	}
	return dr;
}

// --- Student t (identity link, location-scale regression) ---
//
// y ~ t(μ, σ, ν)  where μ is the location (mean for ν > 1),
// σ > 0 is the scale, and ν > 0 is the degrees of freedom.
//
// E[Y] = μ (for ν > 1),  Var(Y) = σ² ν/(ν−2) (for ν > 2)
//
// log f(y|μ,σ,ν) = lgamma((ν+1)/2) - lgamma(ν/2) - ½ log(νπσ²)
//                - (ν+1)/2 · log(1 + (y−μ)²/(νσ²))
//
// Identity link (η = μ): same as Gaussian.
//
// IWLS weights (Fisher scoring for the location parameter):
//   w_i = (ν + 1) / (ν σ² + (y_i − μ_i)²)
//
// These are observation-dependent and downweight outliers: when ν → ∞,
// w_i → 1/σ² (Gaussian); when ν is small, large residuals get much
// lower weight.  This is what makes t-regression robust.
//
// Mathematical reference:
//   Lange, K. L., Little, R. J. A. & Taylor, J. M. G. (1989). Robust
//   statistical modeling using the t distribution. JASA, 84(408), 881–896.

// Link and inverse link are the same as Gaussian (identity).

inline double student_loglik(const ColVector<double> &y, const ColVector<double> &mu,
                              double sigma, double nu)
{
	intptr_t n = y.size();
	double ll = 0;
	double log_const = std::lgamma(0.5 * (nu + 1.0)) - std::lgamma(0.5 * nu)
	                   - 0.5 * std::log(nu * M_PI * sigma * sigma);
	for (intptr_t i = 0; i < n; i++)
	{
		double r = y[i] - mu[i];
		ll += log_const - 0.5 * (nu + 1.0) * std::log(1.0 + r * r / (nu * sigma * sigma));
	}
	return ll;
}

inline ColVector<double> student_weights(const ColVector<double> &y, const ColVector<double> &mu,
                                       double sigma, double nu)
{
	// w_i = (ν + 1) / (ν σ² + (y_i − μ_i)²)
	intptr_t n = y.size();
	double nu_sigma2 = nu * sigma * sigma;
	ColVector<double> w(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double r = y[i] - mu[i];
		w[i] = (nu + 1.0) / (nu_sigma2 + r * r);
	}
	return w;
}

// Exact Hessian weights for the Laplace correction:
//
//   w_exact_i = ∂²(-log p(y_i|μ_i))/∂μ² = (ν+1)(νσ² − r_i²) / (νσ² + r_i²)²
//
// Differs from student_weights() (the Fisher-information / IRLS form) by
// the (νσ² − r²) factor in the numerator. For |r_i| > σ√ν, the weight
// becomes negative — corresponding to the inflection point of the
// Student-t log-density where outliers reduce, rather than increase,
// the local posterior precision.
//
// Used for the Laplace correction Z'WZ + D⁻¹ at the converged inner
// mode. The IRLS form (student_weights) is what PIRLS uses for outer
// iterations; the exact form here gives a tighter Laplace approximation
// matching glmmTMB / TMB at convergence, when the resulting H_uu is PD.
// (When it isn't, the engine falls back to student_weights.)
inline ColVector<double> student_laplace_weights(const ColVector<double> &y, const ColVector<double> &mu,
                                                double sigma, double nu)
{
	intptr_t n = y.size();
	double nu_sigma2 = nu * sigma * sigma;
	ColVector<double> w(n);
	for (intptr_t i = 0; i < n; i++)
	{
		double r = y[i] - mu[i];
		double r2 = r * r;
		double denom = nu_sigma2 + r2;
		w[i] = (nu + 1.0) * (nu_sigma2 - r2) / (denom * denom);
	}
	return w;
}

inline ColVector<double> student_deviance_residuals(const ColVector<double> &y, const ColVector<double> &mu,
                                                  double sigma, double nu)
{
	// Signed deviance residuals: d_i = sign(y_i − μ_i) · sqrt(2 (ll_sat − ll_fit))
	// The saturated model has μ = y (ll_sat_i = log_const, since log(1 + 0) = 0).
	intptr_t n = y.size();
	ColVector<double> dr(n);
	double sigma2 = sigma * sigma;
	for (intptr_t i = 0; i < n; i++)
	{
		double r = y[i] - mu[i];
		// ll_sat_i - ll_fit_i = (ν+1)/2 · log(1 + r²/(νσ²))
		double d = (nu + 1.0) * std::log(1.0 + r * r / (nu * sigma2));
		dr[i] = (r >= 0 ? 1.0 : -1.0) * std::sqrt(std::max(d, 0.0));
	}
	return dr;
}

} // namespace detail

// ---------------------------------------------------------------------------
// Third derivative of per-observation log-likelihood w.r.t. η.
// Placed outside detail:: because some use lambdas capturing family params.
// ---------------------------------------------------------------------------

namespace d3_detail {

// Gaussian (identity link): ℓ(η) = -(y-η)²/(2σ²) → ℓ'''(η) = 0 for all observations.
inline ColVector<double> gaussian_d3(const ColVector<double> &y, const ColVector<double> &mu,
                                   const ColVector<double> &eta)
{
	return ColVector<double>::Zero(y.size());
}

// Poisson (log link): ℓ(η) = yη - exp(η) → ℓ'''(η) = -exp(η) = -μ.
inline ColVector<double> poisson_d3(const ColVector<double> &y, const ColVector<double> &mu,
                                  const ColVector<double> &eta)
{
	return -mu;
}

// Binomial (logit link): ℓ'''(η) = −μ(1−μ)(1−2μ), computed from η (audit
// A1-F7): μ(1 − μ) = dμ/dη as in binomial_derivs_eta and 1 − 2μ = −tanh(η/2),
// accurate for every η, with no clamp.
inline ColVector<double> binomial_d3(const ColVector<double> &y, const ColVector<double> & /*mu*/,
                                   const ColVector<double> &eta)
{
	intptr_t n = y.size();
	ColVector<double> d3(n);
	for (intptr_t i = 0; i < n; i++)
	{
		const double t = std::exp(-std::abs(eta[i]));
		const double w = (t / (1.0 + t)) * (1.0 / (1.0 + t));
		d3[i] = w * std::tanh(0.5 * eta[i]);
	}
	return d3;
}

// Negative binomial (log link):
//   ℓ''(η)  = -θμ(θ+y) / (μ+θ)²
//   ℓ'''(η) = -θμ(θ+y)(θ-μ) / (μ+θ)³
// where μ = exp(η), θ = NB size parameter.
inline ColVector<double> negbin_d3(const ColVector<double> &y, const ColVector<double> &mu,
                                 const ColVector<double> &eta, double theta)
{
	intptr_t n = y.size();
	ColVector<double> d3(n);
	for (intptr_t i = 0; i < n; i++)
	{
		// As a product of ratios, which do not overflow for large θ (the
		// Poisson limit, where the value tends to −μ).
		double m = std::max(mu[i], 1e-10);
		double mt = m + theta;
		d3[i] = -m * (theta / mt) * ((theta + y[i]) / mt) * ((theta - m) / mt);
	}
	return d3;
}

// Beta (logit link): closed form of ℓ'''(η) (audit A1-F8; it used to be a
// third central difference with h = 1e-4, whose rounding error is of order
// 2e-4·|ℓ|). With m = μ(1 − μ), a = μφ, b = (1 − μ)φ, y* = log(y/(1 − y)),
// μ* = ψ(a) − ψ(b), and dμ/dη = m, dm/dη = m(1 − 2μ):
//
//   ℓ'''(η) = φ m [(1 − 2μ)² − 2m] (y* − μ*) − 3φ² m² (1 − 2μ) [ψ′(a) + ψ′(b)]
//             − φ³ m³ [ψ″(a) − ψ″(b)].
//
// μ = g⁻¹(η), clamped as in beta_loglik (μ is not read from `mu`: it is
// recomputed from η, see below); y is not clamped. ψ, ψ′, ψ″ return a
// non-finite value instead of throwing where the shapes underflow, as in
// beta_eta_derivs.
inline ColVector<double> beta_d3(const ColVector<double> &y, const ColVector<double> & /*mu*/,
                               const ColVector<double> &eta, double phi)
{
	namespace bp = boost::math::policies;
	using nothrow = bp::policy<bp::domain_error<bp::ignore_error>, bp::pole_error<bp::ignore_error>,
	                           bp::overflow_error<bp::ignore_error>, bp::evaluation_error<bp::ignore_error>>;
	const nothrow pol;
	intptr_t n = y.size();
	ColVector<double> d3(n);
	for (intptr_t i = 0; i < n; i++)
	{
		// μ and 1 − μ from η, each accurate (as for the binomial: 1 − μ
		// formed from μ loses relative precision as η grows), then clamped
		// to [1e-10, 1 − 1e-10] as in beta_loglik.
		const double t = std::exp(-std::abs(eta[i]));
		double lo = t / (1.0 + t), hi = 1.0 / (1.0 + t);
		if (lo < 1e-10) { lo = 1e-10; hi = 1.0 - 1e-10; }
		const double mi = eta[i] >= 0 ? hi : lo, mi1 = eta[i] >= 0 ? lo : hi;
		const double yi = y[i];
		const double a = mi * phi, b = mi1 * phi, m = mi * mi1, c = mi1 - mi;
		// The polygamma functions at a + 1 and b + 1: with ψ(x) = ψ(x + 1) − 1/x,
		// ψ′(x) = ψ′(x + 1) + 1/x², ψ″(x) = ψ″(x + 1) − 2/x³, the terms in 1/a
		// and 1/b of the formula above add up to exactly −2m(1 − 2μ); written
		// that way, nothing of size 1/a or 1/b has to cancel when a shape is
		// small (μ near 0 or 1, or a small φ).
		const double resid = (std::log(yi) - std::log1p(-yi))
		                     - (boost::math::digamma(a + 1.0, pol) - boost::math::digamma(b + 1.0, pol));
		const double psi1 = boost::math::trigamma(a + 1.0, pol) + boost::math::trigamma(b + 1.0, pol);
		const double psi2 = boost::math::polygamma(2, a + 1.0, pol) - boost::math::polygamma(2, b + 1.0, pol);
		d3[i] = phi * m * (c * c - 2.0 * m) * resid
		        - 3.0 * phi * phi * m * m * c * psi1
		        - phi * phi * phi * m * m * m * psi2
		        - 2.0 * m * c;
	}
	return d3;
}

// Student t (identity link):
//   ℓ_i(η) = const − (ν+1)/2 · log(1 + r²/(νσ²))   where r = y_i − η
//   ℓ'''(η) = −2(ν+1) r (3νσ² − r²) / (νσ² + r²)³
inline ColVector<double> student_d3(const ColVector<double> &y, const ColVector<double> &mu,
                                  const ColVector<double> &eta, double sigma, double nu)
{
	intptr_t n = y.size();
	ColVector<double> d3(n);
	double s2 = nu * sigma * sigma;

	for (intptr_t i = 0; i < n; i++)
	{
		double r = y[i] - mu[i]; // identity link: η = μ
		double r2 = r * r;
		double denom = s2 + r2;
		d3[i] = -2.0 * (nu + 1.0) * r * (3.0 * s2 - r2) / (denom * denom * denom);
	}
	return d3;
}

} // namespace d3_detail

// ---------------------------------------------------------------------------
// Factory method implementations (inline for header-only convenience)
// ---------------------------------------------------------------------------

inline Family Family::gaussian()
{
	Family f;
	f.name = "gaussian";
	f.link_name = "identity";
	f.theta = 0;
	f.linkinv = detail::gaussian_linkinv;
	f.link = detail::gaussian_link;
	f.loglik = detail::gaussian_loglik;
	f.variance = detail::gaussian_variance;
	f.mu_eta = detail::gaussian_mu_eta;
	f.deviance_residuals = detail::gaussian_deviance_residuals;
	f.loglik_d3 = d3_detail::gaussian_d3;
	return f;
}

inline Family Family::binomial()
{
	Family f;
	f.name = "binomial";
	f.link_name = "logit";
	f.theta = 0;
	f.linkinv = detail::binomial_linkinv;
	f.link = detail::binomial_link;
	f.loglik = detail::binomial_loglik;
	f.variance = detail::binomial_variance;
	f.mu_eta = detail::binomial_mu_eta;
	f.deviance_residuals = detail::binomial_deviance_residuals;
	f.loglik_d3 = d3_detail::binomial_d3;
	f.loglik_eta = detail::binomial_loglik_eta;
	f.derivs_eta = detail::binomial_derivs_eta;
	return f;
}

inline Family Family::poisson()
{
	Family f;
	f.name = "poisson";
	f.link_name = "log";
	f.theta = 0;
	f.linkinv = detail::poisson_linkinv;
	f.link = detail::poisson_link;
	f.loglik = detail::poisson_loglik;
	f.variance = detail::poisson_variance;
	f.mu_eta = detail::poisson_mu_eta;
	f.deviance_residuals = detail::poisson_deviance_residuals;
	f.loglik_d3 = d3_detail::poisson_d3;
	return f;
}

inline Family Family::negbin(double theta)
{
	Family f;
	f.name = "negbin";
	f.link_name = "log";
	f.theta = theta;
	f.linkinv = detail::negbin_linkinv;
	f.link = detail::negbin_link;
	f.mu_eta = detail::negbin_mu_eta;

	// Capture θ by value in lambdas.
	f.loglik = [theta](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::negbin_loglik(y, mu, theta);
	};
	f.variance = [theta](const ColVector<double> &mu) {
		return detail::negbin_variance(mu, theta);
	};
	f.deviance_residuals = [theta](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::negbin_deviance_residuals(y, mu, theta);
	};
	f.loglik_d3 = [theta](const ColVector<double> &y, const ColVector<double> &mu,
	                       const ColVector<double> &eta) {
		return d3_detail::negbin_d3(y, mu, eta, theta);
	};
	// Observed information in η, for the Laplace log-determinant (audit
	// A3b-F3): with ℓ = y log μ − (y + θ) log(μ + θ) + const and μ = e^η,
	// −∂²ℓ/∂η² = θ μ (y + θ) / (μ + θ)². The log link is not the canonical
	// link of the negative binomial, so this differs from the Fisher weight
	// θ μ / (μ + θ) that PIRLS iterates with (its expectation); it is
	// positive for every y ≥ 0. The Laplace approximation needs the
	// curvature at the mode, as glmmTMB (TMB) computes it; lme4's glmer.nb
	// uses the Fisher weight.
	f.observed_weights = [theta](const ColVector<double> &y, const ColVector<double> &mu) {
		ColVector<double> w(mu.size());
		for (Eigen::Index i = 0; i < mu.size(); i++)
		{
			// m · θ/(m + θ) · (y + θ)/(m + θ): no overflow for large θ (the
			// Poisson limit, where both ratios tend to 1).
			const double m = std::max(mu[i], 1e-10);
			w[i] = m * (theta / (m + theta)) * ((y[i] + theta) / (m + theta));
		}
		return w;
	};
	return f;
}

inline Family Family::beta(double phi)
{
	Family f;
	f.name = "beta";
	f.link_name = "logit";
	f.phi = phi;

	// Link and inverse link are the same as binomial logit.
	f.linkinv = detail::binomial_linkinv;
	f.link = detail::binomial_link;
	f.mu_eta = detail::binomial_mu_eta;

	// Capture φ by value in lambdas.
	f.loglik = [phi](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::beta_loglik(y, mu, phi);
	};
	f.variance = [phi](const ColVector<double> &mu) {
		return detail::beta_variance(mu, phi);
	};
	f.deviance_residuals = [phi](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::beta_deviance_residuals(y, mu, phi);
	};
	f.loglik_d3 = [phi](const ColVector<double> &y, const ColVector<double> &mu,
	                     const ColVector<double> &eta) {
		return d3_detail::beta_d3(y, mu, eta, phi);
	};
	// Inner-loop quantities of the beta log-likelihood itself (not the
	// quasi-likelihood ones that variance and mu_eta would give).
	f.custom_weights = [phi](const ColVector<double> &y, const ColVector<double> &mu) {
		ColVector<double> w;
		detail::beta_eta_derivs(y, mu, phi, nullptr, &w, nullptr);
		return w;
	};
	f.score_eta = [phi](const ColVector<double> &y, const ColVector<double> &mu) {
		ColVector<double> s;
		detail::beta_eta_derivs(y, mu, phi, &s, nullptr, nullptr);
		return s;
	};
	f.observed_weights = [phi](const ColVector<double> &y, const ColVector<double> &mu) {
		ColVector<double> w;
		detail::beta_eta_derivs(y, mu, phi, nullptr, nullptr, &w);
		return w;
	};
	return f;
}

inline Family Family::student(double sigma, double nu)
{
	Family f;
	f.name = "student";
	f.link_name = "identity";
	f.sigma = sigma;
	f.nu = nu;

	// Identity link: same as Gaussian.
	f.linkinv = detail::gaussian_linkinv;
	f.link = detail::gaussian_link;
	f.mu_eta = detail::gaussian_mu_eta;

	// V(μ) = 1 for IWLS fallback (not used when custom_weights is set).
	f.variance = detail::gaussian_variance;

	// Capture σ and ν by value in lambdas.
	f.loglik = [sigma, nu](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::student_loglik(y, mu, sigma, nu);
	};
	f.deviance_residuals = [sigma, nu](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::student_deviance_residuals(y, mu, sigma, nu);
	};
	f.custom_weights = [sigma, nu](const ColVector<double> &y, const ColVector<double> &mu) {
		return detail::student_weights(y, mu, sigma, nu);
	};
	f.loglik_d3 = [sigma, nu](const ColVector<double> &y, const ColVector<double> &mu,
	                           const ColVector<double> &eta) {
		return d3_detail::student_d3(y, mu, eta, sigma, nu);
	};
	return f;
}

inline Family Family::from_name(const String &name)
{
	if (name == "gaussian") return gaussian();
	if (name == "binomial") return binomial();
	if (name == "poisson")  return poisson();
	if (name == "negbin")   return negbin(1.0);      // default θ; caller should update
	if (name == "beta")     return beta(1.0);         // default φ; caller should update
	if (name == "student")  return student(1.0, 5.0); // default σ, ν; caller should update
	throw error("Unknown family: \"%\"", name);
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_FAMILY_HPP
