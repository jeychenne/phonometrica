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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Build the report (ReportView blocks) of a fitted model, or of a comparison of models: the readable         *
 *          counterpart of the R-style text summaries of the analysis view.                                           *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_MODEL_REPORT_HPP
#define PHONOMETRICA_MODEL_REPORT_HPP

#include <cmath>
#include <limits>
#include <vector>
#include <QStringList>
#include <phon/gui/report_view.hpp>
#include <phon/statistics/model.hpp>
#include <phon/statistics/model_comparison.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/collinearity.hpp>

namespace phonometrica {

struct ModelReportOptions
{
	// Nakagawa R² of a mixed model (NaN: not available).
	double r2_marginal = std::numeric_limits<double>::quiet_NaN();
	double r2_conditional = std::numeric_limits<double>::quiet_NaN();

	// Show the conditional modes (per-level values) of the random effects.
	bool show_levels = false;
};

// The terms of `formula` that `reference` does not have, as "+ a + b" (empty if none, or if the responses differ).
QString formulaDifference(const QString &formula, const QString &reference);

std::vector<ReportBlockPtr> buildModelReport(const stats::Model &m, const QString &label, const ModelReportOptions &options);

// `models` and `labels` follow the order of the comparison's original indices (AnovaRow::original_index).
std::vector<ReportBlockPtr> buildComparisonReport(const std::vector<const stats::Model *> &models, const QStringList &labels,
                                                  const stats::AnovaResult &result);

std::vector<ReportBlockPtr> buildBayesianComparisonReport(const std::vector<const stats::Model *> &models,
                                                          const QStringList &labels,
                                                          const stats::BayesianCompareResult &result);

// Post-hoc comparisons: the estimated marginal means (or slopes) of a factor's levels and their pairwise contrasts,
// once, or for each level of a conditioning ("by") factor.
struct PostHocGroup
{
	QString by_level;                 // empty without a "by" factor
	stats::EMMResult emm;
	stats::ContrastResult contrasts;
};

struct PostHocSpec
{
	QString factor;                   // the factor whose levels are compared
	QString by;                       // conditioning factor, or empty
	QString trend;                    // numeric variable whose slopes are compared (emtrends), or empty
	QString adjustment;               // "holm", "bonferroni" or "none"
	double conf_level = 0.95;
};

std::vector<ReportBlockPtr> buildPostHocReport(const stats::Model &m, const QString &label, const PostHocSpec &spec,
                                               const std::vector<PostHocGroup> &groups);

// The variance inflation factors of the terms of a model and their interpretation, under the plot of the Diagnostics tab.
std::vector<ReportBlockPtr> buildCollinearityReport(const stats::Model &m, const stats::CollinearityResult &result);

} // namespace phonometrica

#endif // PHONOMETRICA_MODEL_REPORT_HPP
