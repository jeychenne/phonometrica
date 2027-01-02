// Phonometrica engine — random numbers standard library (architecture §12).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// random() and set_seed(). All the random functions of scripts draw from the stream of their Isolate (Isolate::random),
// with the samplers of base/random_stream.hpp, so that a seed gives the same numbers on every platform (see there for the
// last bits). shuffle and sample are in lib/list.cpp.

// Compiled with -ffp-contract=off, like base/random_stream.cpp (CMakeLists.txt).

#include <phon/engine/base/random_stream.hpp>
#include <phon/engine/lib/lib.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/isolate.hpp>

#include <cmath>
#include <limits>
#include <string>

namespace phonometrica {

namespace {

// Kind of the stream of a script after set_seed (random_stream.hpp, stream_key): an ASCII word.
constexpr uint64_t STREAM_SCRIPT = 0x7363726970747321ull; // "scripts!"

// The values that a parameter accepts.
enum class Domain { Any, NonNegative, Positive, Probability, OpenProbability };

// A parameter of a distribution: its name, its values, and its default value (nan if it must be given).
struct Parameter
{
	const char *name;
	Domain domain;
	double initial;
};

constexpr double REQUIRED = std::numeric_limits<double>::quiet_NaN();

// A distribution. The names and the parameters are those of the families of models, where there is one.
struct Distribution
{
	const char *name;
	Parameter first, second, third; // a null name: no such parameter
	double (*draw)(RandomStream &r, double a, double b, double c);
};

constexpr Parameter NONE{nullptr, Domain::Any, 0.0};

const Distribution distributions[] = {
	{"uniform", {"min", Domain::Any, 0.0}, {"max", Domain::Any, 1.0}, NONE,
	 [](RandomStream &r, double a, double b, double) { return a + (b - a) * r.uniform(); }},
	{"gaussian", {"mean", Domain::Any, 0.0}, {"sd", Domain::NonNegative, 1.0}, NONE,
	 [](RandomStream &r, double mean, double sd, double) { return mean + sd * r.normal(); }},
	{"student", {"mean", Domain::Any, 0.0}, {"sigma", Domain::NonNegative, 1.0}, {"nu", Domain::Positive, REQUIRED},
	 [](RandomStream &r, double mean, double sigma, double nu) { return mean + sigma * r.student_t(nu); }},
	{"binomial", {"p", Domain::Probability, REQUIRED}, NONE, NONE,
	 [](RandomStream &r, double p, double, double) { return r.bernoulli(p); }},
	{"poisson", {"mean", Domain::NonNegative, REQUIRED}, NONE, NONE,
	 [](RandomStream &r, double mean, double, double) { return r.poisson(mean); }},
	{"negbin", {"mean", Domain::NonNegative, REQUIRED}, {"theta", Domain::Positive, REQUIRED}, NONE,
	 [](RandomStream &r, double mean, double theta, double) { return r.negative_binomial(mean, theta); }},
	{"beta", {"mean", Domain::OpenProbability, REQUIRED}, {"phi", Domain::Positive, REQUIRED}, NONE,
	 [](RandomStream &r, double mean, double phi, double) { return r.beta(mean * phi, (1.0 - mean) * phi); }},
	{"gamma", {"shape", Domain::Positive, REQUIRED}, {"rate", Domain::Positive, 1.0}, NONE,
	 [](RandomStream &r, double shape, double rate, double) { return r.gamma(shape) / rate; }},
};

const char *domain_message(Domain d)
{
	switch (d)
	{
	case Domain::NonNegative: return "must be a finite number that is not negative";
	case Domain::Positive: return "must be a finite number greater than 0";
	case Domain::Probability: return "must be between 0 and 1";
	case Domain::OpenProbability: return "must be between 0 and 1, both excluded";
	default: return "must be a finite number";
	}
}

bool in_domain(Domain d, double x)
{
	if (!std::isfinite(x))
		return false;
	switch (d)
	{
	case Domain::NonNegative: return x >= 0.0;
	case Domain::Positive: return x > 0.0;
	case Domain::Probability: return x >= 0.0 && x <= 1.0;
	case Domain::OpenProbability: return x > 0.0 && x < 1.0;
	default: return true;
	}
}

// The value of a parameter in a call: one number, or one per draw.
struct Argument
{
	double number = 0.0;
	NumArray array = NumArray::make_1d(0);
	const double *values = nullptr; // those of the array, if there is one

	double at(intptr_t i) const { return values ? values[i] : number; }
};

[[noreturn]] void fail(Isolate &iso, const char *kind, const std::string &text)
{
	iso.raise(String(std::string("[") + kind + " error] random: " + text), 0);
}

const Distribution &find_distribution(Isolate &iso, const String &name)
{
	std::string known;
	for (auto &d : distributions)
	{
		if (name == d.name)
			return d;
		known += std::string(known.empty() ? "" : ", ") + '"' + d.name + '"';
	}
	fail(iso, "Value", "unknown distribution \"" + std::string(name.data(), size_t(name.size())) + "\". The distributions are " + known);
}

// n < 0: the call gives no number of values. The result is then a number, or an array if a parameter is one.
Variant draw_values(Isolate &iso, int64_t n, const String &name, const Table &options)
{
	const Distribution &d = find_distribution(iso, name);
	const Parameter *params[3] = {&d.first, &d.second, &d.third};
	Argument args[3];
	bool given[3] = {false, false, false};
	bool has_array = false;
	List keys = options.keys();
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		const Variant k = keys.get(i);
		const std::string key = k.is<String>() ? std::string(k.to<String>().view()) : std::string();
		int j = 0;
		while (j < 3 && !(params[j]->name && key == params[j]->name)) j++;
		if (j == 3)
		{
			std::string known;
			for (auto *p : params)
				if (p->name) known += std::string(known.empty() ? "" : ", ") + '"' + p->name + '"';
			fail(iso, "Value", "unknown option \"" + key + "\". The options of \"" + d.name + "\" are " + known);
		}
		const Variant v = options.get(k);
		given[j] = true;
		if (v.is_number())
		{
			args[j].number = v.to<double>();
		}
		else if (v.is<NumArray>())
		{
			NumArray a = v.to<NumArray>();
			if (a.rank() != 1)
				fail(iso, "Value", "\"" + key + "\" must be a number or an array in one dimension");
			if (n < 0)
				n = a.size();
			if (a.size() != n)
				fail(iso, "Value", "\"" + key + "\" has " + std::to_string(a.size()) + " values instead of " + std::to_string(n));
			args[j].array = a.packed();
			args[j].values = args[j].array.values();
			has_array = true;
		}
		else
		{
			fail(iso, "Type", "\"" + key + "\" must be a number or an array");
		}
	}
	for (int j = 0; j < 3; j++)
	{
		if (!params[j]->name)
			continue;
		if (!given[j])
		{
			if (std::isnan(params[j]->initial))
				fail(iso, "Value", std::string("the distribution \"") + d.name + "\" needs the option \"" + params[j]->name + "\"");
			args[j].number = params[j]->initial;
		}
		// nan stands for a missing value, and gives a missing value.
		const intptr_t count = args[j].values ? n : 1;
		for (intptr_t i = 0; i < count; i++)
		{
			const double x = args[j].at(i);
			if (!std::isnan(x) && !in_domain(params[j]->domain, x))
				fail(iso, "Value", std::string("\"") + params[j]->name + "\" " + domain_message(params[j]->domain));
		}
	}

	RandomStream &r = iso.random();
	auto one = [&](intptr_t i) {
		const double a = args[0].at(i), b = args[1].at(i), c = args[2].at(i);
		if (std::isnan(a) || std::isnan(b) || std::isnan(c))
			return std::numeric_limits<double>::quiet_NaN();
		return d.draw(r, a, b, c);
	};
	if (n < 0 && !has_array)
		return Variant(Value::make(one(0)));
	NumArray out = NumArray::make_1d(n);
	double *x = out.detach();
	for (intptr_t i = 0; i < n; i++)
		x[i] = one(i);
	return Variant(out.to_value());
}

int64_t checked_count(Isolate &iso, int64_t n)
{
	if (n < 0)
		fail(iso, "Value", "the number of values cannot be negative");
	return n;
}

} // namespace

void register_random_lib()
{
	// set_seed(seed): the random numbers that follow are always the same for a given seed, until the end of the session.
	register_function("set_seed", [](Isolate &iso, int64_t seed) {
		iso.seed_random(stream_key(static_cast<uint64_t>(seed), STREAM_SCRIPT, 0));
	});

	// random(): a number between 0 (included) and 1 (excluded). random(n): an array of n such numbers.
	register_function("random", [](Isolate &iso) { return iso.random().uniform(); });
	register_function("random", [](Isolate &iso, int64_t n) {
		checked_count(iso, n);
		NumArray out = NumArray::make_1d(n);
		double *x = out.detach();
		RandomStream &r = iso.random();
		for (int64_t i = 0; i < n; i++)
			x[i] = r.uniform();
		return out;
	});
	// random([n,] distribution [, options]): see `distributions`.
	register_function("random", [](Isolate &iso, const String &name) { return draw_values(iso, -1, name, Table()); });
	register_function("random", [](Isolate &iso, const String &name, const Table &options) {
		return draw_values(iso, -1, name, options);
	});
	register_function("random", [](Isolate &iso, int64_t n, const String &name) {
		return draw_values(iso, checked_count(iso, n), name, Table());
	});
	register_function("random", [](Isolate &iso, int64_t n, const String &name, const Table &options) {
		return draw_values(iso, checked_count(iso, n), name, options);
	});
}

} // namespace phonometrica
