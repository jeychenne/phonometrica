// Phonometrica — draws from the posterior distribution of a Bayesian model.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Each draw holds the values of all the coefficients at the same time, so that any function of them (a ratio, a contrast
// on another scale, the position of a maximum) can be calculated draw by draw. The distribution is that of the
// coefficient table:
//
//   - Binomial and Poisson models without random effects, and GAMs of the families other than the Gaussian: the weighted
//     draws that the fit has kept (PosteriorForm::draws, 8,000 at most) are resampled with their weights. They hold the
//     skewness of the posterior, but not the other parameters.
//   - Other models: a component of the mixture is drawn with its weight, then the coefficients from its normal
//     distribution (posterior_components.hpp), and the other parameters of this component: the standard deviations and
//     correlations of the (... | g) terms, and the dispersion. The latter only take the values of the integration points.
//   - The coefficients of the levels of a random-effect smooth, s(g, bs=re) or s(x, g, bs=fs): the components do not keep
//     the covariances between two levels, but Model::vcov does. Given the other coefficients, they are drawn from the
//     normal distribution that has the means and the covariances of the whole posterior.
//
// The random effects of a (... | g) term are not part of the posterior that a model keeps.

#ifndef PHONOMETRICA_POSTERIOR_DRAWS_HPP
#define PHONOMETRICA_POSTERIOR_DRAWS_HPP

#include <vector>
#include <phon/engine/base/random_stream.hpp>
#include <phon/statistics/model.hpp>

namespace phonometrica::stats {

struct PosteriorDraws
{
	intptr_t count = 0;            // number of draws
	std::vector<String> names;     // coefficients (Model::coef_names), then hyperparameters (as in Model::hyper_names)
	std::vector<double> values;    // count × names.size(): the draws of parameter j at j·count
};

// Throws std::runtime_error, with a message for the user, if the model has no posterior to draw from.
PosteriorDraws draw_posterior(const Model &model, intptr_t count, RandomStream &random);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_POSTERIOR_DRAWS_HPP
