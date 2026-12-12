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
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>
#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/predict.hpp>
#include <phon/analysis/formula.hpp>
#include <cctype>
#include <phon/utils/matrix.hpp>

namespace phonometrica::stats {

// =====================================================================
// Internal helpers
// =====================================================================

namespace {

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
struct ReferenceGrid
{
	const Model &model;
	DesignLayout layout;
	intptr_t p;
	std::vector<DesignLayout::Value> centre;

	explicit ReferenceGrid(const Model &m) : model(m), layout(m), p(m.nfixed)
	{
		if (p != layout.ncol()) {
			throw error("The model has % fixed-effect coefficients but its formula gives %: refit the model", p,
			            layout.ncol());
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

	// The K × p rows of the grid for each level of `target`: the other
	// factors balanced, `by` (if ≥ 0) fixed at its level `by_level`. With
	// deriv ≥ 0, the rows of the derivative with respect to that numeric
	// variable (trends).
	Eigen::MatrixXd rows(intptr_t target, intptr_t by, intptr_t by_level, intptr_t deriv) const
	{
		require_covariates(deriv);
		auto values = centre;
		if (by >= 0)
		{
			auto &w = values[(size_t) by].w;
			std::fill(w.begin(), w.end(), 0.0);
			w[(size_t) by_level] = 1.0;
		}
		const intptr_t K = layout.info(target).levels.size();
		Eigen::MatrixXd L(K, p);
		std::vector<double> row((size_t) p);
		for (intptr_t k = 0; k < K; k++)
		{
			auto &w = values[(size_t) target].w;
			std::fill(w.begin(), w.end(), 0.0);
			w[(size_t) k] = 1.0;
			layout.row(values, row.data(), deriv);
			for (intptr_t j = 0; j < p; j++) L(k, j) = row[(size_t) j];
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
	return model.contrast_df(v.data());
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

	for (intptr_t i = 0; i < K; i++)
	{
		const double crit = critical_value(dfs[i], alpha);
		result.emmean_link[i] = emm_link[i];
		result.se_link[i]     = se_link[i];
		result.lower_link[i]  = emm_link[i] - crit * se_link[i];
		result.upper_link[i]  = emm_link[i] + crit * se_link[i];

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
			// and endpoint back-transformation for CI.
			Eigen::VectorXd eta_vec(1);
			eta_vec[0] = emm_link[i];
			Eigen::VectorXd mu_vec = fam.linkinv(eta_vec);
			double mu = mu_vec[0];
			double dmu = fam.mu_eta(mu_vec)[0]; // dμ/dη evaluated at μ

			result.emmean[i] = mu;
			result.se[i]     = std::abs(dmu) * se_link[i];

			// Back-transform CI endpoints.
			eta_vec[0] = result.lower_link[i];
			result.lower_ci[i] = fam.linkinv(eta_vec)[0];
			eta_vec[0] = result.upper_link[i];
			result.upper_ci[i] = fam.linkinv(eta_vec)[0];
		}
	}

	return result;
}


// The checks of a trend variable.
static intptr_t trend_index(const DesignLayout &layout, const String &var)
{
	intptr_t v = layout.index_of(var);
	if (v < 0) {
		throw error("Variable '%' is not a predictor of the fixed part of the model", var);
	}
	if (!layout.info(v).numeric) {
		throw error("Variable '%' is categorical; emtrends requires a numeric variable", var);
	}
	return v;
}

} // anonymous namespace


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
	auto L = grid.rows(target, -1, 0, -1);
	return compute_emm_from_L(model, factor, grid.layout.info(target), L, conf_level, String(),
	                          offset_reference_value(model));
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
	intptr_t deriv = trend ? trend_index(grid.layout, var) : -1;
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
		auto L = grid.rows(target, by, b, deriv);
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
	const bool have_L = emm.L.ndim() == 2 && emm.L.nrow() == K && emm.L.ncol() == model.nfixed;
	Eigen::MatrixXd Lm;
	if (have_L)
	{
		Lm.resize(K, model.nfixed);
		for (intptr_t i = 0; i < K; i++)
			for (intptr_t j = 0; j < model.nfixed; j++) Lm(i, j) = emm.L(i, j);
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
				// Probability of direction: pd = Φ(|δ/σ|).
				// This is the posterior probability that the contrast has the same
				// sign as the point estimate, ranging from 0.5 (no evidence) to 1.0.
				double pd = boost::math::cdf(ndist, std::abs(stat));
				result.p_value[idx] = pd;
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
	intptr_t deriv = trend_index(grid.layout, var);
	auto L = grid.rows(target, -1, 0, deriv);
	return compute_emm_from_L(model, factor, grid.layout.info(target), L, conf_level, var,
	                          std::numeric_limits<double>::quiet_NaN());
}


} // namespace phonometrica::stats
