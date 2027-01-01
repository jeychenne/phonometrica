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
 * Purpose: mixed-effects model fitting via Laplace approximation.                                                     *
 *                                                                                                                     *
 * This is a unified engine: the same code path handles Gaussian, binomial, Poisson, and negative binomial families    *
 * with one or more random-effects terms (intercepts and/or slopes, crossed or nested). The only family-dependent      *
 * piece is the conditional log-likelihood and its derivatives, supplied by the Family struct.                         *
 * Estimation is by maximum likelihood (ML), or by REML for Gaussian LMMs (their default in fit(); FitOptions.method).  *
 * Fixed effects of Gaussian LMMs are tested on Satterthwaite's df (lmerTest's method), the others with Wald z.        *
 *                                                                                                                     *
 * Algorithm references: the publications below. Satterthwaite's degrees of freedom are adapted from lmerTest (GNU GPL *
 * version 2 or later; as_lmerModLT, contest1D; see model.hpp and satterthwaite_setup in mixed_model.cpp); the other   *
 * routines were written from the publications, with lme4, lmerTest and glmmTMB consulted for conventions and used for *
 * validation (lme4 1.1-38, lmerTest 3.1-3, glmmTMB 1.1.13). No code of glmmTMB or TMB is used. See the header of      *
 * mixed_model.cpp.                                                                                                    *
 *   - Breslow & Clayton (1993). Approximate inference in generalized linear mixed models. JASA 88(421).               *
 *   - Kristensen et al. (2016). TMB: Automatic Differentiation and Laplace Approximation. JSS 70(5).                  *
 *   - Bates et al. (2015). Fitting Linear Mixed-Effects Models Using lme4. JSS 67(1).                                 *
 *   - Henderson (1984). Applications of Linear Models in Animal Breeding. University of Guelph Press.                 *
 *   - Henderson (1975). Best linear unbiased estimation and prediction under a selection model. Biometrics 31(2).     *
 *   - Kuznetsova, Brockhoff & Christensen (2017). lmerTest package: tests in linear mixed effects models. JSS 82(13). *
 *   - Stan Development Team. Stan Reference Manual, "Cholesky factors of correlation matrices" (stick-breaking        *
 *     transform).                                                                                                     *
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

#ifndef PHONOMETRICA_MIXED_MODEL_HPP
#define PHONOMETRICA_MIXED_MODEL_HPP

#include <vector>
#include <optional>
#include <functional>
#include <phon/statistics/model.hpp>
#include <phon/statistics/family.hpp>

namespace phonometrica::stats {

// Progress callback: receives (current_step, max_steps).
using FittingCallback = std::function<void(int, int)>;

// Information about a single random-effects term, built by the fitting layer.
//
// A random-effects term like (1 + vowel | speaker) where vowel has 3 levels
// produces one GroupingInfo with:
//   name      = "speaker"
//   nlevels   = number of unique speakers
//   nterms    = 3 (intercept + 2 treatment-coded dummies for vowel)
//   term_names = {"Intercept", "vowel[i]", "vowel[u]"}
//   Z_design  = n × 3 row-major matrix
//
// For (1 | speaker) (intercept only), nterms=1 and Z_design is all 1s.
//
// The u vector for this group has nlevels × nterms elements, organised as:
//   u[j * nterms + t]  = random coefficient for level j, term t.
//
struct GroupingInfo
{
	String name;                       // grouping variable name, e.g. "speaker"
	Array<String> levels;              // sorted unique levels
	std::vector<intptr_t> indices;     // n_obs: per-observation level index [0, nlevels)
	intptr_t nlevels = 0;

	// Random-effects design.
	// nterms = q = total number of random terms (intercept + expanded slope columns).
	// Z_design: n_obs × q row-major matrix.
	//   Z_design[i * q + t] = design value for observation i, term t.
	//   First column is 1.0 if the intercept is included.
	intptr_t nterms = 1;
	Array<String> term_names;
	std::vector<double> Z_design;
	// The scale of each column for the default prior of its standard
	// deviation in a Bayesian fit (DesignColumn::scale in fitting.cpp): 1 for
	// the intercept and the columns of a factor, the SD of a numeric variable.
	std::vector<double> term_scales;
	// The components of each column (DesignColumn::numeric_parts and
	// factor_parts in fitting.cpp), for the centring of the default priors.
	std::vector<std::vector<std::pair<std::string, double>>> term_numeric;
	std::vector<std::vector<std::string>> term_factor;
};

// The matrix T (q × q, row-major, determinant 1) that carries the effects of
// the columns of a random term to those of the columns with the numeric
// predictors centred at their means, u_c = T u. The automatic priors are on
// D_c = T D Tᵀ (PriorSpec::random_centring). Empty when T = I.
std::vector<double> random_term_centring(const GroupingInfo &g);

// A numeric predictor of the random slopes whose mean is farther from zero
// than its SD, in a term whose variance or LKJ prior was set by the user (and
// is then on the effects at zero): the first one, with its grouping factor.
// Empty if there is none. `n`: the number of observations.
struct FarPredictor
{
	std::string predictor;
	std::string group;
};
std::optional<FarPredictor> far_predictor_of_user_priors(const std::vector<GroupingInfo> &groups, const PriorSpec &priors,
                                                         intptr_t n);


//─────────────────────────────────────────────────────────────────────
// Multi-start support for Student-t (and any family with non-convex
// inner Laplace problems). The Student-t inner û-problem is not
// log-concave for low ν, so a single PIRLS run from a deterministic
// start can land in a local — not global — minimum of the marginal
// NLL. mixed_model_multistart() runs the optimization from N
// different starting points and returns the deepest one.
//
// For Student-t, the perturbations vary the initial σ and ν, which
// are the most basin-determining parameters. Other families currently
// fall through to single-start (n_starts is silently clamped to 1).
//─────────────────────────────────────────────────────────────────────

struct FitOptions
{
	int n_starts = 0;            // 0 = use family default; 1 = no multi-start;
	                              // ≥ 2 = run that many starts and keep best.
	uint64_t seed = 42;          // Reserved for future β-jitter; current
	                              // perturbations are deterministic per-k.
	bool report_starts = false;  // If true, attach multi-start summary to
	                              // model.fit_warning even on clean unimodal
	                              // convergence. Diagnostic / debugging.

	// Diagnostic: after picking the best-of-N, run an additional polishing
	// pass from that point with tighter FD step (h_scale 10× smaller) and
	// stricter gradient tolerance. If the polish improves loglik
	// noticeably, the original convergence was FD-noise-limited and AD
	// gradients would help. Adds one more outer optimization to the cost.
	// The improvement is reported in fit_warning.
	bool polish = false;

	// For Student-t, run Phase 2 (joint β + θ + σ + ν optimization of the
	// Laplace likelihood), as for the other non-Gaussian families. On by
	// default: without it β̂ is the PIRLS joint mode, which misses the
	// ML optimum on heavy-tailed data. Set to false only for diagnosis.
	bool phase2_student = true;

	// Frequentist estimation method, when the user chose one. Unset: the
	// default of the kind of model, which fit() resolves: REML for Gaussian
	// mixed models (audit A3a-F4: the variance components are then unbiased
	// in balanced designs, and the Satterthwaite df of lmerTest are computed
	// on a REML fit), the smoothing criterion's default for GAMs (GCV or
	// UBRE), ML for everything else. REML asked for a model it does not
	// apply to is coerced to ML with a fit_warning.
	std::optional<Method> method;

	// AR(1) residuals, for Gaussian GAMs only (mgcv's bam(rho, AR.start)).
	ArSpec ar;

	// The likelihood of a frequentist non-Gaussian mixed model by adaptive
	// Gauss–Hermite quadrature with this number of nodes, instead of the
	// Laplace approximation (lme4's nAGQ): binomial, Poisson and negative
	// binomial models with one random term that has a single effect per group.
	// 0 or 1: the Laplace approximation. Any other model is refused.
	int quadrature = 0;

	// Reference levels given for this fit alone (the "reference_levels"
	// option of the scripting fit()): an entry for a variable that is not a
	// categorical variable of the formula is then an error. When false (the
	// analysis view, whose reference levels are shared by all the models of
	// an analysis), such entries are ignored. A level that is not among the
	// rows used is an error either way.
	bool strict_reference_levels = false;
};

// Internal helper: per-start initialization overrides supplied by the
// multi-start wrapper to the inner single-start fitter. Each override
// is opt-in via a has_* flag; unset fields fall through to the
// function's normal deterministic initialization.
struct InitOverrides
{
	bool has_sigma_init = false;  double sigma_init = 0;   // Student scale start
	bool has_nu_init    = false;  double nu_init    = 0;   // Student df start

	// Polish mode: if set, the inner Student-t L-BFGS uses a tighter FD
	// step and gradient tolerance, intended to be combined with a warm
	// start near the converged optimum. Used by FitOptions.polish.
	bool tight_tolerance = false;

	// Run Phase 2 (joint β/θ/σ/ν optimization) for Student-t models.
	// Mirrors FitOptions.phase2_student (default true).
	bool phase2_student = true;

	// Start of the search over the hyperparameters, in the coordinates of the
	// fit (empty: the usual start).
	std::vector<double> theta_start;

	// FitOptions::quadrature.
	int quadrature = 0;

	// The check of a fit by the Laplace approximation against quadrature (see
	// QUADRATURE_TOLERANCE in mixed_model_mode); false for a fit whose result
	// is only a starting point.
	bool quadrature_check = true;
};

//! Fit a mixed-effects model via Laplace approximation.
//!
//! Supports random intercepts and random slopes with a Cholesky-parameterised
//! covariance structure for each grouping factor.
//!
//! Model:   y_i | u ~ Family(mu_i)
//!          eta_i = x_i' beta + sum_g z_{g,i}' u_{g, k_g(i)}
//!          u_{g,j} ~ N(0, D_g)    for each grouping factor g, level j
//!
//! where D_g = L_g L_g' is the q_g × q_g covariance matrix for random effects
//! within group g, parameterised via its Cholesky factor.
//!
//! \param y         response vector (n observations)
//! \param X         fixed-effects design matrix (n × p, first column is intercept)
//! \param groups    vector of grouping factor information (one per random-effects term)
//! \param fam       GLM family (gaussian, binomial, poisson, negbin)
//! \return a fitted Model with random_effects populated (one RandomEffectGroup per grouping factor)
Model mixed_model(const Array<double> &y, const Array<double> &X,
                  const std::vector<GroupingInfo> &groups, const Family &fam,
                  FittingCallback progress = nullptr,
                  const PriorSpec *priors = nullptr,
                  const Array<String> *coef_names = nullptr,
                  int max_iter = 200,
                  const Array<double> &offset = Array<double>(),
                  const InitOverrides *init_overrides = nullptr,
                  Method method = Method::ML);


// Multi-start orchestration entry point. For n_starts ≤ 1 (or for
// families without a multi-start default), this is equivalent to a
// single mixed_model() call.
Model mixed_model_multistart(const Array<double> &y, const Array<double> &X,
                              const std::vector<GroupingInfo> &groups, const Family &fam,
                              FittingCallback progress = nullptr,
                              const PriorSpec *priors = nullptr,
                              const Array<String> *coef_names = nullptr,
                              int max_iter = 200,
                              const Array<double> &offset = Array<double>(),
                              const FitOptions &opts = FitOptions{});


//─────────────────────────────────────────────────────────────────────
// Diagnostic evaluation harness: compute the four Laplace-NLL
// components at a user-supplied (β, θ, û) WITHOUT running outer
// optimization. Used for cross-engine validation against reference
// packages (lme4, glmmTMB) — feed in their converged parameters and
// read back which component (cond_nll, prior_nll, log_det_Huu,
// const_term) accounts for any logLik discrepancy.
//
// This iteration: mixed models only. GAMs and any model loaded from
// a saved file (where Z_design / indices were not preserved) are
// rejected with EvaluationResult.ok = false. Gaussian + refit_u is
// also rejected for now (the σ²-aware Henderson u-only solve is not
// yet wired in here; non-Gaussian PIRLS handles σ² internally and
// works fine).
//─────────────────────────────────────────────────────────────────────

// Override values: any field set to non-empty / has_*=true overrides
// the corresponding fitted value; otherwise the model's stored value
// is used. For overriding β alone, leave Sigma / dispersion / u all
// null.
struct EvaluationOverrides
{
	const Array<double> *beta = nullptr;             // length nfixed
	// One full q_g × q_g matrix per RE group, in fitted group order.
	// Σ is symmetric — layout-agnostic. nullptr or empty entry means
	// fall back to the fitted Σ_g (reconstructed from cov_chol).
	const std::vector<Array<double>> *Sigma = nullptr;
	bool has_sigma = false;     double sigma_val = 0;     // Gaussian/Student scale
	bool has_nu = false;        double nu_val = 0;        // Student df
	bool has_theta_nb = false;  double theta_nb_val = 0;  // NB overdispersion
	bool has_phi = false;       double phi_val = 0;       // Beta precision
	const Array<double> *u = nullptr;                // length J_total, group-major
	                                                  //   then j*q + t within group
	bool refit_u = false;                            // re-run PIRLS from u = 0
};

// Components of the Laplace approximation to the marginal NLL.
//   laplace_nll = cond_nll + prior_nll + log_det_Huu + const_term + reml_term
// For a Gaussian model fitted by REML, laplace_nll is the negative REML
// criterion: β and u are then the GLS estimate and the conditional modes at
// the (possibly overridden) variance parameters, and may not be overridden.
struct EvaluationResult
{
	bool ok = false;             // false if model state is incomplete or invalid
	String error;                // populated when ok = false
	double laplace_nll = 0;
	// Models fitted with the "quadrature" option: −log L by the adaptive
	// Gauss–Hermite rule of the fit (the model's number of nodes), which is
	// the criterion of these models and their loglik; NaN for the others.
	// The other fields are the Laplace value and its components.
	double quadrature_nll = std::numeric_limits<double>::quiet_NaN();
	double cond_nll = 0;         // -log p(y | β, û)
	double prior_nll = 0;        // -log p(û | θ)
	double log_det_Huu = 0;      // ½ log|H_uu|
	double const_term = 0;       // -½ J_total log(2π)
	// REML fits (Gaussian): ½ log|XᵀV⁻¹X| − (p/2) log 2π, the term that
	// turns the Laplace NLL (exact for the Gaussian model) at the GLS β̂ into
	// the REML criterion, so that −laplace_nll equals the model's loglik
	// (audit A3a-F6). 0 for ML fits.
	double reml_term = 0;
	Array<double> u_used;        // the û actually used (refit or supplied)
	bool u_refit = false;        // true if PIRLS was re-run from u = 0

	// Student-t only: which Hessian formula was used in the Laplace
	// correction. "exact" if the exact Student-t Hessian gave a PD
	// H_uu at this point; "fisher_info" if the engine fell back to
	// the IRLS / Fisher-information form. Empty for non-Student
	// families.
	String laplace_method;
};

// Compute Laplace NLL components at a user-supplied parameter point.
EvaluationResult evaluate_at(const Model &model, const EvaluationOverrides &ov);


//─────────────────────────────────────────────────────────────────────
// Conditional prediction (audit A7-F6): the prediction-error variance of
// x'β̂ + z'û as a prediction of x'β + z'u,
//
//     Var(x'β̂ + z'û − x'β − z'u) = [x z] C⁻¹ [x z]',
//
// C the joint system of the fixed effects and of every random effect of the
// fit, at the estimated variance parameters (see the definition in the .cpp).
//─────────────────────────────────────────────────────────────────────

// The rows to predict: for row i, the parametric row x_i (length nfixed) and,
// for each grouping factor g of the fit, the 0-based level of the row
// (−1 if the group does not enter the prediction: its z is then 0) and the
// row z_ig of its random-effects design on the user's columns (q_g values).
struct ConditionalRows
{
	Eigen::MatrixXd X;                          // m × nfixed
	std::vector<std::vector<intptr_t>> level;   // per group: m levels, −1 = left out
	std::vector<Eigen::MatrixXd> Z;             // per group: m × q_g
};

struct ConditionalVariance
{
	bool ok = false;
	String error;
	std::vector<double> pev;   // m prediction-error variances (link scale)
	std::vector<double> df;    // m df of the t reference (+∞: standard normal; NaN: not computable)
	String method;             // how the variance was computed, for the documentation of the result
};

// The prediction-error variances of the rows, and the df of their t
// reference: Satterthwaite's df of the prediction-error variance for a
// frequentist Gaussian model (as for a fixed-effect contrast, with the
// derivatives of the prediction-error variance in the variance parameters),
// +∞ otherwise. Needs the design of the fit (model.X and the indices and
// Z_design of every group, which are saved with an analysis).
ConditionalVariance conditional_prediction_variance(const Model &model, const ConditionalRows &rows);

// WAIC and LOO without draws from the moments of the linear predictor at the
// points of an integration over the hyperparameters (Bayesian GAMs; fix batch
// 25b): for point k, its weight w[k], the mode (or Gaussian mean) of η with
// the offset, Var(η_i), the weights of the Hessian (the observed information;
// 1/σ² for a Gaussian response) and the logs of the dispersion (σ; θ; φ; σ
// and ν). Fills waic, loo_ic, their pointwise values and loo_flagged (no
// Pareto k); false, with the model untouched, if a point of positive weight
// has no moments or the family is not one of gaussian, binomial, poisson,
// negbin, beta, student.
// The same, for a Bayesian GAM whose only smooth is one s(g, bs=re) term (one
// coefficient per level, an indicator or a `by` variable), binomial, Poisson
// or negative binomial: the level effects integrated over as in the mixed
// models (GroupPass), from what each point gives: the parametric part of the
// design, the level and the value of z of each row, the mode of the
// parametric coefficients and of the level effects, the covariance of the
// parametric coefficients, the prior precision of a level effect, and the log
// prior of the parametric coefficients (up to a constant).
// laplace_w: the weights of the points before their correction for the Laplace
// error in the coefficients, for the weighted draws that replace the integral
// over the coefficients where it is not accurate enough (GroupPass::sample;
// the Pareto k are then filled, and loo_flagged is empty). With `threads` > 1,
// log_prior is called from several threads at once.
struct OneReTerm
{
	Eigen::MatrixXd Xp;
	Eigen::VectorXd offset;
	std::vector<intptr_t> level;
	Eigen::VectorXd z;
	intptr_t J = 0;
	std::vector<Eigen::VectorXd> beta, u;
	std::vector<Eigen::MatrixXd> vcov;
	std::vector<double> precision;
	std::function<double(const Eigen::VectorXd &)> log_prior;
};
bool waic_loo_one_re_term(Model &model, const std::vector<double> &w, const std::vector<double> &laplace_w,
                          std::vector<Eigen::VectorXd> eta_mean,
                          std::vector<Eigen::VectorXd> eta_var, std::vector<Eigen::VectorXd> site_w,
                          const std::vector<Eigen::VectorXd> &log_disp, const Eigen::VectorXd &y, const OneReTerm &re, int threads);

// The number of variance and correlation parameters of the random terms from
// which the results of a Bayesian mixed model have not been compared with a
// sampler: fit() warns about such models, and so do the scripts that refit
// them with Stan. Compared with Stan: 51 of them for a Gaussian response
// (chapters 6 and 7 of Sonderegger et al. 2025, and test_large_covariance.phon,
// with 11 to 46), 22 for a binary response and 16 for Poisson counts (10 to 22,
// same test); for the other families, terms of two or three effects.
inline intptr_t uncompared_random_params(const String &family)
{
	return family == "gaussian" ? 52 : family == "binomial" ? 23 : family == "poisson" ? 17 : 10;
}

bool waic_loo_from_moments(Model &model, const std::vector<double> &w, std::vector<Eigen::VectorXd> eta_mean,
                           std::vector<Eigen::VectorXd> eta_var, std::vector<Eigen::VectorXd> site_w,
                           const std::vector<Eigen::VectorXd> &log_disp, const Eigen::VectorXd &y);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_MIXED_MODEL_HPP
