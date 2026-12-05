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
#include <phon/analysis/model.hpp>
#include <phon/analysis/model_comparison.hpp>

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

} // namespace phonometrica

#endif // PHONOMETRICA_MODEL_REPORT_HPP
