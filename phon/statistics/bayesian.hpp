// Phonometrica — INLA-style approximate Bayesian inference.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Phase 1 (this file): models without random effects (bayesian_adjust).
//   - Gaussian: given σ the posterior of β is normal (conjugate); σ has its prior and is integrated
//     out by quadrature over log σ: β is a mixture of normals, sd(residual) and the marginal
//     likelihood are exact up to quadrature error.
//   - Binomial, Poisson: the posterior mode by Newton's method on the log posterior (finite also
//     when the data are separated), the normal approximation at the mode, its mean moved by the
//     simplified Laplace correction.
//
// Phase 2 (mixed_model.cpp): full grid-based integration over hyperparameters for
//   mixed-effects models.  Provides mixture posteriors for β and marginal posteriors
//   for variance components, dispersion parameters, and residual SD.
//   Includes the simplified Laplace correction (Tierney-Kadane skewness adjustment
//   via third derivatives) for non-Gaussian GLMMs.
//
// References:
//   Rue, Martino & Chopin (2009). Approximate Bayesian inference for latent Gaussian
//     models by using integrated nested Laplace approximations. JRSS-B 71(2).
//   Tierney, L. & Kadane, J. B. (1986). Accurate approximations for posterior
//     moments and marginal densities. JASA 81(393).
//
// Credits: reimplements, from the publications above, the method of integrated nested Laplace approximations of
// R-INLA (Håvard Rue, Finn Lindgren, Elias Teixeira Krainski; MIT), with PC priors (Simpson et al. 2017; see
// prior.hpp). Validated against INLA 25.10.19 and against brms 2.22.0 (Paul-Christian Bürkner; GPL-2; Bürkner 2017),
// whose MCMC results serve as the reference; no code of R-INLA or brms is used. The names of the variance parameters,
// sd(term|group) and sd(residual), follow brms's printed names.
//
// Note: The core architecture and integration logic were designed and authored by Julien Eychenne. The statistical
// estimation logic in this file was developed with the assistance of Claude Opus 4.6 and later (Anthropic), based on
// published statistical literature and reference R implementations. All AI-assisted logic has been manually audited,
// refactored, and validated against a diverse suite of datasets and reference R packages to ensure mathematical
// accuracy and implementation integrity. While every effort has been made to ensure reliability, this software is
// provided without a guarantee of being bug-free. In the event that discrepancies or errors are discovered, the author
// will do his best to address them.

#ifndef PHONOMETRICA_BAYESIAN_HPP
#define PHONOMETRICA_BAYESIAN_HPP

#include <phon/statistics/model.hpp>
#include <phon/statistics/prior.hpp>

namespace phonometrica::stats {

//! Turn the maximum-likelihood fit of a model without random effects
//! (Gaussian, binomial, Poisson) into its Bayesian fit under `priors`
//! (audit A5a-F6, F7, F8): see Phase 1 above.
//!
//! Preconditions: model.beta, model.vcov, model.coef_names, and the design
//! (model.X, model.y) of the fit. Without the design (or for another family)
//! the older one-step update from the maximum-likelihood fit is applied:
//! posterior precision = inverse of vcov + prior precision.
//!
//! Fills posterior_mean, posterior_mode, posterior_median, posterior_sd,
//! ci_lower, ci_upper, pd, the hyperparameters (sd(residual)), the log
//! marginal likelihood, WAIC and LOO, sets estimation = Bayesian and stores
//! the PriorSpec.
//!
//! \param model  the fitted frequentist Model (modified in place)
//! \param priors the prior specification
void bayesian_adjust(Model &model, const PriorSpec &priors);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_BAYESIAN_HPP
