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
 * Created: 08/11/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: regression models (linear and generalized linear).                                                         *
 *                                                                                                                     *
 * Credits: the generalized additive models declared here reimplement parts of the R package mgcv, version 1.9-3, by   *
 * Simon N. Wood (Copyright (C) Simon N. Wood; GNU GPL version 2 or later); some routines are translated or adapted    *
 * from its source. The GLM fit follows the conventions of R's stats package (R Core Team). See the header of          *
 * regression.cpp, which names each routine and its relation to its source.                                            *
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

#ifndef PHONOMETRICA_REGRESSION_HPP
#define PHONOMETRICA_REGRESSION_HPP

#include <string>
#include <vector>
#include <functional>
#include <phon/analysis/model.hpp>
#include <phon/analysis/family.hpp>

namespace phonometrica::stats {

// Progress callback: receives (current_step, max_steps).
using FittingCallback = std::function<void(int, int)>;

//! Fits a linear regression model using ordinary least squares, solved by a
//! Householder QR factorisation of X with its columns scaled to unit length; the
//! covariance of the coefficients is taken from the same factor (audit A2-F6).
//! \param y a vector of N observations
//! \param X an N by M design matrix.
//! \return a Model with Gaussian family diagnostics.
Model lm(const Array<double> &y, const Array<double> &X,
         const Array<double> &offset = Array<double>());


//! Fits a logistic regression model by IRLS (see glm()).
//! \param y a binary response vector (0/1).
//! \param X an N by M design matrix (first column is the intercept).
//! \param max_iter maximum number of IRLS iterations.
//! \return a Model with binomial family diagnostics.
Model logit(const Array<double> &y, const Array<double> &X,
            int max_iter = 200, const Array<double> &offset = Array<double>());


//! Fits a Poisson regression model by IRLS (see glm()).
//! \param y a count response vector.
//! \param X an N by M design matrix (first column is the intercept).
//! \param robust if true, uses sandwich (robust) standard errors.
//! \param max_iter maximum number of IRLS iterations.
//! \return a Model with Poisson family diagnostics.
Model poisson(const Array<double> &y, const Array<double> &X, bool robust,
              int max_iter = 200, const Array<double> &offset = Array<double>());


//! Generic GLM fitting by iteratively reweighted least squares (IRLS, Fisher
//! scoring) with a specified family; each weighted least-squares step is solved by
//! a QR factorisation of √W X with scaled columns, and the iteration stops on a
//! scale-invariant rule (see regression.cpp, audit A2-F3).
//! This is the unified entry point that logit() and poisson() delegate to.
//! Not suitable for the negative binomial or beta families, which are fitted by the
//! Laplace engine (mixed_model.cpp) with or without random effects.
//! \param y response vector.
//! \param X design matrix.
//! \param fam the GLM family (binomial, poisson, etc.).
//! \param robust if true, uses sandwich standard errors (Poisson only).
//! \param max_iter maximum number of iterations.
//! \return a Model.
Model glm(const Array<double> &y, const Array<double> &X, const Family &fam,
          bool robust = false, int max_iter = 200,
          const Array<double> &offset = Array<double>());


//! Coefficients that cannot be estimated because the data are separated (audit
//! A2-F7): binomial models with fitted probabilities numerically 0 or 1 that
//! match the response (complete or quasi-complete separation, Albert & Anderson
//! 1984), and count models (Poisson, negative binomial) with fitted counts
//! numerically 0 where every response is 0. The rows "on the boundary" are those
//! whose fitted value is within 1e-8 of the response (1e-8 times the mean count
//! for counts); a coefficient is not estimable when the remaining rows do not
//! determine it, that is when the unit vector e_j is not in the row space of their
//! design matrix (in the limit, the likelihood increases without bound along a
//! direction that leaves those rows unchanged). The coefficients that the
//! remaining rows determine are those of the fit without the boundary rows.
//! Returns the indices of the coefficients that are not estimable (empty when the
//! fit is not separated); n_boundary receives the number of boundary rows.
std::vector<intptr_t> separated_coefficients(const Array<double> &y, const Array<double> &X,
                                             const Array<double> &fitted, const String &family,
                                             intptr_t *n_boundary = nullptr);

//! Residual deviance of a fixed-effects fit: the sum of the squared deviance
//! residuals of the family at the fitted values (R's deviance()). NaN for the
//! families that have no deviance (beta, Student t).
double residual_deviance(const Array<double> &y, const Array<double> &fitted, const Family &fam);

//! Deviance of the null model of a fixed-effects fit, as glm.fit's null.deviance:
//! with an intercept, the intercept-only model (with the offset if there is one,
//! fitted by Fisher scoring); without, the model η = offset. NaN for the families
//! that have no deviance (beta, Student t).
double null_deviance(const Array<double> &y, const Array<double> &offset, const Family &fam, bool intercept);


// Generalized additive models: penalized_lm and penalized_glm reimplement parts of the R package mgcv, version 1.9-3
// (Copyright (C) Simon N. Wood; GNU GPL version 2 or later; https://CRAN.R-project.org/package=mgcv), with its
// publications, documentation and source code as the reference (gam, gam.fit3, bam, summary.gam); the test of a
// spline smooth is translated from mgcv's testStat, and the test of a random-effect smooth, the loop of smooth tests
// and the AR(1) transform are adapted from its source. See the header of regression.cpp and
// docs/about/acknowledgements.rst.

//! A range of columns belonging to one smooth term in the augmented design matrix,
//! with the penalties acting on them.
//!
//! Each penalty is col_count × col_count (already rescaled, see
//! SmoothBasis::S_scale) and gets its own smoothing parameter λ. The
//! one-dimensional bases have a single penalty; a tensor product smooth has
//! one per margin, all on the same columns. Penalties of different ranges
//! never overlap, so the total penalty S_λ = Σ λ_m S_m is block diagonal
//! over the ranges.
struct SmoothColumnRange
{
	intptr_t col_start;   // 0-based starting column in X
	intptr_t col_count;   // number of columns (k_eff)
	String variable;      // covariate name
	String by;            // by-variable name (empty for plain smooth/intercept)
	String basis;         // basis type ("cr")
	intptr_t k;           // original basis dimension
	std::vector<Array<double>> penalties; // col_count × col_count each, one λ each
	std::vector<String> margins; // te(), ti(): margin covariates, in penalty order (labels only)
	String label;         // the term's label in messages, e.g. "s(x)" (built from the fields above if empty)
	String difference_from; // difference smooths: the reference level of `by` (label s(x):g[b-a]); empty otherwise
	bool by_numeric = false; // spline smooth with a numeric by-variable, s(x, by=z) (label s(x):z)
	String factor;        // random smooth s(x, g, bs=fs) (basis "fs"): the grouping factor g; empty otherwise
	Array<String> levels; // bases "re" and "fs": the levels of the grouping factor, in the order of the columns
};


//! The penalties of a GAM fitted in this session and the number of its
//! parametric columns (Model::gam_refit).
struct GamRefit
{
	std::vector<SmoothColumnRange> ranges;
	intptr_t n_parametric = 0;
};

//! The same frequentist GAM with its smoothing parameters selected by ML
//! (Method::ML), from the response, design and penalties stored with it, for
//! compare(); an AR(1) model keeps its ρ. Throws if the model has no
//! gam_refit (a model loaded from a saved analysis) or no stored data.
Model refit_gam_ml(const Model &m);

//! Fits a penalized linear regression model (Gaussian GAM) via penalized OLS
//! with one smoothing parameter per penalty selected by GCV (Method::GCV,
//! mgcv's default method = "GCV.Cp"), by REML (Method::REML, method = "REML")
//! or by ML (Method::ML, method = "ML": the Laplace approximate marginal
//! likelihood with the unpenalized coefficients as fixed parameters).
//!
//! \param y response vector (n observations).
//! \param X augmented design matrix (n × p, parametric + smooth basis columns).
//! \param n_parametric number of leading parametric (unpenalized) columns in X.
//! \param smooth_ranges column ranges and penalties of each smooth term.
//! \param ar_rho AR(1) coefficient of the residuals (0: independent errors), as
//!        mgcv's bam(rho = ...).
//! \param ar_starts 0-based rows where a new AR(1) series starts (row 0 always
//!        does), as mgcv's AR.start.
//! \param priors if given, the fit is Bayesian: the smoothing parameters and the
//!        residual standard deviation get priors and are integrated over rather
//!        than fixed at their REML estimates (see "Bayesian GAMs" in
//!        regression.cpp), the parametric coefficients get their Gaussian priors,
//!        and the model's posterior fields are filled. Not available with AR(1)
//!        residuals.
//! \param coef_names names of the parametric coefficients (the leading columns
//!        of X), to look up per-coefficient priors.
//! \param satterthwaite with REML and a random term (basis "re" or "fs"), give
//!        the parametric coefficients (and, through the model, every linear
//!        function of the coefficients) Satterthwaite's degrees of freedom in
//!        place of n − EDF (audit A4-F12); false skips this (the profile of the
//!        AR(1) coefficient, which uses only the criterion).
//! The smoothing parameters on a bound of the search are checked as in
//! penalized_glm, and a degenerate fit throws.
//! \return a fitted Model with per-smooth EDF and test statistics in smooth_terms.
Model penalized_lm(const Array<double> &y, const Array<double> &X,
                   intptr_t n_parametric,
                   const std::vector<SmoothColumnRange> &smooth_ranges = {},
                   FittingCallback progress = nullptr,
                   const Array<double> &offset = Array<double>(),
                   Method method = Method::GCV,
                   double ar_rho = 0,
                   const std::vector<intptr_t> &ar_starts = {},
                   const PriorSpec *priors = nullptr,
                   const Array<String> *coef_names = nullptr,
                   bool satterthwaite = true);


//! Fits a penalized GLM (non-Gaussian GAM) via penalized IWLS, with one
//! smoothing parameter per penalty selected by outer iteration as in mgcv's
//! method = "GCV.Cp" (UBRE, for Poisson and binomial; Method::GCV), by REML
//! (Laplace approximate restricted marginal likelihood; Method::REML) or by
//! ML (Laplace approximate marginal likelihood, mgcv's method = "ML";
//! Method::ML). Negative binomial, beta and Student t use REML when GCV is
//! asked, as mgcv does for its extended families, with their extra
//! parameters (θ; φ; σ and ν) estimated jointly with λ (by ML under ML). Each candidate is scored on the converged P-IRLS fit. A
//! frequentist Student-t GAM is fitted on the response divided by a robust
//! scale and carried back, so that it is the same model in every unit of the
//! response (see regression.cpp, penalized_glm). A smoothing parameter on the
//! lower bound of the search with the criterion still decreasing and the fit
//! still moving sets a warning (not well identified); a random-effect smooth on the upper bound
//! a note. A fit whose EDF or criterion is degenerate throws.
//!
//! \param y response vector.
//! \param X augmented design matrix (parametric + smooth basis columns).
//! \param fam GLM family.
//! \param n_parametric number of leading parametric columns.
//! \param smooth_ranges column ranges and penalties of each smooth term.
//! \param max_iter maximum number of PIRLS iterations.
//! \param priors if given, the fit is Bayesian, as for penalized_lm: the
//!        smoothing parameters and the family's extra parameters are
//!        integrated over, starting from the REML fit.
//! \param coef_names names of the parametric coefficients, for their priors.
//! \return a fitted Model.
Model penalized_glm(const Array<double> &y, const Array<double> &X,
                    const Family &fam,
                    intptr_t n_parametric,
                    const std::vector<SmoothColumnRange> &smooth_ranges = {},
                    FittingCallback progress = nullptr,
                    int max_iter = 50,
                    const Array<double> &offset = Array<double>(),
                    Method method = Method::GCV,
                    const PriorSpec *priors = nullptr,
                    const Array<String> *coef_names = nullptr);


//! Diagnostics of the smoothing-parameter search (tests only). With the environment variable
//! PHON_DIAG_SMOOTH_DERIVS=1, penalized_lm and penalized_glm compare the analytic derivatives of their criterion with
//! respect to log10(λ) (and the extra parameters) with central differences of the criterion, at the start and at the
//! end of the search, and record the largest discrepancies here (also printed on stderr). See regression.cpp,
//! "Derivative-based smoothing-parameter search", and tools/test_smoothing_search.cpp.
struct SmoothingDerivativeCheck
{
	std::string criterion;     // "REML", "ML", "GCV", "Laplace REML", "Laplace ML", "UBRE"
	int dimension = 0;         // number of coordinates
	double value = 0;          // criterion at the point checked
	double gradient_error = 0; // max |analytic − finite difference|
	double gradient_scale = 0; // max |gradient|
	double hessian_error = 0;  // max |analytic (or approximate) − difference of the analytic gradient|
	double hessian_scale = 0;  // max |Hessian|
	bool hessian_exact = true; // false: the search uses an approximation of the Hessian (non-Gaussian families)
};

const std::vector<SmoothingDerivativeCheck> &smoothing_derivative_checks();
void clear_smoothing_derivative_checks();

} // namespace phonometrica::stats

#endif // PHONOMETRICA_REGRESSION_HPP
