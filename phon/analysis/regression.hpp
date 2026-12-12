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


//! Fits a negative binomial regression model via IWLS with alternating
//! profile likelihood for the overdispersion parameter θ.
//! \param y a count response vector.
//! \param X an N by M design matrix (first column is the intercept).
//! \param max_iter maximum number of outer iterations.
//! \return a Model with negbin family diagnostics (theta stored in Model::theta).
Model negbin(const Array<double> &y, const Array<double> &X,
             int max_iter = 50, const Array<double> &offset = Array<double>());


//! Fits a beta regression model via IWLS with alternating profile likelihood
//! for the precision parameter φ (Ferrari & Cribari-Neto, 2004).
//! Response y must be strictly in (0, 1).
//! \param y a proportion response vector in (0, 1).
//! \param X an N by M design matrix (first column is the intercept).
//! \param max_iter maximum number of outer iterations.
//! \return a Model with beta family diagnostics (phi stored in Model::phi).
Model beta_regression(const Array<double> &y, const Array<double> &X,
                      int max_iter = 50, const Array<double> &offset = Array<double>());


//! Generic GLM fitting by iteratively reweighted least squares (IRLS, Fisher
//! scoring) with a specified family; each weighted least-squares step is solved by
//! a QR factorisation of √W X with scaled columns, and the iteration stops on a
//! scale-invariant rule (see regression.cpp, audit A2-F3).
//! This is the unified entry point that logit() and poisson() delegate to.
//! Not suitable for negative binomial or beta (use negbin()/beta_regression() instead).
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
};


//! Fits a penalized linear regression model (Gaussian GAM) via penalized OLS
//! with one smoothing parameter per penalty selected by GCV (mgcv's default
//! method = "GCV.Cp") or, if reml is set, by REML (method = "REML").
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
//! \return a fitted Model with per-smooth EDF and test statistics in smooth_terms.
Model penalized_lm(const Array<double> &y, const Array<double> &X,
                   intptr_t n_parametric,
                   const std::vector<SmoothColumnRange> &smooth_ranges = {},
                   FittingCallback progress = nullptr,
                   const Array<double> &offset = Array<double>(),
                   bool reml = false,
                   double ar_rho = 0,
                   const std::vector<intptr_t> &ar_starts = {},
                   const PriorSpec *priors = nullptr,
                   const Array<String> *coef_names = nullptr);


//! Fits a penalized GLM (non-Gaussian GAM) via penalized IWLS, with one
//! smoothing parameter per penalty selected by outer iteration as in mgcv's
//! method = "GCV.Cp" (UBRE, for Poisson and binomial) or, if reml is set,
//! by REML (Laplace approximate marginal likelihood). Negative binomial,
//! beta and Student t always use REML, as mgcv does for its extended
//! families, with their extra parameters (θ; φ; σ and ν) estimated jointly
//! with λ. Each candidate is scored on the converged P-IRLS fit.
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
                    bool reml = false,
                    const PriorSpec *priors = nullptr,
                    const Array<String> *coef_names = nullptr);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_REGRESSION_HPP
