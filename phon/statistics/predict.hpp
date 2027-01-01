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
 * Purpose: predict() — produce fitted values, standard errors, and confidence/credible intervals from a fitted Model  *
 *          on training rows or new data.                                                                              *
 *                                                                                                                     *
 *          Supported scope:                                                                                           *
 *            - Fixed-effects models, all six families.                                                                *
 *            - Mixed-effects models: population-level prediction (re_form = "none", default), or conditional on the   *
 *              conditional modes of every grouping factor (re_form = "all") or of one (re_form = "<group>"; the      *
 *              others at 0), with the prediction-error variance of the conditional prediction as its variance       *
 *              (audit A7-F6) and the random-effects row of new data built from the random terms (A7-F11).            *
 *            - GAM smooths via persisted basis_data. By-factor smooths s(x, by=f): each level's block is the shared   *
 *              basis at x for rows of that level, zeros otherwise (an unseen level of f cannot be predicted).         *
 *              Random-effect smooths s(g, bs="re") and s(g, by=z, bs="re"), and random smooths s(x, g, bs="fs"):     *
 *              included by default, as in mgcv (re_smooths selects them); an unseen level of g gives the            *
 *              population-level prediction (random effect or curve = 0), as predict.gam does.                       *
 *            - The offset, if the formula has one: its value in the row (the stored values at the rows of the fit,   *
 *              the offset column of newdata otherwise) is added to the linear predictor, as R's predict() does.      *
 *            - Both Frequentist and Bayesian estimation. For Bayesian models, the same X·β / x'Vx arithmetic          *
 *              produces posterior mean and posterior SD because model.beta and model.vcov are populated with          *
 *              the posterior mean and posterior covariance. The interval is a credible interval from the posterior    *
 *              the coefficient table summarises (posthoc_linear_posterior, audit A7-F9); conditional predictions      *
 *              and models saved without their posterior use the normal approximation. The column names ("Fit",       *
 *              "SE fit", "CI lower", "CI upper") stay the same.                                                       *
 *            - Confidence/credible intervals only (no prediction intervals for new observations).                     *
 *                                                                                                                     *
 *          Quantile of the intervals (audit A7-F5): that of the estimated marginal means, row by row: t on n - p df  *
 *          for a Gaussian model without random effects, t on Satterthwaite's df of the row's linear function for a  *
 *          Gaussian mixed model, t on n - edf for a Gaussian model with smooth terms, the standard normal otherwise   *
 *          (Model::contrast_df). A conditional prediction of a Gaussian mixed model: t on Satterthwaite's df of its  *
 *          prediction-error variance (A7-F6).                                                                         *
 *                                                                                                                     *
 *          Documented refusals (clear errors when invoked):                                                           *
 *            - type = "pi" or "both": prediction intervals are not available.                                         *
 *            - re_form other than "none" on a model without random effects.                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PREDICT_HPP
#define PHONOMETRICA_PREDICT_HPP

#include <vector>
#include <phon/array.hpp>
#include <phon/string.hpp>
#include <phon/statistics/model.hpp>
#include <phon/statistics/formula.hpp>

namespace phonometrica {

class DataTable; // forward

namespace stats {

struct PredictOptions
{
	String type = "ci";          // "ci" only: prediction intervals ("pi", "both") are not available
	String scale = "response";   // "response" | "link"
	bool   bare = false;         // if true, drop echoed input columns
	double ci_level = 0.95;      // coverage probability for the CI

	// Mixed-effects: how to treat the random-effects contribution.
	//   "none" (default) — population-level prediction: η = X·β with u=0.
	//                      Variance from V_β alone. Matches what
	//                      ggpredict / predict.glmmTMB(re.form = NA) return.
	//   "all"            — conditional on the conditional modes (BLUPs) of
	//                      every grouping factor: η = X·β + Z·û.
	//   "<group>"        — conditional on the modes of that grouping factor
	//                      only; the others are set to 0 (a typical item).
	// The SE of a conditional prediction is the square root of its
	// prediction-error variance, Var(x'β̂ + z'û − x'β − z'u), from the joint
	// system of the fixed and random effects at the estimated variance
	// parameters (conditional_prediction_variance, mixed_model.hpp); its
	// interval uses t on Satterthwaite's df of that variance for frequentist
	// Gaussian models, the standard normal otherwise (audit A7-F6). The
	// random-effects row of each observation is built from the random terms
	// of the fit (DesignLayout(model, group), audit A7-F11).
	// Anything but "none" on a model without random effects is refused.
	String re_form = "none";

	// GAM random-effect smooths s(g, bs="re") [and s(g, by=z, bs="re")], and
	// random smooths s(x, g, bs=fs), named by their grouping factor g:
	// which ones contribute to the prediction.
	//   "all" (default) — all of them, as mgcv's predict.gam does. A row
	//                     whose level of g was not seen at fit time gets a
	//                     zero random effect (population level).
	//   "none"          — population-level prediction: every re smooth is
	//                     set to zero (predict.gam's `exclude`). Their
	//                     grouping and slope columns may be absent from
	//                     newdata.
	//   "<g>"           — only the re smooths whose grouping factor is g.
	String re_smooths = "all";

	// With re_form other than "none", a level of an included grouping factor
	// not seen at fit time gives a row of NaN (there is no allow_new_levels
	// option).
};

struct PredictResult
{
	bool ok = false;
	String error;

	// All vectors are length n_new (the number of rows in newdata, or
	// n_train when called without newdata). NaN at row i indicates a row
	// that could not be predicted (e.g. missing or non-parseable predictor).
	Array<double> fit;       // mean prediction (response or link scale per opts.scale); for a Bayesian fit, the
	                         // posterior mean of the response or of the linear predictor (audit 10)
	Array<double> se_fit;    // SE on the link scale
	Array<double> ci_lower;  // CI lower bound (transformed to response scale if requested)
	Array<double> ci_upper;  // CI upper bound (transformed to response scale if requested)

	// A short note for the user, empty if none: rows that could not be
	// predicted because their level of a factor (a parametric term, or the
	// by-factor of a smooth) was not seen in the fit (audit A4-F11, item 5).
	String note;
};

// How a Model::SmoothResult maps back onto the data: the covariate it is a
// function of, and for a by-factor slice (s(x, by=f), one SmoothResult per
// level of f) the level it belongs to. For a random-effect smooth
// s(g, bs="re"), `variable` is the grouping factor and `by` the optional
// numeric random-slope covariate.
struct SmoothTermKey
{
	String variable;            // covariate (x), or grouping factor (g) for "re";
	                            // for te(), the margins joined with ',' ("x,z")
	Array<String> margins;      // te(): the margin covariates; empty otherwise
	String by;                  // by-variable name, empty if none
	String level;               // by-factor level of this slice, empty otherwise
	String difference_from;     // difference smooths: the reference level of `by`, which has no slice
	bool random_effect = false; // bs="re"
	bool by_numeric = false;    // spline smooth with a numeric by-variable s(x, by=z): the term z·f(x)
	// A random smooth s(x, g, bs=fs): `variable` is x, `factor` is g, and for the
	// slice of a by-factor level, `by` and `level` are set as for other
	// by-factor smooths. It is a random effect, not a by-factor smooth of x:
	// is_by_factor() is false, and population curves leave it out.
	bool factor_smooth = false;
	String factor;

	bool is_by_factor() const { return !by.empty() && !random_effect && !by_numeric && !factor_smooth; }
	bool is_factor_smooth_slice() const { return factor_smooth && !by.empty(); }
	// Any random-effect smooth (s(g, bs=re) or s(x, g, bs=fs)).
	bool is_random() const { return random_effect || factor_smooth; }
	bool is_difference() const { return !difference_from.empty(); }

	// The numeric covariates of a spline smooth: the margins of a te(), the
	// variable of an s(). (Not meaningful for random-effect smooths.)
	Array<String> covariates() const
	{
		if (!margins.empty()) return margins;
		Array<String> v;
		v.append(variable);
		return v;
	}
};

SmoothTermKey smooth_term_key(const Model::SmoothResult &sm);

// The label of a smooth term in summaries, smooth_names and plots. A
// difference smooth (y ~ g + s(x) + s(x, by=g)) is spelled s(x):g[b-a], the
// difference between the curve of level b of g and that of the reference
// level a, as its coefficients (s(x):g[b-a].1, ...). A smooth with a numeric
// by-variable z is "s(x):z", as mgcv labels it. Otherwise "s(x)",
// "s(x:a)" for the slice of level a of an ordinary by-factor smooth,
// "s(g, bs=re)", "s(g):z" for a random slope, "te(x,z)", "s(x, g, bs=fs)" for a
// random smooth (":h[a]" or ":h[b-a]" appended for the slice of a by-factor level).
// Random smooths s(x, g, bs=fs): spell each term of `f` (the formula of
// `model`) as the version it was fitted with (xt=cr, m=1 or m=2), when its
// spelling would now select another version (a formula saved before the
// default changed, or before the thin plate versions existed). Returns true
// if a term was changed.
bool spell_random_smooths_as_fitted(Formula &f, const Model &model);

String smooth_term_label(const Model::SmoothResult &sm);

// The line that summaries print under the table of smooth terms of a model
// with difference smooths, one sentence per by-factor, e.g. "s(x):g[l-a]:
// the curve of level l of g minus that of the reference level a (the curve
// of a is s(x))." (or "..., on top of the curves of s(x, by=g)." when the
// complete smooth is itself a by-factor smooth); empty if the model has none.
String difference_smooth_note(const Model &model);

// The line that summaries print under the table of coefficients of a model
// with sum contrasts, one sentence per factor that has such columns in the
// fixed effects or in a random slope: "Sum contrasts: vowel[l-mean] is the
// deviation of level l ...". Empty for a model without sum contrasts.
String sum_contrast_note(const Model &model);

// The factors that are coded by sum contrasts in at least one term of the fixed
// effects or of the random slopes, with their implied level (the reference).
std::vector<std::pair<String, String>> sum_coded_factors(const Model &model);

// Predict at training rows, from model.X, model.offset and model.vcov, and
// for conditional prediction the per-row levels and random-effects design
// of every grouping factor. All of them are saved in .phon-analysis files
// (models saved before the offset was recorded need predict_at(model,
// newdata, opts)).
PredictResult predict_at_training(const Model &model, const PredictOptions &opts);

// Predict at new data rows. Replays the design (categorical lookup against
// saved variable_info, smooth basis evaluation against saved basis_data).
// The offset column, if the model has one, must be in newdata.
PredictResult predict_at(const Model &model, const DataTable &newdata,
                         const PredictOptions &opts);


// ─── The parametric design row ───────────────────────────────────────
//
// The columns of the parametric part of a fitted model's design matrix, in
// the order of the fit (fitting.cpp, build_design_matrix): the intercept,
// then each fixed term as written, a factor coded by one indicator column
// per level or by contrasts as R's margin rule decides (full_dummy_coding;
// treatment or sum contrasts, as VariableInfo::sum_contrasts tells), an interaction as the products of the columns of its
// variables, the last variable varying fastest. The layout is rebuilt from
// the formula and the levels stored in the model (model.formula, which
// Formula::to_string writes so that parsing it gives back the terms of the
// fit in their order and the variables of each interaction in theirs, for
// terms written in any order); no coefficient name is
// read to locate a column or to recover a factor or a level (audit A7-F1:
// splitting names on ':' and '[' misread levels such as "i:" or "CV:C").
// The constructor checks that the layout has the model's number of
// parametric columns and produces the model's own coefficient names (a
// consistency check by equality), and throws otherwise.
//
// Used by predict() for new data and by the reference grids of the
// estimated marginal means, contrasts and trends (emmeans.cpp).
class DesignLayout
{
public:
	explicit DesignLayout(const Model &model);

	// The columns of the random-effects design of grouping factor `group`
	// (model.random_effects[group], made from the random term at the same
	// position in the formula), built in the same way from the term's
	// intercept and slopes, as the fit builds them (audit A7-F11): a slope
	// with no fixed counterpart, a factor slope coded by contrasts or by one
	// column per level, an interaction. The variables are looked up in
	// variable_info, then in random_variable_info. The names it builds must
	// equal the group's term_names; it throws otherwise.
	DesignLayout(const Model &model, intptr_t group);

	// The value of a variable at one point of the design: a number for a
	// numeric variable; for a factor, a weight for each of its levels
	// (VariableInfo::levels, reference first): an indicator for an
	// observation, 1/k for each level to average over the factor with equal
	// weights (the reference grid of marginal means).
	struct Value
	{
		double x = 0;
		std::vector<double> w;
	};

	intptr_t ncol() const { return m_ncol; }
	bool has_intercept() const { return m_intercept; }

	// The variables of the fixed terms, in order of first appearance, with
	// their stored information.
	intptr_t nvars() const { return (intptr_t) m_info.size(); }
	const Model::VariableInfo &info(intptr_t v) const { return *m_info[(size_t) v]; }
	// Index of a variable of the fixed part, -1 if there is none by that name.
	intptr_t index_of(const String &name) const;
	// The column of the term made of the numeric variable v alone, -1 if the
	// formula has no such term.
	intptr_t main_effect_column(intptr_t v) const;
	// True if some term contains both variables (or the single variable a
	// with b == a).
	bool interacts(intptr_t a, intptr_t b) const;
	// True if the factor v is coded by k - 1 contrasts in some term.
	bool has_contrasts(intptr_t v) const;
	// The variables of each fixed term (indices of info()), in the order of
	// the formula; the intercept is not a term.
	std::vector<std::vector<intptr_t>> term_variables() const;
	// The first column of each fixed term and their number, in the same order.
	std::vector<std::pair<intptr_t, intptr_t>> term_columns() const;

	// The row at the given values (one per variable, in the order of
	// info()). With deriv >= 0 (the index of a numeric variable), the
	// derivative of the row with respect to that variable instead: 0 in the
	// columns that do not involve it, and its own factor replaced by 1.
	void row(const std::vector<Value> &values, double *out, intptr_t deriv = -1) const;

private:
	// Build the layout of `terms` (with an intercept column first if
	// `intercept`); the names of the columns are returned for the check.
	Array<String> build(const Model &model, const Array<FixedTerm> &terms, bool intercept);

	struct Term
	{
		std::vector<intptr_t> vars;  // indices into m_info
		std::vector<bool> full;      // factor coded by k indicator columns (true) or k - 1 contrasts
		intptr_t col_start = 0;
		intptr_t ncol = 0;
	};
	bool m_intercept = false;
	std::vector<Term> m_terms;
	std::vector<const Model::VariableInfo *> m_info;
	intptr_t m_ncol = 0;
};


// The offset of a model in the reference grid of marginal means and effect
// plots: the mean of the offset over the rows used in the fit, as emmeans
// holds it by default. NaN if the model has no offset; throws if it has one
// whose values were not saved (a model saved by an earlier version).
double offset_reference_value(const Model &model);

} // namespace stats
} // namespace phonometrica

#endif // PHONOMETRICA_PREDICT_HPP
