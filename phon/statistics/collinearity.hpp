/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Created: 27/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: collinearity of the terms of a model (generalized variance inflation factors, GVIF), for the Diagnostics   *
 *          tab and the script function vif().                                                                         *
 *                                                                                                                     *
 *          The GVIF of a term with covariance C_jj of its contrasts, among all the contrasts of the model with        *
 *          covariance C, is det(R_jj) det(R_kk) / det(R), where R is the correlation matrix of C and k stands for     *
 *          the other terms (Fox & Monette 1992). For a term with one coefficient it is the usual VIF. The covariance  *
 *          is that of the estimates, as in vif() of the R package car: it accounts for the weights of a GLM and for   *
 *          the random effects of a mixed model.                                                                       *
 *                                                                                                                     *
 *          The products of an interaction are correlated with their factors for a reason that has nothing to do with  *
 *          the predictors: the origin of the covariates and the coding of the factors. The GVIF is therefore          *
 *          computed on the contrasts of joint_tests() (term_contrasts(), emmeans.hpp), which are taken at the means   *
 *          of the covariates and averaged over the levels of the factors. This is the GVIF that car reports for the   *
 *          same model fitted with centered covariates and sum contrasts, without another fit. The GVIF of the         *
 *          coefficients as they are coded, which is that of car on the user's model, is given beside it (vif_coded).  *
 *                                                                                                                     *
 *          Reference: Fox & Monette (1992). Generalized collinearity diagnostics. JASA 87(417), 178-183.              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_COLLINEARITY_HPP
#define PHONOMETRICA_COLLINEARITY_HPP

#include <vector>
#include <phon/statistics/model.hpp>

namespace phonometrica::stats {

// Conventional limits, not tests: a VIF of at least 5 is reported as moderate, of at least 10 as high.
constexpr double vif_moderate = 5.0;
constexpr double vif_high = 10.0;

struct CollinearityResult
{
	Array<String> term;       // "vowel", "vowel:context"...: main effects first, then by order of interaction
	Array<intptr_t> order;    // the number of variables of the term (1: a main effect)
	Array<double> df;         // the number of contrasts of the term
	Array<double> gvif;       // generalized VIF
	Array<double> vif;        // GVIF^(1/df), comparable with the VIF of a single coefficient
	Array<double> se_factor;  // its square root: how many times larger the standard errors are, on average
	// GVIF^(1/df) of the coefficients of the term as they are coded. NaN for a term that is not in the formula, and in
	// a model without an intercept.
	Array<double> vif_coded;
	// The other term whose removal would lower the GVIF most, for a VIF of at least vif_moderate; empty otherwise.
	Array<String> source;
	bool interaction = false; // the model has an interaction: vif and vif_coded can differ

	double max_vif() const;
};

// Throws if the model has fewer than two terms in its parametric part, if it has neither an intercept nor a factor in its
// place, or if it was saved without its covariance matrix or the means of its covariates.
CollinearityResult collinearity(const Model &model);

// The terms whose VIF is vif_high or more, for the note of the model summaries. Empty if there is none, or if the
// factors are not defined for this model (a single term, no intercept...).
Array<String> high_vif_terms(const Model &model);

// The interpretation of the result, one paragraph per item: the verdict, the values that are high only because of the
// coding of an interaction, the terms with a high VIF, and the limits of the method for the model (Bayesian, GAM).
// `sign` is written between the variables of an interaction.
std::vector<String> collinearity_notes(const Model &model, const CollinearityResult &result, const String &sign = ":");

// The text that vif() prints.
String format_collinearity_text(const Model &model, const CollinearityResult &result);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_COLLINEARITY_HPP
