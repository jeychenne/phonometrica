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
 * Created: 21/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: export of Bayesian models to Stan, as part of "Export to R" (export_to_r() in export_r.hpp is the only     *
 * entry point). For each Bayesian model, the folder receives stan/m<k>/model.stan (the model, read from the structure *
 * of the fit), stan/m<k>/data.json (every number: design, response, offset, priors; CmdStan's format),               *
 * stan/m<k>/priors.txt (one line per prior), and the analysis gets fit_bayes.R (design check, sampling with rstan,    *
 * diagnostics, comparison) and bayesian_estimates.csv (Phonometrica's posterior summaries). The source of the        *
 * numbers is the fitted Model only.                                                                                  *
 *                                                                                                                     *
 * Covered: the six families with their default links (Gaussian, binomial, Poisson, negative binomial, beta,           *
 * Student t), with any random terms (random intercepts and slopes with their correlations, crossed and nested         *
 * terms), or with smooth terms: s(), by-factor, numeric-by and difference smooths, te(), ti(), s(g, bs=re) and the    *
 * random smooths s(x, g, bs=fs).                                                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_EXPORT_STAN_HPP
#define PHONOMETRICA_EXPORT_STAN_HPP

#include <string>
#include <vector>
#include <phon/statistics/export_r_internal.hpp>

namespace phonometrica::stats {

// For a Bayesian model: empty string when it can be exported to Stan, otherwise
// a user-facing reason (a structure not covered yet, or a fit saved without the
// numbers the export needs). Called by r_export_blocker().
String stan_export_blocker(const Model &model);

namespace export_detail {

// One row of bayesian_estimates.csv.
struct StanEstimate
{
	std::string parameter;   // Phonometrica's name: "vowel[i]", "sd(residual)", "theta(NB)"
	std::string stan;        // Stan variable: "beta[2]", "sigma", "nb_theta"
	// NaN when not stored: the median of a hyperparameter; the summaries of the
	// dispersion parameters of a fit that fell back to a normal approximation.
	double mean = 0, sd = 0, median = 0, lower = 0, upper = 0;
};

// The Stan files of one model, generated with its plan.
struct StanModel
{
	std::string program;      // model.stan
	std::string data_json;    // data.json
	std::string priors_txt;   // priors.txt
	std::vector<StanEstimate> estimates;
	// Non-empty: the design check of fit_bayes.R cannot be run, for this reason.
	std::string design_not_run;
	// Notes on Phonometrica's summaries, printed by fit_bayes.R above the
	// comparison (none for a Gaussian model, whose posterior is exact).
	std::vector<std::string> notes;
};

// Throws std::runtime_error with a user-facing reason if a number cannot be written.
StanModel make_stan_model(const Plan &plan, const std::string &id, const std::string &label);

// fit_bayes.R for the Bayesian models of `ex` (all its plans), models[k] for plans[k].
std::string make_fit_bayes_r(const Export &ex, const std::vector<const StanModel *> &models,
                             const ExportROptions &opts);

std::string make_bayesian_estimates_csv(const Export &ex, const std::vector<const StanModel *> &models);

// README.txt: the lines of the "Files" list and the section on Bayesian models
// (`ex`: the whole export, whose Bayesian plans the section describes).
// `comparison`: ExportROptions::include_comparison.
std::string stan_readme_files(bool comparison);
std::string stan_readme_section(const Export &ex, bool comparison);

// Write stan/<id>/{model.stan, data.json, priors.txt} for each model, appending
// the paths to `files`, and remove the files of stan/m<k>/ folders that an
// earlier export into the same folder left and that this one does not write.
void write_stan_files(const String &dest_dir, const std::vector<std::string> &ids,
                      const std::vector<const StanModel *> &models, Array<String> &files);

} // namespace export_detail

} // namespace phonometrica::stats

#endif // PHONOMETRICA_EXPORT_STAN_HPP
