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
 * Created: 12/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the text tables that the script functions emmeans() and emtrends() print. Shared by the application, which *
 *          prints them, and the statistics host, which returns them to the validation suites, so that the printed     *
 *          headings are tested (audit A7-F2: a Bayesian fit's probability of direction was printed under "p.value"). *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_POSTHOC_TEXT_HPP
#define PHONOMETRICA_POSTHOC_TEXT_HPP

#include <phon/statistics/emmeans.hpp>

namespace phonometrica::stats {

// The text of a table of marginal means or trends, with its title and the
// lines that say how to read it: the fit's warning if its standard errors
// may not be meaningful, the scale of the values, the value of the offset.
// Frequentist fits: estimate, SE, df, lower.CL, upper.CL. Bayesian fits:
// estimate, posterior SD, lower.CrI, upper.CrI.
String format_emm_text(const Model &model, const EMMResult &emm);

// The text of the pairwise contrasts of `emm`. Frequentist fits: estimate,
// SE, df, t.ratio or z.ratio, p.value, under a line naming the adjustment.
// Bayesian fits: estimate, posterior SD, lower.CrI, upper.CrI and pd, under a
// line saying that no adjustment applies to pd (it is not a p-value).
String format_contrast_text(const Model &model, const EMMResult &emm, const ContrastResult &contrasts,
                            double conf_level = 0.95);

// The text of the joint tests of the terms of a model (joint_tests()): term,
// df1, df2, F.ratio and p.value, or term, df, Chisq and p.value when every
// test is a Wald chi-square test, under lines that say how the tests are
// formed.
String format_joint_tests_text(const Model &model, const JointTestsResult &tests);

// The part of the R-style summary of a model that concerns its terms, printed below the table of coefficients: a note
// if a term has a high variance inflation factor, and the joint tests of the terms, when they say more than the
// coefficients (summary_joint_tests()). The report of the analysis view shows the same information under the same
// conditions. Ends with an empty line; empty if there is nothing to print.
String format_summary_terms_text(const Model &model);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_POSTHOC_TEXT_HPP
