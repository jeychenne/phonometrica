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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * The outer optimization over variance parameters dispatches between Newton's method (outer dimension ≤ 2: one random *
 * intercept) and L-BFGS (anything else, including random-slope models and non-Gaussian Phase 2), both with            *
 * finite-difference derivatives, inside checked_optimize (restarts, boundary rules).  Newton uses a finite-difference *
 * Hessian with Levenberg-Marquardt eigenvalue damping when indefinite, and Armijo backtracking. For Gaussian LMMs, β  *
 * is profiled out and the objective is evaluated in the form of Bates et al. (2015) (u = Λv, with Λ the absolute      *
 * Cholesky factor and σ² not profiled out, where lme4's Λ is relative to σ) by one sparse solve (GaussianSystem:      *
 * cross-products accumulated once per fit, the random-effects block factorised sparsely, β eliminated through its     *
 * Schur complement).  For non-Gaussian GLMMs, Phase 1 concentrates β out via PIRLS; Phase 2 then re-optimizes (β, θ)  *
 * jointly with u profiled out, matching the two-stage strategy of lme4's glmer, whose nAGQ = 0 step corresponds to    *
 * Phase 1 (u is found by Newton's method on the observed information, so that the Laplace objective, and the          *
 * finite-difference Hessian of the covariance taken from it, are accurate to rounding; see solve_u_given_beta).       *
 * Bayesian fits locate θ at the mode of its posterior with β integrated out (exactly for the Gaussian family, by the  *
 * Laplace approximation in (β, u) jointly otherwise: GaussianCholObjective, beta_schur_log_det), skip Phase 2, and    *
 * integrate over θ on a grid weighted by the same function (audit A5a-F3).  The                                       *
 * random-effects covariance D_g = diag(σ) R diag(σ) is parameterized by the log SDs τ = log σ and, for the            *
 * correlation matrix R, the stick-breaking transform documented in the Stan Reference Manual (z = tanh ω) of its      *
 * Cholesky factor (see the (τ, ω) section below); the optimiser works on these coordinates translated and rescaled    *
 * (OuterFrame), for the Student t relative to the scale of the response as well, so that its fit is the same in every *
 * unit (apply_response_scale).                                                                                        *
 *                                                                                                                     *
 * Credits. Satterthwaite's degrees of freedom (satterthwaite_setup, with SattCoords) are adapted from the R package   *
 * lmerTest, version 3.1-3, by Alexandra Kuznetsova, Per Bruun Brockhoff and Rune Haubo Bojesen Christensen, who hold  *
 * its copyright (GNU General Public License version 2 or later, "GPL (>= 2)";                                         *
 * https://CRAN.R-project.org/package=lmerTest): the Hessian of the deviance in (θ, σ) at the estimate, its inversion  *
 * through the eigen-decomposition (a Moore-Penrose inverse over the positive eigenvalues), the warnings about         *
 * negative and near-zero eigenvalues and the Jacobian of Cov(β̂) follow as_lmerModLT, devfun_vp and get_covbeta. They *
 * are included here under the GNU GPL version 3 or later, which lmerTest's licence allows. The coordinates (on the    *
 * working columns, with boundary snapping), the finite-difference scheme (two Richardson levels, not numDeriv's) and  *
 * the wording of the warning are Phonometrica's own; the df of conditional predictions apply the same method          *
 * (Kuznetsova, Brockhoff & Christensen 2017) to the prediction-error variance.                                        *
 *                                                                                                                     *
 * Other packages. The rest of this file was written from the publications below. It reimplements the method of lme4   *
 * (Douglas Bates, Martin Mächler, Ben Bolker, Steven Walker; GNU GPL version 2 or later): the Gaussian objective in   *
 * the form of Bates et al. (2015), with Λ the absolute Cholesky factor and σ² not profiled; the singular-fit          *
 * convention (the tolerance of isSingular and the phrase "boundary (singular) fit"); the two-stage strategy of glmer; *
 * validated against lme4 1.1-38. The Laplace approximation, the inner Newton steps, the log-determinants and the      *
 * finite-difference covariances are Phonometrica's own; non-Gaussian and Student t fits are validated against glmmTMB *
 * 1.1.13 (Mollie Brooks et al.; AGPL-3) and its documented parameterisations; no code of glmmTMB or of TMB            *
 * (Kristensen et al. 2016) is used. The approximate Bayesian inference reimplements the method of Rue, Martino &      *
 * Chopin (2009) and Tierney & Kadane (1986), that of R-INLA (Håvard Rue, Finn Lindgren, Elias Teixeira Krainski;      *
 * MIT), from the publications; it is validated against INLA 25.10.19 and brms 2.22.0 (Paul-Christian Bürkner; GPL-2), *
 * whose code is not used. The prior on correlation matrices (variance_prior_log_density) is the LKJ density           *
 * (Lewandowski, Kurowicka & Joe 2009) on the Cholesky factor, with the Jacobian of the stick-breaking transform, as   *
 * the Stan Reference Manual documents them.                                                                           *
 *                                                                                                                     *
 * Mathematical references:                                                                                            *
 *   Breslow & Clayton (1993). Approximate inference in generalized linear mixed models.                               *
 *       JASA 88(421), 9–25.                                                                                           *
 *   Bates, Mächler, Bolker & Walker (2015). Fitting linear mixed-effects models using lme4.                           *
 *       JSS 67(1), 1–48.                                                                                              *
 *   Henderson (1984). Applications of Linear Models in Animal Breeding. University of Guelph Press.                   *
 *   Henderson (1975). Best linear unbiased estimation and prediction under a selection model.                         *
 *       Biometrics 31(2), 423–447.                                                                                    *
 *   Kuznetsova, Brockhoff & Christensen (2017). lmerTest package: tests in linear mixed effects models.               *
 *       JSS 82(13), 1–26.                                                                                             *
 *   Rue, Martino & Chopin (2009). Approximate Bayesian inference for latent Gaussian models by using integrated       *
 *       nested Laplace approximations. JRSS-B 71(2), 319–392.                                                         *
 *   Tierney & Kadane (1986). Accurate approximations for posterior moments and marginal densities.                    *
 *       JASA 81(393), 82–86.                                                                                          *
 *   Lewandowski, Kurowicka & Joe (2009). Generating random correlation matrices based on vines and extended onion     *
 *       method. Journal of Multivariate Analysis 100(9), 1989–2001.                                                   *
 *   Stan Development Team. Stan Reference Manual, section "Cholesky factors of correlation matrices".                 *
 *       https://mc-stan.org/docs/reference-manual/                                                                    *
 *   Kristensen, Nielsen, Berg, Skaug & Bell (2016). TMB: automatic differentiation and Laplace approximation.         *
 *       JSS 70(5), 1–21.                                                                                              *
 *   Brooks et al. (2017). glmmTMB balances speed and flexibility among packages for zero-inflated generalized linear  *
 *       mixed modeling. The R Journal 9(2), 378–400.                                                                  *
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

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <optional>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_map>
#include <random>
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <boost/math/special_functions/trigamma.hpp>
#include <phon/third_party/LBFGSpp/LBFGS.h>
#include <phon/third_party/LBFGSpp/LBFGSB.h>
#include <phon/analysis/mixed_model.hpp>
#include <phon/analysis/regression.hpp>
#include <phon/analysis/waic.hpp>
#include <phon/analysis/psis.hpp>
#include <phon/analysis/student_bounds.hpp>
#include <phon/utils/matrix.hpp>
#include <phon/third_party/Eigen/SparseCore>
#include <phon/third_party/Eigen/SparseCholesky>

namespace phonometrica::stats {

namespace {

// Helper: add offset vector to linear predictor η (no-op if off_ptr is null).
static inline void add_offset(Eigen::VectorXd &eta, const Eigen::VectorXd *off_ptr) {
	if (off_ptr) eta += *off_ptr;
}

// =====================================================================
// Multi-group random effects layout (unchanged)
// =====================================================================

struct GroupLayout
{
	intptr_t G;
	intptr_t J_total;       // total random-effect coefficients = Σ J[g] × q[g]
	std::vector<intptr_t> J;       // nlevels per group
	std::vector<intptr_t> q;       // nterms per group (1 = intercept only)
	std::vector<intptr_t> offset;  // u-vector offset: offset[g] = Σ_{g'<g} J[g'] × q[g']
	std::vector<const std::vector<intptr_t> *> group_indices;
	std::vector<const double *> Z_data;  // pointer to each group's Z_design data
	intptr_t n_obs = 0;

	static GroupLayout build(const std::vector<GroupingInfo> &groups)
	{
		GroupLayout lay;
		lay.G = (intptr_t)groups.size();
		lay.J_total = 0;
		lay.J.resize(lay.G);
		lay.q.resize(lay.G);
		lay.offset.resize(lay.G);
		lay.group_indices.resize(lay.G);
		lay.Z_data.resize(lay.G);
		lay.n_obs = groups.empty() ? 0 : (intptr_t)groups[0].indices.size();

		for (intptr_t g = 0; g < lay.G; g++)
		{
			lay.offset[g] = lay.J_total;
			lay.J[g] = groups[g].nlevels;
			lay.q[g] = groups[g].nterms;
			lay.J_total += lay.J[g] * lay.q[g];
			lay.group_indices[g] = &groups[g].indices;
			lay.Z_data[g] = groups[g].Z_design.data();
		}
		return lay;
	}

	// Z design value for observation i, group g, term t.
	double Z(intptr_t g, intptr_t i, intptr_t t) const
	{
		return Z_data[g][i * q[g] + t];
	}

	// u-vector index for group g, level j, term t.
	intptr_t u_idx(intptr_t g, intptr_t j, intptr_t t) const
	{
		return offset[g] + j * q[g] + t;
	}
};


// IRLS weight w and working residual (z − η) = score/w of the families
// without custom weights (binomial, Poisson, negative binomial), with the
// floor 1e-10 that every inner solver puts on dμ/dη and V(μ):
// w = d²/v, z − η = (y − μ)/d, d = max(dμ/dη, 1e-10), v = max(V, 1e-10).
// The binomial family computes y − μ and dμ/dη = V(μ) from η (audit A1-F7),
// accurately for every η: then w = d and z − η = (y − μ)/d, the same
// expressions. `eta` is the full linear predictor (with the offset) at which
// `mu` = g⁻¹(η) was computed; `zres` may be null.
static void glm_working(const Family &fam, const Eigen::VectorXd &y, const Eigen::VectorXd &eta,
                        const Eigen::VectorXd &mu, Eigen::VectorXd &w, Eigen::VectorXd *zres)
{
	const intptr_t n = y.size();
	w.resize(n);
	if (zres) zres->resize(n);
	if (fam.derivs_eta)
	{
		Eigen::VectorXd sc, me;
		fam.derivs_eta(y, eta, &sc, &me);
		for (intptr_t i = 0; i < n; i++)
		{
			const double d = std::max(me[i], 1e-10);
			w[i] = d;
			if (zres) (*zres)[i] = sc[i] / d;
		}
		return;
	}
	Eigen::VectorXd V = fam.variance(mu);
	Eigen::VectorXd me = fam.mu_eta(mu);
	for (intptr_t i = 0; i < n; i++)
	{
		const double v = std::max(V[i], 1e-10);
		const double d = std::max(me[i], 1e-10);
		w[i] = d * d / v;
		if (zres) (*zres)[i] = (y[i] - mu[i]) / d;
	}
}

// Whether the inner solvers evaluate the family at η clamped to [−30, 30]:
// for the log and logit links of the families computed from μ, so that
// exp(η) cannot overflow. Not for the identity link, nor for the binomial,
// whose quantities are computed from η and are accurate for every η (audit
// A1-F7: one treatment of extreme η in every fitting path, none).
static bool clamps_eta(const Family &fam)
{
	return fam.link_name != "identity" && !fam.loglik_eta;
}

// Result of an inner solve (β̂, û, μ̂) plus the Laplace-approximated NLL.
// Returned by solve_gaussian_henderson, solve_pirls, and solve_u_given_beta.
struct ProfiledResult
{
	Eigen::VectorXd beta;
	Eigen::VectorXd u;
	Eigen::VectorXd mu;
	// η = Xβ̂ + Zû + offset at which mu was computed (solve_pirls and
	// solve_u_given_beta; empty otherwise), for the quantities computed from
	// η (binomial, Family::derivs_eta).
	Eigen::VectorXd eta;
	double laplace_nll;
	// Families with observed_weights (beta): whether ½ log|H_uu| used the
	// observed information ("exact") or fell back to the Fisher weights
	// ("fisher_info"). Empty otherwise.
	String laplace_method;
	// solve_pirls only: the weights of the ½ log|H_uu| term of laplace_nll
	// (the observed information, or the working weights where those were
	// used), the working weights themselves (the fallback), and the value of
	// log|H_uu|; joint_beta_laplace_term needs them to put β into the
	// Laplace approximation with the same curvature (audit A5a-F3).
	Eigen::VectorXd laplace_w, working_w;
	double log_det_Huu = 0.0;
};


// =====================================================================
// Cholesky parameterization helpers
// =====================================================================
//
// The prior covariance D_g for group g (q × q SPD) is parameterized via
// its lower Cholesky factor: D_g = L_g L_g'.
//
// Packed parameter vector θ_g of length q(q+1)/2:
//   θ[r(r+1)/2 + c] = L_{r,c}  for r > c  (off-diagonal: unconstrained)
//   θ[r(r+1)/2 + r] = log L_{r,r}         (diagonal: log-scale for positivity)
//
// For q=1 this is θ = (log σ_u), consistent with the scalar parameterization.

// Number of Cholesky parameters for a q × q covariance.
static intptr_t n_chol_params(intptr_t q)
{
	return q * (q + 1) / 2;
}

// Total Cholesky parameters across all groups.
static intptr_t total_chol_params(const GroupLayout &lay)
{
	intptr_t total = 0;
	for (intptr_t g = 0; g < lay.G; g++) {
		total += n_chol_params(lay.q[g]);
	}
	return total;
}

// Offset into the packed outer θ vector for group g's Cholesky parameters.
static intptr_t chol_offset(const GroupLayout &lay, intptr_t g)
{
	intptr_t off = 0;
	for (intptr_t g2 = 0; g2 < g; g2++) {
		off += n_chol_params(lay.q[g2]);
	}
	return off;
}

// =====================================================================
// (τ, ω) parameterization of the random-effects covariance D
// =====================================================================
//
// The outer optimizer parameterizes D via separate scale (σ) and
// correlation (R) factors:
//
//     D = diag(σ) · R · diag(σ),   R = L_R · L_R'
//
// The unconstrained parameter slice for group g of size q has layout
//
//     theta_g = [ τ_0, τ_1, ..., τ_{q-1},                // log scales
//                 ω_0, ω_1, ..., ω_{q(q-1)/2 - 1} ]      // stickbreaking
//
// where τ_t = log σ_t and ω parameterizes L_R via Stan's stickbreaking
// transform (as the Stan Reference Manual documents it, "Cholesky factors of
// correlation matrices"): traverse the lower-triangle of L_R row by row in (i, j)
// order, set z_{i,j} = tanh(ω_k), then
//
//     L_R[i, j] = z_{i,j} · sqrt(1 − Σ_{k<j} L_R[i, k]²)        (j < i)
//     L_R[i, i] = sqrt(1 − Σ_{k<i} L_R[i, k]²)
//     L_R[0, 0] = 1
//
// For q == 1 the layout is just [τ_0] (no ω), and the (τ, ω) form
// reduces exactly to the previous log-Cholesky form (since L_R = [[1]]
// and L = σ_0).
//
// `unpack_cholesky` returns L = diag(σ) · L_R, the lower Cholesky factor
// of D.  All downstream consumers see the same shape of L as before, so
// the parameterization change is localised to this section and to
// `variance_prior_log_density` / theta initialisation sites.

// Unpack a (τ, ω) parameter slice into the lower-triangular Cholesky
// factor L of D = diag(σ) · L_R · L_R' · diag(σ).
// theta_g: packed vector of length q(q+1)/2.
// Returns q × q lower-triangular L with positive diagonal.
static Eigen::MatrixXd unpack_cholesky(const double *theta_g, intptr_t q)
{
	// Build σ from log scales.
	Eigen::VectorXd sigma(q);
	for (intptr_t t = 0; t < q; t++) {
		sigma[t] = std::exp(theta_g[t]);
	}

	// Build L_R via stickbreaking; L_R[0,0] = 1, all other entries
	// derived from the q(q-1)/2 ω parameters.
	Eigen::MatrixXd L_R = Eigen::MatrixXd::Zero(q, q);
	if (q > 0) L_R(0, 0) = 1.0;
	intptr_t omega_idx = q;
	for (intptr_t i = 1; i < q; i++) {
		double remaining = 1.0;
		for (intptr_t j = 0; j < i; j++) {
			double z = std::tanh(theta_g[omega_idx++]);
			L_R(i, j) = z * std::sqrt(std::max(remaining, 0.0));
			remaining -= L_R(i, j) * L_R(i, j);
			if (remaining < 0.0) remaining = 0.0; // numerical safety
		}
		L_R(i, i) = std::sqrt(std::max(remaining, 0.0));
	}

	// L = diag(σ) · L_R.
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
	for (intptr_t i = 0; i < q; i++) {
		for (intptr_t j = 0; j <= i; j++) {
			L(i, j) = sigma[i] * L_R(i, j);
		}
	}
	return L;
}

// Pack a physical Cholesky factor L (= chol(D), positive diagonal) into
// the (τ, ω) parameter layout. Used by warm-start paths that take a
// previously-fitted covariance and seed the optimizer with it.
//
// Output: writes q(q+1)/2 entries into theta_g.
static void pack_chol_to_theta(const Eigen::MatrixXd &L,
                                double *theta_g,
                                intptr_t q)
{
	// σ_t = L_t,t · sqrt(1 + ...)  — actually σ_t = sqrt(D_tt) = sqrt(Σ_k L²_tk).
	// L_R[t, k] = L[t, k] / σ_t.
	for (intptr_t t = 0; t < q; t++) {
		double row_norm_sq = 0.0;
		for (intptr_t k = 0; k <= t; k++) row_norm_sq += L(t, k) * L(t, k);
		double sigma_t = std::sqrt(std::max(row_norm_sq, 1e-20));
		theta_g[t] = std::log(sigma_t);
	}

	intptr_t omega_idx = q;
	for (intptr_t i = 1; i < q; i++) {
		// Recompute σ_i for this row, then walk the off-diagonals.
		double row_norm_sq = 0.0;
		for (intptr_t k = 0; k <= i; k++) row_norm_sq += L(i, k) * L(i, k);
		double sigma_i = std::sqrt(std::max(row_norm_sq, 1e-20));

		double remaining = 1.0;  // = 1 − Σ_{k<j} L_R[i, k]²
		for (intptr_t j = 0; j < i; j++) {
			double L_R_ij = L(i, j) / sigma_i;
			double v_j = std::sqrt(std::max(remaining, 1e-20));
			double z = L_R_ij / v_j;
			z = std::clamp(z, -1.0 + 1e-12, 1.0 - 1e-12);
			theta_g[omega_idx++] = std::atanh(z);
			remaining -= L_R_ij * L_R_ij;
			if (remaining < 0.0) remaining = 0.0;
		}
	}
}

// Compute D = L L' from the Cholesky factor.
static Eigen::MatrixXd cholesky_to_cov(const Eigen::MatrixXd &L)
{
	return L * L.transpose();
}

// Compute D⁻¹ from the Cholesky factor: D⁻¹ = L⁻ᵀ L⁻¹.
static Eigen::MatrixXd cholesky_to_precision(const Eigen::MatrixXd &L)
{
	Eigen::MatrixXd Linv = L.triangularView<Eigen::Lower>().solve(
		Eigen::MatrixXd::Identity(L.rows(), L.cols()));
	return Linv.transpose() * Linv;
}

// log|D| = 2 Σ log L_kk where L is the Cholesky factor returned by
// `unpack_cholesky`. Under the (τ, ω) parameterization:
//
//     L_kk = σ_k · L_R[k, k] = exp(τ_k) · sqrt(1 − Σ_{j<k} L_R[k, j]²)
//
// so log L_kk = τ_k + (1/2) Σ_{j<k} log(1 − z_{k,j}²) and
// log|D| = 2 Σ τ_k + Σ_k Σ_{j<k} log(1 − z_{k,j}²).
static double log_det_D(const double *theta_g, intptr_t q)
{
	double ld = 0.0;
	for (intptr_t t = 0; t < q; t++) ld += theta_g[t];   // 2 Σ τ_t

	intptr_t omega_idx = q;
	for (intptr_t i = 1; i < q; i++) {
		for (intptr_t j = 0; j < i; j++) {
			double z = std::tanh(theta_g[omega_idx++]);
			ld += 0.5 * std::log(std::max(1.0 - z * z, 1e-20));
		}
	}
	return 2.0 * ld;
}


// =====================================================================
// Method-of-moments variance component estimation (ANOVA decomposition)
// =====================================================================
//
// Given a vector of residuals (or working residuals on the link scale) and
// a grouping factor, estimates the between-group variance σ²_u via the
// one-way ANOVA identity:
//
//     E[MSB] = σ²_within + n₀ σ²_between
//     E[MSW] = σ²_within
//
// where n₀ is the "effective group size" for unbalanced designs:
//     n₀ = (n − Σ n_j² / n) / (J − 1)
//
// Returns max((MSB − MSW) / n₀, 0).  The caller applies a floor.

static double anova_variance_component(const Eigen::VectorXd &resid,
                                        const std::vector<intptr_t> &indices,
                                        intptr_t nlevels, intptr_t n)
{
	std::vector<double> gsum(nlevels, 0.0);
	std::vector<intptr_t> gcnt(nlevels, 0);

	for (intptr_t i = 0; i < n; i++)
	{
		gsum[indices[i]] += resid[i];
		gcnt[indices[i]]++;
	}

	// SSB = Σ_j n_j * mean_j²  (grand mean of OLS residuals ≈ 0)
	double ssb = 0;
	for (intptr_t j = 0; j < nlevels; j++)
	{
		if (gcnt[j] > 0) {
			double mean_j = gsum[j] / gcnt[j];
			ssb += gcnt[j] * mean_j * mean_j;
		}
	}

	// SSW = Σ_i (r_i − mean_{j(i)})²
	double ssw = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		double mean_j = (gcnt[indices[i]] > 0) ? gsum[indices[i]] / gcnt[indices[i]] : 0.0;
		double d = resid[i] - mean_j;
		ssw += d * d;
	}

	double msb = ssb / std::max(nlevels - 1, (intptr_t)1);
	double msw = ssw / std::max(n - nlevels, (intptr_t)1);

	// Effective group size for unbalanced designs
	double sum_nj2 = 0;
	for (intptr_t j = 0; j < nlevels; j++) {
		sum_nj2 += (double)gcnt[j] * (double)gcnt[j];
	}
	double n0 = (nlevels > 1)
	            ? ((double)n - sum_nj2 / (double)n) / (double)(nlevels - 1)
	            : 1.0;

	return std::max((msb - msw) / std::max(n0, 1.0), 0.0);
}


// =====================================================================
// Prior contribution helpers (Bayesian posterior mode optimization)
// =====================================================================
//
// When a PriorSpec is supplied, the Laplace engine minimizes the negative
// log-posterior instead of the negative log-likelihood:
//
//   NLP(θ) = laplace_nll(θ, β̂(θ))  -  log p(β̂(θ))
//            - Σ_g Σ_t [log p_var(σ_{g,t}) + log σ_{g,t}]
//            - [log p_res(σ) + log σ]   (Gaussian only)
//
// The prior on β is incorporated into the Henderson system (shifting β̂
// toward the prior mean). The Jacobian terms (+ log σ) arise from the
// change of variables log σ → σ in the outer parameterization.

// Add Normal prior precision to the Henderson system's X'WX block.
// This shifts β̂ toward the prior mean, giving the MAP estimate.
#if defined(PHON_INLA_BAYES_DIAG)
// One-shot flag: set to true at the fit call site before each Bayesian
// fit; cleared by the first subsequent call to add_fixed_prior_to_henderson
// (or fixed_prior_nll), which dumps the full prior/coef lookup state.
// thread_local so multiple concurrent fits wouldn't interleave dumps;
// the rest of this TU is effectively single-threaded, but the declaration
// costs nothing extra. "dump_" prefix avoids clashing with any user name.
namespace {
thread_local bool diag_dump_prior_lookup_once = false;
}

// Emit the prior/coef-lookup trace. Called from both add_fixed_prior_to_henderson
// and fixed_prior_nll; whichever fires first consumes the one-shot flag.
// `context` is a short label ("add_fixed_prior_to_henderson" etc.).
static void diag_dump_fixed_prior_state(
	const PriorSpec &priors,
	const Array<String> &coef_names,
	intptr_t p,
	const char *context)
{
	std::fprintf(stderr,
		"\n--- PHON_INLA_BAYES_DIAG: fixed-effect prior lookup (%s) ---\n",
		context);

	std::fprintf(stderr, "  priors.fixed_effects:  mean=%.4f  sd=%.4f",
	             priors.fixed_effects.mean, priors.fixed_effects.sd);
	if (!(priors.fixed_effects.sd > 0) || !std::isfinite(priors.fixed_effects.sd))
		std::fprintf(stderr, "   [INVALID SD]");
	std::fprintf(stderr, "\n  priors.fixed_auto = %s\n",
	             priors.fixed_auto ? "true" : "false");

	std::fprintf(stderr, "  priors.coefficient_priors (%zu entries):\n",
	             priors.coefficient_priors.size());
	for (const auto &[name, np] : priors.coefficient_priors)
	{
		std::fprintf(stderr, "    \"%.*s\"  mean=%.4f  sd=%.4f%s\n",
		             (int) name.size(), name.data(),
		             np.mean, np.sd,
		             (!(np.sd > 0) || !std::isfinite(np.sd)) ? "   [INVALID SD]" : "");
	}

	std::fprintf(stderr, "  coef_names (p=%ld):\n", (long) p);
	for (intptr_t j = 0; j < p; j++)
	{
		const auto &coef = coef_names[j];
		std::fprintf(stderr, "    [%ld] \"%.*s\"  (size=%ld)\n",
		             (long) j, (int) coef.size(), coef.data(),
		             (long) coef.size());
	}

	std::fprintf(stderr, "  per-coef lookups and precision contributions:\n");
	bool any_invalid = false;
	for (intptr_t j = 0; j < p; j++)
	{
		const auto &coef = coef_names[j];
		auto it = priors.coefficient_priors.find(coef);
		bool hit = (it != priors.coefficient_priors.end());
		const NormalPrior &pr = hit ? it->second : priors.fixed_effects;
		double lambda = 1.0 / (pr.sd * pr.sd);
		bool lambda_bad = !std::isfinite(lambda);
		std::fprintf(stderr,
			"    j=%ld  coef=\"%.*s\"  map=%s  mean=%.4f  sd=%.4f  1/sd²=%.4e%s\n",
			(long) j,
			(int) coef.size(), coef.data(),
			hit ? "HIT " : "miss",
			pr.mean, pr.sd, lambda,
			lambda_bad ? "   [NON-FINITE]" : "");
		if (lambda_bad) any_invalid = true;
	}

	if (any_invalid)
		std::fprintf(stderr,
			"  >>> At least one precision contribution is non-finite.\n"
			"      This will poison the Henderson solve and propagate NaN\n"
			"      through laplace_nll, explaining the universal NaN seen\n"
			"      downstream at inla_grid_integrate_gaussian.\n");
	else
		std::fprintf(stderr,
			"  (all precision contributions finite — NaN origin is elsewhere)\n");

	std::fprintf(stderr, "--- end prior-lookup dump ---\n\n");
}
#endif  // PHON_INLA_BAYES_DIAG

static void add_fixed_prior_to_henderson(Eigen::MatrixXd &H, Eigen::VectorXd &rhs,
                                          const PriorSpec &priors,
                                          const Array<String> &coef_names,
                                          intptr_t p)
{
#if defined(PHON_INLA_BAYES_DIAG)
	if (diag_dump_prior_lookup_once)
	{
		diag_dump_prior_lookup_once = false;
		diag_dump_fixed_prior_state(priors, coef_names, p,
		                             "add_fixed_prior_to_henderson");
	}
#endif
	// Λ and Λμ (FixedEffectPrior: the automatic priors are at the means of
	// the numeric predictors, so Λ is not diagonal).
	resolve_fixed_prior(priors, coef_names, p).add_to(H, &rhs);
}

// Compute -log p(β) for the fixed-effect Normal priors (normalised: see
// FixedEffectPrior).
static double fixed_prior_nll(const Eigen::VectorXd &beta,
                               const PriorSpec &priors,
                               const Array<String> &coef_names,
                               intptr_t p)
{
#if defined(PHON_INLA_BAYES_DIAG)
	if (diag_dump_prior_lookup_once)
	{
		diag_dump_prior_lookup_once = false;
		diag_dump_fixed_prior_state(priors, coef_names, p, "fixed_prior_nll");
	}
#endif
	return resolve_fixed_prior(priors, coef_names, p).nll(beta);
}

// =====================================================================
// Penalized deviance for PIRLS step-halving
// =====================================================================
//
// Evaluates the joint negative log-posterior of (β, u | y, θ) up to
// terms constant in (β, u). Used by solve_pirls's line search to
// decide whether a proposed Newton step (β + α·d_β, u + α·d_u) should
// be accepted, halved, or rejected.
//
// Components:
//   −loglik(y, μ(β, u))                                 [data term]
//   + ½ Σ_g Σ_j u_gj' D_g⁻¹ u_gj                        [u-prior quadratic]
//   + fixed_prior_nll(β)              [Bayesian only]   [β-prior, if any]
//
// Returned value sufficient for the acceptance criterion
//   (dev_try − dev_curr) / max(1, |dev_curr|) < 1e-9
// (the standard Armijo no-search relaxation): tighter would fail near
// flat optima from FP rounding noise.
//
// Constants in θ (log|D_g|, q_g/2·log 2π normalization of the u prior)
// are intentionally omitted: they cancel in line-search comparisons
// within a single solve_pirls call where θ is fixed. fixed_prior_nll's
// own log 2π / log σ terms also cancel but are kept for code reuse.
//
// On any non-finite intermediate (e.g. β·X overflows the link inverse
// → μ saturates → log 0 in loglik), returns +∞ so the step-halver
// treats it identically to a rejected step.
static double penalized_deviance_for_ls(
    const Eigen::VectorXd &beta,
    const Eigen::VectorXd &u,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const Family &fam,
    const Eigen::Map<Matrix<double>> &Xm,
    const Eigen::Map<ColVector<double>> &ym,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const Eigen::VectorXd *off_ptr,
    const PriorSpec *priors,
    const Array<String> *coef_names)
{
	intptr_t G = lay.G;

	// η = Xβ + Zu (+offset)
	Eigen::VectorXd eta = Xm * beta;
	for (intptr_t g = 0; g < G; g++)
	{
		auto &idx = *lay.group_indices[g];
		intptr_t qg = lay.q[g];
		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t base = lay.offset[g] + idx[i] * qg;
			for (intptr_t t = 0; t < qg; t++) {
				eta[i] += lay.Z(g, i, t) * u[base + t];
			}
		}
	}
	add_offset(eta, off_ptr);

	Eigen::VectorXd mu = fam.linkinv(eta);
	double dev = -fam.loglik_at(ym, eta, mu);
	if (!std::isfinite(dev))
		return std::numeric_limits<double>::infinity();

	// u-prior quadratic: 0.5 Σ_g Σ_j u_gj' D_g⁻¹ u_gj
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = lay.offset[g] + j * qg;
			double quad = 0;
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				for (intptr_t t2 = 0; t2 < qg; t2++) {
					quad += u[base + t1] * D_inv[g](t1, t2) * u[base + t2];
				}
			}
			dev += 0.5 * quad;
		}
	}

	if (priors && coef_names)
		dev += fixed_prior_nll(beta, *priors, *coef_names, p);

	if (!std::isfinite(dev))
		return std::numeric_limits<double>::infinity();
	return dev;
}

// Compute the variance-component prior contribution (log-density + Jacobian).
// Returns a value to be SUBTRACTED from the negative log-posterior.
// D_cov[g] is the q_g × q_g covariance matrix for group g.
//
// Under the (τ, ω) parameterization (see header at unpack_cholesky), this
// function computes the change-of-variables-corrected prior in φ = (τ, ω)
// coordinates:
//
//   log p(φ)  =  Σ_t log π(σ_t)                     // PC / Student-t / etc.
//             + Σ_t log σ_t                          // τ → σ Jacobian
//             + Σ_i (q-i-1+2(η-1)) · log L_R[i,i]    // LKJ-Cholesky density
//             + Σ_{i,j<i} [log(1−z²_{i,j})
//                          + (1/2) log(1 − Σ_{k<j} L_R[i,k]²)]   // ω → L_R Jac
//
// where σ_t = sqrt(D_tt), L_R = diag(σ)⁻¹ · chol(D), and z_{i,j} are the
// stickbreaking parameters recoverable from L_R. Since this function only
// receives D_cov (not theta), we recompute σ and L_R via Cholesky locally;
// q is small (typically ≤ 4) so the cost is negligible.
//
// For q == 1: the L_R / stickbreaking pieces are empty and this collapses
// to log π(σ_0) + log σ_0 — identical to the previous q=1 form.
//
// For q ≥ 2 with η == 1: the LKJ-Cholesky term is zero only at i=0
// (where L_R[0,0]=1) and at i=q-1 (where the exponent is zero); inner
// rows (1 ≤ i ≤ q-2) contribute (q-i-1)·log L_R[i,i].
//
// This is the LKJ density (Lewandowski, Kurowicka & Joe 2009) on the
// Cholesky factor with the Jacobian of the stick-breaking transform, as the
// Stan Reference Manual documents them ("Cholesky factors of correlation
// matrices"); it matches the prior brms/Stan apply when configured with
// independent SD priors and lkj_corr_cholesky(η). Verified against
// finite-difference Jacobians for the stickbreaking transform up to q=5.
static double variance_prior_log_density(const std::vector<Eigen::MatrixXd> &D_cov,
                                          const PriorSpec &priors,
                                          const GroupLayout &lay)
{
	double lp = 0.0;
	size_t n_comp = 0, k_comp = 0;   // the variance components, for their priors
	for (intptr_t g = 0; g < lay.G; g++) n_comp += (size_t) lay.q[g];
	const bool centring = priors.random_centring.size() == (size_t) lay.G;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		const intptr_t qg = lay.q[g];
		// The automatic priors of a term with numeric slopes are on the
		// covariance of its centred effects (random_term_log_prior, prior.hpp).
		Eigen::MatrixXd T;
		const Eigen::MatrixXd *Tp = nullptr;
		if (centring && priors.random_centring[(size_t) g].size() == (size_t) (qg * qg))
		{
			T = Eigen::Map<const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>>(
			        priors.random_centring[(size_t) g].data(), qg, qg);
			Tp = &T;
		}
		lp = random_term_log_prior(D_cov[g], priors, k_comp, n_comp, Tp, lp);
		k_comp += (size_t) qg;
	}
	return lp;
}

// Compute the residual SD prior contribution (Gaussian only).
// Returns a value to be SUBTRACTED from the negative log-posterior.
static double residual_prior_log_density(double sigma, const PriorSpec &priors)
{
	return priors.residual.log_density(sigma) + std::log(sigma);
}


// =====================================================================
// Student-t dispersion priors (σ and ν), with log-space Jacobians
// =====================================================================
//
// Phon's Bayesian Student-t fits parameterise σ and ν on the log scale
// (optimization over [log σ, log ν] for numerical stability). To make the
// priors specified on the original (σ, ν) scale produce the correct MAP
// when minimising the negative log posterior over (log σ, log ν), each
// contribution carries its log-Jacobian:
//
//   p(log σ) = p(σ) · σ       ⇒  log p(log σ) = log p(σ) + log σ
//   p(log ν) = p(ν) · ν       ⇒  log p(log ν) = log p(ν) + log ν
//
// Without the Jacobian, a "missing" prior is not flat-on-σ — it is
// flat-on-log-σ, which on the original scale means p(σ) ∝ 1/σ (Jeffreys-
// like). This silently biases the posterior on weakly-identifying data.
//
// Both helpers return log p(x) + log x, to be SUBTRACTED from the NLL.
//
// Student-t σ reuses priors.residual (the residual-scale prior already
// auto-scaled to data via residual_auto). This is intentional: σ plays
// the residual-scale role identically in Gaussian and Student-t, and
// reusing the field keeps auto-scaling, user customisation, and
// reporting consistent across the two families.
//
// Coordination invariant. These helpers are called at three sites that
// must stay in sync — see the invariant block near solve_pirls (line
// ~2326) for the analogous hybrid-log-det invariant. The three Student-t
// dispersion-prior sites are:
//   (1) PirlsObjective::eval        (Phase 1 outer optimizer)
//   (2) LaplaceJointObjective::eval (Phase 2, frequentist fits)
//   (3) eval_pirls_grid_point       (Bayesian CCD reweighting)
// (Bayesian fits use (1) and (3) only, since fix batch 18: Phase 2 is not
// run, and no_re_bayesian_laplace takes its Hessian from (1).)
// If you add a prior contribution at one site without the other two,
// the optimizer's MAP, the Hessian, and the grid integration will
// disagree on which posterior they are approximating — and the
// disagreement will be silent rather than crash.
//
// Clamping convention. All three sites pass ν through std::clamp(...,
// NU_MIN, NU_MAX) before calling student_nu_prior_log_density, matching
// the existing family-evaluation clamp pattern. Two reasons:
//
//   (1) The model restricts ν to [NU_MIN, NU_MAX] = [2, 1000], so that the
//       residual variance is finite (a modelling choice: the density and the
//       IRLS weights are defined for every ν > 0; student_bounds.hpp).
//
//   (2) When the user picks UniformPrior{NU_MIN, NU_MAX} for student_nu,
//       the prior returns a -1e30 hard barrier outside support. Grid
//       points and slice points outside the box must not hit that cliff.
//
// The clamp makes the objective flat in log ν outside the box, and a flat
// region stops a gradient-based optimiser (audit A1-F1). The outer
// optimisers therefore never go there: they are given the box on log ν
// (struct Box, student_nu_box) and keep their finite-difference stencils
// inside it, so for them the clamp is a no-op. It still matters for the
// CCD grid and the ν slice, whose points can fall outside the box.
//
// With the default GammaPrior the prior is continuous and bounded
// everywhere on (0, ∞), so (2) doesn't bite, but the clamp is still
// applied uniformly for (1) and for consistency across prior types.
// NU_MIN / NU_MAX live in phon/analysis/student_bounds.hpp; see that
// header for the rationale on the specific values.
//
// σ has no analogous upper bound; it can grow unboundedly under any of
// the residual-prior types (PC / HalfCauchy / HalfNormal), so no clamp
// is needed there.
static double student_sigma_prior_log_density(double sigma, const PriorSpec &priors)
{
	return priors.residual.log_density(sigma) + std::log(sigma);
}

static double student_nu_prior_log_density(double nu, const PriorSpec &priors)
{
	return log_density(priors.student_nu, nu) + std::log(nu);
}

// The priors of the negative binomial θ and of the beta φ (default
// Gamma(1, 0.01), set_negbin_theta / set_beta_phi), on the log scale the
// engines work on: log p(x) + log x, x = exp(log_x). 0 for the other families.
// The Bayesian GAMs apply the same terms (hyper_eval in regression.cpp); here
// they enter the three coordinated sites of the Student-t priors below
// (audit A5a-F5). Returns a value to be SUBTRACTED from the NLL.
static double dispersion_prior_log_density(const Family &fam, double log_x, const PriorSpec &priors)
{
	if (fam.name == "negbin") return priors.negbin_theta.log_density(std::exp(log_x)) + log_x;
	if (fam.name == "beta") return priors.beta_phi.log_density(std::exp(log_x)) + log_x;
	return 0.0;
}


// =====================================================================
// Full log-determinant of the random-effects Hessian
// =====================================================================
//
// H_uu = Z'WZ + block-diag(D_1⁻¹, ..., D_G⁻¹)
//
// For a single grouping factor (G=1), H is block-diagonal with nlevels
// blocks of size q×q. We exploit this for an O(n q² + J q³) algorithm.
//
// For multiple grouping factors (G>1, crossed effects), the full
// J_total × J_total matrix is built and factorized.

// Emit triplets for the random-effects block H_uu = Z'WZ + D⁻¹ into an
// existing triplet list, with a configurable row/column offset. Used both
// standalone (offset=0, by build_full_H_sparse) and as part of the joint
// (β,u) Henderson system (offset=p, by build_joint_henderson_sparse).
//
// All entries (full symmetric matrix) are emitted; SimplicialLDLT<…, Lower>
// only references the lower triangle, but setFromTriplets handles the
// duplicate-summation cleanly either way.
static void emit_random_block_triplets(
    std::vector<Eigen::Triplet<double>> &triplets,
    intptr_t offset,
    const Eigen::VectorXd &w,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n)
{
	// Prior precision: D_g⁻¹ block at each level
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = offset + lay.offset[g] + j * qg;
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					triplets.emplace_back(base + t1, base + t2, D_inv[g](t1, t2));
		}
	}

	// Data contributions (Z'WZ within and cross-group)
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g1 = 0; g1 < lay.G; g1++)
		{
			intptr_t j1 = (*lay.group_indices[g1])[i];
			intptr_t base1 = offset + lay.offset[g1] + j1 * lay.q[g1];

			// Within-group: w[i] * z_g1 ⊗ z_g1   (full symmetric block)
			for (intptr_t t1 = 0; t1 < lay.q[g1]; t1++)
			{
				double wz1 = w[i] * lay.Z(g1, i, t1);
				for (intptr_t t2 = 0; t2 < lay.q[g1]; t2++)
				{
					double val = wz1 * lay.Z(g1, i, t2);
					triplets.emplace_back(base1 + t1, base1 + t2, val);
				}
			}

			// Cross-group: w[i] * z_g1 ⊗ z_g2   (and the transpose)
			for (intptr_t g2 = g1 + 1; g2 < lay.G; g2++)
			{
				intptr_t j2 = (*lay.group_indices[g2])[i];
				intptr_t base2 = offset + lay.offset[g2] + j2 * lay.q[g2];

				for (intptr_t t1 = 0; t1 < lay.q[g1]; t1++)
				{
					double wz1 = w[i] * lay.Z(g1, i, t1);
					for (intptr_t t2 = 0; t2 < lay.q[g2]; t2++)
					{
						double val = wz1 * lay.Z(g2, i, t2);
						triplets.emplace_back(base1 + t1, base2 + t2, val);
						triplets.emplace_back(base2 + t2, base1 + t1, val);
					}
				}
			}
		}
	}
}


// Build the random-effects-only Henderson Hessian H = Z'WZ + D⁻¹ as a
// sparse matrix (J × J). Used by full_log_det_H and solve_u_given_beta.
//
// On the schwa benchmark (J=1256, n=7787, ~1% nnz) the dense build+LDLT was
// ≈250 ms per call; this sparse path is ~6 ms.
static Eigen::SparseMatrix<double> build_full_H_sparse(
    const Eigen::VectorXd &w,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n)
{
	intptr_t J = lay.J_total;

	std::vector<Eigen::Triplet<double>> triplets;

	// Capacity estimate: prior block-diagonal entries + per-obs cross-terms
	intptr_t prior_cap = 0;
	intptr_t qsum = 0;
	for (intptr_t g = 0; g < lay.G; g++) {
		prior_cap += lay.J[g] * lay.q[g] * lay.q[g];
		qsum += lay.q[g];
	}
	triplets.reserve(prior_cap + (size_t)n * (size_t)(qsum * qsum));

	emit_random_block_triplets(triplets, 0, w, D_inv, lay, n);

	Eigen::SparseMatrix<double> H(J, J);
	H.setFromTriplets(triplets.begin(), triplets.end());  // sums duplicates
	H.makeCompressed();
	return H;
}


// Build the joint Henderson Hessian
//   H = [ X'WX        X'WZ           ]   (top-left p × p block dense)
//       [ Z'WX    Z'WZ + D⁻¹         ]   (bottom-right J × J block sparse)
// as a (p+J) × (p+J) sparse matrix.  Used by solve_pirls (Phase 1 main
// optimizer for non-Gaussian GLMMs). The Gaussian objective does not build
// it: it uses GaussianSystem (the system in lme4's form, with the
// cross-products accumulated once per fit); solve_gaussian_henderson, which
// the Bayesian grid integration still calls, builds a dense matrix.
//
// For the schwa benchmark (p≈6, J=1256), the dense build was the dominant
// cost of every PIRLS iteration (~250 ms × tens of inner iterations × tens
// of outer evaluations).  Sparse: ≈10–30 ms.
static Eigen::SparseMatrix<double> build_joint_henderson_sparse(
    const Eigen::VectorXd &w,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p)
{
	intptr_t J = lay.J_total;
	intptr_t sdim = p + J;

	std::vector<Eigen::Triplet<double>> triplets;

	// Capacity estimate:
	//   p² (X'WX, full)
	//   + Σ J_g q_g² (D⁻¹)
	//   + n · ((Σ q_g)² (Z'WZ) + 2 p (Σ q_g) (X'WZ + Z'WX))
	intptr_t qsum = 0, prior_cap = 0;
	for (intptr_t g = 0; g < lay.G; g++) {
		qsum += lay.q[g];
		prior_cap += lay.J[g] * lay.q[g] * lay.q[g];
	}
	triplets.reserve((size_t)p * p
	                 + prior_cap
	                 + (size_t)n * ((size_t)qsum * qsum
	                                + 2 * (size_t)p * qsum));

	// ── X'WX (p × p, dense): accumulate then emit ──
	Eigen::MatrixXd XWX = Eigen::MatrixXd::Zero(p, p);
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t j1 = 0; j1 < p; j1++)
		{
			double wx = Xm(i, j1) * w[i];
			for (intptr_t j2 = j1; j2 < p; j2++) {
				XWX(j1, j2) += wx * Xm(i, j2);
			}
		}
	}
	for (intptr_t j1 = 0; j1 < p; j1++)
		for (intptr_t j2 = j1 + 1; j2 < p; j2++)
			XWX(j2, j1) = XWX(j1, j2);
	for (intptr_t j1 = 0; j1 < p; j1++)
		for (intptr_t j2 = 0; j2 < p; j2++)
			triplets.emplace_back(j1, j2, XWX(j1, j2));

	// ── X'WZ and Z'WX (off-diagonal cross blocks) ──
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t lvl = (*lay.group_indices[g])[i];
			intptr_t qg = lay.q[g];
			intptr_t base = p + lay.offset[g] + lvl * qg;
			for (intptr_t t = 0; t < qg; t++)
			{
				double wz_val = w[i] * lay.Z(g, i, t);
				for (intptr_t j = 0; j < p; j++)
				{
					double val = Xm(i, j) * wz_val;
					triplets.emplace_back(j, base + t, val);
					triplets.emplace_back(base + t, j, val);
				}
			}
		}
	}

	// ── Random-effects block (D⁻¹ + Z'WZ), shifted by p ──
	emit_random_block_triplets(triplets, p, w, D_inv, lay, n);

	Eigen::SparseMatrix<double> H(sdim, sdim);
	H.setFromTriplets(triplets.begin(), triplets.end());  // sums duplicates
	H.makeCompressed();
	return H;
}


static double full_log_det_H(const Eigen::VectorXd &w,
                               const std::vector<Eigen::MatrixXd> &D_inv,
                               const GroupLayout &lay,
                               intptr_t n)
{
	intptr_t J = lay.J_total;

	// No random effects: log det of empty matrix = 0.
	if (J == 0) return 0.0;

	// Single grouping factor: block-diagonal fast path.
	// Each level j has a q×q block: D_inv + Σ_{i: idx[i]=j} w[i] z_i z_i'.
	if (lay.G == 1)
	{
		intptr_t qg = lay.q[0];
		auto &idx = *lay.group_indices[0];

		// Pre-accumulate Z'_j W Z_j for each level, initialized with D_inv.
		std::vector<Eigen::MatrixXd> blocks(lay.J[0], D_inv[0]);

		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t j = idx[i];
			for (intptr_t t1 = 0; t1 < qg; t1++)
			{
				double wz1 = w[i] * lay.Z(0, i, t1);
				for (intptr_t t2 = t1; t2 < qg; t2++)
				{
					double val = wz1 * lay.Z(0, i, t2);
					blocks[j](t1, t2) += val;
					if (t1 != t2) blocks[j](t2, t1) += val;
				}
			}
		}

		double ld = 0;
		for (intptr_t j = 0; j < lay.J[0]; j++)
		{
			if (qg == 1) {
				ld += std::log(blocks[j](0, 0));
			} else {
				Eigen::LDLT<Eigen::MatrixXd> ldlt(blocks[j]);
				ld += ldlt.vectorD().array().log().sum();
			}
		}
		return ld;
	}

	// General case (G > 1): build the full J × J sparse matrix and factorize.
	//
	// The Henderson Hessian H = Z'WZ + D⁻¹ is sparse: each observation
	// touches only one level per grouping factor, so for G groups the
	// nonzero pattern has O(n · (Σ q_g)²) entries — typically ~1% nnz on
	// realistic crossed designs. Dense LDLT was O(J³) ≈ 2 GFLOP per call
	// at J=1256; SimplicialLDLT exploits the sparsity for ~50× speedup.
	//
	// SimplicialLDLT requires the matrix to admit a non-pivoted LDL'
	// factorization. For all standard families (Gaussian, binomial,
	// Poisson, NB, beta) the IRLS weights w_i are non-negative, making H
	// SPD. Student-t can have negative w on outliers; that case has a
	// separate code path in student_full_log_det_H_hybrid (line below).
	// We still defensively check info() and fall back to dense if the
	// sparse Cholesky fails.
	Eigen::SparseMatrix<double> H = build_full_H_sparse(w, D_inv, lay, n);

	Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> ldlt;
	ldlt.compute(H);
	if (ldlt.info() == Eigen::Success) {
		return ldlt.vectorD().array().log().sum();
	}

	// Fallback: dense LDLT (with Bunch-Kaufman pivoting) for indefinite
	// or near-singular H. Should be unreachable on standard families.
	Eigen::MatrixXd Hd = Eigen::MatrixXd(H);
	Eigen::LDLT<Eigen::MatrixXd> ldlt_dense(Hd);
	return ldlt_dense.vectorD().array().log().sum();
}


// =====================================================================
// Hybrid Student-t Laplace correction
// =====================================================================
//
// For Student-t at the converged inner mode û, the **exact** Hessian
// of -log p(y|μ) wrt μ is
//
//   w_exact_i = (ν+1)(νσ² − r_i²) / (νσ² + r_i²)²
//
// which differs from the IRLS / Fisher-information weight
//
//   w_fisher_i = (ν+1) / (νσ² + r_i²)
//
// by the (νσ²−r²) factor in the numerator. For |r_i| > σ√ν the exact
// weight is *negative* — at outlying observations, the Student-t
// log-density curves toward zero (rather than pulling μ toward y), and
// the local posterior precision *decreases* with the data point.
//
// The exact form yields the tighter Laplace approximation that matches
// glmmTMB / TMB. The downside is that Z'·W_exact·Z + D⁻¹ can fail to
// be PD on data with severe outliers (|r| > σ√ν dominating D⁻¹).
//
// This helper tries the exact form first. If LDLT fails or yields a
// non-positive D-vector, it falls back to the Fisher form (always PD
// because all weights are non-negative). The chosen method is reported
// via `out_method`.

enum class LaplaceMethod { Exact, FisherInfo };

// log|Z'WZ + D⁻¹| for weights w that may be negative for single
// observations (observed information of a non-canonical family). Returns
// nullopt when the matrix is not numerically positive definite, so that the
// caller can fall back to a weight form that always gives a PD matrix.
static std::optional<double> try_full_log_det_H(
    const Eigen::VectorXd &w,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n)
{
	intptr_t J = lay.J_total;
	// Single-group fast path
	if (lay.G == 1) {
		intptr_t qg = lay.q[0];
		auto &idx = *lay.group_indices[0];
		std::vector<Eigen::MatrixXd> blocks(lay.J[0], D_inv[0]);

		for (intptr_t i = 0; i < n; i++) {
			intptr_t j = idx[i];
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				double wz1 = w[i] * lay.Z(0, i, t1);
				for (intptr_t t2 = t1; t2 < qg; t2++) {
					double val = wz1 * lay.Z(0, i, t2);
					blocks[j](t1, t2) += val;
					if (t1 != t2) blocks[j](t2, t1) += val;
				}
			}
		}

		double ld = 0;
		for (intptr_t j = 0; j < lay.J[0]; j++) {
			if (qg == 1) {
				double d = blocks[j](0, 0);
				if (!(d > 0) || !std::isfinite(d)) return std::nullopt;
				ld += std::log(d);
			} else {
				Eigen::LDLT<Eigen::MatrixXd> ldlt(blocks[j]);
				if (ldlt.info() != Eigen::Success) return std::nullopt;
				Eigen::VectorXd D = ldlt.vectorD();
				double max_d = D.array().abs().maxCoeff();
				double tol = 1e-12 * max_d;   // relative: H is in the units of the response for the Student t
				for (intptr_t k = 0; k < D.size(); k++) {
					if (!(D[k] > tol) || !std::isfinite(D[k])) return std::nullopt;
				}
				ld += D.array().log().sum();
			}
		}
		return ld;
	}

	// General path: assemble full J × J matrix
	Eigen::MatrixXd H = Eigen::MatrixXd::Zero(J, J);
	for (intptr_t g = 0; g < lay.G; g++) {
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++) {
			intptr_t base = lay.offset[g] + j * qg;
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				for (intptr_t t2 = 0; t2 < qg; t2++) {
					H(base + t1, base + t2) = D_inv[g](t1, t2);
				}
			}
		}
	}
	for (intptr_t i = 0; i < n; i++) {
		for (intptr_t g1 = 0; g1 < lay.G; g1++) {
			intptr_t qg1 = lay.q[g1];
			intptr_t base1 = lay.offset[g1] + (*lay.group_indices[g1])[i] * qg1;
			for (intptr_t t1 = 0; t1 < qg1; t1++) {
				double wz1 = w[i] * lay.Z(g1, i, t1);
				for (intptr_t g2 = 0; g2 < lay.G; g2++) {
					intptr_t qg2 = lay.q[g2];
					intptr_t base2 = lay.offset[g2] + (*lay.group_indices[g2])[i] * qg2;
					for (intptr_t t2 = 0; t2 < qg2; t2++) {
						H(base1 + t1, base2 + t2) += wz1 * lay.Z(g2, i, t2);
					}
				}
			}
		}
	}

	Eigen::LDLT<Eigen::MatrixXd> ldlt(H);
	if (ldlt.info() != Eigen::Success) return std::nullopt;
	Eigen::VectorXd D = ldlt.vectorD();
	double max_d = D.array().abs().maxCoeff();
	double tol = 1e-12 * max_d;   // relative: H is in the units of the response for the Student t
	for (intptr_t k = 0; k < D.size(); k++) {
		if (!(D[k] > tol) || !std::isfinite(D[k])) return std::nullopt;
	}
	return D.array().log().sum();
}


// Generic hybrid Laplace log-determinant: the observed information when
// Z'W_obs Z + D⁻¹ is positive definite, else the Fisher weights (always PD
// since they are non-negative). Used by the beta family, whose inner loop
// iterates with Fisher weights but whose Laplace approximation needs the
// curvature of the log-likelihood itself at the mode.
static double full_log_det_H_hybrid(
    const Eigen::VectorXd &w_obs,
    const Eigen::VectorXd &w_fisher,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n,
    LaplaceMethod &out_method)
{
	out_method = LaplaceMethod::Exact;
	if (lay.J_total == 0) return 0.0;
	std::optional<double> exact;
	if (lay.G == 1)
	{
		exact = try_full_log_det_H(w_obs, D_inv, lay, n);   // block-diagonal fast path
	}
	else
	{
		// Crossed factors: sparse LDLᵀ as in full_log_det_H (the dense
		// J × J path of try_full_log_det_H is O(J³)). Without pivoting,
		// H is PD exactly when every pivot is positive.
		Eigen::SparseMatrix<double> H = build_full_H_sparse(w_obs, D_inv, lay, n);
		Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> ldlt;
		ldlt.compute(H);
		if (ldlt.info() == Eigen::Success)
		{
			Eigen::VectorXd D = ldlt.vectorD();
			double tol = 1e-12 * D.cwiseAbs().maxCoeff();   // relative, as above
			bool pd = true;
			for (intptr_t k = 0; k < D.size() && pd; k++)
				pd = (D[k] > tol) && std::isfinite(D[k]);
			if (pd) exact = D.array().log().sum();
		}
	}
	if (exact.has_value()) return *exact;
	out_method = LaplaceMethod::FisherInfo;
	return full_log_det_H(w_fisher, D_inv, lay, n);
}


static double student_full_log_det_H_hybrid(
    const Eigen::VectorXd &y,
    const Eigen::VectorXd &mu,
    double sigma, double nu,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n,
    LaplaceMethod &out_method)
{
	intptr_t J = lay.J_total;
	out_method = LaplaceMethod::Exact;
	if (J == 0) return 0.0;

	double nu_sigma2 = nu * sigma * sigma;

	// Build w_exact per observation.
	Eigen::VectorXd w_exact(n);
	for (intptr_t i = 0; i < n; i++) {
		double r = y[i] - mu[i];
		double r2 = r * r;
		double denom = nu_sigma2 + r2;
		w_exact[i] = (nu + 1.0) * (nu_sigma2 - r2) / (denom * denom);
	}

	auto try_with_weights = [&](const Eigen::VectorXd &w) -> std::optional<double> {
		return try_full_log_det_H(w, D_inv, lay, n);
	};

	auto exact_result = try_with_weights(w_exact);
	if (exact_result.has_value()) {
		out_method = LaplaceMethod::Exact;
		return *exact_result;
	}

	// Fallback: Fisher-info weights (guaranteed PD since w >= 0).
	Eigen::VectorXd w_fisher(n);
	for (intptr_t i = 0; i < n; i++) {
		double r = y[i] - mu[i];
		w_fisher[i] = (nu + 1.0) / (nu_sigma2 + r * r);
	}
	out_method = LaplaceMethod::FisherInfo;
	double fisher_result = full_log_det_H(w_fisher, D_inv, lay, n);
	return fisher_result;
}


// =====================================================================
// The fixed effects in the Laplace approximation (Bayesian fits)
// =====================================================================
//
// Audit A5a-F3. The posterior of the hyperparameters θ (variance
// parameters, dispersion parameters) of a non-Gaussian mixed model is
// p(θ | y) ∝ ∫∫ p(y | β, u, θ) p(u | θ) p(β) dβ du · p(θ). Its Laplace
// approximation in the latent vector x = (β, u) jointly, at the joint
// conditional mode x̂(θ) = (β̂(θ), û(θ)) that solve_pirls finds, is that of
// INLA (Rue, Martino & Chopin 2009, eq. 3):
//
//   −log p̃(θ | y) = −log p(y | x̂, θ) − log p(û | θ) − log p(β̂) − log p(θ)
//                   + ½ log|H_x| − ((p + J)/2) log 2π + const,
//
// H_x the negative Hessian of the log density of x at x̂. solve_pirls's
// laplace_nll has the u block only (½ log|H_uu| − (J/2) log 2π): with u
// eliminated, log|H_x| = log|H_uu| + log|S_β|,
//
//   S_β = X'WX + Λ − X'WZ (Z'WZ + D⁻¹)⁻¹ Z'WX,
//
// so the missing part is ½ log|S_β| − (p/2) log 2π. W must be the weights of
// the u block (the observed information where H_uu used it), so that
// the two blocks are one Hessian. Without random effects S_β = X'WX + Λ.
//
// log|S_β|, or nullopt when S_β (or the H_uu it eliminates) is not
// numerically positive definite, as with observed weights that are negative
// for some observations.
static std::optional<double> beta_schur_log_det(
    const Eigen::VectorXd &w,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const Eigen::MatrixXd &Lambda)
{
	const intptr_t J = lay.J_total;
	Eigen::MatrixXd S = Lambda;
	S.noalias() += Xm.transpose() * w.asDiagonal() * Xm;
	if (J > 0)
	{
		// K = Z'WX (J × p).
		Eigen::MatrixXd K = Eigen::MatrixXd::Zero(J, p);
		for (intptr_t i = 0; i < n; i++)
		{
			for (intptr_t g = 0; g < lay.G; g++)
			{
				const intptr_t qg = lay.q[g];
				const intptr_t base = lay.offset[g] + (*lay.group_indices[g])[i] * qg;
				for (intptr_t t = 0; t < qg; t++)
				{
					const double wz = w[i] * lay.Z(g, i, t);
					for (intptr_t j = 0; j < p; j++) K(base + t, j) += wz * Xm(i, j);
				}
			}
		}
		if (lay.G == 1)
		{
			// H_uu is block diagonal: one q × q block per level.
			const intptr_t qg = lay.q[0];
			const auto &idx = *lay.group_indices[0];
			std::vector<Eigen::MatrixXd> blocks(lay.J[0], D_inv[0]);
			for (intptr_t i = 0; i < n; i++)
			{
				const intptr_t j = idx[i];
				for (intptr_t t1 = 0; t1 < qg; t1++)
				{
					const double wz1 = w[i] * lay.Z(0, i, t1);
					for (intptr_t t2 = 0; t2 < qg; t2++) blocks[j](t1, t2) += wz1 * lay.Z(0, i, t2);
				}
			}
			for (intptr_t j = 0; j < lay.J[0]; j++)
			{
				Eigen::LLT<Eigen::MatrixXd> llt(blocks[j]);
				if (llt.info() != Eigen::Success) return std::nullopt;
				const Eigen::MatrixXd Y = llt.matrixL().solve(K.middleRows(j * qg, qg));
				S.noalias() -= Y.transpose() * Y;
			}
		}
		else
		{
			Eigen::SparseMatrix<double> H = build_full_H_sparse(w, D_inv, lay, n);
			Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> ldlt;
			ldlt.compute(H);
			if (ldlt.info() != Eigen::Success) return std::nullopt;
			const Eigen::VectorXd &D = ldlt.vectorD();
			const double tol = 1e-12 * D.cwiseAbs().maxCoeff();
			for (intptr_t k = 0; k < D.size(); k++)
				if (!(D[k] > tol) || !std::isfinite(D[k])) return std::nullopt;
			const Eigen::MatrixXd HiK = ldlt.solve(K);
			S.noalias() -= K.transpose() * HiK;
		}
	}
	Eigen::LLT<Eigen::MatrixXd> llt_s(S);
	if (llt_s.info() != Eigen::Success) return std::nullopt;
	double ld = 0.0;
	for (intptr_t j = 0; j < p; j++)
	{
		const double d = llt_s.matrixLLT()(j, j);
		if (!(d > 0.0) || !std::isfinite(d)) return std::nullopt;
		ld += 2.0 * std::log(d);
	}
	return ld;
}

// The term to add to an objective that has the Laplace approximation of u
// alone at x̂(θ), with weights w and log-determinant log_det_uu in its
// ½ log|H_uu|, to give that of (β, u) jointly (see above):
// ½ log|S_β(w)| − (p/2) log 2π. If S_β(w) is not positive definite, the
// whole Hessian takes the working weights w_fallback (non-negative), as
// the u block alone does when H_uu is not (full_log_det_H_hybrid), and the
// term also replaces ½ log_det_uu by ½ log|H_uu(w_fallback)|. +∞ (the point
// is rejected) if even that fails.
static double joint_beta_laplace_term(
    const Eigen::VectorXd &w, double log_det_uu, const Eigen::VectorXd &w_fallback,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const Eigen::MatrixXd &Lambda)
{
	static const double log_2pi = std::log(2.0 * M_PI);
	if (auto s = beta_schur_log_det(w, Xm, D_inv, lay, n, p, Lambda))
		return 0.5 * *s - 0.5 * double(p) * log_2pi;
	if (auto s = beta_schur_log_det(w_fallback, Xm, D_inv, lay, n, p, Lambda))
		return 0.5 * (full_log_det_H(w_fallback, D_inv, lay, n) - log_det_uu) + 0.5 * *s - 0.5 * double(p) * log_2pi;
	return std::numeric_limits<double>::infinity();
}

// The Laplace term of H_uu that a Student-t site of the objective put in its
// value (the hybrid of student_full_log_det_H_hybrid), when it did.
struct StudentLaplaceTerm
{
	double log_det = 0.0;
	LaplaceMethod method = LaplaceMethod::Exact;
};

// joint_beta_laplace_term for the result of solve_pirls at θ, at the two
// sites that evaluate the posterior of θ of a Bayesian non-Gaussian fit:
// PirlsObjective::eval (its mode, the Hessian of the grid) and
// eval_pirls_grid_point (the weights of the grid). They must stay one
// function, so both call this. Student t (σ_t, ν_t its parameters at θ):
// the u block of the objective is the hybrid of the Student-t sites
// (`student`, when J > 0); the β block takes the observed information too,
// the working weights where it is not positive definite.
static double bayes_fixed_effects_term(
    const ProfiledResult &res, const Family &fam, double sigma_t, double nu_t,
    const StudentLaplaceTerm *student,
    const Eigen::Map<ColVector<double>> &ym,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const PriorSpec &priors, const Array<String> &coef_names)
{
	if (res.mu.size() != n || res.laplace_w.size() != n || res.working_w.size() != n)
		return std::numeric_limits<double>::infinity();
	const Eigen::MatrixXd Lambda = resolve_fixed_prior(priors, coef_names, p).precision();
	if (fam.name == "student")
	{
		const double nu_sigma2 = nu_t * sigma_t * sigma_t;
		Eigen::VectorXd w_exact(n), w_irls(n);
		for (intptr_t i = 0; i < n; i++)
		{
			const double r = ym[i] - res.mu[i], den = nu_sigma2 + r * r;
			w_irls[i] = (nu_t + 1.0) / den;
			w_exact[i] = (nu_t + 1.0) * (nu_sigma2 - r * r) / (den * den);
		}
		if (student)
			return joint_beta_laplace_term(student->method == LaplaceMethod::Exact ? w_exact : w_irls,
			                               student->log_det, w_irls, Xm, D_inv, lay, n, p, Lambda);
		// No random effects: no u block.
		return joint_beta_laplace_term(w_exact, 0.0, w_irls, Xm, D_inv, lay, n, p, Lambda);
	}
	return joint_beta_laplace_term(res.laplace_w, res.log_det_Huu, res.working_w, Xm, D_inv, lay, n, p, Lambda);
}


// =====================================================================
// Gaussian Henderson solve with Cholesky-parameterized covariance
// =====================================================================
//
// One-shot Henderson system for Gaussian LMM with known σ² and
// generalized Z design matrix.  Supports random slopes via the
// Cholesky-parameterized D_g for each grouping factor.
//
// Used only by the Bayesian grid integration (inla_grid_integrate_gaussian
// and its diagnostics): it builds and factorises a dense (p + J) × (p + J)
// matrix at every call, and forms D⁻¹. The objective, the final solve, the
// covariance, the Satterthwaite derivatives and evaluate() of Gaussian mixed
// models use GaussianSystem (lme4's form, sparse) instead (audit A3a-F3,
// A3a-F8).
//
// The Henderson system for Gaussian is linear, so no PIRLS iteration
// is needed — a single solve gives the exact (β̂, û) for given θ.

static ProfiledResult solve_gaussian_henderson(
	const std::vector<Eigen::MatrixXd> &D_inv,
	const std::vector<double> &log_det_Dg,
	double sigma2,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p,
	const PriorSpec *priors = nullptr,
	const Array<String> *coef_names = nullptr,
	const Eigen::VectorXd *off_ptr = nullptr,
	bool use_reml = false)
{
	ProfiledResult res;
	intptr_t G = lay.G;
	intptr_t J = lay.J_total;
	intptr_t sdim = p + J;

	double inv_sigma2 = 1.0 / sigma2;

	// Effective response: y - offset (identity link).
	Eigen::VectorXd y_work = ym;
	if (off_ptr) y_work -= *off_ptr;

	// Build Henderson system:
	// [(1/σ²)X'X     (1/σ²)X'Z           ] [β]   [(1/σ²)X'y_work ]
	// [(1/σ²)Z'X   (1/σ²)Z'Z + D⁻¹       ] [u ] = [(1/σ²)Z'y_work ]

	Eigen::MatrixXd H = Eigen::MatrixXd::Zero(sdim, sdim);
	Eigen::VectorXd rhs = Eigen::VectorXd::Zero(sdim);

	// (1/σ²)X'X and (1/σ²)X'y_work
	for (intptr_t i = 0; i < n; i++)
	{
		double wy = inv_sigma2 * y_work[i];
		for (intptr_t j1 = 0; j1 < p; j1++)
		{
			rhs[j1] += Xm(i, j1) * wy;
			double wx = Xm(i, j1) * inv_sigma2;
			for (intptr_t j2 = j1; j2 < p; j2++) {
				H(j1, j2) += wx * Xm(i, j2);
			}
		}
	}
	for (intptr_t j1 = 0; j1 < p; j1++) {
		for (intptr_t j2 = j1 + 1; j2 < p; j2++) {
			H(j2, j1) = H(j1, j2);
		}
	}

	// D⁻¹ blocks
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = p + lay.offset[g] + j * qg;
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				for (intptr_t t2 = 0; t2 < qg; t2++) {
					H(base + t1, base + t2) += D_inv[g](t1, t2);
				}
			}
		}
	}

	// (1/σ²)X'Z, Z'X, Z'Z, Z'y
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g1 = 0; g1 < G; g1++)
		{
			intptr_t j1 = (*lay.group_indices[g1])[i];
			intptr_t q1 = lay.q[g1];
			intptr_t base1 = p + lay.offset[g1] + j1 * q1;

			for (intptr_t t = 0; t < q1; t++)
			{
				double z_val = lay.Z(g1, i, t);
				double wz = inv_sigma2 * z_val;

				for (intptr_t j = 0; j < p; j++)
				{
					double val = Xm(i, j) * wz;
					H(j, base1 + t) += val;
					H(base1 + t, j) += val;
				}

				rhs[base1 + t] += inv_sigma2 * y_work[i] * z_val;
			}

			// Z'Z within-group
			for (intptr_t t1 = 0; t1 < q1; t1++)
			{
				double wz1 = inv_sigma2 * lay.Z(g1, i, t1);
				for (intptr_t t2 = t1; t2 < q1; t2++)
				{
					double val = wz1 * lay.Z(g1, i, t2);
					H(base1 + t1, base1 + t2) += val;
					if (t1 != t2) H(base1 + t2, base1 + t1) += val;
				}
			}

			// Z'Z cross-group
			for (intptr_t g2 = g1 + 1; g2 < G; g2++)
			{
				intptr_t j2 = (*lay.group_indices[g2])[i];
				intptr_t q2 = lay.q[g2];
				intptr_t base2 = p + lay.offset[g2] + j2 * q2;

				for (intptr_t t1 = 0; t1 < q1; t1++)
				{
					double wz1 = inv_sigma2 * lay.Z(g1, i, t1);
					for (intptr_t t2 = 0; t2 < q2; t2++)
					{
						double val = wz1 * lay.Z(g2, i, t2);
						H(base1 + t1, base2 + t2) += val;
						H(base2 + t2, base1 + t1) += val;
					}
				}
			}
		}
	}

	// ── Fixed-effect prior (Bayesian mode) ──────────────────────────
	if (priors && coef_names)
		add_fixed_prior_to_henderson(H, rhs, *priors, *coef_names, p);

	// Solve
	Eigen::LDLT<Eigen::MatrixXd> ldlt(H);
	Eigen::VectorXd sol = ldlt.solve(rhs);

	res.beta = sol.head(p);
	res.u = sol.tail(J);

	// Compute log|H| from the LDLT for potential REML correction.
	// LDLT factorization: H = P'LDL'P where P is a permutation; log|H| = sum log(D_i).
	// We need this BEFORE the log_det_Huu computation below (same Henderson block
	// of D⁻¹ but without the σ² scaling — see derivation in the REML adjustment).
	double log_det_H_full = 0;
	if (use_reml) {
		Eigen::VectorXd diagD = ldlt.vectorD();
		for (intptr_t k = 0; k < diagD.size(); k++) {
			// LDLT always produces a real D for PD H; clamp tiny positives for safety.
			log_det_H_full += std::log(std::max(diagD[k], 1e-300));
		}
	}

	// Final η = Xβ + Zu + offset
	Eigen::VectorXd eta = Xm * res.beta;
	add_offset(eta, off_ptr);
	for (intptr_t g = 0; g < G; g++)
	{
		auto &idx = *lay.group_indices[g];
		intptr_t qg = lay.q[g];
		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t base = lay.offset[g] + idx[i] * qg;
			for (intptr_t t = 0; t < qg; t++) {
				eta[i] += lay.Z(g, i, t) * res.u[base + t];
			}
		}
	}
	res.mu = eta; // identity link

	// Laplace nll
	double rss = (ym - res.mu).squaredNorm();
	double cond_nll = rss / (2.0 * sigma2) + 0.5 * n * std::log(2.0 * M_PI * sigma2);

	double prior_nll = 0;
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = lay.offset[g] + j * qg;
			double quad = 0;
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				for (intptr_t t2 = 0; t2 < qg; t2++) {
					quad += res.u[base + t1] * D_inv[g](t1, t2) * res.u[base + t2];
				}
			}
			prior_nll += quad / 2.0;
		}
		prior_nll += lay.J[g] * (0.5 * qg * std::log(2.0 * M_PI) + 0.5 * log_det_Dg[g]);
	}

	Eigen::VectorXd w_final = Eigen::VectorXd::Constant(n, inv_sigma2);
	double log_det_Huu = full_log_det_H(w_final, D_inv, lay, n);

	res.laplace_nll = cond_nll + prior_nll + 0.5 * log_det_Huu
	                  - 0.5 * J * std::log(2.0 * M_PI);

	// REML correction: add ½ log|XᵀV⁻¹X| to the ML profiled NLL.
	//
	// Derivation. The Schur identity on the Henderson matrix
	//    H = (1/σ²)·[[X'X, X'Z], [Z'X, Z'Z]] + diag(0, D⁻¹)
	// gives  log|H| = log|H_uu| + log|S|,  S = H_ββ − H_βu H_uu⁻¹ H_uβ.
	// With H_uu = (1/σ²)(Z'Z + σ²D⁻¹),
	//    S = (1/σ²)·X'[I − Z(Z'Z + σ²D⁻¹)⁻¹Z']X,
	// and since V⁻¹ = (1/σ²)·[I − Z(Z'Z + σ²D⁻¹)⁻¹Z'] (Woodbury, V = ZDZ' + σ²I),
	// the bracket is σ²V⁻¹ and the σ² factors cancel: S = XᵀV⁻¹X exactly.
	// Hence  log|XᵀV⁻¹X| = log|H| − log|H_uu|  (log_det_Huu is computed with
	// the same 1/σ² weights, so the two determinants are on the same scale).
	//
	// An earlier version added p·log(σ²) here, from taking S to be
	// (1/σ²)·XᵀV⁻¹X. That term depends on σ², so it biased the REML
	// estimates themselves (towards ML), not only the reported ℓ_R: on
	// sleepstudy, σ̂ = 25.416 instead of lme4's 25.592 and ℓ_R was low by
	// exactly (p/2)·log σ̂². It was found by the Export-to-R self-test
	// (test/statistics/export_r), which compares against glmmTMB(REML = TRUE).
	//
	// Conventional REML form (matches lme4): also subtract the constant
	// ½·p·log(2π) so that ℓ_R is a proper log-density on the (n−p)-dim
	// residual space.
	if (use_reml) {
		double log_det_XtVinvX = log_det_H_full - log_det_Huu;
		res.laplace_nll += 0.5 * log_det_XtVinvX
		                   - 0.5 * static_cast<double>(p) * std::log(2.0 * M_PI);
	}

	// Add -log p(β̂) for Bayesian posterior mode.
	if (priors && coef_names)
		res.laplace_nll += fixed_prior_nll(res.beta, *priors, *coef_names, p);

	return res;
}


// =====================================================================
// Gaussian outer objective with Cholesky parameterization
// =====================================================================
//
// θ = (chol_1, ..., chol_G, log σ)
// dim = Σ q_g(q_g+1)/2 + 1

// The optimiser's coordinates for β in the joint (β, θ) objective of the
// non-Gaussian Phase 2: β = A β̃ with X A the columns of X centred and
// divided by their SD (if X has a column of ones; otherwise only divided
// by their root mean square). X itself is not changed: this only makes
// the optimiser's coordinates independent of the units and of the zero of
// the predictors. Without it, an intercept and the coefficient of a
// predictor whose zero lies far from the data (x = 1e4 + 30 z) are almost
// collinear coordinates (condition number ~ (c/s)²), and L-BFGS stopped
// 0.05 log-likelihood units short with a finite-difference covariance
// that was wrong by orders of magnitude.
static Eigen::MatrixXd centred_beta_map(const Eigen::Map<Matrix<double>> &Xm)
{
	const intptr_t n = Xm.rows(), p = Xm.cols();
	Eigen::MatrixXd A = Eigen::MatrixXd::Identity(p, p);
	intptr_t icpt = -1;
	for (intptr_t j = 0; j < p && icpt < 0; j++)
		if ((Xm.col(j).array() == 1.0).all()) icpt = j;
	for (intptr_t j = 0; j < p; j++)
	{
		if (j == icpt) continue;
		const double m = (icpt >= 0) ? Xm.col(j).mean() : 0.0;
		const double sd = std::sqrt((Xm.col(j).array() - m).square().sum() / (double) std::max<intptr_t>(n, 1));
		if (!(std::isfinite(sd) && sd > 0.0)) continue;
		A(j, j) = 1.0 / sd;
		if (icpt >= 0) A(icpt, j) = -m / sd;
	}
	return A;
}

// =====================================================================
// Gaussian mixed model: the system in lme4's form, sparse
// =====================================================================
//
// The Gaussian joint mode and NLL (exact for this model) are computed in
// the form of Bates et al. (2015), with Λ the absolute factor and σ² not
// profiled: u = Λ v per level, Λ the lower Cholesky factor of D_g (lme4's
// Λ is relative to σ, D = σ²ΛΛ', and lme4 profiles σ out). The system is
//
//     [ X'X/σ²     X'ZΛ/σ²          ] [β]   [ X'y/σ²  ]
//     [ Λ'Z'X/σ²   Λ'Z'ZΛ/σ² + I    ] [v] = [ Λ'Z'y/σ² ]
//
// and the NLL is
//
//     ‖y − Xβ̂ − ZΛv̂‖²/(2σ²) + (n/2) log 2πσ² + ½ v̂'v̂ + ½ log|Λ'Z'ZΛ/σ² + I|,
//
// to which REML adds ½ log|X'V⁻¹X| − (p/2) log 2π. In this form the terms
// ½ log|D| + ½ log|Z'Z/σ² + D⁻¹| and u'D⁻¹u of the Henderson form are
// combined before they are computed (audit A3a-F3): D⁻¹ is never formed, and
// the matrix is well conditioned whatever D, including at the boundary.
// With priors (Bayesian mode finding) the fixed-effect prior is added to the
// β block and its right-hand side, as in solve_gaussian_henderson.
//
// How it is computed (audit A3a-F8). Everything that does not depend on the
// parameters, X'X, Z'X, Z'Z, X'y and Z'y (with the offset subtracted from y
// and X replaced by X A, below), is accumulated once per fit, when the
// GaussianSystem is built. Z'Z is stored by blocks: one q × q block per level
// of each grouping factor, and one block per pair of levels of two grouping
// factors that share observations. At each evaluation:
//
//   1. the v block K = Λ'Z'ZΛ/σ² + I is formed block by block from Z'Z and
//      factorised, K = P' L L' P (P a permutation);
//   2. RZX = L⁻¹ P Λ'Z'X/σ² and r = L⁻¹ P Λ'Z'y/σ² (lme4's RZX, up to a
//      factor 1/σ);
//   3. β is eliminated through the Schur complement of K, the p × p matrix
//      S = X'X/σ² − RZX'RZX = X'V⁻¹X (lme4's RX'RX, up to a factor 1/σ²),
//      and β̃ = S⁻¹ (X'y/σ² −
//      RZX'r); then v = P' L'⁻¹ (r − RZX β̃);
//   4. log|K| and log|S| come from the two factors; Var(β̂ | θ) = S⁻¹ (the β
//      block of the inverse of the whole system is the inverse of the Schur
//      complement of its v block): no inverse of a matrix of size J is formed;
//   5. the residuals y − Xβ̂ − ZΛv̂ are formed from the data (one pass over the
//      observations, O(n (p + Σ q_g)), the only per-observation work). The
//      residual sum of squares could be computed from the cross-products,
//      y'y − 2 b'rhs + b'Hb, but that is a difference of numbers of the size
//      of y'y, which loses all its digits when the residual variance is small
//      relative to the variance of y (audit A3a-F7); lme4 also computes it
//      from the residuals.
//
// The factorisation of K. K is sparse: for one grouping factor it is block
// diagonal, and two crossed factors couple only the pairs of levels that
// share observations. Its pattern does not change between evaluations, so
// the structure is analysed once, when the GaussianSystem is built. The
// grouping factor with the most random effects, g*, is eliminated first: its
// blocks are diagonal, and are factorised level by level. What remains, the
// random effects of the other grouping factors (J_R of them, usually the
// speakers when g* is the words), is coupled through g*: its Schur
// complement E − F F' (F = B L*'⁻¹, B the coupling blocks) is dense in
// general, and is formed and factorised as a dense matrix, with BLAS-3
// products when F is dense enough. This is the order a fill-reducing
// ordering would choose (minimum degree eliminates the level of the
// grouping factor with the most levels first), with dense arithmetic where
// the fill is dense. When the coupling of the other factors stays sparse
// after g* is eliminated, or when the dense remainder would be too large
// for memory, K is instead factorised by a sparse LDL' (Eigen's
// SimplicialLDLT) with an approximate minimum degree ordering, its symbolic
// analysis also done once per fit; the choice is made from the predicted
// cost of each (see the constructor). Both give the same numbers to
// rounding (the environment variable PHON_GAUSSIAN_FACTOR=sparse or =block
// forces one of them, for testing).
//
// Without priors, the system is solved for β̃ = A⁻¹β on the centred and
// scaled columns of X, X A (centred_beta_map), and carried back: β = A β̃,
// Var(β̂) = A S⁻¹ Aᵀ, log|X'V⁻¹X| = log|S| − 2 log|det A|. This is exact, and
// keeps the REML term accurate when a predictor's zero is far from its data.
//
// Accuracy. S is the difference of two matrices that are nearly equal when
// the residual variance is small relative to the random-effects variances:
// X'X/σ² and RZX'RZX are then both about (variance of the random effects /
// σ²) times larger than S, and S keeps about −log10(ε κ) correct digits, κ
// the largest ratio of a diagonal entry of X'X/σ² to the same entry of S
// (lme4 computes RX in the same way, with the same loss). `cancellation`,
// if given, receives ε κ, the relative accuracy of S, so that the fit can say
// when its fixed effects cannot be computed accurately; and an S that is not
// positive definite (all digits lost) is an invalid point.

// The choice of factorisation (see GaussianSystem's constructor): below
// GAUSS_DENSE_REMAINDER_SMALL effects the dense remainder is always cheap;
// above, the sparse LDL' is taken when its symbolic analysis predicts at
// least GAUSS_DENSE_SPEEDUP times fewer operations, or when the dense
// remainder would need more than GAUSS_DENSE_REMAINDER_BYTES.
static constexpr intptr_t GAUSS_DENSE_REMAINDER_SMALL = 1000;
static constexpr double GAUSS_DENSE_SPEEDUP = 5.0;
static constexpr double GAUSS_DENSE_REMAINDER_BYTES = 2e9;

// In-place lower Cholesky factor of a small SPD block (column-major q × q;
// the lower part is read and overwritten). False if it is not PD.
static bool small_cholesky(double *a, intptr_t q)
{
	for (intptr_t j = 0; j < q; j++)
	{
		double d = a[j + j * q];
		for (intptr_t k = 0; k < j; k++) d -= a[j + k * q] * a[j + k * q];
		if (!(d > 0.0 && std::isfinite(d))) return false;
		d = std::sqrt(d);
		a[j + j * q] = d;
		for (intptr_t i = j + 1; i < q; i++)
		{
			double s = a[i + j * q];
			for (intptr_t k = 0; k < j; k++) s -= a[i + k * q] * a[j + k * q];
			a[i + j * q] = s / d;
		}
	}
	return true;
}

// x ← L⁻¹ x, for a small lower factor l (column-major q × q) and a vector x
// of stride inc.
static void small_lsolve(const double *l, intptr_t q, double *x, intptr_t inc)
{
	for (intptr_t i = 0; i < q; i++)
	{
		double s = x[i * inc];
		for (intptr_t k = 0; k < i; k++) s -= l[i + k * q] * x[k * inc];
		x[i * inc] = s / l[i + i * q];
	}
}

// x ← L'⁻¹ x.
static void small_ltsolve(const double *l, intptr_t q, double *x, intptr_t inc)
{
	for (intptr_t i = q - 1; i >= 0; i--)
	{
		double s = x[i * inc];
		for (intptr_t k = i + 1; k < q; k++) s -= l[k + i * q] * x[k * inc];
		x[i * inc] = s / l[i + i * q];
	}
}

// out = s · La' B Lb (qa × qb, column-major with leading dimension ld_out),
// for lower triangular La (qa × qa), Lb (qb × qb) and B (qa × qb, column-major).
// tmp: qa × qb scratch.
static void lambda_sandwich(const double *La, intptr_t qa, const double *B, const double *Lb, intptr_t qb,
                            double s, double *out, intptr_t ld_out, double *tmp)
{
	for (intptr_t c = 0; c < qb; c++)
		for (intptr_t r = 0; r < qa; r++)
		{
			double acc = 0.0;
			for (intptr_t k = c; k < qb; k++) acc += B[r + k * qa] * Lb[k + c * qb];
			tmp[r + c * qa] = acc;
		}
	for (intptr_t c = 0; c < qb; c++)
		for (intptr_t r = 0; r < qa; r++)
		{
			double acc = 0.0;
			for (intptr_t k = r; k < qa; k++) acc += La[k + r * qa] * tmp[k + c * qa];
			out[r + c * ld_out] = s * acc;
		}
}

// The working columns of one random-effects term (re_T in mixed_model(),
// where the reason is given): in a term with an intercept (q ≥ 2, first
// column all 1), every other column centred at its mean and scaled to unit
// RMS, the intercept then standing at the mean of the slopes; in a term
// without, every column scaled to unit RMS. A constant column is left as it
// is. u = T ũ. Shared by the fit and by conditional prediction, which must
// work in the same coordinates (Satterthwaite's df, audit A7-F6).
static void working_columns(const std::vector<double> &Z, intptr_t n, intptr_t q, Eigen::MatrixXd &T,
                            std::vector<double> &z_fit, bool &centred)
{
	T = Eigen::MatrixXd::Identity(q, q);
	centred = false;
	bool icpt = q >= 2;
	for (intptr_t i = 0; i < n && icpt; i++) icpt = (Z[i * q] == 1.0);
	z_fit = Z;
	for (intptr_t t = icpt ? 1 : 0; t < q; t++)
	{
		double m = 0.0;
		if (icpt)
		{
			for (intptr_t i = 0; i < n; i++) m += Z[i * q + t];
			m /= (double) n;
		}
		double ss = 0.0;
		for (intptr_t i = 0; i < n; i++) ss += (Z[i * q + t] - m) * (Z[i * q + t] - m);
		const double sd = std::sqrt(ss / (double) n);
		if (!(std::isfinite(sd) && sd > 0.0)) continue;   // a constant column: left as it is
		for (intptr_t i = 0; i < n; i++) z_fit[i * q + t] = (Z[i * q + t] - m) / sd;
		T(t, t) = 1.0 / sd;
		if (icpt && m != 0.0)
		{
			T(0, t) = -m / sd;
			centred = true;
		}
	}
}

class GaussianSystem
{
public:
	GaussianSystem(const Eigen::Map<Matrix<double>> &Xm, const Eigen::Map<ColVector<double>> &ym,
	               const GroupLayout &layout, intptr_t n_obs, intptr_t n_fixed, const Eigen::VectorXd *off,
	               bool scale_beta);

	// The mode, the NLL and, if asked for, Var(β̂ | θ) and the relative
	// accuracy of S (see above) at Λ (one lower factor per group) and σ².
	ProfiledResult solve(const std::vector<Eigen::MatrixXd> &L, double sigma2,
	                     const PriorSpec *priors = nullptr, const Array<String> *coef_names = nullptr,
	                     bool use_reml = false, Eigen::MatrixXd *vcov_beta = nullptr,
	                     double *cancellation = nullptr);

	// Prediction-error variances of conditional predictions (audit A7-F6),
	// by solves with the factor of the system at Λ and σ², without forming
	// its inverse. Column i of Xr (p × m) is the parametric row x_i of a
	// prediction, column i of Cz (J × m, in the natural order of the random
	// effects) is Λ'z_i, z_i its random-effects row (zero for the groups
	// that do not enter it). With H the system above (in (β, v), u = Λv) and
	// c_i = [x_i; Λ'z_i], the variance is c_i' H⁻¹ c_i, computed through the
	// Schur complement of the v block: with w = L⁻¹ P Λ'z_i and RZX as in
	// solve(),
	//     c_i' H⁻¹ c_i = m_i' S⁻¹ m_i + w'w,   m_i = x_i − RZX' w
	// (in the coordinates β̃ of the system, x̃ = A'x). If V is given (p × p,
	// in the user's coordinates of β), it replaces S⁻¹ (see
	// conditional_prediction_variance). False if the system cannot be
	// factorised there.
	bool prediction_error(const std::vector<Eigen::MatrixXd> &L, double sigma2, const Eigen::MatrixXd &Xr,
	                      const Eigen::MatrixXd &Cz, const Eigen::MatrixXd *V, Eigen::VectorXd &pev);

private:
	// The blocks of Z'Z between the levels of two grouping factors g1 < g2
	// that share observations: for pair k, levels j1[k] and j2[k], and the
	// q2 × q1 block Σ z^(g2) z^(g1)' at B[k q1 q2].
	struct CrossSet
	{
		intptr_t g1, g2;
		std::vector<intptr_t> j1, j2;
		std::vector<double> B;
	};
	// A block of F: a level of the other grouping factor g (R-local rows r0
	// to r0 + qg) coupled to a level of g*, through pair `pair` of `set`.
	struct Link
	{
		intptr_t r0, qg, g, set, pair;
		bool gs_first;   // g* is the set's g1 (B is qg × q*), else its g2 (B is q* × qg)
	};

	const Eigen::Map<Matrix<double>> &Xm;
	GroupLayout lay;
	const Eigen::VectorXd *off_ptr;
	intptr_t n, p, G, J, qmax = 1;
	Eigen::VectorXd y_work;            // y − offset
	Eigen::MatrixXd A;                 // β = A β̃
	double log_det_A = 0.0;
	Eigen::MatrixXd XtX;               // (X A)'(X A)
	Eigen::VectorXd Xty;               // (X A)' y_work
	Eigen::MatrixXd ZtXy;              // J × (p + 1): Z'[X A, y_work]
	std::vector<std::vector<double>> diagB;   // per group: J_g blocks q × q of Z'Z
	std::vector<CrossSet> cross;
	std::vector<intptr_t> pos;         // natural index of v → its row in the factor's order

	bool block = true;
	// Block elimination of g* (see above).
	intptr_t gs = 0, nls = 0, qs = 1, Js = 0, JR = 0;
	std::vector<intptr_t> roff;        // R-local offset of each group (unused for g*)
	std::vector<std::vector<Link>> links;     // per level of g*, by increasing r0
	std::vector<intptr_t> frow;        // per level of g*: first row of its F block (nls + 1 entries)
	std::vector<intptr_t> frow_r;      // R-local row of every row of F
	std::vector<double> ld;            // factors of the blocks of g* (nls × qs²)
	std::vector<double> fval;          // the F blocks: level j at frow[j] qs, (rows × qs), column-major
	bool dense_F = false;
	Eigen::MatrixXd Fd;                // F as a dense J_R × J* matrix (dense_F)
	Eigen::MatrixXd SR;                // E − F F', overwritten by its lower factor
	// Sparse LDL' of the whole of K.
	Eigen::SparseMatrix<double> Hs;
	std::vector<std::vector<intptr_t>> diag_at;   // per group: J_g × q² positions in Hs (−1 above the diagonal)
	std::vector<std::vector<intptr_t>> cross_at;  // per cross set: the position of every value of B
	std::unique_ptr<Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower>> sldlt;
	Eigen::VectorXd d_isqrt;

	void setup_block();
	void setup_sparse();
	bool factor(const std::vector<Eigen::MatrixXd> &L, double inv_s2, double &log_det);
	void forward(Eigen::MatrixXd &M) const;    // M ← L⁻¹ M  (M in the factor's order)
	void backward(Eigen::MatrixXd &M) const;   // M ← L'⁻¹ M
};

GaussianSystem::GaussianSystem(const Eigen::Map<Matrix<double>> &Xm_, const Eigen::Map<ColVector<double>> &ym,
                               const GroupLayout &layout, intptr_t n_obs, intptr_t n_fixed,
                               const Eigen::VectorXd *off, bool scale_beta)
	: Xm(Xm_), lay(layout), off_ptr(off), n(n_obs), p(n_fixed), G(layout.G), J(layout.J_total)
{
	y_work = ym;
	if (off_ptr) y_work -= *off_ptr;
	A = scale_beta ? centred_beta_map(Xm) : Eigen::MatrixXd::Identity(p, p);
	for (intptr_t j = 0; j < p; j++) log_det_A += std::log(std::abs(A(j, j)));   // A is triangular
	const Eigen::MatrixXd Xt = Xm * A;
	XtX = Xt.transpose() * Xt;
	Xty = Xt.transpose() * y_work;
	for (intptr_t g = 0; g < G; g++) qmax = std::max(qmax, lay.q[g]);

	ZtXy = Eigen::MatrixXd::Zero(J, p + 1);
	diagB.resize(G);
	for (intptr_t g = 0; g < G; g++) diagB[g].assign((size_t) (lay.J[g] * lay.q[g] * lay.q[g]), 0.0);
	std::vector<std::unordered_map<int64_t, intptr_t>> pair_index;
	for (intptr_t g1 = 0; g1 < G; g1++)
		for (intptr_t g2 = g1 + 1; g2 < G; g2++)
		{
			CrossSet cs;
			cs.g1 = g1;
			cs.g2 = g2;
			cross.push_back(std::move(cs));
			pair_index.emplace_back();
			pair_index.back().reserve((size_t) std::min<intptr_t>(n, lay.J[g1] * lay.J[g2]));
		}

	std::vector<intptr_t> lvl(G);
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			lvl[g] = (*lay.group_indices[g])[i];
			const intptr_t base = lay.offset[g] + lvl[g] * q;
			const double *z = lay.Z_data[g] + i * q;
			for (intptr_t t = 0; t < q; t++)
			{
				for (intptr_t c = 0; c < p; c++) ZtXy(base + t, c) += z[t] * Xt(i, c);
				ZtXy(base + t, p) += z[t] * y_work[i];
			}
			double *b = diagB[g].data() + lvl[g] * q * q;
			for (intptr_t c = 0; c < q; c++)
				for (intptr_t r = 0; r < q; r++) b[r + c * q] += z[r] * z[c];
		}
		intptr_t s = 0;
		for (intptr_t g1 = 0; g1 < G; g1++)
			for (intptr_t g2 = g1 + 1; g2 < G; g2++, s++)
			{
				CrossSet &cs = cross[s];
				const intptr_t q1 = lay.q[g1], q2 = lay.q[g2];
				const int64_t key = (int64_t) lvl[g1] * (int64_t) lay.J[g2] + (int64_t) lvl[g2];
				auto it = pair_index[s].find(key);
				intptr_t k;
				if (it == pair_index[s].end())
				{
					k = (intptr_t) cs.j1.size();
					pair_index[s].emplace(key, k);
					cs.j1.push_back(lvl[g1]);
					cs.j2.push_back(lvl[g2]);
					cs.B.resize(cs.B.size() + (size_t) (q1 * q2), 0.0);
				}
				else
				{
					k = it->second;
				}
				const double *z1 = lay.Z_data[g1] + i * q1, *z2 = lay.Z_data[g2] + i * q2;
				double *b = cs.B.data() + k * q1 * q2;
				for (intptr_t c = 0; c < q1; c++)
					for (intptr_t r = 0; r < q2; r++) b[r + c * q2] += z2[r] * z1[c];
			}
	}

	// g*: the grouping factor with the most random effects.
	for (intptr_t g = 1; g < G; g++)
		if (lay.J[g] * lay.q[g] > lay.J[gs] * lay.q[gs]) gs = g;
	if (G > 0)
	{
		nls = lay.J[gs];
		qs = lay.q[gs];
		Js = nls * qs;
	}
	JR = J - Js;

	// Which factorisation (see above). The dense remainder costs about
	// J_R³/3 operations per evaluation plus the updates by the blocks of F,
	// and J_R² doubles of memory; the sparse LDL' costs Σ c_j² operations,
	// c_j the number of entries of column j of its factor, which the
	// symbolic analysis gives before anything is computed. Dense arithmetic
	// runs several times faster than the simplicial factorisation (16 against
	// 2.4 Gflop/s on 5,000 words crossed at random with 4,500 listeners, whose
	// sparse factor fills in to 8.7 million entries, almost the dense
	// triangle: 1.9 s against 12.8 s per evaluation), so the sparse path is
	// taken only when it needs at least GAUSS_DENSE_SPEEDUP times fewer
	// operations (a remainder whose coupling stays sparse after g* is
	// eliminated), or when the dense remainder would exceed
	// GAUSS_DENSE_REMAINDER_BYTES of memory.
	static const std::string forced = [] {
		const char *e = std::getenv("PHON_GAUSSIAN_FACTOR");
		return std::string(e ? e : "");
	}();
	block = true;
	if (G > 0 && forced == "sparse")
	{
		block = false;
	}
	else if (G > 0 && forced != "block" && JR > GAUSS_DENSE_REMAINDER_SMALL)
	{
		const double bytes = 8.0 * double(JR) * double(JR);
		setup_sparse();
		const auto &Lm = sldlt->matrixL().nestedExpression();
		double sparse_ops = 0.0;
		bool have_counts = (Lm.outerSize() == J && Lm.outerIndexPtr()[J] > 0);
		for (intptr_t j = 0; have_counts && j < J; j++)
		{
			const double c = double(Lm.outerIndexPtr()[j + 1] - Lm.outerIndexPtr()[j]);
			sparse_ops += c * c;
		}
		// The updates by F: per level of g*, rows² × q* (an upper bound when
		// F is dense, where they are a BLAS-3 product).
		double f_ops = 0.0;
		std::vector<intptr_t> rows_per_level((size_t) nls, 0);
		for (const CrossSet &cs : cross)
		{
			if (cs.g1 != gs && cs.g2 != gs) continue;
			const bool first = (cs.g1 == gs);
			const intptr_t qg = lay.q[first ? cs.g2 : cs.g1];
			for (size_t k = 0; k < cs.j1.size(); k++) rows_per_level[(size_t) (first ? cs.j1[k] : cs.j2[k])] += qg;
		}
		for (intptr_t r : rows_per_level) f_ops += double(r) * double(r) * double(qs);
		const double block_ops = double(JR) * double(JR) * double(JR) / 3.0 + f_ops;
		const bool fits = bytes <= GAUSS_DENSE_REMAINDER_BYTES;
		block = fits && !(have_counts && GAUSS_DENSE_SPEEDUP * sparse_ops < block_ops);
		if (block)
		{
			// Release what the sparse analysis allocated.
			sldlt.reset();
			Hs = Eigen::SparseMatrix<double>();
			diag_at.clear();
			cross_at.clear();
		}
		else
		{
			return;   // setup_sparse() has been done
		}
	}
	if (block) setup_block();
	else setup_sparse();
}

void GaussianSystem::setup_block()
{
	pos.resize(J);
	roff.assign(G, -1);
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t size = lay.J[g] * lay.q[g];
		if (g == gs)
		{
			for (intptr_t k = 0; k < size; k++) pos[lay.offset[g] + k] = k;
		}
		else
		{
			roff[g] = lay.offset[g] - (g > gs ? Js : 0);
			for (intptr_t k = 0; k < size; k++) pos[lay.offset[g] + k] = Js + roff[g] + k;
		}
	}
	ld.assign((size_t) (nls * qs * qs), 0.0);
	if (JR == 0) return;

	links.assign(nls, {});
	for (intptr_t s = 0; s < (intptr_t) cross.size(); s++)
	{
		const CrossSet &cs = cross[s];
		if (cs.g1 != gs && cs.g2 != gs) continue;
		const bool first = (cs.g1 == gs);
		const intptr_t g = first ? cs.g2 : cs.g1;
		for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
		{
			const intptr_t js = first ? cs.j1[k] : cs.j2[k];
			const intptr_t j = first ? cs.j2[k] : cs.j1[k];
			links[js].push_back(Link{roff[g] + j * lay.q[g], lay.q[g], g, s, k, first});
		}
	}
	frow.assign(nls + 1, 0);
	for (intptr_t j = 0; j < nls; j++)
	{
		std::sort(links[j].begin(), links[j].end(), [](const Link &a, const Link &b) { return a.r0 < b.r0; });
		intptr_t rows = 0;
		for (const Link &lk : links[j]) rows += lk.qg;
		frow[j + 1] = frow[j] + rows;
	}
	frow_r.resize(frow[nls]);
	for (intptr_t j = 0; j < nls; j++)
	{
		intptr_t r = frow[j];
		for (const Link &lk : links[j])
			for (intptr_t t = 0; t < lk.qg; t++) frow_r[r++] = lk.r0 + t;
	}
	fval.assign((size_t) (frow[nls] * qs), 0.0);
	// F densely when it is dense enough for BLAS-3 products to pay (crossed
	// designs in which most levels of the two factors meet) and small enough.
	const double nnz = double(frow[nls]) * double(qs), full = double(JR) * double(Js);
	dense_F = (nnz >= 0.05 * full) && (full <= 2e7);
	if (dense_F) Fd.resize(JR, Js);
	SR.resize(JR, JR);
}

void GaussianSystem::setup_sparse()
{
	std::vector<Eigen::Triplet<double>> trip;
	size_t cap = 0;
	for (intptr_t g = 0; g < G; g++) cap += (size_t) (lay.J[g] * lay.q[g] * (lay.q[g] + 1) / 2);
	for (const CrossSet &cs : cross) cap += cs.B.size();
	trip.reserve(cap);
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = lay.offset[g] + j * q;
			for (intptr_t c = 0; c < q; c++)
				for (intptr_t r = c; r < q; r++) trip.emplace_back(base + r, base + c, r == c ? 1.0 : 0.0);
		}
	}
	for (const CrossSet &cs : cross)
	{
		const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
		for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
		{
			const intptr_t b1 = lay.offset[cs.g1] + cs.j1[k] * q1, b2 = lay.offset[cs.g2] + cs.j2[k] * q2;
			for (intptr_t c = 0; c < q1; c++)
				for (intptr_t r = 0; r < q2; r++) trip.emplace_back(b2 + r, b1 + c, 0.0);
		}
	}
	Hs.resize(J, J);
	Hs.setFromTriplets(trip.begin(), trip.end());
	Hs.makeCompressed();
	auto at = [&](intptr_t r, intptr_t c) -> intptr_t {
		const int *beg = Hs.innerIndexPtr() + Hs.outerIndexPtr()[c];
		const int *end = Hs.innerIndexPtr() + Hs.outerIndexPtr()[c + 1];
		const int *it = std::lower_bound(beg, end, (int) r);
		return (intptr_t) (it - Hs.innerIndexPtr());
	};
	diag_at.resize(G);
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		diag_at[g].assign((size_t) (lay.J[g] * q * q), -1);
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = lay.offset[g] + j * q;
			for (intptr_t c = 0; c < q; c++)
				for (intptr_t r = c; r < q; r++) diag_at[g][j * q * q + r + c * q] = at(base + r, base + c);
		}
	}
	cross_at.resize(cross.size());
	for (size_t s = 0; s < cross.size(); s++)
	{
		const CrossSet &cs = cross[s];
		const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
		cross_at[s].resize(cs.B.size());
		for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
		{
			const intptr_t b1 = lay.offset[cs.g1] + cs.j1[k] * q1, b2 = lay.offset[cs.g2] + cs.j2[k] * q2;
			for (intptr_t c = 0; c < q1; c++)
				for (intptr_t r = 0; r < q2; r++) cross_at[s][k * q1 * q2 + r + c * q2] = at(b2 + r, b1 + c);
		}
	}
	sldlt = std::make_unique<Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower>>();
	sldlt->analyzePattern(Hs);
	pos.resize(J);
	const auto &P = sldlt->permutationP();
	for (intptr_t i = 0; i < J; i++) pos[i] = (P.size() == J) ? (intptr_t) P.indices()[i] : i;
}

bool GaussianSystem::factor(const std::vector<Eigen::MatrixXd> &L, double inv_s2, double &log_det)
{
	log_det = 0.0;
	std::vector<double> tmp((size_t) (qmax * qmax)), blk((size_t) (qmax * qmax));
	if (!block)
	{
		double *vals = Hs.valuePtr();
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				lambda_sandwich(L[g].data(), q, diagB[g].data() + j * q * q, L[g].data(), q, inv_s2, blk.data(), q,
				                tmp.data());
				for (intptr_t c = 0; c < q; c++)
				{
					blk[c + c * q] += 1.0;
					for (intptr_t r = c; r < q; r++) vals[diag_at[g][j * q * q + r + c * q]] = blk[r + c * q];
				}
			}
		}
		for (size_t s = 0; s < cross.size(); s++)
		{
			const CrossSet &cs = cross[s];
			const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
			for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
			{
				lambda_sandwich(L[cs.g2].data(), q2, cs.B.data() + k * q1 * q2, L[cs.g1].data(), q1, inv_s2,
				                blk.data(), q2, tmp.data());
				for (intptr_t m = 0; m < q1 * q2; m++) vals[cross_at[s][k * q1 * q2 + m]] = blk[m];
			}
		}
		sldlt->factorize(Hs);
		if (sldlt->info() != Eigen::Success) return false;
		const Eigen::VectorXd &D = sldlt->vectorD();
		d_isqrt.resize(J);
		for (intptr_t k = 0; k < J; k++)
		{
			if (!(D[k] > 0.0 && std::isfinite(D[k]))) return false;
			log_det += std::log(D[k]);
			d_isqrt[k] = 1.0 / std::sqrt(D[k]);
		}
		return true;
	}

	// The blocks of g*.
	const double *Ls = (G > 0) ? L[gs].data() : nullptr;
	for (intptr_t j = 0; j < nls; j++)
	{
		double *a = ld.data() + j * qs * qs;
		lambda_sandwich(Ls, qs, diagB[gs].data() + j * qs * qs, Ls, qs, inv_s2, a, qs, tmp.data());
		for (intptr_t t = 0; t < qs; t++) a[t + t * qs] += 1.0;
		if (!small_cholesky(a, qs)) return false;
		for (intptr_t t = 0; t < qs; t++) log_det += 2.0 * std::log(a[t + t * qs]);
	}
	if (JR == 0) return true;

	// F = B L*'⁻¹, level by level of g*.
	for (intptr_t j = 0; j < nls; j++)
	{
		const intptr_t nrow = frow[j + 1] - frow[j];
		if (nrow == 0) continue;
		double *Fj = fval.data() + frow[j] * qs;
		intptr_t r = 0;
		for (const Link &lk : links[j])
		{
			const CrossSet &cs = cross[lk.set];
			const double *B = cs.B.data() + lk.pair * lay.q[cs.g1] * lay.q[cs.g2];
			if (lk.gs_first)
			{
				lambda_sandwich(L[lk.g].data(), lk.qg, B, Ls, qs, inv_s2, Fj + r, nrow, tmp.data());
			}
			else
			{
				lambda_sandwich(Ls, qs, B, L[lk.g].data(), lk.qg, inv_s2, blk.data(), qs, tmp.data());
				for (intptr_t c = 0; c < qs; c++)
					for (intptr_t rr = 0; rr < lk.qg; rr++) Fj[r + rr + c * nrow] = blk[c + rr * qs];
			}
			r += lk.qg;
		}
		const double *lj = ld.data() + j * qs * qs;
		for (intptr_t rr = 0; rr < nrow; rr++) small_lsolve(lj, qs, Fj + rr, nrow);
	}

	// E: the blocks of the other grouping factors (lower triangle).
	SR.setZero();
	for (intptr_t g = 0; g < G; g++)
	{
		if (g == gs) continue;
		const intptr_t q = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t r0 = roff[g] + j * q;
			lambda_sandwich(L[g].data(), q, diagB[g].data() + j * q * q, L[g].data(), q, inv_s2, &SR(r0, r0), JR,
			                tmp.data());
			for (intptr_t t = 0; t < q; t++) SR(r0 + t, r0 + t) += 1.0;
		}
	}
	for (const CrossSet &cs : cross)
	{
		if (cs.g1 == gs || cs.g2 == gs) continue;
		const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
		for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
		{
			const intptr_t r2 = roff[cs.g2] + cs.j2[k] * q2, r1 = roff[cs.g1] + cs.j1[k] * q1;   // r2 > r1
			lambda_sandwich(L[cs.g2].data(), q2, cs.B.data() + k * q1 * q2, L[cs.g1].data(), q1, inv_s2,
			                &SR(r2, r1), JR, tmp.data());
		}
	}

	// E − F F'.
	if (dense_F)
	{
		Fd.setZero();
		for (intptr_t j = 0; j < nls; j++)
		{
			const intptr_t nrow = frow[j + 1] - frow[j];
			const double *Fj = fval.data() + frow[j] * qs;
			for (intptr_t c = 0; c < qs; c++)
				for (intptr_t rr = 0; rr < nrow; rr++) Fd(frow_r[frow[j] + rr], j * qs + c) = Fj[rr + c * nrow];
		}
		SR.selfadjointView<Eigen::Lower>().rankUpdate(Fd, -1.0);
	}
	else
	{
		for (intptr_t j = 0; j < nls; j++)
		{
			const intptr_t nrow = frow[j + 1] - frow[j];
			const double *Fj = fval.data() + frow[j] * qs;
			const intptr_t *rows = frow_r.data() + frow[j];
			for (intptr_t a = 0; a < nrow; a++)
				for (intptr_t b = 0; b <= a; b++)
				{
					double acc = 0.0;
					for (intptr_t c = 0; c < qs; c++) acc += Fj[a + c * nrow] * Fj[b + c * nrow];
					SR(rows[a], rows[b]) -= acc;
				}
		}
	}

	Eigen::LLT<Eigen::Ref<Eigen::MatrixXd>, Eigen::Lower> llt(SR);
	if (llt.info() != Eigen::Success) return false;
	for (intptr_t k = 0; k < JR; k++)
	{
		const double d = SR(k, k);
		if (!(d > 0.0 && std::isfinite(d))) return false;
		log_det += 2.0 * std::log(d);
	}
	return true;
}

void GaussianSystem::forward(Eigen::MatrixXd &M) const
{
	const intptr_t k = M.cols();
	if (!block)
	{
		sldlt->matrixL().solveInPlace(M);
		M.array().colwise() *= d_isqrt.array();
		return;
	}
	for (intptr_t j = 0; j < nls; j++)
		for (intptr_t c = 0; c < k; c++) small_lsolve(ld.data() + j * qs * qs, qs, &M(j * qs, c), 1);
	if (JR == 0) return;
	auto MR = M.bottomRows(JR);
	if (dense_F)
	{
		MR.noalias() -= Fd * M.topRows(Js);
	}
	else
	{
		for (intptr_t j = 0; j < nls; j++)
		{
			const intptr_t nrow = frow[j + 1] - frow[j];
			const double *Fj = fval.data() + frow[j] * qs;
			const intptr_t *rows = frow_r.data() + frow[j];
			for (intptr_t c = 0; c < k; c++)
				for (intptr_t rr = 0; rr < nrow; rr++)
				{
					double acc = 0.0;
					for (intptr_t t = 0; t < qs; t++) acc += Fj[rr + t * nrow] * M(j * qs + t, c);
					MR(rows[rr], c) -= acc;
				}
		}
	}
	SR.triangularView<Eigen::Lower>().solveInPlace(MR);
}

void GaussianSystem::backward(Eigen::MatrixXd &M) const
{
	const intptr_t k = M.cols();
	if (!block)
	{
		M.array().colwise() *= d_isqrt.array();
		sldlt->matrixU().solveInPlace(M);
		return;
	}
	if (JR > 0)
	{
		auto MR = M.bottomRows(JR);
		SR.triangularView<Eigen::Lower>().transpose().solveInPlace(MR);
		if (dense_F)
		{
			M.topRows(Js).noalias() -= Fd.transpose() * MR;
		}
		else
		{
			for (intptr_t j = 0; j < nls; j++)
			{
				const intptr_t nrow = frow[j + 1] - frow[j];
				const double *Fj = fval.data() + frow[j] * qs;
				const intptr_t *rows = frow_r.data() + frow[j];
				for (intptr_t c = 0; c < k; c++)
					for (intptr_t t = 0; t < qs; t++)
					{
						double acc = 0.0;
						for (intptr_t rr = 0; rr < nrow; rr++) acc += Fj[rr + t * nrow] * MR(rows[rr], c);
						M(j * qs + t, c) -= acc;
					}
			}
		}
	}
	for (intptr_t j = 0; j < nls; j++)
		for (intptr_t c = 0; c < k; c++) small_ltsolve(ld.data() + j * qs * qs, qs, &M(j * qs, c), 1);
}

ProfiledResult GaussianSystem::solve(const std::vector<Eigen::MatrixXd> &L, double sigma2,
                                     const PriorSpec *priors, const Array<String> *coef_names,
                                     bool use_reml, Eigen::MatrixXd *vcov_beta, double *cancellation)
{
	ProfiledResult res;
	const double nan = std::numeric_limits<double>::quiet_NaN();
	auto fail = [&]() {
		res.beta = Eigen::VectorXd::Constant(p, nan);
		res.u = Eigen::VectorXd::Constant(J, nan);
		res.mu = Eigen::VectorXd::Constant(n, nan);
		res.laplace_nll = std::numeric_limits<double>::infinity();
		if (vcov_beta) *vcov_beta = Eigen::MatrixXd::Constant(p, p, nan);
		if (cancellation) *cancellation = std::numeric_limits<double>::infinity();
		return res;
	};
	const double inv_s2 = 1.0 / sigma2;
	if (!(std::isfinite(inv_s2) && inv_s2 > 0.0)) return fail();
	for (intptr_t g = 0; g < G; g++)
		if (!L[g].allFinite()) return fail();

	double log_det_vv = 0.0;
	if (!factor(L, inv_s2, log_det_vv)) return fail();

	// [Λ'Z'X A, Λ'Z'y]/σ² in the factor's order, then RZX and r.
	Eigen::MatrixXd M(J, p + 1);
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		const double *Lg = L[g].data();
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = lay.offset[g] + j * q;
			for (intptr_t t = 0; t < q; t++)
			{
				const intptr_t row = pos[base + t];
				for (intptr_t c = 0; c <= p; c++)
				{
					double acc = 0.0;
					for (intptr_t r = t; r < q; r++) acc += Lg[r + t * q] * ZtXy(base + r, c);
					M(row, c) = inv_s2 * acc;
				}
			}
		}
	}
	forward(M);

	Eigen::MatrixXd S = inv_s2 * XtX;
	S.noalias() -= M.leftCols(p).transpose() * M.leftCols(p);
	Eigen::VectorXd rb = inv_s2 * Xty;
	rb.noalias() -= M.leftCols(p).transpose() * M.col(p);
	if (cancellation)
	{
		double kappa = 1.0;
		for (intptr_t j = 0; j < p; j++)
			kappa = (S(j, j) > 0.0) ? std::max(kappa, inv_s2 * XtX(j, j) / S(j, j))
			                        : std::numeric_limits<double>::infinity();
		*cancellation = std::numeric_limits<double>::epsilon() * kappa;
	}
	if (priors && coef_names) add_fixed_prior_to_henderson(S, rb, *priors, *coef_names, p);

	// S = X'V⁻¹X is positive definite: if its factor fails, all its digits
	// were lost (see above), and the point cannot be evaluated.
	Eigen::LLT<Eigen::MatrixXd> llt_s(S);
	if (llt_s.info() != Eigen::Success) return fail();
	double log_det_s = 0.0;
	for (intptr_t j = 0; j < p; j++) log_det_s += 2.0 * std::log(llt_s.matrixLLT()(j, j));
	const Eigen::VectorXd bt = llt_s.solve(rb);
	res.beta = A * bt;
	if (vcov_beta) *vcov_beta = A * llt_s.solve(Eigen::MatrixXd::Identity(p, p)) * A.transpose();

	Eigen::MatrixXd vv = M.col(p);
	vv.noalias() -= M.leftCols(p) * bt;
	backward(vv);

	// u = Λ v, level by level; v'v.
	res.u.resize(J);
	double vtv = 0.0;
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = lay.offset[g] + j * q;
			for (intptr_t r = 0; r < q; r++)
			{
				double acc = 0.0;
				for (intptr_t c = 0; c <= r; c++) acc += L[g](r, c) * vv(pos[base + c], 0);
				res.u[base + r] = acc;
			}
			for (intptr_t t = 0; t < q; t++) vtv += vv(pos[base + t], 0) * vv(pos[base + t], 0);
		}
	}

	// The fitted values without the offset, and the residuals y − offset − fit.
	Eigen::VectorXd fit = Xm * res.beta;
	for (intptr_t g = 0; g < G; g++)
	{
		const auto &idx = *lay.group_indices[g];
		const intptr_t q = lay.q[g];
		const double *Z = lay.Z_data[g];
		for (intptr_t i = 0; i < n; i++)
		{
			const intptr_t base = lay.offset[g] + idx[i] * q;
			for (intptr_t t = 0; t < q; t++) fit[i] += Z[i * q + t] * res.u[base + t];
		}
	}
	const double rss = (y_work - fit).squaredNorm();
	add_offset(fit, off_ptr);
	res.mu = std::move(fit);   // identity link

	const double cond_nll = rss / (2.0 * sigma2) + 0.5 * n * std::log(2.0 * M_PI * sigma2);
	// The Gaussian constants of the u prior and of the Laplace term cancel
	// (J/2 log 2π each).
	res.laplace_nll = cond_nll + 0.5 * vtv + 0.5 * log_det_vv;
	if (use_reml) res.laplace_nll += 0.5 * log_det_s - log_det_A - 0.5 * double(p) * std::log(2.0 * M_PI);
	if (priors && coef_names) res.laplace_nll += fixed_prior_nll(res.beta, *priors, *coef_names, p);
	if (!std::isfinite(res.laplace_nll)) res.laplace_nll = std::numeric_limits<double>::infinity();
	return res;
}

bool GaussianSystem::prediction_error(const std::vector<Eigen::MatrixXd> &L, double sigma2, const Eigen::MatrixXd &Xr,
                                      const Eigen::MatrixXd &Cz, const Eigen::MatrixXd *V, Eigen::VectorXd &pev)
{
	const double inv_s2 = 1.0 / sigma2;
	if (!(std::isfinite(inv_s2) && inv_s2 > 0.0)) return false;
	for (intptr_t g = 0; g < G; g++)
		if (!L[g].allFinite()) return false;
	double log_det_vv = 0.0;
	if (!factor(L, inv_s2, log_det_vv)) return false;

	// RZX = L⁻¹ P Λ'Z'X A/σ², as in solve().
	Eigen::MatrixXd M(J, p);
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		const double *Lg = L[g].data();
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = lay.offset[g] + j * q;
			for (intptr_t t = 0; t < q; t++)
			{
				const intptr_t row = pos[base + t];
				for (intptr_t c = 0; c < p; c++)
				{
					double acc = 0.0;
					for (intptr_t r = t; r < q; r++) acc += Lg[r + t * q] * ZtXy(base + r, c);
					M(row, c) = inv_s2 * acc;
				}
			}
		}
	}
	forward(M);

	const intptr_t m = Xr.cols();
	Eigen::MatrixXd W(J, m);
	for (intptr_t i = 0; i < J; i++) W.row(pos[i]) = Cz.row(i);
	forward(W);
	Eigen::MatrixXd mt = A.transpose() * Xr;
	mt.noalias() -= M.transpose() * W;
	pev = W.colwise().squaredNorm().transpose();
	if (V)
	{
		// Back to the user's coordinates of β: m = A'⁻¹ m̃.
		const Eigen::MatrixXd mo = A.transpose().partialPivLu().solve(mt);
		const Eigen::MatrixXd Vm = (*V) * mo;
		for (intptr_t i = 0; i < m; i++) pev[i] += mo.col(i).dot(Vm.col(i));
	}
	else
	{
		Eigen::MatrixXd S = inv_s2 * XtX;
		S.noalias() -= M.transpose() * M;
		Eigen::LLT<Eigen::MatrixXd> llt_s(S);
		if (llt_s.info() != Eigen::Success) return false;
		const Eigen::MatrixXd Y = llt_s.matrixL().solve(mt);
		pev += Y.colwise().squaredNorm().transpose();
	}
	return pev.allFinite();
}

// One solve at Λ and σ² (see GaussianSystem). Callers that evaluate the
// objective many times (the optimiser, Satterthwaite's derivatives) keep a
// GaussianSystem instead, which accumulates the cross-products once.
static ProfiledResult solve_gaussian_lambda(
	const std::vector<Eigen::MatrixXd> &L,     // lower Cholesky factor of each D_g
	double sigma2,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p,
	const PriorSpec *priors = nullptr,
	const Array<String> *coef_names = nullptr,
	const Eigen::VectorXd *off_ptr = nullptr,
	bool use_reml = false,
	Eigen::MatrixXd *vcov_beta = nullptr,
	double *cancellation = nullptr)
{
	GaussianSystem sys(Xm, ym, lay, n, p, off_ptr, !(priors && coef_names));
	return sys.solve(L, sigma2, priors, coef_names, use_reml, vcov_beta, cancellation);
}


struct GaussianCholObjective
{
	const Eigen::Map<Matrix<double>> &Xm;
	const Eigen::Map<ColVector<double>> &ym;
	const GroupLayout &lay;
	intptr_t n, p;
	intptr_t n_chol;
	const PriorSpec *priors;
	const Array<String> *coef_names;
	const Eigen::VectorXd *off_ptr = nullptr;
	bool use_reml = false;
	// The cross-products of the data, accumulated at the first evaluation
	// and shared by the copies of this objective (see GaussianSystem).
	mutable std::shared_ptr<GaussianSystem> sys;

	double eval(const Eigen::VectorXd &theta) const
	{
		std::vector<Eigen::MatrixXd> L(lay.G);
		intptr_t chol_pos = 0;

		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t qg = lay.q[g];
			L[g] = unpack_cholesky(theta.data() + chol_pos, qg);
			chol_pos += n_chol_params(qg);
		}
		double sigma2 = std::exp(2.0 * theta[n_chol]);

		// The system includes the fixed-effect prior (shifts β̂ to MAP).
		// REML correction (when use_reml) is applied inside the solve, which
		// is computed in lme4's form (GaussianSystem: accurate however close
		// to singular D is).
		//
		// Bayesian fits (priors given; REML is then never active): the
		// objective is −log p(θ | y) up to a constant, the fixed effects
		// integrated out (audit A5a-F3):
		//
		//   −M(θ) = −J(β̂(θ), θ) + ½ log|X'V⁻¹X + Λ| − (p/2) log 2π,
		//
		// J the joint log density of (β, θ) with u integrated out, at the
		// conditional mode β̂(θ). The added term is the REML term of the solve
		// with the prior precision Λ in S (the fixed-effects block of the
		// system once the random effects are eliminated), so that the same
		// flag computes it. With the normalised prior of β (fixed_prior_nll)
		// this is the exact log density of (y, θ) with β and u integrated
		// out: the mode of θ, the weights of the grid and the log marginal
		// likelihood all come from it. It used to be −J itself, the posterior
		// that goes with maximum likelihood (variances too small with few
		// groups and predictors that vary between them).
		const bool integrate_beta = use_reml || (priors && coef_names);
		if (!sys) sys = std::make_shared<GaussianSystem>(Xm, ym, lay, n, p, off_ptr, !(priors && coef_names));
		double nll = sys->solve(L, sigma2, priors, coef_names, integrate_beta).laplace_nll;

		// Variance-component and residual priors.
		if (priors)
		{
			std::vector<Eigen::MatrixXd> D_cov(lay.G);
			for (intptr_t g = 0; g < lay.G; g++)
				D_cov[g] = L[g] * L[g].transpose();

			nll -= variance_prior_log_density(D_cov, *priors, lay);
			nll -= residual_prior_log_density(std::sqrt(sigma2), *priors);
		}

		return nll;
	}
};


// =====================================================================
// PIRLS inner solve for non-Gaussian (β and u concentrated out)
// =====================================================================
//
// Penalized Iteratively Reweighted Least Squares (Breslow & Clayton 1993,
// Bates et al. 2015 §3).  For given variance parameters θ, finds the
// joint mode (β̂, û) by iterating:
//   1. Compute working response z and weights w from current (β, u)
//   2. Solve the weighted Henderson equations for (β, u)
//   3. Repeat until convergence
//
// The Henderson system is (p + J_total) × (p + J_total) and is solved
// directly by Eigen's LDLT.  For random intercepts in typical phonetics
// models this is at most a few hundred × a few hundred — negligible cost.

// Stopping rule of the inner Newton iterations (solve_pirls,
// solve_u_given_beta): the Newton decrement in units of the standard errors,
// with a floor for rounding (see solve_pirls).
static constexpr double PIRLS_STEP_TOL = 1e-8;
static constexpr double PIRLS_FLOOR_TOL = 1e-6;
static constexpr double U_STEP_TOL = 1e-10;

static ProfiledResult solve_pirls(const std::vector<Eigen::MatrixXd> &D_inv,
                                   const std::vector<double> &log_det_Dg,
                                   const Family &fam,
                                   const Eigen::Map<Matrix<double>> &Xm,
                                   const Eigen::Map<ColVector<double>> &ym,
                                   const GroupLayout &lay,
                                   intptr_t n, intptr_t p,
                                   const Eigen::VectorXd &beta_init,
                                   const Eigen::VectorXd &u_init = Eigen::VectorXd(),
                                   const PriorSpec *priors = nullptr,
                                   const Array<String> *coef_names = nullptr,
                                   const Eigen::VectorXd *off_ptr = nullptr)
{
	ProfiledResult res;
	intptr_t G = lay.G;
	intptr_t J = lay.J_total;
	intptr_t sdim = p + J;   // Henderson system dimension

	res.beta = beta_init;
	res.u = (u_init.size() == J) ? u_init : Eigen::VectorXd::Zero(J);

	// ── Step-halving line-search state ──────────────────────────────
	// dev_curr holds the penalized deviance at the *currently
	// accepted* (β, u). Initialised at (beta_init, u_init), then
	// refreshed each iteration to the accepted point's deviance.
	// line_search_exhausted propagates to the post-loop branch,
	// which short-circuits the Laplace correction and returns the
	// 1e10 "bad point" sentinel that all outer optimizers expect.
	static const bool diag_pirls_on = []() {
		const char *e = std::getenv("PHON_DIAG_PIRLS");
		return e && e[0] && e[0] != '0';
	}();
	double dev_curr = penalized_deviance_for_ls(
	    res.beta, res.u, D_inv, fam, Xm, ym, lay, n, p,
	    off_ptr, priors, coef_names);
	bool line_search_exhausted = false;

	// Symbolic factorization of the sparse Henderson matrix is reused
	// across all PIRLS iterations within this call: the sparsity pattern
	// of (Z'WZ + D⁻¹) and the X' blocks depends only on the design (X,Z)
	// and the random-effects layout — values change as μ moves but the
	// pattern is invariant. analyzePattern is ~80% of compute() cost, so
	// reusing it gives a further ≈1.9× speedup on top of dense → sparse.
	Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> ldlt_p1;
	bool ldlt_p1_analyzed = false;
	double prev_decrement = std::numeric_limits<double>::infinity();

	for (int pirls_iter = 0; pirls_iter < 100; pirls_iter++)
	{
		// ── η = Xβ + Zu (without offset for working response) ──
		Eigen::VectorXd eta = Xm * res.beta;
		for (intptr_t g = 0; g < G; g++)
		{
			auto &idx = *lay.group_indices[g];
			intptr_t qg = lay.q[g];
			for (intptr_t i = 0; i < n; i++)
			{
				intptr_t base = lay.offset[g] + idx[i] * qg;
				for (intptr_t t = 0; t < qg; t++) {
					eta[i] += lay.Z(g, i, t) * res.u[base + t];
				}
			}
		}
		// μ uses full η (with offset); working response z uses η without offset.
		Eigen::VectorXd eta_full = eta;
		add_offset(eta_full, off_ptr);
		Eigen::VectorXd mu = fam.linkinv(eta_full);

		// ── Working weights and response ────────────────────────
		// z_i on the Xβ+Zu scale (offset excluded) so the Henderson solve
		// recovers β without absorbing the offset.
		Eigen::VectorXd w(n), z(n);
		if (fam.custom_weights && fam.score_eta)
		{
			// Beta: Fisher scoring on the family's own log-likelihood,
			// z = η + (∂ℓ/∂η) / w, so that the fixed point solves its
			// score equations (see Family::score_eta).
			w = fam.custom_weights(ym, mu);
			Eigen::VectorXd sc = fam.score_eta(ym, mu);
			for (intptr_t i = 0; i < n; i++)
			{
				w[i] = std::max(w[i], 1e-10);
				z[i] = eta[i] + sc[i] / w[i];
			}
		}
		else if (fam.custom_weights)
		{
			w = fam.custom_weights(ym, mu);
			Eigen::VectorXd me = fam.mu_eta(mu);
			for (intptr_t i = 0; i < n; i++)
			{
				double d = std::max(me[i], 1e-10);
				z[i] = eta[i] + (ym[i] - mu[i]) / d;
			}
		}
		else
		{
			// Generalized IWLS weight and working response (glm_working).
			Eigen::VectorXd zr;
			glm_working(fam, ym, eta_full, mu, w, &zr);
			z = eta + zr;
		}

		// ── Henderson system ────────────────────────────────────
		//  [X'WX       X'WZ           ] [β]   [X'Wz ]
		//  [Z'WX   Z'WZ + D⁻¹        ] [u ] = [Z'Wz ]
		//
		// Sparse build: see build_joint_henderson_sparse. For schwa
		// (sdim ≈ 1262) this is ~30× faster than the dense LDLT that
		// previously dominated each PIRLS iteration.

		Eigen::SparseMatrix<double> H = build_joint_henderson_sparse(w, Xm, D_inv, lay, n, p);
		Eigen::VectorXd rhs = Eigen::VectorXd::Zero(sdim);

		// Build rhs in a single pass (X'Wz on top, Z'Wz below).
		for (intptr_t i = 0; i < n; i++)
		{
			double wzi = w[i] * z[i];
			for (intptr_t j = 0; j < p; j++)
				rhs[j] += Xm(i, j) * wzi;
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t lvl = (*lay.group_indices[g])[i];
				intptr_t qg = lay.q[g];
				intptr_t base = p + lay.offset[g] + lvl * qg;
				for (intptr_t t = 0; t < qg; t++)
					rhs[base + t] += wzi * lay.Z(g, i, t);
			}
		}

		// ── Fixed-effect prior (Bayesian mode) ──────────────────
		//
		// As add_fixed_prior_to_henderson, on the sparse matrix. Every
		// H(k,l) for k, l < p exists (X'WX is dense in the top-left
		// block), so coeffRef is O(log nnz) lookup with no structural
		// change to the compressed sparse matrix.
		if (priors && coef_names)
			resolve_fixed_prior(*priors, *coef_names, p).add_to(H, &rhs);

		// ── Solve ───────────────────────────────────────────────
		if (!ldlt_p1_analyzed) {
			ldlt_p1.analyzePattern(H);
			ldlt_p1_analyzed = true;
		}
		ldlt_p1.factorize(H);
		Eigen::VectorXd sol;
		if (ldlt_p1.info() == Eigen::Success) {
			sol = ldlt_p1.solve(rhs);
		} else {
			// Fallback: dense LDLT (Bunch-Kaufman pivoting). Should be
			// unreachable on standard families since w ≥ 0 ⇒ H is SPD.
			Eigen::MatrixXd Hd = Eigen::MatrixXd(H);
			sol = Eigen::LDLT<Eigen::MatrixXd>(Hd).solve(rhs);
		}

		Eigen::VectorXd beta_proposed = sol.head(p);
		Eigen::VectorXd u_proposed = (J > 0) ? Eigen::VectorXd(sol.tail(J))
		                                     : Eigen::VectorXd();

		// ── Step-halving line search ────────────────────────────
		// Henderson gives a proposed full Newton step (β_proposed,
		// u_proposed). Pure-Newton acceptance can overshoot into a
		// region where μ saturates the link (binomial μ → 0/1,
		// Poisson/NB μ → ∞) and the next IRLS iteration's weights
		// collapse, producing NaN. We wrap the assignment with a
		// line search: try α=1.0 first, halve on non-finite or
		// non-decreasing penalized deviance up to MAX_HALVINGS times.
		// α applies jointly to (β, u) since Newton's direction is
		// jointly optimal.  On well-conditioned fits α=1.0 always
		// succeeds on the first try — behaviour matches the pre-
		// step-halving code modulo one extra deviance evaluation
		// per iteration.
		constexpr int MAX_HALVINGS = 10;
		Eigen::VectorXd d_beta = beta_proposed - res.beta;
		Eigen::VectorXd d_u = (J > 0) ? Eigen::VectorXd(u_proposed - res.u)
		                              : Eigen::VectorXd();
		// Newton decrement of the full step d = (Δβ, Δu): ‖d‖_H = √(d'Hd).
		// For every coefficient, |d_j| ≤ ‖d‖_H · √((H⁻¹)_jj), the step
		// measured in units of its (conditional) standard error; ‖d‖_H is
		// unchanged when a predictor, a random-effect column or the
		// response is rescaled (see the convergence rule below).
		Eigen::VectorXd d_full(sdim);
		d_full.head(p) = d_beta;
		if (J > 0) d_full.tail(J) = d_u;
		const double decrement = std::sqrt(std::max(0.0, d_full.dot(H.selfadjointView<Eigen::Lower>() * d_full)));

		double alpha = 1.0;
		int halvings = 0;
		bool accepted = false;
		double dev_try = 0;
		Eigen::VectorXd beta_try, u_try;
		for (; halvings <= MAX_HALVINGS; halvings++)
		{
			beta_try = res.beta + alpha * d_beta;
			u_try = (J > 0) ? Eigen::VectorXd(res.u + alpha * d_u)
			                : res.u;
			dev_try = penalized_deviance_for_ls(
			    beta_try, u_try, D_inv, fam, Xm, ym, lay, n, p,
			    off_ptr, priors, coef_names);
			// Acceptance: finite AND not catastrophically worse than
			// the current iterate.
			//
			//   slack = max(1e-3, 1e-6 · |dev_curr|)
			//
			// On well-conditioned fits this absorbs two sources of
			// "Newton step slightly increased dev" noise that exist
			// independently of any overshoot:
			//   - FP rounding (~n · ε_mach · |dev|; ≈ 1e-9 · |dev|
			//     for schwa-scale n ≈ 5000)
			//   - Quadratic-approximation oscillation near the
			//     optimum, where Newton's local model is locally
			//     inexact and may give a tiny uphill step before
			//     the next iteration corrects it.
			// Without enough slack the line search would
			// occasionally reject α=1 on a converging step and
			// shift PIRLS to a different MAP. Catastrophic
			// overshoot (μ saturating the link → loglik = ±Inf,
			// which is what the line search exists to defend
			// against) is still caught by std::isfinite regardless
			// of slack.
			constexpr double LS_TOL_ABS = 1e-3;
			constexpr double LS_TOL_REL = 1e-6;
			double ls_slack = std::max(LS_TOL_ABS,
			                            LS_TOL_REL * std::abs(dev_curr));
			if (std::isfinite(dev_try) && (dev_try - dev_curr) < ls_slack)
			{
				accepted = true;
				break;
			}
			alpha *= 0.5;
		}

		if (diag_pirls_on) {
			std::fprintf(stderr,
			    "[pirls_diag] iter=%d alpha=%.6g halvings=%d "
			    "dev_curr=%.6f dev_try=%.6f decrement=%.6g accepted=%d\n",
			    pirls_iter, alpha, halvings,
			    dev_curr, dev_try, decrement, (int)accepted);
		}

		if (!accepted) {
			// 10 halvings exhausted — solver stuck. res.beta / res.u
			// remain at the last accepted iterate; the post-loop
			// branch short-circuits the Laplace correction below
			// and returns the 1e10 sentinel.
			line_search_exhausted = true;
			break;
		}

		res.beta = beta_try;
		res.u = u_try;
		dev_curr = dev_try;

		// Convergence (scale invariant, as glm(): audit A2-F3): the full
		// proposed Newton step is below 1e-8 standard errors in every
		// coefficient, ‖d‖_H < 1e-8 (see the decrement above). The rule
		// used to be max_j |d_j| < 1e-8, an absolute tolerance: with a
		// predictor in units 1e6 times smaller its coefficient is 1e6 times
		// larger, and the rounding noise of the step could stay above 1e-8;
		// with tiny coefficients it was met at once. Rounding also puts a
		// floor under ‖d‖_H (about κ(H)·ε times the size of the coefficients
		// in SE units): when the decrement has stopped falling (it is not
		// below half its previous value) while it is below 1e-6, that floor
		// is reached and the iteration stops as well, as glm() does.
		// With the generous acceptance slack above, α<1 only
		// triggers on genuine overshoot — where d itself is
		// non-small, so this test won't fire anyway. Requiring
		// α=1 here as well would block convergence in the edge
		// case of a single late halving event whose accepted
		// (β, u) IS at the MAP but whose α happens to be 0.5.
		const bool at_floor = decrement < PIRLS_FLOOR_TOL && !(decrement < 0.5 * prev_decrement);
		if (decrement < PIRLS_STEP_TOL || at_floor) break;
		prev_decrement = decrement;
		if (pirls_iter == 99) break;
	}

	// ── Final η, μ ──────────────────────────────────────────────────
	Eigen::VectorXd eta = Xm * res.beta;
	add_offset(eta, off_ptr);
	for (intptr_t g = 0; g < G; g++)
	{
		auto &idx = *lay.group_indices[g];
		intptr_t qg = lay.q[g];
		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t base = lay.offset[g] + idx[i] * qg;
			for (intptr_t t = 0; t < qg; t++) {
				eta[i] += lay.Z(g, i, t) * res.u[base + t];
			}
		}
	}
	res.mu = fam.linkinv(eta);
	res.eta = eta;

	// On step-halving exhaustion the last accepted (β, u) may be far
	// from the joint MAP and the Henderson weight matrix poorly
	// conditioned. Computing log|H_uu| here would be wasted work at
	// best and produce a misleading "finite but wrong" Laplace NLL
	// at worst. Short-circuit with the 1e10 bad-point sentinel —
	// every outer optimizer already treats this as a near-zero-weight
	// grid point. res.beta / res.u / res.mu remain set to the last
	// accepted iterate so downstream consumers that read μ still get
	// something well-defined.
	if (line_search_exhausted) {
		res.laplace_nll = 1e10;
		return res;
	}

	// ── Laplace nll ─────────────────────────────────────────────────
	double cond_nll = -fam.loglik_at(ym, eta, res.mu);

	// Prior: Σ_g Σ_j [ u_{gj}' D_g⁻¹ u_{gj} / 2 + q_g/2 log(2π) + 1/2 log|D_g| ]
	double prior_nll = 0;
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = lay.offset[g] + j * qg;
			double quad = 0;
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				for (intptr_t t2 = 0; t2 < qg; t2++) {
					quad += res.u[base + t1] * D_inv[g](t1, t2) * res.u[base + t2];
				}
			}
			prior_nll += quad / 2.0;
		}
		prior_nll += lay.J[g] * (0.5 * qg * std::log(2.0 * M_PI) + 0.5 * log_det_Dg[g]);
	}

	// Laplace correction: 1/2 log|H_uu| - J_total/2 log(2π)
	Eigen::VectorXd w_final(n);
	if (fam.custom_weights)
	{
		w_final = fam.custom_weights(ym, res.mu);
	}
	else
	{
		glm_working(fam, ym, eta, res.mu, w_final, nullptr);
	}
	double log_det_Huu;
	if (fam.observed_weights)
	{
		// Beta: the Laplace approximation needs the curvature of the
		// log-likelihood at the mode (observed information), with the
		// Fisher weights as the fallback when that H_uu is not PD.
		LaplaceMethod method;
		Eigen::VectorXd w_obs = fam.observed_weights(ym, res.mu);
		log_det_Huu = full_log_det_H_hybrid(w_obs, w_final, D_inv, lay, n, method);
		if (J > 0)
			res.laplace_method = (method == LaplaceMethod::Exact) ? String("exact") : String("fisher_info");
		res.laplace_w = (method == LaplaceMethod::Exact) ? std::move(w_obs) : w_final;
	}
	else
	{
		log_det_Huu = full_log_det_H(w_final, D_inv, lay, n);
		res.laplace_w = w_final;
	}
	res.working_w = std::move(w_final);
	res.log_det_Huu = log_det_Huu;

	res.laplace_nll = cond_nll + prior_nll + 0.5 * log_det_Huu
	                  - 0.5 * J * std::log(2.0 * M_PI);

	// Add -log p(β̂) for Bayesian posterior mode.
	if (priors && coef_names)
		res.laplace_nll += fixed_prior_nll(res.beta, *priors, *coef_names, p);

	// Guard: if the Laplace NLL is non-finite (e.g. because PIRLS converged
	// to a state where log|H_uu| overflowed or the conditional NLL blew up),
	// return a large finite sentinel.  This prevents NaN from propagating into
	// the outer L-BFGS finite-difference gradient, which would corrupt θ and
	// produce the "θ all-finite: no" optimizer failure seen in NB random-slope
	// models.  The downstream grid-weight code treats any result with
	// laplace_nll > 1e9 as a near-zero-weight grid point.
	if (!std::isfinite(res.laplace_nll))
		res.laplace_nll = 1e10;

	return res;
}

// Backward-compatible overload: scalar variances (for random-intercept-only models).
static ProfiledResult solve_pirls(const Eigen::VectorXd &sigma2_u,
                                   const Family &fam,
                                   const Eigen::Map<Matrix<double>> &Xm,
                                   const Eigen::Map<ColVector<double>> &ym,
                                   const GroupLayout &lay,
                                   intptr_t n, intptr_t p,
                                   const Eigen::VectorXd &beta_init)
{
	std::vector<Eigen::MatrixXd> D_inv(lay.G);
	std::vector<double> log_det_Dg(lay.G);
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		D_inv[g] = Eigen::MatrixXd::Identity(qg, qg) / sigma2_u[g];
		log_det_Dg[g] = qg * std::log(sigma2_u[g]);
	}
	return solve_pirls(D_inv, log_det_Dg, fam, Xm, ym, lay, n, p, beta_init);
}


// =====================================================================
// u-only IRLS solver (β fixed) — used by Phase 2 joint optimization
// =====================================================================
//
// Much cheaper than full PIRLS: no β solve, and for random intercepts
// the u-update is diagonal (no matrix factorization).

static ProfiledResult solve_u_given_beta(
    const std::vector<Eigen::MatrixXd> &D_inv,
    const std::vector<double> &log_det_Dg,
    const Family &fam,
    const Eigen::Map<Matrix<double>> &Xm,
    const Eigen::Map<ColVector<double>> &ym,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const Eigen::VectorXd &beta,
    const Eigen::VectorXd &u_init = Eigen::VectorXd(),
    const Eigen::VectorXd *off_ptr = nullptr,
    bool is_final_report = false)
{
	ProfiledResult res;
	intptr_t G = lay.G;
	intptr_t J = lay.J_total;

	res.beta = beta;  // fixed — not updated
	res.u = (u_init.size() == J) ? u_init : Eigen::VectorXd::Zero(J);

	Eigen::VectorXd Xbeta = Xm * beta;
	add_offset(Xbeta, off_ptr);

	// PIRLS iteration counters (visible to the laplace_diag print below).
	int n_iter_done = 0;
	int n_halvings_total = 0;
	int n_fallbacks = 0;

	// When there are no random effects (G=0, J=0), skip the u-update loop entirely.
	if (J > 0)
	{
	// Symbolic factorization reused across the u-only PIRLS iterations.
	// Same justification as solve_pirls: H_uu sparsity pattern is
	// invariant for a fixed design, only values change as μ moves.
	Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> ldlt_u;
	bool ldlt_u_analyzed = false;

	// ── Armijo-style monotone descent on f(u) = cond_nll(u) + ½·u'D⁻¹u ──
	//
	// The Henderson Newton step is locally optimal for the QUADRATIC
	// surrogate of f at the current u (i.e. the IRLS working response).
	// Far from the mode the surrogate is bad and the full Newton step
	// can overshoot — most damagingly on binomial GLMMs with strong
	// random effects, where pure Newton from u=0 lands in the saturated
	// regime and converges to a non-mode stationary point.  Step-halving
	// guarantees monotone descent on the true (non-quadratic) objective:
	// only accept the proposed step if it actually lowers f, otherwise
	// halve until it does (or fall back to Newton after 10 halvings).
	//
	// f(u) needs cond_nll which needs μ which needs η = Xβ + Zu — a few
	// vector operations, no factorization. So step-halving costs at
	// most ~10 cheap evaluations per outer iteration, only on iterations
	// where the full Newton step is actually rejected.  Near the mode
	// (the warm-started Phase 2 case), the full step always satisfies
	// the descent test and step-halving is a no-op.
	auto eval_f = [&](const Eigen::VectorXd &u_eval, double &out_f) -> bool
	{
		Eigen::VectorXd eta_e = Xbeta;
		for (intptr_t g = 0; g < G; g++)
		{
			auto &idx = *lay.group_indices[g];
			intptr_t qg = lay.q[g];
			for (intptr_t i = 0; i < n; i++)
			{
				intptr_t base = lay.offset[g] + idx[i] * qg;
				for (intptr_t t = 0; t < qg; t++)
					eta_e[i] += lay.Z(g, i, t) * u_eval[base + t];
			}
		}
		Eigen::VectorXd mu_e = !clamps_eta(fam)
		    ? fam.linkinv(eta_e)
		    : fam.linkinv(eta_e.cwiseMax(-30.0).cwiseMin(30.0));
		double cond = -fam.loglik_at(ym, eta_e, mu_e);
		if (!std::isfinite(cond)) return false;

		double prior_q = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			intptr_t qg = lay.q[g];
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				intptr_t base = lay.offset[g] + j * qg;
				double quad = 0;
				for (intptr_t t1 = 0; t1 < qg; t1++)
					for (intptr_t t2 = 0; t2 < qg; t2++)
						quad += u_eval[base + t1] * D_inv[g](t1, t2) * u_eval[base + t2];
				prior_q += quad;
			}
		}
		out_f = cond + 0.5 * prior_q;
		return std::isfinite(out_f);
	};

	double f_old = 0;
	bool have_f_old = eval_f(res.u, f_old);

	double prev_decrement_u = std::numeric_limits<double>::infinity();
	for (int iter = 0; iter < 100; iter++)
	{
		n_iter_done = iter + 1;
		// ── η = Xβ + Zu ──
		Eigen::VectorXd eta = Xbeta;
		for (intptr_t g = 0; g < G; g++)
		{
			auto &idx = *lay.group_indices[g];
			intptr_t qg = lay.q[g];
			for (intptr_t i = 0; i < n; i++)
			{
				intptr_t base = lay.offset[g] + idx[i] * qg;
				for (intptr_t t = 0; t < qg; t++)
					eta[i] += lay.Z(g, i, t) * res.u[base + t];
			}
		}

		Eigen::VectorXd mu = !clamps_eta(fam)
		    ? fam.linkinv(eta)
		    : fam.linkinv(eta.cwiseMax(-30.0).cwiseMin(30.0));

		// Working weights and residual r = z - Xβ, and the score
		// sc_i = ∂ℓ_i/∂η_i (= w_i (r_i − (Zu)_i) in every branch).
		Eigen::VectorXd w(n), r(n), score(n);
		bool bad = false;
		if (fam.custom_weights && fam.score_eta)
		{
			// Beta: Fisher scoring on the family's own log-likelihood
			// (working residual = score / Fisher weight), as in solve_pirls.
			w = fam.custom_weights(ym, mu);
			Eigen::VectorXd sc = fam.score_eta(ym, mu);
			for (intptr_t i = 0; i < n; i++)
			{
				w[i] = std::max(w[i], 1e-10);
				r[i] = eta[i] - Xbeta[i] + sc[i] / w[i];
				score[i] = sc[i];
				if (!std::isfinite(r[i]) || !std::isfinite(w[i])) bad = true;
			}
		}
		else if (fam.custom_weights)
		{
			w = fam.custom_weights(ym, mu);
			Eigen::VectorXd me = fam.mu_eta(mu);
			for (intptr_t i = 0; i < n; i++)
			{
				double d = std::max(me[i], 1e-10);
				r[i] = eta[i] - Xbeta[i] + (ym[i] - mu[i]) / d;
				score[i] = w[i] * (ym[i] - mu[i]) / d;
				if (!std::isfinite(r[i]) || !std::isfinite(w[i])) bad = true;
			}
		}
		else
		{
			Eigen::VectorXd zr;
			glm_working(fam, ym, eta, mu, w, &zr);
			for (intptr_t i = 0; i < n; i++)
			{
				r[i] = eta[i] - Xbeta[i] + zr[i];
				score[i] = w[i] * zr[i];
				if (!std::isfinite(r[i]) || !std::isfinite(w[i])) bad = true;
			}
		}
		if (bad) break;

		// Newton steps (audit A7-F8). The working weights w are the Fisher
		// information (negative binomial, beta) or the weights of the EM
		// algorithm of the t distribution (Student t), not the curvature
		// of the log-likelihood: the iteration they define converges only
		// linearly, for the Student t at small ν at a rate above ½, and then
		// stopped on the floor rule below with a decrement of 1e-6, which
		// left an error of a few 1e-7 in the Laplace objective. The finite-
		// difference Hessian of the covariance (and the gradient of the
		// joint optimisation) differentiate that objective, so the noise
		// became errors of the size of the curvature itself (standard errors
		// 40 % too large on the audit's dataset). For these families the
		// step is therefore Newton's, with the observed information
		// W_obs = −∂²ℓ/∂η² (the weights of the Laplace log-determinant):
		//   (Z'W_obs Z + D⁻¹) u_new = Z'(W_obs Zu + score),
		// wherever that matrix is positive definite (per level when there
		// is one grouping factor, as a whole otherwise), and the step of
		// the working weights elsewhere (the Student-t observed weight is
		// negative for |r| > σ√ν). Both are descent directions, and the
		// step-halving below keeps the iteration monotone. Newton's step
		// converges quadratically, so the iteration ends on the decrement
		// rule, at rounding. Binomial and Poisson models with their
		// canonical links have w = W_obs already and are unchanged.
		Eigen::VectorXd w_obs;
		bool use_obs = false;
		if (fam.name == "student")
		{
			w_obs = detail::student_laplace_weights(ym, mu, fam.sigma, fam.nu);
			use_obs = true;
		}
		else if (fam.observed_weights)
		{
			w_obs = fam.observed_weights(ym, mu);
			use_obs = true;
		}
		if (use_obs && !(w_obs.allFinite() && score.allFinite())) use_obs = false;

		Eigen::VectorXd u_new(J);
		double decrement2 = 0.0;   // d'H_uu d of the full Newton step d

		if (G == 1)
		{
			// ── Single group: block-diagonal solve (exact) ──
			intptr_t qg = lay.q[0];
			intptr_t Jg = lay.J[0];
			auto &idx = *lay.group_indices[0];

			std::vector<Eigen::MatrixXd> blocks(Jg, D_inv[0]);
			std::vector<Eigen::VectorXd> rhs_v(Jg, Eigen::VectorXd::Zero(qg));

			for (intptr_t i = 0; i < n; i++)
			{
				intptr_t j = idx[i];
				for (intptr_t t1 = 0; t1 < qg; t1++)
				{
					double wz1 = w[i] * lay.Z(0, i, t1);
					rhs_v[j][t1] += wz1 * r[i];
					for (intptr_t t2 = t1; t2 < qg; t2++)
					{
						double val = wz1 * lay.Z(0, i, t2);
						blocks[j](t1, t2) += val;
						if (t1 != t2) blocks[j](t2, t1) += val;
					}
				}
			}

			for (intptr_t j = 0; j < Jg; j++)
			{
				intptr_t base = lay.offset[0] + j * qg;
				if (qg == 1) {
					u_new[base] = rhs_v[j][0] / blocks[j](0, 0);
				} else {
					u_new.segment(base, qg) = blocks[j].ldlt().solve(rhs_v[j]);
				}
			}
			// Newton's step, level by level where the observed block is PD.
			std::vector<char> newton_level;
			std::vector<Eigen::MatrixXd> blocks_o;
			if (use_obs)
			{
				blocks_o.assign(Jg, D_inv[0]);
				std::vector<Eigen::VectorXd> rhs_o(Jg, Eigen::VectorXd::Zero(qg));
				for (intptr_t i = 0; i < n; i++)
				{
					const intptr_t j = idx[i];
					const double zu = eta[i] - Xbeta[i];
					for (intptr_t t1 = 0; t1 < qg; t1++)
					{
						const double z1 = lay.Z(0, i, t1);
						const double wz1 = w_obs[i] * z1;
						rhs_o[j][t1] += wz1 * zu + score[i] * z1;
						for (intptr_t t2 = t1; t2 < qg; t2++)
						{
							const double val = wz1 * lay.Z(0, i, t2);
							blocks_o[j](t1, t2) += val;
							if (t1 != t2) blocks_o[j](t2, t1) += val;
						}
					}
				}
				newton_level.assign(Jg, 0);
				for (intptr_t j = 0; j < Jg; j++)
				{
					const intptr_t base = lay.offset[0] + j * qg;
					Eigen::LLT<Eigen::MatrixXd> llt(blocks_o[j]);
					if (llt.info() != Eigen::Success) continue;
					const Eigen::VectorXd uj = llt.solve(rhs_o[j]);
					if (!uj.allFinite()) continue;
					u_new.segment(base, qg) = uj;
					newton_level[j] = 1;
				}
			}
			decrement2 = 0.0;
			for (intptr_t j = 0; j < Jg; j++)
			{
				const Eigen::VectorXd dj = u_new.segment(lay.offset[0] + j * qg, qg)
				                           - res.u.segment(lay.offset[0] + j * qg, qg);
				decrement2 += dj.dot((use_obs && newton_level[j] ? blocks_o[j] : blocks[j]) * dj);
			}
		}
		else
		{
			// ── Crossed groups: full J × J sparse system ──
			// (Z'WZ + D⁻¹) u = Z'W r
			//
			// H is built sparsely via build_full_H_sparse (shared with
			// full_log_det_H for consistency). For the schwa benchmark
			// (J=1256, ~1% nnz) this is ~50× faster than dense LDLT and
			// reduces a single PIRLS iteration from ~250 ms to ~6 ms.
			Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> &ldlt = ldlt_u;

			// Newton's step on the whole system when the observed matrix is
			// PD (every pivot of the unpivoted LDLᵀ positive); the step of
			// the working weights otherwise. Both matrices have the pattern
			// of Z'Z + D⁻¹ (every entry is emitted), analysed once.
			bool newton_ok = false;
			if (use_obs)
			{
				Eigen::SparseMatrix<double> Ho = build_full_H_sparse(w_obs, D_inv, lay, n);
				Eigen::VectorXd rhs_o = Eigen::VectorXd::Zero(J);
				for (intptr_t i = 0; i < n; i++)
				{
					const double zu = eta[i] - Xbeta[i];
					for (intptr_t g1 = 0; g1 < G; g1++)
					{
						intptr_t j1 = (*lay.group_indices[g1])[i];
						intptr_t q1 = lay.q[g1];
						intptr_t base1 = lay.offset[g1] + j1 * q1;
						for (intptr_t t = 0; t < q1; t++)
							rhs_o[base1 + t] += (w_obs[i] * zu + score[i]) * lay.Z(g1, i, t);
					}
				}
				if (!ldlt_u_analyzed) {
					ldlt.analyzePattern(Ho);
					ldlt_u_analyzed = true;
				}
				ldlt.factorize(Ho);
				if (ldlt.info() == Eigen::Success)
				{
					const Eigen::VectorXd Dv = ldlt.vectorD();
					// Relative to the largest pivot (the matrix is in the
					// units of the response for the Student t).
					const double tol = 1e-12 * Dv.cwiseAbs().maxCoeff();
					bool pd = true;
					for (intptr_t k = 0; k < Dv.size() && pd; k++) pd = (Dv[k] > tol) && std::isfinite(Dv[k]);
					if (pd)
					{
						u_new = ldlt.solve(rhs_o);
						if (u_new.allFinite())
						{
							const Eigen::VectorXd du = u_new - res.u;
							decrement2 = du.dot(Ho.selfadjointView<Eigen::Lower>() * du);
							newton_ok = true;
						}
					}
				}
			}

			if (!newton_ok)
			{
				Eigen::SparseMatrix<double> H = build_full_H_sparse(w, D_inv, lay, n);

				Eigen::VectorXd rhs = Eigen::VectorXd::Zero(J);
				for (intptr_t i = 0; i < n; i++)
				{
					for (intptr_t g1 = 0; g1 < G; g1++)
					{
						intptr_t j1 = (*lay.group_indices[g1])[i];
						intptr_t q1 = lay.q[g1];
						intptr_t base1 = lay.offset[g1] + j1 * q1;

						for (intptr_t t = 0; t < q1; t++)
							rhs[base1 + t] += w[i] * lay.Z(g1, i, t) * r[i];
					}
				}

				if (!ldlt_u_analyzed) {
					ldlt.analyzePattern(H);
					ldlt_u_analyzed = true;
				}
				ldlt.factorize(H);
				if (ldlt.info() == Eigen::Success) {
					u_new = ldlt.solve(rhs);
				} else {
					// Fallback: dense LDLT (Bunch-Kaufman pivoting) for
					// indefinite or near-singular H. Should be unreachable
					// on standard families.
					Eigen::MatrixXd Hd = Eigen::MatrixXd(H);
					u_new = Eigen::LDLT<Eigen::MatrixXd>(Hd).solve(rhs);
				}
				const Eigen::VectorXd du = u_new - res.u;
				decrement2 = du.dot(H.selfadjointView<Eigen::Lower>() * du);
			}
		}

		// ── Step-halving on the true (non-quadratic) objective ──
		// Newton step δ = u_new − res.u; try α ∈ {1, ½, ¼, …, 2⁻¹⁰}.
		// Accept first α with f(res.u + α·δ) ≤ f(res.u) + tol_f.
		// If none works, fall back to the full Newton step (matches the
		// pre-step-halving behaviour, so this can never make things
		// worse than the previous code on hard problems).
		const double tol_f = 1e-12 * std::max(1.0, std::abs(f_old));

		Eigen::VectorXd u_accept = u_new;  // default: full Newton
		double f_accept = 0;
		bool accepted = false;
		int halvings_this_iter = 0;
		if (have_f_old)
		{
			double alpha = 1.0;
			for (int hi = 0; hi < 11; hi++)
			{
				Eigen::VectorXd u_try = (alpha == 1.0)
				    ? u_new
				    : (res.u + alpha * (u_new - res.u)).eval();
				double f_try = 0;
				if (eval_f(u_try, f_try) && f_try <= f_old + tol_f)
				{
					u_accept = std::move(u_try);
					f_accept = f_try;
					accepted = true;
					halvings_this_iter = hi;
					break;
				}
				alpha *= 0.5;
			}
		}
		n_halvings_total += halvings_this_iter;
		if (!accepted) n_fallbacks++;

		const double decrement = std::sqrt(std::max(0.0, decrement2));
		res.u = std::move(u_accept);
		if (accepted) {
			f_old = f_accept;
		} else {
			// Fall back: full Newton accepted unconditionally.  Refresh
			// f_old from the new u so future iterations have a reference.
			have_f_old = eval_f(res.u, f_old);
		}
		// Convergence: the Newton decrement of u given β, in units of the
		// conditional standard errors of u, below 1e-10 (it was the absolute
		// change max_j |Δu_j| < 1e-10, which depends on the units of the
		// random-effect columns and of the response), or stopped falling
		// below 1e-6 (rounding floor), as in solve_pirls.
		if (!std::isfinite(decrement)) break;
		const bool at_floor = decrement < PIRLS_FLOOR_TOL && !(decrement < 0.5 * prev_decrement_u);
		if (decrement < U_STEP_TOL || at_floor) break;
		prev_decrement_u = decrement;
	}
	} // if (J > 0)

	// ── Final η, μ ──
	Eigen::VectorXd eta_f = Xbeta;
	for (intptr_t g = 0; g < G; g++)
	{
		auto &idx = *lay.group_indices[g];
		intptr_t qg = lay.q[g];
		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t base = lay.offset[g] + idx[i] * qg;
			for (intptr_t t = 0; t < qg; t++)
				eta_f[i] += lay.Z(g, i, t) * res.u[base + t];
		}
	}
	res.mu = !clamps_eta(fam)
	    ? fam.linkinv(eta_f)
	    : fam.linkinv(eta_f.cwiseMax(-30.0).cwiseMin(30.0));
	res.eta = eta_f;

	// ── Laplace NLL ──
	double cond_nll = -fam.loglik_at(ym, eta_f, res.mu);
	if (!std::isfinite(cond_nll)) {
		res.laplace_nll = 1e30;
		return res;
	}

	double prior_quad = 0;       // ½ Σ_j u_j' D⁻¹ u_j
	double prior_const = 0;      // Σ_g J_g [ q_g/2 log(2π) + ½ log|D_g| ]
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = lay.offset[g] + j * qg;
			double quad = 0;
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					quad += res.u[base + t1] * D_inv[g](t1, t2) * res.u[base + t2];
			prior_quad += quad / 2.0;
		}
		prior_const += lay.J[g] * (0.5 * qg * std::log(2.0 * M_PI) + 0.5 * log_det_Dg[g]);
	}
	double prior_nll = prior_quad + prior_const;

	Eigen::VectorXd w_f(n);
	if (fam.custom_weights)
	{
		w_f = fam.custom_weights(ym, res.mu);
	}
	else
	{
		glm_working(fam, ym, eta_f, res.mu, w_f, nullptr);
	}
	double log_det_Huu;
	if (fam.observed_weights)
	{
		// Beta: observed information at the mode, Fisher fallback (see
		// the same block in solve_pirls).
		LaplaceMethod method;
		log_det_Huu = full_log_det_H_hybrid(fam.observed_weights(ym, res.mu), w_f,
		                                     D_inv, lay, n, method);
		if (J > 0)
			res.laplace_method = (method == LaplaceMethod::Exact) ? String("exact") : String("fisher_info");
	}
	else
	{
		log_det_Huu = full_log_det_H(w_f, D_inv, lay, n);
	}
	double half_log_det_Huu = 0.5 * log_det_Huu;
	double minus_half_J_log_2pi = -0.5 * J * std::log(2.0 * M_PI);

	res.laplace_nll = cond_nll + prior_nll + half_log_det_Huu + minus_half_J_log_2pi;

	// ── Diagnostic: per-component breakdown of the Laplace NLL ──
	//
	// Set the env var PHON_DIAG_LAPLACE=1 to print the breakdown to
	// stderr on every call. Useful for localizing offsets between Phon's
	// reported logLik and reference implementations (glmmTMB, lme4).
	//
	// The cold-start case (u_init.size() != J, used by the final
	// reporting call from the main fit driver) is the one that produces
	// the model.loglik value the user sees.
	{
		static const bool diag_on = []() {
			const char *e = std::getenv("PHON_DIAG_LAPLACE");
			return e && e[0] && e[0] != '0';
		}();
		if (diag_on)
		{
			std::fprintf(stderr,
				"[laplace_diag%s] cond_nll=%.6f  prior_quad=%.6f  prior_const=%.6f  "
				"half_log_det_Huu=%.6f  minus_half_J_log_2pi=%.6f  total=%.6f  "
				"(n=%ld J=%ld G=%ld p=%ld pirls_iters=%d halvings=%d fallbacks=%d)\n",
				is_final_report ? "/FINAL" : "",
				cond_nll, prior_quad, prior_const,
				half_log_det_Huu, minus_half_J_log_2pi, res.laplace_nll,
				(long)n, (long)J, (long)G, (long)p,
				n_iter_done, n_halvings_total, n_fallbacks);
		}
	}

	return res;
}


// =====================================================================
// PIRLS outer objective (non-Gaussian)
// =====================================================================
//
// Outer parameters:
//   θ = (chol_1, ..., chol_G, [log θ_nb | log φ | log σ, log ν])
// where chol_g is the packed lower Cholesky factor for group g
// (q_g(q_g+1)/2 elements, diagonal on log scale).
//
// Total dim = Σ q_g(q_g+1)/2 + n_dispersion_params().
//
// β and u are concentrated out via PIRLS at each θ evaluation. With priors
// (a Bayesian fit) the value is −log p̃(θ | y): the Laplace approximation
// in (β, u) jointly, β included through bayes_fixed_effects_term (audit
// A5a-F3); without, the Laplace approximation in u at the joint mode
// (Phase 1 of a frequentist fit).

struct PirlsObjective
{
	const Family &fam;
	const Eigen::Map<Matrix<double>> &Xm;
	const Eigen::Map<ColVector<double>> &ym;
	const GroupLayout &lay;
	intptr_t n, p;
	Eigen::VectorXd beta_init;
	intptr_t n_chol;  // total Cholesky params = Σ q_g(q_g+1)/2
	const PriorSpec *priors;
	const Array<String> *coef_names;
	const Eigen::VectorXd *off_ptr = nullptr;

	// Warm-start: cache the random effects from the last PIRLS solve
	// so consecutive evaluations at nearby θ start close to the mode.
	mutable Eigen::VectorXd last_u;

	double eval(const Eigen::VectorXd &theta) const
	{

		// Unpack Cholesky parameters → D_inv and log|D| for each group
		std::vector<Eigen::MatrixXd> D_inv(lay.G);
		std::vector<double> log_det_Dg(lay.G);
		intptr_t chol_pos = 0;

		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t qg = lay.q[g];
			intptr_t np = n_chol_params(qg);
			Eigen::MatrixXd L = unpack_cholesky(theta.data() + chol_pos, qg);
			D_inv[g] = cholesky_to_precision(L);
			log_det_Dg[g] = log_det_D(theta.data() + chol_pos, qg);
			chol_pos += np;
		}

		ProfiledResult res;

		// For NB, the element after the Cholesky params is log(θ_nb).
		if (fam.name == "negbin")
		{
			double theta_nb = std::exp(theta[n_chol]);
			auto fam_nb = Family::negbin(theta_nb);
			res = solve_pirls(D_inv, log_det_Dg, fam_nb, Xm, ym, lay, n, p, beta_init, last_u, priors, coef_names, off_ptr);
		}
		else if (fam.name == "beta")
		{
			double phi_beta = std::exp(theta[n_chol]);
			auto fam_beta = Family::beta(phi_beta);
			res = solve_pirls(D_inv, log_det_Dg, fam_beta, Xm, ym, lay, n, p, beta_init, last_u, priors, coef_names, off_ptr);
		}
		else if (fam.name == "student")
		{
			double sigma_t = std::exp(theta[n_chol]);
			double nu_t = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
			auto fam_t = Family::student(sigma_t, nu_t);
			res = solve_pirls(D_inv, log_det_Dg, fam_t, Xm, ym, lay, n, p, beta_init, last_u, priors, coef_names, off_ptr);
		}
		else
		{
			res = solve_pirls(D_inv, log_det_Dg, fam, Xm, ym, lay, n, p, beta_init, last_u, priors, coef_names, off_ptr);
		}

		double nll = res.laplace_nll;

		// Variance-component priors.
		if (priors)
		{
			std::vector<Eigen::MatrixXd> D_cov(lay.G);
			for (intptr_t g = 0; g < lay.G; g++)
				D_cov[g] = D_inv[g].inverse();

			nll -= variance_prior_log_density(D_cov, *priors, lay);

			// Student-t dispersion priors (Site 1 of 3 — see invariant block
			// at student_nu_prior_log_density). σ uses priors.residual; ν
			// uses priors.student_nu (default Gamma(2.0, 0.1); see
			// prior.hpp for the choice between Uniform and Gamma).
			// Each carries its
			// log-Jacobian for the log-space parameterisation.
			//
			// This is the UPSTREAM site: it is what makes the optimizer
			// converge to the with-prior MAP rather than the no-prior MAP.
			// Sites (2) and (3) are required to keep the Hessian and the
			// CCD reweighting consistent with this MAP.
			//
			// ν is clamped to [NU_MIN, NU_MAX] before the prior call to match the
			// existing family-evaluation clamp pattern. The optimisers that
			// call this objective are box-constrained on log ν (see Box)
			// and never evaluate it outside [log NU_MIN, log NU_MAX], where
			// the clamp would make it flat; inside, the clamp is a no-op.
			if (fam.name == "student")
			{
				double sigma_t = std::exp(theta[n_chol]);
				double nu_t    = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
				nll -= student_sigma_prior_log_density(sigma_t, *priors);
				nll -= student_nu_prior_log_density(nu_t, *priors);
			}
			// NB θ and beta φ: their Gamma priors, with the Jacobian of log.
			if (fam.name == "negbin" || fam.name == "beta")
				nll -= dispersion_prior_log_density(fam, theta[n_chol], *priors);
		}

		// ── Student-t: replace IRLS log_det_Huu with observed-Hessian ──
		//
		// solve_pirls computes res.laplace_nll using IRLS / Fisher-info
		// weights for both the inner û solve AND the outer ½ log|H_uu|.
		// For canonical-link exponential-family models (Gaussian,
		// Poisson with log link, binomial with logit link), w_PIRLS
		// coincides with the observed Hessian, so the Laplace
		// approximation is correct as computed.  (The negative binomial,
		// whose log link is not canonical, and the beta family, not an
		// exponential family, have their own observed weights, applied
		// inside solve_pirls / solve_u_given_beta:
		// Family::observed_weights; audit A3b-F3.)
		// For Student-t — which is not an exponential
		// family — w_PIRLS differs from the observed Hessian at every
		// observation, even at the mode, by the (νσ²−r²) factor in the
		// numerator.  Without correction, the surface the outer L-BFGS
		// minimises is biased (most strongly at small ν, where the
		// outlier mass with |r| > σ√ν makes the two weight forms
		// diverge most), so σ̂ is systematically inflated and ν̂
		// systematically biased upward relative to glmmTMB / TMB.
		//
		// We therefore replace the IRLS Laplace term with the observed-
		// Hessian (hybrid: exact where PD, Fisher-info fallback
		// otherwise) form at the converged μ̂.  This makes the
		// converged (β̂, θ̂, σ̂, ν̂) self-consistent with the reported
		// logLik and matches glmmTMB.
		//
		// Coordination invariant. The same hybrid correction is applied
		// at three sites; they must stay in sync:
		//   (1) here                          (outer frequentist optimizer)
		//   (2) LaplaceJointObjective::eval   (Phase 2 joint, line ~2207)
		//   (3) eval_pirls_grid_point         (Bayesian CCD grid, line ~3287)
		// The post-fit logLik block at line ~7831 also applies the same
		// correction; because (1) is now the optimizer objective, that
		// post-fit block collapses to a no-op at convergence and exists
		// as a safety net + reporter of model.laplace_method.
		// Removing this block here without removing the others would
		// re-introduce the bias the post-fit correction is designed to
		// catch, but the optimizer would converge on a different MLE
		// than the reported logLik — silent disagreement.
		//
		// Cost: two extra log-det evaluations per outer eval. For
		// typical phonetic data this is microseconds — invisible
		// against the PIRLS solve itself.
		//
		// Stability: the hybrid helper falls back to the always-PD
		// Fisher form when H_uu becomes non-PD, so the objective
		// stays finite throughout the L-BFGS trajectory. The inner û
		// iteration still uses IRLS weights — only the outer
		// ½ log|H_uu| is corrected here.
		std::optional<StudentLaplaceTerm> student_term;
		if (fam.name == "student" && lay.J_total > 0)
		{
			double sigma_t = std::exp(theta[n_chol]);
			double nu_t    = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
			double nu_sigma2 = nu_t * sigma_t * sigma_t;

			Eigen::VectorXd w_irls(n);
			for (intptr_t i = 0; i < n; i++) {
				double r = ym[i] - res.mu[i];
				w_irls[i] = (nu_t + 1.0) / (nu_sigma2 + r * r);
			}
			double log_det_irls = full_log_det_H(w_irls, D_inv, lay, n);

			LaplaceMethod method;
			double log_det_hybrid = student_full_log_det_H_hybrid(
			    ym, res.mu, sigma_t, nu_t, D_inv, lay, n, method);

			nll += 0.5 * (log_det_hybrid - log_det_irls);
			student_term = StudentLaplaceTerm{log_det_hybrid, method};
		}

		// Bayesian fits: β in the Laplace approximation with u, so that
		// this is −log p(θ | y) (audit A5a-F3; see beta_schur_log_det). The
		// same function gives the weights of the grid
		// (eval_pirls_grid_point). Frequentist fits (no priors) unchanged.
		if (priors && coef_names && std::isfinite(nll) && nll < 1e9)
		{
			const bool st = (fam.name == "student");
			nll += bayes_fixed_effects_term(res, fam,
			                                st ? std::exp(theta[n_chol]) : 0.0,
			                                st ? std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX) : 0.0,
			                                student_term ? &*student_term : nullptr,
			                                ym, Xm, D_inv, lay, n, p, *priors, *coef_names);
		}

		last_u = std::move(res.u);
		return nll;
	}
};


// =====================================================================
// Phase 2 joint (β, θ) objective for non-Gaussian GLMMs
// =====================================================================
//
// After Phase 1 converges (PIRLS profiles β out, Newton over θ only),
// Phase 2 re-optimizes (β, θ) jointly with u profiled out via u-only
// IRLS. This matches the joint optimization done by lme4/glmmTMB.
// Phase 2 is only needed for non-Gaussian families (for Gaussian,
// the working weights are constant and ∂log|H|/∂β = 0). Frequentist fits
// only: the posterior of θ in a Bayesian fit has β integrated out (audit
// A5a-F3), and its mode is Phase 1's (see PirlsObjective::eval).
//
// Outer parameter vector: phi = [β (p), θ_chol (n_chol), log(disp)...]

struct LaplaceJointObjective
{
	const Family &fam;
	const Eigen::Map<Matrix<double>> &Xm;
	const Eigen::Map<ColVector<double>> &ym;
	const GroupLayout &lay;
	intptr_t n, p, n_chol;
	const PriorSpec *priors;
	const Array<String> *coef_names;
	const Eigen::VectorXd *off_ptr = nullptr;

	mutable Eigen::VectorXd last_u;
	// Evaluations whose Laplace log-determinant used the observed
	// information, and the working weights as the fallback when the
	// observed matrix was not positive definite (Student t, beta): a
	// switch between the two among the points of a finite-difference
	// Hessian makes the function differentiated discontinuous.
	mutable long n_laplace_exact = 0, n_laplace_fallback = 0;

	double eval(const Eigen::VectorXd &phi) const
	{
		Eigen::VectorXd beta = phi.head(p);

		// Unpack Cholesky → D_inv, log_det_Dg
		std::vector<Eigen::MatrixXd> D_inv(lay.G);
		std::vector<double> log_det_Dg(lay.G);
		intptr_t chol_pos = 0;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t qg = lay.q[g];
			intptr_t np = n_chol_params(qg);
			Eigen::MatrixXd L = unpack_cholesky(phi.data() + p + chol_pos, qg);
			D_inv[g] = cholesky_to_precision(L);
			log_det_Dg[g] = log_det_D(phi.data() + p + chol_pos, qg);
			chol_pos += np;
		}

		Family fam_used = fam;
		if (fam.name == "negbin")
		{
			double theta_nb = std::exp(phi[p + n_chol]);
			fam_used = Family::negbin(theta_nb);
		}
		else if (fam.name == "beta")
		{
			double phi_beta = std::exp(phi[p + n_chol]);
			fam_used = Family::beta(phi_beta);
		}
		else if (fam.name == "student")
		{
			double sigma_t = std::exp(phi[p + n_chol]);
			double nu_t = std::clamp(std::exp(phi[p + n_chol + 1]), NU_MIN, NU_MAX);
			fam_used = Family::student(sigma_t, nu_t);
		}

		auto res = solve_u_given_beta(D_inv, log_det_Dg, fam_used,
		                               Xm, ym, lay, n, p, beta, last_u, off_ptr);
		double nll;
		if (std::isfinite(res.laplace_nll))
		{
			last_u = std::move(res.u);
			nll = res.laplace_nll;
			if (res.laplace_method == "exact") n_laplace_exact++;
			else if (res.laplace_method == "fisher_info") n_laplace_fallback++;
		}
		else
		{
			return 1e30;  // reject this step
		}

		// Prior contributions (β is an explicit outer parameter here).
		if (priors)
		{
			if (coef_names)
				nll += fixed_prior_nll(beta, *priors, *coef_names, p);

			std::vector<Eigen::MatrixXd> D_cov(lay.G);
			for (intptr_t g = 0; g < lay.G; g++)
				D_cov[g] = D_inv[g].inverse();

			nll -= variance_prior_log_density(D_cov, *priors, lay);

			// Student-t dispersion priors (Site 2 of 3 — see invariant
			// block at student_nu_prior_log_density). Must match what
			// PirlsObjective::eval (Site 1) applies, or the Hessian
			// computed here disagrees with the MAP found upstream.
			//
			// (Bayesian fits no longer evaluate this objective: Phase 2
			// is skipped and no_re_bayesian_laplace uses Site 1, audit
			// A5a-F3. The priors stay, so that the function is the joint
			// posterior of (β, θ) if it is ever called with them.)
			//
			// ν is clamped to [NU_MIN, NU_MAX] for the same reason as Site 1 —
			// see the comment there. When saved_theta lies on or near a
			// bound, the FD Hessians computed on this objective (post-fit
			// no-RE path, h=1e-3; full-Laplace vcov) move their stencil
			// inside the box (compute_fd_hessian with a Box), so they never
			// mix the flat clamped region into the curvature.
			if (fam.name == "student")
			{
				double sigma_t = std::exp(phi[p + n_chol]);
				double nu_t    = std::clamp(std::exp(phi[p + n_chol + 1]), NU_MIN, NU_MAX);
				nll -= student_sigma_prior_log_density(sigma_t, *priors);
				nll -= student_nu_prior_log_density(nu_t, *priors);
			}
			if (fam.name == "negbin" || fam.name == "beta")
				nll -= dispersion_prior_log_density(fam, phi[p + n_chol], *priors);
		}

		// ── Student-t: observed-Hessian Laplace correction ────────────
		//
		// solve_u_given_beta returns laplace_nll using IRLS log_det_Huu;
		// for Student-t this differs from the observed-Hessian form
		// glmmTMB uses, by an amount that varies with ν and σ.  Phase 2
		// (which runs for Student-t, see "Phase 2" in the mixed_model
		// body) and the full-Laplace vcov both evaluate this objective,
		// so it must minimise the same hybrid-Laplace NLL that
		// PirlsObjective::eval does: otherwise Phase 2 would move to a
		// different optimum than the one Phase 1 scored θ against.
		//
		// Coordination invariant: same hybrid correction at three
		// sites, must stay in sync — see the invariant block in
		// PirlsObjective::eval (line ~2048) for the full list.
		if (fam.name == "student" && lay.J_total > 0)
		{
			double sigma_t = fam_used.sigma;
			double nu_t    = fam_used.nu;
			double nu_sigma2 = nu_t * sigma_t * sigma_t;

			// res.mu was computed by solve_u_given_beta at the
			// converged inner û; re-derive r from ym.
			Eigen::VectorXd w_irls(n);
			for (intptr_t i = 0; i < n; i++) {
				double r = ym[i] - res.mu[i];
				w_irls[i] = (nu_t + 1.0) / (nu_sigma2 + r * r);
			}
			double log_det_irls = full_log_det_H(w_irls, D_inv, lay, n);

			LaplaceMethod method;
			double log_det_hybrid = student_full_log_det_H_hybrid(
			    ym, res.mu, sigma_t, nu_t, D_inv, lay, n, method);
			if (method == LaplaceMethod::Exact) n_laplace_exact++; else n_laplace_fallback++;

			nll += 0.5 * (log_det_hybrid - log_det_irls);
		}

		return nll;
	}
};


// =====================================================================
// Newton optimizer
// =====================================================================
//
// For small outer dimensions (typically 2–10 parameters in phonetics
// models) full Newton (exact Hessian via finite differences of the
// objective, Armijo backtracking) converges in 5–15 iterations to
// machine precision.  (nlminb, the default optimizer of glmmTMB, is not a
// full Newton method: it is the PORT quasi-Newton routine with bounds.)
// L-BFGS is designed for thousands of parameters and is unreliable for
// these low-dimensional surfaces.
//
// The Objective type must provide: double eval(const Eigen::VectorXd &) const

// ---------------------------------------------------------------------
// Box constraints on outer parameters
// ---------------------------------------------------------------------
//
// Student-t ν is optimised as log ν and restricted to [NU_MIN, NU_MAX]
// (student_bounds.hpp). The objectives evaluate the family at
// clamp(exp(log ν), NU_MIN, NU_MAX), so outside the box they are exactly
// flat in that coordinate: an unconstrained optimiser whose iterate lands
// there sees a zero gradient and stops, reporting convergence on the
// bound while the likelihood still rises inside it (audit A1-F1). The
// bound is therefore given to the optimisers instead: iterates are
// projected onto the box, finite-difference stencils are moved inside it
// (no point outside is ever evaluated), and a coordinate on a bound is
// held there only while the gradient points out of the box (projected
// gradient). A point on a bound is then accepted only when the one-sided
// derivative says that the objective decreases outwards.
//
// Unbounded coordinates have lo = −∞, hi = +∞; a null Box* means no
// constraint at all, and every optimiser then runs exactly as before.
struct Box
{
	Eigen::VectorXd lo, hi;

	bool bounded(intptr_t j) const { return std::isfinite(lo[j]) || std::isfinite(hi[j]); }

	Eigen::VectorXd project(const Eigen::VectorXd &x) const { return x.cwiseMax(lo).cwiseMin(hi); }

	// Centre of a central-difference stencil of half-width h along
	// coordinate j that keeps both points inside the box.
	double fd_centre(intptr_t j, double x, double h) const
	{
		double a = lo[j] + h, b = hi[j] - h;
		if (a > b) return 0.5 * (lo[j] + hi[j]);
		return std::clamp(x, a, b);
	}

	// Coordinate j is on a bound and the gradient g of the objective
	// (which is minimised) points out of the box.
	bool active(intptr_t j, double x, double g) const
	{
		return (x <= lo[j] && g > 0) || (x >= hi[j] && g < 0);
	}
};

// Box with log ν (coordinate nu_index) restricted to [log NU_MIN, log NU_MAX].
static Box student_nu_box(intptr_t dim, intptr_t nu_index)
{
	constexpr double inf = std::numeric_limits<double>::infinity();
	Box b;
	b.lo = Eigen::VectorXd::Constant(dim, -inf);
	b.hi = Eigen::VectorXd::Constant(dim, inf);
	b.lo[nu_index] = LOG_NU_MIN;
	b.hi[nu_index] = LOG_NU_MAX;
	return b;
}

// Objective values at or above this are rejected points, not values: the
// inner solvers return 1e10 (solve_pirls) or 1e30 (solve_u_given_beta,
// LaplaceJointObjective, the prior barriers) when they cannot evaluate a
// point, and the grid code gives zero weight to anything above 1e9. Such a
// value, or a non-finite one, must never be accepted by an optimiser nor
// leave it as a result (audit A3b-F4).
constexpr double OBJECTIVE_REJECT = 1e9;

static inline bool objective_valid(double f)
{
	return std::isfinite(f) && f < OBJECTIVE_REJECT;
}

// The smallest change of an objective f (a negative log-likelihood, in
// log-likelihood units) that the optimisers treat as real: `abs_tol`, or
// the rounding level of f, 1e-12 |f|, when that is larger. A difference of
// log-likelihoods is an absolute quantity: the tolerances used to be
// relative to |f| (1e-8 |f| for restarts and descent probes, 1e-10 |f| for
// the L-BFGS function-change rule), which grows with the number of
// observations: with 30,000 observations (|f| = 46,000) a crossed
// random-intercept fit stopped 2.7e-5 below the maximum, its speaker SD
// 8e-4 too small, reported as converged. Only the floor is relative.
static inline double objective_tol(double f, double abs_tol)
{
	return std::max(abs_tol, 1e-12 * std::abs(f));
}

// Thrown by the optimisers when not even the starting point can be
// evaluated. mixed_model() turns it into a message that fits the kind of
// fit (frequentist or Bayesian).
struct OptimizerFailure : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

struct NewtonResult
{
	Eigen::VectorXd theta;
	double fx = 0.0;
	int niter = 0;
	bool converged = false;
	const char *optimizer = "";   // "newton" or "lbfgs"; set by the optimizer.
};

template<typename Objective>
static NewtonResult newton_optimize(const Objective &obj,
                                     Eigen::VectorXd theta,
                                     int max_iter = 200,
                                     double grad_tol = 1e-8,
                                     FittingCallback progress = nullptr,
                                     double h_scale_hint = 0,
                                     const Box *box = nullptr)
{
	intptr_t dim = theta.size();
	NewtonResult res;
	res.converged = false;
	res.optimizer = "newton";
	if (box) theta = box->project(theta);
	res.fx = obj.eval(theta);
	if (!theta.allFinite() || !objective_valid(res.fx))
		throw OptimizerFailure("the objective cannot be evaluated at the starting point");
	int stall_count = 0;
	int noise_count = 0;

	// Finite-difference step scale.  When h_scale_hint > 0, use it directly
	// (the caller knows the noise floor of the objective).  Otherwise, use
	// dimension-dependent defaults for objectives with negligible noise
	// (e.g. Gaussian Henderson, which is solved exactly).
	double h_scale = (h_scale_hint > 0) ? h_scale_hint
	               : (dim <= 3) ? 1e-4 : 1e-3;

	for (int iter = 0; iter < max_iter; iter++)
	{
		// ── Gradient and Hessian from function values ─────────────
		//
		// For dim=3 this needs 1 + 2*3 + 4*3 = 19 function evals,
		// each of which is a fast profiled inner solve.

		double f0 = res.fx;

		// Per-dimension step sizes, forward/backward function values.
		// The stencil is centred on θ, except that with a box a bounded
		// coordinate within h of its bound is centred inside (gradient
		// and Hessian then come from a point O(h) away, which is all an
		// optimiser needs, and nothing outside the box is evaluated).
		std::vector<double> h(dim), fp(dim), fm(dim);
		Eigen::VectorXd centre = theta;
		for (intptr_t j = 0; j < dim; j++)
		{
			h[j] = h_scale * std::max(std::abs(theta[j]), 1.0);
			if (box && box->bounded(j)) centre[j] = box->fd_centre(j, theta[j], h[j]);
		}
		const double fc = (centre == theta) ? f0 : obj.eval(centre);
		for (intptr_t j = 0; j < dim; j++)
		{
			Eigen::VectorXd tp = centre, tm = centre;
			tp[j] += h[j];
			tm[j] -= h[j];
			fp[j] = obj.eval(tp);
			fm[j] = obj.eval(tm);
			// A neighbour that cannot be evaluated is replaced by the
			// linear extrapolation from the other side (one-sided gradient,
			// no curvature), or by the centre if neither side is usable.
			const bool vp = objective_valid(fp[j]), vm = objective_valid(fm[j]);
			if (!vp && vm) fp[j] = 2.0 * fc - fm[j];
			else if (vp && !vm) fm[j] = 2.0 * fc - fp[j];
			else if (!vp && !vm) fp[j] = fm[j] = fc;
		}

		Eigen::VectorXd grad(dim);
		Eigen::MatrixXd H(dim, dim);

		for (intptr_t j = 0; j < dim; j++)
		{
			grad[j] = (fp[j] - fm[j]) / (2.0 * h[j]);
			H(j, j) = (fp[j] - 2.0 * fc + fm[j]) / (h[j] * h[j]);
		}

		// Off-diagonal: H_{jk} = (f++ − f+− − f−+ + f−−) / (4 h_j h_k)
		for (intptr_t j = 0; j < dim; j++)
		{
			for (intptr_t k = j + 1; k < dim; k++)
			{
				Eigen::VectorXd tpp = centre, tpm = centre, tmp = centre, tmm = centre;
				tpp[j] += h[j]; tpp[k] += h[k];
				tpm[j] += h[j]; tpm[k] -= h[k];
				tmp[j] -= h[j]; tmp[k] += h[k];
				tmm[j] -= h[j]; tmm[k] -= h[k];

				double val = (obj.eval(tpp) - obj.eval(tpm)
				              - obj.eval(tmp) + obj.eval(tmm))
				             / (4.0 * h[j] * h[k]);
				if (!std::isfinite(val) || std::abs(val) * h[j] * h[k] >= OBJECTIVE_REJECT)
					val = 0.0;   // a corner could not be evaluated
				H(j, k) = val;
				H(k, j) = val;
			}
		}

		// ── Convergence check ────────────────────────────────────
		// Parameters below boundary_min are at the edge of the parameter
		// space (log σ → −∞, i.e. σ → 0); the gradient there doesn't
		// converge to 0 because the optimum is at −∞ on the log scale.
		// Convergence is checked only on the free (interior) parameters.
		// With a box, a coordinate held on its bound (gradient pointing
		// outwards) is excluded likewise: the projected gradient is zero
		// there.
		std::vector<bool> held(dim, false);
		if (box)
			for (intptr_t j = 0; j < dim; j++)
				held[j] = box->active(j, theta[j], grad[j]);
		{
			double grad_norm_free = 0;
			for (intptr_t j = 0; j < dim; j++)
			{
				bool at_boundary = (theta[j] < -10.0 && grad[j] > 0);
				if (!at_boundary && !held[j]) {
					grad_norm_free += grad[j] * grad[j];
				}
			}
			grad_norm_free = std::sqrt(grad_norm_free);

			if (grad_norm_free < grad_tol)
			{
				res.converged = true;
				res.theta = theta;
				res.niter = iter;
				return res;
			}
		}

		// ── Newton direction: −H⁻¹g ─────────────────────────────
		//
		// Fast path: if H is positive-definite, solve via LDLT (O(d³/3)).
		//
		// Slow path: if H is indefinite — which happens when the FD Hessian
		// picks up negative curvature from noise near a ridge, or when the
		// true objective surface is genuinely non-convex away from the
		// optimum — use Levenberg-Marquardt damping via eigenvalue
		// clamping.  Decompose H = V Λ V', floor each eigenvalue at a
		// positive value, and reconstruct the step as
		//     s = -V diag(1/Λ_clamped) V' g.
		// This preserves the correct step direction in all curvature-PD
		// directions and regularizes only those that are noisy or negative.
		// Steepest descent (the previous fallback) ignores all curvature
		// information and zig-zags along narrow valleys; LM damping keeps
		// whatever curvature is reliable.
		//
		// The floor 1e-8 × max|Λ| is conservative: it imposes LM damping
		// only when an eigenvalue falls 8 orders of magnitude below the
		// largest (genuinely degenerate or noise-driven), leaving well-
		// scaled directions untouched.
		// Held coordinates do not move: the step is the Newton step of the
		// free coordinates (their rows and columns are replaced by the
		// identity, with a zero gradient).
		Eigen::VectorXd grad_free = grad;
		if (box)
		{
			for (intptr_t j = 0; j < dim; j++)
			{
				if (!held[j]) continue;
				H.row(j).setZero();
				H.col(j).setZero();
				H(j, j) = 1.0;
				grad_free[j] = 0.0;
			}
		}
		Eigen::VectorXd step;
		{
			Eigen::LDLT<Eigen::MatrixXd> ldlt(H);
			if (ldlt.info() == Eigen::Success && ldlt.isPositive()) {
				step = -ldlt.solve(grad_free);
			} else {
				Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
				if (eig.info() == Eigen::Success)
				{
					Eigen::VectorXd evals = eig.eigenvalues();
					Eigen::MatrixXd V = eig.eigenvectors();
					double max_abs = evals.cwiseAbs().maxCoeff();
					double floor_val = std::max(1e-8 * max_abs, 1e-12);
					for (intptr_t j = 0; j < evals.size(); j++) {
						if (evals[j] < floor_val) evals[j] = floor_val;
					}
					Eigen::VectorXd g_rot = V.transpose() * grad_free;
					Eigen::VectorXd s_rot = -g_rot.array() / evals.array();
					step = V * s_rot;
				}
				else
				{
					// Eigendecomposition failed (extreme pathology); fall
					// back to steepest descent as a last resort.
					step = -grad_free * (1.0 / grad_free.norm());
				}
			}
		}

		// ── Backtracking line search (Armijo) ────────────────────
		double alpha = 1.0;
		double slope = grad_free.dot(step);

		// If slope ≥ 0 the step is not a descent direction
		if (slope >= 0) {
			step = -grad_free * (1.0 / grad_free.norm());
			slope = grad_free.dot(step);
		}

		for (int ls = 0; ls < 30; ls++)
		{
			Eigen::VectorXd theta_new = theta + alpha * step;
			// With a box: projected step, and the sufficient decrease is
			// measured along the step actually taken.
			if (box) theta_new = box->project(theta_new);
			double expected = box ? grad.dot(theta_new - theta) : alpha * slope;
			double fx_new = obj.eval(theta_new);
			if (fx_new <= f0 + 1e-4 * expected)
			{
				theta = theta_new;
				res.fx = fx_new;
				break;
			}
			alpha *= 0.5;
			if (ls == 29)
			{
				// Line search stalled — accept current best, unless the
				// objective cannot be evaluated there (then stay put).
				Eigen::VectorXd theta_try = theta + alpha * step;
				if (box) theta_try = box->project(theta_try);
				const double f_try = obj.eval(theta_try);
				if (theta_try.allFinite() && objective_valid(f_try))
				{
					theta = theta_try;
					res.fx = f_try;
				}
			}
		}

		// ── Function-value stall detection ───────────────────────
		// If the nll hasn't decreased meaningfully in 5 consecutive
		// iterations, declare convergence: by more than 1e-10 in
		// log-likelihood units (or its rounding level, objective_tol; it was
		// a change of 1e-8 (1 + |f|), which grows with n). An iteration that
		// moves the objective up or down by its noise (an objective known to
		// fewer digits, as when the residual variance is tiny) counts as no
		// decrease, so that such a fit stops rather than run to max_iter.
		if (f0 - res.fx < objective_tol(f0, 1e-10))
		{
			stall_count++;
			if (stall_count >= 5)
			{
				res.converged = true;
				res.theta = theta;
				res.niter = iter;
				return res;
			}
		}
		else
		{
			stall_count = 0;
		}
		// An objective known to fewer digits than that (noise above 1e-10,
		// as when the residual variance is tiny) never satisfies the rule
		// above: Newton then moves in its noise until max_iter. Newton
		// converges quadratically, so twenty consecutive changes each below
		// 1e-8 (1 + |f|) are noise, not progress, and it stops too (the fit
		// is then judged by checked_optimize's restart rule).
		if (std::abs(f0 - res.fx) < 1e-8 * (1.0 + std::abs(f0)))
		{
			if (++noise_count >= 20)
			{
				res.converged = true;
				res.theta = theta;
				res.niter = iter;
				return res;
			}
		}
		else
		{
			noise_count = 0;
		}

		// Report progress.
		if (progress && iter % 5 == 0)
			progress(iter, max_iter);
	}

	if (progress) progress(max_iter, max_iter);
	res.theta = theta;
	res.niter = max_iter;
	return res;
}


// =====================================================================
// L-BFGS optimizer (for large-dim outer problems)
// =====================================================================
//
// For outer dimensions above ~15, Newton's finite-difference Hessian
// becomes the dominant cost: each iteration requires 1 + 2d + 4·d(d−1)/2
// function evaluations (so 1 + 2·20 + 380 = 421 for d = 20), each of
// which is a full inner solve.  L-BFGS trades the exact local Hessian
// for a low-rank secant approximation built from gradient history, which
// makes each iteration O(d) rather than O(d²).  For smooth, well-scaled
// objectives — which the Laplace marginal NLL is away from the boundary
// — L-BFGS converges in a comparable number of iterations to Newton.
//
// The gradient is computed by central finite differences; for an
// objective that is already O(d) evaluations per gradient, this is the
// same regime as L-BFGS with analytical gradients.
//
// Reference: Nocedal & Wright (2006), Numerical Optimization, §7.2.

template<typename Objective>
class LBfgsFdWrapper
{
public:
	LBfgsFdWrapper(const Objective &obj, double h_scale,
	               FittingCallback progress, int max_iter,
	               const Box *box = nullptr)
		: obj_(obj), h_scale_(h_scale),
		  progress_(progress), max_iter_(max_iter), box_(box) {}

	double operator()(const Eigen::VectorXd &theta, Eigen::VectorXd &grad)
	{
		// A point that cannot be evaluated is a failed trial step: +∞ makes
		// both line searches (Nocedal-Wright, Moré-Thuente) backtrack. A NaN
		// would not (every comparison with it is false, so it passes the
		// sufficient-decrease test) and was how iterates became NaN
		// (audit A3a-F2).
		if (!theta.allFinite())
		{
			grad.setZero();
			return std::numeric_limits<double>::infinity();
		}
		double f0 = obj_.eval(theta);
		if (!objective_valid(f0))
		{
			grad.setZero();
			return std::numeric_limits<double>::infinity();
		}
		if (f0 < best_f_)
		{
			best_f_ = f0;
			best_x_ = theta;
		}
		intptr_t dim = theta.size();
		for (intptr_t j = 0; j < dim; j++)
		{
			double h = h_scale_ * std::max(std::abs(theta[j]), 1.0);
			Eigen::VectorXd tp = theta, tm = theta;
			// With a box, a bounded coordinate's stencil is moved inside
			// it (see Box): the one-sided information is what L-BFGS-B
			// needs to decide whether to leave the bound.
			double c = (box_ && box_->bounded(j)) ? box_->fd_centre(j, theta[j], h) : theta[j];
			tp[j] = c + h;
			tm[j] = c - h;
			const double fp = obj_.eval(tp), fm = obj_.eval(tm);
			const bool vp = objective_valid(fp), vm = objective_valid(fm);
			if (vp && vm)
				grad[j] = (fp - fm) / (2.0 * h);
			else if (vp && tp[j] != theta[j])
				grad[j] = (fp - f0) / (tp[j] - theta[j]);
			else if (vm && tm[j] != theta[j])
				grad[j] = (f0 - fm) / (theta[j] - tm[j]);
			else
				grad[j] = 0.0;   // no usable neighbour on either side
		}
		// Progress reporting: LBFGSpp has no per-iteration callback, so we
		// fire progress from inside the functor.  Each call corresponds to
		// one gradient evaluation (typically 1 per L-BFGS iteration plus a
		// few per line search).  We report call_count/3 as an approximate
		// iteration count, capped at max_iter — this keeps the status bar
		// moving without overshooting when the optimizer stalls.
		call_count_++;
		if (progress_)
		{
			int approx_iter = std::min((int)(call_count_ / 3), max_iter_);
			progress_(approx_iter, max_iter_);
		}
		return f0;
	}

	int call_count() const { return call_count_; }

	// Lowest valid objective value seen at a point where the gradient was
	// taken (every iterate and every line-search trial), and that point.
	double best_f() const { return best_f_; }
	const Eigen::VectorXd &best_x() const { return best_x_; }

private:
	const Objective &obj_;
	double h_scale_;
	FittingCallback progress_;
	int max_iter_;
	const Box *box_;
	int call_count_ = 0;
	double best_f_ = std::numeric_limits<double>::infinity();
	Eigen::VectorXd best_x_;
};

template<typename Objective>
static NewtonResult lbfgs_optimize(const Objective &obj,
                                    Eigen::VectorXd theta,
                                    int max_iter,
                                    double grad_tol,
                                    FittingCallback progress,
                                    double h_scale_hint,
                                    const Box *box = nullptr)
{
	NewtonResult res;
	res.converged = false;
	res.optimizer = "lbfgs";

	double h_scale = (h_scale_hint > 0) ? h_scale_hint
	               : (theta.size() <= 3 ? 1e-4 : 1e-3);

	LBFGSpp::LBFGSParam<double> param;

	// Primary stopping criterion: relative gradient norm.  LBFGSpp stops
	// when ‖∇‖ < epsilon × max(1, ‖θ‖).  Newton uses absolute ‖∇‖ < grad_tol.
	// For typical θ norms of 3–10 on log-scale, setting epsilon = grad_tol
	// gives effective absolute tolerance 3–10 × grad_tol — slightly looser
	// than Newton, but well below the AIC-sensitivity threshold (noise in
	// log-likelihood from either optimizer is O(ε²) ≈ 1e-16, vs meaningful
	// ΔAIC > 2).
	param.epsilon = grad_tol;

	// Secondary stopping criterion: function-value change over `past`
	// iterations.  At very tight gradient tolerances the line search
	// can fail because sufficient-decrease is unachievable given the
	// floating-point resolution of the objective (~1e-14 relative).  The
	// function-value criterion handles this case: if the objective hasn't
	// changed by more than 1e-8 in log-likelihood units (or its rounding
	// level, objective_tol) over 3 consecutive iterations, we're at the
	// optimum regardless of what the gradient norm says. LBFGSpp's test is
	// relative to max(|f|, 1), so delta is set below from f at the start.
	// (It was 1e-10 relative: 4.6e-6 in log-likelihood at |f| = 46,000,
	// where L-BFGS was still gaining 2.7e-5.)
	param.past = 3;

	param.max_iterations = max_iter;
	param.m = 10;  // memory size (history length)

	LBfgsFdWrapper<Objective> wrapper(obj, h_scale, progress, max_iter, box);

	// The starting point must be valid: the line searches need a finite
	// f(x0) to compare trial points with.
	{
		Eigen::VectorXd x0 = box ? box->project(theta) : theta;
		const double f_start = x0.allFinite() ? obj.eval(x0) : std::numeric_limits<double>::quiet_NaN();
		if (!objective_valid(f_start))
			throw OptimizerFailure("the objective cannot be evaluated at the starting point");
		param.delta = objective_tol(f_start, 1e-8) / std::max(1.0, std::abs(f_start));
	}

	double fx = 0.0;
	int niter = 0;
	bool threw = false;
	try {
		if (box)
		{
			// Bounded problem (Student-t log ν): L-BFGS-B, which projects
			// onto the box and stops on the projected gradient, with the
			// same stopping rules as the unbounded solver below.
			LBFGSpp::LBFGSBParam<double> bparam;
			bparam.epsilon = param.epsilon;
			bparam.past = param.past;
			bparam.delta = param.delta;
			bparam.max_iterations = param.max_iterations;
			bparam.m = param.m;
			LBFGSpp::LBFGSBSolver<double> bsolver(bparam);
			theta = box->project(theta);
			niter = bsolver.minimize(wrapper, theta, fx, box->lo, box->hi);
		}
		else
		{
			LBFGSpp::LBFGSSolver<double> solver(param);
			niter = solver.minimize(wrapper, theta, fx);
		}
		if (niter < 1) niter = 1;
		res.converged = (niter < max_iter);
	}
	catch (const std::exception &) {
		// Common exception source: line search failure near convergence,
		// where function-value differences are below floating-point
		// resolution.  The iterate at this point is typically optimal —
		// LBFGSpp just can't formally certify it because the Armijo
		// condition can't be distinguished from noise.  We classify
		// empirically in the block below: probe for descent directions
		// at coordinate perturbations of size h_scale.  If no perturbation
		// decreases f beyond the noise floor, declare convergence.
		threw = true;
	}

	// The result is the best valid point the optimiser evaluated. After
	// an exception, LBFGSpp leaves x at the last trial point of the failed
	// line search, which may be a rejected one (audit A3b-F4: a fit
	// returned with the rejection value 1e30 as its objective); and a
	// trial point can be lower than the last accepted iterate.
	if (wrapper.best_x().size() == theta.size())
	{
		const bool final_ok = theta.allFinite() && objective_valid(fx);
		if (threw || !final_ok || wrapper.best_f() < fx)
		{
			theta = wrapper.best_x();
			fx = wrapper.best_f();
		}
	}

	if (threw)
	{
		// Classify the exception as genuine non-convergence or spurious
		// line-search failure near the optimum.  Two independent tests
		// are computed from the same 2·dim evaluations used for FD
		// gradient:
		//
		//   (a) Descent probe: at each coordinate j, evaluate f at
		//       θ ± h·e_j.  At a local minimum, neither probe decreases
		//       f by more than the objective's evaluation noise floor,
		//       because pure curvature contributes +½h²·H_jj (positive).
		//       A genuinely non-converged θ with gradient g_j has linear
		//       response ±h·g_j, so at least one of the 2·dim probes
		//       produces a measurable decrease.  This test is robust:
		//       it compares function values on the same evaluation
		//       scale, so the signal is h·|g_j| against h²·|H_jj| —
		//       a factor 1/h separation, ≈ 100× at h_scale = 1e-2.
		//
		//   (b) Legacy FD gradient norm ‖∇f‖ < 1000·grad_tol.  Kept as
		//       a fallback when descent probing is inconclusive, but no
		//       longer the primary criterion: FD gradient noise scales
		//       as σ_f / h ≈ 1e-10·|f| / h, which with h_scale = 1e-2
		//       and |f| ~ 1e4 exceeds 1e-5 even at the exact optimum.
		//       This was the source of spurious non-convergence flags
		//       in Poisson/NB GLMMs where point estimates matched the
		//       reference implementation to 4 decimal places.
		//
		// Convergence is declared if EITHER test passes.  False-positive
		// rate is limited by the descent_tol threshold (1e-9 in
		// log-likelihood units, or the rounding level of f: objective_tol;
		// it was 1e-8 |f|, which let fits with |f| ~ 5e4 stop 3e-5 short);
		// false-negative rate (missing genuine convergence) is nearly
		// zero because line-search exceptions almost always fire at or
		// within a few FD steps of the optimum.
		intptr_t dim = theta.size();
		double f0 = obj.eval(theta);
		Eigen::VectorXd grad(dim);
		double descent_tol = objective_tol(f0, 1e-9);
		bool found_descent = false;
		for (intptr_t j = 0; j < dim; j++)
		{
			double h = h_scale * std::max(std::abs(theta[j]), 1.0);
			Eigen::VectorXd tp = theta, tm = theta;
			tp[j] += h;
			tm[j] -= h;
			if (box)
			{
				// Probe only inside the box: a decrease beyond a bound is
				// not a descent direction of the constrained problem.
				tp = box->project(tp);
				tm = box->project(tm);
			}
			double fp = obj.eval(tp);
			double fm = obj.eval(tm);
			grad[j] = (fp - fm) / (box ? std::max(tp[j] - tm[j], 1e-300) : 2.0 * h);
			if ((tp[j] != theta[j] && fp < f0 - descent_tol)
			    || (tm[j] != theta[j] && fm < f0 - descent_tol)) {
				found_descent = true;
			}
		}
		double gnorm = grad.norm();
		fx = f0;
		res.converged = !found_descent || (gnorm < 1000.0 * grad_tol);
		if (niter < 1) niter = std::max(1, wrapper.call_count() / 3);
	}

	// Final progress callback (100% bar — wrapper already reported per call).
	if (progress) progress(max_iter, max_iter);

	// ── NaN guard (correctness fix) ──────────────────────────────────
	// LBFGSpp throws when an iterate goes non-finite. The descent-probe
	// recovery above then evaluates at the NaN θ, producing NaN gradient
	// and NaN f0. Since IEEE 754 comparisons against NaN always return
	// false, neither the descent check (fp < f0 − tol) nor the gradient-
	// norm check (gnorm < 1000·tol) can fire, so the recovery silently
	// declares convergence=true and returns garbage θ. That garbage then
	// propagates to saved_theta and first surfaces at INLA grid
	// integration, where the user-facing error misleadingly blames the
	// random-effects structure.  Fail loud here instead.
	// Since the result is the best valid point evaluated (above), this can
	// only fire if no valid point was evaluated at all. The message for the
	// user is written by mixed_model(), which knows whether priors are
	// involved (audit A3a-F2: frequentist fits were told about priors).
	if (!theta.allFinite() || !objective_valid(fx))
	{
		throw OptimizerFailure(String::format(
			"L-BFGS ended on a point where the objective cannot be evaluated "
			"after %d iteration(s)", (int) niter).data());
	}

	res.theta = theta;
	res.fx = fx;
	res.niter = niter;
	return res;
}


// Dispatch between Newton (small dim, trivially simple surfaces) and
// L-BFGS (everything else).  Although Newton's FD Hessian gives it
// quadratic convergence on well-conditioned surfaces, mixed-model outer
// objectives commonly have curved ridges — e.g. a between-cluster fixed
// effect partially aliased with the corresponding random intercept, or
// a weakly-identified random-slope variance.  On such ridges the FD
// Hessian is noisy in its smallest eigendirection, produces near-unit-
// length but mis-scaled steps, and convergence stalls.  L-BFGS with
// secant updates handles this regime gracefully: the accumulated
// curvature history smooths out FD noise and the backtracking line
// search keeps steps in-range.  The threshold of 2 keeps Newton for
// one or two independent random-intercept variances, where the log-
// posterior surface is well-scaled and Newton's quadratic convergence
// is an advantage.  We switch to L-BFGS as soon as dim ≥ 3 — this
// covers every random-slope model (a 2×2 random-slope covariance has
// q(q+1)/2 = 3 Cholesky parameters) and is also safe on the (rare)
// 3-intercept-only case.  The previous threshold of 3 routed exactly
// the smallest random-slope case to Newton, causing 200-iteration
// stalls on 2×2 random-slope covariances.
template<typename Objective>
static NewtonResult robust_optimize(const Objective &obj,
                                     Eigen::VectorXd theta,
                                     int max_iter = 200,
                                     double grad_tol = 1e-8,
                                     FittingCallback progress = nullptr,
                                     double h_scale_hint = 0,
                                     const Box *box = nullptr)
{
	constexpr intptr_t LBFGS_THRESHOLD = 2;
	if (theta.size() > LBFGS_THRESHOLD) {
		return lbfgs_optimize(obj, theta, max_iter, grad_tol, progress, h_scale_hint, box);
	}
	return newton_optimize(obj, theta, max_iter, grad_tol, progress, h_scale_hint, box);
}


// =====================================================================
// Coordinates of the outer optimisation
// =====================================================================
//
// (Audit A3a-F1, A3b-F1.) A random slope for x enters the model as
// x_i · b_j, b_j ~ N(0, σ_x²). Measuring x in other units, x' = x/k,
// gives the same model with σ' = kσ, that is τ' = τ + log k for the
// log-SD τ of that column: the likelihood as a function of (τ, ω) is
// only translated. The optimisers, however, were not translation-
// invariant: the starting SD of a slope ignored the scale of its column,
// and the finite-difference steps grew with |τ|. With x in hundreds of
// days or in seconds, the start was several units of log SD below the
// optimum, on a plateau where the correlation is not identified, and the
// fit failed or stopped far from the maximum.
//
// The optimisers therefore work in coordinates in which every random-
// effect column is on a common scale: for the τ of term t of group g,
//
//     τ̃ = τ + log s_gt,        s_gt = root mean square of the column,
//
// which is the log SD of the effect of a column divided by its RMS. This
// is a pure translation, so the objective, and with it the posterior of
// a Bayesian fit (whose priors are on the user's scale), is the same
// function: nothing in the model changes, only where the optimiser
// starts, how it steps, and where its box lies. Starting values, finite-
// difference steps and the box are then the same in every unit, and so
// is the whole path of the optimiser. The ω (correlations) are
// dimensionless and unchanged.
//
// In the joint (β, θ) objective of the non-Gaussian Phase 2, β_j is
// multiplied by the largest absolute value of its column of X, so that a
// coefficient per Hz and one per kHz are the same optimiser coordinate.
// X itself is not rescaled: β̂, its covariance and the REML criterion are
// computed on the user's columns as before.
//
// A box keeps τ̃ within [start − 20, start + 15] (an SD between 2e-9 and
// 3e6 times its start) and |ω| ≤ 9 (|ρ| ≤ 1 − 3e-8): tanh saturates to
// ±1 for |ω| above about 19, which made the covariance matrix singular
// and the objective non-finite (audit A3a-F2). A variance at zero or a
// correlation of ±1 is reached on the bound, to well within any
// tolerance on the likelihood.
struct OuterFrame
{
	Eigen::VectorXd origin;      // θ = origin + θ̃ ⊙ inv_scale
	Eigen::VectorXd scale;       // θ̃ = (θ − origin) ⊙ scale
	Eigen::VectorXd inv_scale;
	Box box;                     // in θ̃ coordinates
	std::vector<intptr_t> tau;   // θ̃ indices of the log SDs
	std::vector<intptr_t> tau_group;            // group of each entry of `tau`
	std::vector<std::vector<intptr_t>> omega;   // θ̃ indices of the ω of each group
	Eigen::VectorXd tau_start;   // reference start of each τ̃ (indexed like θ̃; NaN elsewhere)
	std::vector<intptr_t> group_pos;   // θ̃ index of the first τ of each group
	std::vector<intptr_t> group_q;     // number of terms of each group
	// Lower limit of log det R for the correlation matrix of every group
	// (see correlations_ok); −∞ for none.
	double min_log_det_R = -std::numeric_limits<double>::infinity();
	// Optional linear map of the leading β coordinates: β = beta_map · β̃
	// (empty: β = β̃ ⊙ inv_scale, as for the other coordinates).
	Eigen::MatrixXd beta_map, beta_map_inv;

	Eigen::VectorXd to_opt(const Eigen::VectorXd &theta) const
	{
		Eigen::VectorXd t = (theta - origin).cwiseProduct(scale);
		if (beta_map.size() > 0)
			t.head(beta_map.rows()) = beta_map_inv * theta.head(beta_map.rows());
		return t;
	}

	Eigen::VectorXd from_opt(const Eigen::VectorXd &t) const
	{
		Eigen::VectorXd theta = origin + t.cwiseProduct(inv_scale);
		if (beta_map.size() > 0)
			theta.head(beta_map.rows()) = beta_map * t.head(beta_map.rows());
		return theta;
	}

	// Whether the correlation matrix R of every group has a determinant of
	// at least exp(min_log_det_R): 1e-8 for the objectives that invert D
	// (the non-Gaussian ones), no limit for the Gaussian one, which is
	// computed in lme4's form (solve_gaussian_lambda). det R is the
	// product, over the rows of its stick-breaking factor, of the fraction
	// of each row's variance that the earlier rows leave (the product of its
	// 1 − z²). Closer to a singular R, an objective that inverts D is no
	// longer accurate: on a 3 × 3 term with two rows on the bound of the box
	// (det R = 3e-15, an eigenvalue of 1e-16 relative), it reported a
	// log-likelihood 0.59 above its true value, which lme4 gives at the same
	// point. Points beyond the limit are not evaluated there (see
	// FramedObjective::eval). The limit admits the box of a 2 × 2 term
	// (|ρ| ≤ 1 − 3e-8) and lies far beyond the singular-fit threshold (an
	// eigenvalue of 1e-6).
	bool correlations_ok(const Eigen::VectorXd &t) const
	{
		if (!std::isfinite(min_log_det_R)) return true;
		const double log_min_det = min_log_det_R;
		for (size_t g = 0; g < group_pos.size(); g++)
		{
			double log_det = 0.0;
			for (intptr_t k : omega[g])
			{
				const double c = std::cosh(t[k]);
				log_det -= 2.0 * std::log(c);   // log(1 − tanh²) = −2 log cosh, without cancellation
			}
			if (!(log_det >= log_min_det)) return false;
		}
		return true;
	}

	// The radial projection of t onto the limit of correlations_ok: the ω
	// of every group whose det R is below 1e-8 are scaled down by the
	// factor that brings it to 1e-8 (log det R decreases with that factor,
	// so a bisection finds it).
	Eigen::VectorXd project_correlations(const Eigen::VectorXd &t) const
	{
		const double log_min_det = min_log_det_R;
		Eigen::VectorXd p = t;
		for (size_t g = 0; g < group_pos.size(); g++)
		{
			auto log_det = [&](double a) {
				double ld = 0.0;
				for (intptr_t k : omega[g]) ld -= 2.0 * std::log(std::cosh(a * t[k]));
				return ld;
			};
			if (log_det(1.0) >= log_min_det) continue;
			double lo = 0.0, hi = 1.0;   // log_det(lo) ≥ limit > log_det(hi)
			for (int it = 0; it < 60; it++)
			{
				const double mid = 0.5 * (lo + hi);
				if (log_det(mid) >= log_min_det) lo = mid; else hi = mid;
			}
			for (intptr_t k : omega[g]) p[k] = lo * t[k];
		}
		return p;
	}

	// ∂θ/∂θ̃ (constant): to carry a Hessian or its inverse back to θ.
	Eigen::MatrixXd jacobian() const
	{
		Eigen::MatrixXd J = inv_scale.asDiagonal();
		if (beta_map.size() > 0)
			J.topLeftCorner(beta_map.rows(), beta_map.cols()) = beta_map;
		return J;
	}
};

static constexpr double TAU_BOX_BELOW = 20.0;
static constexpr double TAU_BOX_ABOVE = 15.0;
static constexpr double OMEGA_BOX = 9.0;

// Root mean square of every random-effect design column (1 for a column
// of zeros, which cannot occur in a valid design).
static std::vector<std::vector<double>> z_column_rms(const GroupLayout &lay)
{
	std::vector<std::vector<double>> s(lay.G);
	for (intptr_t g = 0; g < lay.G; g++)
	{
		s[g].assign(lay.q[g], 0.0);
		for (intptr_t i = 0; i < lay.n_obs; i++)
			for (intptr_t t = 0; t < lay.q[g]; t++)
				s[g][t] += lay.Z(g, i, t) * lay.Z(g, i, t);
		for (intptr_t t = 0; t < lay.q[g]; t++)
		{
			double v = std::sqrt(s[g][t] / std::max<intptr_t>(lay.n_obs, 1));
			s[g][t] = (std::isfinite(v) && v > 0) ? v : 1.0;
		}
	}
	return s;
}

// Frame for an outer vector laid out as [β (beta_scale.size() entries),
// Cholesky parameters of every group, n_extra further parameters].
// `tau_start_user` gives, in the user's θ coordinates, the reference
// start of every Cholesky parameter (only its τ entries are used).
static OuterFrame make_outer_frame(const GroupLayout &lay,
                                   const std::vector<std::vector<double>> &z_rms,
                                   const Eigen::VectorXd &beta_scale,
                                   const Eigen::VectorXd &tau_start_user,
                                   intptr_t n_extra)
{
	constexpr double inf = std::numeric_limits<double>::infinity();
	const intptr_t pb = beta_scale.size();
	const intptr_t n_chol = total_chol_params(lay);
	const intptr_t dim = pb + n_chol + n_extra;

	OuterFrame fr;
	fr.origin = Eigen::VectorXd::Zero(dim);
	fr.scale = Eigen::VectorXd::Ones(dim);
	fr.box.lo = Eigen::VectorXd::Constant(dim, -inf);
	fr.box.hi = Eigen::VectorXd::Constant(dim, inf);
	fr.tau_start = Eigen::VectorXd::Constant(dim, std::numeric_limits<double>::quiet_NaN());
	fr.omega.resize(lay.G);

	for (intptr_t j = 0; j < pb; j++)
	{
		const double s = beta_scale[j];
		fr.scale[j] = (std::isfinite(s) && s > 0) ? s : 1.0;
	}

	intptr_t pos = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		const intptr_t qg = lay.q[g];
		fr.group_pos.push_back(pb + pos);
		fr.group_q.push_back(qg);
		for (intptr_t t = 0; t < qg; t++)
		{
			const intptr_t k = pb + pos + t;
			fr.origin[k] = -std::log(z_rms[g][t]);
			const double start = tau_start_user[pos + t] + std::log(z_rms[g][t]);
			fr.tau_start[k] = start;
			fr.box.lo[k] = start - TAU_BOX_BELOW;
			fr.box.hi[k] = start + TAU_BOX_ABOVE;
			fr.tau.push_back(k);
			fr.tau_group.push_back(g);
		}
		for (intptr_t k = pb + pos + qg; k < pb + pos + n_chol_params(qg); k++)
		{
			fr.box.lo[k] = -OMEGA_BOX;
			fr.box.hi[k] = OMEGA_BOX;
			fr.omega[g].push_back(k);
		}
		pos += n_chol_params(qg);
	}
	fr.inv_scale = fr.scale.cwiseInverse();
	return fr;
}

// The optimiser's coordinates of a model of location and scale (Student t)
// in units of the scale s of the response (student_scale): β/s for the
// leading `pb` coordinates (through beta_map if the frame has one), and
// log SD − log s for the log SDs of the random effects and for log σ, at
// `log_sigma_index` (their starts and boxes move with them). The
// coordinates of a response multiplied by c are then those of the
// original response, and so are the finite-difference steps, the stopping
// rules and the descent probe of the optimiser, which are all taken in
// them (audit A7-F8, follow-up: without it, the steps were fixed in the
// units of the response, 0.5 SE in β for a response in kHz, and the fit
// stopped short of the maximum). Call after beta_map is set.
static void apply_response_scale(OuterFrame &fr, intptr_t pb, intptr_t log_sigma_index, double s)
{
	if (!(std::isfinite(s) && s > 0.0) || s == 1.0) return;
	const double ls = std::log(s);
	if (fr.beta_map.size() > 0)
	{
		fr.beta_map *= s;
		fr.beta_map_inv /= s;
	}
	else
	{
		for (intptr_t j = 0; j < pb; j++)
		{
			fr.scale[j] /= s;
			fr.inv_scale[j] *= s;
		}
	}
	for (intptr_t k : fr.tau)
	{
		fr.origin[k] += ls;
		fr.tau_start[k] -= ls;
		fr.box.lo[k] -= ls;
		fr.box.hi[k] -= ls;
	}
	if (log_sigma_index >= 0) fr.origin[log_sigma_index] += ls;
}

// The objective seen in the optimiser's coordinates.
template<typename Objective>
struct FramedObjective
{
	const Objective &base;
	const OuterFrame &frame;

	// Beyond the limit of correlations_ok, the objective is that of the
	// projection onto the limit plus the squared distance to it: continuous,
	// and with its minimum on the limit, so that the optimisers can approach
	// the boundary and move along it (a wall of +∞ there stopped them short
	// of it, up to 5e-3 below the maximum).
	double eval(const Eigen::VectorXd &t) const
	{
		if (frame.correlations_ok(t)) return base.eval(frame.from_opt(t));
		const Eigen::VectorXd p = frame.project_correlations(t);
		const double f = base.eval(frame.from_opt(p));
		return objective_valid(f) ? f + (t - p).squaredNorm() : f;
	}
};


// The objective in Cholesky coordinates, for the last stage of a fit near
// the boundary (see checked_optimize, rule 3). For every group, the
// covariance matrix of the effects of the scaled columns, D̃ = L̃ L̃ᵀ, is
// given by the entries of its lower Cholesky factor, each row divided by
// a scale (the larger of the SD of that row where the stage starts and of
// its start in the fit): c_ti = L̃_ti / scale_t. The diagonal is bounded
// below and the other entries are free, similar to lme4's parameterisation
// (with Phonometrica's own scaling and bounds): a
// variance of zero and a correlation of ±1 are then at a finite distance,
// on a smooth surface, where in (τ, ω) they are at infinity behind a
// gradient that vanishes exponentially. The other coordinates are those
// of θ̃.
//
// The bound of the diagonal is 1e-6 of the row's scale for the Gaussian
// objective, and 1e-3 (with the determinant limit of correlations_ok
// applied in eval) for the objectives that invert D, whose accuracy is
// lost near a singular D (values wrong by whole units, in the
// optimiser's favour, were found there).
template<typename Objective>
struct CholeskyCoords
{
	const Objective &obj;      // in θ̃ coordinates
	const OuterFrame &fr;
	Eigen::VectorXd row_scale; // indexed like θ̃ (used at the τ indices)

	// 1e-3 with a determinant limit (the objectives that invert D); 1e-6
	// for the Gaussian one, accurate however close to singular D is.
	double DIAG_MIN = 1e-3;

	CholeskyCoords(const Objective &o, const OuterFrame &f, const Eigen::VectorXd &t_at)
		: obj(o), fr(f), row_scale(Eigen::VectorXd::Ones(t_at.size()))
	{
		if (!std::isfinite(fr.min_log_det_R)) DIAG_MIN = 1e-6;
		for (intptr_t k : fr.tau)
			row_scale[k] = std::exp(std::max(t_at[k], fr.tau_start[k]));
	}

	Eigen::VectorXd to_chol(const Eigen::VectorXd &t) const
	{
		Eigen::VectorXd c = t;
		for (size_t g = 0; g < fr.group_pos.size(); g++)
		{
			const intptr_t pos = fr.group_pos[g], q = fr.group_q[g];
			Eigen::MatrixXd L = unpack_cholesky(t.data() + pos, q);
			intptr_t k = pos;
			for (intptr_t r = 0; r < q; r++)
				for (intptr_t col = 0; col <= r; col++)
					c[k++] = L(r, col) / row_scale[pos + r];
		}
		return c;
	}

	Eigen::VectorXd from_chol(const Eigen::VectorXd &c) const
	{
		Eigen::VectorXd t = c;
		for (size_t g = 0; g < fr.group_pos.size(); g++)
		{
			const intptr_t pos = fr.group_pos[g], q = fr.group_q[g];
			Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
			intptr_t k = pos;
			for (intptr_t r = 0; r < q; r++)
				for (intptr_t col = 0; col <= r; col++)
					L(r, col) = c[k++] * row_scale[pos + r];
			pack_chol_to_theta(L, t.data() + pos, q);
		}
		return t;
	}

	Box box() const
	{
		Box b = fr.box;
		for (size_t g = 0; g < fr.group_pos.size(); g++)
		{
			const intptr_t pos = fr.group_pos[g], q = fr.group_q[g];
			intptr_t k = pos;
			for (intptr_t r = 0; r < q; r++)
			{
				for (intptr_t col = 0; col <= r; col++, k++)
				{
					b.lo[k] = (col == r) ? DIAG_MIN : -std::numeric_limits<double>::infinity();
					b.hi[k] = std::numeric_limits<double>::infinity();
				}
			}
		}
		return b;
	}

	// The limit det R ≥ 1e-8 of OuterFrame::correlations_ok, in these
	// coordinates. det R is the product over the rows i ≥ 1 of the fraction
	// rem_i = c_ii² / Σ_j≤i c_ij² of each row's variance that the earlier
	// rows leave. Below the limit, the rows with the smallest fractions are
	// raised, one at a time, just enough for the product to reach it (at a
	// boundary maximum typically one row is near zero and the others are
	// not); the point is evaluated there, plus the squared distance to it
	// (continuous, minimum on the limit), so that the polish can move along
	// the boundary.
	double eval(const Eigen::VectorXd &c) const
	{
		if (!std::isfinite(fr.min_log_det_R)) return obj.eval(from_chol(c));
		const double log_min_det = fr.min_log_det_R + 1e-9;
		Eigen::VectorXd cp = c;
		for (size_t g = 0; g < fr.group_pos.size(); g++)
		{
			const intptr_t pos = fr.group_pos[g], q = fr.group_q[g];
			if (q < 2) continue;
			std::vector<intptr_t> diag(q);
			std::vector<double> off2(q, 0.0), lrem(q, 0.0);
			intptr_t k = pos;
			for (intptr_t r = 0; r < q; r++)
			{
				for (intptr_t col = 0; col < r; col++, k++) off2[r] += cp[k] * cp[k];
				diag[r] = k++;
				const double d2 = cp[diag[r]] * cp[diag[r]];
				lrem[r] = (r == 0) ? 0.0 : std::log(d2 / (d2 + off2[r]));
			}
			for (int pass = 0; pass < q; pass++)
			{
				double total = 0.0;
				for (intptr_t r = 1; r < q; r++) total += lrem[r];
				if (!(total < log_min_det)) break;
				intptr_t worst = 1;
				for (intptr_t r = 2; r < q; r++) if (lrem[r] < lrem[worst]) worst = r;
				// Raise the worst row to what the limit needs, at most to half
				// its variance (then the next one is raised).
				const double need = std::min(lrem[worst] + (log_min_det - total), std::log(0.5));
				const double r_need = std::exp(need);
				cp[diag[worst]] = std::sqrt(r_need / (1.0 - r_need) * off2[worst]);
				lrem[worst] = need;
			}
		}
		const double f = obj.eval(from_chol(cp));
		return objective_valid(f) ? f + (c - cp).squaredNorm() : f;
	}
};


// =====================================================================
// Checked optimisation and the convergence rule
// =====================================================================
//
// (Audit A3a-F2, A3a-F3, A3b-F1, A3b-F4, A3b-F5.) What the optimisers
// report about themselves was not reliable in either direction: L-BFGS
// stopped on the "objective unchanged over 3 iterations" rule on the
// plateau that leads to a boundary (fits 0.025 below the maximum flagged
// converged), stopped with an SD collapsed to 1e-12 where the gradient in
// log SD vanishes (the logistic fits of A3b-F1, flagged converged), and
// flagged as not converged fits that were at the optimum. A single rule
// now decides, after every exit path of the optimiser:
//
//   1. The optimiser is restarted from its stopping point with its memory
//      cleared until a restart improves the objective by no more than
//      1e-7 in log-likelihood units, or the rounding level of f
//      (objective_tol) (at most four restarts). (It was 1e-8 (1 + |f|),
//      which grows with the number of observations.) The fit is converged only
//      if the last restart gained no more than that. A restart from a
//      true optimum ends at once; from a plateau it moves on.
//   2. An SD that ended below 10 % of its start is suspect (its gradient
//      in log SD vanishes as it goes to zero): the optimiser is restarted
//      with that SD at a third of its start and the others at their
//      estimates, and the better of the two optima is kept. If the SD
//      falls back, it is a boundary estimate.
//   3. Near the boundary (an SD below 10 % of its start, or a correlation
//      beyond ±0.99), the fit is polished in Cholesky coordinates, where
//      the boundary is at a finite distance (see CholeskyCoords), with an
//      escape from saddle points along directions of negative curvature;
//      the result is kept if it is better. In (τ, ω) the optimiser can be
//      stuck in a corner of the boundary that is not the maximum (audit
//      A3a-F3 e: 0.0248 below lme4's, flagged converged).
//   4. Then an SD below 10 % of its start, or a correlation beyond
//      ±0.99, is moved onto its bound if the objective is not worse
//      there, so that a boundary estimate is reported as one (and
//      detected as a singular fit) rather than left on the way to it.
//
// If the optimiser fails at its start (OptimizerFailure), it is tried
// once more from a perturbed start before the failure is reported.

struct CheckedResult
{
	NewtonResult res;          // in θ̃ coordinates
	int niter = 0;             // iterations of all runs
	bool converged = false;
	String why_not;            // reason when not converged
};

template<typename Objective>
static CheckedResult checked_optimize(const Objective &obj,    // in θ̃ coordinates
                                      const OuterFrame &fr,
                                      Eigen::VectorXd x0,
                                      int max_iter, double grad_tol,
                                      FittingCallback progress,
                                      double h_scale_hint)
{
	CheckedResult out;
	auto gain_tol = [](double f) { return objective_tol(f, 1e-7); };
	auto run = [&](const Eigen::VectorXd &x) {
		NewtonResult r = robust_optimize(obj, fr.box.project(x), max_iter, grad_tol,
		                                 progress, h_scale_hint, &fr.box);
		out.niter += r.niter;
		return r;
	};

	// Restart from the stopping point until no gain (rule 1). Returns the
	// best point; sets `ok` to whether the last restart gained nothing.
	auto settle = [&](NewtonResult r, bool &ok) {
		ok = false;
		for (int k = 0; k < 4; k++)
		{
			NewtonResult r2;
			try { r2 = run(r.theta); }
			catch (const OptimizerFailure &) { return r; }
			const bool better = objective_valid(r2.fx) && r2.theta.allFinite() && r2.fx < r.fx;
			const double gain = better ? r.fx - r2.fx : 0.0;
			if (better)
			{
				const char *opt = r.optimizer;
				r = std::move(r2);
				if (!*r.optimizer) r.optimizer = opt;
			}
			if (gain <= gain_tol(r.fx))
			{
				ok = true;
				return r;
			}
		}
		return r;
	};

	NewtonResult first;
	try
	{
		first = run(x0);
	}
	catch (const OptimizerFailure &)
	{
		// Once more from a perturbed start: every SD a factor e below its
		// start, correlations at zero.
		Eigen::VectorXd x1 = x0;
		for (intptr_t k : fr.tau) x1[k] = fr.tau_start[k] - 1.0;
		for (auto &om : fr.omega)
			for (intptr_t k : om) x1[k] = 0.0;
		first = run(x1);   // a second failure propagates
	}

	bool ok = false;
	NewtonResult best = settle(first, ok);
	bool best_ok = ok;

	// Rule 2: small SDs. Near zero the objective is linear in the
	// variance, so that its gradient in log SD vanishes like SD²: an SD
	// that overshot below its optimum cannot come back (audit A3b-F1, SDs
	// of 1e-12; and on the boundary datasets of A3a, an item SD of 0.005
	// where the maximum is at 0.05). Each SD that ended below 10 % of its
	// start is restarted from a third of it, the others at their estimates,
	// and the better optimum is kept; then all of them at once from their
	// start, correlations at 0. An SD that falls back is a boundary
	// estimate.
	{
		auto restart_from = [&](const Eigen::VectorXd &xr) {
			try
			{
				bool ok2 = false;
				NewtonResult alt = settle(run(xr), ok2);
				if (objective_valid(alt.fx) && alt.fx < best.fx - gain_tol(best.fx))
				{
					best = std::move(alt);
					best_ok = ok2;
				}
			}
			catch (const OptimizerFailure &) {}
		};
		std::vector<size_t> small;
		for (size_t m = 0; m < fr.tau.size(); m++)
			if (best.theta[fr.tau[m]] < fr.tau_start[fr.tau[m]] - 2.3) small.push_back(m);
		for (size_t m : small)
		{
			const intptr_t k = fr.tau[m];
			if (!(best.theta[k] < fr.tau_start[k] - 2.3)) continue;
			Eigen::VectorXd xr = best.theta;
			xr[k] = fr.tau_start[k] - 1.1;
			restart_from(xr);
		}
		if (small.size() > 1)
		{
			Eigen::VectorXd xr = best.theta;
			bool any = false;
			for (size_t m : small)
			{
				const intptr_t k = fr.tau[m];
				if (!(best.theta[k] < fr.tau_start[k] - 2.3)) continue;
				xr[k] = fr.tau_start[k];
				for (intptr_t w : fr.omega[fr.tau_group[m]]) xr[w] = 0.0;
				any = true;
			}
			if (any) restart_from(xr);
		}
	}

	// Rule 3: near the boundary (an SD below 10 % of its start, or a
	// correlation beyond ±0.99), polish in Cholesky coordinates (see
	// CholeskyCoords), then settle again in θ̃. Kept if better.
	{
		bool near = false;
		for (intptr_t k : fr.tau) near |= best.theta[k] < fr.tau_start[k] - 2.3;
		for (auto &om : fr.omega)
			for (intptr_t k : om) near |= std::abs(best.theta[k]) > 2.65;
		if (near && !fr.group_pos.empty())
		{
			CholeskyCoords<Objective> cc(obj, fr, best.theta);
			const Box cbox = cc.box();
			try
			{
				// Restart until no gain, in Cholesky coordinates.
				auto settle_c = [&](Eigen::VectorXd c, double &fc) {
					for (int k = 0; k < 5 && objective_valid(fc); k++)
					{
						NewtonResult rc = robust_optimize(cc, c, max_iter, grad_tol, progress, h_scale_hint, &cbox);
						out.niter += rc.niter;
						const bool better = objective_valid(rc.fx) && rc.theta.allFinite() && rc.fx < fc;
						const double gain = better ? fc - rc.fx : 0.0;
						if (better) { c = rc.theta; fc = rc.fx; }
						if (gain <= gain_tol(fc)) break;
					}
					return c;
				};
				Eigen::VectorXd c = cbox.project(cc.to_chol(best.theta));
				double fc = cc.eval(c);
				c = settle_c(c, fc);

				// A second, independent run in these coordinates, from the
				// start of the fit (lme4 too optimises from a start): on a flat
				// boundary ridge the polish above can end on another point
				// of the boundary than the maximum (an over-parameterised
				// 3 × 3 term on 6 groups: 3e-4 below lme4). The better one is
				// kept.
				// A third, from lme4's kind of start: within each group,
				// every SD equal to that of its leading term (lme4 starts
				// from a relative covariance factor equal to the identity),
				// correlations 0. On some boundary datasets both runs above
				// end in a rank-1 corner (all correlations +1, an SD near 0)
				// 5e-3 below the maximum, which is of rank 2.
				Eigen::VectorXd x_eq = fr.box.project(x0);
				for (size_t g = 0; g < fr.group_pos.size(); g++)
				{
					const intptr_t pos = fr.group_pos[g], q = fr.group_q[g];
					for (intptr_t t = 1; t < q; t++) x_eq[pos + t] = x_eq[pos];
					for (intptr_t k : fr.omega[g]) x_eq[k] = 0.0;
				}
				for (const Eigen::VectorXd &xs : {Eigen::VectorXd(fr.box.project(x0)), fr.box.project(x_eq)})
				{
					Eigen::VectorXd c0 = cbox.project(cc.to_chol(xs));
					double f0 = cc.eval(c0);
					if (objective_valid(f0))
					{
						c0 = settle_c(c0, f0);
						if (objective_valid(f0) && f0 < fc - gain_tol(fc))
						{
							c = c0;
							fc = f0;
						}
					}
				}

				// Saddles. A boundary point of this kind is often a
				// stationary point that is not a minimum: the objective is
				// even in the sign of the Cholesky entries that the
				// singular covariance matrix has lost, so their gradient is
				// zero there, and the way down is along a direction of
				// negative curvature (audit A3a-F3 e, and its ML twin, 3.6e-4
				// below lme4's maximum). The Hessian over the Cholesky
				// entries of the groups near the boundary is taken by finite
				// differences, and the optimiser restarted along every
				// direction of negative curvature, both ways.
				std::vector<intptr_t> K;
				for (size_t g = 0; g < fr.group_pos.size(); g++)
				{
					bool near_g = false;
					const intptr_t pos = fr.group_pos[g], q = fr.group_q[g];
					for (intptr_t t = 0; t < q; t++)
						near_g |= best.theta[pos + t] < fr.tau_start[pos + t] - 2.3;
					for (intptr_t k : fr.omega[g]) near_g |= std::abs(best.theta[k]) > 2.65;
					if (near_g && q > 1)
						for (intptr_t k = pos; k < pos + n_chol_params(q); k++) K.push_back(k);
				}
				for (int round = 0; round < 2 && !K.empty() && objective_valid(fc); round++)
				{
					struct Sub
					{
						const CholeskyCoords<Objective> &cc;
						const Eigen::VectorXd &base;
						const std::vector<intptr_t> &K;
						double eval(const Eigen::VectorXd &v) const
						{
							Eigen::VectorXd x = base;
							for (size_t j = 0; j < K.size(); j++) x[K[j]] = v[j];
							return cc.eval(x);
						}
					};
					const Eigen::VectorXd base = c;
					Sub sub{cc, base, K};
					Eigen::VectorXd v0(K.size());
					Box sbox;
					sbox.lo.resize(K.size());
					sbox.hi.resize(K.size());
					for (size_t j = 0; j < K.size(); j++)
					{
						v0[j] = c[K[j]];
						sbox.lo[j] = cbox.lo[K[j]];
						sbox.hi[j] = cbox.hi[K[j]];
					}
					Eigen::MatrixXd H = compute_fd_hessian(sub, v0, 1e-3, &sbox);
					if (!H.allFinite()) break;
					Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
					if (eig.info() != Eigen::Success) break;
					const double scale = std::max(1.0, eig.eigenvalues().cwiseAbs().maxCoeff());
					bool improved = false;
					for (intptr_t e = 0; e < eig.eigenvalues().size(); e++)
					{
						if (!(eig.eigenvalues()[e] < -1e-6 * scale)) continue;
						for (double sign : {1.0, -1.0})
						{
							Eigen::VectorXd c2 = c;
							for (size_t j = 0; j < K.size(); j++)
								c2[K[j]] += sign * 0.2 * eig.eigenvectors()(j, e);
							c2 = cbox.project(c2);
							double f2 = cc.eval(c2);
							if (!objective_valid(f2)) continue;
							c2 = settle_c(c2, f2);
							if (objective_valid(f2) && f2 < fc - gain_tol(fc))
							{
								c = c2;
								fc = f2;
								improved = true;
							}
						}
					}
					if (!improved) break;
				}

				Eigen::VectorXd t = fr.box.project(cc.from_chol(c));
				const double ft = obj.eval(t);
				if (objective_valid(ft) && ft < best.fx - gain_tol(best.fx))
				{
					NewtonResult rs = best;
					rs.theta = t;
					rs.fx = ft;
					bool ok5 = false;
					best = settle(rs, ok5);
					best_ok = ok5;
				}
			}
			catch (const OptimizerFailure &) {}
		}
	}

	// Rule 4: an SD below 10 % of its start is tried on its lower bound, a
	// stick-breaking factor beyond ±0.99 on its bound (that of the box, or
	// the one det R ≥ 1e-8 sets, see correlations_ok). The
	// optimiser settles from there, and the result replaces the best point
	// if the objective is not higher by more than the tolerance, so that a
	// boundary estimate is reported as one (and detected as a singular fit)
	// rather than left on the way to it, where the gradient in log SD or in
	// ω vanishes. A move that costs more than one unit is not tried.
	auto try_on_bound = [&](const Eigen::VectorXd &x) {
		const double f = obj.eval(x);
		if (!objective_valid(f) || !(f <= best.fx + 1.0)) return;
		try
		{
			NewtonResult rs = best;
			rs.theta = x;
			rs.fx = f;
			bool ok3 = false;
			NewtonResult alt = settle(rs, ok3);
			if (objective_valid(alt.fx) && alt.theta.allFinite() && alt.fx <= best.fx + gain_tol(best.fx))
			{
				best = std::move(alt);
				best_ok = ok3;
			}
		}
		catch (const OptimizerFailure &) {}
	};
	for (intptr_t k : fr.tau)
	{
		if (best.theta[k] < fr.tau_start[k] - 2.3 && best.theta[k] > fr.box.lo[k])
		{
			Eigen::VectorXd xs = best.theta;
			xs[k] = fr.box.lo[k];
			try_on_bound(xs);
		}
	}
	for (auto &om : fr.omega)
	{
		for (intptr_t k : om)
		{
			if (!(std::abs(best.theta[k]) > 2.65)) continue;
			// The bound of ω_k: the box, or the largest |ω_k| for which the
			// correlation matrix keeps det R ≥ 1e-8 (see correlations_ok),
			// whichever is reached first.
			double rest = 0.0;   // log det R without the factor of ω_k
			for (intptr_t w : om)
				if (w != k) rest -= 2.0 * std::log(std::cosh(best.theta[w]));
			double w_max = OMEGA_BOX;
			if (std::isfinite(fr.min_log_det_R))
			{
				const double cosh_max = std::exp(0.5 * (rest - fr.min_log_det_R));
				w_max = std::min(w_max, (cosh_max > 1.0) ? std::acosh(cosh_max) * (1.0 - 1e-9) : 0.0);
			}
			if (!(std::abs(best.theta[k]) < w_max)) continue;
			Eigen::VectorXd xs = best.theta;
			xs[k] = best.theta[k] > 0 ? w_max : -w_max;
			try_on_bound(xs);
		}
	}

	out.res = std::move(best);
	out.converged = best_ok && objective_valid(out.res.fx) && out.res.theta.allFinite();
	if (!out.converged)
	{
		if (!objective_valid(out.res.fx) || !out.res.theta.allFinite())
			out.why_not = "the optimizer ended on a point where the likelihood cannot be evaluated";
		else
			out.why_not = "the likelihood was still increasing when the optimizer stopped (four restarts from "
			              "the stopping point each improved it)";
	}
	return out;
}

// The error raised when the optimiser cannot even start, after the retry
// from a perturbed start. A frequentist fit has no priors and must not be
// told about them (audit A3a-F2).
[[noreturn]] static void throw_fit_failure(bool bayesian, const OptimizerFailure &e)
{
	if (bayesian)
	{
		throw error(
			"The model could not be fitted: the posterior cannot be evaluated at the points the optimizer "
			"tried, from two starting points (%). This typically indicates a numerically unstable combination "
			"of priors and data, most commonly very wide fixed-effect priors interacting with weakly identified "
			"random-effect variance components. If the same model fits under the frequentist engine, the issue "
			"is in the prior specification.", e.what());
	}
	throw error(
		"The model could not be fitted: the likelihood cannot be evaluated at the points the optimizer tried, "
		"from two starting points (%). This happens when the random-effects structure asks more of the data "
		"than they can support, for instance a correlation between random effects or a variance that the "
		"design does not identify. Simplifying the random-effects structure (removing a random slope or a "
		"correlation) usually helps.", e.what());
}

// Checked optimisation of an objective given in the user's coordinates,
// through a frame. Returns θ in the user's coordinates; `converged` is the
// verdict of the convergence rule, and `why_not` receives its reason.
template<typename Objective>
static NewtonResult run_checked(const FramedObjective<Objective> &fobj, const OuterFrame &fr,
                                const Eigen::VectorXd &theta_user, int max_iter, double grad_tol,
                                FittingCallback progress, double h_scale_hint, bool bayesian,
                                String *why_not)
{
	CheckedResult cr;
	try
	{
		cr = checked_optimize(fobj, fr, fr.to_opt(theta_user), max_iter, grad_tol, progress, h_scale_hint);
	}
	catch (const OptimizerFailure &e)
	{
		throw_fit_failure(bayesian, e);
	}
	NewtonResult r = std::move(cr.res);
	r.theta = fr.from_opt(r.theta);
	r.niter = std::max(cr.niter, 1);
	r.converged = cr.converged;
	if (why_not) *why_not = cr.converged ? String() : cr.why_not;
	return r;
}


// =====================================================================
// INLA grid integration over hyperparameters
// =====================================================================
//
// After the outer Newton finds the posterior mode θ*, we:
//   1. Compute the Hessian H of the neg-log-posterior at θ*
//   2. Eigendecompose H = V Λ V' to define the integration coordinate system
//   3. Construct a Central Composite Design (CCD) in standardized z-space
//   4. Map each grid point to θ-space: θ_k = θ* + V Λ^{-1/2} z_k
//   5. At each θ_k, solve the inner problem → β̂(θ_k), Σ_β(θ_k), log p(θ_k|y)
//   6. Compute integration weights: w_k ∝ p(θ_k|y) / q_Gauss(θ_k)
//   7. Mixture posterior: E[β] = Σ w_k β̂_k
//                         Var[β] = Σ w_k [Σ_k + (β̂_k − E[β])(β̂_k − E[β])']
//
// This is the core INLA algorithm (Rue, Martino & Chopin 2009, §2.1–2.3).
// For d hyperparameters, the CCD has 1 + 2d + 2^d points for d ≤ 6 and
// 1 + 2d + 2N points (N = smallest power of two ≥ d + 1) beyond; see
// build_ccd_points.

// The largest number of fixed effects for which a grid point keeps its
// third-cumulant tensor (sla_T): (p³ + 3p² + 2p)/6 entries, 4,960 for 30, and
// n of those sums of products per point.
static constexpr intptr_t SKEW_TENSOR_MAX_DIM = 30;

struct GridPointResult
{
	Eigen::VectorXd beta;        // conditional mode β̂(θ)
	Eigen::MatrixXd vcov_beta;   // conditional Var(β|θ), p × p
	double neg_log_posterior;     // neg-log-posterior at θ

	// Simplified Laplace (Tierney-Kadane skewness) correction to the
	// per-coefficient *marginal* posterior mean at this grid point:
	//
	//   sla_delta_j = ½ Σ_i ℓ'''(η̂_i) · (Σ_γ W_i)_j · (W_i^T Σ_γ W_i)
	//
	// where γ = (β; u) is the joint latent vector, W = (X | Z) is the
	// augmented design, and Σ_γ is the joint Henderson inverse C⁻¹
	// (already computed locally inside eval_*_grid_point for vcov_beta).
	// Derivation: Wick expansion of the cubic term in the joint posterior;
	// see RMC (2009) §3.2.2 and Tierney-Kadane (1986) JASA 81(393).
	//
	// The mixture step reports (β̂_k + sla_delta_k) as the posterior mean,
	// not β̂_k.  WAIC sampling is recentred on β̂_k + sla_delta_k for the
	// same reason — it gives a closer Gaussian to the true skewed posterior.
	//
	// Gaussian families: ℓ'''(η) ≡ 0 ⇒ sla_delta = 0; populated as a
	// zero vector for code symmetry.
	//
	// Historical note: a previous implementation used the special case
	// δ_j ∝ Σ_i x³_{ij} ℓ'''(η̂_i) — the same formula as Phase 1's fixed-
	// effects path, with Σ_β|θ in place of Σ_γ and x_i in place of W_i.
	// That collapses correctly when there are no random effects but over-
	// corrects Intercepts by 0.1–0.3 logit on random-intercept models
	// (because it discards the off-diagonal Σ_βu block that captures
	// β ↔ u shrinkage cancellation).  The full joint formula above is
	// numerically verified against the brute-force six-pattern tensor
	// sum on synthetic GLMMs to machine precision.
	Eigen::VectorXd sla_delta;

	// Within-component third central moment of the marginal posterior of
	// β_j at this grid point:
	//
	//   sla_S_j  =  Σ_i ℓ'''(η̂_i) · (Σ_γ W_i)_j³
	//
	// This is the cube of the same SW(i, j) = (Σ_γ W_i)_j used in sla_delta,
	// weighted by ℓ''' and summed over observations.  Same derivation, one
	// extra cube and dot.  Gives the standardized third cumulant κ_3_j =
	// sla_S_j / σ_β,j³ (where σ_β,j² = vcov_beta(j, j)) of the within-
	// component Edgeworth-expanded marginal posterior.
	//
	// Used by the mixture pd computation to add the per-component Edgeworth
	// CDF correction:
	//
	//   F_k(0) ≈ Φ(-μ_k/σ_k) − (κ_3_k/6) · φ(μ_k/σ_k) · ((μ_k/σ_k)² − 1)
	//
	// Without this correction, mix_cdf treats each component as Gaussian,
	// which combined with the SLA mean shift gives pd values inflated above
	// brms's MCMC truth when the posterior is skewed (canonical case:
	// binomial mixed-effects fits with random intercepts/slopes).
	//
	// Gaussian families: ℓ'''(η) ≡ 0 ⇒ sla_S = 0; populated as zeros for
	// code symmetry, same as sla_delta.
	Eigen::VectorXd sla_S;
	// The whole third-cumulant tensor of the β block at this grid point,
	//   T_abc = Σ_i ℓ‴(η̂_i) SW(i, a) SW(i, b) SW(i, c),
	// packed (a ≤ b ≤ c, PosteriorForm::skew), so that the post hoc
	// functions can give a linear function l'β the same Edgeworth correction
	// of pd as the coefficient table gives β_j (T_jjj = sla_S_j): its third
	// cumulant is Σ T_abc l_a l_b l_c (audit A7-F9). Non-Gaussian PIRLS grid
	// points with at most SKEW_TENSOR_MAX_DIM coefficients only; empty
	// otherwise.
	Eigen::VectorXd sla_T;
	// Populated only for non-Gaussian PIRLS grid points; empty otherwise.
	// Used by compute_grid_waic to sample u from its Laplace-approximate
	// conditional posterior u|β,θ,y, matching the Gaussian closed-form path.
	//   working_weights[i] = μ'(η̂_i)² / V(μ̂_i)   (IRLS / Fisher weight at
	//     convergence; what PIRLS iterates with — always non-negative)
	//   working_response[i] = η̂_i + (y_i − μ̂_i) / μ'(η̂_i)   (without offset,
	//     on the Xβ+Zu scale matching solve_pirls convention)
	Eigen::VectorXd working_weights;
	Eigen::VectorXd working_response;

	// Student-t only: the **observed-Hessian** (a.k.a. exact Laplace) weights
	// at the grid point's mode,
	//
	//   w_L_i = (ν+1)(νσ² − r_i²) / (νσ² + r_i²)²
	//
	// vs the Fisher / IRLS form (ν+1)/(νσ²+r²) stored in working_weights.
	// Used by compute_grid_waic to build the M_k that defines the
	// posterior covariance of u | β, θ, y in the Laplace approximation.
	// This matches the convention of student_full_log_det_H_hybrid (used by
	// the optimizer's Laplace correction): observed Hessian where PD,
	// Fisher fallback elsewhere — keeping both code paths consistent.
	//
	// Fisher weights overestimate u-precision when |r| < σ√ν (which is the
	// typical residual regime), shrinking u^(s) draws toward the mode and
	// inflating WAIC's lppd. Using observed-Hessian weights here closes
	// most of the documented WAIC gap vs brms HMC for Student-t fits.
	//
	// `hessian_response` is the matching pseudo-response z_L such that
	//   M_L⁻¹ Z' W_L (z_L − X β̂_k)  =  û_k
	// at the grid point's mode, with M_L = Z' W_L Z + D_k⁻¹. The closed
	// form for Student-t (identity link) is
	//   z_L_i = (X β̂_k + Z û_k)_i + r̂_i · (νσ² + r_i²) / (νσ² − r_i²)
	// on the no-offset scale, matching working_response. Using this with
	// the matching W_L makes Z' W_L (z_L − μ̂_k) = D⁻¹ û_k via the score
	// equation, recovering û_k as required.
	//
	// **Outliers and PD-ness.** For |r_i| > σ√ν, w_L_i is negative —
	// individual observations contribute negatively to M_L. This is fine:
	// M_L = Z' W_L Z + D_k⁻¹ can still be PD if the prior precision D_k⁻¹
	// dominates the negative pile. eval_pirls_grid_point therefore
	// populates these fields *unconditionally* for Student-t, and
	// compute_grid_waic does the runtime PD check via Cholesky on the
	// resulting M_k (falling back to working_weights when LDLT fails).
	// The closed-form z_L is numerically robust thanks to lim_{r²→νσ²}
	// w_L · z_L being finite (= w_F · r̂ + w_L · μ̂); a defensive
	// epsilon in the divisor prevents exact-zero IEEE pathology.
	//
	// Both vectors are empty for non-Student families. compute_grid_waic
	// must use working_weights/working_response when either is empty.
	Eigen::VectorXd hessian_weights;
	Eigen::VectorXd hessian_response;
};


// Check whether a grid point produced valid results.
// Returns false if β, diag(Σ), or the neg-log-posterior contain NaN or Inf,
// which can happen when the inner solve (Henderson or PIRLS) fails to converge
// at an extreme hyperparameter configuration — e.g. a near-singular random-slope
// covariance matrix pushed further by the CCD grid.
static bool grid_point_valid(const GridPointResult &gpr, intptr_t p)
{
	if (!std::isfinite(gpr.neg_log_posterior))
		return false;
	if (gpr.beta.size() != p)
		return false;
	for (intptr_t j = 0; j < p; j++)
	{
		if (!std::isfinite(gpr.beta[j]))
			return false;
		if (gpr.vcov_beta.rows() > j && !std::isfinite(gpr.vcov_beta(j, j)))
			return false;
		if (gpr.vcov_beta.rows() > j && gpr.vcov_beta(j, j) < 0)
			return false;
	}
	return true;
}


// Sanitise grid evaluation results: set invalid points to -∞ log-posterior
// (zero weight) and zero out their beta/vcov_beta to prevent NaN propagation
// (since 0 × NaN = NaN in IEEE 754).  Returns the number of valid points.
// Throws a user-friendly error if no valid points remain.
static intptr_t sanitise_grid_points(
	std::vector<GridPointResult> &results,
	std::vector<double> &log_posterior,
	intptr_t n_grid, intptr_t p)
{
	intptr_t n_valid = 0;
	for (intptr_t k = 0; k < n_grid; k++)
	{
		if (grid_point_valid(results[k], p))
		{
			n_valid++;
		}
		else
		{
			log_posterior[k] = -std::numeric_limits<double>::infinity();
			// Zero out results so that w[k] * beta[k] = 0 * 0 = 0, not 0 * NaN.
			results[k].beta = Eigen::VectorXd::Zero(p);
			results[k].vcov_beta = Eigen::MatrixXd::Zero(p, p);
			results[k].sla_delta = Eigen::VectorXd::Zero(p);
			results[k].neg_log_posterior = std::numeric_limits<double>::infinity();
		}
	}
	if (n_valid == 0)
	{
		throw error(
			"Bayesian grid integration failed: all %ld evaluation points produced "
			"invalid results (NaN or non-finite values). This typically happens when "
			"the model is too complex for the data — for example, a random-slope "
			"specification whose variance cannot be estimated reliably. Consider "
			"simplifying the random-effects structure (e.g. removing random slopes "
			"or using a random-intercept-only model).", (long)n_grid);
	}
	return n_valid;
}


// Finite-difference Hessian of an objective at a given point.
//
// With a box (Student-t log ν), a bounded coordinate within h of its bound
// is evaluated at a stencil centre moved inside the box, so the Hessian
// never mixes the flat (clamped) region outside it with the objective
// inside; at an interior point the stencil, and the result, are unchanged.
template<typename Objective>
static Eigen::MatrixXd compute_fd_hessian_steps(const Objective &obj,
                                                  const Eigen::VectorXd &theta_at,
                                                  const std::vector<double> &h,
                                                  const Box *box = nullptr)
{
	intptr_t dim = theta_at.size();
	std::vector<double> fp(dim), fm(dim);
	Eigen::VectorXd theta = theta_at;
	for (intptr_t j = 0; j < dim; j++)
	{
		if (box && box->bounded(j)) theta[j] = box->fd_centre(j, theta_at[j], h[j]);
	}
	double f0 = obj.eval(theta);

	for (intptr_t j = 0; j < dim; j++)
	{
		Eigen::VectorXd tp = theta, tm = theta;
		tp[j] += h[j];
		tm[j] -= h[j];
		fp[j] = obj.eval(tp);
		fm[j] = obj.eval(tm);
	}

	Eigen::MatrixXd H(dim, dim);
	for (intptr_t j = 0; j < dim; j++) {
		H(j, j) = (fp[j] - 2.0 * f0 + fm[j]) / (h[j] * h[j]);
	}

	for (intptr_t j = 0; j < dim; j++)
	{
		for (intptr_t k = j + 1; k < dim; k++)
		{
			Eigen::VectorXd tpp = theta, tpm = theta, tmp = theta, tmm = theta;
			tpp[j] += h[j]; tpp[k] += h[k];
			tpm[j] += h[j]; tpm[k] -= h[k];
			tmp[j] -= h[j]; tmp[k] += h[k];
			tmm[j] -= h[j]; tmm[k] -= h[k];

			double val = (obj.eval(tpp) - obj.eval(tpm)
			              - obj.eval(tmp) + obj.eval(tmm))
			             / (4.0 * h[j] * h[k]);
			H(j, k) = val;
			H(k, j) = val;
		}
	}
	return H;
}

// The same with the steps h_j = h_scale · max(|θ_j|, 1).
template<typename Objective>
static Eigen::MatrixXd compute_fd_hessian(const Objective &obj,
                                            const Eigen::VectorXd &theta_at,
                                            double h_scale = 1e-4,
                                            const Box *box = nullptr)
{
	std::vector<double> h(theta_at.size());
	for (intptr_t j = 0; j < theta_at.size(); j++) h[j] = h_scale * std::max(std::abs(theta_at[j]), 1.0);
	return compute_fd_hessian_steps(obj, theta_at, h, box);
}

// Finite-difference Hessian with the steps of the first n_scaled
// coordinates set by the curvature (audit A7-F8): a pilot second difference
// along each of them at the step 1e-3 · max(|θ_j|, 1) estimates H_jj, and
// the Hessian is then taken with h_j = rel / √H_jj, a fixed fraction of the
// standard error of θ_j given the others. These are the coordinates whose
// scale is that of the data (the fixed effects: in the units of the
// response for an identity link), where the step of 1e-3 · max(|θ_j|, 1)
// depends on the units: for a coefficient of a model whose response is in
// kHz it was 0.7 of its standard error (second differences biased by 2 %),
// and for a coefficient near zero of a response in large units a tiny
// fraction of it (rounding amplified). The other coordinates (logarithms
// of SDs and dispersions, correlations through tanh) keep that step: they
// do not depend on units, and along a weakly identified variance a fraction
// of its large standard error would reach far into the region where the
// log-likelihood is not quadratic (a near-singular logistic random-slope
// fit moved 0.8 % away from glmmTMB). Where the pilot curvature is not
// positive the pilot step is kept; on a bounded coordinate the step is at
// most a quarter of the width of the box.
template<typename Objective>
static Eigen::MatrixXd compute_fd_hessian_scaled(const Objective &obj,
                                                   const Eigen::VectorXd &theta_at,
                                                   double rel,
                                                   intptr_t n_scaled,
                                                   const Box *box = nullptr)
{
	const intptr_t dim = theta_at.size();
	std::vector<double> h(dim);
	Eigen::VectorXd centre = theta_at;
	for (intptr_t j = 0; j < dim; j++)
	{
		h[j] = 1e-3 * std::max(std::abs(theta_at[j]), 1.0);
		if (box && box->bounded(j)) centre[j] = box->fd_centre(j, theta_at[j], h[j]);
	}
	const double f0 = obj.eval(centre);
	for (intptr_t j = 0; j < std::min(n_scaled, dim); j++)
	{
		Eigen::VectorXd tp = centre, tm = centre;
		tp[j] += h[j];
		tm[j] -= h[j];
		const double hjj = (obj.eval(tp) - 2.0 * f0 + obj.eval(tm)) / (h[j] * h[j]);
		if (std::isfinite(hjj) && hjj > 0)
		{
			double hs = rel / std::sqrt(hjj);
			if (box && std::isfinite(box->lo[j]) && std::isfinite(box->hi[j]))
				hs = std::min(hs, 0.25 * (box->hi[j] - box->lo[j]));
			if (std::isfinite(hs) && hs > 0) h[j] = hs;
		}
	}
	return compute_fd_hessian_steps(obj, theta_at, h, box);
}


// Radius of the CCD design (distance of every non-centre point from the
// origin, in standardized units) for d hyperparameters.
//
// The centre weight of the moment-matching rule is 1 − d/δ² (see
// ccd_base_weights), so a fixed δ = 3 would drive it to zero at d = 9 and
// negative beyond. Growing δ as 1.1·√d — just outside the radius √d where a
// d-dimensional standard normal concentrates, the f₀ = 1.1 scaling that Rue,
// Martino & Chopin (2009) discuss for the CCD design — keeps the centre
// weight at 1 − 1/1.21 ≈ 0.17 for every d ≥ 8. For d ≤ 7, 1.1·√d < 3 and δ
// stays at exactly 3, so the
// designs validated against brms (d ≤ 6) are unchanged.
static double ccd_radius(intptr_t d)
{
	return std::max(3.0, 1.1 * std::sqrt((double) d));
}


// Construct CCD grid points in standardized z-space.
// Returns a vector of grid points (each d-dimensional), centre first.
// CCD(d) = center (1) + axial (2d) + corners, all non-centre points at
// distance delta from the origin:
//   d = 1       no corners (they would coincide with the axial points)
//   2 ≤ d ≤ 6   full factorial, 2^d corners
//   d > 6       two-level fractional factorial, 2N corners with N the
//               smallest power of two ≥ d + 1 (N ≤ 2d)
// delta = axial distance in standardized units (see ccd_radius).
static std::vector<Eigen::VectorXd> build_ccd_points(intptr_t d, double delta = 3.0)
{
	std::vector<Eigen::VectorXd> points;

	// Center point
	points.push_back(Eigen::VectorXd::Zero(d));

	// Axial points: ±δ along each axis
	for (intptr_t j = 0; j < d; j++)
	{
		Eigen::VectorXd z_plus = Eigen::VectorXd::Zero(d);
		Eigen::VectorXd z_minus = Eigen::VectorXd::Zero(d);
		z_plus[j] = delta;
		z_minus[j] = -delta;
		points.push_back(z_plus);
		points.push_back(z_minus);
	}

	// Corner points: ±(δ/√d) in all dimensions.
	// Skip if d == 1: corner_val = δ/√1 = δ coincides exactly with the axial
	// points already placed at ±δ. Including them would duplicate grid
	// locations and double their weight in the mixture posterior, biasing
	// β moments and inflating the log-marginal likelihood. This case arises
	// for non-Gaussian GLMMs with a single random intercept and no extra
	// dispersion parameter (binomial/Poisson with (1|group) only).
	if (d >= 2 && d <= 6)
	{
		// Full factorial: all 2^d sign combinations.
		double corner_val = delta / std::sqrt((double)d);
		intptr_t n_corners = 1 << d;  // 2^d
		for (intptr_t mask = 0; mask < n_corners; mask++)
		{
			Eigen::VectorXd z(d);
			for (intptr_t j = 0; j < d; j++) {
				z[j] = (mask & (1 << j)) ? corner_val : -corner_val;
			}
			points.push_back(z);
		}
	}
	else if (d > 6)
	{
		// Fractional factorial, to avoid the 2^d blowup. The corners cannot
		// simply be dropped: they carry half of each second moment (see
		// ccd_base_weights), and the sign patterns must have mutually
		// orthogonal columns for the cross moments E[z_i z_j] to vanish.
		//
		// Take the Sylvester Hadamard matrix of order N = 2^m ≥ d + 1,
		// H(r, c) = (−1)^popcount(r & c). Its columns are mutually
		// orthogonal; column 0 is constant and is dropped, columns 1..d
		// give the signs of the d coordinates. The N rows plus their mirror
		// images −row give 2N corners with
		//   Σ z_i = 0,   Σ z_i z_j = 2N · (δ²/d) · [i = j],
		// and vanishing odd moments of every order (mirror symmetry).
		double corner_val = delta / std::sqrt((double)d);
		intptr_t N = 1;
		while (N < d + 1) N <<= 1;

		for (int mirror = 0; mirror < 2; mirror++)
		{
			double sign = mirror ? -1.0 : 1.0;
			for (intptr_t r = 0; r < N; r++)
			{
				Eigen::VectorXd z(d);
				for (intptr_t j = 0; j < d; j++)
				{
					// Parity of popcount(r & (j + 1)).
					intptr_t bits = r & (j + 1);
					bool odd = false;
					while (bits) { odd = !odd; bits &= bits - 1; }
					z[j] = (odd ? -corner_val : corner_val) * sign;
				}
				points.push_back(z);
			}
		}
	}

	return points;
}


// Compute moment-matching CCD quadrature base weights for Gaussian integration
// in z-space (w.r.t. the standard multivariate normal N(0, I)). These weights
// pair with the grid points returned by build_ccd_points.
//
// Design: weights are chosen to integrate Gaussian moments exactly up to 2nd
// order (∫ 1·φ = 1, ∫ z_i·φ = 0, ∫ z_i z_j·φ = [i = j]). With 3 unknown
// weights (center, axial, corner) and 2 constraints for d ≥ 2, the
// under-determined system is closed by imposing that the axial and the
// corner classes each carry half of every second moment — a common
// convention in the CCD literature that produces positive weights whenever
// δ² > d (guaranteed by ccd_radius).
//
// Closed form, with n_c the number of corner points actually present in the
// design (2^d for the full factorial, 2N for the fractional one):
//   no corners (d = 1 — see build_ccd_points):
//     w_axial  = 1 / (2 δ²)     per axial point
//     w_center = 1 − 2d · w_axial
//   with corners (d ≥ 2):
//     w_axial  = 1 / (4 δ²)            per axial point
//     w_corner = d / (2 n_c δ²)        per corner point
//     w_center = 1 − 2d · w_axial − n_c · w_corner  =  1 − d/δ²
//
// The weights are derived from the corner count rather than from d alone so
// that the rule stays exact whatever corner set build_ccd_points returns. (An
// earlier version hard-coded n_c = 2^d and kept w_axial = 1/(4δ²) for d > 6,
// where no corners were generated: the rule then integrated z_i² to ½, which
// shrank every hyperparameter posterior SD by a factor √½ and halved the
// between-grid-point part of the mixture variance of β.)
//
// Points are classified by the number of non-zero components in z_k:
//   0 non-zero  → center (exactly one such point, by construction)
//   1 non-zero  → axial
//   ≥ 2 non-zero → corner
//
// When combined with the density-ratio correction P(θ_k|y) / φ(z_k), the
// effective grid weights produce a proper integration rule against the true
// posterior that reduces to exact CCD quadrature of Gaussian moments in the
// concentrated-posterior limit. This is the mechanism that prevents the
// mixture variance from collapsing to Σ(θ*) when the hyperparameter posterior
// is approximately Gaussian.
//
// Reference: Rue, Martino & Chopin (2009), JRSS-B 71(2), §6.5; design-of-
// experiments literature on central composite designs.
static std::vector<double> ccd_base_weights(intptr_t d, double delta,
                                             const std::vector<Eigen::VectorXd> &z_points)
{
	intptr_t n_pts = (intptr_t) z_points.size();
	std::vector<double> w(n_pts, 0.0);
	if (n_pts == 0 || d <= 0) return w;

	double delta2 = delta * delta;
	if (delta2 <= 0) return w;

	// Classify the points: 0 = center, 1 = axial, 2 = corner.
	std::vector<int> kind(n_pts, 0);
	intptr_t n_corner = 0;
	intptr_t center_idx = -1;
	for (intptr_t k = 0; k < n_pts; k++)
	{
		int nonzero = 0;
		for (intptr_t j = 0; j < d; j++) {
			if (std::abs(z_points[k][j]) > 1e-10) nonzero++;
		}
		if (nonzero == 0)       { kind[k] = 0; center_idx = k; }
		else if (nonzero == 1)  { kind[k] = 1; }
		else                    { kind[k] = 2; n_corner++; }
	}

	double w_axial, w_corner;
	if (n_corner == 0)
	{
		// The axial points carry the whole second moment.
		w_axial = 1.0 / (2.0 * delta2);
		w_corner = 0.0;
	}
	else
	{
		// Axial and corner classes carry half of the second moment each.
		w_axial = 1.0 / (4.0 * delta2);
		w_corner = (double) d / (2.0 * (double) n_corner * delta2);
	}

	for (intptr_t k = 0; k < n_pts; k++)
	{
		if (kind[k] == 0)       w[k] = 0.0;
		else if (kind[k] == 1)  w[k] = w_axial;
		else                    w[k] = w_corner;
	}

	// Set the center weight from the normalisation constraint.
	if (center_idx >= 0)
	{
		double non_center_sum = 0;
		for (intptr_t k = 0; k < n_pts; k++) {
			if (k != center_idx) non_center_sum += w[k];
		}
		w[center_idx] = 1.0 - non_center_sum;
	}

	// Defensive renormalisation (guards against floating-point drift and
	// against designs where the center might be missing).
	double sum_w = 0;
	for (double wk : w) sum_w += wk;
	if (sum_w > 0) {
		for (intptr_t k = 0; k < n_pts; k++) w[k] /= sum_w;
	}
	return w;
}
// returns β̂(θ), Σ_β(θ), and the neg-log-posterior.
static GridPointResult eval_gaussian_grid_point(
	const Eigen::VectorXd &theta,
	const GaussianCholObjective &obj,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p, intptr_t n_chol,
	const PriorSpec *priors,
	const Array<String> *coef_names,
	const Eigen::VectorXd *off_ptr = nullptr)
{
	GridPointResult gpr;

	// ── Unpack θ → D_inv, sigma2 ─────────────────────────────────
	std::vector<Eigen::MatrixXd> D_inv(lay.G);
	std::vector<double> log_det_Dg(lay.G);
	intptr_t chol_pos = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		Eigen::MatrixXd L = unpack_cholesky(theta.data() + chol_pos, qg);
		D_inv[g] = cholesky_to_precision(L);
		log_det_Dg[g] = log_det_D(theta.data() + chol_pos, qg);
		chol_pos += n_chol_params(qg);
	}
	double sigma2 = std::exp(2.0 * theta[n_chol]);

	// ── Solve Henderson → β̂, û ───────────────────────────────────
	auto inner = solve_gaussian_henderson(D_inv, log_det_Dg, sigma2,
	                                       Xm, ym, lay, n, p,
	                                       priors, coef_names, off_ptr);
	gpr.beta = inner.beta;

	// ── Neg-log-posterior (reuse objective which includes all prior terms) ──
	gpr.neg_log_posterior = obj.eval(theta);

	// ── Conditional Var(β|θ) from Henderson inverse ──────────────
	intptr_t G = lay.G;
	intptr_t J = lay.J_total;
	intptr_t sdim = p + J;
	double inv_sigma2 = 1.0 / sigma2;

	Eigen::MatrixXd C = Eigen::MatrixXd::Zero(sdim, sdim);

	// X'WX (Gaussian: W = (1/σ²)I)
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t j1 = 0; j1 < p; j1++)
		{
			double wx = Xm(i, j1) * inv_sigma2;
			for (intptr_t j2 = j1; j2 < p; j2++)
				C(j1, j2) += wx * Xm(i, j2);
		}
	}
	for (intptr_t j1 = 0; j1 < p; j1++)
		for (intptr_t j2 = j1 + 1; j2 < p; j2++)
			C(j2, j1) = C(j1, j2);

	// Prior precision on fixed effects
	if (priors && coef_names)
		resolve_fixed_prior(*priors, *coef_names, p).add_to(C, nullptr);

	// D⁻¹ blocks
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = p + lay.offset[g] + j * qg;
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					C(base + t1, base + t2) += D_inv[g](t1, t2);
		}
	}

	// X'WZ, Z'WX, Z'WZ
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g1 = 0; g1 < G; g1++)
		{
			intptr_t j1 = (*lay.group_indices[g1])[i];
			intptr_t q1 = lay.q[g1];
			intptr_t base1 = p + lay.offset[g1] + j1 * q1;

			for (intptr_t t = 0; t < q1; t++)
			{
				double wz = inv_sigma2 * lay.Z(g1, i, t);
				for (intptr_t j = 0; j < p; j++) {
					double val = Xm(i, j) * wz;
					C(j, base1 + t) += val;
					C(base1 + t, j) += val;
				}
			}

			for (intptr_t t1 = 0; t1 < q1; t1++)
			{
				double wz1 = inv_sigma2 * lay.Z(g1, i, t1);
				for (intptr_t t2 = t1; t2 < q1; t2++) {
					double val = wz1 * lay.Z(g1, i, t2);
					C(base1 + t1, base1 + t2) += val;
					if (t1 != t2) C(base1 + t2, base1 + t1) += val;
				}
			}

			for (intptr_t g2 = g1 + 1; g2 < G; g2++)
			{
				intptr_t j2 = (*lay.group_indices[g2])[i];
				intptr_t q2 = lay.q[g2];
				intptr_t base2 = p + lay.offset[g2] + j2 * q2;

				for (intptr_t t1 = 0; t1 < q1; t1++)
				{
					double wz1 = inv_sigma2 * lay.Z(g1, i, t1);
					for (intptr_t t2 = 0; t2 < q2; t2++) {
						double val = wz1 * lay.Z(g2, i, t2);
						C(base1 + t1, base2 + t2) += val;
						C(base2 + t2, base1 + t1) += val;
					}
				}
			}
		}
	}

	Eigen::LDLT<Eigen::MatrixXd> ldlt(C);
	Eigen::MatrixXd Cinv = ldlt.solve(Eigen::MatrixXd::Identity(sdim, sdim));
	gpr.vcov_beta = Cinv.topLeftCorner(p, p);

	// Gaussian: ℓ'''(η) ≡ 0, so the SLA correction is identically zero.
	gpr.sla_delta = Eigen::VectorXd::Zero(p);
	gpr.sla_S     = Eigen::VectorXd::Zero(p);

	return gpr;
}


// Evaluate a non-Gaussian GLMM at a single grid point θ:
// returns β̂(θ), Σ_β(θ), and the neg-log-posterior.
//
// θ layout: (chol_1, ..., chol_G, [log disp...])
// where n_disp = 0 (binomial/Poisson), 1 (NB/beta), or 2 (Student t).
//
// The neg-log-posterior is computed from the PIRLS result + prior terms
// to avoid a redundant PIRLS solve (which PirlsObjective::eval would do).
//
// u_init: if size == lay.J_total, used as warm start for the inner PIRLS
// solver. Cold-starting from u=0 on binomial GLMMs with strong random
// effects can OVERSHOOT to a non-mode point (see comment at the
// declaration of phase2_warm_u in the public mixed_model entry point);
// passing the joint optimizer's converged û here keeps PIRLS at the
// true conditional mode.
static GridPointResult eval_pirls_grid_point(
	const Eigen::VectorXd &theta,
	const Family &fam,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p, intptr_t n_chol,
	const Eigen::VectorXd &beta_init,
	const PriorSpec *priors,
	const Array<String> *coef_names,
	const Eigen::VectorXd *off_ptr = nullptr,
	const Eigen::VectorXd &u_init = Eigen::VectorXd())
{
	GridPointResult gpr;
	intptr_t G = lay.G;

	// ── Unpack θ → D_inv ─────────────────────────────────────────
	std::vector<Eigen::MatrixXd> D_inv(G);
	std::vector<double> log_det_Dg(G);
	intptr_t chol_pos = 0;
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		Eigen::MatrixXd L = unpack_cholesky(theta.data() + chol_pos, qg);
		D_inv[g] = cholesky_to_precision(L);
		log_det_Dg[g] = log_det_D(theta.data() + chol_pos, qg);
		chol_pos += n_chol_params(qg);
	}

	// ── Create appropriate family with dispersion from θ ─────────
	ProfiledResult res;
	if (fam.name == "negbin")
	{
		double theta_nb = std::exp(theta[n_chol]);
		auto fam_nb = Family::negbin(theta_nb);
		res = solve_pirls(D_inv, log_det_Dg, fam_nb, Xm, ym, lay, n, p,
		                   beta_init, u_init, priors, coef_names, off_ptr);
	}
	else if (fam.name == "beta")
	{
		double phi_beta = std::exp(theta[n_chol]);
		auto fam_beta = Family::beta(phi_beta);
		res = solve_pirls(D_inv, log_det_Dg, fam_beta, Xm, ym, lay, n, p,
		                   beta_init, u_init, priors, coef_names, off_ptr);
	}
	else if (fam.name == "student")
	{
		double sigma_t = std::exp(theta[n_chol]);
		double nu_t = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
		auto fam_t = Family::student(sigma_t, nu_t);
		res = solve_pirls(D_inv, log_det_Dg, fam_t, Xm, ym, lay, n, p,
		                   beta_init, u_init, priors, coef_names, off_ptr);
	}
	else
	{
		// Binomial, Poisson: no extra dispersion parameters.
		res = solve_pirls(D_inv, log_det_Dg, fam, Xm, ym, lay, n, p,
		                   beta_init, u_init, priors, coef_names, off_ptr);
	}

	gpr.beta = res.beta;

	// ── Neg-log-posterior ────────────────────────────────────────
	// res.laplace_nll already includes -log p(β̂) from solve_pirls.
	// Add variance-component priors (same as PirlsObjective::eval).
	double nll = res.laplace_nll;
	if (priors)
	{
		std::vector<Eigen::MatrixXd> D_cov(G);
		for (intptr_t g = 0; g < G; g++)
			D_cov[g] = D_inv[g].inverse();
		nll -= variance_prior_log_density(D_cov, *priors, lay);

		// Student-t dispersion priors (Site 3 of 3 — see invariant block
		// at student_nu_prior_log_density). Must match Site 1 and Site 2.
		//
		// This site evaluates the joint NLL at each CCD grid point;
		// adding the prior here ensures the grid weights reflect the
		// with-prior posterior, consistent with where the MAP (theta_star)
		// was found upstream.
		//
		// ν is clamped to [NU_MIN, NU_MAX] to match Sites 1/2 — the CCD grid
		// can spread far from theta_star, so grid points outside the
		// prior support are routine. Clamping makes the prior contribution
		// saturate cleanly at the boundary so the per-grid-point NLL is
		// well-defined throughout the integration domain.
		if (fam.name == "student")
		{
			double sigma_t = std::exp(theta[n_chol]);
			double nu_t    = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
			nll -= student_sigma_prior_log_density(sigma_t, *priors);
			nll -= student_nu_prior_log_density(nu_t, *priors);
		}
		if (fam.name == "negbin" || fam.name == "beta")
			nll -= dispersion_prior_log_density(fam, theta[n_chol], *priors);
	}

	// ── Student-t: replace IRLS log_det_Huu with observed-Hessian ──
	//
	// solve_pirls computes the Laplace correction ½ log|H_uu| using
	// `fam.custom_weights`, which for Student-t returns the IRLS form
	//
	//   w_PIRLS = (ν+1) / (νσ² + r²)
	//
	// Despite its name, this is neither the Fisher information nor the
	// observed Hessian — it's the score-equation linearization weight
	// PIRLS iterates with, chosen so that w·(z − μ) reproduces the score
	// for an identity link. For canonical-link exponential-family models
	// (Gaussian, Poisson with log link, binomial with logit link), w_PIRLS
	// coincides with the observed Hessian, so the Laplace approximation is
	// correct as computed by solve_pirls. (The negative binomial with log
	// link is not canonical: it has its own observed weights,
	// Family::observed_weights, audit A3b-F3.) For Student-t — which is not an exponential
	// family — w_PIRLS differs from the observed Hessian
	//
	//   w_obs = (ν+1)(νσ² − r²) / (νσ² + r²)²
	//
	// at every observation, even at the mode. The Laplace approximation
	// to ∫ p(y, u | β, θ) du is the **observed Hessian** form by the
	// standard derivation (second-order Taylor expansion of -log p around
	// û). Using w_PIRLS in its place biases log p(y | θ) by an amount
	// that varies with ν: the bias is most negative at small ν (more
	// outlier mass with |r| > σ√ν makes w_obs and w_PIRLS diverge most),
	// so the marginal posterior of ν is systematically biased UPWARD.
	// Empirically: ~8% upward at moderate complexity, ~20% on crossed
	// random-effects designs (validated against brms HMC).
	//
	// We therefore replace the IRLS Laplace term with the observed-Hessian
	// (hybrid: observed where PD, Fisher fallback otherwise) form at every
	// CCD grid point. This is the same correction applied at the two other
	// Student-t Laplace evaluation sites: PirlsObjective::eval (outer
	// frequentist optimizer, line ~2048) and the post-fit logLik adjustment
	// at the bottom of mixed_model() (line ~7831). All three sites use the
	// same hybrid weight form at the same converged μ̂, so the marginal
	// posterior of θ, the frequentist MLE, and the reported logLik are
	// internally consistent. Modifying any one site without the others
	// would re-introduce the bias.
	//
	// Cost: two extra log-det evaluations per grid point. For typical
	// phonetic data (J ≲ 100, n_grid ≲ 100), this is microseconds.
	std::optional<StudentLaplaceTerm> student_term;
	if (fam.name == "student" && lay.J_total > 0)
	{
		double sigma_t = std::exp(theta[n_chol]);
		double nu_t    = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
		double nu_sigma2 = nu_t * sigma_t * sigma_t;

		// Recompute IRLS log_det at the converged μ — this is what's
		// implicitly included in res.laplace_nll.
		Eigen::VectorXd w_irls(n);
		for (intptr_t i = 0; i < n; i++) {
			double r = ym[i] - res.mu[i];
			w_irls[i] = (nu_t + 1.0) / (nu_sigma2 + r * r);
		}
		double log_det_irls = full_log_det_H(w_irls, D_inv, lay, n);

		LaplaceMethod method;
		double log_det_hybrid = student_full_log_det_H_hybrid(
		    ym, res.mu, sigma_t, nu_t, D_inv, lay, n, method);

		// Replace the Laplace term: -½ log_det_irls + ½ log_det_hybrid
		nll += 0.5 * (log_det_hybrid - log_det_irls);
		student_term = StudentLaplaceTerm{log_det_hybrid, method};
	}

	// β in the Laplace approximation with u: the same function as the mode
	// (PirlsObjective::eval), so that the grid is weighted by p̃(θ | y) of
	// the hyperparameters with β integrated out (audit A5a-F3).
	if (priors && coef_names && std::isfinite(nll) && nll < 1e9)
	{
		const bool st = (fam.name == "student");
		nll += bayes_fixed_effects_term(res, fam,
		                                st ? std::exp(theta[n_chol]) : 0.0,
		                                st ? std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX) : 0.0,
		                                student_term ? &*student_term : nullptr,
		                                ym, Xm, D_inv, lay, n, p, *priors, *coef_names);
	}

	gpr.neg_log_posterior = nll;

	// ── Conditional Var(β|θ) from Henderson inverse ──────────────
	// Working weights from the converged μ̂ (and η̂, with the offset, which
	// solve_pirls returns with it, for the binomial: see glm_working).
	const Eigen::VectorXd eta_full_gp = res.eta.size() == n ? res.eta : Eigen::VectorXd(fam.link(res.mu));
	Eigen::VectorXd w_gp(n);
	Family fam_gp = fam;
	if (fam.name == "negbin")
		fam_gp = Family::negbin(std::exp(theta[n_chol]));
	else if (fam.name == "beta")
		fam_gp = Family::beta(std::exp(theta[n_chol]));
	else if (fam.name == "student")
		fam_gp = Family::student(std::exp(theta[n_chol]),
		                          std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX));

	if (fam.name == "beta")
	{
		// Beta: expected Fisher info weight for Var(β|θ).
		// I_ββ = φ² · X' diag(w_i) X,
		//   w_i = [μ_i(1-μ_i)]² · [ψ'(μ_i φ) + ψ'((1-μ_i) φ)]
		// This is also the weight the inner solver iterates with
		// (Family::beta custom_weights); the generic weight
		// (dμ/dη)²/V = μ(1-μ)(1+φ) would under-estimate I_ββ when μ is
		// far from 0.5 (Ferrari & Cribari-Neto 2004, eq. 5).
		double phi_b = std::exp(theta[n_chol]);
		double phi_sq = phi_b * phi_b;
		for (intptr_t i = 0; i < n; i++)
		{
			double mi = std::clamp(res.mu[i], 1e-10, 1.0 - 1e-10);
			double mu1m = mi * (1.0 - mi);
			double tri = boost::math::trigamma(mi * phi_b)
			             + boost::math::trigamma((1.0 - mi) * phi_b);
			w_gp[i] = phi_sq * mu1m * mu1m * tri;
		}
	}
	else if (fam_gp.custom_weights)
	{
		w_gp = fam_gp.custom_weights(ym, res.mu);
	}
	else
	{
		glm_working(fam_gp, ym, eta_full_gp, res.mu, w_gp, nullptr);
	}

	intptr_t J = lay.J_total;
	intptr_t sdim = p + J;
	Eigen::MatrixXd C = Eigen::MatrixXd::Zero(sdim, sdim);

	// X'WX
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t j1 = 0; j1 < p; j1++)
		{
			double wx = Xm(i, j1) * w_gp[i];
			for (intptr_t j2 = j1; j2 < p; j2++)
				C(j1, j2) += wx * Xm(i, j2);
		}
	}
	for (intptr_t j1 = 0; j1 < p; j1++)
		for (intptr_t j2 = j1 + 1; j2 < p; j2++)
			C(j2, j1) = C(j1, j2);

	// Prior precision on fixed effects
	if (priors && coef_names)
		resolve_fixed_prior(*priors, *coef_names, p).add_to(C, nullptr);

	// D⁻¹ blocks
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = p + lay.offset[g] + j * qg;
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					C(base + t1, base + t2) += D_inv[g](t1, t2);
		}
	}

	// X'WZ, Z'WX, Z'WZ
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g1 = 0; g1 < G; g1++)
		{
			intptr_t j1 = (*lay.group_indices[g1])[i];
			intptr_t q1 = lay.q[g1];
			intptr_t base1 = p + lay.offset[g1] + j1 * q1;

			for (intptr_t t = 0; t < q1; t++)
			{
				double wz = w_gp[i] * lay.Z(g1, i, t);
				for (intptr_t j = 0; j < p; j++) {
					double val = Xm(i, j) * wz;
					C(j, base1 + t) += val;
					C(base1 + t, j) += val;
				}
			}

			for (intptr_t t1 = 0; t1 < q1; t1++)
			{
				double wz1 = w_gp[i] * lay.Z(g1, i, t1);
				for (intptr_t t2 = t1; t2 < q1; t2++) {
					double val = wz1 * lay.Z(g1, i, t2);
					C(base1 + t1, base1 + t2) += val;
					if (t1 != t2) C(base1 + t2, base1 + t1) += val;
				}
			}

			for (intptr_t g2 = g1 + 1; g2 < G; g2++)
			{
				intptr_t j2 = (*lay.group_indices[g2])[i];
				intptr_t q2 = lay.q[g2];
				intptr_t base2 = p + lay.offset[g2] + j2 * q2;

				for (intptr_t t1 = 0; t1 < q1; t1++)
				{
					double wz1 = w_gp[i] * lay.Z(g1, i, t1);
					for (intptr_t t2 = 0; t2 < q2; t2++) {
						double val = wz1 * lay.Z(g2, i, t2);
						C(base1 + t1, base2 + t2) += val;
						C(base2 + t2, base1 + t1) += val;
					}
				}
			}
		}
	}

	Eigen::LDLT<Eigen::MatrixXd> ldlt(C);
	Eigen::MatrixXd Cinv = ldlt.solve(Eigen::MatrixXd::Identity(sdim, sdim));
	gpr.vcov_beta = Cinv.topLeftCorner(p, p);

	// ── Save working weights / response for conditional-u WAIC ──────
	//
	// The PIRLS-converged weights and a freshly computed working
	// response z_gp = η̂_no_offset + (y − μ̂) / μ'(η̂) define the local
	// Gaussian Laplace approximation to the conditional u | β, θ, y.
	// compute_grid_waic uses these to build M_k = Z'W_k Z + D_k⁻¹ and
	// sample u ~ N(û(β^(s)), M_k⁻¹) per posterior draw, capturing the
	// β ↔ u ridge cancellation that fixed-BLUP WAIC misses.
	//
	// Weight choice: we need the *IRLS* weight (what solve_pirls
	// iterated with), because the Laplace approximation to u | β, θ
	// is centered on PIRLS's converged mode.  For every family the w_gp
	// above is that weight: d²/v from the default branch, or the
	// family's custom_weights (Student t: the EM weight; beta: the
	// Fisher information φ²m²[ψ′(μφ) + ψ′((1−μ)φ)], with which
	// solve_pirls now iterates — it used to iterate with the
	// quasi-likelihood weight μ(1−μ)(1+φ), which this block then had to
	// recompute).
	//
	// η̂ is reconstructed from (β̂, û) to match PIRLS's offset-excluded
	// convention (see solve_pirls for why offset is excluded here).

	gpr.working_weights = w_gp;

	// ── Working response for IRLS / Fisher Laplace u-sampling ──────
	//
	// `eta_hat` here is X β̂ + Z û WITHOUT offset, matching solve_pirls's
	// internal convention. compute_grid_waic adds the offset back when
	// reconstructing η at sampling time, so the working response stored
	// here must also be on the no-offset scale.
	//
	// Same `eta_hat` is reused below for the Student-t Hessian-form
	// pseudo-response `z_L` so we can avoid recomputing the X β̂ + Z û
	// linear combination.
	Eigen::VectorXd eta_hat = Xm * res.beta;
	for (intptr_t g = 0; g < G; g++)
	{
		auto &idx = *lay.group_indices[g];
		intptr_t qg = lay.q[g];
		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t base = lay.offset[g] + idx[i] * qg;
			for (intptr_t t = 0; t < qg; t++)
				eta_hat[i] += lay.Z(g, i, t) * res.u[base + t];
		}
	}

	if (fam_gp.score_eta)
	{
		// Beta: z = η̂ + (∂ℓ/∂η)/w, the working response solve_pirls
		// iterates with, so that M⁻¹Z'W(z − Xβ̂) = û at the mode.
		Eigen::VectorXd sc = fam_gp.score_eta(ym, res.mu);
		gpr.working_response = Eigen::VectorXd(n);
		for (intptr_t i = 0; i < n; i++)
			gpr.working_response[i] = eta_hat[i] + sc[i] / std::max(w_gp[i], 1e-10);
	}
	else if (fam_gp.derivs_eta)
	{
		// Binomial: (y − μ)/max(dμ/dη, 1e-10) from η (see glm_working).
		Eigen::VectorXd w_z, zr;
		glm_working(fam_gp, ym, eta_full_gp, res.mu, w_z, &zr);
		gpr.working_response = eta_hat + zr;
	}
	else
	{
		Eigen::VectorXd me_z = fam_gp.mu_eta(res.mu);
		gpr.working_response = Eigen::VectorXd(n);
		for (intptr_t i = 0; i < n; i++)
		{
			double d = std::max(me_z[i], 1e-10);
			gpr.working_response[i] = eta_hat[i] + (ym[i] - res.mu[i]) / d;
		}
	}

	// ── Student-t: observed-Hessian Laplace data for WAIC u-sampling ──
	//
	// `working_weights` above are the Fisher-information / IRLS form
	//   w_F_i = (ν+1) / (νσ² + r_i²)
	// always non-negative — that's what PIRLS iterates with. But the
	// **observed Hessian** of -log p(y|μ) at the converged mode is
	//   w_L_i = (ν+1)(νσ² − r_i²) / (νσ² + r_i²)²
	// which is the form glmmTMB / TMB use for the Laplace correction
	// at convergence (see also student_full_log_det_H_hybrid).
	//
	// For |r_i| < σ√ν we have w_L_i > 0; for |r_i| > σ√ν, w_L_i is
	// negative. Crucially, `M = Z' diag(w_L) Z + D_k⁻¹` can still be
	// PD with a few negative w_L_i as long as D_k⁻¹ dominates the
	// negative contribution. We therefore populate these fields
	// *unconditionally* for Student-t and let compute_grid_waic do
	// the runtime PD check via Cholesky. The fraction of observations
	// with |r| > σ√ν is non-trivial at finite ν (≈ 10% at ν=4), so
	// the obs-level non-negativity check would defeat the purpose of
	// this fix on typical Student-t fits.
	//
	// The two forms agree at r=0 and as ν → ∞ (Gaussian limit).
	// For typical residuals (small r), w_L < w_F, so the Fisher form
	// **overestimates** the posterior precision of u | β, θ, y, leaving
	// the WAIC u-sampling concentration too tight around û_k. The
	// observable consequence is too-low p_waic and too-low WAIC, which
	// is exactly the validation gap vs brms HMC documented for the F2
	// random-effects fit.
	//
	// **Hessian pseudo-response.** We need z_L such that
	//     M_L⁻¹ Z' W_L (z_L − X β̂_k) = û_k
	// at the grid point's mode. The closed form
	//     z_L_i = (Xβ̂_k + Zû_k)_i + r̂_i · (νσ² + r²) / (νσ² − r²)
	// gives Z' W_L (z_L − μ̂_k) = Z' W_F r̂ = D⁻¹ û_k (the score
	// equation, satisfied at convergence), recovering û_k as required.
	// On the no-offset scale matching working_response.
	//
	// Numerical robustness: the formula divides by (νσ² − r²) which
	// can be near zero for observations exactly at |r_i| = σ√ν. The
	// product w_L · z_L stays bounded in the limit (it cancels to
	// w_F · r̂_i + w_L · (Xβ̂+Zû)_i), but exact division by zero would
	// produce Inf in IEEE 754. We floor |denom| at a tiny epsilon to
	// keep z_L finite; this preserves the product to within rounding
	// because w_L → 0 in lockstep with denom.

	if (fam.name == "student")
	{
		double sigma_t = std::exp(theta[n_chol]);
		double nu_t    = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
		double nu_sigma2 = nu_t * sigma_t * sigma_t;

		// Defensive epsilon to prevent exact division by zero in the
		// closed-form z_L when r² == νσ². See block comment above for
		// why this preserves the limit value of w_L · z_L.
		const double denom_floor = std::max(nu_sigma2, 1.0) * 1e-300;

		gpr.hessian_weights  = Eigen::VectorXd(n);
		gpr.hessian_response = Eigen::VectorXd(n);
		for (intptr_t i = 0; i < n; i++)
		{
			double r    = ym[i] - res.mu[i];
			double r2   = r * r;
			double sum  = nu_sigma2 + r2;
			double diff = nu_sigma2 - r2;
			if (std::abs(diff) < denom_floor)
				diff = (diff >= 0 ? 1.0 : -1.0) * denom_floor;
			gpr.hessian_weights[i]  = (nu_t + 1.0) * diff / (sum * sum);
			gpr.hessian_response[i] = eta_hat[i] + r * sum / diff;
		}
	}

	// ── Simplified Laplace correction (joint-covariance form) ──────
	//
	// Per-coefficient marginal-mean correction for π(β_j | θ, y) at this
	// grid point:
	//
	//   δ_j = ½ Σ_i ℓ'''(η̂_i) · (Σ_γ W_i)_j · (W_i^T Σ_γ W_i)
	//
	// where W_i = (x_i; z_i) is the i-th row of the augmented design and
	// Σ_γ = C⁻¹ is the joint posterior covariance of (β, u) — exactly the
	// `Cinv` already computed above for gpr.vcov_beta (we use the full
	// sdim × sdim matrix here, not just the top-left p × p block).
	//
	// Implementation cost: one (n × sdim) × (sdim × sdim) matmul to get
	// SW = W · Σ_γ, then a length-n dot loop for (W_i^T Σ_γ W_i), then a
	// (p × n) × (n × 1) gemv for the final δ.  Dominant term O(n · sdim²),
	// dwarfed by the PIRLS solve in fits that exercise it.
	//
	// For Gaussian families ℓ''' ≡ 0 ⇒ δ ≡ 0; this branch is skipped via
	// the `loglik_d3` guard.  For random-effects-free models the grid path
	// isn't entered at all (Phase 1's bayesian_adjust handles those).
	//
	// Verified against the brute-force six-pattern tensor sum on synthetic
	// binomial-logit GLMMs to machine precision in all of: random intercept,
	// random slope, strong-RE limit, and q=0 (reduces to Phase 1's formula).

	gpr.sla_delta = Eigen::VectorXd::Zero(p);
	gpr.sla_S     = Eigen::VectorXd::Zero(p);
	if (fam_gp.loglik_d3)
	{
		// η̂ on the full linear-predictor scale, with the offset (the
		// binomial's ℓ''' is computed from η, accurately for every η; the
		// other families' from μ).
		const Eigen::VectorXd &eta_hat_full = eta_full_gp;
		Eigen::VectorXd ell3 = fam_gp.loglik_d3(ym, res.mu, eta_hat_full);

		// Augmented design W = (X | Z), materialised row-by-row.
		Eigen::MatrixXd Wmat = Eigen::MatrixXd::Zero(n, sdim);
		Wmat.leftCols(p) = Xm;
		for (intptr_t i = 0; i < n; i++)
		{
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t jlev = (*lay.group_indices[g])[i];
				intptr_t qg = lay.q[g];
				intptr_t base = p + lay.offset[g] + jlev * qg;
				for (intptr_t t = 0; t < qg; t++)
					Wmat(i, base + t) = lay.Z(g, i, t);
			}
		}

		// SW = W · Σ_γ   (n × sdim).  Row i of SW is (Σ_γ W_i)^T since
		// Σ_γ is symmetric, so SW(i, j) = (Σ_γ W_i)_j for any j.
		Eigen::MatrixXd SW = Wmat * Cinv;

		// W_i^T Σ_γ W_i  =  W_i · (Σ_γ W_i)  =  Wmat.row(i) · SW.row(i).
		Eigen::VectorXd var_eta(n);
		for (intptr_t i = 0; i < n; i++)
			var_eta[i] = Wmat.row(i).dot(SW.row(i));

		// δ_j = ½ Σ_i ℓ'''(η̂_i) · SW(i, j) · var_eta_i, for j in β-block.
		Eigen::VectorXd s = 0.5 * ell3.cwiseProduct(var_eta);
		gpr.sla_delta = SW.leftCols(p).transpose() * s;

		// S_j = Σ_i ℓ'''(η̂_i) · SW(i, j)³, for j in β-block.
		// This is the within-component marginal third moment of β_j at this
		// grid point — same derivation as δ_j but with SW(i, j)³ instead of
		// SW(i, j) · var_eta_i.  Used by the Edgeworth pd correction at the
		// mixture combination step; without it, mix_cdf treats each
		// component as Gaussian and pd is inflated when the within-
		// component posterior is skewed.
		//
		// The existing SW computation already gives us (Σ_γ W_i)_j for j in
		// the β-block — no extra solves needed.  Cost: a single length-n
		// loop per coefficient (p · n cube-and-sum operations).
		for (intptr_t j = 0; j < p; j++)
		{
			double acc = 0.0;
			for (intptr_t i = 0; i < n; i++)
			{
				double a = SW(i, j);
				acc += ell3[i] * a * a * a;
			}
			gpr.sla_S[j] = acc;
		}

		// The packed tensor (see sla_T), with the same products in the same
		// order as sla_S on its diagonal.
		if (p <= SKEW_TENSOR_MAX_DIM)
		{
			gpr.sla_T = Eigen::VectorXd::Zero(PosteriorForm::skew_size(p));
			intptr_t pos = 0;
			for (intptr_t a = 0; a < p; a++)
				for (intptr_t b = a; b < p; b++)
					for (intptr_t c = b; c < p; c++, pos++)
					{
						double acc = 0.0;
						for (intptr_t i = 0; i < n; i++) acc += ell3[i] * SW(i, a) * SW(i, b) * SW(i, c);
						gpr.sla_T[pos] = acc;
					}
		}
	}

	return gpr;
}


// =====================================================================
// WAIC helpers for grid-integrated models
// =====================================================================

// Number of WAIC posterior draws.
static constexpr int WAIC_S = 1000;
static constexpr unsigned int WAIC_SEED = 12345;

// Compute the random-effects offset zu_i = Σ_g Σ_t Z_g(i,t) * u_hat[g, level_g(i), t]
// from the Model's conditional modes (BLUPs at the mode θ*).
// Returns a vector of length n.
static std::vector<double> compute_re_offset(const Model &model, intptr_t n)
{
	std::vector<double> zu(n, 0.0);

	for (intptr_t gi = 0; gi < model.random_effects.size(); gi++)
	{
		auto &re = model.random_effects[gi];
		intptr_t q = re.nterms;

		if (re.Z_design.empty() || re.conditional_modes.empty() || re.indices.empty())
			continue;

		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t j = re.indices[i];   // level index for observation i
			for (intptr_t t = 0; t < q; t++)
			{
				double z_val = re.Z_design[i * q + t];
				double u_val = re.conditional_modes[j * q + t];
				zu[i] += z_val * u_val;
			}
		}
	}

	return zu;
}


// Populate GridSummary and compute WAIC for a grid-integrated model.
//
// This function:
//   1. Stores the per-grid-point results in model.grid_summary (for PPC later)
//   2. Draws S posterior samples of (β, θ) from the mixture
//   3. Samples the random effects u either:
//        • from their Gaussian closed-form conditional posterior
//          N(E[u|β,θ,y], Cov[u|β,θ,y]) per draw (Gaussian family
//          with lay_cond_u != nullptr) — captures the β↔u ridge
//          cancellation and matches brms's default waic; or
//        • from the Laplace-approximate conditional posterior (non-
//          Gaussian family with lay_cond_u != nullptr AND every grid
//          point has converged working weights/response populated).
//          Uses the PIRLS-linearized quasi-Gaussian at each grid point
//          mode: u | β, θ ≈ N(M_k⁻¹ Z' W_k (z_k − X β), M_k⁻¹) where
//          M_k = Z' W_k Z + D_k⁻¹, W_k is the diagonal of converged
//          IRLS weights, and z_k is the converged working response.
//          The likelihood is then evaluated on the actual family
//          density (not the quasi-Gaussian), so the approximation is
//          only in the u-sampling distribution.  Same Laplace quality
//          as the overall fit; or
//        • held fixed at the mode BLUPs (fallback when lay_cond_u is
//          null, or non-Gaussian without working weights).
//   4. Evaluates pointwise log-likelihood using dispersion params from θ^(s)
//   5. Calls compute_waic_from_loglik to populate model.waic/p_waic/lppd/se_waic
//
// Parameters:
//   results, w: the per-grid-point β̂/Σ and normalised weights
//   theta_star, T, z_points: for reconstructing θ_k = θ* + T z_k
//   n_chol: number of Cholesky parameters (needed to find dispersion in θ)
//   linkinv_scalar: scalar inverse link function (identity for Gaussian, exp for log, etc.)
//   disp_from_theta: extracts dispersion params from a θ vector (family-dependent)
//   lay_cond_u: if non-null, enables conditional u-sampling (see (3) above).
//       Must be the GroupLayout used during grid integration.
//
// Historical note: an earlier version drew u from its *prior* N(0, D_k) per
// posterior sample, on the reasoning that this would match DHARMa's
// unconditional simulation. That was a conceptual error — DHARMa uses the
// prior because its goal is to simulate y for new groups, but WAIC needs u
// from its *posterior* because y_obs came from the observed groups. Drawing
// from the prior produces log-likelihoods disconnected from the group labels
// and catastrophically inflates p_waic.
//
static void compute_grid_waic(
	Model &model,
	const std::vector<GridPointResult> &results,
	const std::vector<double> &w,
	const std::vector<Eigen::VectorXd> &z_points,
	const Eigen::VectorXd &theta_star,
	const Eigen::MatrixXd &T,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	intptr_t n, intptr_t p,
	intptr_t n_chol,
	std::function<double(double)> linkinv_scalar,
	std::function<void(const Eigen::VectorXd &theta, double *disp)> disp_from_theta,
	const Eigen::VectorXd *off_ptr = nullptr,
	const GroupLayout *lay_cond_u = nullptr)
{
	intptr_t n_grid = (intptr_t)results.size();
	intptr_t d = theta_star.size();

	// ── 1. Populate GridSummary ──────────────────────────────────────

	GridSummary gs;
	gs.n_points = (int)n_grid;
	gs.n_beta   = (int)p;
	gs.n_theta  = (int)d;
	gs.weights.resize(n_grid);
	gs.beta.resize(n_grid * p);
	gs.vcov_diag.resize(n_grid * p);
	gs.theta.resize(n_grid * d);

	for (intptr_t k = 0; k < n_grid; k++)
	{
		gs.weights[k] = w[k];

		for (intptr_t j = 0; j < p; j++)
		{
			gs.beta[k * p + j] = results[k].beta[j];
			gs.vcov_diag[k * p + j] = results[k].vcov_beta(j, j);
		}

		Eigen::VectorXd theta_k = theta_star + T * z_points[k];
		for (intptr_t j = 0; j < d; j++)
			gs.theta[k * d + j] = theta_k[j];
	}

	model.grid_summary = std::move(gs);

	// ── 2. RE offset setup: mode BLUPs (fallback) and conditional-u ─
	//
	// zu_blup is always computed as a robust fallback used when:
	//   • conditional_u is off (non-Gaussian families or no layout passed), or
	//   • the per-grid-point u-system factorization fails for grid point k.
	//
	// When conditional_u is on (Gaussian + lay_cond_u != nullptr), we also
	// precompute per grid point:
	//   M_k = Z'Z / σ²_k + D_k⁻¹    (J × J, SPD)
	//   L_k L_kᵀ = M_k              (Cholesky)
	//   aux_y[k] = M_k⁻¹ · Z'y / σ²_k   (length J)
	//   aux_X[k] = M_k⁻¹ · Z'X / σ²_k   (J × p)
	// Per draw:
	//   u_mean = aux_y[k] − aux_X[k] · β^(s)
	//   u^(s)  = u_mean + (L_kᵀ)⁻¹ · ε,   ε ~ N(0, I_J)
	// The cross-block (Z'X) and Z'Z products are design-only and the same
	// across grid points, so they are computed once.

	std::vector<double> zu_blup = compute_re_offset(model, n);

	// Enable conditional u-sampling when the layout was passed AND either
	// (a) the family is Gaussian (closed-form conditional), or (b) every
	// grid point has working weights and response populated (PIRLS-Laplace
	// conditional).  The fallback is the mode-BLUP zu_blup above.
	bool conditional_u = (lay_cond_u != nullptr);
	bool is_gaussian_path = (model.family == "gaussian");
	if (conditional_u && !is_gaussian_path)
	{
		for (intptr_t k = 0; k < n_grid; k++)
		{
			if (results[k].working_weights.size() != n
			 || results[k].working_response.size() != n)
			{
				conditional_u = false;
				break;
			}
		}
	}

	std::vector<Eigen::LLT<Eigen::MatrixXd>> u_llt;
	std::vector<Eigen::VectorXd> aux_y;
	std::vector<Eigen::MatrixXd> aux_X;
	std::vector<bool> u_llt_ok;
	intptr_t J_cond = 0;

	if (conditional_u && is_gaussian_path)
	{
		J_cond = lay_cond_u->J_total;
		u_llt.resize(n_grid);
		aux_y.resize(n_grid);
		aux_X.resize(n_grid);
		u_llt_ok.assign(n_grid, false);

		// Z' (y − offset)    (length J)
		Eigen::VectorXd Zty = Eigen::VectorXd::Zero(J_cond);
		for (intptr_t i = 0; i < n; i++) {
			double y_eff = ym[i];
			if (off_ptr) y_eff -= (*off_ptr)[i];
			for (intptr_t g = 0; g < lay_cond_u->G; g++) {
				intptr_t jlev = (*lay_cond_u->group_indices[g])[i];
				intptr_t qg = lay_cond_u->q[g];
				intptr_t base = lay_cond_u->offset[g] + jlev * qg;
				for (intptr_t t = 0; t < qg; t++)
					Zty[base + t] += lay_cond_u->Z(g, i, t) * y_eff;
			}
		}

		// Z' X              (J × p)
		Eigen::MatrixXd ZtX = Eigen::MatrixXd::Zero(J_cond, p);
		for (intptr_t i = 0; i < n; i++) {
			for (intptr_t g = 0; g < lay_cond_u->G; g++) {
				intptr_t jlev = (*lay_cond_u->group_indices[g])[i];
				intptr_t qg = lay_cond_u->q[g];
				intptr_t base = lay_cond_u->offset[g] + jlev * qg;
				for (intptr_t t = 0; t < qg; t++) {
					double zv = lay_cond_u->Z(g, i, t);
					for (intptr_t jj = 0; jj < p; jj++)
						ZtX(base + t, jj) += zv * Xm(i, jj);
				}
			}
		}

		// Z' Z              (J × J)
		Eigen::MatrixXd ZtZ = Eigen::MatrixXd::Zero(J_cond, J_cond);
		for (intptr_t i = 0; i < n; i++) {
			for (intptr_t g1 = 0; g1 < lay_cond_u->G; g1++) {
				intptr_t j1lev = (*lay_cond_u->group_indices[g1])[i];
				intptr_t q1 = lay_cond_u->q[g1];
				intptr_t base1 = lay_cond_u->offset[g1] + j1lev * q1;
				for (intptr_t t1 = 0; t1 < q1; t1++) {
					double z1 = lay_cond_u->Z(g1, i, t1);
					// Same-group block
					for (intptr_t t2 = 0; t2 < q1; t2++)
						ZtZ(base1 + t1, base1 + t2) += z1 * lay_cond_u->Z(g1, i, t2);
					// Cross-group blocks
					for (intptr_t g2 = g1 + 1; g2 < lay_cond_u->G; g2++) {
						intptr_t j2lev = (*lay_cond_u->group_indices[g2])[i];
						intptr_t q2 = lay_cond_u->q[g2];
						intptr_t base2 = lay_cond_u->offset[g2] + j2lev * q2;
						for (intptr_t t2 = 0; t2 < q2; t2++) {
							double z2 = lay_cond_u->Z(g2, i, t2);
							ZtZ(base1 + t1, base2 + t2) += z1 * z2;
							ZtZ(base2 + t2, base1 + t1) += z1 * z2;
						}
					}
				}
			}
		}

		// Per grid point: factorize M_k = Z'Z / σ²_k + D_k⁻¹
		for (intptr_t k = 0; k < n_grid; k++) {
			Eigen::VectorXd theta_k = theta_star + T * z_points[k];
			double sigma2_k = std::exp(2.0 * theta_k[n_chol]);
			double inv_s2 = 1.0 / sigma2_k;

			Eigen::MatrixXd M = ZtZ * inv_s2;

			// Add block-diagonal D_k⁻¹ from the Cholesky slice of θ_k
			intptr_t cp = 0;
			for (intptr_t g = 0; g < lay_cond_u->G; g++) {
				intptr_t qg = lay_cond_u->q[g];
				Eigen::MatrixXd L = unpack_cholesky(theta_k.data() + cp, qg);
				Eigen::MatrixXd D_inv_g = cholesky_to_precision(L);
				for (intptr_t jlev = 0; jlev < lay_cond_u->J[g]; jlev++) {
					intptr_t base = lay_cond_u->offset[g] + jlev * qg;
					for (intptr_t t1 = 0; t1 < qg; t1++)
						for (intptr_t t2 = 0; t2 < qg; t2++)
							M(base + t1, base + t2) += D_inv_g(t1, t2);
				}
				cp += n_chol_params(qg);
			}

			u_llt[k].compute(M);
			u_llt_ok[k] = (u_llt[k].info() == Eigen::Success);
			if (u_llt_ok[k]) {
				aux_y[k] = u_llt[k].solve(Zty * inv_s2);
				aux_X[k] = u_llt[k].solve(ZtX * inv_s2);
			}
		}
	}
	else if (conditional_u /* && non-Gaussian */)
	{
		// PIRLS-Laplace conditional: for each grid point k the weights and
		// working response vary with k (unlike the Gaussian case where only
		// 1/σ²_k scales common Z'Z/Z'y/Z'X matrices). We rebuild the weighted
		// products per grid point. Cost is O(n(p+q)²) per grid point, trivial
		// compared to the PIRLS solve that already produced the mode.
		//
		// Sampling identity:
		//   u | β, θ, y  ≈  N(û_k(β), M_k⁻¹)
		// with û_k(β) = M_k⁻¹ · Z' W_k · (z_k − X β)
		//    = aux_y[k] − aux_X[k] · β
		// where
		//   aux_y[k] = M_k⁻¹ · Z' W_k z_k
		//   aux_X[k] = M_k⁻¹ · Z' W_k X
		//   M_k = Z' W_k Z + D_k⁻¹
		//
		// **Weight choice (Student-t).** For Student-t, the IRLS / Fisher
		// weights w_F = (ν+1)/(νσ²+r²) are always non-negative and what
		// PIRLS iterates with, but they overestimate posterior precision
		// vs the **observed Hessian** form
		//   w_L = (ν+1)(νσ²−r²) / (νσ²+r²)²
		// at the mode. Using w_F here shrinks u^(s) too tightly toward û_k
		// and inflates lppd (concretely: a ~32-unit WAIC gap against brms
		// HMC on the F2 random-effects fit).
		//
		// We try the observed-Hessian form first (using hessian_weights /
		// hessian_response stored at each grid point), falling back to
		// the Fisher form per grid point when the LDLT factorization of
		// the resulting M_L = Z'W_L Z + D_k⁻¹ fails. Individual
		// observations with |r| > σ√ν contribute w_L < 0; M_L can still
		// be PD if D_k⁻¹ dominates the negative pile, otherwise Cholesky
		// detects indefiniteness and we fall through. Non-Student
		// families have hessian_* empty by construction and always use
		// the Fisher form, preserving existing behaviour.

		J_cond = lay_cond_u->J_total;
		u_llt.resize(n_grid);
		aux_y.resize(n_grid);
		aux_X.resize(n_grid);
		u_llt_ok.assign(n_grid, false);

		// Diagnostic: count how many grid points used Hessian vs Fisher
		// when family is Student-t, exposed via PHON_DIAG_STUDENT_WAIC=1.
		// hessian_used + fisher_used + (failed both) == n_grid; the third
		// bucket is rare (both factorizations failing means the grid
		// point was already invalid).
		int hessian_used = 0;
		int fisher_used = 0;

		// Inner builder: assemble Z'Wz, Z'WX, M = Z'WZ + D_k⁻¹ at grid
		// point k from the supplied weights/pseudo-response and try the
		// LLT factorization. On success, populates u_llt[k] / aux_y[k] /
		// aux_X[k] and returns true.
		auto try_build_grid_point = [&](intptr_t k,
		                                 const Eigen::VectorXd &w_k,
		                                 const Eigen::VectorXd &z_k) -> bool
		{
			Eigen::VectorXd ZtWz = Eigen::VectorXd::Zero(J_cond);
			Eigen::MatrixXd ZtWX = Eigen::MatrixXd::Zero(J_cond, p);
			Eigen::MatrixXd M    = Eigen::MatrixXd::Zero(J_cond, J_cond);

			for (intptr_t i = 0; i < n; i++)
			{
				double wi = w_k[i];
				double wzi = wi * z_k[i];

				for (intptr_t g1 = 0; g1 < lay_cond_u->G; g1++)
				{
					intptr_t j1lev = (*lay_cond_u->group_indices[g1])[i];
					intptr_t q1 = lay_cond_u->q[g1];
					intptr_t base1 = lay_cond_u->offset[g1] + j1lev * q1;

					for (intptr_t t1 = 0; t1 < q1; t1++)
					{
						double z1 = lay_cond_u->Z(g1, i, t1);
						// Z'Wz
						ZtWz[base1 + t1] += z1 * wzi;
						// Z'WX
						double wz1 = wi * z1;
						for (intptr_t jj = 0; jj < p; jj++)
							ZtWX(base1 + t1, jj) += wz1 * Xm(i, jj);
						// Z'WZ within group
						for (intptr_t t2 = 0; t2 < q1; t2++)
							M(base1 + t1, base1 + t2) += wz1 * lay_cond_u->Z(g1, i, t2);
						// Z'WZ cross-group
						for (intptr_t g2 = g1 + 1; g2 < lay_cond_u->G; g2++)
						{
							intptr_t j2lev = (*lay_cond_u->group_indices[g2])[i];
							intptr_t q2 = lay_cond_u->q[g2];
							intptr_t base2 = lay_cond_u->offset[g2] + j2lev * q2;
							for (intptr_t t2 = 0; t2 < q2; t2++)
							{
								double val = wz1 * lay_cond_u->Z(g2, i, t2);
								M(base1 + t1, base2 + t2) += val;
								M(base2 + t2, base1 + t1) += val;
							}
						}
					}
				}
			}

			// Add block-diagonal D_k⁻¹
			Eigen::VectorXd theta_k = theta_star + T * z_points[k];
			intptr_t cp = 0;
			for (intptr_t g = 0; g < lay_cond_u->G; g++)
			{
				intptr_t qg = lay_cond_u->q[g];
				Eigen::MatrixXd L = unpack_cholesky(theta_k.data() + cp, qg);
				Eigen::MatrixXd D_inv_g = cholesky_to_precision(L);
				for (intptr_t jlev = 0; jlev < lay_cond_u->J[g]; jlev++)
				{
					intptr_t base = lay_cond_u->offset[g] + jlev * qg;
					for (intptr_t t1 = 0; t1 < qg; t1++)
						for (intptr_t t2 = 0; t2 < qg; t2++)
							M(base + t1, base + t2) += D_inv_g(t1, t2);
				}
				cp += n_chol_params(qg);
			}

			u_llt[k].compute(M);
			if (u_llt[k].info() != Eigen::Success)
				return false;

			aux_y[k] = u_llt[k].solve(ZtWz);
			aux_X[k] = u_llt[k].solve(ZtWX);
			return true;
		};

		const bool is_student = (model.family == "student");

		for (intptr_t k = 0; k < n_grid; k++)
		{
			bool ok = false;

			// Try observed-Hessian Laplace first for Student-t.
			if (is_student
			    && results[k].hessian_weights.size()  == n
			    && results[k].hessian_response.size() == n)
			{
				ok = try_build_grid_point(k,
				                          results[k].hessian_weights,
				                          results[k].hessian_response);
				if (ok) hessian_used++;
			}

			// Fall back to Fisher / IRLS form (also the default path for
			// non-Student non-Gaussian families).
			if (!ok)
			{
				ok = try_build_grid_point(k,
				                          results[k].working_weights,
				                          results[k].working_response);
				if (is_student && ok) fisher_used++;
			}

			u_llt_ok[k] = ok;
		}

		if (is_student)
		{
			static const bool diag_student_waic = []() {
				const char *e = std::getenv("PHON_DIAG_STUDENT_WAIC");
				return e && e[0] && e[0] != '0';
			}();
			if (diag_student_waic)
			{
				std::fprintf(stderr,
					"[student WAIC] u-Laplace per grid point: hessian=%d  fisher_fallback=%d  (n_grid=%ld)\n",
					hessian_used, fisher_used, (long)n_grid);
			}
		}
	}

	// ── 3. Precompute Cholesky factors of Σ_β(θ_k) for correlated β draws ──
	//
	// For invalid grid points (vcov_beta zeroed by sanitise_grid_points) the
	// LLT will fail; we track that and fall back to β̂_k (no perturbation)
	// when sampling.  In practice, invalid points have w[k] = 0 and should
	// never be drawn, but the guard makes this robustness explicit.

	std::vector<Eigen::LLT<Eigen::MatrixXd>> chol_vcov(n_grid);
	std::vector<bool> chol_ok(n_grid, false);
	for (intptr_t k = 0; k < n_grid; k++)
	{
		chol_vcov[k].compute(results[k].vcov_beta);
		chol_ok[k] = (chol_vcov[k].info() == Eigen::Success);
	}

	// ── 4. Build cumulative weight distribution for grid sampling ────

	std::vector<double> cdf(n_grid);
	cdf[0] = w[0];
	for (intptr_t k = 1; k < n_grid; k++)
		cdf[k] = cdf[k - 1] + w[k];

	// ── 5. Draw S posterior samples and compute pointwise log-lik ────

	std::vector<double> loglik_matrix(n * WAIC_S);
	std::mt19937 rng(WAIC_SEED);
	std::uniform_real_distribution<double> unif(0.0, 1.0);
	std::normal_distribution<double> std_normal(0.0, 1.0);

	// Scratch buffer for conditional-u per-draw offset.
	std::vector<double> zu_draw(conditional_u ? (size_t)n : 0);

	for (int s = 0; s < WAIC_S; s++)
	{
		// Sample grid point k with probability w_k.
		double uu = unif(rng);
		intptr_t k = (intptr_t)(std::lower_bound(cdf.begin(), cdf.end(), uu) - cdf.begin());
		k = std::min(k, n_grid - 1);

		// Draw β^(s) ~ N(β̂_k + δ_k, Σ_β(θ_k)).  Centring on the SLA-
		// corrected mean β̂_k + δ_k (rather than the bare conditional
		// mode β̂_k) gives a closer Gaussian to the true skewed posterior
		// for non-Gaussian families.  For Gaussian families δ_k ≡ 0.
		Eigen::VectorXd z_beta(p);
		for (intptr_t j = 0; j < p; j++)
			z_beta[j] = std_normal(rng);

		Eigen::VectorXd beta_s = results[k].beta + results[k].sla_delta;
		if (chol_ok[k])
			beta_s += chol_vcov[k].matrixL() * z_beta;

		// Dispersion parameters from θ_k.
		Eigen::VectorXd theta_k = theta_star + T * z_points[k];
		double disp[2] = {0.0, 0.0};
		disp_from_theta(theta_k, disp);

		// Pick the RE-offset vector for this draw.
		const double *zu_ptr;
		if (conditional_u && u_llt_ok[k])
		{
			// u^(s) mean: aux_y[k] − aux_X[k] · β^(s)
			Eigen::VectorXd u_sample = aux_y[k] - aux_X[k] * beta_s;

			// Add N(0, M_k⁻¹) noise via (L_kᵀ)⁻¹ ε.
			// LLT decomposes M_k = L_k L_kᵀ so M_k⁻¹ = L_k⁻ᵀ L_k⁻¹; drawing
			// v = L_k⁻ᵀ ε with ε ~ N(0,I) gives Cov(v) = L_k⁻ᵀ L_k⁻¹ = M_k⁻¹.
			// Eigen's matrixU() returns L_kᵀ (upper), so solveInPlace applies
			// the inverse of the upper-triangular L_kᵀ, i.e. computes L_k⁻ᵀ ε.
			Eigen::VectorXd eps(J_cond);
			for (intptr_t j = 0; j < J_cond; j++)
				eps[j] = std_normal(rng);
			u_llt[k].matrixU().solveInPlace(eps);
			u_sample += eps;

			// Expand to per-observation zu_draw[i] = z_i' u^(s)
			std::fill(zu_draw.begin(), zu_draw.end(), 0.0);
			for (intptr_t i = 0; i < n; i++) {
				for (intptr_t g = 0; g < lay_cond_u->G; g++) {
					intptr_t jlev = (*lay_cond_u->group_indices[g])[i];
					intptr_t qg = lay_cond_u->q[g];
					intptr_t base = lay_cond_u->offset[g] + jlev * qg;
					for (intptr_t t = 0; t < qg; t++)
						zu_draw[i] += lay_cond_u->Z(g, i, t) * u_sample[base + t];
				}
			}
			zu_ptr = zu_draw.data();
		}
		else
		{
			zu_ptr = zu_blup.data();
		}

		// Compute pointwise log-likelihoods.
		for (intptr_t i = 0; i < n; i++)
		{
			// η_i = x_i' β^(s) + zu_i + offset_i
			double eta_i = zu_ptr[i];
			for (intptr_t j = 0; j < p; j++)
				eta_i += Xm(i, j) * beta_s[j];
			if (off_ptr) eta_i += (*off_ptr)[i];

			double mu_i = linkinv_scalar(eta_i);
			loglik_matrix[i * WAIC_S + s] = pointwise_loglik(ym[i], mu_i,
			                                                   model.family, disp);
		}
	}

	// ── 6. Compute WAIC ─────────────────────────────────────────────

	compute_waic_from_loglik(model, loglik_matrix, n, WAIC_S);

	// ── 7. Compute PSIS-LOO ─────────────────────────────────────────

	compute_loo_from_loglik(model, loglik_matrix, n, WAIC_S);
}


#if defined(PHON_INLA_BAYES_DIAG)
// ─────────────────────────────────────────────────────────────────
// Compile-gated diagnostic helper for inla_grid_integrate_gaussian.
//
// Decomposes the neg-log-posterior at a given θ into its seven
// contributions (see the layout below), so each subterm can be
// checked for NaN/Inf independently when the grid integration
// fails universally at every evaluation point.
//
// The breakdown is computed by replicating the arithmetic of
// solve_gaussian_henderson + GaussianCholObjective::eval rather
// than by instrumenting them — deliberately independent, so a bug
// in the inner solve does not silence the diagnostic itself.
//
// Identity (up to floating-point noise):
//   obj.eval(θ) = A + B + C + D + E + F + G
// where
//   A = cond_nll        = rss/(2σ²) + ½ n·log(2πσ²)
//   B = u_prior_nll     = ½ Σ_j u_j' D⁻¹ u_j
//                       + Σ_g J_g·[½ q_g·log(2π) + ½ log|D_g|]
//   C = ½ log|H_uu|                                  (Laplace correction)
//   D = −½ J_total · log(2π)                         (Laplace constant)
//   E = fixed_prior_nll(β̂)                          (per-coef N priors)
//   F = −variance_prior_log_density                  (σ_g,t priors + LKJ)
//   G = −residual_prior_log_density                  (σ_res prior)
// ─────────────────────────────────────────────────────────────────
struct DiagNllBreakdown
{
	// θ-space decomposition
	Eigen::VectorXd theta_raw;
	std::vector<Eigen::MatrixXd> D_cov;  // per-group RE covariance
	std::vector<Eigen::MatrixXd> D_cor;  // per-group RE correlation
	std::vector<double> log_det_Dg;
	double sigma2 = 0.0;
	bool sigma2_overflow = false;

	// Inner solve
	Eigen::VectorXd beta_hat;
	Eigen::VectorXd u_hat;
	double rss = 0.0;
	bool beta_finite = true;
	bool u_finite = true;

	// Subterms (signed so they sum to the total)
	double A_cond_nll = 0.0;
	double B_u_prior_nll = 0.0;
	double C_half_log_det_Huu = 0.0;
	double D_minus_half_J_log_2pi = 0.0;
	double E_fixed_prior_nll = 0.0;
	double F_minus_variance_prior_lp = 0.0;
	double G_minus_residual_prior_lp = 0.0;

	// Totals
	double total_breakdown = 0.0;   // A + B + C + D + E + F + G
	double total_obj_eval = 0.0;    // obj.eval(θ)

	// Validity mask: bit i set ⇒ subterm i (A=0, …, G=6) not finite
	uint32_t nan_mask = 0;
};

static DiagNllBreakdown diag_eval_gaussian_breakdown(
	const Eigen::VectorXd &theta,
	const GaussianCholObjective &obj,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p, intptr_t n_chol,
	const PriorSpec *priors,
	const Array<String> *coef_names,
	const Eigen::VectorXd *off_ptr)
{
	DiagNllBreakdown br;
	br.theta_raw = theta;

	// ── Unpack θ → D_inv, D_cov, D_cor, σ² ─────────────────────
	std::vector<Eigen::MatrixXd> D_inv(lay.G);
	br.D_cov.resize(lay.G);
	br.D_cor.resize(lay.G);
	br.log_det_Dg.resize(lay.G);
	intptr_t cp = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		Eigen::MatrixXd L = unpack_cholesky(theta.data() + cp, qg);
		D_inv[g]       = cholesky_to_precision(L);
		br.D_cov[g]    = cholesky_to_cov(L);
		br.log_det_Dg[g] = log_det_D(theta.data() + cp, qg);

		br.D_cor[g] = Eigen::MatrixXd::Identity(qg, qg);
		for (intptr_t i = 0; i < qg; i++)
			for (intptr_t j = 0; j < qg; j++)
			{
				double dii = br.D_cov[g](i, i);
				double djj = br.D_cov[g](j, j);
				if (dii > 0 && djj > 0 && std::isfinite(dii) && std::isfinite(djj))
					br.D_cor[g](i, j) = br.D_cov[g](i, j) / std::sqrt(dii * djj);
			}
		cp += n_chol_params(qg);
	}
	br.sigma2 = std::exp(2.0 * theta[n_chol]);
	br.sigma2_overflow = !std::isfinite(br.sigma2);

	// ── Inner Henderson solve ──────────────────────────────────
	ProfiledResult inner = solve_gaussian_henderson(
		D_inv, br.log_det_Dg, br.sigma2,
		Xm, ym, lay, n, p, priors, coef_names, off_ptr);
	br.beta_hat    = inner.beta;
	br.u_hat       = inner.u;
	br.beta_finite = br.beta_hat.allFinite();
	br.u_finite    = br.u_hat.allFinite();

	// ── A: conditional likelihood neg-log ──────────────────────
	br.rss = (ym - inner.mu).squaredNorm();
	br.A_cond_nll = br.rss / (2.0 * br.sigma2)
	              + 0.5 * (double) n * std::log(2.0 * M_PI * br.sigma2);

	// ── B: u-prior neg-log (quadratic form + normalisers) ──────
	double B = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = lay.offset[g] + j * qg;
			double quad = 0;
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					quad += br.u_hat[base + t1] * D_inv[g](t1, t2) * br.u_hat[base + t2];
			B += 0.5 * quad;
		}
		B += (double) lay.J[g] * (0.5 * qg * std::log(2.0 * M_PI)
		                        + 0.5 * br.log_det_Dg[g]);
	}
	br.B_u_prior_nll = B;

	// ── C: +½ log|H_uu|   (Laplace correction) ─────────────────
	Eigen::VectorXd w_final = Eigen::VectorXd::Constant(n, 1.0 / br.sigma2);
	br.C_half_log_det_Huu = 0.5 * full_log_det_H(w_final, D_inv, lay, n);

	// ── D: −½ J log(2π)   (Laplace constant) ───────────────────
	br.D_minus_half_J_log_2pi = -0.5 * (double) lay.J_total * std::log(2.0 * M_PI);

	// ── E: fixed-effect prior neg-log at β̂ ─────────────────────
	if (priors && coef_names)
		br.E_fixed_prior_nll = fixed_prior_nll(br.beta_hat, *priors, *coef_names, p);

	// ── F: −variance prior log-density (σ_g,t + LKJ) ───────────
	if (priors)
		br.F_minus_variance_prior_lp = -variance_prior_log_density(br.D_cov, *priors, lay);

	// ── G: −residual prior log-density (σ_res) ─────────────────
	if (priors)
		br.G_minus_residual_prior_lp = -residual_prior_log_density(std::sqrt(br.sigma2), *priors);

	// ── Sum + cross-check against obj.eval ─────────────────────
	br.total_breakdown = br.A_cond_nll + br.B_u_prior_nll
	                   + br.C_half_log_det_Huu + br.D_minus_half_J_log_2pi
	                   + br.E_fixed_prior_nll
	                   + br.F_minus_variance_prior_lp
	                   + br.G_minus_residual_prior_lp;
	br.total_obj_eval = obj.eval(theta);

	const double terms[7] = {
		br.A_cond_nll, br.B_u_prior_nll,
		br.C_half_log_det_Huu, br.D_minus_half_J_log_2pi,
		br.E_fixed_prior_nll,
		br.F_minus_variance_prior_lp, br.G_minus_residual_prior_lp
	};
	for (int i = 0; i < 7; i++)
		if (!std::isfinite(terms[i])) br.nan_mask |= (1u << i);

	return br;
}
#endif  // PHON_INLA_BAYES_DIAG


// =====================================================================
// Lognormal posterior summary for positive-supported hyperparameters
// =====================================================================
//
// Under the Laplace approximation, the unconstrained θ vector (chol
// parameters and log-dispersion entries) is jointly Gaussian, so every
// hyperparameter X = exp(linear function of θ) is exactly lognormal:
//   * RE SDs: σ_{g,t} = exp(θ_chol[g][t]) holds for both q=1 and q≥2 —
//     L_R has unit row norms by stickbreaking construction, so
//     D_tt = σ_t² regardless of correlation.
//   * Residual SD (Gaussian): exp(θ[n_chol]).
//   * NB θ, Beta φ, Student σ: exp(θ[n_chol]).
//   * Student ν: exp(θ[n_chol+1]) (clamped to [NU_MIN, NU_MAX]).
//
// Computing moments of X directly over the grid and reporting a symmetric
// CI E[X] ± z·SD[X] is wrong: for any non-trivial CV, the lognormal is
// right-skewed, the symmetric form pulls the lower bound below the
// support of X (forcing a max(0, …) clamp), and the upper bound is
// systematically too tight. The correct route is to accumulate moments
// of log X — which CCD captures well because log X is approximately
// linear in θ — then back-transform analytically:
//
//   E[X]    = exp(μ + σ²/2)
//   Var[X]  = (exp(σ²) − 1) · exp(2μ + σ²)
//   95% CI  = [exp(μ − z·σ), exp(μ + z·σ)]   (symmetric in log space)
//
// `lower_bound` / `upper_bound` clamp the final summary to the parameter's
// support; relevant only for Student ν ∈ [NU_MIN, NU_MAX].
static void write_lognormal_hyper(Model &model, intptr_t idx,
                                    const String &name,
                                    double log_mean, double log_sd,
                                    double z_975,
                                    double lower_bound = 0.0,
                                    double upper_bound = std::numeric_limits<double>::infinity())
{
	double s2 = log_sd * log_sd;
	double mean_X = std::exp(log_mean + 0.5 * s2);
	double var_X  = (std::exp(s2) - 1.0) * std::exp(2.0 * log_mean + s2);
	double sd_X   = std::sqrt(std::max(var_X, 0.0));
	double lo     = std::exp(log_mean - z_975 * log_sd);
	double up     = std::exp(log_mean + z_975 * log_sd);

	mean_X = std::clamp(mean_X, lower_bound, upper_bound);
	lo     = std::clamp(lo,     lower_bound, upper_bound);
	up     = std::clamp(up,     lower_bound, upper_bound);

	model.hyper_names[idx]          = name;
	model.hyper_posterior_mean[idx] = mean_X;
	model.hyper_posterior_sd[idx]   = sd_X;
	model.hyper_ci_lower[idx]       = lo;
	model.hyper_ci_upper[idx]       = up;
}


// =====================================================================
// Skew-aware summary for one log-scale hyperparameter (1-D slice)
// =====================================================================
//
// write_lognormal_hyper assumes log X is Gaussian, centred at the joint
// mode. That is accurate when log X is close to symmetric, but not for
// Student-t ν on near-Gaussian data: the data bound ν from below but
// hardly from above, so even log ν keeps a long right tail (brms
// skewness ≈ 0.4 on the monophthong M1 model). Centring a Gaussian at the
// mode then puts the posterior mean and upper CI too low (M1: upper
// 95% bound 37 vs 44 in brms).
//
// This helper integrates the joint posterior numerically along log X
// instead. The other coordinates follow the line of conditional means
// under the Laplace covariance Σ,
//
//   φ(x) = φ̂ + (x − x̂) · Σ[:, k] / Σ[k, k],
//
// so the log-density on the slice is −f(φ(x)) and the off-slice
// coordinates are handled by their Gaussian approximation (INLA's
// simplified treatment of a single hyperparameter, without the
// log-determinant change along the line). Moments of X = exp(x) and the
// equal-tailed 95% interval come from trapezoid integration on a fine
// grid spanning [x̂ − 6s, x̂ + 8s] intersected with [log lo, log hi].
//
// Returns false (and writes nothing) if the slice is not usable, e.g.
// non-finite objective values or mass left at an interior grid edge; the
// caller then falls back to write_lognormal_hyper.
template <class Objective>
static bool write_slice_hyper(Model &model, intptr_t idx, const String &name,
                              const Objective &obj,
                              const Eigen::VectorXd &phi_hat,
                              const Eigen::MatrixXd &Sigma, intptr_t k,
                              double lower_bound, double upper_bound,
                              intptr_t N = 241)
{
	double s2 = Sigma(k, k);
	if (!(s2 > 0) || !std::isfinite(s2)) return false;
	double s = std::sqrt(s2);
	double x_hat = phi_hat[k];
	Eigen::VectorXd dir = Sigma.col(k) / s2;

	double log_lo = (lower_bound > 0) ? std::log(lower_bound) : -std::numeric_limits<double>::infinity();
	double log_hi = std::isfinite(upper_bound) ? std::log(upper_bound) : std::numeric_limits<double>::infinity();
	double a = std::max(x_hat - 6.0 * s, log_lo);
	double b = std::min(x_hat + 8.0 * s, log_hi);
	if (!(b > a)) return false;

	if (N < 3) return false;
	double h = (b - a) / (N - 1);
	double f0 = obj.eval(phi_hat);
	if (!std::isfinite(f0)) return false;

	std::vector<double> x(N), lp(N);
	double max_lp = -std::numeric_limits<double>::infinity();
	for (intptr_t i = 0; i < N; i++)
	{
		x[i] = a + i * h;
		Eigen::VectorXd phi = phi_hat + (x[i] - x_hat) * dir;
		double f = obj.eval(phi);
		if (!std::isfinite(f)) return false;
		lp[i] = f0 - f;
		max_lp = std::max(max_lp, lp[i]);
	}

	std::vector<double> dens(N);
	for (intptr_t i = 0; i < N; i++) dens[i] = std::exp(lp[i] - max_lp);

	// Mass left at a grid edge that is not a support bound means the
	// range was too narrow (Laplace s badly underestimated): give up.
	constexpr double edge_tol = 1e-4;
	if (a > log_lo && dens.front() > edge_tol) return false;
	if (b < log_hi && dens.back() > edge_tol) return false;

	// Trapezoid integration of 1, X, X², plus the CDF for quantiles.
	std::vector<double> cdf(N, 0.0);
	double m0 = 0, m1 = 0, m2 = 0;
	for (intptr_t i = 1; i < N; i++)
	{
		double d0 = dens[i - 1], d1 = dens[i];
		double e0 = std::exp(x[i - 1]), e1 = std::exp(x[i]);
		m0 += 0.5 * h * (d0 + d1);
		m1 += 0.5 * h * (d0 * e0 + d1 * e1);
		m2 += 0.5 * h * (d0 * e0 * e0 + d1 * e1 * e1);
		cdf[i] = m0;
	}
	if (!(m0 > 0) || !std::isfinite(m2)) return false;

	auto quantile = [&](double q) {
		double target = q * m0;
		for (intptr_t i = 1; i < N; i++)
		{
			if (cdf[i] >= target)
			{
				double t = (cdf[i] > cdf[i - 1]) ? (target - cdf[i - 1]) / (cdf[i] - cdf[i - 1]) : 0.0;
				return std::exp(x[i - 1] + t * h);
			}
		}
		return std::exp(x.back());
	};

	double mean_X = m1 / m0;
	double var_X  = m2 / m0 - mean_X * mean_X;

	model.hyper_names[idx]          = name;
	model.hyper_posterior_mean[idx] = std::clamp(mean_X, lower_bound, upper_bound);
	model.hyper_posterior_sd[idx]   = std::sqrt(std::max(var_X, 0.0));
	model.hyper_ci_lower[idx]       = std::clamp(quantile(0.025), lower_bound, upper_bound);
	model.hyper_ci_upper[idx]       = std::clamp(quantile(0.975), lower_bound, upper_bound);
	return true;
}


// =====================================================================
// Fisher-z (atanh) posterior summary for correlation hyperparameters
// =====================================================================
//
// Random-effect correlations in q≥2 groups live in (−1, 1). Computing
// moments of ρ directly and reporting a symmetric CI ρ ± z·SD has the
// same pathology as σ-space symmetric CIs for variance components: it
// pulls the bound past the support clamp at ±1 whenever the posterior
// is wide.
//
// Under the (τ, ω) parameterization, ω_{i,j} = θ_chol[chol_pos_base+q+...]
// is exactly Gaussian under Laplace, and for q=2 the single correlation
// is ρ = tanh(ω_{1,0}) — i.e. atanh(ρ) is exactly the Gaussian quantity.
// For q≥3, ρ_{i,j} is a non-trivial function of multiple ω's, but
// atanh-space accumulation is still a strong approximation: it maps
// the bounded support (−1, 1) to all of ℝ, symmetrising the posterior
// around its mode in the same spirit as Fisher's z transform.
//
// Computes (with z ≡ atanh(ρ) and atanh(ρ) ~ N(μ_z, σ_z²)):
//   median = tanh(μ_z)
//   95% CI = (tanh(μ_z − z·σ_z), tanh(μ_z + z·σ_z))
//   SD via delta method: Var(tanh(Z)) ≈ (1−tanh²(μ_z))² · σ_z² for
//   small σ_z. The mean is approximated by the median; this is exact
//   to O(σ_z²) since atanh is approximately symmetric and tanh is
//   antisymmetric around the mode in the informative regime.
static void write_fisher_z_hyper(Model &model, intptr_t idx,
                                   const String &name,
                                   double mean_z, double sd_z,
                                   double z_975)
{
	double mean_rho = std::tanh(mean_z);
	double sech2    = 1.0 - mean_rho * mean_rho;
	double sd_rho   = sech2 * sd_z;                  // delta method
	double lo       = std::tanh(mean_z - z_975 * sd_z);
	double up       = std::tanh(mean_z + z_975 * sd_z);

	// Clamp to (−1, 1) as defense against floating-point edge cases;
	// tanh is mathematically bounded but rounding can put values on
	// the boundary which then displays as ±1.000.
	mean_rho = std::clamp(mean_rho, -1.0, 1.0);
	lo       = std::clamp(lo,       -1.0, 1.0);
	up       = std::clamp(up,       -1.0, 1.0);

	model.hyper_names[idx]          = name;
	model.hyper_posterior_mean[idx] = mean_rho;
	model.hyper_posterior_sd[idx]   = sd_rho;
	model.hyper_ci_lower[idx]       = lo;
	model.hyper_ci_upper[idx]       = up;
}


// Main INLA grid integration for Gaussian LMMs.
// Populates the Model's posterior fields with mixture-based estimates.
// The mixture the coefficient table of a grid-integrated fit summarises
// (audit A7-F9): one component per grid point, its weight, its mean (with
// the SLA shift) and covariance, and for non-Gaussian fits the third
// cumulants of its β block (sla_T), so that the post hoc functions and
// predict() take the interval and pd of any linear function of β from the
// same distribution (posthoc_linear_posterior, emmeans.cpp).
static void record_grid_mixture(Model &model, const std::vector<double> &w,
                                const std::vector<Eigen::VectorXd> &means,
                                const std::vector<GridPointResult> &results, intptr_t n_grid, intptr_t p)
{
	PosteriorForm pf;
	pf.kind = "mixture";
	pf.ncomp = n_grid;
	pf.dim = p;
	pf.weight.assign(w.begin(), w.begin() + n_grid);
	pf.mean.resize((size_t) (n_grid * p));
	pf.cov.resize((size_t) (n_grid * p * p));
	bool skew = true;
	for (intptr_t k = 0; k < n_grid; k++)
	{
		for (intptr_t j = 0; j < p; j++) pf.mean[(size_t) (k * p + j)] = means[k][j];
		for (intptr_t c = 0; c < p; c++)
			for (intptr_t r = 0; r < p; r++) pf.cov[(size_t) (k * p * p + c * p + r)] = results[k].vcov_beta(r, c);
		if (results[k].sla_T.size() != PosteriorForm::skew_size(p)) skew = false;
	}
	if (skew)
	{
		const intptr_t T = PosteriorForm::skew_size(p);
		pf.skew.resize((size_t) (n_grid * T));
		for (intptr_t k = 0; k < n_grid; k++)
			for (intptr_t t = 0; t < T; t++) pf.skew[(size_t) (k * T + t)] = results[k].sla_T[t];
	}
	model.posterior = std::move(pf);
}

static void inla_grid_integrate_gaussian(
	Model &model,
	const GaussianCholObjective &obj,
	const Eigen::VectorXd &theta_star,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p, intptr_t n_chol,
	const PriorSpec *priors,
	const Array<String> *coef_names,
	const Eigen::VectorXd *off_ptr = nullptr)
{
	intptr_t d = theta_star.size();

	// ── Defense-in-depth: guard against NaN θ* ───────────────────────
	// The outer mode-finder (robust_optimize → lbfgs_optimize) should
	// have thrown already if it produced non-finite state. Fail clearly
	// here rather than propagating NaN through the Hessian, eigen-
	// decomposition, and every grid point, which produces a cascade of
	// "all 43 grid points invalid" without actionable information.
	if (!theta_star.allFinite()) {
		throw error(
			"inla_grid_integrate_gaussian: θ* contains non-finite values "
			"(size=%). Mode-finding failed silently upstream — this is a "
			"bug in the Bayesian optimizer path, not in the model spec. "
			"Compile with -DPHON_INLA_BAYES_DIAG=1 to trace the mode-finder.",
			(long) d);
	}

	// ── 1. Hessian at the mode ───────────────────────────────────
	Eigen::MatrixXd H = compute_fd_hessian(obj, theta_star);

	// ── 2. Eigendecomposition H = V Λ V' ─────────────────────────
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
	Eigen::VectorXd eigenvalues = eig.eigenvalues();
	Eigen::MatrixXd V = eig.eigenvectors();

	// Clamp eigenvalues to positive (Hessian should be PD at the mode,
	// but FD noise or near-boundary effects may produce small negatives).
	for (intptr_t j = 0; j < d; j++) {
		eigenvalues[j] = std::max(eigenvalues[j], 1e-6);
	}

	// Transform matrix: θ_k = θ* + V Λ^{-1/2} z_k
	Eigen::VectorXd inv_sqrt_lambda = eigenvalues.array().rsqrt().matrix();
	Eigen::MatrixXd T = V * inv_sqrt_lambda.asDiagonal();

	// ── 3. CCD grid points in z-space ────────────────────────────
	const double ccd_delta = ccd_radius(d);
	auto z_points = build_ccd_points(d, ccd_delta);
	intptr_t n_grid = (intptr_t)z_points.size();

	// ── 4. Evaluate at each grid point ───────────────────────────
	std::vector<GridPointResult> results(n_grid);
	std::vector<double> log_posterior(n_grid);

	for (intptr_t k = 0; k < n_grid; k++)
	{
		Eigen::VectorXd theta_k = theta_star + T * z_points[k];
		results[k] = eval_gaussian_grid_point(theta_k, obj, Xm, ym, lay,
		                                       n, p, n_chol, priors, coef_names,
		                                       off_ptr);

		log_posterior[k] = -results[k].neg_log_posterior;
	}

#if defined(PHON_INLA_BAYES_DIAG)
	// ── PHON_INLA_BAYES_DIAG dump ──────────────────────────────────────
	//
	// Target: prior-combination bug where `inla_grid_integrate_gaussian`
	// returns invalid (NaN/non-finite) results at every grid point even
	// though (a) each prior individually works and (b) the frequentist
	// engine converges on the same model.
	//
	// Reproducer: VOT ~ gender + (gender | Item) with the full Vasishth-
	// style stack (N(0, 50) slopes + N(0, 200) intercept + HalfNormal(100)
	// variance + HalfNormal(100) residual + LKJ(2)) on Mandarin VOT.
	// Bisection narrows the interaction to the two `set_fixed` calls
	// being jointly sufficient to trigger failure; singletons pass.
	//
	// Working hypothesis: the combined prior stack alters the profiled
	// β̂(θ) curvature enough that `compute_fd_hessian` at h=1e-4·|θ*|
	// produces one or more near-zero (or negative) eigenvalues, which
	// get clamped to 1e-6. Then Λ^{-½} ≈ 1000 in the clamped direction,
	// axial CCD steps at δ=3 move θ by ~3000 units along that axis, and
	// the non-chol decodings (σ_res = exp(θ[n_chol]), D_g = L Lᵀ with
	// log-scaled diagonal) over/underflow — producing NaN at every grid
	// point, not just a few.
	//
	// The block is placed BEFORE `sanitise_grid_points` so invalid entries
	// have not yet been overwritten with zero β / +∞ NLL. The per-point
	// breakdown re-uses the existing `diag_eval_gaussian_breakdown` helper
	// (A…G in that struct map to likelihood / u-prior / ½·log|H_uu| /
	// Laplace-const / fixed-prior / −variance-prior / −residual-prior),
	// deliberately computed independently of the inner solve so that a
	// bug in Henderson does not silence the diagnostic itself.
	//
	// Sections:
	//   [A] θ* decoded (σ per group, correlations, σ_res) + NLL at θ*
	//   [B] FD Hessian H_θ (raw) + FD step sizes
	//   [C] Eigendecomposition — pre- and post-clamp eigenvalues,
	//       eigenvectors, condition number, count of clamped λ
	//   [D] Transform column norms ‖T.col(j)‖ = Λ^{-½}[j] + predicted
	//       axial θ displacement at δ=3
	//   [E] Per-grid-point breakdown (first DIAG_MAX_POINTS points plus
	//       any additional invalid points, capped)
	//
	// Compile with -DPHON_INLA_BAYES_DIAG=1 and capture stderr:
	//   phonometrica ... 2> bayes_diag.log
	{
		std::fprintf(stderr,
			"\n=== PHON_INLA_BAYES_DIAG: inla_grid_integrate_gaussian ===\n");
		std::fprintf(stderr,
			"d=%ld  n_grid=%ld  n_chol=%ld  p=%ld  n=%ld  G=%ld  J_total=%ld\n",
			(long)d, (long)n_grid, (long)n_chol, (long)p,
			(long)n, (long)lay.G, (long)lay.J_total);

		// ── [A] Mode θ* ───────────────────────────────────────────────
		std::fprintf(stderr, "\n[A] Mode θ* (raw, chol-parameterised)\n");
		std::fprintf(stderr, "    θ*[%ld] =", (long)d);
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, " %+.6e", theta_star[j]);
		std::fprintf(stderr, "\n");

		{
			DiagNllBreakdown bm = diag_eval_gaussian_breakdown(
				theta_star, obj, Xm, ym, lay,
				n, p, n_chol, priors, coef_names, off_ptr);

			// Decoded σ / correlations per group (from D_cov / D_cor)
			for (intptr_t g = 0; g < lay.G; g++)
			{
				intptr_t qg = lay.q[g];
				std::fprintf(stderr, "    group %ld  q=%ld  σ=[", (long)g, (long)qg);
				for (intptr_t t = 0; t < qg; t++)
				{
					double v = bm.D_cov[g](t, t);
					double sd = (v >= 0 && std::isfinite(v))
					          ? std::sqrt(v) : std::nan("");
					std::fprintf(stderr, "%s%.4f", t ? ", " : "", sd);
				}
				std::fprintf(stderr, "]");
				if (qg >= 2)
				{
					std::fprintf(stderr, "  det(D)=%.3e  corr:",
					             bm.D_cov[g].determinant());
					for (intptr_t t1 = 0; t1 < qg; t1++)
						for (intptr_t t2 = t1 + 1; t2 < qg; t2++)
							std::fprintf(stderr, " r[%ld,%ld]=%+.4f",
							             (long)t1, (long)t2,
							             bm.D_cor[g](t1, t2));
				}
				std::fprintf(stderr, "\n");
			}
			std::fprintf(stderr, "    σ_res = exp(θ*[%ld]) = %.4f  σ²=%.4e%s\n",
			             (long)n_chol, std::exp(theta_star[n_chol]),
			             bm.sigma2, bm.sigma2_overflow ? "  [OVERFLOW]" : "");
			std::fprintf(stderr, "    β̂ finite: %s   û finite: %s\n",
			             bm.beta_finite ? "yes" : "NO",
			             bm.u_finite    ? "yes" : "NO");

			// NLL decomposition at the mode (sanity: should all be finite)
			auto tag = [](double v) {
				return std::isfinite(v) ? "" : "  [NON-FINITE]";
			};
			std::fprintf(stderr, "    NLL(θ*) components:\n");
			std::fprintf(stderr, "      A  cond_nll            = %+.6e%s\n",
			             bm.A_cond_nll, tag(bm.A_cond_nll));
			std::fprintf(stderr, "      B  u_prior_nll         = %+.6e%s\n",
			             bm.B_u_prior_nll, tag(bm.B_u_prior_nll));
			std::fprintf(stderr, "      C  ½·log|H_uu|         = %+.6e%s\n",
			             bm.C_half_log_det_Huu, tag(bm.C_half_log_det_Huu));
			std::fprintf(stderr, "      D  -½·J·log(2π)        = %+.6e\n",
			             bm.D_minus_half_J_log_2pi);
			std::fprintf(stderr, "      E  fixed_prior_nll(β̂)  = %+.6e%s\n",
			             bm.E_fixed_prior_nll, tag(bm.E_fixed_prior_nll));
			std::fprintf(stderr, "      F  -variance_prior_lp  = %+.6e%s\n",
			             bm.F_minus_variance_prior_lp,
			             tag(bm.F_minus_variance_prior_lp));
			std::fprintf(stderr, "      G  -residual_prior_lp  = %+.6e%s\n",
			             bm.G_minus_residual_prior_lp,
			             tag(bm.G_minus_residual_prior_lp));
			std::fprintf(stderr, "      Σ(A..G) breakdown      = %+.6e%s\n",
			             bm.total_breakdown, tag(bm.total_breakdown));
			std::fprintf(stderr, "      obj.eval(θ*) cross-chk = %+.6e  "
			             "(|Δ| = %.3e)\n",
			             bm.total_obj_eval,
			             std::abs(bm.total_breakdown - bm.total_obj_eval));
			if (bm.nan_mask != 0)
				std::fprintf(stderr,
				             "    >>> subterms non-finite at θ*: nan_mask=0x%x\n",
				             bm.nan_mask);
		}

		// ── [B] FD Hessian ────────────────────────────────────────────
		std::fprintf(stderr,
			"\n[B] FD Hessian H_θ  (d x d, central differences,"
			" h = 1e-4·max(|θ*[j]|, 1))\n    step h_j =");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, " %.3e",
			             1e-4 * std::max(std::abs(theta_star[j]), 1.0));
		std::fprintf(stderr, "\n");
		for (intptr_t i = 0; i < d; i++)
		{
			std::fprintf(stderr, "   ");
			for (intptr_t j = 0; j < d; j++)
				std::fprintf(stderr, " %+11.4e", H(i, j));
			std::fprintf(stderr, "\n");
		}
		std::fprintf(stderr, "    det(H) = %+.4e   trace(H) = %+.4e\n",
		             H.determinant(), H.trace());

		// ── [C] Eigendecomposition ───────────────────────────────────
		std::fprintf(stderr,
			"\n[C] Eigendecomposition H = V Λ Vᵀ  (ascending)\n");
		std::fprintf(stderr, "    λ (pre-clamp):       ");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, " %+11.4e", eig.eigenvalues()[j]);
		std::fprintf(stderr, "\n    λ (post-clamp ≥1e-6):");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, " %+11.4e", eigenvalues[j]);
		std::fprintf(stderr, "\n");
		{
			double lam_min = eigenvalues.minCoeff();
			double lam_max = eigenvalues.maxCoeff();
			double kappa = (lam_min > 0)
				? lam_max / lam_min
				: std::numeric_limits<double>::infinity();
			intptr_t n_clamped = 0;
			for (intptr_t j = 0; j < d; j++)
				if (eig.eigenvalues()[j] < 1e-6) n_clamped++;
			std::fprintf(stderr,
				"    condition(H, post-clamp) = %.4e"
				"   clamped eigenvalues: %ld/%ld\n",
				kappa, (long)n_clamped, (long)d);
			if (n_clamped > 0)
				std::fprintf(stderr,
					"    >>> WARNING: near-flat curvature in %ld direction(s).\n"
					"        θ displacement along clamped axes scales as δ/√λ\n"
					"        = 3/√1e-6 ≈ 3e3 — this is the expected failure\n"
					"        signature for the prior-combination bug. The mode\n"
					"        is fine; the grid pushes θ off a near-flat ridge\n"
					"        that the FD Hessian fails to resolve at h=1e-4·|θ|.\n",
					(long)n_clamped);
		}
		std::fprintf(stderr, "    V (columns = eigenvectors):\n");
		for (intptr_t i = 0; i < d; i++)
		{
			std::fprintf(stderr, "   ");
			for (intptr_t j = 0; j < d; j++)
				std::fprintf(stderr, " %+9.5f", V(i, j));
			std::fprintf(stderr, "\n");
		}

		// ── [D] Transform column norms — predicted θ displacement ─────
		std::fprintf(stderr,
			"\n[D] Transform T = V·Λ^{-½}  →  θ_k = θ* + T·z_k\n");
		std::fprintf(stderr, "    ‖T.col(j)‖ = Λ^{-½}[j]:");
		double max_step = 0;
		for (intptr_t j = 0; j < d; j++)
		{
			double tn = T.col(j).norm();
			std::fprintf(stderr, " %.3e", tn);
			if (tn > max_step) max_step = tn;
		}
		std::fprintf(stderr,
			"\n    max axial |θ_k − θ*| at δ=3 (predicted): %.3e\n",
			3.0 * max_step);
		if (3.0 * max_step > 20.0)
			std::fprintf(stderr,
				"    >>> WARNING: predicted axial θ step > 20. Non-chol\n"
				"        decodings (σ_res, D_g) will over/underflow by many\n"
				"        orders of magnitude; Henderson output will be NaN.\n");

		// ── [E] Per-grid-point breakdown ─────────────────────────────
		constexpr intptr_t DIAG_MAX_POINTS = 12;
		std::fprintf(stderr,
			"\n[E] Per-grid-point NLL breakdown\n"
			"    (first %ld points; up to %ld additional invalid points)\n",
			(long)DIAG_MAX_POINTS, (long)DIAG_MAX_POINTS);

		auto dump_grid_point = [&](intptr_t k, const char *label) {
			Eigen::VectorXd theta_k = theta_star + T * z_points[k];
			bool valid = grid_point_valid(results[k], p);
			std::fprintf(stderr,
				"\n  --- k=%ld  (%s)  |z|=%.3f  valid=%s ---\n",
				(long)k, label, z_points[k].norm(), valid ? "yes" : "NO");

			std::fprintf(stderr, "    z_k =");
			for (intptr_t j = 0; j < d; j++)
				std::fprintf(stderr, " %+.3f", z_points[k][j]);
			std::fprintf(stderr, "\n    θ_k =");
			for (intptr_t j = 0; j < d; j++)
				std::fprintf(stderr, " %+.4e", theta_k[j]);
			std::fprintf(stderr, "\n");

			DiagNllBreakdown bk = diag_eval_gaussian_breakdown(
				theta_k, obj, Xm, ym, lay,
				n, p, n_chol, priors, coef_names, off_ptr);

			// Decoded σ / correlations per group
			for (intptr_t g = 0; g < lay.G; g++)
			{
				intptr_t qg = lay.q[g];
				std::fprintf(stderr, "    group %ld σ =", (long)g);
				for (intptr_t t = 0; t < qg; t++)
				{
					double v = bk.D_cov[g](t, t);
					double sd = (v >= 0 && std::isfinite(v))
					          ? std::sqrt(v) : std::nan("");
					std::fprintf(stderr, " %.3e", sd);
				}
				std::fprintf(stderr, "   det(D_%ld)=%.3e",
				             (long)g, bk.D_cov[g].determinant());
				if (qg >= 2)
					std::fprintf(stderr, "   r[0,1]=%+.4f", bk.D_cor[g](0, 1));
				std::fprintf(stderr, "\n");
			}
			std::fprintf(stderr, "    σ_res=%.3e  σ²=%.3e%s\n",
			             std::exp(theta_k[n_chol]), bk.sigma2,
			             bk.sigma2_overflow ? "  [OVERFLOW]" : "");

			// Validity flags on the stored grid-point result (before sanitisation)
			if (!valid)
			{
				std::fprintf(stderr, "    failure: nll=%s  β=[",
					std::isfinite(results[k].neg_log_posterior)
						? "finite" : "NON-FINITE");
				for (intptr_t j = 0; j < p; j++)
					std::fprintf(stderr, "%s%s", j ? " " : "",
						std::isfinite(results[k].beta[j]) ? "ok" : "NaN");
				std::fprintf(stderr, "]  diag(vcov)=[");
				for (intptr_t j = 0; j < p; j++)
				{
					if (results[k].vcov_beta.rows() <= j)
					{
						std::fprintf(stderr, "%s-", j ? " " : "");
					}
					else
					{
						double v = results[k].vcov_beta(j, j);
						std::fprintf(stderr, "%s%s", j ? " " : "",
							!std::isfinite(v) ? "NaN" : (v < 0 ? "NEG" : "ok"));
					}
				}
				std::fprintf(stderr, "]\n");
			}

			// Seven-term NLL breakdown (A…G, from the existing helper)
			auto tag = [](double v) {
				return std::isfinite(v) ? "" : "  [NON-FINITE]";
			};
			std::fprintf(stderr, "    rss=%+.4e\n", bk.rss);
			std::fprintf(stderr, "    A  cond_nll           = %+.4e%s\n",
			             bk.A_cond_nll, tag(bk.A_cond_nll));
			std::fprintf(stderr, "    B  u_prior_nll        = %+.4e%s\n",
			             bk.B_u_prior_nll, tag(bk.B_u_prior_nll));
			std::fprintf(stderr, "    C  ½·log|H_uu|        = %+.4e%s\n",
			             bk.C_half_log_det_Huu, tag(bk.C_half_log_det_Huu));
			std::fprintf(stderr, "    D  -½·J·log(2π)       = %+.4e\n",
			             bk.D_minus_half_J_log_2pi);
			std::fprintf(stderr, "    E  fixed_prior_nll    = %+.4e%s\n",
			             bk.E_fixed_prior_nll, tag(bk.E_fixed_prior_nll));
			std::fprintf(stderr, "    F  -variance_prior    = %+.4e%s\n",
			             bk.F_minus_variance_prior_lp,
			             tag(bk.F_minus_variance_prior_lp));
			std::fprintf(stderr, "    G  -residual_prior    = %+.4e%s\n",
			             bk.G_minus_residual_prior_lp,
			             tag(bk.G_minus_residual_prior_lp));
			for (intptr_t g = 0; g < lay.G; g++)
				std::fprintf(stderr, "       log|D_%ld|         = %+.4e%s\n",
				             (long)g, bk.log_det_Dg[g], tag(bk.log_det_Dg[g]));
			std::fprintf(stderr, "    ─────────────────────\n");
			std::fprintf(stderr,
			             "    Σ(A..G) breakdown     = %+.4e%s\n",
			             bk.total_breakdown, tag(bk.total_breakdown));
			std::fprintf(stderr,
			             "    obj.eval(θ_k) check   = %+.4e  (|Δ|=%.3e)\n",
			             bk.total_obj_eval,
			             std::abs(bk.total_breakdown - bk.total_obj_eval));
			if (bk.nan_mask != 0)
				std::fprintf(stderr,
				             "    >>> non-finite subterms: nan_mask=0x%x\n",
				             bk.nan_mask);
		};

		intptr_t n_first = std::min((intptr_t)DIAG_MAX_POINTS, n_grid);
		for (intptr_t k = 0; k < n_first; k++)
			dump_grid_point(k, k == 0 ? "center" : "grid");

		intptr_t extra = 0;
		for (intptr_t k = n_first; k < n_grid && extra < DIAG_MAX_POINTS; k++)
		{
			if (!grid_point_valid(results[k], p))
			{
				dump_grid_point(k, "invalid");
				extra++;
			}
		}

		intptr_t n_invalid = 0;
		for (intptr_t k = 0; k < n_grid; k++)
			if (!grid_point_valid(results[k], p)) n_invalid++;
		std::fprintf(stderr,
			"\n  summary: %ld/%ld grid points invalid"
			"  (first-%ld dumped, %ld extra invalid shown)\n",
			(long)n_invalid, (long)n_grid, (long)n_first, (long)extra);

		std::fprintf(stderr, "=== end PHON_INLA_BAYES_DIAG ===\n\n");
	}
#endif  // PHON_INLA_BAYES_DIAG

	// ── 4b. Discard invalid grid points ──────────────────────────
	sanitise_grid_points(results, log_posterior, n_grid, p);

	// ── 5. Integration weights ───────────────────────────────────
	//
	// Weights combine CCD moment-matching base weights (against the Gaussian
	// reference N(0, I) in z-space) with a posterior/reference density-ratio
	// correction:
	//
	//   w_k ∝ w_k^{CCD} × P(θ_k | y) / φ(z_k)
	//       = w_k^{CCD} × exp(-nll_k + ½ ||z_k||²)
	//
	// Rationale: the CCD base weights integrate Gaussian polynomial moments up
	// to 2nd order exactly against φ(z). The density ratio corrects for
	// deviation of the true posterior from this Gaussian reference. In the
	// concentrated-posterior limit (true posterior ≈ φ after the linear
	// transform by T), the density ratio is constant across points and the
	// rule reduces to exact CCD quadrature — the mixture variance
	// Σ_k w_k [Σ_k + (β_k − β̄)(β_k − β̄)'] then correctly integrates both
	// E_θ[Σ(θ)] and Var_θ[β(θ)], rather than collapsing to Σ(θ*).
	//
	// Historical note: an earlier version used raw-posterior weights
	// w_k ∝ exp(-nll_k), which gave ~98% of the mass to the center point in
	// typical designs and effectively reduced the grid integration to
	// Laplace-at-the-mode, discarding hyperparameter uncertainty in β.

	auto w_ccd = ccd_base_weights(d, ccd_delta, z_points);
	std::vector<double> log_w(n_grid);
	double max_log_w = -std::numeric_limits<double>::infinity();
	for (intptr_t k = 0; k < n_grid; k++)
	{
		if (w_ccd[k] <= 0.0 || !std::isfinite(log_posterior[k]))
		{
			log_w[k] = -std::numeric_limits<double>::infinity();
			continue;
		}
		log_w[k] = std::log(w_ccd[k]) + log_posterior[k]
		         + 0.5 * z_points[k].squaredNorm();
		if (log_w[k] > max_log_w) max_log_w = log_w[k];
	}

	std::vector<double> w(n_grid, 0.0);
	if (std::isfinite(max_log_w))
	{
		double sum_w = 0;
		for (intptr_t k = 0; k < n_grid; k++)
		{
			w[k] = std::isfinite(log_w[k]) ? std::exp(log_w[k] - max_log_w) : 0.0;
			sum_w += w[k];
		}
		double inv_sum = (sum_w > 0) ? 1.0 / sum_w : 0.0;
		for (intptr_t k = 0; k < n_grid; k++) w[k] *= inv_sum;
	}
	else
	{
		// Every point invalid. sanitise_grid_points should have already
		// thrown if no valid points existed, so this is defensive.
		for (intptr_t k = 0; k < n_grid; k++) w[k] = 1.0 / (double) n_grid;
	}

	// ── 5b. Per-grid-point conditional means ───────────────────
	//
	// For Gaussian families ℓ'''(η) ≡ 0, so sla_delta_k = 0 at every grid
	// point (set unconditionally in eval_gaussian_grid_point).  The add
	// below is therefore a no-op here, kept for symmetry with the PIRLS
	// path's SLA correction.

	std::vector<Eigen::VectorXd> sla_beta(n_grid);
	for (intptr_t k = 0; k < n_grid; k++)
	{
		sla_beta[k] = results[k].beta + results[k].sla_delta;
	}

	// ── 6. Mixture posterior for β ───────────────────────────────
	//
	// E[β] = Σ_k w_k β̃_k
	// Var[β] = Σ_k w_k [Σ_k + (β̃_k − E[β])(β̃_k − E[β])']

	Eigen::VectorXd mix_mean = Eigen::VectorXd::Zero(p);
	for (intptr_t k = 0; k < n_grid; k++) {
		mix_mean += w[k] * sla_beta[k];
	}

	Eigen::MatrixXd mix_var = Eigen::MatrixXd::Zero(p, p);
	for (intptr_t k = 0; k < n_grid; k++)
	{
		Eigen::VectorXd diff = sla_beta[k] - mix_mean;
		mix_var += w[k] * (results[k].vcov_beta + diff * diff.transpose());
	}

	// ── Diagnostic dump (set env var PHON_DIAG_GRID=1 to enable) ────
	//
	// Built-in, runtime-toggled diagnostic for INLA grid integration.
	// Same idiom as PHON_DIAG_LAPLACE: compiled in always, zero cost
	// when off, no recompile required to enable.
	//
	// Useful for diagnosing:
	//   (1) p_WAIC inflation: per-grid-point correlation matrices of
	//       Σ_β(θ_k) and the mixture correlation matrix reveal whether
	//       the β↔β ridge correlations MCMC captures are present.
	//   (2) hyperparameter posterior collapse: if all the weight ends
	//       up at one grid point, hyper Post.SD will be 0 and any
	//       coefficient with a wildly displaced β̂(θ_k) at that point
	//       will dominate the mixture mean.
	//   (3) σ truncation: if the grid does not give weight to the
	//       posterior tail, the marginal σ posterior under-shrinks.
	//
	// Pipe the run through `2> grid_diag.log` to capture.
	{
		static const bool diag_grid_on = []() {
			const char *e = std::getenv("PHON_DIAG_GRID");
			return e && e[0] && e[0] != '0';
		}();
		if (diag_grid_on)
		{
		std::fprintf(stderr,
			"\n=== PHON_DIAG_GRID: inla_grid_integrate_gaussian ===\n");
		std::fprintf(stderr, "d=%ld  n_grid=%ld  n_chol=%ld  p=%ld  G=%ld\n",
			(long)d, (long)n_grid, (long)n_chol, (long)p, (long)lay.G);

		// Outer Hessian eigenvalues (clamped to ≥1e-6 already)
		std::fprintf(stderr, "H eigenvalues (clamped): ");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, "%.4g ", eigenvalues[j]);
		std::fprintf(stderr, "\n");

		// T column norms (= 1/√λ each), the per-axis step in θ-space
		// produced by a unit step in z-space.
		std::fprintf(stderr, "T column norms (axial θ step per unit z): ");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, "%.4g ", T.col(j).norm());
		std::fprintf(stderr, "\n");

		// θ* (the mode, in log-σ / Cholesky coords)
		std::fprintf(stderr, "theta_star = [");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, "%s%.4f", j ? ", " : "", theta_star[j]);
		std::fprintf(stderr, "]\n");

		// ── Per-grid-point table ────────────────────────────────────
		std::fprintf(stderr, "\nper-grid-point summary:\n");
		std::fprintf(stderr, "%-3s %-8s %-9s %-11s %-8s",
		             "k", "|z|", "w_ccd", "log_post", "w");
		for (intptr_t g = 0; g < lay.G; g++)
			for (intptr_t t = 0; t < lay.q[g]; t++)
				std::fprintf(stderr, " sd[g%ld,t%ld]", (long)g, (long)t);
		std::fprintf(stderr, " %-9s", "sd_res");
		for (intptr_t j = 0; j < p; j++)
			std::fprintf(stderr, " %-9s", "beta");
		std::fprintf(stderr, "\n");

		for (intptr_t k = 0; k < n_grid; k++)
		{
			Eigen::VectorXd theta_k = theta_star + T * z_points[k];
			std::fprintf(stderr, "%-3ld %-8.3f %-9.4g %-11.4f %-8.4f",
			             (long)k, z_points[k].norm(), w_ccd[k],
			             std::isfinite(log_posterior[k]) ? log_posterior[k] : NAN,
			             w[k]);

			// Recover σ values from θ_k for each RE diag term
			intptr_t cp = 0;
			for (intptr_t g = 0; g < lay.G; g++) {
				intptr_t qg = lay.q[g];
				Eigen::MatrixXd L = unpack_cholesky(theta_k.data() + cp, qg);
				Eigen::MatrixXd D = cholesky_to_cov(L);
				for (intptr_t t = 0; t < qg; t++)
					std::fprintf(stderr, " %-10.3f",
					             std::sqrt(std::max(D(t, t), 0.0)));
				cp += n_chol_params(qg);
			}
			std::fprintf(stderr, " %-9.3f", std::exp(theta_k[n_chol]));

			for (intptr_t j = 0; j < p; j++)
				std::fprintf(stderr, " %-9.3f", results[k].beta[j]);
			std::fprintf(stderr, "\n");
		}

		// ── Per-coefficient mixture mean breakdown ─────────────────
		// For each fixed effect j, list w_k · β_k[j] across k so that
		// Σ_k w_k · β_k[j] = mix_mean[j] is visible term-by-term.
		// Critical for diagnosing cases where mix_mean != β̂(θ*) but
		// no single grid point looks dominant.
		std::fprintf(stderr,
			"\nper-coefficient mixture mean breakdown (Σ_k w_k · β_k[j]):\n");
		for (intptr_t j = 0; j < p; j++)
		{
			const char *cname = "?";
			std::string cname_buf;
			if (coef_names && j < coef_names->size()) {
				cname_buf = std::string((*coef_names)[j].data(),
				                          (*coef_names)[j].size());
				cname = cname_buf.c_str();
			}
			std::fprintf(stderr, "  β[%ld]=%s:  mode=%+.4f  mean=%+.4f\n",
				(long)j, cname, results[0].beta[j], mix_mean[j]);
			for (intptr_t k = 0; k < n_grid; k++) {
				if (std::abs(w[k]) < 1e-12) continue;
				std::fprintf(stderr,
					"    k=%-3ld w=%.4f  β_k=%+.4f  contrib=%+.4f\n",
					(long)k, w[k], results[k].beta[j],
					w[k] * results[k].beta[j]);
			}
		}

		// ── Per-grid-point correlation matrices of Σ_β(θ_k) ─────────
		// Only show grid points with non-negligible weight.
		std::fprintf(stderr,
			"\nper-grid-point correlation matrix of Σ_β(θ_k)  (coef_names: ");
		if (coef_names) {
			for (intptr_t j = 0; j < p; j++)
				std::fprintf(stderr, "%s%s", j > 0 ? ", " : "",
				             std::string((*coef_names)[j].data(),
				                         (*coef_names)[j].size()).c_str());
		} else {
			std::fprintf(stderr, "unavailable");
		}
		std::fprintf(stderr, "):\n");

		for (intptr_t k = 0; k < n_grid; k++)
		{
			if (w[k] < 1e-6) continue;
			std::fprintf(stderr, "  k=%ld  (w=%.4f):\n", (long)k, w[k]);
			for (intptr_t i = 0; i < p; i++)
			{
				std::fprintf(stderr, "   ");
				for (intptr_t j = 0; j < p; j++)
				{
					double dii = std::max(results[k].vcov_beta(i, i), 1e-30);
					double djj = std::max(results[k].vcov_beta(j, j), 1e-30);
					double corr = results[k].vcov_beta(i, j)
					            / std::sqrt(dii * djj);
					std::fprintf(stderr, " %7.3f", corr);
				}
				std::fprintf(stderr, "\n");
			}
		}

		// ── Mixture posterior summary ───────────────────────────────
		std::fprintf(stderr, "\nmixture posterior for β:\n  mean = [");
		for (intptr_t j = 0; j < p; j++)
			std::fprintf(stderr, "%s%.4f", j ? ", " : "", mix_mean[j]);
		std::fprintf(stderr, "]\n  sd   = [");
		for (intptr_t j = 0; j < p; j++)
			std::fprintf(stderr, "%s%.4f", j ? ", " : "",
			             std::sqrt(std::max(mix_var(j, j), 0.0)));
		std::fprintf(stderr, "]\n  correlation matrix:\n");
		for (intptr_t i = 0; i < p; i++)
		{
			std::fprintf(stderr, "   ");
			for (intptr_t j = 0; j < p; j++)
			{
				double dii = std::max(mix_var(i, i), 1e-30);
				double djj = std::max(mix_var(j, j), 1e-30);
				double corr = mix_var(i, j) / std::sqrt(dii * djj);
				std::fprintf(stderr, " %7.3f", corr);
			}
			std::fprintf(stderr, "\n");
		}
		std::fprintf(stderr, "=== end PHON_DIAG_GRID ===\n\n");
		}
	}

	// ── 7. Mixture CDF, quantiles, and posterior summaries ──────

	boost::math::normal_distribution<double> normal;
	double z_975 = boost::math::quantile(normal, 0.975);

	// Mixture CDF for coefficient j at value x:
	//   F_j(x) = Σ_k w_k Φ((x − β̃_k[j]) / σ_k[j])
	auto mix_cdf = [&](intptr_t j, double x) -> double
	{
		double cdf = 0;
		for (intptr_t k = 0; k < n_grid; k++)
		{
			double mu_k = sla_beta[k][j];
			double sd_k = std::sqrt(std::max(results[k].vcov_beta(j, j), 1e-20));
			cdf += w[k] * boost::math::cdf(normal, (x - mu_k) / sd_k);
		}
		return cdf;
	};

	// Quantile of the mixture CDF for coefficient j via bisection.
	auto mix_quantile = [&](intptr_t j, double q) -> double
	{
		// Initial bracket: mean ± 10 × sd
		double sd_j = std::sqrt(std::max(mix_var(j, j), 1e-20));
		double lo = mix_mean[j] - 10.0 * sd_j;
		double hi = mix_mean[j] + 10.0 * sd_j;

		for (int iter = 0; iter < 60; iter++)
		{
			double mid = 0.5 * (lo + hi);
			if (mix_cdf(j, mid) < q)
				lo = mid;
			else
				hi = mid;
		}
		return 0.5 * (lo + hi);
	};

	// Save the mode: β̂(θ*) — already in model.beta before we overwrite it.
	model.posterior_mode = Array<double>(p, 0.0);
	for (intptr_t j = 0; j < p; j++) {
		model.posterior_mode[j] = model.beta[j];
	}

	model.posterior_mean = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd = Array<double>(p, 0.0);
	model.ci_lower = Array<double>(p, 0.0);
	model.ci_upper = Array<double>(p, 0.0);
	model.pd = Array<double>(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		double mean = mix_mean[j];
		double var = mix_var(j, j);
		double sd = (var > 0) ? std::sqrt(var) : 0.0;

		model.posterior_mean[j] = mean;
		model.posterior_sd[j] = sd;

		// Quantile-based CI and median from the mixture CDF.
		model.ci_lower[j] = mix_quantile(j, 0.025);
		model.ci_upper[j] = mix_quantile(j, 0.975);
		model.posterior_median[j] = mix_quantile(j, 0.5);

		// pd from the mixture CDF, with per-component Edgeworth correction
		// for within-component posterior skewness (Tierney-Kadane).
		//
		// The plain Gaussian-mixture pd = 1 − mix_cdf(0.0) treats each
		// grid-point component as Gaussian.  The actual within-component
		// posterior is approximately Edgeworth-expanded with standardized
		// third cumulant κ_3_k = sla_S_k[j] / σ_k_j³, so the per-component
		// CDF carries a correction
		//
		//   F_k(0) ≈ Φ(−μ_k/σ_k) − (κ_3_k/6) · φ(μ_k/σ_k) · ((μ_k/σ_k)² − 1)
		//
		// Summing w_k F_k(0) gives the corrected P(β < 0); pd is then
		//
		//   pd = pd_Gauss + sign(mean) · correction
		//
		// where correction = Σ_k w_k · (S_k_j / (6 σ_k_j³)) · φ(μ_k/σ_k) ·
		// ((μ_k/σ_k)² − 1).  For Gaussian families ℓ''' ≡ 0 ⇒ S_k_j = 0,
		// so correction ≡ 0 and pd reduces to the Gaussian-mixture value
		// bit-identically; we keep the code path here for symmetry with the
		// PIRLS site, where the correction actually fires.
		double p_positive = 1.0 - mix_cdf(j, 0.0);
		double pd_gauss = (mean >= 0) ? p_positive : (1.0 - p_positive);

		double pd_correction = 0.0;
		for (intptr_t k = 0; k < n_grid; k++)
		{
			if (results[k].sla_S.size() <= j) continue;
			double S_kj = results[k].sla_S[j];
			if (S_kj == 0.0) continue;
			double var_k = results[k].vcov_beta(j, j);
			if (var_k <= 0) continue;
			double sd_k = std::sqrt(var_k);
			double mu_k = sla_beta[k][j];
			double z = mu_k / sd_k;
			double phi_z = std::exp(-0.5 * z * z) / std::sqrt(2.0 * M_PI);
			pd_correction += w[k] * (S_kj / (6.0 * sd_k * sd_k * sd_k))
			               * phi_z * (z * z - 1.0);
		}
		double pd_signed = (mean >= 0) ? pd_correction : -pd_correction;
		model.pd[j] = std::clamp(pd_gauss + pd_signed, 0.0, 1.0);
	}

	// Update beta/se/stat for compatibility with display code.
	for (intptr_t j = 0; j < p; j++)
	{
		model.beta[j] = mix_mean[j];
		model.se[j] = model.posterior_sd[j];
		model.stat[j] = (model.se[j] > 0) ? model.beta[j] / model.se[j] : 0.0;
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}

	// Update vcov to the mixture posterior covariance.
	for (intptr_t i = 0; i < p; i++) {
		for (intptr_t j = 0; j < p; j++) {
			model.vcov(i, j) = mix_var(i, j);
		}
	}
	record_grid_mixture(model, w, sla_beta, results, n_grid, p);

	// ── 8. Hyperparameter posteriors ─────────────────────────────
	//
	// From the grid weights, compute marginal posterior mean and SD
	// for each variance component SD, each off-diagonal RE correlation
	// (q ≥ 2 groups), and the residual SD.

	intptr_t n_hyper = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		n_hyper += qg;                      // σ entries
		n_hyper += qg * (qg - 1) / 2;       // ρ entries (off-diagonals)
	}
	n_hyper += 1;  // residual SD (Gaussian)

	model.hyper_names = Array<String>(n_hyper, String());
	model.hyper_posterior_mean = Array<double>(n_hyper, 0.0);
	model.hyper_posterior_sd = Array<double>(n_hyper, 0.0);
	model.hyper_ci_lower = Array<double>(n_hyper, 0.0);
	model.hyper_ci_upper = Array<double>(n_hyper, 0.0);

	{
		// For each grid point, extract the SDs from θ_k.
		// Build hyper names from the model's random_effects (already populated).
		intptr_t idx = 0;
		intptr_t chol_pos_base = 0;

		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t qg = lay.q[g];
			auto &re = model.random_effects[g];
			for (intptr_t t = 0; t < qg; t++)
			{
				// Name: "sd(term|group)"
				std::string name = "sd(" + std::string(re.term_names[t].data(), re.term_names[t].size())
				                 + "|" + std::string(re.group_name.data(), re.group_name.size()) + ")";

				// Marginal posterior of log σ_{g,t}.
				// θ_k[chol_pos_base + t] = log σ_{g,t} for both q=1 and q≥2
				// (L_R has unit row norms by construction → D_tt = σ_t²).
				// Accumulating in log space lets write_lognormal_hyper
				// back-transform analytically; see its header for the
				// rationale vs σ-space moments + symmetric CI.
				double mean_log_sd = 0, mean_log_sd2 = 0;
				for (intptr_t k = 0; k < n_grid; k++)
				{
					Eigen::VectorXd theta_k = theta_star + T * z_points[k];
					double log_sd_val = theta_k[chol_pos_base + t];
					mean_log_sd  += w[k] * log_sd_val;
					mean_log_sd2 += w[k] * log_sd_val * log_sd_val;
				}
				double var_log_sd = mean_log_sd2 - mean_log_sd * mean_log_sd;
				double log_sd     = (var_log_sd > 0) ? std::sqrt(var_log_sd) : 0.0;

				write_lognormal_hyper(model, idx, String(name),
				                       mean_log_sd, log_sd, z_975);
				idx++;
			}

			// ── Off-diagonal correlations for q ≥ 2 groups ───────────
			// For q ≥ 2, accumulate moments of atanh(ρ_{i,j}) over the
			// grid and back-transform via tanh; see write_fisher_z_hyper
			// for the rationale. q = 1 groups skip this block (no
			// correlations to report).
			if (qg >= 2)
			{
				intptr_t n_corr_g = qg * (qg - 1) / 2;
				std::vector<double> mean_z(n_corr_g, 0.0);
				std::vector<double> mean_z2(n_corr_g, 0.0);

				for (intptr_t k = 0; k < n_grid; k++)
				{
					Eigen::VectorXd theta_k = theta_star + T * z_points[k];
					Eigen::MatrixXd L = unpack_cholesky(theta_k.data() + chol_pos_base, qg);
					Eigen::MatrixXd D = cholesky_to_cov(L);

					intptr_t pair = 0;
					for (intptr_t i = 1; i < qg; i++)
					{
						for (intptr_t j = 0; j < i; j++)
						{
							double denom = std::sqrt(std::max(D(i, i) * D(j, j), 1e-30));
							double rho   = D(i, j) / denom;
							rho = std::clamp(rho, -1.0 + 1e-12, 1.0 - 1e-12);
							double zval  = std::atanh(rho);
							mean_z[pair]  += w[k] * zval;
							mean_z2[pair] += w[k] * zval * zval;
							pair++;
						}
					}
				}

				intptr_t pair = 0;
				for (intptr_t i = 1; i < qg; i++)
				{
					for (intptr_t j = 0; j < i; j++)
					{
						double var_z = mean_z2[pair] - mean_z[pair] * mean_z[pair];
						double sd_z  = (var_z > 0) ? std::sqrt(var_z) : 0.0;

						std::string cname = "cor("
						    + std::string(re.term_names[j].data(), re.term_names[j].size())
						    + ","
						    + std::string(re.term_names[i].data(), re.term_names[i].size())
						    + "|"
						    + std::string(re.group_name.data(), re.group_name.size())
						    + ")";

						write_fisher_z_hyper(model, idx, String(cname),
						                      mean_z[pair], sd_z, z_975);
						idx++;
						pair++;
					}
				}
			}

			chol_pos_base += n_chol_params(qg);
		}

		// Residual SD: θ_k[n_chol] = log σ_resid (parameterised log-scale,
		// approximately Gaussian under Laplace). Accumulate log-moments
		// and back-transform via the lognormal closed form.
		{
			double mean_log_sd = 0, mean_log_sd2 = 0;
			for (intptr_t k = 0; k < n_grid; k++)
			{
				Eigen::VectorXd theta_k = theta_star + T * z_points[k];
				double log_sd_val = theta_k[n_chol];
				mean_log_sd  += w[k] * log_sd_val;
				mean_log_sd2 += w[k] * log_sd_val * log_sd_val;
			}
			double var_log_sd = mean_log_sd2 - mean_log_sd * mean_log_sd;
			double log_sd     = (var_log_sd > 0) ? std::sqrt(var_log_sd) : 0.0;

			write_lognormal_hyper(model, idx, String("sd(residual)"),
			                       mean_log_sd, log_sd, z_975);
		}
	}

	// ── 9. Laplace-approximated log marginal likelihood ─────────
	//
	// log p(y) ≈ -f(θ*) + (d/2) log(2π) - 0.5 Σ_j log(λ_j)
	//
	// where f(θ*) is the neg-log-posterior at the mode and λ_j are
	// the eigenvalues of the Hessian of f at θ*. f is −log p(y, θ) with β
	// and u integrated out, with the normalising constants of every prior
	// (½ log|Λ| of the prior of β among them), so that this is the log
	// marginal likelihood of the model: under the default priors it does not
	// depend on the origin or the unit of a predictor (it used to move by
	// log c per coefficient rescaled by c, when f was the joint density at
	// β̂(θ); audit A5a-F3).
	{
		// build_ccd_points places the center (z = 0, which maps to θ*) at
		// index 0; sanitise_grid_points preserves the order. If the grid
		// construction ever changes, this index must move with it.
		constexpr intptr_t CENTER_IDX = 0;

		static const double log_2pi = std::log(2.0 * M_PI);
		double sum_log_eig = 0;
		for (intptr_t j = 0; j < d; j++)
			sum_log_eig += std::log(eigenvalues[j]);

		model.log_marginal = -results[CENTER_IDX].neg_log_posterior
		                   + 0.5 * d * log_2pi
		                   - 0.5 * sum_log_eig;
	}

	// ── 10. WAIC (computed at fit time while X, y, grid results in scope) ──

	compute_grid_waic(model, results, w, z_points, theta_star, T,
	                   Xm, ym, n, p, n_chol,
	                   // Gaussian: identity link
	                   [](double eta) { return eta; },
	                   // Gaussian: σ = exp(θ[n_chol])
	                   [n_chol](const Eigen::VectorXd &theta, double *disp) {
	                       disp[0] = std::exp(theta[n_chol]);
	                   },
	                   off_ptr,
	                   // Gaussian enables conditional u-sampling to capture the
	                   // β↔u ridge cancellation (matches brms's default waic).
	                   &lay);
}
// Populates the Model's posterior fields with mixture-based estimates.
//
// Outer θ layout: (chol_1, ..., chol_G, [log disp...])
// where n_disp = 0 (binomial/Poisson), 1 (NB/beta), or 2 (Student t).
//
// u_warm_init: if size == lay.J_total, used as a warm start for both the
// FD-Hessian objective evaluations (via PirlsObjective::last_u) and the
// inner PIRLS solve at each grid point. The PIRLS Newton iterations have
// no step-halving or trust-region, so cold-starting from u=0 on binomial
// GLMMs with strong random effects can OVERSHOOT to a non-mode point;
// passing the joint optimizer's converged û keeps us on the correct mode
// and gives a sensible outer Hessian.
static void inla_grid_integrate_pirls(
	Model &model,
	const PirlsObjective &obj,
	const Eigen::VectorXd &theta_star,
	const Family &fam,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	const GroupLayout &lay,
	intptr_t n, intptr_t p, intptr_t n_chol,
	const Eigen::VectorXd &beta_init,
	const PriorSpec *priors,
	const Array<String> *coef_names,
	const Eigen::VectorXd *off_ptr = nullptr,
	const Eigen::VectorXd &u_warm_init = Eigen::VectorXd())
{
	intptr_t d = theta_star.size();  // n_chol + n_disp

	// ── Defense-in-depth: guard against NaN θ* ───────────────────────
	// See the Gaussian path for rationale. Non-finite θ* here means the
	// outer PIRLS/joint optimizer silently produced garbage — fail loud.
	if (!theta_star.allFinite()) {
		throw error(
			"inla_grid_integrate_pirls: θ* contains non-finite values "
			"(size=%). Mode-finding failed silently upstream — this is a "
			"bug in the Bayesian optimizer path, not in the model spec.",
			(long) d);
	}

	// ── Seed the PirlsObjective warm-start ───────────────────────────
	// PirlsObjective::eval uses last_u as the inner u_init for solve_pirls
	// and overwrites last_u with the converged u for the next eval. Without
	// a seed it starts from an empty vector → solve_pirls cold-starts u=0,
	// which on this regime (binomial + strong RE) overshoots to a non-mode
	// point and produces astronomical FD Hessians (observed: λ ≈ 1e17,
	// causing T = 1/√λ ≈ 1e-9 so the grid collapses to the mode and σ
	// hyperparameter posteriors collapse to a delta).
	//
	// last_u is mutable on a const PirlsObjective &, by design — see the
	// declaration in struct PirlsObjective.
	if (u_warm_init.size() == lay.J_total) {
		obj.last_u = u_warm_init;
	}

	// ── 1. Hessian at the mode ───────────────────────────────────
	// Student t: keep the stencil inside the box of log ν (a mode on a
	// bound would otherwise mix the clamped, flat region into H).
	std::optional<Box> nu_box;
	if (fam.name == "student") nu_box = student_nu_box(d, n_chol + 1);
	Eigen::MatrixXd H = compute_fd_hessian(obj, theta_star, 1e-4, nu_box ? &*nu_box : nullptr);

	// ── 2. Eigendecomposition H = V Λ V' ─────────────────────────
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
	Eigen::VectorXd eigenvalues = eig.eigenvalues();
	Eigen::MatrixXd V = eig.eigenvectors();

	for (intptr_t j = 0; j < d; j++) {
		eigenvalues[j] = std::max(eigenvalues[j], 1e-6);
	}

	Eigen::VectorXd inv_sqrt_lambda = eigenvalues.array().rsqrt().matrix();
	Eigen::MatrixXd T = V * inv_sqrt_lambda.asDiagonal();

	// ── 3. CCD grid points in z-space ────────────────────────────
	const double ccd_delta = ccd_radius(d);
	auto z_points = build_ccd_points(d, ccd_delta);
	intptr_t n_grid = (intptr_t)z_points.size();

	// ── 4. Evaluate at each grid point ───────────────────────────
	std::vector<GridPointResult> results(n_grid);
	std::vector<double> log_posterior(n_grid);

	for (intptr_t k = 0; k < n_grid; k++)
	{
		Eigen::VectorXd theta_k = theta_star + T * z_points[k];
		results[k] = eval_pirls_grid_point(theta_k, fam, Xm, ym, lay,
		                                    n, p, n_chol, beta_init,
		                                    priors, coef_names, off_ptr,
		                                    u_warm_init);
		log_posterior[k] = -results[k].neg_log_posterior;
	}

	// ── 4b. Discard invalid grid points ──────────────────────────
	sanitise_grid_points(results, log_posterior, n_grid, p);

	// ── 5. Integration weights ───────────────────────────────────
	// CCD base weights × density-ratio correction. See the parallel section
	// in inla_grid_integrate_gaussian for the full rationale.
	auto w_ccd = ccd_base_weights(d, ccd_delta, z_points);
	std::vector<double> log_w(n_grid);
	double max_log_w = -std::numeric_limits<double>::infinity();
	for (intptr_t k = 0; k < n_grid; k++)
	{
		if (w_ccd[k] <= 0.0 || !std::isfinite(log_posterior[k]))
		{
			log_w[k] = -std::numeric_limits<double>::infinity();
			continue;
		}
		log_w[k] = std::log(w_ccd[k]) + log_posterior[k]
		         + 0.5 * z_points[k].squaredNorm();
		if (log_w[k] > max_log_w) max_log_w = log_w[k];
	}

	std::vector<double> w(n_grid, 0.0);
	if (std::isfinite(max_log_w))
	{
		double sum_w = 0;
		for (intptr_t k = 0; k < n_grid; k++)
		{
			w[k] = std::isfinite(log_w[k]) ? std::exp(log_w[k] - max_log_w) : 0.0;
			sum_w += w[k];
		}
		double inv_sum = (sum_w > 0) ? 1.0 / sum_w : 0.0;
		for (intptr_t k = 0; k < n_grid; k++) w[k] *= inv_sum;
	}
	else
	{
		for (intptr_t k = 0; k < n_grid; k++) w[k] = 1.0 / (double) n_grid;
	}

	// ── 5b. Per-grid-point conditional means with SLA correction ──
	//
	// Each grid point's conditional posterior π(β | θ_k, y) is skewed for
	// non-Gaussian families.  The simplified Laplace (Tierney-Kadane)
	// correction shifts the reported posterior mean from the conditional
	// mode β̂(θ_k) to β̂(θ_k) + δ_k via the joint third-derivative tensor
	// contracted against the joint covariance Σ_γ = C⁻¹:
	//
	//   δ_k,j = ½ Σ_i ℓ'''(η̂_i,k) · (Σ_γ,k W_i)_j · (W_i^T Σ_γ,k W_i)
	//
	// δ_k is computed inside eval_pirls_grid_point and stored on the
	// GridPointResult.  See the comment on GridPointResult::sla_delta for
	// the derivation sketch and a historical note on the wrong univariate
	// formula that was tried and reverted.
	//
	// Reference: Rue, Martino & Chopin (2009), §3.2.2.

	std::vector<Eigen::VectorXd> sla_beta(n_grid);
	for (intptr_t k = 0; k < n_grid; k++)
	{
		sla_beta[k] = results[k].beta + results[k].sla_delta;
	}

	// ── 6. Mixture posterior for β ───────────────────────────────
	Eigen::VectorXd mix_mean = Eigen::VectorXd::Zero(p);
	for (intptr_t k = 0; k < n_grid; k++) {
		mix_mean += w[k] * sla_beta[k];
	}

	Eigen::MatrixXd mix_var = Eigen::MatrixXd::Zero(p, p);
	for (intptr_t k = 0; k < n_grid; k++)
	{
		Eigen::VectorXd diff = sla_beta[k] - mix_mean;
		mix_var += w[k] * (results[k].vcov_beta + diff * diff.transpose());
	}

	// ── Diagnostic dump (set env var PHON_DIAG_GRID=1 to enable) ────
	//
	// Built-in, runtime-toggled diagnostic for INLA grid integration in
	// the non-Gaussian (PIRLS) path. Same idiom as PHON_DIAG_LAPLACE:
	// compiled in always, zero cost when off, no recompile required.
	//
	// Useful for diagnosing:
	//   (1) hyperparameter posterior collapse (Post.SD = 0): if a single
	//       grid point gets all the weight, the σ marginal collapses to
	//       a delta. Verify by inspecting the w column.
	//   (2) mix_mean displaced from β̂(θ*) without any grid point
	//       looking dominant: the per-coefficient breakdown shows
	//       w_k · β_k[j] term-by-term so the displacement source is
	//       visible directly.
	//   (3) PIRLS divergence at axial points: extreme |β| at large |z|
	//       paired with finite log_post indicates the inner solver
	//       converged to a numerically unreasonable mode rather than
	//       the conditional posterior mode at θ_k.
	//
	// Pipe the run through `2> grid_diag.log` to capture.
	{
		static const bool diag_grid_on = []() {
			const char *e = std::getenv("PHON_DIAG_GRID");
			return e && e[0] && e[0] != '0';
		}();
		if (diag_grid_on)
		{
		intptr_t n_disp = d - n_chol;
		std::fprintf(stderr,
			"\n=== PHON_DIAG_GRID: inla_grid_integrate_pirls ===\n");
		std::fprintf(stderr,
			"family=%s  d=%ld  n_grid=%ld  n_chol=%ld  n_disp=%ld  p=%ld  G=%ld\n",
			std::string(fam.name.data(), fam.name.size()).c_str(),
			(long)d, (long)n_grid, (long)n_chol, (long)n_disp,
			(long)p, (long)lay.G);

		// Outer Hessian eigenvalues (clamped to ≥1e-6 already)
		std::fprintf(stderr, "H eigenvalues (clamped): ");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, "%.4g ", eigenvalues[j]);
		std::fprintf(stderr, "\n");

		// T column norms (= 1/√λ each), the per-axis step in θ-space
		// produced by a unit step in z-space.
		std::fprintf(stderr, "T column norms (axial θ step per unit z): ");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, "%.4g ", T.col(j).norm());
		std::fprintf(stderr, "\n");

		// θ* (the mode, in log-σ Cholesky [+ log dispersion] coords)
		std::fprintf(stderr, "theta_star = [");
		for (intptr_t j = 0; j < d; j++)
			std::fprintf(stderr, "%s%.4f", j ? ", " : "", theta_star[j]);
		std::fprintf(stderr, "]\n");

		// ── Per-grid-point table ────────────────────────────────────
		std::fprintf(stderr, "\nper-grid-point summary:\n");
		std::fprintf(stderr, "%-3s %-8s %-9s %-11s %-8s",
		             "k", "|z|", "w_ccd", "log_post", "w");
		for (intptr_t g = 0; g < lay.G; g++)
			for (intptr_t t = 0; t < lay.q[g]; t++)
				std::fprintf(stderr, " sd[g%ld,t%ld]", (long)g, (long)t);
		// Dispersion columns vary by family
		for (intptr_t j = 0; j < n_disp; j++)
			std::fprintf(stderr, " %-9s", "disp");
		for (intptr_t j = 0; j < p; j++)
			std::fprintf(stderr, " %-9s", "beta");
		std::fprintf(stderr, "\n");

		for (intptr_t k = 0; k < n_grid; k++)
		{
			Eigen::VectorXd theta_k = theta_star + T * z_points[k];
			std::fprintf(stderr, "%-3ld %-8.3f %-9.4g %-11.4f %-8.4f",
			             (long)k, z_points[k].norm(), w_ccd[k],
			             std::isfinite(log_posterior[k]) ? log_posterior[k] : NAN,
			             w[k]);

			// Recover σ values from θ_k for each RE diag term
			intptr_t cp = 0;
			for (intptr_t g = 0; g < lay.G; g++) {
				intptr_t qg = lay.q[g];
				Eigen::MatrixXd L = unpack_cholesky(theta_k.data() + cp, qg);
				Eigen::MatrixXd D = cholesky_to_cov(L);
				for (intptr_t t = 0; t < qg; t++)
					std::fprintf(stderr, " %-10.3f",
					             std::sqrt(std::max(D(t, t), 0.0)));
				cp += n_chol_params(qg);
			}

			// Dispersion parameters: NB θ_nb=exp(θ[n_chol]); Beta φ=exp(θ[n_chol]);
			// Student σ=exp(θ[n_chol]), ν=clamp(exp(θ[n_chol+1]), NU_MIN, NU_MAX).
			for (intptr_t j = 0; j < n_disp; j++) {
				double dv = std::exp(theta_k[n_chol + j]);
				if (fam.name == "student" && j == 1)
					dv = std::clamp(dv, NU_MIN, NU_MAX);
				std::fprintf(stderr, " %-9.3f", dv);
			}

			for (intptr_t j = 0; j < p; j++)
				std::fprintf(stderr, " %-9.3f", results[k].beta[j]);
			std::fprintf(stderr, "\n");
		}

		// ── Per-coefficient mixture mean breakdown ─────────────────
		// For each fixed effect j, list w_k · β_k[j] across k so that
		// Σ_k w_k · β_k[j] = mix_mean[j] is visible term-by-term.
		// Critical for diagnosing cases where mix_mean != β̂(θ*) but
		// no single grid point looks dominant.
		std::fprintf(stderr,
			"\nper-coefficient mixture mean breakdown (Σ_k w_k · β_k[j]):\n");
		for (intptr_t j = 0; j < p; j++)
		{
			const char *cname = "?";
			std::string cname_buf;
			if (coef_names && j < coef_names->size()) {
				cname_buf = std::string((*coef_names)[j].data(),
				                          (*coef_names)[j].size());
				cname = cname_buf.c_str();
			}
			std::fprintf(stderr, "  β[%ld]=%s:  mode=%+.4f  mean=%+.4f\n",
				(long)j, cname, results[0].beta[j], mix_mean[j]);
			for (intptr_t k = 0; k < n_grid; k++) {
				if (std::abs(w[k]) < 1e-12) continue;
				std::fprintf(stderr,
					"    k=%-3ld w=%.4f  β_k=%+.4f  contrib=%+.4f\n",
					(long)k, w[k], results[k].beta[j],
					w[k] * results[k].beta[j]);
			}
		}

		// ── Per-grid-point correlation matrices of Σ_β(θ_k) ─────────
		// Only show grid points with non-negligible weight.
		std::fprintf(stderr,
			"\nper-grid-point correlation matrix of Σ_β(θ_k)  (coef_names: ");
		if (coef_names) {
			for (intptr_t j = 0; j < p; j++)
				std::fprintf(stderr, "%s%s", j > 0 ? ", " : "",
				             std::string((*coef_names)[j].data(),
				                         (*coef_names)[j].size()).c_str());
		} else {
			std::fprintf(stderr, "unavailable");
		}
		std::fprintf(stderr, "):\n");

		for (intptr_t k = 0; k < n_grid; k++)
		{
			if (w[k] < 1e-6) continue;
			std::fprintf(stderr, "  k=%ld  (w=%.4f):\n", (long)k, w[k]);
			for (intptr_t i = 0; i < p; i++)
			{
				std::fprintf(stderr, "   ");
				for (intptr_t j = 0; j < p; j++)
				{
					double dii = std::max(results[k].vcov_beta(i, i), 1e-30);
					double djj = std::max(results[k].vcov_beta(j, j), 1e-30);
					double corr = results[k].vcov_beta(i, j)
					            / std::sqrt(dii * djj);
					std::fprintf(stderr, " %7.3f", corr);
				}
				std::fprintf(stderr, "\n");
			}
		}

		// ── Mixture posterior summary ───────────────────────────────
		std::fprintf(stderr, "\nmixture posterior for β:\n  mean = [");
		for (intptr_t j = 0; j < p; j++)
			std::fprintf(stderr, "%s%.4f", j ? ", " : "", mix_mean[j]);
		std::fprintf(stderr, "]\n  sd   = [");
		for (intptr_t j = 0; j < p; j++)
			std::fprintf(stderr, "%s%.4f", j ? ", " : "",
			             std::sqrt(std::max(mix_var(j, j), 0.0)));
		std::fprintf(stderr, "]\n  correlation matrix:\n");
		for (intptr_t i = 0; i < p; i++)
		{
			std::fprintf(stderr, "   ");
			for (intptr_t j = 0; j < p; j++)
			{
				double dii = std::max(mix_var(i, i), 1e-30);
				double djj = std::max(mix_var(j, j), 1e-30);
				double corr = mix_var(i, j) / std::sqrt(dii * djj);
				std::fprintf(stderr, " %7.3f", corr);
			}
			std::fprintf(stderr, "\n");
		}
		std::fprintf(stderr, "=== end PHON_DIAG_GRID ===\n\n");
		}
	}

	// ── 7. Mixture CDF, quantiles, and posterior summaries ──────

	boost::math::normal_distribution<double> normal;
	double z_975 = boost::math::quantile(normal, 0.975);

	auto mix_cdf = [&](intptr_t j, double x) -> double
	{
		double cdf = 0;
		for (intptr_t k = 0; k < n_grid; k++)
		{
			double mu_k = sla_beta[k][j];
			double sd_k = std::sqrt(std::max(results[k].vcov_beta(j, j), 1e-20));
			cdf += w[k] * boost::math::cdf(normal, (x - mu_k) / sd_k);
		}
		return cdf;
	};

	auto mix_quantile = [&](intptr_t j, double q) -> double
	{
		double sd_j = std::sqrt(std::max(mix_var(j, j), 1e-20));
		double lo = mix_mean[j] - 10.0 * sd_j;
		double hi = mix_mean[j] + 10.0 * sd_j;
		for (int iter = 0; iter < 60; iter++)
		{
			double mid = 0.5 * (lo + hi);
			if (mix_cdf(j, mid) < q)
				lo = mid;
			else
				hi = mid;
		}
		return 0.5 * (lo + hi);
	};

	// Save the mode: β̂(θ*) — already in model.beta before we overwrite it.
	model.posterior_mode = Array<double>(p, 0.0);
	for (intptr_t j = 0; j < p; j++) {
		model.posterior_mode[j] = model.beta[j];
	}

	model.posterior_mean = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd = Array<double>(p, 0.0);
	model.ci_lower = Array<double>(p, 0.0);
	model.ci_upper = Array<double>(p, 0.0);
	model.pd = Array<double>(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		double mean = mix_mean[j];
		double var = mix_var(j, j);
		double sd = (var > 0) ? std::sqrt(var) : 0.0;

		model.posterior_mean[j] = mean;
		model.posterior_sd[j] = sd;

		model.ci_lower[j] = mix_quantile(j, 0.025);
		model.ci_upper[j] = mix_quantile(j, 0.975);
		model.posterior_median[j] = mix_quantile(j, 0.5);

		// pd from the mixture CDF, with per-component Edgeworth correction
		// for within-component posterior skewness (Tierney-Kadane).
		// See the parallel site for the Gaussian path (~line 5746) for the
		// derivation and an explanation of the correction's role.  Mirror
		// implementation so the two paths stay symmetric.
		double p_positive = 1.0 - mix_cdf(j, 0.0);
		double pd_gauss = (mean >= 0) ? p_positive : (1.0 - p_positive);

		double pd_correction = 0.0;
		for (intptr_t k = 0; k < n_grid; k++)
		{
			if (results[k].sla_S.size() <= j) continue;
			double S_kj = results[k].sla_S[j];
			if (S_kj == 0.0) continue;
			double var_k = results[k].vcov_beta(j, j);
			if (var_k <= 0) continue;
			double sd_k = std::sqrt(var_k);
			double mu_k = sla_beta[k][j];
			double z = mu_k / sd_k;
			double phi_z = std::exp(-0.5 * z * z) / std::sqrt(2.0 * M_PI);
			pd_correction += w[k] * (S_kj / (6.0 * sd_k * sd_k * sd_k))
			               * phi_z * (z * z - 1.0);
		}
		double pd_signed = (mean >= 0) ? pd_correction : -pd_correction;
		model.pd[j] = std::clamp(pd_gauss + pd_signed, 0.0, 1.0);
	}

	// Update beta/se/stat for compatibility with display code.
	for (intptr_t j = 0; j < p; j++)
	{
		model.beta[j] = mix_mean[j];
		model.se[j] = model.posterior_sd[j];
		model.stat[j] = (model.se[j] > 0) ? model.beta[j] / model.se[j] : 0.0;
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}

	// Update vcov to the mixture posterior covariance.
	for (intptr_t i = 0; i < p; i++) {
		for (intptr_t j = 0; j < p; j++) {
			model.vcov(i, j) = mix_var(i, j);
		}
	}
	record_grid_mixture(model, w, sla_beta, results, n_grid, p);

	// ── 8. Hyperparameter posteriors ─────────────────────────────
	//
	// Random-effect SDs (from Cholesky at each grid point) plus any
	// family-specific dispersion parameters (θ_nb, φ_beta, σ_t, ν_t).

	intptr_t n_re_hyper = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t qg = lay.q[g];
		n_re_hyper += qg;                      // σ entries
		n_re_hyper += qg * (qg - 1) / 2;       // ρ entries (off-diagonals)
	}

	intptr_t n_disp = fam.n_dispersion_params();

	// Count dispersion hyperparameters by name
	// NB: 1 (θ_nb), Beta: 1 (φ), Student: 2 (σ, ν)
	intptr_t n_hyper = n_re_hyper + n_disp;

	model.hyper_names = Array<String>(n_hyper, String());
	model.hyper_posterior_mean = Array<double>(n_hyper, 0.0);
	model.hyper_posterior_sd = Array<double>(n_hyper, 0.0);
	model.hyper_ci_lower = Array<double>(n_hyper, 0.0);
	model.hyper_ci_upper = Array<double>(n_hyper, 0.0);

	{
		intptr_t idx = 0;
		intptr_t chol_pos_base = 0;

		// ── Random-effect SDs ──────────────────────────────────────
		// θ_k[chol_pos_base + t] = log σ_{g,t}; accumulate log-moments
		// and back-transform via write_lognormal_hyper. See its header
		// for why this beats σ-space moments + symmetric CI.
		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t qg = lay.q[g];
			auto &re = model.random_effects[g];
			for (intptr_t t = 0; t < qg; t++)
			{
				std::string name = "sd(" + std::string(re.term_names[t].data(), re.term_names[t].size())
				                 + "|" + std::string(re.group_name.data(), re.group_name.size()) + ")";

				double mean_log_sd = 0, mean_log_sd2 = 0;
				for (intptr_t k = 0; k < n_grid; k++)
				{
					Eigen::VectorXd theta_k = theta_star + T * z_points[k];
					double log_sd_val = theta_k[chol_pos_base + t];
					mean_log_sd  += w[k] * log_sd_val;
					mean_log_sd2 += w[k] * log_sd_val * log_sd_val;
				}
				double var_log_sd = mean_log_sd2 - mean_log_sd * mean_log_sd;
				double log_sd     = (var_log_sd > 0) ? std::sqrt(var_log_sd) : 0.0;

				write_lognormal_hyper(model, idx, String(name),
				                       mean_log_sd, log_sd, z_975);
				idx++;
			}

			// ── Off-diagonal correlations for q ≥ 2 groups ───────────
			// Mirrors the corresponding block in inla_grid_integrate_gaussian;
			// see write_fisher_z_hyper for the rationale.
			if (qg >= 2)
			{
				intptr_t n_corr_g = qg * (qg - 1) / 2;
				std::vector<double> mean_z(n_corr_g, 0.0);
				std::vector<double> mean_z2(n_corr_g, 0.0);

				for (intptr_t k = 0; k < n_grid; k++)
				{
					Eigen::VectorXd theta_k = theta_star + T * z_points[k];
					Eigen::MatrixXd L = unpack_cholesky(theta_k.data() + chol_pos_base, qg);
					Eigen::MatrixXd D = cholesky_to_cov(L);

					intptr_t pair = 0;
					for (intptr_t i = 1; i < qg; i++)
					{
						for (intptr_t j = 0; j < i; j++)
						{
							double denom = std::sqrt(std::max(D(i, i) * D(j, j), 1e-30));
							double rho   = D(i, j) / denom;
							rho = std::clamp(rho, -1.0 + 1e-12, 1.0 - 1e-12);
							double zval  = std::atanh(rho);
							mean_z[pair]  += w[k] * zval;
							mean_z2[pair] += w[k] * zval * zval;
							pair++;
						}
					}
				}

				intptr_t pair = 0;
				for (intptr_t i = 1; i < qg; i++)
				{
					for (intptr_t j = 0; j < i; j++)
					{
						double var_z = mean_z2[pair] - mean_z[pair] * mean_z[pair];
						double sd_z  = (var_z > 0) ? std::sqrt(var_z) : 0.0;

						std::string cname = "cor("
						    + std::string(re.term_names[j].data(), re.term_names[j].size())
						    + ","
						    + std::string(re.term_names[i].data(), re.term_names[i].size())
						    + "|"
						    + std::string(re.group_name.data(), re.group_name.size())
						    + ")";

						write_fisher_z_hyper(model, idx, String(cname),
						                      mean_z[pair], sd_z, z_975);
						idx++;
						pair++;
					}
				}
			}

			chol_pos_base += n_chol_params(qg);
		}

		// ── Family-specific dispersion hyperparameters ─────────────
		// All dispersion params are stored as log values in θ:
		//   NB:      θ[n_chol]   = log θ_NB
		//   Beta:    θ[n_chol]   = log φ
		//   Student: θ[n_chol]   = log σ,  θ[n_chol+1] = log ν
		// Accumulate log-moments and let write_lognormal_hyper handle
		// the back-transform and (for ν) the support clamp.
		if (fam.name == "negbin")
		{
			double mean_log_v = 0, mean_log_v2 = 0;
			for (intptr_t k = 0; k < n_grid; k++)
			{
				Eigen::VectorXd theta_k = theta_star + T * z_points[k];
				double log_v_val = theta_k[n_chol];
				mean_log_v  += w[k] * log_v_val;
				mean_log_v2 += w[k] * log_v_val * log_v_val;
			}
			double var_log_v = mean_log_v2 - mean_log_v * mean_log_v;
			double log_sd_v  = (var_log_v > 0) ? std::sqrt(var_log_v) : 0.0;

			write_lognormal_hyper(model, idx, String("theta(NB)"),
			                       mean_log_v, log_sd_v, z_975);
		}
		else if (fam.name == "beta")
		{
			double mean_log_v = 0, mean_log_v2 = 0;
			for (intptr_t k = 0; k < n_grid; k++)
			{
				Eigen::VectorXd theta_k = theta_star + T * z_points[k];
				double log_v_val = theta_k[n_chol];
				mean_log_v  += w[k] * log_v_val;
				mean_log_v2 += w[k] * log_v_val * log_v_val;
			}
			double var_log_v = mean_log_v2 - mean_log_v * mean_log_v;
			double log_sd_v  = (var_log_v > 0) ? std::sqrt(var_log_v) : 0.0;

			write_lognormal_hyper(model, idx, String("phi(beta)"),
			                       mean_log_v, log_sd_v, z_975);
		}
		else if (fam.name == "student")
		{
			// σ (scale) — unbounded positive
			{
				double mean_log_v = 0, mean_log_v2 = 0;
				for (intptr_t k = 0; k < n_grid; k++)
				{
					Eigen::VectorXd theta_k = theta_star + T * z_points[k];
					double log_v_val = theta_k[n_chol];
					mean_log_v  += w[k] * log_v_val;
					mean_log_v2 += w[k] * log_v_val * log_v_val;
				}
				double var_log_v = mean_log_v2 - mean_log_v * mean_log_v;
				double log_sd_v  = (var_log_v > 0) ? std::sqrt(var_log_v) : 0.0;

				write_lognormal_hyper(model, idx, String("sigma(student)"),
				                       mean_log_v, log_sd_v, z_975);
			}
			idx++;

			// ν (degrees of freedom) ∈ [NU_MIN, NU_MAX]. Clamp log-values during
			// accumulation to [log NU_MIN, log NU_MAX] so the moments reflect the
			// constrained support — matches the previous σ-space code's
			// clamp(exp(θ), NU_MIN, NU_MAX) before accumulation. The helper then
			// clamps the back-transformed mean/CI to the same support.
			// Same right-skew issue as the no-RE path (write_slice_hyper):
			// integrate p(θ|y) along the log ν line of conditional means,
			// Σ_θ = T T'. Each point is one PIRLS solve, so use a coarser
			// grid than the no-RE path.
			struct GridSliceObjective
			{
				const Family &fam;
				const Eigen::Map<Matrix<double>> &Xm;
				const Eigen::Map<ColVector<double>> &ym;
				const GroupLayout &lay;
				intptr_t n, p, n_chol;
				const Eigen::VectorXd &beta_init;
				const PriorSpec *priors;
				const Array<String> *coef_names;
				const Eigen::VectorXd *off_ptr;
				const Eigen::VectorXd &u_init;
				double eval(const Eigen::VectorXd &theta) const
				{
					return eval_pirls_grid_point(theta, fam, Xm, ym, lay, n, p, n_chol, beta_init,
					                             priors, coef_names, off_ptr, u_init).neg_log_posterior;
				}
			};
			GridSliceObjective slice_obj{fam, Xm, ym, lay, n, p, n_chol, beta_init,
			                             priors, coef_names, off_ptr, u_warm_init};
			Eigen::MatrixXd Sigma_theta = T * T.transpose();
			if (!write_slice_hyper(model, idx, String("nu(student)"), slice_obj,
			                       theta_star, Sigma_theta, n_chol + 1, NU_MIN, NU_MAX, 61))
			{
				static const double log_lo = LOG_NU_MIN;
				static const double log_hi = LOG_NU_MAX;
				double mean_log_v = 0, mean_log_v2 = 0;
				for (intptr_t k = 0; k < n_grid; k++)
				{
					Eigen::VectorXd theta_k = theta_star + T * z_points[k];
					double log_v_val = std::clamp(theta_k[n_chol + 1],
					                                log_lo, log_hi);
					mean_log_v  += w[k] * log_v_val;
					mean_log_v2 += w[k] * log_v_val * log_v_val;
				}
				double var_log_v = mean_log_v2 - mean_log_v * mean_log_v;
				double log_sd_v  = (var_log_v > 0) ? std::sqrt(var_log_v) : 0.0;

				write_lognormal_hyper(model, idx, String("nu(student)"),
				                       mean_log_v, log_sd_v, z_975, NU_MIN, NU_MAX);
			}
		}
	}

	// ── 9. Laplace-approximated log marginal likelihood ─────────
	// (f: −log p̃(y, θ), β and u integrated out by the Laplace
	// approximation; see the Gaussian path.)
	{
		// build_ccd_points places the center (z = 0, which maps to θ*) at
		// index 0; sanitise_grid_points preserves the order.
		constexpr intptr_t CENTER_IDX = 0;

		static const double log_2pi = std::log(2.0 * M_PI);
		double sum_log_eig = 0;
		for (intptr_t j = 0; j < d; j++)
			sum_log_eig += std::log(eigenvalues[j]);

		model.log_marginal = -results[CENTER_IDX].neg_log_posterior
		                   + 0.5 * d * log_2pi
		                   - 0.5 * sum_log_eig;
	}

	// ── 10. WAIC ────────────────────────────────────────────────────

	// Inverse link function (scalar).
	std::function<double(double)> linkinv_fn;
	if (model.family == "binomial" || model.family == "beta") {
		linkinv_fn = [](double eta) { return 1.0 / (1.0 + std::exp(-eta)); };
	} else if (model.family == "student") {
		linkinv_fn = [](double eta) { return eta; };
	} else {
		// Poisson, NB: log link → exp
		linkinv_fn = [](double eta) { return std::exp(std::clamp(eta, -30.0, 30.0)); };
	}

	// Extract dispersion from θ_k.
	std::function<void(const Eigen::VectorXd &, double *)> disp_fn;
	if (model.family == "negbin") {
		disp_fn = [n_chol](const Eigen::VectorXd &theta, double *disp) {
			disp[0] = std::exp(theta[n_chol]);  // θ_nb
		};
	} else if (model.family == "beta") {
		disp_fn = [n_chol](const Eigen::VectorXd &theta, double *disp) {
			disp[0] = std::exp(theta[n_chol]);  // φ
		};
	} else if (model.family == "student") {
		disp_fn = [n_chol](const Eigen::VectorXd &theta, double *disp) {
			disp[0] = std::exp(theta[n_chol]);                             // σ
			disp[1] = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX); // ν
		};
	} else {
		// Binomial, Poisson: no dispersion parameter
		disp_fn = [](const Eigen::VectorXd &, double *) {};
	}

	compute_grid_waic(model, results, w, z_points, theta_star, T,
	                   Xm, ym, n, p, n_chol,
	                   linkinv_fn, disp_fn, off_ptr,
	                   // Enable conditional u-sampling via the PIRLS-Laplace
	                   // approximation (uses working weights / response stored
	                   // at each grid point).
	                   &lay);
}


// =====================================================================
// No-random-effects Bayesian Laplace approximation for non-Gaussian families
// =====================================================================
//
// For Student-t / NB / Beta with no random effects (G == 0), the INLA grid
// integration paths in mixed_model() are gated on G > 0. This helper gives
// such a model its posterior summaries:
//
//   • The dispersion parameters θ (log θ_NB, log φ, or log σ and log ν): their
//     mode θ* is that of p(θ | y) with β integrated out by the Laplace
//     approximation (PirlsObjective::eval with J = 0: the log posterior at
//     the conditional mode β̂(θ) plus ½ log|X'WX + Λ|, audit A5a-F3; θ* comes
//     from Phase 1, Phase 2 is not run in a Bayesian fit). Their posterior
//     SDs come from the Hessian of that function at θ*, their summaries are
//     lognormal (ν: a slice of the same function, write_slice_hyper).
//   • β: N(β̂(θ*), S_β⁻¹ + B Σ_θ B'), the law of total variance with the
//     conditional posterior N(β̂(θ), S_β(θ)⁻¹) and β̂(θ) linear in θ around θ*
//     (B by central differences): the marginal posterior covariance of β
//     over the dispersion parameters, which replaces the Henderson
//     conditional vcov(β | θ*).
//   • log_marginal: the Laplace approximation in θ of p(y, θ) with β
//     integrated out (the nested form of the Laplace approximation).
//   • WAIC and LOO: S = 1000 joint draws of [β, log disp] from the normal
//     approximation above, the pointwise log-likelihood with per-draw
//     dispersion (the explicit-disp overload of pointwise_loglik in
//     waic.hpp).
//
// Until fix batch 18 the summaries were those of the joint normal
// approximation in (β, log θ) at the joint mode, which put θ and φ too high
// (owls data: θ 0.7374 for an exact 0.7302).
//
// Setting model.posterior_mean here makes fitting.cpp's
// `if (model.posterior_mean.empty()) bayesian_summaries(...)` skip its
// fallback.
//
// **Prior treatment.** PirlsObjective applies the β prior (inside
// solve_pirls), the variance-component prior (empty for G == 0), the
// Student-t σ and ν priors with their log-space Jacobians and the Gamma
// priors of NB θ and beta φ (dispersion_prior_log_density, audit A5a-F5),
// the same function as the optimiser that produced `saved_theta`. See the
// coordination invariant at student_nu_prior_log_density.
static void no_re_bayesian_laplace(
    Model &model,
    const Family &fam,
    const Eigen::Map<Matrix<double>> &Xm,
    const Eigen::Map<ColVector<double>> &ym,
    const GroupLayout &lay,           // G == 0 expected
    intptr_t n, intptr_t p,
    intptr_t saved_n_chol,            // 0 for G == 0
    const Eigen::VectorXd &saved_theta, // [log dispersion(s)]
    const Eigen::VectorXd &beta_hat,
    const PriorSpec *priors,
    const Array<String> *coef_names,
    const Eigen::VectorXd *off_ptr)
{
	intptr_t n_disp = saved_theta.size();
	if (n_disp <= 0) return;            // No dispersion params — nothing to do.

	// ── 1. The posterior of the dispersion parameters θ ───────────
	// θ* (saved_theta) is the mode of p(θ | y) with β integrated out by
	// the Laplace approximation (PirlsObjective::eval without random
	// effects: the log posterior at β̂(θ), the conditional mode, plus
	// ½ log|X'WX + Λ| with W the observed information; audit A5a-F3). It
	// used to be the joint mode of (β, θ), which put NB θ and beta φ too
	// high (owls data: θ 0.7374 for an exact 0.7302, SD 0.053). Its
	// curvature there gives the posterior SD of θ, and the same function the
	// log marginal likelihood.
	const intptr_t d = n_disp;
	const bool is_student = (fam.name == "student");
	PirlsObjective obj_theta{fam, Xm, ym, lay, n, p, beta_hat, saved_n_chol, priors, coef_names, off_ptr, {}};
	std::optional<Box> nu_box_theta;
	if (is_student) nu_box_theta = student_nu_box(d, saved_n_chol + 1);
	Eigen::MatrixXd H_theta = compute_fd_hessian(obj_theta, saved_theta, 1e-4,
	                                             nu_box_theta ? &*nu_box_theta : nullptr);
	Eigen::LDLT<Eigen::MatrixXd> ldlt_theta(H_theta);
	if (ldlt_theta.info() != Eigen::Success || !ldlt_theta.isPositive())
	{
		// Hessian not PD — leave model.posterior_mean empty so the
		// downstream bayesian_summaries fallback runs. WAIC will then
		// have the documented dispersion-fixed bug for this fit, but
		// at least β posterior is still reported.
		return;
	}
	const Eigen::MatrixXd Sigma_theta = ldlt_theta.solve(Eigen::MatrixXd::Identity(d, d));
	if (!Sigma_theta.allFinite()) return;

	// ── 2. β given θ, and how its mode moves with θ ───────────────
	// p(β | θ, y) ≈ N(β̂(θ), S_β(θ)⁻¹), S_β = X'WX + Λ with the weights of
	// the Laplace term above (beta_schur_log_det without random effects),
	// and β̂(θ) ≈ β̂(θ*) + B (θ − θ*), B by central differences of the
	// conditional mode. With θ ~ N(θ*, Σ_θ) the pair (β, θ) is then normal
	// with Cov(θ) = Σ_θ, Cov(β, θ) = B Σ_θ and Cov(β) = S_β⁻¹ + B Σ_θ B'
	// (the law of total variance): the summaries, the post hoc functions
	// and the draws of WAIC and LOO below use it.
	auto family_at = [&](const Eigen::VectorXd &th) {
		if (fam.name == "negbin") return Family::negbin(std::exp(th[saved_n_chol]));
		if (fam.name == "beta") return Family::beta(std::exp(th[saved_n_chol]));
		if (is_student)
			return Family::student(std::exp(th[saved_n_chol]),
			                       std::clamp(std::exp(th[saved_n_chol + 1]), NU_MIN, NU_MAX));
		return fam;
	};
	const std::vector<Eigen::MatrixXd> no_D;
	const std::vector<double> no_log_det;
	auto mode_at = [&](const Eigen::VectorXd &th) {
		return solve_pirls(no_D, no_log_det, family_at(th), Xm, ym, lay, n, p, beta_hat,
		                   Eigen::VectorXd(), priors, coef_names, off_ptr);
	};
	const ProfiledResult at_mode = mode_at(saved_theta);
	if (!(at_mode.laplace_nll < 1e9) || at_mode.mu.size() != n || at_mode.laplace_w.size() != n) return;
	Eigen::MatrixXd S_beta;
	{
		const Eigen::MatrixXd Lambda = (priors && coef_names)
		    ? resolve_fixed_prior(*priors, *coef_names, p).precision() : Eigen::MatrixXd::Zero(p, p);
		Eigen::VectorXd w = at_mode.laplace_w, w_fb = at_mode.working_w;
		if (is_student)
		{
			const double sg = std::exp(saved_theta[saved_n_chol]);
			const double nu = std::clamp(std::exp(saved_theta[saved_n_chol + 1]), NU_MIN, NU_MAX);
			for (intptr_t i = 0; i < n; i++)
			{
				const double r = ym[i] - at_mode.mu[i], den = nu * sg * sg + r * r;
				w_fb[i] = (nu + 1.0) / den;
				w[i] = (nu + 1.0) * (nu * sg * sg - r * r) / (den * den);
			}
		}
		// The weights of joint_beta_laplace_term: observed information if
		// S_β is positive definite with it, else the working weights.
		const std::vector<Eigen::MatrixXd> none;
		if (!beta_schur_log_det(w, Xm, none, lay, n, p, Lambda)) w = w_fb;
		S_beta = Lambda;
		S_beta.noalias() += Xm.transpose() * w.asDiagonal() * Xm;
	}
	Eigen::LLT<Eigen::MatrixXd> llt_beta(S_beta);
	if (llt_beta.info() != Eigen::Success) return;
	const Eigen::MatrixXd V_cond = llt_beta.solve(Eigen::MatrixXd::Identity(p, p));

	Eigen::MatrixXd B(p, d);
	for (intptr_t k = 0; k < d; k++)
	{
		const double h = 1e-3;
		Eigen::VectorXd tp = saved_theta, tm = saved_theta;
		tp[k] += h;
		tm[k] -= h;
		if (nu_box_theta)
		{
			tp[k] = std::min(tp[k], nu_box_theta->hi[k]);
			tm[k] = std::max(tm[k], nu_box_theta->lo[k]);
		}
		const ProfiledResult rp = mode_at(tp), rm = mode_at(tm);
		if (!(rp.laplace_nll < 1e9) || !(rm.laplace_nll < 1e9) || !(tp[k] > tm[k])) return;
		B.col(k) = (rp.beta - rm.beta) / (tp[k] - tm[k]);
	}

	// The joint covariance of φ = [β, log dispersion(s)] around
	// φ̂ = [β̂(θ*), θ*].
	intptr_t D = p + n_disp;
	Eigen::VectorXd phi_hat(D);
	for (intptr_t j = 0; j < p; j++) phi_hat[j] = at_mode.beta[j];
	for (intptr_t k = 0; k < n_disp; k++) phi_hat[p + k] = saved_theta[k];
	Eigen::MatrixXd Sigma(D, D);
	Sigma.bottomRightCorner(d, d) = Sigma_theta;
	Sigma.topRightCorner(p, d) = B * Sigma_theta;
	Sigma.bottomLeftCorner(d, p) = Sigma.topRightCorner(p, d).transpose();
	Sigma.topLeftCorner(p, p) = V_cond + B * Sigma_theta * B.transpose();
	if (!Sigma.allFinite()) return;

	// ── 3. β posterior covariance (marginal over dispersion) ──────
	// Replaces the Henderson conditional vcov(β | dispersion).
	Eigen::MatrixXd vcov_beta = Sigma.topLeftCorner(p, p);
	bool ok_vcov = vcov_beta.allFinite();
	for (intptr_t j = 0; ok_vcov && j < p; j++)
		if (vcov_beta(j, j) <= 0) ok_vcov = false;
	// The table below describes N(β̂, vcov) when vcov is this covariance
	// (audit A7-F9); otherwise the post hoc functions say they approximate.
	model.posterior = PosteriorForm();
	if (ok_vcov) model.posterior.kind = "gaussian";
	if (ok_vcov)
	{
		for (intptr_t i = 0; i < p; i++)
			for (intptr_t j = 0; j < p; j++)
				model.vcov(i, j) = vcov_beta(i, j);
	}

	// ── 4. β posterior summaries ────────────────────────────────
	boost::math::normal_distribution<double> normal;
	double z_975 = boost::math::quantile(normal, 0.975);

	model.posterior_mean   = Array<double>(p, 0.0);
	model.posterior_mode   = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd     = Array<double>(p, 0.0);
	model.ci_lower         = Array<double>(p, 0.0);
	model.ci_upper         = Array<double>(p, 0.0);
	model.pd               = Array<double>(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		double mean = phi_hat[j];                                         // β̂(θ*)
		double sd   = std::sqrt(std::max(vcov_beta(j, j), 0.0));
		model.posterior_mean[j]   = mean;
		model.posterior_mode[j]   = mean;                              // Gaussian: mode = mean
		model.posterior_median[j] = mean;                              // Gaussian: median = mean
		model.posterior_sd[j]     = sd;
		model.ci_lower[j]         = mean - z_975 * sd;
		model.ci_upper[j]         = mean + z_975 * sd;
		model.pd[j]               = (sd > 0)
		                                  ? boost::math::cdf(normal, std::abs(mean) / sd)
		                                  : 1.0;
	}

	// Update se / stat / p for compatibility with older display code.
	for (intptr_t j = 0; j < p; j++)
	{
		model.se[j]   = model.posterior_sd[j];
		model.stat[j] = (model.se[j] > 0)
		                      ? model.beta[j] / model.se[j]
		                      : 0.0;
		model.p[j]    = std::numeric_limits<double>::quiet_NaN();
	}

	// ── 5. Dispersion posterior summaries (lognormal approximation) ──
	//
	// Each dispersion parameter is parameterised on the log scale and is
	// approximately Gaussian under the joint Laplace approximation, so it
	// is exactly lognormal in linear space. write_lognormal_hyper handles
	// the back-transform, the CI, and (for ν) the support clamp; see its
	// header for the full derivation.

	intptr_t n_hyper = n_disp;
	model.hyper_names           = Array<String>(n_hyper, String());
	model.hyper_posterior_mean  = Array<double>(n_hyper, 0.0);
	model.hyper_posterior_sd    = Array<double>(n_hyper, 0.0);
	model.hyper_ci_lower        = Array<double>(n_hyper, 0.0);
	model.hyper_ci_upper        = Array<double>(n_hyper, 0.0);

	if (fam.name == "negbin")
	{
		double log_th  = saved_theta[0];
		double log_sd  = std::sqrt(std::max(Sigma(p, p), 0.0));
		write_lognormal_hyper(model, 0, String("theta(NB)"),
		                       log_th, log_sd, z_975, 1e-10);
	}
	else if (fam.name == "beta")
	{
		double log_phi = saved_theta[0];
		double log_sd  = std::sqrt(std::max(Sigma(p, p), 0.0));
		write_lognormal_hyper(model, 0, String("phi(beta)"),
		                       log_phi, log_sd, z_975, 1e-10);
	}
	else if (fam.name == "student")
	{
		// σ ∈ (0, ∞)
		{
			double log_sigma = saved_theta[0];
			double log_sd    = std::sqrt(std::max(Sigma(p, p), 0.0));
			write_lognormal_hyper(model, 0, String("sigma(student)"),
			                       log_sigma, log_sd, z_975, 1e-10);
		}
		// ν ∈ [NU_MIN, NU_MAX] (the same clamp solve_pirls / LaplaceJointObjective use).
		// log ν stays right-skewed on near-Gaussian data, so integrate the
		// slice numerically (see write_slice_hyper); lognormal as fallback.
		if (!write_slice_hyper(model, 1, String("nu(student)"), obj_theta,
		                       saved_theta, Sigma_theta, saved_n_chol + 1, NU_MIN, NU_MAX))
		{
			double log_nu = saved_theta[1];
			double log_sd = std::sqrt(std::max(Sigma(p + 1, p + 1), 0.0));
			write_lognormal_hyper(model, 1, String("nu(student)"),
			                       log_nu, log_sd, z_975, NU_MIN, NU_MAX);
		}
	}

	// ── 6. Laplace log marginal likelihood ─────────────────────
	// The Laplace approximation in θ of p(y, θ) with β integrated out
	// (the objective of θ*, which has the normalising constants of the
	// priors): the nested form of the Laplace approximation in (β, θ).
	{
		static const double log_2pi = std::log(2.0 * M_PI);
		double nlp = obj_theta.eval(saved_theta);                         // −log p(y, θ*), β integrated out
		double log_det_H = 0;
		Eigen::VectorXd diag_D = ldlt_theta.vectorD();
		for (intptr_t j = 0; j < d; j++)
			log_det_H += std::log(std::max(diag_D[j], 1e-30));
		model.log_marginal = -nlp + 0.5 * d * log_2pi - 0.5 * log_det_H;
	}

	// ── 7. WAIC and LOO via joint posterior sampling ──────────
	//
	// The actual bug fix: previous behaviour drew β only from
	// N(β̂, vcov_β), holding dispersion fixed across S draws — so
	// p_waic counted only β uncertainty (~p_waic ≈ p) and missed the
	// 1–2 extra dispersion parameters. Now we draw [β, log disp]
	// jointly and pass per-draw disp to pointwise_loglik(family, disp[]).
	constexpr int S = 1000;
	constexpr unsigned int SEED = 12345;

	Eigen::LLT<Eigen::MatrixXd> chol_post(Sigma);
	if (chol_post.info() != Eigen::Success) return;

	std::function<double(double)> linkinv_fn;
	if (fam.name == "beta") {
		linkinv_fn = [](double eta) { return 1.0 / (1.0 + std::exp(-eta)); };
	} else if (fam.name == "negbin") {
		linkinv_fn = [](double eta) { return std::exp(std::clamp(eta, -30.0, 30.0)); };
	} else {
		// Student: identity link
		linkinv_fn = [](double eta) { return eta; };
	}

	std::vector<double> loglik_matrix(static_cast<size_t>(n) * S);
	std::mt19937 rng(SEED);
	std::normal_distribution<double> std_normal(0.0, 1.0);

	for (int s = 0; s < S; s++)
	{
		// Draw φ^(s) ~ N(φ̂, Σ).
		Eigen::VectorXd z(D);
		for (intptr_t j = 0; j < D; j++) z[j] = std_normal(rng);
		Eigen::VectorXd phi_s = phi_hat + chol_post.matrixL() * z;

		Eigen::VectorXd beta_s = phi_s.head(p);

		double disp[2] = {0.0, 0.0};
		if (fam.name == "negbin" || fam.name == "beta")
		{
			disp[0] = std::max(std::exp(phi_s[p]), 1e-10);
		}
		else if (fam.name == "student")
		{
			disp[0] = std::max(std::exp(phi_s[p]),     1e-10);             // σ
			disp[1] = std::clamp(std::exp(phi_s[p + 1]), NU_MIN, NU_MAX);      // ν
		}

		Eigen::VectorXd eta = Xm * beta_s;
		if (off_ptr) eta += *off_ptr;

		for (intptr_t i = 0; i < n; i++)
		{
			double mu_i = linkinv_fn(eta[i]);
			loglik_matrix[static_cast<size_t>(i) * S + s] =
				pointwise_loglik(ym[i], mu_i, fam.name, disp);
		}
	}

	compute_waic_from_loglik(model, loglik_matrix, n, S);
	compute_loo_from_loglik(model, loglik_matrix, n, S);
}


// =====================================================================
// Satterthwaite degrees of freedom (Gaussian mixed models)
// =====================================================================
//
// (Audit A3a-F4.) The Wald statistic of a contrast lᵀβ of a Gaussian mixed
// model is referred to a t distribution whose degrees of freedom are those
// of Satterthwaite's approximation, adapted from lmerTest's as_lmerModLT
// (lmerTest 3.1-3, by Alexandra Kuznetsova, Per Bruun Brockhoff and Rune
// Haubo Bojesen Christensen; GNU GPL version 2 or later; see the header;
// method: Kuznetsova, Brockhoff & Christensen 2017, J. Stat. Softw. 82(13),
// sec. 3):
//
//     df = 2 (lᵀ C l)² / (gᵀ A g),   g_k = lᵀ (∂C/∂ϑ_k) l,
//
// where ϑ are the variance parameters, C(ϑ) = (Xᵀ V(ϑ)⁻¹ X)⁻¹ is the
// covariance of β̂ as a function of them, and A = 2 H⁻¹ the asymptotic
// covariance of ϑ̂, H the Hessian of the deviance (−2 ℓ, or −2 ℓ_R under
// REML) in ϑ. Here H is that of the NLL (half the deviance), so A = H⁻¹.
//
// Coordinates. At an interior maximum the df does not depend on the
// parameterisation of ϑ. lmerTest uses lme4's (θ, σ): θ the entries of the
// lower Cholesky factor of D_g / σ², on the user's columns of Z. Here the
// same form is used, but on the columns the fit works on (centred and scaled
// inside a term with an intercept, see re_T), so that the coordinates do not
// depend on the units or the zero of a slope predictor and the finite
// differences are equally accurate in every unit:
//
//     ϑ = ( L̃_g(r, c) / σ  for every group g and r ≥ c,   σ / σ̂ ).
//
// The map from these to lme4's θ is linear for terms without a centred
// intercept, and linear to first order otherwise wherever the Cholesky
// factor is a smooth function of D (in particular at the boundary of a zero
// variance or a correlation of ±1 in the last row), so that the result is
// lmerTest's there too.
//
// Boundary (singular) fits. In lmerTest's coordinates a diagonal entry of θ
// that is zero (a zero variance, or a correlation of ±1 in that row) is a
// direction in which the deviance and C are even functions: C does not
// change to first order and the direction drops out of gᵀAg. The fit here
// stops on the bound of its optimiser box instead, a correlation of
// 1 − 3e-8 or an SD of e⁻²⁰ times its start, where that diagonal is small
// but not zero (2.4e-4 of the row for |ω| = 9). For the derivatives, such a
// diagonal (below 1e-3 of the norm of its row, the threshold of the
// singular-fit check) is set to zero, and a row whose effect is below 1e-4
// of the residual SD to zeros: the point is then exactly on the boundary,
// as lmerTest's is, and the estimates move by less than the fit's own
// tolerance.
//
// A Hessian that is not positive definite. lmerTest's implementation
// (as_lmerModLT) inverts H through its eigen-decomposition, keeping the
// eigenvalues above 1e-8 (a Moore–Penrose inverse), and warns about the
// eigenvalues it drops (below −1e-8: "Model failed to converge"; within
// ±1e-8: "may not have converged"). The same is done here, in these
// (well-scaled) coordinates, and the warning is put in the model's
// `warning`.
//
// Derivatives: central differences with Richardson extrapolation over two
// step sizes (relative steps of 1e-2 and 5e-3 of each coordinate's scale) on
// the exact Gaussian objective (solve_gaussian_lambda), which is a smooth
// function computed in closed form: the truncation error is O(h⁴), about
// 1e-8 relative, far below the 0.5 % to which the result is checked against
// lmerTest (numDeriv's Richardson extrapolation, four step sizes).
// The coordinates ϑ of satterthwaite_setup (see above), shared with the
// Satterthwaite df of conditional predictions (audit A7-F6), whose
// derivatives must be taken in the coordinates of the stored asymptotic
// covariance: ϑ = (L̃_g(r, c)/σ for every group g and r ≥ c, σ/σ̂), L̃_g the
// lower Cholesky factor of the covariance of the working columns. x0 is the
// estimate with its boundary entries put on the boundary, scale the natural
// scale of each coordinate for the finite differences.
struct SattCoords
{
	intptr_t G = 0, k = 1;
	std::vector<intptr_t> q;
	double sigma_hat = 0;
	Eigen::VectorXd x0, scale;

	SattCoords(const std::vector<Eigen::MatrixXd> &L_hat, double sigma_hat_, const std::vector<intptr_t> &q_)
		: G((intptr_t) q_.size()), q(q_), sigma_hat(sigma_hat_)
	{
		std::vector<Eigen::MatrixXd> L0 = L_hat;
		k = 1;
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t qg = q[g];
			k += qg * (qg + 1) / 2;
			for (intptr_t r = 0; r < qg; r++)
			{
				const double row = L0[g].row(r).head(r + 1).norm();
				if (!(row >= 1e-4 * sigma_hat))
					L0[g].row(r).head(r + 1).setZero();
				else if (std::abs(L0[g](r, r)) < 1e-3 * row)
					L0[g](r, r) = 0.0;
			}
		}
		x0.resize(k);
		scale.resize(k);
		intptr_t pos = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t qg = q[g];
			for (intptr_t r = 0; r < qg; r++)
			{
				const double row = L0[g].row(r).head(r + 1).norm() / sigma_hat;
				for (intptr_t c = 0; c <= r; c++, pos++)
				{
					x0[pos] = L0[g](r, c) / sigma_hat;
					// The natural scale of an entry is the SD of its row (in
					// units of σ); a row at zero gets that of the other rows
					// of its term, or 1.
					scale[pos] = row;
				}
			}
		}
		// Rows at zero: the largest row of the same term, or 1.
		pos = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t qg = q[g], m = qg * (qg + 1) / 2;
			const double big = scale.segment(pos, m).maxCoeff();
			for (intptr_t i = pos; i < pos + m; i++)
				if (!(scale[i] > 1e-3 * big)) scale[i] = (big > 0) ? big : 1.0;
			pos += m;
		}
		x0[k - 1] = 1.0;
		scale[k - 1] = 1.0;
	}

	void unpack(const Eigen::VectorXd &x, std::vector<Eigen::MatrixXd> &L, double &sig) const
	{
		sig = sigma_hat * x[k - 1];
		L.resize(G);
		intptr_t pos = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t qg = q[g];
			L[g] = Eigen::MatrixXd::Zero(qg, qg);
			for (intptr_t r = 0; r < qg; r++)
				for (intptr_t c = 0; c <= r; c++) L[g](r, c) = x[pos++] * sig;
		}
	}
};

struct SatterthwaiteSetup
{
	bool ok = false;
	Eigen::MatrixXd A;                    // k × k: asymptotic covariance of ϑ̂
	std::vector<Eigen::MatrixXd> jac;     // k matrices p × p: ∂C/∂ϑ_k
	intptr_t n_negative = 0;              // eigenvalues of H below −tol
	intptr_t n_zero = 0;                  // eigenvalues of H within ±tol
	String warning;
};

// Adapted from as_lmerModLT, devfun_vp and get_covbeta of lmerTest 3.1-3
// (Kuznetsova, Brockhoff & Christensen; GNU GPL version 2 or later; see the
// header and the section comment above).
static SatterthwaiteSetup satterthwaite_setup(const std::vector<Eigen::MatrixXd> &L_hat, double sigma2_hat,
                                              const Eigen::Map<Matrix<double>> &Xm,
                                              const Eigen::Map<ColVector<double>> &ym,
                                              const GroupLayout &lay, intptr_t n, intptr_t p,
                                              const Eigen::VectorXd *off_ptr, bool reml)
{
	SatterthwaiteSetup out;
	const intptr_t G = lay.G;
	const double sigma_hat = std::sqrt(sigma2_hat);
	if (!(std::isfinite(sigma_hat) && sigma_hat > 0)) return out;

	// The point ϑ̂, with boundary entries put on the boundary (see above), and
	// the scale of each coordinate.
	SattCoords co(L_hat, sigma_hat, lay.q);
	const intptr_t k = co.k;
	const Eigen::VectorXd &x0 = co.x0, &scale = co.scale;
	auto unpack = [&](const Eigen::VectorXd &x, std::vector<Eigen::MatrixXd> &L, double &sig) { co.unpack(x, L, sig); };
	// The NLL (half the deviance) at x, and C(x) if asked for.
	GaussianSystem sys(Xm, ym, lay, n, p, off_ptr, true);
	auto nll = [&](const Eigen::VectorXd &x, Eigen::MatrixXd *C = nullptr) -> double {
		std::vector<Eigen::MatrixXd> L;
		double sig;
		unpack(x, L, sig);
		if (!(sig > 0)) return std::numeric_limits<double>::quiet_NaN();
		return sys.solve(L, sig * sig, nullptr, nullptr, reml, C).laplace_nll;
	};

	// Richardson extrapolation of central differences over steps h and h/2:
	// D = (4 D(h/2) − D(h)) / 3.
	constexpr double REL_STEP = 1e-2;
	const double f0 = nll(x0);
	if (!std::isfinite(f0)) return out;

	Eigen::MatrixXd H = Eigen::MatrixXd::Zero(k, k);
	std::vector<Eigen::MatrixXd> J(k, Eigen::MatrixXd::Zero(p, p));
	for (int level = 0; level < 2; level++)
	{
		const double w = (level == 0) ? -1.0 / 3.0 : 4.0 / 3.0;
		const double fac = (level == 0) ? 1.0 : 0.5;
		Eigen::VectorXd h = REL_STEP * fac * scale;
		std::vector<double> fp(k), fm(k);
		for (intptr_t a = 0; a < k; a++)
		{
			Eigen::VectorXd xp = x0, xm = x0;
			xp[a] += h[a];
			xm[a] -= h[a];
			Eigen::MatrixXd Cp, Cm;
			fp[a] = nll(xp, &Cp);
			fm[a] = nll(xm, &Cm);
			H(a, a) += w * (fp[a] - 2.0 * f0 + fm[a]) / (h[a] * h[a]);
			J[a] += w * (Cp - Cm) / (2.0 * h[a]);
		}
		for (intptr_t a = 0; a < k; a++)
		{
			for (intptr_t b = a + 1; b < k; b++)
			{
				Eigen::VectorXd xpp = x0, xpm = x0, xmp = x0, xmm = x0;
				xpp[a] += h[a]; xpp[b] += h[b];
				xpm[a] += h[a]; xpm[b] -= h[b];
				xmp[a] -= h[a]; xmp[b] += h[b];
				xmm[a] -= h[a]; xmm[b] -= h[b];
				const double v = (nll(xpp) - nll(xpm) - nll(xmp) + nll(xmm)) / (4.0 * h[a] * h[b]);
				H(a, b) += w * v;
			}
		}
	}
	for (intptr_t a = 0; a < k; a++)
		for (intptr_t b = a + 1; b < k; b++) H(b, a) = H(a, b);
	if (!H.allFinite()) return out;
	for (auto &M : J)
	{
		if (!M.allFinite()) return out;
		M = 0.5 * (M + M.transpose());
	}

	// A = H⁻¹ through the eigenvalues above the tolerance, as lmerTest does
	// (its cut is 1e-8 on its deviance Hessian; here H is half a deviance
	// Hessian, in coordinates of the same order of magnitude: σ/σ̂ and SDs in
	// units of σ on columns of unit RMS).
	constexpr double TOL = 0.5e-8;
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
	if (eig.info() != Eigen::Success) return out;
	const Eigen::VectorXd ev = eig.eigenvalues();
	Eigen::MatrixXd Ainv = Eigen::MatrixXd::Zero(k, k);
	for (intptr_t a = 0; a < k; a++)
	{
		if (ev[a] > TOL)
			Ainv += eig.eigenvectors().col(a) * eig.eigenvectors().col(a).transpose() / ev[a];
		else if (ev[a] < -TOL)
			out.n_negative++;
		else
			out.n_zero++;
	}

	out.A = Ainv;
	out.jac = std::move(J);
	out.ok = true;
	if (out.n_negative > 0 || out.n_zero > 0)
	{
		String parts;
		if (out.n_negative > 0)
			parts = String::format("%d negative", (int) out.n_negative);
		if (out.n_zero > 0)
		{
			if (!parts.empty()) parts.append(String(" and "));
			parts.append(String::format("%d near-zero", (int) out.n_zero));
		}
		out.warning = String::format(
			"The Hessian of the %s in the variance parameters has %s eigenvalue(s): as lmerTest does, the "
			"Satterthwaite degrees of freedom were computed with its generalized inverse, which ignores the "
			"uncertainty of the variance parameters in those directions; the degrees of freedom and p-values "
			"may be too large.", reml ? "REML criterion" : "log-likelihood", parts.data());
	}
	return out;
}


} // anonymous namespace


// =====================================================================
// Public entry point
// =====================================================================

Model mixed_model(const Array<double> &y, const Array<double> &X,
                  const std::vector<GroupingInfo> &groups, const Family &fam,
                  FittingCallback progress,
                  const PriorSpec *priors,
                  const Array<String> *coef_names,
                  int max_iter,
                  const Array<double> &offset,
                  const InitOverrides *init_overrides,
                  Method method)
{

	if (y.ndim() != 1) {
		throw error("y must be a one-dimensional array");
	}
	if (X.ndim() != 2) {
		throw error("X must be a two-dimensional array");
	}
	if (X.nrow() != y.size()) {
		throw error("Inconsistent number of observations in y and X");
	}
	intptr_t n = y.size();
	intptr_t p = X.ncol();
	bool is_gaussian = (fam.name == "gaussian");

	// REML is only meaningful for Gaussian linear mixed models.
	// For all other paths (GLMMs, fixed-effects-only GLMs, etc.), coerce
	// to ML — a fit_warning is attached at the end of fitting so the user
	// knows their request was not honoured.
	bool reml_requested = (method == Method::REML);
	bool reml_active = reml_requested && is_gaussian && (!groups.empty()) && (priors == nullptr);
	if (reml_requested && !reml_active) {
		// Caller asked for REML but the path doesn't support it. We'll
		// proceed with ML and surface a warning at the end (set below
		// after model is built so it doesn't get overwritten).
		method = Method::ML;
	}

	// Map offset vector (nullable pointer for internal use).
	std::unique_ptr<Eigen::VectorXd> off_storage;
	const Eigen::VectorXd *off_ptr = nullptr;
	if (!offset.empty()) {
		off_storage = std::make_unique<Eigen::VectorXd>(
			Eigen::Map<const Eigen::VectorXd>(offset.data(), n));
		off_ptr = off_storage.get();
	}

	// Gaussian and standard GLMs (binomial, Poisson) without random effects
	// should be fitted via lm()/glm(); only families with a dispersion
	// parameter (NB, beta) are accepted with empty groups so that the
	// Laplace engine provides a unified optimization path.
	if (groups.empty() && !fam.has_dispersion_param()) {
		throw error("At least one grouping factor is required for family '%'", fam.name);
	}

	for (auto &g : groups)
	{
		if (g.nlevels < 2) {
			throw error("Grouping factor '%' must have at least 2 levels", g.name);
		}
		if (static_cast<intptr_t>(g.indices.size()) != n) {
			throw error("Group index vector length for '%' does not match number of observations", g.name);
		}
	}

	if (n <= p) {
		throw error("Not enough observations to fit model (% obs, % parameters)", n, p);
	}

	auto lay = GroupLayout::build(groups);
	intptr_t G = lay.G;

	// ── Gaussian: a response without residual variation ────────────
	//
	// (Audit A3a-F7.) If the response is constant, or reproduced exactly
	// within every level of a grouping factor by that factor's random-effect
	// terms (constant within the levels, for a random intercept), while some
	// level has more observations than terms, the residual variance is zero:
	// the likelihood increases without bound as σ → 0 and has no maximum.
	// The fit used to return a model of NaN, or nonsense reported as
	// converged; it is an error that names the cause. (A response that is an
	// exact function of the fixed effects and of the random effects of
	// several factors together is not detected here: the fit then loses the
	// digits of the fixed effects, which is detected after it, see below.)
	if (is_gaussian && n > 0)
	{
		Eigen::VectorXd yr = Eigen::Map<const Eigen::VectorXd>(y.data(), n);
		if (!offset.empty()) yr -= Eigen::Map<const Eigen::VectorXd>(offset.data(), n);
		const double scale = yr.squaredNorm();
		const double tol = 1e-24 * scale;
		const double ybar = yr.mean();
		if ((yr.array() - ybar).square().sum() <= tol)
		{
			throw error("The residual variance is zero: the response % constant, so the likelihood has no "
			            "maximum (it increases without bound as the residual standard deviation goes to zero).",
			            offset.empty() ? "is" : "minus the offset is");
		}
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g], J_g = lay.J[g];
			const auto &idx = *lay.group_indices[g];
			std::vector<std::vector<intptr_t>> rows((size_t) J_g);
			for (intptr_t i = 0; i < n; i++) rows[(size_t) idx[i]].push_back(i);
			double rss = 0.0;
			intptr_t df = 0;
			for (intptr_t j = 0; j < J_g && rss <= tol; j++)
			{
				const intptr_t m = (intptr_t) rows[(size_t) j].size();
				if (m == 0) continue;
				Eigen::MatrixXd Zj(m, q);
				Eigen::VectorXd yj(m);
				for (intptr_t a = 0; a < m; a++)
				{
					const intptr_t i = rows[(size_t) j][(size_t) a];
					for (intptr_t c = 0; c < q; c++) Zj(a, c) = lay.Z(g, i, c);
					yj[a] = yr[i];
				}
				Eigen::ColPivHouseholderQR<Eigen::MatrixXd> qr(Zj);
				qr.setThreshold(1e-10);
				const Eigen::VectorXd b = qr.solve(yj);
				rss += (yj - Zj * b).squaredNorm();
				df += m - qr.rank();
			}
			if (df > 0 && rss <= tol)
			{
				if (q == 1 && groups[g].term_names.size() == 1 && groups[g].term_names[0] == "Intercept")
					throw error("The residual variance is zero: the response is constant within the levels of '%', "
					            "so the likelihood has no maximum (it increases without bound as the residual standard "
					            "deviation goes to zero).", groups[g].name);
				throw error("The residual variance is zero: within each level of '%', the response is an exact "
				            "linear function of the terms of its random effects, so the likelihood has no maximum (it "
				            "increases without bound as the residual standard deviation goes to zero).",
				            groups[g].name);
			}
		}
	}

	// ── Random-effect columns as the fit sees them ─────────────────
	//
	// (Audit A3a-F1, A3b-F1.) A random term with an intercept and a slope
	// for x has an unstructured covariance, so measuring x as c + s·x gives
	// the same model; but the parameters in which it is fitted are not the
	// same. The scale s is a translation of the log SDs, which the
	// optimiser's coordinates absorb (OuterFrame). The shift c is not: the
	// random intercept is the effect at x = 0, and when 0 is far from the
	// data (F2 in Hz, a duration of 1000 + 0.01 x), it is almost a multiple
	// of the slope, the correlation of the two is ±(1 − 1e-10), and the
	// covariance matrix is numerically singular: the fit stopped tens of
	// units below the maximum.
	//
	// Frequentist fits are therefore computed on transformed columns: in a
	// term with an intercept, every other column is centred and divided by
	// its SD; in a term without one, every column is divided by its root
	// mean square. With z̃ = z T, i.e. u = T ũ for the effects of a level,
	// T upper triangular, this is an exact reparameterisation of the random
	// effects of each term: the likelihood, its Laplace approximation, β̂ and
	// the covariance of β̂ are unchanged, and the covariance matrix and the
	// conditional modes are carried back, D = T D̃ Tᵀ and u = T ũ, before
	// they are reported. Bayesian fits are not transformed: their priors are
	// stated on the covariance parameters of the user's columns, and only the
	// pure rescaling of the optimiser's coordinates, which leaves the
	// posterior unchanged, applies to them.
	std::vector<Eigen::MatrixXd> re_T(G);       // u = T ũ, per group
	std::vector<bool> re_centred(G, false);     // the intercept was moved to the mean of the slopes
	std::vector<std::vector<double>> z_fit(G);  // transformed Z_design, row-major
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		re_T[g] = Eigen::MatrixXd::Identity(q, q);
		if (priors) continue;
		bool centred = false;
		working_columns(groups[g].Z_design, n, q, re_T[g], z_fit[g], centred);
		re_centred[g] = centred;
		lay.Z_data[g] = z_fit[g].data();
	}

	Eigen::Map<Matrix<double>> Xm(const_cast<double *>(X.data()), n, p);
	Eigen::Map<ColVector<double>> ym(const_cast<double *>(y.data()), n);

	// ── Starting values ─────────────────────────────────────────────
	//
	// Fixed effects β are initialized from a preliminary OLS/GLM fit.
	// Variance components are initialized via method-of-moments (ANOVA-based
	// variance decomposition) on the residuals of that fit, giving each
	// grouping factor its own starting variance rather than a single blanket
	// value.  This brings the optimizer much closer to the true optimum and
	// reduces sensitivity to the choice of starting point.
	//
	// For Gaussian models: ANOVA on OLS residuals.
	// For non-Gaussian:    ANOVA on working residuals (Pearson residuals
	//                      scaled by the link derivative, i.e. (y−μ)/V(μ)).

	Model fe;
	if (is_gaussian) {
		fe = lm(y, X, offset);
	} else if (fam.name == "negbin") {
		fe = glm(y, X, Family::poisson(), false, 200, offset);
	} else if (fam.name == "beta") {
		fe = glm(y, X, Family::binomial(), false, 200, offset);
	} else if (fam.name == "student") {
		fe = lm(y, X, offset);
	} else {
		fe = glm(y, X, fam, false, 200, offset);
	}

	intptr_t outer_dim = is_gaussian ? (p + G + 1) : (p + G);
	Eigen::VectorXd phi = Eigen::VectorXd::Zero(outer_dim);

	for (intptr_t i = 0; i < p; i++) {
		phi[i] = fe.beta[i];
	}

	// Scale of every random-effect column (see OuterFrame) and the floor of
	// a starting variance: on the link scale for non-Gaussian families, a
	// fraction of the residual variance for Gaussian ones (an absolute
	// floor of 1e-4 made the start depend on the unit of the response).
	const std::vector<std::vector<double>> z_rms = z_column_rms(lay);
	double start_var_floor = 1e-4;

	// Student t: the scale of the response, 1.4826 times the MAD of the OLS
	// residuals (their root mean square if more than half of them are
	// equal). The model is one of location and scale, like the Gaussian
	// one: β, the SDs of the random effects and σ are in the units of the
	// response, and a response multiplied by c gives the same fit with
	// these multiplied by c. The starting values, their floors and the
	// optimiser's coordinates (apply_response_scale) are therefore taken
	// relative to this scale, so that the whole fit is the same in every
	// unit of the response (audit A7-F8, follow-up). It used to start from
	// absolute floors (σ ≥ 0.01, a variance ≥ 0.01) and to optimise β and
	// log σ in the units of the response: with a response in kHz the fit
	// stopped 2e-4 below the maximum, and with one in mHz 0.2 below it.
	double student_scale = 1.0;
	if (fam.name == "student")
	{
		std::vector<double> r(n);
		for (intptr_t i = 0; i < n; i++) r[i] = fe.residuals[i];
		double s = 0.0;
		if (n > 0)
		{
			std::nth_element(r.begin(), r.begin() + n / 2, r.end());
			const double med = r[n / 2];
			for (auto &v : r) v = std::abs(v - med);
			std::nth_element(r.begin(), r.begin() + n / 2, r.end());
			s = 1.4826 * r[n / 2];
		}
		if (!(std::isfinite(s) && s > 0.0))
		{
			double ss = 0.0;
			for (intptr_t i = 0; i < n; i++) ss += fe.residuals[i] * fe.residuals[i];
			s = std::sqrt(ss / std::max<intptr_t>(n, 1));
		}
		if (std::isfinite(s) && s > 0.0) student_scale = s;
		start_var_floor = 1e-4 * student_scale * student_scale;
	}

	if (is_gaussian)
	{
		// OLS residuals → per-factor ANOVA variance decomposition.
		Eigen::VectorXd resid(n);
		for (intptr_t i = 0; i < n; i++) {
			resid[i] = fe.residuals[i];
		}
		double total_var = resid.squaredNorm() / std::max(n - p, (intptr_t)1);
		if (std::isfinite(total_var) && total_var > 0) start_var_floor = 1e-4 * total_var;

		double sum_sigma2_u = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			double s2 = anova_variance_component(resid, groups[g].indices,
			                                      groups[g].nlevels, n);
			// Floor at 1% of total variance to keep log(σ) finite and reasonable.
			s2 = std::max(s2, 0.01 * total_var);
			phi[p + g] = 0.5 * std::log(s2);   // log(σ_u_g)
			sum_sigma2_u += s2;
		}

		// Residual σ²: total − Σ σ²_u, floored at 10% of total.
		double sigma2_resid = std::max(total_var - sum_sigma2_u, 0.1 * total_var);
		phi[p + G] = 0.5 * std::log(sigma2_resid);
	}
	else
	{
		// Working residuals on the link scale: r_i = (y_i − μ̂_i) / V(μ̂_i).
		// For canonical links this equals the derivative of the deviance w.r.t. η,
		// giving residuals whose between-group variance approximates σ²_u on the
		// linear predictor scale.
		Eigen::VectorXd mu_fe(n);
		for (intptr_t i = 0; i < n; i++) {
			mu_fe[i] = fe.fitted[i];
		}
		Eigen::VectorXd V = fam.variance(mu_fe);

		Eigen::VectorXd wr(n);
		for (intptr_t i = 0; i < n; i++)
		{
			double v = std::max(V[i], 1e-8);
			wr[i] = (ym[i] - mu_fe[i]) / v;
		}

		for (intptr_t g = 0; g < G; g++)
		{
			double s2 = anova_variance_component(wr, groups[g].indices,
			                                      groups[g].nlevels, n);
			// Floor at a small positive value; no upper clamp — large random
			// effects (complete separation within groups) are common in logistic models.
			// Student t: in the units of the response (student_scale is 1
			// for the other families).
			s2 = std::max(s2, 0.01 * student_scale * student_scale);
			phi[p + g] = 0.5 * std::log(s2);
		}
	}

	// Starting (τ, ω) of every group: the leading term of a group starts at
	// the ANOVA variance of its grouping factor, every further term at a
	// tenth of it, the correlations at 0. Variances are those of the effect
	// of a column divided by its root mean square (see OuterFrame): the
	// start of a slope SD is then the same in every unit of its predictor.
	// (It used to be a tenth of the intercept variance in units of y per
	// unit of x: audit A3a-F1, A3b-F1.) For an intercept column the RMS is
	// 1 and the start is what it was.
	auto initial_chol = [&](double *theta_chol) {
		intptr_t chol_pos = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			intptr_t qg = lay.q[g];
			intptr_t np = n_chol_params(qg);
			for (intptr_t i = 0; i < np; i++) theta_chol[chol_pos + i] = 0.0;
			double s2_init = std::exp(2.0 * phi[p + g]);
			for (intptr_t t = 0; t < qg; t++) {
				double var_init = (t == 0) ? s2_init : s2_init * 0.1;
				theta_chol[chol_pos + t] = 0.5 * std::log(std::max(var_init, start_var_floor))
				                           - std::log(z_rms[g][t]);
			}
			chol_pos += np;
		}
	};
	Eigen::VectorXd chol_start(total_chol_params(lay));
	initial_chol(chol_start.data());

	// ── Outer optimisation ──────────────────────────────────────────
	//
	// Gaussian:     β is profiled out: the optimiser searches only over
	//               θ = (τ, ω of every group, log σ), dimension
	//               Σ q_g(q_g+1)/2 + 1 (σ is a parameter, not profiled out as
	//               in lme4; the maximum is the same). For each θ the joint
	//               mode (β̂, û) and the NLL come from one sparse solve
	//               (GaussianSystem: β eliminated through the Schur
	//               complement of the random-effects block, as lme4 does).
	//
	// Non-Gaussian: Phase 1 — over θ only, with β profiled out via PIRLS.
	//               Phase 2 — over (β, θ) jointly, with u profiled out via
	//               u-only IRLS.  Phase 2 is needed because the Laplace log-det
	//               depends on β through the working weights.  Student t runs
	//               Phase 2 too (see below; FitOptions.phase2_student).
	//
	// Every stage goes through run_checked (checked_optimize): Newton with a
	// finite-difference Hessian when the outer dimension is at most 2 (one
	// random intercept), L-BFGS with a finite-difference gradient otherwise
	// (Phase 2 always: β is in it), with the restart and boundary rules of
	// checked_optimize.

	Eigen::VectorXd beta_hat;
	Eigen::VectorXd sigma2_u(G);
	std::vector<Eigen::MatrixXd> D_inv_final;  // converged prior precision matrices (for SE computation)
	std::vector<double> log_det_Dg_final;       // converged log|D_g| values
	std::vector<Eigen::MatrixXd> D_final;       // converged D_g = L Lᵀ (not inverted back from D_inv_final)
	std::vector<Eigen::MatrixXd> L_final;       // and its Cholesky factor
	Eigen::MatrixXd vcov_gauss;                 // Var(β̂ | θ̂) of a Gaussian fit (solve_gaussian_lambda)
	double gauss_cancel = 0.0;                  // relative accuracy of X'V⁻¹X at the end (GaussianSystem)
	double sigma2 = 0;
	int niter = 0;
	bool converged = true;
	String nonconv_reason;  // why the fit is not converged (convergence rule, see checked_optimize)
	String optimizer_used;  // "newton" or "lbfgs" — records whichever optimizer
	                        // produced the final reported estimates (for non-Gaussian
	                        // models with Phase 2, this is the Phase 2 optimizer).
	Family fam_used = fam;  // mutable copy; updated with fitted θ_nb for negative binomial
	Eigen::VectorXd saved_theta;   // saved for INLA grid integration
	Eigen::VectorXd saved_beta_init; // saved for INLA grid integration (non-Gaussian)
	intptr_t saved_n_chol = 0;

	// Warm-start û for the FINAL reporting solve_u_given_beta call.
	//
	// PIRLS inside solve_u_given_beta uses pure Newton without step-
	// halving or trust-region.  Cold-starting from u=0 on binomial GLMMs
	// with strong random effects (e.g. schwa: many words at 0% or 100%
	// realization rate) can OVERSHOOT and converge to a non-mode point
	// with |û_j| ≈ 5–6 instead of the true mode's ≈1.5.  That inflates
	// prior_quad by ~13000 nats and collapses log|H_uu|, throwing the
	// *reported* logLik off by ~17000 nats while leaving β/θ unchanged
	// (Phase 2's optimizer warm-starts last_u between evals, so it stays
	// at the mode there — only the final report is wrong).
	//
	// We preserve Phase 2's converged û here so the final call resumes
	// from a near-mode warm-start instead of u=0.  Stays empty for
	// Gaussian (no PIRLS) and for paths that skip Phase 2.
	Eigen::VectorXd phase2_warm_u;
	// Bayesian non-Gaussian fits: the objective at θ̂ (Model::mode_objective).
	double saved_mode_objective = std::numeric_limits<double>::quiet_NaN();

	// Optimiser coordinates of the joint (β, θ) objective (non-Gaussian
	// families); set in the non-Gaussian branch.
	OuterFrame joint_frame;

	if (is_gaussian)
	{
		intptr_t n_chol = total_chol_params(lay);
		intptr_t outer_dim_gauss = n_chol + 1; // Cholesky params + log σ

		GaussianCholObjective gauss_obj{Xm, ym, lay, n, p, n_chol, priors, coef_names, off_ptr, reml_active};

		// ── Initialize (τ, ω) parameters from ANOVA variance estimates ──
		// New layout per group: [τ_0, ..., τ_{q-1}, ω_0, ..., ω_{q(q-1)/2-1}].
		// First q entries hold log σ_t (initialised from ANOVA s²_init,
		// with non-leading random-effect terms shrunk by 0.1 — same heuristic
		// as the previous log-Cholesky form). Remaining entries are 0,
		// which under stickbreaking corresponds to zero correlations
		// (tanh(0) = 0).
		Eigen::VectorXd theta(outer_dim_gauss);
		theta.setZero();
		theta.head(n_chol) = chol_start;
		theta[n_chol] = phi[p + G]; // log σ

		// Optimiser coordinates (see OuterFrame); log σ is left free.
		const OuterFrame frame = make_outer_frame(lay, z_rms, Eigen::VectorXd(), chol_start, 1);
		FramedObjective<GaussianCholObjective> framed_obj{gauss_obj, frame};

#if defined(PHON_INLA_BAYES_DIAG)
		// ── PHON_INLA_BAYES_DIAG: Bayesian mode-finding (pre) ────────
		//
		// The grid-integration dump (earlier in this translation unit)
		// only fires after `inla_grid_integrate_gaussian` is called with
		// a θ* that may already be NaN-poisoned. This block captures the
		// state on either side of `robust_optimize` so we can see whether
		// the optimizer entered with a finite initial θ and what state it
		// returned. The try/catch is diagnostic-only: in a non-DIAG build
		// the optimizer call is bare and exceptions propagate normally.
		auto diag_decode_and_dump_theta = [&](const char *label,
		                                       const Eigen::VectorXd &th,
		                                       bool eval_obj) {
			std::fprintf(stderr, "  %s θ =", label);
			for (intptr_t j = 0; j < outer_dim_gauss; j++)
				std::fprintf(stderr, " %+.4e", th[j]);
			std::fprintf(stderr, "\n    θ all-finite: %s\n",
			             th.allFinite() ? "yes" : "NO");
			if (th.allFinite())
			{
				intptr_t cp = 0;
				for (intptr_t g = 0; g < G; g++)
				{
					intptr_t qg = lay.q[g];
					Eigen::MatrixXd L = unpack_cholesky(th.data() + cp, qg);
					Eigen::MatrixXd D = cholesky_to_cov(L);
					std::fprintf(stderr, "    group %ld σ=[", (long)g);
					for (intptr_t t = 0; t < qg; t++) {
						double v = D(t, t);
						double sd = (v >= 0 && std::isfinite(v))
						          ? std::sqrt(v) : std::nan("");
						std::fprintf(stderr, "%s%.4f", t ? ", " : "", sd);
					}
					std::fprintf(stderr, "]");
					if (qg >= 2)
						std::fprintf(stderr, "  det(D)=%.3e",
						             D.determinant());
					std::fprintf(stderr, "\n");
					cp += n_chol_params(qg);
				}
				std::fprintf(stderr, "    σ_res = %.4f\n",
				             std::exp(th[n_chol]));
				if (eval_obj) {
					double fx = gauss_obj.eval(th);
					std::fprintf(stderr,
					             "    obj.eval(θ) = %+.6e%s\n",
					             fx, std::isfinite(fx) ? "" : "  [NON-FINITE]");
				}
			}
		};

		if (priors)
		{
			std::fprintf(stderr,
				"\n=== PHON_INLA_BAYES_DIAG: Bayesian Gaussian mode-finding ===\n");
			std::fprintf(stderr,
				"  outer_dim=%ld  n_chol=%ld  n=%ld  p=%ld  G=%ld  J_total=%ld\n"
				"  priors: %s  (per-coef overrides: %zu)\n",
				(long)outer_dim_gauss, (long)n_chol, (long)n, (long)p,
				(long)G, (long)lay.J_total,
				priors ? "yes" : "no",
				priors ? priors->coefficient_priors.size() : (size_t)0);

			// Arm the one-shot prior-lookup dump. The next call to
			// add_fixed_prior_to_henderson (triggered inside the
			// diag_eval_gaussian_breakdown below) will consume the flag
			// and print the full prior/coef lookup trace inline. Subsequent
			// calls during L-BFGS iteration leave stderr quiet.
			diag_dump_prior_lookup_once = true;

			diag_decode_and_dump_theta("[pre-optimize]  θ_init =", theta, true);

			// Seven-term NLL decomposition at θ_init — identifies which
			// subterm (A: likelihood, B: u-prior, C: ½·log|H_uu|,
			// D: Laplace const, E: fixed_prior_nll(β̂), F: −variance prior,
			// G: −residual prior) first produces NaN. Bit i of nan_mask
			// is set when subterm i is non-finite.
			DiagNllBreakdown b_init = diag_eval_gaussian_breakdown(
				theta, gauss_obj, Xm, ym, lay,
				n, p, n_chol, priors, coef_names, off_ptr);

			auto tag = [](double v) {
				return std::isfinite(v) ? "" : "  [NON-FINITE]";
			};
			std::fprintf(stderr, "  NLL(θ_init) components:\n");
			std::fprintf(stderr, "    A  cond_nll            = %+.6e%s\n",
			             b_init.A_cond_nll, tag(b_init.A_cond_nll));
			std::fprintf(stderr, "    B  u_prior_nll         = %+.6e%s\n",
			             b_init.B_u_prior_nll, tag(b_init.B_u_prior_nll));
			std::fprintf(stderr, "    C  ½·log|H_uu|         = %+.6e%s\n",
			             b_init.C_half_log_det_Huu,
			             tag(b_init.C_half_log_det_Huu));
			std::fprintf(stderr, "    D  -½·J·log(2π)        = %+.6e\n",
			             b_init.D_minus_half_J_log_2pi);
			std::fprintf(stderr, "    E  fixed_prior_nll(β̂)  = %+.6e%s\n",
			             b_init.E_fixed_prior_nll,
			             tag(b_init.E_fixed_prior_nll));
			std::fprintf(stderr, "    F  -variance_prior_lp  = %+.6e%s\n",
			             b_init.F_minus_variance_prior_lp,
			             tag(b_init.F_minus_variance_prior_lp));
			std::fprintf(stderr, "    G  -residual_prior_lp  = %+.6e%s\n",
			             b_init.G_minus_residual_prior_lp,
			             tag(b_init.G_minus_residual_prior_lp));
			std::fprintf(stderr, "    Σ(A..G)                = %+.6e%s\n",
			             b_init.total_breakdown, tag(b_init.total_breakdown));
			std::fprintf(stderr, "    obj.eval(θ_init) check = %+.6e%s\n",
			             b_init.total_obj_eval, tag(b_init.total_obj_eval));
			std::fprintf(stderr, "    β̂ finite: %s   û finite: %s\n",
			             b_init.beta_finite ? "yes" : "NO",
			             b_init.u_finite    ? "yes" : "NO");
			if (b_init.nan_mask != 0) {
				std::fprintf(stderr,
				             "    >>> non-finite subterms: nan_mask=0x%x"
				             "  (bit 0=A, 1=B, 2=C, 3=D, 4=E, 5=F, 6=G)\n",
				             b_init.nan_mask);
			}
		}
#endif  // PHON_INLA_BAYES_DIAG

		NewtonResult newton_res;
#if defined(PHON_INLA_BAYES_DIAG)
		try {
			newton_res = run_checked(framed_obj, frame, theta, max_iter, 1e-8, progress, 0, priors != nullptr, &nonconv_reason);
		}
		catch (const std::exception &e)
		{
			if (priors)
			{
				std::fprintf(stderr,
					"\n  [optimizer THREW]: %s\n"
					"=== end Bayesian mode-finding dump (aborted) ===\n\n",
					e.what());
			}
			throw;
		}
#else
		newton_res = run_checked(framed_obj, frame, theta, max_iter, 1e-8, progress, 0, priors != nullptr, &nonconv_reason);
#endif
		theta = newton_res.theta;
		niter = newton_res.niter;
		converged = newton_res.converged;
		optimizer_used = newton_res.optimizer;

#if defined(PHON_INLA_BAYES_DIAG)
		if (priors)
		{
			std::fprintf(stderr,
				"\n  [post-optimize]  optimizer=%s  niter=%d  converged=%s\n",
				std::string(optimizer_used.data(),
				             optimizer_used.size()).c_str(),
				(int) niter, converged ? "yes" : "NO");
			diag_decode_and_dump_theta("                 θ_final =",
			                            theta, false);
			std::fprintf(stderr,
				"    newton_res.fx = %+.6e%s\n",
				newton_res.fx,
				std::isfinite(newton_res.fx) ? "" : "  [NON-FINITE]");
			if (!theta.allFinite() || !std::isfinite(newton_res.fx))
				std::fprintf(stderr,
					"  >>> WARNING: optimizer returned non-finite state WITHOUT\n"
					"      throwing. The NaN-guard in lbfgs_optimize should have\n"
					"      fired — if you see this, the guard is not in effect.\n");
			std::fprintf(stderr, "=== end Bayesian mode-finding dump ===\n\n");
		}
#endif  // PHON_INLA_BAYES_DIAG

		// ── Unpack converged Cholesky → D_inv, sigma2_u, sigma2 ──
		D_inv_final.resize(G);
		log_det_Dg_final.resize(G);
		{
			intptr_t chol_pos = 0;
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t qg = lay.q[g];
				Eigen::MatrixXd L = unpack_cholesky(theta.data() + chol_pos, qg);
				Eigen::MatrixXd D = cholesky_to_cov(L);
				D_inv_final[g] = cholesky_to_precision(L);
				log_det_Dg_final[g] = log_det_D(theta.data() + chol_pos, qg);
				sigma2_u[g] = D(0, 0);
				D_final.push_back(D);
				L_final.push_back(L);
				chol_pos += n_chol_params(qg);
			}
		}
		sigma2 = std::exp(2.0 * theta[n_chol]);

		// The same computation as the objective (solve_gaussian_lambda),
		// which also gives Var(β̂ | θ̂) accurately near a singular D.
		auto final_gauss = solve_gaussian_lambda(L_final, sigma2, Xm, ym, lay, n, p,
		                                         priors, coef_names, off_ptr,
		                                         reml_active, &vcov_gauss, &gauss_cancel);
		beta_hat = final_gauss.beta;

		// Save for INLA grid integration (after Model is built).
		saved_theta = theta;
		saved_n_chol = n_chol;
	}
	else
	{
		// Non-Gaussian: PIRLS profiling — Newton over θ = (chol_1, ..., chol_G, [log disp...]).
		// β is concentrated out via PIRLS at each θ evaluation.
		// Outer dimension: Σ q_g(q_g+1)/2 + n_dispersion_params.
		bool is_nb = (fam.name == "negbin");
		bool is_beta = (fam.name == "beta");
		bool is_student = (fam.name == "student");
		intptr_t n_chol = total_chol_params(lay);
		intptr_t n_disp = fam.n_dispersion_params();
		intptr_t outer_dim_pirls = n_chol + n_disp;

		Eigen::VectorXd beta_init = phi.head(p);

		// ── Initialize Cholesky parameters ────────────────────────────
		Eigen::VectorXd theta(outer_dim_pirls);

		// For NB, the ANOVA-based initialization of variance components is
		// poor because NB overdispersion absorbs variance that Poisson
		// attributes to random effects.  A much better starting point is
		// to fit a Poisson mixed model with the same random structure and
		// use its converged Cholesky parameters.  This applies to all NB
		// mixed models (intercepts and/or slopes), not just slope models.

		if (is_nb && G > 0)
		{
			auto pois_model = mixed_model(y, X, groups, Family::poisson());

			// Use Poisson β as starting fixed effects
			for (intptr_t i = 0; i < p; i++) {
				beta_init[i] = pois_model.beta[i];
			}

			// Use Poisson covariance as starting outer theta — convert
			// physical L = chol(D) into the (τ, ω) layout via pack_chol_to_theta.
			intptr_t chol_pos = 0;
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t qg = lay.q[g];
				intptr_t np = n_chol_params(qg);
				auto &re = pois_model.random_effects[g];

				// Reconstruct physical L from re.cov_chol (packed
				// row-by-row lower triangle, stored as the actual Cholesky
				// factor of D — parameterization-independent).
				Eigen::MatrixXd L_phys = Eigen::MatrixXd::Zero(qg, qg);
				for (intptr_t r = 0; r < qg; r++) {
					for (intptr_t c = 0; c <= r; c++) {
						intptr_t pack_idx = r * (r + 1) / 2 + c;
						L_phys(r, c) = re.cov_chol[pack_idx];
					}
				}
				// The Poisson fit reports the covariance of the user's
				// columns; this fit works on the transformed ones (re_T):
				// D̃ = T⁻¹ D T⁻ᵀ.
				if (!re_T[g].isIdentity())
				{
					Eigen::MatrixXd Ti = re_T[g].triangularView<Eigen::Upper>().solve(
						Eigen::MatrixXd::Identity(qg, qg));
					Eigen::MatrixXd Dt = Ti * L_phys * L_phys.transpose() * Ti.transpose();
					Eigen::LLT<Eigen::MatrixXd> llt_t(Dt);
					if (llt_t.info() == Eigen::Success) L_phys = llt_t.matrixL();
				}
				pack_chol_to_theta(L_phys, theta.data() + chol_pos, qg);
				chol_pos += np;
			}
		}
		else
		{
			// Standard initialization: ANOVA variance decomposition
			// (see initial_chol).
			theta.head(n_chol) = chol_start;
		}

		if (is_nb)
		{
			// Initialize θ_nb from method-of-moments
			double ybar = ym.mean();
			double yvar = (ym.array() - ybar).square().sum() / std::max(n - 1, (intptr_t)1);
			double theta_nb_init = (yvar > ybar) ? ybar * ybar / (yvar - ybar) : 10.0;
			theta_nb_init = std::clamp(theta_nb_init, 0.01, 1e6);
			theta[n_chol] = std::log(theta_nb_init);
		}
		else if (is_beta)
		{
			// Initialize φ from method-of-moments: φ = μ̄(1-μ̄)/Var(y) - 1
			double ybar = ym.mean();
			double yvar = (ym.array() - ybar).square().sum() / std::max(n - 1, (intptr_t)1);
			double phi_init = 10.0;
			if (yvar > 0 && yvar < ybar * (1.0 - ybar)) {
				phi_init = ybar * (1.0 - ybar) / yvar - 1.0;
			}
			phi_init = std::clamp(phi_init, 0.1, 1e6);
			theta[n_chol] = std::log(phi_init);
		}
		else if (is_student)
		{
			// Student-t σ initialization — three corrections to the raw
			// OLS-based scale estimate:
			//
			//   (1) Heavy-tail robustness. The OLS residual-standard-error is
			//       inflated by outliers — the very thing t-regression handles.
			//       We use MAD × 1.4826 instead, which is a consistent estimator
			//       of σ under Gaussianity but is far less inflated by heavy
			//       tails (MAD uses the median, not the mean, of |residuals|).
			//
			//   (2) Random-effects variance. In a mixed model, MAD of the OLS
			//       residuals conflates σ with Σ σ_u,g.  We subtract the ANOVA-
			//       based variance components already computed above (phi[p+g])
			//       to isolate the within-group residual variance.
			//
			//   (3) t-distribution tail inflation. For t_ν residuals,
			//       Var(r) = σ² · ν/(ν−2).  With ν₀ = 5 as the initial value,
			//       σ² = Var(r) · 3/5 ≈ 0.6 · Var(r).
			//
			// The previous "σ *= 0.5 if G > 0" heuristic applied only a partial,
			// dimensionless correction that did not adapt to the actual RE
			// structure or to the initial ν. This version is based on explicit
			// variance decomposition and is invariant to the number of grouping
			// factors and the magnitude of their variance components.

			// MAD × 1.4826 (Gaussian consistency) of the OLS residuals:
			// student_scale, computed above.
			double sigma_total = student_scale;
			double var_total = sigma_total * sigma_total;

			// Subtract the ANOVA-based RE variance contributions.
			double sum_sigma2_u = 0;
			for (intptr_t g = 0; g < G; g++) {
				sum_sigma2_u += std::exp(2.0 * phi[p + g]);
			}
			// Floor at 1% of total variance to keep log(σ) finite if the RE
			// components collectively explain nearly all the variance.
			double var_resid = std::max(var_total - sum_sigma2_u, 0.01 * var_total);

			// Adjust for t-distribution variance inflation at initial ν.
			constexpr double nu_init_default = 5.0;
			double nu_init = nu_init_default;
			double sigma2_init = var_resid * (nu_init - 2.0) / nu_init;
			// (The floors are relative to the scale of the response, see
			// student_scale; they were 1e-4 and 1e-3 in its units.)
			const double var_floor = 1e-4 * var_total;
			double sigma_init = std::sqrt(std::max(sigma2_init, var_floor));

			// Apply multi-start overrides if supplied (Student only).
			if (init_overrides) {
				if (init_overrides->has_nu_init) {
					nu_init = std::max(2.5, init_overrides->nu_init);
					// Re-derive σ from the same residual-variance formula
					// using the supplied ν, unless σ was *also* overridden.
					if (!init_overrides->has_sigma_init) {
						sigma2_init = var_resid * (nu_init - 2.0) / nu_init;
						sigma_init = std::sqrt(std::max(sigma2_init, var_floor));
					}
				}
				if (init_overrides->has_sigma_init) {
					sigma_init = std::max(init_overrides->sigma_init, 1e-3 * sigma_total);
				}
			}

			theta[n_chol] = std::log(sigma_init);
			theta[n_chol + 1] = std::log(nu_init);
		}

		// Create PirlsObjective after beta_init is finalized

		PirlsObjective pirls_obj{fam, Xm, ym, lay, n, p, beta_init, n_chol, priors, coef_names, off_ptr};

		// Polish mode (used by multi-start wrapper for diagnostics):
		// tighten gradient tolerance by ~3 orders and shrink FD step by
		// 100×. Tests whether the default-tol convergence was limited by
		// FD gradient noise. If polish moves the loglik appreciably,
		// switching to AD gradients would close the same gap stably.
		double pirls_grad_tol = 1e-8;
		double pirls_h_scale  = 1e-2;
		if (init_overrides && init_overrides->tight_tolerance) {
			pirls_grad_tol = 1e-11;
			pirls_h_scale  = 1e-4;
		}

		// Optimiser coordinates (see OuterFrame). Student t: log ν is also
		// box-constrained (see Box); the other dispersion parameters are free.
		OuterFrame frame1 = make_outer_frame(lay, z_rms, Eigen::VectorXd(), chol_start, n_disp);
		frame1.min_log_det_R = std::log(1e-8);   // PIRLS inverts D (see correlations_ok)
		if (is_student)
		{
			frame1.box.lo[n_chol + 1] = LOG_NU_MIN;
			frame1.box.hi[n_chol + 1] = LOG_NU_MAX;
			apply_response_scale(frame1, 0, n_chol, student_scale);
		}
		// Negative binomial, frequentist: log θ ≤ log NB_THETA_MAX (audit
		// A1-F3). When the counts are not overdispersed, the likelihood rises
		// towards the Poisson limit and θ̂ is infinite: the fit then stops on
		// the bound, a fit of the Poisson limit, reported as such below. A
		// Bayesian fit has a prior on θ, which keeps it finite.
		const bool nb_bounded = is_nb && !priors;
		if (nb_bounded) frame1.box.hi[n_chol] = LOG_NB_THETA_MAX;
		FramedObjective<PirlsObjective> framed_pirls{pirls_obj, frame1};

		auto newton_res = run_checked(framed_pirls, frame1, theta, max_iter,
		                              pirls_grad_tol, progress, pirls_h_scale,
		                              priors != nullptr, &nonconv_reason);
		theta = newton_res.theta;
		niter = newton_res.niter;
		converged = newton_res.converged;
		optimizer_used = newton_res.optimizer;

		// Bayesian Student t with ν on a bound: the other coordinates once
		// more with log ν held there (a box with lo = hi, as for the NB
		// Poisson limit below). Newton's method projects its step onto the
		// box after computing it with the coupled Hessian, so along a bound
		// it can stall short of the maximum in the free coordinates and stop
		// on its stall rule (with 300 observations and ν = 2, σ 0.5 % from
		// the mode, 2.4e-3 below it in the log posterior). Phase 2 used to
		// make up for it; a Bayesian fit has no Phase 2 (see below).
		if (priors && is_student && theta.size() > n_chol + 1)
		{
			const double lnu = theta[n_chol + 1];
			const bool on_lo = lnu <= LOG_NU_MIN + 1e-6, on_hi = lnu >= LOG_NU_MAX - 1e-6;
			if (on_lo || on_hi)
			{
				OuterFrame held = frame1;
				held.box.lo[n_chol + 1] = held.box.hi[n_chol + 1] = on_lo ? LOG_NU_MIN : LOG_NU_MAX;
				FramedObjective<PirlsObjective> framed_held{pirls_obj, held};
				Eigen::VectorXd th0 = theta;
				th0[n_chol + 1] = held.box.lo[n_chol + 1];
				try
				{
					const double f_old = pirls_obj.eval(theta);
					String why_held;
					auto res_held = run_checked(framed_held, held, th0, max_iter, pirls_grad_tol, progress,
					                            pirls_h_scale, true, &why_held);
					const double f_new = res_held.theta.allFinite() ? pirls_obj.eval(res_held.theta)
					                                                : std::numeric_limits<double>::infinity();
					if (objective_valid(f_new) && f_new < f_old)
					{
						theta = res_held.theta;
						niter += res_held.niter;
						converged = converged && res_held.converged;
						if (!res_held.converged) nonconv_reason = why_held;
					}
				}
				catch (std::exception &) { }   // keep Phase 1's estimate
			}
		}
		if (priors)
		{
			// (Without disturbing the warm start of the inner solver, which
			// the conditional mode below starts from.)
			Eigen::VectorXd keep_u = pirls_obj.last_u;
			saved_mode_objective = pirls_obj.eval(theta);
			pirls_obj.last_u = std::move(keep_u);
		}

		// Coordinates of the joint (β, θ) objective of Phase 2 and of the
		// full-Laplace covariance below: β through the centred and scaled
		// columns of X (centred_beta_map), θ as in Phase 1.
		joint_frame = make_outer_frame(lay, z_rms, Eigen::VectorXd::Ones(p), chol_start, n_disp);
		joint_frame.min_log_det_R = std::log(1e-8);
		joint_frame.beta_map = centred_beta_map(Xm);
		joint_frame.beta_map_inv = joint_frame.beta_map.triangularView<Eigen::Upper>().solve(
			Eigen::MatrixXd::Identity(p, p));
		if (is_student)
		{
			joint_frame.box.lo[p + n_chol + 1] = LOG_NU_MIN;
			joint_frame.box.hi[p + n_chol + 1] = LOG_NU_MAX;
			apply_response_scale(joint_frame, p, p + n_chol, student_scale);
		}
		if (nb_bounded) joint_frame.box.hi[p + n_chol] = LOG_NB_THETA_MAX;

		// ── Phase 2: joint (β, θ) optimization ─────────────────
		// For non-Gaussian, the Laplace log-det depends on β through
		// the working weights W = μ(1−μ). Phase 1 PIRLS profiles β
		// out ignoring ∂log|H|/∂β; Phase 2 re-optimizes (β, θ)
		// jointly with u profiled out, matching lme4/glmmTMB.
		//
		// Student t runs Phase 2 too. An earlier version skipped it, on
		// the grounds that Phase 1's objective already includes the
		// observed-Hessian Laplace correction. That correction enters
		// the objective for θ, but β̂ still comes from the PIRLS joint
		// mode of (β, u), which ignores ∂½log|H_uu|/∂β -- and for
		// Student t that derivative is not small: the weights
		// (ν+1)(νσ²−r²)/(νσ²+r²)² swing with every residual, the more
		// so the heavier the tail. On a real corpus model (n = 2190,
		// crossed speaker/word intercepts, ν ≈ 3.3) skipping Phase 2 left
		// β 0.05-0.07 SE away from the ML optimum and the log-likelihood
		// 0.017 below glmmTMB's; with Phase 2 the two engines agree on
		// the log-likelihood to 1e-8 relative. FitOptions.phase2_student
		// can still turn it off.
		{
			// Get Phase 1 β̂ via one PIRLS call at converged θ
			std::vector<Eigen::MatrixXd> D_inv_p1(G);
			std::vector<double> log_det_p1(G);
			intptr_t cp = 0;
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t qg = lay.q[g];
				intptr_t np = n_chol_params(qg);
				Eigen::MatrixXd L = unpack_cholesky(theta.data() + cp, qg);
				D_inv_p1[g] = cholesky_to_precision(L);
				log_det_p1[g] = log_det_D(theta.data() + cp, qg);
				cp += np;
			}

			Family fam_p1 = fam;
			if (is_nb)
				fam_p1 = Family::negbin(std::exp(theta[n_chol]));
			else if (is_beta)
				fam_p1 = Family::beta(std::exp(theta[n_chol]));
			else if (is_student)
				fam_p1 = Family::student(std::exp(theta[n_chol]), std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX));

			// (Bayesian fits keep this β̂: start u where Phase 1 left it.)
			auto p1_pirls = solve_pirls(D_inv_p1, log_det_p1, fam_p1,
			                             Xm, ym, lay, n, p, beta_init,
			                             priors ? pirls_obj.last_u : Eigen::VectorXd(),
			                             priors, coef_names, off_ptr);

			// Seed the final-call warm-start with Phase 1's converged û.
			// Updated below to Phase 2's converged û if Phase 2 runs.
			phase2_warm_u = p1_pirls.u;

			if (is_student)
			{
				// Phase 2 (joint β, θ, σ, ν) runs by default: see the
				// comment above. It falls back to Phase 1's β̂ if it does
				// not converge. FitOptions.phase2_student = false skips it.
				// A Bayesian fit stops at Phase 1 (see below).
				bool run_phase2 = (!init_overrides || init_overrides->phase2_student) && !priors;

				if (!run_phase2)
				{
					beta_hat = p1_pirls.beta;
				}
				else
				{
					// Build Phase 2 parameter vector: [β, θ_chol, log σ, log ν]
					intptr_t outer_dim2 = p + (intptr_t)theta.size();
					Eigen::VectorXd phi2(outer_dim2);
					phi2.head(p) = p1_pirls.beta;
					phi2.tail(theta.size()) = theta;

					LaplaceJointObjective joint_obj{fam, Xm, ym, lay, n, p,
					                                 n_chol, priors, coef_names, off_ptr};
					joint_obj.last_u = std::move(p1_pirls.u);

					// Use looser tolerance and FD step than the negbin/beta
					// Phase 2 above, in case σ-ν correlation makes line
					// search delicate. If it diverges or fails to improve
					// over Phase 1, the wrapper will catch it and restore
					// Phase 1 estimates externally.
					double phase2_grad_tol = 1e-7;
					double phase2_h_scale  = 1e-3;

					// Optimiser coordinates: joint_frame (β scaled by its
					// column, τ shifted, log ν boxed; see OuterFrame).
					FramedObjective<LaplaceJointObjective> framed_joint{joint_obj, joint_frame};

					try
					{
						String why_not2;
						auto res2 = run_checked(framed_joint, joint_frame, phi2, max_iter,
						                        phase2_grad_tol, progress, phase2_h_scale,
						                        priors != nullptr, &why_not2);

						if (res2.converged && res2.theta.allFinite())
						{
							beta_hat = res2.theta.head(p);
							theta = Eigen::VectorXd(res2.theta.tail(theta.size()));
							niter += res2.niter;
							converged = res2.converged;
							nonconv_reason = why_not2;
							optimizer_used = res2.optimizer;
						}
						else
						{
							// Phase 2 didn't converge. Fall back to Phase 1
							// β̂ to avoid contaminating the result with
							// half-converged values.
							beta_hat = p1_pirls.beta;
						}
					}
					catch (std::exception &)
					{
						beta_hat = p1_pirls.beta;
					}

					// Preserve the warm-started û from joint_obj before
					// it goes out of scope, for use in the final call.
					phase2_warm_u = std::move(joint_obj.last_u);
				}
			}
			else if (priors)
			{
				// Bayesian fits: no Phase 2. Phase 1's objective is then
				// −log p(θ | y) with β and u integrated out by the Laplace
				// approximation (PirlsObjective::eval, audit A5a-F3), so θ̂ is
				// the mode of the posterior of the hyperparameters, and β̂ its
				// conditional mode there (the joint conditional mode of β and
				// u, as at every point of the grid). Phase 2 would move both to
				// the mode of the joint density of (β, θ), the posterior that
				// goes with maximum likelihood (V11 of the audit).
				beta_hat = p1_pirls.beta;
			}
			else
			{
				// Build Phase 2 parameter vector: [β, θ]
				intptr_t outer_dim2 = p + (intptr_t)theta.size();
				Eigen::VectorXd phi2(outer_dim2);
				phi2.head(p) = p1_pirls.beta;
				phi2.tail(theta.size()) = theta;

				LaplaceJointObjective joint_obj{fam, Xm, ym, lay, n, p, n_chol, priors, coef_names, off_ptr};
				joint_obj.last_u = std::move(p1_pirls.u);

				// ── Optimiser coordinates (joint_frame, see OuterFrame) ──
				// The default FD rule h_j = h_scale × max(|β_j|, 1) is
				// adequate when predictors X_·j are O(1), but breaks
				// when columns span several orders of magnitude (e.g.
				// formant frequencies in Hz where |X| ≈ 3000 produces
				// ∂³f/∂β_j³ ~ Σ X_ij³ ~ 10¹¹ for binomial logit), and
				// L-BFGS itself is not invariant to the scaling of its
				// coordinates. The β coordinates are therefore those of the
				// centred and scaled columns of X (centred_beta_map), so that
				// the path of the optimiser is the same in every unit of a
				// predictor and wherever its zero lies. (They used to be β
				// times max(col_max, 1), which left columns of small numbers
				// -- seconds, proportions -- unscaled, and an intercept
				// almost collinear with a predictor far from zero.) θ coords
				// are shifted as in Phase 1.
				FramedObjective<LaplaceJointObjective> framed_joint{joint_obj, joint_frame};

				// Phase 2 outer dimension p + n_chol + n_disp is effectively
				// always > 3, so robust_optimize routes this to L-BFGS.
				auto res2 = run_checked(framed_joint, joint_frame, phi2, max_iter, 1e-8, progress, 1e-2,
				                        priors != nullptr, &nonconv_reason);
				const Eigen::VectorXd &phi2_final = res2.theta;

				// Update β and θ from Phase 2
				beta_hat = phi2_final.head(p);
				theta = Eigen::VectorXd(phi2_final.tail(theta.size()));
				niter += res2.niter;
				converged = res2.converged;
				optimizer_used = res2.optimizer;  // Phase 2 produces the final estimates;
				                                   // its optimizer is the one to report.

				// ── Negative binomial: the Poisson limit (frequentist) ──
				//
				// When the counts are not overdispersed the log-likelihood
				// increases with θ up to the bound NB_THETA_MAX, but so slowly
				// (a slope of order 1e-4 in log θ near 1e6) that the optimiser
				// can stop on its tolerance anywhere from about 1e4 to the
				// bound. Whether the fit is one of the Poisson limit is
				// therefore decided by one rule (audit A1-F3; the same in
				// penalized_glm): the objective is evaluated at θ = NB_THETA_MAX
				// with the other parameters held at their estimates; if it is
				// not higher than at θ̂ (to 1e-10 relative), θ is put on the
				// bound and the other parameters are estimated again with θ
				// held there. A genuine interior maximum at a large θ (mild
				// overdispersion) has a lower objective at θ̂ and is kept.
				if (nb_bounded && theta[n_chol] < LOG_NB_THETA_MAX)
				{
					Eigen::VectorXd phi_hat(p + theta.size());
					phi_hat.head(p) = beta_hat;
					phi_hat.tail(theta.size()) = theta;
					Eigen::VectorXd phi_b = phi_hat;
					phi_b[p + n_chol] = LOG_NB_THETA_MAX;
					const double f_hat = joint_obj.eval(phi_hat);
					const double f_b = joint_obj.eval(phi_b);
					if (objective_valid(f_hat) && objective_valid(f_b)
					    && f_b <= f_hat + 1e-10 * std::max(1.0, std::abs(f_hat)))
					{
						OuterFrame held = joint_frame;
						held.box.lo[p + n_chol] = LOG_NB_THETA_MAX;
						FramedObjective<LaplaceJointObjective> framed_held{joint_obj, held};
						String why_held;
						Eigen::VectorXd phi_new = phi_b;
						bool conv_new = converged;
						try
						{
							auto res3 = run_checked(framed_held, held, phi_b, max_iter, 1e-8, progress, 1e-2,
							                        false, &why_held);
							const double f3 = res3.theta.allFinite() ? joint_obj.eval(res3.theta)
							                                         : std::numeric_limits<double>::infinity();
							if (objective_valid(f3) && f3 <= f_b)
							{
								phi_new = res3.theta;
								niter += res3.niter;
								conv_new = res3.converged;
								if (!conv_new) nonconv_reason = why_held;
							}
						}
						catch (std::exception &) { }   // keep the other parameters held
						phi_new[p + n_chol] = LOG_NB_THETA_MAX;
						beta_hat = phi_new.head(p);
						theta = Eigen::VectorXd(phi_new.tail(theta.size()));
						converged = conv_new;
						joint_obj.eval(phi_new);   // warm û at the new point
					}
				}

				// Preserve the warm-started û from joint_obj before it
				// goes out of scope, for use in the final call.
				phase2_warm_u = std::move(joint_obj.last_u);
			}
		}

		// ── Unpack converged Cholesky → D_inv, sigma2_u, log_det_Dg ──
		D_inv_final.resize(G);
		log_det_Dg_final.resize(G);
		{
			intptr_t chol_pos = 0;
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t qg = lay.q[g];
				intptr_t np = n_chol_params(qg);
				Eigen::MatrixXd L = unpack_cholesky(theta.data() + chol_pos, qg);
				Eigen::MatrixXd D = cholesky_to_cov(L);
				D_inv_final[g] = cholesky_to_precision(L);
				log_det_Dg_final[g] = log_det_D(theta.data() + chol_pos, qg);
				D_final.push_back(D);
				L_final.push_back(L);
				// For backward compat, store the intercept variance in sigma2_u
				sigma2_u[g] = D(0, 0);
				chol_pos += np;
			}
		}

		// For NB, update the Family with the converged θ_nb
		if (is_nb) {
			double theta_nb = std::exp(theta[n_chol]);
			fam_used = Family::negbin(theta_nb);
		}
		// For beta, update the Family with the converged φ
		else if (is_beta) {
			double phi_beta = std::exp(theta[n_chol]);
			fam_used = Family::beta(phi_beta);
		}
		// For Student t, update the Family with the converged σ and ν
		else if (is_student) {
			double sigma_t = std::exp(theta[n_chol]);
			double nu_t = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);
			fam_used = Family::student(sigma_t, nu_t);
		}

		// beta_hat already set by Phase 2

		// Save for INLA grid integration (after Model is built).
		// Use converged beta_hat as the PIRLS warm-start for grid
		// evaluation — much closer to the mode than the original beta_init.
		saved_theta = theta;
		saved_n_chol = n_chol;
		saved_beta_init = beta_hat;
	}

	// ── Final result at converged estimates ──────────────────────────
	//
	// Gaussian:     one final solve at the converged (Λ, σ²) (GaussianSystem) —
	//               exact because the Gaussian system is linear.
	// Non-Gaussian: one final u-only IRLS at the converged β̂ — this preserves
	//               the Phase 2 β̂ without modifying it, while refining û.

	ProfiledResult final_inner;

	if (is_gaussian)
	{
		auto gauss_final = solve_gaussian_lambda(L_final, sigma2, Xm, ym, lay, n, p,
		                                         priors, coef_names, off_ptr, reml_active);
		final_inner.u = std::move(gauss_final.u);
		final_inner.mu = std::move(gauss_final.mu);
		final_inner.laplace_nll = gauss_final.laplace_nll;
	}
	else
	{
		// Use solve_u_given_beta to ensure β̂ from Phase 2 is not modified.
		// Pass phase2_warm_u (Phase 2's converged û, or Phase 1's û if
		// Phase 2 was skipped) as initial value — see comment at the
		// declaration of phase2_warm_u above for why cold-start (u=0)
		// gives a wrong û and corrupts the reported logLik.
		auto pirls_final = solve_u_given_beta(D_inv_final, log_det_Dg_final, fam_used,
		                                       Xm, ym, lay, n, p, beta_hat,
		                                       phase2_warm_u, off_ptr,
		                                       /*is_final_report=*/true);
		final_inner.u = std::move(pirls_final.u);
		final_inner.mu = std::move(pirls_final.mu);
		final_inner.laplace_nll = pirls_final.laplace_nll;
		final_inner.laplace_method = std::move(pirls_final.laplace_method);
	}

	// ── An end on a point that cannot be evaluated ─────────────────
	//
	// The optimisers return the best valid point they evaluated, so this
	// should not happen; but the final report solve is a separate
	// computation, and a fit must never leave here with a rejection value
	// (1e10, 1e30) or a NaN as its log-likelihood and be called converged
	// (audit A3b-F4). Such an end is reported as not converged, and its
	// log-likelihood as NaN.
	//
	// (The negative binomial used to be a case of its own: when the counts
	// are not overdispersed θ ran off, to where the NB2 log-density could not
	// be evaluated accurately, and such fits were reported here as invalid.
	// The density is now accurate for every θ and the frequentist fits bound
	// θ: audit A1-F3, and the check after this one.)
	const bool invalid_end = !objective_valid(final_inner.laplace_nll)
	                         || !beta_hat.allFinite()
	                         || (saved_theta.size() > 0 && !saved_theta.allFinite())
	                         || !final_inner.mu.allFinite();
	if (invalid_end)
	{
		converged = false;
		nonconv_reason = "the likelihood cannot be evaluated at the point where the optimizer stopped, so the "
		                 "log-likelihood, the information criteria and some standard errors are not available";
	}

	// ── Gaussian: fixed effects that cannot be computed accurately ──
	//
	// (Audit A3a-F7.) When the residual SD is tiny relative to the SDs of
	// the random effects, X'V⁻¹X is the difference of two matrices that
	// agree to all but a few of their digits (see GaussianSystem), and the
	// fixed effects, their standard errors and the REML criterion keep
	// only those digits; the objective is then noisy, and the optimiser can
	// stop anywhere in the noise, even above the maximum. With a residual SD
	// of 1e-5 of the group SD (10 groups of 5) about 5 digits remain and the
	// fit agrees with the closed form; at 1e-6 about 3 remain, and it does
	// not. Below 4 digits the fit is not called converged, and says why.
	bool gauss_digits_lost = false;
	if (is_gaussian && !priors && !invalid_end && !(gauss_cancel <= 1e-4))
	{
		gauss_digits_lost = true;
		converged = false;
		const int digits = std::isfinite(gauss_cancel) ? std::max(0, (int) std::floor(-std::log10(gauss_cancel))) : 0;
		const String left = (digits >= 1) ? String::format("about %d significant digit%s remain%s", digits,
		                                                     digits > 1 ? "s" : "", digits > 1 ? "" : "s")
		                                  : String("no significant digit remains");
		nonconv_reason = String::format(
			"the residual standard deviation (%.3g) is so small relative to the standard deviations of the random "
			"effects that the fixed effects cannot be computed accurately in double precision (%s in their "
			"information matrix), so the fixed effects, their standard errors and the log-likelihood may be wrong; "
			"check whether the response is (nearly) an exact function of the fixed and random effects",
			std::sqrt(sigma2), left.data());
	}

	// ── Student t: ν on a bound ─────────────────────────────────────
	//
	// The optimisers hold log ν on a bound of [log NU_MIN, log NU_MAX]
	// only while the objective decreases outwards (see Box). This checks
	// it once more at the final estimate, on the objective the estimates
	// come from (Phase 2's, with the priors if any): if moving log ν
	// inwards lowers it, the fit has stopped on the bound with the
	// likelihood (or posterior) still rising inside, which is not a
	// solution — it is reported as not converged, so that the multistart
	// wrapper discards that start (audit A1-F1). Otherwise the estimate
	// genuinely lies on the bound: ν is then not estimated, which the
	// warning set below says and well_identified records.
	int nu_on_bound = 0;   // −1: on NU_MIN, +1: on NU_MAX
	bool nu_bound_not_optimal = false;
	if (fam.name == "student" && saved_theta.size() > saved_n_chol + 1)
	{
		const double lnu = saved_theta[saved_n_chol + 1];
		constexpr double on_bound_tol = 1e-6;
		if (lnu <= LOG_NU_MIN + on_bound_tol) nu_on_bound = -1;
		else if (lnu >= LOG_NU_MAX - on_bound_tol) nu_on_bound = +1;

		if (nu_on_bound != 0 && priors)
		{
			// Bayesian fits: the objective of the mode is that of θ alone,
			// β integrated out (PirlsObjective, audit A5a-F3).
			PirlsObjective chk{fam, Xm, ym, lay, n, p, beta_hat, saved_n_chol, priors, coef_names, off_ptr, {}};
			chk.last_u = final_inner.u;
			const double f_b = chk.eval(saved_theta);
			Eigen::VectorXd th_in = saved_theta;
			th_in[saved_n_chol + 1] = (nu_on_bound < 0 ? LOG_NU_MIN : LOG_NU_MAX) - nu_on_bound * 1e-3;
			const double f_in = chk.eval(th_in);
			if (std::isfinite(f_b) && std::isfinite(f_in)
			    && f_in < f_b - objective_tol(f_b, 1e-8))
			{
				nu_bound_not_optimal = true;
				converged = false;
			}
		}
		else if (nu_on_bound != 0)
		{
			intptr_t D2 = p + saved_theta.size();
			Eigen::VectorXd phi_b(D2);
			phi_b.head(p) = beta_hat;
			phi_b.tail(saved_theta.size()) = saved_theta;
			LaplaceJointObjective chk{fam, Xm, ym, lay, n, p, saved_n_chol, priors, coef_names, off_ptr};
			chk.last_u = final_inner.u;
			const double f_b = chk.eval(phi_b);
			Eigen::VectorXd phi_in = phi_b;
			phi_in[p + saved_n_chol + 1] = (nu_on_bound < 0 ? LOG_NU_MIN : LOG_NU_MAX) - nu_on_bound * 1e-3;
			const double f_in = chk.eval(phi_in);
			if (std::isfinite(f_b) && std::isfinite(f_in)
			    && f_in < f_b - objective_tol(f_b, 1e-8))
			{
				nu_bound_not_optimal = true;
				converged = false;
			}
		}
	}

	// ── Negative binomial: θ on its upper bound (frequentist) ──────
	//
	// The same check for θ ≤ NB_THETA_MAX (audit A1-F3). On the bound with
	// the objective decreasing inwards, the fit is a valid fit of the Poisson
	// limit (the counts show no overdispersion): it is converged, θ is not
	// estimated, and the warning below says so. A lower objective just
	// inside the bound means the optimiser stopped short: not converged.
	bool theta_on_bound = false, theta_bound_not_optimal = false;
	if (fam.name == "negbin" && !priors && saved_theta.size() > saved_n_chol
	    && saved_theta[saved_n_chol] >= LOG_NB_THETA_MAX - 1e-6)
	{
		theta_on_bound = true;
		intptr_t D2 = p + saved_theta.size();
		Eigen::VectorXd phi_b(D2);
		phi_b.head(p) = beta_hat;
		phi_b.tail(saved_theta.size()) = saved_theta;
		LaplaceJointObjective chk{fam, Xm, ym, lay, n, p, saved_n_chol, priors, coef_names, off_ptr};
		chk.last_u = final_inner.u;
		const double f_b = chk.eval(phi_b);
		Eigen::VectorXd phi_in = phi_b;
		phi_in[p + saved_n_chol] = LOG_NB_THETA_MAX - 1e-3;
		const double f_in = chk.eval(phi_in);
		if (std::isfinite(f_b) && std::isfinite(f_in)
		    && f_in < f_b - objective_tol(f_b, 1e-8))
		{
			theta_bound_not_optimal = true;
			converged = false;
		}
	}

	// ── Standard errors ─────────────────────────────────────────────
	//
	// Conditional Var(β̂ | θ̂) from the inverse of the Henderson matrix:
	//   C = [X'WX     X'WZ       ]
	//       [Z'WX   Z'WZ + D⁻¹   ]
	// For Gaussian: W = (1/σ²)I.
	// For Student t: W = diag(w_i) with custom IWLS weights.
	// For non-Gaussian: W = diag(w_i) with w_i = (dμ/dη)²/V(μ).
	// The top-left p×p block of C⁻¹ is the conditional covariance
	// of β̂ given the variance parameters. For Gaussian models it is the
	// covariance of the GLS estimate that lme4 and lmerTest report; for the
	// other families it is glmer's vcov(use.hessian = FALSE), not what
	// glmmTMB or glmer by default report, and it is replaced below by the
	// joint-Hessian covariance (audit A3b-F2), being kept only as the
	// fallback when that Hessian is not positive definite.

	Eigen::MatrixXd vcov;

	// Gaussian (frequentist): Var(β̂ | θ̂) is S⁻¹ from the final solve (the
	// Schur complement of the v block, see GaussianSystem), accurate near a
	// singular D; no matrix of the size of the random effects is formed
	// (audit A3a-F8). NaN, with a NaN SE for every coefficient, if the final
	// solve failed.
	if (is_gaussian && !priors)
	{
		vcov = (vcov_gauss.rows() == p) ? vcov_gauss
		                               : Eigen::MatrixXd::Constant(p, p, std::numeric_limits<double>::quiet_NaN());
	}
	else
	{
		const bool student_observed_info = (fam_used.name == "student") && !priors;
		Eigen::VectorXd w_se(n);
		if (is_gaussian)
		{
			w_se.setConstant(1.0 / sigma2);
		}
		else if (fam_used.name == "beta")
		{
			// Beta: expected Fisher info weight for Var(β|θ).
			// I_ββ = φ² · X' diag(w_i) X,
			//   w_i = [μ_i(1-μ_i)]² · [ψ'(μ_i φ) + ψ'((1-μ_i) φ)]
			// This is also the weight the inner solver iterates with
			// (Family::beta custom_weights); the generic weight
			// (dμ/dη)²/V = μ(1-μ)(1+φ) would under-estimate I_ββ when μ
			// is far from 0.5 (Ferrari & Cribari-Neto 2004, eq. 5). It is
			// the expected information: glmmTMB's vcov uses the observed
			// one, and the two differ by a few per cent at small φ.
			double phi_b = fam_used.phi;
			double phi_sq = phi_b * phi_b;
			for (intptr_t i = 0; i < n; i++)
			{
				double mi = std::clamp(final_inner.mu[i], 1e-10, 1.0 - 1e-10);
				double mu1m = mi * (1.0 - mi);
				double tri = boost::math::trigamma(mi * phi_b)
				             + boost::math::trigamma((1.0 - mi) * phi_b);
				w_se[i] = phi_sq * mu1m * mu1m * tri;
			}
		}
		else if (student_observed_info)
		{
			// Student t (frequentist): observed information, as glmmTMB
			// reports. The IRLS working weight (ν+1)/(νσ²+r²) that PIRLS
			// iterates with is neither the observed nor the expected
			// information for β: it gives SEs that are too small on
			// heavy-tailed data (8% for a fixed-effects fit and up to 17% for
			// within-group effects in a mixed fit on student_f1_robust.csv,
			// where the observed form agrees with glmmTMB to 0.1% and 1.5%).
			// The exact weight (ν+1)(νσ²−r²)/(νσ²+r²)² is negative for
			// |r| > σ√ν; if that leaves C indefinite we fall back to the
			// expected (Fisher) information below.
			w_se = detail::student_laplace_weights(ym, final_inner.mu, fam_used.sigma, fam_used.nu);
		}
		else if (fam_used.custom_weights)
		{
			w_se = fam_used.custom_weights(ym, final_inner.mu);
		}
		else
		{
			const Eigen::VectorXd eta_se = final_inner.eta.size() == n ? final_inner.eta
			                                                         : Eigen::VectorXd(fam_used.link(final_inner.mu));
			glm_working(fam_used, ym, eta_se, final_inner.mu, w_se, nullptr);
		}

		intptr_t J = lay.J_total;
		intptr_t sdim = p + J;

		// Henderson matrix C = [X'WX, X'WZ; Z'WX, Z'WZ + D⁻¹] for weights w.
		auto build_C = [&](const Eigen::VectorXd &w) {
			Eigen::MatrixXd C = Eigen::MatrixXd::Zero(sdim, sdim);

			// X'WX (p × p)
			for (intptr_t i = 0; i < n; i++)
			{
				for (intptr_t j1 = 0; j1 < p; j1++)
				{
					double wx = Xm(i, j1) * w[i];
					for (intptr_t j2 = j1; j2 < p; j2++) {
						C(j1, j2) += wx * Xm(i, j2);
					}
				}
			}
			for (intptr_t j1 = 0; j1 < p; j1++) {
				for (intptr_t j2 = j1 + 1; j2 < p; j2++) {
					C(j2, j1) = C(j1, j2);
				}
			}

			// Prior precision on fixed effects (Bayesian posterior covariance).
			if (priors && coef_names)
				resolve_fixed_prior(*priors, *coef_names, p).add_to(C, nullptr);

			// D⁻¹ blocks
			for (intptr_t g = 0; g < G; g++)
			{
				intptr_t qg = lay.q[g];
				auto &Dinv_g = D_inv_final[g];
				for (intptr_t j = 0; j < lay.J[g]; j++)
				{
					intptr_t base = p + lay.offset[g] + j * qg;
					for (intptr_t t1 = 0; t1 < qg; t1++) {
						for (intptr_t t2 = 0; t2 < qg; t2++) {
							C(base + t1, base + t2) += Dinv_g(t1, t2);
						}
					}
				}
			}

			// X'WZ, Z'WX, Z'WZ
			for (intptr_t i = 0; i < n; i++)
			{
				for (intptr_t g1 = 0; g1 < G; g1++)
				{
					intptr_t j1 = groups[g1].indices[i];
					intptr_t q1 = lay.q[g1];
					intptr_t base1 = p + lay.offset[g1] + j1 * q1;

					for (intptr_t t = 0; t < q1; t++)
					{
						double z_val = lay.Z(g1, i, t);
						double wz_val = w[i] * z_val;

						for (intptr_t j = 0; j < p; j++)
						{
							double val = Xm(i, j) * wz_val;
							C(j, base1 + t) += val;
							C(base1 + t, j) += val;
						}
					}

					// Z'WZ within-group
					for (intptr_t t1 = 0; t1 < q1; t1++)
					{
						double wz1 = w[i] * lay.Z(g1, i, t1);
						for (intptr_t t2 = t1; t2 < q1; t2++)
						{
							double val = wz1 * lay.Z(g1, i, t2);
							C(base1 + t1, base1 + t2) += val;
							if (t1 != t2) C(base1 + t2, base1 + t1) += val;
						}
					}

					// Z'WZ cross-group
					for (intptr_t g2 = g1 + 1; g2 < G; g2++)
					{
						intptr_t j2 = groups[g2].indices[i];
						intptr_t q2 = lay.q[g2];
						intptr_t base2 = p + lay.offset[g2] + j2 * q2;

						for (intptr_t t1 = 0; t1 < q1; t1++)
						{
							double wz1 = w[i] * lay.Z(g1, i, t1);
							for (intptr_t t2 = 0; t2 < q2; t2++)
							{
								double val = wz1 * lay.Z(g2, i, t2);
								C(base1 + t1, base2 + t2) += val;
								C(base2 + t2, base1 + t1) += val;
							}
						}
					}
				}
			}
			return C;
		};

		Eigen::MatrixXd C = build_C(w_se);

		// Var(β̂) = top-left p×p block of C⁻¹
		Eigen::LDLT<Eigen::MatrixXd> ldlt(C);
		if (student_observed_info && !(ldlt.info() == Eigen::Success && ldlt.isPositive()))
		{
			// Expected (Fisher) information for the Student-t location:
			// (ν+1) / ((ν+3)σ²), the same for every observation, so C is PD.
			const double sig = fam_used.sigma, nu_f = fam_used.nu;
			w_se.setConstant((nu_f + 1.0) / ((nu_f + 3.0) * sig * sig));
			C = build_C(w_se);
			ldlt.compute(C);
		}
		Eigen::MatrixXd Cinv = ldlt.solve(Eigen::MatrixXd::Identity(sdim, sdim));
		vcov = Cinv.topLeftCorner(p, p);

		// ── Beta: profile φ out by extending C with a φ row/column ──────
		//
		// The Henderson inverse above gives Var(β̂|θ̂,φ̂).  glmmTMB reports
		// the marginal variance accounting for φ uncertainty, obtained by
		// inverting the full joint information matrix.  For beta, the cross
		// blocks are given by Ferrari–Cribari-Neto (2004, eqs. 6–7):
		//
		//   K_βφ_j = Σ_i X_{ij} · c_i
		//   K_uφ_k = Σ_i Z_{ik} · c_i
		//   K_φφ   = Σ_i [μ_i² ψ'(μ_i φ) + (1-μ_i)² ψ'((1-μ_i) φ) − ψ'(φ)]
		//
		// where c_i = μ_i(1-μ_i) · φ · [μ_i ψ'(μ_i φ) − (1-μ_i) ψ'((1-μ_i) φ)].
		//
		// Var(β̂) = top-left p×p of (extended C)⁻¹.  If the extended system
		// is indefinite we keep the conditional vcov above.
		if (fam_used.name == "beta")
		{
			double phi_b = fam_used.phi;
			double tri_phi = boost::math::trigamma(phi_b);
			intptr_t ext = sdim + 1;
			Eigen::MatrixXd C_ext = Eigen::MatrixXd::Zero(ext, ext);
			C_ext.topLeftCorner(sdim, sdim) = C;
			double K_ff = 0.0;

			for (intptr_t i = 0; i < n; i++)
			{
				double mi = std::clamp(final_inner.mu[i], 1e-10, 1.0 - 1e-10);
				double mu1m = mi * (1.0 - mi);
				double a = mi * phi_b;
				double b = (1.0 - mi) * phi_b;
				double tri_a = boost::math::trigamma(a);
				double tri_b = boost::math::trigamma(b);
				double c_i = mu1m * phi_b * (mi * tri_a - (1.0 - mi) * tri_b);
				K_ff += mi * mi * tri_a + (1.0 - mi) * (1.0 - mi) * tri_b - tri_phi;

				// K_βφ contribution
				for (intptr_t j = 0; j < p; j++)
				{
					double v = Xm(i, j) * c_i;
					C_ext(j, ext - 1) += v;
					C_ext(ext - 1, j) += v;
				}
				// K_uφ contribution
				for (intptr_t g = 0; g < G; g++)
				{
					intptr_t gj = groups[g].indices[i];
					intptr_t qg = lay.q[g];
					intptr_t base = p + lay.offset[g] + gj * qg;
					for (intptr_t t = 0; t < qg; t++)
					{
						double v = lay.Z(g, i, t) * c_i;
						C_ext(base + t, ext - 1) += v;
						C_ext(ext - 1, base + t) += v;
					}
				}
			}
			C_ext(ext - 1, ext - 1) = K_ff;

			Eigen::LDLT<Eigen::MatrixXd> ldlt_ext(C_ext);
			if (ldlt_ext.info() == Eigen::Success && ldlt_ext.isPositive())
			{
				Eigen::MatrixXd Ce_inv = ldlt_ext.solve(
					Eigen::MatrixXd::Identity(ext, ext));
				Eigen::MatrixXd vcov_ext = Ce_inv.topLeftCorner(p, p);
				bool ok = vcov_ext.allFinite();
				for (intptr_t j = 0; ok && j < p; j++)
					if (vcov_ext(j, j) <= 0) ok = false;
				if (ok) vcov = std::move(vcov_ext);
			}
		}
	}

	// ── Full Laplace vcov for non-Gaussian mixed models ───────────────
	//
	// (Audit A3b-F2.) The Henderson covariance computed above is Var(β̂ | θ̂),
	// the covariance given the variance (and dispersion) parameters: it is
	// lme4's vcov(use.hessian = FALSE). In a GLMM β̂ and the variance
	// parameters are correlated (in a logistic random-intercept model the
	// intercept and σ_u, through the attenuation of marginal effects), and
	// the covariance of the estimates is the β block of the inverse of the
	// Hessian of the Laplace log-likelihood in all the parameters: what
	// glmmTMB reports (TMB's sdreport) and glmer by default (use.hessian =
	// TRUE). The conditional covariance was up to 15 % smaller, for random-
	// intercept models as for random-slope ones. That joint Hessian is
	// therefore computed for every non-Gaussian mixed model (frequentist),
	// by finite differences of LaplaceJointObjective (the Phase 2
	// objective, which includes ½ log|H_uu|) at the converged φ̂ = (β̂, θ̂),
	// inverted, and its top-left p×p block extracted.
	//
	// Boundary (singular) fits. A variance on the lower bound of the
	// optimiser's box or a correlation on its bound (|ρ| = 1 − 3e-8) is a
	// parameter on the boundary of the parameter space; the observed
	// information of the estimates is then that of the constrained problem,
	// in the other parameters with those held where they are (as for ν on
	// a bound). These coordinates are left out of the Hessian (with the
	// correlations of an effect whose variance is zero, which are not
	// defined). In these coordinates the Hessian is well conditioned, so
	// that the result does not depend on the units or the zero of the
	// predictors; with every coordinate kept, the flat directions of the
	// boundary made the inverse, and the slope SE of a singular logistic
	// fit, depend on rounding (0.1604 against 0.1537 for the same model
	// with z and 120 + 30 z). For a zero variance of an intercept-only
	// term and for a correlation of ±1 this is the β block of the inverse
	// Hessian of glmer's deviance in (θ, β) with the zero Cholesky entry
	// held at 0 (lme4's coordinates are even functions of that entry, so
	// its direction drops out of the β block), and agrees with glmmTMB's
	// (bin_7201 of test_glmm_vcov: 0.12656 against 0.12658 and 0.12619);
	// glmer's own vcov() at such a fit is its conditional covariance.
	//
	// Gaussian models: the Henderson covariance is the covariance of the
	// GLS estimate, which is the one lme4 and lmerTest report. When the
	// joint Hessian is not positive definite, the Henderson covariance is
	// kept and the reason is put in the model's warning (it is too small).
	// Bayesian fits keep their former rule (random slopes only), which the
	// grid integration replaces anyway.
	bool has_random_slopes = false;
	for (intptr_t g = 0; g < G; g++) {
		if (lay.q[g] > 1) { has_random_slopes = true; break; }
	}

	// Local flags populated by the identifiability diagnostic below.
	// Default: optimistic.  Set to false when the model is structurally
	// unidentified (random slope aliased with random intercept).
	bool well_identified_flag = true;
	String identifiability_msg;

	// ── Structural identifiability check ──────────────────────────
	// The most common cause of weak identifiability in mixed models is
	// a random-slope predictor that is constant within every level of
	// its grouping factor.  Example: the formula `(1 + age | speaker)`
	// where `age` is a between-subject variable — every observation of
	// a given speaker has the same `age` value, so the random slope
	// `u_age` enters the linear predictor only through `u_age · age_i`
	// with constant age_i, which is aliased with the random intercept
	// `u_0i`.  The data therefore contain no information about σ²_age or
	// its correlation with σ²_0 beyond that about the variance of
	// u_0i + u_age · age_i: the likelihood is flat along a ridge, and a
	// frequentist fit stops at some point of it (other programs may stop
	// at another, with the same log-likelihood: −232.909803 in
	// Phonometrica, glmer and glmmTMB on the audit's dataset, with
	// different covariance parameters, audit A3b-F7); in a Bayesian fit
	// the position along the ridge is set by the priors. The optimizer
	// reports convergence either way; without an explicit diagnostic, the
	// user has no signal that the fit is non-informative in that
	// direction.
	//
	// This structural test inspects the design directly: for each
	// random-slope term, check whether its Z column is constant within
	// every level of the grouping factor.  It is deterministic (no FD
	// noise), catches the condition exactly, and does not depend on
	// prior strength.  Tolerance 1e-10 on the within-level range
	// handles floating-point exact-equality while letting any genuine
	// within-level variation pass.
	//
	// Applies to every mixed-model family (Gaussian, Poisson, NB, Beta,
	// binomial, Student) — the diagnostic is a property of the design,
	// not of the likelihood.
	if (has_random_slopes && G > 0)
	{
		for (intptr_t g = 0; g < G && well_identified_flag; g++)
		{
			if (lay.q[g] <= 1) continue;    // intercept-only group, no slopes
			const std::vector<intptr_t> &gi = *lay.group_indices[g];
			intptr_t J = lay.J[g];

			for (intptr_t t = 1; t < lay.q[g] && well_identified_flag; t++)
			{
				// Track min/max of slope term t's Z values within
				// each level of group g.
				std::vector<double> z_min(J, std::numeric_limits<double>::infinity());
				std::vector<double> z_max(J, -std::numeric_limits<double>::infinity());
				for (intptr_t i = 0; i < n; i++)
				{
					intptr_t j = gi[i];
					double z = lay.Z(g, i, t);
					if (z < z_min[j]) z_min[j] = z;
					if (z > z_max[j]) z_max[j] = z;
				}

				bool constant_within_all_levels = true;
				for (intptr_t j = 0; j < J; j++)
				{
					if (z_max[j] - z_min[j] > 1e-10) {
						constant_within_all_levels = false;
						break;
					}
				}

				if (constant_within_all_levels)
				{
					well_identified_flag = false;
					const String term = (t < (intptr_t) groups[g].term_names.size()) ? groups[g].term_names[t]
					                                                                  : String("slope");
					identifiability_msg = String::format(
						"The random slope '%s' by '%s' is for a predictor that is constant within every "
						"level of '%s', so it cannot be told apart from the random intercept: the variance "
						"of the random slope and its correlation with the intercept are not identified by "
						"the data. %s Remove the random slope, or give it a grouping factor within whose "
						"levels the predictor varies.",
						term.data(), groups[g].name.data(), groups[g].name.data(),
						priors ? "Their estimates are set by their priors alone."
						       : "The likelihood is the same all along a ridge of their values, and the "
						         "estimates reported are one point of it (other programs may report another "
						         "with the same log-likelihood).");
				}
			}
		}
	}

	// Every frequentist non-Gaussian mixed model (see above). Not Bayesian
	// fits: their covariance is that of the mixture over the grid
	// (inla_grid_integrate_pirls), and (β̂, θ̂) is no longer the mode of
	// this objective (audit A5a-F3: θ̂ is the mode of p(θ | y), β̂ the
	// conditional mode there).
	const bool joint_vcov = !is_gaussian && G > 0 && saved_theta.size() > 0 && !priors;
	String vcov_warning;
	if (joint_vcov)
	{
		intptr_t D_p2 = p + saved_theta.size();

		// Assemble φ̂ = [β̂, θ̂] — the point at which Phase 2 converged.
		Eigen::VectorXd phi_hat(D_p2);
		for (intptr_t i = 0; i < p; i++) phi_hat[i] = beta_hat[i];
		for (intptr_t i = 0; i < saved_theta.size(); i++) {
			phi_hat[p + i] = saved_theta[i];
		}

		LaplaceJointObjective joint_obj_vc{fam, Xm, ym, lay, n, p,
		                                    saved_n_chol, priors, coef_names, off_ptr};
		joint_obj_vc.last_u = final_inner.u;

		// The Hessian is taken in the optimiser's coordinates (joint_frame:
		// β through the centred and scaled columns of X, τ shifted, the box
		// of Phase 2), so that its steps are on the scale it is computed on
		// whatever the units of the predictors (audit A3b-F1: a step of 1e-3
		// in a coefficient per Hz is 0.3 SD of the predictor), then carried
		// back: θ = origin + J θ̃ with J constant, so H_θ⁻¹ = J H̃⁻¹ Jᵀ.
		FramedObjective<LaplaceJointObjective> framed_vc{joint_obj_vc, joint_frame};
		const Eigen::VectorXd t_hat = joint_frame.to_opt(phi_hat);

		// Boundary coordinates (frequentist fits): held where they are.
		std::vector<char> held(D_p2, 0);
		intptr_t n_held = 0;
		if (!priors)
		{
			constexpr double ON_BOUND = 1e-6;
			for (intptr_t g = 0; g < G; g++)
			{
				const intptr_t pos = joint_frame.group_pos[g], qg = joint_frame.group_q[g];
				std::vector<char> zero_var(qg, 0);
				for (intptr_t t = 0; t < qg; t++)
				{
					const intptr_t k = pos + t;
					if (t_hat[k] <= joint_frame.box.lo[k] + ON_BOUND) { zero_var[t] = 1; held[k] = 1; }
				}
				// ω of the stick-breaking factor, in the order (i, j), j < i.
				intptr_t w = 0;
				for (intptr_t i = 1; i < qg; i++)
				{
					for (intptr_t j = 0; j < i; j++, w++)
					{
						const intptr_t k = joint_frame.omega[g][w];
						if (zero_var[i] || zero_var[j] || std::abs(t_hat[k]) >= OMEGA_BOX - ON_BOUND) held[k] = 1;
					}
				}
			}
			// Negative binomial θ on its upper bound (a fit of the Poisson
			// limit, where the likelihood is flat in log θ): held, so that
			// the covariance is that of the Poisson-limit model.
			if (theta_on_bound) held[p + saved_n_chol] = 1;
			for (intptr_t k = 0; k < D_p2; k++) n_held += held[k];
		}
		std::vector<intptr_t> free_idx;
		for (intptr_t k = 0; k < D_p2; k++) if (!held[k]) free_idx.push_back(k);
		const intptr_t nf = (intptr_t) free_idx.size();

		// The objective in the free coordinates, the others held at t̂.
		struct HeldObjective
		{
			const FramedObjective<LaplaceJointObjective> &f;
			const Eigen::VectorXd &base;
			const std::vector<intptr_t> &idx;
			double eval(const Eigen::VectorXd &x) const
			{
				Eigen::VectorXd t = base;
				for (size_t a = 0; a < idx.size(); a++) t[idx[a]] = x[(intptr_t) a];
				return f.eval(t);
			}
		};
		HeldObjective held_obj{framed_vc, t_hat, free_idx};
		Eigen::VectorXd x_hat(nf);
		Box box_free;
		box_free.lo.resize(nf);
		box_free.hi.resize(nf);
		for (intptr_t a = 0; a < nf; a++)
		{
			x_hat[a] = t_hat[free_idx[a]];
			box_free.lo[a] = joint_frame.box.lo[free_idx[a]];
			box_free.hi[a] = joint_frame.box.hi[free_idx[a]];
		}
		// Steps of 1 % of the conditional standard error of each fixed
		// effect, 1e-3 · max(|t|, 1) for the other coordinates
		// (compute_fd_hessian_scaled; audit A7-F8). The objective is
		// computed to rounding (Newton's steps in solve_u_given_beta), so
		// that the second differences are not dominated by the error of
		// the inner solve: on the audit's Student-t model, SEs agree within
		// 1e-5 with steps of 0.3 % and 0.1 % and with Richardson's
		// extrapolation, and with glmmTMB's within 2e-5.
		joint_obj_vc.n_laplace_exact = joint_obj_vc.n_laplace_fallback = 0;
		intptr_t n_beta_free = 0;
		for (intptr_t a = 0; a < nf; a++) if (free_idx[a] < p) n_beta_free++;
		Eigen::MatrixXd H_free = compute_fd_hessian_scaled(held_obj, x_hat, 1e-2, n_beta_free, &box_free);
		const bool laplace_switched = joint_obj_vc.n_laplace_exact > 0 && joint_obj_vc.n_laplace_fallback > 0;
		Eigen::LDLT<Eigen::MatrixXd> ldlt_full(H_free);
		bool joint_ok = false;
		if (H_free.allFinite() && ldlt_full.info() == Eigen::Success && ldlt_full.isPositive())
		{
			Eigen::MatrixXd Hinv_free = ldlt_full.solve(Eigen::MatrixXd::Identity(nf, nf));
			Eigen::MatrixXd Hinv = Eigen::MatrixXd::Zero(D_p2, D_p2);
			for (intptr_t a = 0; a < nf; a++)
				for (intptr_t c = 0; c < nf; c++) Hinv(free_idx[a], free_idx[c]) = Hinv_free(a, c);
			const Eigen::MatrixXd J = joint_frame.jacobian();
			Hinv = J * Hinv * J.transpose();
			if (Hinv.allFinite())
			{
				Eigen::MatrixXd vcov_full = Hinv.topLeftCorner(p, p);
				bool ok = true;
				for (intptr_t i = 0; i < p; i++) {
					double v = vcov_full(i, i);
					if (!std::isfinite(v) || v <= 0) { ok = false; break; }
				}
				if (ok)
				{
					vcov = std::move(vcov_full);
					joint_ok = true;
				}
			}
		}
		// Otherwise the Henderson covariance computed above is kept, and the
		// model says so (never silently: audit A3b-F2).
		if (joint_ok && laplace_switched && !priors)
		{
			// The function differentiated is not smooth there: say so.
			vcov_warning = String(
				"The Laplace approximation of the log-likelihood uses the observed information of the random "
				"effects where it is positive definite and the working weights of the fit elsewhere, and it "
				"changed from one to the other close to the estimates (an observation far in the tail of the "
				"distribution makes the observed information of its level indefinite): the log-likelihood is "
				"not smooth there, and the standard errors of the fixed effects, computed from its curvature, "
				"may be inaccurate.");
		}
		if (!joint_ok && !priors)
		{
			vcov_warning = String(
				"The Hessian of the log-likelihood in all the parameters is not positive definite at the "
				"estimates, so the standard errors of the fixed effects are computed given the variance "
				"parameters (the conditional covariance, lme4's vcov(use.hessian = FALSE)): they do not take "
				"the uncertainty of the variance parameters into account and are too small.");
		}
	}

	// ── Build the Model ─────────────────────────────────────────────

	Model model;
	model.family = fam.name;
	model.link = fam.link_name;
	model.theta = fam_used.theta;
	model.phi = fam_used.phi;
	model.sigma = fam_used.sigma;
	model.nu = fam_used.nu;
	model.nobs = n;
	model.nfixed = p;
	model.y = y;
	model.X = X;

	model.beta = Array<double>(p, 0.0);
	model.se = Array<double>(p, 0.0);
	model.stat = Array<double>(p, 0.0);
	model.p = Array<double>(p, 0.0);


	// Store full variance-covariance matrix of fixed effects
	{
		model.vcov = Array<double>(p, p, 0.0);
		for (intptr_t i = 0; i < p; i++) {
			for (intptr_t j = 0; j < p; j++) {
				model.vcov(i, j) = vcov(i, j);
			}
		}
	}

	// ── Reference distribution of the Wald tests ─────────────────
	//
	// (Audit A3a-F4.) Gaussian mixed models (frequentist): a t distribution
	// with Satterthwaite's degrees of freedom, as lmerTest (see
	// satterthwaite_setup). Every other mixed model, and the models of the
	// other families without random effects that this engine fits: the
	// standard normal (Wald z), as glmmTMB and glmer; coef_df is then +∞.
	const bool use_satterthwaite = is_gaussian && G > 0 && !priors;
	String satt_warning;
	if (use_satterthwaite)
	{
		SatterthwaiteSetup satt;
		if (!invalid_end && beta_hat.allFinite())
			satt = satterthwaite_setup(L_final, sigma2, Xm, ym, lay, n, p, off_ptr, reml_active);
		if (satt.ok)
		{
			const intptr_t k = satt.A.rows();
			model.satt_varpar = Array<double>(k, k, 0.0);
			for (intptr_t a = 0; a < k; a++)
				for (intptr_t b = 0; b < k; b++) model.satt_varpar(a, b) = satt.A(a, b);
			model.satt_jacobian = Array<double>(p * p, k, 0.0);
			for (intptr_t a = 0; a < k; a++)
				for (intptr_t i = 0; i < p; i++)
					for (intptr_t j = 0; j < p; j++) model.satt_jacobian(i * p + j, a) = satt.jac[a](i, j);
			satt_warning = satt.warning;
		}
		else
		{
			satt_warning = String("The Satterthwaite degrees of freedom could not be computed (the log-likelihood "
			                      "or its derivatives in the variance parameters are not available at the estimates), "
			                      "so no p-values are given for the fixed effects.");
		}
	}
	model.nfixed = p;
	model.coef_df = Array<double>(p, std::numeric_limits<double>::infinity());

	for (intptr_t i = 0; i < p; i++)
	{
		model.beta[i] = beta_hat[i];
		double var_i = vcov(i, i);
		// A variance that cannot be computed gives an SE, a statistic and a
		// p-value of NaN, not 0, 0 and 1 (audit A3b-F4).
		if (std::isfinite(var_i) && var_i > 0 && std::isfinite(model.beta[i]))
		{
			model.se[i] = std::sqrt(var_i);
			model.stat[i] = model.beta[i] / model.se[i];
			if (use_satterthwaite)
			{
				// NaN when it cannot be computed: then so is the p-value
				// (a df that was not computed is never used).
				std::vector<double> e((size_t) p, 0.0);
				e[(size_t) i] = 1.0;
				const double df = model.satterthwaite_df(e.data());
				model.coef_df[i] = df;
				if (std::isfinite(df) && df > 0)
				{
					boost::math::students_t_distribution<double> tdist(df);
					model.p[i] = 2.0 * boost::math::cdf(boost::math::complement(tdist, std::abs(model.stat[i])));
				}
				else
				{
					model.p[i] = std::numeric_limits<double>::quiet_NaN();
				}
			}
			else
			{
				model.p[i] = two_sided_p(model.stat[i], std::numeric_limits<double>::infinity());
			}
		}
		else
		{
			model.se[i] = std::numeric_limits<double>::quiet_NaN();
			model.stat[i] = std::numeric_limits<double>::quiet_NaN();
			model.p[i] = std::numeric_limits<double>::quiet_NaN();
			if (use_satterthwaite) model.coef_df[i] = std::numeric_limits<double>::quiet_NaN();
		}
	}
	if (priors) model.coef_df = Array<double>();

	model.fitted = Array<double>(n, 0.0);
	model.residuals = Array<double>(n, 0.0);
	for (intptr_t i = 0; i < n; i++)
	{
		model.fitted[i] = final_inner.mu[i];
		model.residuals[i] = ym[i] - final_inner.mu[i];
	}

	if (is_gaussian)
	{
		model.rse = std::sqrt(sigma2);
	}
	// df_residual is set consistently for all families.  For mixed models,
	// this is not the "true" residual degrees of freedom (which would need
	// to account for random-effects shrinkage via edf), but rather the same
	// n − p convention that lme4 reports for GLMMs.  Keeping it populated
	// means the `model.df` scripting key returns a sensible value for both
	// Gaussian and non-Gaussian mixed models.
	model.df_residual = n - p;

	for (intptr_t g = 0; g < G; g++)
	{
		RandomEffectGroup reg;
		reg.group_name = groups[g].name;
		reg.nlevels = groups[g].nlevels;
		reg.level_names = groups[g].levels;

		intptr_t qg = lay.q[g];

		// Term names from the GroupingInfo (e.g. "Intercept", "vowel[i]", "vowel[u]")
		reg.term_names = groups[g].term_names;

		// Covariance matrix D_g: from D_inv_final (non-Gaussian/Cholesky path)
		// or from scalar sigma2_u (Gaussian intercept-only path).
		Eigen::MatrixXd D_g;
		if (!D_inv_final.empty())
		{
			// Invert D_inv to get D (small matrix, at most q × q), and carry
			// it back to the user's columns: D = T D̃ Tᵀ (see re_T).
			D_g = re_T[g] * D_final[g] * re_T[g].transpose();
		}
		else
		{
			// Gaussian scalar path: diagonal covariance
			D_g = Eigen::MatrixXd::Zero(qg, qg);
			D_g(0, 0) = sigma2_u[g];
		}

		// Variance for each term (diagonal of D_g)
		for (intptr_t t = 0; t < qg; t++) {
			reg.variance.append(D_g(t, t));
		}

		// Cholesky factor (packed lower triangle) for the covariance display.
		// A covariance carried back from transformed columns can be
		// numerically singular (a correlation of ±(1 − 1e-10) when the
		// predictor's zero is far from the data); the factor is then taken
		// from a matrix whose eigenvalues are floored at 1e-14 of the largest.
		Eigen::LLT<Eigen::MatrixXd> llt(D_g);
		if (llt.info() != Eigen::Success)
		{
			Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(D_g);
			Eigen::VectorXd ev = eig.eigenvalues();
			const double floor_ev = 1e-14 * std::max(ev.cwiseAbs().maxCoeff(), 1e-300);
			ev = ev.cwiseMax(floor_ev);
			llt.compute(eig.eigenvectors() * ev.asDiagonal() * eig.eigenvectors().transpose());
		}
		Eigen::MatrixXd L_out = llt.matrixL();
		for (intptr_t r = 0; r < qg; r++) {
			for (intptr_t c = 0; c <= r; c++) {
				reg.cov_chol.append(L_out(r, c));
			}
		}

		// Conditional modes: u[j*q + t] for each level j and term t, carried
		// back to the user's columns: u = T ũ (see re_T).
		for (intptr_t j = 0; j < lay.J[g]; j++) {
			Eigen::VectorXd uj = re_T[g] * final_inner.u.segment(lay.offset[g] + j * qg, qg);
			for (intptr_t t = 0; t < qg; t++) {
				reg.conditional_modes.append(uj[t]);
			}
		}

		// Z design info for simulation-based diagnostics (DHARMa-style scaled residuals).
		// This is transient fitting-time data; not serialised.
		reg.nterms = groups[g].nterms;
		reg.indices = groups[g].indices;
		reg.Z_design = groups[g].Z_design;

		model.random_effects.append(std::move(reg));
	}

	model.loglik = invalid_end ? std::numeric_limits<double>::quiet_NaN() : -final_inner.laplace_nll;
	model.mode_objective = saved_mode_objective;

	// ── Student-t Laplace correction: hybrid exact / Fisher-info ──
	//
	// final_inner.laplace_nll was computed inside solve_u_given_beta /
	// solve_pirls using IRLS / Fisher-information weights for the outer
	// ½ log|H_uu| Laplace term. For Student-t we recompute that term
	// with the hybrid helper (exact observed-Hessian weights where the
	// resulting H_uu is PD, Fisher-info fallback otherwise). This
	// matches glmmTMB / TMB.
	//
	// Coordination invariant. The same hybrid correction is applied at
	// three sites:
	//   (1) PirlsObjective::eval        (outer frequentist optimizer, ~2048)
	//   (2) LaplaceJointObjective::eval (Phase 2 joint optimizer,    ~2207)
	//   (3) eval_pirls_grid_point       (Bayesian CCD grid,          ~3287)
	// Because the optimizer (1) already minimises the hybrid-Laplace
	// surface, delta_nll computed here is ≈ 0 at convergence — this
	// block is a no-op when the fit converged from PirlsObjective.
	// It is retained for two reasons:
	//
	//   a. Safety net. Any code path that constructs final_inner
	//      directly via solve_u_given_beta (i.e. without going through
	//      PirlsObjective on the outer loop) gets the correction
	//      applied here. Without this block, such a path would report
	//      a logLik on the IRLS surface even though the optimizer
	//      converged on the hybrid surface.
	//
	//   b. Reporting. We need to populate model.laplace_method with
	//      which weight form was usable at the converged μ̂ (Exact vs
	//      FisherInfo); the hybrid helper returns this via out_method.
	//
	// If any of the three sites above is modified, all three must be
	// updated together — they must apply the same Laplace correction
	// at the same converged μ̂, or the optimizer's MLE and the reported
	// logLik will disagree (the bug fixed in [Student-t Laplace fix]).
	// The inner û iteration is unchanged: it always uses IRLS weights
	// for stability; only the outer ½ log|H_uu| was ever in question.
	if (fam.name == "student" && lay.J_total > 0)
	{
		// Recompute the IRLS log_det at the converged μ, so we know
		// what to subtract from final_inner.laplace_nll.
		Eigen::VectorXd w_irls(n);
		for (intptr_t i = 0; i < n; i++) {
			double r = ym[i] - final_inner.mu[i];
			w_irls[i] = (fam_used.nu + 1.0)
			           / (fam_used.nu * fam_used.sigma * fam_used.sigma + r * r);
		}
		double log_det_irls = full_log_det_H(w_irls, D_inv_final, lay, n);

		LaplaceMethod method;
		double log_det_hybrid = student_full_log_det_H_hybrid(
			ym, final_inner.mu, fam_used.sigma, fam_used.nu,
			D_inv_final, lay, n, method);

		// Replace the Laplace term: -½ log_det_irls + ½ log_det_hybrid
		double delta_nll = 0.5 * (log_det_hybrid - log_det_irls);
		model.loglik -= delta_nll;

		model.laplace_method = (method == LaplaceMethod::Exact)
		                        ? String("exact")
		                        : String("fisher_info");
	}
	else if (!final_inner.laplace_method.empty())
	{
		// Beta, negative binomial: solve_u_given_beta already used the observed information
		// (or its Fisher fallback) in ½ log|H_uu|; just report which.
		model.laplace_method = final_inner.laplace_method;
	}

	// The method is recorded before the information criteria are computed,
	// so that they never depend on the order of these statements (audit
	// A3a-F5; nparams() counts the fixed effects under ML and REML alike).
	model.method = reml_active ? Method::REML : Method::ML;
	model.compute_information_criteria();

	model.niter = niter;
	model.converged = converged;
	model.optimizer = optimizer_used;
	model.well_identified = well_identified_flag;
	model.fit_warning = identifiability_msg;
	if (gauss_digits_lost) model.well_identified = false;

	// Student t with ν on a bound (see the check before the standard
	// errors): ν is not estimated there.
	if (nu_on_bound != 0)
	{
		model.well_identified = false;
		String msg;
		if (nu_bound_not_optimal)
		{
			msg = String::format(
				"The fit stopped on the bound nu = %g although the likelihood still increases "
				"inside it: the estimates are not a maximum and the fit is reported as not converged.",
				nu_on_bound < 0 ? NU_MIN : NU_MAX);
		}
		else if (nu_on_bound < 0)
		{
			msg = String::format(
				"The degrees of freedom are at the lower bound of the model (nu = %g): the residuals "
				"have heavier tails than a Student t with finite variance allows, so nu is not "
				"estimated and the scale sigma is inflated to compensate.", NU_MIN);
		}
		else
		{
			msg = String::format(
				"The degrees of freedom are at the upper bound of the model (nu = %g): the residuals "
				"show no evidence of tails heavier than Gaussian, so nu is not estimated and the "
				"model is in effect a Gaussian regression.", NU_MAX);
		}
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}

	// Negative binomial with θ on its upper bound (see the check before the
	// standard errors): a fit of the Poisson limit.
	if (theta_on_bound)
	{
		model.well_identified = false;
		String msg = theta_bound_not_optimal
		    ? String::format("The fit stopped on the bound theta = %g although the likelihood still increases inside "
		                     "it: the estimates are not a maximum and the fit is reported as not converged.",
		                     NB_THETA_MAX)
		    : negbin_theta_bound_warning(model.fitted.size() > 0
		                                 ? *std::max_element(model.fitted.begin(), model.fitted.end()) : 0.0);
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}

	// ── Boundary (singular) fits ────────────────────────────────────
	//
	// (Audit A3a-F3, A3b-F5.) The maximum of the likelihood is on the
	// boundary of the parameter space with positive probability: a variance
	// of zero, or a correlation of ±1 (more generally, a covariance matrix
	// of a grouping factor that is singular). The likelihood is well
	// defined there and the fit is a valid one, but a simpler random-
	// effects structure describes the data as well, and the parameters
	// along the boundary (e.g. the correlation of a zero-variance effect)
	// are not determined. lme4 reports such a fit with the message
	// "boundary (singular) fit"; so does this check, which is made for
	// frequentist fits only (a posterior mode is not on a boundary).
	//
	// An SD is taken as zero when the effect of its column, SD × RMS of
	// the column (of the centred and scaled column the fit works on, see
	// re_T), is below 1e-4 of the residual SD (Gaussian, Student t) or of 1
	// on the link scale (other families): unlike lme4's isSingular, which
	// tests the diagonal of the relative factor θ (SD/σ for a scalar term),
	// this depends neither on the unit of a slope predictor nor on where its
	// zero lies. A correlation matrix is singular when its
	// smallest eigenvalue is below 1e-6 (|ρ| > 1 − 5e-7 for two effects).
	// The optimiser moves boundary estimates onto the bounds of its box
	// (checked_optimize, rule 4), far beyond both thresholds.
	if (!priors && G > 0 && !invalid_end)
	{
		const double ref_sd = is_gaussian ? std::sqrt(sigma2)
		                    : (fam.name == "student") ? fam_used.sigma : 1.0;
		String sing;
		auto add = [&](const String &part) {
			sing.append(sing.empty() ? String("") : String("; "));
			sing.append(part);
		};
		for (intptr_t g = 0; g < G; g++)
		{
			const auto &re = model.random_effects[g];
			const intptr_t qg = lay.q[g];
			auto term = [&](intptr_t t) {
				return (t < re.term_names.size()) ? re.term_names[t] : String("term");
			};
			// The test is made on the covariance of the columns the fit
			// works on (see re_T: centred and scaled), so that it depends
			// neither on the unit of a slope predictor nor on where its zero
			// lies; the effects are named in the user's terms.
			const Eigen::MatrixXd &D_t = D_final[g];
			std::vector<intptr_t> live;   // terms whose SD is not zero
			for (intptr_t t = 0; t < qg; t++)
			{
				const double effect = std::sqrt(std::max(D_t(t, t), 0.0)) * z_rms[g][t];
				if (effect >= 1e-4 * ref_sd)
				{
					live.push_back(t);
				}
				else if (t == 0 && re_centred[g])
				{
					// The intercept of a centred term is the effect at the mean
					// of the slope predictors: it is the user's intercept that
					// is then a linear function of the slopes.
					add(String::format("the random intercept by '%s' is a linear function of its random slopes "
					                   "(its variance at the mean of the slope predictors is estimated as zero)",
					                   re.group_name.data()));
				}
				else
				{
					add(String::format("the standard deviation of the random effect '%s' by '%s' is estimated as zero",
					                   term(t).data(), re.group_name.data()));
				}
			}
			if (live.size() < 2) continue;

			const intptr_t m = (intptr_t) live.size();
			Eigen::MatrixXd R(m, m);
			for (intptr_t a = 0; a < m; a++)
				for (intptr_t b = 0; b < m; b++)
					R(a, b) = D_t(live[a], live[b]) / std::sqrt(D_t(live[a], live[a]) * D_t(live[b], live[b]));
			Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(R, Eigen::EigenvaluesOnly);
			if (eig.info() != Eigen::Success || !(eig.eigenvalues().minCoeff() >= 1e-6))
			{
				// Named pairs: the correlations the user sees (of the
				// reported covariance matrix) that are ±1.
				const Eigen::MatrixXd &D_u = re_T[g] * D_t * re_T[g].transpose();
				bool named = false;
				for (intptr_t a = 0; a < m; a++)
				{
					for (intptr_t b = a + 1; b < m; b++)
					{
						const double rho_u = D_u(live[a], live[b]) / std::sqrt(D_u(live[a], live[a]) * D_u(live[b], live[b]));
						if (std::abs(rho_u) > 0.9999)
						{
							add(String::format("the correlation between the random effects '%s' and '%s' by '%s' is estimated as %s1",
							                   term(live[a]).data(), term(live[b]).data(), re.group_name.data(),
							                   rho_u > 0 ? "+" : "-"));
							named = true;
						}
					}
				}
				if (!named)
				{
					add(String::format("the correlation matrix of the random effects by '%s' is singular (the random "
					                   "effects are linearly dependent)", re.group_name.data()));
				}
			}
		}
		if (!sing.empty())
		{
			String msg("Boundary (singular) fit: ");
			msg.append(sing);
			msg.append(String(". The maximum of the likelihood lies on the boundary of the parameter space: a simpler "
			                  "random-effects structure fits the data as well, and the parameters of the effects named "
			                  "here are not determined by the data."));
			if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
			model.fit_warning.append(msg);
			// The manual defines well_identified as "no degenerate variance
			// components or boundary estimates were detected".
			model.well_identified = false;
		}
	}

	// Satterthwaite's df: a Hessian that was not positive definite, or no
	// df at all (see satterthwaite_setup).
	if (!satt_warning.empty())
	{
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(satt_warning);
	}
	// Non-Gaussian: the joint Hessian was not positive definite and the
	// conditional covariance was kept (see the full Laplace vcov above).
	if (!vcov_warning.empty())
	{
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(vcov_warning);
		model.well_identified = false;
	}

	// ── Non-convergence ─────────────────────────────────────────────
	//
	// A fit that did not converge always says why (audit A3b-F5).
	// (A Student-t fit stopped on a bound of ν with the likelihood still
	// increasing inside already says so above.)
	if (!converged && !nu_bound_not_optimal)
	{
		String msg("The optimizer did not converge: ");
		msg.append(nonconv_reason.empty()
		           ? String("it stopped before reaching a maximum of the likelihood")
		           : nonconv_reason);
		msg.append(String(". The estimates are those of the best point found and may be unreliable."));
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}


	// Surface a warning if REML was requested but not used. The warning is
	// prepended so it appears even when an identifiability warning is also
	// present.
	if (reml_requested && !reml_active)
	{
		String reason;
		if (priors != nullptr)
			reason = "Bayesian estimation uses ML internally";
		else if (!is_gaussian)
			reason = "REML applies to Gaussian models only";
		else if (groups.empty())
			reason = "REML applies to mixed-effects models only (no random effects in formula)";
		else
			reason = "REML is not applicable in this configuration";

		String warn = String::format(
			"REML requested but fit used ML: %s.", reason.data());
		if (!model.fit_warning.empty()) {
			warn.append(String("\n"));
			warn.append(model.fit_warning);
			model.fit_warning = std::move(warn);
		} else {
			model.fit_warning = std::move(warn);
		}
	}

	// ── Bayesian posterior ──────────────────────────────────────────
	//
	// When priors are supplied, run INLA grid integration over the
	// hyperparameters to get mixture-of-Gaussians posteriors for β
	// and marginal posteriors for variance components.
	//   - Gaussian: θ = (chol_params, log σ)
	//   - Non-Gaussian: θ = (chol_params, [log disp...])

	if (priors)
	{
		model.estimation = Estimation::Bayesian;
		model.priors = *priors;

		if (is_gaussian && saved_theta.size() > 0 && G > 0)
		{
			GaussianCholObjective gauss_obj{Xm, ym, lay, n, p,
			                                 saved_n_chol, priors, coef_names, off_ptr};
			inla_grid_integrate_gaussian(model, gauss_obj, saved_theta,
			                              Xm, ym, lay, n, p, saved_n_chol,
			                              priors, coef_names, off_ptr);
		}
		else if (!is_gaussian && saved_theta.size() > 0 && G > 0)
		{
			PirlsObjective pirls_obj{fam, Xm, ym, lay, n, p,
			                          saved_beta_init, saved_n_chol, priors, coef_names, off_ptr};
			// Warm-start û from the joint optimizer's converged value
			// (final_inner.u, populated above by solve_u_given_beta).
			// Without this, both compute_fd_hessian and the per-grid-point
			// solve_pirls calls cold-start at u=0, which on binomial GLMMs
			// with strong random effects overshoots to a non-mode point —
			// inflating the FD Hessian (eigenvalues ~1e17 observed) so
			// T = 1/√λ collapses to 0, all grid points degenerate to θ*,
			// and conditional β̂(θ_k) lands at the overshoot mode rather
			// than the true MAP.  See the declaration of phase2_warm_u.
			inla_grid_integrate_pirls(model, pirls_obj, saved_theta,
			                           fam, Xm, ym, lay, n, p, saved_n_chol,
			                           saved_beta_init, priors, coef_names, off_ptr,
			                           final_inner.u);
		}
		else if (!is_gaussian && saved_theta.size() > 0 && G == 0)
		{
			// Fixed-effects-only Bayesian non-Gaussian (Student-t, NB, Beta).
			// The INLA paths above are gated on G > 0 because the CCD grid
			// integrates over (chol_params, log dispersion) — for G == 0
			// chol_params is empty and the grid would be 1-D (NB/Beta) or
			// 2-D (Student-t) over log-dispersion only.
			//
			// Rather than degenerate inla_grid_integrate_pirls, run a
			// dedicated joint Laplace approximation on φ = [β, log disp]
			// directly (see no_re_bayesian_laplace for details). This
			// fixes the WAIC dispersion-fixed bug — previously
			// bayesian_summaries() in fitting.cpp drew β samples but read
			// model.sigma / model.nu / model.theta / model.phi unchanged
			// across all S draws, undercounting p_waic by the number of
			// dispersion params.
			no_re_bayesian_laplace(model, fam, Xm, ym, lay, n, p,
			                        saved_n_chol, saved_theta, beta_hat,
			                        priors, coef_names, off_ptr);
			// On success, model.posterior_mean is now non-empty, which
			// short-circuits fitting.cpp:1657's bayesian_summaries fallback.
			// On failure (Hessian non-PD), we leave model.posterior_mean
			// empty so fitting.cpp falls back to the previous β-only WAIC
			// (with the documented underestimate). This preserves at-least
			// existing behaviour rather than silently producing nothing.
		}
	}

	if (!offset.empty()) model.offset = offset;

	return model;
}


// =====================================================================
// mixed_model_multistart: orchestration wrapper for multi-start fits
// =====================================================================
//
// For families like Student-t where the inner û-problem is non-log-concave,
// a single PIRLS run from a deterministic start can converge to a local —
// not global — minimum of the marginal Laplace NLL. This wrapper runs the
// optimization from N different starting points and returns the deepest
// converged fit.
//
// Perturbation strategy (Student only): vary initial σ and ν, the two
// parameters most directly responsible for whether the inner problem is
// heavy-tailed (small ν) or near-Gaussian (large ν). Other families pass
// through to single-start.
//
// Default policy: Student-t gets n_starts = 4 unless the caller overrides;
// other families always run single-start (n_starts ≤ 1 short-circuits to a
// direct mixed_model() call).
//
// Diagnostic: if multiple starts converge to *different* basins (Laplace
// NLL spread > 0.01), or if any start fails, a summary is appended to
// model.fit_warning.
//
// A start that ends with ν on a bound of [NU_MIN, NU_MAX] while the
// objective still decreases inwards is reported by mixed_model() as not
// converged, and is therefore a failed start here, not a basin. (Before
// the optimisers were given the bounds on log ν, such starts stopped on
// the flat clamped region below log 2 and showed up as a second "basin"
// whose log-likelihood was the profile at ν = 2: audit A1-F1.)

Model mixed_model_multistart(const Array<double> &y, const Array<double> &X,
                              const std::vector<GroupingInfo> &groups, const Family &fam,
                              FittingCallback progress,
                              const PriorSpec *priors,
                              const Array<String> *coef_names,
                              int max_iter,
                              const Array<double> &offset,
                              const FitOptions &opts)
{
	int n_starts = opts.n_starts;
	bool is_student = (fam.name == "student");

	// Family-specific defaults: Student-t gets multi-start by default.
	if (n_starts == 0) {
		n_starts = is_student ? 4 : 1;
	}
	// Multi-start currently has no perturbation strategy for non-Student
	// families. Silently clamp.
	if (!is_student) {
		n_starts = 1;
	}
	if (n_starts < 1) n_starts = 1;

	// Fast path: no multi-start. Exact pre-existing behavior.
	if (n_starts == 1) {
		return mixed_model(y, X, groups, fam, progress,
		                    priors, coef_names, max_iter, offset, nullptr,
		                    opts.method.value_or(Method::ML));
	}

	// ── Perturbation table for Student-t ─────────────────────────────
	// Index 0 is always the unperturbed default (matches single-start
	// behavior byte-for-byte). Indices 1..n_starts-1 vary ν across the
	// regime that matters: from heavy-tailed (ν≈3) to near-Gaussian
	// (ν≈30). σ is co-derived from the residual-variance formula at
	// each ν, so explicit σ overrides are not used here.
	std::vector<double> nu_grid;
	nu_grid.push_back(0.0);   // sentinel: index 0 = no override
	if (n_starts >= 2) nu_grid.push_back(3.0);
	if (n_starts >= 3) nu_grid.push_back(10.0);
	if (n_starts >= 4) nu_grid.push_back(30.0);
	// For n_starts > 4, fill remaining slots by interpolating between
	// 3 and 60 — diminishing returns but available for users who ask.
	for (int k = 5; k <= n_starts; k++) {
		double t = double(k - 4) / double(std::max(n_starts - 4, 1));
		nu_grid.push_back(3.0 + t * 57.0);
	}

	// What the starts are compared by: the log-likelihood the fit maximises
	// (frequentist), or, for a Bayesian fit, minus the objective at its mode
	// (the posterior of the hyperparameters with the coefficients integrated
	// out, Model::mode_objective; its loglik is not the function maximised:
	// audit A5a-F3). "loglik" below is that criterion.
	auto criterion = [priors](const Model &m) {
		return (priors && std::isfinite(m.mode_objective)) ? -m.mode_objective : m.loglik;
	};

	struct StartResult {
		Model model;
		bool succeeded = false;
		double loglik = -std::numeric_limits<double>::infinity();
		double nu_init = 0;
	};
	std::vector<StartResult> results(n_starts);

	int n_succ = 0;
	for (int k = 0; k < n_starts; k++)
	{
		InitOverrides ov;
		ov.phase2_student = opts.phase2_student;
		if (k > 0) {
			ov.has_nu_init = true;
			ov.nu_init = nu_grid[k];
		}
		results[k].nu_init = (k == 0) ? 5.0 : nu_grid[k];

		try {
			Model m = mixed_model(y, X, groups, fam,
			                       (k == 0) ? progress : nullptr,
			                       priors, coef_names, max_iter, offset,
			                       k == 0 ? nullptr : &ov,
			                       opts.method.value_or(Method::ML));
			if (m.converged && std::isfinite(criterion(m))) {
				results[k].model = std::move(m);
				results[k].loglik = criterion(results[k].model);
				results[k].succeeded = true;
				n_succ++;
			}
		}
		catch (std::exception &) {
			// Leave results[k].succeeded = false. Continue to next start.
		}
	}

	if (n_succ == 0) {
		throw error("All % multi-start fits failed; the model could not be fitted "
		             "from any tested starting point.", n_starts);
	}

	// Pick best (highest logLik = lowest Laplace NLL).
	int best_k = -1;
	double best_ll = -std::numeric_limits<double>::infinity();
	for (int k = 0; k < n_starts; k++) {
		if (results[k].succeeded && results[k].loglik > best_ll) {
			best_ll = results[k].loglik;
			best_k = k;
		}
	}

	// Cluster successes into basins. Two starts are in the same basin
	// if their logLiks differ by less than basin_tol.
	constexpr double basin_tol = 0.01;
	double min_ll = best_ll, max_ll = best_ll;
	for (int k = 0; k < n_starts; k++) {
		if (results[k].succeeded) {
			min_ll = std::min(min_ll, results[k].loglik);
			max_ll = std::max(max_ll, results[k].loglik);
		}
	}
	int n_basins;
	{
		std::vector<double> sorted_lls;
		for (int k = 0; k < n_starts; k++) {
			if (results[k].succeeded) sorted_lls.push_back(results[k].loglik);
		}
		std::sort(sorted_lls.begin(), sorted_lls.end());
		n_basins = sorted_lls.empty() ? 0 : 1;
		for (size_t i = 1; i < sorted_lls.size(); i++) {
			if (sorted_lls[i] - sorted_lls[i - 1] > basin_tol) n_basins++;
		}
	}

	Model best = std::move(results[best_k].model);

	// ── Diagnostic polish pass (opt-in) ──────────────────────────────
	// Re-fit from the converged best with tighter gradient tolerance
	// and FD step. If FD noise was the convergence bottleneck, this
	// will move the loglik. If it doesn't move, the optimum is genuinely
	// at the FD-noise-floor of the function value, not the gradient.
	double polish_delta = 0.0;
	bool polish_attempted = false;
	bool polish_succeeded = false;
	if (opts.polish && is_student) {
		polish_attempted = true;
		InitOverrides polish_ov;
		polish_ov.has_sigma_init = true;
		polish_ov.sigma_init = best.sigma;
		polish_ov.has_nu_init = true;
		polish_ov.nu_init = best.nu;
		polish_ov.tight_tolerance = true;
		polish_ov.phase2_student = opts.phase2_student;

		try {
			Model polished = mixed_model(y, X, groups, fam, nullptr,
			                              priors, coef_names, max_iter, offset,
			                              &polish_ov);
			if (polished.converged && std::isfinite(criterion(polished))) {
				polish_delta = criterion(polished) - criterion(best);
				if (criterion(polished) > criterion(best)) {
					// Polish improved on the multi-start best.
					best = std::move(polished);
				}
				polish_succeeded = true;
			}
		}
		catch (std::exception &) {
			// Polish failed; keep the unpolished best. We'll note this
			// in fit_warning below.
		}
	}

	// Attach the diagnostic summary when it says something about the fit:
	// several distinct maxima, or when asked for (report_starts, polish).
	// Starts that did not converge (for instance one that stopped on a bound
	// of ν with the likelihood still rising inside, audit A1-F1) are not a
	// problem of the selected fit, and a healthy fit has no warning (audit
	// A1-F11).
	bool emit_summary = (n_basins > 1) || opts.report_starts || polish_attempted;
	if (emit_summary) {
		String msg;
		msg.append(String::format(
			"Multi-start fit: %d of %d starts converged; %d distinct basin(s); "
			"logLik range [",
			n_succ, n_starts, n_basins));
		msg.append(String::format("%.4f", min_ll));
		msg.append(String(", "));
		msg.append(String::format("%.4f", max_ll));
		msg.append(String("]; selected start "));
		msg.append(String::format("%d (initial nu = %.1f).",
			best_k, results[best_k].nu_init));

		if (polish_attempted) {
			if (polish_succeeded) {
				msg.append(String::format(
					" Polish: ΔlogLik = %+.4f.", polish_delta));
			} else {
				msg.append(String(" Polish: failed."));
			}
		}

		if (!best.fit_warning.empty()) {
			best.fit_warning.append(String("\n"));
		}
		best.fit_warning.append(msg);
	}

	return best;
}


// =====================================================================
// evaluate_at: diagnostic Laplace-NLL evaluation harness
// =====================================================================
//
// Computes the four Laplace components at a user-supplied (β, θ, û)
// without running outer optimization. The four components sum to the
// Laplace NLL:
//
//   laplace_nll = cond_nll + prior_nll + ½ log|H_uu| + (-½ J log 2π)
//
// Used to cross-validate against reference R packages: feed glmmTMB's
// converged parameters in and read which component differs to localize
// any formula discrepancy.

EvaluationResult evaluate_at(const Model &model, const EvaluationOverrides &ov)
{
	EvaluationResult res;

	// ── Validate model state ─────────────────────────────────────────
	intptr_t G = model.random_effects.size();
	intptr_t n = model.nobs;
	intptr_t p = model.nfixed;

	if (model.X.empty() || model.y.empty() || n == 0 || p == 0) {
		res.error = "evaluate() requires a model with stored X and y.";
		return res;
	}

	// Z_design / indices are NOT serialized. Required to assemble Zu.
	for (intptr_t g = 0; g < G; g++)
	{
		auto &re = model.random_effects[g];
		if (re.indices.empty() || re.Z_design.empty()) {
			res.error = "evaluate() requires a model fitted in the current "
			            "session (Z design info is not serialized to file).";
			return res;
		}
	}

	// ── Build GroupLayout from model.random_effects ──────────────────
	GroupLayout lay;
	lay.G = G;
	lay.J_total = 0;
	lay.J.resize(G);
	lay.q.resize(G);
	lay.offset.resize(G);
	lay.group_indices.resize(G);
	lay.Z_data.resize(G);
	lay.n_obs = n;

	for (intptr_t g = 0; g < G; g++)
	{
		auto &re = model.random_effects[g];
		lay.offset[g] = lay.J_total;
		lay.J[g] = re.nlevels;
		lay.q[g] = re.nterms;
		lay.J_total += lay.J[g] * lay.q[g];
		lay.group_indices[g] = &re.indices;
		lay.Z_data[g] = re.Z_design.data();
	}

	intptr_t J_total = lay.J_total;

	// ── Build Eigen maps over X, y ───────────────────────────────────
	Eigen::Map<Matrix<double>> Xm(const_cast<double *>(model.X.data()), n, p);
	Eigen::Map<ColVector<double>> ym(const_cast<double *>(model.y.data()), n);

	// ── Override fixed effects (β) ───────────────────────────────────
	Eigen::VectorXd beta(p);
	if (ov.beta) {
		if (ov.beta->size() != p) {
			res.error = String::format(
				"beta override has length %lld; expected %lld.",
				(long long)ov.beta->size(), (long long)p);
			return res;
		}
		for (intptr_t i = 0; i < p; i++) beta[i] = ov.beta->data()[i];
	} else {
		for (intptr_t i = 0; i < p; i++) beta[i] = model.beta.data()[i];
	}

	// ── Build D_inv and log_det_Dg per group ────────────────────────
	std::vector<Eigen::MatrixXd> D_inv(G);
	std::vector<double> log_det_Dg(G);
	std::vector<Eigen::MatrixXd> L_user(G);   // Cholesky factor of each Σ_g (for REML)

	for (intptr_t g = 0; g < G; g++)
	{
		auto &re = model.random_effects[g];
		intptr_t qg = lay.q[g];
		Eigen::MatrixXd Sigma_g(qg, qg);

		bool have_override = (ov.Sigma != nullptr
		                      && (intptr_t)ov.Sigma->size() > g
		                      && !(*ov.Sigma)[g].empty());

		if (have_override)
		{
			const Array<double> &S = (*ov.Sigma)[g];
			intptr_t total = S.size();
			if (total != qg * qg) {
				res.error = String::format(
					"Sigma[%lld] has %lld elements; expected %lld (q_g = %lld).",
					(long long)g, (long long)total,
					(long long)(qg * qg), (long long)qg);
				return res;
			}
			// Σ is symmetric, so layout (row- vs column-major) does not
			// matter. Read element-by-element using column-major
			// indexing (Phonometrica's 2D Array convention).
			const double *sd = S.data();
			for (intptr_t r = 0; r < qg; r++) {
				for (intptr_t c = 0; c < qg; c++) {
					Sigma_g(r, c) = sd[c * qg + r];
				}
			}
			Sigma_g = 0.5 * (Sigma_g + Sigma_g.transpose());
		}
		else
		{
			// Reconstruct Σ_g from packed cov_chol: Σ = L L'.
			// cov_chol is packed row-by-row.
			const Array<double> &cc = re.cov_chol;
			Eigen::MatrixXd L = Eigen::MatrixXd::Zero(qg, qg);
			for (intptr_t r = 0; r < qg; r++) {
				for (intptr_t c = 0; c <= r; c++) {
					intptr_t idx = r * (r + 1) / 2 + c;
					if (idx < cc.size()) L(r, c) = cc[idx];
				}
			}
			Sigma_g = L * L.transpose();
		}

		// D_inv = Σ⁻¹ via Cholesky; log_det_Dg = 2 Σ log L_kk.
		Eigen::LLT<Eigen::MatrixXd> llt(Sigma_g);
		if (llt.info() != Eigen::Success) {
			res.error = String::format(
				"Sigma[%lld] is not positive-definite.", (long long)g);
			return res;
		}
		Eigen::MatrixXd L = llt.matrixL();
		L_user[g] = L;
		Eigen::MatrixXd Linv = L.triangularView<Eigen::Lower>().solve(
			Eigen::MatrixXd::Identity(qg, qg));
		D_inv[g] = Linv.transpose() * Linv;
		double ld = 0;
		for (intptr_t r = 0; r < qg; r++) ld += std::log(L(r, r));
		log_det_Dg[g] = 2.0 * ld;
	}

	// ── Build Family with overrides applied ─────────────────────────
	Family fam;
	if (model.family == "gaussian") {
		fam = Family::gaussian();
	} else if (model.family == "binomial") {
		fam = Family::binomial();
	} else if (model.family == "poisson") {
		fam = Family::poisson();
	} else if (model.family == "negbin") {
		double th = ov.has_theta_nb ? ov.theta_nb_val : model.theta;
		fam = Family::negbin(th);
	} else if (model.family == "beta") {
		double phi = ov.has_phi ? ov.phi_val : model.phi;
		fam = Family::beta(phi);
	} else if (model.family == "student") {
		double sigma = ov.has_sigma ? ov.sigma_val : model.sigma;
		double nu    = ov.has_nu    ? ov.nu_val    : model.nu;
		fam = Family::student(sigma, nu);
	} else {
		String msg("evaluate() does not support family: ");
		msg.append(model.family);
		res.error = std::move(msg);
		return res;
	}

	bool is_gaussian = (fam.name == "gaussian");

	// For Gaussian, σ² appears explicitly in cond_nll and in W = (1/σ²)I.
	double sigma2_gauss = 0;
	if (is_gaussian) {
		double sigma = ov.has_sigma ? ov.sigma_val : model.rse;
		sigma2_gauss = sigma * sigma;
	}

	// Refit-u for Gaussian needs the σ²-aware Henderson u-only solve,
	// not yet wired in here. Reject explicitly to avoid silently
	// returning a σ²=1 result.
	if (ov.refit_u && is_gaussian) {
		res.error = "evaluate() with refit_u=true is not supported for "
		            "Gaussian models in this iteration.";
		return res;
	}

	// ── REML (Gaussian): the REML criterion ──────────────────────────
	//
	// (Audit A3a-F6.) The REML criterion is a function of the variance
	// parameters alone: β is the GLS estimate and u the conditional modes at
	// those parameters, so neither may be overridden. They are computed
	// here (solve_gaussian_lambda, the fit's own objective), and the REML
	// term ½ log|XᵀV⁻¹X| − (p/2) log 2π is the difference between its REML
	// and ML values there; the components below are then evaluated at
	// (β̂, û) as for an ML fit.
	const bool reml_eval = is_gaussian && model.method == Method::REML && G > 0;
	double reml_term = 0.0;
	if (reml_eval)
	{
		if (ov.beta || ov.u)
		{
			res.error = "The model was fitted by REML, whose criterion does not depend on the fixed effects or the "
			            "random effects: evaluate() computes them at the variance parameters given, and they cannot "
			            "be overridden (refit the model with fit_method = \"ML\" to evaluate the likelihood at given "
			            "fixed effects).";
			return res;
		}
		Eigen::VectorXd off_vec;
		const Eigen::VectorXd *off_p = nullptr;
		if (!model.offset.empty())
		{
			off_vec = Eigen::Map<const Eigen::VectorXd>(model.offset.data(), model.offset.size());
			off_p = &off_vec;
		}
		auto pr_reml = solve_gaussian_lambda(L_user, sigma2_gauss, Xm, ym, lay, n, p, nullptr, nullptr, off_p, true);
		auto pr_ml = solve_gaussian_lambda(L_user, sigma2_gauss, Xm, ym, lay, n, p, nullptr, nullptr, off_p, false);
		reml_term = pr_reml.laplace_nll - pr_ml.laplace_nll;
		beta = pr_ml.beta;
		res.u_refit = true;
	}

	// ── Determine û ──────────────────────────────────────────────────
	Eigen::VectorXd u(J_total);

	if (reml_eval)
	{
		// The conditional modes at (β̂, θ): the u block of the system solved
		// above (the same solve, in the Λ form).
		Eigen::VectorXd off_vec;
		const Eigen::VectorXd *off_p = nullptr;
		if (!model.offset.empty())
		{
			off_vec = Eigen::Map<const Eigen::VectorXd>(model.offset.data(), model.offset.size());
			off_p = &off_vec;
		}
		u = solve_gaussian_lambda(L_user, sigma2_gauss, Xm, ym, lay, n, p, nullptr, nullptr, off_p, false).u;
	}
	else if (ov.refit_u)
	{
		// PIRLS from u=0 at the supplied (β, θ).
		ProfiledResult pr = solve_u_given_beta(D_inv, log_det_Dg, fam,
		                                        Xm, ym, lay, n, p, beta);
		u = pr.u;
		res.u_refit = true;
	}
	else if (ov.u)
	{
		if (ov.u->size() != J_total) {
			res.error = String::format(
				"u override has length %lld; expected %lld.",
				(long long)ov.u->size(), (long long)J_total);
			return res;
		}
		for (intptr_t i = 0; i < J_total; i++) u[i] = ov.u->data()[i];
		res.u_refit = false;
	}
	else
	{
		// Fall through to the model's stored conditional_modes.
		// re.conditional_modes is row-major j*q + t (raw 0-based via data()).
		intptr_t off_u = 0;
		for (intptr_t g = 0; g < G; g++)
		{
			auto &re = model.random_effects[g];
			intptr_t qg = lay.q[g];
			intptr_t Jg = lay.J[g];
			const Array<double> &cm = re.conditional_modes;
			if (cm.size() < Jg * qg) {
				res.error = String::format(
					"Group %lld: conditional_modes has %lld entries; "
					"expected %lld.",
					(long long)(g + 1), (long long)cm.size(),
					(long long)(Jg * qg));
				return res;
			}
			for (intptr_t k = 0; k < Jg * qg; k++) {
				u[off_u + k] = cm.data()[k];
			}
			off_u += Jg * qg;
		}
		res.u_refit = false;
	}

	// ── Offset support ──────────────────────────────────────────────
	Eigen::VectorXd offset_vec;
	const Eigen::VectorXd *off_ptr = nullptr;
	if (!model.offset.empty()) {
		offset_vec = Eigen::Map<const Eigen::VectorXd>(
			model.offset.data(), model.offset.size());
		off_ptr = &offset_vec;
	}

	// ── η = Xβ + Zu + offset, then μ ────────────────────────────────
	Eigen::VectorXd eta = Xm * beta;
	if (off_ptr) eta += *off_ptr;
	for (intptr_t g = 0; g < G; g++)
	{
		auto &idx = *lay.group_indices[g];
		intptr_t qg = lay.q[g];
		for (intptr_t i = 0; i < n; i++)
		{
			intptr_t base = lay.offset[g] + idx[i] * qg;
			for (intptr_t t = 0; t < qg; t++) {
				eta[i] += lay.Z(g, i, t) * u[base + t];
			}
		}
	}
	Eigen::VectorXd mu = !clamps_eta(fam)
	    ? fam.linkinv(eta)
	    : fam.linkinv(eta.cwiseMax(-30.0).cwiseMin(30.0));

	// ── cond_nll = -log p(y | β, û) ─────────────────────────────────
	double cond_nll;
	if (is_gaussian) {
		double rss = (ym - mu).squaredNorm();
		cond_nll = rss / (2.0 * sigma2_gauss)
		           + 0.5 * n * std::log(2.0 * M_PI * sigma2_gauss);
	} else {
		cond_nll = -fam.loglik_at(ym, eta, mu);
	}

	// ── prior_nll = -log p(û | θ) ───────────────────────────────────
	double prior_nll = 0;
	for (intptr_t g = 0; g < G; g++)
	{
		intptr_t qg = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			intptr_t base = lay.offset[g] + j * qg;
			double quad = 0;
			for (intptr_t t1 = 0; t1 < qg; t1++) {
				for (intptr_t t2 = 0; t2 < qg; t2++) {
					quad += u[base + t1] * D_inv[g](t1, t2) * u[base + t2];
				}
			}
			prior_nll += quad / 2.0;
		}
		prior_nll += lay.J[g] * (0.5 * qg * std::log(2.0 * M_PI)
		                          + 0.5 * log_det_Dg[g]);
	}

	// ── ½ log|H_uu| (Laplace correction) ────────────────────────────
	double half_log_det_Huu;
	bool is_student = (fam.name == "student");

	if (is_student && J_total > 0) {
		// Hybrid: try exact Hessian first, fall back to Fisher info.
		LaplaceMethod method;
		double log_det = student_full_log_det_H_hybrid(
			ym, mu, fam.sigma, fam.nu, D_inv, lay, n, method);
		half_log_det_Huu = 0.5 * log_det;
		res.laplace_method = (method == LaplaceMethod::Exact)
		                      ? String("exact")
		                      : String("fisher_info");
	}
	else if (fam.observed_weights && J_total > 0) {
		// Beta, negative binomial: observed information, Fisher fallback (as
		// solve_pirls). The negative binomial has no custom weights: its
		// Fisher weight is (dμ/dη)²/V.
		Eigen::VectorXd w_fisher(n);
		if (fam.custom_weights) {
			w_fisher = fam.custom_weights(ym, mu);
		} else {
			glm_working(fam, ym, eta, mu, w_fisher, nullptr);
		}
		LaplaceMethod method;
		double log_det = full_log_det_H_hybrid(fam.observed_weights(ym, mu), w_fisher,
		                                       D_inv, lay, n, method);
		half_log_det_Huu = 0.5 * log_det;
		res.laplace_method = (method == LaplaceMethod::Exact)
		                      ? String("exact")
		                      : String("fisher_info");
	}
	else {
		// Other families: the IRLS weights are the observed information.
		Eigen::VectorXd w_final(n);
		if (is_gaussian) {
			w_final.setConstant(1.0 / sigma2_gauss);
		} else if (fam.custom_weights) {
			w_final = fam.custom_weights(ym, mu);
		} else {
			glm_working(fam, ym, eta, mu, w_final, nullptr);
		}
		half_log_det_Huu = 0.5 * full_log_det_H(w_final, D_inv, lay, n);
	}

	// ── Constant term ───────────────────────────────────────────────
	double const_term = -0.5 * J_total * std::log(2.0 * M_PI);

	// ── Assemble ─────────────────────────────────────────────────────
	double laplace_nll = cond_nll + prior_nll + half_log_det_Huu + const_term + reml_term;

	res.ok           = true;
	res.reml_term    = reml_term;
	res.cond_nll     = cond_nll;
	res.prior_nll    = prior_nll;
	res.log_det_Huu  = half_log_det_Huu;
	res.const_term   = const_term;
	res.laplace_nll  = laplace_nll;

	res.u_used = Array<double>(J_total, 0.0);
	for (intptr_t i = 0; i < J_total; i++) {
		res.u_used.data()[i] = u[i];
	}

	return res;
}



// =====================================================================
// Conditional prediction: the prediction-error variance (audit A7-F6)
// =====================================================================
//
// What is predicted. A row with parametric row x and random-effects row z
// (the row's levels of the grouping factors that enter the prediction, zero
// for those that re_form leaves out) is predicted by x'β̂ + z'û, a prediction
// of x'β + z'u: the mean of that speaker (and item), and with a partial
// re_form the mean of that speaker for a typical item, whose effect is 0 (not
// the mean over random items, whose variance would then be added). Its error
// x'(β̂ − β) + z'(û − u) has variance
//
//     [x z] C⁻¹ [x z]'
//
// (Henderson 1975, Biometrics 31, 423–447), C the coefficient matrix of the
// mixed-model equations of the whole fit, every grouping factor included,
// at the estimated variance parameters:
//
//   - Gaussian: C = [X'X/σ², X'Z/σ²; Z'X/σ², Z'Z/σ² + G⁻¹], σ² included. Its
//     inverse is the joint covariance of β̂ − β and û − u; the variance agrees
//     with lme4's predict(se.fit = TRUE) for one grouping factor (lme4 is not
//     a reference for crossed factors, audit A7).
//   - Other families: the Hessian of the penalised negative log-likelihood
//     −log p(y | β, u) + ½ u'G⁻¹u in (β, u) at the fit's β̂ and û, which is
//     the same matrix with the weights W of the fit's Laplace approximation in
//     place of 1/σ² (the observed information: the IRLS weights of the
//     binomial and Poisson, θμ(y + θ)/(μ + θ)² for the negative binomial, the
//     observed weights of beta and Student-t fits whose Laplace approximation
//     used them, the Fisher weights otherwise) — the matrix whose inverse
//     glmmTMB's sdreport() gives for the random effects.
//
// Computation: through the Schur complement of the random-effects block,
//
//     [x z] C⁻¹ [x z]' = m' Var(β̂) m + z' D⁻¹ z,   m = x − B' D⁻¹ z,
//
// with D the random-effects block of C and B the block between the random
// and the fixed effects, by solves with the factor of D (GaussianSystem, in
// the form u = Λv, which stays well conditioned at a boundary). For a
// Gaussian model Var(β̂) is the inverse of the Schur complement of D,
// Var(β̂ | θ̂), the covariance of the coefficient table. For the other
// families it is the covariance of the coefficient table, the inverse
// Hessian of the Laplace log-likelihood in all the parameters (audit
// A3b-F2), and for Bayesian fits the posterior covariance; in each case a
// prediction without random effects (z = 0) has the variance x'Var(β̂)x of
// the population-level prediction.
//
// What it does not include. The variance parameters are taken as known:
// their uncertainty is not propagated into û (glmmTMB's sdreport() adds that
// term for non-Gaussian models; lme4 does not), so the interval is somewhat
// too narrow when the grouping factors have few levels or few observations
// per level. For frequentist Gaussian models the t reference with
// Satterthwaite's df of the prediction-error variance (below) partly makes
// up for it.
//
// Reference distribution. Frequentist Gaussian models: t with Satterthwaite's
// df of the prediction-error variance PEV(ϑ) as a function of the variance
// parameters ϑ, 2 PEV² / (g'Ag), g = ∂PEV/∂ϑ, A the asymptotic covariance of
// ϑ̂ stored by the fit (satterthwaite_setup, whose coordinates and finite
// differences are used here: SattCoords), as for a fixed-effect contrast
// (SAS's Satterthwaite df for an estimate that involves random effects). In
// the coverage study of the audit's designs this reference covered the
// speaker's true mean 0.940 (40 speakers × 2 observations), 0.943 (10 × 30)
// and 0.945–0.951 (crossed speakers and items), against 0.930, 0.943 and
// 0.942–0.949 for the normal and 0.941, 0.973 and 0.956–0.958 for the df of
// x'β̂. Other models: the standard normal.

namespace {

// The lower factor L with L L' = D of a covariance matrix that may be
// singular (a zero variance, a correlation of ±1): a pivot that is not
// positive leaves a zero column.
static Eigen::MatrixXd psd_lower_factor(const Eigen::MatrixXd &D)
{
	const intptr_t q = D.rows();
	Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
	double big = 0.0;
	for (intptr_t j = 0; j < q; j++) big = std::max(big, std::abs(D(j, j)));
	for (intptr_t j = 0; j < q; j++)
	{
		double d = D(j, j);
		for (intptr_t k = 0; k < j; k++) d -= L(j, k) * L(j, k);
		if (!(d > 1e-14 * big)) continue;
		L(j, j) = std::sqrt(d);
		for (intptr_t i = j + 1; i < q; i++)
		{
			double s = D(i, j);
			for (intptr_t k = 0; k < j; k++) s -= L(i, k) * L(j, k);
			L(i, j) = s / L(j, j);
		}
	}
	return L;
}

} // anonymous namespace


ConditionalVariance conditional_prediction_variance(const Model &model, const ConditionalRows &rows)
{
	ConditionalVariance out;
	const intptr_t G = model.random_effects.size(), n = model.nobs, p = model.nfixed, m = rows.X.rows();
	auto fail = [&](const char *msg) {
		out.error = String(msg);
		return out;
	};
	if (G == 0) return fail("the model has no random effects");
	if (model.X.ndim() != 2 || model.X.nrow() != n || model.X.ncol() != p || n == 0)
		return fail("the design of the fit is not available: refit the model");
	if (rows.X.cols() != p || (intptr_t) rows.level.size() != G || (intptr_t) rows.Z.size() != G)
		return fail("internal error: the rows to predict do not match the model");
	if (!model.has_vcov() || model.vcov.nrow() < p) return fail("the model has no covariance of its coefficients");

	GroupLayout lay;
	lay.G = G;
	lay.J_total = 0;
	lay.J.resize(G);
	lay.q.resize(G);
	lay.offset.resize(G);
	lay.group_indices.resize(G);
	lay.Z_data.resize(G);
	lay.n_obs = n;
	for (intptr_t g = 0; g < G; g++)
	{
		auto &re = model.random_effects[g];
		const intptr_t q = re.nterms;
		if ((intptr_t) re.indices.size() != n || (intptr_t) re.Z_design.size() != n * q || q <= 0
		    || re.cov_chol.size() != q * (q + 1) / 2 || re.conditional_modes.size() != re.nlevels * q)
			return fail("the random-effects design of the fit is not available: refit the model");
		if (rows.level[g].size() != (size_t) m || rows.Z[g].rows() != m || rows.Z[g].cols() != q)
			return fail("internal error: the rows to predict do not match the model");
		lay.offset[g] = lay.J_total;
		lay.J[g] = re.nlevels;
		lay.q[g] = q;
		lay.J_total += re.nlevels * q;
		lay.group_indices[g] = &re.indices;
	}
	const intptr_t J = lay.J_total;
	out.pev.assign((size_t) m, std::numeric_limits<double>::quiet_NaN());
	out.df.assign((size_t) m, std::numeric_limits<double>::infinity());
	if (m == 0)
	{
		out.ok = true;
		return out;
	}

	const bool gaussian = model.is_gaussian();
	const bool freq_gauss = gaussian && !model.is_bayesian();
	Eigen::Map<const Eigen::MatrixXd> X0(model.X.data(), n, p);

	// The weights of the joint Hessian: 1/σ² (Gaussian), else those of the
	// fit's Laplace approximation at (β̂, û) (see above), as evaluate_at().
	double sigma2 = 1.0;
	Eigen::VectorXd sw;   // √w, non-Gaussian models only
	// The observed information when some of its weights are negative (see
	// below); empty otherwise.
	Eigen::VectorXd w_signed;
	if (gaussian)
	{
		sigma2 = model.rse * model.rse;
		if (!(std::isfinite(sigma2) && sigma2 > 0)) return fail("the residual variance of the fit is not available");
	}
	else
	{
		Family fam;
		if (model.family == "binomial") fam = Family::binomial();
		else if (model.family == "poisson") fam = Family::poisson();
		else if (model.family == "negbin") fam = Family::negbin(model.theta);
		else if (model.family == "beta") fam = Family::beta(model.phi);
		else if (model.family == "student") fam = Family::student(model.sigma, model.nu);
		else return fail("conditional prediction is not available for this family");
		if (model.y.size() != n) return fail("the response of the fit is not available: refit the model");
		Eigen::Map<const Eigen::VectorXd> ym(model.y.data(), n);
		Eigen::Map<const Eigen::VectorXd> beta(model.beta.data(), p);
		Eigen::VectorXd eta = X0 * beta;
		if (model.offset.size() == n) eta += Eigen::Map<const Eigen::VectorXd>(model.offset.data(), n);
		for (intptr_t g = 0; g < G; g++)
		{
			auto &re = model.random_effects[g];
			const intptr_t q = lay.q[g];
			for (intptr_t i = 0; i < n; i++)
			{
				const intptr_t base = re.indices[(size_t) i] * q;
				for (intptr_t t = 0; t < q; t++) eta[i] += re.Z_design[(size_t) (i * q + t)] * re.conditional_modes[base + t];
			}
		}
		Eigen::VectorXd mu = !clamps_eta(fam) ? fam.linkinv(eta) : fam.linkinv(eta.cwiseMax(-30.0).cwiseMin(30.0));
		Eigen::VectorXd w(n);
		const bool fisher = (model.laplace_method == "fisher_info");
		bool done = false;
		if (fam.name == "student" && !fisher)
		{
			// Exact Student-t weights (ν+1)(νσ² − r²)/(νσ² + r²)².
			w = detail::student_laplace_weights(ym, mu, model.sigma, model.nu);
			done = w.allFinite();
		}
		else if (fam.observed_weights && !fisher)
		{
			w = fam.observed_weights(ym, mu);
			done = w.allFinite();
		}
		// Observed weights with negative entries (the Student-t weight for
		// |r| > σ√ν, the beta weight in the tails): the system cannot be
		// formed from √w-weighted columns, and is formed directly below
		// (audit A7-F8). The fit's Laplace approximation used this matrix
		// (laplace_method "exact": it was positive definite there); the
		// working weights, which batch 8 used in its place, are larger for
		// every outlier and gave prediction-error variances up to a third
		// too small (SEs 18 % below glmmTMB's on the audit's Student-t
		// model, against 1 % with the observed information). They remain
		// the fallback if that matrix is not positive definite here.
		if (done && (w.array() < 0).any())
		{
			w_signed = w;
			done = false;
		}
		if (!done)
		{
			if (fam.custom_weights) w = fam.custom_weights(ym, mu);
			else glm_working(fam, ym, eta, mu, w, nullptr);
		}
		if (!w.allFinite() || (w.array() < 0).any()) return fail("the weights of the fit could not be computed");
		sw = w.cwiseSqrt();
	}

	// The columns: the fit's working columns for a frequentist Gaussian model
	// (whose Satterthwaite coordinates are taken on them), the user's
	// otherwise; weighted by √w for the other families.
	std::vector<Eigen::MatrixXd> T(G);
	std::vector<std::vector<double>> zc(G);
	std::vector<Eigen::MatrixXd> Lt(G);   // lower factor of the covariance of the columns used
	for (intptr_t g = 0; g < G; g++)
	{
		auto &re = model.random_effects[g];
		const intptr_t q = lay.q[g];
		Eigen::MatrixXd Lu = Eigen::MatrixXd::Zero(q, q);
		for (intptr_t r = 0; r < q; r++)
			for (intptr_t c = 0; c <= r; c++) Lu(r, c) = re.cov_chol[r * (r + 1) / 2 + c];
		if (freq_gauss)
		{
			bool centred = false;
			working_columns(re.Z_design, n, q, T[g], zc[g], centred);
			const Eigen::MatrixXd Ti = T[g].partialPivLu().solve(Eigen::MatrixXd::Identity(q, q));
			const Eigen::MatrixXd Dt = Ti * (Lu * Lu.transpose()) * Ti.transpose();
			Lt[g] = psd_lower_factor(0.5 * (Dt + Dt.transpose()));
		}
		else
		{
			T[g] = Eigen::MatrixXd::Identity(q, q);
			zc[g] = re.Z_design;
			if (sw.size() == n)
				for (intptr_t i = 0; i < n; i++)
					for (intptr_t t = 0; t < q; t++) zc[g][(size_t) (i * q + t)] *= sw[i];
			Lt[g] = Lu;
		}
		lay.Z_data[g] = zc[g].data();
	}
	Matrix<double> Xw;
	if (sw.size() == n) Xw = sw.asDiagonal() * X0;
	else Xw = X0;
	Eigen::Map<Matrix<double>> Xm(Xw.data(), n, p);
	Eigen::VectorXd yzero = Eigen::VectorXd::Zero(n);
	Eigen::Map<ColVector<double>> ym(yzero.data(), n);
	GaussianSystem sys(Xm, ym, lay, n, p, nullptr, freq_gauss);

	Eigen::MatrixXd V;
	if (!freq_gauss)
	{
		Eigen::Map<const Eigen::MatrixXd> Vf(model.vcov.data(), model.vcov.nrow(), model.vcov.ncol());
		V = Vf.topLeftCorner(p, p);
	}

	// Signed weights (non-Gaussian models only, user's columns: T = I): the
	// random-effects block in the form u = Λv, K = Λ'Z'WZΛ + I, factorised
	// directly (sparse LDLᵀ; positive definite if every pivot is), and
	// B = X'WZΛ. Then, for a row (x, z) with c = Λ'z, y = K⁻¹c and
	// m = x − By: PEV = c'y + m'Vm, the same quantity as
	// GaussianSystem::prediction_error computes from weighted columns.
	Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> k_ldlt;
	Eigen::MatrixXd B_signed;
	bool signed_ok = false;
	if (w_signed.size() == n)
	{
		std::vector<std::vector<double>> zt(G);
		std::vector<Eigen::MatrixXd> I_q(G);
		GroupLayout lay_t = lay;
		for (intptr_t g = 0; g < G; g++)
		{
			auto &re = model.random_effects[g];
			const intptr_t q = lay.q[g];
			zt[g].assign((size_t) (n * q), 0.0);
			for (intptr_t i = 0; i < n; i++)
				for (intptr_t t = 0; t < q; t++)
				{
					double v = 0.0;
					for (intptr_t r = t; r < q; r++) v += re.Z_design[(size_t) (i * q + r)] * Lt[g](r, t);
					zt[g][(size_t) (i * q + t)] = v;
				}
			lay_t.Z_data[g] = zt[g].data();
			I_q[g] = Eigen::MatrixXd::Identity(q, q);
		}
		Eigen::SparseMatrix<double> K = build_full_H_sparse(w_signed, I_q, lay_t, n);
		k_ldlt.compute(K);
		if (k_ldlt.info() == Eigen::Success)
		{
			const Eigen::VectorXd Dv = k_ldlt.vectorD();
			signed_ok = true;
			for (intptr_t k = 0; k < Dv.size() && signed_ok; k++) signed_ok = std::isfinite(Dv[k]) && Dv[k] > 1e-12;
		}
		if (signed_ok)
		{
			B_signed = Eigen::MatrixXd::Zero(p, J);
			for (intptr_t i = 0; i < n; i++)
				for (intptr_t g = 0; g < G; g++)
				{
					const intptr_t q = lay.q[g];
					const intptr_t base = lay.offset[g] + model.random_effects[g].indices[(size_t) i] * q;
					for (intptr_t t = 0; t < q; t++)
					{
						const double wz = w_signed[i] * zt[g][(size_t) (i * q + t)];
						for (intptr_t j = 0; j < p; j++) B_signed(j, base + t) += X0(i, j) * wz;
					}
				}
		}
	}

	// The prediction-error variances of rows [r0, r0 + mc) at the factors L
	// (columns used) and σ².
	auto pev_at = [&](const std::vector<Eigen::MatrixXd> &L, double s2, intptr_t r0, intptr_t mc,
	                  Eigen::VectorXd &pev) -> bool {
		Eigen::MatrixXd Xr = rows.X.block(r0, 0, mc, p).transpose();
		Eigen::MatrixXd Cz = Eigen::MatrixXd::Zero(J, mc);
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			const Eigen::MatrixXd LT = L[g].transpose() * T[g].transpose();   // z on the user's columns → Λ'T'z
			for (intptr_t i = 0; i < mc; i++)
			{
				const intptr_t lv = rows.level[g][(size_t) (r0 + i)];
				if (lv < 0) continue;
				if (lv >= lay.J[g]) return false;
				Cz.block(lay.offset[g] + lv * q, i, q, 1) = LT * rows.Z[g].row(r0 + i).transpose();
			}
		}
		if (signed_ok)
		{
			const Eigen::MatrixXd Y = k_ldlt.solve(Cz);
			const Eigen::MatrixXd M = Xr - B_signed * Y;
			pev.resize(mc);
			for (intptr_t i = 0; i < mc; i++) pev[i] = Cz.col(i).dot(Y.col(i)) + M.col(i).dot(V * M.col(i));
			return pev.allFinite();
		}
		return sys.prediction_error(L, s2, Xr, Cz, freq_gauss ? nullptr : &V, pev);
	};

	// Satterthwaite's df (frequentist Gaussian models with the information):
	// the method of Kuznetsova, Brockhoff & Christensen (2017) applied to the
	// prediction-error variance, in the coordinates of satterthwaite_setup.
	const bool satt = freq_gauss && model.has_satterthwaite();
	std::unique_ptr<SattCoords> co;
	Eigen::MatrixXd A;
	if (satt)
	{
		co = std::make_unique<SattCoords>(Lt, std::sqrt(sigma2), lay.q);
		const intptr_t k = model.satt_varpar.nrow();
		if (k != co->k) return fail("the Satterthwaite information of the fit does not match its random effects");
		A.resize(k, k);
		for (intptr_t a = 0; a < k; a++)
			for (intptr_t b = 0; b < k; b++) A(a, b) = model.satt_varpar.data()[a * k + b];
	}
	const double df_default = freq_gauss ? (model.coef_df.empty() ? std::numeric_limits<double>::infinity()
	                                                             : std::numeric_limits<double>::quiet_NaN())
	                                     : std::numeric_limits<double>::infinity();

	constexpr intptr_t CHUNK = 256;
	for (intptr_t r0 = 0; r0 < m; r0 += CHUNK)
	{
		const intptr_t mc = std::min(CHUNK, m - r0);
		Eigen::VectorXd pev;
		if (!pev_at(Lt, sigma2, r0, mc, pev)) return fail("the mixed-model equations could not be solved at the estimates");
		for (intptr_t i = 0; i < mc; i++)
		{
			out.pev[(size_t) (r0 + i)] = pev[i];
			out.df[(size_t) (r0 + i)] = df_default;
		}
		if (!satt) continue;

		// Richardson extrapolation of central differences over the steps h
		// and h/2 of satterthwaite_setup: g = (4 D(h/2) − D(h)) / 3.
		constexpr double REL_STEP = 1e-2;
		const intptr_t k = co->k;
		Eigen::MatrixXd grad = Eigen::MatrixXd::Zero(k, mc);
		bool ok = true;
		for (int level = 0; level < 2 && ok; level++)
		{
			const double wgt = (level == 0) ? -1.0 / 3.0 : 4.0 / 3.0;
			const double fac = (level == 0) ? 1.0 : 0.5;
			for (intptr_t a = 0; a < k && ok; a++)
			{
				const double h = REL_STEP * fac * co->scale[a];
				Eigen::VectorXd xp = co->x0, xm = co->x0;
				xp[a] += h;
				xm[a] -= h;
				std::vector<Eigen::MatrixXd> Lp, Lm;
				double sp, sm;
				co->unpack(xp, Lp, sp);
				co->unpack(xm, Lm, sm);
				Eigen::VectorXd fp, fm;
				ok = sp > 0 && sm > 0 && pev_at(Lp, sp * sp, r0, mc, fp) && pev_at(Lm, sm * sm, r0, mc, fm);
				if (ok) grad.row(a) += wgt * ((fp - fm) / (2.0 * h)).transpose();
			}
		}
		for (intptr_t i = 0; i < mc; i++)
		{
			double df = std::numeric_limits<double>::quiet_NaN();
			if (ok)
			{
				const double den = grad.col(i).dot(A * grad.col(i));
				const double v = pev[i];
				const double d = 2.0 * v * v / den;
				if (std::isfinite(v) && v > 0 && den > 0 && std::isfinite(d)) df = d;
			}
			out.df[(size_t) (r0 + i)] = df;
		}
	}
	out.method = freq_gauss ? String("Henderson") : String("joint Hessian");
	out.ok = true;
	return out;
}

} // namespace phonometrica::stats
