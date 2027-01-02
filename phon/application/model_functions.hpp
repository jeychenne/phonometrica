// Phonometrica — script functions and fields that give access to the coefficients of a model and to their distribution.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Registered by the application (data_table.cpp) and by phon_stats, the host of the statistical tests
// (test/stats_host/bindings.cpp), whose datasets are two different classes: each gives the function that makes one.

#ifndef PHONOMETRICA_MODEL_FUNCTIONS_HPP
#define PHONOMETRICA_MODEL_FUNCTIONS_HPP

#include <functional>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/string.hpp>

namespace phonometrica {

// A column of a result: texts or numbers.
struct ResultColumn
{
	String name;
	bool numeric = true;
	std::vector<double> numbers;
	std::vector<String> texts;
};

using DatasetMaker = std::function<Variant(const std::vector<ResultColumn> &columns, const String &label)>;

// The class Model must have been registered. Functions: linear_combination, get_random_effects, get_draws. Fields: vcov and
// the arrays that have one value per coefficient (stat, p, posterior_mean...), except se and coef_df.
void register_model_functions(Runtime &rt, DatasetMaker make_dataset);

} // namespace phonometrica

#endif // PHONOMETRICA_MODEL_FUNCTIONS_HPP
