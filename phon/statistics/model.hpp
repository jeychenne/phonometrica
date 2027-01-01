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
 * Purpose: unified statistical model class for fixed-effects and (eventually) mixed-effects models.                   *
 *                                                                                                                     *
 * Credits. Satterthwaite's degrees of freedom of a contrast (Model::satterthwaite_df) are adapted from the R package  *
 * lmerTest, version 3.1-3, by Alexandra Kuznetsova, Per Bruun Brockhoff and Rune Haubo Bojesen Christensen, who hold  *
 * its copyright (GNU General Public License version 2 or later, "GPL (>= 2)";                                         *
 * https://CRAN.R-project.org/package=lmerTest): the Satterthwaite branch of contest1D.lmerModLmerTest and its qform   *
 * helper; the stored satt_jacobian and satt_varpar correspond to lmerTest's Jac_list and vcov_varpar (Kuznetsova,     *
 * Brockhoff & Christensen 2017); gam_satterthwaite_df takes the same steps for GAMs, with the gradient formed from    *
 * the roots of the penalties (Phonometrica's own). The normalized residuals of AR(1) GAMs (compute_ar_residuals) are  *
 * adapted from AR.resid of the R package mgcv, version 1.9-3, by Simon N. Wood (Copyright (C) Simon N. Wood; GNU GPL  *
 * version 2 or later). Both are included here under the GNU GPL version 3 or later, which those licences allow. The   *
 * pseudo-R² of mixed models (compute_pseudo_r2) implements the published formulas of Nakagawa & Schielzeth (2013),    *
 * Johnson (2014) and Nakagawa, Johnson & Schielzeth (2017).                                                           *
 *                                                                                                                     *
 * References:                                                                                                         *
 *   - Ferrari, S. L. P. & Cribari-Neto, F. (2004). Beta regression for modelling rates and proportions. Journal of    *
 *     Applied Statistics 31(7), 799-815.                                                                              *
 *   - Johnson, P. C. D. (2014). Extension of Nakagawa & Schielzeth's R2GLMM to random slopes models. Methods in       *
 *     Ecology and Evolution 5(9), 944-946.                                                                            *
 *   - Kuznetsova, A., Brockhoff, P. B. & Christensen, R. H. B. (2017). lmerTest package: tests in linear mixed        *
 *     effects models. Journal of Statistical Software 82(13), 1-26.                                                   *
 *   - Nakagawa, S. & Schielzeth, H. (2013). A general and simple method for obtaining R2 from generalized linear      *
 *     mixed-effects models. Methods in Ecology and Evolution 4(2), 133-142.                                           *
 *   - Nakagawa, S., Johnson, P. C. D. & Schielzeth, H. (2017). The coefficient of determination R2 and intra-class    *
 *     correlation coefficient from generalized linear mixed-effects models revisited and expanded. Journal of the     *
 *     Royal Society Interface 14(134), 20170213.                                                                      *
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

#ifndef PHONOMETRICA_MODEL_HPP
#define PHONOMETRICA_MODEL_HPP

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <limits>
#include <memory>
#include <vector>
#include <boost/math/special_functions/trigamma.hpp>
#include <phon/string.hpp>
#include <phon/array.hpp>
#include <phon/utils/matrix.hpp>
#include <phon/statistics/component_covariances.hpp>
#include <phon/statistics/prior.hpp>
#include <phon/statistics/smooth.hpp>

namespace phonometrica::stats {

// What a refit of a GAM with another smoothing criterion needs that a Model
// does not otherwise keep (its penalties; see regression.hpp).
struct GamRefit;

// Two-sided p-value of a test statistic against Student's t with df degrees of
// freedom, or against the standard normal when df is +∞. Computed from the upper
// tail (Boost's complement), so that it does not underflow to 0 where 1 − cdf
// would (audit A2-F13). NaN for a NaN statistic or a df that is NaN or not
// positive; 0 for an infinite statistic. Never throws. Defined in regression.cpp.
double two_sided_p(double stat, double df);

// A single grouping factor in a mixed-effects model.
// For example, (1 + vowel | speaker) produces one RandomEffectGroup with
// group_name = "speaker", term_names = {"Intercept", "vowel[i]", ...},
// and variances/covariances for those terms.
struct RandomEffectGroup
{
	String group_name;             // e.g. "speaker"
	Array<String> term_names;      // names of random terms within this group
	Array<String> level_names;     // names of group levels, e.g. {"spk01", "spk02", ...}
	intptr_t nlevels = 0;          // number of group levels (e.g. number of speakers)
	Array<double> variance;        // variance for each term (diagonal of covariance matrix)
	Array<double> cov_chol;        // lower triangle of Cholesky factor of covariance matrix (packed)
	// Conditional modes (BLUPs): nlevels × nterms, stored in row-major order
	// (level index varies slowest). Element (j, t) = conditional_modes[j * nterms + t].
	// Empty until a mixed model is fitted.
	Array<double> conditional_modes;

	// ---- Z design info (for simulation-based diagnostics) ----
	// Populated at fitting time from GroupingInfo and serialised to disk so
	// that residual diagnostics on a reloaded model produce the same
	// simulation as a freshly-fit one (the hat values of the random effects,
	// and the random effects redrawn by an unconditional simulation). If empty (e.g. model
	// loaded from a save file written before these fields were serialised),
	// the scaled residuals are refused and the user is asked to refit
	// (scaled_residuals.cpp).
	intptr_t nterms = 1;                    // q_g: number of random terms per level
	std::vector<intptr_t> indices;           // n_obs: per-observation level index [0, nlevels)
	std::vector<double> Z_design;            // n_obs × nterms, row-major
};


// Weighted draws of the coefficients of a Bayesian GAM of a non-Gaussian family, or of a Bayesian binomial or Poisson
// model without smooths or random effects, for the shape of its posterior (PosteriorForm::draws). Draw t is
// z(t, j) = (β_j − mean of β_j) / SD of β_j, the mean and the SD being those of the coefficient table (Model::beta,
// Model::vcov): in single precision, this is exact to about 1e-7 SD whatever the unit of a coefficient, and a response
// carried to another unit leaves the draws as they are. Each draw has two weights: under the posterior, and under the
// reference, which is the mixture of normal distributions from which it was drawn (GAMs) or a normal distribution (the
// other models). The weights need not sum to 1.
struct ShapeDraws
{
	intptr_t count = 0;               // number of draws
	std::vector<float> z;             // count × PosteriorForm::dim: the draws of β_j at j·count
	std::vector<float> weight;        // count weights under the posterior
	std::vector<float> base_weight;   // count weights under the reference

	bool empty() const { return count == 0; }

	bool consistent(intptr_t dim) const
	{
		const auto n = (size_t) count;
		return count > 0 && z.size() == n * (size_t) dim && weight.size() == n && base_weight.size() == n;
	}
};


// The posterior of the coefficients of a Bayesian fit, in the form the
// coefficient table summarises it (audit A7-F9), so that marginal means,
// contrasts, trends and predictions get the interval and pd of a linear
// function l'β from the same distribution (posthoc_linear_posterior,
// emmeans.hpp). Saved with an analysis.
struct PosteriorForm
{
	// "" : not recorded (a frequentist fit, or a Bayesian analysis saved by an
	//      earlier version: the post hoc functions then fall back to the
	//      normal approximation N(l'β, l'Vl) and say so);
	// "gaussian": the posterior is N(beta, vcov) (fixed-effects fits and
	//      Laplace fits without integration over hyperparameters): the table's
	//      interval is mean ± z SD and its pd Φ(|mean|/SD). With `draws`
	//      (binomial and Poisson fixed-effects fits), N(beta, vcov) has the
	//      mean and the covariance of the table only; the quantiles and pd are
	//      those of the single component, corrected by the draws;
	// "mixture": Σ_k w_k N(m_k, S_k), one component per point of the
	//      integration grid of the hyperparameters; the table's interval is
	//      equal-tailed, from the quantiles of the mixture, and its pd from the
	//      mixture CDF at 0. Where the table's mean and variance differ from
	//      the mixture's (the corrections of Bayesian GAMs), the CDF of the
	//      mixture is moved and rescaled to them, as the table does, and
	//      `draws` add the skewness that this leaves out.
	String kind;
	intptr_t ncomp = 0;          // number of components
	intptr_t dim = 0;            // number of coefficients covered (the first `dim` of beta)
	std::vector<double> weight;  // ncomp normalised weights
	std::vector<double> mean;    // ncomp × dim: the mean of component k at k·dim
	// The covariance of each component, but for the covariances between two
	// levels of the grouping factor of a random smooth, which are not kept.
	ComponentCovariances cov;
	// The table's CDF of β_j is that of the mixture moved to the table's mean
	// and rescaled to its SD (Bayesian GAMs, whose table corrects the mixture
	// by importance sampling): F(x) = F_mix(m_mix + (x − m) / s), s the ratio
	// of the SDs. False when the table's mean and covariance are the
	// mixture's (the CDF of the mixture is then used as it is).
	bool rescaled = false;
	// GAMs of the other families than the Gaussian, with `rescaled`: draws of
	// the correction by importance sampling. The table and every linear
	// function l'β take the shape of their distribution from them
	// (posterior_distribution in emmeans.hpp).
	// Binomial and Poisson models without smooths or random effects ("gaussian",
	// not `rescaled`): a sample of the draws from which bayesian_adjust computes
	// the table. The single component is the normal distribution that is their
	// reference, whose mean is not the one of the table: the draws also give
	// the location of the quantiles, as in the table.
	// Empty for the other models, for a model whose draws were dropped, and in
	// analyses saved before they were recorded: the rescaled mixture, or
	// N(beta, vcov), is then used alone.
	ShapeDraws draws;

	// The other parameters of each component, for the posterior predictive
	// check (posterior_predictive.cpp): a replicate takes the coefficients,
	// the dispersion and the random effects from the same component. Empty for
	// "gaussian", whose only component has the parameters of the model (rse,
	// theta, phi, sigma, nu, cov_chol), and in analyses saved before they were
	// recorded (the check is then refused).
	std::vector<double> disp;         // σ; θ; φ; (σ, ν): component after component; empty for binomial and Poisson
	std::vector<double> re_chol;      // (... | g) terms: the packed Cholesky factors (RandomEffectGroup::cov_chol),
	                                  // group after group, component after component
	std::vector<double> log_lambda;   // GAMs: log10 of the smoothing parameters, as smooth_log_lambda, per component
	// GAMs corrected by importance sampling: the corrected weights, those of
	// the summaries of the hyperparameters. Empty when they are `weight`.
	std::vector<double> hyper_weight;

	bool recorded() const { return !kind.empty(); }
	bool is_mixture() const { return kind == "mixture" && ncomp > 0 && dim > 0; }
	// The draws of a "gaussian" posterior, with their reference.
	bool has_reference() const { return kind == "gaussian" && ncomp == 1 && dim > 0 && draws.consistent(dim); }
	void drop_reference()
	{
		ncomp = dim = 0;
		weight.clear();
		mean.clear();
		cov = ComponentCovariances();
		draws = ShapeDraws();
	}
};


// AR(1) residual autocorrelation for Gaussian GAMs, as mgcv's
// bam(..., rho = ρ, AR.start = ...). The method is mgcv's (Simon N. Wood,
// R package mgcv, GPL-2 or later): see penalized_lm() in regression.cpp. Within each series (rows in data order,
// a new series starting at each AR.start), the first row is kept and every
// later row z_t of y, X and the offset becomes (z_t − ρ z_{t−1}) / √(1 − ρ²).
// The series are given by at most one of `start` (a logical column, mgcv's
// AR.start) or `series` (an id column: a new series at each change of id);
// with neither, the whole data set is one series. `time`, valid only with
// `series`, sorts the rows by series (in order of first appearance) and
// time before fitting; otherwise data order is used, as in mgcv. With
// neither, a table whose rows come in series (a long-layout concordance, one
// series per match: DataTable::row_series) supplies them; otherwise the whole
// data set is one series.
struct ArSpec
{
	double rho = 0;          // AR(1) coefficient, in (−1, 1)
	bool estimate = false;   // choose ρ by profiling the REML score
	String start;            // logical column marking the first row of each series
	String series;           // series id column
	String time;             // time column (sort key within series)
	// Set by fit(): with neither `start` nor `series`, the table's own
	// series were used (one per match of a long-layout concordance).
	bool table_series = false;

	bool active() const { return rho != 0 || estimate; }
};


// Unit of a variable of a model, read from the data when the model is fitted (DataTable::get_unit), and the origin of a
// transformed variable (DataTable::get_origin), so that results can be shown back on the original scale.
struct UnitInfo
{
	String unit;          // e.g. "Hz", "log(ms)"; empty if none
	String source;        // transformed variables: the column it was computed from, e.g. "Duration"
	String expression;    // transformed variables: the formula in x, e.g. "log(x)"
	String source_unit;   // transformed variables: the unit of the source, e.g. "ms"

	bool transformed() const { return !expression.empty(); }
};


// Unified model: covers linear models, GLMs, and (eventually) GLMMs.
// For fixed-effects-only models, the random_effects array is empty.
struct Model
{
	// ---- Metadata ----
	String label;       // user-defined display label (empty → default "Model N")
	String formula;     // the formula string, e.g. "f1 ~ vowel + (1|speaker)"
	String family;      // "gaussian", "binomial", "poisson", "negbin", "beta"
	String link;        // "identity", "logit", "log"
	intptr_t nobs = 0;  // number of observations
	intptr_t nfixed = 0; // number of fixed-effects parameters (including intercept)
	Array<String> response_levels; // for binary text response: [reference(0), success(1)] (empty if numeric)
	UnitInfo response_unit;        // unit (and origin) of the response
	Estimation estimation = Estimation::Frequentist;
	Method method = Method::ML;   // frequentist estimation method (ML default; REML for Gaussian LMMs; GAMs:
	                              // the smoothing criterion, REML, ML or GCV, see Method)
	PriorSpec priors;   // prior specification (only meaningful when estimation == Bayesian)

	// ---- Fixed effects ----
	Array<String> coef_names;  // coefficient names: "Intercept", "vowel[i]", etc.
	Array<double> beta;        // estimated coefficients
	Array<double> se;          // standard errors
	Array<double> stat;        // test statistics (t-values for Gaussian, z-values for GLM)
	Array<double> p;           // p-values

	// Degrees of freedom of the reference distribution of each coefficient's
	// test (frequentist fits; empty for Bayesian fits):
	//   - linear models: the residual df n − p (t test);
	//   - Gaussian GAMs: n − edf for the parametric terms (t test), NaN for
	//     the basis coefficients of smooths (not tested one by one); with a
	//     random term (s(g, bs=re), s(x, g, bs=fs)) and REML, Satterthwaite's
	//     df of each parametric coefficient (see satt_gam_pen);
	//   - Gaussian mixed models: Satterthwaite's df (t test), as lmerTest;
	//     NaN where it could not be computed (the p-value is then NaN too);
	//   - every other model: +∞, the Wald test against the standard normal.
	Array<double> coef_df;

	// Satterthwaite's approximation for Gaussian mixed models (Kuznetsova,
	// Brockhoff & Christensen 2017, the method of lmerTest). With ϑ the k
	// variance parameters, C(ϑ) = Cov(β̂) as a function of them and A the
	// asymptotic covariance of ϑ̂, the df of a contrast l is
	//     2 (lᵀCl)² / (gᵀAg),   g_k = lᵀ (∂C/∂ϑ_k) l.
	// satt_jacobian is p² × k (column k: ∂C/∂ϑ_k, a symmetric p × p matrix),
	// satt_varpar is A (k × k). Empty when not available (other models, or models saved
	// before they were recorded).
	Array<double> satt_jacobian;
	Array<double> satt_varpar;

	// Satterthwaite's approximation for Gaussian GAMs fitted by REML with a
	// random term (audit A4-F12; see "Satterthwaite's degrees of freedom of
	// GAMs" in regression.cpp). The fit is a Gaussian mixed model whose
	// variance parameters are ϑ = (ln λ_k for every penalty k not on a bound
	// of the search, ln σ²), with Cov(β̂) = V(ϑ) = σ²(X'X + Σ λ_k S_k)⁻¹ (the
	// stored vcov, over every coefficient, the basis coefficients of the
	// smooths included), so that
	//     ∂V/∂ln λ_k = −(λ_k/σ²) V S_k V,   ∂V/∂ln σ² = V,
	// and g_k = lᵀ(∂V/∂ϑ_k)l needs only V l and the square root E_k of each
	// S_k (E_kᵀE_k = S_k): g_k = −(λ_k/σ²) ‖E_k (V l)_k‖², g_σ = lᵀVl. Instead
	// of the p² × k Jacobian of the mixed models, the model keeps
	//   satt_gam_pen: 4 numbers per penalty in ϑ (column start, number of
	//     columns, number of rows of E_k or 0 for a diagonal penalty, λ_k/σ²);
	//   satt_gam_roots: the entries of the E_k, row by row, one after the
	//     other, or for a diagonal penalty (random effects, random smooths:
	//     thousands of columns) the diagonal of S_k;
	//   satt_varpar: the asymptotic covariance of ϑ̂ ((m + 1) × (m + 1), the
	//     last coordinate ln σ²), as for the mixed models.
	Array<double> satt_gam_pen;
	Array<double> satt_gam_roots;

	bool has_satterthwaite() const
	{
		return satt_varpar.ndim() == 2 && satt_jacobian.ndim() == 2 && satt_jacobian.ncol() == satt_varpar.nrow()
		       && satt_jacobian.nrow() == nfixed * nfixed && satt_varpar.nrow() > 0;
	}

	bool has_gam_satterthwaite() const
	{
		if (smooth_terms.empty() || satt_varpar.ndim() != 2 || satt_gam_pen.size() % 4 != 0) return false;
		const intptr_t m = satt_gam_pen.size() / 4;
		if (satt_varpar.nrow() != m + 1 || satt_varpar.ncol() != m + 1) return false;
		const intptr_t p = beta.size();
		if (vcov.ndim() != 2 || vcov.nrow() != p || vcov.ncol() != p) return false;
		intptr_t entries = 0;
		for (intptr_t k = 0; k < m; k++)
		{
			const double *e = satt_gam_pen.data() + 4 * k;
			if (!(e[0] >= 0 && e[1] > 0 && e[0] + e[1] <= (double) p && e[2] >= 0)) return false;
			entries += (intptr_t) e[1] * std::max<intptr_t>((intptr_t) e[2], 1);
		}
		return entries == satt_gam_roots.size();
	}

	// Satterthwaite's df of lᵀβ for a GAM (has_gam_satterthwaite): `l` has
	// `len` entries, the leading ones of the coefficient vector (those after
	// it are 0). NaN when it cannot be computed. The same steps as
	// satterthwaite_df (adapted from lmerTest, see the header), with the
	// gradient from the form above.
	double gam_satterthwaite_df(const double *l, intptr_t len) const
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		if (!has_gam_satterthwaite()) return nan;
		const intptr_t p = beta.size(), m = satt_gam_pen.size() / 4, len_used = std::min(len, p);
		std::vector<double> v((size_t) p, 0.0);   // V l
		for (intptr_t a = 0; a < p; a++)
		{
			double s = 0.0;
			for (intptr_t b = 0; b < len_used; b++) s += vcov.data()[a * p + b] * l[b];
			v[(size_t) a] = s;
		}
		double var_con = 0.0;
		for (intptr_t b = 0; b < len_used; b++) var_con += l[b] * v[(size_t) b];
		std::vector<double> g((size_t) m + 1);
		const double *root = satt_gam_roots.data();
		for (intptr_t k = 0; k < m; k++)
		{
			const double *e = satt_gam_pen.data() + 4 * k;
			const intptr_t cs = (intptr_t) e[0], cc = (intptr_t) e[1], rows = (intptr_t) e[2];
			double ss = 0.0;
			if (rows == 0)
			{
				// Diagonal penalty: (V l)' S_k (V l) = Σ d_i (V l)_i².
				for (intptr_t c = 0; c < cc; c++) ss += root[c] * v[(size_t) (cs + c)] * v[(size_t) (cs + c)];
				root += cc;
			}
			else
			{
				for (intptr_t r = 0; r < rows; r++)
				{
					double t = 0.0;
					for (intptr_t c = 0; c < cc; c++) t += root[r * cc + c] * v[(size_t) (cs + c)];
					ss += t * t;
				}
				root += rows * cc;
			}
			g[(size_t) k] = -e[3] * ss;
		}
		g[(size_t) m] = var_con;
		double denom = 0.0;
		for (intptr_t a = 0; a <= m; a++)
			for (intptr_t b = 0; b <= m; b++) denom += g[(size_t) a] * satt_varpar.data()[a * (m + 1) + b] * g[(size_t) b];
		const double df = 2.0 * var_con * var_con / denom;
		return (std::isfinite(var_con) && var_con > 0 && denom > 0 && std::isfinite(df)) ? df : nan;
	}

	// Satterthwaite's df of the contrast lᵀβ (length nfixed); NaN when the
	// model has no Satterthwaite information or the df cannot be computed.
	// Adapted from the Satterthwaite branch of contest1D.lmerModLmerTest and
	// its qform helper in lmerTest 3.1-3 (Alexandra Kuznetsova, Per Bruun
	// Brockhoff, Rune Haubo Bojesen Christensen; GNU GPL version 2 or later;
	// see the header): the same four steps, with NaN guards added.
	double satterthwaite_df(const double *l) const
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		if (!has_satterthwaite() || vcov.empty()) return nan;
		const intptr_t p = nfixed, k = satt_varpar.nrow();
		auto qform = [&](const double *M) {
			double s = 0.0;
			for (intptr_t a = 0; a < p; a++)
				for (intptr_t b = 0; b < p; b++) s += l[a] * M[a * p + b] * l[b];
			return s;
		};
		const double var_con = qform(vcov.data());
		std::vector<double> g((size_t) k);
		for (intptr_t r = 0; r < k; r++) g[(size_t) r] = qform(satt_jacobian.data() + r * p * p);
		double denom = 0.0;
		for (intptr_t a = 0; a < k; a++)
			for (intptr_t b = 0; b < k; b++) denom += g[(size_t) a] * satt_varpar.data()[a * k + b] * g[(size_t) b];
		const double df = 2.0 * var_con * var_con / denom;
		return (std::isfinite(var_con) && var_con > 0 && denom > 0 && std::isfinite(df)) ? df : nan;
	}

	// The df of the reference distribution of a contrast lᵀβ, by the rule of
	// coef_df: Satterthwaite's for Gaussian mixed models, the residual df of
	// a linear model, +∞ (standard normal) otherwise; NaN when it cannot be
	// computed. `l` has length nfixed.
	double contrast_df(const double *l) const { return contrast_df(l, nfixed); }

	// The same with the length of `l`: a model with smooth terms takes the
	// row over all its coefficients (or the leading ones, the rest being 0),
	// which Satterthwaite's df of a GAM need (gam_satterthwaite_df).
	double contrast_df(const double *l, intptr_t len) const
	{
		if (is_bayesian()) return std::numeric_limits<double>::infinity();
		if (is_gaussian() && has_gam_satterthwaite()) return gam_satterthwaite_df(l, len);
		if (is_gaussian() && has_random_effects())
		{
			// A model saved before the df were recorded was tested against the
			// standard normal: keep that reference for it.
			if (!has_satterthwaite() && coef_df.empty()) return std::numeric_limits<double>::infinity();
			return satterthwaite_df(l);
		}
		if (is_gaussian() && smooth_terms.empty() && !has_random_effects()) return (double) df_residual;
		if (is_gaussian() && !smooth_terms.empty() && coef_df.size() > 0)
		{
			// Gaussian GAM: n − edf, the same for every parametric coefficient
			// (a GAM with Satterthwaite's information is handled above).
			for (intptr_t j = 0; j < coef_df.size(); j++)
				if (std::isfinite(coef_df[j])) return coef_df[j];
			// None: Satterthwaite's df that could not be computed (NaN, as
			// for the mixed models).
			if (has_random_smooth_term() && method == Method::REML) return std::numeric_limits<double>::quiet_NaN();
		}
		return std::numeric_limits<double>::infinity();
	}

	// ---- Bayesian posterior (populated only when estimation == Bayesian) ----
	// For fixed effects: posterior summaries from the (mixture-of-)Gaussian(s) approximation.
	Array<double> posterior_mean;   // posterior mean for each fixed-effect coefficient
	Array<double> posterior_mode;   // posterior mode (MAP estimate at θ*)
	Array<double> posterior_median; // posterior median (0.5 quantile of mixture)
	Array<double> posterior_sd;     // posterior standard deviation
	Array<double> ci_lower;        // lower bound of 95% credible interval
	Array<double> ci_upper;        // upper bound of 95% credible interval
	Array<double> pd;              // probability of direction: max(P(β>0), P(β<0))

	// Bayesian GAMs: the arrays above cover the parametric coefficients only.
	// For the coefficients of the smooths, the mean and the SD are in beta and
	// se, and smooth_coef_summary() (emmeans.hpp) gives the median and the 95%
	// credible interval, from `posterior`.

	// The posterior of the coefficients that the coefficient table describes,
	// for the post hoc functions and predict() (audit A7-F9): marginal means,
	// contrasts, trends and predictions take the interval and pd of any linear
	// function l'β from it, as the coefficient table does for each β_j.
	PosteriorForm posterior;

	// For hyperparameters (variance component SDs, dispersion, etc.)
	Array<String> hyper_names;
	Array<double> hyper_posterior_mean;
	Array<double> hyper_posterior_sd;
	Array<double> hyper_ci_lower;
	Array<double> hyper_ci_upper;

	// ---- Variance-covariance matrix of fixed-effect coefficients ----
	// nfixed × nfixed matrix (2D Array). For OLS: σ²(X'X)⁻¹; for GLMs: (X'WX)⁻¹;
	// for Gaussian mixed models: Var(β̂ | θ̂) of the GLS estimate (lme4's and
	// lmerTest's); for the other mixed models: the β block of the inverse
	// Hessian of the Laplace log-likelihood in all the parameters (glmmTMB's),
	// or, when that Hessian is not positive definite, Var(β̂ | θ̂) from the
	// Henderson inverse, with a warning (audit A3b-F2).
	// Populated by the fitting routines; empty if the model was loaded from file
	// without vcov or constructed directly.
	Array<double> vcov;

	// ---- Column means of the fixed-effects design matrix ----
	// Stored at fit time for use by EMMs when the design matrix X is not available
	// (e.g. after loading a saved analysis). Length = nfixed (1D Array).
	Array<double> col_means;

	// ---- Variable metadata (for post-hoc analysis, e.g. estimated marginal means) ----
	// One entry per unique predictor variable in the formula's fixed effects.
	// Records whether the variable is numeric or categorical, and for categoricals,
	// the complete set of levels (reference level first). This information is needed
	// to construct reference grids for estimated marginal means and contrasts.
	// Populated by fit(); empty if the model was constructed directly.
	struct VariableInfo
	{
		String name;               // column name in the data, e.g. "vowel"
		bool numeric = true;       // true for continuous, false for categorical
		Array<String> levels;      // categorical only: all levels, reference first; empty for numeric
		// categorical only: its contrasts are sum contrasts (FactorCoding in
		// formula.hpp); false for treatment contrasts. No effect in a term
		// where the factor has one indicator column per level.
		bool sum_contrasts = false;
		UnitInfo unit;             // numeric only: unit and origin
		// numeric only: mean over the rows used (the value of the covariate in
		// the reference grid of estimated marginal means). NaN when unknown
		// (categorical, or a model saved before it was recorded).
		double mean = std::numeric_limits<double>::quiet_NaN();
	};
	Array<VariableInfo> variable_info;

	// The variables of random slopes that are not in the fixed part, with the
	// same information (audit A7-F11): (1 + x | speaker) without a fixed x,
	// (1 + a | speaker) without a fixed a. Conditional prediction at new data
	// builds the random-effects row of each observation from them. Empty for
	// models without such slopes, and for models saved before they were
	// recorded.
	Array<VariableInfo> random_variable_info;

	// ---- Predictions and residuals ----
	Array<double> fitted;      // fitted values (conditional on random effects if present)
	Array<double> residuals;   // response residuals (y - fitted)
	Array<double> offset;      // offset vector (added to η before linkinv); empty if no offset
	// Mean of the offset over the rows used in the fit: the value of the
	// offset in the reference grid of marginal means and effect plots (audit
	// A7-F3). NaN if the model has no offset (or was saved before it was
	// recorded).
	double offset_mean = std::numeric_limits<double>::quiet_NaN();

	// ---- Source-table row indices ----
	// 0-based indices into the original DataTable for the complete cases used
	// in fitting. Length == nobs. Together with fitted / residuals / y this
	// lets downstream code align per-observation quantities back to specific
	// rows in the concordance or dataset the model was fitted on. Empty for
	// models loaded from .phon-analysis files saved before this field was
	// introduced.
	//
	// Note: stored as std::vector rather than Array because
	// Array<intptr_t>(size, value) is ambiguous against the two-size_type
	// Array(nrow, ncol) matrix constructor — both arguments being intptr_t
	// makes overload resolution fail. The *values* in the vector are
	// 0-based (they are DataTable row indices).
	std::vector<intptr_t> source_rows;

	// Number of rows of that table, complete or not: it tells whether the row
	// numbers of two models can be compared (model_comparison.cpp). 0 for
	// models saved before it was recorded.
	intptr_t source_row_count = 0;

	// ---- Overall fit ----
	double loglik = 0;         // log-likelihood at convergence
	double aic = 0;            // Akaike information criterion
	double bic = 0;            // Bayesian information criterion
	double deviance = 0;       // −2 × log-likelihood (every model; not R's deviance(): see residual_deviance)

	// Residual and null deviance of frequentist fixed-effects models (no random
	// effects, no smooths), as R's deviance() and null.deviance (audit A2-F9,
	// A1-F9): Gaussian, binomial, Poisson and negative binomial (at θ̂, as
	// MASS::glm.nb). The null model is the intercept-only model, with the offset
	// if there is one, or η = offset when the formula has no intercept, as in R;
	// df_null is n − 1 or n accordingly. NaN (and df_null 0) for the beta and
	// Student-t families, which have no saturated model in the GLM sense, and for
	// mixed models, GAMs and Bayesian fits.
	double residual_deviance = std::numeric_limits<double>::quiet_NaN();
	double null_deviance = std::numeric_limits<double>::quiet_NaN();
	intptr_t df_null = 0;

	// ---- Bayesian model comparison ----
	// Log marginal likelihood log p(y | M), for Bayes factors; NaN for
	// frequentist models. Bayesian models with hyperparameters: the integral
	// over them that their integration rule computes (fix batch 24), with the
	// Laplace approximation in the coefficients (and the random effects) for
	// responses other than Gaussian.
	double log_marginal = std::numeric_limits<double>::quiet_NaN();
	// Its Monte Carlo standard error: 0 when no sampling was involved (one or
	// two hyperparameters of a mixed model, a quadrature, a Laplace value),
	// from the importance ratios otherwise (three hyperparameters or more,
	// GAMs), +∞ when they are too heavy-tailed for an error to be estimated;
	// NaN for frequentist models and analyses saved before batch 24.
	double log_marginal_se = std::numeric_limits<double>::quiet_NaN();

	// WAIC (Watanabe-Akaike / Widely Applicable Information Criterion).
	// Computed at fit time for Bayesian models. NaN for frequentist models.
	// Reference: Gelman, Hwang & Vehtari (2014), Statistics and Computing.
	double waic    = std::numeric_limits<double>::quiet_NaN();
	double p_waic  = std::numeric_limits<double>::quiet_NaN();  // effective number of parameters
	double lppd    = std::numeric_limits<double>::quiet_NaN();  // log pointwise predictive density
	double se_waic = std::numeric_limits<double>::quiet_NaN();  // standard error of WAIC

	// Per-observation expected log pointwise predictive density:
	//   elpd_i[j] = lppd_j - pwaic_j  (length = nobs).
	// Populated at fit time for Bayesian models. Used to compute the proper
	// SE of ΔWAIC when comparing models (Vehtari, Gelman & Gabry 2017).
	Array<double> elpd_i;

	// Per-observation contribution to p_waic (length = nobs): above 0.4, WAIC
	// may be unreliable (loo's warning; audit A6-F12). Empty for models saved
	// before it was recorded.
	Array<double> p_waic_i;

	// PSIS-LOO (Pareto Smoothed Importance Sampling Leave-One-Out cross-validation).
	// Computed at fit time for Bayesian models. NaN for frequentist models.
	// Reference: Vehtari, Gelman & Gabry (2017), Statistics and Computing.
	double loo_ic  = std::numeric_limits<double>::quiet_NaN();
	double p_loo   = std::numeric_limits<double>::quiet_NaN();  // effective number of parameters
	double se_loo  = std::numeric_limits<double>::quiet_NaN();  // standard error of LOO-IC
	// The Monte Carlo standard error of LOO-IC (LooBatches in psis.hpp): the
	// error that the draws of the posterior, or the sampled points of the
	// hyperparameters, leave in it. 0 when nothing was sampled; NaN for
	// frequentist models, for GAMs whose LOO-IC is calculated without draws and
	// for analyses saved before 2027-01-01.
	double mcse_loo = std::numeric_limits<double>::quiet_NaN();
	Array<double> elpd_loo_i;  // per-observation LOO elpd (for comparison SE)
	Array<double> pareto_k;    // per-observation Pareto k diagnostic (can be infinite)
	// The value of k above which LOO-IC may be unreliable, for the number of
	// draws of the fit (loo's min(1 - 1/log10(S), 0.7): 0.67 for 1000).
	double pareto_k_threshold = std::numeric_limits<double>::quiet_NaN();
	// Models whose WAIC and LOO are computed without draws (mixed models and
	// GAMs, fix batches 25 and 25b, except binomial, Poisson and negative
	// binomial ones with several random terms, or with one and observations
	// that are sensitive to the coefficients; models without random effects in
	// the negative binomial, beta and Student-t families): no Pareto k
	// (pareto_k is empty) and, per observation, 1 where the leave-one-out
	// value may be unreliable, 0 elsewhere (an observation far from its
	// leave-one-out prediction whose value could not be corrected, or whose
	// removal moves the posterior of the hyperparameters away from the
	// points of the integration). Empty otherwise.
	Array<double> loo_flagged;

	// ---- Integration over the hyperparameters (Bayesian fits) ----
	// The number of points the posterior of the coefficients is mixed over
	// (the hyperparameter values of the rule: axis nodes, lattice points or
	// sampled points), and the effective sample size of their weights when
	// they are sampled (three or more hyperparameters, and Bayesian GAMs;
	// NaN for the deterministic rules of one and two hyperparameters). 0 and
	// NaN for fits without such an integration.
	intptr_t integration_points = 0;
	double integration_ess = std::numeric_limits<double>::quiet_NaN();

	// Bayesian non-Gaussian mixed models and dispersion families (not
	// serialised): the value at the mode θ̂ of the objective that located it,
	// −log p(y, θ̂) up to a constant with the coefficients integrated out.
	// mixed_model_multistart compares its starts by it: their loglik, the
	// joint density at the conditional mode of β, is not the function the
	// fit maximises (audit A5a-F3). NaN otherwise.
	double mode_objective = std::numeric_limits<double>::quiet_NaN();

	// ---- Linear model specific ----
	double rse = 0;            // residual standard error (Gaussian only)
	intptr_t df_residual = 0;  // residual degrees of freedom
	double r2 = 0;             // R² (Gaussian only)
	double adj_r2 = 0;         // adjusted R² (Gaussian only)

	// ---- Nakagawa pseudo-R² (mixed models only) ----
	// Marginal R²: proportion of variance explained by fixed effects.
	// Conditional R²: proportion explained by fixed + random effects.
	// NaN means not computed (e.g. no random effects, or design matrix unavailable).
	double r2_marginal = std::numeric_limits<double>::quiet_NaN();
	double r2_conditional = std::numeric_limits<double>::quiet_NaN();

	// ---- Negative binomial specific ----
	double theta = 0;          // NB overdispersion parameter (θ > 0); 0 for other families

	// ---- Beta regression specific ----
	double phi = 0;            // Beta precision parameter (φ > 0); 0 for other families

	// ---- Student t regression specific ----
	double sigma = 0;          // Student t scale parameter (σ > 0); 0 for other families
	double nu = 0;             // Student t degrees of freedom, in [2, 1000] (student_bounds.hpp); 0 for other families

	// ---- Convergence (iterative methods) ----
	int niter = 0;             // number of iterations (0 for OLS)
	bool converged = true;     // whether the optimizer converged
	String optimizer;          // name of the optimizer that produced the final estimates:
	                           // "newton" (Newton's method with LM-damped FD Hessian) or
	                           // "lbfgs" (limited-memory BFGS). Empty for fixed-effects
	                           // GLMs/OLS where the optimizer is implicit.

	// ---- Identifiability diagnostic ----
	// Set to false when the outer joint (β, θ) Hessian at the reported
	// optimum is not positive-definite, ill-conditioned (condition number
	// above ~1e12), or produces non-finite / non-positive SE diagonals
	// under inversion.  These conditions indicate the model is weakly or
	// non-identified by the data — typical causes are a random-slope
	// predictor that is constant within groups, a collinear fixed effect,
	// or a covariance parameter pinned at a boundary (σ²≈0 or |ρ|≈1).
	// The optimizer can still report "converged" in these cases because
	// the prior-regularized objective has a well-defined mode; the flag
	// is the principled warning that the mode is not information-rich.
	// It is also false for a boundary (singular) fit, and for a non-Gaussian
	// mixed model whose joint Hessian was not positive definite, whose
	// standard errors then fall back to the Henderson conditional vcov (a
	// lower bound), with a warning.
	bool well_identified = true;
	String fit_warning;        // human-readable explanation when well_identified is false

	// ---- Laplace method (Student t, beta) ----
	// Records which Hessian formula was used in the Laplace correction
	// at convergence. Two options:
	//   "exact"        — w_exact = (ν+1)(νσ²−r²)/(νσ²+r²)² per observation,
	//                    yielding an exact Hessian of -log p(y|μ) at û.
	//                    Tighter Laplace approximation but can produce a
	//                    non-PD H_uu when the data has severe outliers
	//                    (|r| > σ√ν for enough observations to overwhelm
	//                    the prior precision D⁻¹).
	//   "fisher_info"  — w_fisher = (ν+1)/(νσ²+r²) per observation, the
	//                    expected-information / IRLS form. Always yields
	//                    a PD H_uu, slightly less tight than exact, but
	//                    robust on heavy-tailed data.
	// The engine tries "exact" first and falls back to "fisher_info" if
	// the resulting H_uu is not numerically PD. Recorded for
	// reproducibility — different methods yield different reported
	// log-likelihoods (typically within ~10–20 units on real data).
	// Set for Student-t models and for beta and negative binomial models
	// with random effects (beta: "exact" is the observed information
	// φ²m²[ψ′(a)+ψ′(b)] − φ(y*−μ*)m(1−2μ), "fisher_info" its expectation;
	// negative binomial: θμ(y+θ)/(μ+θ)², always "exact" since it is
	// positive, against θμ/(μ+θ), audit A3b-F3); empty for the other
	// families, whose log-determinant has a single weight form.
	String laplace_method;

	// The number of nodes of the adaptive Gauss–Hermite quadrature of the
	// likelihood of a frequentist non-Gaussian mixed model (the "quadrature"
	// option; LikelihoodQuadrature in mixed_model.cpp), or 0: the Laplace
	// approximation.
	intptr_t quadrature = 0;
	// The check of the likelihood against a finer rule, for the models the
	// quadrature is offered for, fitted with it or with the Laplace
	// approximation (the rule with one node); NaN for the other models. See
	// QUADRATURE_TOLERANCE in mixed_model_mode.
	//
	// quadrature_error: the log-likelihood reported less the log-likelihood at
	// the same estimates by the finer rule (101 nodes, or twice the nodes plus
	// one; 25 nodes for a Laplace fit whose quadrature_shift is below 0.25).
	// A fit by quadrature warns when it exceeds 0.01 in absolute value. NaN
	// when the finer rule could not be evaluated.
	double quadrature_error = std::numeric_limits<double>::quiet_NaN();
	// quadrature_shift: the distance from the estimates to those of the finer
	// rule, in standard errors: the estimates are that far, in the sense of a
	// likelihood ratio, from a point where the finer rule's likelihood is
	// higher (found along a step of Newton's method). A fit by quadrature
	// warns when it exceeds 0.1, a fit by the Laplace approximation when it
	// exceeds 0.5. NaN when the covariance matrix does not come from the
	// Hessian of the log-likelihood.
	double quadrature_shift = std::numeric_limits<double>::quiet_NaN();

	// ---- Prior-scale diagnostic (Bayesian only) ----
	// Set to a human-readable message when the fit appears to have been
	// distorted by a prior whose scale does not match the response scale.
	// The canonical example is an identity-link Student-t or Gaussian fit
	// with a user-supplied N(0, 10) prior on fixed effects while the data
	// are on a Hz scale (coefficients in the hundreds): the prior pulls β
	// toward zero, the optimizer compensates by inflating σ, and — for
	// Student-t — ν runs to its upper clamp to maximise per-observation
	// density given the near-zero standardised residuals.  The fit is
	// numerically "converged" and `well_identified` may still be true, but
	// the posterior is driven by the prior rather than the data.
	// Empty when no pathology is detected (the common case).  Frequentist
	// fits never set this field.  This warning is advisory, not fatal.
	String prior_warning;

	// ---- Random effects (empty for fixed-effects models) ----
	Array<RandomEffectGroup> random_effects;

	// ---- Smooth terms (empty for non-GAM models) ----
	// One entry per s() term in the formula, populated by the penalized
	// regression solver with EDF, F-test, and plotting metadata.
	struct SmoothResult
	{
		String variable;       // covariate name, e.g. "duration"
		String by;             // by-variable name (empty for plain smooth/intercept)
		String basis;          // basis type, e.g. "cr"
		intptr_t k = 0;        // original basis dimension
		double edf = 0;        // effective degrees of freedom
		double ref_df = 0;     // reference df for F-test
		double F_stat = 0;     // F-statistic
		double p_value = 1;    // approximate p-value
		// Dimension of the space its penalties leave free: the straight line
		// of s(x), 0 for a random smooth. -1 if not recorded (a model saved
		// by an earlier version).
		intptr_t free_dim = -1;
		intptr_t col_start = 0; // 0-based starting column in X for this smooth's basis
		intptr_t col_count = 0; // number of basis columns
		intptr_t n_penalties = 1; // smoothing parameters (one per margin for te() and ti())
		// Difference smooths (y ~ g + s(x) + s(x, by=g), fitting.cpp): the
		// reference level of the by-factor, whose curve is the smooth without
		// by; this slice is the difference between the curve of its own level
		// and that one. Empty for every other smooth.
		String difference_from;

		bool is_difference() const { return !difference_from.empty(); }

		// A spline smooth with a numeric by-variable, s(x, by=z): the term
		// z·f(x) (mgcv's varying-coefficient term; with z coded 0/1, a binary
		// difference smooth). `by` is z; one block of columns, not centred
		// unless z is constant. False for every other smooth (and for random
		// slopes s(g, by=z, bs=re), whose basis is "re").
		bool by_numeric = false;

		// A random smooth s(x, g, bs=fs) (basis "fs", mgcv's factor-smooth
		// interaction on the cr basis): the grouping factor g, `variable`
		// being the covariate x (with ":level" for the slice of a by-factor
		// level, as other by-factor smooths). Three smoothing parameters:
		// the wiggliness of the curves and the two ridges on their straight
		// lines. Empty for every other smooth.
		String factor;

		bool is_factor_smooth() const { return basis == "fs"; }

		// A random-effect smooth: s(g, bs=re) or a random smooth s(x, g, bs=fs).
		// Left out of marginal means and population curves, redrawn in scaled
		// residuals, tested with mgcv's reTest.
		bool is_random_smooth() const { return basis == "re" || basis_data.type == "re" || basis == "fs"; }

		// Directions with a flat (improper) prior in a Bayesian fit: the free
		// part of the smooth. -1 if not known.
		intptr_t flat_directions() const { return is_random_smooth() ? 0 : free_dim; }

		bool is_tensor() const { return basis == "te" || basis == "ti"; }

		// Opening of the term's label: "te(" or "ti(" for a tensor product smooth, "s(" otherwise.
		const char *label_head() const { return basis == "te" ? "te(" : basis == "ti" ? "ti(" : "s("; }

		// Persisted basis state for prediction at new x-values.
		// Populated by fit() and round-tripped through .phon-analysis. The
		// large per-observation training matrices (B, S) are NOT serialised
		// — only the small reusable artifacts predict() needs:
		//   - "cr" smooths: knots, F_deriv2, Z_absorb (≈ k×k doubles each)
		//   - "re" smooths: levels (the J fitted group-level names)
		// basis_data.type is empty on models loaded from older saves; the
		// predict path uses that as the "refit required" sentinel.
		SmoothBasis basis_data;
	};
	Array<SmoothResult> smooth_terms;

	// log10(λ) per penalty, in the same order as the GCV inner loop (i.e.
	// the order in which smooth_ranges were assembled — one entry per s()
	// term, or one per by-level for by-factor smooths, and within each,
	// one per penalty: SmoothResult::n_penalties, one per margin for a
	// te() term). The entries of smooth_terms[i] start at the sum of the
	// n_penalties of the smooths before it (see smooth_lambda_offset). Empty for
	// non-GAM models.  Populated by penalized_lm / penalized_glm at the end
	// of the GCV search; preserved across save/load via the .phon-analysis
	// serializer.
	Array<double> smooth_log_lambda;

	// Index in smooth_log_lambda of the first smoothing parameter of
	// smooth_terms[i].
	intptr_t smooth_lambda_offset(intptr_t i) const
	{
		intptr_t off = 0;
		for (intptr_t j = 0; j < i && j < smooth_terms.size(); j++) off += smooth_terms[j].n_penalties;
		return off;
	}

	// Total number of smoothing parameters (the expected size of smooth_log_lambda).
	intptr_t smooth_lambda_count() const { return smooth_lambda_offset(smooth_terms.size()); }

	// The Gaussian prior of the smooths of a Bayesian GAM (see "Bayesian GAMs"
	// in regression.cpp): one entry per penalty, in the order of
	// smooth_log_lambda, which is also that of the first hyper_names. The
	// coefficients β_s of a smooth (columns col_start to col_start + col_count
	// − 1 of X) have the prior N(0, (Σ_m (ref_sd_m / τ_m)² S_m)⁻), τ_m being the
	// reported standard deviation. The export to Stan states it from these
	// numbers. Empty for frequentist fits and for models saved before they
	// were recorded.
	struct SmoothPenalty
	{
		intptr_t col_start = 0;   // 0-based first column in X
		intptr_t col_count = 0;
		// S_m as the fit used it (mgcv's scaling included), col_count ×
		// col_count; for a diagonal penalty (random effects, random smooths:
		// thousands of columns), its diagonal, a vector.
		Array<double> S;
		double ref_sd = 1.0;      // c_m: the reference standard deviation (Sørbye & Rue 2014); 1 for bs = re

		bool diagonal() const { return S.ndim() == 1; }
		double at(intptr_t i, intptr_t j) const { return diagonal() ? (i == j ? S.data()[i] : 0.0) : S(i, j); }
		bool valid() const
		{
			return col_start >= 0 && col_count > 0 && ref_sd > 0 && std::isfinite(ref_sd)
			       && (diagonal() ? S.size() == col_count
			                      : S.ndim() == 2 && S.nrow() == col_count && S.ncol() == col_count);
		}
	};
	std::vector<SmoothPenalty> smooth_penalties;

	// Smoothing-parameter selection criterion at the optimum: mgcv's
	// m$gcv.ubre (the GCV score, or the negative REML or ML log-likelihood,
	// which includes the AR(1) log-determinant). NaN for non-GAM models and for
	// UBRE fits (Poisson and binomial without REML; see penalized_glm). Saved
	// (SmoothingScore) since ML fits are compared by it; NaN in a model
	// saved by an earlier version.
	double smoothing_score = std::numeric_limits<double>::quiet_NaN();

	// A frequentist GAM fitted in this session: its penalties and the number
	// of its parametric columns, so that compare() can refit it by ML
	// (refit_gam_ml in regression.hpp). Not saved: a GAM loaded from a saved
	// analysis has none.
	std::shared_ptr<const GamRefit> gam_refit;

	// ---- AR(1) residuals (Gaussian GAMs) ----
	// `ar.rho` is the value used for the fit (estimated if ar.estimate).
	// `ar_starts` lists the 0-based observation indices (in fitting order)
	// where a series starts; `ar_residuals` are the "normalized" residuals,
	// the raw residuals passed through the AR(1) transform (mgcv's std.rsd,
	// computed by AR.resid; itsadug's resid_gam differs by a factor
	// √(1 − ρ²) and drops the first observation of each series), which
	// should show no autocorrelation if ρ is right. Fitted values and
	// `residuals` stay on the original scale.
	ArSpec ar;
	std::vector<intptr_t> ar_starts;
	Array<double> ar_residuals;
	// Number of distinct values of the series column (series column without a
	// time column); 0 when not counted. It differs from the number of series
	// when the rows of a series are not contiguous (audit A4-F6).
	intptr_t ar_series_values = 0;

	bool has_ar() const { return ar.active(); }

	// One-line description of the AR(1) residual model for summaries, e.g.
	// "rho = 0.6000 (fixed), 60 series (series column: token, sorted by time)".
	std::string ar_summary() const
	{
		if (!has_ar()) return std::string();
		auto str = [](const String &s) { return std::string(s.data(), (size_t) s.size()); };
		char buf[64];
		std::snprintf(buf, sizeof buf, "rho = %.4f", ar.rho);
		std::string out = buf;
		out += ar.estimate ? " (estimated by profile REML), " : " (fixed), ";
		size_t ns = ar_starts.empty() ? 1 : ar_starts.size();
		out += std::to_string(ns) + " series";
		if (ar_series_values > 0 && (size_t) ar_series_values != ns)
			out += " for " + std::to_string(ar_series_values) + " distinct values";
		if (!ar.start.empty())
			out += " (start column: " + str(ar.start) + ")";
		else if (!ar.series.empty())
		{
			out += " (series column: " + str(ar.series);
			if (!ar.time.empty()) out += ", sorted by " + str(ar.time);
			out += ")";
		}
		else if (ar.table_series)
			out += " (one per concordance match)";
		else
			out += " (data order)";
		return out;
	}

	// Recompute ar_residuals from residuals, ar.rho and ar_starts.
	// Adapted from mgcv's AR.resid() (mgcv 1.9-3, Copyright (C) Simon N. Wood,
	// GNU GPL version 2 or later; see the header), which bam() stores as
	// std.rsd.
	void compute_ar_residuals()
	{
		ar_residuals = Array<double>();
		if (!has_ar() || residuals.size() != nobs || nobs == 0) return;
		std::vector<char> st(nobs, 0);
		st[0] = 1;
		for (auto i : ar_starts) if (i >= 0 && i < nobs) st[i] = 1;
		double ld = 1.0 / std::sqrt(1.0 - ar.rho * ar.rho);
		ar_residuals = Array<double>(nobs, 0.0);
		for (intptr_t i = 0; i < nobs; i++)
			ar_residuals[i] = st[i] ? residuals[i] : (residuals[i] - ar.rho * residuals[i - 1]) * ld;
	}

	// ---- Design matrices (stored for predict/diagnostics) ----
	// X: fixed-effects design matrix (nobs × nfixed), stored as 2D Array
	Array<double> X;
	// Z: random-effects design matrix (empty for fixed-effects models)
	Array<double> Z;
	// y: response vector
	Array<double> y;

	// ---- Convenience accessors ----

	bool has_random_effects() const { return !random_effects.empty(); }

	bool has_smooth_terms() const { return !smooth_terms.empty(); }

	bool has_vcov() const { return !vcov.empty(); }
	bool has_col_means() const { return !col_means.empty(); }

	bool has_variable_info() const { return !variable_info.empty(); }

	bool is_gaussian() const { return family == "gaussian"; }

	bool is_negbin() const { return family == "negbin"; }

	bool is_beta() const { return family == "beta"; }

	bool is_student() const { return family == "student"; }

	bool is_bayesian() const { return estimation == Estimation::Bayesian; }

	// Whether the coefficient tests of a frequentist fit refer the statistic to
	// Student's t (Gaussian linear models, Gaussian GAMs and Gaussian mixed
	// models) rather than the standard normal (every other family, the Student-t
	// one included), as recorded in coef_df; for a model saved before coef_df
	// was recorded, from the family. Decides the "t value"/"z value" headings
	// (audit A2-F13).
	bool coef_tests_use_t() const
	{
		if (is_bayesian()) return false;
		if (has_random_effects()) return is_gaussian();
		// A Gaussian GAM: t (on n − EDF, or on Satterthwaite's df, NaN where
		// they could not be computed).
		if (!smooth_terms.empty() && is_gaussian() && !coef_df.empty()) return true;
		const intptr_t k = std::min<intptr_t>(nfixed, coef_df.size());
		if (k > 0)
		{
			for (intptr_t j = 0; j < k; j++)
				if (std::isfinite(coef_df[j])) return true;
			return false;
		}
		return is_gaussian();
	}

	bool is_frequentist() const { return estimation == Estimation::Frequentist; }

	// GAMs (frequentist): the reference distribution of the tests of the
	// parametric terms, as the summaries put it after "Fixed effects" (audit
	// A4-F12): " (t tests on Satterthwaite's degrees of freedom)",
	// " (t tests on n - EDF = 290.95 degrees of freedom)" or " (z tests)";
	// empty for the other models, whose headings already say it.
	std::string gam_test_reference() const
	{
		if (smooth_terms.empty() || is_bayesian()) return std::string();
		if (is_gaussian() && has_gam_satterthwaite()) return " (t tests on Satterthwaite's degrees of freedom)";
		if (!coef_tests_use_t()) return " (z tests)";
		if (has_random_smooth_term() && method == Method::REML)
			return " (t tests on Satterthwaite's degrees of freedom)";   // which could not be computed: NaN
		for (intptr_t j = 0; j < coef_df.size(); j++)
			if (std::isfinite(coef_df[j]))
			{
				char b[96];
				std::snprintf(b, sizeof b, " (t tests on n - EDF = %.2f degrees of freedom)", coef_df[j]);
				return b;
			}
		return " (t tests)";
	}

	// Whether a GAM has a random term: s(g, bs=re) (with or without a numeric
	// by) or a random smooth s(x, g, bs=fs).
	bool has_random_smooth_term() const
	{
		for (intptr_t i = 0; i < smooth_terms.size(); i++)
			if (smooth_terms[i].is_random_smooth()) return true;
		return false;
	}

	// GAMs: whether the smoothing parameters were selected by GCV (Gaussian)
	// or UBRE (Poisson, binomial) rather than REML or ML: Method::GCV (a GAM
	// saved by an earlier version without a method, whose default GCV was,
	// is read as Method::GCV).
	bool smoothing_by_gcv() const { return !smooth_terms.empty() && !is_bayesian() && method == Method::GCV; }

	// GAMs: whether the smoothing parameters were selected by ML (mgcv's
	// method = "ML"), whose score compare() tests.
	bool smoothing_by_ml() const { return !smooth_terms.empty() && !is_bayesian() && method == Method::ML; }

	// The method as the fit_method field gives it: "ML" or "REML"; for a
	// frequentist GAM the smoothing criterion, "REML", "ML", "GCV" (Gaussian)
	// or "UBRE" (Poisson, binomial).
	const char *fit_method_name() const
	{
		if (smoothing_by_gcv()) return is_gaussian() ? "GCV" : "UBRE";
		return method == Method::REML ? "REML" : "ML";
	}

	// The "Estimation:" line of model summaries. GAMs name the criterion
	// that selected their smoothing parameters: REML by default (Laplace REML
	// for the families other than the Gaussian; for negative binomial, beta
	// and Student t also when GCV is asked), ML, GCV (Gaussian) or UBRE
	// (Poisson, binomial) on request; with rho = "auto", also how ρ was chosen
	// (by the profile of the REML criterion, or of the ML criterion under ML).
	// A Gaussian model without random effects or smooths fitted with σ
	// integrated out (bayesian_adjust, fix batch 17): its posterior is the
	// exact mixture over σ, not a Gaussian approximation.
	bool gaussian_sigma_mixture() const
	{
		return is_bayesian() && is_gaussian() && random_effects.empty() && smooth_terms.empty() && posterior.is_mixture();
	}

	const char *estimation_label() const
	{
		if (is_bayesian()) return gaussian_sigma_mixture() ? "Bayesian (exact, sigma integrated by quadrature)" : "Bayesian (Gaussian approximation)";
		if (!smooth_terms.empty())
		{
			const bool rho = has_ar() && ar.estimate;
			if (smoothing_by_ml())
				return rho ? "Frequentist (penalized likelihood, smoothing parameters by ML, AR(1) rho by profile ML)"
				           : "Frequentist (penalized likelihood, smoothing parameters by ML)";
			if (!smoothing_by_gcv())
				return rho ? "Frequentist (penalized likelihood, smoothing parameters by REML, AR(1) rho by profile REML)"
				           : "Frequentist (penalized likelihood, smoothing parameters by REML)";
			if (family == "gaussian")
				return rho ? "Frequentist (penalized likelihood, smoothing parameters by GCV, AR(1) rho by profile REML)"
				           : "Frequentist (penalized likelihood, smoothing parameters by GCV)";
			return "Frequentist (penalized likelihood, smoothing parameters by UBRE)";
		}
		if (method == Method::REML) return "Frequentist (restricted maximum likelihood)";
		if (quadrature > 1) return "Frequentist (maximum likelihood, adaptive quadrature)";
		return "Frequentist (maximum likelihood)";
	}

	bool has_source_rows() const { return !source_rows.empty(); }

	// Scatter a per-observation vector (length nobs) back to source-table
	// coordinates. Returns an Array of length n_source_rows where entries
	// at positions source_rows[i] hold per_obs[i], and all other
	// entries are NaN. Returns an empty Array if source_rows is not populated
	// (e.g. the model was loaded from a pre-this-version .phon-analysis file)
	// or if the caller passes a mismatched length.
	Array<double> align_to_source(const Array<double> &per_obs,
	                              intptr_t n_source_rows) const
	{
		if (source_rows.empty() || per_obs.size() != nobs || n_source_rows <= 0)
			return Array<double>();

		Array<double> out(n_source_rows, std::nan(""));
		// source_rows holds 0-based DataTable row indices.
		for (intptr_t i = 0; i < nobs; i++)
		{
			intptr_t r = source_rows[i];
			if (r >= 0 && r < n_source_rows)
				out[r] = per_obs[i];
		}
		return out;
	}

	// Convenience: fitted values aligned to source-table rows (NaN for rows
	// excluded from fitting because of missing cells).
	Array<double> fitted_aligned(intptr_t n_source_rows) const
	{
		return align_to_source(fitted, n_source_rows);
	}

	// Convenience: residuals aligned to source-table rows.
	Array<double> residuals_aligned(intptr_t n_source_rows) const
	{
		return align_to_source(residuals, n_source_rows);
	}

	// Number of estimated parameters (for AIC/BIC).
	// Fixed-effects parameters + dispersion (if Gaussian, NB, or Beta) + variance components.
	//
	// The fixed effects are counted under REML too: this is lme4's convention
	// (the `df` of logLik() of a REML fit is p + the covariance parameters + 1,
	// and AIC and BIC use it), so that AIC − deviance = 2 × nparams() for every
	// fit (audit A3a-F5). REML criteria are comparable only between models with
	// the same fixed effects, where the count of p cancels anyway; see
	// anova_compare. GAMs count their parametric coefficients whatever the
	// smoothing criterion (REML there selects the smoothing parameters, it
	// does not restrict the likelihood of the fixed effects; a GAM fitted by
	// REML, the default since audit A4-F4, is compared as one fitted by GCV
	// was); their AIC is computed from the effective degrees of freedom, not
	// from nparams().
	intptr_t nparams() const
	{
		intptr_t k = 0;
		if (method != Method::REML || smooth_terms.empty() || is_frequentist()) k += nfixed;
		if (is_gaussian()) k += 1; // residual variance
		if (is_negbin()) k += 1;   // overdispersion θ
		if (is_beta()) k += 1;     // precision φ
		if (is_student()) k += 2;  // scale σ and degrees of freedom ν
		for (intptr_t i = 0; i < random_effects.size(); i++)
		{
			auto &g = random_effects[i];
			// Number of unique variance/covariance parameters = q*(q+1)/2
			intptr_t q = g.term_names.size();
			k += q * (q + 1) / 2;
		}
		return k;
	}

	// The number of parameters that the model's AIC and BIC count: nparams(),
	// or for a GAM the total effective degrees of freedom plus the parameters
	// of the family (audit A6-F3). AIC − (−2 loglik) = 2 criterion_parameters()
	// for every model.
	double criterion_parameters() const
	{
		if (smooth_terms.empty()) return (double) nparams();
		const double k = 0.5 * (aic + 2.0 * loglik);
		return std::isfinite(k) ? k : (double) nparams();
	}

	// Number of directions of the coefficients with a flat prior (the free
	// parts of the smooths of a Bayesian GAM; every other coefficient has a
	// proper prior). -1 if not known.
	intptr_t flat_directions() const
	{
		intptr_t k = 0;
		for (intptr_t i = 0; i < smooth_terms.size(); i++)
		{
			const intptr_t f = smooth_terms[i].flat_directions();
			if (f < 0) return -1;
			k += f;
		}
		return k;
	}

	// Compute AIC and BIC from log-likelihood and nparams.
	void compute_information_criteria()
	{
		intptr_t k = nparams();
		aic = -2 * loglik + 2 * k;
		bic = -2 * loglik + std::log(static_cast<double>(nobs)) * k;
		deviance = -2 * loglik;
	}

	// Compute fitted values from stored design matrix and coefficients.
	// For Gaussian: fitted = X * beta.
	// For GLMs: fitted = linkinv(X * beta).
	// Caller must provide the inverse link function.
	void compute_fitted(const std::function<ColVector<double>(const ColVector<double> &)> &linkinv)
	{
		Eigen::Map<Matrix<double>> Xm(const_cast<double*>(X.data()), nobs, nfixed);
		Eigen::Map<ColVector<double>> bm(beta.data(), nfixed);
		ColVector<double> eta = Xm * bm;
		if (!offset.empty()) {
			Eigen::Map<const ColVector<double>> off(offset.data(), nobs);
			eta += off;
		}
		ColVector<double> mu = linkinv(eta);

		fitted.resize(nobs);
		residuals.resize(nobs);
		Eigen::Map<ColVector<double>> ym(y.data(), nobs);
		for (intptr_t i = 0; i < nobs; i++)
		{
			fitted[i] = mu[i];
			residuals[i] = ym[i] - mu[i];
		}
	}
	// Compute Nakagawa & Schielzeth (2013) pseudo-R² for mixed models, with
	// random slopes as in Johnson (2014) and the observation-level variances
	// of Nakagawa, Johnson & Schielzeth (2017).
	// Stores results in r2_marginal and r2_conditional.
	// No-op (leaves NaN) for fixed-effects-only models or if X/beta are empty.
	void compute_pseudo_r2()
	{
		if (!has_random_effects()) return;
		if (X.empty() || beta.empty()) return;
		if (nobs <= 0 || nfixed <= 0) return;

		// σ²_f: variance of the fixed-effects linear predictor Xβ. An offset is not an effect: its variance is left out,
		// so that y ~ x + offset(z) and y - z ~ x have the same R² (audit N8). It counts in the mean response below.
		Eigen::Map<Matrix<double>> Xm(const_cast<double*>(X.data()), nobs, nfixed);
		Eigen::Map<ColVector<double>> bm(const_cast<double*>(beta.data()), nfixed);
		ColVector<double> eta = Xm * bm;
		const double var_f = (eta.array() - eta.mean()).square().mean();
		if (!offset.empty()) {
			Eigen::Map<const ColVector<double>> off(const_cast<double*>(offset.data()), nobs);
			eta += off;
		}
		const double mean_eta = eta.mean();
		const double var_eta = (eta.array() - mean_eta).square().mean();

		// σ²_r: random-effects variance contribution.
		double var_r = 0;
		for (intptr_t gi = 0; gi < random_effects.size(); gi++)
		{
			auto &re = random_effects[gi];
			intptr_t q = re.term_names.size();

			if (!re.Z_design.empty() && !re.cov_chol.empty() && q > 0)
			{
				// Reconstruct Σ = L L' from the packed Cholesky factor.
				// Note: cov_chol stores the raw Cholesky factor from Eigen::LLT
				// (NOT log-diagonal like the optimization parameters).
				Eigen::MatrixXd L = Eigen::MatrixXd::Zero(q, q);
				for (intptr_t r = 0; r < q; r++)
					for (intptr_t c = 0; c <= r; c++)
					{
						intptr_t idx = r * (r + 1) / 2 + c;
						L(r, c) = (idx < re.cov_chol.size()) ? re.cov_chol[idx] : 0.0;
					}
				Eigen::MatrixXd Sigma = L * L.transpose();

				// Z_g: n × q, row-major.
				Eigen::Map<const Eigen::Matrix<double, Eigen::Dynamic, Eigen::Dynamic, Eigen::RowMajor>>
					Zg(re.Z_design.data(), nobs, q);

				// σ²_r,g = tr(Z_g' Z_g Σ_g) / n
				Eigen::MatrixXd ZtZ = (Zg.transpose() * Zg) / static_cast<double>(nobs);
				var_r += (ZtZ.array() * Sigma.array()).sum();
			}
			else
			{
				// Fallback: sum of diagonal variances.
				// Exact for random intercepts, approximate for random slopes.
				for (intptr_t t = 0; t < re.variance.size(); t++)
					var_r += re.variance[t];
			}
		}

		// σ²_d: distribution-specific variance.
		double var_d = 0;
		if (is_gaussian())
		{
			var_d = rse * rse;
		}
		else if (family == "binomial")
		{
			var_d = M_PI * M_PI / 3.0; // logit link
		}
		else if (family == "poisson")
		{
			double lambda = std::exp(mean_eta + (var_eta + var_r) / 2.0);
			var_d = std::log(1.0 + 1.0 / std::max(lambda, 1e-10));
		}
		else if (is_negbin())
		{
			double lambda = std::exp(mean_eta + (var_eta + var_r) / 2.0);
			var_d = std::log(1.0 + 1.0 / std::max(lambda, 1e-10) + 1.0 / std::max(theta, 1e-10));
		}
		else if (is_beta())
		{
			// Beta with logit link: the distribution-specific variance is the
			// variance of logit(Y) for a beta variable (Ferrari & Cribari-Neto
			// 2004):
			// σ²_d = trigamma(μ̄φ) + trigamma((1-μ̄)φ)
			// where μ̄ = logistic(mean(η)) is the mean predicted proportion.
			double mu_bar = 1.0 / (1.0 + std::exp(-mean_eta));
			mu_bar = std::clamp(mu_bar, 1e-6, 1.0 - 1e-6);
			double phi_val = std::max(phi, 1e-10);
			var_d = boost::math::trigamma(mu_bar * phi_val) + boost::math::trigamma((1.0 - mu_bar) * phi_val);
		}
		else if (is_student())
		{
			// Student t with identity link: use σ² directly.
			// Defensible since the t distribution is a scale mixture of normals.
			// For ν > 2, Var(Y) = σ² ν/(ν−2), but using σ² is the natural
			// analogue of the Gaussian case (where var_d = σ²_resid).
			var_d = sigma * sigma;
		}
		else
		{
			return; // unsupported family
		}

		double denom = var_f + var_r + var_d;
		if (denom <= 0) return;

		r2_marginal = var_f / denom;
		r2_conditional = (var_f + var_r) / denom;
	}
};

} // namespace phonometrica::stats

#endif // PHONOMETRICA_MODEL_HPP
