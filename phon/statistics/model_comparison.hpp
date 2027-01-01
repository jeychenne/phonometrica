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
 * Created: 03/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: ANOVA-style likelihood ratio test for comparing nested models.                                             *
 *          When models are not nested, issues a warning and suggests using AIC/BIC instead.                           *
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

#ifndef PHONOMETRICA_MODEL_COMPARISON_HPP
#define PHONOMETRICA_MODEL_COMPARISON_HPP

#include <algorithm>
#include <vector>
#include <phon/string.hpp>
#include <phon/statistics/model.hpp>
#include <phon/statistics/formula.hpp>

namespace phonometrica::stats {

// Why a pair of models has, or does not have, a likelihood ratio test.
enum class LrtStatus
{
	Tested,
	SameModel,           // the same model, possibly written differently
	NotNested,           // neither contains the other
	DifferentOffsets,
	DifferentFamilies,
	SmoothTerms,         // a model with smooth terms and a mixed model: no test (audit A6-F3)
	WorseFit,            // the larger model has the lower log-likelihood
	NoLogLik,            // a log-likelihood that is not a finite number
	NotComparable,       // different responses or different observations
	// Tests of ML scores (models with smooth terms; fix batch 28):
	EqualDf,             // as many degrees of freedom: the lower score is preferred, no test (as itsadug's compareML)
	WorseScore,          // the larger model has the worse (higher) ML score: the simpler one is preferred, no test
	DifferentRho,        // AR(1) residuals with different coefficients ρ
	DifferentSeries,     // AR(1) residuals with the same ρ, but other observations follow each other
	DifferentQuadrature  // two mixed models, the likelihood of one by quadrature and of the other by the Laplace approximation
};

// A few words for a table or a label, e.g. "not nested"; empty for Tested.
const char *lrt_status_text(LrtStatus status);


// Per-model summary row (for the information criteria table).
struct AnovaRow
{
	int original_index;    // 0-based index into the caller's model vector
	double npar;           // number of parameters that AIC and BIC count (Model::criterion_parameters)
	double loglik;         // log-likelihood
	double aic;
	double bic;
	double deviance;       // -2 * loglik
	// Models with smooth terms compared by their ML scores (fix batch 28), and
	// the fixed-effects models compared with them: the ML score (mgcv's
	// m$gcv.ubre under method = "ML", the negative log marginal likelihood;
	// −loglik for a model without smooth terms) and its degrees of freedom as
	// itsadug's compareML counts them. NaN otherwise.
	double ml_score = std::numeric_limits<double>::quiet_NaN();
	double ml_df = std::numeric_limits<double>::quiet_NaN();
};


// One pair of models and its likelihood ratio test.
struct AnovaPair
{
	int index_a;           // index into AnovaResult::rows (the simpler model)
	int index_b;           // index into AnovaResult::rows (the more complex model)
	double df_diff;        // npar_b - npar_a (a whole number when there is a test); ml_df_b - ml_df_a for a test of ML scores
	double chisq;          // LRT chi-squared statistic, or 2 (score_a - score_b) (NaN without a test)
	double p_value;        // p-value from chi-squared distribution (NaN without a test)
	// The test is on ML scores (itsadug's compareML) rather than on log-likelihoods.
	bool ml_scores = false;
	LrtStatus status;      // why there is no test
	// False when the terms of the simpler model do not all appear in the
	// larger one and the designs could not settle the question (no design
	// stored, or random effects written with other grouping factors): the test
	// is given with a warning.
	bool nested;
	// False for a mixed model and a GAM with random smooths, whose AIC is
	// conditional on them, and for a family for counts or 0/1 responses and a
	// family for a continuous response (a probability and a density): their
	// criteria are not on the same scale.
	bool same_scale;
};


// Result of an ANOVA model comparison.
struct AnovaResult
{
	std::vector<AnovaRow> rows;     // one per model, sorted by npar ascending
	std::vector<AnovaPair> pairs;   // every pair of models

	// Warnings accumulated during the comparison (empty if everything is fine).
	// Each entry is a human-readable sentence.
	std::vector<String> warnings;

	// Notes on how the comparison was made (e.g. models fitted by REML that
	// were refitted by ML for it), one sentence each.
	std::vector<String> notes;

	// False when the models predict different responses: nothing about them can then be compared.
	bool same_response = true;

	// False when the models were not fitted to the same observations (missing
	// values in a variable of one of them, most often): the criteria are given,
	// no difference, test or verdict. data_message says how they differ; it is
	// the error of the script function compare().
	bool same_data = true;
	String data_message;

	bool comparable() const { return same_response && same_data; }
	bool has_tests() const;
	bool has_warnings() const { return !warnings.empty(); }
};


// Compare two or more fitted models using pairwise likelihood ratio tests.
//
// Models are sorted by number of parameters (smallest first). Every pair
// (i, j) with i < j gets a test unless (AnovaPair::status, and a message in
// `warnings` or `notes`):
//   - the models predict different responses or were not fitted to the same
//     observations (see same_data);
//   - one of them has smooth terms and the other random effects (1 | g): AIC
//     counts the total EDF, which is the number of parameters shown here. A
//     test on log-likelihoods with parametric coefficients as degrees of
//     freedom rejected a true null hypothesis in a third of the cases or more
//     (audit A6-F3), and none is given between models with smooth terms.
//     Models with smooth terms (and a model with smooth terms and one with
//     fixed effects only) are compared by their ML scores instead, as
//     itsadug's compareML does (fix batch 28): chi-square on twice the
//     difference of the scores, with as many degrees of freedom as the
//     difference in compareML's count (smoothing parameters, parametric
//     coefficients and unpenalized dimensions of the smooths). Models whose
//     smoothing parameters were selected by REML or GCV are refitted by ML
//     first (from what is stored with a fit of this session; a model loaded
//     from a saved analysis makes the comparison an error), and a note says
//     so. No test, as compareML, when the counts are equal (EqualDf) or the
//     larger model has the worse score (WorseScore); unlike compareML, none
//     either for models that are not nested (when their design matrices show
//     it) or whose AR(1) coefficients or series differ (DifferentRho,
//     DifferentSeries);
//   - they have different families or offsets;
//   - they are not nested: the fixed part of the simpler model is compared
//     with that of the larger one through the column spaces of their design
//     matrices when both are stored, through the terms of the formulas
//     otherwise; the random parts are compared through their terms, and, when
//     these differ, through the covariances that they give to the
//     observations: a covariance of the simpler model that no combination of
//     those of the larger one gives shows that they are not nested. A pair
//     that fails only a check of the terms keeps its test, with a warning;
//   - the larger model has the lower log-likelihood (by more than rounding),
//     or a log-likelihood is not finite.
//
// REML fits (audit A3a-F4: REML is the default for Gaussian mixed models).
// Their criteria are comparable only between models with the same fixed
// effects: a set of REML fits whose fixed effects are the same is compared
// by its REML criteria. Otherwise (fixed effects that differ, or REML and ML
// fits together) every REML fit is refitted by ML from the data stored with
// it, as lme4's anova() does, the table shows the ML fits, and a note says
// so; a REML fit whose data are not stored (loaded from a saved analysis)
// makes the comparison an error that tells the user to refit it with ML.
//
// The models vector must contain at least 2 entries.
// The optional `labels` vector provides 0-based model indices for display in
// warnings and table labels (e.g. {0, 2, 4} if only those models are being
// compared). If empty, models are labelled 1, 2, 3, ... in input order.
AnovaResult anova_compare(const std::vector<const Model *> &models,
                          const std::vector<int> &labels = {});


// Symbolic nestedness check between two parsed formulas.
// Returns true if `small` appears to be nested within `large`, i.e. every term
// in `small` also appears in `large`, with the same offset. This is a
// formula-level check; it does not inspect the actual design matrices (which
// anova_compare does when it has them), so that it misses models written
// differently (y ~ a in y ~ 0 + a + z).
bool formulas_nested(const Formula &small, const Formula &large);


// =====================================================================
// Bayesian model comparison (WAIC + Bayes factors)
// =====================================================================

// Per-model summary row for Bayesian comparison.
struct WaicRow
{
	int original_index;    // 0-based index into the caller's model vector
	double npar;           // number of parameters (Model::criterion_parameters)
	double loglik;         // log-likelihood at mode
	double log_marginal;   // log marginal likelihood (NaN if unavailable)
	double waic;
	double p_waic;
	double lppd;
	double loo_ic;         // PSIS-LOO IC (NaN if unavailable)
	double p_loo;
};


// The Monte Carlo standard error of LOO-IC (Model::mcse_loo) from which the
// summaries of a model show it.
inline constexpr double LOO_ERROR_SHOWN = 0.5;


// One pairwise comparison (WAIC, LOO and Bayes factor). Model a is the one
// that comes first in the caller's vector, whatever the order of the rows, so
// that "a vs b" follows the order of the arguments (audit A6-F1).
struct WaicPair
{
	int index_a;           // index into BayesianCompareResult::rows
	int index_b;
	double delta_waic;     // WAIC_a - WAIC_b; negative favours model a
	double se_diff;        // SE from pointwise elpd differences (Vehtari et al. 2017)
	double delta_loo;      // LOO-IC_a - LOO-IC_b (NaN if LOO unavailable)
	double se_loo_diff;    // SE of ΔLOO-IC from pointwise elpd_loo differences
	double log_bf;         // log p(y|a) - log p(y|b); positive favours model a (NaN if undefined)
	double se_log_bf;      // its Monte Carlo standard error (+∞: unknown; NaN when log_bf is)
	bool se_is_approximate; // true if elpd_i was unavailable and SE is conservative
	bool se_loo_is_approximate;
	// False for a family for counts or 0/1 responses and a family for a
	// continuous response, as in AnovaPair: no difference and no Bayes factor.
	bool same_scale = true;
};


// Result of a Bayesian model comparison.
struct BayesianCompareResult
{
	std::vector<WaicRow> rows;   // sorted by WAIC ascending (best first); in the caller's order when a pair is not on the same scale
	std::vector<WaicPair> pairs; // every pair (i, j), i < j in the caller's order
	std::vector<String> warnings;
	std::vector<String> notes;   // how to read the comparison, one sentence each
	bool has_bayes_factors = false; // true if at least one pair has a Bayes factor
	bool has_loo = false;           // true if all models have LOO-IC
	bool same_response = true;      // false when the models predict different responses
	bool same_data = true;          // as in AnovaResult
	String data_message;

	bool comparable() const { return same_response && same_data; }
	// Whether every criterion is on the same scale, so that the models can be ranked together.
	bool same_scale() const { return std::all_of(pairs.begin(), pairs.end(), [](const WaicPair &p) { return p.same_scale; }); }
	bool has_warnings() const { return !warnings.empty(); }
};


// Compare two or more Bayesian models using WAIC, PSIS-LOO and (where they
// mean something) Bayes factors.
//
// The SE of ΔWAIC is computed from per-observation elpd differences (Vehtari,
// Gelman & Gabry 2017); falls back to conservative sqrt(se_a² + se_b²) if
// elpd_i is empty (e.g. model loaded from older file).
//
// A pair has no difference and no Bayes factor when the models predict
// different responses, were not fitted to the same observations, or have
// families for different kinds of responses (WaicPair::same_scale). It has no
// Bayes factor when a log marginal likelihood is missing, or when the parts
// of the smooths that their penalties leave free, whose prior is flat, are
// not the same in the two models: the factor would then depend on the unit of
// the response and on the basis of the smooths (audit A6-F11).
//
// The models vector must contain at least 2 entries, all Bayesian.
BayesianCompareResult bayesian_compare(const std::vector<const Model *> &models,
                                       const std::vector<int> &labels = {});


// =====================================================================
// Text
// =====================================================================

// What the script function compare() prints for two models, in the
// application and in the headless host. Throws when the models have different
// estimation methods or were not fitted to the same observations.
String format_comparison_text(const Model &m1, const Model &m2);

// The same for two or more models (the script function compare(models)). Throws as above.
String format_comparison_text(const std::vector<const Model *> &models);

// The log marginal likelihood of a Bayesian fit as the summaries print it:
// "-315.07", with " (Monte Carlo SE 0.03)" when it was computed by sampling
// and its error reaches the last digit printed, or " (Monte Carlo error
// unknown)" when the error could not be estimated (fix batch 24).
String format_log_marginal(const Model &model);

// The reliability of the LOO-IC and WAIC of a Bayesian fit, from its Pareto k
// values and pointwise p_WAIC: one or two lines, each ending with a newline
// and starting with `prefix`; empty for a model without them.
String format_loo_diagnostics(const Model &model, const String &prefix = String());

// The figures behind that text, for the interface.
struct LooDiagnostics
{
	intptr_t n = 0;              // observations with a Pareto k (0: the model has none)
	intptr_t k_above = 0;        // k above the threshold of loo, min(1 - 1/log10(S), 0.7)
	double k_threshold = 0;
	double k_max = 0;
	intptr_t p_waic_above = 0;   // pointwise p_WAIC above 0.4, as loo warns
	// WAIC and LOO computed without draws (mixed models; Model::loo_flagged):
	// the number of observations and of those flagged. n_flagged_of is 0 for
	// a model with draws.
	intptr_t n_flagged_of = 0;
	intptr_t flagged = 0;
};
LooDiagnostics loo_diagnostics(const Model &model);


} // namespace phonometrica::stats

#endif // PHONOMETRICA_MODEL_COMPARISON_HPP
