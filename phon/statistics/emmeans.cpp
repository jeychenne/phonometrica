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
 * Created: 05/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: reimplements the method and conventions of the R package emmeans (Russell V. Lenth; GNU GPL version        *
 * 2 or 3; Lenth 2016; Searle, Speed & Milliken 1980): the reference grid, the marginal means and their                *
 * back-transformation, the pairwise contrasts with their labels and order; validated against emmeans 1.10.7. Trends   *
 * use the analytic derivative of the design row (Richardson extrapolation for smooths), not emtrends' forward         *
 * difference. Degrees of freedom of mixed models are Phonometrica's own Satterthwaite df (see mixed_model.cpp). See   *
 * emmeans.hpp.                                                                                                        *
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
#include <algorithm>
#include <numeric>
#include <vector>
#include <string>
#include <tuple>
#include <utility>
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <boost/math/distributions/fisher_f.hpp>
#include <boost/math/distributions/chi_squared.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/statistics/formula.hpp>
#include <cctype>
#include <phon/utils/matrix.hpp>

namespace phonometrica::stats {

// =====================================================================
// Internal helpers
// =====================================================================

namespace {

static double nan_init() { return std::numeric_limits<double>::quiet_NaN(); }

// Get column means for the first p columns of the design matrix.
// Uses precomputed col_means if available (e.g. after loading a saved analysis),
// otherwise computes from model.X.
static std::vector<double> get_column_means(const Model &model, intptr_t p)
{
	// Use stored column means if available (survives save/load).
	if (model.has_col_means() && model.col_means.size() >= p)
	{
		std::vector<double> means(p);
		for (intptr_t j = 0; j < p; j++) {
			means[j] = model.col_means[j];
		}
		return means;
	}

	// Fall back to computing from the design matrix.
	if (model.X.empty()) {
		return {};
	}

	intptr_t n = model.nobs;
	std::vector<double> means(p, 0.0);

	for (intptr_t j = 0; j < p; j++)
	{
		double sum = 0.0;
		for (intptr_t i = 0; i < n; i++) {
			sum += model.X(i, j);
		}
		means[j] = sum / n;
	}

	return means;
}


// The checks shared by every post hoc function: a covariance, and stored
// information on the variables (absent only from an intercept-only or
// offset-only model, which has no factor).
static void check_model(const Model &model, const char *what)
{
	if (!model.has_vcov()) {
		throw error("The model has no variance-covariance matrix (required for %)", what);
	}
	if (!model.has_variable_info()) {
		throw error("The model has no predictor: % compare the levels of a categorical predictor (a factor), and "
		            "this model has none", what);
	}
}


// The index of a factor in the layout, with the errors of the post hoc
// functions.
static intptr_t factor_index(const DesignLayout &layout, const String &name, const char *role)
{
	intptr_t v = layout.index_of(name);
	if (v < 0) {
		throw error("Variable '%' is not a predictor of the fixed part of the model", name);
	}
	auto &vi = layout.info(v);
	if (vi.numeric) {
		throw error("Variable '%' is numeric; % a categorical factor", name, role);
	}
	if (vi.levels.size() < 2) {
		throw error("Variable '%' has fewer than 2 levels", name);
	}
	return v;
}


// The reference grid of one model: the design layout, and the value of
// every variable at the grid's centre (numeric covariates at their means,
// factors averaged with equal weights over their levels).
//
// Smooth terms (audit A7-F7). A grid row covers every coefficient: the
// parametric columns, then each smooth's basis evaluated at the grid point,
// as predict() builds a row with re_smooths = "none": the covariates of the
// smooth at their means over the rows used in the fit (both covariates of a
// te() or ti()), a by-factor slice s(x, by = f) weighted by the weight of
// its level of f in the row (an indicator for the level of the row, 1/k when
// f is averaged over), random-effect smooths s(g, bs = "re") and random
// smooths s(x, g, bs = "fs") left out (0, a typical speaker). emmeans on a gam does the same (mgcv's predict.gam on
// the grid). For a trend of x, the derivative of the row in x: the basis
// differentiated where the smooth involves x, 0 elsewhere.
struct ReferenceGrid
{
	const Model &model;
	DesignLayout layout;
	intptr_t p;          // parametric columns
	intptr_t P;          // every coefficient (p + the basis columns of the smooths)
	std::vector<DesignLayout::Value> centre;

	explicit ReferenceGrid(const Model &m) : model(m), layout(m), p(m.nfixed), P(m.nfixed)
	{
		if (p != layout.ncol()) {
			throw error("The model has % fixed-effect coefficients but its formula gives %: refit the model", p,
			            layout.ncol());
		}
		if (model.has_smooth_terms())
		{
			P = model.beta.size();
			if (model.vcov.ndim() != 2 || model.vcov.nrow() < P || model.vcov.ncol() < P) {
				throw error("The covariance of the coefficients of the smooth terms of this model was not saved (an "
				            "earlier version): refit the model");
			}
		}
		std::vector<double> col_means;
		bool col_means_read = false;
		centre.resize((size_t) layout.nvars());
		for (intptr_t v = 0; v < layout.nvars(); v++)
		{
			auto &vi = layout.info(v);
			auto &val = centre[(size_t) v];
			if (!vi.numeric)
			{
				// Balanced: the average over the levels, with equal weights.
				val.w.assign((size_t) vi.levels.size(), 1.0 / double(vi.levels.size()));
				continue;
			}
			// The mean of a numeric covariate: the mean of its main-effect
			// column if the formula has one (bit-for-bit what earlier versions
			// used), else the mean recorded at fit time (a covariate that only
			// appears in interactions, y ~ a + a:x).
			val.x = std::numeric_limits<double>::quiet_NaN();
			intptr_t j = layout.main_effect_column(v);
			if (j >= 0)
			{
				if (!col_means_read)
				{
					col_means = get_column_means(model, p);
					col_means_read = true;
				}
				if ((intptr_t) col_means.size() > j) val.x = col_means[(size_t) j];
			}
			if (std::isnan(val.x)) val.x = vi.mean;
		}
	}

	// The value of numeric covariate v, or an error if it was not recorded
	// (a model saved by an earlier version).
	void require_covariates(intptr_t except) const
	{
		for (intptr_t v = 0; v < layout.nvars(); v++)
		{
			if (v == except || !layout.info(v).numeric) continue;
			if (std::isnan(centre[(size_t) v].x)) {
				throw error("The mean of the covariate '%' was not saved with this model (an earlier version): refit "
				            "the model", layout.info(v).name);
			}
		}
	}

	// True if `var` is a covariate of a smooth term (not of a random-effect
	// smooth).
	bool smooth_covariate(const String &var) const
	{
		for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
		{
			auto key = smooth_term_key(model.smooth_terms[i]);
			if (key.is_random()) continue;
			auto cov = key.covariates();
			for (intptr_t c = 0; c < cov.size(); c++)
				if (cov[c] == var) return true;
		}
		return false;
	}

	// The basis columns of the smooths in one grid row (out has P entries;
	// the parametric part is not touched), at the factor weights `values`.
	// With `deriv` non-empty, the derivative in that covariate.
	void smooth_row(const std::vector<DesignLayout::Value> &values, const String &deriv, double *out) const
	{
		for (intptr_t j = p; j < P; j++) out[j] = 0.0;
		for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
		{
			auto &sm = model.smooth_terms[i];
			auto &bd = sm.basis_data;
			auto key = smooth_term_key(sm);
			if (key.is_random()) continue;   // a typical speaker: 0 (s(g, bs=re), s(x, g, bs=fs))
			if (bd.type.empty()) {
				throw error("The smooth term s(%) of this model has no saved basis (an earlier version): refit the "
				            "model", key.variable);
			}

			// The weight of a by-factor slice: that of its level in the row.
			double w = 1.0;
			if (key.is_by_factor())
			{
				intptr_t vb = layout.index_of(key.by);
				if (vb >= 0 && !layout.info(vb).numeric)
				{
					auto &levels = layout.info(vb).levels;
					w = 0.0;
					for (intptr_t k = 0; k < levels.size(); k++)
						if (levels[k] == key.level) w = values[(size_t) vb].w[(size_t) k];
				}
				else
				{
					// The by-factor is not in the parametric part: its levels
					// are averaged over with equal weights.
					// The reference level of difference smooths has no slice
					// (weight 0) but counts among the levels.
					intptr_t nslices = key.difference_from.empty() ? 0 : 1;
					for (intptr_t k = 0; k < model.smooth_terms.size(); k++)
					{
						auto other = smooth_term_key(model.smooth_terms[k]);
						if (!other.is_random() && other.by == key.by && other.variable == key.variable) nslices++;
					}
					w = 1.0 / double(std::max<intptr_t>(nslices, 1));
				}
			}
			// A numeric by-variable z (the term z·f(x)): z at its mean over
			// the rows of the fit, as emmeans holds a numeric covariate (z is
			// never a parametric term: that would be aliased with the smooth).
			if (key.by_numeric)
			{
				if (!std::isfinite(bd.by_mean)) {
					throw error("The mean of the by-variable '%' of a smooth term was not saved with this model: refit "
					            "the model", key.by);
				}
				w = bd.by_mean;
			}
			// The derivative of z·f(x) with respect to z is f(x), which adds to
			// z·f'(x) when x is z itself (external audit of 2026-12-26, finding 04).
			const bool deriv_by = !deriv.empty() && key.by_numeric && key.by == deriv;
			if (w == 0.0 && !deriv_by) continue;

			// The covariates at their means.
			auto cov = key.covariates();
			std::vector<std::vector<double>> x(cov.size());
			std::vector<const SmoothBasis *> margin(cov.size());
			intptr_t dc = -1;
			for (intptr_t c = 0; c < cov.size(); c++)
			{
				margin[(size_t) c] = bd.margins.empty() ? &bd : &bd.margins[(size_t) c];
				const double xm = margin[(size_t) c]->mean;
				if (!std::isfinite(xm)) {
					throw error("The mean of the covariate '%' of a smooth term was not saved with this model (an "
					            "earlier version): refit the model", cov[c]);
				}
				x[(size_t) c] = { xm };
				if (!deriv.empty() && cov[c] == deriv) dc = c;
			}
			if (!deriv.empty() && dc < 0 && !deriv_by) continue;   // the smooth does not involve the covariate

			const intptr_t kc = sm.col_count;
			if (dc < 0 || deriv_by)
			{
				Array<double> B = bd.predict(x);
				const double c = deriv_by ? 1.0 : w;
				for (intptr_t j = 0; j < kc; j++) out[sm.col_start + j] = c * B(0, j);
			}
			if (dc < 0) continue;

			// The derivative of the basis in covariate dc: central differences
			// over the steps h and h/2, combined by Richardson's extrapolation,
			// (4 D(h/2) − D(h)) / 3. The basis is a cubic spline in each
			// covariate, a cubic polynomial between two knots, on which this is
			// exact up to rounding; h is 1e-4 of the range of the knots, so that
			// only a knot closer than h to the mean, where the third derivative
			// jumps, adds an error, of order h² times that jump.
			auto &kn = margin[(size_t) dc]->knots;
			double range = (kn.size() >= 2) ? (kn[kn.size() - 1] - kn[0]) : 0.0;
			if (!(range > 0)) range = std::max(1.0, std::abs(x[(size_t) dc][0]));
			const double h0 = 1e-4 * range;
			auto central = [&](double h) {
				auto xp = x, xm = x;
				xp[(size_t) dc][0] += h;
				xm[(size_t) dc][0] -= h;
				Array<double> Bp = bd.predict(xp), Bm = bd.predict(xm);
				std::vector<double> d((size_t) kc);
				for (intptr_t j = 0; j < kc; j++) d[(size_t) j] = (Bp(0, j) - Bm(0, j)) / (2.0 * h);
				return d;
			};
			auto d1 = central(h0), d2 = central(0.5 * h0);
			for (intptr_t j = 0; j < kc; j++) out[sm.col_start + j] += w * (4.0 * d2[(size_t) j] - d1[(size_t) j]) / 3.0;
		}
	}

	// The K × P rows of the grid for each level of `target`: the other
	// factors balanced, `by` (if ≥ 0) fixed at its level `by_level`. With
	// `deriv` non-empty, the rows of the derivative with respect to that
	// numeric variable (trends): it may be a variable of the parametric part,
	// of a smooth, or of both.
	Eigen::MatrixXd rows(intptr_t target, intptr_t by, intptr_t by_level, const String &deriv) const
	{
		const intptr_t dv = deriv.empty() ? -1 : layout.index_of(deriv);
		require_covariates(dv);
		auto values = centre;
		if (by >= 0)
		{
			auto &w = values[(size_t) by].w;
			std::fill(w.begin(), w.end(), 0.0);
			w[(size_t) by_level] = 1.0;
		}
		const intptr_t K = layout.info(target).levels.size();
		Eigen::MatrixXd L(K, P);
		std::vector<double> row((size_t) P, 0.0);
		for (intptr_t k = 0; k < K; k++)
		{
			auto &w = values[(size_t) target].w;
			std::fill(w.begin(), w.end(), 0.0);
			w[(size_t) k] = 1.0;
			if (!deriv.empty() && dv < 0)
				std::fill(row.begin(), row.begin() + p, 0.0);   // only in smooths: no parametric slope
			else
				layout.row(values, row.data(), dv);
			if (P > p) smooth_row(values, deriv, row.data());
			for (intptr_t j = 0; j < P; j++) L(k, j) = row[(size_t) j];
		}
		return L;
	}
};


// ── Reference distribution of a linear function of β ───────────────
//
// (Audit A3a-F4.) The df of the t reference of lᵀβ, by Model::contrast_df:
// Satterthwaite's for Gaussian mixed models (as emmeans with
// lmer.df = "satterthwaite"), the residual df for linear models, +∞ (the
// standard normal) for the other models; NaN when it cannot be computed.
static double linear_function_df(const Model &model, const Eigen::Ref<const Eigen::RowVectorXd> &l)
{
	if (model.is_bayesian()) return std::numeric_limits<double>::infinity();
	Eigen::VectorXd v = l.transpose();
	return model.contrast_df(v.data(), v.size());
}

// The two-sided critical value of a 1 − alpha interval: t with df, the
// standard normal for df = +∞, NaN for a df that could not be computed.
static double critical_value(double df, double alpha)
{
	if (std::isnan(df) || df <= 0) return std::numeric_limits<double>::quiet_NaN();
	if (std::isfinite(df))
		return boost::math::quantile(boost::math::students_t_distribution<double>(df), 1.0 - alpha / 2.0);
	return boost::math::quantile(boost::math::normal_distribution<double>(), 1.0 - alpha / 2.0);
}

// The df shown in headings: the smallest finite df, +∞ if all are, NaN if
// none could be computed.
static double summary_df(const Array<double> &dfs)
{
	double best = std::numeric_limits<double>::infinity();
	bool any = false;
	for (intptr_t i = 0; i < dfs.size(); i++)
	{
		if (std::isnan(dfs[i])) continue;
		any = true;
		best = std::min(best, dfs[i]);
	}
	return any ? best : std::numeric_limits<double>::quiet_NaN();
}

static Array<double> matrix_to_array(const Eigen::MatrixXd &M)
{
	Array<double> a(M.rows(), M.cols(), 0.0);
	for (intptr_t i = 0; i < M.rows(); i++)
		for (intptr_t j = 0; j < M.cols(); j++) a(i, j) = M(i, j);
	return a;
}

// ── Core EMM computation from an L-matrix ───────────────────────────
//
// Given an L-matrix (the rows of the reference grid), compute the EMMResult.
// For means (trend empty), `offset` (NaN if none) is added on the link
// scale; trends are left on the link scale and never back-transformed.

static EMMResult compute_emm_from_L(
	const Model &model,
	const String &factor,
	const Model::VariableInfo &target_info,
	const Eigen::MatrixXd &L,
	double conf_level,
	const String &trend,
	double offset)
{
	const intptr_t K = L.rows(), p = L.cols();

	// Compute EMMs on link scale.
	Eigen::Map<const ColVector<double>> beta(model.beta.data(), p);
	Eigen::VectorXd emm_link = L * beta;
	const bool add_offset = trend.empty() && std::isfinite(offset);
	if (add_offset) emm_link.array() += offset;

	// V_eta = L V L'  (covariance of link-scale EMMs)
	Eigen::Map<const Matrix<double>> V_full(model.vcov.data(), model.vcov.nrow(), model.vcov.ncol());
	auto V = V_full.topLeftCorner(p, p);
	Eigen::MatrixXd V_eta = L * V * L.transpose();

	Eigen::VectorXd se_link(K);
	for (intptr_t i = 0; i < K; i++) {
		se_link[i] = std::sqrt(std::max(V_eta(i, i), 0.0));
	}

	// Degrees of freedom and critical value, row by row.
	double alpha = 1.0 - conf_level;
	Array<double> dfs(K, 0.0);
	for (intptr_t i = 0; i < K; i++) dfs[i] = linear_function_df(model, L.row(i));

	// Populate result.
	EMMResult result;
	result.factor = factor;
	result.dfs = dfs;
	result.df = summary_df(dfs);
	result.L = matrix_to_array(L);
	result.levels = target_info.levels;
	result.is_bayesian = model.is_bayesian();
	result.trend = trend;
	result.conf_level = conf_level;
	if (add_offset)
	{
		result.offset_name = Formula::parse(model.formula).offset;
		result.offset_value = offset;
	}

	result.emmean_link = Array<double>(K, 0.0);
	result.se_link     = Array<double>(K, 0.0);
	result.lower_link  = Array<double>(K, 0.0);
	result.upper_link  = Array<double>(K, 0.0);
	result.emmean      = Array<double>(K, 0.0);
	result.se          = Array<double>(K, 0.0);
	result.lower_ci    = Array<double>(K, 0.0);
	result.upper_ci    = Array<double>(K, 0.0);

	// Store link-scale covariance for pairwise_contrasts().
	result.cov_link = Array<double>(K, K, 0.0);
	for (intptr_t i = 0; i < K; i++) {
		for (intptr_t j = 0; j < K; j++) {
			result.cov_link(i, j) = V_eta(i, j);
		}
	}

	// Trends are always on the link scale (R's emtrends convention); means
	// of a non-identity link are back-transformed.
	bool is_identity = (model.link == "identity") || !trend.empty();

	// Get the family for inverse-link transformation.
	Family fam = Family::from_name(model.family);
	if (model.is_negbin()) {
		fam = Family::negbin(model.theta);
	}
	if (model.is_beta()) {
		fam = Family::beta(model.phi);
	}
	if (model.is_student()) {
		fam = Family::student(model.sigma, model.nu);
	}

	std::vector<double> lrow((size_t) p);
	for (intptr_t i = 0; i < K; i++)
	{
		const double crit = critical_value(dfs[i], alpha);
		result.emmean_link[i] = emm_link[i];
		result.se_link[i]     = se_link[i];
		result.lower_link[i]  = emm_link[i] - crit * se_link[i];
		result.upper_link[i]  = emm_link[i] + crit * se_link[i];
		LinearPosterior lp;
		if (result.is_bayesian)
		{
			// The credible interval of the coefficient table's posterior
			// (audit A7-F9), shifted by the offset for means.
			for (intptr_t j = 0; j < p; j++) lrow[(size_t) j] = L(i, j);
			const double shift = add_offset ? offset : 0.0;
			lp = posthoc_linear_posterior(model, lrow.data(), p, conf_level, is_identity ? nullptr : &shift);
			result.lower_link[i] = lp.lower + shift;
			result.upper_link[i] = lp.upper + shift;
			if (lp.approximate) result.posterior_note = posterior_approximation_note(model);
		}

		if (is_identity)
		{
			result.emmean[i]    = emm_link[i];
			result.se[i]        = se_link[i];
			result.lower_ci[i]  = result.lower_link[i];
			result.upper_ci[i]  = result.upper_link[i];
		}
		else
		{
			// Response scale via the delta method for SE,
			// and endpoint back-transformation for CI. Bayesian fits: the
			// posterior mean and SD of the response (audit 10).
			Eigen::VectorXd eta_vec(1);
			eta_vec[0] = emm_link[i];
			Eigen::VectorXd mu_vec = fam.linkinv(eta_vec);
			double mu = mu_vec[0];
			double dmu = fam.mu_eta(mu_vec)[0]; // dμ/dη evaluated at μ

			result.emmean[i] = result.is_bayesian ? lp.response_mean : mu;
			result.se[i]     = result.is_bayesian ? lp.response_sd : std::abs(dmu) * se_link[i];

			// Back-transform CI endpoints.
			eta_vec[0] = result.lower_link[i];
			result.lower_ci[i] = fam.linkinv(eta_vec)[0];
			eta_vec[0] = result.upper_link[i];
			result.upper_ci[i] = fam.linkinv(eta_vec)[0];
		}
	}

	return result;
}


// The checks of a trend variable: a numeric variable of the parametric
// part, or a covariate of a smooth term (audit A7-F7).
static void trend_check(const ReferenceGrid &grid, const String &var)
{
	intptr_t v = grid.layout.index_of(var);
	if (v >= 0 && !grid.layout.info(v).numeric) {
		throw error("Variable '%' is categorical; emtrends requires a numeric variable", var);
	}
	if (v < 0 && !grid.smooth_covariate(var)) {
		throw error("Variable '%' is not a predictor of the fixed part of the model", var);
	}
}

} // anonymous namespace


// =====================================================================
// The posterior of a linear function (audit A7-F9)
// =====================================================================

String posterior_approximation_note(const Model &model)
{
	if (model.posterior.is_mixture())
		return String("Some credible intervals and pd of this table use a normal approximation of the posterior (its mean "
		              "and covariance): they compare two levels of the grouping factor of a random smooth, whose "
		              "covariance is kept for the whole posterior only, not for each of its components.");
	return String("The credible intervals and pd of this table use a normal approximation of the posterior (its mean "
	              "and covariance): the posterior of the coefficients was not saved with this model (an analysis "
	              "saved by an earlier version), so they can differ slightly from the coefficient table. Refit the "
	              "model to compute them from the same posterior as the coefficient table.");
}


PosteriorDistribution posterior_distribution(const Model &model, const double *l, intptr_t len)
{
	PosteriorDistribution r;
	const intptr_t nv = std::min<intptr_t>(len, std::min<intptr_t>(model.beta.size(), model.vcov.nrow()));
	if (nv < len)
	{
		for (intptr_t j = nv; j < len; j++)
			if (l[j] != 0.0) return r;
	}
	const intptr_t ld = model.vcov.nrow();
	const double *V = model.vcov.data();
	double mean = 0.0, var = 0.0;
	for (intptr_t j = 0; j < nv; j++) mean += l[j] * model.beta[j];
	for (intptr_t a = 0; a < nv; a++)
	{
		if (l[a] == 0.0) continue;
		for (intptr_t b = 0; b < nv; b++) var += l[a] * V[a + b * ld] * l[b];
	}
	r.mean = mean;
	r.var = var;
	r.sd = (var > 0) ? std::sqrt(var) : 0.0;

	const auto &pf = model.posterior;
	r.mixture = pf.is_mixture() || pf.has_reference();
	for (intptr_t j = pf.dim; r.mixture && j < len; j++)
		if (l[j] != 0.0) r.mixture = false;
	// The variances of the components; not available for a function of two
	// levels of the grouping factor of a random smooth, whose covariance the
	// components do not keep (vcov does).
	std::vector<double> vk;
	if (r.mixture) r.mixture = pf.cov.components() == pf.ncomp && pf.cov.quadratic_forms(l, len, vk);
	if (!r.mixture)
	{
		// N(l'β, l'Vl): the table of a Gaussian posterior, or the fallback.
		r.approximate = (pf.kind != "gaussian");
		return r;
	}

	// The components N(l'm_k, l'S_k l) and the moments of the mixture, in the
	// order of the fit's own sums.
	const intptr_t K = pf.ncomp, d = pf.dim, dl = std::min(len, d);
	r.weight = pf.weight;
	r.comp_mean.resize((size_t) K);
	r.comp_sd.resize((size_t) K);
	for (intptr_t k = 0; k < K; k++)
	{
		const double *m = pf.mean.data() + k * d;
		double a = 0.0;
		for (intptr_t j = 0; j < dl; j++) a += l[j] * m[j];
		r.comp_mean[(size_t) k] = a;
		r.comp_sd[(size_t) k] = std::sqrt(std::max(vk[(size_t) k], 1e-300));
		r.mix_mean += pf.weight[(size_t) k] * a;
	}
	if (pf.rescaled)
	{
		double mix_var = 0.0;
		for (intptr_t k = 0; k < K; k++)
		{
			const double diff = r.comp_mean[(size_t) k] - r.mix_mean;
			mix_var += pf.weight[(size_t) k] * (vk[(size_t) k] + diff * diff);
		}
		r.rescaled = true;
		if (mix_var > 0 && var > 0) r.stretch = std::sqrt(var / mix_var);
	}
	if (var > 0 && pf.draws.consistent(d) && model.se.size() >= dl) r.set_shape(pf.draws, model.se.data(), l, dl);
	return r;
}

// The draws of l'β, sorted, with their distribution functions under the two
// sets of weights; that of a set of weights takes at a draw the weight below
// it plus half its own, and is linear between draws.
void PosteriorDistribution::set_shape(const ShapeDraws &draws, const double *se, const double *l, intptr_t len)
{
	const intptr_t n = draws.count;
	std::vector<double> x((size_t) n, 0.0);
	for (intptr_t j = 0; j < len; j++)
	{
		if (l[j] == 0.0) continue;
		const double a = l[j] * se[j];
		const float *z = draws.z.data() + j * n;
		for (intptr_t t = 0; t < n; t++) x[(size_t) t] += a * (double) z[t];
	}
	std::vector<std::pair<double, intptr_t>> order((size_t) n);
	for (intptr_t t = 0; t < n; t++) order[(size_t) t] = {x[(size_t) t], t};
	std::sort(order.begin(), order.end());

	Shape s[2];
	std::vector<double> sorted((size_t) n);
	for (intptr_t i = 0; i < n; i++) sorted[(size_t) i] = order[(size_t) i].first;
	for (int a = 0; a < 2; a++)
	{
		const std::vector<float> &w = a == 0 ? draws.weight : draws.base_weight;
		double total = 0.0, m = 0.0, v = 0.0;
		for (intptr_t t = 0; t < n; t++)
		{
			total += w[(size_t) t];
			m += w[(size_t) t] * x[(size_t) t];
		}
		m /= total;
		for (intptr_t t = 0; t < n; t++) v += w[(size_t) t] * (x[(size_t) t] - m) * (x[(size_t) t] - m);
		s[a].mean = m;
		s[a].sd = std::sqrt(v / total);
		if (!rescaled)
		{
			// The same origin and unit for both: the draws move the quantiles as
			// well as shape them (x is a deviation from l'β).
			s[a].mean = 0.0;
			s[a].sd = sd;
		}
		if (!(s[a].sd > 0) || !std::isfinite(s[a].sd)) return;
		s[a].cum.resize((size_t) n);
		s[a].weight.resize((size_t) n);
		double below = 0.0;
		for (intptr_t i = 0; i < n; i++)
		{
			const double wi = w[(size_t) order[(size_t) i].second] / total;
			s[a].weight[(size_t) i] = wi;
			s[a].cum[(size_t) i] = below + 0.5 * wi;
			below += wi;
		}
	}
	draw = std::move(sorted);
	posterior_shape = std::move(s[0]);
	mixture_shape = std::move(s[1]);
}

// The quantile and the CDF of the draws under one set of weights, in SDs
// from the mean that they have under it.
double PosteriorDistribution::shape_quantile(const Shape &s, double q) const
{
	const auto it = std::lower_bound(s.cum.begin(), s.cum.end(), q);
	double x;
	if (it == s.cum.begin()) x = draw.front();
	else if (it == s.cum.end()) x = draw.back();
	else
	{
		const size_t i = (size_t) (it - s.cum.begin());
		x = draw[i - 1] + (draw[i] - draw[i - 1]) * (q - s.cum[i - 1]) / (s.cum[i] - s.cum[i - 1]);
	}
	return (x - s.mean) / s.sd;
}

double PosteriorDistribution::shape_cdf(const Shape &s, double z) const
{
	const double x = s.mean + s.sd * z;
	const auto it = std::lower_bound(draw.begin(), draw.end(), x);
	if (it == draw.begin()) return x < draw.front() ? 0.0 : s.cum.front();
	if (it == draw.end()) return 1.0;
	const size_t i = (size_t) (it - draw.begin());
	return s.cum[i - 1] + (s.cum[i] - s.cum[i - 1]) * (x - draw[i - 1]) / (draw[i] - draw[i - 1]);
}

// The density of the draws under the two sets of weights, the first minus
// the second, in SDs from their means, smoothed by a normal kernel.
double PosteriorDistribution::shape_density_difference(double z) const
{
	static const double inv_sqrt_2pi = 1.0 / std::sqrt(2.0 * M_PI);
	// Silverman's rule for a normal distribution. The two estimates have the
	// same bandwidth, so that most of its bias cancels in the difference.
	const double h = 1.06 * std::pow((double) draw.size(), -0.2);
	double f[2] = {0.0, 0.0};
	const Shape *shapes[2] = {&posterior_shape, &mixture_shape};
	for (int a = 0; a < 2; a++)
	{
		const Shape &s = *shapes[a];
		const auto first = std::lower_bound(draw.begin(), draw.end(), s.mean + s.sd * (z - 6.0 * h));
		const auto last = std::upper_bound(first, draw.end(), s.mean + s.sd * (z + 6.0 * h));
		for (auto it = first; it != last; ++it)
		{
			const double u = (z - (*it - s.mean) / s.sd) / h;
			f[a] += s.weight[(size_t) (it - draw.begin())] * std::exp(-0.5 * u * u);
		}
		f[a] *= inv_sqrt_2pi / h;
	}
	return f[0] - f[1];
}

// x on the scale of the components (the table's move and rescaling undone).
double PosteriorDistribution::on_mixture(double x) const
{
	return rescaled ? mix_mean + (x - mean) / stretch : x;
}

double PosteriorDistribution::mixture_cdf(double x) const
{
	static const boost::math::normal_distribution<double> normal;
	const double xm = on_mixture(x);
	double c = 0.0;
	for (size_t k = 0; k < weight.size(); k++)
		c += weight[k] * boost::math::cdf(normal, (xm - comp_mean[k]) / comp_sd[k]);
	return c;
}

double PosteriorDistribution::mixture_quantile(double q) const
{
	const double sd_b = std::sqrt(std::max(var, 1e-300));
	double lo = mean - 10.0 * sd_b, hi = mean + 10.0 * sd_b;
	for (int it = 0; it < 60; it++)
	{
		const double mid = 0.5 * (lo + hi);
		if (mixture_cdf(mid) < q) lo = mid;
		else hi = mid;
	}
	return 0.5 * (lo + hi);
}

double PosteriorDistribution::cdf(double x) const
{
	static const boost::math::normal_distribution<double> normal;
	if (!mixture) return sd > 0 ? boost::math::cdf(normal, (x - mean) / sd) : (x < mean ? 0.0 : 1.0);
	const double c = mixture_cdf(x);
	if (draw.empty()) return c;
	const double z = (x - mean) / sd;
	return std::clamp(c + shape_cdf(posterior_shape, z) - shape_cdf(mixture_shape, z), 0.0, 1.0);
}

double PosteriorDistribution::density(double x) const
{
	static const double inv_sqrt_2pi = 1.0 / std::sqrt(2.0 * M_PI);
	if (!mixture)
	{
		const double z = (x - mean) / sd;
		return inv_sqrt_2pi / sd * std::exp(-0.5 * z * z);
	}
	const double xm = on_mixture(x);
	double f = 0.0;
	for (size_t k = 0; k < weight.size(); k++)
	{
		const double z = (xm - comp_mean[k]) / comp_sd[k];
		f += weight[k] * inv_sqrt_2pi / comp_sd[k] * std::exp(-0.5 * z * z);
	}
	if (rescaled) f /= stretch;
	if (!draw.empty()) f = std::max(f + shape_density_difference((x - mean) / sd) / sd, 0.0);
	return f;
}

double PosteriorDistribution::quantile(double q) const
{
	if (!mixture)
	{
		static const boost::math::normal_distribution<double> normal;
		return mean + sd * boost::math::quantile(normal, q);
	}
	const double x = mixture_quantile(q);
	return draw.empty() ? x : x + sd * (shape_quantile(posterior_shape, q) - shape_quantile(mixture_shape, q));
}

std::vector<double> PosteriorDistribution::quantiles(const std::vector<double> &probs) const
{
	std::vector<double> out;
	for (double q : probs) out.push_back(quantile(q));
	if (!draw.empty() && !std::is_sorted(out.begin(), out.end()))
	{
		out.clear();
		for (double q : probs) out.push_back(mean + sd * shape_quantile(posterior_shape, q));
	}
	return out;
}

double PosteriorDistribution::probability_of_direction() const
{
	const double p_positive = 1.0 - cdf(0.0);
	// max(P(> 0), P(< 0)), as the manual defines pd: not the side of the
	// mean, which a skewed posterior can put opposite to most of its mass.
	return std::clamp(std::max(p_positive, 1.0 - p_positive), 0.0, 1.0);
}

std::pair<double, double> normal_response_moments(const String &link, double mean, double sd)
{
	if (std::isnan(mean) || std::isnan(sd)) return {std::nan(""), std::nan("")};
	if (link == "log")
	{
		const double m = std::exp(mean + 0.5 * sd * sd);
		return {m, m * std::sqrt(std::expm1(sd * sd))};
	}
	if (link != "logit") return {mean, sd};

	auto inverse = [](double eta) { return 1.0 / (1.0 + std::exp(-eta)); };
	if (!(sd > 0)) return {inverse(mean), 0.0};
	// The trapezoidal rule over ± 8.5 SDs. Its error decreases as exp(-2π²/(h·sd)), since the poles of the inverse logit
	// are at a distance of π from the real axis: with these steps, it is below 1e-11.
	const double h = std::min(0.25, 0.75 / sd);
	const int n = (int) std::min(std::ceil(8.5 / h), 20000.0);
	double w0 = 0.0, w1 = 0.0, w2 = 0.0;
	for (int i = -n; i <= n; i++)
	{
		const double z = i * h, w = std::exp(-0.5 * z * z), mu = inverse(mean + sd * z);
		w0 += w;
		w1 += w * mu;
		w2 += w * mu * mu;
	}
	const double m = w1 / w0;
	return {m, std::sqrt(std::max(w2 / w0 - m * m, 0.0))};
}

std::pair<double, double> PosteriorDistribution::response_moments(const String &link, double shift) const
{
	if (!mixture || link == "identity") return normal_response_moments(link, mean + shift, sd);

	// The weighted values: draws, or the means of the components with the variances within them.
	double total = 0.0, m = 0.0, v = 0.0;
	std::vector<double> w, mu;
	if (!draw.empty())
	{
		w = posterior_shape.weight;
		mu.reserve(draw.size());
		for (double x : draw)
		{
			const double eta = mean + shift + sd * (x - posterior_shape.mean) / posterior_shape.sd;
			mu.push_back(link == "log" ? std::exp(eta) : 1.0 / (1.0 + std::exp(-eta)));
		}
	}
	else
	{
		w = weight;
		for (size_t k = 0; k < weight.size(); k++)
		{
			// The component on the scale of the table, as in on_mixture().
			const double a = rescaled ? mean + stretch * (comp_mean[k] - mix_mean) : comp_mean[k];
			const auto c = normal_response_moments(link, a + shift, rescaled ? stretch * comp_sd[k] : comp_sd[k]);
			mu.push_back(c.first);
			v += weight[k] * c.second * c.second;
		}
	}
	for (size_t k = 0; k < w.size(); k++)
	{
		total += w[k];
		m += w[k] * mu[k];
	}
	m /= total;
	for (size_t k = 0; k < w.size(); k++) v += w[k] * (mu[k] - m) * (mu[k] - m);
	return {m, std::sqrt(v / total)};
}

CoefficientInterval smooth_coef_summary(const Model &model, intptr_t j)
{
	const intptr_t p = model.beta.size();
	std::vector<double> l((size_t) p, 0.0);
	l[(size_t) j] = 1.0;
	const auto q = posterior_distribution(model, l.data(), p).quantiles({0.025, 0.5, 0.975});
	return {q[1], q[0], q[2]};
}


LinearPosterior posthoc_linear_posterior(const Model &model, const double *l, intptr_t len, double conf_level,
                                         const double *shift)
{
	LinearPosterior r;
	const PosteriorDistribution dist = posterior_distribution(model, l, len);
	if (std::isnan(dist.mean)) return r;
	r.mean = dist.mean;
	r.sd = dist.sd;
	r.mixture = dist.mixture;
	r.approximate = dist.approximate;
	if (shift) std::tie(r.response_mean, r.response_sd) = dist.response_moments(model.link, *shift);

	// The 95 % interval of the coefficient table uses these constants.
	const bool c95 = (conf_level == 0.95);
	const double q_lo = c95 ? 0.025 : 0.5 * (1.0 - conf_level);
	const double q_hi = c95 ? 0.975 : 1.0 - 0.5 * (1.0 - conf_level);
	if (!dist.mixture)
	{
		boost::math::normal_distribution<double> normal;
		const double z = boost::math::quantile(normal, q_hi);
		r.lower = r.mean - z * r.sd;
		r.upper = r.mean + z * r.sd;
		r.pd = (r.sd > 0) ? boost::math::cdf(normal, std::abs(r.mean) / r.sd) : 1.0;
		return r;
	}
	const auto q = dist.quantiles({q_lo, q_hi});
	r.lower = q[0];
	r.upper = q[1];
	r.pd = dist.probability_of_direction();
	return r;
}


PosteriorDensity coefficient_posterior_density(const Model &model, intptr_t j)
{
	PosteriorDensity out;
	if (j < 0 || j >= model.nfixed || !model.is_bayesian()) return out;
	std::vector<double> l((size_t) model.nfixed, 0.0);
	l[(size_t) j] = 1.0;
	const PosteriorDistribution dist = posterior_distribution(model, l.data(), model.nfixed);
	if (!std::isfinite(dist.mean) || !(dist.sd > 0)) return out;
	out.approximate = dist.approximate;

	// Four SDs on each side, and as far as the distribution holds more than
	// 1/10,000 beyond (skewed or heavy-tailed posteriors).
	const double lo = std::min(dist.mean - 4.0 * dist.sd, dist.quantile(0.0001));
	const double hi = std::max(dist.mean + 4.0 * dist.sd, dist.quantile(0.9999));

	// Five points per SD of the narrowest component that counts.
	double narrowest = dist.sd;
	for (size_t k = 0; k < dist.weight.size(); k++)
		if (dist.weight[k] > 1e-3) narrowest = std::min(narrowest, dist.comp_sd[k] * dist.stretch);
	const int n = (int) std::clamp(5.0 * (hi - lo) / narrowest, 200.0, 2000.0);
	out.x.resize((size_t) n);
	out.y.resize((size_t) n);
	for (int i = 0; i < n; i++)
	{
		out.x[(size_t) i] = lo + (hi - lo) * (double) i / (double) (n - 1);
		out.y[(size_t) i] = dist.density(out.x[(size_t) i]);
	}
	return out;
}


// =====================================================================
// Shared entry points
// =====================================================================

String canonical_adjustment(const String &adjustment)
{
	std::string adj(adjustment.data(), adjustment.size());
	for (auto &c : adj) c = (char) std::tolower((unsigned char) c);
	if (adj != "none" && adj != "bonferroni" && adj != "holm") {
		throw error("Unsupported p-value adjustment method: '%'. Use \"none\", \"bonferroni\", or \"holm\"",
		            adjustment);
	}
	return String(adj);
}


String posthoc_fit_warning(const Model &model)
{
	bool nan_se = false;
	const intptr_t p = std::min<intptr_t>(model.nfixed, model.se.size());
	for (intptr_t j = 0; j < p; j++)
		if (std::isnan(model.se[j])) nan_se = true;
	if (model.well_identified && model.converged && !nan_se) return String();

	String w = model.fit_warning;
	if (w.empty())
	{
		if (!model.converged) w = String("the fit did not converge.");
		else if (nan_se) w = String("some standard errors of the fit could not be computed.");
		else w = String("the model is not well identified by the data.");
	}
	String out("Warning (from the fit, it applies to these results): ");
	out.append(w);
	return out;
}


// =====================================================================
// emmeans()
// =====================================================================

EMMResult emmeans(const Model &model, const String &factor, double conf_level)
{
	check_model(model, "marginal means");
	ReferenceGrid grid(model);
	intptr_t target = factor_index(grid.layout, factor, "EMMs require");
	auto L = grid.rows(target, -1, 0, String());
	return compute_emm_from_L(model, factor, grid.layout.info(target), L, conf_level, String(),
	                          offset_reference_value(model));
}


// =====================================================================
// joint_tests()
// =====================================================================

// The df of the denominator of an F test from the Satterthwaite df of its
// orthogonal contrasts: get_Fstat_ddf of lmerTest (see emmeans.hpp).
static double combined_df(const std::vector<double> &nu)
{
	bool all_inf = true, same = true;
	for (double v : nu)
	{
		if (std::isnan(v)) return std::numeric_limits<double>::quiet_NaN();
		if (std::isfinite(v)) all_inf = false;
	}
	if (all_inf) return std::numeric_limits<double>::infinity();
	if (nu.size() == 1) return nu[0];
	for (size_t i = 1; i < nu.size(); i++)
		if (!(std::abs(nu[i] - nu[i - 1]) < 1e-8)) same = false;
	if (same) return std::accumulate(nu.begin(), nu.end(), 0.0) / double(nu.size());
	double E = 0.0;
	for (double v : nu)
	{
		if (v <= 2.0) return 2.0;
		E += std::isfinite(v) ? v / (v - 2.0) : 1.0;
	}
	const double q = double(nu.size());
	return (E > q) ? 2.0 * E / (E - q) : std::numeric_limits<double>::infinity();
}


std::vector<TermContrasts> term_contrasts(const Model &model)
{
	ReferenceGrid grid(model);
	grid.require_covariates(-1);
	auto &layout = grid.layout;
	const intptr_t P = grid.P;

	// The terms to test: every subset of the variables of a term of the
	// model, main effects first.
	std::vector<std::vector<intptr_t>> subsets;
	for (auto vars : layout.term_variables())
	{
		std::sort(vars.begin(), vars.end());
		vars.erase(std::unique(vars.begin(), vars.end()), vars.end());
		const size_t k = vars.size();
		if (k == 0 || k > 16) continue;
		for (size_t mask = 1; mask < (size_t(1) << k); mask++)
		{
			std::vector<intptr_t> sub;
			for (size_t i = 0; i < k; i++)
				if (mask & (size_t(1) << i)) sub.push_back(vars[i]);
			if (std::find(subsets.begin(), subsets.end(), sub) == subsets.end()) subsets.push_back(std::move(sub));
		}
	}
	std::sort(subsets.begin(), subsets.end(), [](const std::vector<intptr_t> &a, const std::vector<intptr_t> &b) {
		return (a.size() != b.size()) ? a.size() < b.size() : a < b;
	});

	std::vector<TermContrasts> out;
	std::vector<double> row((size_t) P, 0.0);
	for (auto &sub : subsets)
	{
		// The points of each variable of the term: the levels of a factor, −1
		// and 1 for a covariate. The row of the grid is linear in each
		// covariate, so that the contrast between two points a given distance
		// apart does not depend on their position, and F does not depend on
		// the distance. Points around the mean lost digits when the mean is
		// large (external audit of 2026-12-26, finding 12).
		const size_t k = sub.size();
		std::vector<intptr_t> npoints(k);
		intptr_t ngrid = 1, ncontrasts = 1;
		for (size_t i = 0; i < k; i++)
		{
			auto &vi = layout.info(sub[i]);
			npoints[i] = vi.numeric ? 2 : vi.levels.size();
			ngrid *= npoints[i];
			ncontrasts *= npoints[i] - 1;
		}
		if (ncontrasts <= 0) continue;   // a factor with a single level

		// The rows of the grid at every combination of the points, the first
		// variable varying slowest.
		Eigen::MatrixXd G(ngrid, P);
		std::vector<intptr_t> at(k, 0);
		for (intptr_t g = 0; g < ngrid; g++)
		{
			auto values = grid.centre;
			for (size_t i = 0; i < k; i++)
			{
				auto &val = values[(size_t) sub[i]];
				if (layout.info(sub[i]).numeric)
					val.x = (at[i] == 0) ? -1.0 : 1.0;
				else
				{
					std::fill(val.w.begin(), val.w.end(), 0.0);
					val.w[(size_t) at[i]] = 1.0;
				}
			}
			layout.row(values, row.data(), -1);
			if (P > grid.p) grid.smooth_row(values, String(), row.data());
			for (intptr_t j = 0; j < P; j++) G(g, j) = row[(size_t) j];
			for (size_t i = k; i-- > 0;)
			{
				if (++at[i] < npoints[i]) break;
				at[i] = 0;
			}
		}

		// The contrasts: for each variable an orthonormal basis of the
		// contrasts between its points (normalized Helmert contrasts), and
		// their products across the variables of the term. The F ratio does
		// not depend on the basis; Satterthwaite's df of a term with several
		// contrasts do, and an orthonormal basis of the contrasts between the
		// marginal means gives df that depend neither on the choice of the
		// basis nor on the coding of the factors.
		std::vector<Eigen::MatrixXd> H(k);
		for (size_t i = 0; i < k; i++)
		{
			const intptr_t n = npoints[i];
			H[i] = Eigen::MatrixXd::Zero(n - 1, n);
			for (intptr_t j = 0; j < n - 1; j++)
			{
				const double norm = std::sqrt(double((j + 1) * (j + 2)));
				for (intptr_t c = 0; c <= j; c++) H[i](j, c) = -1.0 / norm;
				H[i](j, j + 1) = double(j + 1) / norm;
			}
		}
		Eigen::MatrixXd L = Eigen::MatrixXd::Zero(ncontrasts, P);
		std::vector<intptr_t> c(k, 0);
		for (intptr_t r = 0; r < ncontrasts; r++)
		{
			std::fill(at.begin(), at.end(), 0);
			for (intptr_t g = 0; g < ngrid; g++)
			{
				double w = 1.0;
				for (size_t i = 0; i < k; i++) w *= H[i](c[i], at[i]);
				if (w != 0.0) L.row(r) += w * G.row(g);
				for (size_t i = k; i-- > 0;)
				{
					if (++at[i] < npoints[i]) break;
					at[i] = 0;
				}
			}
			for (size_t i = k; i-- > 0;)
			{
				if (++c[i] < npoints[i] - 1) break;
				c[i] = 0;
			}
		}

		// The coefficients that do not depend on the term have contrasts that
		// are zero up to rounding, relative to their own values in the grid: a
		// covariate in a small unit has large values in the grid, and says
		// nothing about the others.
		bool empty = true;
		for (intptr_t j = 0; j < P; j++)
		{
			if (L.col(j).cwiseAbs().maxCoeff() > 1e-10 * G.col(j).cwiseAbs().maxCoeff()) empty = false;
			else L.col(j).setZero();
		}
		if (empty) continue;   // the model does not contain the term

		String name;
		for (size_t i = 0; i < k; i++)
		{
			if (i > 0) name.append(":");
			name.append(layout.info(sub[i]).name);
		}
		out.push_back({ std::move(name), sub, std::move(L) });
	}
	return out;
}


JointTestsResult joint_tests(const Model &model)
{
	if (model.is_bayesian()) {
		throw error("Joint tests of terms are computed for frequentist fits only. For a Bayesian fit, compare the "
		            "model with the model that leaves the term out");
	}
	if (!model.has_vcov()) {
		throw error("The model has no variance-covariance matrix (required for joint tests)");
	}
	if (!model.has_variable_info()) {
		throw error("The model has no predictor in its parametric part: there is no term to test");
	}
	const std::vector<TermContrasts> contrasts = term_contrasts(model);
	const intptr_t P = model.has_smooth_terms() ? model.beta.size() : model.nfixed;

	Eigen::Map<const ColVector<double>> beta(model.beta.data(), P);
	Eigen::Map<const Matrix<double>> V_full(model.vcov.data(), model.vcov.nrow(), model.vcov.ncol());
	auto V = V_full.topLeftCorner(P, P);

	JointTestsResult result;
	result.chi_square = true;
	for (auto &term : contrasts)
	{
		const Eigen::MatrixXd &L = term.L;

		// The independent contrasts: the eigenvectors of L V Lᵀ whose
		// eigenvalue is not zero (contestMD of lmerTest).
		Eigen::MatrixXd C = L * V * L.transpose();
		C = (0.5 * (C + C.transpose())).eval();
		Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> es(C);
		if (es.info() != Eigen::Success) continue;
		const Eigen::VectorXd &d = es.eigenvalues();
		const double dmax = d.size() > 0 ? d[d.size() - 1] : 0.0;
		if (!(dmax > 0) || !std::isfinite(dmax)) continue;
		const double tol = std::sqrt(std::numeric_limits<double>::epsilon()) * dmax;
		double sum_t2 = 0.0;
		std::vector<double> nu;
		for (intptr_t m = d.size() - 1; m >= 0; m--)
		{
			if (!(d[m] > tol)) break;
			Eigen::RowVectorXd l = es.eigenvectors().col(m).transpose() * L;
			const double est = l * beta;
			sum_t2 += est * est / d[m];
			nu.push_back(linear_function_df(model, l));
		}
		const double q = double(nu.size());
		if (nu.empty()) continue;

		const double F = sum_t2 / q;
		const double df2 = combined_df(nu);
		double pval = std::numeric_limits<double>::quiet_NaN();
		if (std::isfinite(F) && !std::isnan(df2) && df2 > 0)
		{
			if (std::isfinite(df2))
				pval = boost::math::cdf(boost::math::complement(boost::math::fisher_f_distribution<double>(q, df2), F));
			else
				pval = boost::math::cdf(boost::math::complement(boost::math::chi_squared_distribution<double>(q), F * q));
		}
		if (!std::isinf(df2)) result.chi_square = false;

		result.term.append(term.name);
		result.order.append((intptr_t) term.vars.size());
		result.df1.append(q);
		result.df2.append(df2);
		result.stat.append(F);
		result.p_value.append(pval);
	}
	if (result.term.empty()) result.chi_square = false;
	return result;
}


bool joint_tests_informative(const JointTestsResult &tests)
{
	for (intptr_t i = 0; i < tests.term.size(); i++)
		if (tests.df1[i] > 1 || tests.order[i] > 1) return true;
	return false;
}


JointTestsResult summary_joint_tests(const Model &model)
{
	if (model.is_bayesian() || !model.has_vcov() || !model.has_variable_info()) return JointTestsResult();
	try
	{
		auto tests = joint_tests(model);
		if (joint_tests_informative(tests)) return tests;
	}
	catch (std::exception &) { }
	return JointTestsResult();
}


// =====================================================================
// emmeans_by() and emtrends_by()
// =====================================================================

static ByEMMResult grid_by(const Model &model, const String &factor, const String &var, const String &by_factor,
                           const String &adjustment, double conf_level)
{
	const bool trend = !var.empty();
	check_model(model, trend ? "trends" : "marginal means");
	ReferenceGrid grid(model);
	intptr_t target = factor_index(grid.layout, factor, trend ? "emtrends requires" : "EMMs require");
	intptr_t by = grid.layout.index_of(by_factor);
	if (by < 0) {
		throw error("Variable '%' is not a predictor of the fixed part of the model", by_factor);
	}
	if (grid.layout.info(by).numeric) {
		throw error("By-variable '%' is numeric; it must be categorical", by_factor);
	}
	if (grid.layout.info(by).levels.size() < 2) {
		throw error("By-variable '%' has fewer than 2 levels", by_factor);
	}
	if (by == target) {
		throw error("Factor and by-factor must be different variables");
	}
	if (trend) trend_check(grid, var);
	String adj = canonical_adjustment(adjustment);
	const double offset = trend ? std::numeric_limits<double>::quiet_NaN() : offset_reference_value(model);

	auto &by_info = grid.layout.info(by);
	const intptr_t B = by_info.levels.size();

	ByEMMResult result;
	result.factor = factor;
	result.by_factor = by_factor;
	result.trend = var;
	result.by_levels = by_info.levels;
	result.emms = Array<EMMResult>(B, EMMResult());
	result.contrasts = Array<ContrastResult>(B, ContrastResult());

	for (intptr_t b = 0; b < B; b++)
	{
		// The rows with the by-factor fixed to this level; the contrasts,
		// and their adjustment, within it.
		auto L = grid.rows(target, by, b, var);
		auto emm = compute_emm_from_L(model, factor, grid.layout.info(target), L, conf_level, var, offset);
		auto con = pairwise_contrasts(emm, model, adj);

		result.emms[b] = std::move(emm);
		result.contrasts[b] = std::move(con);
	}

	return result;
}


ByEMMResult emmeans_by(const Model &model, const String &factor, const String &by_factor,
                       const String &adjustment, double conf_level)
{
	return grid_by(model, factor, String(), by_factor, adjustment, conf_level);
}


ByEMMResult emtrends_by(const Model &model, const String &factor, const String &var, const String &by_factor,
                        const String &adjustment, double conf_level)
{
	if (var.empty()) throw error("emtrends_by() needs a numeric variable");
	return grid_by(model, factor, var, by_factor, adjustment, conf_level);
}


// =====================================================================
// pairwise_contrasts()
// =====================================================================

ContrastResult pairwise_contrasts(const EMMResult &emm, const Model &model,
                                  const String &adjustment)
{
	intptr_t K = emm.levels.size();
	intptr_t npairs = K * (K - 1) / 2;

	if (npairs == 0) {
		throw error("Need at least 2 levels for pairwise contrasts");
	}

	// Validate the adjustment method (any case: "Holm" is "holm").
	String canon = canonical_adjustment(adjustment);
	std::string adj(canon.data(), canon.size());

	// Recover the link-scale covariance matrix.
	Eigen::Map<const Matrix<double>> V_eta(emm.cov_link.data(), K, K);

	bool bayesian = emm.is_bayesian;

	// The linear functions of the EMMs, for the df of each contrast.
	// (K × nfixed, or K × every coefficient for a model with smooth terms.)
	const bool have_L = emm.L.ndim() == 2 && emm.L.nrow() == K
	                    && (emm.L.ncol() == model.nfixed || emm.L.ncol() == model.beta.size());
	Eigen::MatrixXd Lm;
	if (have_L)
	{
		Lm.resize(K, emm.L.ncol());
		for (intptr_t i = 0; i < K; i++)
			for (intptr_t j = 0; j < emm.L.ncol(); j++) Lm(i, j) = emm.L(i, j);
	}
	auto contrast_df = [&](intptr_t i, intptr_t j) -> double {
		// Bayesian contrasts always use the Gaussian posterior (infinite df).
		if (bayesian) return std::numeric_limits<double>::infinity();
		if (have_L) return linear_function_df(model, Lm.row(i) - Lm.row(j));
		return emm.df;
	};
	// Two levels with the same linear function: the contrast is 0 by
	// construction (audit A7-F13: it was printed with p = 1 or pd 0.5 from
	// 0/0).
	auto same_function = [&](intptr_t i, intptr_t j) -> bool {
		return have_L && (Lm.row(i) - Lm.row(j)).cwiseAbs().maxCoeff() == 0.0;
	};

	ContrastResult result;
	result.adjustment = bayesian ? String("none") : canon;
	result.dfs = Array<double>(npairs, 0.0);
	result.is_bayesian = bayesian;
	result.identical.assign((size_t) npairs, false);

	result.label    = Array<String>(npairs, String());
	if (bayesian)
	{
		result.lower = Array<double>(npairs, nan_init());
		result.upper = Array<double>(npairs, nan_init());
	}
	result.estimate = Array<double>(npairs, 0.0);
	result.se       = Array<double>(npairs, 0.0);
	result.stat     = Array<double>(npairs, 0.0);
	result.p_value  = Array<double>(npairs, 0.0);

	boost::math::normal_distribution<double> ndist;
	const double nan = std::numeric_limits<double>::quiet_NaN();
	intptr_t nidentical = 0;

	// Compute all pairwise contrasts: δ_ij = EMM_i − EMM_j (link scale).
	intptr_t idx = 0;
	for (intptr_t i = 0; i < K; i++)
	{
		for (intptr_t j = i + 1; j < K; j++)
		{
			// Label: "level_i - level_j"
			String lbl;
			lbl.append(emm.levels[i]);
			lbl.append(" - ");
			lbl.append(emm.levels[j]);
			result.label[idx] = std::move(lbl);

			// Contrast estimate.
			double delta = emm.emmean_link[i] - emm.emmean_link[j];
			result.estimate[idx] = delta;

			// SE: sqrt(V(i,i) + V(j,j) - 2 V(i,j))
			double var_delta = V_eta(i, i) + V_eta(j, j) - 2.0 * V_eta(i, j);
			double se = std::sqrt(std::max(var_delta, 0.0));
			result.se[idx] = se;

			if (same_function(i, j))
			{
				result.identical[(size_t) idx] = true;
				result.estimate[idx] = 0.0;
				result.se[idx] = 0.0;
				result.stat[idx] = nan;
				result.dfs[idx] = contrast_df(i, j);
				result.p_value[idx] = nan;
				if (bayesian)
				{
					result.lower[idx] = 0.0;
					result.upper[idx] = 0.0;
				}
				nidentical++;
				idx++;
				continue;
			}

			// Test statistic (posterior z-score for Bayesian, t or z for frequentist).
			double stat = (se > 0) ? delta / se : 0.0;
			result.stat[idx] = stat;
			result.dfs[idx] = contrast_df(i, j);

			if (bayesian)
			{
				// Probability of direction, the posterior probability that the
				// contrast has the sign of its estimate (0.5 to 1), and the
				// credible interval, from the posterior the coefficient table
				// summarises (audit A7-F9): for the contrast of a level with the
				// reference level, those of its coefficient.
				if (have_L)
				{
					std::vector<double> l((size_t) Lm.cols());
					for (intptr_t c = 0; c < Lm.cols(); c++) l[(size_t) c] = Lm(i, c) - Lm(j, c);
					auto lp = posthoc_linear_posterior(model, l.data(), Lm.cols(), emm.conf_level);
					result.p_value[idx] = lp.pd;
					result.lower[idx] = lp.lower;
					result.upper[idx] = lp.upper;
					if (lp.approximate) result.posterior_note = posterior_approximation_note(model);
				}
				else
				{
					// No linear functions (cannot happen for results of this
					// file): the normal approximation.
					const double z = boost::math::quantile(ndist, 1.0 - 0.5 * (1.0 - emm.conf_level));
					result.p_value[idx] = boost::math::cdf(ndist, std::abs(stat));
					result.lower[idx] = delta - z * se;
					result.upper[idx] = delta + z * se;
					result.posterior_note = posterior_approximation_note(model);
				}
			}
			else
			{
				// Raw p-value (two-sided); NaN for a df that could not be
				// computed.
				const double df = result.dfs[idx];
				double p_raw;
				if (std::isnan(df) || df <= 0) {
					p_raw = nan;
				}
				else if (std::isfinite(df)) {
					boost::math::students_t_distribution<double> tdist(df);
					p_raw = 2.0 * boost::math::cdf(boost::math::complement(tdist, std::abs(stat)));
				}
				else {
					p_raw = two_sided_p(stat, std::numeric_limits<double>::infinity());
				}
				result.p_value[idx] = p_raw;
			}

			idx++;
		}
	}

	result.df = summary_df(result.dfs);
	if (bayesian && emm.posterior_note.size() > 0) result.posterior_note = emm.posterior_note;
	if (nidentical > 0)
	{
		if (!emm.trend.empty())
		{
			result.note = String::format(
				"%s: the slope of '%s' is the same at these levels of '%s' by construction (the model has no "
				"interaction of '%s' with '%s'), so the contrast is 0 and has no test.",
				nidentical == npairs ? "Every contrast" : "Some contrasts", emm.trend.data(), emm.factor.data(),
				emm.factor.data(), emm.trend.data());
		}
		else
		{
			result.note = String::format(
				"%s: the two levels have the same linear function of the coefficients, so the contrast is 0 by "
				"construction and has no test.", nidentical == npairs ? "Every contrast" : "Some contrasts");
		}
	}

	// ── P-value adjustment (frequentist only) ──────────────────────
	//
	// Multiplicity adjustment does not apply to Bayesian pd values,
	// which are posterior probabilities rather than error rates. Contrasts
	// that are 0 by construction are not tests and are not counted.

	if (!bayesian)
	{
		const intptr_t m = npairs - nidentical;
		if (adj == "bonferroni")
		{
			for (intptr_t i = 0; i < npairs; i++) {
				result.p_value[i] = std::min(result.p_value[i] * m, 1.0);
			}
		}
		else if (adj == "holm")
		{
			// Holm's step-down procedure:
			//   1. Sort p-values ascending.
			//   2. Multiply p[k] by (m - k + 1) where m = number of tests.
			//   3. Enforce monotonicity (each adjusted p >= previous adjusted p).
			//   4. Cap at 1.0.

			// Build an index array sorted by raw p-value, tests only.
			std::vector<intptr_t> order;
			for (intptr_t k = 0; k < npairs; k++)
				if (!result.identical[(size_t) k]) order.push_back(k);
			// (A p-value of NaN, whose df could not be computed, sorts last
			// and stays NaN.)
			auto key = [&](intptr_t a) {
				return std::isnan(result.p_value[a]) ? std::numeric_limits<double>::infinity() : result.p_value[a];
			};
			std::stable_sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) {
				return key(a) < key(b);
			});

			// Adjust in sorted order.
			std::vector<double> adjusted(order.size());
			for (size_t k = 0; k < order.size(); k++)
			{
				adjusted[k] = result.p_value[order[k]] * double(m - (intptr_t) k);
			}

			// Enforce monotonicity: p_adj[k] = max(p_adj[k], p_adj[k-1])
			for (size_t k = 1; k < adjusted.size(); k++)
			{
				if (adjusted[k] < adjusted[k - 1]) {
					adjusted[k] = adjusted[k - 1];
				}
			}

			// Write back in original order, capping at 1.0.
			for (size_t k = 0; k < order.size(); k++) {
				result.p_value[order[k]] = std::min(adjusted[k], 1.0);
			}
		}
		// "none": no adjustment, raw p-values already in place.
	}

	return result;
}


// =====================================================================
// emtrends()
// =====================================================================
//
// The slope of the linear predictor in `var` at each level of `factor`:
// the derivative of the grid row with respect to var (DesignLayout::row
// with deriv): 0 for the columns that do not involve var, and in those that
// do, var's factor replaced by 1 and the other variables at their grid
// values (an indicator for the target factor, equal weights for the other
// factors, means for the other covariates).

EMMResult emtrends(const Model &model, const String &factor, const String &var,
                   double conf_level)
{
	check_model(model, "trends");
	ReferenceGrid grid(model);
	intptr_t target = factor_index(grid.layout, factor, "emtrends requires");
	trend_check(grid, var);
	auto L = grid.rows(target, -1, 0, var);
	return compute_emm_from_L(model, factor, grid.layout.info(target), L, conf_level, var,
	                          std::numeric_limits<double>::quiet_NaN());
}


} // namespace phonometrica::stats
