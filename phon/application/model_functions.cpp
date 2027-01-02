// Phonometrica — implementation of model_functions.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <phon/application/model_functions.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/error.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/posterior_draws.hpp>
#include <phon/statistics/random_effects.hpp>

namespace phonometrica {

using stats::Model;

namespace {

constexpr int64_t DEFAULT_DRAWS = 4000;
constexpr double MAX_DRAWN_VALUES = 2e8; // 1.6 GB

Variant key(const char *name) { return Variant::make(String(name)); }

// The statistics layer throws standard exceptions: make them errors of the script.
template<class F>
auto guarded(Isolate &iso, F &&f) -> decltype(f())
{
	std::string message;
	try { return f(); }
	catch (RuntimeError &) { throw; }
	catch (std::exception &e) { message = e.what(); }
	iso.raise(String(message), 0);
}

// An array that has one value per coefficient. The basis functions of smooth terms are not summarised or tested one by
// one: their values are those of `rest` if it is given, and nan otherwise.
NumArray per_coefficient(const Model &m, const Array<double> &values, const Array<double> *rest = nullptr)
{
	const intptr_t n = values.size(), p = m.beta.size();
	const bool smooths = !m.smooth_terms.empty() && n > 0;
	NumArray out = NumArray::make_1d(smooths ? std::max(n, p) : n);
	double *d = out.detach();
	for (intptr_t i = 0; i < out.size(); i++)
	{
		if (i < n && (!smooths || i < m.nfixed)) d[i] = values[i];
		else d[i] = rest && i < rest->size() ? (*rest)[i] : std::numeric_limits<double>::quiet_NaN();
	}
	return out;
}

// The weights of linear_combination: an array with one number per coefficient, or a table that gives those of some
// coefficients by name.
std::vector<double> weights_of(const Model &m, const Table &table)
{
	std::vector<double> l((size_t) m.beta.size(), 0.0);
	List keys = table.keys();
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		const Variant k = keys.get(i);
		const Variant v = table.get(k);
		if (!k.is<String>() || !v.is_number())
			throw error("linear_combination: the weights must be numbers, associated with names of coefficients");
		const String name = k.to<String>();
		intptr_t j = 0;
		while (j < m.coef_names.size() && m.coef_names[j] != name) j++;
		if (j >= (intptr_t) l.size())
		{
			std::string known;
			const intptr_t shown = std::min<intptr_t>(m.nfixed, 30);
			for (intptr_t c = 0; c < shown; c++)
				known += (c ? ", \"" : "\"") + std::string(m.coef_names[c].data(), (size_t) m.coef_names[c].size()) + "\"";
			if (shown < m.coef_names.size()) known += "...";
			throw error("linear_combination: the model has no coefficient \"%\". Its coefficients are %", name, known);
		}
		l[(size_t) j] = v.to<double>();
	}
	return l;
}

std::vector<double> numbers_of(const NumArray &a)
{
	const NumArray packed = a.packed();
	return std::vector<double>(packed.values(), packed.values() + packed.size());
}

Table combine(Isolate &iso, const Model &m, const std::vector<double> &weights, const Table &options)
{
	double level = 0.95;
	std::vector<double> rope;
	List keys = options.keys();
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		const Variant k = keys.get(i);
		const Variant v = options.get(k);
		const String name = k.is<String>() ? k.to<String>() : String("?");
		if (name == "level")
		{
			level = v.is_number() ? v.to<double>() : -1;
			if (!(level > 0 && level < 1))
				iso.raise(String("[Value error] linear_combination: \"level\" must be between 0 and 1"), 0);
		}
		else if (name == "rope")
		{
			if (v.is<NumArray>()) rope = numbers_of(v.to<NumArray>());
			else if (v.is<List>())
			{
				List limits = v.to<List>();
				for (intptr_t n = 1; n <= limits.size(); n++)
					rope.push_back(limits.get(n).is_number() ? limits.get(n).to<double>() : std::nan(""));
			}
			if (rope.size() != 2 || !(rope[0] <= rope[1]))
				iso.raise(String("[Value error] linear_combination: \"rope\" must contain two numbers in ascending order, "
				                 "such as [-20, 20]"), 0);
			if (!m.is_bayesian())
				iso.raise(String("[Value error] linear_combination: \"rope\" only applies to a Bayesian model"), 0);
		}
		else
		{
			iso.raise(String::format("[Value error] linear_combination options: unknown key \"%s\". Supported keys: "
			                         "\"level\", \"rope\".", name.data()), 0);
		}
	}
	return guarded(iso, [&] {
		if (std::all_of(weights.begin(), weights.end(), [](double w) { return w == 0.0; }))
			throw error("linear_combination: at least one weight must be different from 0");
		if (!std::all_of(weights.begin(), weights.end(), [](double w) { return std::isfinite(w); }))
			throw error("linear_combination: the weights must be finite numbers");
		const auto r = stats::linear_combination(m, weights, level, rope.empty() ? nullptr : rope.data());
		Table out;
		auto put = [&out](const char *name, double value) { out.set(key(name), Variant::make(value)); };
		put("estimate", r.estimate);
		put("se", r.se);
		put("lower", r.lower);
		put("upper", r.upper);
		if (m.is_bayesian())
		{
			put("pd", r.pd);
			if (!rope.empty()) put("rope", r.rope);
		}
		else
		{
			put("stat", r.stat);
			put("df", r.df);
			put("p", r.p_value);
		}
		String warning = stats::posthoc_fit_warning(m);
		if (!r.posterior_note.empty())
		{
			if (!warning.empty()) warning.append(" ");
			warning.append(r.posterior_note);
		}
		out.set(key("warning"), Variant::make(warning));
		return out;
	});
}

Variant random_effects(Isolate &iso, const DatasetMaker &make_dataset, const Model &m, const String &group)
{
	return guarded(iso, [&] {
		auto r = stats::estimate_random_effects(m, group);
		std::vector<ResultColumn> columns(5);
		const char *names[5] = {"Group", "Level", "Term", "Estimate", "SE"};
		std::vector<String> *texts[3] = {&r.group, &r.level, &r.term};
		for (int j = 0; j < 5; j++)
		{
			columns[(size_t) j].name = names[j];
			columns[(size_t) j].numeric = j >= 3;
			if (j < 3) columns[(size_t) j].texts = std::move(*texts[j]);
		}
		columns[3].numbers = std::move(r.estimate);
		columns[4].numbers = std::move(r.se);
		return make_dataset(columns, String("random effects"));
	});
}

Variant draws(Isolate &iso, const DatasetMaker &make_dataset, const Model &m, int64_t n)
{
	if (n < 1)
		iso.raise(String("[Value error] get_draws: the number of draws must be at least 1"), 0);
	if ((double) n * (double) m.beta.size() > MAX_DRAWN_VALUES)
		iso.raise(String("[Value error] get_draws: this number of draws is too large for the number of coefficients"), 0);
	return guarded(iso, [&] {
		const auto r = stats::draw_posterior(m, (intptr_t) n, iso.random());
		std::vector<ResultColumn> columns(r.names.size());
		for (size_t j = 0; j < columns.size(); j++)
		{
			columns[j].name = r.names[j];
			columns[j].numbers.assign(r.values.begin() + (intptr_t) j * r.count, r.values.begin() + (intptr_t) (j + 1) * r.count);
		}
		return make_dataset(columns, String("draws"));
	});
}

} // namespace


void register_model_functions(Runtime &rt, DatasetMaker make_dataset)
{
	// linear_combination(model, weights [, options]): a linear combination of the coefficients, on the scale of the link,
	// with its interval and its test (stats::linear_combination). Options: "level" (0.95) and, for a Bayesian model, "rope".
	// Keys of the result: estimate, se, lower, upper, warning; stat, df, p (frequentist) or pd, rope (Bayesian).
	rt.add_function("linear_combination", [](Isolate &iso, const Model &m, const Table &weights) -> Table {
		return combine(iso, m, guarded(iso, [&] { return weights_of(m, weights); }), Table());
	});
	rt.add_function("linear_combination", [](Isolate &iso, const Model &m, const Table &weights, const Table &options) -> Table {
		return combine(iso, m, guarded(iso, [&] { return weights_of(m, weights); }), options);
	});
	rt.add_function("linear_combination", [](Isolate &iso, const Model &m, const NumArray &weights) -> Table {
		return combine(iso, m, numbers_of(weights), Table());
	});
	rt.add_function("linear_combination", [](Isolate &iso, const Model &m, const NumArray &weights, const Table &options) -> Table {
		return combine(iso, m, numbers_of(weights), options);
	});

	// get_random_effects(model [, group]): the estimated random effects, one row per effect of a level (Group, Level, Term,
	// Estimate, SE). The dataset is not added to the project.
	rt.add_function("get_random_effects", [make_dataset](Isolate &iso, const Model &m) -> Variant {
		return random_effects(iso, make_dataset, m, String());
	});
	rt.add_function("get_random_effects", [make_dataset](Isolate &iso, const Model &m, const String &group) -> Variant {
		if (group.empty()) iso.raise(String("[Value error] get_random_effects: the name of the grouping factor is empty"), 0);
		return random_effects(iso, make_dataset, m, group);
	});

	// get_draws(model [, n]): n draws (4,000 by default) from the posterior distribution of a Bayesian model, one column per
	// coefficient and per other parameter (stats::draw_posterior). The dataset is not added to the project.
	rt.add_function("get_draws", [make_dataset](Isolate &iso, const Model &m) -> Variant {
		return draws(iso, make_dataset, m, DEFAULT_DRAWS);
	});
	rt.add_function("get_draws", [make_dataset](Isolate &iso, const Model &m, int64_t n) -> Variant {
		return draws(iso, make_dataset, m, n);
	});

	// The covariance matrix of the coefficients, in the order of coef_names.
	rt.add_field<Model>("vcov", [](const Model &m) {
		if (!m.has_vcov()) return NumArray::make_2d(0, 0);
		NumArray out = NumArray::make_2d(m.vcov.nrow(), m.vcov.ncol());
		std::copy(m.vcov.data(), m.vcov.data() + m.vcov.size(), out.detach());
		return out;
	});

	// As many values as coef_names, also in a model with smooth terms.
	rt.add_field<Model>("stat", [](const Model &m) { return per_coefficient(m, m.stat); });
	rt.add_field<Model>("p", [](const Model &m) { return per_coefficient(m, m.p); });
	rt.add_field<Model>("posterior_mean", [](const Model &m) { return per_coefficient(m, m.posterior_mean, &m.beta); });
	rt.add_field<Model>("posterior_sd", [](const Model &m) { return per_coefficient(m, m.posterior_sd, &m.se); });
	rt.add_field<Model>("posterior_mode", [](const Model &m) { return per_coefficient(m, m.posterior_mode); });
	rt.add_field<Model>("posterior_median", [](const Model &m) { return per_coefficient(m, m.posterior_median); });
	rt.add_field<Model>("ci_lower", [](const Model &m) { return per_coefficient(m, m.ci_lower); });
	rt.add_field<Model>("ci_upper", [](const Model &m) { return per_coefficient(m, m.ci_upper); });
	rt.add_field<Model>("pd", [](const Model &m) { return per_coefficient(m, m.pd); });
}

} // namespace phonometrica
