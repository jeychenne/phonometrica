// Phonometrica — estimated random effects of the levels of the grouping factors of a model (conditional modes, or BLUPs).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_RANDOM_EFFECTS_HPP
#define PHONOMETRICA_RANDOM_EFFECTS_HPP

#include <vector>
#include <phon/statistics/model.hpp>

namespace phonometrica::stats {

// One row per effect of a level: the (... | g) terms in the order of the model, then the smooths s(g, bs=re).
struct RandomEffectEstimates
{
	std::vector<String> group, level, term;
	std::vector<double> estimate;
	// The standard error of estimate − true effect. (... | g) terms: the root of the prediction-error variance at the
	// estimated variance parameters, which includes the uncertainty of the fixed effects
	// (conditional_prediction_variance), also for a Bayesian model. s(g, bs=re): the standard error of the coefficient.
	std::vector<double> se;
};

// `group`: a grouping factor, or an empty text for all of them. Throws if the model has no such factor, or if it was saved
// without the design of its random effects.
RandomEffectEstimates estimate_random_effects(const Model &model, const String &group);

} // namespace phonometrica::stats

#endif // PHONOMETRICA_RANDOM_EFFECTS_HPP
