// Phonometrica — implementation of mixed_model.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The outer optimization over variance parameters dispatches between Newton's method (outer dimension ≤ 2: one random
// intercept) and L-BFGS (anything else, including random-slope models and non-Gaussian Phase 2), both with
// finite-difference derivatives, inside checked_optimize (restarts, boundary rules); L-BFGS takes the exact gradient
// of the Gaussian objective without priors (GaussianSystem).  Newton uses a finite-difference
// Hessian with Levenberg-Marquardt eigenvalue damping when indefinite, and Armijo backtracking. For Gaussian LMMs, β
// is profiled out and the objective is evaluated in the form of Bates et al. (2015) (u = Λv, with Λ the absolute
// Cholesky factor and σ² not profiled out, where lme4's Λ is relative to σ) by one sparse solve (GaussianSystem:
// cross-products accumulated once per fit, the random-effects block factorised sparsely, β eliminated through its
// Schur complement).  For non-Gaussian GLMMs, Phase 1 concentrates β out via PIRLS; Phase 2 then re-optimizes (β, θ)
// jointly with u profiled out, matching the two-stage strategy of lme4's glmer, whose nAGQ = 0 step corresponds to
// Phase 1 (u is found by Newton's method on the observed information, so that the Laplace objective, and the
// finite-difference Hessian of the covariance taken from it, are accurate to rounding; see solve_u_given_beta).
// Bayesian fits locate θ at the mode of its posterior with β integrated out (exactly for the Gaussian family, by the
// Laplace approximation in (β, u) jointly otherwise: GaussianCholObjective, beta_schur_log_det), skip Phase 2, and
// integrate over θ on a grid weighted by the same function (audit A5a-F3).  The
// random-effects covariance D_g = diag(σ) R diag(σ) is parameterized by the log SDs τ = log σ and, for the
// correlation matrix R, the stick-breaking transform documented in the Stan Reference Manual (z = tanh ω) of its
// Cholesky factor (see the (τ, ω) section below); the optimiser works on these coordinates translated and rescaled
// (OuterFrame), for the Student t relative to the scale of the response as well, so that its fit is the same in every
// unit (apply_response_scale).
//
// Credits. Satterthwaite's degrees of freedom (satterthwaite_setup, with SattCoords) are adapted from the R package
// lmerTest, version 3.1-3, by Alexandra Kuznetsova, Per Bruun Brockhoff and Rune Haubo Bojesen Christensen, who hold
// its copyright (GNU General Public License version 2 or later, "GPL (>= 2)";
// https://CRAN.R-project.org/package=lmerTest): the Hessian of the deviance in (θ, σ) at the estimate, its inversion
// through the eigen-decomposition (a Moore-Penrose inverse over the positive eigenvalues), the warnings about
// negative and near-zero eigenvalues and the Jacobian of Cov(β̂) follow as_lmerModLT, devfun_vp and get_covbeta. They
// are included here under the GNU GPL version 3 or later, which lmerTest's licence allows. The coordinates (on the
// working columns, with boundary snapping), the finite-difference scheme (two Richardson levels, not numDeriv's) and
// the wording of the warning are Phonometrica's own; the df of conditional predictions apply the same method
// (Kuznetsova, Brockhoff & Christensen 2017) to the prediction-error variance.
//
// Other packages. The rest of this file was written from the publications below. It reimplements the method of lme4
// (Douglas Bates, Martin Mächler, Ben Bolker, Steven Walker; GNU GPL version 2 or later): the Gaussian objective in
// the form of Bates et al. (2015), with Λ the absolute Cholesky factor and σ² not profiled; the singular-fit
// convention (the tolerance of isSingular and the phrase "boundary (singular) fit"); the two-stage strategy of glmer;
// validated against lme4 1.1-38. The Laplace approximation, the inner Newton steps, the log-determinants and the
// finite-difference covariances are Phonometrica's own; non-Gaussian and Student t fits are validated against glmmTMB
// 1.1.13 (Mollie Brooks et al.; AGPL-3) and its documented parameterisations; no code of glmmTMB or of TMB
// (Kristensen et al. 2016) is used. The approximate Bayesian inference reimplements the method of Rue, Martino &
// Chopin (2009) and Tierney & Kadane (1986), that of R-INLA (Håvard Rue, Finn Lindgren, Elias Teixeira Krainski;
// MIT), from the publications; it is validated against INLA 25.10.19 and brms 2.22.0 (Paul-Christian Bürkner; GPL-2),
// whose code is not used. The prior on correlation matrices (variance_prior_log_density) is the LKJ density
// (Lewandowski, Kurowicka & Joe 2009) on the Cholesky factor, with the Jacobian of the stick-breaking transform, as
// the Stan Reference Manual documents them.
//
// Mathematical references:
//   Breslow & Clayton (1993). Approximate inference in generalized linear mixed models.
//       JASA 88(421), 9–25.
//   Bates, Mächler, Bolker & Walker (2015). Fitting linear mixed-effects models using lme4.
//       JSS 67(1), 1–48.
//   Henderson (1984). Applications of Linear Models in Animal Breeding. University of Guelph Press.
//   Henderson (1975). Best linear unbiased estimation and prediction under a selection model.
//       Biometrics 31(2), 423–447.
//   Kuznetsova, Brockhoff & Christensen (2017). lmerTest package: tests in linear mixed effects models.
//       JSS 82(13), 1–26.
//   Rue, Martino & Chopin (2009). Approximate Bayesian inference for latent Gaussian models by using integrated
//       nested Laplace approximations. JRSS-B 71(2), 319–392.
//   Tierney & Kadane (1986). Accurate approximations for posterior moments and marginal densities.
//       JASA 81(393), 82–86.
//   Lewandowski, Kurowicka & Joe (2009). Generating random correlation matrices based on vines and extended onion
//       method. Journal of Multivariate Analysis 100(9), 1989–2001.
//   Stan Development Team. Stan Reference Manual, section "Cholesky factors of correlation matrices".
//       https://mc-stan.org/docs/reference-manual/
//   Kristensen, Nielsen, Berg, Skaug & Bell (2016). TMB: automatic differentiation and Laplace approximation.
//       JSS 70(5), 1–21.
//   Brooks et al. (2017). glmmTMB balances speed and flexibility among packages for zero-inflated generalized linear
//       mixed modeling. The R Journal 9(2), 378–400.
//   Vehtari, Mononen, Tolvanen, Sivula & Winther (2016). Bayesian leave-one-out cross-validation approximations for
//       Gaussian latent variable models. JMLR 17(103), 1–38 (WAIC and LOO without draws).
//   Pinheiro & Bates (1995). Approximations to the log-likelihood function in the nonlinear mixed-effects model.
//       JCGS 4(1), 12–35 (adaptive Gauss–Hermite quadrature over the random effects of a level).
//   Stroud (1971). Approximate Calculation of Multiple Integrals. Prentice-Hall (the rule of degree 5 over β).
//
// Note: The core architecture and integration logic were designed and authored by Julien Eychenne. The statistical
// estimation logic in this file was developed with the assistance of Claude Opus 4.6 and later (Anthropic), based on
// published statistical literature and reference R implementations. All AI-assisted logic has been manually audited,
// refactored, and validated against a diverse suite of datasets and reference R packages to ensure mathematical
// accuracy and implementation integrity. While every effort has been made to ensure reliability, this software is
// provided without a guarantee of being bug-free. In the event that discrepancies or errors are discovered, the author
// will do his best to address them.

#include <cmath>
#include <cstdio>
#include <algorithm>
#include <optional>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_map>
#include <map>
#include <chrono>
#include <functional>
#include <random>
#include <atomic>
#include <cfenv>
#include <exception>
#include <thread>
#include <type_traits>
#include <cassert>
#include <concepts>
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <boost/math/special_functions/trigamma.hpp>
#include <boost/math/special_functions/digamma.hpp>
#include <phon/third_party/LBFGSpp/LBFGS.h>
#include <phon/statistics/log_gamma.hpp>
#include <phon/third_party/LBFGSpp/LBFGSB.h>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/regression.hpp>
#include <phon/statistics/waic.hpp>
#include <phon/statistics/psis.hpp>
#include <phon/statistics/student_bounds.hpp>
#include <phon/statistics/hyper_rule.hpp>
#include <phon/statistics/parallel.hpp>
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

	// The layout of group g alone.
	GroupLayout only(intptr_t g) const
	{
		GroupLayout lay;
		lay.G = 1;
		lay.J = {J[g]};
		lay.q = {q[g]};
		lay.offset = {0};
		lay.J_total = J[g] * q[g];
		lay.group_indices = {group_indices[g]};
		lay.Z_data = {Z_data[g]};
		lay.n_obs = n_obs;
		return lay;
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
		// The negative binomial weight tends to θ; d² overflows from 1e154 on.
		w[i] = (d > 1e100 && fam.name == "negbin") ? fam.theta : d * d / v;
		if (zres) (*zres)[i] = (y[i] - mu[i]) / d;
	}
}

// Whether the inner solvers evaluate the family at clamped η (clamped_eta):
// for the log and logit links of the families computed from μ, so that
// exp(η) cannot overflow. Not for the identity link, nor for the binomial,
// whose quantities are computed from η and are accurate for every η (audit
// A1-F7: one treatment of extreme η in every fitting path, none).
static bool clamps_eta(const Family &fam)
{
	return fam.link_name != "identity" && !fam.loglik_eta;
}

// η with these bounds. The upper one keeps exp(η) from overflowing. For the
// negative binomial, whose log-likelihood only falls as −θη in a row with a
// mean far above its count, a row at odds with the offset can lie above 30 at
// the maximum, and the bound is that of exp(); a Poisson mean above exp(30)
// would need a count of that size. The lower
// one only keeps exp(η) above LOG_LINK_MU_MIN: it was −30 too, but a row with
// a count above 0 can lie below (an offset at odds with the counts), and the
// likelihood was then flat in η there.
static Eigen::VectorXd clamped_eta(const Family &fam, const Eigen::VectorXd &eta)
{
	return eta.cwiseMax(-690.0).cwiseMin(fam.name == "negbin" ? 690.0 : 30.0);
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
	// solve_pirls, several grouping factors: the ticket of the sparse
	// factorisation of H_uu (with laplace_w) that gave log_det_Huu, 0 if there
	// is none (see KeptLdlt::factorized).
	uint64_t huu_ticket = 0;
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

// The chain rule of unpack_cholesky: from dL = ∂f/∂L (q × q, lower part) to
// ∂f/∂(τ, ω) of the group. With z = tanh ω and s_ij the square root of what is
// left of row i before its column j, L_ij = σ_i z_ij s_ij and L_ii = σ_i s_ii,
// so that ∂L_ij/∂τ_i = L_ij; ω_ik acts on L_ik through z_ik, with
// derivative σ_i (1 − z_ik²) s_ik, and on the later entries of the row
// through s, with derivative −z_ik L_ij.
static void chol_gradient_to_theta(const double *theta_g, intptr_t q, const Eigen::MatrixXd &dL, double *grad_g)
{
	const Eigen::MatrixXd L = unpack_cholesky(theta_g, q);
	intptr_t k0 = q;   // the first ω of row i
	for (intptr_t i = 0; i < q; i++)
	{
		const double sigma = std::exp(theta_g[i]);
		double tail = dL(i, i) * L(i, i);   // Σ_{j > k} ∂f/∂L_ij L_ij
		for (intptr_t k = i - 1; k >= 0; k--)
		{
			double s = sigma;
			for (intptr_t m = 0; m < k; m++) s /= std::cosh(theta_g[k0 + m]);
			const double z = std::tanh(theta_g[k0 + k]), sech = 1.0 / std::cosh(theta_g[k0 + k]);
			grad_g[k0 + k] = dL(i, k) * s * sech * sech - z * tail;
			tail += dL(i, k) * L(i, k);
		}
		grad_g[i] = tail;
		k0 += i;
	}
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
		double sigma_t = std::sqrt(std::max(row_norm_sq, 1e-300));   // in the unit of the effect: no larger floor
		theta_g[t] = std::log(sigma_t);
	}

	intptr_t omega_idx = q;
	for (intptr_t i = 1; i < q; i++) {
		// Recompute σ_i for this row, then walk the off-diagonals.
		double row_norm_sq = 0.0;
		for (intptr_t k = 0; k <= i; k++) row_norm_sq += L(i, k) * L(i, k);
		double sigma_i = std::sqrt(std::max(row_norm_sq, 1e-300));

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
// theta_chol holds the parameters of the covariance of every group, one
// after the other: for group g, n_chol_params(q_g) values (τ, ω) (see the
// header at unpack_cholesky).
//
// The prior is a density on these parameters, φ = (τ, ω):
//
//   log p(φ)  =  Σ_t log π(σ_t)                     // PC / Student-t / etc.
//             + Σ_t log σ_t                          // τ → σ Jacobian
//             + Σ_i (q-i-1+2(η-1)) · log L_R[i,i]    // LKJ-Cholesky density
//             + Σ_{i,j<i} [log(1−z²_{i,j})
//                          + (1/2) log(1 − Σ_{k<j} L_R[i,k]²)]   // ω → L_R Jac
//
// where z = tanh ω are the stick-breaking coordinates of L_R. The last two
// lines are −Σ_{i>k} (q − k − 2 + 2η) log cosh ω_ik, and the function is
// computed in that form, from the parameters themselves
// (raw_term_log_prior in prior.hpp, with the derivation). It used to
// receive D and to factorize it again, which gave a wrong density, then the
// density of zero correlations, for the nearly singular D that the integration
// over the hyperparameters meets (external audit of 2026-12-28).
//
// For q == 1: the correlation part is empty and this collapses to
// log π(σ_0) + log σ_0.
//
// This is the LKJ density (Lewandowski, Kurowicka & Joe 2009) on the
// Cholesky factor with the Jacobian of the stick-breaking transform, as the
// Stan Reference Manual documents them ("Cholesky factors of correlation
// matrices"); it matches the prior brms/Stan apply when configured with
// independent SD priors and lkj_corr_cholesky(η). Checked against values
// computed from the definitions with 80 digits or more, up to q = 8
// (tools/test_prior_density.cpp).
static double variance_prior_log_density(const double *theta_chol,
                                          const PriorSpec &priors,
                                          const GroupLayout &lay)
{
	double lp = 0.0;
	size_t n_comp = 0, k_comp = 0;   // the variance components, for their priors
	for (intptr_t g = 0; g < lay.G; g++) n_comp += (size_t) lay.q[g];
	const bool centring = priors.random_centring.size() == (size_t) lay.G;
	intptr_t pos = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		const intptr_t qg = lay.q[g];
		const double *theta_g = theta_chol + pos;
		// The automatic priors of a term with numeric slopes are on the
		// covariance of its centred effects (random_term_log_prior, prior.hpp).
		if (centring && priors.random_centring[(size_t) g].size() == (size_t) (qg * qg))
		{
			const Eigen::MatrixXd T = Eigen::Map<const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>>(
			        priors.random_centring[(size_t) g].data(), qg, qg);
			lp = random_term_log_prior(theta_g, qg, priors, k_comp, n_comp, &T, lp);
		}
		else lp = raw_term_log_prior(theta_g, qg, priors, k_comp, n_comp, lp);
		k_comp += (size_t) qg;
		pos += n_chol_params(qg);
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
//   (3) eval_pirls_grid_point       (Bayesian integration over θ)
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
// integration grid, whose points could fall outside the box.
//
// With the default GammaPrior the prior is continuous and bounded
// everywhere on (0, ∞), so (2) doesn't bite, but the clamp is still
// applied uniformly for (1) and for consistency across prior types.
// NU_MIN / NU_MAX live in phon/statistics/student_bounds.hpp; see that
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

// The pairs of levels of two grouping factors that occur together in the data:
// the pair of each observation, and the levels of each pair, in the order in
// which the pairs first occur. Found with a table of J1 × J2 cells: `listed`
// is false, and nothing is computed, when that table would be large against
// the data (two factors with many levels each: about as many pairs as
// observations then, and nothing to add up).
struct CrossPairs
{
	bool listed = false;
	std::vector<int32_t> pair;       // n
	std::vector<intptr_t> j1, j2;    // one entry per pair
};

static CrossPairs cross_pairs(const std::vector<intptr_t> &idx1, const std::vector<intptr_t> &idx2,
                              intptr_t J1, intptr_t J2, intptr_t n)
{
	CrossPairs cp;
	if ((double) J1 * (double) J2 > std::max(4.0 * (double) n, 65536.0)) return cp;
	cp.listed = true;
	cp.pair.resize((size_t) n);
	std::vector<int32_t> first((size_t) (J1 * J2), -1);
	for (intptr_t i = 0; i < n; i++)
	{
		int32_t &k = first[(size_t) (idx1[(size_t) i] * J2 + idx2[(size_t) i])];
		if (k < 0)
		{
			k = (int32_t) cp.j1.size();
			cp.j1.push_back(idx1[(size_t) i]);
			cp.j2.push_back(idx2[(size_t) i]);
		}
		cp.pair[(size_t) i] = k;
	}
	return cp;
}

// Emit triplets for the random-effects block H_uu = Z'WZ + D⁻¹ into an
// existing triplet list, with a configurable row/column offset. Used both
// standalone (offset=0, by build_full_H_sparse) and as part of the joint
// (β,u) Henderson system (offset=p, by emit_joint_henderson_triplets).
//
// All entries (full symmetric matrix) are emitted; SimplicialLDLT<…, Lower>
// only references the lower triangle.
//
// One triplet per entry of the matrix: the contributions of the observations
// are added up here, in small blocks (one per level, and one per pair of
// levels of two factors that occur together), and not left to setFromTriplets
// as one triplet per observation and entry. That list was n (Σ q_g)² long, a
// few megabytes written, counted, copied and sorted at every iteration of the
// inner solver for a matrix of a few kilobytes: the evaluation of a model
// with a few thousand observations was limited by memory, and several threads
// gained little (7787 observations, 135 random effects: 350 000 triplets for
// 2 000 entries). Each entry is the same sum as before, its terms in the same
// order (D⁻¹ first, then the observations in order: the order in which
// setFromTriplets adds duplicates), so the matrix is the same to the bit.
// The blocks of two factors with too many pairs of levels to list
// (CrossPairs) are still given as one triplet per observation.
static void emit_random_block_triplets(
    std::vector<Eigen::Triplet<double>> &triplets,
    intptr_t offset,
    const Eigen::VectorXd &w,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n)
{
	const intptr_t G = lay.G;

	// The block of each level, row-major: the prior precision D_g⁻¹ first.
	std::vector<std::vector<double>> own((size_t) G);
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t qg = lay.q[g];
		own[(size_t) g].resize((size_t) (lay.J[g] * qg * qg));
		double *o = own[(size_t) g].data();
		for (intptr_t j = 0; j < lay.J[g]; j++)
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					*o++ = D_inv[g](t1, t2);
	}

	// The blocks of two factors: one per pair of levels that occur together,
	// where the pairs are listed. A sum starts at −0.0, so that its first
	// term is taken as it is (a single triplet used to give the value of an
	// entry, signed zero included).
	struct Cross
	{
		intptr_t g1, g2;
		CrossPairs pairs;
		std::vector<double> sum;   // per pair, q1 × q2, row-major
	};
	std::vector<Cross> cross;
	for (intptr_t g1 = 0; g1 < G; g1++)
	{
		for (intptr_t g2 = g1 + 1; g2 < G; g2++)
		{
			Cross c;
			c.g1 = g1;
			c.g2 = g2;
			c.pairs = cross_pairs(*lay.group_indices[g1], *lay.group_indices[g2], lay.J[g1], lay.J[g2], n);
			c.sum.assign(c.pairs.j1.size() * (size_t) (lay.q[g1] * lay.q[g2]), -0.0);
			cross.push_back(std::move(c));
		}
	}

	// Data contributions (Z'WZ within and cross-group), in the order of the
	// observations.
	for (intptr_t i = 0; i < n; i++)
	{
		size_t ci = 0;
		for (intptr_t g1 = 0; g1 < G; g1++)
		{
			const intptr_t q1 = lay.q[g1];
			const intptr_t j1 = (*lay.group_indices[g1])[i];

			// Within-group: w[i] * z_g1 ⊗ z_g1   (full symmetric block)
			double *o = own[(size_t) g1].data() + j1 * q1 * q1;
			for (intptr_t t1 = 0; t1 < q1; t1++)
			{
				double wz1 = w[i] * lay.Z(g1, i, t1);
				for (intptr_t t2 = 0; t2 < q1; t2++)
				{
					const double val = wz1 * lay.Z(g1, i, t2);
					o[t1 * q1 + t2] += val;
				}
			}

			// Cross-group: w[i] * z_g1 ⊗ z_g2
			for (intptr_t g2 = g1 + 1; g2 < G; g2++, ci++)
			{
				Cross &c = cross[ci];
				const intptr_t q2 = lay.q[g2];
				if (!c.pairs.listed)
				{
					// One triplet per observation and entry (and the transpose).
					const intptr_t j2 = (*lay.group_indices[g2])[i];
					const intptr_t base1 = offset + lay.offset[g1] + j1 * q1;
					const intptr_t base2 = offset + lay.offset[g2] + j2 * q2;
					for (intptr_t t1 = 0; t1 < q1; t1++)
					{
						double wz1 = w[i] * lay.Z(g1, i, t1);
						for (intptr_t t2 = 0; t2 < q2; t2++)
						{
							double val = wz1 * lay.Z(g2, i, t2);
							triplets.emplace_back(base1 + t1, base2 + t2, val);
							triplets.emplace_back(base2 + t2, base1 + t1, val);
						}
					}
					continue;
				}
				double *x = c.sum.data() + (intptr_t) c.pairs.pair[(size_t) i] * q1 * q2;
				for (intptr_t t1 = 0; t1 < q1; t1++)
				{
					double wz1 = w[i] * lay.Z(g1, i, t1);
					for (intptr_t t2 = 0; t2 < q2; t2++)
					{
						const double val = wz1 * lay.Z(g2, i, t2);
						x[t1 * q2 + t2] += val;
					}
				}
			}
		}
	}

	// One triplet per entry.
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t qg = lay.q[g];
		const double *o = own[(size_t) g].data();
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = offset + lay.offset[g] + j * qg;
			for (intptr_t t1 = 0; t1 < qg; t1++)
				for (intptr_t t2 = 0; t2 < qg; t2++)
					triplets.emplace_back(base + t1, base + t2, *o++);
		}
	}
	for (const Cross &c : cross)
	{
		const intptr_t q1 = lay.q[c.g1], q2 = lay.q[c.g2];
		const double *x = c.sum.data();
		for (size_t k = 0; k < c.pairs.j1.size(); k++)
		{
			const intptr_t base1 = offset + lay.offset[c.g1] + c.pairs.j1[k] * q1;
			const intptr_t base2 = offset + lay.offset[c.g2] + c.pairs.j2[k] * q2;
			for (intptr_t t1 = 0; t1 < q1; t1++)
			{
				for (intptr_t t2 = 0; t2 < q2; t2++)
				{
					const double val = *x++;
					triplets.emplace_back(base1 + t1, base2 + t2, val);
					triplets.emplace_back(base2 + t2, base1 + t1, val);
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

	// Capacity: the blocks of the levels (the blocks of two factors are
	// added as they come: one per pair of levels, see emit_random_block_triplets).
	intptr_t prior_cap = 0;
	for (intptr_t g = 0; g < lay.G; g++) prior_cap += lay.J[g] * lay.q[g] * lay.q[g];
	triplets.reserve((size_t) prior_cap);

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
// cross-products accumulated once per fit); so does the Bayesian grid
// integration (solve_gaussian_henderson, dense, is left to its diagnostics).
//
// For the schwa benchmark (p≈6, J=1256), the dense build was the dominant
// cost of every PIRLS iteration (~250 ms × tens of inner iterations × tens
// of outer evaluations).  Sparse: ≈10–30 ms.
static void emit_joint_henderson_triplets(
    std::vector<Eigen::Triplet<double>> &triplets,
    const Eigen::VectorXd &w,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p)
{
	intptr_t J = lay.J_total;

	triplets.clear();

	// Capacity estimate:
	//   p² (X'WX, full)
	//   + Σ J_g q_g² (D⁻¹ and Z'WZ of each level)
	//   + 2 p J (X'WZ + Z'WX)
	// (the blocks of two factors are added as they come).
	intptr_t prior_cap = 0;
	for (intptr_t g = 0; g < lay.G; g++) prior_cap += lay.J[g] * lay.q[g] * lay.q[g];
	triplets.reserve((size_t) p * p + (size_t) prior_cap + 2 * (size_t) p * (size_t) J);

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
	// Added up here, in the order of the observations, and emitted as one
	// triplet per entry (see emit_random_block_triplets): a column per random
	// effect, for those of the levels that have observations.
	std::vector<double> XWZ((size_t) (J * p), -0.0);   // column c of Z at c·p
	std::vector<char> seen((size_t) J, 0);
	for (intptr_t i = 0; i < n; i++)
	{
		for (intptr_t g = 0; g < lay.G; g++)
		{
			intptr_t lvl = (*lay.group_indices[g])[i];
			intptr_t qg = lay.q[g];
			intptr_t col = lay.offset[g] + lvl * qg;
			for (intptr_t t = 0; t < qg; t++)
			{
				double wz_val = w[i] * lay.Z(g, i, t);
				double *x = XWZ.data() + (col + t) * p;
				seen[(size_t) (col + t)] = 1;
				for (intptr_t j = 0; j < p; j++)
				{
					const double val = Xm(i, j) * wz_val;
					x[j] += val;
				}
			}
		}
	}
	for (intptr_t c = 0; c < J; c++)
	{
		if (!seen[(size_t) c]) continue;
		const double *x = XWZ.data() + c * p;
		for (intptr_t j = 0; j < p; j++)
		{
			triplets.emplace_back(j, p + c, x[j]);
			triplets.emplace_back(p + c, j, x[j]);
		}
	}

	// ── Random-effects block (D⁻¹ + Z'WZ), shifted by p ──
	emit_random_block_triplets(triplets, p, w, D_inv, lay, n);
}

// The position, in the values of the compressed matrix H that setFromTriplets
// made of them, of each triplet; empty unless H has one entry per triplet (no
// duplicates to add up). The triplets of a system come in the same order with
// the same rows and columns whatever its weights (the order depends on the
// design alone), so that the next matrix of the same system is H with its
// values replaced, triplet by triplet, without the counting, copying and
// sorting of setFromTriplets (refill_from_triplets).
static std::vector<int> triplet_slots(const Eigen::SparseMatrix<double> &H,
                                      const std::vector<Eigen::Triplet<double>> &triplets)
{
	std::vector<int> slot;
	if (!H.isCompressed() || (size_t) H.nonZeros() != triplets.size()) return slot;
	slot.resize(triplets.size());
	const int *outer = H.outerIndexPtr(), *inner = H.innerIndexPtr();
	for (size_t t = 0; t < triplets.size(); t++)
	{
		const int c = (int) triplets[t].col(), r = (int) triplets[t].row();
		const int *b = inner + outer[c], *e = inner + outer[c + 1];
		const int *it = std::lower_bound(b, e, r);
		if (it == e || *it != r) return {};
		slot[t] = (int) (it - inner);
	}
	return slot;
}

// The values of H replaced by those of the triplets (see triplet_slots).
// False, with H to be built again, if a triplet is not the entry it was.
static bool refill_from_triplets(Eigen::SparseMatrix<double> &H, const std::vector<int> &slot,
                                 const std::vector<Eigen::Triplet<double>> &triplets)
{
	if (slot.empty() || slot.size() != triplets.size() || (size_t) H.nonZeros() != triplets.size()) return false;
	const int *outer = H.outerIndexPtr(), *inner = H.innerIndexPtr();
	double *value = H.valuePtr();
	for (size_t t = 0; t < triplets.size(); t++)
	{
		const int k = slot[t], c = (int) triplets[t].col();
		if (inner[k] != (int) triplets[t].row() || k < outer[c] || k >= outer[c + 1]) return false;
		value[k] = triplets[t].value();
	}
	return true;
}

// A sparse LDLᵀ solver whose symbolic analysis is kept from one matrix to the
// next on a thread, while the pattern is the same: the Henderson matrices of
// a fit all have the pattern of its design, and the analysis (ordering,
// elimination tree) took as long as a factorisation at every inner solve and
// every log-determinant. The pattern is compared entry by entry, so a
// solver is never used on a pattern it was not analysed for, and the
// factorisation is the one a new solver would give. One per thread and per
// place of use (static thread_local).
struct KeptLdlt
{
	using Solver = Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower>;
	std::shared_ptr<Solver> solver;
	Eigen::Index rows = -1;
	std::vector<int> outer, inner;
	// The ticket of the factorisation that `solver` holds, if factorized()
	// made it and it succeeded; 0 otherwise. Tickets are never given twice
	// (in any thread), so a caller that was handed one can tell later whether
	// the solver still holds that very factorisation, and use it instead of
	// building and factorising the same matrix again (beta_schur_log_det).
	uint64_t ticket = 0;

	// A solver analysed for the pattern of H (compressed): the one kept, or a
	// new one if the pattern differs or the one kept is still in use (it then
	// stays with its user).
	std::shared_ptr<Solver> analysed(const Eigen::SparseMatrix<double> &H)
	{
		const Eigen::Index n = H.rows(), nnz = H.nonZeros();
		const bool same = solver && solver.use_count() == 1 && H.isCompressed() && rows == n
		                  && (Eigen::Index) inner.size() == nnz
		                  && std::equal(outer.begin(), outer.end(), H.outerIndexPtr())
		                  && std::equal(inner.begin(), inner.end(), H.innerIndexPtr());
		ticket = 0;
		if (!same)
		{
			solver = std::make_shared<Solver>();
			solver->analyzePattern(H);
			if (H.isCompressed())
			{
				rows = n;
				outer.assign(H.outerIndexPtr(), H.outerIndexPtr() + n + 1);
				inner.assign(H.innerIndexPtr(), H.innerIndexPtr() + nnz);
			}
			else rows = -1;
		}
		return solver;
	}

	// analysed(H), with H factorised and a ticket for that factorisation.
	std::shared_ptr<Solver> factorized(const Eigen::SparseMatrix<double> &H)
	{
		static std::atomic<uint64_t> last{0};
		std::shared_ptr<Solver> s = analysed(H);
		s->factorize(H);
		ticket = s->info() == Eigen::Success ? ++last : 0;
		return s;
	}
};

// The solver of the log-determinants of H_uu with several grouping factors
// (full_log_det_H and full_log_det_H_hybrid), per thread: beta_schur_log_det
// looks there for a factorisation it was given the ticket of.
static KeptLdlt &huu_log_det_solver()
{
	static thread_local KeptLdlt kept;
	return kept;
}


static double full_log_det_H(const Eigen::VectorXd &w,
                               const std::vector<Eigen::MatrixXd> &D_inv,
                               const GroupLayout &lay,
                               intptr_t n,
                               uint64_t *ticket = nullptr)   // of the sparse factorisation used (KeptLdlt), else 0
{
	intptr_t J = lay.J_total;
	if (ticket) *ticket = 0;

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

	KeptLdlt &kept = huu_log_det_solver();
	const std::shared_ptr<KeptLdlt::Solver> kept_ldlt = kept.factorized(H);
	KeptLdlt::Solver &ldlt = *kept_ldlt;
	if (ldlt.info() == Eigen::Success) {
		if (ticket) *ticket = kept.ticket;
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

	// Several grouping factors: sparse LDLᵀ, as full_log_det_H and
	// full_log_det_H_hybrid. Without pivoting, H is positive definite exactly
	// when every pivot is positive. (H used to be built and factorised here
	// as a dense J × J matrix, at every evaluation of the objective of a
	// Student-t model: with 1,500 speakers crossed with 100 words, the fit
	// took 268 s and 346 MB, against 7 s and 36 MB.)
	if (J == 0) return 0.0;
	Eigen::SparseMatrix<double> H = build_full_H_sparse(w, D_inv, lay, n);
	KeptLdlt &kept = huu_log_det_solver();
	const std::shared_ptr<KeptLdlt::Solver> kept_ldlt = kept.factorized(H);
	if (kept_ldlt->info() != Eigen::Success) return std::nullopt;
	const Eigen::VectorXd D = kept_ldlt->vectorD();
	const double tol = 1e-12 * D.cwiseAbs().maxCoeff();   // relative: H is in the units of the response for the Student t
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
    LaplaceMethod &out_method,
    uint64_t *ticket = nullptr)   // as full_log_det_H, for the weights of out_method
{
	out_method = LaplaceMethod::Exact;
	if (ticket) *ticket = 0;
	if (lay.J_total == 0) return 0.0;
	std::optional<double> exact;
	if (lay.G == 1)
	{
		exact = try_full_log_det_H(w_obs, D_inv, lay, n);   // block-diagonal fast path
	}
	else
	{
		// Crossed factors: sparse LDLᵀ as in full_log_det_H, and as
		// try_full_log_det_H, here with the ticket of the factorisation.
		// Without pivoting, H is PD exactly when every pivot is positive.
		Eigen::SparseMatrix<double> H = build_full_H_sparse(w_obs, D_inv, lay, n);
		KeptLdlt &kept = huu_log_det_solver();
		const std::shared_ptr<KeptLdlt::Solver> kept_ldlt = kept.factorized(H);
		KeptLdlt::Solver &ldlt = *kept_ldlt;
		if (ldlt.info() == Eigen::Success)
		{
			Eigen::VectorXd D = ldlt.vectorD();
			double tol = 1e-12 * D.cwiseAbs().maxCoeff();   // relative, as above
			bool pd = true;
			for (intptr_t k = 0; k < D.size() && pd; k++)
				pd = (D[k] > tol) && std::isfinite(D[k]);
			if (pd)
			{
				exact = D.array().log().sum();
				if (ticket) *ticket = kept.ticket;
			}
		}
	}
	if (exact.has_value()) return *exact;
	out_method = LaplaceMethod::FisherInfo;
	return full_log_det_H(w_fisher, D_inv, lay, n, ticket);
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
// The negative Hessian of the log density of x = (β, u) at x̂(θ), with the
// weights W of its likelihood part,
//
//   H_x = [ X'WX + Λ   X'WZ       ]
//         [ Z'WX       Z'WZ + D⁻¹ ],
//
// kept in the form that the Laplace term and the moments of β given θ need
// (audit A5b-F3, F5), and nothing of size (p + J)²: the u block
// M = Z'WZ + D⁻¹ factorised (one q × q Cholesky factor per level for one
// grouping factor, a sparse LDLᵀ for several), K = Z'WX, M⁻¹K, and the Schur
// complement S = X'WX + Λ − K'M⁻¹K with its Cholesky factor. Then
//
//   Var(β | θ) = (H_x⁻¹)_ββ = S⁻¹,
//
// and for observation i, with W_i = (x_i, z_i), a_i = M⁻¹z_i and
// c_i = x_i − K'a_i = x_i − (M⁻¹K)'z_i (block inverse of H_x):
//
//   (H_x⁻¹ W_i)_β = S⁻¹ c_i,      W_i' H_x⁻¹ W_i = z_i'a_i + c_i'S⁻¹c_i,
//
// which is all the simplified-Laplace shift of the mean needs
// (latent_beta_moments). The cost is that of the Laplace term itself:
// O(n(q² + p²) + J q³) for one grouping factor.
struct LatentHessian
{
	bool ok = false;
	intptr_t G = 0;
	Eigen::VectorXd w;                                  // the weights W
	std::vector<Eigen::LLT<Eigen::MatrixXd>> blocks;    // G == 1: M_j = L_j L_j', one per level
	std::shared_ptr<Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower>> sparse;   // G > 1
	Eigen::MatrixXd MiK;                                // M⁻¹K (J × p)
	Eigen::LLT<Eigen::MatrixXd> llt_S;                  // S = R R'
};

// log|S_β|, or nullopt when S_β (or the H_uu it eliminates) is not
// numerically positive definite, as with observed weights that are negative
// for some observations. With `keep`, the factorisation is kept there (see
// LatentHessian) when it succeeds; the value is the same either way.
static std::optional<double> beta_schur_log_det(
    const Eigen::VectorXd &w,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const Eigen::MatrixXd &Lambda,
    LatentHessian *keep = nullptr,
    uint64_t huu_ticket = 0)   // of a factorisation of H_uu with these w and D_inv (see below), or 0
{
	const intptr_t J = lay.J_total;
	Eigen::MatrixXd S = Lambda;
	S.noalias() += Xm.transpose() * w.asDiagonal() * Xm;
	std::vector<Eigen::LLT<Eigen::MatrixXd>> kept_blocks;
	std::shared_ptr<Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower>> kept_sparse;
	Eigen::MatrixXd MiK;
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
			if (keep)
			{
				kept_blocks.reserve((size_t) lay.J[0]);
				MiK.resize(J, p);
			}
			for (intptr_t j = 0; j < lay.J[0]; j++)
			{
				Eigen::LLT<Eigen::MatrixXd> llt(blocks[j]);
				if (llt.info() != Eigen::Success) return std::nullopt;
				const Eigen::MatrixXd Y = llt.matrixL().solve(K.middleRows(j * qg, qg));
				S.noalias() -= Y.transpose() * Y;
				if (keep)
				{
					MiK.middleRows(j * qg, qg) = llt.matrixU().solve(Y);
					kept_blocks.push_back(std::move(llt));
				}
			}
		}
		else
		{
			// H_uu was factorised for the log-determinant of the Laplace
			// term just before (solve_pirls): with the ticket of that
			// factorisation, and if the solver of the log-determinants still
			// holds it (nothing was factorised there since), it is used as
			// it is; the matrix is built and factorised here otherwise. The
			// factors are the same either way.
			// (Kept by `keep` when it succeeds: KeptLdlt then gives the
			// next call another solver while that one is in use.)
			std::shared_ptr<KeptLdlt::Solver> ldlt;
			KeptLdlt &done = huu_log_det_solver();
			if (huu_ticket != 0 && done.ticket == huu_ticket && done.solver && done.solver->rows() == J)
				ldlt = done.solver;
			else
			{
				Eigen::SparseMatrix<double> H = build_full_H_sparse(w, D_inv, lay, n);
				static thread_local KeptLdlt kept;
				ldlt = kept.analysed(H);
				ldlt->factorize(H);
			}
			if (ldlt->info() != Eigen::Success) return std::nullopt;
			const Eigen::VectorXd &D = ldlt->vectorD();
			const double tol = 1e-12 * D.cwiseAbs().maxCoeff();
			for (intptr_t k = 0; k < D.size(); k++)
				if (!(D[k] > tol) || !std::isfinite(D[k])) return std::nullopt;
			Eigen::MatrixXd HiK = ldlt->solve(K);
			S.noalias() -= K.transpose() * HiK;
			if (keep)
			{
				MiK = std::move(HiK);
				kept_sparse = std::move(ldlt);
			}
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
	if (keep)
	{
		keep->ok = true;
		keep->G = lay.G;
		keep->w = w;
		keep->blocks = std::move(kept_blocks);
		keep->sparse = std::move(kept_sparse);
		keep->MiK = std::move(MiK);
		keep->llt_S = std::move(llt_s);
	}
	return ld;
}

// Selected inversion (Takahashi, Fagan & Chen 1973; Erisman & Tinney 1975):
// the entries of M⁻¹ on the pattern of the factor L of P M P' = L D L', from
// Z = L'⁻¹ D⁻¹ L⁻¹, column by column from the last, by
//
//   Z_ij = −Σ_{k ∈ s(j)} L_kj Z_ik  (i ∈ s(j)),   Z_jj = 1/D_j − Σ_{k ∈ s(j)} L_kj Z_kj,
//
// s(j) the rows of column j of L below the diagonal. The pattern of L is
// closed under this (s(j) is a clique of the filled graph), and holds every
// pair of random effects that one observation touches (they are an entry of
// M). Cost of the order of the factorisation itself.
struct SelectedInverse
{
	const Eigen::SparseMatrix<double> *L = nullptr;
	Eigen::VectorXd diag;               // Z_jj
	std::vector<double> val;            // Z on the pattern of L, aligned with its values
	Eigen::VectorXi perm;               // position in P M P' of each index of M

	explicit SelectedInverse(const Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower> &ldlt)
	{
		L = &ldlt.matrixL().nestedExpression();
		const intptr_t N = L->cols();
		const Eigen::VectorXd &D = ldlt.vectorD();
		const int *Lp = L->outerIndexPtr();
		const int *Li = L->innerIndexPtr();
		const double *Lx = L->valuePtr();
		diag.resize(N);
		val.assign((size_t) L->nonZeros(), 0.0);
		perm.resize(N);
		const auto &Pi = ldlt.permutationP().indices();
		for (intptr_t a = 0; a < N; a++) perm[a] = (Pi.size() == N) ? Pi[a] : int(a);
		// Column j: Z_ij for i ∈ s(j) accumulated in `work` (position of i in
		// s(j) from `where`), each stored pair (r, c) of the columns c ∈ s(j)
		// visited once: Z_rc enters Z_rj with L_cj and Z_cj with L_rj.
		//
		// A column c that is full below its diagonal (every row c + 1 … N − 1:
		// the columns of the dense block that the ordering leaves for the
		// end, the smaller grouping factor of a crossed design) holds row r
		// at a known place, so that the rows of s(j) are read there directly
		// instead of being looked for among all its entries: the same
		// products, added in the same order. (With 1 211 words crossed with
		// 45 subjects of 3 effects, a word's column has some 20 rows, all in
		// the block of the subjects, whose columns have up to 134: six
		// entries in seven were scanned for nothing, and the selected
		// inverse took three times as long as the factorisation.)
		std::vector<char> full((size_t) N, 0);
		for (intptr_t c = 0; c < N; c++) full[(size_t) c] = (end(c) - Lp[c] == (int) (N - 1 - c)) ? 1 : 0;
		std::vector<int> where((size_t) N, -1);
		std::vector<double> work;
		for (intptr_t j = N - 1; j >= 0; j--)
		{
			const int b = Lp[j], e = end(j), m = e - b;
			work.assign((size_t) m, 0.0);
			for (int a = 0; a < m; a++) where[(size_t) Li[b + a]] = a;
			for (int a = 0; a < m; a++)
			{
				const int c = Li[b + a];
				const double lcj = Lx[b + a];
				work[(size_t) a] += lcj * diag[c];
				if (full[(size_t) c])
				{
					// Z_rc is at Lp[c] + r − c − 1; the rows of s(j) below c are
					// those after a (the rows of a column are in order).
					const double *zc = val.data() + Lp[c] - (c + 1);
					for (int t = a + 1; t < m; t++)
					{
						const double z = zc[Li[b + t]];
						work[(size_t) t] += lcj * z;
						work[(size_t) a] += Lx[b + t] * z;
					}
					continue;
				}
				for (int pp = Lp[c], pe = end(c); pp < pe; pp++)
				{
					const int t = where[(size_t) Li[pp]];
					if (t < 0) continue;
					const double z = val[(size_t) pp];
					work[(size_t) t] += lcj * z;
					work[(size_t) a] += Lx[b + t] * z;
				}
			}
			double acc = 0.0;
			for (int a = 0; a < m; a++)
			{
				val[(size_t) (b + a)] = -work[(size_t) a];
				acc += Lx[b + a] * val[(size_t) (b + a)];
				where[(size_t) Li[b + a]] = -1;
			}
			diag[j] = 1.0 / D[j] - acc;
		}
	}

	int end(intptr_t c) const
	{
		const int *Lp = L->outerIndexPtr();
		return L->isCompressed() ? Lp[c + 1] : Lp[c] + L->innerNonZeroPtr()[c];
	}

	// Z_ik for i, k in the factor's order; NaN if (i, k) is not in the pattern.
	double at(int i, int k) const
	{
		if (i == k) return diag[i];
		const int c = std::min(i, k), r = std::max(i, k);
		const int *Li = L->innerIndexPtr();
		const int b = L->outerIndexPtr()[c], e = end(c);
		const int *pos = std::lower_bound(Li + b, Li + e, r);
		if (pos == Li + e || *pos != r) return std::numeric_limits<double>::quiet_NaN();
		return val[(size_t) (pos - Li)];
	}
};

// Var(β | θ) = S⁻¹ and, given ℓ‴(η̂_i) (`ell3`, or null for none), the
// simplified-Laplace shift of the mean of β (audit A5b-D5)
//
//   δ = ½ Σ_i ℓ‴(η̂_i) (H_x⁻¹W_i)_β (W_i'H_x⁻¹W_i) = ½ S⁻¹ Σ_i ℓ‴(η̂_i) v_i c_i,
//   v_i = z_i'M⁻¹z_i + c_i'S⁻¹c_i,
//
// from the factorised Hessian (see LatentHessian). With `eta_var`, also v_i
// itself for every observation, Var(η_i) under the normal approximation (WAIC
// and LOO without draws); with `V` (p × p), c_i'Vc_i in place of c_i'S⁻¹c_i
// (the Gaussian grid point gives S⁻¹ from its own, better conditioned solve;
// the shift is then not computed). With `u_delta` and several random terms,
// the same shift for u (empty without ell3):
// δ_u = ½ M⁻¹ Σ_i ℓ‴(η̂_i) v_i z_i − M⁻¹K δ.
static void latent_beta_moments(const LatentHessian &h, const Eigen::VectorXd *ell3,
                                const Eigen::Map<Matrix<double>> &Xm, const GroupLayout &lay,
                                intptr_t n, intptr_t p, Eigen::MatrixXd &vcov, Eigen::VectorXd &delta,
                                Eigen::VectorXd *eta_var = nullptr, const Eigen::MatrixXd *V = nullptr,
                                Eigen::VectorXd *u_delta = nullptr)
{
	if (!V) vcov = h.llt_S.solve(Eigen::MatrixXd::Identity(p, p));
	delta = Eigen::VectorXd::Zero(p);
	const bool shift = !V && ell3 && ell3->size() == n;
	if (!shift && !eta_var) return;
	if (eta_var) eta_var->resize(n);
	const bool shift_u = shift && u_delta && lay.J_total > 0 && lay.G > 1;
	Eigen::VectorXd ru = Eigen::VectorXd::Zero(shift_u ? lay.J_total : 0);
	std::optional<SelectedInverse> sel;
	if (lay.J_total > 0 && lay.G > 1) sel.emplace(*h.sparse);
	const auto R = h.llt_S.matrixL();
	Eigen::VectorXd r = Eigen::VectorXd::Zero(p), c(p), zq;
	// The triangular solves of a row are made in place in these vectors: the
	// same solves as R.solve(c), without a vector allocated for every row.
	Eigen::VectorXd c_solved(p), zq_solved;
	std::vector<int> pos;
	std::vector<double> zval;
	for (intptr_t i = 0; i < n; i++)
	{
		c = Xm.row(i).transpose();
		double zMz = 0.0;
		if (lay.J_total > 0 && lay.G == 1)
		{
			const intptr_t q = lay.q[0], j = (*lay.group_indices[0])[i];
			zq.resize(q);
			for (intptr_t t = 0; t < q; t++) zq[t] = lay.Z(0, i, t);
			c.noalias() -= h.MiK.middleRows(j * q, q).transpose() * zq;
			zq_solved = zq;
			h.blocks[(size_t) j].matrixL().solveInPlace(zq_solved);
			zMz = zq_solved.squaredNorm();
		}
		else if (lay.J_total > 0)
		{
			pos.clear();
			zval.clear();
			for (intptr_t g = 0; g < lay.G; g++)
			{
				const intptr_t q = lay.q[g];
				const intptr_t base = lay.offset[g] + (*lay.group_indices[g])[i] * q;
				for (intptr_t t = 0; t < q; t++)
				{
					const double z = lay.Z(g, i, t);
					c.noalias() -= z * h.MiK.row(base + t).transpose();
					pos.push_back(sel->perm[base + t]);
					zval.push_back(z);
				}
			}
			bool found = true;
			for (size_t a = 0; a < pos.size() && found; a++)
				for (size_t b = 0; b < pos.size(); b++)
				{
					if (zval[a] == 0.0 || zval[b] == 0.0) continue;
					const double s = sel->at(pos[a], pos[b]);
					if (std::isnan(s)) { found = false; break; }
					zMz += zval[a] * zval[b] * s;
				}
			if (!found)
			{
				// Not in the pattern (cannot happen with the matrix as built):
				// one solve.
				Eigen::VectorXd zi = Eigen::VectorXd::Zero(lay.J_total);
				for (intptr_t g = 0; g < lay.G; g++)
				{
					const intptr_t q = lay.q[g];
					const intptr_t base = lay.offset[g] + (*lay.group_indices[g])[i] * q;
					for (intptr_t t = 0; t < q; t++) zi[base + t] += lay.Z(g, i, t);
				}
				zMz = zi.dot(h.sparse->solve(zi));
			}
		}
		double cSc;
		if (V) cSc = c.dot(*V * c);
		else
		{
			c_solved = c;
			R.solveInPlace(c_solved);
			cSc = c_solved.squaredNorm();
		}
		const double v = zMz + cSc;
		if (eta_var) (*eta_var)[i] = v;
		if (shift) r.noalias() += ((*ell3)[i] * v) * c;
		if (shift_u)
			for (intptr_t g = 0; g < lay.G; g++)
			{
				const intptr_t q = lay.q[g], base = lay.offset[g] + (*lay.group_indices[g])[i] * q;
				for (intptr_t t = 0; t < q; t++) ru[base + t] += (*ell3)[i] * v * lay.Z(g, i, t);
			}
	}
	if (shift) delta = 0.5 * h.llt_S.solve(r);
	if (shift_u)
	{
		*u_delta = h.sparse->solve(ru);
		*u_delta = 0.5 * *u_delta - h.MiK * delta;
	}
}

// The term to add to an objective that has the Laplace approximation of u
// alone at x̂(θ), with weights w and log-determinant log_det_uu in its
// ½ log|H_uu|, to give that of (β, u) jointly (see above):
// ½ log|S_β(w)| − (p/2) log 2π. If S_β(w) is not positive definite, the
// whole Hessian takes the working weights w_fallback (non-negative), as
// the u block alone does when H_uu is not (full_log_det_H_hybrid), and the
// term also replaces ½ log_det_uu by ½ log|H_uu(w_fallback)|. +∞ (the point
// is rejected) if even that fails. With `keep`, the factorised Hessian of
// the weights the term used is kept there (LatentHessian), so that the
// moments of β given θ come from the same matrix as the term (audit A5b-F3).
static double joint_beta_laplace_term(
    const Eigen::VectorXd &w, double log_det_uu, const Eigen::VectorXd &w_fallback,
    const Eigen::Map<Matrix<double>> &Xm,
    const std::vector<Eigen::MatrixXd> &D_inv,
    const GroupLayout &lay,
    intptr_t n, intptr_t p,
    const Eigen::MatrixXd &Lambda,
    LatentHessian *keep = nullptr,
    uint64_t huu_ticket = 0)   // of the factorisation of H_uu with w that gave log_det_uu, or 0
{
	static const double log_2pi = std::log(2.0 * M_PI);
	if (auto s = beta_schur_log_det(w, Xm, D_inv, lay, n, p, Lambda, keep, huu_ticket))
		return 0.5 * *s - 0.5 * double(p) * log_2pi;
	if (auto s = beta_schur_log_det(w_fallback, Xm, D_inv, lay, n, p, Lambda, keep))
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
    const PriorSpec &priors, const Array<String> &coef_names,
    LatentHessian *keep = nullptr)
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
			                               student->log_det, w_irls, Xm, D_inv, lay, n, p, Lambda, keep);
		// No random effects: no u block.
		return joint_beta_laplace_term(w_exact, 0.0, w_irls, Xm, D_inv, lay, n, p, Lambda, keep);
	}
	return joint_beta_laplace_term(res.laplace_w, res.log_det_Huu, res.working_w, Xm, D_inv, lay, n, p, Lambda,
	                               keep, res.huu_ticket);
}


// =====================================================================
// Gaussian Henderson solve with Cholesky-parameterized covariance
// =====================================================================
//
// One-shot Henderson system for Gaussian LMM with known σ² and
// generalized Z design matrix.  Supports random slopes via the
// Cholesky-parameterized D_g for each grouping factor.
//
// Used only by the diagnostics of the Bayesian grid integration
// (PHON_INLA_BAYES_DIAG): it builds and factorises a dense (p + J) × (p + J)
// matrix at every call, and forms D⁻¹. The objective, the final solve, the
// covariance, the Satterthwaite derivatives, evaluate() and the grid points
// of Gaussian mixed models use GaussianSystem (lme4's form, sparse) instead
// (audit A3a-F3, A3a-F8, A5b-F5).
//
// The Henderson system for Gaussian is linear, so no PIRLS iteration
// is needed — a single solve gives the exact (β̂, û) for given θ.

[[maybe_unused]] static ProfiledResult solve_gaussian_henderson(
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
//
// The gradient. An unstructured term of q effects has q(q + 1)/2 parameters,
// 28 for q = 7, and a finite-difference gradient takes two evaluations for
// each. The exact gradient adds about one and a half times the time of an
// evaluation, whatever the number of parameters. With V = Σ_g Z_g (I ⊗ Λ_g Λ_g') Z_g' + σ²I
// and P = V⁻¹ − V⁻¹X (X'V⁻¹X)⁻¹ X'V⁻¹, the derivative of twice the objective
// in a parameter of V is tr(P ∂V) − y'P ∂V P y under REML and
// tr(V⁻¹ ∂V) − y'P ∂V P y under ML (Harville 1977). For the entries of Λ_g this
// gives, summing over the levels j of g,
//
//     ∂f/∂Λ_g = Σ_j { [Z'ZΛK⁻¹]_jj/σ² − W_j S⁻¹ T_j' − w_j v_j' }   (lower part),
//
//     T = Λ'Z'V⁻¹X = K⁻¹Λ'Z'X/σ²,   W = Z'V⁻¹X = (Z'X − Z'ZΛT)/σ²,
//     w = Z'Py = Z'(y − Xβ̂ − ZΛv̂)/σ²   (and v̂ = Λ'w),
//
// the term in S only under REML. No inverse of Λ_g appears, so that the
// expression holds at the boundary too, like the objective. For σ, V is
// homogeneous of degree 1 in (σ², D), which gives without any further trace
//
//     ∂f/∂log σ = n − J + tr K⁻¹ − rss/σ² [− p + tr(S⁻¹T'T) under REML].
//
// Only the blocks of K⁻¹ on the pattern of Z'Z are needed (selected inversion:
// from the inverse of the dense remainder, or SelectedInverse for the sparse
// LDL').

// The choice of factorisation (see GaussianSystem's constructor): below
// GAUSS_DENSE_REMAINDER_SMALL effects the dense remainder is always cheap;
// above, the sparse LDL' is taken when its symbolic analysis predicts at
// least GAUSS_DENSE_SPEEDUP times fewer operations, or when the dense
// remainder would need more than GAUSS_DENSE_REMAINDER_BYTES.
static constexpr intptr_t GAUSS_DENSE_REMAINDER_SMALL = 1000;
static constexpr double GAUSS_DENSE_SPEEDUP = 5.0;
static constexpr double GAUSS_DENSE_REMAINDER_BYTES = 2e9;
// F, the coupling of g* with the other factors, is multiplied densely when
// that takes at most GAUSS_DENSE_F_SPEEDUP times the operations of its pattern
// (measured: the two take the same time at about 5).
static constexpr double GAUSS_DENSE_F_SPEEDUP = 5.0;
// The gradient needs the inverse of the dense remainder beside its factor:
// it is available as long as the two together fit in the same memory (a
// remainder of 11,180 effects); beyond, the optimiser takes finite differences.
static constexpr double GAUSS_GRADIENT_BYTES = 0.5 * GAUSS_DENSE_REMAINDER_BYTES;

// The sparse LDL' of GaussianSystem. analyzePattern() already sizes the columns
// of the factor, but matrixL() can only be called after a factorisation (Eigen
// asserts it): this gives the number of entries below the diagonal of column j
// from the symbolic analysis alone.
struct SparseLDLT : Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>, Eigen::Lower>
{
	intptr_t column_count(intptr_t j) const
	{
		eigen_assert(m_analysisIsOk && "analyzePattern() must be called first");
		return m_matrix.outerIndexPtr()[j + 1] - m_matrix.outerIndexPtr()[j];
	}
};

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

struct GaussianGradient
{
	std::vector<Eigen::MatrixXd> dL;   // per group: ∂f/∂Λ_g (lower triangular)
	double dlog_sigma = 0.0;           // ∂f/∂log σ, Λ held fixed
};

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
	                     double *cancellation = nullptr, GaussianGradient *gradient = nullptr);

	// Whether solve() can give the gradient of the NLL (without priors only).
	bool has_gradient() const { return !block || 8.0 * double(JR) * double(JR) <= GAUSS_GRADIENT_BYTES; }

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
	std::unique_ptr<SparseLDLT> sldlt;
	Eigen::VectorXd d_isqrt;

	void setup_block();
	void setup_sparse();
	bool factor(const std::vector<Eigen::MatrixXd> &L, double inv_s2, double &log_det);
	void forward(Eigen::MatrixXd &M) const;    // M ← L⁻¹ M  (M in the factor's order)
	void backward(Eigen::MatrixXd &M) const;   // M ← L'⁻¹ M
	// Σ_j [Z'ZΛK⁻¹]_jj of every group (added to dL) and tr K⁻¹, from the
	// factor of the last call of factor().
	double add_inverse_blocks(const std::vector<Eigen::MatrixXd> &L, std::vector<Eigen::MatrixXd> &dL) const;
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
		double sparse_ops = 0.0;
		bool have_counts = false;
		for (intptr_t j = 0; j < J; j++)
		{
			const double c = double(sldlt->column_count(j));
			have_counts |= (c > 0.0);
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
	// F densely when BLAS-3 products pay (crossed designs in which most levels
	// of the two factors meet) and it is small enough. F F' takes J_R² J*
	// operations densely, and rows² q* for every level of g* through the
	// pattern of F.
	double sparse_ops = 0.0;
	for (intptr_t j = 0; j < nls; j++)
		sparse_ops += double(frow[j + 1] - frow[j]) * double(frow[j + 1] - frow[j]) * double(qs);
	const double full = double(JR) * double(Js);
	dense_F = (GAUSS_DENSE_F_SPEEDUP * sparse_ops >= double(JR) * full) && (full <= 2e7);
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
	sldlt = std::make_unique<SparseLDLT>();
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
		std::vector<double> acc;
		for (intptr_t j = 0; j < nls; j++)
		{
			const intptr_t nrow = frow[j + 1] - frow[j];
			const double *Fj = fval.data() + frow[j] * qs;
			const intptr_t *rows = frow_r.data() + frow[j];
			// Column by column of SR (the order of its storage).
			if ((intptr_t) acc.size() < nrow) acc.resize((size_t) nrow);
			for (intptr_t b = 0; b < nrow; b++)
			{
				for (intptr_t a = b; a < nrow; a++) acc[a] = Fj[a] * Fj[b];
				for (intptr_t c = 1; c < qs; c++)
				{
					const double *fc = Fj + c * nrow;
					for (intptr_t a = b; a < nrow; a++) acc[a] += fc[a] * fc[b];
				}
				double *col = &SR(0, rows[b]);
				for (intptr_t a = b; a < nrow; a++) col[rows[a]] -= acc[a];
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
	for (intptr_t c = 0; c < k; c++)
		for (intptr_t j = 0; j < nls; j++) small_lsolve(ld.data() + j * qs * qs, qs, &M(j * qs, c), 1);
	if (JR == 0) return;
	auto MR = M.bottomRows(JR);
	if (dense_F)
	{
		MR.noalias() -= Fd * M.topRows(Js);
	}
	else
	{
		for (intptr_t c = 0; c < k; c++)
			for (intptr_t j = 0; j < nls; j++)
			{
				const intptr_t nrow = frow[j + 1] - frow[j];
				const double *Fj = fval.data() + frow[j] * qs;
				const intptr_t *rows = frow_r.data() + frow[j];
				const double *Mj = &M(j * qs, c);
				for (intptr_t rr = 0; rr < nrow; rr++)
				{
					double acc = 0.0;
					for (intptr_t t = 0; t < qs; t++) acc += Fj[rr + t * nrow] * Mj[t];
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
			for (intptr_t c = 0; c < k; c++)
				for (intptr_t j = 0; j < nls; j++)
				{
					const intptr_t nrow = frow[j + 1] - frow[j];
					const double *Fj = fval.data() + frow[j] * qs;
					const intptr_t *rows = frow_r.data() + frow[j];
					for (intptr_t t = 0; t < qs; t++)
					{
						double acc = 0.0;
						for (intptr_t rr = 0; rr < nrow; rr++) acc += Fj[rr + t * nrow] * MR(rows[rr], c);
						M(j * qs + t, c) -= acc;
					}
				}
		}
	}
	for (intptr_t c = 0; c < k; c++)
		for (intptr_t j = 0; j < nls; j++) small_ltsolve(ld.data() + j * qs * qs, qs, &M(j * qs, c), 1);
}

ProfiledResult GaussianSystem::solve(const std::vector<Eigen::MatrixXd> &L, double sigma2,
                                     const PriorSpec *priors, const Array<String> *coef_names,
                                     bool use_reml, Eigen::MatrixXd *vcov_beta, double *cancellation,
                                     GaussianGradient *gradient)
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
	for (intptr_t c = 0; c <= p; c++)
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			const double *Lg = L[g].data();
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				const intptr_t base = lay.offset[g] + j * q;
				const double *zx = &ZtXy(base, c);
				for (intptr_t t = 0; t < q; t++)
				{
					double acc = 0.0;
					for (intptr_t r = t; r < q; r++) acc += Lg[r + t * q] * zx[r];
					M(pos[base + t], c) = inv_s2 * acc;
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
	const Eigen::VectorXd resid = y_work - fit;
	const double rss = resid.squaredNorm();
	add_offset(fit, off_ptr);
	res.mu = std::move(fit);   // identity link

	const double cond_nll = rss / (2.0 * sigma2) + 0.5 * n * std::log(2.0 * M_PI * sigma2);
	// The Gaussian constants of the u prior and of the Laplace term cancel
	// (J/2 log 2π each).
	res.laplace_nll = cond_nll + 0.5 * vtv + 0.5 * log_det_vv;
	if (use_reml) res.laplace_nll += 0.5 * log_det_s - log_det_A - 0.5 * double(p) * std::log(2.0 * M_PI);
	if (priors && coef_names) res.laplace_nll += fixed_prior_nll(res.beta, *priors, *coef_names, p);
	if (!std::isfinite(res.laplace_nll)) res.laplace_nll = std::numeric_limits<double>::infinity();
	if (!gradient) return res;

	// The gradient (see above).
	assert(!priors && has_gradient());
	gradient->dL.resize(G);
	for (intptr_t g = 0; g < G; g++) gradient->dL[g] = Eigen::MatrixXd::Zero(lay.q[g], lay.q[g]);
	const double trace_Kinv = add_inverse_blocks(L, gradient->dL);
	for (auto &d : gradient->dL) d *= inv_s2;
	gradient->dlog_sigma = double(n - J) + trace_Kinv - rss * inv_s2;

	// w = Z'Py and the term w v'.
	for (intptr_t g = 0; g < G; g++)
	{
		const auto &idx = *lay.group_indices[g];
		const intptr_t q = lay.q[g];
		const double *Z = lay.Z_data[g];
		Eigen::MatrixXd w = Eigen::MatrixXd::Zero(q, lay.J[g]);
		for (intptr_t i = 0; i < n; i++)
			for (intptr_t t = 0; t < q; t++) w(t, idx[i]) += Z[i * q + t] * resid[i];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t base = lay.offset[g] + j * q;
			for (intptr_t c = 0; c < q; c++)
			{
				const double vc = inv_s2 * vv(pos[base + c], 0);
				for (intptr_t r = c; r < q; r++) gradient->dL[g](r, c) -= w(r, j) * vc;
			}
		}
	}

	if (use_reml)
	{
		// T' and (ΛT)' in the natural order of the effects, one column per
		// effect; then W' = (X'Z − (ΛT)'Z'Z)/σ².
		Eigen::MatrixXd Tf = M.leftCols(p);
		backward(Tf);
		Eigen::MatrixXd Tt(p, J), LTt(p, J);
		for (intptr_t i = 0; i < J; i++) Tt.col(i) = Tf.row(pos[i]).transpose();
		Eigen::MatrixXd Wt = ZtXy.leftCols(p).transpose();
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				const intptr_t base = lay.offset[g] + j * q;
				LTt.middleCols(base, q).noalias() = Tt.middleCols(base, q).lazyProduct(L[g].transpose());
				const Eigen::Map<const Eigen::MatrixXd> B(diagB[g].data() + j * q * q, q, q);
				Wt.middleCols(base, q).noalias() -= LTt.middleCols(base, q).lazyProduct(B);
			}
		}
		for (const CrossSet &cs : cross)
		{
			const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
			for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
			{
				const intptr_t b1 = lay.offset[cs.g1] + cs.j1[k] * q1, b2 = lay.offset[cs.g2] + cs.j2[k] * q2;
				const Eigen::Map<const Eigen::MatrixXd> B(cs.B.data() + k * q1 * q2, q2, q1);
				Wt.middleCols(b1, q1).noalias() -= LTt.middleCols(b2, q2).lazyProduct(B);
				Wt.middleCols(b2, q2).noalias() -= LTt.middleCols(b1, q1).lazyProduct(B.transpose());
			}
		}
		const Eigen::MatrixXd SiTt = llt_s.solve(Tt);
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				const intptr_t base = lay.offset[g] + j * q;
				for (intptr_t c = 0; c < q; c++)
					for (intptr_t r = c; r < q; r++)
						gradient->dL[g](r, c) -= inv_s2 * Wt.col(base + r).dot(SiTt.col(base + c));
			}
		}
		gradient->dlog_sigma += Tt.cwiseProduct(SiTt).sum() - double(p);
	}
	for (auto &d : gradient->dL) d.triangularView<Eigen::StrictlyUpper>().setZero();
	return res;
}

double GaussianSystem::add_inverse_blocks(const std::vector<Eigen::MatrixXd> &L, std::vector<Eigen::MatrixXd> &dL) const
{
	double trace = 0.0;
	std::vector<double> tmp((size_t) (qmax * qmax));
	// out += B L K, for B (qa × qb), lower triangular L (qb × qb) and K
	// (qb × qc) given by its entries: K(r, c) = k[r rs + c cs]. With tB, B is
	// given by its transpose.
	auto add_BLK = [&](Eigen::MatrixXd &out, const double *B, bool tB, const Eigen::MatrixXd &Lb, const double *k,
	                   intptr_t rs, intptr_t cs) {
		const intptr_t qa = out.rows(), qb = Lb.rows(), qc = out.cols();
		const double *l = Lb.data();
		for (intptr_t c = 0; c < qc; c++)
		{
			for (intptr_t r = 0; r < qb; r++)
			{
				double acc = 0.0;
				for (intptr_t m = 0; m <= r; m++) acc += l[r + m * qb] * k[m * rs + c * cs];
				tmp[r] = acc;
			}
			double *o = &out(0, c);
			for (intptr_t m = 0; m < qb; m++)
				for (intptr_t r = 0; r < qa; r++) o[r] += (tB ? B[m + r * qb] : B[r + m * qa]) * tmp[m];
		}
	};
	// The contribution of the diagonal block Ki of K⁻¹ of level j of group g,
	// and of the block Ki = [K⁻¹]_(j2, j1) (q2 × q1, or its transpose) of a
	// pair of levels.
	auto add_diag = [&](intptr_t g, intptr_t j, const double *Ki, intptr_t ldk) {
		const intptr_t q = lay.q[g];
		for (intptr_t t = 0; t < q; t++) trace += Ki[t + t * ldk];
		add_BLK(dL[g], diagB[g].data() + j * q * q, false, L[g], Ki, 1, ldk);
	};
	auto add_pair = [&](const CrossSet &cs, intptr_t k, const double *Ki, intptr_t ldk, bool transposed) {
		const double *B = cs.B.data() + k * lay.q[cs.g1] * lay.q[cs.g2];
		const intptr_t rs = transposed ? ldk : 1, cst = transposed ? 1 : ldk;
		add_BLK(dL[cs.g2], B, false, L[cs.g1], Ki, cst, rs);
		add_BLK(dL[cs.g1], B, true, L[cs.g2], Ki, rs, cst);
	};

	if (!block)
	{
		const SelectedInverse inv(*sldlt);
		Eigen::MatrixXd Ki;
		auto fill = [&](intptr_t b2, intptr_t q2, intptr_t b1, intptr_t q1) {
			Ki.resize(q2, q1);
			for (intptr_t c = 0; c < q1; c++)
				for (intptr_t r = 0; r < q2; r++) Ki(r, c) = inv.at((int) pos[b2 + r], (int) pos[b1 + c]);
		};
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = lay.q[g];
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				fill(lay.offset[g] + j * q, q, lay.offset[g] + j * q, q);
				add_diag(g, j, Ki.data(), q);
			}
		}
		for (const CrossSet &cs : cross)
		{
			const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
			for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
			{
				fill(lay.offset[cs.g2] + cs.j2[k] * q2, q2, lay.offset[cs.g1] + cs.j1[k] * q1, q1);
				add_pair(cs, k, Ki.data(), q2, false);
			}
		}
		return trace;
	}

	// The blocks of the other grouping factors: the inverse of the remainder.
	Eigen::MatrixXd Rinv = Eigen::MatrixXd::Identity(JR, JR);
	if (JR > 0)
	{
		SR.triangularView<Eigen::Lower>().solveInPlace(Rinv);
		SR.triangularView<Eigen::Lower>().transpose().solveInPlace(Rinv);
	}
	for (intptr_t g = 0; g < G; g++)
	{
		if (g == gs) continue;
		const intptr_t q = lay.q[g];
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t r0 = roff[g] + j * q;
			add_diag(g, j, &Rinv(r0, r0), JR);
		}
	}
	for (const CrossSet &cs : cross)
	{
		if (cs.g1 == gs || cs.g2 == gs) continue;
		const intptr_t q1 = lay.q[cs.g1], q2 = lay.q[cs.g2];
		for (intptr_t k = 0; k < (intptr_t) cs.j1.size(); k++)
			add_pair(cs, k, &Rinv(roff[cs.g2] + cs.j2[k] * q2, roff[cs.g1] + cs.j1[k] * q1), JR, false);
	}

	// Those of g*, level by level: with l the factor of the level's own block
	// and Y = R⁻¹F, −Y l⁻¹ for its pairs and l'⁻¹(I + F'Y) l⁻¹ on the diagonal.
	Eigen::MatrixXd RF;
	if (JR > 0 && dense_F) RF.noalias() = Rinv * Fd;
	Eigen::MatrixXd Y, Kd;
	for (intptr_t j = 0; j < nls; j++)
	{
		const double *lj = ld.data() + j * qs * qs;
		Kd = Eigen::MatrixXd::Identity(qs, qs);
		const intptr_t nrow = (JR > 0) ? frow[j + 1] - frow[j] : 0;
		if (nrow > 0)
		{
			const intptr_t *rows = frow_r.data() + frow[j];
			const Eigen::Map<const Eigen::MatrixXd> Fj(fval.data() + frow[j] * qs, nrow, qs);
			Y.resize(nrow, qs);
			for (intptr_t c = 0; c < qs; c++)
			{
				if (dense_F)
				{
					for (intptr_t r = 0; r < nrow; r++) Y(r, c) = RF(rows[r], j * qs + c);
				}
				else
				{
					for (intptr_t r = 0; r < nrow; r++)
					{
						const double *col = &Rinv(0, rows[r]);
						double acc = 0.0;
						for (intptr_t k = 0; k < nrow; k++) acc += col[rows[k]] * Fj(k, c);
						Y(r, c) = acc;
					}
				}
			}
			Kd.noalias() += Fj.transpose().lazyProduct(Y);
			for (intptr_t r = 0; r < nrow; r++) small_ltsolve(lj, qs, &Y(r, 0), nrow);
			Y *= -1.0;   // now −Y l⁻¹
			intptr_t r0 = 0;
			for (const Link &lk : links[j])
			{
				add_pair(cross[lk.set], lk.pair, &Y(r0, 0), nrow, !lk.gs_first);
				r0 += lk.qg;
			}
		}
		for (intptr_t c = 0; c < qs; c++) small_ltsolve(lj, qs, &Kd(0, c), 1);
		for (intptr_t r = 0; r < qs; r++) small_ltsolve(lj, qs, &Kd(r, 0), qs);
		add_diag(gs, j, Kd.data(), qs);
	}
	return trace;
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

	GaussianSystem &system() const
	{
		if (!sys) sys = std::make_shared<GaussianSystem>(Xm, ym, lay, n, p, off_ptr, !(priors && coef_names));
		return *sys;
	}

	// The exact gradient (see GaussianSystem), for the fits without priors.
	bool has_gradient() const { return !priors && system().has_gradient(); }

	// eval(θ) and its derivatives in the entries of every Cholesky factor
	// (one lower-triangular matrix per group) and in log σ.
	double eval_chol_gradient(const Eigen::VectorXd &theta, GaussianGradient &gr) const
	{
		std::vector<Eigen::MatrixXd> L(lay.G);
		intptr_t chol_pos = 0;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			L[g] = unpack_cholesky(theta.data() + chol_pos, lay.q[g]);
			chol_pos += n_chol_params(lay.q[g]);
		}
		return system().solve(L, std::exp(2.0 * theta[n_chol]), nullptr, nullptr, use_reml, nullptr, nullptr,
		                      &gr).laplace_nll;
	}

	// eval(θ) and its gradient in θ.
	double eval_gradient(const Eigen::VectorXd &theta, Eigen::VectorXd &grad) const
	{
		GaussianGradient gr;
		const double f = eval_chol_gradient(theta, gr);
		grad = Eigen::VectorXd::Zero(theta.size());
		if (!std::isfinite(f)) return f;
		intptr_t chol_pos = 0;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			chol_gradient_to_theta(theta.data() + chol_pos, lay.q[g], gr.dL[g], grad.data() + chol_pos);
			chol_pos += n_chol_params(lay.q[g]);
		}
		grad[n_chol] = gr.dlog_sigma;
		return f;
	}

	double eval(const Eigen::VectorXd &theta) const
	{
		return eval_at(theta, nullptr, nullptr);
	}

	// eval(θ), and from the same solve the conditional mode β̂(θ) and its
	// covariance Var(β | θ, y) = (X'V⁻¹X + Λ)⁻¹ (exact for a Gaussian
	// response): what a point of the integration grid needs
	// (eval_gaussian_grid_point).
	double eval_at(const Eigen::VectorXd &theta, Eigen::VectorXd *beta, Eigen::MatrixXd *vcov_beta,
	               Eigen::VectorXd *fitted = nullptr) const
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
		ProfiledResult res = system().solve(L, sigma2, priors, coef_names, integrate_beta, vcov_beta);
		double nll = res.laplace_nll;
		if (beta) *beta = std::move(res.beta);
		if (fitted) *fitted = std::move(res.mu);   // Xβ̂ + Zû and the offset

		// Variance-component and residual priors.
		if (priors)
		{
			nll -= variance_prior_log_density(theta.data(), *priors, lay);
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
	// (The analysis is also kept from one call to the next on a thread:
	// KeptLdlt. And the matrix keeps its pattern from one iteration to the
	// next: only its values are replaced, triplet_slots.)
	std::shared_ptr<KeptLdlt::Solver> ldlt_p1;
	Eigen::SparseMatrix<double> H;
	std::vector<Eigen::Triplet<double>> H_triplets;
	std::vector<int> H_slot;
	double prev_decrement = std::numeric_limits<double>::infinity();
	// Counts and binary responses: a count above 0 whose mean is far below 1, or
	// a response whose probability is nearly nil (a row at odds with the
	// offset), has a score of about y or ±1 and next to no information, so that the step of the working weights can be many
	// orders of magnitude too long for MAX_HALVINGS. The iteration then goes on
	// with Newton steps on the observed information (the log-likelihood is
	// concave in η), without the floor of the weights, and as many halvings
	// as the step needs.
	bool newton = false;

	for (int pirls_iter = 0; pirls_iter < (newton ? 500 : 100); pirls_iter++)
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
			if (newton)
			{
				const Eigen::VectorXd score = w.cwiseProduct(zr);
				if (fam.derivs_eta) fam.derivs_eta(ym, eta_full, nullptr, &w);
				else w = fam.observed_weights ? Eigen::VectorXd(fam.observed_weights(ym, mu)) : mu;
				w = w.cwiseMax(detail::LOG_LINK_MU_MIN).eval();
				zr = score.cwiseQuotient(w);
			}
			z = eta + zr;
		}

		// ── Henderson system ────────────────────────────────────
		//  [X'WX       X'WZ           ] [β]   [X'Wz ]
		//  [Z'WX   Z'WZ + D⁻¹        ] [u ] = [Z'Wz ]
		//
		// Sparse build: see emit_joint_henderson_triplets. For schwa
		// (sdim ≈ 1262) this is ~30× faster than the dense LDLT that
		// previously dominated each PIRLS iteration.

		emit_joint_henderson_triplets(H_triplets, w, Xm, D_inv, lay, n, p);
		if (!refill_from_triplets(H, H_slot, H_triplets))
		{
			H = Eigen::SparseMatrix<double>(sdim, sdim);
			H.setFromTriplets(H_triplets.begin(), H_triplets.end());  // sums duplicates
			H.makeCompressed();
			H_slot = triplet_slots(H, H_triplets);
			ldlt_p1.reset();   // the pattern is new: analysed again below
		}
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
		if (!ldlt_p1) {
			static thread_local KeptLdlt kept;
			ldlt_p1 = kept.analysed(H);
		}
		ldlt_p1->factorize(H);
		Eigen::VectorXd sol;
		if (ldlt_p1->info() == Eigen::Success) {
			sol = ldlt_p1->solve(rhs);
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
		for (; halvings <= (newton ? 100 : MAX_HALVINGS); halvings++)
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

		if (!accepted && !newton && (fam.name == "poisson" || fam.name == "negbin" || fam.name == "binomial")
		    && std::isfinite(dev_curr)) {
			newton = true;
			prev_decrement = std::numeric_limits<double>::infinity();
			continue;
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
		// The expected information of the negative binomial is far from the
		// curvature in rows at odds with the offset, and the steps then shrink
		// by a few per cent each. (An ordinary fit takes fewer than 20.)
		if (!newton && fam.name == "negbin" && pirls_iter >= 30 && decrement > 1e-3) newton = true;
		prev_decrement = decrement;
		if (pirls_iter == (newton ? 499 : 99)) break;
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
		log_det_Huu = full_log_det_H_hybrid(w_obs, w_final, D_inv, lay, n, method, &res.huu_ticket);
		if (J > 0)
			res.laplace_method = (method == LaplaceMethod::Exact) ? String("exact") : String("fisher_info");
		res.laplace_w = (method == LaplaceMethod::Exact) ? std::move(w_obs) : w_final;
	}
	else
	{
		log_det_Huu = full_log_det_H(w_final, D_inv, lay, n, &res.huu_ticket);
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
	// (And kept from one call to the next on a thread: KeptLdlt.)
	std::shared_ptr<KeptLdlt::Solver> ldlt_u;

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
		    : fam.linkinv(clamped_eta(fam, eta_e));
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
		    : fam.linkinv(clamped_eta(fam, eta));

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
				if (!ldlt_u) {
					static thread_local KeptLdlt kept;
					ldlt_u = kept.analysed(Ho);
				}
				ldlt_u->factorize(Ho);
				if (ldlt_u->info() == Eigen::Success)
				{
					const Eigen::VectorXd Dv = ldlt_u->vectorD();
					// Relative to the largest pivot (the matrix is in the
					// units of the response for the Student t).
					const double tol = 1e-12 * Dv.cwiseAbs().maxCoeff();
					bool pd = true;
					for (intptr_t k = 0; k < Dv.size() && pd; k++) pd = (Dv[k] > tol) && std::isfinite(Dv[k]);
					if (pd)
					{
						u_new = ldlt_u->solve(rhs_o);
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

				if (!ldlt_u) {
					static thread_local KeptLdlt kept;
					ldlt_u = kept.analysed(H);
				}
				ldlt_u->factorize(H);
				if (ldlt_u->info() == Eigen::Success) {
					u_new = ldlt_u->solve(rhs);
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
	    : fam.linkinv(clamped_eta(fam, eta_f));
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
			nll -= variance_prior_log_density(theta.data(), *priors, lay);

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
			// integration over θ consistent with this MAP.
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
		//   (3) eval_pirls_grid_point         (Bayesian integration grid)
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

// The likelihood by adaptive Gauss–Hermite quadrature instead of the Laplace
// approximation (the "quadrature" option; defined after GroupIntegrator).
struct LikelihoodQuadrature;
static double likelihood_quadrature_nll(const LikelihoodQuadrature &quad, const Eigen::VectorXd &phi,
                                        const Eigen::VectorXd &u_start);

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
	// When set, the value is −log L with the random effects integrated by
	// quadrature (frequentist fits of the models LikelihoodQuadrature takes).
	// The Laplace solve still runs: its û starts the search of each mode.
	const LikelihoodQuadrature *quad = nullptr;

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

		// The family with its dispersion here, or the caller's as it is: not
		// a copy of it (a copy shares the strings of its names, and this
		// function runs on several threads: see ObjectiveFork).
		std::optional<Family> fam_here;
		if (fam.name == "negbin")
		{
			double theta_nb = std::exp(phi[p + n_chol]);
			fam_here = Family::negbin(theta_nb);
		}
		else if (fam.name == "beta")
		{
			double phi_beta = std::exp(phi[p + n_chol]);
			fam_here = Family::beta(phi_beta);
		}
		else if (fam.name == "student")
		{
			double sigma_t = std::exp(phi[p + n_chol]);
			double nu_t = std::clamp(std::exp(phi[p + n_chol + 1]), NU_MIN, NU_MAX);
			fam_here = Family::student(sigma_t, nu_t);
		}
		const Family &fam_used = fam_here ? *fam_here : fam;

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
		if (quad)
		{
			nll = likelihood_quadrature_nll(*quad, phi, last_u);
			if (!std::isfinite(nll)) return 1e30;
		}

		// Prior contributions (β is an explicit outer parameter here).
		if (priors)
		{
			if (coef_names)
				nll += fixed_prior_nll(beta, *priors, *coef_names, p);

			nll -= variance_prior_log_density(phi.data() + p, *priors, lay);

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

// Independent evaluations on several threads (stats_threads, for_each_index,
// for_each_index_on): parallel.hpp, shared with the rule of Bayesian GAMs.

// The relative step of the finite differences of the outer optimisation of
// the non-Gaussian fits (h_j = step · max(|x_j|, 1) in the coordinates of the
// optimiser), for the gradient of L-BFGS and the derivatives of Newton's
// method.
//
// It was 1e-2, chosen when the objective carried the error of an inner solve
// stopped early (about 1e-10 |f|: a smaller step would have amplified it).
// The inner solves now end on their Newton decrement, and the objective is
// reproducible to its rounding (a few 1e-13 on a Poisson model with
// f ≈ 1400, whatever the start of the inner solve), so that the error of a
// central difference at 1e-2 was all truncation, h² f‴ / 6: about 1e-3 on the
// gradient of that model. The optimiser then stopped where that gradient
// vanished and could not go further: 2e-8 to 3e-7 below the maximum of the
// log-likelihood on six mixed models (binomial, Poisson, negative
// binomial), 3e-5 on a beta model, with estimates off by up to 1e-3 of
// their value, after line searches that failed for tens of evaluations.
// With 1e-3, 1e-4 or 1e-5 these models reach the same maximum (to 1e-9) in
// fewer evaluations, and a model fitted with a predictor in seconds or in
// microseconds gives the same coefficients to 1e-10 of a standard error
// (it depended on where the optimiser stalled before). 1e-4 leaves the
// truncation 1e4 times smaller and the rounding of f far below it.
// (Phase 2 of the Student t fits has its own step, 1e-3, unchanged.)
constexpr double OUTER_FD_STEP = 1e-4;


// =====================================================================
// Independent copies of an objective
// =====================================================================
//
// The objectives of the non-Gaussian fits keep the random effects of their
// last evaluation and start the next inner solve there (last_u). The points
// of a finite difference gradient are evaluated on copies of the objective
// instead, each taken as the objective stands after its evaluation at the
// point where the gradient is wanted: every point of the stencil starts its
// inner solve from the random effects found there, whatever is evaluated
// beside it, and the gradient is the same on one thread as on several
// (LBfgsFdWrapper). A copy shares what the objective only reads (the data,
// the priors, the layout); the objective itself is left as it was.
//
// forkable<T>: whether copies of T may be evaluated at the same time (its
// evaluation writes nothing that the copies share). Not the Gaussian
// objective, whose copies share one linear system.
template<class T>
struct forkable : std::false_type {};
template<>
struct forkable<PirlsObjective> : std::true_type {};
template<>
struct forkable<LaplaceJointObjective> : std::true_type {};

// A copy of an objective. The wrappers that hold their objective by reference
// (FramedObjective, CholeskyCoords) have their own, below: a copy of the
// wrapper around a copy of what it wraps.
template<class T>
struct ObjectiveFork
{
	T obj;
	explicit ObjectiveFork(const T &o) : obj(o) {}
	ObjectiveFork(const ObjectiveFork &) = delete;
	ObjectiveFork &operator=(const ObjectiveFork &) = delete;
	const T &get() const { return obj; }
};


// Whether an objective can give its exact gradient (GaussianCholObjective and
// the wrappers around it); has_gradient() then says whether it does for the
// fit at hand.
template<class T>
concept exact_gradient = requires(const T &o, const Eigen::VectorXd &x, Eigen::VectorXd &g) {
	{ o.has_gradient() } -> std::convertible_to<bool>;
	{ o.eval_gradient(x, g) } -> std::convertible_to<double>;
};

// The objective and its gradient for L-BFGS: the exact gradient where the
// objective has one, central finite differences otherwise.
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
		bool exact = false;
		if constexpr (exact_gradient<Objective>) exact = obj_.has_gradient();
		double f0;
		if constexpr (exact_gradient<Objective>) f0 = exact ? obj_.eval_gradient(theta, grad) : obj_.eval(theta);
		else f0 = obj_.eval(theta);
		if (!objective_valid(f0) || (exact && !grad.allFinite()))
		{
			grad.setZero();
			return std::numeric_limits<double>::infinity();
		}
		if (f0 < best_f_)
		{
			best_f_ = f0;
			best_x_ = theta;
		}
		if (exact)
		{
			report_progress();
			return f0;
		}
		// The stencil: the points θ ± h e_j, at 2j and 2j + 1.
		intptr_t dim = theta.size();
		std::vector<Eigen::VectorXd> pts((size_t) (2 * dim), theta);
		std::vector<double> hs((size_t) dim), fv((size_t) (2 * dim));
		for (intptr_t j = 0; j < dim; j++)
		{
			double h = h_scale_ * std::max(std::abs(theta[j]), 1.0);
			// With a box, a bounded coordinate's stencil is moved inside
			// it (see Box): the one-sided information is what L-BFGS-B
			// needs to decide whether to leave the bound.
			double c = (box_ && box_->bounded(j)) ? box_->fd_centre(j, theta[j], h) : theta[j];
			hs[(size_t) j] = h;
			pts[(size_t) (2 * j)][j] = c + h;
			pts[(size_t) (2 * j + 1)][j] = c - h;
		}
		if constexpr (forkable<Objective>::value)
		{
			// Each point on a copy of the objective as it stands after its
			// evaluation at θ (ObjectiveFork), on the threads of the fit: the
			// same values on one thread as on several. The objective itself
			// still holds the random effects at θ for the evaluation that
			// follows.
			for_each_index(stats_threads(), 2 * dim, [&](intptr_t k) {
				ObjectiveFork<Objective> fork(obj_);
				fv[(size_t) k] = fork.get().eval(pts[(size_t) k]);
			});
		}
		else
		{
			// One after the other on the objective itself.
			for (intptr_t k = 0; k < 2 * dim; k++) fv[(size_t) k] = obj_.eval(pts[(size_t) k]);
		}
		for (intptr_t j = 0; j < dim; j++)
		{
			const double h = hs[(size_t) j];
			const Eigen::VectorXd &tp = pts[(size_t) (2 * j)], &tm = pts[(size_t) (2 * j + 1)];
			const double fp = fv[(size_t) (2 * j)], fm = fv[(size_t) (2 * j + 1)];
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
		report_progress();
		return f0;
	}

	int call_count() const { return call_count_; }

	// Lowest valid objective value seen at a point where the gradient was
	// taken (every iterate and every line-search trial), and that point.
	double best_f() const { return best_f_; }
	const Eigen::VectorXd &best_x() const { return best_x_; }

private:
	// Progress reporting: LBFGSpp has no per-iteration callback, so we
	// fire progress from inside the functor.  Each call corresponds to
	// one gradient evaluation (typically 1 per L-BFGS iteration plus a
	// few per line search).  We report call_count/3 as an approximate
	// iteration count, capped at max_iter — this keeps the status bar
	// moving without overshooting when the optimizer stalls.
	void report_progress()
	{
		call_count_++;
		if (progress_)
		{
			int approx_iter = std::min((int)(call_count_ / 3), max_iter_);
			progress_(approx_iter, max_iter_);
		}
	}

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
	// With an exact gradient the secant pairs carry no truncation error, and a
	// memory of twice the dimension makes L-BFGS nearly full BFGS, for a cost
	// that is negligible beside an evaluation. On an unstructured 7 × 7 term
	// (30 parameters), whose correlations near ±1 make the surface badly
	// conditioned, ten pairs did not converge in 1,000 iterations, where this
	// memory takes about 200.
	if constexpr (exact_gradient<Objective>)
		if (obj.has_gradient()) param.m = std::max<int>(param.m, 2 * (int) theta.size());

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

	// The exact gradient, where the objective has one (the Gaussian one,
	// which has neither a determinant limit nor fixed effects in θ̃).
	bool has_gradient() const requires exact_gradient<Objective>
	{
		return !std::isfinite(frame.min_log_det_R) && frame.beta_map.size() == 0 && base.has_gradient();
	}

	double eval_gradient(const Eigen::VectorXd &t, Eigen::VectorXd &grad) const requires exact_gradient<Objective>
	{
		const double f = base.eval_gradient(frame.from_opt(t), grad);
		grad = grad.cwiseProduct(frame.inv_scale);
		return f;
	}

	// The derivatives in the entries of L̃ (the Cholesky factors of the
	// effects of the scaled columns: row r of L is e^origin_r times that of L̃).
	double eval_chol_gradient(const Eigen::VectorXd &t, GaussianGradient &gr) const requires exact_gradient<Objective>
	{
		const double f = base.eval_chol_gradient(frame.from_opt(t), gr);
		if (!std::isfinite(f)) return f;
		for (size_t g = 0; g < frame.group_pos.size(); g++)
			for (intptr_t r = 0; r < frame.group_q[g]; r++)
				gr.dL[g].row(r) *= std::exp(frame.origin[frame.group_pos[g] + r]);
		return f;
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

	// The coordinates of `like`, for another objective (ObjectiveFork).
	CholeskyCoords(const Objective &o, const CholeskyCoords &like)
		: obj(o), fr(like.fr), row_scale(like.row_scale), DIAG_MIN(like.DIAG_MIN) {}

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

	// The exact gradient, where the objective has one: L̃_rc = row_scale_r c_rc,
	// and the coordinate after the Cholesky entries is log σ.
	bool has_gradient() const requires exact_gradient<Objective> { return obj.has_gradient(); }

	double eval_gradient(const Eigen::VectorXd &c, Eigen::VectorXd &grad) const requires exact_gradient<Objective>
	{
		GaussianGradient gr;
		const double f = obj.eval_chol_gradient(from_chol(c), gr);
		grad = Eigen::VectorXd::Zero(c.size());
		if (!std::isfinite(f)) return f;
		intptr_t k = 0;
		for (size_t g = 0; g < fr.group_pos.size(); g++)
		{
			k = fr.group_pos[g];
			for (intptr_t r = 0; r < fr.group_q[g]; r++)
				for (intptr_t col = 0; col <= r; col++)
					grad[k++] = gr.dL[g](r, col) * row_scale[fr.group_pos[g] + r];
		}
		grad[k] = gr.dlog_sigma;
		return f;
	}
};


// An objective along the coordinates K, the others held at `base`.
template<typename Objective>
struct CoordinateSlice
{
	const Objective &obj;
	const Eigen::VectorXd &base;
	const std::vector<intptr_t> &K;

	Eigen::VectorXd full(const Eigen::VectorXd &v) const
	{
		Eigen::VectorXd x = base;
		for (size_t j = 0; j < K.size(); j++) x[K[j]] = v[(intptr_t) j];
		return x;
	}

	double eval(const Eigen::VectorXd &v) const { return obj.eval(full(v)); }

	bool has_gradient() const requires exact_gradient<Objective> { return obj.has_gradient(); }

	double eval_gradient(const Eigen::VectorXd &v, Eigen::VectorXd &grad) const requires exact_gradient<Objective>
	{
		Eigen::VectorXd g;
		const double f = obj.eval_gradient(full(v), g);
		grad.resize((intptr_t) K.size());
		for (size_t j = 0; j < K.size(); j++) grad[(intptr_t) j] = g[K[j]];
		return f;
	}
};


// Copies of the wrapped objectives (see ObjectiveFork).
template<class B>
struct forkable<FramedObjective<B>> : forkable<B> {};
template<class B>
struct forkable<CholeskyCoords<B>> : forkable<B> {};

template<class B>
struct ObjectiveFork<FramedObjective<B>>
{
	ObjectiveFork<B> base;
	FramedObjective<B> obj;
	explicit ObjectiveFork(const FramedObjective<B> &o) : base(o.base), obj{base.get(), o.frame} {}
	ObjectiveFork(const ObjectiveFork &) = delete;
	ObjectiveFork &operator=(const ObjectiveFork &) = delete;
	const FramedObjective<B> &get() const { return obj; }
};

template<class B>
struct ObjectiveFork<CholeskyCoords<B>>
{
	ObjectiveFork<B> base;
	CholeskyCoords<B> obj;
	explicit ObjectiveFork(const CholeskyCoords<B> &o) : base(o.obj), obj(base.get(), o) {}
	ObjectiveFork(const ObjectiveFork &) = delete;
	ObjectiveFork &operator=(const ObjectiveFork &) = delete;
	const CholeskyCoords<B> &get() const { return obj; }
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
					const Eigen::VectorXd base = c;
					const CoordinateSlice<CholeskyCoords<Objective>> sub{cc, base, K};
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
// Integration over the hyperparameters (Bayesian mixed models)
// =====================================================================
//
// After the outer search finds the posterior mode θ* of p(θ | y):
//   1. The Hessian H of −log p̃(θ | y) at θ* gives the coordinates
//      θ = θ* + V Λ^{-1/2} z (H = V Λ V').
//   2. A rule places points θ_k in them (inla_hyper_rule: axis nodes,
//      lattice or sampling, after the number of hyperparameters).
//   3. At each θ_k, the inner problem gives β̂(θ_k), Var(β | θ_k, y) and
//      log p̃(θ_k | y) (a grid point, below).
//   4. Mixture posterior: E[β] = Σ w_k m_k,
//      Var[β] = Σ w_k [S_k + (m_k − E[β])(m_k − E[β])'];
//      the hyperparameters from the same weighted points.
//
// The approximations are INLA's (Rue, Martino & Chopin 2009): the Laplace
// approximation of p(θ | y), a normal p(β | θ, y) with the simplified
// Laplace shift of its mean; the rules are those of audit A5b.

// What one point θ of the integration grid gives (eval_gaussian_grid_point,
// eval_pirls_grid_point). Its cost is about that of one evaluation of the
// objective at θ: nothing of size (p + J)² is formed (audit A5b-F5).
struct GridPointResult
{
	Eigen::VectorXd beta;        // conditional mode β̂(θ)
	// Var(β | θ, y) in its normal approximation, p × p: the β block of the
	// inverse of the negative Hessian of the log posterior in (β, u), the
	// matrix of the Laplace term of the target (audit A5b-F3); exact for a
	// Gaussian response.
	Eigen::MatrixXd vcov_beta;
	double neg_log_posterior;     // neg-log-posterior at θ

	// Simplified Laplace (Tierney-Kadane skewness) correction to the
	// per-coefficient *marginal* posterior mean at this grid point:
	//
	//   sla_delta_j = ½ Σ_i ℓ'''(η̂_i) · (Σ_γ W_i)_j · (W_i^T Σ_γ W_i)
	//
	// where γ = (β; u) is the joint latent vector, W = (X | Z) is the
	// augmented design, and Σ_γ is the inverse of the negative Hessian of
	// the log posterior in γ (the matrix of vcov_beta; latent_beta_moments).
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
	// The same shift for the random effects û (u_mode), for the binomial,
	// Poisson and negative binomial models with several random terms: the
	// draws of TermPass::sample are centred on the mean of (β, u). Empty
	// otherwise.
	Eigen::VectorXd u_delta;

	// Populated only for non-Gaussian PIRLS grid points; empty otherwise.
	// Used by compute_grid_waic to sample u from its Laplace-approximate
	// conditional posterior u|β,θ,y, matching the Gaussian closed-form path.
	//   working_weights[i] = μ'(η̂_i)² / V(μ̂_i)   (IRLS / Fisher weight at
	//     convergence; what PIRLS iterates with — always non-negative)
	//   working_response[i] = η̂_i + (y_i − μ̂_i) / μ'(η̂_i)   (without offset,
	//     on the Xβ+Zu scale matching solve_pirls convention)
	Eigen::VectorXd working_weights;
	Eigen::VectorXd working_response;

	// The weights of the Hessian of the target where they differ from the
	// working weights (the observed information of the negative binomial,
	// the beta family and the Student t; empty otherwise), and the matching
	// pseudo-response z_L, such that M_L⁻¹ Z'W_L (z_L − X β̂_k) = û_k at the
	// grid point's mode, M_L = Z'W_L Z + D_k⁻¹ (see eval_pirls_grid_point):
	// compute_grid_waic draws u | β, θ, y from the u block of the same
	// Hessian as vcov_beta. Observed weights can be negative for single
	// observations (Student t with |r| > σ√ν); M_L can still be positive
	// definite, and compute_grid_waic checks it by its Cholesky factor,
	// falling back to working_weights / working_response.
	//
	// (For the Student t, the Fisher form overestimates the precision of u
	// when |r| < σ√ν, the usual case, and shrinks the draws of u towards the
	// mode, inflating WAIC's lppd.)
	Eigen::VectorXd hessian_weights;
	Eigen::VectorXd hessian_response;

	// WAIC and LOO without draws (compute_grid_loo_without_draws; Gaussian,
	// binomial, Poisson and negative binomial mixed models): under the normal
	// approximation of (β, u) at this point, η_i ~ N(eta_mean_i, eta_var_i),
	// eta_mean the mode (the posterior mean for a Gaussian response) with the
	// offset, eta_var_i = w_i'H⁻¹w_i, H the negative Hessian of the target in
	// (β, u) and w_i the i-th row of (X | Z); site_w the weights of H (non-
	// Gaussian families: the observed information −∂²ℓ_i/∂η_i², or the
	// working weights where the target fell back on them). Empty otherwise;
	// the vectors of the draws above are then not computed.
	Eigen::VectorXd eta_mean;
	Eigen::VectorXd eta_var;
	Eigen::VectorXd site_w;

	// Non-Gaussian families: the conditional mode of u at the point (J
	// values), the start of the inner solve of a neighbouring point
	// (inla_hyper_rule).
	Eigen::VectorXd u_mode;
};


// Families whose mixed models get WAIC and LOO without draws
// (compute_grid_loo_without_draws): all but the GAMs, which have their own
// path (waic_loo_from_moments). Binomial, Poisson and negative binomial have a
// log likelihood concave in η (every site weight positive). The beta family
// and the Student t need not: a negative site weight (an observation in the
// tail of a Student t, |y − η| > σ√ν) only makes the cavity narrower than the
// posterior, 1/v₋ = 1/v − w > 1/v, which is well defined (Vehtari, Mononen,
// Tolvanen, Sivula & Winther 2016, sec. 3.3); what such a row makes unreliable
// is the normal approximation of the posterior of η there, and the flags
// report it (fix batch 25b; before, these families kept the draws).
static bool loo_without_draws(const String &family)
{
	return family == "gaussian" || family == "binomial" || family == "poisson" || family == "negbin" || family == "beta"
	       || family == "student";
}


// Check whether a grid point produced valid results.
// Returns false if β, diag(Σ), or the neg-log-posterior contain NaN or Inf,
// which can happen when the inner solve (Henderson or PIRLS) fails to converge
// at an extreme hyperparameter configuration — e.g. a near-singular random-slope
// covariance matrix pushed further by the integration grid.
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
	// Central differences of the exact gradient where there is one: 2 dim
	// evaluations instead of 2 dim².
	if constexpr (exact_gradient<Objective>)
	{
		if (obj.has_gradient())
		{
			Eigen::MatrixXd H(dim, dim);
			Eigen::VectorXd gp, gm;
			for (intptr_t j = 0; j < dim; j++)
			{
				Eigen::VectorXd tp = theta, tm = theta;
				tp[j] += h[j];
				tm[j] -= h[j];
				const bool ok = objective_valid(obj.eval_gradient(tp, gp)) && objective_valid(obj.eval_gradient(tm, gm));
				if (ok) H.col(j) = (gp - gm) / (2.0 * h[j]);
				else H.col(j).setConstant(std::numeric_limits<double>::quiet_NaN());
			}
			return 0.5 * (H + H.transpose());
		}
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

// The same, with steps of 1e-2 where those of 1e-4 give a matrix that is not
// positive definite, or nearly not: the curvature of a target that rests on an
// inner search is then lost in the error of this search (an extreme outlier in
// a negative binomial or Student-t model).
template<typename Objective>
static Eigen::MatrixXd robust_fd_hessian(const Objective &obj, const Eigen::VectorXd &theta_at, const Box *box = nullptr)
{
	const Eigen::MatrixXd H = compute_fd_hessian(obj, theta_at, 1e-4, box);
	auto lowest = [](const Eigen::MatrixXd &M) {
		return M.allFinite() ? Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd>(M, Eigen::EigenvaluesOnly).eigenvalues().minCoeff()
		                     : -std::numeric_limits<double>::infinity();
	};
	if (lowest(H) > HYPER_MIN_CURVATURE) return H;
	const Eigen::MatrixXd wide = compute_fd_hessian(obj, theta_at, 1e-2, box);
	return lowest(wide) > lowest(H) ? wide : H;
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


// =====================================================================
// The integration rule over the hyperparameters (audit A5b, F1, F2, F6)
// =====================================================================
//
// p(β | y) = ∫ p(β | θ, y) p(θ | y) dθ is replaced by a weighted sum over
// points θ_k: Σ_k w_k N(m_k, S_k), each component a grid point (see
// GridPointResult), and the hyperparameters are summarised from the same
// weighted points. The points are placed in the standardised coordinates of
// the Gaussian approximation at the mode, θ = θ* + T z, T = V Λ^{-1/2} from
// the finite-difference Hessian H = V Λ V' of −log p̃(θ | y) (the curvature
// floored at HYPER_MIN_CURVATURE, a Laplace SD of 5 on the log scale, as in
// Bayesian GAMs). A coordinate held on a bound of its box (Student's log ν on
// log 2 or log 1000) is decoupled from the others and is an axis of its own,
// so that the other axes leave it on the bound; no point outside the box is
// evaluated. The rule depends on the number d of hyperparameters:
//
//   d = 1: the log target is tabulated along the axis in steps of 0.25,
//          until it has fallen by 10 below the mode (|z| ≤ 15), and the
//          nodes are the points, with trapezoid weights proportional to the
//          target: a quadrature, no random number.
//   d = 2: a lattice z = 0.5 (i, j), explored outwards from the mode and
//          kept while the log target is within 8 of the mode's; weights
//          proportional to the target. If more than 1500 points qualify, the
//          step is 0.75, then 1. No random number. This is the "grid"
//          strategy of INLA (Rue, Martino & Chopin 2009, §6.5), finer.
//   d ≥ 3: N = min(256 + 128 d, 1024) points, 70 % as a Latin hypercube from
//          the product of densities tabulated along each axis (as d = 1; the
//          rule of Bayesian GAMs, hyper_integrate in regression.cpp), 30 %
//          from a multivariate t with 5 degrees of freedom and scale 1.6 in
//          z, a heavy-tailed component for hyperparameters that bend away
//          from the axes (a correlation close to ±1); importance weights
//          p̃(θ_k | y) / (0.7 q_axes(z_k) + 0.3 q_t(z_k)), truncated at their
//          mean times √N (Ionides 2008). The generator has a fixed seed, so
//          that a model fitted twice gives the same results. The
//          hyperparameters are summarised from a denser sample drawn around
//          these points (DENSE_MOST, below).
//
// Against exact posteriors (audit A5b, 21 cases), the central composite
// design that this replaces, all of whose points were 3 SDs from the mode,
// put coefficient SDs 5 to 15 % off with few groups or a binary response;
// with these rules the error of the integration over θ is about 0.1 % for
// d ≤ 2 and a few per cent for d ≥ 3 (the Laplace approximation of p(θ | y)
// and the normal approximation of p(β | θ, y) remain for non-Gaussian
// responses: no rule over θ removes them).

// The log marginal likelihood (fix batch 24, audit A6-F7). The weights are
// p̃(θ_k | y) = p̃(y, θ_k) up to the one constant they are divided by, and
// that constant is the integral the model's log marginal likelihood needs:
// log p(y) = −f(θ*) + log ∫ p̃(y, θ) / p̃(y, θ*) dθ, f the objective. With
// θ = θ* + T z, dθ = |det T| dz, and
//   d = 1: the trapezoid sum of the axis, step × Σ (½ at both ends) e^{lp_k};
//   d = 2: step² × Σ e^{lp_k} over every point of the lattice that was
//          evaluated; with a box (Student's ν), each point's cell counts for
//          the part of it inside the box, and the part inside the box of the
//          cell of a point outside it gets the value of its neighbours inside;
//          a mode on a bound: along that axis, the log density interpolated
//          between the points (see below);
//   d ≥ 3: the mean of e^{lp_k} / q(z_k) over the N points and N/2 more
//          drawn for this integral alone from a heavier-tailed proposal (see
//          the rule; q is then the mixture of the two proposals), with the
//          weights before truncation, and every point that failed or fell
//          outside the box counted as 0 (importance_log_mean, psis.hpp, which
//          also gives the Monte Carlo error, from the spread of the ratios).
// Against quadrature on Gaussian mixed models (audit A6, check_lml_rule.R)
// this takes the error of the Laplace value at the mode, −0.01 to −0.34 with
// two or three hyperparameters and up to +0.57 with four, to about 5e-4
// (d = 2) and to the Monte Carlo error (d ≥ 3, 0.01 to 0.06; within 0.08
// with a correlated slope, fix batch 26). The Laplace
// approximation in (β, u) of each p̃(y, θ_k) remains for other responses.

// The rule's output: the points, their weights and what was seen.
struct HyperRuleOutput
{
	int kind = 0;                            // 1: axis nodes; 2: lattice; 3: sampling
	double step = 0;                         // step of the axis or of the lattice, in z
	std::vector<Eigen::VectorXd> theta;      // the points
	std::vector<GridPointResult> res;        // the grid point at each
	std::vector<double> w;                   // normalised weights (0: failed or outside the box)
	AxisDensity axis;                        // d = 1: the tabulated density, for the hyperparameters
	Eigen::VectorXd theta_star;
	Eigen::MatrixXd T;
	intptr_t n_points = 0;                   // points of the rule (what integration_points reports)
	intptr_t n_eval = 0;                     // evaluations of the target, axis tables included
	intptr_t n_failed = 0;                   // points that could not be evaluated
	intptr_t n_failed_bulk = 0;              // of which within ~3 SDs of the mode (½|z|² ≤ 5)
	double ess = std::numeric_limits<double>::quiet_NaN();   // sampling rule: effective sample size
	// The effective size of the sample that the points were taken from (see
	// SHAPED_FROM); infinite for points drawn directly.
	double source_ess = std::numeric_limits<double>::infinity();
	double nlp_star = 0;                     // −log p̃(θ* | y) + const, the reference of the weights
	bool open = false;                       // more than 1 % of the mass beyond the range (hyper_tail_mass)
	intptr_t n_expected = 0;                 // points that the effective sample size is judged against (0: n_points)
	bool unsettled = false;                  // two modes, not both shown to be covered (inla_hyper_rule_two)
	// log ∫ p̃(θ | y) / p̃(θ* | y) dθ over the box, the sum that the weights
	// are divided by (see "The log marginal likelihood" below); NaN when the
	// rule fell back on the mode alone. Its Monte Carlo standard error: 0 for
	// the deterministic rules, from the importance ratios for d ≥ 3 (+∞ when
	// their Pareto k is too large for it to be estimated).
	double log_integral = std::numeric_limits<double>::quiet_NaN();
	double log_integral_se = std::numeric_limits<double>::quiet_NaN();
	double log_integral_k = std::numeric_limits<double>::quiet_NaN();   // Pareto k of the ratios (d ≥ 3)
	// Sampling rule, for PHON_DIAG_GRID: seconds spent on the axis tables, on
	// the evaluation of the points, on taking them in order, and on the
	// targets of the second stage.
	double seconds_axes = 0, seconds_points = 0, seconds_collect = 0, seconds_second = 0, seconds_dense = 0;
	// Sampling rule: the denser sample of the hyperparameters from which they
	// are summarised (see "The denser sample" in inla_hyper_rule). Empty: they
	// are summarised from the points above.
	struct Dense
	{
		std::vector<Eigen::VectorXd> z, theta;   // its points, in the coordinates of the rule and in θ
		std::vector<double> w;                   // their normalised weights
		intptr_t drawn = 0;                      // kernel points
		double ess = 0;                          // effective sample size of the weights
		double error = 0;                        // the largest standard error of a bound, in posterior SDs (ev.logs)
		bool empty() const { return w.empty(); }
	} dense;
};

// What the rule evaluates: a grid point (with its moments) and the target
// alone (−log p̃(θ | y) + const, for the axis tables of the sampling rule).
struct HyperRuleEval
{
	// The grid point at θ; `near`, if not null, an evaluated point next to it
	// in the rule (the evaluation may start its inner solve there).
	std::function<GridPointResult(const Eigen::VectorXd &, const GridPointResult *near)> point;
	std::function<double(const Eigen::VectorXd &)> target;
	// Called on each point kept, to drop what the summaries do not need
	// (the WAIC vectors of a large model); may be empty.
	std::function<void(GridPointResult &)> strip;
	// The number of threads that may call `point` and `target` at the same
	// time: more than 1 only if these calls read what they share (the
	// neighbour given to `point` included) and write nothing of it (no state
	// kept from one call to the next, no copy of a string of the caller), so
	// that a point has the same value whatever is evaluated beside it. `strip`
	// is called by the thread of the rule alone, in the order of the points.
	int threads = 1;
	// An estimate of the time of a call of `target` on one thread, in
	// nanoseconds, from the size of the model (hyper_target_cost): it sets the
	// number of points of the denser sample, which must be the same on every
	// machine.
	double cost = 0;
	// The coordinates of θ that are the log of a hyperparameter (the SDs of the
	// random effects, the dispersion parameters).
	std::vector<intptr_t> logs;
	// Whether the denser sample is wanted: not for the integral alone.
	bool dense = true;
	// The number of points of the sampling rules (0: theirs).
	intptr_t points = 0;
	// For evaluators that write to something of their own at every call (the
	// linear system of the Gaussian objective): `lane`, if set, gives a pair
	// of evaluators with a state of their own, with the same values as
	// `point` and `target`. Each thread of the rule but the first then calls
	// its own pair, and `threads` counts them; `point` and `target` themselves
	// are called by the thread of the rule alone.
	struct Lane
	{
		std::function<GridPointResult(const Eigen::VectorXd &, const GridPointResult *near)> point;
		std::function<double(const Eigen::VectorXd &)> target;
	};
	std::function<Lane()> lane;
};

// The points of the sampling rule are evaluated by batches of this many, each
// batch on the threads of the rule, and kept or dropped in their order
// between two batches (HyperRuleEval::strip then frees the vectors of a
// point that the summaries can do without): a batch holds its points in full,
// HYPER_BATCH_BYTES at most by the size of the point at the mode. One point
// at a time on one thread, as before there were batches.
constexpr double HYPER_BATCH_BYTES = 256.0 * 1024.0 * 1024.0;

static intptr_t hyper_rule_batch(int threads, const GridPointResult &r)
{
	if (threads <= 1) return 1;
	const double bytes = 8.0 * (double) (r.beta.size() + r.vcov_beta.size() + r.sla_delta.size() + r.working_weights.size()
	                                     + r.working_response.size() + r.hessian_weights.size()
	                                     + r.hessian_response.size() + r.eta_mean.size() + r.eta_var.size()
	                                     + r.site_w.size() + r.u_mode.size());
	const double fit = std::floor(HYPER_BATCH_BYTES / std::max(bytes, 1.0));
	// 16 points per thread: a thread lives for one batch, and what it keeps
	// from one evaluation to the next (KeptLdlt) serves longer.
	return (intptr_t) std::clamp(fit, 1.0, 16.0 * (double) threads);
}

// T for the rule (see above): the eigen-decomposition of H with the
// curvature floored at HYPER_MIN_CURVATURE; with a box, every coordinate on
// one of its bounds is an axis of its own (as hyper_find_mode does for GAMs).
static Eigen::MatrixXd hyper_rule_transform(const Eigen::MatrixXd &H, const Eigen::VectorXd &theta_star,
                                            const Box *box)
{
	const intptr_t d = theta_star.size();
	std::vector<intptr_t> fr, on;
	for (intptr_t j = 0; j < d; j++)
	{
		const bool at_bound = box && box->bounded(j)
		                      && (theta_star[j] <= box->lo[j] + 1e-9 || theta_star[j] >= box->hi[j] - 1e-9);
		(at_bound ? on : fr).push_back(j);
	}
	Eigen::MatrixXd T = Eigen::MatrixXd::Zero(d, d);
	const intptr_t nf = (intptr_t) fr.size();
	if (nf > 0)
	{
		Eigen::MatrixXd Hf(nf, nf);
		for (intptr_t a = 0; a < nf; a++)
			for (intptr_t b = 0; b < nf; b++) Hf(a, b) = H(fr[a], fr[b]);
		Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Hf);
		for (intptr_t a = 0; a < nf; a++)
		{
			const double ev = std::isfinite(es.eigenvalues()[a]) ? std::max(es.eigenvalues()[a], HYPER_MIN_CURVATURE)
			                                                      : HYPER_MIN_CURVATURE;
			for (intptr_t b = 0; b < nf; b++) T(fr[b], a) = es.eigenvectors()(b, a) / std::sqrt(ev);
		}
	}
	for (size_t a = 0; a < on.size(); a++)
	{
		const intptr_t j = on[a];
		const double hjj = std::isfinite(H(j, j)) ? std::max(H(j, j), HYPER_MIN_CURVATURE) : HYPER_MIN_CURVATURE;
		T(j, nf + (intptr_t) a) = 1.0 / std::sqrt(hjj);
	}
	return T;
}

// PHON_DIAG_GRID (any value but empty or 0): what the rule did, on stderr.
static bool diag_grid_on()
{
	static const bool on = []() {
		const char *e = std::getenv("PHON_DIAG_GRID");
		return e && e[0] && e[0] != '0';
	}();
	return on;
}

// Seeds of the sampling rule; PHON_HYPER_SEED (undocumented) changes them,
// for measuring the spread of the rule over seeds only.
static unsigned int hyper_rule_seed()
{
	static const unsigned int seed = []() -> unsigned int {
		const char *e = std::getenv("PHON_HYPER_SEED");
		if (e && e[0]) return (unsigned int) std::strtoul(e, nullptr, 10);
		return 20261221u;
	}();
	return seed;
}

// Mass of the posterior beyond the end of a tabulated range, relative to the
// mass inside it, the log density continued geometrically from its last two
// values (last at the end, prev one step inside; both relative to the
// mode): +∞ if it does not decrease there. The rules stop at |z| = 15; a
// posterior whose tail still holds more than a hundredth of the mass there
// is reported (report_hyper_rule): it decays too slowly to be integrated
// within the range, or not at all (an improper posterior).
static double hyper_tail_mass(double last, double prev, double total)
{
	const double q = std::exp(last - prev);
	if (!(q < 1.0)) return std::numeric_limits<double>::infinity();
	return std::exp(last) * q / (1.0 - q) / total;
}
static constexpr double HYPER_TAIL_MASS_MAX = 0.01;

// The weights of the points kept by a rule, from the logarithms of their
// ratios target / proposal.
static void finish_hyper_rule(HyperRuleOutput &out, const std::vector<double> &log_w)
{
	constexpr double inf = std::numeric_limits<double>::infinity();
	// ── Weights ─────────────────────────────────────────────────
	const intptr_t m = (intptr_t) out.theta.size();
	if (m == 0)
	{
		throw error("Bayesian integration over the hyperparameters failed: no point around the mode of the "
		            "hyperparameters could be evaluated (%ld tried). This typically happens when the model is too "
		            "complex for the data, for example a random-slope specification whose variance cannot be "
		            "estimated reliably. Consider simplifying the random-effects structure.", (long) out.n_eval);
	}
	double mx = -inf;
	for (double v : log_w) mx = std::max(mx, v);
	out.w.assign((size_t) m, 0.0);
	double sum = 0;
	for (intptr_t k = 0; k < m; k++)
	{
		out.w[k] = std::isfinite(log_w[k]) ? std::exp(log_w[k] - mx) : 0.0;
		sum += out.w[k];
	}
	for (auto &v : out.w) v /= sum;
	if (out.kind == 3)
	{
		// Truncated at the mean weight times √N, N counting the points that
		// got no weight (failed, or outside the box), then the effective
		// sample size of the weights used.
		const double N = (double) out.n_points, cap = std::sqrt(N) / N;
		double s2 = 0;
		sum = 0;
		for (auto &v : out.w) { v = std::min(v, cap); sum += v; }
		for (auto &v : out.w) { v /= sum; s2 += v * v; }
		out.ess = 1.0 / s2;
	}

	// ── Components of negligible weight are dropped ─────────────
	// (below 1e-8 of the largest; what they would add to any summary is
	// below 1e-5 of it, and they would weigh on memory and on a saved
	// analysis.)
	{
		double wmax = 0;
		for (double v : out.w) wmax = std::max(wmax, v);
		intptr_t kk = 0;
		double s = 0;
		for (intptr_t k = 0; k < m; k++)
		{
			if (!(out.w[k] >= 1e-8 * wmax)) continue;
			if (kk != k)
			{
				out.theta[kk] = std::move(out.theta[k]);
				out.res[kk] = std::move(out.res[k]);
				out.w[kk] = out.w[k];
			}
			s += out.w[kk];
			kk++;
		}
		out.theta.resize((size_t) kk);
		out.res.resize((size_t) kk);
		out.w.resize((size_t) kk);
		for (auto &v : out.w) v /= s;
	}
}

// The denser sample of the hyperparameters (three or more). The N points of
// the sampling rule are enough for the coefficients and too few for the
// marginal posteriors of the hyperparameters: the SD of a random effect of a
// factor with few levels has a long right tail (it falls as a power of the
// SD), where a handful of points carry the weight. On two Gaussian models
// with a random slope over five vowels (1,725 rows, 5 and 6 hyperparameters;
// test_few_levels.phon has simulated data of this kind), over 40 seeds and
// the two signs of the predictor, the upper bounds of the SDs of the vowels
// were off by 1.3 to 2.5 posterior SDs (root mean square; a bound of 0.17
// came out anywhere between 0.12 and 0.68), and the posterior SDs of the
// coefficients by 11 to 19 %. The mean over the seeds agreed with the exact
// posterior: noise, not bias.
//
// The remedy, as for Bayesian GAMs (hyper_integrate, regression.cpp), is a
// second set of points at which the target alone is evaluated, one or two
// orders of magnitude faster than a point of the rule in a small model. They
// come from Student t kernels with KERNEL_DF degrees of freedom centred on
// the points of the rule in proportion to their weights, with the covariance
// of these points, KERNEL_BANDWIDTH times as wide (KernelMixture): a copy of
// the posterior found so far with heavier tails, whatever its shape. They are
// weighted together with the N points of the rule and the N/2 of the second
// stage of the integral against the mixture of the three proposals, each in
// proportion to its number of points (the balance heuristic, Veach & Guibas
// 1995). On the two models above, 8N kernel points give errors of 0.12 and
// 0.08 for the two bounds of the first; more points of the rule itself, half
// of the 8N (the choice made for GAMs, whose smooths have shorter tails), 0.20
// and 0.16, and the 8N from the rule 0.40 and 0.32 (with a bandwidth of 1).
//
// The weights are truncated at their mean times the root of their number, as
// those of the rule (Ionides 2008): where an SD is not told apart from 0, the
// posterior falls as a power of the SD, that is, exponentially in its
// logarithm, and there the kernels end first. In 1 seed of 15, one draw in
// that tail took up to 21 % of the weight; the lower bound of the SD was then
// 0.5 posterior SD off. For the same reason a second set of kernels is built
// after the first N draws, on all the weighted points obtained so far, and
// gives the following ones: a region found by then is sampled in proportion to
// its mass. Both sets are components of the mixture that weights the points.
// (Negative binomial counts with an SD near 0, over 40 seeds: the SD of the
// lower bound of the correlation over the seeds falls from 0.017 to 0.012.)
//
// Number of points. A first batch of N, then as many again as there are,
// until the standard error of each bound of each SD and dispersion parameter
// (weighted_quantile_error) is below DENSE_ERROR of its posterior SD, or the
// next batch would exceed DENSE_MOST times N or DENSE_NANOSECONDS of
// computing on one thread, by the estimate of the cost of an evaluation from
// the size of the model (hyper_target_cost: not a measure, so that the number
// of points is the same on every machine). Small models take 8N to 32N points
// in 0.1 to 0.2 s; the two models above then have errors of 0.04 to 0.07. A
// model with crossed terms of 60 and 500 levels and 30,000 rows takes the
// first batch only (binary: 3.5 s in 23 s; Gaussian: 0.2 s in 9.5 s).
//
// Uses. The summaries of the hyperparameters come from the denser sample.
// The mixture of the coefficients, WAIC, LOO and the stored posterior keep the
// points of the rule, whose weights are adjusted to the denser sample
// (calibrate_rule_weights). The integral of the log marginal likelihood keeps
// its own points. The rule with two frames (inla_hyper_rule_two: priors set by
// the user and a predictor far from zero) has no denser sample.
//
// Over 16 seeds, on six other models (Gaussian, binomial, Poisson and negative
// binomial, with crossed terms, a correlated slope, or both), the spread of
// the bounds of the hyperparameters is divided by 4 on average. The two
// binomial ones also lose a bias of the rule, which had too few points where
// the SD of the slope is near 0: its lower bound was 0.034 and 0.060 and is
// now 0.012 and 0.023, for 0.015 and 0.029 with Stan (30,000 draws).
//
// The warning. The sample stops short of DENSE_ERROR when it has used the
// points it is allowed: a large model, whose evaluations are costly, or a
// posterior that the kernels follow badly. The fit carries a warning when the
// error left exceeds DENSE_WARN_ERROR, with the effective sample size
// (report_hyper_rule): the summaries of the hyperparameters come from this
// sample, and the effective sample size of the rule, which had the only
// warning until 2026-12-28, says nothing of it (external audit of 2026-12-28:
// with six correlated effects and eight speakers, 63 of 1,024 for the rule,
// 2 of 34,179 for this sample). The limit is set on the fits of the Bayesian
// suite (99 with such a sample): the error is below 0.10 in 89 of them and
// reaches 0.15 in the others, large models that take the first batch only
// and agree with their Stan references. Beyond, it is 0.21 to 0.56 for five
// and six correlated effects over eight speakers, where the posterior SDs of
// coefficients that a symmetric design makes equal differ by 1 to 17 %.
constexpr intptr_t DENSE_MOST = 32;
constexpr double DENSE_ERROR = 0.05;
constexpr double DENSE_WARN_ERROR = 0.20;
constexpr double DENSE_NANOSECONDS = 4e9;
constexpr int KERNEL_DF = 5;
constexpr double KERNEL_BANDWIDTH = 1.3;

// The rule in many dimensions (SHAPED_FROM hyperparameters or more: a term with
// 4 correlated effects has 10 by itself).
//
// The sampling rule above draws from the normal approximation at the mode, and
// its kernels from the points it finds: in many dimensions nearly all the
// weight goes to a few of them. With 9 correlated effects of 16 subjects (52
// hyperparameters), 1,024 points were worth 20 to 130 depending on the seed,
// and the denser sample 5 of 9,681: the SDs and the correlations of the random
// effects were off by 0.4 posterior SD (root mean square), LOO-IC by 4, and the
// log marginal likelihood had an infinite standard error.
//
// Here the target alone, which costs little, first gives the shape of the
// posterior (ShapedProposal), and the points come last:
//
// 1. Rounds of SHAPED_ROUND + SHAPED_ROUND_EACH d draws, from the normal
//    approximation at first, then from the shape of all the draws so far,
//    weighted against the mixture of the proposals they come from. Where these
//    weights are worth fewer than 6 d draws, they are raised to the power that
//    gives this number: the proposal then moves towards the posterior by steps.
//    The rounds end when a draw of the last one is worth SHAPED_EFFICIENCY of a
//    draw of the posterior.
// 2. A sample from the last proposal alone. It gives the integral of the log
//    marginal likelihood, with its standard error, and the summaries of the
//    hyperparameters, and grows like the denser sample above, with more
//    computing time allowed (SHAPED_NANOSECONDS). The draws of the
//    rounds are left out: a proposal that follows its own draws goes where they
//    found much weight, which makes the integral too low (by 0.3 to 0.9 with 47
//    and 52 hyperparameters). Where the ratios of the sample have a tail too
//    heavy for an error to be estimated (Pareto k above 0.7), the sample gives
//    a new proposal, from which another one is drawn (SHAPED_REPEATS times at
//    most).
// 3. N points of this sample, by systematic resampling: the points of the rule,
//    at which the moments are calculated, all with about the same weight.
//
// Against a sample of 200,000 draws, over 6 seeds, the means of the
// hyperparameters are off by 0.03 posterior SD and the integral by 0.01 to
// 0.03 with 11 to 52 hyperparameters, for 5,000 to 35,000 evaluations of the
// target in all.
constexpr intptr_t SHAPED_FROM = 10;
constexpr intptr_t SHAPED_ROUND = 256, SHAPED_ROUND_EACH = 32;
constexpr int SHAPED_ROUNDS_MIN = 3, SHAPED_ROUNDS_MAX = 15;
constexpr double SHAPED_EFFICIENCY = 0.25;
constexpr double SHAPED_NANOSECONDS = 2e10;
constexpr int SHAPED_REPEATS = 2;

static HyperRuleOutput inla_hyper_rule(const HyperRuleEval &ev, const Eigen::VectorXd &theta_star,
                                       const Eigen::MatrixXd &T, const Box *box, intptr_t p)
{
	constexpr double inf = std::numeric_limits<double>::infinity();
	const intptr_t d = theta_star.size();
	HyperRuleOutput out;
	out.theta_star = theta_star;
	out.T = T;
	auto inside = [&](const Eigen::VectorXd &th) {
		if (!box) return true;
		for (intptr_t j = 0; j < d; j++)
			if (th[j] < box->lo[j] - 1e-12 || th[j] > box->hi[j] + 1e-12) return false;
		return true;
	};
	auto bulk = [](const Eigen::VectorXd &z) { return 0.5 * z.squaredNorm() <= 5.0; };
	auto keep = [&](const Eigen::VectorXd &th, GridPointResult &&r) {
		if (ev.strip) ev.strip(r);
		out.theta.push_back(th);
		out.res.push_back(std::move(r));
	};

	// The mode: the reference of every log density below.
	GridPointResult r0 = ev.point(theta_star, nullptr);
	out.n_eval++;
	const intptr_t batch = hyper_rule_batch(ev.threads, r0);
	// Calls f(lane, i) for i in [0, count) on the threads of the rule
	// (for_each_index_on), `lane` the evaluators of the calling thread: ev's
	// own for the thread of the rule, and for the others too unless ev.lane
	// gives each of them a pair of its own, kept from one call to the next.
	std::vector<HyperRuleEval::Lane> lanes;
	auto each = [&](intptr_t count, auto &&f) {
		const int n_lanes = for_each_index_lanes(ev.threads, count);
		while ((int) lanes.size() < n_lanes)
		{
			if (ev.lane && !lanes.empty()) lanes.push_back(ev.lane());
			else lanes.push_back(HyperRuleEval::Lane{ev.point, ev.target});
		}
		for_each_index_on(ev.threads, count, [&](int t, intptr_t i) { f(lanes[(size_t) t], i); });
	};
	double nlp0 = grid_point_valid(r0, p) ? r0.neg_log_posterior : ev.target(theta_star);
	if (!objective_valid(nlp0))
	{
		throw error("Bayesian integration over the hyperparameters failed: the posterior of the hyperparameters "
		            "cannot be evaluated at its mode. This typically happens when the model is too complex for the "
		            "data, for example a random-slope specification whose variance cannot be estimated reliably. "
		            "Consider simplifying the random-effects structure.");
	}
	out.nlp_star = nlp0;
	// log p̃(θ | y) − log p̃(θ* | y), or −∞.
	auto rel = [&](const GridPointResult &r) {
		return grid_point_valid(r, p) && objective_valid(r.neg_log_posterior) ? nlp0 - r.neg_log_posterior : -inf;
	};
	std::vector<double> log_w;

	if (d == 1)
	{
		// ── Axis nodes ──────────────────────────────────────────
		out.kind = 1;
		out.step = 0.25;
		std::vector<std::pair<double, GridPointResult>> side_pts[2];
		bool stopped[2] = {false, false};   // by the box or a failure, not by the range
		double last_lp[2] = {-inf, -inf}, prev_lp[2] = {0.0, 0.0}, total = 1.0;
		auto logdens = [&](double z) -> double {
			const int s = z > 0 ? 1 : 0;
			Eigen::VectorXd th = theta_star + z * T.col(0);
			if (!inside(th)) { stopped[s] = true; return -inf; }
			const GridPointResult *near = side_pts[s].empty() ? &r0 : &side_pts[s].back().second;
			GridPointResult r = ev.point(th, grid_point_valid(*near, p) ? near : nullptr);
			out.n_eval++;
			const double lp = rel(r);
			if (!std::isfinite(lp))
			{
				out.n_failed++;
				if (bulk(Eigen::VectorXd::Constant(1, z))) out.n_failed_bulk++;
				stopped[s] = true;
				return -inf;
			}
			if (std::isfinite(last_lp[s])) prev_lp[s] = last_lp[s];
			last_lp[s] = lp;
			total += std::exp(std::min(lp, 50.0));
			side_pts[s].emplace_back(z, std::move(r));
			return lp;
		};
		const bool ok = out.axis.tabulate(logdens, out.step, 10.0, 15.0, box != nullptr);
		for (int s = 0; s < 2; s++)
			if (!stopped[s] && last_lp[s] >= -10.0 && hyper_tail_mass(last_lp[s], prev_lp[s], total) > HYPER_TAIL_MASS_MAX)
				out.open = true;
		if (ok && grid_point_valid(r0, p))
		{
			// The nodes, in the order of the table: left side reversed, the
			// mode, right side.
			for (auto it = side_pts[0].rbegin(); it != side_pts[0].rend(); ++it)
				keep(theta_star + it->first * T.col(0), std::move(it->second));
			keep(theta_star, std::move(r0));
			for (auto &pt : side_pts[1]) keep(theta_star + pt.first * T.col(0), std::move(pt.second));
			const size_t m = out.axis.pdf.size();
			log_w.resize(m);
			for (size_t k = 0; k < m; k++)
				log_w[k] = std::log(out.axis.pdf[k] * ((k == 0 || k + 1 == m) ? 0.5 : 1.0));
			// (No family has a box with d = 1: the trapezoid ends at the last node.)
			out.log_integral = out.axis.log_total + std::log(std::abs(T(0, 0)));
			out.log_integral_se = 0.0;
		}
		else
		{
			// Nothing usable around the mode: the mode alone.
			out.axis.tabulate([](double z) { return -0.5 * z * z; }, out.step, 10.0, 15.0);
			if (grid_point_valid(r0, p)) keep(theta_star, std::move(r0));
			log_w.assign(out.theta.size(), 0.0);
		}
		out.n_points = (intptr_t) out.theta.size();
	}
	else if (d == 2)
	{
		// ── Lattice ─────────────────────────────────────────────
		out.kind = 2;
		constexpr double DROP = 8.0, ZMAX = 15.0;
		constexpr size_t MAX_POINTS = 1500;
		for (double step : {0.5, 0.75, 1.0})
		{
			out.theta.clear();
			out.res.clear();
			log_w.clear();
			out.open = false;
			out.step = step;
			bool too_many = false;
			std::map<std::pair<int, int>, bool> seen;
			std::map<std::pair<int, int>, double> lp_at;     // log target of every point evaluated
			std::vector<std::pair<std::pair<int, int>, std::pair<int, int>>> edge;   // (point, the one inside it)
			std::vector<std::pair<int, int>> queue{{0, 0}};
			std::vector<std::pair<int, int>> outside;        // points of the lattice outside the box
			std::vector<intptr_t> from{-1};   // the kept point each was reached from
			seen[{0, 0}] = true;
			// A point of the queue starts from the kept point it was reached
			// from, which was taken before it entered the queue: every point
			// that waits in the queue can be evaluated, whatever the others
			// give. They are evaluated by batches on the threads of the rule
			// (hyper_rule_batch: one at a time on one thread) and then taken in
			// the order of the queue, as a loop over it would: the same points,
			// in the same order, with the same starts. An evaluation that
			// throws does so when its point is taken (a point after the one
			// that ends the loop is evaluated for nothing, and not counted).
			struct Queued
			{
				Eigen::VectorXd z, th;
				bool in = false;
				GridPointResult r;
				std::exception_ptr failed;
			};
			std::vector<Queued> waiting;
			for (size_t q0 = 0; q0 < queue.size() && !too_many;)
			{
				const size_t q1 = std::min(queue.size(), q0 + (size_t) batch);
				waiting.assign(q1 - q0, Queued());
				for (size_t qi = q0; qi < q1; qi++)
				{
					Queued &wq = waiting[qi - q0];
					wq.z.resize(2);
					wq.z << step * queue[qi].first, step * queue[qi].second;
					wq.th = theta_star + T * wq.z;
					wq.in = inside(wq.th);
				}
				each((intptr_t) (q1 - q0), [&](const HyperRuleEval::Lane &lane, intptr_t b) {
					const size_t qi = q0 + (size_t) b;
					Queued &wq = waiting[(size_t) b];
					if (!wq.in || (queue[qi].first == 0 && queue[qi].second == 0)) return;
					try
					{
						wq.r = lane.point(wq.th, from[qi] >= 0 ? &out.res[(size_t) from[qi]] : nullptr);
					}
					catch (...)
					{
						wq.failed = std::current_exception();
					}
				});
				for (size_t qi = q0; qi < q1; qi++)
				{
					Queued &wq = waiting[qi - q0];
					const auto [i, j] = queue[qi];
					const Eigen::VectorXd &z = wq.z;
					const Eigen::VectorXd &th = wq.th;
					if (!wq.in) { outside.push_back({i, j}); continue; }
					GridPointResult r;
					if (i == 0 && j == 0) r = r0;
					else
					{
						if (wq.failed) std::rethrow_exception(wq.failed);
						r = std::move(wq.r);
						out.n_eval++;
					}
					const double lp = rel(r);
					if (!std::isfinite(lp))
					{
						out.n_failed++;
						if (bulk(z)) out.n_failed_bulk++;
						continue;
					}
					lp_at[{i, j}] = lp;
					if (lp < -DROP) continue;
					keep(th, std::move(r));
					log_w.push_back(lp);
					if (out.theta.size() > MAX_POINTS && step < 1.0) { too_many = true; break; }
					const std::pair<int, int> nb[4] = {{i - 1, j}, {i + 1, j}, {i, j - 1}, {i, j + 1}};
					for (const auto &k : nb)
					{
						if (std::max(std::abs(k.first), std::abs(k.second)) * step > ZMAX + 1e-9)
						{
							// The end of the range: the point one step inside.
							edge.push_back({{i, j}, {2 * i - k.first, 2 * j - k.second}});
							continue;
						}
						if (seen.emplace(k, true).second)
						{
							queue.push_back(k);
							from.push_back((intptr_t) out.res.size() - 1);
						}
					}
				}
				q0 = q1;
			}
			if (!too_many)
			{
				double total = 0, tail = 0;
				for (double v : log_w) total += std::exp(std::min(v, 50.0));
				for (const auto &e : edge)
				{
					auto in = lp_at.find(e.second);
					const double last = lp_at[e.first];
					tail += hyper_tail_mass(last, in != lp_at.end() ? in->second : 0.0, total);
				}
				out.open = tail > HYPER_TAIL_MASS_MAX;

				// The integral (see "The log marginal likelihood" above).
				auto cell_inside = [&](int i, int j) -> double {
					if (!box) return 1.0;
					constexpr int M = 16;
					int in = 0;
					Eigen::VectorXd z(2);
					for (int a = 0; a < M; a++)
						for (int b = 0; b < M; b++)
						{
							z << step * (i + (a + 0.5) / M - 0.5), step * (j + (b + 0.5) / M - 0.5);
							if (inside(theta_star + T * z)) in++;
						}
					return (double) in / (double) (M * M);
				};
				double mx = -inf;
				for (const auto &e : lp_at) mx = std::max(mx, e.second);
				// A coordinate on a bound of the box is an axis of the lattice of
				// its own (hyper_rule_transform). The step along it comes from a
				// curvature, often floored, while the density can fall away from
				// the bound much faster (a prior rising towards the bound: a
				// uniform prior on Student's ν, whose density in log ν is ∝ ν):
				// constant cells of half a step at the bound then overstate the
				// integral (by 0.39 on 400 Gaussian observations). Along that
				// axis each line of points is integrated with its log density
				// interpolated linearly between them, exact for an exponential
				// decay, and corrected by a finer tabulation of the line
				// through the mode (below); the other axis keeps its sum.
				int bound_axis = -1, inward = 0;
				if (box)
				{
					for (int c = 0; c < 2 && bound_axis < 0; c++)
					{
						int nz = 0;
						intptr_t k = -1;
						for (intptr_t r = 0; r < 2; r++)
							if (T(r, c) != 0.0) { nz++; k = r; }
						if (nz != 1 || !box->bounded(k)) continue;
						if (theta_star[k] <= box->lo[k] + 1e-9) inward = T(k, c) > 0 ? 1 : -1;
						else if (theta_star[k] >= box->hi[k] - 1e-9) inward = T(k, c) > 0 ? -1 : 1;
						else continue;
						bound_axis = c;
					}
				}
				double sum = 0;
				if (bound_axis >= 0)
				{
					// Lines along the bound axis, by the index of the other axis;
					// t ≥ 0 counts the steps from the bound inwards.
					std::map<int, std::map<int, double>> lines;
					for (const auto &e : lp_at)
					{
						const int along = bound_axis == 0 ? e.first.first : e.first.second;
						const int across = bound_axis == 0 ? e.first.second : e.first.first;
						if (inward * along >= 0) lines[across][inward * along] = std::exp(e.second - mx);
					}
					// Log-linear interpolation between neighbouring points: the
					// integral of exp over a step from a to b.
					auto seg = [](double a, double b) {
						return (a > 0 && b > 0 && std::abs(std::log(a / b)) > 1e-12) ? (a - b) / std::log(a / b) : 0.5 * (a + b);
					};
					auto line_sum = [&](const std::map<int, double> &pts) {
						double v = 0;
						for (auto it = pts.begin(); it != pts.end(); ++it)
						{
							auto nx = std::next(it);
							if (nx != pts.end() && nx->first == it->first + 1) v += seg(it->second, nx->second);
						}
						return v;
					};
					for (const auto &line : lines) sum += line_sum(line.second);
					// The same rule is still too coarse where the log density bends
					// within a step (it falls by about 2.5 per step in the example
					// above, and faster further in). The line through the mode is
					// therefore tabulated 16 times more finely (the target alone, at
					// most 16 evaluations per step: this happens only for a mode on
					// a bound, with two hyperparameters), and every line is scaled
					// by the ratio of its fine integral to its coarse one.
					auto centre = lines.find(0);
					if (centre != lines.end() && centre->second.size() >= 2)
					{
						constexpr int SUB = 16;
						const double coarse = line_sum(centre->second);
						const int t_end = centre->second.rbegin()->first;
						double fine = 0, prev = centre->second.begin()->second;
						bool ok = centre->second.begin()->first == 0;
						for (int k = 1; ok && k <= SUB * t_end; k++)
						{
							double v;
							auto it = centre->second.find(k / SUB);
							if (k % SUB == 0 && it != centre->second.end()) v = it->second;
							else
							{
								Eigen::VectorXd z = Eigen::VectorXd::Zero(2);
								z[bound_axis] = inward * step * (double) k / SUB;
								const double f = ev.target(theta_star + T * z);
								out.n_eval++;
								if (!objective_valid(f)) { ok = false; break; }
								v = std::exp(nlp0 - f - mx);
							}
							fine += seg(prev, v) / SUB;
							prev = v;
						}
						if (ok && coarse > 0 && fine > 0) sum *= fine / coarse;
					}
				}
				else
				{
					for (const auto &e : lp_at) sum += cell_inside(e.first.first, e.first.second) * std::exp(e.second - mx);
					for (const auto &[i, j] : outside)
					{
						const double f = cell_inside(i, j);
						if (!(f > 0)) continue;
						double v = 0;
						int c = 0;
						for (const auto &k : {std::pair<int, int>{i - 1, j}, {i + 1, j}, {i, j - 1}, {i, j + 1}})
						{
							auto it = lp_at.find(k);
							if (it != lp_at.end()) { v += std::exp(it->second - mx); c++; }
						}
						if (c > 0) sum += f * v / c;
					}
				}
				out.log_integral = mx + std::log(sum) + 2.0 * std::log(step) + std::log(std::abs(T.determinant()));
				out.log_integral_se = 0.0;
				break;
			}
		}
		out.n_points = (intptr_t) out.theta.size();
	}
	else
	{
		// ── Sampling ────────────────────────────────────────────
		out.kind = 3;
		const intptr_t N = ev.points > 0 ? ev.points : std::min<intptr_t>(256 + 128 * d, 1024);
		const intptr_t n_t = (intptr_t) std::llround(0.3 * (double) N), n_a = N - n_t;
		constexpr double T_DF = 5.0, T_SCALE = 1.6, T_SHARE = 0.3;
		const intptr_t n_dense_max = std::clamp<intptr_t>((intptr_t) (DENSE_NANOSECONDS / std::max(ev.cost, 1.0)), N,
		                                                  DENSE_MOST * N);
		// The largest standard error of a bound of the 95 % interval, over the
		// hyperparameters that are the exponential of a coordinate of θ (SDs,
		// dispersion parameters), in posterior SDs.
		auto dense_error = [&](const std::vector<Eigen::VectorXd> &z, const std::vector<double> &w) {
			double worst = 0;
			std::vector<std::pair<double, double>> xs(z.size());
			for (intptr_t j : ev.logs)
			{
				double m1 = 0, m2 = 0;
				for (size_t k = 0; k < z.size(); k++)
				{
					const double v = std::exp(theta_star[j] + T.row(j).dot(z[k]));
					xs[k] = {v, w[k]};
					m1 += w[k] * v;
					m2 += w[k] * v * v;
				}
				std::sort(xs.begin(), xs.end());
				const double sd = std::sqrt(std::max(m2 - m1 * m1, 0.0));
				if (!(sd > 0)) continue;
				for (double q : {0.025, 0.975}) worst = std::max(worst, weighted_quantile_error(xs, q) / sd);
			}
			return worst;
		};
		std::vector<Eigen::VectorXd> at_z;     // the points kept, their log target and log proposal density
		std::vector<double> at_lp, at_lq;
		using Clock = std::chrono::steady_clock;
		auto seconds = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double>(b - a).count(); };
		const auto t_axes = Clock::now();
		std::vector<AxisDensity> axes((size_t) d);
		// The table of an axis depends on that axis alone: one axis per
		// thread, each with its own counts, added in the order of the axes.
		struct AxisCount
		{
			intptr_t n_eval = 0, n_failed = 0, n_failed_bulk = 0;
			bool open = false;
		};
		std::vector<AxisCount> axis_count((size_t) d);
		each(d, [&](const HyperRuleEval::Lane &lane, intptr_t j) {
			AxisCount &count = axis_count[(size_t) j];
			bool stopped[2] = {false, false};   // by the box or a failure, not by the range
			double last_lp[2] = {-inf, -inf}, prev_lp[2] = {0.0, 0.0}, total = 1.0;
			auto logdens = [&](double z) -> double {
				const int s = z > 0 ? 1 : 0;
				Eigen::VectorXd th = theta_star + z * T.col(j);
				if (!inside(th)) { stopped[s] = true; return -inf; }
				const double f = lane.target(th);
				count.n_eval++;
				if (!objective_valid(f))
				{
					count.n_failed++;
					if (0.5 * z * z <= 5.0) count.n_failed_bulk++;
					stopped[s] = true;
					return -inf;
				}
				if (std::isfinite(last_lp[s])) prev_lp[s] = last_lp[s];
				last_lp[s] = nlp0 - f;
				total += std::exp(std::min(last_lp[s], 50.0));
				return last_lp[s];
			};
			const bool ok = axes[(size_t) j].tabulate(logdens, 0.25, 10.0, 15.0, box != nullptr);
			for (int s = 0; s < 2; s++)
				if (!stopped[s] && last_lp[s] >= -10.0
				    && hyper_tail_mass(last_lp[s], prev_lp[s], total) > HYPER_TAIL_MASS_MAX)
					count.open = true;
			if (!ok) axes[(size_t) j].tabulate([](double z) { return -0.5 * z * z; }, 0.25, 10.0, 15.0);
		});
		for (const AxisCount &count : axis_count)
		{
			out.n_eval += count.n_eval;
			out.n_failed += count.n_failed;
			out.n_failed_bulk += count.n_failed_bulk;
			if (count.open) out.open = true;
		}
		out.seconds_axes = seconds(t_axes, Clock::now());
		// The points of the rule (the grid points at ths, those with in_box 0
		// left out), by batches on the threads of the rule, and the points of a
		// batch then taken in their order, as a loop over them would
		// (hyper_rule_batch): take(k, point, log target) for each that has one,
		// lost(k) for the others.
		auto evaluate_points = [&](const std::vector<Eigen::VectorXd> &ths, const std::vector<char> &in_box, auto &&take, auto &&lost) {
			const intptr_t count = (intptr_t) ths.size();
			std::vector<GridPointResult> batch_res;
			for (intptr_t k0 = 0; k0 < count; k0 += batch)
			{
				const intptr_t k1 = std::min(count, k0 + batch);
				const auto t_batch = Clock::now();
				batch_res.assign((size_t) (k1 - k0), GridPointResult());
				each(k1 - k0, [&](const HyperRuleEval::Lane &lane, intptr_t i) {
					const size_t k = (size_t) (k0 + i);
					if (in_box[k]) batch_res[(size_t) i] = lane.point(ths[k], nullptr);
				});
				const auto t_collect = Clock::now();
				out.seconds_points += seconds(t_batch, t_collect);
				for (intptr_t k = k0; k < k1; k++)
				{
					if (!in_box[(size_t) k]) continue;
					GridPointResult r = std::move(batch_res[(size_t) (k - k0)]);
					out.n_eval++;
					const double lp = rel(r);
					if (std::isfinite(lp)) take((size_t) k, std::move(r), lp);
					else lost((size_t) k);
				}
				out.seconds_collect += seconds(t_collect, Clock::now());
			}
		};

		// ── Many dimensions: the shape of the posterior first ───
		// (See SHAPED_FROM above.)
		ShapedProposal shape;
		if (d >= SHAPED_FROM && shape.from_normal(theta_star, T * T.transpose()))
		{
			const auto t_shape = Clock::now();
			const intptr_t round = SHAPED_ROUND + SHAPED_ROUND_EACH * d;
			NormalStream normal(hyper_rule_seed() + 4u);
			auto for_each = [&](intptr_t count, auto &&f) { for_each_index(ev.threads, count, f); };
			// `count` draws of the last proposal that have a density, added to x
			// with the log of their target.
			auto draw = [&](intptr_t count, std::vector<Eigen::VectorXd> &x, std::vector<double> &lp) {
				std::vector<Eigen::VectorXd> th((size_t) count);
				for (auto &v : th) v = shape.draw(normal);
				std::vector<double> lf((size_t) count, -inf);
				std::vector<char> use((size_t) count);
				for (size_t k = 0; k < th.size(); k++) use[k] = th[k].allFinite() && inside(th[k]) ? 1 : 0;
				each(count, [&](const HyperRuleEval::Lane &lane, intptr_t k) {
					if (!use[(size_t) k]) return;
					const double f = lane.target(th[(size_t) k]);
					if (objective_valid(f)) lf[(size_t) k] = nlp0 - f;
				});
				for (size_t k = 0; k < th.size(); k++)
				{
					out.n_eval += use[k];
					if (!std::isfinite(lf[k])) continue;
					x.push_back(std::move(th[k]));
					lp.push_back(lf[k]);
				}
			};
			// The effective size of weights given by their logs, raised to a power.
			auto size_of = [&](const std::vector<double> &lw, size_t from, double power) {
				double top = -inf, sum = 0, squares = 0;
				for (size_t k = from; k < lw.size(); k++) top = std::max(top, lw[k]);
				for (size_t k = from; k < lw.size(); k++)
				{
					const double v = std::exp(power * (lw[k] - top));
					sum += v;
					squares += v * v;
				}
				return squares > 0 ? sum * sum / squares : 0.0;
			};

			// 1. The rounds.
			bool ok = true;
			// The draws that the sample may take: as many as the rounds at least, and 8 rounds.
			intptr_t most = std::max(std::min<intptr_t>((intptr_t) (SHAPED_NANOSECONDS / std::max(ev.cost, 1.0)), DENSE_MOST * N), 8 * round);
			{
				std::vector<Eigen::VectorXd> x;
				std::vector<double> lp;
				std::vector<ShapedProposal> from;
				std::vector<std::vector<double>> lq;   // the log density of each proposal at the draws
				double efficiency = 0;
				int r = 0;
				while (ok && r < SHAPED_ROUNDS_MAX && (r < SHAPED_ROUNDS_MIN || efficiency < SHAPED_EFFICIENCY))
				{
					const size_t first = x.size();
					draw(round, x, lp);
					from.push_back(shape);
					lq.emplace_back();
					for (size_t j = 0; j < from.size(); j++)
					{
						const size_t known = lq[j].size();
						lq[j].resize(x.size());
						for_each((intptr_t) (x.size() - known), [&](intptr_t i) {
							lq[j][known + (size_t) i] = from[j].log_density(x[known + (size_t) i]);
						});
					}
					std::vector<double> own(x.size()), lw(x.size());
					for (size_t k = 0; k < x.size(); k++)
					{
						own[k] = lp[k] - lq.back()[k];
						double top = -inf, sum = 0;
						for (const auto &l : lq) top = std::max(top, l[k]);
						for (const auto &l : lq) sum += std::exp(l[k] - top);
						lw[k] = lp[k] - top - std::log(sum);
					}
					efficiency = x.size() > first ? size_of(own, first, 1.0) / (double) round : 0.0;
					const double least = std::min(6.0 * (double) d, 0.5 * (double) x.size());
					double power = 1.0;
					if (size_of(lw, 0, 1.0) < least)
					{
						double lo = 0.0, hi = 1.0;
						for (int i = 0; i < 30; i++)
						{
							power = 0.5 * (lo + hi);
							(size_of(lw, 0, power) > least ? lo : hi) = power;
						}
						power = lo;
					}
					double top = -inf;
					for (double v : lw) top = std::max(top, v);
					for (double &v : lw) v = std::exp(power * (v - top));
					ok = x.size() > (size_t) d && shape.from_sample(x, lw, for_each);
					r++;
					most = std::max(most, round * r);
					if (diag_grid_on())
						std::fprintf(stderr, "PHON_DIAG_GRID shape, round %d: %ld draws, efficiency %.3f, power %.3f\n", r,
						             (long) x.size(), efficiency, power);
				}
			}

			// 2. The sample.
			std::vector<Eigen::VectorXd> x, z;
			std::vector<double> lp, lr;
			intptr_t drawn = 0;
			auto &ds = out.dense;
			const Eigen::PartialPivLU<Eigen::MatrixXd> lu(T);
			ImportanceMean im;
			bool again = false;
			int repeats = 0;
			while (ok)
			{
				if (again)
				{
					// The sample becomes one more round, much larger than the others.
					again = false;
					ok = shape.from_sample(x, ds.w, for_each);
					x.clear(), z.clear(), lp.clear(), lr.clear();
					drawn = 0;
					if (!ok) break;
				}
				const intptr_t count = drawn > 0 ? drawn : 4 * round;
				draw(count, x, lp);
				drawn += count;
				if (x.size() < 2) { ok = false; break; }
				const size_t known = lr.size();
				lr.resize(x.size());
				z.resize(x.size());
				for_each((intptr_t) (x.size() - known), [&](intptr_t i) {
					const size_t k = known + (size_t) i;
					lr[k] = lp[k] - shape.log_density(x[k]);
					z[k] = lu.solve(x[k] - theta_star);
				});
				double top = -inf, total = 0, squares = 0;
				for (double v : lr) top = std::max(top, v);
				ds.w.resize(x.size());
				for (size_t k = 0; k < x.size(); k++) total += ds.w[k] = std::exp(lr[k] - top);
				// Truncated as the weights of the rule (finish_hyper_rule).
				const double cap = total / std::sqrt((double) drawn);
				total = 0;
				for (double &v : ds.w) total += v = std::min(v, cap);
				for (double &v : ds.w) { v /= total; squares += v * v; }
				ds.ess = 1.0 / squares;
				ds.drawn = drawn;
				ds.error = dense_error(z, ds.w);
				// Four times as many draws where the fit would carry a warning, or nearly.
				const intptr_t limit = ds.error > 0.75 * DENSE_WARN_ERROR ? 4 * most : most;
				if (ev.dense && ds.error > DENSE_ERROR && 2 * drawn <= limit) continue;
				im = importance_log_mean(lr, drawn);
				if (std::isfinite(im.se) || repeats == SHAPED_REPEATS) break;
				again = true;
				repeats++;
			}
			out.seconds_dense = seconds(t_shape, Clock::now());
			if (ok)
			{
				out.log_integral = im.log_mean;
				out.log_integral_se = im.se;
				out.log_integral_k = im.k;

				// 3. The points: each draw once, with the number of times it is taken.
				std::vector<Eigen::VectorXd> ths;
				std::vector<double> times;
				double at = (((double) normal.rng() + 0.5) / 4294967296.0) / (double) N, sum = 0;
				for (size_t k = 0; k < x.size(); k++)
				{
					sum += ds.w[k];
					double taken = 0;
					for (; at < sum; at += 1.0 / (double) N) taken += 1.0;
					if (taken > 0) { ths.push_back(x[k]); times.push_back(taken); }
				}
				evaluate_points(ths, std::vector<char>(ths.size(), 1), [&](size_t k, GridPointResult &&r, double) {
					keep(ths[k], std::move(r));
					log_w.push_back(std::log(times[k]));
				}, [&](size_t) { out.n_failed++; out.n_failed_bulk++; });
				out.n_points = N;
				ds.theta = std::move(x);
				ds.z = std::move(z);
				finish_hyper_rule(out, log_w);
				// The points are as good as both their number and the sample they come from.
				out.source_ess = ds.ess;
				out.ess = 1.0 / (1.0 / out.ess + 1.0 / out.source_ess);
				return out;
			}
			out.dense = HyperRuleOutput::Dense();
		}

		std::vector<Eigen::VectorXd> zs = axis_latin_hypercube(axes, n_a, hyper_rule_seed());
		{
			NormalStream normal(hyper_rule_seed() + 1u);
			for (intptr_t k = 0; k < n_t; k++)
			{
				Eigen::VectorXd g(d);
				for (intptr_t c = 0; c < d; c++) g[c] = normal();
				double chi2 = 0;
				for (int c = 0; c < (int) T_DF; c++) { const double e = normal(); chi2 += e * e; }
				zs.push_back(g * (T_SCALE / std::sqrt(chi2 / T_DF)));
			}
		}
		// The density of the proposal at z.
		auto proposal = [&](const Eigen::VectorXd &z) {
			double q_axes = 1.0;
			for (intptr_t c = 0; c < d; c++) q_axes *= axes[(size_t) c].density(z[c]);
			return (1.0 - T_SHARE) * q_axes + T_SHARE * std::exp(mvt_log_density(z, T_DF, T_SCALE));
		};
		// The points: each one is evaluated on its own (no neighbour: the same
		// start for all).
		std::vector<Eigen::VectorXd> ths((size_t) N);
		std::vector<char> in_box((size_t) N);
		for (intptr_t k = 0; k < N; k++)
		{
			ths[(size_t) k] = theta_star + T * zs[(size_t) k];
			in_box[(size_t) k] = inside(ths[(size_t) k]) ? 1 : 0;
		}
		evaluate_points(ths, in_box, [&](size_t k, GridPointResult &&r, double lp) {
			const Eigen::VectorXd &z = zs[k];
			const double q = proposal(z);
			if (!(q > 0)) return;
			keep(ths[k], std::move(r));
			log_w.push_back(lp - std::log(q));
			at_z.push_back(z);
			at_lp.push_back(lp);
			at_lq.push_back(std::log(q));
		}, [&](size_t k) {
			out.n_failed++;
			if (bulk(zs[k])) out.n_failed_bulk++;
		});
		out.n_points = N;
		// The integral (see "The log marginal likelihood" above): the N points
		// of the rule and M = N/2 more, drawn for it alone from a multivariate t
		// with 3 degrees of freedom centred at the mode, whose scale matrix is
		// the covariance of the weighted points (ratios before truncation; its
		// eigenvalues at least 1) times 1.5²: along a ridge that bends away
		// from the axes (a correlation of random slopes close to ±1 with LKJ(1)
		// or LKJ(2)) the rule's proposal has too little mass, a few of its
		// points get huge ratios, and the integral is either missed (most
		// seeds: 0.06 to 0.10 too low, the error 3 to 5 times its stated SE)
		// or overshot (1 or 2 seeds of 30: up to +0.8, SE unknown), and the
		// covariance of the weighted points stretches along that ridge. The
		// N + M ratios are taken against the mixture of the two proposals in
		// proportion to their numbers (the balance heuristic of multiple
		// importance sampling, Veach & Guibas 1995), every point that failed or
		// fell outside the box counted as 0. On 6 data sets with a correlated
		// slope over 30 seeds (fix batch 26): errors within 0.08 against exact
		// values, 1 % of them beyond twice their stated SE (25 % before); the
		// ordinary cases (uncorrelated slopes, crossed intercepts, LKJ(4)) as
		// before, errors within 0.05. (Binomial, 6 hyperparameters, schwa data
		// of the test suite: the rule alone put the integral 0.06 to 0.24 too
		// low over six seeds, below a reference with 16 N more points; with the
		// second stage the errors spread on both sides of it, as their SE
		// says.) The points of the second stage also enter the denser sample
		// (below).
		const intptr_t M = N / 2;
		std::vector<double> log_r;
		std::vector<Eigen::VectorXd> more_z;   // the points of the second stage that have a density, and its log
		std::vector<double> more_lp;
		std::function<double(const Eigen::VectorXd &)> log_second;   // the log density of its proposal
		auto in_range = [](const Eigen::VectorXd &z) { return z.cwiseAbs().maxCoeff() <= 15.0; };
		if (!at_z.empty() && M > 0)
		{
			double top = -inf;
			for (size_t i = 0; i < at_z.size(); i++) top = std::max(top, at_lp[i] - at_lq[i]);
			double sr = 0.0;
			Eigen::VectorXd mean_z = Eigen::VectorXd::Zero(d);
			Eigen::MatrixXd second = Eigen::MatrixXd::Zero(d, d);
			for (size_t i = 0; i < at_z.size(); i++)
			{
				const double r = std::exp(at_lp[i] - at_lq[i] - top);
				sr += r;
				mean_z += r * at_z[i];
				second += r * at_z[i] * at_z[i].transpose();
			}
			mean_z /= sr;
			const Eigen::MatrixXd cov_z = second / sr - mean_z * mean_z.transpose();
			Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(0.5 * (cov_z + cov_z.transpose()));
			constexpr double S_DF = 3.0, S_INFLATE = 1.5;
			Eigen::VectorXd lam = es.eigenvalues();
			if (!lam.allFinite()) lam.setOnes();
			lam = lam.cwiseMax(1.0) * (S_INFLATE * S_INFLATE);
			const Eigen::MatrixXd L = es.eigenvectors() * lam.cwiseSqrt().asDiagonal();
			const Eigen::MatrixXd L_inv = lam.cwiseSqrt().cwiseInverse().asDiagonal() * es.eigenvectors().transpose();
			const double dd = (double) d;
			const double t_const = log_gamma(0.5 * (S_DF + dd)) - log_gamma(0.5 * S_DF) - 0.5 * dd * std::log(S_DF * M_PI)
			                       - 0.5 * lam.array().log().sum();
			log_second = [L_inv, t_const, dd](const Eigen::VectorXd &z) {
				return t_const - 0.5 * (S_DF + dd) * std::log1p((L_inv * z).squaredNorm() / S_DF);
			};
			const double a1 = std::log((double) N / (double) (N + M)), a2 = std::log((double) M / (double) (N + M));
			auto log_mix = [&](double l1, double l2) {
				const double u = a1 + l1, v = a2 + l2, m = std::max(u, v);
				return m + std::log(std::exp(u - m) + std::exp(v - m));
			};
			// Over the region of the axis tables, |z_c| ≤ 15 on every axis
			// (as the rules of one and two hyperparameters): beyond it, the
			// heavy tails of the second proposal reach values where the target
			// is not computed reliably (a correlation of tanh(26) is 1 to
			// double precision), and the posterior holds nothing there that the
			// rule would not have reported (hyper_tail_mass).
			for (size_t i = 0; i < at_z.size(); i++)
				if (in_range(at_z[i])) log_r.push_back(at_lp[i] - log_mix(at_lq[i], log_second(at_z[i])));
			// The points of the second stage, drawn in their order, their
			// targets on the threads of the rule, and the ratios in the order
			// of the points.
			NormalStream normal(hyper_rule_seed() + 2u);
			std::vector<Eigen::VectorXd> z2((size_t) M), th2((size_t) M);
			std::vector<char> use2((size_t) M);
			std::vector<double> f2((size_t) M, 0.0);
			for (intptr_t k = 0; k < M; k++)
			{
				Eigen::VectorXd g(d);
				for (intptr_t c = 0; c < d; c++) g[c] = normal();
				double chi2 = 0;
				for (int c = 0; c < (int) S_DF; c++) { const double e = normal(); chi2 += e * e; }
				z2[(size_t) k] = L * g / std::sqrt(chi2 / S_DF);
				th2[(size_t) k] = theta_star + T * z2[(size_t) k];
				use2[(size_t) k] = (in_range(z2[(size_t) k]) && inside(th2[(size_t) k])) ? 1 : 0;
			}
			const auto t_second = Clock::now();
			each(M, [&](const HyperRuleEval::Lane &lane, intptr_t k) {
				if (use2[(size_t) k]) f2[(size_t) k] = lane.target(th2[(size_t) k]);
			});
			out.seconds_second = seconds(t_second, Clock::now());
			for (intptr_t k = 0; k < M; k++)
			{
				if (!use2[(size_t) k]) continue;
				const Eigen::VectorXd &z = z2[(size_t) k];
				const double f = f2[(size_t) k];
				out.n_eval++;
				if (!objective_valid(f)) continue;
				log_r.push_back(nlp0 - f - log_mix(std::log(proposal(z)), log_second(z)));
				more_z.push_back(z);
				more_lp.push_back(nlp0 - f);
			}
		}
		const ImportanceMean im = log_r.empty() ? importance_log_mean(log_w, N) : importance_log_mean(log_r, N + M);
		out.log_integral = im.log_mean + std::log(std::abs(T.determinant()));
		out.log_integral_se = im.se;
		out.log_integral_k = im.k;

		// ── The denser sample ───────────────────────────────────
		// (See DENSE_MOST above.)
		if (!at_z.empty() && ev.dense)
		{
			const auto t_dense = Clock::now();
			// The points so far: those of the rule, then those of the second
			// stage, then the draws from the kernels; for each, the density of
			// the proposal of the rule, of that of the second stage and of each
			// set of kernels.
			std::vector<Eigen::VectorXd> pz;
			std::vector<double> plp, d1, d2;
			// A number for each point, from which its random numbers come (those
			// of the draws from its kernel), whatever its place in the list.
			std::vector<std::uint32_t> id;
			std::vector<KernelMixture> kernels;
			std::vector<std::uint32_t> kernel_id;   // of the last set
			std::vector<std::vector<double>> dk;
			std::vector<double> drawn_from;   // the number of draws from each set
			std::vector<double> w1(at_z.size());
			double top = -inf;
			for (size_t i = 0; i < at_z.size(); i++) top = std::max(top, at_lp[i] - at_lq[i]);
			std::vector<std::uint32_t> id1(at_z.size());
			for (size_t i = 0; i < at_z.size(); i++)
			{
				w1[i] = std::exp(at_lp[i] - at_lq[i] - top);
				id1[i] = (std::uint32_t) i;
			}
			for (size_t i = 0; i < at_z.size(); i++)
			{
				if (!in_range(at_z[i])) continue;
				pz.push_back(at_z[i]);
				plp.push_back(at_lp[i]);
				id.push_back((std::uint32_t) i);
			}
			for (size_t i = 0; i < more_z.size(); i++) id.push_back((std::uint32_t) (at_z.size() + i));
			pz.insert(pz.end(), more_z.begin(), more_z.end());
			plp.insert(plp.end(), more_lp.begin(), more_lp.end());
			intptr_t drawn = 0;
			std::uint32_t seed = hyper_rule_seed() + 3u;
			// Adds a set of kernels centred on the points z with weights w.
			auto add_kernels = [&](const std::vector<Eigen::VectorXd> &z, const std::vector<double> &w,
			                       const std::vector<std::uint32_t> &ids) {
				KernelMixture km;
				if (!km.build(z, w, KERNEL_BANDWIDTH, KERNEL_DF)) return;
				km.round_probabilities();
				kernel_id.clear();
				for (size_t k = 0; k < z.size(); k++) if (w[k] > 0) kernel_id.push_back(ids[k]);
				kernels.push_back(std::move(km));
				dk.emplace_back();
				drawn_from.push_back(0);
			};
			add_kernels(at_z, w1, id1);
			while (!kernels.empty())
			{
				// N points, then as many again as there are.
				const intptr_t count = drawn > 0 ? drawn : N;
				std::vector<std::uint32_t> zk_id;
				const std::vector<Eigen::VectorXd> zk = kernels.back().draw_by_kernel(count, seed, kernel_id, zk_id);
				std::vector<double> lf(zk.size(), -inf);
				std::vector<char> use(zk.size());
				for (size_t k = 0; k < zk.size(); k++) use[k] = in_range(zk[k]) && inside(theta_star + T * zk[k]) ? 1 : 0;
				each((intptr_t) zk.size(), [&](const HyperRuleEval::Lane &lane, intptr_t k) {
					if (!use[(size_t) k]) return;
					const double f = lane.target(theta_star + T * zk[(size_t) k]);
					if (objective_valid(f)) lf[(size_t) k] = nlp0 - f;
				});
				for (size_t k = 0; k < zk.size(); k++)
				{
					out.n_eval += use[k];
					if (!std::isfinite(lf[k])) continue;
					pz.push_back(zk[k]);
					plp.push_back(lf[k]);
					id.push_back(zk_id[k]);
				}
				drawn += count;
				drawn_from.back() += (double) count;
				seed += 1000003u;   // apart from the seeds of the rule and of a test over seeds

				// The densities that are missing: those of the points added, and
				// of every point for a set of kernels added.
				const size_t from = d1.size();
				d1.resize(pz.size());
				d2.resize(pz.size());
				for_each_index(ev.threads, (intptr_t) (pz.size() - from), [&](intptr_t i) {
					const size_t k = from + (size_t) i;
					d1[k] = proposal(pz[k]);
					d2[k] = log_second ? std::exp(log_second(pz[k])) : 0.0;
				});
				for (size_t s = 0; s < kernels.size(); s++)
				{
					const size_t from_s = dk[s].size();
					dk[s].resize(pz.size());
					for_each_index(ev.threads, (intptr_t) (pz.size() - from_s), [&](intptr_t i) {
						dk[s][from_s + (size_t) i] = kernels[s].density(pz[from_s + (size_t) i]);
					});
				}

				auto &ds = out.dense;
				ds = HyperRuleOutput::Dense();
				double mx = -inf, total = 0, squares = 0;
				for (size_t k = 0; k < pz.size(); k++)
				{
					double q = (double) N * d1[k] + (double) M * d2[k];
					for (size_t s = 0; s < kernels.size(); s++) q += drawn_from[s] * dk[s][k];
					ds.w.push_back(plp[k] - std::log(q));
					mx = std::max(mx, ds.w.back());
				}
				for (double &v : ds.w) total += v = std::exp(v - mx);
				// Truncated as the weights of the rule (finish_hyper_rule).
				const double cap = total / std::sqrt((double) (N + M + drawn));
				total = 0;
				for (double &v : ds.w) total += v = std::min(v, cap);
				for (double &v : ds.w) { v /= total; squares += v * v; }
				ds.ess = 1.0 / squares;
				ds.drawn = drawn;
				ds.error = dense_error(pz, ds.w);
				if (ds.error <= DENSE_ERROR || 2 * drawn > n_dense_max) break;

				// New kernels after the first N draws, on all the points.
				if (kernels.size() == 1)
				{
					const std::vector<double> w = ds.w;
					add_kernels(pz, w, id);
				}
			}
			if (!out.dense.empty())
			{
				out.dense.theta.reserve(pz.size());
				for (const auto &z : pz) out.dense.theta.push_back(theta_star + T * z);
				out.dense.z = std::move(pz);
			}
			out.seconds_dense = seconds(t_dense, Clock::now());
		}
	}

	finish_hyper_rule(out, log_w);
	return out;
}

// Evaluate a Gaussian LMM at a single grid point θ:
// returns β̂(θ), Σ_β(θ), and the neg-log-posterior.
static GridPointResult eval_gaussian_grid_point(
	const Eigen::VectorXd &theta,
	const GaussianCholObjective &obj,
	intptr_t p,
	bool with_moments = true)   // the moments of η, for WAIC and LOO
{
	// One solve of the objective's system (GaussianSystem, sparse) gives the
	// target −log p(θ | y), β̂(θ) and Var(β | θ, y) = S⁻¹, S = X'V⁻¹X + Λ the
	// fixed-effects block once the random effects are eliminated (exact for
	// a Gaussian response). It used to evaluate the objective, then solve
	// Henderson's equations densely and invert the whole (p + J)² matrix
	// for its β block (audit A5b-F5).
	GridPointResult gpr;
	Eigen::VectorXd fitted;
	gpr.neg_log_posterior = obj.eval_at(theta, &gpr.beta, &gpr.vcov_beta, &fitted);
	if (gpr.beta.size() != p || gpr.vcov_beta.rows() != p)
	{
		gpr.beta = Eigen::VectorXd::Constant(p, std::numeric_limits<double>::quiet_NaN());
		gpr.vcov_beta = Eigen::MatrixXd::Constant(p, p, std::numeric_limits<double>::quiet_NaN());
	}

	// Gaussian: ℓ'''(η) ≡ 0, so the SLA correction is identically zero.
	gpr.sla_delta = Eigen::VectorXd::Zero(p);

	// WAIC and LOO without draws: η_i | θ, y ~ N(fitted_i, v_i) exactly, v_i
	// from the u blocks of H (weights 1/σ²) and Var(β | θ, y) of the solve
	// above (latent_beta_moments). Without it the draws are used.
	if (with_moments && obj.lay.J_total > 0 && obj.priors && obj.coef_names && fitted.size() == obj.n && gpr.beta.allFinite()
	    && gpr.vcov_beta.allFinite())
	{
		std::vector<Eigen::MatrixXd> D_inv(obj.lay.G);
		intptr_t cp = 0;
		for (intptr_t g = 0; g < obj.lay.G; g++)
		{
			D_inv[g] = cholesky_to_precision(unpack_cholesky(theta.data() + cp, obj.lay.q[g]));
			cp += n_chol_params(obj.lay.q[g]);
		}
		const Eigen::VectorXd w = Eigen::VectorXd::Constant(obj.n, std::exp(-2.0 * theta[obj.n_chol]));
		const Eigen::MatrixXd Lambda = resolve_fixed_prior(*obj.priors, *obj.coef_names, p).precision();
		LatentHessian lh;
		if (beta_schur_log_det(w, obj.Xm, D_inv, obj.lay, obj.n, p, Lambda, &lh) && lh.ok)
		{
			Eigen::MatrixXd unused_v;
			Eigen::VectorXd unused_d;
			latent_beta_moments(lh, nullptr, obj.Xm, obj.lay, obj.n, p, unused_v, unused_d, &gpr.eta_var,
			                    &gpr.vcov_beta);
			if (gpr.eta_var.allFinite()) gpr.eta_mean = std::move(fitted);
			else gpr.eta_var = Eigen::VectorXd();
		}
	}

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
	const Eigen::VectorXd &u_init = Eigen::VectorXd(),
	bool with_moments = true)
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
	if (lay.J_total > 0 && res.u.size() == lay.J_total) gpr.u_mode = res.u;

	// ── Neg-log-posterior ────────────────────────────────────────
	// res.laplace_nll already includes -log p(β̂) from solve_pirls.
	// Add variance-component priors (same as PirlsObjective::eval).
	double nll = res.laplace_nll;
	if (priors)
	{
		nll -= variance_prior_log_density(theta.data(), *priors, lay);

		// Student-t dispersion priors (Site 3 of 3 — see invariant block
		// at student_nu_prior_log_density). Must match Site 1 and Site 2.
		//
		// This site evaluates the joint NLL at each integration point;
		// adding the prior here ensures the grid weights reflect the
		// with-prior posterior, consistent with where the MAP (theta_star)
		// was found upstream.
		//
		// ν is clamped to [NU_MIN, NU_MAX] to match Sites 1/2 — the integration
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
	// integration point. This is the same correction applied at the two other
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
	// the hyperparameters with β integrated out (audit A5a-F3). The
	// factorised Hessian of that term is kept (`lh`): the moments of β given
	// θ below come from the same matrix (audit A5b-F3).
	LatentHessian lh;
	if (priors && coef_names)
	{
		const bool st = (fam.name == "student");
		const double term = bayes_fixed_effects_term(res, fam,
		                                             st ? std::exp(theta[n_chol]) : 0.0,
		                                             st ? std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX) : 0.0,
		                                             student_term ? &*student_term : nullptr,
		                                             ym, Xm, D_inv, lay, n, p, *priors, *coef_names,
		                                             with_moments ? &lh : nullptr);
		if (std::isfinite(nll) && nll < 1e9) nll += term;
	}

	gpr.neg_log_posterior = nll;
	if (!with_moments) return gpr;

	// ── Var(β | θ) and the shift of the mean ──────────────────────
	// The normal approximation of p(β | θ, y) is the β block of the inverse
	// of the negative Hessian of the log posterior in (β, u): the matrix
	// whose log-determinant is in the target above, with its weights (the
	// observed information, or the working weights where the target falls
	// back to them), in the Schur form of LatentHessian: no (p + J)² matrix.
	// It used to be built with the working weights (the expected
	// information of the negative binomial and the beta family, the EM
	// weight of the Student t: a covariance too small, audit A5b-F3) and
	// inverted in full (audit A5b-F5).
	//
	// The simplified Laplace correction of the mean at this grid point
	// (Rue, Martino & Chopin 2009, §3.2.2; Tierney & Kadane 1986):
	//
	//   δ_j = ½ Σ_i ℓ'''(η̂_i) · (Σ_γ W_i)_j · (W_i^T Σ_γ W_i)
	//
	// with W_i = (x_i; z_i) the i-th row of the augmented design and Σ_γ the
	// inverse of that Hessian (latent_beta_moments). The η̂ of ℓ''' carries
	// the offset (the binomial's ℓ''' is computed from η, accurately for
	// every η; the other families' from μ).
	const Eigen::VectorXd eta_full_gp = res.eta.size() == n ? res.eta : Eigen::VectorXd(fam.link(res.mu));
	// The family with its dispersion at this point, or the caller's family as
	// it is (not a copy of it: a copy shares the strings of its names, which
	// only the thread that owns them may do, and points are evaluated on
	// several threads).
	std::optional<Family> fam_here;
	if (fam.name == "negbin")
		fam_here = Family::negbin(std::exp(theta[n_chol]));
	else if (fam.name == "beta")
		fam_here = Family::beta(std::exp(theta[n_chol]));
	else if (fam.name == "student")
		fam_here = Family::student(std::exp(theta[n_chol]),
		                            std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX));
	const Family &fam_gp = fam_here ? *fam_here : fam;
	const bool no_draws = loo_without_draws(fam.name);
	if (lh.ok)
	{
		Eigen::VectorXd ell3;
		if (fam_gp.loglik_d3) ell3 = fam_gp.loglik_d3(ym, res.mu, eta_full_gp);
		latent_beta_moments(lh, fam_gp.loglik_d3 ? &ell3 : nullptr, Xm, lay, n, p, gpr.vcov_beta, gpr.sla_delta,
		                    no_draws ? &gpr.eta_var : nullptr, nullptr, no_draws ? &gpr.u_delta : nullptr);
	}
	else
	{
		// The target rejected the point (or there is no prior): no moments,
		// and grid_point_valid discards it.
		gpr.vcov_beta = Eigen::MatrixXd::Constant(p, p, std::numeric_limits<double>::quiet_NaN());
		gpr.sla_delta = Eigen::VectorXd::Zero(p);
	}

	// ── WAIC and LOO without draws: η̂ with the offset, Var(η_i), the sites ──
	if (no_draws)
	{
		if (lh.ok && lh.w.size() == n && gpr.eta_var.size() == n && res.eta.size() == n)
		{
			// res.eta: Xβ̂ + Zû and the offset (the η of ℓ''' above).
			gpr.eta_mean = res.eta;
			gpr.site_w = lh.w;
		}
		else
		{
			gpr.eta_var = Eigen::VectorXd();
		}
		return gpr;
	}

	// ── Weights and working response for the conditional-u draws of WAIC ──
	//
	// compute_grid_waic samples u | β, θ, y ≈ N(M_k⁻¹ Z'W_k (z_k − Xβ), M_k⁻¹),
	// M_k = Z'W_k Z + D_k⁻¹, the Gaussian linearisation at this grid point's
	// mode, capturing the β ↔ u ridge cancellation that fixed-BLUP WAIC
	// misses. `working_weights` / `working_response` are the IRLS weights
	// (what solve_pirls iterates with: d²/v, or the family's custom_weights —
	// Student t: the EM weight (ν+1)/(νσ²+r²); beta: the Fisher information
	// φ²m²[ψ′(μφ) + ψ′((1−μ)φ)]) and z = η̂ + (y − μ̂)/μ'(η̂) (beta:
	// η̂ + (∂ℓ/∂η)/w), always non-negative weights. Where the Hessian of the
	// target used other weights (the observed information of the negative
	// binomial, the beta family and the Student t), they are given in
	// `hessian_weights`, with the pseudo-response
	//
	//   z_L,i = η̂_i + w_i (z_i − η̂_i) / w_L,i,
	//
	// so that M_L⁻¹ Z'W_L (z_L − Xβ̂) = û at the mode (the score equation
	// Z'W(z − η̂) = D⁻¹û), and dû/dβ = −M_L⁻¹Z'W_L X, the derivative of the
	// conditional mode: the u block of the same Hessian. compute_grid_waic
	// uses them, the working weights if M_L is not positive definite.
	// η̂ = Xβ̂ + Zû WITHOUT the offset, solve_pirls's convention
	// (compute_grid_waic adds the offset back).
	Eigen::VectorXd w_gp(n);
	if (fam.name == "beta")
	{
		// Beta: expected Fisher info weight
		//   w_i = φ² [μ_i(1-μ_i)]² · [ψ'(μ_i φ) + ψ'((1-μ_i) φ)]
		// (Family::beta custom_weights; Ferrari & Cribari-Neto 2004, eq. 5).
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
	gpr.working_weights = w_gp;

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

	if (lh.ok && lh.w.size() == n && lh.w != w_gp)
	{
		// w_L can be zero or negative for single observations (Student t:
		// |r| ≥ σ√ν); w_L z_L stays finite as w_L → 0 (it tends to
		// w (z − η̂) + w_L η̂), so a tiny floor of |w_L| only guards against
		// an exact division by zero.
		gpr.hessian_weights = lh.w;
		gpr.hessian_response = Eigen::VectorXd(n);
		for (intptr_t i = 0; i < n; i++)
		{
			double wl = lh.w[i];
			const double floor = std::max(std::abs(w_gp[i]), 1.0) * 1e-300;
			if (std::abs(wl) < floor) wl = (wl >= 0 ? 1.0 : -1.0) * floor;
			gpr.hessian_response[i] = eta_hat[i] + w_gp[i] * (gpr.working_response[i] - eta_hat[i]) / wl;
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


// The precision M = Z'WZ + D⁻¹ of the random effects given (β, θ, y) at one
// grid point, for the draws of WAIC (compute_grid_waic): one q × q Cholesky
// factor per level for one grouping factor, a sparse Cholesky factor for
// several, in the order of u (no fill-reducing permutation: the Cholesky
// factor is unique, so the draw L'⁻¹ε is the one of the dense factor). No
// J × J matrix. False if M is not positive definite (observed weights).
struct UPrecisionFactor
{
	intptr_t q = 0;
	std::vector<Eigen::LLT<Eigen::MatrixXd>> blocks;
	std::unique_ptr<Eigen::SimplicialLLT<Eigen::SparseMatrix<double>, Eigen::Lower,
	                                     Eigen::NaturalOrdering<int>>> sparse;

	bool factor(const Eigen::VectorXd &w, const std::vector<Eigen::MatrixXd> &D_inv, const GroupLayout &lay,
	            intptr_t n)
	{
		blocks.clear();
		sparse.reset();
		if (lay.G == 1)
		{
			q = lay.q[0];
			const auto &idx = *lay.group_indices[0];
			std::vector<Eigen::MatrixXd> M(lay.J[0], Eigen::MatrixXd::Zero(q, q));
			for (intptr_t i = 0; i < n; i++)
			{
				Eigen::MatrixXd &Mj = M[idx[i]];
				for (intptr_t t1 = 0; t1 < q; t1++)
				{
					const double wz1 = w[i] * lay.Z(0, i, t1);
					for (intptr_t t2 = 0; t2 < q; t2++) Mj(t1, t2) += wz1 * lay.Z(0, i, t2);
				}
			}
			blocks.reserve(M.size());
			for (auto &Mj : M)
			{
				Mj += D_inv[0];
				blocks.emplace_back(Mj);
				if (blocks.back().info() != Eigen::Success) return false;
			}
			return true;
		}
		sparse = std::make_unique<Eigen::SimplicialLLT<Eigen::SparseMatrix<double>, Eigen::Lower,
		                                               Eigen::NaturalOrdering<int>>>();
		sparse->compute(build_full_H_sparse(w, D_inv, lay, n));
		return sparse->info() == Eigen::Success;
	}

	// B ← M⁻¹ B.
	template <class Mat> void solve_in_place(Mat &B) const
	{
		if (sparse)
		{
			B = sparse->solve(B).eval();
			return;
		}
		for (size_t j = 0; j < blocks.size(); j++)
		{
			auto Bj = B.middleRows((intptr_t) j * q, q);
			Bj = blocks[j].solve(Bj).eval();
		}
	}

	// ε ← L'⁻¹ ε.
	void sample_in_place(Eigen::VectorXd &eps) const
	{
		if (sparse)
		{
			sparse->matrixU().solveInPlace(eps);
			return;
		}
		for (size_t j = 0; j < blocks.size(); j++)
		{
			auto e = eps.segment((intptr_t) j * q, q);
			blocks[j].matrixU().solveInPlace(e);
		}
	}
};


// Compute WAIC and LOO for a grid-integrated model.
//
// This function:
//   1. Draws S posterior samples of (β, θ) from the mixture
//   2. Samples the random effects u either:
//        • from their Gaussian closed-form conditional posterior
//          N(E[u|β,θ,y], Cov[u|β,θ,y]) per draw (Gaussian family
//          with lay_cond_u != nullptr) — captures the β↔u ridge
//          cancellation and matches brms's default waic; or
//        • from the Laplace-approximate conditional posterior (non-
//          Gaussian family with lay_cond_u != nullptr AND every grid
//          point has converged working weights/response populated).
//          Uses the PIRLS-linearized quasi-Gaussian at each grid point
//          mode: u | β, θ ≈ N(M_k⁻¹ Z' W_k (z_k − X β), M_k⁻¹) where
//          M_k = Z' W_k Z + D_k⁻¹, W_k the weights of the Hessian of the
//          target at the grid point (the observed information, or the
//          converged IRLS weights where it is not positive definite),
//          and z_k the matching pseudo-response (see GridPointResult).
//          The likelihood is then evaluated on the actual family
//          density (not the quasi-Gaussian), so the approximation is
//          only in the u-sampling distribution.  Same Laplace quality
//          as the overall fit; or
//        • held fixed at the mode BLUPs (fallback when lay_cond_u is
//          null, or non-Gaussian without working weights).
//   3. Evaluates pointwise log-likelihood using dispersion params from θ^(s)
//   4. Calls compute_waic_from_loglik to populate model.waic/p_waic/lppd/se_waic
//
// Parameters:
//   results, w: the per-grid-point β̂/Σ and normalised weights
//   thetas: the points θ_k
//   n_chol: number of Cholesky parameters (needed to find dispersion in θ)
//   linkinv_scalar: scalar inverse link function (identity for Gaussian, exp for log, etc.)
//   disp_from_theta: extracts dispersion params from a θ vector (family-dependent)
//   lay_cond_u: if non-null, enables conditional u-sampling (see (2) above).
//       Must be the GroupLayout used during grid integration.
//   refill: if given, evaluates grid point k again, for the points whose
//       weights and working response were not kept (see GRID_VECTOR_BUDGET).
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
	const std::vector<Eigen::VectorXd> &thetas,
	const Eigen::Map<Matrix<double>> &Xm,
	const Eigen::Map<ColVector<double>> &ym,
	intptr_t n, intptr_t p,
	intptr_t n_chol,
	std::function<double(double)> linkinv_scalar,
	std::function<void(const Eigen::VectorXd &theta, double *disp)> disp_from_theta,
	const Eigen::VectorXd *off_ptr = nullptr,
	const GroupLayout *lay_cond_u = nullptr,
	const std::function<GridPointResult(intptr_t k)> &refill = nullptr)
{
	intptr_t n_grid = (intptr_t)results.size();

	// ── 1. RE offset setup: mode BLUPs (fallback) and conditional-u ─
	//
	// zu_blup is always computed as a robust fallback used when:
	//   • conditional_u is off (non-Gaussian families without the working
	//     weights, or no layout passed), or
	//   • the precision of u cannot be factorised at grid point k.
	//
	// When conditional_u is on, u is drawn from its conditional posterior at
	// the grid point k of the draw:
	//   u | β, θ_k, y  ≈  N(aux_y − aux_X β, M_k⁻¹),   M_k = Z'W_k Z + D_k⁻¹,
	//   aux_y = M_k⁻¹ Z'W_k z_k,   aux_X = M_k⁻¹ Z'W_k X,
	// exact for a Gaussian response (W_k = I/σ²_k, z_k = y − offset); for
	// the other families the Gaussian linearisation at the grid point's
	// mode (W_k, z_k: the weights and pseudo-response of GridPointResult,
	// the Hessian of the target first, the working weights if M_k is not
	// positive definite with them). Per draw: u^(s) = aux_y − aux_X β^(s) +
	// L_k'⁻¹ ε, ε ~ N(0, I_J), M_k = L_k L_k'.
	//
	// M_k is factorised in the form of UPrecisionFactor (no J × J matrix),
	// once per grid point that a draw falls on, one grid point at a time:
	// the draws are made in two passes (the first finds the grid point of
	// each draw and keeps the state of the generator, the second groups the
	// draws by grid point), which gives exactly the draws of one pass.

	std::vector<double> zu_blup = compute_re_offset(model, n);

	bool conditional_u = (lay_cond_u != nullptr);
	bool is_gaussian_path = (model.family == "gaussian");
	// The weights of a grid point may have been dropped to save memory
	// (inla_grid_integrate_pirls with many rows): `refill` evaluates the grid
	// point again (the same values: the evaluation does not depend on what
	// was evaluated before).
	if (conditional_u && !is_gaussian_path && !refill)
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
	const intptr_t J_cond = conditional_u ? lay_cond_u->J_total : 0;
	const bool is_student = (model.family == "student");
	int hessian_used = 0, fisher_used = 0;

	struct CondU
	{
		UPrecisionFactor f;
		Eigen::VectorXd aux_y;
		Eigen::MatrixXd aux_X;
	};
	// D_k⁻¹ from the Cholesky slices of θ_k.
	auto D_inv_at = [&](intptr_t k) {
		const Eigen::VectorXd &theta_k = thetas[k];
		std::vector<Eigen::MatrixXd> D_inv(lay_cond_u->G);
		intptr_t cp = 0;
		for (intptr_t g = 0; g < lay_cond_u->G; g++)
		{
			intptr_t qg = lay_cond_u->q[g];
			D_inv[g] = cholesky_to_precision(unpack_cholesky(theta_k.data() + cp, qg));
			cp += n_chol_params(qg);
		}
		return D_inv;
	};
	// M = Z'WZ + D⁻¹ factorised, aux_y = M⁻¹Z'Wz, aux_X = M⁻¹Z'WX.
	auto try_build = [&](const std::vector<Eigen::MatrixXd> &D_inv, const Eigen::VectorXd &w_k,
	                     const Eigen::VectorXd &z_k, CondU &cu) -> bool
	{
		if (!cu.f.factor(w_k, D_inv, *lay_cond_u, n)) return false;
		Eigen::VectorXd ZtWz = Eigen::VectorXd::Zero(J_cond);
		Eigen::MatrixXd ZtWX = Eigen::MatrixXd::Zero(J_cond, p);
		for (intptr_t i = 0; i < n; i++)
		{
			const double wi = w_k[i], wzi = wi * z_k[i];
			for (intptr_t g = 0; g < lay_cond_u->G; g++)
			{
				const intptr_t qg = lay_cond_u->q[g];
				const intptr_t base = lay_cond_u->offset[g] + (*lay_cond_u->group_indices[g])[i] * qg;
				for (intptr_t t = 0; t < qg; t++)
				{
					const double z1 = lay_cond_u->Z(g, i, t);
					ZtWz[base + t] += z1 * wzi;
					const double wz1 = wi * z1;
					for (intptr_t jj = 0; jj < p; jj++) ZtWX(base + t, jj) += wz1 * Xm(i, jj);
				}
			}
		}
		cu.f.solve_in_place(ZtWz);
		cu.f.solve_in_place(ZtWX);
		cu.aux_y = std::move(ZtWz);
		cu.aux_X = std::move(ZtWX);
		return true;
	};
	auto build_cond_u = [&](intptr_t k, const GridPointResult &rk, CondU &cu) -> bool
	{
		const std::vector<Eigen::MatrixXd> D_inv = D_inv_at(k);
		if (is_gaussian_path)
		{
			const Eigen::VectorXd &theta_k = thetas[k];
			const double inv_s2 = 1.0 / std::exp(2.0 * theta_k[n_chol]);
			Eigen::VectorXd y_eff = ym;
			if (off_ptr) y_eff -= *off_ptr;
			return try_build(D_inv, Eigen::VectorXd::Constant(n, inv_s2), y_eff, cu);
		}
		if (rk.hessian_weights.size() == n && rk.hessian_response.size() == n
		    && try_build(D_inv, rk.hessian_weights, rk.hessian_response, cu))
		{
			hessian_used++;
			return true;
		}
		if (rk.working_weights.size() == n && rk.working_response.size() == n
		    && try_build(D_inv, rk.working_weights, rk.working_response, cu))
		{
			fisher_used++;
			return true;
		}
		return false;
	};

	// ── 2. Build cumulative weight distribution for grid sampling ────

	std::vector<double> cdf(n_grid);
	cdf[0] = w[0];
	for (intptr_t k = 1; k < n_grid; k++)
		cdf[k] = cdf[k - 1] + w[k];

	// ── 3. First pass: the grid point of each draw ───────────────────
	//
	// Per draw: one uniform for the grid point, p normals for β, and, when u
	// is drawn, J normals for u (taken whether or not u can be drawn at that
	// grid point, so that the draws do not depend on it).

	std::vector<double> loglik_matrix(n * WAIC_S);
	std::mt19937 rng(WAIC_SEED);
	std::uniform_real_distribution<double> unif(0.0, 1.0);
	std::normal_distribution<double> std_normal(0.0, 1.0);

	struct DrawState { std::mt19937 rng; std::normal_distribution<double> normal; };
	std::vector<DrawState> state;
	state.reserve(WAIC_S);
	std::vector<intptr_t> draw_k(WAIC_S);
	for (int s = 0; s < WAIC_S; s++)
	{
		state.push_back(DrawState{rng, std_normal});
		double uu = unif(rng);
		intptr_t k = (intptr_t)(std::lower_bound(cdf.begin(), cdf.end(), uu) - cdf.begin());
		k = std::min(k, n_grid - 1);
		draw_k[s] = k;
		for (intptr_t j = 0; j < p; j++) std_normal(rng);
		if (conditional_u)
			for (intptr_t j = 0; j < J_cond; j++) std_normal(rng);
	}

	// ── 4. Second pass: the draws, grouped by grid point ─────────────

	std::vector<std::vector<int>> draws_at(n_grid);
	for (int s = 0; s < WAIC_S; s++) draws_at[draw_k[s]].push_back(s);

	// Scratch buffer for conditional-u per-draw offset.
	std::vector<double> zu_draw(conditional_u ? (size_t)n : 0);

	for (intptr_t k = 0; k < n_grid; k++)
	{
		if (draws_at[k].empty()) continue;

		// Cholesky factor of Σ_β(θ_k) for correlated β draws. For invalid
		// grid points (vcov_beta zeroed by sanitise_grid_points) it fails and
		// the draw is β̂_k + δ_k (such points have w[k] = 0 and are not drawn
		// in practice; the guard makes this explicit).
		Eigen::LLT<Eigen::MatrixXd> chol_vcov(results[k].vcov_beta);
		const bool chol_ok = (chol_vcov.info() == Eigen::Success);

		CondU cu;
		bool have_u = false;
		if (conditional_u)
		{
			if (is_gaussian_path || results[k].working_weights.size() == n || !refill)
				have_u = build_cond_u(k, results[k], cu);
			else
				have_u = build_cond_u(k, refill(k), cu);
		}

		// Dispersion parameters from θ_k.
		const Eigen::VectorXd &theta_k = thetas[k];
		double disp[2] = {0.0, 0.0};
		disp_from_theta(theta_k, disp);

		for (int s : draws_at[k])
		{
			std::mt19937 g_rng = state[s].rng;
			std::normal_distribution<double> g_normal = state[s].normal;
			unif(g_rng);   // the uniform that chose k

			// Draw β^(s) ~ N(β̂_k + δ_k, Σ_β(θ_k)).  Centring on the SLA-
			// corrected mean β̂_k + δ_k (rather than the bare conditional
			// mode β̂_k) gives a closer Gaussian to the true skewed posterior
			// for non-Gaussian families.  For Gaussian families δ_k ≡ 0.
			Eigen::VectorXd z_beta(p);
			for (intptr_t j = 0; j < p; j++)
				z_beta[j] = g_normal(g_rng);

			Eigen::VectorXd beta_s = results[k].beta + results[k].sla_delta;
			if (chol_ok)
				beta_s += chol_vcov.matrixL() * z_beta;

			// Pick the RE-offset vector for this draw.
			const double *zu_ptr;
			if (have_u)
			{
				// u^(s) = aux_y − aux_X β^(s) + L_k'⁻¹ ε.
				Eigen::VectorXd u_sample = cu.aux_y - cu.aux_X * beta_s;
				Eigen::VectorXd eps(J_cond);
				for (intptr_t j = 0; j < J_cond; j++)
					eps[j] = g_normal(g_rng);
				cu.f.sample_in_place(eps);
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
				loglik_matrix[i * WAIC_S + s] = pointwise_loglik_at(ym[i], eta_i, mu_i, model.family, disp);
			}
		}
	}

	if (is_student && conditional_u)
	{
		static const bool diag_student_waic = []() {
			const char *e = std::getenv("PHON_DIAG_STUDENT_WAIC");
			return e && e[0] && e[0] != '0';
		}();
		if (diag_student_waic)
		{
			std::fprintf(stderr,
				"[student WAIC] u-Laplace per grid point drawn: hessian=%d  fisher_fallback=%d  (n_grid=%ld)\n",
				hessian_used, fisher_used, (long)n_grid);
		}
	}

	// ── 5. Compute WAIC ─────────────────────────────────────────────

	compute_waic_from_loglik(model, loglik_matrix, n, WAIC_S);

	// ── 6. Compute PSIS-LOO ─────────────────────────────────────────

	compute_loo_from_loglik(model, loglik_matrix, n, WAIC_S);
}


// =====================================================================
// WAIC and LOO without draws (Gaussian, binomial, Poisson and negative
// binomial mixed models)
// =====================================================================
//
// At each point θ_k of the rule the normal approximation of (β, u) gives
// η_i ~ N(m_i, v_i) (GridPointResult::eta_mean, eta_var), and observation i
// enters it as a Gaussian site of precision w_i (the observed information at
// the mode, GridPointResult::site_w). Removing the site gives the cavity
//
//   1/v₋ = 1/v − w,   m₋ = m − v₋ ℓ'(m),
//
// the normal approximation of η_i given the other observations, and
//
//   p(y_i | y₋ᵢ, θ_k) = ∫ N(η; m₋, v₋) p(y_i | η) dη,
//
// whose integrand, normalised, is the posterior of η_i (the tilted
// distribution): the moments of p(y_i | η) and log p(y_i | η) that WAIC
// needs come from it. The integrals are Gauss–Hermite sums centred on
// N(m, v), which is close to the tilted distribution, so that the ratio
// integrated is nearly constant (an adaptive rule). Over the points:
//
//   lppd_i = log Σ_k w_k E_k[p(y_i | η)],
//   p_WAIC,i = Σ_k w_k E_k[ℓ²] − (Σ_k w_k E_k[ℓ])²   (the variance over the mixture),
//   elpd_loo,i = −log Σ_k w_k / p(y_i | y₋ᵢ, θ_k),
//
// the last one the posterior of θ reweighted to leave observation i out.
// This is Laplace-LOO (Vehtari, Mononen, Tolvanen, Sivula & Winther 2016,
// "Bayesian leave-one-out cross-validation approximations for Gaussian
// latent variable models", JMLR 17(103), sec. 3.3 and 4), close to INLA's
// CPO (Rue, Martino & Chopin 2009, sec. 6.3); exact given θ_k for a Gaussian
// response, where every integral has a closed form. No draws: no Monte Carlo
// error, no seed, no n × S matrix (audit A6-F5, design D7).
//
// With one grouping factor (binomial, Poisson, negative binomial), the
// points that carry 99.9 % of the weight take for each row the values of
// GroupPass instead: the random effects of the row's level integrated over by
// an adaptive Gauss–Hermite rule (the cavity linearises the other rows of the
// level at the mode of the whole data, which is wrong by up to 2 in LOO-IC
// with 3 or 4 rows per level, and by 0.65 per 2,000 rows with 20), β over the
// rule of degree 5 with the correction ψ, and θ weighted by w_k e^{c_k}, the
// posterior of θ corrected as the log marginal likelihood is (see GroupPass;
// the summaries of the fit keep w_k). The Gaussian family keeps the cavity,
// which is exact there. Models with several random terms, or with one of
// SAMPLED_NODES_FROM effects or more, have their values from the draws of
// TermPass, and come here only where these could not be made.
//
// If a row is sensitive to β, the values of every row come from weighted
// draws of (β, θ) instead, still with the random effects integrated over (see
// "Sensitive rows" in compute_grid_loo_without_draws).
//
// Without draws, what can make the value wrong is reported per observation
// (Model::loo_flagged): the rule in β is too coarse for the row (its log density
// without the row varies by more than LOO_SPREAD_MAX over the points in β),
// the row is more than LOO_DIST_MAX standard deviations from its cavity
// where the group values could not be used, or leaving it out leaves the
// points of θ an effective number below LOO_ESS_MIN times theirs (its
// posterior of θ beyond the points of the rule). Set on the cases of the B25
// hand-over: on 13 data sets without outliers, one row in all is flagged (its
// error −0.4); in a level of counts 40, 19 and 2 the three rows hold −7.3 of
// the −7.3 left in LOO-IC, and are flagged.
//
// Gaussian response (2027-01-01): the last case is that of an outlier, without
// which the posterior of the residual SD lies beyond the points of the rule.
// Reweighted, its value was too high, LOO-IC too low by 4 to 8 for an outlier of
// 10 residual SDs in 30 to 300 rows, by 44 for one of 20, and the limit of
// LOO_ESS_MIN missed most of these rows. They are now integrated again without
// the row (LooRowOut, "Rows left out" below), and LOO-IC is that of fits without
// each row: errors within 0.03 with two hyperparameters, and of 0.1 to 0.3, the
// Monte Carlo error of the rule, with more (test_loo_outliers.phon). Only the
// rows beyond the time allowed (LOO_AGAIN_NANOSECONDS), or whose integral
// failed, are flagged.
//
// The same holds for the other families with a dispersion parameter (negative
// binomial, beta, Student-t; 2027-01-02), with and without random effects,
// and in GAMs. Against references by quadrature and importance sampling
// (gen_reference_loo_dispersion.py), for an outlier with a tail probability of
// 1e-10 LOO-IC was off by up to 7, and by up to 29 for a gross error (a count
// of 500, a proportion of 0.001, 100 SDs), often without a flag; with the rows
// integrated again, by up to 1.6 (3.4 in one Student-t model with 40 rows and
// ν at its bound), from the other rows: the normal approximation of the
// coefficients. The effective number alone does not find these rows in a
// negative binomial model: the posterior of log θ is wider without the outlier,
// so that the effective number can be above 1. The rows that give much weight to
// the edge of the rule (LOO_EDGE_LOG) and, with draws, those with a high
// Pareto k are also taken.

static constexpr int LOO_GH_NODES = 11;
static constexpr double LOO_DIST_MAX = 3.0;
// The spread of the log density of a row over the points in β from which the
// values come from draws, and, where these cannot be used, that from which the
// row is flagged (errors of 0.05 to 0.2 per row).
static constexpr double LOO_SPREAD_DRAWS = 0.5;
static constexpr double LOO_SPREAD_MAX = 2.0;
// The points of the rule at which GroupPass runs (see compute_grid_loo_without_draws).
static constexpr double LOO_CENTRE_SPACING = 1.0;
static constexpr intptr_t LOO_CENTRES_MAX = 8;
static constexpr intptr_t LOO_CENTRES_MAX_1D = 14;
static constexpr intptr_t LOO_CENTRES_MAX_ND = 40;
static constexpr double LOO_CENTRES_WORK = 4e7;
// The points where c_k is computed with one or two hyperparameters.
static constexpr intptr_t LOO_C_POINTS_MAX = 30;
static constexpr double LOO_ESS_MIN = 0.25;
// The effective number below which the posterior is integrated again without
// the row (LooRowOut): with the lattice, where this has no
// noise, and with sampled points, where it has (0.01 to 0.05 per row, as much
// as the error of reweighting above this limit). A row below
// LOO_ESS_FLAG that could not be integrated again is flagged.
static constexpr double LOO_ESS_AGAIN_LATTICE = 0.9;
static constexpr double LOO_ESS_AGAIN_SAMPLED = 0.5;
static constexpr double LOO_ESS_FLAG = 0.5;
// With the lattice, also a row that leaves more than 3 % of the posterior
// without it to the points at the edge of the lattice (its log): with several
// outliers that widen the posterior of the residual SD, the effective number
// alone left -0.2 in LOO-IC.
static constexpr double LOO_EDGE_LOG = -3.5;
// And a row without a cavity at points that carry more than this share of the weight (beta and Student-t families).
static constexpr double LOO_NONE_MAX = 0.01;
// The number of points of the sampling rule for these integrals, from the cost
// of the target (HyperRuleEval::cost).
static intptr_t loo_again_points(double cost) { return cost > 1e5 ? 1024 : 4096; }

// Probabilists' Gauss–Hermite rule with m nodes (Golub & Welsch 1969): nodes
// and logs of the weights, for ∫ f(x) φ(x) dx.
static void gauss_hermite_prob(int m, std::vector<double> &x, std::vector<double> &log_w)
{
	Eigen::MatrixXd Jm = Eigen::MatrixXd::Zero(m, m);
	for (int k = 1; k < m; k++) Jm(k, k - 1) = Jm(k - 1, k) = std::sqrt((double) k);
	Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Jm);
	x.resize((size_t) m);
	log_w.resize((size_t) m);
	for (int k = 0; k < m; k++)
	{
		// Symmetric by construction: average with the mirror node.
		x[(size_t) k] = 0.5 * (es.eigenvalues()[k] - es.eigenvalues()[m - 1 - k]);
		const double a = es.eigenvectors()(0, k), b = es.eigenvectors()(0, m - 1 - k);
		log_w[(size_t) k] = std::log(0.5 * (a * a + b * b));
	}
}

static inline double log_add_exp(double a, double b)
{
	if (a == -std::numeric_limits<double>::infinity()) return b;
	if (b == -std::numeric_limits<double>::infinity()) return a;
	return std::max(a, b) + std::log1p(std::exp(-std::abs(a - b)));
}

// log p(y | η) and ∂/∂η of the families of loo_without_draws but the
// Gaussian (dispersion: θ of the negative binomial).
struct EtaLoglik
{
	int kind = 0;   // 1 binomial, 2 Poisson, 3 negative binomial, 4 beta, 5 Student t
	double theta = 0;            // θ of the negative binomial, φ of the beta family
	double sigma = 1, nu = 1, t_const = 0;   // Student t

	explicit EtaLoglik(const String &family, double disp)
	{
		kind = family == "binomial" ? 1 : family == "poisson" ? 2 : family == "beta" ? 4 : family == "student" ? 5 : 3;
		theta = disp;
	}
	// The dispersion from θ of a point: log θ (negative binomial), log φ
	// (beta), log σ and log ν (Student t) at n_chol.
	static EtaLoglik at(const String &family, const Eigen::VectorXd &th, intptr_t n_chol)
	{
		EtaLoglik out(family, 0.0);
		if (out.kind == 3 || out.kind == 4) out.theta = std::exp(th[n_chol]);
		if (out.kind == 5)
		{
			out.sigma = std::exp(th[n_chol]);
			out.nu = std::clamp(std::exp(th[n_chol + 1]), NU_MIN, NU_MAX);
			out.t_const = log_gamma(0.5 * (out.nu + 1.0)) - log_gamma(0.5 * out.nu)
			              - 0.5 * std::log(out.nu * M_PI * out.sigma * out.sigma);
		}
		return out;
	}
	double operator()(double y, double eta, double lgy) const
	{
		if (kind == 1) return y * eta - (eta > 0 ? eta + std::log1p(std::exp(-eta)) : std::log1p(std::exp(eta)));
		if (kind == 4) return detail::beta_logpdf(y, 1.0 / (1.0 + std::exp(-eta)), theta);
		if (kind == 5)
		{
			const double r = y - eta;
			return t_const - 0.5 * (nu + 1.0) * std::log1p(r * r / (nu * sigma * sigma));
		}
		eta = std::clamp(eta, -700.0, 700.0);
		if (kind == 2) return y * eta - std::exp(eta) - lgy;
		return detail::negbin_logpdf(y, std::max(std::exp(eta), 1e-300), theta);
	}
	double score(double y, double eta) const
	{
		if (kind == 1) return y - 1.0 / (1.0 + std::exp(-eta));
		if (kind == 4)
		{
			// φ μ(1 − μ) [logit y − (ψ(μφ) − ψ((1 − μ)φ))] (Ferrari & Cribari-Neto 2004), with y as
			// given, as in the likelihood (family.hpp): it was clamped to [1e-10, 1 − 1e-10] here only,
			// and the cavity of an observation closer to a bound was wrong (external audit of
			// 2026-12-26, finding 03).
			const double mu = std::clamp(1.0 / (1.0 + std::exp(-eta)), 1e-10, 1.0 - 1e-10);
			return theta * mu * (1.0 - mu)
			       * (std::log(y) - std::log1p(-y) - (boost::math::digamma(mu * theta) - boost::math::digamma((1.0 - mu) * theta)));
		}
		if (kind == 5)
		{
			const double r = y - eta;
			return (nu + 1.0) * r / (nu * sigma * sigma + r * r);
		}
		const double mu = std::exp(std::clamp(eta, -700.0, 700.0));
		if (kind == 2) return y - mu;
		return theta * (y - mu) / (mu + theta);
	}
	// ℓ, ∂ℓ/∂η and −∂²ℓ/∂η² at once.
	void all(double y, double eta, double lgy, double &l, double &sc, double &info) const
	{
		if (kind == 1)
		{
			const double e = std::exp(-std::abs(eta)), lp = std::log1p(e), d = 1.0 + e;
			l = y * eta - (eta > 0 ? eta + lp : lp);
			sc = y - (eta >= 0 ? 1.0 / d : e / d);
			info = e / (d * d);
			return;
		}
		eta = std::clamp(eta, -700.0, 700.0);
		const double mu = std::exp(eta);
		if (kind == 2)
		{
			l = y * eta - mu - lgy;
			sc = y - mu;
			info = mu;
			return;
		}
		l = detail::negbin_logpdf(y, std::max(mu, 1e-300), theta);
		sc = theta * (y - mu) / (mu + theta);
		info = theta * mu * (y + theta) / ((mu + theta) * (mu + theta));
	}
	// −∂²/∂η² (the observed information; positive for these families).
	double info(double y, double eta) const
	{
		if (kind == 1)
		{
			const double e = std::exp(-std::abs(eta));
			return e / ((1.0 + e) * (1.0 + e));
		}
		const double mu = std::exp(std::clamp(eta, -700.0, 700.0));
		if (kind == 2) return mu;
		return theta * mu * (y + theta) / ((mu + theta) * (mu + theta));
	}
};

// =====================================================================
// The Laplace error of the log marginal likelihood (binomial, Poisson and
// negative binomial mixed models with one grouping factor)
// =====================================================================
//
// The target at a point θ_k is p̃(y, θ_k), the Laplace approximation of
// ∫ p(y, β, u, θ_k) d(β, u) at the joint mode (β̂, û). With one grouping
// factor the random effects of the groups are independent given β, so that
//
//   p(y, θ) = p(θ) ∫ p(β) Π_g L_g(β) dβ,   L_g(β) = ∫ p(y_g | β, u) N(u; 0, D) du,
//
// and, with x ~ N(0, S⁻¹) the normal approximation of β − β̂ given θ
// (vcov_beta),
//
//   p(y, θ) / p̃(y, θ) = E_x[exp ψ(x)],
//   ψ(x) = log p(β̂ + x) + Σ_g log L_g(β̂ + x) − log p(β̂) − Σ_g log L̃_g(β̂) + ½ x'Sx,
//
// L̃_g the Laplace approximation of L_g at the conditional mode, which is what
// p̃ holds. ψ ≡ 0 where the integrands are Gaussian. log L_g(β) comes from an
// adaptive Gauss–Hermite rule at the conditional mode of u_g given β (the
// product rule in q dimensions, scaled by the Cholesky factor of the
// observed information: lme4's nAGQ for q = 1, Bates, Mächler, Bolker &
// Walker 2015, sec. 5.6; Pinheiro & Bates 1995), and E_x from the fully
// symmetric rule of degree 5 for the standard normal in p dimensions
// (2p² + 1 points at 0, ±√3 e_i, ±√3 e_i ± √3 e_j; Stroud 1971, rule
// E_n^{r²} 5-2; for p = 2 the 3 × 3 Gauss–Hermite product). Deterministic, of
// the order of (2p² + 1) × (Newton iterations + nodes) evaluations of the
// likelihood per point. log p(y) gains log Σ_k w_k exp c_k, c_k = log E_x[e^ψ]
// at θ_k; nothing else changes. Checked against quadrature over (β, u, θ):
// errors of −0.03 to −0.52 become ±0.006 (audit A6, B25 hand-over).

// With SAMPLED_NODES_FROM effects or more, a product rule has too few nodes per
// effect, or too many in all: 3 per effect until 2027-01-01 (81 with 4 effects,
// 19,683 with 9), at 0 and ±1.73. That is not far enough for the integrals
// without one row: on a binary and a Poisson model with 4 and 5 effects per
// subject (30 rows per subject), LOO-IC was 4 to 5 too low against Stan, and
// 0.5 too low or right with 5 nodes per effect, for 2 to 6 times the time. The
// nodes are now drawn from a multivariate t with NODE_DF degrees of freedom:
//
// - where a value is wanted at a point (the corrections c_k), SAMPLED_NODES of
//   them, always the same, transformed so that they integrate polynomials of
//   degree 3 exactly (calibrate): they come in pairs ±x, and their weighted
//   covariance is I;
// - for the weighted draws of the posterior (GroupPass::sample,
//   TermPass::sample), DRAW_NODES of them, new ones for each level of each
//   draw. The estimates of the integrals are then unbiased, and a weight that
//   is the product of independent unbiased estimates leaves the weighted sums
//   right whatever the number of nodes (importance sampling with an estimated
//   likelihood): few nodes only make the weights vary more. So do the ratios
//   of the integral without a row to the whole one, which come from the same
//   nodes, and the whole one cancels out in the product. On the two models, LOO-IC
//   is then within 0.4 of Stan and the same within 0.1 with 32 to 256 nodes.
static constexpr intptr_t SAMPLED_NODES_FROM = 4;
static constexpr intptr_t SAMPLED_NODES = 256, DRAW_NODES = 64;
static constexpr int NODE_DF = 8;
static constexpr std::uint32_t NODE_SEED = 20270101u;

// `count` nodes (an even number) for ∫ f(x) φ(x) dx in q dimensions, one per
// column of U, and the logs of their weights.
static void sampled_nodes(intptr_t q, intptr_t count, bool calibrate, std::uint32_t seed, Eigen::MatrixXd &U,
                          std::vector<double> &lgw)
{
	NormalStream normal(seed);
	const double d = (double) q, nu = (double) NODE_DF;
	// log φ(0) − log t_ν(0) − log count.
	const double base = -0.5 * d * std::log(2.0 * M_PI) - log_gamma(0.5 * (nu + d)) + log_gamma(0.5 * nu)
	                    + 0.5 * d * std::log(nu * M_PI) - std::log((double) count);
	U.resize(q, count);
	lgw.assign((size_t) count, 0.0);
	for (intptr_t c = 0; c + 1 < count; c += 2)
	{
		for (intptr_t t = 0; t < q; t++) U(t, c) = normal();
		double chi2 = 0.0;
		for (int k = 0; k < NODE_DF; k++) { const double e = normal(); chi2 += e * e; }
		U.col(c) *= std::sqrt(nu / chi2);
		U.col(c + 1) = -U.col(c);
	}
	auto weigh = [&]() {
		for (intptr_t c = 0; c < count; c++)
		{
			const double r2 = U.col(c).squaredNorm();
			lgw[(size_t) c] = base - 0.5 * r2 + 0.5 * (nu + d) * std::log1p(r2 / nu);
		}
	};
	weigh();
	// The weights follow the nodes, so that a few rounds are needed.
	for (int it = 0; calibrate && it < 10; it++)
	{
		double sum = 0.0;
		Eigen::MatrixXd S = Eigen::MatrixXd::Zero(q, q);
		for (intptr_t c = 0; c < count; c++)
		{
			const double w = std::exp(lgw[(size_t) c]);
			sum += w;
			S.noalias() += w * U.col(c) * U.col(c).transpose();
		}
		for (double &v : lgw) v -= std::log(sum);
		const Eigen::LLT<Eigen::MatrixXd> llt(S / sum);
		if (it == 9 || llt.info() != Eigen::Success) break;
		U = Eigen::MatrixXd(llt.matrixL().solve(U));
		weigh();
	}
}

// The nodes of the product rule with 3 nodes per dimension (0 and ±√3) that have
// at most two coordinates other than 0, 2q² + 1 of them instead of 3^q, their
// weights made to sum to 1 and the nodes moved outwards so that the covariance
// is I: exact for polynomials of degree 3, with positive weights. For the search
// of the mode of TermPass, which needs a rule that is the same in all
// directions: its derivatives are those of the exact integral, and with sampled
// nodes the search failed at one point in ten.
static void symmetric_nodes(intptr_t q, Eigen::MatrixXd &U, std::vector<double> &lgw)
{
	const intptr_t count = 2 * q * q + 1;
	U = Eigen::MatrixXd::Zero(q, count);
	lgw.assign((size_t) count, 0.0);
	intptr_t c = 1;
	for (intptr_t s = 0; s < q; s++)
		for (double x : {-1.0, 1.0})
		{
			U(s, c) = x;
			lgw[(size_t) c++] = -std::log(4.0);
			for (intptr_t t = s + 1; t < q; t++)
				for (double y : {-1.0, 1.0})
				{
					U(s, c) = x;
					U(t, c) = y;
					lgw[(size_t) c++] = -std::log(16.0);
				}
		}
	double sum = 0.0, square = 0.0;
	for (intptr_t k = 0; k < count; k++)
	{
		sum += std::exp(lgw[(size_t) k]);
		square += std::exp(lgw[(size_t) k]) * U(0, k) * U(0, k);
	}
	for (double &v : lgw) v -= std::log(sum);
	U *= std::sqrt(sum / square);
}

// Nodes per dimension of the rule over the random effects of a level of a
// term among several (TermPass), below SAMPLED_NODES_FROM effects.
static int term_gh_nodes(intptr_t q)
{
	return q <= 2 ? 7 : 5;
}

// Nodes per dimension of the rule over a group's random effects, for a model
// with one grouping factor (GroupIntegrator): 15 for a single effect.
//
// With one effect there were 7 until 2026-12-28. For binary responses whose
// speakers differ much, the integrand is far from the normal density that
// the rule is centred and scaled on: a speaker with the same response in
// every row leaves it flat on one side of the mode and cut on the other. On
// 160 speakers with 2 rows each and a posterior mean of 5 for their SD on the
// logit scale (external audit of 2026-12-28), the posterior mean of the
// coefficient of a group of speakers was 0.53 posterior SD too low and its
// SD 17 % too small against quadrature over (β, u, θ), which Stan confirms.
// On that model and six others with 2 to 4 rows per speaker, the errors are
// at most 0.04 SD and 1.4 % with 15 nodes (0.04 and 0.9 % with 21; 0.04 and
// 2.3 % with 31 and 41, the value that the other steps leave). Nor do more
// rows help when the speakers differ that much: with an SD of 5 and 160
// speakers per group, 7 nodes are 0.37 SD and 13 % off with 2 rows per
// speaker, 0.27 and 9 % with 6, 0.12 and 5 % with 16, and 15 nodes at most
// 0.04 and 3 % from 2 to 16 rows, so that the levels of every size have the
// same rule (the rule for levels of more than GROUP_LARGE rows is kept apart
// in the code, with the same nodes). Counts are not concerned: five Poisson
// models with 2 to 10 rows per speaker are within 0.01 SD and 1 % with 7
// nodes as with 15. A fit takes 1.25 to 1.33 times as long with 2 to 8 rows
// per speaker (2,000 speakers with 3 rows: 0.9 s to 1.1 s), 1.07 to 1.09
// times with 20 to 200. The weights of gauss_hermite_prob lose their last
// digits as the rule grows, the smallest ones first (relative errors of 4e-12
// with 15 nodes, 9e-10 with 21, 1e-5 with 31, 5 % with 41; beyond, the
// smallest weights are wrong by orders of magnitude and so are the results):
// a rule of more than about 30 nodes needs another way to compute them.
// With two or three effects the rule is as before: not measured. From
// SAMPLED_NODES_FROM effects on, the nodes are sampled (see above).
static constexpr intptr_t GROUP_LARGE = 10;
static int group_gh_nodes(intptr_t q, bool large)
{
	(void) large;
	return q == 1 ? 15 : q == 2 ? 7 : 5;
}

// The nodes of a level in all, for a draw: what its cost is estimated from.
static double group_draw_nodes(intptr_t q)
{
	return q >= SAMPLED_NODES_FROM ? (double) DRAW_NODES : std::pow((double) group_gh_nodes(q, false), (double) q);
}

// The integral over the random effects u of one level of a single grouping
// factor at a point θ (D⁻¹ its precision) and given the fixed part η₀ of the
// linear predictor (offset included):
//
//   log ∫ exp h(u) du,   h(u) = Σ_{i ∈ rows} ℓ_i(η₀_i + z_i'u) − ½ u'D⁻¹u,
//
// by an adaptive rule (Gauss–Hermite, or sampled nodes) at the mode û of h, scaled by
// the Cholesky factor of M = −∇²h(û); with `laplace_only`, the Laplace value
// h(û) + (q/2) log 2π − ½ log|M| alone. The common −½ log|2πD| is left out.
struct GroupIntegrator
{
	const GroupLayout &lay;
	const Eigen::Map<ColVector<double>> &ym;
	Eigen::MatrixXd D_inv;
	EtaLoglik lik;
	std::vector<double> lgy;
	intptr_t q = 1;
	// The product rules (small and large levels): nodes, one per column, and
	// the logs of their weights.
	struct Rule { intptr_t n_nodes = 1; Eigen::MatrixXd U; std::vector<double> lgw; } rules[2];
	bool sampled = false;   // from SAMPLED_NODES_FROM effects on

	// rule_x, rule_log_w: the nodes and log weights of the rule in one
	// dimension, for levels of every size (null: those of group_gh_nodes).
	// log_y_factorial: log y! of every row, when the caller has it (Poisson).
	GroupIntegrator(const GroupLayout &lay_, const Eigen::Map<ColVector<double>> &ym_, intptr_t n,
	                const Eigen::VectorXd &theta, const String &family, intptr_t n_chol,
	                const std::vector<double> *rule_x = nullptr, const std::vector<double> *rule_log_w = nullptr,
	                const std::vector<double> *log_y_factorial = nullptr)
		: lay(lay_), ym(ym_), lik(EtaLoglik::at(family, theta, n_chol))
	{
		q = lay.q[0];
		D_inv = cholesky_to_precision(unpack_cholesky(theta.data(), q));
		if (log_y_factorial && (intptr_t) log_y_factorial->size() == n) lgy = *log_y_factorial;
		else
		{
			lgy.assign((size_t) n, 0.0);
			if (family == "poisson")
				for (intptr_t i = 0; i < n; i++) lgy[(size_t) i] = log_gamma(ym[i] + 1.0);
		}
		for (int large = 0; large < 2; large++)
		{
			Rule &ru = rules[large];
			std::vector<double> gx1, glw1;
			if (rule_x && rule_log_w)
			{
				gx1 = *rule_x;
				glw1 = *rule_log_w;
			}
			else if (q >= SAMPLED_NODES_FROM)
			{
				if (large > 0) { ru = rules[0]; continue; }
				ru.n_nodes = SAMPLED_NODES;
				sampled_nodes(q, SAMPLED_NODES, true, NODE_SEED, ru.U, ru.lgw);
				sampled = true;
				continue;
			}
			else gauss_hermite_prob(group_gh_nodes(q, large), gx1, glw1);
			const int m1 = (int) gx1.size();
			ru.n_nodes = 1;
			for (intptr_t t = 0; t < q; t++) ru.n_nodes *= m1;
			ru.U.resize(q, ru.n_nodes);
			ru.lgw.assign((size_t) ru.n_nodes, 0.0);
			for (intptr_t c = 0; c < ru.n_nodes; c++)
			{
				intptr_t rest = c;
				for (intptr_t t = 0; t < q; t++)
				{
					const int j = (int) (rest % m1);
					rest /= m1;
					ru.U(t, c) = gx1[(size_t) j];
					ru.lgw[(size_t) c] += glw1[(size_t) j];
				}
			}
		}
	}

	// The log integral (NaN if the mode cannot be found). `skip`: a row left
	// out (−1: none). `u` starts the Newton iterations.
	//
	// With `loo`, also log ∫ exp(h − ℓ_j) for each row j of `rows` (in their
	// order), from the same nodes: importance sampling from the posterior of
	// u given all the rows, accurate when one row moves it little (see
	// GroupPass). With `mode`, û.
	// With `loo`, `moments` holds for each row 3 values: E[p(y_j | u)] (or,
	// below e^-700, its logarithm, a negative number), E[ℓ_j] and E[ℓ_j²]
	// under the posterior of u given all the rows.
	//
	// `draw`: for the weighted draws of the posterior, the number of the draw,
	// from 1, so that a level has nodes of its own in each draw where the nodes
	// are sampled (0: those of the rule).
	double log_integral(const std::vector<intptr_t> &rows, intptr_t skip, const Eigen::VectorXd &eta0,
	                    Eigen::VectorXd u, bool laplace_only, Eigen::MatrixXd *du_dbeta = nullptr,
	                    const Eigen::Map<Matrix<double>> *Xm = nullptr, std::vector<double> *loo = nullptr,
	                    Eigen::VectorXd *mode = nullptr, std::vector<double> *moments = nullptr, intptr_t draw = 0) const
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		Eigen::VectorXd grad(q), step(q), un(q);
		Eigen::MatrixXd M(q, q);
		auto eta_at = [&](intptr_t i, const Eigen::VectorXd &uu) {
			double e = eta0[i];
			for (intptr_t t = 0; t < q; t++) e += lay.Z(0, i, t) * uu[t];
			return e;
		};
		auto h_at = [&](const Eigen::VectorXd &uu) {
			double v = -0.5 * uu.dot(D_inv * uu);
			for (intptr_t i : rows)
				if (i != skip) v += lik(ym[i], eta_at(i, uu), lgy[(size_t) i]);
			return v;
		};
		if (du_dbeta && !Xm) return nan;
		// h, its gradient and M = −∇²h at uu, in one pass over the rows.
		auto eval = [&](const Eigen::VectorXd &uu) {
			double v = -0.5 * uu.dot(D_inv * uu);
			grad.noalias() = -D_inv * uu;
			M = D_inv;
			for (intptr_t i : rows)
			{
				if (i == skip) continue;
				double l, sc, wi;
				lik.all(ym[i], eta_at(i, uu), lgy[(size_t) i], l, sc, wi);
				v += l;
				for (intptr_t t1 = 0; t1 < q; t1++)
				{
					const double z1 = lay.Z(0, i, t1);
					grad[t1] += sc * z1;
					for (intptr_t t2 = 0; t2 < q; t2++) M(t1, t2) += wi * z1 * lay.Z(0, i, t2);
				}
			}
			return v;
		};
		// Newton with step halving (h is concave in u for these families).
		double hu = eval(u);
		Eigen::LLT<Eigen::MatrixXd> lm(M);
		for (int it = 0; it < 100; it++)
		{
			if (lm.info() != Eigen::Success || !std::isfinite(hu)) return nan;
			step = lm.solve(grad);
			const double dec = grad.dot(step);
			if (!(dec >= 0.0) || !std::isfinite(dec)) return nan;
			if (dec < 1e-10) break;   // the error of h(û) is about dec / 2
			double a = 1.0, hn = -std::numeric_limits<double>::infinity();
			for (int k = 0; k < 60; k++)
			{
				un = u + a * step;
				hn = eval(un);
				if (hn >= hu - 1e-12 * std::abs(hu)) break;
				a *= 0.5;
			}
			if (!(hn >= hu - 1e-12 * std::abs(hu))) return nan;
			u = un;
			hu = hn;
			lm.compute(M);
		}
		if (lm.info() != Eigen::Success) return nan;
		if (du_dbeta)
		{
			// dû/dβ = −M⁻¹ Σ_i w_i z_i x_i' at the mode.
			Eigen::MatrixXd K = Eigen::MatrixXd::Zero(q, Xm->cols());
			for (intptr_t i : rows)
			{
				if (i == skip) continue;
				double l, sc, wi;
				lik.all(ym[i], eta_at(i, u), lgy[(size_t) i], l, sc, wi);
				for (intptr_t t = 0; t < q; t++) K.row(t) += (wi * lay.Z(0, i, t)) * Xm->row(i);
			}
			*du_dbeta = -lm.solve(K);
		}
		if (mode) *mode = u;
		static const double log_2pi = std::log(2.0 * M_PI);
		double out = hu + 0.5 * double(q) * log_2pi;
		for (intptr_t t = 0; t < q; t++) out -= std::log(lm.matrixLLT()(t, t));
		if (laplace_only) return out;
		// u_c = û + L'⁻¹ x_c: ∫ e^h / Laplace = Σ_c g_c exp(h(u_c) − h(û) + ½|x_c|²).
		Rule own;
		if (sampled && draw > 0)
		{
			own.n_nodes = DRAW_NODES;
			sampled_nodes(q, DRAW_NODES, false, mix_seeds(NODE_SEED + (std::uint32_t) rows[0], (std::uint32_t) draw), own.U, own.lgw);
		}
		const Rule &ru = own.lgw.empty() ? rules[(intptr_t) rows.size() > GROUP_LARGE ? 1 : 0] : own;
		const intptr_t n_nodes = ru.n_nodes;
		const Eigen::MatrixXd &U = ru.U;
		const std::vector<double> &lgw = ru.lgw;
		const Eigen::MatrixXd Uc = lm.matrixU().solve(U);
		double amax = -std::numeric_limits<double>::infinity();
		std::vector<double> av((size_t) n_nodes);
		const intptr_t nr = (intptr_t) rows.size();
		std::vector<double> lmat(loo ? (size_t) (nr * n_nodes) : 0);   // ℓ_j(u_c), row j, node c
		for (intptr_t c = 0; c < n_nodes; c++)
		{
			un = u + Uc.col(c);
			double h;
			if (loo)
			{
				h = -0.5 * un.dot(D_inv * un);
				for (intptr_t a = 0; a < nr; a++)
				{
					const intptr_t i = rows[(size_t) a];
					const double l = (i == skip) ? 0.0 : lik(ym[i], eta_at(i, un), lgy[(size_t) i]);
					lmat[(size_t) (a * n_nodes + c)] = l;
					h += l;
				}
			}
			else
				h = h_at(un);
			av[(size_t) c] = lgw[(size_t) c] + h - hu + 0.5 * U.col(c).squaredNorm();
			amax = std::max(amax, av[(size_t) c]);
		}
		if (!std::isfinite(amax)) return nan;
		double sum = 0.0;
		for (intptr_t c = 0; c < n_nodes; c++) sum += std::exp(av[(size_t) c] - amax);
		if (loo)
		{
			// Per row: q_c = exp(ℓ_ac − lmax) once; then Σ_c e^{av_c} / exp(ℓ_ac) for
			// the integral without the row, and Σ_c e^{av_c} (q_c, ℓ_ac, ℓ_ac²)
			// for its moments.
			loo->assign((size_t) nr, nan);
			if (moments) moments->assign((size_t) (3 * nr), nan);
			std::vector<double> ev((size_t) n_nodes), qv((size_t) n_nodes);
			for (intptr_t c = 0; c < n_nodes; c++) ev[(size_t) c] = std::exp(av[(size_t) c] - amax);
			for (intptr_t a = 0; a < nr; a++)
			{
				const double *la = lmat.data() + a * n_nodes;
				double lmin = la[0], lmax = la[0];
				for (intptr_t c = 1; c < n_nodes; c++)
				{
					lmin = std::min(lmin, la[c]);
					lmax = std::max(lmax, la[c]);
				}
				const bool ratio = lmax - lmin < 600.0;   // 1/q_c stays finite
				double sb = 0.0, sp = 0.0, s1 = 0.0, s2 = 0.0;
				for (intptr_t c = 0; c < n_nodes; c++)
				{
					const double e = ev[(size_t) c], qc = std::exp(la[c] - lmax);
					qv[(size_t) c] = qc;
					sp += e * qc;
					s1 += e * la[c];
					s2 += e * la[c] * la[c];
				}
				// Σ_c ev_c exp(lmin − ℓ_ac) (no overflow: ℓ_ac ≥ lmin).
				const double f = std::exp(lmin - lmax);
				for (intptr_t c = 0; c < n_nodes; c++)
					sb += ev[(size_t) c] * (ratio ? f / qv[(size_t) c] : std::exp(lmin - la[c]));
				(*loo)[(size_t) a] = out + amax - lmin + std::log(sb);
				if (moments)
				{
					// E[p] itself where it is above e^-700, its log (negative) otherwise.
					(*moments)[(size_t) (3 * a)] = lmax > -700.0 ? std::exp(lmax) * sp / sum : lmax + std::log(sp / sum);
					(*moments)[(size_t) (3 * a + 1)] = s1 / sum;
					(*moments)[(size_t) (3 * a + 2)] = s2 / sum;
				}
			}
		}
		return out + amax + std::log(sum);
	}
};

// The fully symmetric rule of degree 5 for z ~ N(0, I_p) (see above): calls
// f(z, weight) for each of its 2p² + 1 points; false as soon as f does.
template <class F>
static bool degree5_rule(intptr_t p, F f)
{
	const double s3 = std::sqrt(3.0);
	const double w0 = (18.0 - 7.0 * double(p) + double(p * p)) / 18.0, w1 = (4.0 - double(p)) / 18.0, w2 = 1.0 / 36.0;
	Eigen::VectorXd z = Eigen::VectorXd::Zero(p);
	if (!f(z, w0)) return false;
	for (intptr_t a = 0; a < p; a++)
		for (double sa : {-s3, s3})
		{
			z.setZero();
			z[a] = sa;
			if (w1 != 0.0 && !f(z, w1)) return false;
			for (intptr_t b = a + 1; b < p; b++)
				for (double sb : {-s3, s3})
				{
					z[b] = sb;
					if (!f(z, w2)) return false;
					z[b] = 0.0;
				}
		}
	return true;
}

// The rule of degree 3 for z ~ N(0, I_p): 2p points ±√p e_i of weight 1/(2p)
// (Stroud 1971, E_n^{r²} 3-1), for models where that of degree 5 would cost
// too much (see GroupPass).
template <class F>
static bool degree3_rule(intptr_t p, F f)
{
	const double r = std::sqrt(double(p)), w = 1.0 / (2.0 * double(p));
	Eigen::VectorXd z = Eigen::VectorXd::Zero(p);
	for (intptr_t a = 0; a < p; a++)
		for (double sa : {-r, r})
		{
			z.setZero();
			z[a] = sa;
			if (!f(z, w)) return false;
		}
	return true;
}

// =====================================================================
// Adaptive Gauss–Hermite quadrature of the likelihood (frequentist fits)
// =====================================================================
//
// The "quadrature" option of fit() (lme4's nAGQ). The likelihood of a mixed
// model is the integral of the density of the data given the random effects
// over their distribution. A frequentist fit of a non-Gaussian model takes
// the Laplace approximation of it: for each level, the integrand at its mode
// û times the integral of the normal density with the curvature at û. That
// is the adaptive Gauss–Hermite rule with one node. With m nodes x_c of
// weights w_c for the standard normal density, placed at û + s x_c, s the SD
// of that normal density,
//
//   ∫ e^{h(u)} du ≈ √(2π) s Σ_c w_c exp(h(û + s x_c) + x_c²/2),
//
// which GroupIntegrator computes (the same rule as in the Bayesian fits).
// With one grouping factor the levels are independent given β, and
//
//   log L(β, θ) = Σ_levels [log ∫ exp h_j(u) du − ½ log|2πD|],
//   h_j(u) = Σ_{i in level j} ℓ_i(x_i'β + z_i'u) − ½ u'D⁻¹u.
//
// The approximation matters for responses that say little about each level
// and levels that differ much: binary responses with a few rows per speaker,
// most of whom give the same response in every row. On 40 speakers with two
// rows each (external audit of 2026-12-28), the Laplace estimates of the
// coefficient of a group of speakers and of the SD of the speakers are 17.4
// and 17.2 for 6.53 and 6.95 by integration (and 1.79 and 11.3 for 3.45 and
// 3.87 on another set, where they imply proportions of 0.22 and 0.27 for
// observed ones of 0.10 and 0.33).
//
// The models: one grouping factor with a single effect per level, as in
// lme4 (the product rule in several dimensions is not offered), binomial,
// Poisson and negative binomial responses, without priors. The value replaces
// the Laplace one in LaplaceJointObjective, so that the estimates, the
// log-likelihood, the information criteria and the covariance of the
// estimates (the Hessian of that objective) all come from it. The search
// starts from the Laplace fit of Phase 1.
//
// The number of nodes is the user's. The rule converges slowly, and not
// monotonically, where it is most needed: on the first set above, lme4 gives
// 4.44, 7.64 and 6.54 for the coefficient with 7, 25 and 100 nodes. After the
// fit, the log-likelihood is therefore computed again at the estimates with
// twice the nodes plus one, and the fit carries a warning when the two differ
// by more than QUADRATURE_TOLERANCE (see mixed_model_mode).
struct LikelihoodQuadrature
{
	const GroupLayout &lay;
	const Eigen::Map<Matrix<double>> &Xm;
	const Eigen::Map<ColVector<double>> &ym;
	const Eigen::VectorXd *off_ptr;
	intptr_t n, p, n_chol;
	const String &family;                         // the caller's: never copied (ObjectiveFork)
	int nodes = 1;
	std::vector<double> x, log_w;                 // the rule in one dimension
	std::vector<std::vector<intptr_t>> members;   // the rows of each level
	std::vector<double> log_y_factorial;          // log y! of every row (Poisson), else zeros

	LikelihoodQuadrature(const GroupLayout &lay_, const Eigen::Map<Matrix<double>> &Xm_,
	                     const Eigen::Map<ColVector<double>> &ym_, const Eigen::VectorXd *off, intptr_t n_, intptr_t p_,
	                     intptr_t n_chol_, const String &family_, int nodes_)
		: lay(lay_), Xm(Xm_), ym(ym_), off_ptr(off), n(n_), p(p_), n_chol(n_chol_), family(family_)
	{
		set_nodes(nodes_);
		members.resize((size_t) lay.J[0]);
		const auto &idx = *lay.group_indices[0];
		for (intptr_t i = 0; i < n; i++) members[(size_t) idx[i]].push_back(i);
		log_y_factorial.assign((size_t) n, 0.0);
		if (family == "poisson")
			for (intptr_t i = 0; i < n; i++) log_y_factorial[(size_t) i] = log_gamma(ym[i] + 1.0);
	}

	void set_nodes(int m)
	{
		nodes = m;
		gauss_hermite_rule(m, x, log_w);
	}

	// The models the rule is offered for; otherwise the reason.
	static String refusal(const GroupLayout &lay, const String &family, bool bayesian)
	{
		if (bayesian)
			return String("Quadrature of the likelihood (\"quadrature\") does not apply to a Bayesian fit, which already "
			              "integrates the random effects by quadrature in the models concerned");
		if (!(family == "binomial" || family == "poisson" || family == "negbin"))
			return String::format("Quadrature of the likelihood (\"quadrature\") is available for the binomial, Poisson and "
			                      "negative binomial families (got '%s'%s)", family.data(),
			                      family == "gaussian" ? ": the likelihood of a Gaussian mixed model is exact" : "");
		if (lay.G != 1 || lay.q[0] != 1)
			return String("Quadrature of the likelihood (\"quadrature\") is available for models with one random term "
			              "that has a single effect per group, such as (1 | Speaker), as in lme4");
		return String();
	}
};

// −log L(β, θ) at φ = [β, θ] (NaN if the mode of a level cannot be found).
// u_start: the conditional modes of a point nearby (those of the Laplace
// solve), or an empty vector.
static double likelihood_quadrature_nll(const LikelihoodQuadrature &quad, const Eigen::VectorXd &phi,
                                        const Eigen::VectorXd &u_start)
{
	static const double log_2pi = std::log(2.0 * M_PI);
	const intptr_t q = quad.lay.q[0], J = quad.lay.J[0];
	const Eigen::VectorXd theta = phi.tail(phi.size() - quad.p);
	const GroupIntegrator gi(quad.lay, quad.ym, quad.n, theta, quad.family, quad.n_chol, &quad.x, &quad.log_w,
	                         &quad.log_y_factorial);
	Eigen::VectorXd eta0 = quad.Xm * phi.head(quad.p);
	if (quad.off_ptr) eta0 += *quad.off_ptr;
	const bool warm = u_start.size() == quad.lay.J_total;
	Eigen::VectorXd u0 = Eigen::VectorXd::Zero(q);
	double total = 0.0;
	for (intptr_t j = 0; j < J; j++)
	{
		if (warm) u0 = u_start.segment(quad.lay.offset[0] + j * q, q);
		const double v = gi.log_integral(quad.members[(size_t) j], -1, eta0, u0, false);
		if (!std::isfinite(v)) return std::numeric_limits<double>::quiet_NaN();
		total += v;
	}
	total -= double(J) * 0.5 * (double(q) * log_2pi + log_det_D(theta.data(), q));
	return -total;
}

// What the group integrals give at one point θ_k of the rule (binomial,
// Poisson and negative binomial models with one grouping factor):
//
//   • c_k, the correction of the log marginal likelihood (see above);
//   • for each row i, under the posterior of β given θ_k (its normal
//     approximation times e^ψ, on the points of the rule of degree 5, or of
//     degree 3 when n (2p² + 1) exceeds LOO_DEGREE5_MAX: 2p points instead
//     of 2p² + 1, at a cost of about 0.01 in the log marginal likelihood):
//       log p(y_i | y₋ᵢ, θ_k) = −log E_β[1 / p(y_i | y_g₋ᵢ, β, θ_k)],
//       p(y_i | y_g₋ᵢ, β, θ) = ∫ exp h_g / ∫ exp h_g₋ᵢ (g the level of row i),
//     and E[p(y_i | η)], E[ℓ_i], E[ℓ_i²] for WAIC, u_g integrated over by the
//     adaptive rule of GroupIntegrator.
//
// The integral without row i is computed apart (its own mode) in levels of at
// most LOO_GROUP_EXACT rows and for rows far from their cavity (|dist| above
// LOO_DIST_MAX), and otherwise by importance sampling from the nodes of the
// whole level, one evaluation per row and node. The spread of
// log p(y_i | y_g₋ᵢ, β, θ_k) over the points in β tells when that rule is too
// coarse for a row (Model::loo_flagged).
static constexpr intptr_t LOO_GROUP_EXACT = 6;
static constexpr double LOO_DEGREE5_MAX = 4e5;
static constexpr double LOO_PSI_SPREAD = 4.0;
static constexpr int LOO_PSI_PASSES = 3;
// The draws of GroupPass::sample: their number, the evaluations of the
// likelihood they may take (draws × rows × nodes) and the values they may
// keep (draws × rows), the degrees of freedom of their t, the pairs per
// block, and the effective sample size below which they are not used.
static constexpr intptr_t LOO_DRAWS_MAX = 8000;
static constexpr intptr_t LOO_DRAWS_MIN = 1000;
static constexpr double LOO_DRAWS_WORK = 2.4e8;
static constexpr double LOO_DRAWS_VALUES = 1.6e7;
static constexpr int LOO_DRAWS_DF = 5;
static constexpr intptr_t LOO_DRAWS_BLOCK = 32;
static constexpr double LOO_DRAWS_ESS_MIN = 200.0;
static constexpr unsigned int LOO_DRAWS_SEED = 20261231u;

// WAIC and LOO from weighted draws of the posterior (GroupPass::sample,
// TermPass::sample).
struct LooDraws
{
	std::vector<double> lp, lep, e1, e2;   // as in GroupPass::Rows, over θ too
	std::vector<double> k;                 // the Pareto k of the ratios of each row
	double threshold = 0;                  // the k above which the value is doubtful
	double ess = 0;                        // effective sample size of the draws
	double error = 0;                      // the Monte Carlo standard error of LOO-IC
	intptr_t count = 0;                    // their number
	std::vector<double> batch_r, batch_w;  // the sums of LooBatches: per row, and of the weights

	// The error that the draws leave in LOO-IC if the values of the rows of `skip` do not come from them.
	double error_without(const std::vector<char> &skip) const
	{
		LooBatches batches;
		for (size_t i = 0; i < skip.size(); i++)
			if (!skip[i]) batches.add(batch_r.data() + i * (size_t) LooBatches::COUNT, batch_w.data());
		return batches.error();
	}
};

// Weighted sums over draws, the weights relative to e^top, the largest of
// them; per row: log Σ W E[p], Σ W E[ℓ], Σ W E[ℓ²].
struct LooSums
{
	double top = -std::numeric_limits<double>::infinity();
	std::vector<double> lep, e1, e2;
	explicit LooSums(size_t rows) : lep(rows, -std::numeric_limits<double>::infinity()), e1(rows, 0.0), e2(rows, 0.0) {}
	// Moves the reference to `t` if it is larger; the factor of a term
	// whose log weight is t.
	double factor(double t)
	{
		if (t <= top) return std::exp(t - top);
		const double f = std::exp(top - t);
		for (auto &v : e1) v *= f;
		for (auto &v : e2) v *= f;
		top = t;
		return 1.0;
	}
	// A draw of log weight l.
	void add(double l, const std::vector<double> &lep_s, const std::vector<double> &e1_s, const std::vector<double> &e2_s)
	{
		const double w = factor(l);
		for (size_t i = 0; i < lep.size(); i++)
		{
			lep[i] = log_add_exp(lep[i], l + lep_s[i]);
			e1[i] += w * e1_s[i];
			e2[i] += w * e2_s[i];
		}
	}
	void add(const LooSums &o)
	{
		if (o.top == -std::numeric_limits<double>::infinity()) return;
		const double w = factor(o.top);
		for (size_t i = 0; i < lep.size(); i++)
		{
			lep[i] = log_add_exp(lep[i], o.lep[i]);
			e1[i] += w * o.e1[i];
			e2[i] += w * o.e2[i];
		}
	}
};

// The values of every row from the draws: their log weights `lw` (−∞: a draw
// that failed), their sums `all` and log p(y_i | the other rows of its level,
// the draw), row by row, in `t_lp`. False if too few of the draws count, if
// too many failed, or if a value is not finite. `batch`: that of each draw, for
// the Monte Carlo error (loo_draw_batches).
static bool loo_from_weighted_draws(const std::vector<double> &lw, const std::vector<double> &t_lp, const LooSums &all,
                                    const std::vector<int> &batch, intptr_t n, int threads, LooDraws &out)
{
	const double inf = std::numeric_limits<double>::infinity();
	const intptr_t S = (intptr_t) lw.size();
	if (!std::isfinite(all.top)) return false;
	double s1 = 0.0, s2 = 0.0;
	intptr_t failed = 0;
	for (double v : lw)
	{
		if (v == -inf) failed++;
		const double w = std::exp(v - all.top);
		s1 += w;
		s2 += w * w;
	}
	out.ess = s1 * s1 / s2;
	if ((double) failed > 0.01 * (double) S || out.ess < LOO_DRAWS_ESS_MIN) return false;
	out.threshold = pareto_k_threshold(S);
	const double log_sum = all.top + std::log(s1);
	for (auto *v : {&out.lp, &out.lep, &out.e1, &out.e2, &out.k}) v->assign((size_t) n, 0.0);
	constexpr intptr_t B = LooBatches::COUNT;
	std::vector<double> &batch_r = out.batch_r, &batch_w = out.batch_w;
	batch_w.assign((size_t) B, 0.0);
	batch_r.assign((size_t) (n * B), 0.0);
	for (intptr_t s = 0; s < S; s++) batch_w[(size_t) batch[(size_t) s]] += std::exp(lw[(size_t) s] - all.top);
	std::vector<char> ok((size_t) n, 0);
	for_each_index(threads, n, [&](intptr_t ii) {
		const size_t i = (size_t) ii;
		out.lep[i] = all.lep[i] - log_sum;
		out.e1[i] = all.e1[i] / s1;
		out.e2[i] = all.e2[i] / s1;
		// The ratios of the posterior without row i, their tail smoothed
		// (psis.hpp); elpd_i = log E[p(y_i | y_g₋ᵢ, β, θ)] under them.
		const double *lp = t_lp.data() + i * (size_t) S;
		std::vector<double> lr((size_t) S), exc((size_t) psis_tail_length(S));
		std::vector<intptr_t> order((size_t) S);
		double top = -inf, best = -inf, sr = 0.0, sp = 0.0;
		for (intptr_t s = 0; s < S; s++)
		{
			lr[(size_t) s] = lw[(size_t) s] - lp[s];
			top = std::max(top, lr[(size_t) s]);
		}
		for (auto &v : lr) v -= top;
		out.k[i] = psis_smooth_tail(lr, order, exc, (intptr_t) exc.size());
		for (intptr_t s = 0; s < S; s++)
			if (lr[(size_t) s] > -inf) best = std::max(best, lr[(size_t) s] + lp[s]);
		for (intptr_t s = 0; s < S; s++)
		{
			if (!(lr[(size_t) s] > -inf)) continue;
			const double r = std::exp(lr[(size_t) s]);
			sr += r;
			batch_r[i * (size_t) B + (size_t) batch[(size_t) s]] += r;
			sp += std::exp(lr[(size_t) s] + lp[s] - best);
		}
		out.lp[i] = best + std::log(sp) - std::log(sr);
		ok[i] = std::isfinite(out.lp[i]) && std::isfinite(out.lep[i]) && std::isfinite(out.e2[i]);
	});
	out.error = out.error_without(std::vector<char>((size_t) n, 0));
	return std::find(ok.begin(), ok.end(), 0) == ok.end();
}

// The batch of each draw (LooBatches). The draws come in antithetic pairs, in
// blocks of one point of the rule each. Where the points were sampled (`rule`
// of kind 3), all the draws of a point are in the same batch, so that the error
// has the part that comes from the points; otherwise they are spread over the
// batches pair by pair.
template<class Block, class Point>
static std::vector<int> loo_draw_batches(const std::vector<Block> &blocks, intptr_t S, bool sampled, Point &&point)
{
	std::vector<int> out((size_t) S, 0);
	intptr_t rank = -1, last = -1;
	for (const Block &bl : blocks)
	{
		if (point(bl) != last) { rank++; last = point(bl); }
		for (intptr_t s = bl.first; s < bl.first + 2 * bl.pairs; s++)
			out[(size_t) s] = (int) ((sampled ? rank : s / 2) % LooBatches::COUNT);
	}
	return out;
}

struct GroupPass
{
	const HyperRuleOutput &rule;
	const String &family;
	const Eigen::Map<Matrix<double>> &Xm;
	const Eigen::Map<ColVector<double>> &ym;
	const GroupLayout &lay;
	intptr_t n, p, n_chol;
	const Eigen::VectorXd *off_ptr;
	// log p(β) of the coefficients of Xm, up to a constant: that of the
	// fixed-effect prior of a mixed model, or of the parametric part of a
	// Bayesian GAM with one random term (waic_loo_one_re_term).
	std::function<double(const Eigen::VectorXd &)> log_prior;
	std::vector<std::vector<intptr_t>> members;
	bool degree5 = true;   // the rule in β (see above)
	// For sample(): the weights of the points with p(y | θ_k) in its Laplace
	// approximation (those of the rule here; the caller's if the rule has
	// others), and ½ log |Var(β | θ_k, y)| of that approximation, taken here
	// since the fit corrects these variances later (correct_beta_moments).
	std::vector<double> laplace_w, half_log_det;

	GroupPass(const HyperRuleOutput &rule_, const String &family_, const Eigen::Map<Matrix<double>> &Xm_,
	          const Eigen::Map<ColVector<double>> &ym_, const GroupLayout &lay_, intptr_t n_, intptr_t p_, intptr_t n_chol_,
	          const PriorSpec &priors, const Array<String> &coef_names, const Eigen::VectorXd *off_ptr_)
		: GroupPass(rule_, family_, Xm_, ym_, lay_, n_, p_, n_chol_,
		            [fp = resolve_fixed_prior(priors, coef_names, p_)](const Eigen::VectorXd &b) { return -fp.nll(b); }, off_ptr_)
	{
	}

	GroupPass(const HyperRuleOutput &rule_, const String &family_, const Eigen::Map<Matrix<double>> &Xm_,
	          const Eigen::Map<ColVector<double>> &ym_, const GroupLayout &lay_, intptr_t n_, intptr_t p_, intptr_t n_chol_,
	          std::function<double(const Eigen::VectorXd &)> log_prior_, const Eigen::VectorXd *off_ptr_)
		: rule(rule_), family(family_), Xm(Xm_), ym(ym_), lay(lay_), n(n_), p(p_), n_chol(n_chol_), off_ptr(off_ptr_),
		  log_prior(std::move(log_prior_))
	{
		degree5 = double(n) * double(2 * p * p + 1) <= LOO_DEGREE5_MAX;
		members.resize((size_t) lay.J[0]);
		const auto &idx = *lay.group_indices[0];
		for (intptr_t i = 0; i < n; i++) members[(size_t) idx[i]].push_back(i);
		laplace_w = rule.w;
		half_log_det.assign(rule.w.size(), std::numeric_limits<double>::quiet_NaN());
		for (size_t k = 0; k < rule.w.size() && k < rule.res.size(); k++)
		{
			const Eigen::MatrixXd &V = rule.res[k].vcov_beta;
			if (!(rule.w[k] > 0.0) || V.rows() != p || !V.allFinite()) continue;
			const Eigen::LLT<Eigen::MatrixXd> llt(V);
			if (llt.info() == Eigen::Success) half_log_det[k] = Eigen::MatrixXd(llt.matrixL()).diagonal().array().log().sum();
		}
	}

	static bool eligible(const GroupLayout &lay, const String &family, const PriorSpec *priors, const Array<String> *coef_names)
	{
		return lay.G == 1 && lay.J_total > 0 && priors && coef_names
		       && (family == "binomial" || family == "poisson" || family == "negbin");
	}

	// What run() gives for each row at a point (NaN where it could not be
	// computed): log p(y_i | y₋ᵢ, θ_k), and, for WAIC, log E[p(y_i | η)],
	// E[ℓ_i] and E[ℓ_i²] under the posterior given θ_k; the spread of
	// log p(y_i | y_g₋ᵢ, β, θ_k) over the points in β.
	struct Rows
	{
		std::vector<double> lp, lep, e1, e2, spread;
	};

	// At point k: c_k (returned; NaN if it cannot be computed) and, with
	// `rows_out` (and `dist`, the distances of the rows from their cavity at
	// this point), the values of Rows. The posterior of β given θ_k is the
	// normal approximation times exp ψ, on the points of the rule of degree 5.
	// With `moments`, the mean and covariance of β given θ_k under the same
	// weights (the normal approximation times e^ψ, on the points of the rule):
	// moments->first β − β̂, moments->second Var(β), the rule's error for the
	// quadratic part of ψ removed (see below); left empty where they could not
	// be computed.
	double run(intptr_t k, const std::vector<double> *dist, Rows *rows_out,
	           std::pair<Eigen::VectorXd, Eigen::MatrixXd> *moments = nullptr) const
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		const GridPointResult &r = rule.res[(size_t) k];
		const intptr_t q = lay.q[0], J = lay.J[0];
		const bool want = rows_out != nullptr;
		if (want)
		{
			for (auto *v : {&rows_out->lp, &rows_out->lep, &rows_out->e1, &rows_out->e2}) v->assign((size_t) n, nan);
			rows_out->spread.assign((size_t) n, 0.0);
		}
		if (r.beta.size() != p || r.u_mode.size() != J * q || r.vcov_beta.rows() != p || !r.vcov_beta.allFinite())
			return nan;
		// β = β̂ + A z with A A' = Var(β | θ, y), A upper triangular (the
		// Cholesky factor of the matrix with rows and columns in reverse
		// order, reversed): changing the origin or the unit of a predictor
		// changes β by an upper triangular map (the intercept comes first),
		// which keeps A upper triangular, so that the points of the rule, and
		// the result, do not depend on them.
		Eigen::LLT<Eigen::MatrixXd> llt_v(r.vcov_beta.reverse());
		if (llt_v.info() != Eigen::Success) return nan;
		const Eigen::MatrixXd A = Eigen::MatrixXd(llt_v.matrixL()).reverse();
		const GroupIntegrator gi(lay, ym, n, rule.theta[(size_t) k], family, n_chol);

		// The reference, at β̂: log p(β̂) + Σ_g log L̃_g(β̂), and dû_g/dβ.
		Eigen::VectorXd eta0 = Xm * r.beta;
		if (off_ptr) eta0 += *off_ptr;
		std::vector<Eigen::MatrixXd> dudb((size_t) J);
		double ref = log_prior(r.beta);
		for (intptr_t g = 0; g < J && std::isfinite(ref); g++)
			ref += gi.log_integral(members[(size_t) g], -1, eta0, r.u_mode.segment(g * q, q), true, &dudb[(size_t) g], &Xm);
		if (!std::isfinite(ref)) return nan;

		// Over the rule in β, with W = ω e^ψ: Σ W, and per row Σ W / p(y_i | y_g₋ᵢ, β),
		// Σ W E[p | β], Σ W E[ℓ | β], Σ W E[ℓ² | β], and the range of log p(y_i | y_g₋ᵢ, β).
		const size_t nn = want ? (size_t) n : 0;
		double acc = 0.0;
		std::vector<double> inv(nn, 0.0), sp(nn, 0.0), s1(nn, 0.0), s2(nn, 0.0), lo(nn, HUGE_VAL), hi(nn, -HUGE_VAL);
		std::vector<double> t_lp(nn), t_lep(nn), t_e1(nn), t_e2(nn);
		std::vector<char> bad(nn, 0);
		std::vector<double> is, mom;
		Eigen::VectorXd mode;
		double psi_last = 0.0;
		Eigen::VectorXd mz = Eigen::VectorXd::Zero(p);
		Eigen::MatrixXd mzz = Eigen::MatrixXd::Zero(p, p);
		auto at_node = [&](const Eigen::VectorXd &z, double weight) {
			const Eigen::VectorXd db = A * z;
			const Eigen::VectorXd beta = r.beta + db;
			eta0.noalias() = Xm * beta;
			if (off_ptr) eta0 += *off_ptr;
			double f = log_prior(beta);
			for (intptr_t g = 0; g < J; g++)
			{
				const auto &rows = members[(size_t) g];
				const Eigen::VectorXd u0 = r.u_mode.segment(g * q, q) + dudb[(size_t) g] * db;
				const double full = gi.log_integral(rows, -1, eta0, u0, false, nullptr, nullptr, want ? &is : nullptr, &mode,
				                                    want ? &mom : nullptr);
				if (!std::isfinite(full)) return false;
				f += full;
				if (!want) continue;
				for (size_t a = 0; a < rows.size(); a++)
				{
					const size_t i = (size_t) rows[a];
					const bool apart = (intptr_t) rows.size() <= LOO_GROUP_EXACT || (dist && std::abs((*dist)[i]) > LOO_DIST_MAX);
					const double without = apart ? gi.log_integral(rows, rows[a], eta0, mode, false) : is[a];
					t_lp[i] = full - without;   // log p(y_i | y_g₋ᵢ, β, θ)
					t_lep[i] = mom[3 * a];   // E[p] (≥ 0), or log E[p] (< 0) below e^-700
					t_e1[i] = mom[3 * a + 1];
					t_e2[i] = mom[3 * a + 2];
				}
			}
			const double psi = f - ref + 0.5 * z.squaredNorm();
			if (!std::isfinite(psi) || psi > 700.0) return false;
			psi_last = psi;
			const double W = weight * std::exp(psi);
			acc += W;
			mz += W * z;
			mzz += W * z * z.transpose();
			for (size_t i = 0; i < nn; i++)
			{
				if (bad[i]) continue;
				if (!std::isfinite(t_lp[i]) || -t_lp[i] > 700.0 || !std::isfinite(t_lep[i])) { bad[i] = 1; continue; }
				inv[i] += W * std::exp(-t_lp[i]);
				sp[i] += W * (t_lep[i] >= 0.0 ? t_lep[i] : std::exp(t_lep[i]));
				s1[i] += W * t_e1[i];
				s2[i] += W * t_e2[i];
				lo[i] = std::min(lo[i], t_lp[i]);
				hi[i] = std::max(hi[i], t_lp[i]);
			}
			return true;
		};
		// The points of the rule, z ~ N(0, I); then, if ψ varies by more than
		// LOO_PSI_SPREAD over them (for a linear ψ, a gradient of 1.15: the rule
		// is then 0.02 off in log; the posterior of β given θ far from its
		// normal approximation: binary data with few rows per level and a
		// large SD, where the joint Laplace approximation is many units off),
		// the rule again, centred at the maximum of the quadratic fitted to ψ
		// over the first points and scaled by its curvature (degree 3: shifted
		// by the gradient only): ∫ φ(z) e^ψ dz = ∫ φ(t) [φ(μ + Bt) |B| / φ(t)] e^{ψ(μ + Bt)} dt.
		std::vector<std::pair<Eigen::VectorXd, double>> nodes;
		auto collect = [&](const Eigen::VectorXd &z, double w) { nodes.emplace_back(z, w); return true; };
		if (degree5) degree5_rule(p, collect);
		else degree3_rule(p, collect);
		auto reset = [&]() {
			acc = 0.0;
			mz.setZero();
			mzz.setZero();
			std::fill(inv.begin(), inv.end(), 0.0);
			std::fill(sp.begin(), sp.end(), 0.0);
			std::fill(s1.begin(), s1.end(), 0.0);
			std::fill(s2.begin(), s2.end(), 0.0);
			std::fill(lo.begin(), lo.end(), HUGE_VAL);
			std::fill(hi.begin(), hi.end(), -HUGE_VAL);
			std::fill(bad.begin(), bad.end(), 0);
		};
		std::vector<double> psi_at(nodes.size()), w_at(nodes.size());
		for (size_t j = 0; j < nodes.size(); j++)
		{
			if (!at_node(nodes[j].first, nodes[j].second)) return nan;
			psi_at[j] = psi_last;
			w_at[j] = nodes[j].second;
		}
		// The points evaluated last, in z, and ψ there.
		std::vector<Eigen::VectorXd> z_at;
		for (auto &nd : nodes) z_at.push_back(nd.first);
		bool recentred = false;
		for (int pass = 0; pass < LOO_PSI_PASSES; pass++)
		{
			const double psi_range = *std::max_element(psi_at.begin(), psi_at.end()) - *std::min_element(psi_at.begin(), psi_at.end());
			if (!(psi_range > LOO_PSI_SPREAD)) break;
			Eigen::VectorXd g = Eigen::VectorXd::Zero(p);
			Eigen::MatrixXd C = Eigen::MatrixXd::Zero(p, p);
			if (degree5)
			{
				// ψ ≈ a + g'z + ½ z'Cz by least squares over the 2p² + 1 points.
				const intptr_t nf = 1 + p + p * (p + 1) / 2;
				Eigen::MatrixXd F((Eigen::Index) z_at.size(), nf);
				Eigen::VectorXd v((Eigen::Index) z_at.size());
				for (size_t j = 0; j < z_at.size(); j++)
				{
					const Eigen::VectorXd &z = z_at[j];
					intptr_t c = 0;
					F((Eigen::Index) j, c++) = 1.0;
					for (intptr_t a = 0; a < p; a++) F((Eigen::Index) j, c++) = z[a];
					for (intptr_t a = 0; a < p; a++)
						for (intptr_t b = a; b < p; b++) F((Eigen::Index) j, c++) = (a == b ? 0.5 : 1.0) * z[a] * z[b];
					v[(Eigen::Index) j] = psi_at[j];
				}
				const Eigen::VectorXd coef = F.colPivHouseholderQr().solve(v);
				intptr_t c = 1;
				for (intptr_t a = 0; a < p; a++) g[a] = coef[c++];
				for (intptr_t a = 0; a < p; a++)
					for (intptr_t b = a; b < p; b++) { C(a, b) = coef[c]; C(b, a) = coef[c]; c++; }
			}
			else
			{
				// Degree 3: ψ ≈ a + g'z (C = 0, so that B = I and the pairs stay
				// along the axes), g from each pair.
				for (intptr_t a = 0; a < p; a++)
				{
					const double h = (z_at[(size_t) (2 * a + 1)] - z_at[(size_t) (2 * a)]).norm();
					const double d = (psi_at[(size_t) (2 * a + 1)] - psi_at[(size_t) (2 * a)]) / h;
					g += d * (z_at[(size_t) (2 * a + 1)] - z_at[(size_t) (2 * a)]) / h;
				}
			}
			// The integrand φ(z) e^ψ ∝ exp(−½ z'(I − C)z + g'z): mode μ = (I − C)⁻¹ g,
			// scale B = (I − C)^-½ (eigenvalues of I − C floored at 0.1).
			Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Eigen::MatrixXd::Identity(p, p) - C);
			Eigen::VectorXd lam = es.eigenvalues().cwiseMax(0.1);
			const Eigen::MatrixXd Bm = es.eigenvectors() * lam.cwiseInverse().cwiseSqrt().asDiagonal() * es.eigenvectors().transpose();
			const Eigen::VectorXd mu = es.eigenvectors() * (lam.cwiseInverse().asDiagonal() * (es.eigenvectors().transpose() * g));
			double log_det_b = 0.0;
			for (intptr_t a = 0; a < p; a++) log_det_b -= 0.5 * std::log(lam[a]);
			reset();
			recentred = true;
			for (size_t j = 0; j < nodes.size(); j++)
			{
				const Eigen::VectorXd &t = nodes[j].first;
				const Eigen::VectorXd z = mu + Bm * t;
				const double w2 = nodes[j].second * std::exp(log_det_b - 0.5 * z.squaredNorm() + 0.5 * t.squaredNorm());
				if (!at_node(z, w2)) return nan;
				z_at[j] = z;
				psi_at[j] = psi_last;
				w_at[j] = w2;
			}
		}
		if (!(acc > 0.0)) return nan;
		// The moments of β given θ_k under e^ψ (see the comment of the function).
		// The rule's own moments are off where ψ is far from constant, even if
		// it is smooth: with a gradient of 1 (a mean shifted by one SD, as on
		// 1,000 levels of 20 Poisson rows) 2p² + 1 points put the SD of the
		// intercept 5 % low, where the normal approximation is within 0.5 % of
		// Stan. So the rule's error is removed for the quadratic part of ψ
		// (control variate): ψ_q, the quadratic fitted to ψ over the points (as
		// above), has exact moments, mean (I − C)⁻¹g and covariance (I − C)⁻¹,
		// and the rule's moments under e^ψ are corrected by the difference
		// between the exact ones and the rule's under e^{ψ_q} on the same
		// points; what remains is the rule's error on ψ − ψ_q. Against exact
		// posteriors (fix batch 26) the coefficient SDs of binary sets with 2
		// to 12 rows per level came from 0.92-0.99 of the exact ones to
		// 0.97-1.00, and those of 1,000 levels of 20 rows stayed within 0.5 %
		// of Stan's. Without the quadratic (I − C not positive definite) or
		// with the rule of degree 3 (too few points to fit it): the rule's own
		// moments where it was re-centred, the normal approximation elsewhere.
		if (moments)
		{
			Eigen::VectorXd ez = mz / acc;
			Eigen::MatrixXd cz = mzz / acc - ez * ez.transpose();
			bool use = recentred;
			if (degree5)
			{
				const intptr_t nf = 1 + p + p * (p + 1) / 2;
				Eigen::MatrixXd F((Eigen::Index) z_at.size(), nf);
				Eigen::VectorXd v((Eigen::Index) z_at.size());
				for (size_t j = 0; j < z_at.size(); j++)
				{
					const Eigen::VectorXd &z = z_at[j];
					intptr_t c = 0;
					F((Eigen::Index) j, c++) = 1.0;
					for (intptr_t a = 0; a < p; a++) F((Eigen::Index) j, c++) = z[a];
					for (intptr_t a = 0; a < p; a++)
						for (intptr_t b = a; b < p; b++) F((Eigen::Index) j, c++) = (a == b ? 0.5 : 1.0) * z[a] * z[b];
					v[(Eigen::Index) j] = psi_at[j];
				}
				const Eigen::VectorXd coef = F.colPivHouseholderQr().solve(v);
				Eigen::VectorXd g(p);
				Eigen::MatrixXd C(p, p);
				intptr_t c = 1;
				for (intptr_t a = 0; a < p; a++) g[a] = coef[c++];
				for (intptr_t a = 0; a < p; a++)
					for (intptr_t b = a; b < p; b++) { C(a, b) = coef[c]; C(b, a) = coef[c]; c++; }
				Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(Eigen::MatrixXd::Identity(p, p) - C);
				if (coef.allFinite() && es.eigenvalues().minCoeff() > 0.05)
				{
					const Eigen::MatrixXd Sq = es.eigenvectors() * es.eigenvalues().cwiseInverse().asDiagonal()
					                           * es.eigenvectors().transpose();
					const Eigen::VectorXd fitted = F * coef;
					const double top = fitted.maxCoeff();
					double q0 = 0.0;
					Eigen::VectorXd q1 = Eigen::VectorXd::Zero(p);
					Eigen::MatrixXd q2 = Eigen::MatrixXd::Zero(p, p);
					for (size_t j = 0; j < z_at.size(); j++)
					{
						const double W = w_at[j] * std::exp(fitted[(Eigen::Index) j] - top);
						q0 += W;
						q1 += W * z_at[j];
						q2 += W * z_at[j] * z_at[j].transpose();
					}
					if (q0 > 0.0)
					{
						const Eigen::VectorXd eq = q1 / q0;
						ez += Sq * g - eq;
						cz += Sq - (q2 / q0 - eq * eq.transpose());
						use = true;
					}
				}
			}
			if (use && ez.allFinite() && Eigen::LLT<Eigen::MatrixXd>(cz).info() == Eigen::Success)
			{
				moments->first = A * ez;
				moments->second = A * cz * A.transpose();
			}
		}
		for (size_t i = 0; i < nn; i++)
		{
			if (bad[i] || !(inv[i] > 0.0) || !(sp[i] > 0.0)) continue;
			rows_out->lp[i] = -std::log(inv[i] / acc);
			rows_out->lep[i] = std::log(sp[i] / acc);
			rows_out->e1[i] = s1[i] / acc;
			rows_out->e2[i] = s2[i] / acc;
			rows_out->spread[i] = hi[i] - lo[i];
		}
		return std::log(acc);
	}

	// The centres among `points` (in order of weight): each at least
	// LOO_CENTRE_SPACING from those before it in the coordinates z of the
	// rule, at most LOO_CENTRES_MAX; and for each of `points` its nearest
	// centre (centre_of, of size K).
	std::vector<intptr_t> centres(const std::vector<intptr_t> &points, std::vector<intptr_t> &centre_of) const
	{
		const intptr_t K = (intptr_t) rule.w.size();
		std::vector<Eigen::VectorXd> z((size_t) K);
		for (intptr_t k : points) z[(size_t) k] = zcoord(k);
		std::vector<intptr_t> out;
		if (rule.theta_star.size() == 1)
		{
			// One hyperparameter: the points nearest to z = 0, ±1, ±2, ...
			// (within half a unit), which does not depend on near ties
			// between the weights of points placed symmetrically.
			double lo = HUGE_VAL, hi = -HUGE_VAL;
			for (intptr_t k : points) { lo = std::min(lo, z[(size_t) k][0]); hi = std::max(hi, z[(size_t) k][0]); }
			for (int t = 0; (double) t <= std::max(-lo, hi) + 0.5; t++)
				for (int sgn : {1, -1})
				{
					if (t == 0 && sgn < 0) continue;
					const double target = sgn * t * LOO_CENTRE_SPACING;
					intptr_t best = -1;
					double bd = 0.5 * LOO_CENTRE_SPACING;
					for (intptr_t k : points)
					{
						const double dz = std::abs(z[(size_t) k][0] - target);
						if (dz < bd || (dz == bd && best >= 0 && k < best)) { bd = dz; best = k; }
					}
					if (best >= 0 && std::find(out.begin(), out.end(), best) == out.end()
					    && (intptr_t) out.size() < LOO_CENTRES_MAX_1D) out.push_back(best);
				}
		}
		else
		{
			// More centres where they cost little: about LOO_CENTRES_WORK
			// evaluations of the likelihood in all, between LOO_CENTRES_MAX
			// and LOO_CENTRES_MAX_ND.
			const double nodes_u = lay.q[0] >= SAMPLED_NODES_FROM ? (double) SAMPLED_NODES : group_draw_nodes(lay.q[0]);
			const double nodes_b = degree5 ? double(2 * p * p + 1) : double(2 * p);
			const intptr_t cap = std::clamp<intptr_t>((intptr_t) (LOO_CENTRES_WORK / (double(n) * nodes_b * nodes_u)),
			                                          LOO_CENTRES_MAX, LOO_CENTRES_MAX_ND);
			std::vector<intptr_t> ordered = points;
			order_by_weight(ordered);
			for (intptr_t k : ordered)
			{
				if ((intptr_t) out.size() >= cap) break;
				bool far_enough = true;
				for (intptr_t c : out)
					if ((z[(size_t) k] - z[(size_t) c]).norm() < LOO_CENTRE_SPACING) { far_enough = false; break; }
				if (far_enough) out.push_back(k);
			}
		}
		centre_of.assign((size_t) K, -1);
		for (intptr_t k : points)
		{
			double best = HUGE_VAL;
			for (intptr_t c : out)
			{
				const double d2 = (z[(size_t) k] - z[(size_t) c]).squaredNorm();
				if (d2 < best || (d2 == best && c < centre_of[(size_t) k])) { best = d2; centre_of[(size_t) k] = c; }
			}
		}
		return out;
	}

	// The coordinates z of point k in the frame of the rule.
	Eigen::VectorXd zcoord(intptr_t k) const
	{
		return rule.T.partialPivLu().solve(rule.theta[(size_t) k] - rule.theta_star);
	}

	// Points by decreasing weight, the weights compared to 6 decimals of their
	// logarithm and then by index, so that near ties between symmetric points
	// are broken the same way whatever rounding made them unequal.
	void order_by_weight(std::vector<intptr_t> &v) const
	{
		auto key = [&](intptr_t k) { return (long long) std::floor(std::log(rule.w[(size_t) k]) * 1e6); };
		std::sort(v.begin(), v.end(), [&](intptr_t a, intptr_t b) {
			const long long ka = key(a), kb = key(b);
			return ka != kb ? ka > kb : a < b;
		});
	}

	// c at every point of the rule from its values where it was computed
	// (`at`, NaN elsewhere): with one hyperparameter, linear in z between the
	// nearest computed points on either side (constant beyond them);
	// otherwise that of the nearest computed point in the coordinates z of
	// the rule. Empty if there is none.
	std::vector<double> interpolate(const std::vector<double> &at) const
	{
		const auto wts = interpolation(at);
		if (wts.empty()) return {};
		std::vector<double> out(wts.size(), 0.0);
		for (size_t k = 0; k < wts.size(); k++)
			for (auto &[j, a] : wts[k]) out[k] += a * at[(size_t) j];
		return out;
	}

	// The weights of interpolate(): for each point, (computed point, weight).
	std::vector<std::vector<std::pair<intptr_t, double>>> interpolation(const std::vector<double> &at) const
	{
		const intptr_t K = (intptr_t) rule.w.size();
		const Eigen::PartialPivLU<Eigen::MatrixXd> lu(rule.T);
		std::vector<intptr_t> known;
		std::vector<Eigen::VectorXd> z((size_t) K);
		for (intptr_t k = 0; k < K; k++)
		{
			z[(size_t) k] = lu.solve(rule.theta[(size_t) k] - rule.theta_star);
			if (k < (intptr_t) at.size() && std::isfinite(at[(size_t) k])) known.push_back(k);
		}
		if (known.empty()) return {};
		std::vector<std::vector<std::pair<intptr_t, double>>> out((size_t) K);
		const bool one = rule.theta_star.size() == 1;
		for (intptr_t k = 0; k < K; k++)
		{
			if (one)
			{
				const double zk = z[(size_t) k][0];
				intptr_t lo = -1, hi = -1;
				for (intptr_t j : known)
				{
					const double zj = z[(size_t) j][0];
					if (zj <= zk && (lo < 0 || zj > z[(size_t) lo][0])) lo = j;
					if (zj >= zk && (hi < 0 || zj < z[(size_t) hi][0])) hi = j;
				}
				if (lo >= 0 && hi >= 0 && lo != hi)
				{
					const double t = (zk - z[(size_t) lo][0]) / (z[(size_t) hi][0] - z[(size_t) lo][0]);
					out[(size_t) k] = {{lo, 1.0 - t}, {hi, t}};
				}
				else
					out[(size_t) k] = {{lo >= 0 ? lo : hi, 1.0}};
				continue;
			}
			double best = HUGE_VAL;
			for (intptr_t j : known)
			{
				const double d2 = (z[(size_t) k] - z[(size_t) j]).squaredNorm();
				if (d2 < best) { best = d2; out[(size_t) k] = {{j, 1.0}}; }
			}
		}
		return out;
	}

	// c_k at every point of the rule (empty if it cannot be computed): run()
	// (c alone) at the points that carry 99.9 % of the weight, in order of
	// weight, at most LOO_C_POINTS_MAX of them, with one or two
	// hyperparameters (axis nodes or a lattice: c varies fast in the tail of
	// a variance towards larger values), at the centres of those points
	// otherwise (sampling rules: many points, c smooth over them); then
	// interpolate().
	// With `moments`, the mean shift and covariance of β (see run()) at the
	// points where c was computed (empty elsewhere).
	//
	// The points are independent: `threads` at a time (more than 1 only where
	// log_prior may be called from several threads at once).
	std::vector<double> corrections(std::vector<std::pair<Eigen::VectorXd, Eigen::MatrixXd>> *moments = nullptr,
	                                int threads = 1) const
	{
		const intptr_t K = (intptr_t) rule.w.size();
		std::vector<intptr_t> order;
		double total = 0.0;
		for (intptr_t k = 0; k < K; k++)
			if (rule.w[(size_t) k] > 0.0) { order.push_back(k); total += rule.w[(size_t) k]; }
		if (!(total > 0.0)) return {};
		order_by_weight(order);
		std::vector<intptr_t> bulk;
		double covered = 0.0;
		for (intptr_t k : order)
		{
			if (covered >= 0.999 * total) break;
			bulk.push_back(k);
			covered += rule.w[(size_t) k];
		}
		std::vector<intptr_t> at;
		if (rule.theta_star.size() <= 2)
			at.assign(bulk.begin(), bulk.begin() + std::min<intptr_t>((intptr_t) bulk.size(), LOO_C_POINTS_MAX));
		else
		{
			std::vector<intptr_t> centre_of;
			at = centres(bulk, centre_of);
		}
		std::vector<double> c((size_t) K, std::numeric_limits<double>::quiet_NaN());
		if (moments) moments->assign((size_t) K, {});
		for_each_index(threads, (intptr_t) at.size(), [&](intptr_t a) {
			const intptr_t k = at[(size_t) a];
			c[(size_t) k] = run(k, nullptr, nullptr, moments ? &(*moments)[(size_t) k] : nullptr);
		});
		return interpolate(c);
	}

	// WAIC and LOO from weighted draws of (β, θ) (LooDraws), for the models that
	// have rows which the rule in β does not integrate well enough (see
	// "Sensitive rows" in compute_grid_loo_without_draws).
	//
	// The number of draws: LOO_DRAWS_MAX, less where the likelihood is long to
	// evaluate; 0 (none) for the largest data sets, whose rows have too little
	// weight for the rule to be off by much.
	intptr_t draw_count() const
	{
		const double nodes = group_draw_nodes(lay.q[0]);
		if ((double) n * (double) LOO_DRAWS_MIN > LOO_DRAWS_VALUES) return 0;
		return (intptr_t) std::clamp(LOO_DRAWS_WORK / ((double) n * nodes), (double) LOO_DRAWS_MIN, (double) LOO_DRAWS_MAX);
	}

	// The values from about `count` draws. θ is one of `points`, each with a
	// number of draws in proportion to its weight (two at least), and
	// β = m_k + A_k z with m_k and A_k A_k' the mean and the covariance of β
	// given θ_k, and z from a multivariate t with LOO_DRAWS_DF degrees of
	// freedom, in antithetic pairs. The weight of a draw is the posterior over
	// the density it comes from, up to a constant:
	//
	//   w̃_k / n_k × p(y, β | θ_k) / p̃(y | θ_k) × |A_k| / t(z),
	//
	// with w̃_k the weight of θ_k before the correction c_k (laplace_w), whose
	// p(y | θ_k) is the Laplace approximation p̃, n_k its number of draws, and
	// p(y, β | θ_k) with the effects of every level integrated over by
	// GroupIntegrator. The draws thus stand for the posterior itself, not for
	// the normal approximation of β. `apart`: the rows left out by an integral
	// of their own in the large levels (see above).
	// False if too few of the draws count, or if an integral fails too often.
	// The result does not depend on `threads`: the draws are made beforehand,
	// and the sums taken in their order.
	bool sample(const std::vector<intptr_t> &points, const std::vector<char> &apart, intptr_t count, int threads,
	            LooDraws &out) const
	{
		const double inf = std::numeric_limits<double>::infinity();
		const intptr_t q = lay.q[0], J = lay.J[0];
		if (points.empty() || laplace_w.size() != rule.w.size() || half_log_det.size() != rule.w.size()) return false;
		double total = 0.0;
		for (intptr_t k : points)
		{
			const GridPointResult &r = rule.res[(size_t) k];
			if (r.beta.size() != p || r.u_mode.size() != J * q || r.vcov_beta.rows() != p || !r.vcov_beta.allFinite()
			    || r.sla_delta.size() != p || !(laplace_w[(size_t) k] > 0.0) || !std::isfinite(half_log_det[(size_t) k]))
				return false;
			total += rule.w[(size_t) k];
		}
		if (!(total > 0.0)) return false;

		// The draws, in blocks of one point: the work of a thread.
		struct Block { intptr_t k, first, pairs; double log_share; };
		std::vector<Block> blocks;
		intptr_t S = 0;
		for (intptr_t k : points)
		{
			const intptr_t pairs = std::max<intptr_t>(1, (intptr_t) std::llround(0.5 * (double) count * rule.w[(size_t) k] / total));
			for (intptr_t a = 0; a < pairs; a += LOO_DRAWS_BLOCK)
			{
				const intptr_t m = std::min(LOO_DRAWS_BLOCK, pairs - a);
				blocks.push_back({k, S, m, std::log(laplace_w[(size_t) k] / (2.0 * (double) pairs))});
				S += 2 * m;
			}
		}
		out.count = S;
		Eigen::MatrixXd z(p, S / 2);
		{
			NormalStream normal(LOO_DRAWS_SEED);
			for (intptr_t s = 0; s < S / 2; s++)
			{
				for (intptr_t j = 0; j < p; j++) z(j, s) = normal();
				double chi2 = 0.0;
				for (int c = 0; c < LOO_DRAWS_DF; c++) { const double v = normal(); chi2 += v * v; }
				z.col(s) *= std::sqrt((double) LOO_DRAWS_DF / chi2);
			}
		}
		std::vector<double> lgy((size_t) n, 0.0);
		if (family == "poisson")
			for (intptr_t i = 0; i < n; i++) lgy[(size_t) i] = log_gamma(ym[i] + 1.0);

		std::vector<double> lw((size_t) S, -inf);          // the log weight of each draw
		std::vector<double> t_lp((size_t) (n * S), 0.0);   // log p(y_i | y_g₋ᵢ, β, θ), row by row
		auto run_block = [&](const Block &bl, LooSums &sums) {
			const GridPointResult &r = rule.res[(size_t) bl.k];
			const Eigen::LLT<Eigen::MatrixXd> llt_v(r.vcov_beta.reverse());
			if (llt_v.info() != Eigen::Success) return;
			const Eigen::MatrixXd A = Eigen::MatrixXd(llt_v.matrixL()).reverse();   // as in run()
			const double log_det_a = A.diagonal().array().log().sum();
			const GroupIntegrator gi(lay, ym, n, rule.theta[(size_t) bl.k], family, n_chol, nullptr, nullptr, &lgy);
			// The Laplace approximation of p(y | θ_k), as in run().
			Eigen::VectorXd eta0 = Xm * r.beta;
			if (off_ptr) eta0 += *off_ptr;
			std::vector<Eigen::MatrixXd> dudb((size_t) J);
			double ref = log_prior(r.beta) + half_log_det[(size_t) bl.k];
			for (intptr_t g = 0; g < J && std::isfinite(ref); g++)
				ref += gi.log_integral(members[(size_t) g], -1, eta0, r.u_mode.segment(g * q, q), true, &dudb[(size_t) g], &Xm);
			if (!std::isfinite(ref)) return;
			std::vector<double> is, mom, lep((size_t) n), e1((size_t) n), e2((size_t) n);
			Eigen::VectorXd mode;
			for (intptr_t s = bl.first; s < bl.first + 2 * bl.pairs; s++)
			{
				const Eigen::VectorXd zs = (s % 2 == 0 ? 1.0 : -1.0) * z.col(s / 2);
				const Eigen::VectorXd db = r.sla_delta + A * zs, beta = r.beta + db;
				eta0.noalias() = Xm * beta;
				if (off_ptr) eta0 += *off_ptr;
				double f = log_prior(beta);
				for (intptr_t g = 0; g < J && std::isfinite(f); g++)
				{
					const auto &in = members[(size_t) g];
					const Eigen::VectorXd u0 = r.u_mode.segment(g * q, q) + dudb[(size_t) g] * db;
					const double full = gi.log_integral(in, -1, eta0, u0, false, nullptr, nullptr, &is, &mode, &mom, s + 1);
					f += full;
					if (!std::isfinite(full)) break;
					for (size_t a = 0; a < in.size(); a++)
					{
						const size_t i = (size_t) in[a];
						const double without = (intptr_t) in.size() <= LOO_GROUP_EXACT || apart[i]
						                       ? gi.log_integral(in, in[a], eta0, mode, false, nullptr, nullptr, nullptr, nullptr, nullptr, s + 1) : is[a];
						t_lp[i * (size_t) S + (size_t) s] = full - without;
						lep[i] = mom[3 * a] >= 0.0 ? std::log(mom[3 * a]) : mom[3 * a];   // see log_integral
						e1[i] = mom[3 * a + 1];
						e2[i] = mom[3 * a + 2];
						if (!std::isfinite(without) || !std::isfinite(lep[i]) || !std::isfinite(e2[i])) f = -inf;
					}
				}
				if (!std::isfinite(f)) continue;
				const double l = bl.log_share + f - ref + log_det_a
				                 + 0.5 * double(LOO_DRAWS_DF + p) * std::log1p(zs.squaredNorm() / double(LOO_DRAWS_DF));
				lw[(size_t) s] = l;
				sums.add(l, lep, e1, e2);
			}
		};
		LooSums all((size_t) n);
		const intptr_t B = (intptr_t) blocks.size(), batch = 4 * std::max(threads, 1);
		for (intptr_t b0 = 0; b0 < B; b0 += batch)
		{
			std::vector<LooSums> part((size_t) std::min(batch, B - b0), LooSums((size_t) n));
			for_each_index(threads, (intptr_t) part.size(), [&](intptr_t b) {
				run_block(blocks[(size_t) (b0 + b)], part[(size_t) b]);
			});
			for (const LooSums &sm : part) all.add(sm);
		}

		return loo_from_weighted_draws(lw, t_lp, all, loo_draw_batches(blocks, S, rule.kind == 3, [](const Block &bl) { return bl.k; }),
		                               n, threads, out);
	}
};

// =====================================================================
// The Laplace error of the target with several random terms (binomial,
// Poisson and negative binomial mixed models)
// =====================================================================
//
// With several random terms the effects of one term are still independent
// across its levels given the rest, x = (β, the effects of the other terms):
//
//   p(y, θ) ∝ ∫ exp F(x) dx,   F(x) = log p(x | θ) + Σ_j log L_j(x),
//   L_j(x) = ∫ p(y_j | x, u) N(u; 0, D_a) du   (level j of term a),
//
// and the target p̃(y, θ), the Laplace approximation in (x, u) at the joint
// mode, is the Laplace approximation in x of exp F̃, F̃ with the Laplace value
// L̃_j of each L_j: exp F̃(x̂) (2π)^{m/2} |S|^{-1/2}, S the negative Hessian of
// the log posterior in x with the effects of term a profiled out (the Schur
// complement of their block). TermPass keeps the Laplace approximation in x
// and replaces each L̃_j by L_j, computed with the adaptive rule
// of GroupIntegrator:
//
//   c = [F(x̃) − ½ log|P|] − [F̃(x̂) − ½ log|S|],   x̃ = argmax F,  P = −∇²F(x̃),
//
// so that p(y, θ) ≈ p̃(y, θ) e^c. The derivatives of log L_j are moments under
// the posterior of u given x, on the nodes of the rule (π_c their normalised
// weights, a_i the row of the design of x, s(u) = Σ_i ℓ'_i a_i):
//
//   ∇ log L_j = E[s],   −∇² log L_j = E[Σ_i (−ℓ''_i) a_i a_i'] − Var(s);
//
// under the normal approximation of u these are the terms of S. What is left
// of the Laplace error is that of the integral over x: the coefficients and
// the effects of the other terms, whose levels hold more rows. Term a is the
// term whose correction is the largest at the mode of θ (in a corpus, the
// words: many levels of a few rows, where the Laplace value of a binary
// level is the furthest off).
// The points where c is computed (see TermPass::corrections), the largest x
// (the matrices of TermPass are dense: m = 1,200 takes 0.3 s per point) and
// the memory of the points computed at the same time.
static constexpr intptr_t TERM_POINTS_MAX = 1000;
static constexpr intptr_t TERM_X_MAX = 1500;
static constexpr double TERM_PASS_BYTES = 512.0 * 1024.0 * 1024.0;
// The draws of TermPass::sample: the values they may keep (draws × rows), the
// degrees of freedom of their t (this number plus the size of x), the
// effective sample size per coefficient that the polynomial of
// ratio_polynomial needs, and the variance of the log density of a row under
// the posterior of the effects of its level from which the row is left out by
// an integral of its own, in the levels of at most LOO_GROUP_EXACT rows (below,
// the nodes of the whole level do: LOO-IC changes by 0.001 at most on six
// models, 0.2 without any such integral).
static constexpr double TERM_DRAWS_VALUES = 6.4e7;
static constexpr intptr_t TERM_DRAWS_DF = 30;
static constexpr double TERM_RATIO_ESS = 50.0;
static constexpr double TERM_ROW_VARIANCE = 0.3;

struct TermPass
{
	const HyperRuleOutput &rule;
	const String &family;
	const Eigen::Map<Matrix<double>> &Xm;
	const Eigen::Map<ColVector<double>> &ym;
	const GroupLayout &lay;
	intptr_t n, p, n_chol;
	const Eigen::VectorXd *off_ptr;
	intptr_t a;                   // the term integrated over numerically
	intptr_t m = 0;               // size of x
	std::vector<intptr_t> col0;   // first column in x of the effects of each other term
	std::vector<intptr_t> chol0;  // first Cholesky parameter of each term in θ
	std::vector<std::vector<intptr_t>> members;   // the rows of each level of term a
	std::vector<double> lgy;
	FixedEffectPrior fp;
	Eigen::MatrixXd Lam;          // precision of the prior of β, and Λμ
	Eigen::VectorXd Lam_mu;
	Eigen::MatrixXd scale;        // the coordinates of the points for the polynomials (see scale_coordinates)

	TermPass(const HyperRuleOutput &rule_, const String &family_, const Eigen::Map<Matrix<double>> &Xm_,
	         const Eigen::Map<ColVector<double>> &ym_, const GroupLayout &lay_, intptr_t n_, intptr_t p_, intptr_t n_chol_,
	         const PriorSpec &priors, const Array<String> &coef_names, const Eigen::VectorXd *off_ptr_, intptr_t term)
		: rule(rule_), family(family_), Xm(Xm_), ym(ym_), lay(lay_), n(n_), p(p_), n_chol(n_chol_), off_ptr(off_ptr_),
		  a(term), fp(resolve_fixed_prior(priors, coef_names, p_))
	{
		Lam = Eigen::MatrixXd::Zero(p, p);
		Lam_mu = Eigen::VectorXd::Zero(p);
		fp.add_to(Lam, &Lam_mu);
		col0.assign((size_t) lay.G, -1);
		chol0.assign((size_t) lay.G, 0);
		m = p;
		intptr_t pos = 0;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			chol0[(size_t) g] = pos;
			pos += n_chol_params(lay.q[g]);
			if (g == a) continue;
			col0[(size_t) g] = m;
			m += lay.J[g] * lay.q[g];
		}
		members.resize((size_t) lay.J[a]);
		const auto &idx = *lay.group_indices[a];
		for (intptr_t i = 0; i < n; i++) members[(size_t) idx[i]].push_back(i);
		lgy.assign((size_t) n, 0.0);
		if (family == "poisson")
			for (intptr_t i = 0; i < n; i++) lgy[(size_t) i] = log_gamma(ym[i] + 1.0);
		scale = scale_coordinates();
	}

	static bool eligible(const GroupLayout &lay, const String &family, const PriorSpec *priors, const Array<String> *coef_names)
	{
		if (lay.G < 1 || lay.J_total == 0 || !priors || !coef_names) return false;
		if (family != "binomial" && family != "poisson" && family != "negbin") return false;
		// One term alone where it is large and draws can be made: GroupPass has
		// its corrections at a few points only, which is not enough for 10
		// hyperparameters or more (the log marginal likelihood varied by 0.1
		// over seeds with 4 effects).
		return lay.G >= 2 || (lay.q[0] >= SAMPLED_NODES_FROM && (double) lay.n_obs * (double) LOO_DRAWS_MIN <= TERM_DRAWS_VALUES);
	}

	// What a point θ fixes: the precision of each term's effects, the
	// likelihood and the nodes of the rule over the effects of a level.
	struct At
	{
		std::vector<Eigen::MatrixXd> D_inv;
		EtaLoglik lik;
		intptr_t n_nodes = 1;
		Eigen::MatrixXd U;            // the nodes, one per column
		std::vector<double> lgw;      // the logs of their weights
		At(const TermPass &tp, const Eigen::VectorXd &theta) : lik(EtaLoglik::at(tp.family, theta, tp.n_chol))
		{
			D_inv.resize((size_t) tp.lay.G);
			for (intptr_t g = 0; g < tp.lay.G; g++)
				D_inv[(size_t) g] = cholesky_to_precision(unpack_cholesky(theta.data() + tp.chol0[(size_t) g], tp.lay.q[g]));
			const intptr_t q = tp.lay.q[tp.a];
			if (q >= SAMPLED_NODES_FROM)
			{
				symmetric_nodes(q, U, lgw);
				n_nodes = U.cols();
				return;
			}
			const int m1 = term_gh_nodes(q);
			std::vector<double> gx1, glw1;
			gauss_hermite_prob(m1, gx1, glw1);
			for (intptr_t t = 0; t < q; t++) n_nodes *= m1;
			U.resize(q, n_nodes);
			lgw.assign((size_t) n_nodes, 0.0);
			for (intptr_t c = 0; c < n_nodes; c++)
			{
				intptr_t rest = c;
				for (intptr_t t = 0; t < q; t++)
				{
					const int j = (int) (rest % m1);
					rest /= m1;
					U(t, c) = gx1[(size_t) j];
					lgw[(size_t) c] += glw1[(size_t) j];
				}
			}
		}
	};

	// F at x (false if it cannot be computed), its gradient and P = −∇²F;
	// with `laplace`, F̃ and S instead (no gradient). `modes` (q × levels):
	// where the search of each level's mode starts, and the modes found.
	bool eval(const At &at, const Eigen::VectorXd &x, Eigen::MatrixXd &modes, bool laplace, double &F,
	          Eigen::VectorXd *grad, Eigen::MatrixXd &P) const
	{
		static const double log_2pi = std::log(2.0 * M_PI);
		const intptr_t q = lay.q[a], J = lay.J[a];
		const Eigen::MatrixXd &Da = at.D_inv[(size_t) a];
		// The prior of x.
		F = -fp.nll(x.head(p));
		P = Eigen::MatrixXd::Zero(m, m);
		P.topLeftCorner(p, p) = Lam;
		if (grad)
		{
			*grad = Eigen::VectorXd::Zero(m);
			grad->head(p) = Lam_mu - Lam * x.head(p);
		}
		for (intptr_t g = 0; g < lay.G; g++)
		{
			if (g == a) continue;
			const intptr_t qg = lay.q[g];
			const Eigen::MatrixXd &Dg = at.D_inv[(size_t) g];
			for (intptr_t j = 0; j < lay.J[g]; j++)
			{
				const intptr_t c0 = col0[(size_t) g] + j * qg;
				const Eigen::VectorXd du = Dg * x.segment(c0, qg);
				F -= 0.5 * x.segment(c0, qg).dot(du);
				if (grad) grad->segment(c0, qg) -= du;
				P.block(c0, c0, qg, qg) += Dg;
			}
		}
		// The part of the linear predictor that x gives.
		Eigen::VectorXd eta0 = Xm * x.head(p);
		if (off_ptr) eta0 += *off_ptr;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			if (g == a) continue;
			const auto &idx = *lay.group_indices[g];
			const intptr_t qg = lay.q[g];
			for (intptr_t i = 0; i < n; i++)
			{
				const intptr_t c0 = col0[(size_t) g] + idx[i] * qg;
				for (intptr_t t = 0; t < qg; t++) eta0[i] += lay.Z(g, i, t) * x[c0 + t];
			}
		}
		// The columns of x that the rows of a level touch: those of β, then
		// those of the other terms' levels in the order met.
		std::vector<intptr_t> local((size_t) m, -1), cols;
		for (intptr_t b = 0; b < p; b++) local[(size_t) b] = b;
		intptr_t per_row = p;
		for (intptr_t g = 0; g < lay.G; g++)
			if (g != a) per_row += lay.q[g];
		std::vector<intptr_t> at_col((size_t) per_row);
		std::vector<double> at_val((size_t) per_row);
		Eigen::VectorXd u(q), g_u(q), step(q), un(q);
		Eigen::MatrixXd M(q, q);
		std::vector<double> sc_at, info_at, av;
		for (intptr_t j = 0; j < J; j++)
		{
			const auto &rows = members[(size_t) j];
			const intptr_t nr = (intptr_t) rows.size();
			auto eta_at = [&](intptr_t i, const Eigen::VectorXd &uu) {
				double e = eta0[i];
				for (intptr_t t = 0; t < q; t++) e += lay.Z(a, i, t) * uu[t];
				return e;
			};
			// h, its gradient and M = −∇²h at uu.
			auto h_eval = [&](const Eigen::VectorXd &uu) {
				double v = -0.5 * uu.dot(Da * uu);
				g_u.noalias() = -Da * uu;
				M = Da;
				for (intptr_t i : rows)
				{
					double l, sc, wi;
					at.lik.all(ym[i], eta_at(i, uu), lgy[(size_t) i], l, sc, wi);
					v += l;
					for (intptr_t t1 = 0; t1 < q; t1++)
					{
						const double z1 = lay.Z(a, i, t1);
						g_u[t1] += sc * z1;
						for (intptr_t t2 = 0; t2 < q; t2++) M(t1, t2) += wi * z1 * lay.Z(a, i, t2);
					}
				}
				return v;
			};
			// The mode of h: Newton with step halving (h is concave in u).
			u = modes.col(j);
			double hu = h_eval(u);
			Eigen::LLT<Eigen::MatrixXd> lm(M);
			for (int it = 0; it < 100; it++)
			{
				if (lm.info() != Eigen::Success || !std::isfinite(hu)) return false;
				step = lm.solve(g_u);
				const double dec = g_u.dot(step);
				if (!(dec >= 0.0) || !std::isfinite(dec)) return false;
				if (dec < 1e-10) break;
				double al = 1.0, hn = -std::numeric_limits<double>::infinity();
				for (int k = 0; k < 60; k++)
				{
					un = u + al * step;
					hn = h_eval(un);
					if (hn >= hu - 1e-12 * std::abs(hu)) break;
					al *= 0.5;
				}
				if (!(hn >= hu - 1e-12 * std::abs(hu))) return false;
				u = un;
				hu = hn;
				lm.compute(M);
			}
			if (lm.info() != Eigen::Success) return false;
			modes.col(j) = u;
			double value = hu + 0.5 * double(q) * log_2pi;
			for (intptr_t t = 0; t < q; t++) value -= std::log(lm.matrixLLT()(t, t));

			// The columns of this level.
			cols.clear();
			for (intptr_t i : rows)
				for (intptr_t g = 0; g < lay.G; g++)
				{
					if (g == a) continue;
					const intptr_t c0 = col0[(size_t) g] + (*lay.group_indices[g])[i] * lay.q[g];
					for (intptr_t t = 0; t < lay.q[g]; t++)
						if (local[(size_t) (c0 + t)] < 0)
						{
							local[(size_t) (c0 + t)] = p + (intptr_t) cols.size();
							cols.push_back(c0 + t);
						}
				}
			const intptr_t ns = p + (intptr_t) cols.size();
			// Row i of the design of x in these columns, a_i: its entries, those of
			// β and of one level of each other term. Every sum over the rows is
			// made on them alone: a level of 130 rows can touch 200 columns, and a
			// row 7 of them.
			auto row_entries = [&](intptr_t i) {
				intptr_t e = 0;
				for (intptr_t b = 0; b < p; b++, e++) { at_col[(size_t) e] = b; at_val[(size_t) e] = Xm(i, b); }
				for (intptr_t g = 0; g < lay.G; g++)
				{
					if (g == a) continue;
					const intptr_t c0 = col0[(size_t) g] + (*lay.group_indices[g])[i] * lay.q[g];
					for (intptr_t t = 0; t < lay.q[g]; t++, e++)
					{
						at_col[(size_t) e] = local[(size_t) (c0 + t)];
						at_val[(size_t) e] = lay.Z(g, i, t);
					}
				}
			};
			Eigen::MatrixXd Pl = Eigen::MatrixXd::Zero(ns, ns);
			Eigen::VectorXd gl = Eigen::VectorXd::Zero(ns);
			// Pl += w a_i a_i'.
			auto add_square = [&](double w) {
				for (size_t e2 = 0; e2 < at_col.size(); e2++)
					for (size_t e1 = 0; e1 < at_col.size(); e1++) Pl(at_col[e1], at_col[e2]) += w * at_val[e1] * at_val[e2];
			};
			if (laplace)
			{
				// Σ_i w_i a_i a_i' − K'M⁻¹K, K = Σ_i w_i z_i a_i'.
				Eigen::MatrixXd K = Eigen::MatrixXd::Zero(q, ns);
				for (intptr_t i : rows)
				{
					const double wi = at.lik.info(ym[i], eta_at(i, u));
					row_entries(i);
					add_square(wi);
					for (size_t e = 0; e < at_col.size(); e++)
						for (intptr_t t = 0; t < q; t++) K(t, at_col[e]) += wi * lay.Z(a, i, t) * at_val[e];
				}
				Pl.noalias() -= K.transpose() * lm.solve(K);
			}
			else
			{
				// The nodes u_c = û + L'⁻¹ x_c and their weights π_c.
				const intptr_t nc = at.n_nodes;
				const Eigen::MatrixXd Uc = lm.matrixU().solve(at.U);
				sc_at.assign((size_t) (nr * nc), 0.0);
				info_at.assign((size_t) (nr * nc), 0.0);
				av.assign((size_t) nc, 0.0);
				double amax = -std::numeric_limits<double>::infinity();
				for (intptr_t c = 0; c < nc; c++)
				{
					un = u + Uc.col(c);
					double h = -0.5 * un.dot(Da * un);
					for (intptr_t r = 0; r < nr; r++)
					{
						const intptr_t i = rows[(size_t) r];
						double l;
						at.lik.all(ym[i], eta_at(i, un), lgy[(size_t) i], l, sc_at[(size_t) (r * nc + c)], info_at[(size_t) (r * nc + c)]);
						h += l;
					}
					av[(size_t) c] = at.lgw[(size_t) c] + h - hu + 0.5 * at.U.col(c).squaredNorm();
					amax = std::max(amax, av[(size_t) c]);
				}
				if (!std::isfinite(amax)) return false;
				double sum = 0.0;
				for (intptr_t c = 0; c < nc; c++) { av[(size_t) c] = std::exp(av[(size_t) c] - amax); sum += av[(size_t) c]; }
				value += amax + std::log(sum);
				for (intptr_t c = 0; c < nc; c++) av[(size_t) c] /= sum;
				// E[s], E[Σ_i (−ℓ''_i) a_i a_i'] and Var(s).
				Eigen::MatrixXd Sn = Eigen::MatrixXd::Zero(ns, nc);
				for (intptr_t r = 0; r < nr; r++)
				{
					const intptr_t i = rows[(size_t) r];
					row_entries(i);
					double wbar = 0.0;
					for (intptr_t c = 0; c < nc; c++)
					{
						wbar += av[(size_t) c] * info_at[(size_t) (r * nc + c)];
						for (size_t e = 0; e < at_col.size(); e++) Sn(at_col[e], c) += sc_at[(size_t) (r * nc + c)] * at_val[e];
					}
					add_square(wbar);
				}
				for (intptr_t c = 0; c < nc; c++) gl.noalias() += av[(size_t) c] * Sn.col(c);
				for (intptr_t c = 0; c < nc; c++) Sn.col(c) = std::sqrt(av[(size_t) c]) * (Sn.col(c) - gl);
				Pl.noalias() -= Sn * Sn.transpose();
			}
			F += value;
			// Into x.
			auto col_of = [&](intptr_t l) { return l < p ? l : cols[(size_t) (l - p)]; };
			for (intptr_t l1 = 0; l1 < ns; l1++)
			{
				const intptr_t c1 = col_of(l1);
				if (grad) (*grad)[c1] += gl[l1];
				for (intptr_t l2 = 0; l2 < ns; l2++) P(c1, col_of(l2)) += Pl(l1, l2);
			}
			for (intptr_t c : cols) local[(size_t) c] = -1;
		}
		return std::isfinite(F);
	}

	// x̂ and the modes of the levels of term a at the joint mode of point k.
	bool joint_mode(intptr_t k, Eigen::VectorXd &x, Eigen::MatrixXd &modes) const
	{
		const GridPointResult &r = rule.res[(size_t) k];
		if (r.beta.size() != p || r.u_mode.size() != lay.J_total) return false;
		const intptr_t q = lay.q[a], J = lay.J[a];
		x.resize(m);
		x.head(p) = r.beta;
		for (intptr_t g = 0; g < lay.G; g++)
			if (g != a) x.segment(col0[(size_t) g], lay.J[g] * lay.q[g]) = r.u_mode.segment(lay.offset[g], lay.J[g] * lay.q[g]);
		modes.resize(q, J);
		for (intptr_t j = 0; j < J; j++) modes.col(j) = r.u_mode.segment(lay.offset[a] + j * q, q);
		return true;
	}

	// c at point k (NaN if it cannot be computed).
	double run(intptr_t k) const
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		Eigen::VectorXd x;
		Eigen::MatrixXd modes;
		if (!joint_mode(k, x, modes)) return nan;
		const At at(*this, rule.theta[(size_t) k]);
		// The reference: F̃(x̂) − ½ log|S|.
		double f_ref = 0.0, f = 0.0;
		Eigen::MatrixXd S, P, Pn;
		if (!eval(at, x, modes, true, f_ref, nullptr, S)) return nan;
		Eigen::LLT<Eigen::MatrixXd> ls(S);
		if (ls.info() != Eigen::Success) return nan;
		for (intptr_t t = 0; t < m; t++) f_ref -= std::log(ls.matrixLLT()(t, t));
		// The maximum of F: Newton with step halving from x̂. The gradient and P
		// are moments on the nodes of the rule, not the derivatives of the
		// rule's own value of F: near the maximum a step may fail to raise F by
		// the error of the rule (about 1e-5 in the decrement). The search ends
		// there, as it does on a decrement below 1e-8. The rule of a large term
		// is coarser (symmetric_nodes), and c need not be as close: the draws of
		// sample() then correct it.
		const double enough = lay.q[a] >= SAMPLED_NODES_FROM ? 2.0 : 1e-3;
		Eigen::VectorXd grad, gn, step, xn;
		if (!eval(at, x, modes, false, f, &grad, P)) return nan;
		Eigen::LLT<Eigen::MatrixXd> lp(P);
		Eigen::MatrixXd modes_n;
		for (int it = 0; it < 50; it++)
		{
			if (lp.info() != Eigen::Success) return nan;
			step = lp.solve(grad);
			const double dec = grad.dot(step);
			if (!(dec >= 0.0) || !std::isfinite(dec)) return nan;
			if (dec < 1e-8) break;
			double al = 1.0, fn = -std::numeric_limits<double>::infinity();
			bool ok = false;
			for (int h = 0; h < 30 && !ok; h++, al *= 0.5)
			{
				xn = x + al * step;
				modes_n = modes;
				ok = eval(at, xn, modes_n, false, fn, &gn, Pn) && fn >= f + 1e-4 * al * dec;
				if (!ok && dec < enough) break;
			}
			if (!ok)
			{
				if (dec < enough) break;
				return nan;
			}
			x = xn;
			f = fn;
			grad = gn;
			P = Pn;
			modes = modes_n;
			lp.compute(P);
		}
		if (lp.info() != Eigen::Success) return nan;
		for (intptr_t t = 0; t < m; t++) f -= std::log(lp.matrixLLT()(t, t));
		return f - f_ref;
	}

	// The points, one per column, in the coordinates in which the corrections
	// are polynomials: for each term the SDs of its effects and, for two of them,
	// their covariance over the square root of the product of the SDs; then the
	// dispersion parameter as it is in θ. Each has a mean of 0 and an SD of 1 over
	// the points.
	//
	// Not θ itself: its coordinates are logs of SDs. Where an SD goes to 0 the
	// corrections tend to a constant, and the points go to −∞ there; a polynomial
	// fitted to the other points is wrong by several units, and gave 8 % of the
	// posterior to SDs below 0.1 for 1.3 % in Stan (120 by 119 levels of 5 rows).
	Eigen::MatrixXd scale_coordinates() const
	{
		const intptr_t K = (intptr_t) rule.theta.size(), d = rule.theta_star.size();
		Eigen::MatrixXd out(d, K);
		Eigen::VectorXd mean = Eigen::VectorXd::Zero(d), second = Eigen::VectorXd::Zero(d);
		double total = 0.0;
		for (intptr_t k = 0; k < K; k++)
		{
			const Eigen::VectorXd &th = rule.theta[(size_t) k];
			intptr_t t = 0;
			for (intptr_t g = 0; g < lay.G; g++)
			{
				const Eigen::MatrixXd D = cholesky_to_cov(unpack_cholesky(th.data() + chol0[(size_t) g], lay.q[g]));
				const Eigen::VectorXd sd = D.diagonal().cwiseMax(0.0).cwiseSqrt();
				for (intptr_t i = 0; i < lay.q[g]; i++)
					for (intptr_t j = 0; j <= i; j++)
						out(t++, k) = i == j ? sd[i] : sd[i] * sd[j] > 0.0 ? D(i, j) / std::sqrt(sd[i] * sd[j]) : 0.0;
			}
			for (; t < d; t++) out(t, k) = th[t];
			const double wk = rule.w[(size_t) k];
			if (!(wk > 0.0)) continue;
			mean += wk * out.col(k);
			second += wk * out.col(k).cwiseAbs2();
			total += wk;
		}
		mean /= total;
		const Eigen::VectorXd sd = (second / total - mean.cwiseAbs2()).cwiseMax(1e-20).cwiseSqrt();
		for (intptr_t k = 0; k < K; k++) out.col(k) = (out.col(k) - mean).cwiseQuotient(sd);
		return out;
	}

	// 1, then v_i (degree 1 or 2), then v_i v_j, i ≤ j (degree 2).
	static Eigen::VectorXd polynomial_terms(const Eigen::VectorXd &v, int degree)
	{
		const intptr_t d = v.size();
		Eigen::VectorXd f(degree == 2 ? 1 + d + d * (d + 1) / 2 : degree == 1 ? 1 + d : 1);
		f[0] = 1.0;
		intptr_t t = 1;
		if (degree >= 1)
			for (intptr_t i = 0; i < d; i++) f[t++] = v[i];
		if (degree == 2)
			for (intptr_t i = 0; i < d; i++)
				for (intptr_t j = i; j < d; j++) f[t++] = v[i] * v[j];
		return f;
	}

	// A polynomial (in `scale`) fitted by least squares to c where it is finite (of
	// degree 2 with enough points for its coefficients, else 1, else the
	// mean), at every point. It may leave the range of the values it was
	// fitted to by the width of that range at most (c keeps its trend in the
	// tails, which hold the upper bound of an SD, but a polynomial far from
	// its points gives no weight back to a point far in a tail). Empty without
	// a finite value. `rms`: the root mean square of its residuals.
	std::vector<double> fitted(const std::vector<double> &c, double *rms = nullptr) const
	{
		const intptr_t K = (intptr_t) rule.w.size(), d = rule.theta_star.size();
		std::vector<intptr_t> known;
		for (intptr_t k = 0; k < K; k++)
			if (std::isfinite(c[(size_t) k])) known.push_back(k);
		if (known.empty()) return {};
		const intptr_t n2 = 1 + d + d * (d + 1) / 2, n1 = 1 + d, nk = (intptr_t) known.size();
		const int degree = nk >= n2 + 2 ? 2 : nk >= n1 + 1 ? 1 : 0;
		const intptr_t nf = degree == 2 ? n2 : degree == 1 ? n1 : 1;
		auto features = [&](intptr_t k) { return polynomial_terms(scale.col(k), degree); };
		Eigen::MatrixXd Fm(nk, nf);
		Eigen::VectorXd v(nk);
		double lo = HUGE_VAL, hi = -HUGE_VAL;
		for (intptr_t r = 0; r < nk; r++)
		{
			Fm.row(r) = features(known[(size_t) r]).transpose();
			v[r] = c[(size_t) known[(size_t) r]];
			lo = std::min(lo, v[r]);
			hi = std::max(hi, v[r]);
		}
		const Eigen::VectorXd coef = Fm.colPivHouseholderQr().solve(v);
		if (!coef.allFinite()) return {};
		if (rms) *rms = std::sqrt((Fm * coef - v).squaredNorm() / double(nk));
		std::vector<double> out((size_t) K);
		for (intptr_t k = 0; k < K; k++) out[(size_t) k] = std::clamp(features(k).dot(coef), lo - (hi - lo), hi + (hi - lo));
		return out;
	}

	// What corrections() did, for PHON_DIAG_GRID.
	struct Report
	{
		intptr_t computed = 0, failed = 0;
		double rms = std::numeric_limits<double>::quiet_NaN();   // of the polynomial over the computed points
	};

	// c at every point of the rule (empty if it cannot be computed). c varies
	// by several units over the points (it moves the posterior of an SD by up
	// to a posterior SD), so that the points which carry the weight after the
	// correction are not those which carry it before. So: run() at the points
	// of largest weight, enough to fit the polynomial of fitted(); then, twice,
	// at the points that carry 99.9 % of the weight once it is multiplied by e^c
	// (c from the polynomial where it is not computed yet), at most
	// TERM_POINTS_MAX points in all. The others take the value of the polynomial
	// fitted to the computed ones.
	//
	// Until 2026-12-31 c was computed at 60 points if the polynomial, then in the
	// logs of the SDs, was close to the values of these points, which does not
	// say that it is at the others (see scale_coordinates).
	//
	// The points are independent: `threads` at a time.
	std::vector<double> corrections(int threads, Report *report = nullptr) const
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		const intptr_t K = (intptr_t) rule.w.size(), d = rule.theta_star.size();
		std::vector<double> c((size_t) K, nan);
		std::vector<char> tried((size_t) K, 0);
		intptr_t n_tried = 0;
		// Points by decreasing key, then by index (near ties between points
		// placed symmetrically are broken the same way whatever the rounding).
		auto ordered = [&](const std::vector<double> &logw) {
			std::vector<intptr_t> v;
			for (intptr_t k = 0; k < K; k++)
				if (rule.w[(size_t) k] > 0.0) v.push_back(k);
			auto key = [&](intptr_t k) { return (long long) std::floor(logw[(size_t) k] * 1e6); };
			std::sort(v.begin(), v.end(), [&](intptr_t x, intptr_t y) {
				const long long kx = key(x), ky = key(y);
				return kx != ky ? kx > ky : x < y;
			});
			return v;
		};
		auto compute = [&](const std::vector<intptr_t> &at) {
			for_each_index(threads, (intptr_t) at.size(), [&](intptr_t i) { c[(size_t) at[(size_t) i]] = run(at[(size_t) i]); });
			for (intptr_t k : at) tried[(size_t) k] = 1;
			n_tried += (intptr_t) at.size();
		};
		std::vector<double> logw((size_t) K, -HUGE_VAL);
		for (intptr_t k = 0; k < K; k++)
			if (rule.w[(size_t) k] > 0.0) logw[(size_t) k] = std::log(rule.w[(size_t) k]);
		const std::vector<intptr_t> order = ordered(logw);
		if (order.empty()) return {};
		// The first points.
		const intptr_t n_coef = 1 + d + d * (d + 1) / 2;
		compute(std::vector<intptr_t>(order.begin(),
		                              order.begin() + std::min<intptr_t>((intptr_t) order.size(), std::max<intptr_t>(2 * n_coef, 12))));
		if (!std::isfinite(c[(size_t) order[0]])) return {};
		double rms = nan;
		std::vector<double> fit = fitted(c, &rms);
		if (fit.empty()) return {};
		// The points that carry the weight after the correction.
		for (int pass = 0; pass < 2; pass++)
		{
			std::vector<double> lw2 = logw;
			double top = -HUGE_VAL, total = 0.0;
			for (intptr_t k : order)
			{
				lw2[(size_t) k] += std::isfinite(c[(size_t) k]) ? c[(size_t) k] : fit[(size_t) k];
				top = std::max(top, lw2[(size_t) k]);
			}
			for (intptr_t k : order) total += std::exp(lw2[(size_t) k] - top);
			std::vector<intptr_t> more;
			double covered = 0.0;
			for (intptr_t k : ordered(lw2))
			{
				if (covered >= 0.999 * total || n_tried + (intptr_t) more.size() >= TERM_POINTS_MAX) break;
				covered += std::exp(lw2[(size_t) k] - top);
				if (!tried[(size_t) k]) more.push_back(k);
			}
			if (more.empty()) break;
			compute(more);
			fit = fitted(c, &rms);
			if (fit.empty()) return {};
		}
		if (report) report->rms = rms;
		for (intptr_t k = 0; k < K; k++)
		{
			if (report && tried[(size_t) k]) (std::isfinite(c[(size_t) k]) ? report->computed : report->failed)++;
			if (!std::isfinite(c[(size_t) k])) c[(size_t) k] = fit[(size_t) k];
		}
		return c;
	}

	// The threads that may run at once: each holds a few m × m matrices.
	int lanes(int threads) const
	{
		const double bytes = 6.0 * 8.0 * double(m) * double(m);
		return (int) std::clamp<double>(std::floor(TERM_PASS_BYTES / bytes), 1.0, (double) std::max(threads, 1));
	}

	// The number of draws of sample() (as GroupPass::draw_count, with more
	// values allowed: the normal approximation that takes over where there are
	// no draws is less accurate than the rule of GroupPass); 0: none.
	intptr_t draw_count() const
	{
		const double nodes = group_draw_nodes(lay.q[a]);
		const double most = std::min(LOO_DRAWS_WORK / nodes, TERM_DRAWS_VALUES);
		if ((double) n * (double) LOO_DRAWS_MIN > TERM_DRAWS_VALUES) return 0;
		return (intptr_t) std::clamp(most / (double) n, (double) LOO_DRAWS_MIN, (double) LOO_DRAWS_MAX);
	}

	// What the draws say of the points: for each, the number of its draws and
	// the mean of their ratios ρ (see sample()).
	struct PointRatios
	{
		std::vector<double> mean;
		std::vector<intptr_t> count;
	};

	// WAIC and LOO from about `count` weighted draws of (x, θ), the effects of
	// term a integrated over by GroupIntegrator for each of them. θ is one of
	// `points`, each with a number of draws in proportion to its weight `w` (two
	// at least), and x = m_k + A_k z, with
	//
	//   m_k = x̂ + δ, the mode of x at θ_k and the simplified-Laplace shift of its
	//         mean (sla_delta, u_delta),
	//   A_k A_k' = P(m_k)⁻¹, P = −∇²F (see eval),
	//
	// and z from a multivariate t, in antithetic pairs. The weight of a draw is
	// the posterior over the density it comes from, up to a constant:
	//
	//   w_k / n_k × ρ,   ρ = e^{−c_k} p(y, x | θ_k) / p̃(y | θ_k) × |A_k| / t(z),
	//
	// with c_k the corrections of corrections() that the weights w contain. The
	// mean of ρ at θ_k is the factor by which the Laplace approximation of the
	// integral over x is still off there (`ratios`).
	//
	// The centre matters in many dimensions: with 300 speakers, 9 % of the draws
	// count around the mode of F, 62 % around the mean. So do the tails: with
	// few degrees of freedom, the lengths of the draws of a t vary too much in
	// 300 dimensions; hence m + TERM_DRAWS_DF.
	//
	// What the normal approximation of η_i and its cavity got wrong (the values
	// before, still used where there are no draws): centred on the joint mode
	// of (β, u), which is closer to 0 than the mean, they made the rows that
	// the model predicts well look harder to predict, and, too narrow, those
	// that it predicts badly look easier. The two errors cancel in part: LOO-IC
	// was 2 too low with 8 predictors and 144 rows, 6 to 8 too high with 2,500
	// to 3,000 rows and 16 too high on the schwa corpus (7,787 rows). Centred on
	// the mean alone, the cavity is worse. With the draws, on 24 sets, the error is
	// 0.3 on average and 1.6 at most, in a Poisson model where two terms both have
	// 5 rows per level (test_loo_several.phon has eight of these sets).
	//
	// `apart`: the rows left out by an integral of their own in the large
	// levels (see GroupPass). False as for GroupPass::sample. The result does
	// not depend on `threads`.
	bool sample(const std::vector<intptr_t> &points, const std::vector<double> &w, const std::vector<double> &c,
	            const std::vector<char> &apart, intptr_t count, int threads, LooDraws &out, PointRatios *ratios) const
	{
		const double inf = std::numeric_limits<double>::infinity();
		const intptr_t q = lay.q[a], J = lay.J[a], n_pts = (intptr_t) points.size();
		const double df = double(m + TERM_DRAWS_DF);
		// log of (1 + |z|²/ν)^{−(ν+m)/2} / ((2π)^{m/2} t_ν(z)).
		const double log_t = log_gamma(0.5 * df) + 0.5 * double(m) * std::log(0.5 * df) - log_gamma(0.5 * (df + double(m)));
		double total = 0.0;
		for (intptr_t k : points) total += w[(size_t) k];
		if (!(total > 0.0) || count <= 0) return false;

		// The draws, in blocks of one point: the work of a thread.
		struct Block { intptr_t j, first, pairs; double log_share; };   // j: index in `points`
		std::vector<Block> blocks;
		std::vector<intptr_t> block0;   // the first block of each point
		intptr_t S = 0;
		for (intptr_t j = 0; j < n_pts; j++)
		{
			const double share = w[(size_t) points[(size_t) j]] / total;
			const intptr_t pairs = std::max<intptr_t>(1, (intptr_t) std::llround(0.5 * (double) count * share));
			block0.push_back((intptr_t) blocks.size());
			for (intptr_t b = 0; b < pairs; b += LOO_DRAWS_BLOCK)
			{
				const intptr_t np = std::min(LOO_DRAWS_BLOCK, pairs - b);
				blocks.push_back({j, S, np, std::log(share / (2.0 * (double) pairs))});
				S += 2 * np;
			}
		}
		block0.push_back((intptr_t) blocks.size());
		out.count = S;
		Eigen::MatrixXd z(m, S / 2);
		{
			NormalStream normal(LOO_DRAWS_SEED);
			for (intptr_t s = 0; s < S / 2; s++)
			{
				for (intptr_t j = 0; j < m; j++) z(j, s) = normal();
				double chi2 = 0.0;
				for (intptr_t j = 0; j < m + TERM_DRAWS_DF; j++) { const double v = normal(); chi2 += v * v; }
				z.col(s) *= std::sqrt(df / chi2);
			}
		}

		// Where the draws of a point come from.
		struct Centre
		{
			bool ok = false;
			Eigen::VectorXd x;                // m_k
			Eigen::MatrixXd modes;            // those of the levels of term a at m_k
			Eigen::LLT<Eigen::MatrixXd> P;
			double ref = 0.0;                 // log p̃(y | θ_k) + c_k − log |A_k|, as F is normalised
		};
		auto centre = [&](intptr_t k, Centre &ce) {
			const GridPointResult &r = rule.res[(size_t) k];
			if (r.sla_delta.size() != p || (lay.G > 1 && r.u_delta.size() != lay.J_total) || !std::isfinite(c[(size_t) k])) return;
			const At at(*this, rule.theta[(size_t) k]);
			Eigen::VectorXd x;
			double f = 0.0;
			if (!joint_mode(k, x, ce.modes)) return;
			{
				Eigen::MatrixXd S0;
				if (!eval(at, x, ce.modes, true, f, nullptr, S0)) return;
				ce.P.compute(S0);
				if (ce.P.info() != Eigen::Success) return;
				ce.ref = f + c[(size_t) k] - log_det_half(ce.P);
			}
			x.head(p) += r.sla_delta;
			for (intptr_t g = 0; g < lay.G; g++)
				if (g != a) x.segment(col0[(size_t) g], lay.J[g] * lay.q[g]) += r.u_delta.segment(lay.offset[g], lay.J[g] * lay.q[g]);
			ce.x = x;
			Eigen::VectorXd grad;
			Eigen::MatrixXd P;
			if (!x.allFinite() || !eval(at, x, ce.modes, false, f, &grad, P)) return;
			ce.P.compute(P);
			if (ce.P.info() != Eigen::Success) return;
			ce.ref += log_det_half(ce.P);
			ce.ok = std::isfinite(ce.ref);
		};

		std::vector<double> lw((size_t) S, -inf);          // the log weight of each draw
		std::vector<double> t_lp((size_t) (n * S), 0.0);   // log p(y_i | the rest of its level of term a, x, θ), row by row
		const GroupLayout one = lay.only(a);
		const intptr_t n_chol_a = n_chol_params(q);
		auto run_block = [&](const Block &bl, const Centre &ce, LooSums &sums) {
			if (!ce.ok) return;
			const Eigen::VectorXd &th = rule.theta[(size_t) points[(size_t) bl.j]];
			std::vector<Eigen::MatrixXd> D_inv((size_t) lay.G);
			for (intptr_t g = 0; g < lay.G; g++)
				if (g != a) D_inv[(size_t) g] = cholesky_to_precision(unpack_cholesky(th.data() + chol0[(size_t) g], lay.q[g]));
			// θ for term a alone: its Cholesky parameters, then the dispersion.
			Eigen::VectorXd th_a(n_chol_a + th.size() - n_chol);
			th_a << th.segment(chol0[(size_t) a], n_chol_a), th.tail(th.size() - n_chol);
			const GroupIntegrator gi(one, ym, n, th_a, family, n_chol_a, nullptr, nullptr, &lgy);
			std::vector<double> is, mom, lep((size_t) n), e1((size_t) n), e2((size_t) n);
			Eigen::VectorXd mode, eta0;
			for (intptr_t s = bl.first; s < bl.first + 2 * bl.pairs; s++)
			{
				const Eigen::VectorXd zs = (s % 2 == 0 ? 1.0 : -1.0) * z.col(s / 2);
				const Eigen::VectorXd x = ce.x + ce.P.matrixU().solve(zs);
				double f = -fp.nll(x.head(p));
				eta0.noalias() = Xm * x.head(p);
				if (off_ptr) eta0 += *off_ptr;
				for (intptr_t g = 0; g < lay.G; g++)
				{
					if (g == a) continue;
					const auto &idx = *lay.group_indices[g];
					const intptr_t qg = lay.q[g], c0 = col0[(size_t) g];
					for (intptr_t j = 0; j < lay.J[g]; j++)
						f -= 0.5 * x.segment(c0 + j * qg, qg).dot(D_inv[(size_t) g] * x.segment(c0 + j * qg, qg));
					for (intptr_t i = 0; i < n; i++)
						for (intptr_t t = 0; t < qg; t++) eta0[i] += lay.Z(g, i, t) * x[c0 + idx[i] * qg + t];
				}
				for (intptr_t j = 0; j < J && std::isfinite(f); j++)
				{
					const auto &in = members[(size_t) j];
					const double full = gi.log_integral(in, -1, eta0, ce.modes.col(j), false, nullptr, nullptr, &is, &mode, &mom, s + 1);
					f += full;
					if (!std::isfinite(full)) break;
					for (size_t b = 0; b < in.size(); b++)
					{
						const size_t i = (size_t) in[b];
						const double variance = mom[3 * b + 2] - mom[3 * b + 1] * mom[3 * b + 1];
						const bool alone = apart[i] || ((intptr_t) in.size() <= LOO_GROUP_EXACT && !(variance < TERM_ROW_VARIANCE));
						const double without = alone ? gi.log_integral(in, in[b], eta0, mode, false, nullptr, nullptr, nullptr, nullptr, nullptr, s + 1) : is[b];
						t_lp[i * (size_t) S + (size_t) s] = full - without;
						lep[i] = mom[3 * b] >= 0.0 ? std::log(mom[3 * b]) : mom[3 * b];   // see log_integral
						e1[i] = mom[3 * b + 1];
						e2[i] = mom[3 * b + 2];
						if (!std::isfinite(without) || !std::isfinite(lep[i]) || !std::isfinite(e2[i])) f = -inf;
					}
				}
				if (!std::isfinite(f)) continue;
				lw[(size_t) s] = bl.log_share + f - ce.ref + log_t + 0.5 * (df + double(m)) * std::log1p(zs.squaredNorm() / df);
				sums.add(lw[(size_t) s], lep, e1, e2);
			}
		};

		// The points by batches whose matrices fit in TERM_PASS_BYTES, and their
		// blocks a few per thread at a time.
		LooSums all((size_t) n);
		const intptr_t held = (intptr_t) std::clamp(std::floor(TERM_PASS_BYTES / (8.0 * double(m) * double(m))), 1.0, double(n_pts));
		const intptr_t batch = 4 * std::max(threads, 1);
		for (intptr_t p0 = 0; p0 < n_pts; p0 += held)
		{
			const intptr_t p1 = std::min(n_pts, p0 + held);
			std::vector<Centre> centres((size_t) (p1 - p0));
			for_each_index(lanes(threads), p1 - p0, [&](intptr_t j) { centre(points[(size_t) (p0 + j)], centres[(size_t) j]); });
			for (intptr_t b0 = block0[(size_t) p0]; b0 < block0[(size_t) p1]; b0 += batch)
			{
				std::vector<LooSums> part((size_t) std::min(batch, block0[(size_t) p1] - b0), LooSums((size_t) n));
				for_each_index(threads, (intptr_t) part.size(), [&](intptr_t b) {
					const Block &bl = blocks[(size_t) (b0 + b)];
					run_block(bl, centres[(size_t) (bl.j - p0)], part[(size_t) b]);
				});
				for (const LooSums &sm : part) all.add(sm);
			}
		}
		if (ratios)
		{
			ratios->mean.assign(rule.w.size(), 0.0);
			ratios->count.assign(rule.w.size(), 0);
			for (const Block &bl : blocks)
			{
				const size_t k = (size_t) points[(size_t) bl.j];
				for (intptr_t s = bl.first; s < bl.first + 2 * bl.pairs; s++) ratios->mean[k] += std::exp(lw[(size_t) s] - bl.log_share);
				ratios->count[k] += 2 * bl.pairs;
			}
			for (size_t k = 0; k < ratios->mean.size(); k++)
				if (ratios->count[k] > 0) ratios->mean[k] /= (double) ratios->count[k];
		}
		return loo_from_weighted_draws(lw, t_lp, all, loo_draw_batches(blocks, S, rule.kind == 3, [](const Block &bl) { return bl.j; }),
		                               n, threads, out);
	}

	// log E[ρ | θ_k] at every point of the rule (see sample()), smoothed: each
	// point has a few draws only. e^f is fitted to the means of ρ, f a
	// polynomial in `scale` of degree 2 (1, or a constant, if the draws are worth less than
	// TERM_RATIO_ESS per coefficient), by maximising the likelihood of a gamma
	// variable: its variance is proportional to the square of its mean, as
	// that of ρ. f stays within the range of its values at the points that have
	// draws. Empty if it cannot be fitted.
	std::vector<double> ratio_polynomial(const PointRatios &ratios, double ess) const
	{
		const intptr_t K = (intptr_t) rule.w.size(), d = rule.theta_star.size();
		std::vector<intptr_t> known;
		for (intptr_t k = 0; k < K; k++)
			if (ratios.count[(size_t) k] > 0 && ratios.mean[(size_t) k] > 0.0) known.push_back(k);
		const intptr_t n2 = 1 + d + d * (d + 1) / 2, n1 = 1 + d, nk = (intptr_t) known.size();
		const int degree = nk >= 2 * n2 && ess >= TERM_RATIO_ESS * double(n2) ? 2 : nk >= 2 * n1 && ess >= TERM_RATIO_ESS * double(n1) ? 1 : 0;
		if (known.empty()) return {};
		Eigen::MatrixXd A(nk, degree == 2 ? n2 : degree == 1 ? n1 : 1);
		Eigen::VectorXd r(nk), v(nk);
		for (intptr_t j = 0; j < nk; j++)
		{
			const size_t k = (size_t) known[(size_t) j];
			A.row(j) = polynomial_terms(scale.col((intptr_t) k), degree).transpose();
			r[j] = ratios.mean[k];
			v[j] = (double) ratios.count[k];
		}
		// The minimum of Σ_j v_j (r_j e^{−f_j} + f_j), convex in the coefficients.
		Eigen::VectorXd coef = Eigen::VectorXd::Zero(A.cols());
		coef[0] = std::log(r.dot(v) / v.sum());
		auto value = [&](const Eigen::VectorXd &b) {
			const Eigen::VectorXd f = A * b;
			return (v.array() * (r.array() * (-f.array()).exp() + f.array())).sum();
		};
		double cur = value(coef);
		for (int it = 0; it < 100; it++)
		{
			const Eigen::VectorXd e = (r.array() * (-(A * coef).array()).exp()).matrix();
			const Eigen::VectorXd grad = A.transpose() * (v.array() * (1.0 - e.array())).matrix();
			const Eigen::MatrixXd H = A.transpose() * (v.array() * e.array()).matrix().asDiagonal() * A;
			const Eigen::VectorXd step = H.ldlt().solve(grad);
			if (!step.allFinite()) return {};
			if (grad.dot(step) < 1e-10 * v.sum()) break;
			double t = 1.0, next = value(coef - step);
			for (int h = 0; h < 40 && !(next <= cur); h++) { t *= 0.5; next = value(coef - t * step); }
			if (!(next <= cur)) break;
			coef -= t * step;
			cur = next;
		}
		if (!coef.allFinite()) return {};
		const Eigen::VectorXd at_known = A * coef;
		std::vector<double> out((size_t) K);
		for (intptr_t k = 0; k < K; k++)
			out[(size_t) k] = std::clamp(polynomial_terms(scale.col(k), degree).dot(coef), at_known.minCoeff(), at_known.maxCoeff());
		return out;
	}

	// ½ log |M| from its factor.
	static double log_det_half(const Eigen::LLT<Eigen::MatrixXd> &llt)
	{
		return llt.matrixLLT().diagonal().array().log().sum();
	}
};

// c at every point of the rule from TermPass (empty: none), for the term
// whose correction is the largest at the point of largest weight, among those
// that leave an x of TERM_X_MAX values at most (the matrices of TermPass are
// dense). `used`: the TermPass of that term (null: none); `at_mode`: the correction of
// each term there (NaN: not computed).
static std::vector<double> term_pass_corrections(const HyperRuleOutput &rule, const String &family,
                                                 const Eigen::Map<Matrix<double>> &Xm, const Eigen::Map<ColVector<double>> &ym,
                                                 const GroupLayout &lay, intptr_t n, intptr_t p, intptr_t n_chol,
                                                 const PriorSpec &priors, const Array<String> &coef_names,
                                                 const Eigen::VectorXd *off_ptr, int threads, std::unique_ptr<TermPass> &used,
                                                 std::vector<double> &at_mode, TermPass::Report &report)
{
	intptr_t term = -1;
	used.reset();
	at_mode.assign((size_t) lay.G, std::numeric_limits<double>::quiet_NaN());
	const intptr_t K = (intptr_t) rule.w.size();
	intptr_t kmax = -1;
	for (intptr_t k = 0; k < K; k++)
		if (rule.w[(size_t) k] > 0.0 && (kmax < 0 || rule.w[(size_t) k] > rule.w[(size_t) kmax])) kmax = k;
	if (kmax < 0) return {};
	std::vector<std::unique_ptr<TermPass>> passes((size_t) lay.G);
	for (intptr_t g = 0; g < lay.G; g++)
	{
		intptr_t m = p;
		for (intptr_t h = 0; h < lay.G; h++)
			if (h != g) m += lay.J[h] * lay.q[h];
		if (m > TERM_X_MAX) continue;
		passes[(size_t) g] = std::make_unique<TermPass>(rule, family, Xm, ym, lay, n, p, n_chol, priors, coef_names, off_ptr, g);
	}
	for_each_index(threads, lay.G, [&](intptr_t g) {
		if (passes[(size_t) g]) at_mode[(size_t) g] = passes[(size_t) g]->run(kmax);
	});
	for (intptr_t g = 0; g < lay.G; g++)
		if (std::isfinite(at_mode[(size_t) g]) && (term < 0 || std::abs(at_mode[(size_t) g]) > std::abs(at_mode[(size_t) term])))
			term = g;
	if (term < 0) return {};
	used = std::move(passes[(size_t) term]);
	return used->corrections(used->lanes(threads), &report);
}

// The points of the rule in many dimensions are taken from a sample, whose own
// error adds to that of their number: the factor of a standard error that comes
// from the points alone.
static double source_error_factor(const HyperRuleOutput *rule)
{
	if (!rule || !std::isfinite(rule->source_ess)) return 1.0;
	double squares = 0.0;
	for (double v : rule->w) squares += v * v;
	return std::sqrt(1.0 + 1.0 / (squares * rule->source_ess));
}

// WAIC and LOO from the values of every row (the log of its predictive density,
// its p_waic and its elpd_loo), and the Pareto k if they come from `draws`.
// `error`: the Monte Carlo standard error of LOO-IC.
static void write_loo_rows(Model &model, const std::vector<double> &lppd_i, const std::vector<double> &pw_i,
                           const std::vector<double> &loo_i, const LooDraws *draws, double error)
{
	const intptr_t n = (intptr_t) lppd_i.size();
	// Totals and standard errors, as compute_waic_from_loglik and
	// compute_loo_from_loglik.
	double lppd = 0, pw = 0, elpd_loo = 0;
	for (intptr_t i = 0; i < n; i++)
	{
		lppd += lppd_i[(size_t) i];
		pw += pw_i[(size_t) i];
		elpd_loo += loo_i[(size_t) i];
	}
	auto sd_n = [&](auto f) {
		double mean = 0;
		for (intptr_t i = 0; i < n; i++) mean += f(i);
		mean /= (double) n;
		double var = 0;
		for (intptr_t i = 0; i < n; i++) { const double d = f(i) - mean; var += d * d; }
		return std::sqrt((double) n * var / (double) (n - 1));
	};
	model.waic = -2.0 * (lppd - pw);
	model.p_waic = pw;
	model.lppd = lppd;
	model.se_waic = sd_n([&](intptr_t i) { return 2.0 * (lppd_i[(size_t) i] - pw_i[(size_t) i]); });
	model.loo_ic = -2.0 * elpd_loo;
	model.p_loo = lppd - elpd_loo;
	model.se_loo = 2.0 * sd_n([&](intptr_t i) { return loo_i[(size_t) i]; });
	model.mcse_loo = error;
	model.elpd_i.resize(n);
	model.p_waic_i.resize(n);
	model.elpd_loo_i.resize(n);
	for (intptr_t i = 0; i < n; i++)
	{
		model.elpd_i[i] = lppd_i[(size_t) i] - pw_i[(size_t) i];
		model.p_waic_i[i] = pw_i[(size_t) i];
		model.elpd_loo_i[i] = loo_i[(size_t) i];
	}
	// The Pareto k of the draws; without draws, none.
	model.pareto_k = Array<double>();
	model.pareto_k_threshold = std::numeric_limits<double>::quiet_NaN();
	if (draws)
	{
		model.pareto_k.resize(n);
		for (intptr_t i = 0; i < n; i++) model.pareto_k[i] = draws->k[(size_t) i];
		model.pareto_k_threshold = draws->threshold;
	}
}

// The same from draws: no observation flagged.
static void write_loo_draws(Model &model, const LooDraws &draws, double error)
{
	const size_t n = draws.lp.size();
	std::vector<double> pw(n);
	for (size_t i = 0; i < n; i++) pw[i] = std::max(draws.e2[i] - draws.e1[i] * draws.e1[i], 0.0);
	model.loo_flagged = Array<double>();
	write_loo_rows(model, draws.lep, pw, draws.lp, &draws, error);
	static const bool diag = []() {
		const char *e = std::getenv("PHON_DIAG_LOO");
		return e && e[0] && e[0] != '0';
	}();
	for (size_t i = 0; diag && i < n; i++)
		std::fprintf(stderr, "PHON_DIAG_LOO %ld elpd_loo %.6f lppd %.6f p_waic %.6f k %.3f\n", (long) i + 1, draws.lp[i],
		             draws.lep[i], pw[i], draws.k[i]);
}

// The rows `rows` (those allowed by row_out.most, in this order) integrated again (LooRowOut): their
// elpd_loo in `elpd`, and which of them could be.
struct LooAgain
{
	std::vector<char> row;
	intptr_t count = 0;
	double error = 0;   // the standard error that they leave in LOO-IC
};
static LooAgain integrate_rows_again(const LooRowOut &row_out, std::vector<intptr_t> rows, std::vector<double> &elpd,
                                     const std::function<double(intptr_t)> &dist)
{
	LooAgain out;
	out.row.assign(elpd.size(), 0);
	static const bool diag = []() {
		const char *e = std::getenv("PHON_DIAG_LOO");
		return e && e[0] && e[0] != '0';
	}();
	const long asked = (long) rows.size();
	if ((intptr_t) rows.size() > row_out.most) rows.resize((size_t) row_out.most);
	if (rows.empty()) return out;
	const auto t0 = std::chrono::steady_clock::now();
	const double se_full = row_out.begin ? row_out.begin() : 0.0;
	if (!std::isfinite(se_full)) return out;
	std::vector<double> value(rows.size()), se(rows.size());
	std::vector<char> ok(rows.size(), 0);
	const bool over_rows = (intptr_t) rows.size() >= row_out.threads;
	for_each_index(over_rows ? row_out.threads : 1, (intptr_t) rows.size(), [&](intptr_t a) {
		const size_t aa = (size_t) a;
		ok[aa] = row_out.value(rows[aa], dist(rows[aa]), over_rows ? 1 : row_out.threads, value[aa], se[aa]);
	});
	double squares = 0.0;
	for (size_t a = 0; a < rows.size(); a++)
	{
		if (!ok[a]) continue;
		const size_t i = (size_t) rows[a];
		if (diag) std::fprintf(stderr, "PHON_DIAG_LOO again %ld: %.5f -> %.5f (se %.5f)\n", (long) i + 1, elpd[i], value[a], se[a]);
		elpd[i] = value[a];
		out.row[i] = 1;
		out.count++;
		squares += se[a] * se[a];
	}
	const double m = (double) out.count;
	out.error = 2.0 * std::sqrt(squares + m * m * se_full * se_full);
	if (diag)
		std::fprintf(stderr, "PHON_DIAG_LOO %ld rows integrated again (%ld asked, %ld allowed) in %.3f s\n", (long) out.count, asked, (long) row_out.most,
		             std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
	return out;
}

// Fills WAIC, LOO and their diagnostics from the points of the rule (see
// above). False, with the model untouched, if a point with a weight has no
// moments of η (the caller then draws).
static bool compute_grid_loo_without_draws(
	Model &model,
	const std::vector<GridPointResult> &results,
	const std::vector<double> &w,
	const std::vector<Eigen::VectorXd> &thetas,
	const Eigen::Map<ColVector<double>> &ym,
	intptr_t n, intptr_t n_chol,
	const String &family,
	const std::function<GridPointResult(intptr_t k)> &refill = nullptr,
	const GroupPass *gp = nullptr,
	int threads = 1,
	const HyperRuleOutput *rule = nullptr,
	const LooRowOut *row_out = nullptr,
	const LooDraws *given = nullptr)   // the draws of TermPass: the values of every row come from them
{
	constexpr double ninf = -std::numeric_limits<double>::infinity();
	const intptr_t K = (intptr_t) results.size();
	if (n < 2 || K == 0 || (intptr_t) w.size() != K) return false;
	const bool gaussian = family == "gaussian";
	static const double log_2pi = std::log(2.0 * M_PI);

	std::vector<double> gx, glw;
	gauss_hermite_prob(LOO_GH_NODES, gx, glw);
	const int m_gh = LOO_GH_NODES;

	std::vector<double> lgy((size_t) n, 0.0);
	if (family == "poisson")
		for (intptr_t i = 0; i < n; i++) lgy[(size_t) i] = log_gamma(ym[i] + 1.0);

	// Per observation, over the points: log Σ w E[p], Σ w E[ℓ], Σ w E[ℓ²],
	// log Σ w/p, log Σ (w/p)², Σ w v w_site; per point: the weight.
	std::vector<double> acc_lp((size_t) n, ninf), acc_e1((size_t) n, 0.0), acc_e2((size_t) n, 0.0);
	std::vector<double> acc_inv((size_t) n, ninf), acc_inv2((size_t) n, ninf), acc_share((size_t) n, 0.0);
	std::vector<double> acc_dist((size_t) n, 0.0);
	// On a lattice: Σ w/p (its log) over the points at its edge, where the density is below e^-5 times its
	// maximum (0.7 % of the mass of a normal posterior).
	const bool lattice = rule && (rule->kind == 1 || rule->kind == 2) && row_out;
	std::vector<double> acc_edge(lattice ? (size_t) n : 0, ninf);
	const double edge_w = lattice ? *std::max_element(w.begin(), w.end()) * std::exp(-5.0) : 0.0;
	double sum_w = 0.0, sum_w2 = 0.0;
	intptr_t n_floor = 0;
	// Beta and Student-t families, whose log density is not concave: the weight of the points at which the
	// other rows alone have no normal approximation (1 − v w ≤ 0, for an outlier to which the mode clings).
	// Such a point says nothing about the posterior without the row, and is left out of its sums; with a
	// variance set to a large value, as before, one of them made LOO-IC 1e6 to 6e9.
	const bool concave = family != "beta" && family != "student";
	std::vector<double> acc_none((size_t) n, 0.0);
	// Where the points were sampled, the sums of w and of w/p (its log) by
	// batch, for the Monte Carlo error (LooBatches); every 32nd point in turn
	// is in the same batch.
	const bool sampled = rule && rule->kind == 3;
	constexpr intptr_t B = LooBatches::COUNT;
	double batch_w[B] = {};
	std::vector<double> batch_inv(sampled ? (size_t) (n * B) : 0, ninf);
	// With GroupPass: the points that carry 99.9 % of the weight (the bulk),
	// where its values replace those of the cavity, row by row where they
	// could be computed; the others keep the cavity's.
	std::vector<char> bulk((size_t) K, 0);
	std::vector<char> corrected((size_t) n, gp ? 1 : 0);   // the group values at every point of the bulk
	std::vector<double> acc_spread((size_t) n, 0.0);
	if (gp)
	{
		std::vector<intptr_t> order;
		double total = 0.0;
		for (intptr_t k = 0; k < K; k++)
			if (w[(size_t) k] > 0.0) { order.push_back(k); total += w[(size_t) k]; }
		gp->order_by_weight(order);
		double covered = 0.0;
		for (intptr_t k : order)
		{
			if (covered >= 0.999 * total) break;
			bulk[(size_t) k] = 1;
			covered += w[(size_t) k];
		}
	}

	// The points in turn. With GroupPass the weight of a point is
	// w_k e^{c_k − c_0}, the posterior of θ with the correction of the log
	// marginal likelihood (c_0 that of the first centre); the summaries of
	// the fit keep w_k.
	//
	// GroupPass runs at a few points of the bulk only, the centres (GroupPass::
	// centres(): in order of weight, each at least LOO_CENTRE_SPACING from
	// the others in the coordinates z of the rule, at most LOO_CENTRES_MAX).
	// Every point of the bulk takes, row by row, the differences between the
	// values of GroupPass and those of the cavity at its nearest centre (they
	// vary slowly with θ); c_k, which varies faster, is computed at more
	// points (below).
	std::vector<intptr_t> visit, centres, centre_of((size_t) K, -1);
	if (gp)
	{
		std::vector<intptr_t> order;
		for (intptr_t k = 0; k < K; k++)
			if (bulk[(size_t) k]) order.push_back(k);
		gp->order_by_weight(order);
		centres = gp->centres(order, centre_of);
	}
	for (intptr_t k = 0; k < K; k++)
		if (w[(size_t) k] > 0.0) visit.push_back(k);

	// The cavity of every row at the point k (evaluated again if its moments
	// were dropped): lp, lep, e1, e2, share, dist. It depends on that point
	// alone, so the points are taken `threads` at a time (the group integrals
	// of the centres, then every point by batches), and their rows are added
	// up afterwards in the order of the points: the sums are those of a loop
	// over the points, whatever the number of threads. `threads` is more than
	// 1 only where `refill` and `gp` may be called from several threads at once.
	struct Cavity
	{
		std::vector<double> lp, lep, e1, e2, share, dist;
		std::vector<char> none;
		intptr_t n_floor = 0;
	};
	auto cavity_at = [&](intptr_t k, Cavity &cv) -> bool {
		for (auto *v : {&cv.lp, &cv.lep, &cv.e1, &cv.e2, &cv.share, &cv.dist}) v->resize((size_t) n);
		cv.none.assign((size_t) n, 0);
		cv.n_floor = 0;
		GridPointResult again;
		std::vector<double> a((size_t) m_gh), ll((size_t) m_gh);
		const GridPointResult *r = &results[(size_t) k];
		if (r->eta_var.size() != n || r->eta_mean.size() != n || (!gaussian && r->site_w.size() != n))
		{
			if (!refill) return false;
			again = refill(k);
			r = &again;
			if (r->eta_var.size() != n || r->eta_mean.size() != n || (!gaussian && r->site_w.size() != n)) return false;
		}
		const Eigen::VectorXd &th = thetas[(size_t) k];
		const double s2 = gaussian ? std::exp(2.0 * th[n_chol]) : 0.0;
		const EtaLoglik lik = EtaLoglik::at(family, th, n_chol);
		for (intptr_t i = 0; i < n; i++)
		{
			const size_t ii = (size_t) i;
			const double m = r->eta_mean[i], y = ym[i];
			const double v = std::max(r->eta_var[i], 0.0);
			if (gaussian)
			{
				// η | y, θ ~ N(m, v); y_i | η ~ N(η, s2). Cavity: y_i | y₋ᵢ ~
				// N(m₋, v₋ + s2) with v₋ + s2 = s2²/d, y − m₋ = (y − m) s2/d, d = s2 − v.
				cv.share[ii] = v / s2;
				double d = s2 - v;
				if (!(d > 1e-12 * s2)) { d = 1e-12 * s2; cv.n_floor++; }
				const double res = y - m;
				cv.dist[ii] = res / std::sqrt(d);
				cv.lp[ii] = -0.5 * log_2pi - std::log(s2) + 0.5 * std::log(d) - 0.5 * res * res / d;
				cv.lep[ii] = -0.5 * (log_2pi + std::log(v + s2)) - 0.5 * res * res / (v + s2);
				const double e1 = -0.5 * (log_2pi + std::log(s2)) - (res * res + v) / (2.0 * s2);
				const double var_l = (v * v + 2.0 * v * res * res) / (2.0 * s2 * s2);
				cv.e1[ii] = e1;
				cv.e2[ii] = var_l + e1 * e1;
				continue;
			}
			if (!(v > 1e-300))
			{
				// A row of zeros in the design (y ~ 0 + x at x = 0): η is known given θ, and leaving y_i
				// out changes nothing. The formulas below divide by v (external audit of 2026-12-26,
				// finding 08).
				const double l = lik(y, m, lgy[ii]);
				cv.share[ii] = cv.dist[ii] = 0.0;
				cv.lp[ii] = cv.lep[ii] = cv.e1[ii] = l;
				cv.e2[ii] = l * l;
				continue;
			}
			const double ws = r->site_w[i];
			cv.share[ii] = v * ws;
			double one = 1.0 - v * ws;
			if (!(one > 1e-10)) { one = 1e-10; cv.n_floor++; cv.none[ii] = !concave; }
			const double vm = v / one, sc = lik.score(y, m), mm = m - vm * sc;
			cv.dist[ii] = sc * std::sqrt(vm);
			const double sv = std::sqrt(v);
			// a_j = log g_j + log N(η_j; m₋, v₋) − log N(η_j; m, v) + ℓ(η_j), η_j = m + √v x_j.
			const double base = -0.5 * std::log(vm / std::max(v, 1e-300));
			double amax = ninf;
			for (int j = 0; j < m_gh; j++)
			{
				const double x = gx[(size_t) j], eta = m + sv * x, dm = eta - mm;
				ll[(size_t) j] = lik(y, eta, lgy[ii]);
				a[(size_t) j] = glw[(size_t) j] + base - 0.5 * dm * dm / vm + 0.5 * x * x + ll[(size_t) j];
				amax = std::max(amax, a[(size_t) j]);
			}
			double s0 = 0.0, sp = 0.0, s1 = 0.0, s2l = 0.0;
			double lmax = ninf;
			for (int j = 0; j < m_gh; j++) lmax = std::max(lmax, ll[(size_t) j]);
			for (int j = 0; j < m_gh; j++)
			{
				const double e = std::exp(a[(size_t) j] - amax);
				s0 += e;
				sp += e * std::exp(ll[(size_t) j] - lmax);
				s1 += e * ll[(size_t) j];
				s2l += e * ll[(size_t) j] * ll[(size_t) j];
			}
			cv.lp[ii] = amax + std::log(s0);
			cv.lep[ii] = lmax + std::log(sp / s0);
			cv.e1[ii] = s1 / s0;
			cv.e2[ii] = s2l / s0;
		}
		return true;
	};

	static const bool diag = []() {
		const char *e = std::getenv("PHON_DIAG_LOO");
		return e && e[0] && e[0] != '0';
	}();

	// 1. The centres: c_k and the differences, group − cavity, row by row.
	struct Centre
	{
		std::vector<double> d_lp, d_lep, d_e1, d_e2, spread;
		std::vector<char> ok;
	};
	std::vector<Centre> cdata(centres.size());
	std::vector<intptr_t> centre_index((size_t) K, -1);
	std::vector<double> c_at((size_t) K, std::numeric_limits<double>::quiet_NaN());
	double t_group = 0.0;
	for (size_t j = 0; j < centres.size(); j++) centre_index[(size_t) centres[j]] = (intptr_t) j;
	std::vector<char> centre_failed(centres.size(), 0);
	std::vector<double> centre_seconds(centres.size(), 0.0);
	std::vector<intptr_t> centre_floor(centres.size(), 0);
	for_each_index(threads, (intptr_t) centres.size(), [&](intptr_t jj) {
		const size_t j = (size_t) jj;
		const intptr_t k = centres[j];
		Cavity cv;
		if (!cavity_at(k, cv)) { centre_failed[j] = 1; return; }
		centre_floor[j] = cv.n_floor;
		GroupPass::Rows grp;
		const auto t_g = std::chrono::steady_clock::now();
		c_at[(size_t) k] = gp->run(k, &cv.dist, &grp);
		centre_seconds[j] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_g).count();
		Centre &cd = cdata[j];
		cd.ok.assign((size_t) n, 0);
		for (auto *v : {&cd.d_lp, &cd.d_lep, &cd.d_e1, &cd.d_e2, &cd.spread}) v->assign((size_t) n, 0.0);
		for (intptr_t i = 0; i < n; i++)
		{
			const size_t ii = (size_t) i;
			if (!std::isfinite(grp.lp[ii]) || !std::isfinite(grp.lep[ii])) continue;
			cd.d_lp[ii] = grp.lp[ii] - cv.lp[ii];
			cd.d_lep[ii] = grp.lep[ii] - cv.lep[ii];   // both on the log scale
			cd.d_e1[ii] = grp.e1[ii] - cv.e1[ii];
			cd.d_e2[ii] = grp.e2[ii] - cv.e2[ii];
			cd.spread[ii] = grp.spread[ii];
			cd.ok[ii] = 1;
		}
	});
	for (size_t j = 0; j < centres.size(); j++)
	{
		if (centre_failed[j]) return false;
		const intptr_t k = centres[j];
		n_floor += centre_floor[j];
		t_group += centre_seconds[j];
		if (diag)
			std::fprintf(stderr, "PHON_DIAG_LOO centre %ld: theta[0] %.6f weight %.4g c %.6f\n", (long) k, thetas[(size_t) k][0],
			             w[(size_t) k], c_at[(size_t) k]);
	}

	// The coordinates of the centres with one hyperparameter (for the
	// interpolation of their differences below).
	std::vector<double> centres_z;
	if (gp && !thetas.empty() && thetas[0].size() == 1)
		for (intptr_t c : centres) centres_z.push_back(gp->zcoord(c)[0]);

	// The weights w are those of the posterior of θ corrected by c_k already
	// (reweight_rule, before the summaries of the fit; fix batch 25b).

	// 3. Every point.
	// A batch holds the cavities of its points: HYPER_BATCH_BYTES at most, one
	// point at a time on one thread.
	const intptr_t batch = threads <= 1 ? 1
	                       : (intptr_t) std::clamp(std::floor(HYPER_BATCH_BYTES / (48.0 * (double) n)), 1.0, 4.0 * (double) threads);
	std::vector<Cavity> cavities((size_t) batch);
	std::vector<char> cavity_ok((size_t) batch, 0);
	for (size_t v0 = 0; v0 < visit.size(); v0 += (size_t) batch)
	{
		const size_t v1 = std::min(visit.size(), v0 + (size_t) batch);
		for_each_index(threads, (intptr_t) (v1 - v0), [&](intptr_t b) {
			cavity_ok[(size_t) b] = cavity_at(visit[v0 + (size_t) b], cavities[(size_t) b]) ? 1 : 0;
		});
		for (size_t v = v0; v < v1; v++)
		{
			if (!cavity_ok[v - v0]) return false;
			const intptr_t k = visit[v];
			const Cavity &cv = cavities[v - v0];
			n_floor += cv.n_floor;
			const double lwk = std::log(w[(size_t) k]);
			const double wk = w[(size_t) k];
			sum_w += wk;
			sum_w2 += wk * wk;
			const size_t in_batch = v % (size_t) B;
			batch_w[in_batch] += wk;
			// The differences of the nearest centre; with one hyperparameter,
			// interpolated linearly in z between the two centres on either side
			// (cd and cd2, weights 1 − lambda and lambda).
			const Centre *cd = (gp && bulk[(size_t) k] && centre_of[(size_t) k] >= 0)
			                   ? &cdata[(size_t) centre_index[(size_t) centre_of[(size_t) k]]] : nullptr;
			const Centre *cd2 = nullptr;
			double lambda = 0.0;
			if (cd && centres_z.size() == centres.size() && centres.size() >= 2)
			{
				const double zk = gp->zcoord(k)[0];
				intptr_t lo = -1, hi = -1;
				for (size_t j = 0; j < centres.size(); j++)
				{
					if (centres_z[j] <= zk && (lo < 0 || centres_z[j] > centres_z[(size_t) lo])) lo = (intptr_t) j;
					if (centres_z[j] >= zk && (hi < 0 || centres_z[j] < centres_z[(size_t) hi])) hi = (intptr_t) j;
				}
				if (lo >= 0 && hi >= 0 && lo != hi)
				{
					cd = &cdata[(size_t) lo];
					cd2 = &cdata[(size_t) hi];
					lambda = (zk - centres_z[(size_t) lo]) / (centres_z[(size_t) hi] - centres_z[(size_t) lo]);
				}
			}
			auto add_row = [&](intptr_t i) {
				const size_t ii = (size_t) i;
				double lp = cv.lp[ii], lep = cv.lep[ii], e1 = cv.e1[ii], e2 = cv.e2[ii];
				const Centre *a1 = cd, *a2 = cd2;
				double l2 = lambda;
				if (a1 && a2 && (!a1->ok[ii] || !a2->ok[ii]))
				{
					// One side only: the nearest that has the row.
					if (!a1->ok[ii]) a1 = a2;
					a2 = nullptr;
				}
				if (a1 && a1->ok[ii])
				{
					const double l1 = a2 ? 1.0 - l2 : 1.0;
					lp += l1 * a1->d_lp[ii] + (a2 ? l2 * a2->d_lp[ii] : 0.0);
					lep += l1 * a1->d_lep[ii] + (a2 ? l2 * a2->d_lep[ii] : 0.0);
					e1 += l1 * a1->d_e1[ii] + (a2 ? l2 * a2->d_e1[ii] : 0.0);
					e2 += l1 * a1->d_e2[ii] + (a2 ? l2 * a2->d_e2[ii] : 0.0);
					acc_spread[ii] += wk * (l1 * a1->spread[ii] + (a2 ? l2 * a2->spread[ii] : 0.0));
				}
				else if (a1)
					corrected[ii] = 0;
				acc_lp[ii] = log_add_exp(acc_lp[ii], lwk + lep);
				acc_e1[ii] += wk * e1;
				acc_e2[ii] += wk * e2;
				acc_share[ii] += wk * cv.share[ii];
				acc_dist[ii] += wk * cv.dist[ii];
				if (cv.none[ii]) { acc_none[ii] += wk; return; }
				acc_inv[ii] = log_add_exp(acc_inv[ii], lwk - lp);
				acc_inv2[ii] = log_add_exp(acc_inv2[ii], 2.0 * (lwk - lp));
				if (sampled) batch_inv[ii * (size_t) B + in_batch] = log_add_exp(batch_inv[ii * (size_t) B + in_batch], lwk - lp);
				if (lattice && wk < edge_w) acc_edge[ii] = log_add_exp(acc_edge[ii], lwk - lp);
			};
			// Each row has its own sums: blocks of rows on the threads.
			constexpr intptr_t BLOCK = 2048;
			for_each_index(n >= 2 * BLOCK ? threads : 1, (n + BLOCK - 1) / BLOCK, [&](intptr_t b) {
				for (intptr_t i = b * BLOCK; i < std::min(n, (b + 1) * BLOCK); i++) add_row(i);
			});
		}
	}
	if (!(sum_w > 0.0)) return false;

	// The spread of the group values, for the flags.
	std::vector<double> spread_i((size_t) n, 0.0);
	if (gp)
		for (intptr_t i = 0; i < n; i++) spread_i[(size_t) i] = acc_spread[(size_t) i] / sum_w;

	const double lsw = std::log(sum_w);
	const double ess_w = sum_w * sum_w / sum_w2;
	std::vector<double> lppd_i((size_t) n), pw_i((size_t) n), loo_i((size_t) n), share_i((size_t) n), ess_i((size_t) n);
	for (intptr_t i = 0; i < n; i++)
	{
		const size_t ii = (size_t) i;
		lppd_i[ii] = acc_lp[ii] - lsw;
		const double m1 = acc_e1[ii] / sum_w, m2 = acc_e2[ii] / sum_w;
		pw_i[ii] = std::max(m2 - m1 * m1, 0.0);
		const double with = sum_w - acc_none[ii];   // the weight of the points that have a cavity
		loo_i[ii] = with > 0.0 ? std::log(with) - acc_inv[ii] : std::numeric_limits<double>::quiet_NaN();
		share_i[ii] = acc_share[ii] / sum_w;
		// Effective number of the reweighted points, relative to that of the points.
		ess_i[ii] = std::exp(2.0 * acc_inv[ii] - acc_inv2[ii]) / ess_w;
		if (!std::isfinite(loo_i[ii]) && acc_none[ii] > 0.0)
		{
			// No point has a cavity: the value of WAIC, flagged unless the row is integrated again.
			loo_i[ii] = lppd_i[ii] - pw_i[ii];
			ess_i[ii] = 0.0;
		}
	}
	// Sensitive rows. 1/p(y_i | y_g₋ᵢ, β, θ) grows exponentially with β where
	// the model predicts y_i badly, and the points of the rule in β do not
	// reach far enough to integrate it: E[1/p] came out too low, and LOO-IC and
	// WAIC too low with it, always in this direction and with no row flagged.
	// Measured on logistic models with (1 | g) against exact values, the error
	// of LOO-IC was -0.3 with 2 predictors and 130 rows, -2 to -3 with 6, -5 to
	// -7 with 9, and still -1.6 and -0.3 with 6 predictors on 400 and 3000 rows:
	// enough to favour the model with the more predictors, or the one with the
	// random effects over the one without, whose LOO comes from weighted draws
	// (glm_weighted_waic_loo). If a row is sensitive (the spread of its log
	// density over the points in β above LOO_SPREAD_DRAWS), the criteria of every
	// row come from weighted draws of the posterior instead (GroupPass::sample),
	// with their Pareto k in place of the flags. On the same models and on
	// Poisson, negative binomial and random-slope ones, GAMs included, the
	// error is then within 0.25 (test_loo_mixed.phon). Of every row: the values
	// of the rule for the insensitive rows are off by a little in the other
	// direction, and mixing the two left up to 0.9. Below the threshold the two
	// differ by less than 0.05.
	std::optional<LooDraws> draws;
	if (gp && *std::max_element(spread_i.begin(), spread_i.end()) > LOO_SPREAD_DRAWS && gp->draw_count() > 0)
	{
		std::vector<intptr_t> points;
		for (intptr_t k = 0; k < K; k++)
			if (bulk[(size_t) k]) points.push_back(k);
		std::vector<char> apart((size_t) n, 0);
		for (intptr_t i = 0; i < n; i++) apart[(size_t) i] = std::abs(acc_dist[(size_t) i] / sum_w) > LOO_DIST_MAX;
		const auto t_d = std::chrono::steady_clock::now();
		draws.emplace();
		const bool ok = gp->sample(points, apart, gp->draw_count(), threads, *draws);
		if (diag)
			std::fprintf(stderr, "PHON_DIAG_LOO %ld draws, %s, effective sample size %.1f (%.3f s)\n", (long) draws->count,
			             ok ? "used" : "not used", draws->ess,
			             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_d).count());
		if (!ok) draws.reset();
	}
	if (given) draws = *given;
	if (draws)
		for (intptr_t i = 0; i < n; i++)
		{
			const size_t ii = (size_t) i;
			lppd_i[ii] = draws->lep[ii];
			pw_i[ii] = std::max(draws->e2[ii] - draws->e1[ii] * draws->e1[ii], 0.0);
			loo_i[ii] = draws->lp[ii];
		}
	// Rows left out (LooRowOut). Without an outlier the posterior of the dispersion (the residual SD; θ of the
	// negative binomial, φ, σ and ν) can lie beyond the points of the rule, or the draws, which cannot be
	// reweighted to it: log p(y) − log p(y without the row) instead, the second by integrating again around
	// the posterior without the row, most sensitive rows first.
	auto sensitive = [&](size_t i, double least) {
		return ess_i[i] < least || (lattice && acc_edge[i] - acc_inv[i] > LOO_EDGE_LOG) || acc_none[i] > LOO_NONE_MAX * sum_w;
	};
	LooAgain redone;
	if (row_out && row_out->value)
	{
		std::vector<intptr_t> rows;
		for (intptr_t i = 0; i < n; i++)
			if (sensitive((size_t) i, row_out->least) || (draws && !(draws->k[(size_t) i] <= draws->threshold))) rows.push_back(i);
		std::stable_sort(rows.begin(), rows.end(), [&](intptr_t a, intptr_t b) { return ess_i[(size_t) a] < ess_i[(size_t) b]; });
		redone = integrate_rows_again(*row_out, rows, loo_i, [&](intptr_t i) { return acc_dist[(size_t) i] / sum_w; });
		if (draws)
			for (intptr_t i = 0; i < n; i++)
				if (redone.row[(size_t) i]) draws->k[(size_t) i] = 0.0;   // see Model::pareto_k
	}
	else
		redone.row.assign((size_t) n, 0);
	// Flags (see Model::loo_flagged).
	model.loo_flagged = draws ? Array<double>() : Array<double>(n, 0.0);
	for (intptr_t i = 0; i < n && !draws; i++)
	{
		const size_t ii = (size_t) i;
		const bool far = !gaussian && std::abs(acc_dist[ii] / sum_w) > LOO_DIST_MAX;
		if (redone.row[ii]) continue;
		if ((row_out ? sensitive(ii, LOO_ESS_FLAG) : ess_i[ii] < LOO_ESS_MIN || acc_none[ii] > LOO_NONE_MAX * sum_w) || (far && !corrected[ii]) || (corrected[ii] && spread_i[ii] > LOO_SPREAD_MAX))
			model.loo_flagged[i] = 1.0;
	}

	if (diag)
	{
		std::fprintf(stderr, "PHON_DIAG_LOO points %ld, ESS of the weights %.2f, sites floored %ld, group integrals at %ld "
		             "points (%.3f s)\n", (long) K, ess_w, (long) n_floor, (long) centres.size(), t_group);
		for (intptr_t i = 0; i < n; i++)
			std::fprintf(stderr, "PHON_DIAG_LOO %ld y %g elpd_loo %.6f lppd %.6f p_waic %.6f share %.4f ess %.4f dist %.4f corr %d spread %.3f k %.3f\n",
			             (long) i + 1, ym[i], loo_i[(size_t) i], lppd_i[(size_t) i], pw_i[(size_t) i],
			             share_i[(size_t) i], ess_i[(size_t) i], acc_dist[(size_t) i] / sum_w, (int) corrected[(size_t) i], spread_i[(size_t) i], draws ? draws->k[(size_t) i] : 0.0);
	}

	// The Monte Carlo error: that of the draws, or else of the points: none for
	// the nodes of an axis or of a lattice, not known for those of a GAM.
	double error = draws ? draws->error_without(redone.row) : rule && (rule->kind == 1 || rule->kind == 2) ? 0.0
	                                    : std::numeric_limits<double>::quiet_NaN();
	if (sampled && !draws)
	{
		LooBatches batches;
		for (intptr_t i = 0; i < n; i++)
		{
			if (redone.row[(size_t) i]) continue;
			double r[B];
			for (intptr_t b = 0; b < B; b++) r[b] = std::exp(batch_inv[(size_t) (i * B + b)] - acc_inv[(size_t) i]);
			batches.add(r, batch_w);
		}
		error = batches.error();
	}
	error *= source_error_factor(rule);
	if (redone.count > 0) error = std::hypot(error, redone.error);
	write_loo_rows(model, lppd_i, pw_i, loo_i, draws ? &*draws : nullptr, error);
	return true;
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
		br.F_minus_variance_prior_lp = -variance_prior_log_density(theta.data(), *priors, lay);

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


// The coordinates of a Bayesian fit whose random slopes have priors stated at
// the means of the predictors (T of PriorSpec::random_centring).
//
// The log SDs and correlations of the covariance D of the effects of the
// user's columns are a bad set of coordinates when zero is far from the values
// of a predictor: the random intercept is the effect at zero, almost a
// multiple of the slope, and the posterior is a thin ridge (for a year of
// birth of mean 1973: ρ = −0.9999, two log SDs of posterior SD 0.15 whose
// difference has one of 0.002). The errors of the finite differences of the
// Hessian at the mode, whose steps are 1e-4 |θ_j|, are relative to the
// curvature across the ridge (4e5) and exceed the curvature along it (14): the
// scale of the integration rule along the ridge was a third of its value, and
// the posterior SDs of the two SDs came out 19 % too small. With the origin
// 5000 years earlier they were five times too small, and the mode search
// stopped short of the mode.
//
// The whole fit (mode, Hessian, rule, WAIC and LOO) is therefore computed on
// the columns Z̃ = Z T⁻¹, whose effects are ũ = T u: the same model (det T = 1),
// with the hyperparameters of D_c = T D Tᵀ, on which the priors are stated and
// which does not depend on the origin of a predictor. The covariances, the
// conditional modes and the points of the rule are carried back to the user's
// columns before they are reported or recorded.
//
// Priors set by the user are on D itself, and have no T. Where a predictor of
// such a term is far from zero (far_from_zero), neither set of coordinates is
// right in general. The likelihood favours large SDs at zero, on the thin ridge
// above; the prior of the SD of the intercept favours small ones, where the
// posterior is regular in the coordinates of D and a ridge in those of D_c. The
// posterior can have a mode in each region, and mass in both. Such a fit
// searches the mode in both sets of coordinates (second_mode) and integrates
// with points from both (inla_hyper_rule_two): `of_user_priors` gives the
// coordinates of D_c for it, with the prior on D stated in them
// (random_term_log_prior with T⁻¹).
struct CentredCoordinates
{
	bool active = false;                   // some term has T ≠ I
	std::vector<Eigen::MatrixXd> T_inv;    // per term: u = T⁻¹ ũ (I where T = I)
	std::vector<std::vector<double>> Z;    // per term: Z̃, row-major (empty where T = I)
	PriorSpec priors;                      // the priors, stated on D_c

	using RowMatrix = Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>;

	static CentredCoordinates make(const std::vector<GroupingInfo> &groups, const PriorSpec &user, intptr_t n)
	{
		CentredCoordinates cc;
		const size_t G = groups.size();
		cc.T_inv.resize(G);
		cc.Z.resize(G);
		for (size_t g = 0; g < G; g++)
		{
			const intptr_t q = groups[g].nterms;
			cc.T_inv[g] = Eigen::MatrixXd::Identity(q, q);
			if (user.random_centring.size() != G || user.random_centring[g].size() != (size_t) (q * q)) continue;
			cc.active = true;
			cc.T_inv[g] = Eigen::Map<const RowMatrix>(user.random_centring[g].data(), q, q).partialPivLu().inverse();
			cc.Z[g].resize((size_t) (n * q));
			Eigen::Map<RowMatrix>(cc.Z[g].data(), n, q).noalias() =
				Eigen::Map<const RowMatrix>(groups[g].Z_design.data(), n, q) * cc.T_inv[g];
		}
		if (cc.active)
		{
			cc.priors = user;
			cc.priors.random_centring.clear();
		}
		return cc;
	}

	// The first pair (k, j) of columns such that the predictor centred by
	// T(k, j) (random_term_centring) has a mean farther from zero than its SD:
	// the mean w = T(k, j) against the SD of the ratio of columns j and k (the
	// predictor itself for the intercept k) over the rows where column k is not
	// zero.
	static std::optional<std::pair<intptr_t, intptr_t>> far_from_zero(const GroupingInfo &g, const std::vector<double> &T, intptr_t n)
	{
		const intptr_t q = g.nterms;
		for (intptr_t k = 0; k < q; k++)
			for (intptr_t j = 0; j < q; j++)
			{
				const double w = T[(size_t) (k * q + j)];
				if (j == k || w == 0.0) continue;
				double m = 0.0, ss = 0.0;
				intptr_t c = 0;
				for (intptr_t i = 0; i < n; i++)
				{
					const double zk = g.Z_design[(size_t) (i * q + k)];
					if (zk == 0.0) continue;
					const double r = g.Z_design[(size_t) (i * q + j)] / zk, d = r - m;
					m += d / (double) ++c;
					ss += d * (r - m);
				}
				if (c > 1 && std::abs(w) > std::sqrt(ss / (double) c)) return std::make_pair(k, j);
			}
		return std::nullopt;
	}

	// The coordinates of D_c for the terms whose priors are on D (inactive if
	// there is none with a predictor far from zero).
	static CentredCoordinates of_user_priors(const std::vector<GroupingInfo> &groups, const PriorSpec &user, intptr_t n)
	{
		CentredCoordinates cc;
		if (!user.random_centring.empty()) return cc;
		PriorSpec stated = user;
		std::vector<std::vector<double>> prior_T;
		for (const auto &g : groups)
		{
			std::vector<double> T = random_term_centring(g);
			if (!T.empty() && !far_from_zero(g, T, n)) T.clear();
			stated.random_centring.push_back(std::move(T));
		}
		cc = make(groups, stated, n);
		if (!cc.active) return cc;
		for (size_t g = 0; g < groups.size(); g++)
		{
			const RowMatrix Ti = cc.T_inv[g];
			if (cc.Z[g].empty()) prior_T.emplace_back();
			else prior_T.emplace_back(Ti.data(), Ti.data() + Ti.size());
		}
		cc.priors.random_centring = std::move(prior_T);
		return cc;
	}

	// The parameters of M D Mᵀ from those of D (n_chol_params(q) values each).
	// The Cholesky factor is taken from a QR decomposition, without forming
	// that nearly singular matrix, and the ω without the cancellation of
	// 1 − z² for a correlation close to ±1: with t_j the sum of the squares of
	// row i from column j on, z = L_ij/√t_j and atanh z = asinh(L_ij/√t_{j+1}).
	static void map_term(const double *from, double *to, const Eigen::MatrixXd &M)
	{
		transformed_term_params(M, unpack_cholesky(from, M.rows()), to);   // prior.hpp
	}

	// K(θ_g) of term_param_log_jacobian (prior.hpp), from the parameters: the
	// log Jacobian of the covariance, without the constant.
	static double log_jacobian(const double *theta_g, intptr_t q)
	{
		return term_param_log_jacobian(theta_g, q);
	}

	// log |∂θ̃/∂θ|, θ̃ the parameters of D_c and θ those of D (det T = 1).
	double log_jacobian(const Eigen::VectorXd &user, const Eigen::VectorXd &own, const GroupLayout &lay) const
	{
		double v = 0.0;
		intptr_t pos = 0;
		for (size_t g = 0; g < Z.size(); g++)
		{
			const intptr_t q = lay.q[g];
			if (!Z[g].empty()) v += log_jacobian(user.data() + pos, q) - log_jacobian(own.data() + pos, q);
			pos += n_chol_params(q);
		}
		return v;
	}

	// The layout of the fit: `lay` with the columns Z̃.
	void apply(GroupLayout &lay) const
	{
		for (size_t g = 0; g < Z.size(); g++)
			if (!Z[g].empty()) lay.Z_data[g] = Z[g].data();
	}

	// The hyperparameters of the user's columns at a point of the fit.
	Eigen::VectorXd to_user(const Eigen::VectorXd &theta, const GroupLayout &lay) const { return mapped(theta, lay, false); }

	// Those of D_c at a point given in the user's columns.
	Eigen::VectorXd from_user(const Eigen::VectorXd &theta, const GroupLayout &lay) const { return mapped(theta, lay, true); }

	Eigen::VectorXd mapped(const Eigen::VectorXd &theta, const GroupLayout &lay, bool inverse) const
	{
		Eigen::VectorXd out = theta;
		intptr_t pos = 0;
		for (size_t g = 0; g < Z.size(); g++)
		{
			const intptr_t q = lay.q[g];
			if (!Z[g].empty())
				map_term(theta.data() + pos, out.data() + pos,
				         inverse ? Eigen::MatrixXd(T_inv[g].partialPivLu().inverse()) : T_inv[g]);
			pos += n_chol_params(q);
		}
		return out;
	}

	// Whether a point lies on the ridge, where the SDs at zero (of the user's
	// columns) are more than three times those at the means.
	bool on_ridge(const Eigen::VectorXd &user, const Eigen::VectorXd &own, const GroupLayout &lay) const
	{
		double excess = 0.0;
		intptr_t pos = 0;
		for (size_t g = 0; g < Z.size(); g++)
		{
			for (intptr_t t = 0; t < lay.q[g]; t++) excess += std::max(0.0, user[pos + t] - own[pos + t]);
			pos += n_chol_params(lay.q[g]);
		}
		return excess > std::log(3.0);
	}

	std::vector<Eigen::VectorXd> to_user(const std::vector<Eigen::VectorXd> &thetas, const GroupLayout &lay) const
	{
		if (!active) return thetas;
		std::vector<Eigen::VectorXd> out;
		out.reserve(thetas.size());
		for (const auto &th : thetas) out.push_back(to_user(th, lay));
		return out;
	}
};

static bool diag_grid_on();

// The largest |ω| at which a correlation is computed (1 − ρ² = 3e-12): beyond
// it the target is not the density it stands for, and the posterior has no mass.
static constexpr double RULE_OMEGA_MAX = 14.0;

// The rule for random terms whose priors were set by the user and whose
// predictors are far from zero (CentredCoordinates): the points come from two
// proposals, one built at the mode found in the coordinates θ of the user's
// columns, one at the mode found in those of the centred effects, θ̃. Each
// proposal is that of the sampling rule (N points: 70 % from the densities
// along the axes of its Hessian, 30 % from a multivariate t), in its own
// coordinates, where the target has the Jacobian of the change of coordinates.
// Three later stages add up to two proposals each (N/2 points): a multivariate
// t with the mean and covariance of the weighted points so far, one for the
// region where θ is regular and one for the ridge, where θ̃ is (adaptive
// multiple importance sampling, Cornuet et al. 2012). All the points are taken
// in θ and weighted against the mixture of all the proposals q_j, n_j points
// each,
//
//   w ∝ p̃(θ | y) / Σ_j n_j q_j(θ),   a density in θ̃ having the factor |∂θ̃/∂θ|
//
// (the balance heuristic, Veach & Guibas 1995). No choice is made between the
// two sets of coordinates: a proposal that misses a region where another finds
// mass costs points, not accuracy, and a posterior with mass in both regions
// gets it from both. (On 6 speakers with a half-normal prior, 82 % of the
// posterior has SDs near zero and the rest is on the ridge, where the mode is:
// a dense grid gives 0.066 for the mean of the SD of the slope, this rule 0.066,
// and the points of the mode alone 0.45, even with an accurate Hessian.)
struct RuleFrame
{
	Eigen::VectorXd star;               // the mode, in the coordinates of the frame
	Eigen::MatrixXd T;                  // θ̃ = star + T z
	const CentredCoordinates *coords;   // null: the coordinates of the user's columns
	const GroupLayout *lay;

	Eigen::VectorXd to_user(const Eigen::VectorXd &own) const { return coords ? coords->to_user(own, *lay) : own; }
	Eigen::VectorXd from_user(const Eigen::VectorXd &th) const { return coords ? coords->from_user(th, *lay) : th; }
	// log |∂own/∂θ|
	double log_jacobian(const Eigen::VectorXd &th, const Eigen::VectorXd &own) const
	{
		return coords ? coords->log_jacobian(th, own, *lay) : 0.0;
	}
};

static HyperRuleOutput inla_hyper_rule_two(const HyperRuleEval &ev, const std::array<RuleFrame, 2> &frames, int best,
                                           bool apart, const Box *box, intptr_t p)
{
	constexpr double inf = std::numeric_limits<double>::infinity();
	const intptr_t d = frames[0].star.size();
	HyperRuleOutput out;
	out.kind = 3;
	out.theta_star = frames[(size_t) best].to_user(frames[(size_t) best].star);
	// Which hyperparameters describe correlations.
	std::vector<char> is_omega((size_t) d, 0);
	{
		size_t pos = 0;
		for (intptr_t q : frames[0].lay->q)
			for (intptr_t j = 0; j < n_chol_params(q); j++, pos++) is_omega[pos] = j >= q;
	}
	auto inside = [&](const Eigen::VectorXd &th) {
		if (!th.allFinite()) return false;
		for (intptr_t j = 0; j < d; j++)
			if (is_omega[(size_t) j] && std::abs(th[j]) > RULE_OMEGA_MAX) return false;
		if (!box) return true;
		for (intptr_t j = 0; j < d; j++)
			if (th[j] < box->lo[j] - 1e-12 || th[j] > box->hi[j] + 1e-12) return false;
		return true;
	};
	GridPointResult r0 = ev.point(out.theta_star, nullptr);
	out.n_eval++;
	const intptr_t batch = hyper_rule_batch(ev.threads, r0);
	const double nlp0 = grid_point_valid(r0, p) ? r0.neg_log_posterior : ev.target(out.theta_star);
	if (!objective_valid(nlp0))
		throw error("Bayesian integration over the hyperparameters failed: the posterior of the hyperparameters "
		            "cannot be evaluated at its mode. This typically happens when the model is too complex for the "
		            "data, for example a random-slope specification whose variance cannot be estimated reliably. "
		            "Consider simplifying the random-effects structure.");
	out.nlp_star = nlp0;
	std::vector<HyperRuleEval::Lane> lanes;
	auto each = [&](intptr_t count, auto &&f) {
		const int n_lanes = for_each_index_lanes(ev.threads, count);
		while ((int) lanes.size() < n_lanes)
		{
			if (ev.lane && !lanes.empty()) lanes.push_back(ev.lane());
			else lanes.push_back(HyperRuleEval::Lane{ev.point, ev.target});
		}
		for_each_index_on(ev.threads, count, [&](int t, intptr_t i) { f(lanes[(size_t) t], i); });
	};

	// ── The densities along the axes of each frame ──────────────
	const intptr_t N = ev.points > 0 ? ev.points : std::min<intptr_t>(256 + 128 * d, 1024);
	const intptr_t n_t = (intptr_t) std::llround(0.3 * (double) N), n_a = N - n_t;
	constexpr double T_DF = 5.0, T_SCALE = 1.6, T_SHARE = 0.3;
	std::vector<AxisDensity> axes((size_t) (2 * d));
	std::vector<intptr_t> axis_evals((size_t) (2 * d), 0);
	std::vector<char> axis_open((size_t) (2 * d), 0);
	each(2 * d, [&](const HyperRuleEval::Lane &lane, intptr_t a) {
		const RuleFrame &fr = frames[(size_t) (a / d)];
		auto nlp_own = [&](const Eigen::VectorXd &own) -> double {
			const Eigen::VectorXd th = fr.to_user(own);
			if (!inside(th)) return inf;
			axis_evals[(size_t) a]++;
			const double f = lane.target(th);
			return objective_valid(f) ? f + fr.log_jacobian(th, own) : inf;
		};
		const double at_star = nlp_own(fr.star);
		bool stopped[2] = {false, false};
		double last_lp[2] = {-inf, -inf}, prev_lp[2] = {0.0, 0.0}, total = 1.0;
		auto logdens = [&](double z) -> double {
			const int s = z > 0 ? 1 : 0;
			const double f = nlp_own(fr.star + z * fr.T.col(a % d));
			if (!std::isfinite(f)) { stopped[s] = true; return -inf; }
			if (std::isfinite(last_lp[s])) prev_lp[s] = last_lp[s];
			last_lp[s] = at_star - f;
			total += std::exp(std::min(last_lp[s], 50.0));
			return last_lp[s];
		};
		if (!std::isfinite(at_star) || !axes[(size_t) a].tabulate(logdens, 0.25, 10.0, 15.0, box != nullptr))
			axes[(size_t) a].tabulate([](double z) { return -0.5 * z * z; }, 0.25, 10.0, 15.0);
		for (int s = 0; s < 2; s++)
			if (!stopped[s] && last_lp[s] >= -10.0 && hyper_tail_mass(last_lp[s], prev_lp[s], total) > HYPER_TAIL_MASS_MAX)
				axis_open[(size_t) a] = 1;
	});
	for (intptr_t v : axis_evals) out.n_eval += v;
	// (Judged where the mode is: the other frame may stand in a tail.)
	for (intptr_t c = 0; c < d; c++)
		if (axis_open[(size_t) (best * d + c)]) out.open = true;

	// ── The points ──────────────────────────────────────────────
	// The proposals: the two of the modes, then those of the later stages, a
	// multivariate t each.
	struct Proposal
	{
		size_t frame = 0;
		bool axes = false;        // the axis densities of the frame, and a t with 5 degrees of freedom
		Eigen::VectorXd centre;   // own = centre + L z
		Eigen::MatrixXd L;
		Eigen::PartialPivLU<Eigen::MatrixXd> lu;
		double log_det = 0.0;
		intptr_t n = 0;
	};
	constexpr double S_DF = 4.0;
	std::vector<Proposal> proposals;
	struct Point
	{
		std::array<Eigen::VectorXd, 2> own;   // its coordinates in each frame (own[0]: θ)
		double log_jac = 0.0;                 // log |∂own[1]/∂θ|
		double lp = 0.0;
	};
	std::vector<Point> points;
	auto log_q = [&](const Proposal &pr, const Point &pt) {
		const Eigen::VectorXd z = pr.lu.solve(pt.own[pr.frame] - pr.centre);
		const double jac = pr.frame == 0 ? 0.0 : pt.log_jac;
		if (!pr.axes) return mvt_log_density(z, S_DF, 1.0) - pr.log_det + jac;
		double q_axes = 1.0;
		for (intptr_t c = 0; c < d; c++) q_axes *= axes[pr.frame * (size_t) d + (size_t) c].density(z[c]);
		return std::log((1.0 - T_SHARE) * q_axes + T_SHARE * std::exp(mvt_log_density(z, T_DF, T_SCALE))) - pr.log_det + jac;
	};
	intptr_t n_drawn = 0;
	// Adds a proposal and evaluates its points.
	auto add = [&](Proposal &&pr, const std::vector<Eigen::VectorXd> &zs) {
		pr.lu.compute(pr.L);
		pr.log_det = pr.lu.matrixLU().diagonal().cwiseAbs().array().log().sum();
		pr.n = (intptr_t) zs.size();
		n_drawn += pr.n;
		std::vector<Eigen::VectorXd> own, ths;
		for (const auto &z : zs)
		{
			own.push_back(pr.centre + pr.L * z);
			ths.push_back(frames[pr.frame].to_user(own.back()));
		}
		std::vector<GridPointResult> batch_res;
		for (intptr_t k0 = 0; k0 < pr.n; k0 += batch)
		{
			const intptr_t k1 = std::min(pr.n, k0 + batch);
			batch_res.assign((size_t) (k1 - k0), GridPointResult());
			each(k1 - k0, [&](const HyperRuleEval::Lane &lane, intptr_t i) {
				if (inside(ths[(size_t) (k0 + i)])) batch_res[(size_t) i] = lane.point(ths[(size_t) (k0 + i)], nullptr);
			});
			for (intptr_t k = k0; k < k1; k++)
			{
				const Eigen::VectorXd &th = ths[(size_t) k];
				if (!inside(th)) continue;
				GridPointResult r = std::move(batch_res[(size_t) (k - k0)]);
				out.n_eval++;
				const double lp = grid_point_valid(r, p) && objective_valid(r.neg_log_posterior) ? nlp0 - r.neg_log_posterior : -inf;
				if (!std::isfinite(lp))
				{
					out.n_failed++;
					if (0.5 * zs[(size_t) k].squaredNorm() <= 5.0) out.n_failed_bulk++;
					continue;
				}
				Point pt;
				pt.lp = lp;
				pt.own[0] = th;
				pt.own[1] = pr.frame == 1 ? own[(size_t) k] : frames[1].from_user(th);
				pt.log_jac = frames[1].log_jacobian(th, pt.own[1]);
				points.push_back(std::move(pt));
				if (ev.strip) ev.strip(r);
				out.theta.push_back(th);
				out.res.push_back(std::move(r));
			}
		}
		proposals.push_back(std::move(pr));
	};
	// The log ratios of all the points against the mixture of the proposals,
	// each in proportion to its number of points.
	auto ratios = [&]() {
		std::vector<double> log_w(points.size());
		std::vector<double> lq(proposals.size());
		for (size_t k = 0; k < points.size(); k++)
		{
			double top = -inf;
			for (size_t j = 0; j < proposals.size(); j++)
			{
				lq[j] = std::log((double) proposals[j].n / (double) n_drawn) + log_q(proposals[j], points[k]);
				top = std::max(top, lq[j]);
			}
			double sum = 0;
			for (double v : lq) sum += std::exp(v - top);
			log_w[k] = std::isfinite(top) ? points[k].lp - top - std::log(sum) : -inf;
		}
		return log_w;
	};
	auto draw_t = [&](NormalStream &normal, double df, double scale) {
		Eigen::VectorXd g(d);
		for (intptr_t c = 0; c < d; c++) g[c] = normal();
		double chi2 = 0;
		for (int c = 0; c < (int) df; c++) { const double e = normal(); chi2 += e * e; }
		return Eigen::VectorXd(g * (scale / std::sqrt(chi2 / df)));
	};
	for (size_t f = 0; f < 2; f++)
	{
		const unsigned int seed = hyper_rule_seed() + 10u * (unsigned int) f;
		std::vector<Eigen::VectorXd> zs = axis_latin_hypercube(
			std::vector<AxisDensity>(axes.begin() + (intptr_t) f * d, axes.begin() + ((intptr_t) f + 1) * d), n_a, seed);
		NormalStream normal(seed + 1u);
		for (intptr_t k = 0; k < n_t; k++) zs.push_back(draw_t(normal, T_DF, T_SCALE));
		Proposal pr;
		pr.frame = f;
		pr.axes = true;
		pr.centre = frames[f].star;
		pr.L = frames[f].T;
		add(std::move(pr), zs);
	}

	// ── Later stages ────────────────────────────────────────────
	// The points found so far are divided between the region where the
	// coordinates of the user's columns are regular and that of the ridge
	// (CentredCoordinates::on_ridge); the weighted mean and covariance of the
	// points of each region, in its coordinates, give one more proposal.
	// Three stages, the scale of the t inflated by 1.5: over 12 random data sets
	// and 8 seeds, the 97.5 % bound of the SD of the slope is off by 0.13
	// posterior SD (root mean square), and by 0.24 with two stages and no
	// inflation; the bias is below 0.01.
	constexpr double S_INFLATE = 1.5;
	for (int stage = 0; stage < 3; stage++)
	{
		std::vector<double> lw = ratios(), w(lw.size(), 0.0);
		double top = -inf, sum = 0;
		for (double v : lw) top = std::max(top, v);
		if (!std::isfinite(top)) break;
		for (size_t k = 0; k < lw.size(); k++) { w[k] = std::exp(lw[k] - top); sum += w[k]; }
		const double cap = sum / std::sqrt((double) n_drawn);
		sum = 0;
		for (auto &v : w) { v = std::min(v, cap); sum += v; }
		for (size_t f = 0; f < 2; f++)
		{
			double share = 0, s2 = 0;
			Eigen::VectorXd mean = Eigen::VectorXd::Zero(d);
			Eigen::MatrixXd second = Eigen::MatrixXd::Zero(d, d);
			std::vector<size_t> members;
			for (size_t k = 0; k < w.size(); k++)
			{
				if (!(w[k] > 0)) continue;
				if (frames[1].coords->on_ridge(points[k].own[0], points[k].own[1], *frames[1].lay) != (f == 1)) continue;
				members.push_back(k);
				share += w[k];
				s2 += w[k] * w[k];
			}
			if (!(share > 1e-3 * sum) || share * share / s2 < 2.0 * (double) d) continue;
			for (size_t k : members) mean += w[k] / share * points[k].own[f];
			for (size_t k : members)
				second += w[k] / share * (points[k].own[f] - mean) * (points[k].own[f] - mean).transpose();
			Eigen::LLT<Eigen::MatrixXd> llt(second);
			if (llt.info() != Eigen::Success) continue;
			Proposal pr;
			pr.frame = f;
			pr.centre = mean;
			pr.L = S_INFLATE * Eigen::MatrixXd(llt.matrixL());
			NormalStream normal(hyper_rule_seed() + 100u + 10u * (unsigned int) stage + (unsigned int) f);
			std::vector<Eigen::VectorXd> zs;
			for (intptr_t k = 0; k < N / 2; k++) zs.push_back(draw_t(normal, S_DF, 1.0));
			add(std::move(pr), zs);
		}
	}
	const std::vector<double> log_w = ratios();
	out.n_points = n_drawn;
	out.n_expected = N;
	const ImportanceMean im = importance_log_mean(log_w, n_drawn);
	out.log_integral = im.log_mean;
	out.log_integral_se = im.se;
	out.log_integral_k = im.k;
	finish_hyper_rule(out, log_w);

	// Two modes, and weights that do not show the points to cover the
	// posterior.
	out.unsettled = apart && (out.ess < 0.15 * (double) N || !(im.k <= 0.7));
	if (diag_grid_on())
		std::fprintf(stderr, "PHON_DIAG_GRID two frames: %ld proposals, mode of frame %d reported, Pareto k %.3f\n",
		             (long) proposals.size(), best, im.k);

	// The scale of the coordinates z that the corrections of the target use
	// to tell near points from far ones (GroupPass, TermPass): the covariance
	// of the weighted points.
	{
		Eigen::VectorXd mean = Eigen::VectorXd::Zero(d);
		Eigen::MatrixXd second = Eigen::MatrixXd::Zero(d, d);
		for (size_t k = 0; k < out.w.size(); k++) mean += out.w[k] * out.theta[k];
		for (size_t k = 0; k < out.w.size(); k++)
			second += out.w[k] * (out.theta[k] - mean) * (out.theta[k] - mean).transpose();
		Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(second);
		const double top = std::max(es.eigenvalues().maxCoeff(), 1e-12);
		out.T = es.eigenvectors() * es.eigenvalues().cwiseMax(1e-12 * top).cwiseSqrt().asDiagonal();
	}
	return out;
}

// The mixture the coefficient table of a grid-integrated fit summarises
// (audit A7-F9): one component per grid point, its weight, its mean (with
// the SLA shift) and covariance, so that the post hoc functions and
// predict() take the interval and pd of any linear function of β from the
// same distribution (posthoc_linear_posterior, emmeans.cpp). And, for the
// posterior predictive check, the dispersion and the covariance of the
// random effects at each point.
static void record_grid_mixture(Model &model, const std::vector<double> &w,
                                const std::vector<Eigen::VectorXd> &means,
                                const std::vector<GridPointResult> &results,
                                const std::vector<Eigen::VectorXd> &thetas, const GroupLayout &lay,
                                intptr_t n_chol, intptr_t n_grid, intptr_t p)
{
	const int n_disp = model.is_student() ? 2 : (model.is_gaussian() || model.is_negbin() || model.is_beta()) ? 1 : 0;
	PosteriorForm pf;
	pf.kind = "mixture";
	pf.ncomp = n_grid;
	pf.dim = p;
	pf.weight.assign(w.begin(), w.begin() + n_grid);
	pf.mean.resize((size_t) (n_grid * p));
	pf.cov = ComponentCovariances(p);
	pf.cov.reserve(n_grid);
	for (intptr_t k = 0; k < n_grid; k++)
	{
		for (intptr_t j = 0; j < p; j++) pf.mean[(size_t) (k * p + j)] = means[k][j];
		pf.cov.append(results[k].vcov_beta);
		intptr_t pos = 0;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			const intptr_t qg = lay.q[g];
			const Eigen::MatrixXd L = unpack_cholesky(thetas[k].data() + pos, qg);
			for (intptr_t r = 0; r < qg; r++)
				for (intptr_t c = 0; c <= r; c++) pf.re_chol.push_back(L(r, c));
			pos += n_chol_params(qg);
		}
		if (n_disp > 0) pf.disp.push_back(std::exp(thetas[k][n_chol]));                                    // σ, θ or φ
		if (n_disp > 1) pf.disp.push_back(std::clamp(std::exp(thetas[k][n_chol + 1]), NU_MIN, NU_MAX));   // ν
	}
	model.posterior = std::move(pf);
}

// One reported hyperparameter: its value is value(work(θ)), `work` its
// working scale (the log of an SD or a dispersion, the Fisher z of a
// correlation), on which the bounds of the interval are taken; `coord` the
// coordinate of θ the working value is, or −1.
struct HyperSummaryItem
{
	String name;
	std::function<double(const Eigen::VectorXd &)> work;
	std::function<double(double)> value;
	intptr_t coord = -1;
};

// Mean, SD and 95 % interval of each hyperparameter from the rule's points:
// mean and SD of the parameter itself, the bounds as quantiles of the
// distribution on the working scale, transformed back. One distribution for
// the three: d = 1, the piecewise-linear density tabulated along the axis;
// lattice, each point spread over its cell, a normal kernel on the working
// scale of SD step/√12 times the Laplace SD of the coordinate (the SD of θ_j
// over a square of side `step` in z); sampling, the weighted points.
// `thetas`: the points in the coordinates of the user's columns
// (CentredCoordinates::to_user). They differ from the rule's only for a random
// term with a slope, whose three hyperparameters or more give the sampling
// rule, so that the axis and T of the other two rules are in both.
static void write_rule_hyper_summaries(Model &model, const HyperRuleOutput &rule,
                                       const std::vector<Eigen::VectorXd> &thetas,
                                       const std::vector<Eigen::VectorXd> &dense_thetas,
                                       const std::vector<HyperSummaryItem> &items)
{
	const intptr_t nh = (intptr_t) items.size();
	model.hyper_names = Array<String>(nh, String());
	model.hyper_posterior_mean = Array<double>(nh, 0.0);
	model.hyper_posterior_sd = Array<double>(nh, 0.0);
	model.hyper_ci_lower = Array<double>(nh, 0.0);
	model.hyper_ci_upper = Array<double>(nh, 0.0);
	const intptr_t m = (intptr_t) rule.theta.size();
	static const boost::math::normal_distribution<double> normal;
	// Gauss–Hermite nodes and weights (probabilists', 7 points: exact for
	// polynomials of degree 13 in the kernel).
	static const double gh_x[7] = {-3.7504397177257425, -2.3667594107345415, -1.1544053947399682, 0.0,
	                               1.1544053947399682, 2.3667594107345415, 3.7504397177257425};
	static const double gh_w[7] = {0.0005482688559722184, 0.030757123967586496, 0.24012317860501275,
	                               0.45714285714285713, 0.24012317860501275, 0.030757123967586496,
	                               0.0005482688559722184};
	for (intptr_t c = 0; c < nh; c++)
	{
		const HyperSummaryItem &it = items[(size_t) c];
		double m1 = 0, m2 = 0, lo = 0, hi = 0;
		if (rule.kind == 1)
		{
			const AxisDensity &ax = rule.axis;
			const Eigen::VectorXd t0 = rule.T.col(0);
			auto val = [&](double z) { return it.value(it.work(rule.theta_star + z * t0)); };
			// Simpson's rule on each cell, where the density is linear.
			for (size_t i = 0; i + 1 < ax.pdf.size(); i++)
			{
				constexpr int S = 8;
				const double h = ax.step / S;
				for (int s = 0; s <= S; s++)
				{
					const double t = (double) s / S;
					const double dens = ax.pdf[i] + t * (ax.pdf[i + 1] - ax.pdf[i]);
					const double v = val(ax.z0 + ax.step * ((double) i + t));
					const double c_s = (s == 0 || s == S) ? 1.0 : (s % 2 ? 4.0 : 2.0);
					m1 += c_s * h / 3.0 * dens * v;
					m2 += c_s * h / 3.0 * dens * v * v;
				}
			}
			const bool up = t0[0] >= 0;
			lo = val(ax.quantile(up ? 0.025 : 0.975));
			hi = val(ax.quantile(up ? 0.975 : 0.025));
		}
		else
		{
			std::vector<double> wv((size_t) m);
			for (intptr_t k = 0; k < m; k++) wv[k] = it.work(thetas[(size_t) k]);
			double h = 0;
			if (rule.kind == 2 && it.coord >= 0) h = rule.step / std::sqrt(12.0) * rule.T.row(it.coord).norm();
			if (h > 0)
			{
				for (intptr_t k = 0; k < m; k++)
					for (int g = 0; g < 7; g++)
					{
						const double v = it.value(wv[k] + h * gh_x[g]);
						m1 += rule.w[k] * gh_w[g] * v;
						m2 += rule.w[k] * gh_w[g] * v * v;
					}
				auto cdf = [&](double x) {
					double F = 0;
					for (intptr_t k = 0; k < m; k++) F += rule.w[k] * boost::math::cdf(normal, (x - wv[k]) / h);
					return F;
				};
				auto quant = [&](double q) {
					double a = *std::min_element(wv.begin(), wv.end()) - 10.0 * h;
					double b = *std::max_element(wv.begin(), wv.end()) + 10.0 * h;
					for (int iter = 0; iter < 100; iter++)
					{
						const double mid = 0.5 * (a + b);
						(cdf(mid) < q ? a : b) = mid;
					}
					return 0.5 * (a + b);
				};
				lo = it.value(quant(0.025));
				hi = it.value(quant(0.975));
			}
			else
			{
				const bool dense = !rule.dense.empty();
				const std::vector<double> &w = dense ? rule.dense.w : rule.w;
				std::vector<std::pair<double, double>> xs;
				xs.reserve(w.size());
				for (size_t k = 0; k < w.size(); k++)
				{
					const double x = dense ? it.work(dense_thetas[k]) : wv[k], v = it.value(x);
					m1 += w[k] * v;
					m2 += w[k] * v * v;
					xs.emplace_back(x, w[k]);
				}
				std::sort(xs.begin(), xs.end());
				lo = it.value(weighted_quantile(xs, 0.025));
				hi = it.value(weighted_quantile(xs, 0.975));
			}
		}
		model.hyper_names[c] = it.name;
		model.hyper_posterior_mean[c] = m1;
		model.hyper_posterior_sd[c] = std::sqrt(std::max(m2 - m1 * m1, 0.0));
		model.hyper_ci_lower[c] = std::min(lo, hi);
		model.hyper_ci_upper[c] = std::max(lo, hi);
	}
}

// The hyperparameters of a model with random effects (and its dispersion
// parameters, `n_chol` onwards), in the order of θ: per term the SDs, then
// the correlations; then the family's: sd(residual) (Gaussian), theta(NB),
// phi(beta), sigma(student) and nu(student).
static std::vector<HyperSummaryItem> mixed_hyper_items(const Model &model, const GroupLayout &lay, intptr_t n_chol,
                                                       const String &family)
{
	std::vector<HyperSummaryItem> items;
	auto log_item = [&](const std::string &name, intptr_t j, double lo, double hi) {
		HyperSummaryItem it;
		it.name = String(name.data(), (intptr_t) name.size());
		it.work = [j](const Eigen::VectorXd &th) { return th[j]; };
		it.value = [lo, hi](double w) { return std::clamp(std::exp(w), lo, hi); };
		it.coord = j;
		items.push_back(std::move(it));
	};
	constexpr double inf = std::numeric_limits<double>::infinity();
	intptr_t pos = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		const intptr_t qg = lay.q[g];
		const auto &re = model.random_effects[g];
		const std::string grp(re.group_name.data(), (size_t) re.group_name.size());
		for (intptr_t t = 0; t < qg; t++)
		{
			// θ[pos + t] = log σ_{g,t} (the rows of the unit Cholesky factor
			// have norm 1, so that D_tt = σ_t²).
			log_item("sd(" + std::string(re.term_names[t].data(), (size_t) re.term_names[t].size()) + "|" + grp + ")",
			         pos + t, 0.0, inf);
		}
		for (intptr_t i = 1; i < qg; i++)
		{
			for (intptr_t j = 0; j < i; j++)
			{
				const std::string name = "cor(" + std::string(re.term_names[j].data(), (size_t) re.term_names[j].size())
				                         + "," + std::string(re.term_names[i].data(), (size_t) re.term_names[i].size())
				                         + "|" + grp + ")";
				HyperSummaryItem it;
				it.name = String(name.data(), (intptr_t) name.size());
				it.work = [pos, qg, i, j](const Eigen::VectorXd &th) {
					const Eigen::MatrixXd D = cholesky_to_cov(unpack_cholesky(th.data() + pos, qg));
					const double rho = D(i, j) / std::sqrt(std::max(D(i, i) * D(j, j), 1e-300));
					return std::atanh(std::clamp(rho, -1.0 + 1e-15, 1.0 - 1e-15));
				};
				it.value = [](double w) { return std::tanh(w); };
				items.push_back(std::move(it));
			}
		}
		pos += n_chol_params(qg);
	}
	if (family == "gaussian") log_item("sd(residual)", n_chol, 0.0, inf);
	else if (family == "negbin") log_item("theta(NB)", n_chol, 0.0, inf);
	else if (family == "beta") log_item("phi(beta)", n_chol, 0.0, inf);
	else if (family == "student")
	{
		log_item("sigma(student)", n_chol, 0.0, inf);
		log_item("nu(student)", n_chol + 1, NU_MIN, NU_MAX);
	}
	return items;
}

// The mixture posterior of β (audit A5b-D3), its summaries in the
// coefficient table and its record for the post hoc functions: mean
// Σ_k w_k m_k, covariance Σ_k w_k [S_k + (m_k − m)(m_k − m)'], interval,
// median and pd from the CDF of the mixture. m_k = β̂(θ_k) + δ_k, the
// conditional mode with its simplified-Laplace shift. On entry model.beta
// is the conditional mode at θ* (the posterior mode reported). `thetas`: see
// write_rule_hyper_summaries.
static void write_mixture_coefficients(Model &model, const HyperRuleOutput &rule,
                                       const std::vector<Eigen::VectorXd> &thetas, const GroupLayout &lay,
                                       intptr_t n_chol, intptr_t p)
{
	const intptr_t m = (intptr_t) rule.theta.size();
	const std::vector<double> &w = rule.w;
	std::vector<Eigen::VectorXd> means((size_t) m);
	Eigen::VectorXd mix_mean = Eigen::VectorXd::Zero(p);
	for (intptr_t k = 0; k < m; k++)
	{
		means[k] = rule.res[k].beta + rule.res[k].sla_delta;
		mix_mean += w[k] * means[k];
	}
	Eigen::MatrixXd mix_var = Eigen::MatrixXd::Zero(p, p);
	for (intptr_t k = 0; k < m; k++)
	{
		const Eigen::VectorXd diff = means[k] - mix_mean;
		mix_var += w[k] * (rule.res[k].vcov_beta + diff * diff.transpose());
	}

	static const boost::math::normal_distribution<double> normal;
	std::vector<double> sd_k((size_t) (m * p));
	for (intptr_t k = 0; k < m; k++)
		for (intptr_t j = 0; j < p; j++) sd_k[k * p + j] = std::sqrt(std::max(rule.res[k].vcov_beta(j, j), 1e-300));
	auto mix_cdf = [&](intptr_t j, double x) {
		double cdf = 0;
		for (intptr_t k = 0; k < m; k++) cdf += w[k] * boost::math::cdf(normal, (x - means[k][j]) / sd_k[k * p + j]);
		return cdf;
	};
	auto mix_quantile = [&](intptr_t j, double q) {
		const double sd_j = std::sqrt(std::max(mix_var(j, j), 1e-300));
		double lo = mix_mean[j] - 10.0 * sd_j, hi = mix_mean[j] + 10.0 * sd_j;
		for (int iter = 0; iter < 60; iter++)
		{
			const double mid = 0.5 * (lo + hi);
			(mix_cdf(j, mid) < q ? lo : hi) = mid;
		}
		return 0.5 * (lo + hi);
	};

	model.posterior_mode = Array<double>(p, 0.0);
	for (intptr_t j = 0; j < p; j++) model.posterior_mode[j] = model.beta[j];
	model.posterior_mean = Array<double>(p, 0.0);
	model.posterior_median = Array<double>(p, 0.0);
	model.posterior_sd = Array<double>(p, 0.0);
	model.ci_lower = Array<double>(p, 0.0);
	model.ci_upper = Array<double>(p, 0.0);
	model.pd = Array<double>(p, 0.0);
	for (intptr_t j = 0; j < p; j++)
	{
		const double mean = mix_mean[j], var = mix_var(j, j);
		model.posterior_mean[j] = mean;
		model.posterior_sd[j] = var > 0 ? std::sqrt(var) : 0.0;
		model.ci_lower[j] = mix_quantile(j, 0.025);
		model.ci_upper[j] = mix_quantile(j, 0.975);
		model.posterior_median[j] = mix_quantile(j, 0.5);
		// pd from the CDF of the mixture at 0, the distribution of the
		// interval and the median (audit A5b-F10).
		const double p_positive = 1.0 - mix_cdf(j, 0.0);
		model.pd[j] = std::clamp(std::max(p_positive, 1.0 - p_positive), 0.0, 1.0);
	}
	for (intptr_t j = 0; j < p; j++)
	{
		model.beta[j] = mix_mean[j];
		model.se[j] = model.posterior_sd[j];
		model.stat[j] = model.se[j] > 0 ? model.beta[j] / model.se[j] : 0.0;
		model.p[j] = std::numeric_limits<double>::quiet_NaN();
	}
	for (intptr_t i = 0; i < p; i++)
		for (intptr_t j = 0; j < p; j++) model.vcov(i, j) = mix_var(i, j);
	record_grid_mixture(model, w, means, rule.res, thetas, lay, n_chol, m, p);
}

// What the integration reports (audit A5b-F6): the number of points and the
// effective sample size (sampling rule) as fields of the model, and a
// warning when points near the mode could not be evaluated, when the
// weights of the sampling rule are dominated by a few points, when the denser
// sample from which the hyperparameters are summarised has left the bounds of
// their intervals imprecise (DENSE_WARN_ERROR), or when the posterior of the
// hyperparameters had not fallen off at the edge of the range explored (the
// posterior may not be integrable).
static void report_hyper_rule(Model &model, const HyperRuleOutput &rule)
{
	model.integration_points = rule.n_points;
	model.integration_ess = rule.ess;
	auto add = [&](const String &msg) {
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	};
	if (rule.n_failed_bulk > 0)
	{
		add(String::format("%ld of the points of the integration over the hyperparameters could not be evaluated, "
		                   "%ld of them within about three standard deviations of the mode: the posterior summaries may "
		                   "be inaccurate.", (long) rule.n_failed, (long) rule.n_failed_bulk));
	}
	if (rule.kind == 3 && rule.ess < 0.15 * (double) (rule.n_expected > 0 ? rule.n_expected : rule.n_points))
	{
		add(String::format("The posterior of the hyperparameters was hard to integrate (effective sample size %.0f of "
		                   "%ld): credible intervals are less accurate than usual.", rule.ess, (long) rule.n_points));
	}
	if (rule.kind == 3 && !rule.dense.empty() && !(rule.dense.error <= DENSE_WARN_ERROR))
	{
		add(String::format("The bounds of the credible intervals of the hyperparameters are imprecise: their standard error "
		                   "reaches %.2f posterior standard deviations (effective sample size %.0f of %ld points).",
		                   rule.dense.error, rule.dense.ess, (long) rule.dense.w.size()));
	}
	if (rule.unsettled)
	{
		add(String("Two searches for the mode of the standard deviations and correlations of the random effects ended in "
		           "different places, and the integration does not show which one holds the posterior: the posterior "
		           "summaries may describe a part of it only. Center the numeric predictors of the random slopes."));
	}
	if (rule.open)
	{
		add(String("The posterior of the hyperparameters still holds much of its mass 15 standard deviations away from "
		           "its mode in some direction: it decays too slowly to be integrated, or is not integrable at all (for "
		           "example a variance parameter that neither the data nor its prior constrain), and the posterior "
		           "summaries are unreliable."));
	}
	if (diag_grid_on())
	{
		const intptr_t d = rule.theta_star.size();
		std::fprintf(stderr, "\n=== PHON_DIAG_GRID: d=%ld rule=%s step=%g points=%ld components=%ld evaluations=%ld "
		             "failed=%ld (near the mode %ld) ess=%.1f open=%d ===\n", (long) d,
		             rule.kind == 1 ? "axis" : rule.kind == 2 ? "lattice" : "sampling", rule.step, (long) rule.n_points,
		             (long) rule.theta.size(), (long) rule.n_eval, (long) rule.n_failed, (long) rule.n_failed_bulk,
		             rule.ess, (int) rule.open);
		std::fprintf(stderr, "log integral %.6f, Monte Carlo SE %.4g, Pareto k %.3f\n", rule.log_integral, rule.log_integral_se,
		             rule.log_integral_k);
		if (rule.kind == 3)
			std::fprintf(stderr, "sampling: axis tables %.3f s, points %.3f s (taken in order: %.3f s), second stage %.3f s, denser sample %.3f s "
			             "(%ld points, ess %.0f, largest error of a bound %.3f SD)\n",
			             rule.seconds_axes, rule.seconds_points, rule.seconds_collect, rule.seconds_second, rule.seconds_dense,
			             (long) rule.dense.w.size(), rule.dense.ess, rule.dense.error);
		std::fprintf(stderr, "theta* =");
		for (intptr_t j = 0; j < d; j++) std::fprintf(stderr, " %.6g", rule.theta_star[j]);
		std::fprintf(stderr, "\nLaplace SDs of theta =");
		for (intptr_t j = 0; j < d; j++) std::fprintf(stderr, " %.4g", rule.T.row(j).norm());
		std::fprintf(stderr, "\n%-34s %10s %10s %10s %10s\n", "hyperparameter", "mean", "sd", "2.5%", "97.5%");
		for (intptr_t c = 0; c < model.hyper_names.size(); c++)
			std::fprintf(stderr, "%-34s %10.5g %10.5g %10.5g %10.5g\n", model.hyper_names[c].data(),
			             model.hyper_posterior_mean[c], model.hyper_posterior_sd[c], model.hyper_ci_lower[c],
			             model.hyper_ci_upper[c]);
		std::fprintf(stderr, "=== end PHON_DIAG_GRID ===\n\n");
	}
}

// The constants of the priors of θ that the objectives leave out, to be added
// to the log marginal likelihood (fix batch 24): −log c(q, η) for each
// random term with a correlation matrix (lkj_log_normaliser, audit A6-F6),
// and −log of the mass that the prior of Student's ν puts on its box
// (student_nu_box_log_mass). Constants of θ: no estimate depends on them.
static double hyper_prior_log_constant(const GroupLayout &lay, const PriorSpec *priors, const String &family)
{
	if (!priors) return 0.0;
	double c = 0.0;
	for (intptr_t g = 0; g < lay.G; g++) c -= lkj_log_normaliser(lay.q[g], priors->lkj_eta);
	if (family == "student") c -= student_nu_box_log_mass(priors->student_nu);
	return c;
}

// The log marginal likelihood of a mixed model, or of a model without random
// effects whose hyperparameters were integrated over by inla_hyper_rule: the
// rule's integral (see "The log marginal likelihood" above), or, if the rule
// fell back on the mode alone, the Laplace value `laplace` (−f(θ*) + ½ d log 2π
// − ½ log|H|); plus the constants of the priors. False if neither is finite.
static bool write_rule_log_marginal(Model &model, const HyperRuleOutput &rule, double laplace, double prior_constant)
{
	if (std::isfinite(rule.log_integral))
	{
		model.log_marginal = -rule.nlp_star + rule.log_integral + prior_constant;
		model.log_marginal_se = rule.log_integral_se;
		return true;
	}
	if (!std::isfinite(laplace)) return false;
	model.log_marginal = laplace + prior_constant;
	model.log_marginal_se = 0.0;
	return true;
}

// Bayesian Gaussian mixed model: integration over θ = (Cholesky parameters,
// log σ) with the rule of inla_hyper_rule. Populates the posterior fields of
// the model: the mixture posterior of β, the hyperparameter summaries, the
// log marginal likelihood, WAIC and LOO.
// Bytes of the vectors that the grid points of a rule keep for WAIC and LOO
// (the moments of η, or, for the draws of u, up to four of length n per
// point); the points evaluated once this is reached drop theirs, and
// compute_grid_loo_without_draws evaluates them again, compute_grid_waic
// those its draws fall on.
static constexpr double GRID_VECTOR_BUDGET = 256.0 * 1024.0 * 1024.0;

// Adjusts the weights of the points of the sampling rule to its denser
// sample: w_k e^{λ'g(θ_k)}, the closest weights to w_k (in Kullback–Leibler
// divergence) under which the functions g have the means they have over the
// denser sample. The functions are the covariances of the random effects of
// each term and the squares of the dispersion parameters, and the same
// quantities limited to the CAP quantile of their absolute value. Var(β | θ, y)
// is close to a linear function of the former, so that the posterior SDs of
// the coefficients take the precision of the denser sample, without another
// component in the mixture; the latter do the same for the bounds, which the
// far tail does not drive.
//
// The means are matched up to a penalty RIDGE |λ|²/2 on λ (in units of the SDs
// of the functions): an exact match can ask for weights that a few points
// carry. The coordinates of θ and their squares are left out for the same
// reason: they have long left tails where an SD is close to 0, which say
// nothing about β, and with them the weights of one of the four models below
// were worth 5 to 10 times fewer points.
//
// On two pairs of models with few levels (DENSE_MOST), over 20 seeds, the
// errors of the posterior SDs of the coefficients (root mean square) fall from
// 7 to 19 % to 1 to 3 %, and those of their bounds from 0.07 to 0.15 posterior
// SD to 0.01 to 0.02. Without the covariances themselves (the limited ones
// alone), single seeds are far off on an SD (7 to 23 %).
//
// The weights are left as they are if no such weights are found (the convex
// problem in λ is solved by Newton steps with halving), or if they are worth
// less than half as many points. The effective sample size that the model
// reports is that of the rule before this.
static void calibrate_rule_weights(HyperRuleOutput &rule, const GroupLayout &lay, intptr_t n_chol)
{
	if (rule.dense.empty()) return;
	const intptr_t d = rule.theta_star.size(), K = (intptr_t) rule.w.size(), M = (intptr_t) rule.dense.w.size();
	intptr_t n_cov = d - n_chol;
	for (intptr_t g = 0; g < lay.G; g++) n_cov += lay.q[g] * (lay.q[g] + 1) / 2;
	const intptr_t cols = 2 * n_cov;
	constexpr double CAP = 0.98, RIDGE = 0.002;
	if (K < 4 * cols) return;
	Eigen::VectorXd limit = Eigen::VectorXd::Constant(n_cov, std::numeric_limits<double>::infinity());
	auto functions = [&](const Eigen::VectorXd &th) {
		Eigen::VectorXd f(cols);
		intptr_t t = 0, pos = 0;
		for (intptr_t g = 0; g < lay.G; g++)
		{
			const Eigen::MatrixXd D = cholesky_to_cov(unpack_cholesky(th.data() + pos, lay.q[g]));
			for (intptr_t a = 0; a < lay.q[g]; a++)
				for (intptr_t b = 0; b <= a; b++) f[t++] = D(a, b);
			pos += n_chol_params(lay.q[g]);
		}
		for (intptr_t j = n_chol; j < d; j++) f[t++] = std::exp(2.0 * th[j]);
		f.tail(n_cov) = f.head(n_cov).cwiseMin(limit).cwiseMax(-limit);
		return f;
	};
	std::vector<std::vector<std::pair<double, double>>> sizes((size_t) n_cov);
	for (intptr_t i = 0; i < M; i++)
	{
		const Eigen::VectorXd f = functions(rule.dense.theta[(size_t) i]);
		for (intptr_t c = 0; c < n_cov; c++)
			sizes[(size_t) c].emplace_back(std::abs(f[c]), rule.dense.w[(size_t) i]);
	}
	for (intptr_t c = 0; c < n_cov; c++)
	{
		std::sort(sizes[(size_t) c].begin(), sizes[(size_t) c].end());
		limit[c] = weighted_quantile(sizes[(size_t) c], CAP);
	}
	// Their means and SDs over the denser sample, and their standardised values
	// at the points of the rule.
	Eigen::VectorXd mean = Eigen::VectorXd::Zero(cols), second = Eigen::VectorXd::Zero(cols);
	for (intptr_t i = 0; i < M; i++)
	{
		const Eigen::VectorXd f = functions(rule.dense.theta[(size_t) i]);
		mean += rule.dense.w[(size_t) i] * f;
		second += rule.dense.w[(size_t) i] * f.cwiseAbs2();
	}
	const Eigen::VectorXd sd = (second - mean.cwiseAbs2()).cwiseMax(0.0).cwiseSqrt();
	if (!mean.allFinite() || !sd.allFinite() || !(sd.minCoeff() > 0)) return;
	Eigen::MatrixXd F(cols, K);
	for (intptr_t k = 0; k < K; k++)
		F.col(k) = (functions(rule.theta[(size_t) k]) - mean).cwiseQuotient(sd);
	if (!F.allFinite()) return;

	// The minimum over λ of log Σ_k w_k e^{λ'F_k} + RIDGE |λ|²/2, where the mean of
	// F under the new weights is −RIDGE λ.
	const Eigen::Map<const Eigen::VectorXd> w0(rule.w.data(), K);
	Eigen::VectorXd lambda = Eigen::VectorXd::Zero(cols), w = w0;
	auto objective = [&](const Eigen::VectorXd &l, Eigen::VectorXd &out) {
		const Eigen::VectorXd e = F.transpose() * l;
		const double top = e.maxCoeff();
		out = w0.array() * (e.array() - top).exp();
		const double sum = out.sum();
		out /= sum;
		return top + std::log(sum) + 0.5 * RIDGE * l.squaredNorm();
	};
	double value = objective(lambda, w);
	bool found = false;
	for (int iter = 0; iter < 50; iter++)
	{
		const Eigen::VectorXd mean_f = F * w, grad = mean_f + RIDGE * lambda;
		const double off = grad.cwiseAbs().maxCoeff();
		found = off < 1e-4;
		if (off < 1e-8) break;
		Eigen::MatrixXd H = F * w.asDiagonal() * F.transpose() - mean_f * mean_f.transpose();
		H.diagonal().array() += RIDGE;
		const Eigen::VectorXd step = H.ldlt().solve(grad);
		if (!step.allFinite()) break;
		bool lower = false;
		double t = 1.0;
		for (int half = 0; half < 30 && !lower; half++, t *= 0.5)
		{
			Eigen::VectorXd w1;
			const Eigen::VectorXd l1 = lambda - t * step;
			const double v1 = objective(l1, w1);
			if (!(v1 < value)) continue;
			lower = true;
			lambda = l1;
			w = w1;
			value = v1;
		}
		if (!lower) break;
	}
	const double ess0 = 1.0 / w0.squaredNorm(), ess = 1.0 / w.squaredNorm();
	if (diag_grid_on())
		std::fprintf(stderr, "PHON_DIAG_GRID weights adjusted to the denser sample: %ld functions, %s, ess %.0f -> %.0f\n",
		             (long) cols, found ? "found" : "not found", ess0, ess);
	if (!found || !(ess >= 0.5 * ess0)) return;
	for (intptr_t k = 0; k < K; k++) rule.w[(size_t) k] = w[k];
}

// An estimate of the time of an evaluation of the target on one thread, in
// nanoseconds: the elimination of the largest random term, whose levels are
// independent given the rest, and, for a non-Gaussian response, the
// iterations of the inner solve over the rows. Right within a factor of 10
// for the models it was compared with (30,000 rows and crossed terms of 60
// and 500 levels: 2.2 ms for a measured 0.7 if Gaussian, 32 ms for 36 if
// binary).
static double hyper_target_cost(const GroupLayout &lay, bool gaussian, intptr_t n, intptr_t p)
{
	double all = 0, largest = 0, terms = (double) p;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		const double m = (double) lay.J[g] * (double) lay.q[g];
		all += m;
		largest = std::max(largest, m);
		terms += (double) lay.q[g];
	}
	const double rest = all - largest + (double) p;
	return 0.3 * rest * rest * largest + 20.0 * all + (gaussian ? 0.0 : 200.0 * (double) n * terms);
}

// The coordinates of θ that are the logarithm of a hyperparameter: the SDs of
// each term and the dispersion parameters.
static std::vector<intptr_t> hyper_log_coordinates(const GroupLayout &lay, intptr_t d)
{
	std::vector<intptr_t> out;
	intptr_t pos = 0;
	for (intptr_t g = 0; g < lay.G; g++)
	{
		for (intptr_t j = 0; j < lay.q[g]; j++) out.push_back(pos + j);
		pos += n_chol_params(lay.q[g]);
	}
	for (intptr_t j = pos; j < d; j++) out.push_back(j);
	return out;
}

// The two frames of inla_hyper_rule_two, from the searches of second_mode.
struct SecondMode
{
	CentredCoordinates coords;    // of the frame of the ridge
	Eigen::VectorXd star;         // its origin, in these coordinates
	Eigen::VectorXd regular;      // the origin of the frame of the user's columns
	int best = 0;                 // the frame whose origin is the mode reported
	bool apart = false;           // the two searches ended in different places
};

// The target in the coordinates of a frame, for its Hessian.
template<typename Objective>
struct FrameObjective
{
	const Objective &obj;
	const CentredCoordinates &coords;
	const GroupLayout &lay;
	double eval(const Eigen::VectorXd &own) const
	{
		const Eigen::VectorXd th = coords.to_user(own, lay);
		return obj.eval(th) + coords.log_jacobian(th, own, lay);
	}
};

template<typename Objective>
static std::array<RuleFrame, 2> two_frames(const Objective &obj, const SecondMode &second, const GroupLayout &lay,
                                           const Box *box)
{
	const FrameObjective<Objective> own{obj, second.coords, lay};
	const Eigen::MatrixXd H0 = compute_fd_hessian(obj, second.regular, 1e-4, box);
	const Eigen::MatrixXd H1 = compute_fd_hessian(own, second.star, 1e-4, box);
	return {RuleFrame{second.regular, hyper_rule_transform(H0, second.regular, box), nullptr, &lay},
	        RuleFrame{second.star, hyper_rule_transform(H1, second.star, box), &second.coords, &lay}};
}

// ─────────────────────────────────────────────────────────────────
// Rows left out
// ─────────────────────────────────────────────────────────────────
//
// log p(y without row i) for LooRowOut: the data without the row, the same
// priors and the same levels of the grouping factors (one without rows left
// has its prior alone, which integrates to 1), the mode of θ and the rule of
// the fit around it, for its integral only. With a Gaussian response nothing is
// approximated but the integral over θ, which has the accuracy of the log
// marginal likelihood; in the other families β and u are also integrated out
// as in the fit (pirls_log_integral).
struct RowOutData
{
	Matrix<double> X;
	ColVector<double> y;
	Eigen::VectorXd off;
	std::vector<std::vector<intptr_t>> level;
	std::vector<std::vector<double>> Z;
	GroupLayout lay;
	Eigen::Map<Matrix<double>> Xm;
	Eigen::Map<ColVector<double>> ym;

	RowOutData(const RowOutData &) = delete;
	template<class Objective>   // GaussianCholObjective or PirlsObjective
	RowOutData(const Objective &full, intptr_t row)
		: X(full.n - 1, full.p), y(full.n - 1), lay(full.lay), Xm(X.data(), full.n - 1, full.p), ym(y.data(), full.n - 1)
	{
		const intptr_t m = full.n - 1;
		if (full.off_ptr) off.resize(m);
		level.resize((size_t) lay.G);
		Z.resize((size_t) lay.G);
		for (intptr_t g = 0; g < lay.G; g++)
		{
			level[(size_t) g].resize((size_t) m);
			Z[(size_t) g].resize((size_t) (m * lay.q[g]));
		}
		for (intptr_t a = 0; a < m; a++)
		{
			const intptr_t i = a < row ? a : a + 1;
			X.row(a) = full.Xm.row(i);
			y[a] = full.ym[i];
			if (full.off_ptr) off[a] = (*full.off_ptr)[i];
			for (intptr_t g = 0; g < lay.G; g++)
			{
				level[(size_t) g][(size_t) a] = (*full.lay.group_indices[g])[(size_t) i];
				for (intptr_t t = 0; t < lay.q[g]; t++) Z[(size_t) g][(size_t) (a * lay.q[g] + t)] = full.lay.Z(g, i, t);
			}
		}
		for (intptr_t g = 0; g < lay.G; g++)
		{
			lay.group_indices[g] = &level[(size_t) g];
			lay.Z_data[g] = Z[(size_t) g].data();
		}
		lay.n_obs = m;
	}
};

struct GaussianRowOut : RowOutData
{
	GaussianCholObjective obj;
	GaussianRowOut(const GaussianCholObjective &full, intptr_t row)
		: RowOutData(full, row),
		  obj{Xm, ym, lay, full.n - 1, full.p, full.n_chol, full.priors, full.coef_names, full.off_ptr ? &off : nullptr, full.use_reml}
	{
	}
};

// The target as a function of the coordinates of a frame, without the
// Jacobian: the mode of θ searched in these coordinates (second_mode).
template<class Objective>
struct FrameSearch
{
	const Objective &obj;
	const CentredCoordinates &coords;
	const GroupLayout &lay;
	double eval(const Eigen::VectorXd &own) const { return obj.eval(coords.to_user(own, lay)); }
};

// The rule `ev` around the mode of θ for the data of `obj`, found from theta_star (with `second`, from the
// origins of its two frames), the first dispersion coordinate moved by the first of `shifts`, then by the next
// ones as long as the target decreases. Without shifts there is no search: theta_star is the mode (the data of the fit).
template<class Objective>
static HyperRuleOutput rule_around(const Objective &obj, const HyperRuleEval &ev, const Eigen::VectorXd &theta_star,
                                   const SecondMode *second, const std::vector<double> &shifts, double tolerance, const Box *box)
{
	const intptr_t p = obj.p, s = obj.n_chol;
	const GroupLayout &lay = obj.lay;
	auto mode_of = [&](const auto &f, const Eigen::VectorXd &from) {
		if (shifts.empty()) return from;
		Eigen::VectorXd start = from;
		double best = f.eval(start);
		for (double shift : shifts)
		{
			Eigen::VectorXd moved = from;
			moved[s] += shift;
			const double v = f.eval(moved);
			if (!(v < best)) break;
			best = v;
			start = moved;
		}
		const NewtonResult r = robust_optimize(f, start, 200, tolerance, nullptr, 0.0, box);
		return r.theta.allFinite() && f.eval(r.theta) <= f.eval(start) ? r.theta : start;
	};
	if (!second)
	{
		const Eigen::VectorXd star = mode_of(obj, theta_star);
		return inla_hyper_rule(ev, star, hyper_rule_transform(robust_fd_hessian(obj, star, box), star, box), box, p);
	}
	const Eigen::VectorXd regular = mode_of(obj, second->regular);
	const Eigen::VectorXd star = mode_of(FrameSearch<Objective>{obj, second->coords, lay}, second->star);
	const FrameObjective<Objective> own{obj, second->coords, lay};
	const Eigen::MatrixXd H0 = robust_fd_hessian(obj, regular, box), H1 = robust_fd_hessian(own, star, box);
	const int best = obj.eval(second->coords.to_user(star, lay)) < obj.eval(regular) ? 1 : 0;
	return inla_hyper_rule_two(ev, {RuleFrame{regular, hyper_rule_transform(H0, regular, box), nullptr, &lay},
	                                RuleFrame{star, hyper_rule_transform(H1, star, box), &second->coords, &lay}},
	                           best, second->apart, box, p);
}

// The integral of a rule can be relied on.
static bool rule_settled(const HyperRuleOutput &rule)
{
	return std::isfinite(rule.log_integral) && std::isfinite(rule.nlp_star) && std::isfinite(rule.log_integral_se) && !rule.open
	       && !rule.unsettled && rule.n_failed_bulk == 0;
}

// log p(y) for the data of `obj`, by the rule around the mode found from
// theta_star (rule_around), log σ moved by `shift` at the start; search: false
// for the data of the fit, whose mode theta_star is.
static bool gaussian_log_integral(const GaussianCholObjective &obj, const Eigen::VectorXd &theta_star, const SecondMode *second,
                                  double cost, bool search, double shift, int threads, double &log_ml, double &se)
{
	const intptr_t p = obj.p;
	HyperRuleEval ev;
	ev.point = [&](const Eigen::VectorXd &th, const GridPointResult *) { return eval_gaussian_grid_point(th, obj, p, false); };
	ev.target = [&](const Eigen::VectorXd &th) { return obj.eval(th); };
	ev.lane = [&obj, p]() {
		std::shared_ptr<GaussianCholObjective> own(new GaussianCholObjective{
		    obj.Xm, obj.ym, obj.lay, obj.n, obj.p, obj.n_chol, obj.priors, obj.coef_names, obj.off_ptr, obj.use_reml});
		HyperRuleEval::Lane lane;
		lane.point = [own, p](const Eigen::VectorXd &th, const GridPointResult *) { return eval_gaussian_grid_point(th, *own, p, false); };
		lane.target = [own](const Eigen::VectorXd &th) { return own->eval(th); };
		return lane;
	};
	ev.cost = cost;
	ev.threads = threads;
	ev.dense = false;
	ev.points = loo_again_points(cost);
	const HyperRuleOutput rule = rule_around(obj, ev, theta_star, second, search ? std::vector<double>{shift} : std::vector<double>(), 1e-8, nullptr);
	log_ml = rule.log_integral - rule.nlp_star;
	se = rule.log_integral_se;
	return rule_settled(rule);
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
	[[maybe_unused]] const Array<String> *coef_names,
	const Eigen::VectorXd *off_ptr = nullptr,
	const CentredCoordinates *coords = nullptr,   // of θ and lay; null: those of the user's columns
	const SecondMode *second = nullptr)
{
	const intptr_t d = theta_star.size();

	// ── Defense-in-depth: guard against NaN θ* ───────────────────────
	// The outer mode-finder (robust_optimize → lbfgs_optimize) should
	// have thrown already if it produced non-finite state. Fail clearly
	// here rather than propagating NaN through the Hessian and every point.
	if (!theta_star.allFinite()) {
		throw error(
			"inla_grid_integrate_gaussian: θ* contains non-finite values "
			"(size=%). Mode-finding failed silently upstream — this is a "
			"bug in the Bayesian optimizer path, not in the model spec. "
			"Compile with -DPHON_INLA_BAYES_DIAG=1 to trace the mode-finder.",
			(long) d);
	}

	// ── 1. Hessian at the mode, coordinates of the rule ──────────
	const Eigen::MatrixXd H = compute_fd_hessian(obj, theta_star);
	const Eigen::MatrixXd T = hyper_rule_transform(H, theta_star, nullptr);

	// ── 2. The rule ──────────────────────────────────────────────
	HyperRuleEval ev;
	ev.point = [&](const Eigen::VectorXd &th, const GridPointResult *) { return eval_gaussian_grid_point(th, obj, p); };
	ev.target = [&](const Eigen::VectorXd &th) { return obj.eval(th); };
	// The objective solves in a linear system that it keeps and overwrites
	// (GaussianSystem), so two threads cannot evaluate it at once; but a
	// solve leaves nothing that the next depends on, and a copy of the
	// objective without its system builds one of its own at its first
	// evaluation, with the same values. Each other thread of the rule
	// evaluates such a copy (HyperRuleEval::lane); the rest of a point (the
	// moments of β and of η, which take most of its time with crossed
	// factors) reads the data and the priors only.
	ev.lane = [&obj, p]() {
		std::shared_ptr<GaussianCholObjective> own(new GaussianCholObjective{
		    obj.Xm, obj.ym, obj.lay, obj.n, obj.p, obj.n_chol, obj.priors, obj.coef_names, obj.off_ptr, obj.use_reml});
		HyperRuleEval::Lane lane;
		lane.point = [own, p](const Eigen::VectorXd &th, const GridPointResult *) {
			return eval_gaussian_grid_point(th, *own, p);
		};
		lane.target = [own](const Eigen::VectorXd &th) { return own->eval(th); };
		return lane;
	};
	ev.cost = hyper_target_cost(lay, true, n, p);
	ev.logs = hyper_log_coordinates(lay, d);
	ev.threads = stats_threads();
	// The moments of η of WAIC and LOO are kept for the points evaluated
	// first while they fit in GRID_VECTOR_BUDGET; the others are evaluated
	// again (compute_grid_loo_without_draws).
	double vector_bytes = 0;
	ev.strip = [&](GridPointResult &r) {
		const double b = 8.0 * (double) (r.eta_mean.size() + r.eta_var.size());
		if (vector_bytes + b <= GRID_VECTOR_BUDGET)
		{
			vector_bytes += b;
			return;
		}
		r.eta_mean = Eigen::VectorXd();
		r.eta_var = Eigen::VectorXd();
	};
	HyperRuleOutput rule = second ? inla_hyper_rule_two(ev, two_frames(obj, *second, lay, nullptr), second->best, second->apart, nullptr, p)
	                              : inla_hyper_rule(ev, theta_star, T, nullptr, p);

	// ── 3. Summaries ─────────────────────────────────────────────
	calibrate_rule_weights(rule, lay, n_chol);
	const std::vector<Eigen::VectorXd> thetas = coords ? coords->to_user(rule.theta, lay) : rule.theta;
	write_mixture_coefficients(model, rule, thetas, lay, n_chol, p);
	write_rule_hyper_summaries(model, rule, thetas, coords ? coords->to_user(rule.dense.theta, lay) : rule.dense.theta,
	                           mixed_hyper_items(model, lay, n_chol, String("gaussian")));
	report_hyper_rule(model, rule);

	// ── 4. Log marginal likelihood ───────────────────────────────
	//
	// log p(y) = −f(θ*) + log ∫ p̃(y, θ) / p̃(y, θ*) dθ, the integral the rule
	// computes (exact for a Gaussian response but for the rule's error). f is
	// −log p(y, θ) with β and u integrated out, with the normalising
	// constants of every prior (½ log|Λ| of the prior of β among them), so
	// that this is the log marginal likelihood of the model: under the
	// default priors it does not depend on the origin or the unit of a
	// predictor (audit A5a-F3). If the rule fell back on the mode alone, the
	// Laplace approximation at the mode, −f(θ*) + (d/2) log(2π) − ½ Σ_j log(λ_j),
	// λ_j the eigenvalues of the Hessian of f (floored at 1e-6), as before
	// fix batch 24.
	{
		static const double log_2pi = std::log(2.0 * M_PI);
		Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
		double sum_log_eig = 0;
		for (intptr_t j = 0; j < d; j++)
			sum_log_eig += std::log(std::max(eig.eigenvalues()[j], 1e-6));
		write_rule_log_marginal(model, rule, -rule.nlp_star + 0.5 * d * log_2pi - 0.5 * sum_log_eig,
		                        hyper_prior_log_constant(lay, priors, String("gaussian")));
	}

	// ── 5. WAIC and LOO ─────────────────────────────────────────
	// Without draws (exact given each point); the draws if a point has no
	// moments of η. The rows whose removal moves the posterior of θ beyond the
	// points of the rule are integrated again (LooRowOut).
	LooRowOut row_out;
	double log_ml = rule.log_integral - rule.nlp_star;
	if (std::isfinite(log_ml) && std::isfinite(rule.log_integral_se) && !rule.open && !rule.unsettled && n > 2)
	{
		row_out.threads = ev.threads;
		row_out.least = rule.kind == 3 ? LOO_ESS_AGAIN_SAMPLED : LOO_ESS_AGAIN_LATTICE;
		row_out.begin = [&]() {
			// The integral of a lattice is precise enough as it is.
			if (rule.kind != 3) return rule.log_integral_se;
			double se = 0;
			try
			{
				if (gaussian_log_integral(obj, theta_star, second, ev.cost, false, 0.0, ev.threads, log_ml, se)) return se;
			}
			catch (const std::exception &) {}
			return std::numeric_limits<double>::infinity();
		};
		// Evaluations of the target per row, and the sums over the data.
		const double evals = d == 2 ? 400.0 : (second ? 5.0 : 2.0) * (double) loo_again_points(ev.cost);
		const double per_row = evals * (ev.cost + 5000.0) + 10.0 * (double) n * (double) ((p + 4) * (p + 4));
		row_out.most = (intptr_t) std::max(LOO_AGAIN_NANOSECONDS / per_row, 1.0);
		row_out.value = [&](intptr_t i, double dist, int threads, double &elpd, double &se) {
			try
			{
				double without = 0;
				const GaussianRowOut data(obj, i);
				// The residual sum of squares falls by dist² σ².
				const double shift = 0.5 * std::log(std::max(1.0 - dist * dist / (double) n, 0.05));
				if (!gaussian_log_integral(data.obj, theta_star, second, ev.cost, true, shift, threads, without, se)) return false;
				elpd = log_ml - without;
				return std::isfinite(elpd);
			}
			catch (const std::exception &) { return false; }
		};
	}
	if (lay.J_total > 0
	    && compute_grid_loo_without_draws(model, rule.res, rule.w, rule.theta, ym, n, n_chol, String("gaussian"),
	                                      [&](intptr_t k) { return eval_gaussian_grid_point(rule.theta[(size_t) k], obj, p); },
	                                      nullptr, 1, &rule, &row_out))
		return;
	compute_grid_waic(model, rule.res, rule.w, rule.theta,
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



// Inverse link and dispersion of the pointwise likelihood of WAIC, from θ.
static std::function<double(double)> grid_linkinv(const String &family)
{
	if (family == "binomial" || family == "beta")
		return [](double eta) { return 1.0 / (1.0 + std::exp(-eta)); };
	if (family == "student")
		return [](double eta) { return eta; };
	// Poisson, NB: log link
	return [](double eta) { return std::exp(std::clamp(eta, -690.0, 690.0)); };
}

static std::function<void(const Eigen::VectorXd &, double *)> grid_dispersion(const String &family, intptr_t n_chol)
{
	if (family == "negbin" || family == "beta")
		return [n_chol](const Eigen::VectorXd &theta, double *disp) { disp[0] = std::exp(theta[n_chol]); };
	if (family == "student")
		return [n_chol](const Eigen::VectorXd &theta, double *disp) {
			disp[0] = std::exp(theta[n_chol]);                                 // σ
			disp[1] = std::clamp(std::exp(theta[n_chol + 1]), NU_MIN, NU_MAX);   // ν
		};
	return [](const Eigen::VectorXd &, double *) {};
}

// The moments of β given θ_k from GroupPass (its rule in β, weighted by
// e^ψ: the posterior of β given θ without the Laplace error), in place of the
// normal approximation β̂_k + δ_k (SLA), Var: at the points where they were
// computed, as they are; elsewhere the normal approximation plus the
// differences at the computed points, interpolated as c is. A covariance that
// is not positive definite keeps the normal approximation's.
static void correct_beta_moments(HyperRuleOutput &rule, const GroupPass &gp,
                                 const std::vector<std::pair<Eigen::VectorXd, Eigen::MatrixXd>> &mom, intptr_t p)
{
	const size_t K = rule.res.size();
	if (mom.size() != K) return;
	std::vector<double> mask(K, std::numeric_limits<double>::quiet_NaN());
	for (size_t k = 0; k < K; k++)
		if (mom[k].first.size() == p && mom[k].second.rows() == p && mom[k].first.allFinite() && mom[k].second.allFinite()
		    && Eigen::LLT<Eigen::MatrixXd>(mom[k].second).info() == Eigen::Success && rule.res[k].sla_delta.size() == p)
			mask[k] = 0.0;
	const auto wts = gp.interpolation(mask);
	if (wts.size() != K) return;
	std::vector<Eigen::VectorXd> d_mean(K);
	std::vector<Eigen::MatrixXd> d_var(K);
	for (size_t k = 0; k < K; k++)
		if (std::isfinite(mask[k]))
		{
			d_mean[k] = mom[k].first - rule.res[k].sla_delta;
			d_var[k] = mom[k].second - rule.res[k].vcov_beta;
		}
	for (size_t k = 0; k < K; k++)
	{
		GridPointResult &r = rule.res[k];
		if (r.sla_delta.size() != p || r.vcov_beta.rows() != p) continue;
		if (std::isfinite(mask[k]))
		{
			r.sla_delta = mom[k].first;
			r.vcov_beta = mom[k].second;
			continue;
		}
		Eigen::VectorXd dm = Eigen::VectorXd::Zero(p);
		Eigen::MatrixXd dv = Eigen::MatrixXd::Zero(p, p);
		for (auto &[j, a] : wts[k])
		{
			dm += a * d_mean[(size_t) j];
			dv += a * d_var[(size_t) j];
		}
		const Eigen::MatrixXd v = r.vcov_beta + dv;
		r.sla_delta += dm;
		if (Eigen::LLT<Eigen::MatrixXd>(v).info() == Eigen::Success) r.vcov_beta = v;
	}
}

// The weights of the denser sample times e^{c(z)}, c the polynomial of degree
// 2 in z fitted by least squares, with the weights w, to the values c_k at the
// points of the rule, kept within their range. Where it cannot be fitted, the
// denser sample is dropped (the hyperparameters are then summarised from the
// points of the rule).
static void reweight_dense(HyperRuleOutput &rule, const std::vector<double> &w, const std::vector<double> &c)
{
	if (rule.dense.empty()) return;
	const intptr_t d = rule.theta_star.size(), cols = 1 + d + d * (d + 1) / 2;
	auto row = [&](const Eigen::VectorXd &z) {
		Eigen::VectorXd a(cols);
		a[0] = 1.0;
		a.segment(1, d) = z;
		intptr_t t = 1 + d;
		for (intptr_t i = 0; i < d; i++)
			for (intptr_t j = i; j < d; j++) a[t++] = z[i] * z[j];
		return a;
	};
	const Eigen::PartialPivLU<Eigen::MatrixXd> lu(rule.T);
	std::vector<size_t> use;
	for (size_t k = 0; k < w.size(); k++) if (w[k] > 0.0) use.push_back(k);
	const intptr_t rows = (intptr_t) use.size();
	bool ok = rows >= 2 * cols;
	if (ok)
	{
		Eigen::MatrixXd A(rows, cols);
		Eigen::VectorXd b(rows);
		double lo = HUGE_VAL, hi = -HUGE_VAL;
		for (intptr_t i = 0; i < rows; i++)
		{
			const size_t k = use[(size_t) i];
			const double sw = std::sqrt(w[k]);
			A.row(i) = sw * row(lu.solve(rule.theta[k] - rule.theta_star)).transpose();
			b[i] = sw * c[k];
			lo = std::min(lo, c[k]);
			hi = std::max(hi, c[k]);
		}
		const Eigen::VectorXd coef = A.colPivHouseholderQr().solve(b);
		double total = 0.0, squares = 0.0;
		if (coef.allFinite())
			for (size_t i = 0; i < rule.dense.w.size(); i++)
				total += rule.dense.w[i] *= std::exp(std::clamp(coef.dot(row(rule.dense.z[i])), lo, hi) - hi);
		ok = total > 0.0 && std::isfinite(total);
		if (ok)
		{
			for (auto &v : rule.dense.w) { v /= total; squares += v * v; }
			rule.dense.ess = 1.0 / squares;
		}
	}
	if (!ok)
	{
		rule.dense = HyperRuleOutput::Dense();
			}
}

// The weights of the rule's points times e^{c_k} (renormalised), and with one
// hyperparameter its tabulated density at the same points (the axis nodes
// are the points of the table); the sampling rule's effective sample size
// from the new weights. Returns log Σ_k w_k e^{c_k} with the weights before
// (the correction of the log marginal likelihood), or NaN with nothing
// changed if c is empty or not finite where a point has a weight.
static double reweight_rule(HyperRuleOutput &rule, const std::vector<double> &c)
{
	const double nan = std::numeric_limits<double>::quiet_NaN();
	const size_t K = rule.w.size();
	if (c.size() != K) return nan;
	const std::vector<double> w_before = rule.w;
	double cmax = -HUGE_VAL, total = 0.0;
	for (size_t k = 0; k < K; k++)
		if (rule.w[k] > 0.0)
		{
			if (!std::isfinite(c[k])) return nan;
			cmax = std::max(cmax, c[k]);
			total += rule.w[k];
		}
	if (!(total > 0.0)) return nan;
	double sum = 0.0, sum2 = 0.0;
	for (size_t k = 0; k < K; k++)
		if (rule.w[k] > 0.0) sum += rule.w[k] * std::exp(c[k] - cmax);
	const double out = cmax + std::log(sum / total);
	for (size_t k = 0; k < K; k++)
		if (rule.w[k] > 0.0)
		{
			rule.w[k] *= std::exp(c[k] - cmax) / sum;
			sum2 += rule.w[k] * rule.w[k];
		}
	if (rule.kind == 3) rule.ess = 1.0 / (sum2 + 1.0 / rule.source_ess);
	reweight_dense(rule, w_before, c);
	AxisDensity &ax = rule.axis;
	if (rule.kind == 1 && ax.pdf.size() == K && K >= 2)
	{
		for (size_t k = 0; k < K; k++) ax.pdf[k] *= std::exp(c[k] - cmax);
		ax.cdf.assign(K, 0.0);
		for (size_t i = 1; i < K; i++) ax.cdf[i] = ax.cdf[i - 1] + 0.5 * ax.step * (ax.pdf[i - 1] + ax.pdf[i]);
		const double t = ax.cdf.back();
		if (t > 0.0 && std::isfinite(t))
		{
			for (auto &v : ax.pdf) v /= t;
			for (auto &v : ax.cdf) v /= t;
		}
	}
	return out;
}

// The weighted draws of a model with several random terms (TermPass::sample),
// after its correction `c` is in the weights of the rule: WAIC and LOO in
// `draws` (empty if they cannot be used), and the weights of the rule
// multiplied by the factor that the draws give (ratio_polynomial). Returns the
// log of the mean of this factor, what the log marginal likelihood gains (NaN:
// nothing changed), and in `error` its Monte Carlo standard error.
//
// With two terms of few rows per level, or many levels, the Laplace
// approximation of the integral over the effects of the other terms puts the
// SDs too low: on 300 speakers and 500 words (3,000 binary rows) the posterior
// mean of the SD of the speakers was 0.899 for 0.924 in Stan, and is 0.924 now;
// on 120 by 119 levels of 5 rows each, 0.69 for 0.82, and 0.79 now.
static double term_pass_draws(HyperRuleOutput &rule, const TermPass &tp, const std::vector<double> &c,
                              const GroupLayout &lay, intptr_t n_chol, int threads,
                              const std::function<GridPointResult(intptr_t)> &refill, std::optional<LooDraws> &draws,
                              double &error)
{
	const double nan = std::numeric_limits<double>::quiet_NaN();
	const auto t0 = std::chrono::steady_clock::now();
	const intptr_t count = tp.draw_count(), K = (intptr_t) rule.w.size(), n = tp.n;
	if (count == 0) return nan;
	// The weights that the rule will have in the end, and the points that carry
	// 99.9 % of them.
	const std::vector<double> before = rule.w;
	calibrate_rule_weights(rule, lay, n_chol);
	const std::vector<double> w = rule.w;
	rule.w = before;
	std::vector<intptr_t> order, points;
	double total = 0.0, covered = 0.0;
	for (intptr_t k = 0; k < K; k++)
		if (w[(size_t) k] > 0.0) { order.push_back(k); total += w[(size_t) k]; }
	if (order.empty()) return nan;
	std::stable_sort(order.begin(), order.end(), [&](intptr_t x, intptr_t y) { return w[(size_t) x] > w[(size_t) y]; });
	for (intptr_t k : order)
	{
		if (covered >= 0.999 * total) break;
		points.push_back(k);
		covered += w[(size_t) k];
	}
	std::sort(points.begin(), points.end());
	// The rows more than LOO_DIST_MAX standard deviations from their cavity at
	// the point of largest weight.
	std::vector<char> apart((size_t) n, 0);
	{
		GridPointResult again;
		const GridPointResult *r = &rule.res[(size_t) order[0]];
		if (r->eta_var.size() != n || r->eta_mean.size() != n || r->site_w.size() != n)
		{
			again = refill(order[0]);
			r = &again;
		}
		if (r->eta_var.size() == n && r->eta_mean.size() == n && r->site_w.size() == n)
		{
			const EtaLoglik lik = EtaLoglik::at(tp.family, rule.theta[(size_t) order[0]], n_chol);
			for (intptr_t i = 0; i < n; i++)
			{
				const double one = std::max(1.0 - r->eta_var[i] * r->site_w[i], 1e-10);
				apart[(size_t) i] = std::abs(lik.score(tp.ym[i], r->eta_mean[i])) * std::sqrt(std::max(r->eta_var[i], 0.0) / one) > LOO_DIST_MAX;
			}
		}
	}
	draws.emplace();
	TermPass::PointRatios ratios;
	const bool ok = tp.sample(points, w, c, apart, count, threads, *draws, &ratios);
	static const bool diag = []() {
		const char *e = std::getenv("PHON_DIAG_LOO");
		return (e && e[0] && e[0] != '0') || diag_grid_on();
	}();
	double gain = nan;
	const double ess = draws->ess, S = (double) draws->count;
	if (!ok) draws.reset();
	else
	{
		gain = reweight_rule(rule, tp.ratio_polynomial(ratios, ess));
		if (std::isfinite(gain)) error = std::sqrt(std::max(1.0 / ess - 1.0 / S, 0.0));
	}
	if (diag)
		std::fprintf(stderr, "PHON_DIAG_LOO several terms: term %ld integrated over (%ld levels), %ld other dimensions, %ld points, %.0f draws, "
		             "%s, effective sample size %.1f, log marginal %+.4f (SE %.4f) (%.3f s)\n",
		             (long) tp.a, (long) lay.J[tp.a], (long) tp.m, (long) points.size(), S, ok ? "used" : "not used", ess, gain, error,
		             std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
	return gain;
}

// The same for a negative binomial, beta or Student-t model, with or without random effects, β and u integrated
// out as in the fit: the Laplace approximation, and its correction with the log link (GroupPass with one random
// term; TermPass with several, without its draws: what these add is the same with and without the row, within
// their noise). u_start: the random effects at the mode of the fit, where the inner solves start.
static bool pirls_log_integral(const PirlsObjective &obj, const Eigen::VectorXd &theta_star, const Eigen::VectorXd &u_start,
                               const SecondMode *second, double cost, bool search, int threads, double &log_ml, double &se)
{
	const intptr_t d = theta_star.size(), s = obj.n_chol, p = obj.p;
	const GroupLayout &lay = obj.lay;
	const String &family = obj.fam.name;
	std::optional<Box> nu_box;
	if (family == "student") nu_box = student_nu_box(d, s + 1);
	const bool warm = u_start.size() == lay.J_total && lay.J_total > 0;
	if (warm) obj.last_u = u_start;
	const bool several = TermPass::eligible(lay, family, obj.priors, obj.coef_names);
	const bool one = !several && GroupPass::eligible(lay, family, obj.priors, obj.coef_names);
	const Eigen::VectorXd none;
	const Eigen::VectorXd &u0 = warm ? u_start : none;
	const bool near_ok = warm && family == "negbin";   // as warm_near in the fit
	HyperRuleEval ev;
	ev.point = [&](const Eigen::VectorXd &th, const GridPointResult *near) {
		const bool from = near_ok && near && near->u_mode.size() == lay.J_total && near->beta.size() == p;
		return eval_pirls_grid_point(th, obj.fam, obj.Xm, obj.ym, lay, obj.n, p, s, from ? near->beta : obj.beta_init, obj.priors,
		                             obj.coef_names, obj.off_ptr, from ? near->u_mode : u0, one);
	};
	ev.target = [&](const Eigen::VectorXd &th) {
		return eval_pirls_grid_point(th, obj.fam, obj.Xm, obj.ym, lay, obj.n, p, s, obj.beta_init, obj.priors, obj.coef_names,
		                             obj.off_ptr, u0, false).neg_log_posterior;
	};
	// The vectors over the rows are not needed here.
	ev.strip = [](GridPointResult &r) {
		for (auto *v : {&r.working_weights, &r.working_response, &r.hessian_weights, &r.hessian_response, &r.eta_mean, &r.eta_var, &r.site_w})
			*v = Eigen::VectorXd();
	};
	ev.cost = cost;
	ev.threads = threads;
	ev.dense = false;
	if (d >= 3) ev.points = loo_again_points(cost);
	// Without an outlier the dispersion is smaller: θ and φ larger, σ smaller.
	std::vector<double> shifts;
	if (search) shifts = family == "student" ? std::vector<double>{-0.25, -0.5, -0.75, -1.0, -1.5} : std::vector<double>{0.5, 1.0, 1.5, 2.0, 3.0};
	HyperRuleOutput rule = rule_around(obj, ev, theta_star, second, shifts, 1e-6, nu_box ? &*nu_box : nullptr);
	log_ml = rule.log_integral - rule.nlp_star;
	se = rule.log_integral_se;
	if (!rule_settled(rule)) return false;
	if (!several && !one) return true;
	std::vector<double> c;
	if (several)
	{
		std::unique_ptr<TermPass> tp;
		std::vector<double> at_mode;
		TermPass::Report report;
		c = term_pass_corrections(rule, family, obj.Xm, obj.ym, lay, obj.n, p, s, *obj.priors, *obj.coef_names, obj.off_ptr, threads,
		                          tp, at_mode, report);
	}
	else
		c = GroupPass(rule, family, obj.Xm, obj.ym, lay, obj.n, p, s, *obj.priors, *obj.coef_names, obj.off_ptr).corrections(nullptr, threads);
	const double gain = reweight_rule(rule, c);
	log_ml += gain;
	return std::isfinite(gain);
}

// Bayesian non-Gaussian mixed model, and (lay.G == 0, n_chol == 0) a model
// without random effects in the negative binomial, beta or Student-t family:
// integration over θ = (Cholesky parameters, [log dispersion...]) with the
// rule of inla_hyper_rule. Each point is a grid point of
// eval_pirls_grid_point: the Laplace approximation of p̃(θ | y) in (β, u),
// and p(β | θ, y) ≈ N(β̂(θ) + δ, S_β(θ)⁻¹) from the observed information with
// the simplified-Laplace shift δ.
//
// u_warm_init: if size == lay.J_total, the start of the inner PIRLS solve at
// every point and of the evaluations of the finite-difference Hessian (via
// PirlsObjective::last_u). Its Newton iterations have no step-halving, and a
// cold start from u = 0 on binomial GLMMs with strong random effects can
// overshoot to a point that is not the conditional mode; the joint
// optimiser's converged û keeps them on it. Every point starts from it, so
// that the result does not depend on the order in which the points are
// evaluated.
//
// Writes the log marginal likelihood and returns true, unless H_given is set
// (a model without random effects) and the rule fell back on the mode
// alone: the caller then writes its own Laplace value.
static bool inla_grid_integrate_pirls(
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
	const Eigen::VectorXd &u_warm_init = Eigen::VectorXd(),
	const Eigen::MatrixXd *H_given = nullptr,
	const CentredCoordinates *coords = nullptr,   // of θ and lay; null: those of the user's columns
	const SecondMode *second = nullptr)
{
	const intptr_t d = theta_star.size();  // n_chol + n_disp

	// ── Defense-in-depth: guard against NaN θ* ───────────────────────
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
	// point and produces astronomical FD Hessians. last_u is mutable on a
	// const PirlsObjective &, by design.
	if (u_warm_init.size() == lay.J_total && lay.J_total > 0) {
		obj.last_u = u_warm_init;
	}

	// ── 1. Hessian at the mode, coordinates of the rule ──────────
	// Student t: keep the stencil inside the box of log ν (a mode on a
	// bound would otherwise mix the clamped, flat region into H), and no
	// point of the rule outside it.
	std::optional<Box> nu_box;
	if (fam.name == "student") nu_box = student_nu_box(d, n_chol + 1);
	const auto t_hessian = std::chrono::steady_clock::now();
	const Eigen::MatrixXd H = H_given ? *H_given
	                                  : compute_fd_hessian(obj, theta_star, 1e-4, nu_box ? &*nu_box : nullptr);
	const Eigen::MatrixXd T = hyper_rule_transform(H, theta_star, nu_box ? &*nu_box : nullptr);
	if (diag_grid_on())
		std::fprintf(stderr, "PHON_DIAG_GRID timing: Hessian at the mode %.3f s\n",
		             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_hessian).count());

	// ── 2. The rule ──────────────────────────────────────────────
	// The inner solve of a point starts from the conditional mode at θ* (the
	// joint optimiser's û), or, where the conditional posterior of (β, u) is
	// log-concave (binomial, Poisson and negative binomial with their log
	// and logit links: a single mode), from that of a neighbouring point of
	// the rule, a few iterations closer: the result is then the same up to
	// the tolerance of the inner solve, whatever the order of evaluation.
	const bool warm_near = lay.J_total > 0 && (fam.name == "binomial" || fam.name == "poisson" || fam.name == "negbin");
	auto point_at = [&](const Eigen::VectorXd &th, const GridPointResult *near) {
		if (warm_near && near && near->u_mode.size() == lay.J_total && near->beta.size() == p)
			return eval_pirls_grid_point(th, fam, Xm, ym, lay, n, p, n_chol, near->beta, priors, coef_names, off_ptr,
			                             near->u_mode);
		return eval_pirls_grid_point(th, fam, Xm, ym, lay, n, p, n_chol, beta_init, priors, coef_names, off_ptr,
		                             u_warm_init);
	};
	HyperRuleEval ev;
	ev.point = point_at;
	ev.target = [&](const Eigen::VectorXd &th) {
		return eval_pirls_grid_point(th, fam, Xm, ym, lay, n, p, n_chol, beta_init, priors, coef_names, off_ptr,
		                             u_warm_init, false).neg_log_posterior;
	};
	// A point and the target start from the mode of the fit, or from the
	// neighbour they are given, and keep nothing: eval_pirls_grid_point only
	// reads the data, the priors, the names and the neighbour it is given (it
	// copies no string and no family), so the points of the rule may be
	// evaluated on several threads.
	ev.cost = hyper_target_cost(lay, false, n, p);
	ev.logs = hyper_log_coordinates(lay, d);
	ev.threads = stats_threads();
	// The vectors of the WAIC draws are kept for the points evaluated first
	// (the mode and the points around it, which carry most of the weight)
	// while they fit in GRID_VECTOR_BUDGET; compute_grid_waic evaluates the
	// others again if its draws fall on them.
	double vector_bytes = 0;
	ev.strip = [&](GridPointResult &r) {
		const double b = 8.0 * (double) (r.working_weights.size() + r.working_response.size() + r.hessian_weights.size()
		                                 + r.hessian_response.size() + r.eta_mean.size() + r.eta_var.size()
		                                 + r.site_w.size());
		if (vector_bytes + b <= GRID_VECTOR_BUDGET)
		{
			vector_bytes += b;
			return;
		}
		r.working_weights = Eigen::VectorXd();
		r.working_response = Eigen::VectorXd();
		r.hessian_weights = Eigen::VectorXd();
		r.hessian_response = Eigen::VectorXd();
		r.eta_mean = Eigen::VectorXd();
		r.eta_var = Eigen::VectorXd();
		r.site_w = Eigen::VectorXd();
	};
	const auto t_rule = std::chrono::steady_clock::now();
	const Box *const boxp = nu_box ? &*nu_box : nullptr;
	HyperRuleOutput rule = second ? inla_hyper_rule_two(ev, two_frames(obj, *second, lay, boxp), second->best, second->apart, boxp, p)
	                              : inla_hyper_rule(ev, theta_star, T, boxp, p);
	const auto t_waic = std::chrono::steady_clock::now();

	// ── 3. The posterior of θ without the Laplace error in (β, u) ──
	// Binomial, Poisson and negative binomial models with one random term:
	// p(y, θ_k) = p̃(y, θ_k) e^{c_k} (GroupPass), so that the weights of the
	// points become w_k e^{c_k} for everything the fit reports (fix batch
	// 25b); the log marginal likelihood gains log Σ_k w_k e^{c_k} (with the
	// weights before). With several random terms, c_k comes from TermPass:
	// the effects of one term integrated over level by level, the Laplace
	// approximation kept for the coefficients and the other terms (if any: a
	// single term with SAMPLED_NODES_FROM effects or more also goes there); then
	// weighted draws of these (TermPass::sample) give WAIC and LOO, and the
	// error that this approximation leaves in p(y, θ_k). The moments of β given
	// θ_k keep the normal approximation there.
	std::optional<GroupPass> gp;
	if (GroupPass::eligible(lay, fam.name, priors, coef_names))
		gp.emplace(rule, fam.name, Xm, ym, lay, n, p, n_chol, *priors, *coef_names, off_ptr);
	std::vector<double> gp_c;   // c_k
	std::function<GridPointResult(intptr_t)> refill;
	refill = [&](intptr_t k) { return point_at(rule.theta[k], &rule.res[k]); };
	std::optional<LooDraws> term_draws;
	double draws_error = 0.0;   // the Monte Carlo standard error of the log marginal likelihood that the draws add
	double lml_correction = std::numeric_limits<double>::quiet_NaN();
	if (TermPass::eligible(lay, fam.name, priors, coef_names))
	{
		const auto t_c = std::chrono::steady_clock::now();
		std::unique_ptr<TermPass> tp;
		std::vector<double> at_mode;
		TermPass::Report report;
		const std::vector<double> c = term_pass_corrections(rule, fam.name, Xm, ym, lay, n, p, n_chol, *priors, *coef_names,
		                                                    off_ptr, ev.threads, tp, at_mode, report);
		if (!c.empty()) lml_correction = reweight_rule(rule, c);
		if (diag_grid_on())
		{
			for (intptr_t g = 0; g < lay.G; g++)
				std::fprintf(stderr, "PHON_DIAG_GRID term %ld: Laplace correction at the mode %.6f\n", (long) g, at_mode[(size_t) g]);
			std::fprintf(stderr, "PHON_DIAG_GRID Laplace correction of the log marginal (term %ld; %ld points computed, %ld failed, "
			                     "rms of the polynomial %.4f): %.6f (%.3f s)\n",
			             tp ? (long) tp->a : -1L, (long) report.computed, (long) report.failed, report.rms, lml_correction,
			             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_c).count());
		}
		if (tp && std::isfinite(lml_correction))
		{
			const double more = term_pass_draws(rule, *tp, c, lay, n_chol, ev.threads, refill, term_draws, draws_error);
			if (std::isfinite(more)) lml_correction += more;
		}
		if (gp && std::isfinite(lml_correction)) gp_c = c;
	}
	if (gp)
	{
		// With one large term, the weights have been corrected by TermPass:
		// only the moments of β are left.
		const auto t_c = std::chrono::steady_clock::now();
		std::vector<std::pair<Eigen::VectorXd, Eigen::MatrixXd>> mom;
		const std::vector<double> at_points = gp->corrections(&mom, ev.threads);
		if (gp_c.empty())
		{
			gp_c = at_points;
			lml_correction = reweight_rule(rule, gp_c);
		}
		if (std::isfinite(lml_correction)) correct_beta_moments(rule, *gp, mom, p);
		if (diag_grid_on())
			std::fprintf(stderr, "PHON_DIAG_GRID Laplace correction of the log marginal: %.6f (%.3f s)\n", lml_correction,
			             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_c).count());
	}

	// ── 4. Summaries ─────────────────────────────────────────────
	calibrate_rule_weights(rule, lay, n_chol);
	if (gp)
	{
		// The final weights without e^{c_k}.
		gp->laplace_w = rule.w;
		if (std::isfinite(lml_correction))
			for (size_t k = 0; k < rule.w.size(); k++)
				if (rule.w[k] > 0.0) gp->laplace_w[k] *= std::exp(lml_correction - gp_c[k]);
	}
	const std::vector<Eigen::VectorXd> thetas = coords ? coords->to_user(rule.theta, lay) : rule.theta;
	write_mixture_coefficients(model, rule, thetas, lay, n_chol, p);
	write_rule_hyper_summaries(model, rule, thetas, coords ? coords->to_user(rule.dense.theta, lay) : rule.dense.theta,
	                           mixed_hyper_items(model, lay, n_chol, fam.name));
	report_hyper_rule(model, rule);

	// ── 5. Log marginal likelihood ───────────────────────────────
	// (f: −log p̃(y, θ), β and u integrated out by the Laplace
	// approximation.) The rule's integral as in the Gaussian path; if the
	// rule fell back on the mode alone, the Laplace value at the mode, the
	// eigenvalues floored at 1e-6, or, for a model without random effects,
	// the caller's.
	bool written = false;
	{
		double laplace = std::numeric_limits<double>::quiet_NaN();
		if (!H_given)
		{
			static const double log_2pi = std::log(2.0 * M_PI);
			Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> eig(H);
			double sum_log_eig = 0;
			for (intptr_t j = 0; j < d; j++)
				sum_log_eig += std::log(std::max(eig.eigenvalues()[j], 1e-6));
			laplace = -rule.nlp_star + 0.5 * d * log_2pi - 0.5 * sum_log_eig;
		}
		written = write_rule_log_marginal(model, rule, laplace, hyper_prior_log_constant(lay, priors, fam.name));
		if (written && std::isfinite(lml_correction) && std::isfinite(model.log_marginal)) model.log_marginal += lml_correction;
		if (written && draws_error > 0.0) model.log_marginal_se = std::hypot(model.log_marginal_se, draws_error);
	}

	// ── 6. WAIC and LOO ─────────────────────────────────────────
	// From the draws made above with several random terms. Without draws for the
	// other models of the families of loo_without_draws (Laplace-LOO, and the
	// group integrals of GroupPass with one grouping factor); otherwise u
	// is drawn from its conditional posterior at the grid point of each draw
	// (the Laplace linearisation there), and without random effects the draws
	// are those of β and the dispersion.
	const auto t_loo = std::chrono::steady_clock::now();
	LooRowOut row_out;
	double log_ml_full = rule.log_integral - rule.nlp_star + (std::isfinite(lml_correction) ? lml_correction : 0.0);
	if (priors && coef_names && n > 2 && (fam.name == "negbin" || fam.name == "beta" || fam.name == "student")
	    && (rule.kind == 3 || rule_settled(rule)))   // with sampled points, the integral is computed again below
	{
		row_out.threads = ev.threads;
		row_out.least = rule.kind == 3 ? LOO_ESS_AGAIN_SAMPLED : LOO_ESS_AGAIN_LATTICE;
		row_out.begin = [&]() {
			if (rule.kind != 3) return rule.log_integral_se;
			double se = 0;
			try
			{
				const PirlsObjective own{fam, Xm, ym, lay, n, p, beta_init, n_chol, priors, coef_names, off_ptr, {}};
				if (pirls_log_integral(own, theta_star, u_warm_init, second, ev.cost, false, ev.threads, log_ml_full, se)) return se;
			}
			catch (const std::exception &) {}
			return std::numeric_limits<double>::infinity();
		};
		// Evaluations of the target per integral; then the corrections. The factors were measured on 120 to 20,000
		// rows (2 to 3.5 times this estimate with one random term or without corrections, 4 to 7 times with TermPass).
		const double evals = d == 1 ? 150.0 : d == 2 ? 400.0 : (second ? 5.0 : 2.0) * (double) loo_again_points(ev.cost);
		double per_row = evals * (ev.cost + 5000.0);
		if (gp) per_row += 30.0 * 600.0 * (double) n * (gp->degree5 ? 2.0 * (double) (p * p) + 1.0 : 2.0 * (double) p);
		if (lay.G > 0) per_row *= TermPass::eligible(lay, fam.name, priors, coef_names) ? 5.0 : 2.5;
		// With sampled points, the integral of the data is one more.
		row_out.most = (intptr_t) std::max(LOO_AGAIN_NANOSECONDS / per_row - (rule.kind == 3 ? 1.0 : 0.0), 1.0);
		row_out.value = [&](intptr_t i, double, int threads, double &elpd, double &se) {
			try
			{
				double without = 0;
				const RowOutData data(obj, i);
				const PirlsObjective own{fam, data.Xm, data.ym, data.lay, n - 1, p, beta_init, n_chol, priors, coef_names,
				                         off_ptr ? &data.off : nullptr, {}};
				if (!pirls_log_integral(own, theta_star, u_warm_init, second, ev.cost, true, threads, without, se)) return false;
				elpd = log_ml_full - without;
				return std::isfinite(elpd);
			}
			catch (const std::exception &) { return false; }
		};
	}
	const LooRowOut *const again = row_out.value ? &row_out : nullptr;
	const LooDraws *const given = term_draws ? &*term_draws : nullptr;
	const bool done = loo_without_draws(fam.name) && (again || !given)
	                  && compute_grid_loo_without_draws(model, rule.res, rule.w, rule.theta, ym, n, n_chol, fam.name, refill,
	                                                    gp && !given ? &*gp : nullptr, ev.threads, &rule, again, given);
	if (!done && given) write_loo_draws(model, *given, given->error * source_error_factor(&rule));
	else if (!done)
	{
		compute_grid_waic(model, rule.res, rule.w, rule.theta,
		                  Xm, ym, n, p, n_chol,
		                  grid_linkinv(fam.name), grid_dispersion(fam.name, n_chol), off_ptr,
		                  lay.J_total > 0 ? &lay : nullptr, refill);
	}

	if (diag_grid_on())
	{
		const auto t_end = std::chrono::steady_clock::now();
		std::fprintf(stderr, "PHON_DIAG_GRID timing: rule %.3f s on %d thread(s), summaries and WAIC %.3f s (WAIC and LOO %.3f s)\n",
		             std::chrono::duration<double>(t_waic - t_rule).count(), rule.kind >= 2 ? ev.threads : 1,
		             std::chrono::duration<double>(t_end - t_waic).count(),
		             std::chrono::duration<double>(t_end - t_loo).count());
	}
	return written;
}


// =====================================================================
// Bayesian models without random effects in the negative binomial, beta
// and Student-t families
// =====================================================================
//
// Their hyperparameters are the dispersion parameters θ (log θ_NB, log φ, or
// log σ and log ν), and they are integrated over with the rule of mixed
// models (inla_grid_integrate_pirls without random effects; audit A5b-F4):
// d = 1 (axis nodes) for θ_NB and φ, d = 2 (lattice) for the Student t. The
// posterior of θ is p(θ | y) with β integrated out by the Laplace
// approximation (PirlsObjective::eval with J = 0: the log posterior at the
// conditional mode β̂(θ) plus ½ log|X'WX + Λ| with W the observed
// information; audit A5a-F3), and that of β the mixture over the points of
// N(β̂(θ_k) + δ_k, S_β(θ_k)⁻¹), δ_k the simplified-Laplace shift of
// binomial and Poisson models without random effects (bayesian_adjust,
// without its bound: the conditional posterior given θ has the data of the
// whole model). The summaries of θ, φ, σ and ν come from the weighted points.
// Until fix batch 21 they were those of a normal approximation of their
// logarithms (a lognormal, and a slice for ν), and β was normal at
// β̂(θ*): on 30 negative binomial observations the 95 % interval of θ held
// 82 % of its posterior.
//
//   • log_marginal: the integral over θ of p(y, θ) with β integrated out by
//     the Laplace approximation, from the rule's points (fix batch 24; the
//     Laplace approximation in θ, the nested form, before it and if the rule
//     falls back on the mode alone).
//   • WAIC and LOO: draws of the mixture, each with the dispersion of its
//     point.
//
// Setting model.posterior_mean here makes fitting.cpp's
// `if (model.posterior_mean.empty()) bayesian_summaries(...)` skip its
// fallback.
//
// **Prior treatment.** PirlsObjective and eval_pirls_grid_point apply the β
// prior (inside solve_pirls), the Student-t σ and ν priors with their
// log-space Jacobians and the Gamma priors of NB θ and beta φ
// (dispersion_prior_log_density, audit A5a-F5), the same function as the
// optimiser that produced `saved_theta`. See the coordination invariant at
// student_nu_prior_log_density.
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
	const intptr_t d = saved_theta.size();
	if (d <= 0) return;            // No dispersion params — nothing to do.

	PirlsObjective obj_theta{fam, Xm, ym, lay, n, p, beta_hat, saved_n_chol, priors, coef_names, off_ptr, {}};
	std::optional<Box> nu_box_theta;
	if (fam.name == "student") nu_box_theta = student_nu_box(d, saved_n_chol + 1);
	Eigen::MatrixXd H_theta = compute_fd_hessian(obj_theta, saved_theta, 1e-4,
	                                                   nu_box_theta ? &*nu_box_theta : nullptr);
	if (Eigen::LDLT<Eigen::MatrixXd> first(H_theta); first.info() != Eigen::Success || !first.isPositive())
		H_theta = robust_fd_hessian(obj_theta, saved_theta, nu_box_theta ? &*nu_box_theta : nullptr);
	Eigen::LDLT<Eigen::MatrixXd> ldlt_theta(H_theta);
	if (ldlt_theta.info() != Eigen::Success || !ldlt_theta.isPositive())
	{
		// Hessian not PD — leave model.posterior_mean empty so the
		// downstream bayesian_summaries fallback runs. WAIC will then
		// have the documented dispersion-fixed bug for this fit, but
		// at least β posterior is still reported.
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(String("The posterior could not be integrated over the dispersion parameters: a normal "
		                                "approximation at the last point of the search is reported, and the estimates and "
		                                "the credible intervals are unreliable."));
		return;
	}

	if (inla_grid_integrate_pirls(model, obj_theta, saved_theta, fam, Xm, ym, lay, n, p, saved_n_chol, beta_hat,
	                              priors, coef_names, off_ptr, Eigen::VectorXd(), &H_theta))
		return;

	// ── Laplace log marginal likelihood ─────────────────────────
	// Only if the rule fell back on the mode alone. The Laplace
	// approximation in θ of p(y, θ) with β integrated out (the objective of
	// θ*, which has the normalising constants of the priors but that of ν's
	// box): the nested form of the Laplace approximation in (β, θ).
	{
		static const double log_2pi = std::log(2.0 * M_PI);
		double nlp = obj_theta.eval(saved_theta);                         // −log p(y, θ*), β integrated out
		double log_det_H = 0;
		Eigen::VectorXd diag_D = ldlt_theta.vectorD();
		for (intptr_t j = 0; j < d; j++)
			log_det_H += std::log(std::max(diag_D[j], 1e-30));
		model.log_marginal = -nlp + 0.5 * d * log_2pi - 0.5 * log_det_H + hyper_prior_log_constant(lay, priors, fam.name);
		model.log_marginal_se = 0.0;
	}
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
// step sizes (relative steps of 1e-2 and 5e-3 of each coordinate's scale) of
// the exact gradient of the Gaussian objective (GaussianSystem), a smooth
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

	// The Hessian comes from differences of the exact gradient, 4k evaluations in all
	// that also give the C they need, or, where the gradient is not available
	// (GaussianSystem::has_gradient), from second differences of the NLL.
	const bool exact = sys.has_gradient();
	auto nll_gradient = [&](const Eigen::VectorXd &x, Eigen::MatrixXd &C) -> Eigen::VectorXd {
		std::vector<Eigen::MatrixXd> L;
		double sig;
		unpack(x, L, sig);
		GaussianGradient gr;
		const double f = sys.solve(L, sig * sig, nullptr, nullptr, reml, &C, nullptr, &gr).laplace_nll;
		Eigen::VectorXd g = Eigen::VectorXd::Constant(k, std::numeric_limits<double>::quiet_NaN());
		if (!(sig > 0) || !std::isfinite(f)) return g;
		// Λ = σ Λ_rel: ∂f/∂Λ_rel = σ ∂f/∂Λ, and Λ moves with σ. (∂f/∂σ̃ with
		// σ = σ̂ σ̃: Σ ⟨∂f/∂Λ, Λ⟩ + ∂f/∂log σ, over σ̃.)
		intptr_t at = 0;
		double ds = gr.dlog_sigma;
		for (intptr_t m = 0; m < G; m++)
			for (intptr_t r = 0; r < lay.q[m]; r++)
				for (intptr_t c = 0; c <= r; c++)
				{
					g[at++] = sig * gr.dL[m](r, c);
					ds += gr.dL[m](r, c) * L[m](r, c);
				}
		g[at] = ds / x[k - 1];
		return g;
	};

	Eigen::MatrixXd H = Eigen::MatrixXd::Zero(k, k);
	std::vector<Eigen::MatrixXd> J(k, Eigen::MatrixXd::Zero(p, p));
	for (int level = 0; level < 2; level++)
	{
		const double w = (level == 0) ? -1.0 / 3.0 : 4.0 / 3.0;
		const double fac = (level == 0) ? 1.0 : 0.5;
		Eigen::VectorXd h = REL_STEP * fac * scale;
		if (exact)
		{
			for (intptr_t a = 0; a < k; a++)
			{
				Eigen::VectorXd xp = x0, xm = x0;
				xp[a] += h[a];
				xm[a] -= h[a];
				Eigen::MatrixXd Cp, Cm;
				const Eigen::VectorXd gp = nll_gradient(xp, Cp), gm = nll_gradient(xm, Cm);
				H.col(a) += w * (gp - gm) / (2.0 * h[a]);
				J[a] += w * (Cp - Cm) / (2.0 * h[a]);
			}
			continue;
		}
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
	if (exact) H = 0.5 * (H + H.transpose()).eval();
	else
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

bool waic_loo_one_re_term(Model &model, const std::vector<double> &w, const std::vector<double> &laplace_w,
                          std::vector<Eigen::VectorXd> eta_mean,
                          std::vector<Eigen::VectorXd> eta_var, std::vector<Eigen::VectorXd> site_w,
                          const std::vector<Eigen::VectorXd> &log_disp, const Eigen::VectorXd &y, const OneReTerm &re, int threads,
                          const LooRowOut *row_out)
{
	const String &family = model.family;
	const size_t K = w.size();
	const intptr_t n = y.size(), pf = re.Xp.cols();
	if (!(family == "binomial" || family == "poisson" || family == "negbin") || re.J <= 0
	    || (intptr_t) re.level.size() != n || re.z.size() != n || re.Xp.rows() != n
	    || re.beta.size() != K || re.u.size() != K || re.vcov.size() != K || re.precision.size() != K
	    || eta_mean.size() != K || eta_var.size() != K || site_w.size() != K || log_disp.size() != K || !re.log_prior)
		return false;
	// The layout of one grouping factor, q = 1.
	GroupLayout lay;
	lay.G = 1;
	lay.J_total = re.J;
	lay.J = {re.J};
	lay.q = {1};
	lay.offset = {0};
	lay.group_indices = {&re.level};
	lay.Z_data = {re.z.data()};
	lay.n_obs = n;
	// The points as those of a mixed model: θ = (log SD of the level effects,
	// logs of the dispersion), the parametric coefficients and the level
	// effects at the mode, Var of the parametric coefficients.
	HyperRuleOutput rule;
	rule.kind = 3;
	rule.w = w;
	rule.theta.resize(K);
	rule.res.resize(K);
	intptr_t best = -1;
	for (size_t k = 0; k < K; k++)
	{
		Eigen::VectorXd th(1 + log_disp[k].size());
		th[0] = (re.precision[k] > 0) ? -0.5 * std::log(re.precision[k]) : 0.0;
		th.tail(log_disp[k].size()) = log_disp[k];
		rule.theta[k] = th;
		GridPointResult &r = rule.res[k];
		r.beta = re.beta[k];
		r.u_mode = re.u[k];
		r.vcov_beta = re.vcov[k];
		r.sla_delta = Eigen::VectorXd::Zero(pf);
		r.eta_mean = std::move(eta_mean[k]);
		r.eta_var = std::move(eta_var[k]);
		r.site_w = std::move(site_w[k]);
		if (w[k] > 0 && (best < 0 || w[k] > w[(size_t) best])) best = (intptr_t) k;
	}
	if (best < 0) return false;
	// The frame of the centres: the weighted SD of each coordinate.
	const intptr_t d = rule.theta[0].size();
	rule.theta_star = rule.theta[(size_t) best];
	Eigen::VectorXd m1 = Eigen::VectorXd::Zero(d), m2 = Eigen::VectorXd::Zero(d);
	double tw = 0.0;
	for (size_t k = 0; k < K; k++)
		if (w[k] > 0) { m1 += w[k] * rule.theta[k]; m2 += w[k] * rule.theta[k].cwiseProduct(rule.theta[k]); tw += w[k]; }
	rule.T = Eigen::MatrixXd::Identity(d, d);
	for (intptr_t j = 0; j < d; j++)
	{
		const double v = m2[j] / tw - (m1[j] / tw) * (m1[j] / tw);
		if (v > 1e-12) rule.T(j, j) = std::sqrt(v);
	}
	Matrix<double> Xc = re.Xp;
	Eigen::Map<Matrix<double>> Xm(Xc.data(), n, pf);
	ColVector<double> yy = y;
	Eigen::Map<ColVector<double>> ym(yy.data(), n);
	const Eigen::VectorXd off = re.offset;
	GroupPass gp(rule, family, Xm, ym, lay, n, pf, 1, re.log_prior, off.size() == n ? &off : nullptr);
	gp.laplace_w = laplace_w;
	return compute_grid_loo_without_draws(model, rule.res, rule.w, rule.theta, ym, n, 1, family, nullptr, &gp, threads, &rule, row_out);
}

bool waic_loo_from_moments(Model &model, const std::vector<double> &w, std::vector<Eigen::VectorXd> eta_mean,
                           std::vector<Eigen::VectorXd> eta_var, std::vector<Eigen::VectorXd> site_w,
                           const std::vector<Eigen::VectorXd> &log_disp, const Eigen::VectorXd &y,
                           const LooMoments &moments, int threads, const LooRowOut *row_out)
{
	const String &family = model.family;
	if (!loo_without_draws(family)) return false;
	const size_t K = w.size();
	if (eta_mean.size() != K || eta_var.size() != K || site_w.size() != K || log_disp.size() != K) return false;
	std::vector<GridPointResult> res(K);
	for (size_t k = 0; k < K; k++)
	{
		res[k].eta_mean = std::move(eta_mean[k]);
		res[k].eta_var = std::move(eta_var[k]);
		res[k].site_w = std::move(site_w[k]);
	}
	ColVector<double> yy = y;
	Eigen::Map<ColVector<double>> ym(yy.data(), yy.size());
	std::function<GridPointResult(intptr_t k)> refill;
	if (moments)
		refill = [&](intptr_t k) {
			GridPointResult r;
			moments(k, r.eta_mean, r.eta_var);
			return r;
		};
	return compute_grid_loo_without_draws(model, res, w, log_disp, ym, yy.size(), 0, family, refill, nullptr, moments ? threads : 1,
	                                      nullptr, row_out);
}

void loo_rows_again(Model &model, const LooRowOut &row_out)
{
	const intptr_t n = model.pareto_k.size();
	if (!row_out.value || n < 2 || model.elpd_loo_i.size() != n) return;
	std::vector<intptr_t> rows;
	std::vector<double> elpd(model.elpd_loo_i.data(), model.elpd_loo_i.data() + n);
	for (intptr_t i = 0; i < n; i++)
		if (!(model.pareto_k[i] <= model.pareto_k_threshold)) rows.push_back(i);
	std::stable_sort(rows.begin(), rows.end(), [&](intptr_t a, intptr_t b) { return model.pareto_k[a] > model.pareto_k[b]; });
	const LooAgain redone = integrate_rows_again(row_out, rows, elpd, [](intptr_t) { return 0.0; });
	if (redone.count == 0) return;
	for (intptr_t i = 0; i < n; i++)
	{
		model.elpd_loo_i[i] = elpd[(size_t) i];
		if (redone.row[(size_t) i]) model.pareto_k[i] = 0.0;
	}
	set_loo_totals(model);
	model.mcse_loo = std::hypot(model.mcse_loo, redone.error);
}


// =====================================================================
// Separation by the fixed effects in a frequentist mixed model (audit A9-a)
// =====================================================================
//
// Separation is a property of the response and of the design of the fixed
// effects: a direction b of the coefficients with x_i'b ≥ 0 where y = 1 and
// x_i'b ≤ 0 where y = 0, not 0 everywhere (binomial), or with x_i'b ≤ 0 where
// y = 0 and x_i'b = 0 elsewhere, not 0 everywhere (counts, log link). Along
// such a direction the conditional likelihood of every observation increases
// or stays the same for every value of the random effects, so the marginal
// likelihood increases too, whatever the variances: the coefficients that move
// along it have no finite maximum-likelihood estimate, with or without random
// effects. The direction is found as in the Bayesian mixed models (audit
// A5b-F6): an ML fit of the fixed effects alone runs off to infinity along it.
// The rows on the boundary are those of separated_coefficients's rule (fitted
// value within 1e-8 of the response), enlarged where a certificate shows that
// more rows go to the boundary (certified_boundary), and the coefficients
// that cannot be estimated are those the other rows do not determine (the
// rule of separated_coefficients). A group whose responses are all the same is not
// separation: the grouping factor is not in X, and its random effect is
// shrunk and finite. A fixed effect that is constant within groups and
// separates the data (a level of a between-speaker factor with responses all
// 1) is: its coefficient has no finite estimate either.
//
// At the limit the boundary rows have a conditional likelihood of 1 whatever
// the random effects, so they inform neither the other coefficients nor the
// variances: the other estimates are those of the fit without these rows.
// `settled` says whether the mixed fit is at that limit, to the printed
// precision: the boundary rows' fitted values (conditional on the predicted
// random effects) within 1e-6 of their response.
struct MixedSeparation
{
	std::vector<intptr_t> coefs;   // coefficients that cannot be estimated
	intptr_t n_boundary = 0;       // rows whose fitted value goes to their response
	bool all_rows = false;         // every row is on the boundary (complete separation)
	bool settled = true;           // the mixed fit is at the limit for these rows
	String names;                  // "a, b and c"
	bool empty() const { return coefs.empty(); }
};

// The rows on the boundary, made exact. separated_coefficients takes as
// boundary the rows whose fitted value is within 1e-8 of their response in
// the fit of the fixed effects alone. Under complete separation by a
// continuous predictor (and wherever the separating direction gives the rows
// a continuum of margins) the rows closest to the separating hyperplane are
// still short of it when IRLS stops (their margin grows only as the norm of
// the coefficients does): the coefficients that these rows seem to determine
// were then reported as valid. Larger candidate sets, the rows well
// classified by the fit beyond a margin t, are tried from the largest down,
// and one is kept only with a certificate: a direction d of the coefficients
// (the projection of the fit's coefficients on the null space of the other
// rows) with x_i'd of the sign of the response's side, not 0, on every row of
// the set, and 0 on the other rows. Along d the likelihood increases whatever
// the random effects, and every row of the set goes to the boundary: the set
// is part of the boundary in the limit, so that no data set is flagged that
// is not separated. Without a certificate the rows of the 1e-8 rule are kept.
static std::vector<char> certified_boundary(const Array<double> &y, const Array<double> &X, const Array<double> &beta,
                                            const Array<double> &eta, bool binomial, const std::vector<char> &b0)
{
	using namespace Eigen;
	const intptr_t n = X.nrow(), p = X.ncol();
	if (beta.size() != p || eta.size() != n) return b0;
	// side s_i: +1 where the boundary is η → +∞ (y = 1), −1 where it is
	// η → −∞ (y = 0); 0 where the row cannot be on the boundary.
	std::vector<double> side(n, 0.0), margin(n, -std::numeric_limits<double>::infinity());
	for (intptr_t i = 0; i < n; i++)
	{
		if (binomial && (y[i] == 1 || y[i] == 0)) side[i] = y[i] == 1 ? 1.0 : -1.0;
		else if (!binomial && y[i] == 0) side[i] = -1.0;
		if (side[i] != 0 && std::isfinite(eta[i])) margin[i] = side[i] * eta[i];
	}
	VectorXd norm(p);
	for (intptr_t j = 0; j < p; j++)
	{
		double s2 = 0;
		for (intptr_t i = 0; i < n; i++) s2 += X(i, j) * X(i, j);
		norm[j] = (s2 > 0 && std::isfinite(s2)) ? std::sqrt(s2) : 1.0;
	}
	VectorXd b_scaled(p);
	for (intptr_t j = 0; j < p; j++) b_scaled[j] = beta[j] * norm[j];
	if (!b_scaled.allFinite()) return b0;

	auto certify = [&](const std::vector<char> &B) -> bool {
		std::vector<intptr_t> rest;
		for (intptr_t i = 0; i < n; i++)
			if (!B[i]) rest.push_back(i);
		VectorXd d_scaled;
		if (rest.empty())
		{
			d_scaled = b_scaled;
		}
		else
		{
			const intptr_t nr = (intptr_t) rest.size();
			MatrixXd R(nr, p);
			for (intptr_t a = 0; a < nr; a++)
				for (intptr_t j = 0; j < p; j++) R(a, j) = X(rest[(size_t) a], j) / norm[j];
			MatrixXd small = R;
			if (nr > p)
			{
				HouseholderQR<MatrixXd> qr(R);
				small = qr.matrixQR().topRows(p).triangularView<Upper>();
			}
			JacobiSVD<MatrixXd> svd(small, ComputeFullV);
			const VectorXd &sv = svd.singularValues();
			const double smax = sv.size() > 0 ? sv[0] : 0.0;
			std::vector<intptr_t> null_cols;
			for (intptr_t k = 0; k < p; k++)
				if (k >= sv.size() || !(sv[k] > 1e-7 * smax)) null_cols.push_back(k);
			if (null_cols.empty()) return false;
			d_scaled = VectorXd::Zero(p);
			for (auto k : null_cols)
				d_scaled += svd.matrixV().col(k) * svd.matrixV().col(k).dot(b_scaled);
		}
		VectorXd d(p);
		for (intptr_t j = 0; j < p; j++) d[j] = d_scaled[j] / norm[j];
		if (!d.allFinite() || d.norm() == 0) return false;
		for (intptr_t i = 0; i < n; i++)
		{
			double xd = 0, mag = 0;
			for (intptr_t j = 0; j < p; j++)
			{
				xd += X(i, j) * d[j];
				mag += std::abs(X(i, j) * d[j]);
			}
			if (B[i])
			{
				if (!(side[i] * xd > 1e-8 * mag) || !(mag > 0)) return false;
			}
			else if (!(std::abs(xd) <= 1e-6 * mag)) return false;
		}
		return true;
	};

	intptr_t n0 = 0;
	for (char c : b0) n0 += c ? 1 : 0;
	const double thresholds[] = { 0.0, 0.5, 1.0, 2.0, 3.0, 5.0, 8.0, 12.0 };
	intptr_t last = -1;
	for (double t : thresholds)
	{
		std::vector<char> B = b0;
		intptr_t nb = 0;
		for (intptr_t i = 0; i < n; i++)
		{
			if (margin[i] > t) B[i] = 1;
			nb += B[i] ? 1 : 0;
		}
		if (nb <= n0) break;          // no row beyond the 1e-8 rule (and none at larger t)
		if (nb == last) continue;     // the same set as the previous candidate
		last = nb;
		if (certify(B)) return B;
	}
	return b0;
}

static MixedSeparation frequentist_separation(const Array<double> &y, const Array<double> &X, const Family &fam,
                                              const Array<double> &offset, const Array<String> *coef_names,
                                              const Eigen::VectorXd &mu_mixed)
{
	MixedSeparation out;
	const bool binomial = fam.name == "binomial";
	const bool counts = fam.name == "poisson" || fam.name == "negbin";
	if (!binomial && !counts) return out;
	const intptr_t n = y.size();
	try
	{
		// The negative binomial has the zeros of the Poisson: the same rows
		// and coefficients go to the boundary, and the Poisson fit needs no θ.
		const Family fam_sep = binomial ? fam : Family::poisson();
		Model fe = glm(y, X, fam_sep, false, 200, offset);
		if (fe.fitted.size() != n) return out;

		// The boundary rows by the rule of separated_coefficients (fitted
		// value within 1e-8 of the response), then made exact.
		double ybar = 0;
		for (intptr_t i = 0; i < n; i++) ybar += y[i];
		ybar /= double(std::max<intptr_t>(n, 1));
		const double tol = 1e-8, count_tol = tol * std::max(1.0, ybar);
		std::vector<char> b0(n, 0);
		intptr_t n0 = 0;
		for (intptr_t i = 0; i < n; i++)
		{
			const double mu = fe.fitted[i];
			b0[i] = binomial ? ((y[i] == 1 && 1.0 - mu < tol) || (y[i] == 0 && mu < tol)) : (y[i] == 0 && mu < count_tol);
			n0 += b0[i] ? 1 : 0;
		}
		if (n0 == 0) return out;
		Array<double> eta(n, 0.0);
		for (intptr_t i = 0; i < n; i++)
		{
			double e = offset.size() == n ? offset[i] : 0.0;
			for (intptr_t j = 0; j < X.ncol(); j++) e += X(i, j) * fe.beta[j];
			eta[i] = e;
		}
		const std::vector<char> B = certified_boundary(y, X, fe.beta, eta, binomial, b0);

		// The coefficients that the other rows do not determine, by the rule
		// of separated_coefficients, given these rows as the boundary.
		Array<double> mu_b(n, 0.0);
		for (intptr_t i = 0; i < n; i++)
			mu_b[i] = B[i] ? y[i] : (binomial ? 0.5 : std::max(1.0, ybar));
		intptr_t nb = 0;
		out.coefs = separated_coefficients(y, X, mu_b, fam_sep.name, &nb);
		if (out.coefs.empty()) return out;
		out.n_boundary = nb;
		out.all_rows = nb == n;

		// How close the mixed fit is to the response on these rows.
		const double settled_tol = 1e-6 * (binomial ? 1.0 : std::max(1.0, ybar));
		for (intptr_t i = 0; i < n && i < mu_mixed.size(); i++)
			if (B[i] && !(std::abs(y[i] - mu_mixed[i]) < settled_tol)) out.settled = false;

		std::string names;
		for (size_t k = 0; k < out.coefs.size(); k++)
		{
			if (k) names += (k + 1 == out.coefs.size()) ? " and " : ", ";
			const intptr_t j = out.coefs[k];
			names += (coef_names && j < coef_names->size())
			         ? std::string((*coef_names)[j].data(), (size_t) (*coef_names)[j].size())
			         : "#" + std::to_string(j + 1);
		}
		out.names = String(names.data(), (intptr_t) names.size());
	}
	catch (std::exception &)
	{
		// A diagnostic: a fit of the fixed effects alone that cannot be made
		// leaves the model as it is.
		out = MixedSeparation();
	}
	return out;
}

// The warning of a separated frequentist mixed model, in the words of the
// models without random effects (fitting.cpp), adapted to what is true with
// random effects (see frequentist_separation).
static String separation_warning(const MixedSeparation &s, const String &family, intptr_t p)
{
	const std::string names(s.names.data(), (size_t) s.names.size());
	const bool all = (intptr_t) s.coefs.size() == p;
	const bool plural = s.coefs.size() > 1;
	const bool one = s.n_boundary == 1;
	const std::string count = std::to_string(s.n_boundary) + (one ? " observation" : " observations");
	const std::string these = one ? "this observation" : "these observations";
	std::string msg;
	if (family == "binomial")
		msg = "The data are separated by the fixed effects: as the likelihood increases, the fitted probability of "
		      + count + " goes to " + (one ? "its" : "their") + " response (0 or 1), whatever the random effects";
	else
		msg = "The response is 0 in every observation of a part of the data that some fixed effects describe on their "
		      "own (the analogue of separation for counts): as the likelihood increases, the fitted count of "
		      + count + " goes to 0, whatever the random effects";
	if (all)
	{
		msg += "; none of the coefficients (" + names + ") can be estimated: the likelihood keeps increasing as they go "
		       "to infinity, so the estimates, standard errors and tests are meaningless";
		if (s.all_rows) msg += ", and so are the variances of the random effects, which no observation then informs";
	}
	else
	{
		msg += plural ? "; the coefficients " + names + " cannot be estimated: the likelihood keeps increasing as they "
		                "go to infinity, so their estimates, standard errors and tests are meaningless. "
		              : "; the coefficient " + names + " cannot be estimated: the likelihood keeps increasing as it goes "
		                "to infinity, so its estimate, standard error and test are meaningless. ";
		if (s.settled)
			msg += "The other coefficients and the variances of the random effects are valid: they are those of the fit "
			       "without " + these + (one ? " (its fitted value is then equal to its response whatever the "
			                                   "random effects, so it tells nothing about the random effects either)"
			                                 : " (their fitted values are then equal to their response whatever the "
			                                   "random effects, so they tell nothing about the random effects either)");
		else
			msg += "The other coefficients and the variances of the random effects are close to those of the fit "
			       "without " + these + ", to which they tend as the likelihood increases (the optimizer stopped "
			       "before " + these + " had lost all " + (one ? "its" : "their") + " influence on them)";
	}
	msg += ".";
	return String(msg.data(), (intptr_t) msg.size());
}



// =====================================================================
// The fit in two steps: the mode, then the posterior
// =====================================================================

// A fit before its posterior step: the model as the optimisation leaves it,
// and the values that the integration over the hyperparameters starts from.
// A frequentist fit is complete in this state but for its offset. The starts
// of a multi-start fit are compared in this state, since the criterion that
// ranks them is known at the mode, and the posterior step, which takes most
// of the time of a Bayesian fit, is run for the selected start alone
// (mixed_model_multistart).
struct ModeFit
{
	Model model;
	Eigen::VectorXd theta;       // the hyperparameters at the mode
	Eigen::VectorXd beta_init;   // the coefficients that the points of the rule start from (non-Gaussian)
	Eigen::VectorXd beta_hat;    // the coefficients at the mode
	Eigen::VectorXd u;           // the random effects at the mode
	intptr_t n_chol = 0;         // number of covariance parameters in theta
	// Bayesian fits: the coordinates of theta and u.
	CentredCoordinates coords;
};

static ModeFit mixed_model_mode(const Array<double> &y, const Array<double> &X,
                                const std::vector<GroupingInfo> &groups, const Family &fam,
                                FittingCallback progress,
                                const PriorSpec *priors,
                                const Array<String> *coef_names,
                                int max_iter,
                                const Array<double> &offset,
                                const InitOverrides *init_overrides,
                                Method method,
                                // The coordinates of the centred effects for the terms with priors set by the
                                // user (CentredCoordinates::of_user_priors): null for the usual ones.
                                const CentredCoordinates *user_centring = nullptr)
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
		throw error("Not enough observations to fit model (% obs, % parameter%)", n, p, p == 1 ? "" : "s");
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
	// they are reported. Bayesian fits are centred only, by the T of
	// their priors (CentredCoordinates); from here on `priors` are those
	// stated for the coordinates of the fit.
	std::vector<Eigen::MatrixXd> re_T(G);       // u = T ũ, per group
	std::vector<bool> re_centred(G, false);     // the intercept was moved to the mean of the slopes
	std::vector<std::vector<double>> z_fit(G);  // transformed Z_design, row-major
	CentredCoordinates coords;
	if (priors)
	{
		coords = user_centring ? *user_centring : CentredCoordinates::make(groups, *priors, n);
		coords.apply(lay);
		if (coords.active) priors = &coords.priors;
	}
	for (intptr_t g = 0; g < G; g++)
	{
		const intptr_t q = lay.q[g];
		re_T[g] = Eigen::MatrixXd::Identity(q, q);
		if (priors)
		{
			re_T[g] = coords.T_inv[g];
			continue;
		}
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
	// random intercept), L-BFGS otherwise (Phase 2 always: β is in it), with
	// the exact gradient for the Gaussian fits without priors and a finite-
	// difference gradient for the others, and with the restart and boundary
	// rules of checked_optimize.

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

	// Quadrature of the likelihood instead of the Laplace approximation
	// (InitOverrides::quadrature, the "quadrature" option of fit(); see
	// LikelihoodQuadrature), set in the non-Gaussian branch. After the fit,
	// the rule is checked at the estimates against a finer one, of
	// QUADRATURE_CHECK_NODES nodes or twice the nodes plus one if that is more
	// (a rule of twice the nodes plus one is not enough for a small rule: the
	// two can be wrong together), in two ways:
	//
	//   - quadrature_change (Model::quadrature_error): the reported
	//     log-likelihood less that of the finer rule;
	//   - quadrature_shift (Model::quadrature_shift): the distance from the
	//     estimates to those of the finer rule, in standard errors. With g the
	//     gradient of the finer rule's −log L at the estimates and H the
	//     Hessian of the covariance matrix, the estimates of the finer rule
	//     are about H⁻¹g away (one step of Newton's method). The finer −log L
	//     is computed at 1/8 to 4 times that step, and with Δ its largest
	//     decrease the distance is √(2Δ): the estimates are that far, in the
	//     sense of a likelihood ratio, from a point where the finer rule's
	//     likelihood is higher, and so at least that far from its maximum.
	//     Where −log L is quadratic with Hessian H this is √(gᵀH⁻¹g), the
	//     largest change of a parameter, or of any combination of them, in
	//     units of its standard error. The search matters far from the
	//     maximum, where the step is a poor guide: for the Laplace fit of the
	//     audit's clustered set (17.4 for 6.5) the step alone gives 0.38, and
	//     the likelihood ratio between the two points is 1.7.
	//
	// A fit by quadrature warns beyond QUADRATURE_TOLERANCE for the first or
	// QUADRATURE_SHIFT_TOLERANCE for the second. The first alone does not
	// bound the second, which follows from the slope of the rule's error and
	// not from its value: on the audit's set with rare events, the
	// log-likelihood of 7 nodes is within 0.008 at its estimates, whose SD of
	// the speakers is 3.54 for 3.87 (0.25 standard error).
	//
	// A fit by the Laplace approximation (laplace_check below) warns beyond
	// LAPLACE_SHIFT_TOLERANCE for the second: its log-likelihood always
	// differs from the integral, which matters when the estimates move. Half
	// a standard error: the audit's sets with two binary rows per speaker
	// are beyond it (0.53 to 2.2; the SD of the speakers is 22 % too low on
	// the least of them), its set with four rows per speaker and 40 speakers
	// who differ little is not (0.30; SD 8 % too low), nor are 60 simulated
	// speakers with four rows each (0.36), nor counts (0.15 and 0.22). The
	// distance grows as the square root of the number of speakers: the same
	// bias weighs more as the standard errors shrink (3.2 for 3,000 speakers
	// with three rows each, SD 12 % too low).
	//
	// The check of a Laplace fit costs evaluations of the finer rule on every
	// row, and it is first made with LAPLACE_SCREEN_NODES nodes: where the
	// Laplace approximation is close these give the same distance as
	// QUADRATURE_CHECK_NODES to three digits (0.295, 0.535, 0.125, 0.145,
	// 0.225, 3.231 on six of the sets above), and they differ on the sets with
	// extreme clustering (2.5 for 0.83, 1.8 for 2.2). Beyond
	// LAPLACE_SCREEN_SHIFT the check is made again with
	// QUADRATURE_CHECK_NODES, whose result is the one kept. On 100,000 rows of
	// 2,000 speakers the fit then takes 5 % longer instead of 13 %.
	constexpr double QUADRATURE_TOLERANCE = 0.01;
	constexpr double QUADRATURE_SHIFT_TOLERANCE = 0.1;
	constexpr double LAPLACE_SHIFT_TOLERANCE = 0.5;
	constexpr double LAPLACE_SCREEN_SHIFT = 0.25;
	constexpr int LAPLACE_SCREEN_NODES = 25;
	constexpr int QUADRATURE_CHECK_NODES = 101;
	const int quadrature_nodes = init_overrides ? init_overrides->quadrature : 0;
	if (quadrature_nodes > 1)
	{
		const String why = LikelihoodQuadrature::refusal(lay, fam.name, priors != nullptr);
		if (!why.empty()) throw error("%", why);
	}
	// A fit by the Laplace approximation, which is the rule with one node, of a
	// model the quadrature is offered for: the same check against the finer
	// rule (quadrature_finer alone is set).
	const bool laplace_check = !priors && quadrature_nodes <= 1 && !is_gaussian
	                           && (!init_overrides || init_overrides->quadrature_check)
	                           && LikelihoodQuadrature::refusal(lay, fam.name, false).empty();
	std::optional<LikelihoodQuadrature> quadrature, quadrature_finer;
	int quadrature_check_nodes = 0;
	double quadrature_change = 0.0;
	double quadrature_shift = std::numeric_limits<double>::quiet_NaN();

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
		if (init_overrides && (intptr_t) init_overrides->theta_start.size() == outer_dim_gauss)
			theta = Eigen::Map<const Eigen::VectorXd>(init_overrides->theta_start.data(), outer_dim_gauss);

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

		const bool given_start = init_overrides && (intptr_t) init_overrides->theta_start.size() == outer_dim_pirls;
		if (is_nb && G > 0 && !given_start)
		{
			// A starting point: no check of its Laplace approximation.
			InitOverrides start_only;
			start_only.quadrature_check = false;
			auto pois_model = mixed_model(y, X, groups, Family::poisson(), nullptr, nullptr, nullptr, 200, Array<double>(),
			                              &start_only);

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
					// (Triangular but for the order of the terms in a Bayesian fit.)
					const Eigen::MatrixXd Iq = Eigen::MatrixXd::Identity(qg, qg);
					Eigen::MatrixXd Ti = re_T[g].isUpperTriangular()
					                     ? Eigen::MatrixXd(re_T[g].triangularView<Eigen::Upper>().solve(Iq))
					                     : Eigen::MatrixXd(re_T[g].partialPivLu().solve(Iq));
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

		if (given_start) theta = Eigen::Map<const Eigen::VectorXd>(init_overrides->theta_start.data(), outer_dim_pirls);

		// Create PirlsObjective after beta_init is finalized

		PirlsObjective pirls_obj{fam, Xm, ym, lay, n, p, beta_init, n_chol, priors, coef_names, off_ptr};

		// Polish mode (used by multi-start wrapper for diagnostics):
		// tighten gradient tolerance by ~3 orders. (It also used to shrink
		// the FD step from 1e-2 to 1e-4, which is now the step of every
		// fit: OUTER_FD_STEP.)
		double pirls_grad_tol = 1e-8;
		double pirls_h_scale  = OUTER_FD_STEP;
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

		// The starting value of θ above comes from the counts alone. With an
		// offset that spans many orders of magnitude and is at odds with them,
		// θ̂ is far smaller, and the search can leave for θ → 0, where the
		// likelihood is flat in β: start from the best of a few values.
		if (is_nb && off_ptr && off_ptr->size() > 0 && off_ptr->maxCoeff() - off_ptr->minCoeff() > 10.0)
		{
			const Eigen::VectorXd keep_u = pirls_obj.last_u;
			Eigen::VectorXd trial = theta;
			double best = pirls_obj.eval(trial);
			for (double t : {1.0, 0.3, 0.1, 0.03, 0.01, 0.003})
			{
				pirls_obj.last_u = keep_u;
				trial[n_chol] = std::log(t);
				const double f = pirls_obj.eval(trial);
				if (objective_valid(f) && !(objective_valid(best) && best <= f)) { best = f; theta = trial; }
			}
			pirls_obj.last_u = keep_u;
		}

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
		if (quadrature_nodes > 1) quadrature.emplace(lay, Xm, ym, off_ptr, n, p, n_chol, fam.name, quadrature_nodes);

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
				joint_obj.quad = quadrature ? &*quadrature : nullptr;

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
				auto res2 = run_checked(framed_joint, joint_frame, phi2, max_iter, 1e-8, progress, OUTER_FD_STEP,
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
							auto res3 = run_checked(framed_held, held, phi_b, max_iter, 1e-8, progress, OUTER_FD_STEP,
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

	// Quadrature of the likelihood: the log-likelihood reported is that of the
	// rule (the objective of Phase 2), and the rule is checked at the estimates
	// against a finer one (see QUADRATURE_TOLERANCE).
	if (quadrature && objective_valid(final_inner.laplace_nll))
	{
		Eigen::VectorXd phi_hat(p + saved_theta.size());
		phi_hat.head(p) = beta_hat;
		phi_hat.tail(saved_theta.size()) = saved_theta;
		final_inner.laplace_nll = likelihood_quadrature_nll(*quadrature, phi_hat, final_inner.u);
		final_inner.laplace_method.clear();
		quadrature_finer.emplace(*quadrature);
		quadrature_check_nodes = std::max(2 * quadrature->nodes + 1, QUADRATURE_CHECK_NODES);
		quadrature_finer->set_nodes(quadrature_check_nodes);
		quadrature_change = final_inner.laplace_nll - likelihood_quadrature_nll(*quadrature_finer, phi_hat, final_inner.u);
	}
	else if (laplace_check && objective_valid(final_inner.laplace_nll))
	{
		Eigen::VectorXd phi_hat(p + saved_theta.size());
		phi_hat.head(p) = beta_hat;
		phi_hat.tail(saved_theta.size()) = saved_theta;
		// First against LAPLACE_SCREEN_NODES nodes (see LAPLACE_SCREEN_SHIFT).
		quadrature_check_nodes = LAPLACE_SCREEN_NODES;
		quadrature_finer.emplace(lay, Xm, ym, off_ptr, n, p, saved_n_chol, fam.name, quadrature_check_nodes);
		quadrature_change = final_inner.laplace_nll - likelihood_quadrature_nll(*quadrature_finer, phi_hat, final_inner.u);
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
		chk.quad = quadrature ? &*quadrature : nullptr;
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

		// Bayesian fits with random effects: this covariance is a placeholder
		// that the integration over the hyperparameters replaces
		// (inla_grid_integrate_*, same condition), so it is computed in the
		// Schur form of the same matrix, without the (p + J)² Henderson matrix
		// and its inverse (audit A5b-F5: seconds for a few thousand levels).
		bool schur_vcov = false;
		if (priors && G > 0 && saved_theta.size() > 0 && lay.J_total > 0)
		{
			const Eigen::MatrixXd Lambda = coef_names ? resolve_fixed_prior(*priors, *coef_names, p).precision()
			                                          : Eigen::MatrixXd::Zero(p, p);
			LatentHessian lh;
			if (beta_schur_log_det(w_se, Xm, D_inv_final, lay, n, p, Lambda, &lh))
			{
				vcov = lh.llt_S.solve(Eigen::MatrixXd::Identity(p, p));
				schur_vcov = true;
			}
		}
		// Frequentist fits: the same Schur form, Var(β̂ | θ̂) = S⁻¹ with
		// S = X'WX − K'M⁻¹K, K = Z'WX and M = Z'WZ + D⁻¹ (one q × q block per
		// level for one grouping factor, a sparse LDLᵀ for several: see
		// LatentHessian). It is the top-left block of the inverse of the
		// Henderson matrix below, which has the size of the random effects:
		// built, factorised and inverted as a dense matrix, that one took
		// 245 s and 2.4 GB for 12,000 speakers (a logistic model with a random
		// intercept, three rows per speaker), growing as the cube and the
		// square of their number, where the whole fit now takes 5 s and 80 MB.
		// The two forms agree to rounding (4e-12 of a standard error at most
		// on the fits of the test suite, 2e-7 on a separated one). The matrix is
		// positive definite exactly when M and S are; when they are not, the
		// dense form below is used as before (Student's t: with the expected
		// information first, as there).
		else if (!priors && G > 0 && lay.J_total > 0)
		{
			const Eigen::MatrixXd no_prior = Eigen::MatrixXd::Zero(p, p);
			LatentHessian lh;
			bool ok = beta_schur_log_det(w_se, Xm, D_inv_final, lay, n, p, no_prior, &lh).has_value();
			if (!ok && student_observed_info)
			{
				// The observed information is indefinite: the expected one,
				// (ν+1) / ((ν+3)σ²) for every observation (see below).
				const double sig = fam_used.sigma, nu_f = fam_used.nu;
				const Eigen::VectorXd w_expected = Eigen::VectorXd::Constant(n, (nu_f + 1.0) / ((nu_f + 3.0) * sig * sig));
				ok = beta_schur_log_det(w_expected, Xm, D_inv_final, lay, n, p, no_prior, &lh).has_value();
			}
			if (ok)
			{
				vcov = lh.llt_S.solve(Eigen::MatrixXd::Identity(p, p));
				schur_vcov = true;

				// Beta: φ profiled out (see below for the terms). φ joins the
				// fixed effects as one more column, with K_βφ and K_φφ in its
				// row of X'WX and K_uφ as its column of K, and Var(β̂) is the
				// top-left p × p block of the inverse of the Schur complement
				// of size p + 1. Kept only if that matrix is positive definite.
				if (fam_used.name == "beta")
				{
					const double phi_b = fam_used.phi;
					const double tri_phi = boost::math::trigamma(phi_b);
					const intptr_t J = lay.J_total;
					Eigen::VectorXd k_beta = Eigen::VectorXd::Zero(p), k_u = Eigen::VectorXd::Zero(J);
					double K_ff = 0.0;
					for (intptr_t i = 0; i < n; i++)
					{
						const double mi = std::clamp(final_inner.mu[i], 1e-10, 1.0 - 1e-10);
						const double a = mi * phi_b, b = (1.0 - mi) * phi_b;
						const double tri_a = boost::math::trigamma(a), tri_b = boost::math::trigamma(b);
						const double c_i = mi * (1.0 - mi) * phi_b * (mi * tri_a - (1.0 - mi) * tri_b);
						K_ff += mi * mi * tri_a + (1.0 - mi) * (1.0 - mi) * tri_b - tri_phi;
						for (intptr_t j = 0; j < p; j++) k_beta[j] += Xm(i, j) * c_i;
						for (intptr_t g = 0; g < G; g++)
						{
							const intptr_t qg = lay.q[g];
							const intptr_t base = lay.offset[g] + groups[g].indices[i] * qg;
							for (intptr_t t = 0; t < qg; t++) k_u[base + t] += lay.Z(g, i, t) * c_i;
						}
					}
					// M⁻¹ K_uφ.
					Eigen::VectorXd Mi_k_u(J);
					if (G == 1)
					{
						const intptr_t q0 = lay.q[0];
						for (intptr_t j = 0; j < lay.J[0]; j++)
							Mi_k_u.segment(j * q0, q0) = lh.blocks[(size_t) j].solve(k_u.segment(j * q0, q0));
					}
					else Mi_k_u = lh.sparse->solve(k_u);
					Eigen::MatrixXd S_ext(p + 1, p + 1);
					S_ext.topLeftCorner(p, p) = lh.llt_S.reconstructedMatrix();
					S_ext.col(p).head(p) = k_beta - lh.MiK.transpose() * k_u;
					S_ext.row(p).head(p) = S_ext.col(p).head(p).transpose();
					S_ext(p, p) = K_ff - k_u.dot(Mi_k_u);
					Eigen::LDLT<Eigen::MatrixXd> ldlt_ext(S_ext);
					if (ldlt_ext.info() == Eigen::Success && ldlt_ext.isPositive())
					{
						const Eigen::MatrixXd Se_inv = ldlt_ext.solve(Eigen::MatrixXd::Identity(p + 1, p + 1));
						Eigen::MatrixXd vcov_ext = Se_inv.topLeftCorner(p, p);
						bool ext_ok = vcov_ext.allFinite();
						for (intptr_t j = 0; ext_ok && j < p; j++)
							if (vcov_ext(j, j) <= 0) ext_ok = false;
						if (ext_ok) vcov = std::move(vcov_ext);
					}
				}
			}
		}
		if (!schur_vcov)
		{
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
	// prior strength.  A tolerance of 1e-10 of the range of the predictor
	// on the within-level range handles floating-point exact-equality while
	// letting any genuine within-level variation pass.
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

				const double range = *std::max_element(z_max.begin(), z_max.end()) - *std::min_element(z_min.begin(), z_min.end());
				bool constant_within_all_levels = true;
				for (intptr_t j = 0; j < J; j++)
				{
					if (z_max[j] - z_min[j] > 1e-10 * range) {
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

	// Separation by the fixed effects (audit A9-a; see frequentist_separation).
	// Frequentist fits only (a Bayesian fit makes its own check, after the
	// integration), with random effects (without them, fitting.cpp makes the
	// check of the fixed-effects models).
	MixedSeparation separation;
	if (!priors && G > 0 && !invalid_end && (fam.name == "binomial" || fam.name == "poisson" || fam.name == "negbin"))
		separation = frequentist_separation(y, X, fam, offset, coef_names, final_inner.mu);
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
		joint_obj_vc.quad = quadrature ? &*quadrature : nullptr;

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
		// Quadrature of the likelihood: the distance to the estimates of the
		// finer rule (see QUADRATURE_SHIFT_TOLERANCE), in as few evaluations of
		// that rule as it takes (each costs its number of nodes times the rows).
		auto distance_to_finer = [&]() -> double {
			LaplaceJointObjective fine_obj{fam, Xm, ym, lay, n, p, saved_n_chol, priors, coef_names, off_ptr};
			fine_obj.last_u = final_inner.u;
			fine_obj.quad = &*quadrature_finer;
			FramedObjective<LaplaceJointObjective> framed_fine{fine_obj, joint_frame};
			HeldObjective held_fine{framed_fine, t_hat, free_idx};
			// The gradient of the finer −log L, by one step per coordinate of
			// 1 % of its conditional standard error (backwards against the
			// box), less the second-order term of that step, taken from H: the
			// two rules have nearly the same curvature, and what is left of the
			// error is 0.005 standard error times their relative difference.
			const double f0 = held_fine.eval(x_hat);
			Eigen::VectorXd grad(nf);
			bool grad_ok = objective_valid(f0);
			for (intptr_t a = 0; a < nf && grad_ok; a++)
			{
				const double h = 1e-2 / std::sqrt(H_free(a, a));
				const double side = (x_hat[a] + h <= box_free.hi[a]) ? 1.0 : -1.0;
				Eigen::VectorXd x = x_hat;
				x[a] += side * h;
				const double f = (x[a] >= box_free.lo[a]) ? held_fine.eval(x) : std::numeric_limits<double>::quiet_NaN();
				grad_ok = objective_valid(f);
				if (grad_ok) grad[a] = side * ((f - f0) / h - 0.5 * h * H_free(a, a));
			}
			if (!grad_ok) return std::numeric_limits<double>::quiet_NaN();
			// The step of Newton's method towards the estimates of the finer
			// rule, and the decrease of its −log L there. Where it is the
			// decrease of a quadratic function with Hessian H (within 10 %),
			// that is the largest one along the step; otherwise the step is a
			// poor guide, and 1/8 to 4 times the step are tried as well.
			const Eigen::VectorXd step = ldlt_full.solve(grad);
			const double predicted = 0.5 * grad.dot(step);
			if (!step.allFinite() || !std::isfinite(predicted)) return std::numeric_limits<double>::quiet_NaN();
			auto decrease_at = [&](double t) {
				Eigen::VectorXd x = x_hat - t * step;
				for (intptr_t a = 0; a < nf; a++) x[a] = std::clamp(x[a], box_free.lo[a], box_free.hi[a]);
				const double f = held_fine.eval(x);
				return objective_valid(f) ? f0 - f : 0.0;
			};
			double decrease = std::max(0.0, decrease_at(1.0));
			if (predicted > 1e-6 && std::abs(decrease - predicted) > 0.1 * predicted)
				for (const double t : {0.125, 0.25, 0.5, 2.0, 4.0}) decrease = std::max(decrease, decrease_at(t));
			return std::sqrt(2.0 * decrease);
		};
		if (quadrature_finer && nf > 0 && H_free.allFinite() && ldlt_full.info() == Eigen::Success && ldlt_full.isPositive())
		{
			quadrature_shift = distance_to_finer();
			// A Laplace fit that the first rule puts beyond LAPLACE_SCREEN_SHIFT:
			// the check again, with QUADRATURE_CHECK_NODES.
			if (!quadrature && quadrature_shift > LAPLACE_SCREEN_SHIFT)
			{
				quadrature_check_nodes = QUADRATURE_CHECK_NODES;
				quadrature_finer->set_nodes(quadrature_check_nodes);
				quadrature_change = final_inner.laplace_nll - likelihood_quadrature_nll(*quadrature_finer, phi_hat, final_inner.u);
				quadrature_shift = distance_to_finer();
			}
		}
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
		if (!joint_ok && !priors && !separation.empty())
		{
			// Separated data (audit A9-a): the likelihood is flat in the
			// limit along the coefficients that cannot be estimated, which
			// is why the Hessian is not positive definite. With every
			// coefficient in that case, the separation warning already says
			// that no standard error means anything.
			if ((intptr_t) separation.coefs.size() < p)
				vcov_warning = String(
					"Because of the separation, the Hessian of the log-likelihood in all the parameters is not "
					"positive definite at the estimates (the likelihood flattens out along the coefficients that "
					"cannot be estimated), so the standard errors of the other fixed effects are computed given the "
					"variance parameters (the conditional covariance, lme4's vcov(use.hessian = FALSE)): they do not "
					"take the uncertainty of the variance parameters into account and are too small.");
		}
		else if (!joint_ok && !priors)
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
	//   (3) eval_pirls_grid_point       (Bayesian integration grid)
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
	model.quadrature = quadrature ? quadrature->nodes : 0;
	if (quadrature_finer && !invalid_end)
	{
		model.quadrature_error = quadrature_change;
		model.quadrature_shift = quadrature_shift;
	}
	model.well_identified = well_identified_flag;
	model.fit_warning = identifiability_msg;
	if (gauss_digits_lost) model.well_identified = false;

	// Separation (audit A9-a): first, since it explains the warnings below.
	if (!separation.empty())
	{
		String msg = separation_warning(separation, fam.name, p);
		if (!model.fit_warning.empty())
		{
			msg.append(String("\n"));
			msg.append(model.fit_warning);
		}
		model.fit_warning = std::move(msg);
		model.well_identified = false;
	}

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
	// Quadrature of the likelihood: the rule has not converged at the estimates.
	if (quadrature && !invalid_end
	    && !(std::abs(quadrature_change) <= QUADRATURE_TOLERANCE && !(quadrature_shift > QUADRATURE_SHIFT_TOLERANCE)))
	{
		String msg;
		if (!std::isfinite(quadrature_change))
			msg = String::format("The quadrature could not be checked: the log-likelihood cannot be computed at the estimates "
			                     "with %d nodes instead of %d.", quadrature_check_nodes, quadrature->nodes);
		else if (std::isfinite(quadrature_shift))
			msg = String::format("The quadrature has not converged: with %d nodes instead of %d, the log-likelihood at the "
			                     "estimates changes by %.2g, and the estimates are expected to change by about %.2g standard "
			                     "errors. Increase the number of nodes.", quadrature_check_nodes, quadrature->nodes,
			                     std::abs(quadrature_change), quadrature_shift);
		else
			msg = String::format("The quadrature has not converged: with %d nodes instead of %d, the log-likelihood at the "
			                     "estimates changes by %.2g. The estimates may change with more nodes: increase their number.",
			                     quadrature_check_nodes, quadrature->nodes, std::abs(quadrature_change));
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}
	// The Laplace approximation of a model the quadrature is offered for: the
	// estimates would move with the integral computed by quadrature.
	if (!quadrature && quadrature_finer && !invalid_end && quadrature_shift > LAPLACE_SHIFT_TOLERANCE)
	{
		String msg = String::format(
			"The Laplace approximation of the likelihood is not accurate enough for these data: with adaptive quadrature "
			"(%d nodes), the estimates are expected to change by about %.2g standard errors. Fit the model by quadrature, "
			"with 25 nodes or more (option \"quadrature\", or \"Quadrature nodes\" in the fitting options).",
			quadrature_check_nodes, quadrature_shift);
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}

	// ── Non-convergence ─────────────────────────────────────────────
	//
	// A fit that did not converge always says why (audit A3b-F5).
	// (A Student-t fit stopped on a bound of ν with the likelihood still
	// increasing inside already says so above.)
	const bool still_increasing = nonconv_reason.empty()
	    || std::string(nonconv_reason.data(), (size_t) nonconv_reason.size()).find("still increasing") != std::string::npos;
	if (!converged && !nu_bound_not_optimal && !separation.empty() && !invalid_end && still_increasing)
	{
		// Separated data (audit A9-a): the likelihood has no maximum to
		// reach, and the optimizer stops where its increase has become too
		// small to follow. The fit stays reported as not converged. (Another
		// reason, a point where the likelihood cannot be evaluated, keeps its
		// own message below.)
		String msg("The optimizer did not converge: ");
		msg.append(nonconv_reason.empty()
		           ? String("it stopped before reaching a maximum of the likelihood")
		           : nonconv_reason);
		msg.append(String(", as it must when the data are separated: the likelihood has no maximum, since it keeps "
		                  "increasing as the coefficients named above go to infinity."));
		if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
		model.fit_warning.append(msg);
	}
	else if (!converged && !nu_bound_not_optimal)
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

	ModeFit fit;
	fit.model = std::move(model);
	fit.theta = std::move(saved_theta);
	fit.beta_init = std::move(saved_beta_init);
	fit.beta_hat = std::move(beta_hat);
	fit.u = std::move(final_inner.u);
	fit.n_chol = saved_n_chol;
	fit.coords = std::move(coords);
	return fit;
}


// For a term with priors set by the user and a predictor far from zero: a
// second search for the mode, in the coordinates of D_c, and the two frames of
// the integration (inla_hyper_rule_two). Empty for every other model.
//
//   1. The mode under the same priors stated on D_c: a posterior that is
//      regular in these coordinates and lies where the likelihood puts the
//      ridge.
//   2. From there, the mode of the posterior density of θ, the user's
//      hyperparameters: the function that the first search maximises, seen in
//      the coordinates of D_c. (Not the density of the parameters of D_c, which
//      is unbounded where an SD at zero vanishes.)
//
// Both searches maximise one function, so that the better of the two is the
// mode, and takes the place of `fit` if it is the second. The frame of the
// ridge stands at the mode of step 2 if it is still on the ridge, otherwise at
// that of step 1, so that the ridge is explored in any case.
static std::optional<SecondMode> second_mode(ModeFit &fit, const Array<double> &y, const Array<double> &X,
                                             const std::vector<GroupingInfo> &groups, const Family &fam,
                                             const PriorSpec *priors, const Array<String> *coef_names,
                                             int max_iter, const Array<double> &offset)
{
	const intptr_t n = y.size(), p = X.ncol();
	if (groups.empty() || fit.theta.size() == 0 || fit.coords.active) return std::nullopt;
	SecondMode sm;
	sm.coords = CentredCoordinates::of_user_priors(groups, *priors, n);
	if (!sm.coords.active) return std::nullopt;

	const GroupLayout lay = GroupLayout::build(groups);
	InitOverrides ov;
	if (fam.name == "student") { ov.has_nu_init = true; ov.nu_init = std::exp(fit.theta[fit.n_chol + 1]); }
	ModeFit ridge, other;
	try
	{
		CentredCoordinates stated = sm.coords;
		stated.priors.random_centring.clear();
		ridge = mixed_model_mode(y, X, groups, fam, nullptr, priors, coef_names, max_iter, offset, &ov, Method::ML, &stated);
		ov.theta_start.assign(ridge.theta.data(), ridge.theta.data() + ridge.theta.size());
		stated = sm.coords;
		stated.priors.density_of_centred = true;
		other = mixed_model_mode(y, X, groups, fam, nullptr, priors, coef_names, max_iter, offset, &ov, Method::ML, &stated);
	}
	catch (const std::exception &)
	{
		if (!fit.model.fit_warning.empty()) fit.model.fit_warning.append(String("\n"));
		fit.model.fit_warning.append(String(
			"The mode of the standard deviations and correlations of the random effects could not be checked by a second "
			"search, although a numeric predictor of the random slopes is far from zero: the posterior summaries may be "
			"wrong. Center this predictor."));
		return std::nullopt;
	}
	const Eigen::VectorXd theta = sm.coords.to_user(other.theta, lay);
	Eigen::VectorXd u = other.u;
	for (intptr_t g = 0; g < lay.G; g++)
		for (intptr_t j = 0; j < lay.J[g]; j++)
		{
			const intptr_t at = lay.offset[g] + j * lay.q[g];
			u.segment(at, lay.q[g]) = sm.coords.T_inv[(size_t) g] * other.u.segment(at, lay.q[g]);
		}

	Eigen::Map<Matrix<double>> Xm(const_cast<double *>(X.data()), n, p);
	Eigen::Map<ColVector<double>> ym(const_cast<double *>(y.data()), n);
	Eigen::VectorXd off;
	if (!offset.empty()) off = Eigen::Map<const Eigen::VectorXd>(offset.data(), n);
	const Eigen::VectorXd *off_ptr = offset.empty() ? nullptr : &off;
	double f0, f1;
	if (fam.name == "gaussian")
	{
		GaussianCholObjective obj{Xm, ym, lay, n, p, fit.n_chol, priors, coef_names, off_ptr};
		f0 = obj.eval(fit.theta);
		f1 = obj.eval(theta);
	}
	else
	{
		PirlsObjective obj{fam, Xm, ym, lay, n, p, fit.beta_init, fit.n_chol, priors, coef_names, off_ptr};
		obj.last_u = fit.u;
		f0 = obj.eval(fit.theta);
		obj.last_u = u;
		f1 = obj.eval(theta);
	}
	bool usable = theta.allFinite() && objective_valid(f1);
	{
		intptr_t pos = 0;
		for (intptr_t q : lay.q)
		{
			for (intptr_t j = q; j < n_chol_params(q); j++) usable = usable && std::abs(theta[pos + j]) <= RULE_OMEGA_MAX;
			pos += n_chol_params(q);
		}
	}
	const bool still_on_ridge = usable && sm.coords.on_ridge(theta, other.theta, lay);
	const bool better = usable && !(f0 <= f1);
	sm.apart = !usable || !((theta - fit.theta).cwiseAbs().maxCoeff() <= 1.0);
	sm.star = still_on_ridge ? other.theta : ridge.theta;
	sm.regular = better && !still_on_ridge ? theta : fit.theta;
	sm.best = better && still_on_ridge ? 1 : 0;
	if (diag_grid_on())
		std::fprintf(stderr, "PHON_DIAG_GRID two searches: -log posterior %.4f (coordinates of the user's columns), %.4f "
		             "(centred effects, %s the ridge); %s\n", f0, f1, still_on_ridge ? "on" : "off", sm.apart ? "apart" : "agree");
	if (better)
	{
		fit = std::move(other);
		fit.theta = theta;
		fit.u = std::move(u);
		fit.coords = CentredCoordinates();
		if (fam.name != "gaussian") fit.model.mode_objective = f1;
	}
	return sm;
}

// The second step of mixed_model(): the posterior of a Bayesian fit, from the
// mode that mixed_model_mode() found, with the same data. Without priors
// there is nothing to integrate, and only the offset is attached.
static void mixed_model_posterior(ModeFit &fit, const Array<double> &y, const Array<double> &X,
                                  const std::vector<GroupingInfo> &groups, const Family &fam,
                                  const PriorSpec *priors, const Array<String> *coef_names,
                                  int max_iter, const Array<double> &offset)
{
	std::optional<SecondMode> second;
	if (priors) second = second_mode(fit, y, X, groups, fam, priors, coef_names, max_iter, offset);
	const SecondMode *const secondp = second ? &*second : nullptr;
	Model &model = fit.model;

	// ── Bayesian posterior ──────────────────────────────────────────
	//
	// When priors are supplied, run INLA grid integration over the
	// hyperparameters to get mixture-of-Gaussians posteriors for β
	// and marginal posteriors for variance components.
	//   - Gaussian: θ = (chol_params, log σ)
	//   - Non-Gaussian: θ = (chol_params, [log disp...])

	if (priors)
	{
		// The data as the fit saw them: the columns of the random effects
		// centred as in mixed_model_mode (CentredCoordinates).
		const intptr_t n = y.size();
		const intptr_t p = X.ncol();
		const bool is_gaussian = (fam.name == "gaussian");
		std::unique_ptr<Eigen::VectorXd> off_storage;
		const Eigen::VectorXd *off_ptr = nullptr;
		if (!offset.empty()) {
			off_storage = std::make_unique<Eigen::VectorXd>(
				Eigen::Map<const Eigen::VectorXd>(offset.data(), n));
			off_ptr = off_storage.get();
		}
		GroupLayout lay = GroupLayout::build(groups);
		fit.coords.apply(lay);
		const CentredCoordinates *coords = fit.coords.active ? &fit.coords : nullptr;
		const intptr_t G = lay.G;
		Eigen::Map<Matrix<double>> Xm(const_cast<double *>(X.data()), n, p);
		Eigen::Map<ColVector<double>> ym(const_cast<double *>(y.data()), n);
		const Eigen::VectorXd &saved_theta = fit.theta;
		const Eigen::VectorXd &saved_beta_init = fit.beta_init;
		const Eigen::VectorXd &beta_hat = fit.beta_hat;
		const intptr_t saved_n_chol = fit.n_chol;

		model.estimation = Estimation::Bayesian;
		model.priors = *priors;          // as the user or the defaults state them
		if (coords) priors = &coords->priors;

		if (is_gaussian && saved_theta.size() > 0 && G > 0)
		{
			GaussianCholObjective gauss_obj{Xm, ym, lay, n, p,
			                                 saved_n_chol, priors, coef_names, off_ptr};
			inla_grid_integrate_gaussian(model, gauss_obj, saved_theta,
			                              Xm, ym, lay, n, p, saved_n_chol,
			                              priors, coef_names, off_ptr, coords, secondp);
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
			                           fit.u, nullptr, coords, secondp);

			// Separation by the fixed effects (audit A5b-F6): if a direction b
			// of the coefficients separates the data (x_i'b ≥ 0 where y = 1,
			// ≤ 0 where y = 0; counts all 0 where some coefficients act alone),
			// the likelihood increases along it whatever the random effects,
			// and the posterior rests on the prior on that side, as in a model
			// without random effects (bayesian_adjust). Detected as there,
			// on a fit of the fixed effects alone (an ML fit, which runs off
			// to infinity along such a direction).
			if (fam.name == "binomial" || fam.name == "poisson" || fam.name == "negbin")
			{
				try
				{
					const Family fam_sep = fam.name == "binomial" ? fam : Family::poisson();
					const auto t_sep = std::chrono::steady_clock::now();
					Model fe = glm(y, X, fam_sep, false, 200, offset);
					if (diag_grid_on())
						std::fprintf(stderr, "PHON_DIAG_GRID timing: separation check %.3f s\n",
						             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_sep).count());
					intptr_t n_boundary = 0;
					auto sep = separated_coefficients(y, X, fe.fitted, fam_sep.name, &n_boundary);
					if (!sep.empty())
					{
						std::string names;
						for (size_t k = 0; k < sep.size(); k++)
						{
							if (k) names += (k + 1 == sep.size()) ? " and " : ", ";
							const intptr_t j = sep[k];
							names += (coef_names && j < coef_names->size())
							         ? std::string((*coef_names)[j].data(), (size_t) (*coef_names)[j].size())
							         : "#" + std::to_string(j + 1);
						}
						std::string msg = (fam.name == "binomial" ? std::string("The data are separated by the fixed effects")
						                   : std::string("The response is 0 in a part of the data that some fixed effects describe on their own"))
						                  + ": for " + names + ", the posterior rests on the prior on one side and is skewed, so "
						                  "its normal approximation given the hyperparameters is rough.";
						if (!model.fit_warning.empty()) model.fit_warning.append(String("\n"));
						model.fit_warning.append(String(msg.data(), (intptr_t) msg.size()));
						model.well_identified = false;
					}
				}
				catch (std::exception &)
				{
					// The check is a diagnostic: a fit of the fixed effects alone
					// that cannot be made leaves the model as it is.
				}
			}
		}
		else if (!is_gaussian && saved_theta.size() > 0 && G == 0)
		{
			// Fixed-effects-only Bayesian non-Gaussian (Student-t, NB, Beta):
			// the same rule over the dispersion parameters alone (1-D for
			// NB/Beta, 2-D for Student-t), and the log marginal from its
			// points (see no_re_bayesian_laplace). WAIC and LOO draw the
			// dispersion with β, so that p_waic counts it.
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
}


// =====================================================================
// Public entry point
// =====================================================================

std::vector<double> random_term_centring(const GroupingInfo &g)
{
	const intptr_t q = g.nterms;
	std::vector<double> T((size_t) (q * q), 0.0);
	bool identity = true;
	for (intptr_t k = 0; k < q; k++)
	{
		T[(size_t) (k * q + k)] = 1.0;
		if ((intptr_t) g.term_numeric.size() != q || (intptr_t) g.term_factor.size() != q) continue;
		auto fk = g.term_factor[(size_t) k];
		std::sort(fk.begin(), fk.end());
		std::vector<std::string> nk;
		for (auto &x : g.term_numeric[(size_t) k]) nk.push_back(x.first);
		std::sort(nk.begin(), nk.end());
		for (intptr_t j = 0; j < q; j++)
		{
			if (j == k) continue;
			auto fj = g.term_factor[(size_t) j];
			std::sort(fj.begin(), fj.end());
			if (fj != fk) continue;
			std::vector<std::string> nj;
			for (auto &x : g.term_numeric[(size_t) j]) nj.push_back(x.first);
			std::sort(nj.begin(), nj.end());
			if (nj.size() <= nk.size() || !std::includes(nj.begin(), nj.end(), nk.begin(), nk.end())) continue;
			std::vector<std::string> left = nk;
			double w = 1.0;
			for (auto &[var, mean] : g.term_numeric[(size_t) j])
			{
				auto it = std::find(left.begin(), left.end(), var);
				if (it != left.end()) left.erase(it);
				else w *= mean;
			}
			if (std::isfinite(w) && w != 0.0)
			{
				T[(size_t) (k * q + j)] = w;
				identity = false;
			}
		}
	}
	return identity ? std::vector<double>() : T;
}

std::optional<FarPredictor> far_predictor_of_user_priors(const std::vector<GroupingInfo> &groups, const PriorSpec &priors,
                                                         intptr_t n)
{
	// (The condition of CentredCoordinates::of_user_priors.)
	if (!priors.random_centring.empty()) return std::nullopt;
	for (const auto &g : groups)
	{
		const std::vector<double> T = random_term_centring(g);
		if (T.empty()) continue;
		const auto pair = CentredCoordinates::far_from_zero(g, T, n);
		if (!pair) continue;
		// The variables of column j that are not in column k.
		std::vector<std::string> of_k;
		for (auto &x : g.term_numeric[(size_t) pair->first]) of_k.push_back(x.first);
		FarPredictor out;
		for (auto &x : g.term_numeric[(size_t) pair->second])
		{
			auto it = std::find(of_k.begin(), of_k.end(), x.first);
			if (it != of_k.end()) of_k.erase(it);
			else out.predictor += (out.predictor.empty() ? "" : ":") + x.first;
		}
		out.group = std::string(g.name.data(), (size_t) g.name.size());
		return out;
	}
	return std::nullopt;
}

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
	const auto t_mode = std::chrono::steady_clock::now();
	ModeFit fit = mixed_model_mode(y, X, groups, fam, progress, priors, coef_names, max_iter, offset,
	                               init_overrides, method);
	const auto t_posterior = std::chrono::steady_clock::now();
	mixed_model_posterior(fit, y, X, groups, fam, priors, coef_names, max_iter, offset);
	if (diag_grid_on())
		std::fprintf(stderr, "PHON_DIAG_GRID timing: mode %.3f s, posterior step %.3f s\n",
		             std::chrono::duration<double>(t_posterior - t_mode).count(),
		             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_posterior).count());
	return std::move(fit.model);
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
		if (opts.quadrature > 1)
		{
			InitOverrides quad_override;
			quad_override.quadrature = opts.quadrature;
			return mixed_model(y, X, groups, fam, progress, priors, coef_names, max_iter, offset, &quad_override,
			                    opts.method.value_or(Method::ML));
		}
		return mixed_model(y, X, groups, fam, progress,
		                    priors, coef_names, max_iter, offset, nullptr,
		                    opts.method.value_or(Method::ML));
	}
	if (opts.quadrature > 1)
		throw error("%", LikelihoodQuadrature::refusal(GroupLayout::build(groups), fam.name, priors != nullptr));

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
		ModeFit fit;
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

		// The mode only: the starts are compared by a criterion that is known
		// there, and the posterior step is left to the selected one (below).
		try {
			const auto t_mode = std::chrono::steady_clock::now();
			ModeFit f = mixed_model_mode(y, X, groups, fam,
			                              (k == 0) ? progress : nullptr,
			                              priors, coef_names, max_iter, offset,
			                              k == 0 ? nullptr : &ov,
			                              opts.method.value_or(Method::ML));
			if (diag_grid_on())
				std::fprintf(stderr, "PHON_DIAG_GRID timing: start %d, mode %.3f s\n", k,
				             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_mode).count());
			if (f.model.converged && std::isfinite(criterion(f.model))) {
				results[k].fit = std::move(f);
				results[k].loglik = criterion(results[k].fit.model);
				results[k].succeeded = true;
				n_succ++;
			}
		}
		catch (std::exception &) {
			// Leave results[k].succeeded = false. Continue to next start.
		}
	}

	// Pick best (highest logLik = lowest Laplace NLL), and complete it: the
	// posterior of a Bayesian fit is computed for this start alone. (It used
	// to be computed for every start before they were compared: three
	// integrations out of four were discarded, most of the time of a Bayesian
	// Student-t fit with random slopes.) The posterior step does not change
	// the criterion. A start whose posterior step fails is a failed
	// start, as it was when the step was part of its fit, and the best of the
	// others is taken; one that was not selected is not put to that test, and
	// counts as converged.
	int best_k = -1;
	double best_ll = -std::numeric_limits<double>::infinity();
	Model best;
	for (;;)
	{
		if (n_succ == 0) {
			throw error("All % multi-start fits failed; the model could not be fitted "
			             "from any tested starting point.", n_starts);
		}
		best_k = -1;
		best_ll = -std::numeric_limits<double>::infinity();
		for (int k = 0; k < n_starts; k++) {
			if (results[k].succeeded && results[k].loglik > best_ll) {
				best_ll = results[k].loglik;
				best_k = k;
			}
		}
		bool completed = false;
		try {
			const auto t_posterior = std::chrono::steady_clock::now();
			mixed_model_posterior(results[best_k].fit, y, X, groups, fam, priors, coef_names, max_iter, offset);
			if (diag_grid_on())
				std::fprintf(stderr, "PHON_DIAG_GRID timing: start %d selected, posterior step %.3f s\n", best_k,
				             std::chrono::duration<double>(std::chrono::steady_clock::now() - t_posterior).count());
			const Model &m = results[best_k].fit.model;
			completed = m.converged && std::isfinite(criterion(m));
		}
		catch (std::exception &) {
			// A failed start: the next best is tried.
		}
		if (completed) {
			best = std::move(results[best_k].fit.model);
			break;
		}
		results[best_k].succeeded = false;
		n_succ--;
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
	    : fam.linkinv(clamped_eta(fam, eta));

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

	// ── The likelihood by quadrature, for the models fitted with it ──
	// The rule of the fit at these values of the parameters, centred on the
	// modes of each level (found again from û).
	if (model.quadrature > 1 && !model.is_bayesian() && G == 1 && lay.q[0] == 1)
	{
		const bool has_theta = (fam.name == "negbin");
		Eigen::VectorXd phi(p + 1 + (has_theta ? 1 : 0));
		phi.head(p) = beta;
		phi[p] = std::log(L_user[0](0, 0));
		if (has_theta) phi[p + 1] = std::log(fam.theta);
		const LikelihoodQuadrature quad(lay, Xm, ym, off_ptr, n, p, 1, fam.name, (int) model.quadrature);
		Eigen::VectorXd u_start(J_total);
		for (intptr_t i = 0; i < J_total; i++) u_start[i] = u[i];
		res.quadrature_nll = likelihood_quadrature_nll(quad, phi, u_start);
		if (!std::isfinite(res.quadrature_nll))
		{
			res.error = "the quadrature of the likelihood failed at these values (the mode of a group was not found).";
			return res;
		}
	}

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
		Eigen::VectorXd mu = !clamps_eta(fam) ? fam.linkinv(eta) : fam.linkinv(clamped_eta(fam, eta));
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
