// Phonometrica — implementation of random_effects.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <algorithm>
#include <cmath>
#include <limits>
#include <phon/error.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/random_effects.hpp>

namespace phonometrica::stats {

RandomEffectEstimates estimate_random_effects(const Model &model, const String &group)
{
	RandomEffectEstimates out;
	const intptr_t G = model.random_effects.size();
	std::vector<intptr_t> wanted;
	intptr_t rows = 0;
	for (intptr_t g = 0; g < G; g++)
	{
		const auto &re = model.random_effects[g];
		if (!group.empty() && re.group_name != group) continue;
		if (re.conditional_modes.size() != re.nlevels * re.nterms || re.level_names.size() != re.nlevels
		    || re.term_names.size() != re.nterms)
			throw error("The random effects of '%' are not available: refit the model", re.group_name);
		wanted.push_back(g);
		rows += re.nlevels * re.nterms;
	}

	if (!wanted.empty())
	{
		// The prediction of an effect alone: x = 0, and z selects the effect of one level.
		ConditionalRows query;
		query.X = Eigen::MatrixXd::Zero(rows, model.nfixed);
		query.level.assign((size_t) G, std::vector<intptr_t>((size_t) rows, -1));
		for (intptr_t g = 0; g < G; g++) query.Z.push_back(Eigen::MatrixXd::Zero(rows, model.random_effects[g].nterms));
		intptr_t row = 0;
		for (intptr_t g : wanted)
		{
			const auto &re = model.random_effects[g];
			for (intptr_t l = 0; l < re.nlevels; l++)
			{
				for (intptr_t t = 0; t < re.nterms; t++, row++)
				{
					out.group.push_back(re.group_name);
					out.level.push_back(re.level_names[l]);
					out.term.push_back(re.term_names[t]);
					out.estimate.push_back(re.conditional_modes[l * re.nterms + t]);
					query.level[(size_t) g][(size_t) row] = l;
					query.Z[(size_t) g](row, t) = 1.0;
				}
			}
		}
		const auto variance = conditional_prediction_variance(model, query);
		if (!variance.ok) throw error("The standard errors of the random effects cannot be computed: %", variance.error);
		for (double v : variance.pev) out.se.push_back(v >= 0 ? std::sqrt(v) : std::numeric_limits<double>::quiet_NaN());
	}

	for (intptr_t k = 0; k < model.smooth_terms.size(); k++)
	{
		const auto &sm = model.smooth_terms[k];
		if (sm.is_factor_smooth() || !sm.is_random_smooth() || (!group.empty() && sm.variable != group)) continue;
		const auto &levels = sm.basis_data.levels;
		if (levels.size() != sm.col_count || sm.col_start + sm.col_count > model.beta.size()
		    || model.se.size() != model.beta.size())
			throw error("The random effects of '%' are not available: refit the model", sm.variable);
		for (intptr_t l = 0; l < levels.size(); l++)
		{
			out.group.push_back(sm.variable);
			out.level.push_back(levels[l]);
			out.term.push_back(sm.by.empty() ? String("Intercept") : sm.by);
			out.estimate.push_back(model.beta[sm.col_start + l]);
			out.se.push_back(model.se[sm.col_start + l]);
		}
	}

	if (out.group.empty())
	{
		if (group.empty()) throw error("The model has no random effects by group");
		throw error("The model has no random effects for '%'", group);
	}
	return out;
}

} // namespace phonometrica::stats
