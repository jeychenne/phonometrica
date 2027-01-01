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
 * Purpose: fit a model from a Formula and a DataTable (Concordance or Dataset).                                       *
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

#ifndef PHONOMETRICA_FITTING_HPP
#define PHONOMETRICA_FITTING_HPP

#include <map>
#include <functional>
#include <stdexcept>
#include <phon/statistics/model.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/statistics/prior.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/application/data_table.hpp>

namespace phonometrica::stats {

// In the functions below, `coding` gives the reference levels and the contrasts
// of the factors (FactorCoding in formula.hpp); a table of reference levels
// converts to it.

// Progress callback for model fitting: receives (current_step, max_steps).
using FittingCallback = std::function<void(int, int)>;

//! Fit a model to data using a formula (frequentist).
//!
//! \param progress  optional callback for reporting fitting progress
Model fit(const DataTable &data, const Formula &formula, const String &family = "gaussian",
          const FactorCoding &coding = {},
          FittingCallback progress = nullptr,
          int max_iter = 200);

//! Fit a model to data using a formula (frequentist), with options.
//!
//! Options currently exposed: `method` (Method::ML default, Method::REML
//! opt-in for Gaussian LMMs). See FitOptions in mixed_model.hpp.
//!
//! \param progress  optional callback for reporting fitting progress
Model fit(const DataTable &data, const Formula &formula, const String &family,
          const FitOptions &opts,
          const FactorCoding &coding = {},
          FittingCallback progress = nullptr,
          int max_iter = 200);

//! Fit a model to data using a formula (Bayesian).
//! When a PriorSpec is provided, the model is fitted using INLA-style
//! approximate Bayesian inference. A default-constructed PriorSpec gives
//! weakly informative priors.
//!
//! \param progress  optional callback for reporting fitting progress
Model fit(const DataTable &data, const Formula &formula, const String &family,
          const PriorSpec &priors,
          const FactorCoding &coding = {},
          FittingCallback progress = nullptr,
          int max_iter = 200);

//! Thrown by fit() when the notice hook of the calling thread (FitNoticeScope) declined to go on.
struct FitCancelled : public std::runtime_error
{
	FitCancelled() : std::runtime_error("The fit was canceled.") { }
};

//! While an object of this class lives, a Bayesian fit on the calling thread whose integration over the
//! hyperparameters is likely to take long (many correlated random effects, fix batch 30), or whose priors of
//! the random effects, set by the user, meet a predictor far from zero, passes a notice
//! to `hook` before that integration starts; the hook returns false to cancel the fit, and fit() then
//! throws FitCancelled. Scripts print the notice; the analysis view asks whether to go on. Without a hook,
//! nothing is said before the fit (the model's warning still tells).
class FitNoticeScope
{
public:
	using Hook = std::function<bool(const String &)>;

	explicit FitNoticeScope(Hook hook);
	~FitNoticeScope();
	FitNoticeScope(const FitNoticeScope &) = delete;
	FitNoticeScope &operator=(const FitNoticeScope &) = delete;

private:
	Hook m_previous;
};

//! Reconstruct the design info (Z_design, indices, nterms) for a single random
//! term from source data. Mirrors what fit() does internally — provided so
//! that residual diagnostics on a model loaded from disk can rebuild the
//! design info that wasn't serialised (only conditional_modes/cov_chol etc.
//! are saved). Throws on column lookup or formula errors; the caller is
//! expected to swallow such failures and fall back to "diagnostics
//! unavailable" reporting.
GroupingInfo build_re_design_info(const DataTable &data, const RandomTerm &rt,
                                   const std::vector<intptr_t> &rows,
                                   const FactorCoding &coding);

//! The name of a level of a nested grouping factor (g1:g2), from its value in each column: these joined by ':'. A value
//! that contains ':' or starts with a double quote is written between double quotes (doubled inside it), so that two
//! different combinations never have the same name: "a:b" and "c" give `"a:b":c`, "a" and "b:c" give `a:"b:c"`.
String nested_level_name(const std::vector<String> &values);

//! The values that make up a level of a grouping factor with `n` columns (the reverse of nested_level_name). A model
//! fitted before the quotes were written has names in which the values are only joined: empty if such a name can be
//! read in several ways.
std::vector<String> split_nested_level(const String &name, size_t n);

//! The coding of the factors of a fitted model, from the levels and contrasts
//! stored with it (variable_info, random_variable_info). `fallback` is used
//! for the variables that the model has no record of.
FactorCoding fitted_coding(const Model &model, FactorCoding fallback = {});

} // namespace phonometrica::stats

#endif // PHONOMETRICA_FITTING_HPP
