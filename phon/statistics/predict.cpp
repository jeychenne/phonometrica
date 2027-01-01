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
 * Created: 05/05/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Credits: predictions follow the conventions of R's predict.lm and predict.glm (the offset; R Core Team; GNU GPL     *
 * version 2 or 3) and, for smooth terms, those of Predict.matrix in the R package mgcv (version 1.9-3, by Simon N.    *
 * Wood; GNU GPL version 2 or later); the rows of the reference grid of marginal means follow the conventions of the R *
 * package emmeans (Russell V. Lenth; GNU GPL version 2 or 3). Validated against R, mgcv 1.9-3, lme4 1.1-38 and        *
 * emmeans 1.10.7.                                                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <vector>
#include <Eigen/Core>
#include <boost/math/distributions/normal.hpp>
#include <boost/math/distributions/students_t.hpp>

#include <phon/statistics/predict.hpp>
#include <phon/statistics/fitting.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/statistics/family.hpp>
#include <phon/statistics/smooth.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/application/data_table.hpp>
#include <phon/error.hpp>

namespace phonometrica::stats {

namespace {

// ─── Refusal helpers ─────────────────────────────────────────────────

// Validate the model and options against the supported scope.
// Returns empty string if OK, otherwise a human-readable refusal message.
// The script-side binding wraps the message with "predict(): %", so messages
// here should not include their own "predict()" prefix.
//
// Bayesian models are supported via the same arithmetic as Frequentist:
// model.beta and model.vcov hold the posterior mean and posterior
// covariance, so `η = X·β` and `SE² = x'·V·x` are the posterior mean of η
// and its posterior SD. The interval is the credible interval of x'β from
// the posterior the coefficient table summarises (posthoc_linear_posterior:
// the quantiles of the mixture over the hyperparameters for mixed models
// and GAMs, audit A7-F9, with the shape of the weighted draws of a
// non-Gaussian GAM, or of a binomial or Poisson model without smooths or
// random effects); conditional predictions, and models saved
// without their posterior, use the normal approximation.
//
// Mixed-effects models are supported with re_form set to:
//   - "none"        : population-level prediction (u = 0). Default.
//   - "all"         : sum BLUPs across all random-effects groups present.
//   - "<group>"     : use BLUPs for the named group only; others stay at u=0
//                     (a typical level of the others).
// The SE of a conditional prediction is the square root of its
// prediction-error variance (conditional_se, audit A7-F6).
// The set of valid group-name values depends on the model and is therefore
// validated inside predict_at_training / predict_at, not here.
static String validate_scope(const Model &model, const PredictOptions &opts)
{
	if (opts.re_smooths != "all" && opts.re_smooths != "none")
	{
		bool found = false;
		std::string valid = "\"all\", \"none\"";
		for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
		{
			auto &sm = model.smooth_terms[i];
			if (!sm.is_random_smooth()) continue;
			// s(g, bs=re) by its grouping factor; a random smooth s(x, g, bs=fs) too.
			const String &gname = sm.is_factor_smooth() ? sm.factor : sm.variable;
			if (gname == opts.re_smooths) found = true;
			std::string g(gname.data(), gname.size());
			if (valid.find("\"" + g + "\"") == std::string::npos)
				valid += ", \"" + g + "\"";
		}
		if (!found) {
			return String::format("re_smooths must be one of %s. Got \"%s\".", valid.c_str(),
			                      std::string(opts.re_smooths.data(), opts.re_smooths.size()).c_str());
		}
	}
	if (opts.re_form != "none" && !model.has_random_effects())
	{
		// (Audit A7-F13.) Accepting it silently returned the population-level
		// prediction as if it were conditional.
		String msg = String::format("re_form = \"%s\" applies to models with random effects, and this model has "
		                            "none: use re_form = \"none\" (the default).",
		                            std::string(opts.re_form.data(), opts.re_form.size()).c_str());
		bool re_smooth = false;
		for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
			if (model.smooth_terms[i].is_random_smooth()) re_smooth = true;
		if (re_smooth) msg.append(" Its random-effect smooths (s(g, bs = \"re\"), s(x, g, bs = \"fs\")) are selected with "
		                          "re_smooths.");
		return msg;
	}
	if (opts.type != "ci") {
		return String("supports type=\"ci\" only (the interval of the mean): "
		              "prediction intervals for a new observation (\"pi\", \"both\") "
		              "are not available.");
	}
	if (opts.scale != "response" && opts.scale != "link") {
		return String("scale must be either \"response\" or \"link\".");
	}
	if (opts.ci_level <= 0.0 || opts.ci_level >= 1.0) {
		return String("ci_level must be strictly between 0 and 1.");
	}
	return String();
}


// ─── DataTable column lookup ─────────────────────────────────────────

// Find the 0-based column index for a variable name in a DataTable.
// Returns -1 if not found. Mirrors find_column() in fitting.cpp.
static intptr_t find_column(const DataTable &data, const String &name)
{
	intptr_t nc = data.column_count();
	for (intptr_t j = 0; j < nc; j++)
	{
		if (data.get_header(j) == name) return j;
	}
	return -1;
}


// ─── Per-row design replay ───────────────────────────────────────────

// Look up the saved VariableInfo for a variable. Returns nullptr if not
// found (which is a logic error: every variable in the formula was
// expanded at fit time and therefore must have an entry).
static const Model::VariableInfo *find_variable_info(const Model &model, const String &name)
{
	for (intptr_t i = 0; i < model.variable_info.size(); i++)
	{
		if (model.variable_info[i].name == name) {
			return &model.variable_info[i];
		}
	}
	return nullptr;
}


// Compute parametric_end as the smallest col_start across all smooth terms,
// or model.beta.size() if there are no smooths. The parametric block
// always precedes any smooth blocks (build_design_matrix invariant).
static intptr_t parametric_end_of(const Model &model)
{
	intptr_t end = model.beta.size();
	for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
	{
		auto &sm = model.smooth_terms[i];
		if (sm.col_start < end) end = sm.col_start;
	}
	return end;
}


// The value of one variable of the fixed part in one row of new data, read
// from its cell with the stored VariableInfo: the number of a numeric
// variable, the indicator of the cell's level for a factor. False (with
// `error` set) for a missing value, a non-number in a numeric column, or a
// level not seen at fit time: the caller emits NaN for the row.
static bool read_row_value(const DataTable &data, intptr_t row, intptr_t col,
                           const Model::VariableInfo &vi, DesignLayout::Value &out, String &error)
{
	String cell = data.get_cell(row, col);

	if (vi.numeric)
	{
		// A missing-value token of the table, a failed or partial parse
		// ("1.5abc"): the row cannot be predicted.
		if (DataTable::is_missing_value_token(cell.view())) {
			error = String("missing value");
			return false;
		}
		double x = 0;
		try
		{
			std::string s(cell.data(), cell.size());
			size_t pos = 0;
			x = std::stod(s, &pos);
			while (pos < s.size() && std::isspace((unsigned char) s[pos])) pos++;
			if (pos != s.size()) {
				error = String("non-numeric value");
				return false;
			}
		}
		catch (...)
		{
			error = String("non-numeric value");
			return false;
		}
		// The text validates the cell; the value is read at full precision (a
		// concordance rounds its cells for display).
		double exact = data.get_number(row, col);
		out.x = std::isnan(exact) ? x : exact;
		out.w.clear();
		return true;
	}

	// Categorical: one indicator per level, reference first; the layout
	// takes all of them or all but the first, as the margin rule decides.
	intptr_t found = -1;
	for (intptr_t k = 0; k < vi.levels.size(); k++)
	{
		if (cell == vi.levels[k]) { found = k; break; }
	}
	if (found < 0)
	{
		error = String::format("unseen level '%s' for variable '%s'",
		                       std::string(cell.data(), cell.size()).c_str(),
		                       std::string(vi.name.data(), vi.name.size()).c_str());
		return false;
	}
	out.w.assign((size_t) vi.levels.size(), 0.0);
	out.w[(size_t) found] = 1.0;
	return true;
}


// Build the parametric portion of x_row for one row of newdata through the
// design layout (no coefficient name is looked up). `var_col` gives the
// newdata column of each variable of the layout. Returns false if a
// predictor could not be evaluated for this row; the caller emits NaN.
static bool build_param_row(const DataTable &newdata, intptr_t row, const DesignLayout &layout,
                            const std::vector<intptr_t> &var_col, std::vector<DesignLayout::Value> &values,
                            std::vector<double> &x_row, String &row_error)
{
	values.resize((size_t) layout.nvars());
	for (intptr_t v = 0; v < layout.nvars(); v++)
	{
		if (!read_row_value(newdata, row, var_col[(size_t) v], layout.info(v), values[(size_t) v], row_error))
			return false;
	}
	layout.row(values, x_row.data());
	return true;
}


// Whether a smooth term contributes under opts.re_smooths: always for
// smooths that are not random effects; for s(g, bs="re") and the random
// smooths s(x, g, bs=fs) per the option (by their grouping factor g).
static bool smooth_included(const Model::SmoothResult &sm, const PredictOptions &opts)
{
	if (!sm.is_random_smooth()) return true;
	if (opts.re_smooths == "all") return true;
	if (opts.re_smooths == "none") return false;
	return (sm.is_factor_smooth() ? sm.factor : sm.variable) == opts.re_smooths;
}


// Parse numeric cell (row, col) of newdata. Returns false (with row_error set) on an
// empty or non-numeric cell; `what` names the predictor in the message. The text
// validates the cell; the value is read at full precision with get_number().
static bool parse_numeric_cell(const DataTable &data, intptr_t row, intptr_t col, double &value,
                               String &row_error, const char *what)
{
	String cell = data.get_cell(row, col);
	if (DataTable::is_missing_value_token(cell.view())) {
		row_error = String::format("missing value (%s)", what);
		return false;
	}
	try
	{
		std::string s(cell.data(), cell.size());
		size_t pos = 0;
		value = std::stod(s, &pos);
		while (pos < s.size() && std::isspace((unsigned char) s[pos])) pos++;
		if (pos != s.size()) {
			row_error = String::format("non-numeric value (%s)", what);
			return false;
		}
	}
	catch (...)
	{
		row_error = String::format("non-numeric value (%s)", what);
		return false;
	}
	double exact = data.get_number(row, col);
	if (!std::isnan(exact)) value = exact;
	return true;
}


// Build the smooth-block portion of x_row for one row, in-place at
// the correct column offsets (sm.col_start .. sm.col_start + col_count).
// Returns false if a smooth's basis_data is missing (model loaded from
// an older save) or if a new-data cell can't be used.
//
// Three kinds of blocks, mirroring fitting.cpp and mgcv's Predict.matrix:
//   - plain smooth s(x): the constrained cr basis evaluated at x; for a
//     tensor product smooth te(x, z), the constrained tensor basis evaluated
//     at the row's (x, z).
//   - by-factor slice of s(x, by=f): the same full-data basis (shared
//     constraint, as in mgcv) evaluated at x when the row's f equals the
//     slice level, zeros otherwise. A value of f matching none of the
//     slices is an unseen level: the row cannot be predicted.
//   - random-effect smooth s(g, bs="re") [, by=z]: indicator (or z) in the
//     column of the row's level of g. An unseen level of g gives an all-zero
//     block, i.e. population-level prediction (u = 0), as predict.gam does.
//     By default the block is included, as mgcv includes s(g, bs="re")
//     terms unless they are explicitly excluded; opts.re_smooths can
//     exclude them (zero block).
static bool build_smooth_row(const DataTable &newdata, intptr_t row,
                             const Model &model, const PredictOptions &opts,
                             const std::map<String, intptr_t> &col_idx,
                             std::vector<double> &x_row,
                             String &row_error)
{
	auto column_of = [&](const String &name, intptr_t &col) -> bool {
		auto it = col_idx.find(name);
		if (it == col_idx.end()) {
			row_error = String::format("variable '%s' (smooth term) not present in newdata",
			                           std::string(name.data(), name.size()).c_str());
			return false;
		}
		col = it->second;
		return true;
	};

	// Cell values of the by-factors already checked against their levels
	// (a by-factor spans several slices; the unseen-level check runs once).
	std::map<String, bool> by_factor_checked;

	for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
	{
		auto &sm = model.smooth_terms[i];
		auto &bd = sm.basis_data;
		auto key = smooth_term_key(sm);
		if (!smooth_included(sm, opts)) continue; // block stays at zero
		if (bd.type.empty())
		{
			row_error = String::format(
				"smooth term s(%s) has no persisted basis data — refit the "
				"model in this session and call predict() before saving",
				std::string(key.variable.data(), key.variable.size()).c_str());
			return false;
		}

		if (bd.type == "fs")
		{
			// A random smooth s(x, g, bs=fs) [, by=h]: the curve of the row's
			// level of g at x (mgcv's Predict.matrix.fs.interaction), zero
			// for a level of g not seen in the fit (the population curve),
			// and for the slice of a by-factor level, zero unless the row has
			// that level of h.
			if (key.is_factor_smooth_slice())
			{
				intptr_t hcol;
				if (!column_of(sm.by, hcol)) return false;
				String hl = newdata.get_cell(row, hcol);
				if (hl.empty()) {
					row_error = String("missing value (by-factor)");
					return false;
				}
				if (hl != key.level) continue;   // another level of h (or its reference level): zero
			}
			intptr_t gcol, xcol;
			if (!column_of(sm.factor, gcol) || !column_of(key.variable, xcol)) return false;
			String cell = newdata.get_cell(row, gcol);
			if (cell.empty()) {
				row_error = String("missing value (grouping factor of a random smooth)");
				return false;
			}
			double xv = 0;
			if (!parse_numeric_cell(newdata, row, xcol, xv, row_error, "smooth predictor"))
				return false;
			intptr_t lv = -1;
			for (intptr_t j = 0; j < bd.levels.size(); j++)
				if (bd.levels[j] == cell) { lv = j; break; }
			if (lv < 0) continue;   // unseen level: the block stays at zero
			Array<double> B_row = bd.predict_factor_smooth({ xv }, { lv });
			for (intptr_t j = 0; j < sm.col_count && j < B_row.ncol(); j++)
				x_row[(size_t)(sm.col_start + j)] = B_row(0, j);
			continue;
		}

		if (bd.type == "re")
		{
			intptr_t gcol;
			if (!column_of(key.variable, gcol)) return false;
			String cell = newdata.get_cell(row, gcol);
			if (cell.empty()) {
				row_error = String("missing value (random-effect grouping factor)");
				return false;
			}
			double value = 1.0;
			if (!sm.by.empty())
			{
				intptr_t zcol;
				if (!column_of(sm.by, zcol)) return false;
				if (!parse_numeric_cell(newdata, row, zcol, value, row_error,
				                        "random-slope covariate"))
					return false;
			}
			for (intptr_t j = 0; j < bd.levels.size() && j < sm.col_count; j++)
			{
				if (bd.levels[j] == cell) {
					x_row[(size_t)(sm.col_start + j)] = value;
					break;
				}
			}
			// Unseen level: the block stays at zero (population level).
			continue;
		}

		if (key.is_by_factor())
		{
			intptr_t fcol;
			if (!column_of(sm.by, fcol)) return false;
			String level = newdata.get_cell(row, fcol);
			if (level.empty()) {
				row_error = String("missing value (by-factor)");
				return false;
			}
			if (!by_factor_checked[sm.by])
			{
				bool known = false;
				for (intptr_t k = 0; k < model.smooth_terms.size() && !known; k++)
				{
					auto &other = model.smooth_terms[k];
					if (other.by != sm.by || other.basis_data.type == "re" || other.is_factor_smooth()) continue;
					auto okey = smooth_term_key(other);
					known = (okey.variable == key.variable && okey.level == level);
					// The reference level of difference smooths has no slice:
					// its curve is the smooth without by.
					known = known || (okey.variable == key.variable && okey.difference_from == level);
				}
				if (!known)
				{
					row_error = String::format(
						"unseen level '%s' for by-variable '%s'",
						std::string(level.data(), level.size()).c_str(),
						std::string(sm.by.data(), sm.by.size()).c_str());
					return false;
				}
				by_factor_checked[sm.by] = true;
			}
			if (level != key.level) {
				continue; // another level's slice: columns stay at zero
			}
		}

		// The covariate values of this row: x for s(x), one per margin for te().
		auto cov = key.covariates();
		std::vector<std::vector<double>> x_new;
		for (intptr_t c = 0; c < cov.size(); c++)
		{
			intptr_t xcol;
			if (!column_of(cov[c], xcol)) return false;
			double xv = 0;
			if (!parse_numeric_cell(newdata, row, xcol, xv, row_error, "smooth predictor"))
				return false;
			x_new.push_back({ xv });
		}

		// A numeric by-variable z: the term is z·f(x).
		double zv = 1.0;
		if (key.by_numeric)
		{
			intptr_t zcol;
			if (!column_of(sm.by, zcol)) return false;
			if (!parse_numeric_cell(newdata, row, zcol, zv, row_error, "by-variable of a smooth"))
				return false;
		}

		// Evaluate the basis at this single point.
		Array<double> B_row = bd.predict(x_new);   // shape 1 × k_eff
		// k_eff should equal sm.col_count.
		intptr_t k_eff = sm.col_count;
		for (intptr_t j = 0; j < k_eff; j++)
		{
			x_row[(size_t)(sm.col_start + j)] = zv * B_row(0, j);
		}
	}
	return true;
}


// ─── Inverse link (response-scale transform) ─────────────────────────

// Apply the inverse link to a single value, then clamp to the family's
// natural support if relevant. Avoids constructing a Family object for a
// 1-element vector — direct math is cheaper and equally correct.
static double linkinv_scalar(const String &family, double eta)
{
	if (family == "binomial" || family == "beta")
	{
		// μ = 1 / (1 + exp(−η))
		return 1.0 / (1.0 + std::exp(-eta));
	}
	if (family == "poisson" || family == "negbin")
	{
		return std::exp(eta);
	}
	// gaussian, student: identity
	return eta;
}


// ─── CI assembly on link scale ───────────────────────────────────────

// The df of the reference distribution of the interval of a prediction
// whose parametric design row is x (length model.nfixed): the rule of the
// marginal means (audit A7-F5), Model::contrast_df: n − p for a Gaussian
// model without random effects, Satterthwaite's df of x'β for a Gaussian
// mixed model, n − edf for a Gaussian model with smooth terms, +∞ (the
// standard normal) otherwise and for Bayesian fits. NaN when Satterthwaite's
// df cannot be computed (the interval is then NaN, as in the marginal means).
//
// A Gaussian GAM fitted by REML with a random term: Satterthwaite's df of
// x'β over every coefficient (audit A4-F12), so x has its `len` entries.
static double prediction_df(const Model &model, const double *x, intptr_t len)
{
	return model.contrast_df(x, len);
}

// Given fit on link scale, SE on link scale and the df of each row, fill
// ci_lower/ci_upper with the t quantile on that df (the standard normal for
// df = +∞). Endpoints transform via the (monotone) inverse link if
// scale="response".
//
// Bayesian fits (audit A7-F9): `bounds` holds, for each row, the link-scale
// interval taken from the posterior of the coefficient table
// (posthoc_linear_posterior); a row whose bounds are NaN (a conditional
// prediction, which has no stored posterior form) gets the normal
// approximation fit ± z SE. On the response scale, the fit is the posterior
// mean of the response, `response` (audit 10), or that of the same normal
// approximation where it is NaN: it is not the inverse link of the mean.
static void assemble_ci(const Model &model, const PredictOptions &opts,
                        const std::vector<double> &eta,
                        const std::vector<double> &se,
                        const std::vector<double> &df,
                        PredictResult &out,
                        const std::vector<std::pair<double, double>> *bounds = nullptr,
                        const std::vector<double> *response = nullptr)
{
	intptr_t n = (intptr_t) eta.size();
	out.fit = Array<double>(n, 0.0);
	out.se_fit = Array<double>(n, 0.0);
	out.ci_lower = Array<double>(n, 0.0);
	out.ci_upper = Array<double>(n, 0.0);

	const double p_upper = 0.5 + 0.5 * opts.ci_level;
	const double z = boost::math::quantile(boost::math::normal(0.0, 1.0), p_upper);
	// Rows usually share their df (every model but Gaussian mixed ones).
	double last_df = std::numeric_limits<double>::infinity(), last_q = z;
	auto quantile = [&](double d) -> double {
		if (std::isnan(d) || d <= 0) return std::numeric_limits<double>::quiet_NaN();
		if (!std::isfinite(d)) return z;
		if (d != last_df)
		{
			last_df = d;
			last_q = boost::math::quantile(boost::math::students_t(d), p_upper);
		}
		return last_q;
	};

	bool resp = (opts.scale == "response");

	for (intptr_t i = 0; i < n; i++)
	{
		double eta_i = eta[(size_t) i];
		double se_i = se[(size_t) i];
		out.se_fit.data()[i] = se_i;

		if (std::isnan(eta_i) || std::isnan(se_i))
		{
			out.fit.data()[i] = std::nan("");
			out.ci_lower.data()[i] = std::nan("");
			out.ci_upper.data()[i] = std::nan("");
			continue;
		}

		const double q = (size_t) i < df.size() ? quantile(df[(size_t) i]) : z;
		double lo_link = eta_i - q * se_i;
		double hi_link = eta_i + q * se_i;
		if (bounds && (size_t) i < bounds->size() && !std::isnan((*bounds)[(size_t) i].first))
		{
			lo_link = (*bounds)[(size_t) i].first;
			hi_link = (*bounds)[(size_t) i].second;
		}

		if (resp)
		{
			if (!response) out.fit.data()[i] = linkinv_scalar(model.family, eta_i);
			else if (!std::isnan((*response)[(size_t) i])) out.fit.data()[i] = (*response)[(size_t) i];
			else out.fit.data()[i] = normal_response_moments(model.link, eta_i, se_i).first;
			out.ci_lower.data()[i] = linkinv_scalar(model.family, lo_link);
			out.ci_upper.data()[i] = linkinv_scalar(model.family, hi_link);
		}
		else
		{
			out.fit.data()[i] = eta_i;
			out.ci_lower.data()[i] = lo_link;
			out.ci_upper.data()[i] = hi_link;
		}
	}
}


// ─── Eigen views over Model storage ──────────────────────────────────

// Convert a stored beta Array into an Eigen vector view.
static Eigen::Map<const Eigen::VectorXd> beta_view(const Model &model)
{
	return Eigen::Map<const Eigen::VectorXd>(model.beta.data(), model.beta.size());
}


// Convert a stored vcov Array (p×p) into an Eigen matrix view.
// Phonometrica's Array<double> 2D storage is column-major (verified via
// to_flat in array.hpp: index = col*nrow + row). Eigen's default
// is also column-major, so a plain Map suffices — no strides, no copies.
// vcov is required to be square; caller has verified !vcov.empty().
static Eigen::Map<const Eigen::MatrixXd>
vcov_view(const Model &model, intptr_t p)
{
	return Eigen::Map<const Eigen::MatrixXd>(model.vcov.data(), p, p);
}


// ─── Random-effects (conditional prediction) ─────────────────────────
//
// One spec per grouping factor that enters the prediction. The Z·u term of
// a row is z'u_L, z the row of the group's random-effects design and L the
// row's level: at the rows of the fit, the stored design and level indices;
// for new data, z is built from the random term of the formula
// (DesignLayout(model, g), audit A7-F11: a slope with no fixed counterpart,
// a model without a fixed intercept, a factor slope) and L from the cells of
// the grouping column, or of its columns joined by ':' for a nested group
// g1:g2 (as the fit builds it).
struct REGroupSpec
{
	intptr_t group_idx = 0;                  // 0-based index into model.random_effects
	std::vector<intptr_t> group_cols;        // newdata columns of the grouping factor (several for g1:g2)
	std::map<String, intptr_t> level_idx;    // level name → 0-based row in conditional_modes
	std::shared_ptr<DesignLayout> layout;    // new data: the group's random-effects design
	std::vector<intptr_t> var_col;           // new data: newdata column of each variable of the layout
	intptr_t nterms = 0;
};


// Parse opts.re_form against model.random_effects. On success, fills `specs`
// (empty for "none" / no random effects) and returns true. On failure sets
// `error_message` and returns false. `col_idx` is null when called from
// predict_at_training (where the stored design is used instead of a newdata
// column).
//
// We accept three values for opts.re_form:
//   "none"  → empty specs (population-level)
//   "all"   → one spec per random-effect group
//   "<name>"→ one spec for the group with that group_name
static bool resolve_re_groups(const Model &model, const PredictOptions &opts,
                              const std::map<String, intptr_t> *col_idx,
                              std::vector<REGroupSpec> &specs,
                              String &error_message)
{
	specs.clear();

	if (opts.re_form == "none" || !model.has_random_effects()) {
		return true;
	}

	std::vector<intptr_t> wanted;  // 0-based group indices
	if (opts.re_form == "all") {
		for (intptr_t g = 0; g < model.random_effects.size(); g++) {
			wanted.push_back(g);
		}
	} else {
		for (intptr_t g = 0; g < model.random_effects.size(); g++) {
			if (model.random_effects[g].group_name == opts.re_form) wanted.push_back(g);
		}
		if (wanted.empty()) {
			std::string valid = "\"none\", \"all\"";
			for (intptr_t g = 0; g < model.random_effects.size(); g++) {
				std::string v = "\"" + std::string(model.random_effects[g].group_name.data(),
				                                    (size_t) model.random_effects[g].group_name.size()) + "\"";
				if (valid.find(v) == std::string::npos) valid += ", " + v;
			}
			error_message = String::format(
				"re_form must be one of %s. Got \"%s\".",
				valid.c_str(),
				std::string(opts.re_form.data(), (size_t) opts.re_form.size()).c_str());
			return false;
		}
	}

	Formula formula;
	if (col_idx)
	{
		try
		{
			formula = Formula::parse(model.formula);
		}
		catch (std::exception &e)
		{
			error_message = String::format("could not parse the model's formula: %s", e.what());
			return false;
		}
		if (formula.random.size() != model.random_effects.size())
		{
			error_message = String("the random-effects terms of the formula do not match those of the fit: refit the "
			                       "model.");
			return false;
		}
	}

	for (intptr_t g : wanted)
	{
		auto &re = model.random_effects[g];
		REGroupSpec spec;
		spec.group_idx = g;
		spec.nterms = re.nterms;

		// Refuse cleanly if BLUPs are not populated on this group, or if
		// nlevels / nterms are inconsistent with the BLUP block size.
		if (re.nterms <= 0 || re.nlevels <= 0
		    || re.conditional_modes.size() != re.nlevels * re.nterms)
		{
			error_message = String::format(
				"random-effects group '%s' has no usable conditional modes "
				"(conditional_modes.size = %d, nlevels = %d, nterms = %d; "
				"expected %d). The model may not have been fully fitted, "
				"or the saved file is corrupt. Refit the model.",
				std::string(re.group_name.data(), (size_t) re.group_name.size()).c_str(),
				(int) re.conditional_modes.size(),
				(int) re.nlevels,
				(int) re.nterms,
				(int)(re.nlevels * re.nterms));
			return false;
		}

		// level name → 0-based row
		for (intptr_t l = 0; l < re.level_names.size(); l++) {
			if (!spec.level_idx.emplace(re.level_names[l], l).second && col_idx)
			{
				// A model saved before the level names of nested groups were made unique (nested_level_name).
				error_message = String::format("several levels of '%s' have the name '%s': refit the model.",
				                               std::string(re.group_name.data(), (size_t) re.group_name.size()).c_str(),
				                               std::string(re.level_names[l].data(), (size_t) re.level_names[l].size()).c_str());
				return false;
			}
		}

		if (col_idx)
		{
			// The column(s) of the grouping factor: g1:g2 (a nested factor, or
			// the interaction of two) is made of its components, as the fit
			// makes it (fitting.cpp, build_grouping).
			auto &rt = formula.random[g];
			std::vector<String> comps;
			if (rt.is_synthetic_group)
			{
				intptr_t start = 0, n = rt.group.size();
				const char *gd = rt.group.data();
				for (intptr_t i = 0; i <= n; i++)
				{
					if (i == n || gd[i] == ':')
					{
						comps.emplace_back(gd + start, i - start);
						start = i + 1;
					}
				}
			}
			else
			{
				comps.push_back(rt.group);
			}
			for (auto &c : comps)
			{
				auto it = col_idx->find(c);
				if (it == col_idx->end()) {
					if (comps.size() > 1)
						error_message = String::format(
							"newdata is missing the column '%s' of the grouping factor '%s'.",
							std::string(c.data(), (size_t) c.size()).c_str(),
							std::string(re.group_name.data(), (size_t) re.group_name.size()).c_str());
					else
						error_message = String::format(
							"newdata is missing the random-effects grouping column '%s'.",
							std::string(c.data(), (size_t) c.size()).c_str());
					return false;
				}
				spec.group_cols.push_back(it->second);
			}

			// The random-effects design of the group, and the newdata column
			// of each of its variables.
			try
			{
				spec.layout = std::make_shared<DesignLayout>(model, g);
			}
			catch (std::exception &e)
			{
				error_message = String(e.what());
				return false;
			}
			for (intptr_t v = 0; v < spec.layout->nvars(); v++)
			{
				auto &name = spec.layout->info(v).name;
				auto it = col_idx->find(name);
				if (it == col_idx->end()) {
					error_message = String::format(
						"newdata is missing the column '%s' of the random-effects term of '%s'.",
						std::string(name.data(), (size_t) name.size()).c_str(),
						std::string(re.group_name.data(), (size_t) re.group_name.size()).c_str());
					return false;
				}
				spec.var_col.push_back(it->second);
			}
		}

		specs.push_back(std::move(spec));
	}

	return true;
}


// The level and random-effects row of one row of new data for one group:
// false if a cell is missing, or the level was not seen at fit time (the
// row is then NaN).
static bool re_row(const DataTable &newdata, intptr_t row, const REGroupSpec &spec, intptr_t &level,
                   std::vector<DesignLayout::Value> &values, std::vector<double> &z)
{
	std::vector<String> cells;
	for (intptr_t col : spec.group_cols)
	{
		cells.push_back(newdata.get_cell(row, col));
		if (cells.back().empty()) return false;
	}
	auto it = spec.level_idx.find(nested_level_name(cells));
	if (it == spec.level_idx.end())
	{
		// A nested group of a model saved before its level names were quoted (nested_level_name).
		String key = cells[0];
		for (size_t k = 1; k < cells.size(); k++) { key.append(":"); key.append(cells[k]); }
		it = spec.level_idx.find(key);
		if (it == spec.level_idx.end()) return false;
	}
	level = it->second;
	values.resize((size_t) spec.layout->nvars());
	String row_error;
	for (intptr_t v = 0; v < spec.layout->nvars(); v++)
	{
		if (!read_row_value(newdata, row, spec.var_col[(size_t) v], spec.layout->info(v), values[(size_t) v],
		                    row_error))
			return false;
	}
	z.assign((size_t) spec.nterms, 0.0);
	spec.layout->row(values, z.data());
	return true;
}


// The SE and df of the conditional predictions of the rows `idx` (audit
// A7-F6): the square root of the prediction-error variance and the df of its
// reference (see conditional_prediction_variance). `X` holds the parametric
// row of each, `level` and `Z` their level and random-effects row in each
// group of the fit (−1 for the groups left out). False, with `error`, if it
// cannot be computed.
static bool conditional_se(const Model &model, const std::vector<intptr_t> &idx, ConditionalRows &rows,
                           std::vector<double> &se, std::vector<double> &df, String &error)
{
	if (idx.empty()) return true;
	auto cv = conditional_prediction_variance(model, rows);
	if (!cv.ok)
	{
		error = String::format("the standard error of a conditional prediction cannot be computed: %s.",
		                       cv.error.data());
		return false;
	}
	for (size_t i = 0; i < idx.size(); i++)
	{
		const double v = cv.pev[i];
		se[(size_t) idx[i]] = (v > 0) ? std::sqrt(v) : (v == 0 ? 0.0 : std::numeric_limits<double>::quiet_NaN());
		df[(size_t) idx[i]] = cv.df[i];
	}
	return true;
}


} // anonymous namespace


bool spell_random_smooths_as_fitted(Formula &f, const Model &model)
{
	bool changed = false;
	for (auto &st : f.smooth)
	{
		if (!st.is_factor_smooth()) continue;
		for (auto &sm : model.smooth_terms)
		{
			if (!sm.is_factor_smooth() || sm.factor != st.factor || smooth_term_key(sm).variable != st.variable) continue;
			if (sm.basis_data.type != "fs") break;   // no basis data: nothing to go by
			const String v = sm.basis_data.fs_version();
			if (v != st.fs_version())
			{
				st.xt = v == "cr" ? String("cr") : String();
				st.m = v == "tp1" ? 1 : 0;
				changed = true;
			}
			break;
		}
	}
	return changed;
}

String smooth_term_label(const Model::SmoothResult &sm)
{
	auto key = smooth_term_key(sm);
	if (sm.is_factor_smooth())
	{
		// s(x, g, bs=fs); s(x, g, bs=fs):h[a] for the slice of level a of a
		// by-factor h, s(x, g, bs=fs):h[b-a] for a difference.
		String l("s(");
		l.append(key.variable);
		l.append(", ");
		l.append(sm.factor);
		l.append(factor_smooth_label_tail(sm.basis_data.fs_version()));
		if (!key.level.empty())
		{
			l.append(":");
			l.append(sm.by);
			l.append("[");
			l.append(key.level);
			if (sm.is_difference()) { l.append("-"); l.append(sm.difference_from); }
			l.append("]");
		}
		return l;
	}
	String l(sm.label_head());
	if (sm.is_difference() && key.is_by_factor())
	{
		l.append(key.variable);
		l.append("):");
		l.append(sm.by);
		l.append("[");
		l.append(key.level);
		l.append("-");
		l.append(sm.difference_from);
		l.append("]");
		return l;
	}
	if (key.is_by_factor())
	{
		// The slice of level a of a by-factor g: s(x):g[a], as a difference
		// smooth s(x):g[b-a] and a random smooth s(x, g, bs=fs):h[a] are
		// spelled (mgcv: s(x):ga). One label for smooth_names and every
		// summary (audit A4-F11, item 3).
		l.append(key.variable);
		l.append("):");
		l.append(sm.by);
		l.append("[");
		l.append(key.level);
		l.append("]");
		return l;
	}
	l.append(sm.variable);
	if (key.random_effect || key.by_numeric)
	{
		if (sm.by.empty()) l.append(", bs=re)");
		else { l.append("):"); l.append(sm.by); }
	}
	else l.append(")");
	return l;
}

std::vector<std::pair<String, String>> sum_coded_factors(const Model &model)
{
	std::vector<std::pair<String, String>> out;
	bool any = false;
	for (auto *infos : {&model.variable_info, &model.random_variable_info})
		for (intptr_t i = 0; i < infos->size(); i++) any = any || (*infos)[i].sum_contrasts;
	if (!any) return out;

	auto collect = [&](const DesignLayout &layout) {
		for (intptr_t v = 0; v < layout.nvars(); v++)
		{
			auto &vi = layout.info(v);
			if (!vi.sum_contrasts || !layout.has_contrasts(v)) continue;
			bool known = false;
			for (auto &f : out) known = known || f.first == vi.name;
			if (!known) out.emplace_back(vi.name, vi.levels[0]);
		}
	};
	try
	{
		collect(DesignLayout(model));
		for (intptr_t g = 0; g < model.random_effects.size(); g++) collect(DesignLayout(model, g));
	}
	catch (std::exception &)
	{
		// A model whose formula does not give its columns (refused by predict() with a message).
	}
	return out;
}


String sum_contrast_note(const Model &model)
{
	String out;
	for (auto &[name, implied] : sum_coded_factors(model))
	{
		out.append(out.empty() ? "Sum contrasts: " : " ");
		out.append(String::format("%s is the deviation of level l of '%s' from the unweighted mean of its levels; the "
		                          "deviation of the reference level '%s' is minus the sum of the others.",
		                          factor_column_name(name, String("l"), true).data(), name.data(), implied.data()));
	}
	return out;
}


String difference_smooth_note(const Model &model)
{
	String out;
	std::vector<std::string> done;
	for (intptr_t i = 0; i < model.smooth_terms.size(); i++)
	{
		auto &sm = model.smooth_terms[i];
		if (!sm.is_difference()) continue;
		auto key = smooth_term_key(sm);
		std::string id = std::string(sm.label_head()) + std::string(key.variable.data(), (size_t) key.variable.size()) +
		                 "|" + std::string(sm.factor.data(), (size_t) sm.factor.size()) +
		                 "|" + std::string(sm.by.data(), (size_t) sm.by.size());
		if (std::find(done.begin(), done.end(), id) != done.end()) continue;
		done.push_back(id);
		if (sm.is_factor_smooth())
		{
			// Random reference/difference smooths (Soskuthy 2021):
			// s(x, g, bs=fs) + s(x, g, by=h, bs=fs).
			String fs = String::format("s(%s, %s%s", key.variable.data(), sm.factor.data(),
			                           factor_smooth_label_tail(sm.basis_data.fs_version()));
			String s = String::format("%s:%s[l-%s]: the random curves (one per level of '%s') of level l of '%s' minus "
			                          "those of the reference level '%s' (the curves of '%s' are %s).", fs.data(),
			                          sm.by.data(), sm.difference_from.data(), sm.factor.data(), sm.by.data(),
			                          sm.difference_from.data(), sm.difference_from.data(), fs.data());
			if (!out.empty()) out.append(" ");
			out.append(s);
			continue;
		}
		String head(sm.label_head());
		head.append(key.variable);
		// The complete smooth of the same variable: the one without by, or
		// else the first by-factor smooth (y ~ g + h + s(x, by=g) + s(x, by=h)).
		String complete;
		for (intptr_t k = 0; k < model.smooth_terms.size() && complete.empty(); k++)
		{
			auto &o = model.smooth_terms[k];
			auto ok = smooth_term_key(o);
			if (o.is_difference() || ok.random_effect || ok.factor_smooth || ok.by_numeric || ok.variable != key.variable ||
			    std::string(o.label_head()) != std::string(sm.label_head()))
				continue;
			complete = head;
			if (o.by.empty()) complete.append(")");
			else { complete.append(", by="); complete.append(o.by); complete.append(")"); }
		}
		String s;
		if (complete.empty() || complete == head + String(")"))
			s = String::format("%s):%s[l-%s]: the curve of level l of '%s' minus that of the reference level '%s' "
			                   "(the curve of '%s' is %s)).", head.data(), sm.by.data(), sm.difference_from.data(),
			                   sm.by.data(), sm.difference_from.data(), sm.difference_from.data(), head.data());
		else
			s = String::format("%s):%s[l-%s]: the curve of level l of '%s' minus that of its reference level '%s', on "
			                   "top of the curves of %s.", head.data(), sm.by.data(), sm.difference_from.data(),
			                   sm.by.data(), sm.difference_from.data(), complete.data());
		if (!out.empty()) out.append(" ");
		out.append(s);
	}
	if (out.empty()) return out;
	String note("Difference smooths: ");
	note.append(out);
	return note;
}

SmoothTermKey smooth_term_key(const Model::SmoothResult &sm)
{
	SmoothTermKey key;
	key.by = sm.by;
	key.difference_from = sm.difference_from;
	key.by_numeric = sm.by_numeric;
	key.random_effect = (sm.basis == "re" || sm.basis_data.type == "re");
	key.factor_smooth = sm.is_factor_smooth();
	key.factor = sm.factor;
	key.variable = sm.variable;
	if (!sm.by.empty() && (!key.random_effect || key.factor_smooth) && !key.by_numeric)
	{
		// By-factor slice: fitting.cpp labels it "<x>:<level>", and the basis
		// records x itself. The label is split after x: a level may contain
		// ':' ("i:"), and so may a quoted covariate name ('a:b'). Models saved
		// before x was recorded fall back to the first ':', right for any
		// level, wrong only for a covariate whose name contains ':'.
		intptr_t pos = -1;
		const String &x = sm.basis_data.variable;
		if (!x.empty() && x.size() < sm.variable.size() && std::string_view(sm.variable.data(), (size_t) x.size()) ==
		    std::string_view(x.data(), (size_t) x.size()) && sm.variable.data()[x.size()] == ':')
		{
			pos = x.size();
		}
		for (intptr_t i = 0; pos < 0 && i < (intptr_t) sm.variable.size(); i++)
		{
			if (sm.variable.data()[i] == ':') { pos = i; break; }
		}
		if (pos >= 0)
		{
			key.variable = String(sm.variable.data(), pos);
			key.level = String(sm.variable.data() + pos + 1, (intptr_t) sm.variable.size() - pos - 1);
		}
	}
	if (sm.is_tensor())
	{
		// fitting.cpp labels a te() term with its margins joined by ','.
		intptr_t start = 0, n = key.variable.size();
		const char *p = key.variable.data();
		for (intptr_t i = 0; i <= n; i++)
		{
			if (i == n || p[i] == ',')
			{
				key.margins.append(String(p + start, i - start));
				start = i + 1;
			}
		}
	}
	return key;
}


// =====================================================================
// Public: predict_at_training
// =====================================================================

PredictResult predict_at_training(const Model &model, const PredictOptions &opts)
{
	PredictResult out;

	String err = validate_scope(model, opts);
	if (!err.empty()) { out.error = err; return out; }

	if (model.beta.empty()) {
		out.error = String("model has no fitted coefficients.");
		return out;
	}
	if (!model.has_vcov()) {
		out.error = String("model has no vcov; cannot compute SE.");
		return out;
	}
	if (model.X.empty()) {
		out.error = String(
			"predict(model) is unavailable because the design matrix is not "
			"persisted across save/load. Call predict(model, newdata) instead, "
			"passing the dataset the model was fit on (or any dataset with the "
			"same predictor columns).");
		return out;
	}

	intptr_t p = model.beta.size();
	intptr_t n = model.X.nrow();

	if (model.X.ncol() != p) {
		out.error = String::format(
			"the design matrix has %d columns but the model has %d coefficients",
			(int) model.X.ncol(), (int) p);
		return out;
	}
	if (model.fitted.size() != n) {
		out.error = String::format(
			"the design matrix has %d rows but the model has %d fitted values",
			(int) n, (int) model.fitted.size());
		return out;
	}

	// η̂_i = x_i · β, SE_η̂_i = sqrt(x_i' V x_i).
	// Phonometrica Array<double> 2D storage is column-major (see vcov_view
	// for the reasoning), so a plain default Eigen Map of model.X gives an
	// n×p matrix whose row(i) is the i-th observation's design row.
	auto V = vcov_view(model, p);
	auto beta = beta_view(model);

	// Resolve random-effects groups for conditional prediction. At the rows
	// of the fit, the level and the random-effects design of each row are
	// the stored `indices` and `Z_design` (saved with an analysis; they are
	// rebuilt on reload for analyses saved before they were).
	std::vector<REGroupSpec> re_specs;
	{
		String re_err;
		if (!resolve_re_groups(model, opts, /*col_idx=*/nullptr, re_specs, re_err)) {
			out.error = re_err;
			return out;
		}
	}
	if (!re_specs.empty())
	{
		for (auto &spec : re_specs) {
			auto &re = model.random_effects[spec.group_idx];
			if ((intptr_t) re.indices.size() != n || (intptr_t) re.Z_design.size() != n * re.nterms) {
				out.error = String::format(
					"conditional prediction at the rows of the fit needs the "
					"level of each row in the group '%s', which this model does "
					"not have (an analysis saved by an earlier version): call "
					"predict(model, data) with the data the model was fitted on, "
					"or refit the model.",
					std::string(re.group_name.data(), (size_t) re.group_name.size()).c_str());
				return out;
			}
		}
	}

	// The offset at the rows of the fit (audit A7-F3): predict(model) is then
	// the fitted values, as in R. A model saved before the offset was
	// recorded cannot be predicted at its rows.
	bool has_offset = false;
	try
	{
		has_offset = !model.formula.empty() && Formula::parse(model.formula).has_offset();
	}
	catch (std::exception &e)
	{
		out.error = String::format("could not parse the model's formula: %s", e.what());
		return out;
	}
	if (has_offset && model.offset.size() != n)
	{
		out.error = String("the values of the offset at the rows of the fit are not available (the model was saved by "
		                   "an earlier version): call predict(model, newdata) with the data the model was fitted on, "
		                   "or refit the model.");
		return out;
	}

	std::vector<double> eta((size_t) n, 0.0);
	std::vector<double> se((size_t) n, 0.0);
	std::vector<double> df((size_t) n, std::numeric_limits<double>::infinity());

	Eigen::Map<const Eigen::MatrixXd> Xmap(model.X.data(), n, p);

	// Columns of random-effect smooths excluded by opts.re_smooths.
	std::vector<intptr_t> excluded_cols;
	for (intptr_t k = 0; k < model.smooth_terms.size(); k++)
	{
		auto &sm = model.smooth_terms[k];
		if (smooth_included(sm, opts)) continue;
		for (intptr_t j = 0; j < sm.col_count; j++)
			excluded_cols.push_back(sm.col_start + j);
	}

	// Bayesian fits: the interval of each population-level row from the
	// posterior of the coefficient table (audit A7-F9).
	const bool bayes = model.is_bayesian();
	std::vector<std::pair<double, double>> bounds(bayes ? (size_t) n : 0,
	                                              { std::nan(""), std::nan("") });
	std::vector<double> response(bounds.size(), std::nan(""));   // the posterior mean of the response

	// Conditional prediction: the rows, for their prediction-error variance.
	const bool conditional = !re_specs.empty();
	ConditionalRows crows;
	std::vector<intptr_t> cidx;
	if (conditional)
	{
		const intptr_t G = model.random_effects.size();
		crows.X.resize(n, p);
		crows.level.assign((size_t) G, std::vector<intptr_t>((size_t) n, -1));
		crows.Z.resize((size_t) G);
		for (intptr_t g = 0; g < G; g++) crows.Z[(size_t) g] = Eigen::MatrixXd::Zero(n, model.random_effects[g].nterms);
	}

	for (intptr_t i = 0; i < n; i++)
	{
		// .row(i) returns a row expression; .transpose() makes it a column
		// vector for dot/matrix-vector ops.
		Eigen::VectorXd xi = Xmap.row(i).transpose();
		for (intptr_t c : excluded_cols) xi[c] = 0.0;
		double eta_row = xi.dot(beta);

		// Conditional prediction: add Σ_g z_i(g)' u(g, level_i(g)), with the
		// stored random-effects design and level of the row (the same as
		// predict_at at the rows of the fit).
		for (auto &spec : re_specs) {
			auto &re = model.random_effects[spec.group_idx];
			intptr_t L = re.indices[(size_t) i];  // 0-based already
			double zu = 0.0;
			for (intptr_t t = 0; t < spec.nterms; t++) {
				const double z = re.Z_design[(size_t) (i * spec.nterms + t)];
				zu += z * re.conditional_modes[L * spec.nterms + t];
				crows.Z[(size_t) spec.group_idx](i, t) = z;
			}
			crows.level[(size_t) spec.group_idx][(size_t) i] = L;
			eta_row += zu;
		}

		if (has_offset) eta_row += model.offset[i];

		eta[(size_t) i] = eta_row;
		if (conditional)
		{
			crows.X.row(i) = xi.head(p).transpose();
			cidx.push_back(i);
		}
		else
		{
			double q = xi.dot(V * xi);
			se[(size_t) i] = (q > 0) ? std::sqrt(q) : 0.0;
			df[(size_t) i] = prediction_df(model, xi.data(), xi.size());
			if (bayes)
			{
				const double off = has_offset ? model.offset[i] : 0.0;
				auto lp = posthoc_linear_posterior(model, xi.data(), p, opts.ci_level, &off);
				bounds[(size_t) i] = { lp.lower + off, lp.upper + off };
				response[(size_t) i] = lp.response_mean;
			}
		}
	}
	if (conditional)
	{
		String err;
		if (!conditional_se(model, cidx, crows, se, df, err))
		{
			out.error = err;
			return out;
		}
	}

	assemble_ci(model, opts, eta, se, df, out, bayes ? &bounds : nullptr, bayes ? &response : nullptr);
	out.ok = true;
	return out;
}


// =====================================================================
// Public: predict_at(model, newdata, opts)
// =====================================================================

PredictResult predict_at(const Model &model, const DataTable &newdata,
                         const PredictOptions &opts)
{
	PredictResult out;

	String err = validate_scope(model, opts);
	if (!err.empty()) { out.error = err; return out; }

	if (model.beta.empty()) {
		out.error = String("model has no fitted coefficients.");
		return out;
	}
	if (!model.has_vcov()) {
		out.error = String("model has no vcov; cannot compute SE.");
		return out;
	}
	if (model.formula.empty()) {
		out.error = String("model has no formula stored.");
		return out;
	}

	Formula formula;
	try
	{
		formula = Formula::parse(model.formula);
	}
	catch (std::exception &e)
	{
		out.error = String::format("could not parse the model's formula: %s", e.what());
		return out;
	}

	// Map predictor names → newdata column indices (0-based; -1 = missing).
	// We allow newdata to omit columns that are not in the formula; we
	// only require columns for variables that appear as predictors.
	std::map<String, intptr_t> col_idx;
	intptr_t nc = newdata.column_count();
	for (intptr_t j = 0; j < nc; j++)
	{
		col_idx[newdata.get_header(j)] = j;
	}

	// Verify every formula variable maps to a column in newdata. This is a
	// hard precondition error (not per-row NaN), since a missing column is
	// a structural mismatch rather than a data gap.
	auto require_col = [&](const String &name) -> intptr_t {
		auto it = col_idx.find(name);
		return (it == col_idx.end()) ? -1 : it->second;
	};
	for (intptr_t i = 0; i < formula.fixed.size(); i++)
	{
		auto &ft = formula.fixed[i];
		for (intptr_t j = 0; j < ft.variables.size(); j++)
		{
			if (require_col(ft.variables[j]) < 0) {
				out.error = String::format(
					"newdata is missing required column '%s'",
					std::string(ft.variables[j].data(), ft.variables[j].size()).c_str());
				return out;
			}
		}
	}
	for (intptr_t i = 0; i < formula.smooth.size(); i++)
	{
		auto &st = formula.smooth[i];
		const String &gname = st.is_factor_smooth() ? st.factor : st.variable;
		if ((st.basis == "re" || st.is_factor_smooth()) && (opts.re_smooths == "none"
		    || (opts.re_smooths != "all" && opts.re_smooths != gname)))
			continue; // excluded: its columns are not needed
		auto cov = st.covariates();
		if (st.is_factor_smooth()) cov.append(st.factor);
		for (intptr_t c = 0; c < cov.size(); c++)
		{
			if (require_col(cov[c]) < 0) {
				out.error = String::format(
					"newdata is missing required column '%s' (smooth)",
					std::string(cov[c].data(), cov[c].size()).c_str());
				return out;
			}
		}
		auto &by = formula.smooth[i].by;
		if (!by.empty() && require_col(by) < 0) {
			out.error = String::format(
				"newdata is missing required column '%s' (smooth by-variable)",
				std::string(by.data(), by.size()).c_str());
			return out;
		}
	}

	// The offset column (audit A7-F3): required, as a predictor is.
	intptr_t offset_col = -1;
	if (formula.has_offset())
	{
		offset_col = require_col(formula.offset);
		if (offset_col < 0) {
			out.error = String::format("newdata is missing the offset column '%s'",
			                           std::string(formula.offset.data(), formula.offset.size()).c_str());
			return out;
		}
	}

	intptr_t p = model.beta.size();

	// The parametric columns, rebuilt from the design (no coefficient name is
	// parsed), and the newdata column of each variable.
	std::unique_ptr<DesignLayout> layout;
	try
	{
		layout = std::make_unique<DesignLayout>(model);
	}
	catch (std::exception &e)
	{
		out.error = String(e.what());
		return out;
	}
	std::vector<intptr_t> var_col((size_t) layout->nvars(), -1);
	for (intptr_t v = 0; v < layout->nvars(); v++) var_col[(size_t) v] = require_col(layout->info(v).name);

	auto V = vcov_view(model, p);
	auto beta = beta_view(model);

	// Resolve random-effects groups for conditional prediction. Empty `re_specs`
	// means population-level (η = X·β with u=0); non-empty means we add Z·u
	// per row using saved BLUPs. The `col_idx` map is needed here so the row
	// loop can look up each row's grouping-factor cell.
	std::vector<REGroupSpec> re_specs;
	{
		String re_err;
		if (!resolve_re_groups(model, opts, &col_idx, re_specs, re_err)) {
			out.error = re_err;
			return out;
		}
	}

	intptr_t n_new = newdata.row_count();
	std::vector<double> eta((size_t) n_new, std::nan(""));
	std::vector<double> se((size_t) n_new, std::nan(""));

	std::vector<double> df((size_t) n_new, std::nan(""));

	std::vector<double> x_row;
	std::vector<DesignLayout::Value> values;

	// Bayesian fits: the interval of each population-level row from the
	// posterior of the coefficient table (audit A7-F9).
	const bool bayes = model.is_bayesian();
	std::vector<std::pair<double, double>> bounds(bayes ? (size_t) n_new : 0,
	                                              { std::nan(""), std::nan("") });
	std::vector<double> response(bounds.size(), std::nan(""));   // the posterior mean of the response

	// Conditional prediction: the rows that can be predicted, for their
	// prediction-error variance (per group: the levels and z rows, row-major).
	const bool conditional = !re_specs.empty();
	std::vector<intptr_t> cidx;
	std::vector<double> crow_x;
	std::vector<std::vector<intptr_t>> crow_level((size_t) model.random_effects.size());
	std::vector<std::vector<double>> crow_z((size_t) model.random_effects.size());
	std::vector<DesignLayout::Value> re_values;
	std::vector<double> z_row;
	intptr_t n_unseen_level = 0;
	String first_unseen_level;

	for (intptr_t row = 0; row < n_new; row++)
	{
		x_row.assign((size_t) p, 0.0);
		String row_error;

		bool ok = build_param_row(newdata, row, *layout, var_col, values, x_row, row_error);
		double offset_value = 0.0;
		if (ok && offset_col >= 0)
		{
			// A missing or non-numeric offset makes the row unpredictable, as a
			// predictor does.
			DesignLayout::Value ov;
			Model::VariableInfo oi;
			oi.name = formula.offset;
			oi.numeric = true;
			ok = read_row_value(newdata, row, offset_col, oi, ov, row_error);
			offset_value = ov.x;
		}
		if (ok && !model.smooth_terms.empty()) {
			ok = build_smooth_row(newdata, row, model, opts, col_idx, x_row, row_error);
		}
		if (!ok && row_error.starts_with("unseen level '"))
		{
			// A level of a factor (a parametric term or the by-factor of a
			// smooth) not seen in the fit: noted once for the result.
			if (n_unseen_level++ == 0) first_unseen_level = row_error;
		}
		if (!ok)
		{
			// Per-row failures (missing values, unseen levels, non-numeric
			// cells in numeric predictors) emit NaN. Hard structural errors
			// (missing columns, unparseable formula) were caught above and
			// returned eagerly. An unseen level here is a per-row event, not a
			// structural one: the column exists, but this row has a value not
			// seen at fit time.
			eta[(size_t) row] = std::nan("");
			se[(size_t) row] = std::nan("");
			continue;
		}

		Eigen::Map<const Eigen::VectorXd> xv(x_row.data(), p);
		double eta_row = xv.dot(beta);

		// Conditional prediction: add Σ_g z_row(g)' u(g, level of the row),
		// z_row(g) built from the group's random term (audit A7-F11). A
		// missing cell or a level not seen at fit time gives NaN.
		bool re_ok = true;
		for (auto &spec : re_specs)
		{
			auto &re = model.random_effects[spec.group_idx];
			intptr_t L = -1;
			if (!re_row(newdata, row, spec, L, re_values, z_row)) { re_ok = false; break; }
			double zu = 0.0;
			for (intptr_t t = 0; t < spec.nterms; t++) zu += z_row[(size_t) t] * re.conditional_modes[L * spec.nterms + t];
			eta_row += zu;
			if (conditional)
			{
				crow_level[(size_t) spec.group_idx].push_back(L);
				crow_z[(size_t) spec.group_idx].insert(crow_z[(size_t) spec.group_idx].end(), z_row.begin(), z_row.end());
			}
		}
		if (!re_ok) {
			// Undo the entries of the groups already read for this row.
			for (auto &spec : re_specs)
			{
				auto &lv = crow_level[(size_t) spec.group_idx];
				if ((intptr_t) lv.size() > (intptr_t) cidx.size())
				{
					lv.pop_back();
					auto &zz = crow_z[(size_t) spec.group_idx];
					zz.resize(zz.size() - (size_t) spec.nterms);
				}
			}
			eta[(size_t) row] = std::nan("");
			se[(size_t) row] = std::nan("");
			continue;
		}

		eta[(size_t) row] = eta_row + offset_value;
		if (conditional)
		{
			cidx.push_back(row);
			crow_x.insert(crow_x.end(), x_row.begin(), x_row.begin() + model.nfixed);
		}
		else
		{
			double q = xv.dot(V * xv);
			se[(size_t) row] = (q > 0) ? std::sqrt(q) : 0.0;
			df[(size_t) row] = prediction_df(model, x_row.data(), (intptr_t) x_row.size());
			if (bayes)
			{
				auto lp = posthoc_linear_posterior(model, x_row.data(), p, opts.ci_level, &offset_value);
				bounds[(size_t) row] = { lp.lower + offset_value, lp.upper + offset_value };
				response[(size_t) row] = lp.response_mean;
			}
		}
	}

	if (conditional)
	{
		// The rows that could be predicted, for their prediction-error
		// variance (audit A7-F6); the groups left out by re_form have level
		// −1 and z = 0.
		const intptr_t G = model.random_effects.size(), m = (intptr_t) cidx.size(), pf = model.nfixed;
		ConditionalRows crows;
		crows.X.resize(m, pf);
		for (intptr_t i = 0; i < m; i++)
			for (intptr_t j = 0; j < pf; j++) crows.X(i, j) = crow_x[(size_t) (i * pf + j)];
		crows.level.assign((size_t) G, std::vector<intptr_t>((size_t) m, -1));
		crows.Z.resize((size_t) G);
		for (intptr_t g = 0; g < G; g++)
		{
			const intptr_t q = model.random_effects[g].nterms;
			crows.Z[(size_t) g] = Eigen::MatrixXd::Zero(m, q);
			if (crow_level[(size_t) g].empty()) continue;
			crows.level[(size_t) g] = crow_level[(size_t) g];
			for (intptr_t i = 0; i < m; i++)
				for (intptr_t t = 0; t < q; t++) crows.Z[(size_t) g](i, t) = crow_z[(size_t) g][(size_t) (i * q + t)];
		}
		String err;
		if (!conditional_se(model, cidx, crows, se, df, err))
		{
			out.error = err;
			return out;
		}
	}

	assemble_ci(model, opts, eta, se, df, out, bayes ? &bounds : nullptr, bayes ? &response : nullptr);
	if (n_unseen_level > 0)
	{
		// "unseen level 'C' for variable 'c'" (or "for by-variable 'c'")
		out.note = String::format("%ld row%s of the new data could not be predicted (NaN), the first for an %s: only "
		                          "the levels seen in the fit can be predicted.", (long) n_unseen_level,
		                          n_unseen_level > 1 ? "s" : "", first_unseen_level.data());
	}
	out.ok = true;
	return out;
}

// =====================================================================
// DesignLayout
// =====================================================================

DesignLayout::DesignLayout(const Model &model)
{
	if (model.formula.empty()) throw error("The model has no formula stored");
	Formula formula;
	try
	{
		formula = Formula::parse(model.formula);
	}
	catch (std::exception &e)
	{
		throw error("Could not parse the model's formula: %", e.what());
	}
	auto names = build(model, formula.fixed, formula.intercept);

	intptr_t parametric = parametric_end_of(model);
	if (model.nfixed > 0 && model.nfixed < parametric) parametric = model.nfixed;
	if (m_ncol != parametric || model.coef_names.size() < m_ncol)
	{
		throw error("The formula of the model gives % parametric columns, but the model has %: refit the model",
		            m_ncol, parametric);
	}
	for (intptr_t j = 0; j < m_ncol; j++)
	{
		if (names[j] != model.coef_names[j])
		{
			throw error("Column % of the model is '%', but its formula gives '%' there (the model may have been saved "
			            "by an earlier version): refit the model", j + 1, model.coef_names[j], names[j]);
		}
	}
}


DesignLayout::DesignLayout(const Model &model, intptr_t group)
{
	if (model.formula.empty()) throw error("The model has no formula stored");
	Formula formula;
	try
	{
		formula = Formula::parse(model.formula);
	}
	catch (std::exception &e)
	{
		throw error("Could not parse the model's formula: %", e.what());
	}
	if (group < 0 || group >= model.random_effects.size() || formula.random.size() != model.random_effects.size())
	{
		throw error("The random-effects terms of the formula do not match those of the fit: refit the model");
	}
	auto &rt = formula.random[group];
	auto &re = model.random_effects[group];
	auto names = build(model, rt.slopes, rt.intercept);
	bool same = (names.size() == re.term_names.size()) && (m_ncol == re.nterms);
	for (intptr_t j = 0; same && j < names.size(); j++) same = (names[j] == re.term_names[j]);
	if (!same)
	{
		throw error("The random-effects term % of the formula does not give the columns of the fit (the model may have "
		            "been saved by an earlier version): refit the model", rt.to_string());
	}
}


Array<String> DesignLayout::build(const Model &model, const Array<FixedTerm> &terms, bool intercept)
{
	m_intercept = intercept;

	// The variables of the terms, in order of first appearance: those of the
	// fixed part, then those recorded for random slopes alone.
	auto lookup = [&](const String &name) -> const Model::VariableInfo * {
		if (auto *vi = find_variable_info(model, name)) return vi;
		for (intptr_t i = 0; i < model.random_variable_info.size(); i++)
			if (model.random_variable_info[i].name == name) return &model.random_variable_info[i];
		return nullptr;
	};
	auto var_index = [&](const String &name) -> intptr_t {
		for (size_t v = 0; v < m_info.size(); v++)
			if (m_info[v]->name == name) return (intptr_t) v;
		auto *vi = lookup(name);
		if (!vi) {
			throw error("The model has no stored information on the variable '%' of its formula: refit the model",
			            name);
		}
		if (!vi->numeric && vi->levels.size() < 2)
			throw error("The stored levels of the factor '%' are incomplete: refit the model", name);
		m_info.push_back(vi);
		return (intptr_t) m_info.size() - 1;
	};
	for (intptr_t i = 0; i < terms.size(); i++)
		for (intptr_t j = 0; j < terms[i].variables.size(); j++) var_index(terms[i].variables[j]);

	auto coding = full_dummy_coding(terms, intercept, [&](const String &v) {
		auto *vi = lookup(v);
		return vi && !vi->numeric;
	});

	// The columns, and their names built as fitting.cpp builds them, for
	// the consistency check of the caller.
	Array<String> names;
	intptr_t col = 0;
	if (m_intercept)
	{
		names.append(String("Intercept"));
		col = 1;
	}
	for (intptr_t i = 0; i < terms.size(); i++)
	{
		auto &ft = terms[i];
		Term term;
		term.col_start = col;
		Array<String> term_names;
		term_names.append(String());
		for (intptr_t j = 0; j < ft.variables.size(); j++)
		{
			intptr_t v = var_index(ft.variables[j]);
			term.vars.push_back(v);
			const bool full = coding[(size_t) i][(size_t) j];
			term.full.push_back(full);
			auto &vi = *m_info[(size_t) v];
			Array<String> comp;
			if (vi.numeric)
			{
				comp.append(vi.name);
			}
			else
			{
				for (intptr_t k = full ? 0 : 1; k < vi.levels.size(); k++)
				{
					comp.append(factor_column_name(vi.name, vi.levels[k], vi.sum_contrasts && !full));
				}
			}
			Array<String> crossed;
			for (intptr_t a = 0; a < term_names.size(); a++)
			{
				for (intptr_t b = 0; b < comp.size(); b++)
				{
					String n = term_names[a];
					if (j > 0) n.append(":");
					n.append(comp[b]);
					crossed.append(std::move(n));
				}
			}
			term_names = std::move(crossed);
		}
		term.ncol = term_names.size();
		col += term.ncol;
		for (intptr_t k = 0; k < term_names.size(); k++) names.append(term_names[k]);
		m_terms.push_back(std::move(term));
	}
	m_ncol = col;
	return names;
}


intptr_t DesignLayout::index_of(const String &name) const
{
	for (size_t v = 0; v < m_info.size(); v++)
		if (m_info[v]->name == name) return (intptr_t) v;
	return -1;
}


intptr_t DesignLayout::main_effect_column(intptr_t v) const
{
	if (v < 0 || !m_info[(size_t) v]->numeric) return -1;
	for (auto &t : m_terms)
		if (t.vars.size() == 1 && t.vars[0] == v) return t.col_start;
	return -1;
}


bool DesignLayout::interacts(intptr_t a, intptr_t b) const
{
	for (auto &t : m_terms)
	{
		bool has_a = std::find(t.vars.begin(), t.vars.end(), a) != t.vars.end();
		bool has_b = std::find(t.vars.begin(), t.vars.end(), b) != t.vars.end();
		if (has_a && has_b && (a == b || t.vars.size() > 1)) return true;
	}
	return false;
}


std::vector<std::vector<intptr_t>> DesignLayout::term_variables() const
{
	std::vector<std::vector<intptr_t>> out;
	for (auto &t : m_terms) out.push_back(t.vars);
	return out;
}


std::vector<std::pair<intptr_t, intptr_t>> DesignLayout::term_columns() const
{
	std::vector<std::pair<intptr_t, intptr_t>> out;
	for (auto &t : m_terms) out.emplace_back(t.col_start, t.ncol);
	return out;
}


bool DesignLayout::has_contrasts(intptr_t v) const
{
	if (m_info[(size_t) v]->numeric) return false;
	for (auto &t : m_terms)
		for (size_t j = 0; j < t.vars.size(); j++)
			if (t.vars[j] == v && !t.full[j]) return true;
	return false;
}


void DesignLayout::row(const std::vector<Value> &values, double *out, intptr_t deriv) const
{
	intptr_t col = 0;
	if (m_intercept) out[col++] = (deriv >= 0) ? 0.0 : 1.0;

	std::vector<double> acc, next;
	for (auto &t : m_terms)
	{
		const bool involves = deriv < 0 || std::find(t.vars.begin(), t.vars.end(), deriv) != t.vars.end();
		if (!involves)
		{
			for (intptr_t k = 0; k < t.ncol; k++) out[col + k] = 0.0;
			col += t.ncol;
			continue;
		}
		// Products of the components, the first varying slowest, as
		// build_interaction() in fitting.cpp.
		for (size_t j = 0; j < t.vars.size(); j++)
		{
			const intptr_t v = t.vars[j];
			auto &vi = *m_info[(size_t) v];
			auto &val = values[(size_t) v];
			next.clear();
			if (vi.numeric)
			{
				const double c = (v == deriv) ? 1.0 : val.x;
				if (j == 0) next.push_back(c);
				else for (double a : acc) next.push_back(a * c);
			}
			else
			{
				const size_t from = t.full[j] ? 0 : 1;
				// Sum contrasts: the weight of a level minus that of the reference level.
				const bool sum = vi.sum_contrasts && !t.full[j] && !val.w.empty();
				auto weight = [&](size_t k) { return sum ? val.w[k] - val.w[0] : val.w[k]; };
				if (j == 0)
				{
					for (size_t k = from; k < val.w.size(); k++) next.push_back(weight(k));
				}
				else
				{
					for (double a : acc)
						for (size_t k = from; k < val.w.size(); k++) next.push_back(a * weight(k));
				}
			}
			acc.swap(next);
		}
		for (intptr_t k = 0; k < t.ncol; k++) out[col + k] = acc[(size_t) k];
		col += t.ncol;
	}
}


double offset_reference_value(const Model &model)
{
	if (model.formula.empty() || !Formula::parse(model.formula).has_offset())
		return std::numeric_limits<double>::quiet_NaN();
	if (std::isfinite(model.offset_mean)) return model.offset_mean;
	if (model.offset.size() > 0)
	{
		double sum = 0.0;
		for (intptr_t i = 0; i < model.offset.size(); i++) sum += model.offset[i];
		return sum / double(model.offset.size());
	}
	throw error("The values of the offset of this model were not saved (the analysis was saved by an earlier version): "
	            "refit the model");
}

} // namespace phonometrica::stats
