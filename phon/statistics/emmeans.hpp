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
 * Purpose: estimated marginal means (EMMs) and pairwise contrasts for post-hoc analysis of fitted models.             *
 *          Reimplements the method and conventions of the R package emmeans (Russell V. Lenth; GNU GPL version        *
 *          2 or 3), validated against emmeans 1.10.7.                                                                 *
 *                                                                                                                     *
 *          EMMs are predictions at each level of a target factor, averaged with equal weights over the levels of      *
 *          the other factors, with every numeric covariate held at its mean over the rows used in the fit (a          *
 *          covariate with two distinct values too, where emmeans keeps both values) and the offset, if any, at its    *
 *          mean. For a mixed model only the fixed effects enter: the prediction for a speaker (item) whose random     *
 *          effects are zero. Results are computed on the link scale; on the response scale of a non-identity link     *
 *          h(L beta) is the mean of that typical speaker, not the average of the speakers' means (emmeans' bias.adjust *
 *          has no counterpart). Back-transformation: delta method for SEs, endpoint transformation for intervals.     *
 *                                                                                                                     *
 *          The rows of the reference grid are built from the design of the fit (DesignLayout, predict.hpp), never     *
 *          from the coefficient names (audit A7-F1). In a model with smooth terms each row also carries the basis of  *
 *          every smooth at the grid point (its covariates at their means, a by-factor slice weighted by its level in   *
 *          the row, random-effect smooths left out), as emmeans does on a gam, and the slope of a covariate of a      *
 *          smooth is the smooth's derivative there (audit A7-F7). Bayesian fits take the interval and pd of each mean, *
 *          contrast and slope from the posterior the coefficient table summarises (posthoc_linear_posterior, A7-F9).  *
 *                                                                                                                     *
 *          Mathematical reference:                                                                                    *
 *            Searle, Speed & Milliken (1980). Population marginal means in the linear model:                          *
 *                an alternative to least squares means. The American Statistician, 34(4), 216–221.                    *
 *            Lenth (2016). Least-squares means: the R package lsmeans. JSS 69(1), 1–33.                               *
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

#ifndef PHONOMETRICA_EMMEANS_HPP
#define PHONOMETRICA_EMMEANS_HPP

#include <phon/statistics/model.hpp>
#include <phon/statistics/family.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica::stats {

// Result of estimated marginal means computation for one categorical factor.
struct EMMResult
{
	String factor;               // variable being marginalized, e.g. "vowel"
	Array<String> levels;        // level labels in order (reference first)

	// Link-scale results (always computed).
	// For Gaussian models with identity link, these are identical to response-scale.
	Array<double> emmean_link;   // estimated marginal means on the link scale
	Array<double> se_link;       // standard errors on the link scale
	Array<double> lower_link;    // lower CI on link scale
	Array<double> upper_link;    // upper CI on link scale

	// Response-scale results. Bayesian fits: the posterior mean and SD of the response, and not the inverse link of
	// emmean_link (audit 10).
	Array<double> emmean;        // estimated marginal means on the response scale
	Array<double> se;            // standard errors on the response scale (delta method for GLMs)
	Array<double> lower_ci;      // lower confidence interval bound
	Array<double> upper_ci;      // upper confidence interval bound

	// Covariance matrix of link-scale EMMs (K × K).
	// Stored for use by pairwise_contrasts().
	Array<double> cov_link;

	// Degrees of freedom of each row's reference distribution (Model::
	// contrast_df): the residual df for Gaussian fixed-effects models,
	// Satterthwaite's df of the row's linear function for Gaussian mixed
	// models (NaN where it cannot be computed), +∞ (standard normal) for
	// GLMs and the other mixed models.
	Array<double> dfs;

	// The smallest of the finite dfs (+∞ if there is none, NaN if every
	// row's df is NaN): which reference the table uses, for headings.
	double df = std::numeric_limits<double>::infinity();

	// The rows of the linear functions of β (K × p), for the df of contrasts.
	Array<double> L;

	// True if the source model used Bayesian estimation.
	// When set, CIs are credible intervals and contrasts report pd instead of p-values.
	bool is_bayesian = false;

	// Trends (emtrends): the covariate whose slopes these are; empty for means.
	// Trends are on the link scale and never back-transformed.
	String trend;

	// The offset (audit A7-F3): the means are at the mean of the offset over
	// the rows used in the fit, as emmeans' default; offset_value is that mean,
	// already added to the link-scale means. Empty name and NaN for a model
	// without offset, and for trends, which do not depend on it.
	String offset_name;
	double offset_value = std::numeric_limits<double>::quiet_NaN();

	// The level of the intervals.
	double conf_level = 0.95;

	// Bayesian fits whose posterior form was not saved (an analysis saved by
	// an earlier version): the intervals are a normal approximation, and this
	// says so; empty otherwise (audit A7-F9).
	String posterior_note;
};


// Result of pairwise contrasts between estimated marginal means.
struct ContrastResult
{
	Array<String> label;         // contrast labels, e.g. "a - i"
	Array<double> estimate;      // contrast estimates (on link scale)
	Array<double> se;            // standard errors
	Array<double> stat;          // z or t statistics
	Array<double> p_value;       // adjusted p-values (frequentist) or pd (Bayesian)
	String adjustment;           // adjustment method: "none", "bonferroni", "holm"
	Array<double> dfs;           // df of each contrast (see EMMResult::dfs)
	double df = std::numeric_limits<double>::infinity();   // as EMMResult::df

	// True if the source model used Bayesian estimation.
	// When set, p_value contains probability of direction (pd), not p-values,
	// and no multiplicity adjustment is applied.
	bool is_bayesian = false;

	// Bayesian fits: the credible interval of each contrast, at the level of
	// the marginal means, from the posterior of the coefficient table
	// (posthoc_linear_posterior); empty for frequentist fits. See
	// EMMResult::posterior_note.
	Array<double> lower, upper;
	String posterior_note;

	// Contrasts that are 0 by construction: the two levels have the same
	// linear function of the coefficients (slopes of a covariate that does
	// not interact with the factor). Their statistic, p and pd are NaN, as in
	// R, and `note` says why; they are left out of the adjustment's family.
	std::vector<bool> identical;
	String note;
};


// Result of emmeans_by(): EMMs and contrasts for each level of a conditioning factor.
struct ByEMMResult
{
	String factor;               // target factor, e.g. "Voyelle"
	String by_factor;            // conditioning factor, e.g. "Condition"
	String trend;                // emtrends_by: the covariate of the slopes; empty for means
	Array<String> by_levels;     // levels of the by-factor in order

	// One EMMResult and one ContrastResult per by-level.
	Array<EMMResult> emms;
	Array<ContrastResult> contrasts;
};


//! Compute estimated marginal means for a single categorical factor.
//!
//! The EMMs are predictions at each level of the target factor, with the other
//! categorical factors balanced (equal weights across levels), numeric covariates
//! held at their means in the data and the offset, if any, at its mean.
//!
//! For models with smooth terms (GAMs), every smooth is evaluated at the grid
//! point: its covariates at their means over the rows used, a by-factor slice
//! weighted by the weight of its level, random-effect smooths left out (as
//! predict() with re_smooths = "none"); the mean of a level is predict() at
//! that level and the covariate means (audit A7-F7).
//!
//! Preconditions:
//!   - model.has_vcov() must be true.
//!   - model.has_variable_info() must be true.
//!   - factor must name a categorical variable present in variable_info.
//!
//! \param model       a fitted model (from stats::fit()).
//! \param factor      name of the categorical variable for which to compute EMMs.
//! \param conf_level  confidence level for intervals (default 0.95).
//! \return            an EMMResult with estimates, standard errors, and CIs.
//!
//! Throws on error (e.g., factor not found, no vcov available, numeric variable).
EMMResult emmeans(const Model &model, const String &factor, double conf_level = 0.95);


//! Compute all pairwise contrasts from a set of estimated marginal means.
//!
//! Contrasts are computed on the link scale: δ_ij = EMM_i − EMM_j for all i < j.
//! Standard errors account for the covariance between EMMs.
//! P-values are adjusted for multiple comparisons using the specified method.
//!
//! Supported adjustment methods (names are not case-sensitive):
//!   - "none":       no adjustment (raw p-values).
//!   - "bonferroni": multiply each p-value by the number of tests.
//!   - "holm":       Holm's step-down procedure (default; uniformly more powerful than Bonferroni).
//! The family is the set of contrasts of one call: with emmeans_by() and
//! emtrends_by(), the contrasts within one level of the conditioning factor.
//!
//! \param emm         the EMMs from which to compute contrasts (from emmeans()).
//! \param model       the fitted model (used for df only).
//! \param adjustment  name of the p-value adjustment method (default "holm").
//! \return            a ContrastResult with all pairwise differences, SEs, and adjusted p-values.
ContrastResult pairwise_contrasts(const EMMResult &emm, const Model &model,
                                  const String &adjustment = "holm");


//! Compute EMMs and pairwise contrasts for a target factor at each level of a
//! conditioning ("by") factor.
//!
//! This is equivalent to R's emmeans(model, pairwise ~ factor | by_factor).
//! For each level of by_factor, EMMs are computed with by_factor fixed to that level
//! (indicator) and all other factors balanced. Pairwise contrasts are computed within
//! each by-level.
//!
//! \param model       a fitted model.
//! \param factor      target categorical factor for pairwise comparisons.
//! \param by_factor   conditioning factor (each level produces a separate set of EMMs).
//! \param adjustment  p-value adjustment method (default "holm").
//! \param conf_level  confidence level for intervals (default 0.95).
//! \return            a ByEMMResult with per-by-level EMMs and contrasts.
ByEMMResult emmeans_by(const Model &model, const String &factor, const String &by_factor,
                       const String &adjustment = "holm", double conf_level = 0.95);


//! Estimate the slope (trend) of a continuous variable at each level of a categorical factor.
//!
//! For a model with an interaction between a numeric covariate and a factor
//! (e.g. F2 ~ frequency * group), emtrends estimates the effect of the covariate
//! (dη/dx) at each level of the factor, marginalizing over other variables as in emmeans.
//!
//! The variable may be a covariate of a smooth term: its slope is then the
//! derivative of the smooth at the grid point (central differences combined
//! by Richardson's extrapolation, exact for the cubic pieces of the basis).
//!
//! Results are always reported on the link scale (e.g. for logistic regression,
//! the trends are changes in log-odds per unit of the covariate). For Gaussian models
//! with identity link, link-scale and response-scale are identical.
//!
//! The returned EMMResult can be passed to pairwise_contrasts() to test whether
//! the slopes differ across factor levels.
//!
//! Mathematical reference:
//!   The L matrix is constructed by differentiating the linear predictor with respect
//!   to the trend variable. Columns not involving the trend variable get 0; the trend
//!   variable's own column gets 1; interaction columns involving the trend variable
//!   get the product of the other components' contributions (indicators, 1/K, or means).
//!
//! \param model       a fitted model (from stats::fit()).
//! \param factor      name of the categorical factor (e.g. "group").
//! \param var         name of the numeric trend variable (e.g. "frequency").
//! \param conf_level  confidence level for intervals (default 0.95).
//! \return            an EMMResult where emmean/se contain the per-level slopes.
//!
//! Throws if factor or var are not found, if factor is numeric, or if var is categorical.
EMMResult emtrends(const Model &model, const String &factor, const String &var,
                   double conf_level = 0.95);


//! Slopes of `var` at each level of `factor`, within each level of a
//! conditioning factor `by_factor`, with their pairwise contrasts (the
//! adjustment applied within each level of by_factor, as in emmeans_by()):
//! R's emtrends(model, pairwise ~ factor | by_factor, var = "var").
ByEMMResult emtrends_by(const Model &model, const String &factor, const String &var, const String &by_factor,
                        const String &adjustment = "holm", double conf_level = 0.95);


//! The contrasts of the terms of the parametric part of a model, on which
//! joint_tests() and collinearity() (collinearity.hpp) rest: for each subset of
//! the variables of a term (main effects first, then by order of
//! interaction), an orthonormal basis of the contrasts between its marginal
//! means, with the other factors averaged over their levels and the other
//! covariates at their means; a covariate of the term is taken one unit
//! below and above its mean. They depend neither on the coding of the factors
//! nor on the origin of the covariates. The subsets that the model does not
//! contain are left out. In a model that is not hierarchical (y ~ x + x:f), the
//! contrasts of a variable that has no term of its own can be combinations of
//! those of the interaction. Throws if a mean was not saved.
struct TermContrasts
{
	String name;                  // "vowel", "vowel:context"...
	std::vector<intptr_t> vars;   // the variables (DesignLayout::info), in increasing order
	Eigen::MatrixXd L;            // one row per contrast, one column per coefficient, smooth terms included
};
std::vector<TermContrasts> term_contrasts(const Model &model);


//! Joint tests of the terms of the fixed part of a frequentist fit: for each
//! term (a predictor, or an interaction that the model contains), the test
//! that all its contrasts are zero. This is the method of joint_tests() in
//! the R package emmeans (see the header). The contrasts of a term are taken
//! on the reference grid of the marginal means: contrasts between the levels
//! of a factor, the difference between two values of a covariate two units
//! apart around its mean, and, for an interaction, the products of those of
//! its variables. They are averaged over the factors that are not in
//! the term, with equal weights, and taken at the means of the other
//! covariates. A main effect in a model with interactions is therefore tested
//! on average over the other factors, not at their reference levels, and the
//! tests do not depend on the coding of the factors (treatment or sum
//! contrasts). In a design with factors only these are the tests known as
//! type III.
//!
//! The statistic of a term with q independent contrasts L is
//! F = (Lβ)ᵀ (L V Lᵀ)⁻¹ (Lβ) / q, referred to F(q, df2). df2 follows the
//! rule of the coefficient table (Model::contrast_df): the residual df of a
//! linear model; for a Gaussian mixed model, Satterthwaite's df of each of
//! the q orthogonal contrasts given by the eigenvectors of L V Lᵀ, combined
//! as lmerTest does (contestMD.lmerModLmerTest and get_Fstat_ddf, lmerTest
//! 3.1-3; see model.hpp for the credits): with E = Σ ν_m / (ν_m − 2),
//! df2 = 2E / (E − q), or 2 if some ν_m ≤ 2; +∞ for the other models, whose
//! test is then the Wald chi-square test of q F on q df. NaN, with a p-value
//! that is NaN too, where the df could not be computed.
//!
//! The eigenvectors, and with them the combined df of a term with q > 1,
//! depend on the rows chosen for L (emmeans and lmerTest give different df
//! to the same test for this reason, and those of emmeans change with the
//! coding of the factors). L is here an orthonormal basis of the contrasts
//! between the marginal means of the term, so that df2 depends neither on the
//! basis nor on the coding: it is the value that contestMD() of lmerTest
//! returns for these rows, and lies close to those of the two packages.
//!
//! Smooth terms are not tested here (their tests are in the summary of the
//! model); a factor that selects the slices of a smooth (s(x, by = f)) is
//! tested with the smooths evaluated at the means of their covariates, as its
//! marginal means are.
//!
//! Throws for a Bayesian fit, and for a model without covariance or without
//! predictor in its parametric part.
struct JointTestsResult
{
	Array<String> term;          // "vowel", "vowel:context"...: main effects first, then by order of interaction
	Array<intptr_t> order;       // the number of variables of the term (1: a main effect)
	Array<double> df1;           // the number of independent contrasts of the term
	Array<double> df2;           // see above; +∞: chi-square test
	Array<double> stat;          // the F ratio; the chi-square statistic is stat * df1
	Array<double> p_value;
	bool chi_square = false;     // every df2 is +∞: the table shows chi-square statistics
};
JointTestsResult joint_tests(const Model &model);

//! True if the joint tests say more than the coefficient table: some term
//! has several contrasts, or the model has an interaction (whose main effects
//! the coefficient table tests at the reference levels of the other factors).
bool joint_tests_informative(const JointTestsResult &tests);

//! The joint tests to show in a summary of the model (report, text, LaTeX):
//! those of joint_tests() if they are informative; no term otherwise, or if
//! the model has no such tests (a Bayesian fit, no predictor...).
JointTestsResult summary_joint_tests(const Model &model);


//! The posterior of a linear function l'β of a Bayesian fit (audit A7-F9),
//! summarised as the coefficient table summarises each β_j, from the
//! posterior form the fit recorded (Model::posterior):
//!   - "gaussian": N(l'β, l'Vl): interval l'β ± z SD, pd Φ(|l'β|/SD), unless
//!     the fit has kept weighted draws (binomial and Poisson models without
//!     smooths or random effects, see PosteriorDistribution);
//!   - "mixture": Σ_k w_k N(l'm_k, l'S_k l): the equal-tailed interval from
//!     the quantiles of the mixture (found by bisection, as the table), pd
//!     from its CDF at 0, the CDF moved and rescaled to the table's mean and SD
//!     where the table does so (Bayesian GAMs), with the shape of the weighted
//!     draws where the fit has kept some (GAMs of the other families than the
//!     Gaussian, see PosteriorDistribution).
//! For l the unit vector of β_j these are the table's numbers, except that a
//! binomial or Poisson model without smooths or random effects computes its
//! table from all its draws, of which it keeps a sample: the bounds then differ
//! by its Monte Carlo error (test_glm_posthoc.phon). The mean is
//! l'β and the SD sqrt(l'Vl) (model.beta and model.vcov) in every case.
//! When the form was not recorded (an analysis saved by an earlier
//! version), or the mixture does not cover the coefficients that l uses, or
//! l has two levels of the grouping factor of a random smooth (whose
//! covariance the components do not keep, see ComponentCovariances), the
//! normal approximation is returned with `approximate` set. `l` has `len`
//! entries (nfixed, or every coefficient for a model with smooth terms).
struct LinearPosterior
{
	double mean = std::numeric_limits<double>::quiet_NaN();
	double sd = std::numeric_limits<double>::quiet_NaN();
	double lower = std::numeric_limits<double>::quiet_NaN();
	double upper = std::numeric_limits<double>::quiet_NaN();
	double pd = std::numeric_limits<double>::quiet_NaN();
	bool mixture = false;
	bool approximate = false;
	// The posterior mean and SD of the response, i.e. of the inverse link of l'β + shift: only if a shift is given.
	double response_mean = std::numeric_limits<double>::quiet_NaN();
	double response_sd = std::numeric_limits<double>::quiet_NaN();
};
LinearPosterior posthoc_linear_posterior(const Model &model, const double *l, intptr_t len, double conf_level = 0.95,
                                         const double *shift = nullptr);

//! The mean and the SD of the inverse of `link` ("log", "logit" or "identity") at a normal variable: exact for a log
//! link, by quadrature for a logit link.
std::pair<double, double> normal_response_moments(const String &link, double mean, double sd);

//! The distribution behind LinearPosterior: that of l'β under the posterior
//! that the coefficient table summarises. The mean is NaN when l uses
//! coefficients that the model does not have.
struct PosteriorDistribution
{
	double mean = std::numeric_limits<double>::quiet_NaN();   // l'β
	double sd = std::numeric_limits<double>::quiet_NaN();     // sqrt(l'Vl), 0 if l'Vl is not positive
	double var = std::numeric_limits<double>::quiet_NaN();    // l'Vl
	bool mixture = false;       // false: N(mean, sd²); true: the components below (one, the reference of the draws,
	                            // for a binomial or Poisson model without smooths or random effects)
	bool approximate = false;   // see LinearPosterior
	std::vector<double> weight, comp_mean, comp_sd;   // the components of the mixture
	// Bayesian GAMs: the mixture is moved from its own mean to `mean` and
	// rescaled by `stretch` (PosteriorForm::rescaled).
	bool rescaled = false;
	double mix_mean = 0;
	double stretch = 1;

	double cdf(double x) const;
	double density(double x) const;
	double quantile(double q) const;
	//! The quantiles at `probs`, increasing. They are in order even if the
	//! draws are few: if they would not be, all are replaced by those of the
	//! draws under the posterior, without the mixture.
	std::vector<double> quantiles(const std::vector<double> &probs) const;
	//! pd: max(P(l'β > 0), P(l'β < 0)).
	double probability_of_direction() const;
	//! The mean and the SD of the inverse of `link` at l'β + shift: those of the components or, where there are draws,
	//! of the draws under the posterior. The mean is not the inverse link of the mean, unlike a quantile.
	std::pair<double, double> response_moments(const String &link, double shift) const;

	//! The draws of the coefficients (ShapeDraws) give the distribution its
	//! shape. In SDs from the mean, the quantile q is that of the mixture plus
	//! the difference between the quantiles of the draws under their two sets
	//! of weights, the posterior and the mixture from which they come; the CDF
	//! and the density likewise. The two quantiles share their draws, so
	//! their difference is much less noisy than either of them, and it is
	//! zero where the mixture is the posterior. Each set of weights has its own
	//! mean and SD, so that the mean and the SD of l'β remain those of the
	//! coefficient table. When the mixture is not `rescaled` (binomial and
	//! Poisson models without smooths or random effects), the difference is that
	//! of the quantiles themselves, as in control_variate_summary, from which
	//! the coefficient table of these models comes: the mean of the table is
	//! computed separately, and would be off as a center where the data are
	//! separated.
	void set_shape(const ShapeDraws &draws, const double *se, const double *l, intptr_t len);

private:
	struct Shape
	{
		std::vector<double> weight, cum;   // of the sorted draws
		double mean = 0, sd = 1;
	};
	std::vector<double> draw;                // sorted; empty without draws
	Shape posterior_shape, mixture_shape;    // under the two sets of weights

	double on_mixture(double x) const;
	double mixture_cdf(double x) const;
	double mixture_quantile(double q) const;
	double shape_quantile(const Shape &s, double q) const;
	double shape_cdf(const Shape &s, double z) const;
	double shape_density_difference(double z) const;
};
PosteriorDistribution posterior_distribution(const Model &model, const double *l, intptr_t len);

//! The median and the 95% credible interval of a coefficient of a smooth in a
//! Bayesian GAM (j: 0-based index in beta, from the number of parametric
//! coefficients on): the quantiles of posterior_distribution(), as for the
//! parametric coefficients in the table.
struct CoefficientInterval
{
	double median, lower, upper;
};
CoefficientInterval smooth_coef_summary(const Model &model, intptr_t j);

//! The marginal posterior density of the coefficient j (0-based, fixed
//! effects and parametric terms), as the plot of the posterior densities
//! draws it: the distribution whose mean, median, SD, interval and pd the
//! coefficient table gives. Empty when the model has no posterior or the SD
//! is zero. `approximate`: the normal curve with the mean and SD of the table,
//! for an analysis saved before the posterior was recorded.
struct PosteriorDensity
{
	std::vector<double> x, y;
	bool approximate = false;
};
PosteriorDensity coefficient_posterior_density(const Model &model, intptr_t j);

//! The note of a table whose intervals had to fall back to the normal
//! approximation (see LinearPosterior::approximate), with the reason.
String posterior_approximation_note(const Model &model);


//! The warning to repeat above the post hoc tables and predictions of a fit
//! whose standard errors may not be meaningful (audit A7-F10): the fit is
//! not well identified (separation, a boundary fit, a likelihood flat along
//! a ridge...), did not converge, or has a standard error that is not a
//! number. Empty for a healthy fit. The tables are computed all the same.
String posthoc_fit_warning(const Model &model);


//! The adjustment method in canonical form ("none", "bonferroni", "holm"),
//! whatever the case of `adjustment`; throws for an unknown method.
String canonical_adjustment(const String &adjustment);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_EMMEANS_HPP
