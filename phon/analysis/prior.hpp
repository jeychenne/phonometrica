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
 * Created: 12/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Prior specification for INLA-style approximate Bayesian inference.                                         *
 *                                                                                                                     *
 * The individual prior types provide log_density() as a template so that the same code works for both double          *
 * (general use) and CppAD::AD<double> (automatic differentiation in the Laplace engine). The template bodies use      *
 * only standard arithmetic operators and, where needed, unqualified calls to log() — ADL finds CppAD::log for         *
 * AD<double>, and the using-declaration provides std::log for plain double.                                           *
 *                                                                                                                     *
 * Credits: the priors are written from the publications below. The PC prior on a standard deviation is the            *
 * exponential prior of Simpson et al. (2017), as in R-INLA's inla.pc.dprec (R-INLA: Håvard Rue, Finn Lindgren, Elias  *
 * Teixeira Krainski; MIT); the Gamma(2, 0.1) prior of the Student t's nu is the documented default of brms            *
 * (Paul-Christian Bürkner; GPL-2), taken from Juárez & Steel (2010); the LKJ prior on correlation matrices is that of *
 * Lewandowski, Kurowicka & Joe (2009). No code of R-INLA or brms is used.                                             *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   Simpson, Rue, Riebler, Martins & Sørbye (2017). Penalising model component complexity: a principled,              *
 *     practical approach to constructing priors. Statistical Science 32(1).                                           *
 *   Rue, Martino & Chopin (2009). Approximate Bayesian inference for latent Gaussian models by using integrated       *
 *     nested Laplace approximations. JRSS-B 71(2).                                                                    *
 *   Juárez, M. A. & Steel, M. F. J. (2010). Model-based clustering of non-Gaussian panel data based on skew-t         *
 *     distributions. Journal of Business & Economic Statistics 28(1), 52–66.                                          *
 *   Lewandowski, Kurowicka & Joe (2009). Generating random correlation matrices based on vines and extended onion     *
 *     method. Journal of Multivariate Analysis 100(9), 1989–2001.                                                     *
 *   Bürkner (2017). brms: An R package for Bayesian multilevel models using Stan. JSS 80(1), 1–28.                    *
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

#ifndef PHONOMETRICA_PRIOR_HPP
#define PHONOMETRICA_PRIOR_HPP

#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>
#include <phon/string.hpp>
#include <phon/analysis/log_gamma.hpp>
#include <phon/array.hpp>
#include <boost/math/special_functions/gamma.hpp>
#include <phon/third_party/Eigen/Dense>
#include <phon/analysis/student_bounds.hpp>

namespace phonometrica::stats {

// =====================================================================
// Estimation method
// =====================================================================

enum class Estimation { Frequentist, Bayesian };


// =====================================================================
// Frequentist estimation method (Gaussian LMM only)
// =====================================================================
//
// ML is the default and applies to all model types. REML is an opt-in
// alternative for Gaussian linear mixed models only — it modifies the
// profiled Laplace objective by an additional + ½ log|XᵀV⁻¹X| term,
// giving unbiased variance-component estimates and matching lme4's
// default. For all non-Gaussian families and for fixed-effects-only
// models, REML is silently coerced to ML (with a fit_warning).
//
// REML log-likelihoods are NOT comparable across models with different
// fixed-effects designs — the comparison machinery enforces this with
// a hard error rather than a warning.
//
// GAMs (models with s(), te() or ti()): the method is the criterion that
// selects the smoothing parameters. REML (Laplace REML for the families
// other than the Gaussian) is their default (audit A4-F4); GCV is the
// prediction-error criterion, GCV for Gaussian models and UBRE (Mallows'
// C_p) for Poisson and binomial ones, as mgcv's method = "GCV.Cp"; ML is
// mgcv's method = "ML", the Laplace approximate marginal likelihood with the
// unpenalized coefficients as fixed parameters, whose scores compare() tests
// between GAMs. A GAM saved by an earlier version without a method was
// fitted by GCV/UBRE, and is read as Method::GCV.

enum class Method { ML, REML, GCV };


// =====================================================================
// Individual prior distributions
// =====================================================================

// Normal prior for fixed-effect coefficients.
// Default: N(0, 10) — weakly informative on the linear predictor scale.
struct NormalPrior
{
	double mean = 0.0;
	double sd = 10.0;

	// log p(x) = -0.5 log(2π) - log(σ) - (x - μ)² / (2σ²)
	template <typename T>
	T log_density(T x) const
	{
		static const double log_2pi = std::log(2.0 * M_PI);
		double log_sd = std::log(sd);
		double inv_sd = 1.0 / sd;
		T z = (x - T(mean)) * T(inv_sd);
		return T(-0.5 * log_2pi - log_sd) - T(0.5) * z * z;
	}
};


// Penalised complexity (PC) prior for a standard deviation σ > 0.
// Parameterised by a tail probability statement: P(σ > u) = alpha.
// This induces an Exponential(λ) prior on σ, with λ = -log(α) / u.
// Default: P(σ > 1) = 0.05, i.e. 95% of prior mass below σ = 1.
//
// Reference: Simpson et al. (2017).
struct PCPrior
{
	double u = 1.0;
	double alpha = 0.05;

	double rate() const { return -std::log(alpha) / u; }

	// log p(σ) = log(λ) - λσ     (σ > 0)
	template <typename T>
	T log_density(T sigma) const
	{
		double lambda = rate();
		return T(std::log(lambda)) - T(lambda) * sigma;
	}
};


// Half-Cauchy prior for a standard deviation σ > 0.
// p(σ) = 2 / (π s (1 + (σ/s)²))
// A popular weakly informative choice in the Stan community (Gelman 2006).
struct HalfCauchyPrior
{
	double scale = 2.5;

	// log p(σ) = log(2/π) - log(s) - log(1 + (σ/s)²)
	template <typename T>
	T log_density(T sigma) const
	{
		using std::log; // ADL finds CppAD::log for AD<double>
		static const double log_2_over_pi = std::log(2.0 / M_PI);
		double log_s = std::log(scale);
		double inv_s = 1.0 / scale;
		T z = sigma * T(inv_s);
		return T(log_2_over_pi - log_s) - log(T(1.0) + z * z);
	}
};


// Half-Normal prior for a standard deviation σ > 0.
// p(σ) = (2 / (s √(2π))) exp(-σ² / (2s²))
struct HalfNormalPrior
{
	double scale = 2.5;

	// log p(σ) = 0.5 log(2/π) - log(s) - σ² / (2s²)
	template <typename T>
	T log_density(T sigma) const
	{
		static const double log_2_over_pi = std::log(2.0 / M_PI);
		double log_s = std::log(scale);
		double inv_2s2 = 0.5 / (scale * scale);
		return T(0.5 * log_2_over_pi - log_s) - T(inv_2s2) * sigma * sigma;
	}
};


// Gamma prior for a positive parameter (e.g. NB θ, Gaussian precision, Beta φ).
// Parameterised by shape a and rate b: p(x) ∝ x^(a-1) exp(-bx).
// Default: Gamma(1, 0.01) — weakly informative for overdispersion.
struct GammaPrior
{
	double shape = 1.0;
	double rate = 0.01;

	// log p(x) = a log(b) - lgamma(a) + (a-1) log(x) - b x
	template <typename T>
	T log_density(T x) const
	{
		using std::log; // ADL finds CppAD::log for AD<double>
		double const_part = shape * std::log(rate) - log_gamma(shape);
		return T(const_part) + T(shape - 1.0) * log(x) - T(rate) * x;
	}
};


// Uniform prior for a bounded parameter (e.g. Student-t ν ∈ [NU_MIN, NU_MAX]).
// Density is constant inside [lower, upper], zero outside.
//
// One of two alternatives for PriorSpec::student_nu (the other is
// GammaPrior). Consumed by the Bayesian Student-t optimization path
// (PirlsObjective::eval and the two coordinated sites — see the
// coordination invariant in mixed_model.cpp). That path operates on
// plain double, so the branch on x is safe. If used in an AD-traced
// path later, replace the if with CppAD::CondExp.
struct UniformPrior
{
	double lower = 0.0;
	double upper = 1.0;

	// log p(x) = -log(upper - lower) inside [lower, upper], else hard barrier.
	// Returns a large finite negative outside support rather than -∞ so the
	// L-BFGS gradient finite-differences stay well-defined (a true -∞ would
	// give NaN-via-cancellation in the central-difference stencil).
	template <typename T>
	T log_density(T x) const
	{
		double log_width = std::log(upper - lower);
		if (x < T(lower) || x > T(upper))
			return T(-1e30);
		return T(-log_width);
	}
};


// =====================================================================
// Student-t ν prior: choice between Uniform and Gamma
// =====================================================================
//
// Two reasonable shapes exist in the literature for the degrees-of-freedom
// parameter of a Student-t likelihood:
//
//   UniformPrior{NU_MIN, NU_MAX}
//     Weakly-informative: any ν in support is equally plausible.  Useful
//     when prior beliefs are genuinely flat.  Drawback on log-scale
//     optimization: combined with the dν/dlog ν = ν Jacobian, the
//     log-space prior gradient is identically +1 throughout support, i.e.
//     monotonically increases in log ν.  On ν-insensitive (near-Gaussian)
//     data, the posterior pegs at NU_MAX with no resistance — there is no
//     asymptotic shape from the prior to pull it back.
//
//   GammaPrior{2.0, 0.1}
//     Mode at (a-1)/b = 10, mean at a/b = 20, with a finite tail that
//     decays at large ν.  Pulls the log-space posterior back from large
//     ν, producing finite posterior moments even on ν-insensitive data.
//     This is brms's documented default (from Juárez & Steel 2010), and
//     the reference values in Phon's Bayesian Student-t test suite are
//     generated against this prior.
//
// Phon defaults to GammaPrior{2.0, 0.1} for parity with brms.  Users who
// genuinely want flat-on-ν can assign a UniformPrior to the same field.
//
// The variant dispatch is via std::visit; both members provide a
// template log_density that works for plain double and CppAD::AD<double>.
using StudentNuPrior = std::variant<UniformPrior, GammaPrior>;

// Visitor-dispatched log-density for StudentNuPrior.  Provides a uniform
// interface so call sites do not need to switch on the variant alternative.
template <typename T>
T log_density(const StudentNuPrior &prior, T x)
{
	return std::visit([&](const auto &p) -> T { return p.log_density(x); }, prior);
}

// True when the variant holds the default Gamma(2.0, 0.1) — used by
// prior_script_lines() and any diagnostic that needs to suppress
// summary lines for an unchanged default.  Returns false for any
// UniformPrior or any Gamma with non-default parameters.
inline bool is_default_student_nu_prior(const StudentNuPrior &prior)
{
	if (!std::holds_alternative<GammaPrior>(prior)) return false;
	const auto &g = std::get<GammaPrior>(prior);
	return g.shape == 2.0 && g.rate == 0.1;
}

// The log of the mass that the prior of ν puts on [lower, upper], the box to
// which the model restricts ν ([NU_MIN, NU_MAX]). The engines evaluate the
// density of the prior as stated (Gamma(2, 0.1) by default) inside the box:
// as a prior of a ν restricted to the box it is this mass short of 1, a
// constant that the log marginal likelihood subtracts (fix batch 24): about
// −0.0177 for the default prior, which puts 0.9825 of its mass on [2, 1000].
// It changes no estimate.
inline double student_nu_box_log_mass(const StudentNuPrior &prior, double lower = NU_MIN, double upper = NU_MAX)
{
	if (const auto *g = std::get_if<GammaPrior>(&prior))
	{
		// P(lower ≤ ν ≤ upper) = Q(a, b·lower) − Q(a, b·upper), Q the regularised upper incomplete gamma function.
		const double m = boost::math::gamma_q(g->shape, g->rate * lower) - boost::math::gamma_q(g->shape, g->rate * upper);
		return m > 0 ? std::log(m) : -std::numeric_limits<double>::infinity();
	}
	const auto &u = std::get<UniformPrior>(prior);
	const double lo = std::max(u.lower, lower), hi = std::min(u.upper, upper);
	return hi > lo ? std::log((hi - lo) / (u.upper - u.lower)) : -std::numeric_limits<double>::infinity();
}


// =====================================================================
// Variance prior: a tagged choice among PC / HalfCauchy / HalfNormal
// =====================================================================

enum class VariancePriorType { PC, HalfCauchy, HalfNormal };

struct VariancePrior
{
	VariancePriorType type = VariancePriorType::PC;

	// Parameters are stored uniformly; interpretation depends on type.
	// PC:         param1 = u,     param2 = alpha
	// HalfCauchy: param1 = scale, param2 unused
	// HalfNormal: param1 = scale, param2 unused
	double param1 = 1.0;
	double param2 = 0.05;

	template <typename T>
	T log_density(T sigma) const
	{
		switch (type)
		{
		case VariancePriorType::PC:
		{
			PCPrior p;
			p.u = param1;
			p.alpha = param2;
			return p.log_density(sigma);
		}
		case VariancePriorType::HalfCauchy:
		{
			HalfCauchyPrior p;
			p.scale = param1;
			return p.log_density(sigma);
		}
		case VariancePriorType::HalfNormal:
		{
			HalfNormalPrior p;
			p.scale = param1;
			return p.log_density(sigma);
		}
		}
		return T(0); // unreachable
	}
};


// =====================================================================
// PriorSpec: complete prior specification for a model
// =====================================================================

struct PriorSpec
{
	// ---- Fixed effects ----
	// Default prior applied to all fixed-effect coefficients.
	NormalPrior fixed_effects;

	// Per-coefficient overrides, keyed by coefficient name (e.g. "age").
	// If a coefficient name is found here, its prior is used instead of
	// the default fixed_effects prior.
	std::map<String, NormalPrior> coefficient_priors;

	// ---- Variance components (random-effect SDs) ----
	// Applied to each random-effect group's standard deviation(s).
	VariancePrior variance_components;

	// LKJ-style prior on the correlation structure of the random-effect
	// covariance, applied when a group has q_g ≥ 2 random terms
	// (intercept + slope, or multiple slopes).  The density is
	//
	//     p(R | η) ∝ |R|^(η − 1)
	//
	// where R is the correlation matrix derived from D = σ R σ via
	// R_ij = D_ij / (σ_i σ_j).  η = 1 is uniform over correlation matrices
	// (the default — equivalent to no correlation prior); η > 1 concentrates
	// mass toward the identity (independent random terms); η < 1 pushes
	// toward highly correlated random terms.  In typical mixed-model
	// applications, η = 2 gives a mildly regularising prior.
	// Reference: Lewandowski, Kurowicka & Joe (2009), J. Multivariate Anal.
	double lkj_eta = 1.0;
	// Cleared by set_lkj(): an LKJ prior set by the user is on the
	// correlations of the user's columns (see random_centring).
	bool lkj_auto = true;

	// ---- Residual SD (Gaussian family only) ----
	VariancePrior residual;

	// ---- Family-specific dispersion priors ----
	// Negative binomial θ (overdispersion): Gamma prior.
	GammaPrior negbin_theta;

	// Beta φ (precision): Gamma prior.
	GammaPrior beta_phi;

	// Student-t ν (degrees of freedom): variant prior over Uniform | Gamma.
	// Default: Gamma(2.0, 0.1) — matches brms's documented default (Juárez &
	// Steel 2010) and the reference
	// values in the Bayesian Student-t validation suite.  Mode at 10, mean
	// at 20, with a finite tail; on ν-insensitive (near-Gaussian) data this
	// produces a finite posterior rather than pegging at the NU_MAX clamp
	// boundary the way the older UniformPrior default did.
	//
	// To use a flat prior instead, assign `UniformPrior{NU_MIN, NU_MAX}`
	// (or any other bounded window) to this field after constructing the
	// PriorSpec.
	//
	// Student-t σ uses the existing `residual` field — σ plays the residual-
	// scale role for Student-t the same way σ_residual does for Gaussian,
	// and the auto-scaling at fitting.cpp:1549 already produces the right
	// data-scaled PC prior. No separate field is needed.
	StudentNuPrior student_nu = GammaPrior{2.0, 0.1};

	// ---- Auto-scaling flags ----
	// When true, the corresponding prior is replaced at fit time by a
	// data-scaled weakly informative default (see resolve_default_priors in
	// fitting.cpp; not brms's defaults). User calls to set_fixed(prior, mean,
	// sd) / set_variance() / set_residual() clear the flag. The automatic
	// prior of the intercept does not depend on fixed_auto: it is replaced
	// only by a prior set on "Intercept" by name.
	bool fixed_auto = true;
	bool variance_auto = true;
	bool residual_auto = true;

	// ---- The priors a fit used (filled by fit(), saved with the analysis) ----
	//
	// The automatic priors depend on the design (the scale of each column and
	// the means of the columns), so they are known only once the design is
	// built. A spec as the user builds it has none of these.
	bool resolved = false;
	// s: 2.5 sd(y) for an identity link, max(2.5, 2.5 sd(y on the link
	// scale)) otherwise, on the rows of the fit.
	double default_scale = 0.0;
	// The automatic prior of each parametric coefficient that has one: the
	// intercept, and every other coefficient while fixed_auto is set
	// (N(0, s / d_j), d_j the scale of the column). A prior the user sets by
	// name (coefficient_priors) takes precedence.
	std::map<String, NormalPrior> auto_coefficient_priors;
	// When set, the automatic prior of the intercept is a prior on the value
	// of the linear predictor at the means of the parametric columns, a'β with
	// a = (1, x̄_1, ..., x̄_p), not on the intercept itself (audit A5a-F1). The
	// means are those of the rows of the fit, by coefficient name.
	bool intercept_at_means = false;
	std::map<String, double> column_means;
	// The automatic prior of a slope k is on β_k + Σ_j w_kj β_j: its
	// coefficient in the model whose numeric components are centred at their
	// means inside every product column (see FixedEffectPrior). By name: the
	// terms (j, w_kj) of each coefficient that has some.
	std::map<String, std::vector<std::pair<String, double>>> centred_terms;
	// The parametric coefficients of the model, in order.
	Array<String> coefficient_names;
	// One prior per random-effect standard deviation, with its name
	// ("sd(x|g)"), in the order of the engine's variance components (random
	// terms in the order of the formula, their columns in order). Empty: the
	// common variance_components prior for every one.
	std::vector<std::pair<String, VariancePrior>> variance_term_priors;
	// For each random term (in the engine's order), the matrix T (q × q,
	// row-major) such that the automatic priors of its standard deviations
	// and correlations are on the covariance D_c = T D Tᵀ of the effects of
	// its columns with the numeric predictors centred at their means (the
	// random intercept at the means of the predictors; fix batch 16). Empty
	// for a term where T = I, and for every term when the variance or the
	// LKJ prior was set by the user (one parameterisation per term).
	std::vector<std::vector<double>> random_centring;
	// Internal to the mode search of mixed models (second_mode in
	// mixed_model.cpp): random_term_log_prior is then the density of the
	// parameters of T D Tᵀ, without the Jacobian of the change to those of D.
	bool density_of_centred = false;
	bool has_random_effects = false;
	bool has_smooths = false;       // the variance prior is also that of the smooths' SDs
	bool has_correlations = false;  // a random term with two columns or more (LKJ prior)

	// ---- Convenience ----

	// The prior of a fixed-effect coefficient: the user's prior on it if
	// there is one, otherwise its automatic prior, otherwise the default.
	// For the intercept with intercept_at_means, the prior is on a'β (see
	// FixedEffectPrior), not on the coefficient itself.
	const NormalPrior &prior_for(const String &coef_name) const
	{
		auto it = coefficient_priors.find(coef_name);
		if (it != coefficient_priors.end())
			return it->second;
		auto ia = auto_coefficient_priors.find(coef_name);
		if (ia != auto_coefficient_priors.end())
			return ia->second;
		return fixed_effects;
	}

	// The prior of variance component k of `total` (see variance_term_priors).
	const VariancePrior &variance_prior_at(size_t k, size_t total) const
	{
		if (variance_term_priors.size() == total && k < total)
			return variance_term_priors[k].second;
		return variance_components;
	}

	// Compute the total log-prior for variance components.
	// sigma is a pointer to ngroups standard deviations (0-indexed).
	template <typename T>
	T log_prior_variance(const T *sigma, intptr_t ngroups) const
	{
		T lp = T(0);
		for (intptr_t g = 0; g < ngroups; g++)
			lp += variance_components.log_density(sigma[g]);
		return lp;
	}

	// Construct a default PriorSpec (weakly informative).
	static PriorSpec default_spec()
	{
		return PriorSpec();
	}
};


// =====================================================================
// FixedEffectPrior: the prior of the fixed effects of one design
// =====================================================================
//
// Independent normal priors on c_j'β, j = 0..p−1, with c_j = e_j + Σ_k w_jk e_k
// (k ≠ j). For a coefficient with a prior of its own (set by name, or the
// common prior of set_fixed(prior, mean, sd)) c_j = e_j. The automatic
// priors are on the coefficients of the model in which the numeric
// components of every product column are centred at their means
// (PriorSpec::centred_terms; audit A5a-F1, fix batch 16): with x̃ = x − x̄,
// a column F·x·z (F a product of factor indicators, possibly none) is
// F·(x̃ + x̄)(z̃ + z̄), so Xβ = X̃γ with γ_k = β_k + Σ_j (Π of the means of
// the numeric components of j that k lacks) β_j, over the columns j with the
// same factor part as k and numeric components that include k's: the main
// effect of f is its effect at the mean of x, the slope of x in x*z its slope
// at the mean of z. The automatic intercept prior is on the linear predictor
// at the means of all the columns (PriorSpec::intercept_at_means), w_0k = x̄_k.
//
// w_jk ≠ 0 only when column k is of higher order than column j (a strict
// partial order) or j is the intercept, so C (rows c_j') is I + N with N
// nilpotent: det C = 1, and
//
//     p(β) = Π_j N(c_j'β; m_j, s_j²)
//
// is a proper Gaussian density on β, with precision Λ = C' diag(1/s_j²) C,
// log|Λ| = −2 Σ log s_j. Prepared from a PriorSpec by resolve_fixed_prior(),
// once per use (lookups by name: a few map searches per coefficient).
struct FixedEffectPrior
{
	intptr_t p = 0;
	Eigen::VectorXd mean, sd;   // of c_j'β
	// The off-diagonal terms of each row: (k, w_jk).
	std::vector<std::vector<std::pair<intptr_t, double>>> extra;

	// c_j'β
	template <class Vec>
	double lin(intptr_t j, const Vec &beta) const
	{
		double v = beta[j];
		for (auto &kw : extra[(size_t) j]) v += kw.second * beta[kw.first];
		return v;
	}

	// Σ ((c_j'β − m_j) / s_j)²
	template <class Vec>
	double quad(const Vec &beta) const
	{
		double q = 0.0;
		for (intptr_t j = 0; j < p; j++)
		{
			const double z = (lin(j, beta) - mean[j]) / sd[j];
			q += z * z;
		}
		return q;
	}

	double log_sd_sum() const
	{
		double v = 0.0;
		for (intptr_t j = 0; j < p; j++) v += std::log(sd[j]);
		return v;
	}

	// −log p(β), with its normalising constant (det C = 1).
	template <class Vec>
	double nll(const Vec &beta) const
	{
		static const double log_2pi = std::log(2.0 * M_PI);
		return 0.5 * double(p) * log_2pi + log_sd_sum() + 0.5 * quad(beta);
	}

	// Row j of C as (index, value) pairs, the diagonal first.
	std::vector<std::pair<intptr_t, double>> row(intptr_t j) const
	{
		std::vector<std::pair<intptr_t, double>> r;
		r.emplace_back(j, 1.0);
		for (auto &kw : extra[(size_t) j]) r.push_back(kw);
		return r;
	}

	// add(k, l, v) for each entry of Λ, rhs_add(k, v) for each entry of
	// Λμ = Σ_j c_j m_j / s_j².
	template <class AddH, class AddR>
	void for_each_term(AddH add, AddR rhs_add) const
	{
		for (intptr_t j = 0; j < p; j++)
		{
			const double w = 1.0 / (sd[j] * sd[j]);
			const auto r = row(j);
			for (auto &[k, ck] : r)
			{
				rhs_add(k, w * ck * mean[j]);
				for (auto &[l, cl] : r) add(k, l, w * ck * cl);
			}
		}
	}

	// H += Λ, rhs += Λμ (top-left p × p block of a dense or sparse matrix
	// whose entries there exist).
	template <class Mat>
	void add_to(Mat &H, Eigen::VectorXd *rhs) const
	{
		for_each_term([&](intptr_t k, intptr_t l, double v) { H.coeffRef(k, l) += v; },
		              [&](intptr_t k, double v) { if (rhs) (*rhs)[k] += v; });
	}

	Eigen::MatrixXd precision() const
	{
		Eigen::MatrixXd L = Eigen::MatrixXd::Zero(p, p);
		add_to(L, nullptr);
		return L;
	}

	Eigen::MatrixXd matrix() const   // C
	{
		Eigen::MatrixXd C = Eigen::MatrixXd::Zero(p, p);
		for (intptr_t j = 0; j < p; j++)
			for (auto &[k, v] : row(j)) C(j, k) += v;
		return C;
	}
};

// The fixed-effect prior of the first p coefficients named in `names`.
//
// The names are only read here: no string is copied, so that several threads
// may call this function with the same `priors` and `names` (the points of the
// integration over the hyperparameters, evaluated in parallel: a copy of a
// string adds a reference to its buffer, which only the thread that owns the
// string may do).
inline FixedEffectPrior resolve_fixed_prior(const PriorSpec &priors, const Array<String> &names, intptr_t p)
{
	FixedEffectPrior fp;
	fp.p = p;
	fp.mean.resize(p);
	fp.sd.resize(p);
	fp.extra.resize((size_t) p);
	struct ByName
	{
		bool operator()(const String *a, const String *b) const { return *a < *b; }
	};
	std::map<const String *, intptr_t, ByName> index;   // by name, without a copy of it
	for (intptr_t j = 0; j < p; j++)
	{
		const String &name = names[j];
		const NormalPrior &pr = priors.prior_for(name);
		fp.mean[j] = pr.mean;
		fp.sd[j] = pr.sd;
		index[&name] = j;
	}
	for (intptr_t j = 0; j < p; j++)
	{
		const String &name = names[j];
		// Only automatic priors are centred.
		if (priors.coefficient_priors.count(name) || !priors.auto_coefficient_priors.count(name)) continue;
		if (name == "Intercept")
		{
			if (!priors.intercept_at_means) continue;
			for (intptr_t k = 0; k < p; k++)
			{
				if (k == j) continue;
				auto it = priors.column_means.find(names[k]);
				if (it != priors.column_means.end() && std::isfinite(it->second) && it->second != 0.0)
					fp.extra[(size_t) j].emplace_back(k, it->second);
			}
			continue;
		}
		auto it = priors.centred_terms.find(name);
		if (it == priors.centred_terms.end()) continue;
		for (auto &[other, w] : it->second)
		{
			auto ik = index.find(&other);
			if (ik != index.end() && ik->second != j && std::isfinite(w) && w != 0.0)
				fp.extra[(size_t) j].emplace_back(ik->second, w);
		}
	}
	return fp;
}


// =====================================================================
// The prior of the covariance matrix of one random term
// =====================================================================
//
// The engine works on θ = (τ, ω) for each random term: τ_t = log σ_t and ω
// the stick-breaking coordinates of the Cholesky factor L_R of the
// correlation matrix R (unpack_cholesky in mixed_model.cpp). With z = tanh ω,
// row by row,
//
//   L_R[i,j] = z_ij Π_{k<j} √(1 − z_ik²)  (j < i),    L_R[i,i] = Π_{k<i} √(1 − z_ik²),
//
// and D = diag(σ) R diag(σ). The prior is a density on θ:
//
//   log p(θ) = Σ_t [log p_t(σ_t) + log σ_t]                         SD priors, τ → σ
//            + Σ_{i≥1} (q − i − 1 + 2(η − 1)) log L_R[i,i]          LKJ(η) on L_R
//            + log |∂L_R / ∂ω|                                      stick-breaking
//
// that is log p(σ, R) + log |∂(σ, R)/∂θ|: the LKJ density (Lewandowski,
// Kurowicka & Joe 2009) on the Cholesky factor and the Jacobian of the
// transform, as the Stan Reference Manual documents them. The last two lines
// are computed from ω itself. As 1 − z² = 1/cosh² ω,
//
//   log L_R[i,i]  = −Σ_{k<i} log cosh ω_ik,
//   log |∂L_R/∂ω| = Σ_{i>j} [log(1 − z_ij²) + ½ log(1 − Σ_{k<j} L_R[i,k]²)]
//                 = −Σ_{i>k} (2 + (i − 1 − k)) log cosh ω_ik
//
// (∂z/∂ω = 1 − z², and ∂L_R[i,j]/∂z_ij = Π_{k<j} √(1 − z_ik²), a product in
// which ω_ik appears for each of the i − 1 − k columns j between k and i).
// The coordinate of column k of a row thus has the coefficient
// (q − i − 1 + 2(η − 1)) + 2 + (i − 1 − k) = q − k − 2 + 2η, whatever the row:
//
//   log p(θ) = Σ_t [log p_t(σ_t) + τ_t] − Σ_{i>k} (q − k − 2 + 2η) log cosh ω_ik
//
// (the partial correlation z_ik has the density (1 − z²)^(η − 1 + (q − k − 2)/2)
// on (−1, 1), the Beta distribution of Lewandowski et al.). This is the same
// function as the three lines above, to the last term, without a
// factorization: it is exact to rounding for every finite θ, however close to
// singular D is.
//
// Until 2026-12-28 the functions below received D and recovered σ and L_R
// from its Cholesky factorization. Forming D and factorizing it again loses
// the small pivots of a nearly singular matrix (an error of 0.005 where the
// smallest L_R[i,i]² is 3e-13, and sooner for the non-Gaussian families, whose
// D was the inverse of a precision matrix), and a factorization that failed
// returned the density of zero correlations: 125 log units too high at a
// point met by a fit with six correlated effects, so that a few points of the
// integration over θ held all its weight (external audit of 2026-12-28; a
// binomial model with four correlated effects was affected in the same way).
// Checked in tools/test_prior_density.cpp against values computed from the
// definitions with 80 digits or more (tools/gen_prior_density_reference.py).
//
// When the priors are stated on the covariance of the centred effects,
// D_c = T D Tᵀ with T unit triangular (PriorSpec::random_centring), the
// density on θ is
//
//   p(θ) = p_c(σ_c, R_c) · |∂(σ_c, R_c)/∂D_c| · |∂D_c/∂D| · |∂D/∂θ|,
//
// where |∂D_c/∂D| = |det T|^(q+1) = 1 (D ↦ T D Tᵀ on symmetric matrices) and
// |∂D/∂(σ, R)| = 2^q Π σ_t^q (D_tt = σ_t², D_ij = σ_i σ_j R_ij). With
// K(θ) = log |∂D/∂θ|, the constant q log 2 left out,
//
//   log p(θ) = Σ_t [log p_t(σ_c,t) − q log σ_c,t] + (η − 1) log |R_c| + K(θ),
//
//   K(θ) = (q + 1) Σ_t τ_t + Σ_{i≥1} (q − i − 1) log L_R[i,i] + log |∂L_R/∂ω|
//
// (D from (σ, R), τ → σ, |∂R/∂L_R| from the LKJ density on L_R, and the
// stick-breaking term). Nothing is factorized here either: σ_c,t is the norm
// of row t of T L, L = diag(σ) L_R the Cholesky factor of D, and
// |R_c| = |D_c| / Π σ_c,t², where |D_c| = |D| = Π σ_t² Π L_R[i,i]² comes from θ.
// In terms of the density with the priors on D itself (raw_term_log_prior),
// this is raw(θ_c) − K(θ_c) + K(θ), θ_c the parameters of D_c.

// log cosh u, without overflow.
inline double log_cosh(double u)
{
	const double a = std::abs(u);
	return a + std::log1p(std::exp(-2.0 * a)) - std::log(2.0);
}

// The prior of the covariance D of one random term with the priors on D
// itself, on its parameters θ_g = (τ_0 .. τ_{q−1}, then ω by rows, q(q − 1)/2
// values): components k0 .. k0 + q − 1 of n_comp (see variance_prior_at),
// added to lp term by term, in the order of the terms.
inline double raw_term_log_prior(const double *theta_g, intptr_t q, const PriorSpec &priors, size_t k0, size_t n_comp,
                                 double lp = 0.0)
{
	for (intptr_t t = 0; t < q; t++)
		lp += priors.variance_prior_at(k0 + (size_t) t, n_comp).log_density(std::exp(theta_g[t])) + theta_g[t];
	const double *omega = theta_g + q;
	for (intptr_t i = 1; i < q; i++)
		for (intptr_t k = 0; k < i; k++)
			lp -= (double(q - k - 2) + 2.0 * priors.lkj_eta) * log_cosh(*omega++);
	return lp;
}

// log c(q, η), the normalising constant of the LKJ(η) density of a q × q
// correlation matrix: p(R) = |R|^(η − 1) / c(q, η) (Lewandowski, Kurowicka &
// Joe 2009, sec. 3.2), with
//
//   log c(q, η) = Σ_{k=1}^{q−1} [(2η − 2 + q − k)(q − k) log 2
//                                + (q − k) log B(η + (q − k − 1)/2, η + (q − k − 1)/2)],
//
// so that c(2, η) = 2^(2η − 1) B(η, η) and c(3, 1) = π²/2, the volume of the
// 3 × 3 correlation matrices. raw_term_log_prior leaves it out: it is a
// constant of θ, and the engines subtract it from the log marginal likelihood
// only (once per random term with q ≥ 2; fix batch 24, audit A6-F6), so that
// no objective, mode or weight changes. Checked by integrating the prior over
// the stick-breaking coordinates (tools/test_prior_density.cpp).
inline double lkj_log_normaliser(intptr_t q, double eta)
{
	if (q < 2) return 0.0;
	auto log_beta = [](double a, double b) { return log_gamma(a) + log_gamma(b) - log_gamma(a + b); };
	double c = 0.0;
	for (intptr_t k = 1; k < q; k++)
	{
		const double m = double(q - k), a = eta + 0.5 * (m - 1.0);
		c += (2.0 * eta - 2.0 + m) * m * std::log(2.0) + m * log_beta(a, a);
	}
	return c;
}

// K(θ_g) = log |∂D/∂θ|, without the constant q log 2 (see above).
inline double term_param_log_jacobian(const double *theta_g, intptr_t q)
{
	double k = 0.0;
	for (intptr_t t = 0; t < q; t++) k += double(q + 1) * theta_g[t];
	intptr_t c = q;
	for (intptr_t i = 1; i < q; i++)
	{
		double half_log_rem = 0.0;   // ½ log of what the columns before j leave of row i
		for (intptr_t j = 0; j < i; j++)
		{
			const double a = std::abs(theta_g[c++]);
			const double lc = a + std::log1p(std::exp(-2.0 * a)) - std::log(2.0);
			k += half_log_rem - 2.0 * lc;
			half_log_rem -= lc;
		}
		k += double(q - i - 1) * half_log_rem;   // log L_R(i, i)
	}
	return k;
}

// The parameters (q(q + 1)/2 values) of M D Mᵀ, from the Cholesky factor L of
// D. The factor of M D Mᵀ is taken from a QR decomposition of (M L)ᵀ, without
// forming that nearly singular matrix, and the ω without the cancellation of
// 1 − z² for a correlation close to ±1: with t_j the sum of the squares of
// row i from column j on, z = L_ij/√t_j and atanh z = asinh(L_ij/√t_{j+1}).
inline void transformed_term_params(const Eigen::MatrixXd &M, const Eigen::MatrixXd &L_D, double *to)
{
	const intptr_t q = M.rows();
	const Eigen::MatrixXd At = (M * L_D).transpose();
	Eigen::MatrixXd L = Eigen::HouseholderQR<Eigen::MatrixXd>(At).matrixQR()
	                        .triangularView<Eigen::Upper>().toDenseMatrix().transpose();
	for (intptr_t t = 0; t < q; t++)
		if (L(t, t) < 0) L.col(t) = -L.col(t);
	for (intptr_t t = 0; t < q; t++) to[t] = std::log(std::max(L.row(t).head(t + 1).norm(), 1e-300));
	intptr_t k = q;
	for (intptr_t i = 1; i < q; i++)
		for (intptr_t j = 0; j < i; j++)
			to[k++] = std::asinh(L(i, j) / std::max(L.row(i).segment(j + 1, i - j).norm(), 1e-300));
}

// The Cholesky factor L = diag(σ) L_R of D from θ_g, each entry as a product:
// L_R[i,j] = tanh ω_ij Π_{k<j} sech ω_ik and L_R[i,i] = Π_{k<i} sech ω_ik. This
// is the matrix of unpack_cholesky (mixed_model.cpp), which carries what is
// left of the row, 1 − Σ_{k<j} L_R[i,k]², from column to column: once a
// correlation coordinate exceeds 9 that remainder has few correct digits (it
// is 0 from 19 on), and the entries that follow it, although below 1e-8 of
// σ_i, are what an SD of D_c is made of when the other terms of its row of
// T L cancel. Here every entry is exact to rounding.
inline Eigen::MatrixXd term_cholesky_factor(const double *theta_g, intptr_t q)
{
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
	intptr_t c = q;
	for (intptr_t i = 0; i < q; i++)
	{
		double rest = std::exp(theta_g[i]);   // σ_i Π_{k<j} sech ω_ik
		for (intptr_t j = 0; j < i; j++)
		{
			const double w = theta_g[c++];
			L(i, j) = rest * std::tanh(w);
			rest /= std::cosh(w);
		}
		L(i, i) = rest;
	}
	return L;
}

// The log prior density, on the engine's parameters θ_g, of the covariance D
// of one random term with q effects: with the priors on D itself, or (T
// given) on D_c = T D Tᵀ; added to lp. The floor on the variances only avoids
// log(0): D is in the units of the effects, and an SD of 1e-10 is an ordinary
// value for the slope of a predictor in the hundreds of millions, below which
// the prior must go on decreasing.
inline double random_term_log_prior(const double *theta_g, intptr_t q, const PriorSpec &priors, size_t k0, size_t n_comp,
                                    const Eigen::MatrixXd *T, double lp = 0.0)
{
	if (!T) return raw_term_log_prior(theta_g, q, priors, k0, n_comp, lp);
	const Eigen::MatrixXd L = term_cholesky_factor(theta_g, q);
	if (priors.density_of_centred)
	{
		// The density of the parameters of D_c, without the Jacobian of the
		// change to those of D (the mode search in both sets of coordinates).
		std::vector<double> centred((size_t) (q + q * (q - 1) / 2));
		transformed_term_params(*T, L, centred.data());
		return lp + raw_term_log_prior(centred.data(), q, priors, k0, n_comp);
	}
	const Eigen::MatrixXd B = (*T) * L;   // D_c = B Bᵀ
	double v = term_param_log_jacobian(theta_g, q), sum_log_sd = 0.0;
	for (intptr_t t = 0; t < q; t++)
	{
		const double sd = std::sqrt(std::max(B.row(t).squaredNorm(), 1e-300)), log_sd = std::log(sd);
		v += priors.variance_prior_at(k0 + (size_t) t, n_comp).log_density(sd) - double(q) * log_sd;
		sum_log_sd += log_sd;
	}
	if (priors.lkj_eta != 1.0)
	{
		// log |R_c| = log |D| − 2 Σ log σ_c, with log |D| from θ_g.
		double log_det = 0.0;
		for (intptr_t t = 0; t < q; t++) log_det += 2.0 * theta_g[t];
		for (intptr_t c = q; c < q + q * (q - 1) / 2; c++) log_det -= 2.0 * log_cosh(theta_g[c]);
		v += (priors.lkj_eta - 1.0) * (log_det - 2.0 * sum_log_sd);
	}
	return lp + v;
}


// =====================================================================
// Checks of the values of priors (audit A5a-F11)
// =====================================================================
//
// Each returns an empty string when the values are valid, otherwise a short
// message that names the function and the argument. Used by the script
// setters of both hosts and again by fit(), for priors built in C++ or read
// from a saved analysis.

inline std::string format_prior_value(double v)
{
	char buf[64];
	std::snprintf(buf, sizeof buf, "%g", v);
	return buf;
}

inline std::string check_normal_prior(const char *fn, double mean, double sd)
{
	if (!std::isfinite(mean))
		return std::string(fn) + ": the mean must be a finite number (got " + format_prior_value(mean) + ")";
	if (!(sd > 0.0) || !std::isfinite(sd))
		return std::string(fn) + ": the standard deviation must be positive (got " + format_prior_value(sd) + ")";
	return {};
}

inline std::string check_variance_prior(const char *fn, VariancePriorType type, double param1, double param2)
{
	if (!(param1 > 0.0) || !std::isfinite(param1))
		return std::string(fn) + ": the scale must be positive (got " + format_prior_value(param1) + ")";
	if (type == VariancePriorType::PC && !(param2 > 0.0 && param2 < 1.0))
		return std::string(fn) + ": alpha must be between 0 and 1 (got " + format_prior_value(param2) + ")";
	return {};
}

inline std::string check_gamma_prior(const char *fn, double shape, double rate)
{
	if (!(shape > 0.0) || !std::isfinite(shape))
		return std::string(fn) + ": the shape must be positive (got " + format_prior_value(shape) + ")";
	if (!(rate > 0.0) || !std::isfinite(rate))
		return std::string(fn) + ": the rate must be positive (got " + format_prior_value(rate) + ")";
	return {};
}

inline std::string check_uniform_nu_prior(const char *fn, double lower, double upper)
{
	if (!(lower >= NU_MIN && upper <= NU_MAX && lower < upper))
		return std::string(fn) + ": the bounds must satisfy " + format_prior_value(NU_MIN) + " <= lower < upper <= "
		       + format_prior_value(NU_MAX) + " (got " + format_prior_value(lower) + " and " + format_prior_value(upper) + ")";
	return {};
}

inline std::string check_lkj_prior(const char *fn, double eta)
{
	if (!(eta > 0.0) || !std::isfinite(eta))
		return std::string(fn) + ": eta must be positive (got " + format_prior_value(eta) + ")";
	return {};
}

// Every value of a prior specification; the first error found, or "".
inline std::string check_prior_spec(const PriorSpec &p)
{
	std::string e;
	if (!p.fixed_auto && !(e = check_normal_prior("set_fixed", p.fixed_effects.mean, p.fixed_effects.sd)).empty()) return e;
	for (auto &[name, np] : p.coefficient_priors)
	{
		e = check_normal_prior("set_fixed", np.mean, np.sd);
		if (!e.empty()) return e + " for '" + std::string(name.data(), name.size()) + "'";
	}
	if (!p.variance_auto && !(e = check_variance_prior("set_variance", p.variance_components.type,
	                                                   p.variance_components.param1, p.variance_components.param2)).empty())
		return e;
	if (!p.residual_auto && !(e = check_variance_prior("set_residual", p.residual.type, p.residual.param1,
	                                                   p.residual.param2)).empty())
		return e;
	if (!(e = check_gamma_prior("set_negbin_theta", p.negbin_theta.shape, p.negbin_theta.rate)).empty()) return e;
	if (!(e = check_gamma_prior("set_beta_phi", p.beta_phi.shape, p.beta_phi.rate)).empty()) return e;
	if (std::holds_alternative<GammaPrior>(p.student_nu))
	{
		const auto &g = std::get<GammaPrior>(p.student_nu);
		if (!(e = check_gamma_prior("set_student_nu", g.shape, g.rate)).empty()) return e;
	}
	else
	{
		const auto &u = std::get<UniformPrior>(p.student_nu);
		if (!(e = check_uniform_nu_prior("set_student_nu", u.lower, u.upper)).empty()) return e;
	}
	return check_lkj_prior("set_lkj", p.lkj_eta);
}


// =====================================================================
// String conversion helpers (for display and diagnostics)
// =====================================================================

inline const char *variance_prior_type_name(VariancePriorType t)
{
	switch (t)
	{
	case VariancePriorType::PC:         return "PC";
	case VariancePriorType::HalfCauchy: return "Half-Cauchy";
	case VariancePriorType::HalfNormal: return "Half-Normal";
	}
	return "Unknown";
}

inline const char *estimation_name(Estimation e)
{
	switch (e)
	{
	case Estimation::Frequentist: return "Frequentist";
	case Estimation::Bayesian:    return "Bayesian";
	}
	return "Unknown";
}


// Format a human-readable summary of the prior specification.
// family is needed to decide which dispersion prior to show. A resolved spec
// (the priors of a fit) is shown as the fit used it: the intercept and each
// slope, the standard deviation of each random effect when they differ, the
// LKJ prior when the model has correlated random effects, no variance line
// for a model with neither random effects nor smooths (audit A5a-F13).
inline std::string format_normal_prior(const NormalPrior &np)
{
	char buf[96];
	std::snprintf(buf, sizeof buf, "N(%.4g, %.4g)", np.mean, np.sd);
	return buf;
}

inline std::string format_variance_prior(const VariancePrior &v)
{
	char buf[96];
	if (v.type == VariancePriorType::PC)
		std::snprintf(buf, sizeof buf, "PC(%.4g, %.4g)", v.param1, v.param2);
	else
		std::snprintf(buf, sizeof buf, "%s(%.4g)", variance_prior_type_name(v.type), v.param1);
	return buf;
}

inline std::string format_prior_summary(const PriorSpec &p, const String &family)
{
	std::vector<std::pair<std::string, std::string>> lines;   // label, value (with " *" if automatic)
	auto star = [](bool a) { return a ? std::string(" *") : std::string(); };
	auto name_of = [](const String &n) { return std::string(n.data(), n.size()); };
	bool any_auto = p.fixed_auto || p.variance_auto || p.residual_auto;

	if (p.resolved)
	{
		// Intercept.
		bool has_intercept = false;
		for (intptr_t j = 0; j < p.coefficient_names.size(); j++)
			if (p.coefficient_names[j] == "Intercept") has_intercept = true;
		if (has_intercept)
		{
			auto user = p.coefficient_priors.find(String("Intercept"));
			if (user != p.coefficient_priors.end())
			{
				lines.emplace_back("Intercept", format_normal_prior(user->second));
			}
			else
			{
				any_auto = true;
				const bool at_means = p.intercept_at_means && p.coefficient_names.size() > 1;
				lines.emplace_back(at_means ? "Intercept (at the mean of the predictors)" : "Intercept",
				                   format_normal_prior(p.prior_for(String("Intercept"))) + " *");
			}
		}

		// Level means of a model without an intercept (y ~ 0 + vowel): the
		// prior of the intercept, at the means of the other predictors.
		auto level_mean = [&](const String &n) {
			if (has_intercept || p.coefficient_priors.count(n)) return false;
			auto ia = p.auto_coefficient_priors.find(n);
			return ia != p.auto_coefficient_priors.end() && ia->second.mean != 0.0;
		};
		for (intptr_t j = 0; j < p.coefficient_names.size(); j++)
		{
			const String &n = p.coefficient_names[j];
			if (!level_mean(n)) continue;
			any_auto = true;
			lines.emplace_back("Level means (at the means of the other predictors)",
			                   format_normal_prior(p.auto_coefficient_priors.at(n)) + " *");
			break;
		}

		// Slopes: the rule once, then the coefficients the user set by name.
		bool any_slope = false, scaled = false, centred_slopes = false;
		for (intptr_t j = 0; j < p.coefficient_names.size(); j++)
		{
			const String &n = p.coefficient_names[j];
			if (n == "Intercept" || level_mean(n)) continue;
			any_slope = true;
			centred_slopes = centred_slopes || p.centred_terms.count(n);
			auto ia = p.auto_coefficient_priors.find(n);
			if (ia != p.auto_coefficient_priors.end() && p.coefficient_priors.count(n) == 0
			    && std::abs(ia->second.sd - p.default_scale) > 1e-12 * p.default_scale)
				scaled = true;
		}
		if (any_slope)
		{
			if (p.fixed_auto)
			{
				char buf[160];
				if (scaled)
					std::snprintf(buf, sizeof buf, "N(0, %.4g / SD of its numeric predictors) *", p.default_scale);
				else
					std::snprintf(buf, sizeof buf, "N(0, %.4g) *", p.default_scale);
				lines.emplace_back("Slopes", buf);
				if (centred_slopes)
					lines.emplace_back("  (terms that interact with a numeric predictor: at its mean)", "");
			}
			else
			{
				lines.emplace_back("Slopes", format_normal_prior(p.fixed_effects));
			}
			for (auto &[name, np] : p.coefficient_priors)
				if (name != "Intercept") lines.emplace_back("  " + name_of(name), format_normal_prior(np));
		}

		// Standard deviations of random effects and smooths.
		if (p.has_random_effects || p.has_smooths)
		{
			bool differ = false;
			for (auto &vt : p.variance_term_priors)
				differ = differ || format_variance_prior(vt.second) != format_variance_prior(p.variance_components);
			std::string v = format_variance_prior(p.variance_components) + star(p.variance_auto);
			if (differ) v += "; random slopes: the scale / SD of the predictor";
			lines.emplace_back(p.has_smooths && !p.has_random_effects ? "Smooths (SD)" : "Variance (SD)", v);
		}
		if (p.has_correlations)
		{
			char buf[64];
			std::snprintf(buf, sizeof buf, "LKJ(%.4g)", p.lkj_eta);
			lines.emplace_back("Correlations", buf);
		}
		bool centred = false;
		for (auto &t : p.random_centring) centred = centred || !t.empty();
		if (centred)
		{
			lines.emplace_back("  (random terms with numeric slopes: SDs and correlations at the means of the predictors)",
			                   "");
		}
	}
	else
	{
		// A specification that no fit has used (or an analysis saved before
		// the priors of the fit were stored): the common priors.
		lines.emplace_back("Fixed effects", format_normal_prior(p.fixed_effects) + star(p.fixed_auto));
		for (auto &[name, prior] : p.coefficient_priors)
			lines.emplace_back("  " + name_of(name), format_normal_prior(prior));
		lines.emplace_back("Variance (SD)", format_variance_prior(p.variance_components) + star(p.variance_auto));
	}

	// Residual SD (Gaussian) and scale (Student t).
	if (family == "gaussian" || family == "student")
		lines.emplace_back(family == "student" ? "Residual scale" : "Residual (SD)",
		                   format_variance_prior(p.residual) + star(p.residual_auto));

	// Dispersion priors.
	char buf[96];
	if (family == "negbin")
	{
		std::snprintf(buf, sizeof buf, "Gamma(%.4g, %.4g)", p.negbin_theta.shape, p.negbin_theta.rate);
		lines.emplace_back("NB theta", buf);
	}
	if (family == "beta")
	{
		std::snprintf(buf, sizeof buf, "Gamma(%.4g, %.4g)", p.beta_phi.shape, p.beta_phi.rate);
		lines.emplace_back("Beta phi", buf);
	}
	if (family == "student")
	{
		if (std::holds_alternative<GammaPrior>(p.student_nu))
		{
			const auto &g = std::get<GammaPrior>(p.student_nu);
			std::snprintf(buf, sizeof buf, "Gamma(%.4g, %.4g)", g.shape, g.rate);
		}
		else
		{
			const auto &u = std::get<UniformPrior>(p.student_nu);
			std::snprintf(buf, sizeof buf, "U(%.4g, %.4g)", u.lower, u.upper);
		}
		lines.emplace_back("Student nu", buf);
	}

	std::string s = any_auto ? "Priors (data-scaled defaults marked with *):\n" : "Priors:\n";
	// The label column fits the labels up to 24 characters (coefficient
	// names); a longer label (the intercept's) runs into the value.
	size_t width = 14;
	for (auto &l : lines)
		if (!l.second.empty() && l.first.size() + 1 <= 24) width = std::max(width, l.first.size() + 1);
	for (auto &l : lines)
	{
		if (l.second.empty())
		{
			s += "  " + l.first + "\n";
			continue;
		}
		std::string label = l.first + ":";
		label.resize(std::max(label.size(), width + 1), ' ');
		s += "  " + label + " " + l.second + "\n";
	}
	return s;
}

// The script lines that give a prior specification its values, with `var`
// the name of the PriorSpec (as "Copy as script" writes them). Empty when
// every prior is a default, so that Prior() alone reproduces it.
inline std::vector<std::string> prior_script_lines(const PriorSpec &p, const std::string &var)
{
	std::vector<std::string> out;
	auto num = [](double v) {
		char buf[40];
		std::snprintf(buf, sizeof buf, "%.15g", v);
		return std::string(buf);
	};
	auto quote = [](const String &s) {
		std::string r = "\"";
		for (char c : std::string(s.data(), s.size()))
		{
			if (c == '"' || c == '\\') r += '\\';
			r += c;
		}
		return r + "\"";
	};
	auto variance = [&](const char *fn, const VariancePrior &v) {
		const char *type = v.type == VariancePriorType::PC ? "pc"
		                   : (v.type == VariancePriorType::HalfCauchy ? "half_cauchy" : "half_normal");
		std::string l = std::string(fn) + "(" + var + ", \"" + type + "\", " + num(v.param1);
		if (v.type == VariancePriorType::PC) l += ", " + num(v.param2);
		return l + ")";
	};
	if (!p.fixed_auto)
		out.push_back("set_fixed(" + var + ", " + num(p.fixed_effects.mean) + ", " + num(p.fixed_effects.sd) + ")");
	for (auto &[name, np] : p.coefficient_priors)
		out.push_back("set_fixed(" + var + ", " + quote(name) + ", " + num(np.mean) + ", " + num(np.sd) + ")");
	if (!p.variance_auto) out.push_back(variance("set_variance", p.variance_components));
	if (!p.residual_auto) out.push_back(variance("set_residual", p.residual));
	if (!p.lkj_auto || p.lkj_eta != 1.0) out.push_back("set_lkj(" + var + ", " + num(p.lkj_eta) + ")");
	if (p.negbin_theta.shape != 1.0 || p.negbin_theta.rate != 0.01)
		out.push_back("set_negbin_theta(" + var + ", " + num(p.negbin_theta.shape) + ", " + num(p.negbin_theta.rate) + ")");
	if (p.beta_phi.shape != 1.0 || p.beta_phi.rate != 0.01)
		out.push_back("set_beta_phi(" + var + ", " + num(p.beta_phi.shape) + ", " + num(p.beta_phi.rate) + ")");
	if (!is_default_student_nu_prior(p.student_nu))
	{
		if (std::holds_alternative<GammaPrior>(p.student_nu))
		{
			const auto &g = std::get<GammaPrior>(p.student_nu);
			out.push_back("set_student_nu(" + var + ", \"gamma\", " + num(g.shape) + ", " + num(g.rate) + ")");
		}
		else
		{
			const auto &u = std::get<UniformPrior>(p.student_nu);
			out.push_back("set_student_nu(" + var + ", \"uniform\", " + num(u.lower) + ", " + num(u.upper) + ")");
		}
	}
	return out;
}

} // namespace phonometrica::stats

#endif // PHONOMETRICA_PRIOR_HPP
