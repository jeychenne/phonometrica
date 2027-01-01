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
 * Created: 19/07/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: script bindings of the headless statistics host (MIGRATION_NOTES step 4b). Registers the app classes       *
 * (DataTable, Dataset, Model, Prior) and the statistics natives on the NEW engine via the typed rt.add_function /     *
 * rt.add_class / rt.add_field surface — the same registrations the full cutover will use. Ported from the old         *
 * registrations in phon/application/data_table.cpp (fit/priors/model fields) and project.cpp (load).                  *
 *                                                                                                                     *
 * Conventions established here for the cutover branch:                                                                *
 *   - Analysis-layer throws (the formatted `error(...)` std::runtime_error) are converted to catchable script errors  *
 *     at the binding: every native that can throw takes a leading `Isolate &` and wraps its body in                   *
 *     `catch (std::exception &) -> iso.raise(...)`. The engine deliberately converts only RuntimeError/ScriptError.   *
 *   - Model field access is rt.add_field (step-4a gap G1, now an engine feature) — `model.loglik` works as before.    *
 *   - Script indices (get_cell row/col) are 1-based with negative-from-the-end support, converted here exactly like   *
 *     the old dim_index_from_script.                                                                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <map>
#include <cstdio>
#include <string>

#include <phon/runtime.hpp>

#include <phon/application/data_table.hpp> // the shim's headless table

#include <phon/analysis/export_r.hpp>
#include <phon/analysis/fitting.hpp>
#include <phon/analysis/model.hpp>
#include <phon/analysis/predict.hpp>
#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/collinearity.hpp>
#include <phon/analysis/posthoc_text.hpp>
#include <phon/analysis/mixed_model.hpp>
#include <phon/analysis/model_comparison.hpp>
#include <phon/analysis/prior.hpp>
#include <phon/analysis/posterior_predictive.hpp>
#include <phon/analysis/scaled_residuals.hpp>

#include "printers.hpp"

namespace phonometrica::stats_host {

namespace {

// ── conversions ──────────────────────────────────────────────────────

NumArray to_numarray(const Array<double> &a)
{
	NumArray out = NumArray::make_1d(a.size());
	double *d = out.detach();
	for (intptr_t i = 0; i < a.size(); ++i)
		d[i] = a[i];
	return out;
}

List to_string_list(const Array<String> &a)
{
	List out;
	for (intptr_t i = 0; i < a.size(); ++i)
		out.append(Variant::make(a[i]));
	return out;
}

// Convert a script exception message: analysis-layer throws become catchable
// script errors (the engine only auto-converts RuntimeError/ScriptError).
[[noreturn]] void raise_from(Isolate &iso, const std::exception &e)
{
	iso.raise(String(e.what()), 0);
}

// 1-based script index (negative counts from the end) -> 0-based, bounds-checked.
// The old engine's dim_index_from_script semantics.
intptr_t script_index(Isolate &iso, intptr_t i, intptr_t n, const char *what)
{
	intptr_t idx = (i > 0) ? i - 1 : (i < 0 ? n + i : -1);
	if (idx < 0 || idx >= n)
		iso.raise(String::format("[Index error] Invalid %s index: %ld", what, (long) i), 0);
	return idx;
}

// Parse a {variable: reference_level} table (fit() option "reference_levels").
std::map<String, String> parse_reference_levels(Isolate &iso, const Variant &v, const char *where)
{
	std::map<String, String> out;
	if (!v.is<Table>())
		iso.raise(String::format("[Type error] %s: \"reference_levels\" must be a table "
		                         "mapping variable names to levels",
		                         where),
		          0);
	Table t = v.to<Table>();
	List keys = t.keys();
	for (intptr_t i = 1; i <= keys.size(); ++i) // List::get is 1-based
	{
		Variant k = keys.get(i);
		try
		{
			out[k.to<String>()] = t.get(k).to<String>();
		}
		catch (std::exception &)
		{
			iso.raise(String::format("[Type error] %s: \"reference_levels\" keys and values must be "
			                         "strings",
			                         where),
			          0);
		}
	}
	return out;
}

// The fit() option "contrasts", as in DataTable::initialize: one coding for every factor ("treatment" or "sum"), or a table {variable: coding}.
void parse_factor_contrasts(Isolate &iso, const Variant &v, stats::FactorCoding &coding)
{
	auto is_sum = [&iso](const Variant &value) {
		bool sum = false;
		if (!value.is<String>())
			iso.raise(String("[Type error] fit() options: \"contrasts\" must be \"treatment\" or \"sum\", or a table "
			                 "mapping variable names to one of them, e.g. { \"Vowel\": \"sum\" }"), 0);
		String name = value.to<String>();
		if (!stats::parse_contrasts(name, sum))
			iso.raise(String::format("[Value error] fit() options: \"contrasts\" must be \"treatment\" or \"sum\" "
			                         "(got \"%s\")", name.data()), 0);
		return sum;
	};
	if (!v.is<Table>())
	{
		coding.default_sum = is_sum(v);
		return;
	}
	Table t = v.to<Table>();
	List keys = t.keys();
	for (intptr_t n = 1; n <= keys.size(); n++)
	{
		Variant k = keys.get(n);
		if (!k.is<String>())
			iso.raise(String("[Type error] fit() options: the keys of \"contrasts\" must be names of variables"), 0);
		coding.sum_contrasts[k.to<String>()] = is_sum(t.get(k));
	}
	coding.strict_contrasts = true;
}

// The options-Table parser of the old fit_opts callbacks: strict key/value
// validation ("fit_method" = ML | REML, or GCV (UBRE) for GAMs, case-insensitive; "reference_levels"
// = {variable: level}, the scripting counterpart of the analysis view's
// reference-level setting).
stats::FitOptions parse_fit_options(Isolate &iso, const Table &tab,
                                    stats::FactorCoding *coding = nullptr,
                                    Handle<stats::PriorSpec> *prior = nullptr)
{
	stats::FitOptions opts;
	List keys = tab.keys();
	for (intptr_t i = 1; i <= keys.size(); ++i) // List::get is 1-based
	{
		Variant k = keys.get(i);
		String key;
		try
		{
			key = k.to<String>();
		}
		catch (std::exception &)
		{
			iso.raise(String("[Type error] fit() options table: keys must be strings"), 0);
		}
		if (key == "fit_method")
		{
			String val = tab.get(k).to<String>();
			String upper = val.to_upper();
			if (upper == "ML")
				opts.method = stats::Method::ML;
			else if (upper == "REML")
				opts.method = stats::Method::REML;
			// GAMs: the smoothing criterion (audit A4-F8); "UBRE" is a synonym
			// of "GCV" (the criterion is GCV or UBRE by family).
			else if (upper == "GCV" || upper == "UBRE")
				opts.method = stats::Method::GCV;
			else
				iso.raise(String::format("[Value error] fit() options: \"fit_method\" must be "
				                         "\"ML\" or \"REML\", or for a GAM \"REML\", \"ML\" or \"GCV\" (got \"%s\")",
				                         val.data()),
				          0);
		}
		else if (key == "rho")
		{
			// AR(1) residuals (Gaussian GAMs): a number in (-1, 1), or "auto"
			// to choose it by profile REML.
			Variant v = tab.get(k);
			if (v.is<String>())
			{
				String val = v.to<String>();
				if (val.to_lower() != "auto")
					iso.raise(String::format("[Value error] fit() options: \"rho\" must be a number "
					                         "between -1 and 1, or \"auto\" (got \"%s\")", val.data()), 0);
				opts.ar.estimate = true;
			}
			else
			{
				double rho = v.to<double>();
				if (!(std::abs(rho) < 1.0))
					iso.raise(String::format("[Value error] fit() options: \"rho\" must lie strictly "
					                         "between -1 and 1 (got %g)", rho), 0);
				opts.ar.rho = rho;
			}
		}
		else if (key == "ar_start")
			opts.ar.start = tab.get(k).to<String>();
		else if (key == "series")
			opts.ar.series = tab.get(k).to<String>();
		else if (key == "time")
			opts.ar.time = tab.get(k).to<String>();
		else if (key == "quadrature")
		{
			// The likelihood by adaptive Gauss-Hermite quadrature with this
			// number of nodes (lme4's nAGQ); 1 is the Laplace approximation.
			Variant v = tab.get(k);
			double x = v.is_number() ? v.to<double>() : 0;
			if (x != std::floor(x) || x < 1 || x > 101)
				iso.raise(String("[Value error] fit() options: \"quadrature\" must be a number of nodes from 1 to 101"), 0);
			opts.quadrature = (int) x;
		}
		else if (key == "reference_levels" && coding)
		{
			coding->reference_levels = parse_reference_levels(iso, tab.get(k), "fit() options");
			opts.strict_reference_levels = true;
		}
		else if (key == "contrasts" && coding)
			parse_factor_contrasts(iso, tab.get(k), *coding);
		else if (key == "prior" && prior)
			*prior = tab.get(k).to<Handle<stats::PriorSpec>>();
		else
		{
			iso.raise(String::format("[Value error] fit() options: unknown key \"%s\". "
			                         "Supported keys: \"fit_method\", \"reference_levels\", \"contrasts\", \"rho\", "
			                         "\"ar_start\", \"series\", \"time\", \"quadrature\", \"prior\".",
			                         key.data()),
			          0);
		}
	}
	// As in the application, where every frequentist option is refused with a prior.
	if (prior && *prior && opts.quadrature > 1)
		iso.raise(String("[Value error] fit() options: \"quadrature\" does not apply to a Bayesian fit (with \"prior\")"), 0);
	return opts;
}

// ── registration groups ──────────────────────────────────────────────

void register_classes(Runtime &rt)
{
	Class *object = rt.get_class("Object");
	Class *dt = rt.add_class<DataTable>("DataTable", object);
	rt.add_class<Dataset>("Dataset", dt);
	rt.add_class<stats::Model>("Model", object);
	// Script name "PriorSpec", NOT "Prior": a registered class name resolves at
	// compile time, so `Prior()` in a script would parse as (forbidden) construction
	// of a builtin instead of a call to the factory generic below. The old engine
	// hung a constructor on the class; the new-engine idiom is class "PriorSpec" +
	// factory function "Prior" — old scripts' `Prior()` syntax is unchanged.
	rt.add_class<stats::PriorSpec>("PriorSpec", object);
}

void register_data_natives(Runtime &rt)
{
	// load(path) -> Dataset. The old native lives in project.cpp:1505 and also
	// imports the file into the project; headless there is no project.
	rt.add_function("load", [](Isolate &iso, const String &path) -> Handle<Dataset> {
		try
		{
			return Handle<Dataset>::make(path);
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});

	rt.add_function("get_cell",
	                [](Isolate &iso, DataTable &t, intptr_t row, intptr_t col) -> String {
		                intptr_t i = script_index(iso, row, t.row_count(), "row");
		                intptr_t j = script_index(iso, col, t.column_count(), "column");
		                return t.get_cell(i, j);
	                });

	rt.add_function("get_header", [](Isolate &iso, DataTable &t, intptr_t col) -> String {
		intptr_t j = script_index(iso, col, t.column_count(), "column");
		return t.get_header(j);
	});

	// get_column(table, column): NumArray for a numeric column, else a List of
	// String. Registered for a 1-based index and for a column name.
	auto column_value = [](DataTable &t, intptr_t j) -> Variant {
		if (t.is_numeric(j))
		{
			NumArray col = NumArray::make_1d(t.row_count());
			double *d = col.detach();
			for (intptr_t i = 0; i < t.row_count(); ++i)
			{
				const String cell = t.get_cell(i, j);
				bool ok = false;
				double val = cell.to_float(&ok);
				d[i] = ok ? val : std::nan("");
			}
			return Variant::make(col);
		}
		List items;
		for (intptr_t i = 0; i < t.row_count(); ++i)
			items.append(Variant::make(t.get_cell(i, j)));
		return Variant::make(items);
	};
	rt.add_function("get_column",
	                [column_value](Isolate &iso, DataTable &t, intptr_t col) -> Variant {
		                intptr_t j = script_index(iso, col, t.column_count(), "column");
		                return column_value(t, j);
	                });
	rt.add_function("get_column",
	                [column_value](Isolate &iso, DataTable &t, const String &name) -> Variant {
		                for (intptr_t j = 0; j < t.column_count(); ++j)
		                {
			                if (t.get_header(j) == name)
				                return column_value(t, j);
		                }
		                iso.raise(
		                    String::format("[Index error] No column named \"%s\"", name.data()),
		                    0);
	                });

	// add_column(table, values, name): the old `append(table, ...)` column natives
	// (data_table.cpp:2576-2577). RENAMED for the new engine: `append`'s stdlib
	// methods mark parameter 1 as a write-back ref, and ref-masks are uniform per
	// generic — a mask-0 DataTable& overload is rejected (step-4b engine gap G6).
	rt.add_function("add_column",
	                [](Isolate &iso, DataTable &t, const List &values, const String &name) {
		                if (values.size() != t.row_count())
			                iso.raise(String::format(
			                              "add_column: list has %ld elements but table has %ld rows",
			                              (long) values.size(), (long) t.row_count()),
			                          0);
		                Array<String> cells;
		                for (intptr_t i = 1; i <= values.size(); ++i) // List::get is 1-based
			                cells.append(values.get(i).to<String>());
		                t.add_text_column(name, cells);
	                });
	rt.add_function("add_column",
	                [](Isolate &iso, DataTable &t, const NumArray &arr, const String &name) {
		                if (arr.size() != t.row_count())
			                iso.raise(String::format(
			                              "add_column: array has %ld elements but table has %ld rows",
			                              (long) arr.size(), (long) t.row_count()),
			                          0);
		                NumArray flat = arr.contiguous();
		                t.add_numeric_column(name, flat.data() + flat.offset(), flat.size());
	                });

	// Table fields (the old dataset_get_field surface that makes sense headless).
	rt.add_field<DataTable>("path", [](const DataTable &t) { return t.path(); });
	rt.add_field<DataTable>("nrow", [](const DataTable &t) { return t.row_count(); });
	rt.add_field<DataTable>("length", [](const DataTable &t) { return t.row_count(); });
	rt.add_field<DataTable>("ncol", [](const DataTable &t) { return t.column_count(); });
	rt.add_field<DataTable>("empty", [](const DataTable &t) { return t.row_count() == 0; });
	rt.add_field<DataTable>("headers", [](const DataTable &t) {
		List out;
		for (intptr_t j = 0; j < t.column_count(); ++j)
			out.append(Variant::make(t.get_header(j)));
		return out;
	});
}

// The notice of a Bayesian fit that is likely to take long (fix batch 30;
// stats::FitNoticeScope), printed at once; the fit goes on. As in
// DataTable::initialize.
static stats::FitNoticeScope::Hook fit_notice(Isolate &iso)
{
	return [&iso](const String &notice) -> bool {
		iso.write_output(String::format("Note: %s\n", notice.data()));
		std::fflush(stdout);   // at once, also when the output goes to a file
		return true;
	};
}

void register_fit(Runtime &rt)
{
	// fit(formula, data) — Gaussian.
	rt.add_function(
	    "fit", [](Isolate &iso, const String &formula, DataTable &data) -> Handle<stats::Model> {
		    try
		    {
			    auto model = stats::fit(data, stats::Formula::parse(formula), "gaussian");
			    model.compute_pseudo_r2();
			    return Handle<stats::Model>::make(std::move(model));
		    }
		    catch (std::exception &e)
		    {
			    raise_from(iso, e);
		    }
	    });

	// fit(formula, data, family).
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data,
	                   const String &family) -> Handle<stats::Model> {
		                try
		                {
			                auto model = stats::fit(data, stats::Formula::parse(formula), family);
			                model.compute_pseudo_r2();
			                return Handle<stats::Model>::make(std::move(model));
		                }
		                catch (std::exception &e)
		                {
			                raise_from(iso, e);
		                }
	                });

	// fit(formula, data, options) — Gaussian + options.
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data,
	                   const Table &options) -> Handle<stats::Model> {
		                stats::FactorCoding coding;
		                Handle<stats::PriorSpec> prior;
		                auto opts = parse_fit_options(iso, options, &coding, &prior);
		                try
		                {
			                const auto f = stats::Formula::parse(formula);
			                auto model = prior ? stats::fit(data, f, "gaussian", *prior, coding)
			                                   : stats::fit(data, f, "gaussian", opts, coding);
			                model.compute_pseudo_r2();
			                return Handle<stats::Model>::make(std::move(model));
		                }
		                catch (std::exception &e)
		                {
			                raise_from(iso, e);
		                }
	                });

	// fit(formula, data, family, options).
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data, const String &family,
	                   const Table &options) -> Handle<stats::Model> {
		                stats::FactorCoding coding;
		                Handle<stats::PriorSpec> prior;
		                auto opts = parse_fit_options(iso, options, &coding, &prior);
		                try
		                {
			                const auto f = stats::Formula::parse(formula);
			                auto model = prior ? stats::fit(data, f, family, *prior, coding)
			                                   : stats::fit(data, f, family, opts, coding);
			                model.compute_pseudo_r2();
			                return Handle<stats::Model>::make(std::move(model));
		                }
		                catch (std::exception &e)
		                {
			                raise_from(iso, e);
		                }
	                });

	// fit(formula, data, prior) — Bayesian, Gaussian.
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data,
	                   const stats::PriorSpec &priors) -> Handle<stats::Model> {
		                try
		                {
			                stats::FitNoticeScope notice(fit_notice(iso));
			                auto model =
			                    stats::fit(data, stats::Formula::parse(formula), "gaussian", priors);
			                model.compute_pseudo_r2();
			                return Handle<stats::Model>::make(std::move(model));
		                }
		                catch (std::exception &e)
		                {
			                raise_from(iso, e);
		                }
	                });

	// fit(formula, data, family, prior) — Bayesian.
	rt.add_function("fit",
	                [](Isolate &iso, const String &formula, DataTable &data, const String &family,
	                   const stats::PriorSpec &priors) -> Handle<stats::Model> {
		                try
		                {
			                stats::FitNoticeScope notice(fit_notice(iso));
			                auto model =
			                    stats::fit(data, stats::Formula::parse(formula), family, priors);
			                model.compute_pseudo_r2();
			                return Handle<stats::Model>::make(std::move(model));
		                }
		                catch (std::exception &e)
		                {
			                raise_from(iso, e);
		                }
	                });

	rt.add_function("get_coef",
	                [](const stats::Model &m) -> NumArray { return to_numarray(m.beta); });

	rt.add_function("summarize",
	                [](Isolate &iso, const stats::Model &m) { print_model_summary(iso, m); });

	// sum_contrast_note(model) -> String: the text below the fixed effects of
	// the summary that describes the sum contrasts (empty without any).
	rt.add_function("sum_contrast_note", [](const stats::Model &m) -> String { return stats::sum_contrast_note(m); });

	rt.add_function("compare", [](Isolate &iso, const stats::Model &m1, const stats::Model &m2) {
		try
		{
			print_model_comparison(iso, m1, m2);
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
}

void register_priors(Runtime &rt)
{
	// Prior() was an add_constructor on the old engine; new-engine classes are not
	// script-constructible, so the same call syntax is provided by a factory generic.
	rt.add_function("Prior", []() -> Handle<stats::PriorSpec> {
		return Handle<stats::PriorSpec>::make(stats::PriorSpec::default_spec());
	});

	// Every setter checks its values (audit A5a-F11); fit() checks them again.
	auto check = [](Isolate &iso, const std::string &e) {
		if (!e.empty()) iso.raise(String(e.c_str()), 0);
	};

	rt.add_function("set_fixed", [check](Isolate &iso, stats::PriorSpec &prior, double mean, double sd) {
		check(iso, stats::check_normal_prior("set_fixed", mean, sd));
		prior.fixed_effects.mean = mean;
		prior.fixed_effects.sd = sd;
		prior.fixed_auto = false;
	});

	rt.add_function("set_fixed",
	                [check](Isolate &iso, stats::PriorSpec &prior, const String &name, double mean, double sd) {
		                check(iso, stats::check_normal_prior("set_fixed", mean, sd));
		                stats::NormalPrior np;
		                np.mean = mean;
		                np.sd = sd;
		                prior.coefficient_priors[name] = np;
	                });

	auto parse_variance_type = [](Isolate &iso, const String &s) -> stats::VariancePriorType {
		if (s == "pc")
			return stats::VariancePriorType::PC;
		if (s == "half_cauchy")
			return stats::VariancePriorType::HalfCauchy;
		if (s == "half_normal")
			return stats::VariancePriorType::HalfNormal;
		iso.raise(String::format("Unknown variance prior type: \"%s\". Expected \"pc\", "
		                         "\"half_cauchy\", or \"half_normal\"",
		                         s.data()),
		          0);
	};

	rt.add_function("set_variance", [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior,
	                                                      const String &type, double param1) {
		auto t = parse_variance_type(iso, type);
		check(iso, stats::check_variance_prior("set_variance", t, param1, prior.variance_components.param2));
		prior.variance_components.type = t;
		prior.variance_components.param1 = param1;
		prior.variance_auto = false;
	});

	rt.add_function("set_variance",
	                [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior,
	                                      const String &type, double param1, double param2) {
		                check(iso, stats::check_variance_prior("set_variance", parse_variance_type(iso, type), param1, param2));
		                prior.variance_components.type = parse_variance_type(iso, type);
		                prior.variance_components.param1 = param1;
		                prior.variance_components.param2 = param2;
		                prior.variance_auto = false;
	                });

	rt.add_function("set_residual", [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior,
	                                                      const String &type, double param1) {
		auto t = parse_variance_type(iso, type);
		check(iso, stats::check_variance_prior("set_residual", t, param1, prior.residual.param2));
		prior.residual.type = t;
		prior.residual.param1 = param1;
		prior.residual_auto = false;
	});

	rt.add_function("set_residual",
	                [parse_variance_type, check](Isolate &iso, stats::PriorSpec &prior,
	                                      const String &type, double param1, double param2) {
		                check(iso, stats::check_variance_prior("set_residual", parse_variance_type(iso, type), param1, param2));
		                prior.residual.type = parse_variance_type(iso, type);
		                prior.residual.param1 = param1;
		                prior.residual.param2 = param2;
		                prior.residual_auto = false;
	                });

	rt.add_function("set_negbin_theta", [check](Isolate &iso, stats::PriorSpec &prior, double shape, double rate) {
		check(iso, stats::check_gamma_prior("set_negbin_theta", shape, rate));
		prior.negbin_theta.shape = shape;
		prior.negbin_theta.rate = rate;
	});

	rt.add_function("set_beta_phi", [check](Isolate &iso, stats::PriorSpec &prior, double shape, double rate) {
		check(iso, stats::check_gamma_prior("set_beta_phi", shape, rate));
		prior.beta_phi.shape = shape;
		prior.beta_phi.rate = rate;
	});

	rt.add_function("set_lkj", [check](Isolate &iso, stats::PriorSpec &prior, double eta) {
		check(iso, stats::check_lkj_prior("set_lkj", eta));
		prior.lkj_eta = eta;
		prior.lkj_auto = false;
	});

	// Prior of the degrees of freedom ν of the Student t: set_student_nu(prior,
	// "gamma", shape, rate) (the default is Gamma(2, 0.1)) or
	// set_student_nu(prior, "uniform", lower, upper), within [2, 1000].
	rt.add_function("set_student_nu", [check](Isolate &iso, stats::PriorSpec &prior, const String &type, double a,
	                                          double b) {
		if (type == "gamma")
		{
			check(iso, stats::check_gamma_prior("set_student_nu", a, b));
			prior.student_nu = stats::GammaPrior{a, b};
		}
		else if (type == "uniform")
		{
			check(iso, stats::check_uniform_nu_prior("set_student_nu", a, b));
			prior.student_nu = stats::UniformPrior{a, b};
		}
		else
		{
			iso.raise(String::format("set_student_nu: unknown prior type \"%s\". Expected \"gamma\" or \"uniform\"",
			                         type.data()), 0);
		}
	});
}

// The full model_get_field surface (old data_table.cpp:1080) as typed field
// getters — `model.loglik` etc. work exactly as on the old engine.
void register_model_fields(Runtime &rt)
{
	using stats::Model;

	rt.add_field<Model>("formula", [](const Model &m) { return m.formula; });
	rt.add_field<Model>("family", [](const Model &m) { return m.family; });
	rt.add_field<Model>("link", [](const Model &m) { return m.link; });
	rt.add_field<Model>("nobs", [](const Model &m) { return m.nobs; });
	rt.add_field<Model>("aic", [](const Model &m) { return m.aic; });
	rt.add_field<Model>("bic", [](const Model &m) { return m.bic; });
	rt.add_field<Model>("loglik", [](const Model &m) { return m.loglik; });
	rt.add_field<Model>("deviance", [](const Model &m) { return m.deviance; });
	rt.add_field<Model>("residual_deviance", [](const Model &m) { return m.residual_deviance; });
	rt.add_field<Model>("null_deviance", [](const Model &m) { return m.null_deviance; });
	rt.add_field<Model>("df_null", [](const Model &m) { return m.df_null; });
	rt.add_field<Model>("r2", [](const Model &m) { return m.r2; });
	rt.add_field<Model>("adj_r2", [](const Model &m) { return m.adj_r2; });
	rt.add_field<Model>("r2_marginal", [](const Model &m) { return m.r2_marginal; });
	rt.add_field<Model>("r2_conditional", [](const Model &m) { return m.r2_conditional; });
	rt.add_field<Model>("rse", [](const Model &m) { return m.rse; });
	rt.add_field<Model>("df", [](const Model &m) { return m.df_residual; });
	rt.add_field<Model>("theta", [](const Model &m) { return m.theta; });
	rt.add_field<Model>("phi", [](const Model &m) { return m.phi; });
	rt.add_field<Model>("sigma", [](const Model &m) { return m.sigma; });
	rt.add_field<Model>("nu", [](const Model &m) { return m.nu; });
	rt.add_field<Model>("converged", [](const Model &m) { return m.converged; });
	rt.add_field<Model>("niter", [](const Model &m) { return intptr_t(m.niter); });
	rt.add_field<Model>("optimizer", [](const Model &m) { return m.optimizer; });
	rt.add_field<Model>("well_identified", [](const Model &m) { return m.well_identified; });
	rt.add_field<Model>("warning", [](const Model &m) { return m.fit_warning; });
	rt.add_field<Model>("prior_warning", [](const Model &m) { return m.prior_warning; });
	rt.add_field<Model>("fitted", [](const Model &m) { return to_numarray(m.fitted); });
	rt.add_field<Model>("residuals", [](const Model &m) { return to_numarray(m.residuals); });
	rt.add_field<Model>("estimation",
	                    [](const Model &m) { return String(stats::estimation_name(m.estimation)); });
	rt.add_field<Model>("fit_method", [](const Model &m) {
		// GAMs: the smoothing criterion, "REML", "GCV" or "UBRE" (audit A4-F8).
		return String(m.fit_method_name());
	});
	// AR(1) residuals (Gaussian GAMs): rho (0 without AR), the number of
	// series, the normalized residuals (mgcv's std.rsd), and the smoothing
	// criterion at the optimum (mgcv's gcv.ubre).
	rt.add_field<Model>("rho", [](const Model &m) { return m.has_ar() ? m.ar.rho : 0.0; });
	rt.add_field<Model>("ar_series", [](const Model &m) { return intptr_t(m.has_ar() ? m.ar_starts.size() : 0); });
	// Nodes of the quadrature of the likelihood (the "quadrature" option), or 1: the Laplace approximation.
	rt.add_field<Model>("quadrature", [](const Model &m) { return intptr_t(m.quadrature > 1 ? m.quadrature : 1); });
	rt.add_field<Model>("quadrature_error", [](const Model &m) { return m.quadrature_error; });
	rt.add_field<Model>("quadrature_shift", [](const Model &m) { return m.quadrature_shift; });
	rt.add_field<Model>("normalized_residuals", [](const Model &m) {
		return to_numarray(m.has_ar() ? m.ar_residuals : m.residuals);
	});
	rt.add_field<Model>("smoothing_score", [](const Model &m) { return m.smoothing_score; });
	rt.add_field<Model>("log_marginal", [](const Model &m) { return m.log_marginal; });
	rt.add_field<Model>("log_marginal_se", [](const Model &m) { return m.log_marginal_se; });
	rt.add_field<Model>("waic", [](const Model &m) { return m.waic; });
	rt.add_field<Model>("p_waic", [](const Model &m) { return m.p_waic; });
	rt.add_field<Model>("lppd", [](const Model &m) { return m.lppd; });
	rt.add_field<Model>("se_waic", [](const Model &m) { return m.se_waic; });
	rt.add_field<Model>("loo_ic", [](const Model &m) { return m.loo_ic; });
	rt.add_field<Model>("p_loo", [](const Model &m) { return m.p_loo; });
	rt.add_field<Model>("se_loo", [](const Model &m) { return m.se_loo; });
	rt.add_field<Model>("mcse_loo", [](const Model &m) { return m.mcse_loo; });
	rt.add_field<Model>("pareto_k", [](const Model &m) { return to_numarray(m.pareto_k); });
	rt.add_field<Model>("pareto_k_threshold", [](const Model &m) { return m.pareto_k_threshold; });
	rt.add_field<Model>("loo_flagged", [](const Model &m) { return to_numarray(m.loo_flagged); });
	rt.add_field<Model>("p_waic_i", [](const Model &m) { return to_numarray(m.p_waic_i); });
	rt.add_field<Model>("posterior_mean",
	                    [](const Model &m) { return to_numarray(m.posterior_mean); });
	rt.add_field<Model>("posterior_mode",
	                    [](const Model &m) { return to_numarray(m.posterior_mode); });
	rt.add_field<Model>("posterior_median",
	                    [](const Model &m) { return to_numarray(m.posterior_median); });
	rt.add_field<Model>("posterior_sd", [](const Model &m) { return to_numarray(m.posterior_sd); });
	rt.add_field<Model>("ci_lower", [](const Model &m) { return to_numarray(m.ci_lower); });
	rt.add_field<Model>("ci_upper", [](const Model &m) { return to_numarray(m.ci_upper); });
	rt.add_field<Model>("pd", [](const Model &m) { return to_numarray(m.pd); });
	rt.add_field<Model>("se", [](const Model &m) { return to_numarray(m.se); });
	rt.add_field<Model>("stat", [](const Model &m) { return to_numarray(m.stat); });
	rt.add_field<Model>("p", [](const Model &m) { return to_numarray(m.p); });
	// The df of the reference distribution of each coefficient's test (see
	// Model::coef_df): Satterthwaite's for Gaussian mixed models, n - p for
	// linear models, n - edf for Gaussian GAMs, inf for z tests; NaN where it
	// could not be computed. Empty for Bayesian fits.
	rt.add_field<Model>("coef_df", [](const Model &m) { return to_numarray(m.coef_df); });
	rt.add_field<Model>("coef_names", [](const Model &m) { return to_string_list(m.coef_names); });
	rt.add_field<Model>("hyper_names",
	                    [](const Model &m) { return to_string_list(m.hyper_names); });
	rt.add_field<Model>("hyper_posterior_mean",
	                    [](const Model &m) { return to_numarray(m.hyper_posterior_mean); });
	rt.add_field<Model>("hyper_posterior_sd",
	                    [](const Model &m) { return to_numarray(m.hyper_posterior_sd); });
	rt.add_field<Model>("hyper_ci_lower",
	                    [](const Model &m) { return to_numarray(m.hyper_ci_lower); });
	rt.add_field<Model>("hyper_ci_upper",
	                    [](const Model &m) { return to_numarray(m.hyper_ci_upper); });
	// Integration over the hyperparameters (Bayesian fits): number of points,
	// effective sample size of their weights (NaN for the deterministic rules).
	rt.add_field<Model>("integration_points", [](const Model &m) { return m.integration_points; });
	rt.add_field<Model>("integration_ess", [](const Model &m) { return m.integration_ess; });

	// Random-effects summary: flat "sd(term|group)" layout parallel to hyper_*,
	// plus a final "sd(residual)" for Gaussian mixed models (old dispatcher parity).
	rt.add_field<Model>("ranef_names", [](const Model &m) {
		List items;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				std::string name = "sd(" +
				                   std::string(re.term_names[t].data(),
				                               static_cast<size_t>(re.term_names[t].size())) +
				                   "|" +
				                   std::string(re.group_name.data(),
				                               static_cast<size_t>(re.group_name.size())) +
				                   ")";
				items.append(Variant::make(String(name.data(), (intptr_t) name.size())));
			}
		}
		if (m.is_gaussian() && m.has_random_effects())
			items.append(Variant::make(String("sd(residual)")));
		return items;
	});
	rt.add_field<Model>("ranef_sd", [](const Model &m) {
		Array<double> sds;
		for (intptr_t g = 0; g < m.random_effects.size(); g++)
		{
			auto &re = m.random_effects[g];
			for (intptr_t t = 0; t < re.term_names.size(); t++)
			{
				double var = (t < re.variance.size()) ? re.variance[t] : 0.0;
				sds.append(std::sqrt(std::max(var, 0.0)));
			}
		}
		if (m.is_gaussian() && m.has_random_effects())
			sds.append(m.rse);
		return to_numarray(sds);
	});

	// Smooth terms (GAM): parallel arrays, one entry per s() term.
	rt.add_field<Model>("smooth_names", [](const Model &m) {
		// The labels of the summary (stats::smooth_term_label): s(x),
		// s(x):g[a] (by-factor), s(x):g[b-a] (difference), s(g, bs=re),
		// s(g):x (random slope), s(x, g, bs=fs), te(x,z).
		List items;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			items.append(Variant::make(stats::smooth_term_label(m.smooth_terms[i])));
		return items;
	});
	rt.add_field<Model>("smooth_edf", [](const Model &m) {
		Array<double> edfs;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			edfs.append(m.smooth_terms[i].edf);
		return to_numarray(edfs);
	});
	rt.add_field<Model>("smooth_F", [](const Model &m) {
		Array<double> Fs;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			Fs.append(m.smooth_terms[i].F_stat);
		return to_numarray(Fs);
	});
	// Ref.df of the test of each smooth term (the summary's column).
	rt.add_field<Model>("smooth_ref_df", [](const Model &m) {
		Array<double> Fs;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			Fs.append(m.smooth_terms[i].ref_df);
		return to_numarray(Fs);
	});
	rt.add_field<Model>("smooth_p", [](const Model &m) {
		Array<double> ps;
		for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
			ps.append(m.smooth_terms[i].p_value);
		return to_numarray(ps);
	});
	rt.add_field<Model>("smooth_log_lambda", [](const Model &m) {
		Array<double> lls;
		for (intptr_t i = 0; i < m.smooth_log_lambda.size(); i++)
			lls.append(m.smooth_log_lambda[i]);
		return to_numarray(lls);
	});
	rt.add_field<Model>("n_smooth", [](const Model &m) { return m.smooth_terms.size(); });
}

} // namespace

// export_r(models, data, dir [, options]) -> String (the folder written).
// `models` is a Model or a List of Models; a model that cannot be exported is
// left out with a note on the output (a single Model raises instead).
// Options: "comparison" (Boolean, default true), "reference_levels" (the same
// table passed to fit(); needed only for categorical variables that appear
// solely as random slopes), "analysis" (String, shown in the script header).
// r_export_blocker(model) -> String: empty if the model can be exported,
// otherwise the reason it cannot.
stats::ExportROptions parse_export_options(Isolate &iso, const Table &options)
{
	stats::ExportROptions opts;
	List keys = options.keys();
	for (intptr_t i = 1; i <= keys.size(); ++i) // List::get is 1-based
	{
		Variant k = keys.get(i);
		String key = k.is<String>() ? k.to<String>() : String();
		if (key == "comparison")
			opts.include_comparison = options.get(k).to<bool>();
		else if (key == "reference_levels")
			opts.reference_levels = parse_reference_levels(iso, options.get(k), "export_r() options");
		else if (key == "analysis")
			opts.analysis_path = options.get(k).to<String>();
		else
			iso.raise(String::format("[Value error] export_r() options: unknown key \"%s\". "
			                         "Supported keys: \"comparison\", \"reference_levels\", "
			                         "\"analysis\".",
			                         key.data()),
			          0);
	}
	return opts;
}

String export_models(Isolate &iso, const List &models, DataTable &data, const String &dir,
                     const stats::ExportROptions &opts)
{
	std::vector<Handle<stats::Model>> handles;
	std::vector<stats::ExportRModel> items;
	for (intptr_t i = 1; i <= models.size(); ++i) // List::get is 1-based
	{
		Variant v = models.get(i);
		if (!v.is<Handle<stats::Model>>())
			iso.raise(String::format("[Type error] export_r(): element %ld of the list is not a Model", (long) i), 0);
		handles.push_back(v.to<Handle<stats::Model>>());
	}
	for (auto &h : handles)
		items.push_back({h.get(), h->label});
	try
	{
		auto res = stats::export_to_r(items, data, dir, opts);
		for (auto &s : res.skipped)
		{
			String msg = String::format("Not exported to R: %s: %s\n", s.label.data(), s.reason.data());
			iso.write_output(msg);
		}
		return res.directory;
	}
	catch (std::exception &e)
	{
		raise_from(iso, e);
	}
}

void register_export(Runtime &rt)
{
	auto run = [](Isolate &iso, const stats::Model &m, DataTable &data, const String &dir,
	              const stats::ExportROptions &opts) -> String {
		try
		{
			return stats::export_to_r(m, data, dir, opts).directory;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	};

	rt.add_function("export_r", [run](Isolate &iso, const stats::Model &m, DataTable &data,
	                                  const String &dir) -> String {
		return run(iso, m, data, dir, {});
	});
	rt.add_function("export_r", [run](Isolate &iso, const stats::Model &m, DataTable &data,
	                                  const String &dir, const Table &options) -> String {
		return run(iso, m, data, dir, parse_export_options(iso, options));
	});
	rt.add_function("export_r", [](Isolate &iso, const List &models, DataTable &data,
	                               const String &dir) -> String {
		return export_models(iso, models, data, dir, {});
	});
	rt.add_function("export_r", [](Isolate &iso, const List &models, DataTable &data,
	                               const String &dir, const Table &options) -> String {
		return export_models(iso, models, data, dir, parse_export_options(iso, options));
	});

	rt.add_function("r_export_blocker",
	                [](const stats::Model &m) -> String { return stats::r_export_blocker(m); });
}

// predict(model [, newdata [, options]]) -> Dataset: the app's predict()
// natives (phon/application/data_table.cpp). The result echoes newdata's
// columns (unless options.bare) and appends "Fit", "SE fit", "CI lower",
// "CI upper". Headless there is no project to register the result in.
stats::PredictOptions parse_predict_options(Isolate &iso, const Table &tab)
{
	stats::PredictOptions opts;
	List keys = tab.keys();
	for (intptr_t i = 1; i <= keys.size(); ++i) // List::get is 1-based
	{
		Variant k = keys.get(i);
		String key = k.is<String>() ? k.to<String>() : String();
		Variant v = tab.get(k);
		if (key == "type")
			opts.type = v.to<String>();
		else if (key == "scale")
			opts.scale = v.to<String>();
		else if (key == "bare")
			opts.bare = v.to<bool>();
		else if (key == "ci_level")
			opts.ci_level = v.to<double>();
		else if (key == "re_form")
			opts.re_form = v.to<String>();
		else if (key == "re_smooths")
			opts.re_smooths = v.to<String>();
		else
			iso.raise(String::format("[Value error] predict() options: unknown key \"%s\". "
			                         "Supported keys: \"type\", \"scale\", \"bare\", "
			                         "\"ci_level\", \"re_form\", \"re_smooths\".",
			                         key.data()),
			          0);
	}
	return opts;
}

// The fit's warning, printed above a table of a fit whose standard errors
// may not be meaningful (audit A7-F10).
static void print_fit_warning(Isolate &iso, const stats::Model &model)
{
	String w = stats::posthoc_fit_warning(model);
	if (w.empty()) return;
	w.append("\n");
	iso.write_output(std::string_view(w.data(), (size_t) w.size()));
}

Handle<Dataset> prediction_dataset(Isolate &iso, const stats::Model &model, const stats::PredictResult &result,
                                   const DataTable *echo)
{
	if (!result.ok)
		iso.raise(String::format("predict(): %s", result.error.data()), 0);
	print_fit_warning(iso, model);
	if (!result.note.empty())
	{
		String note = result.note;
		note.append("\n");
		iso.write_output(std::string_view(note.data(), (size_t) note.size()));
	}
	auto ds = echo ? Handle<Dataset>::make(*echo) : Handle<Dataset>::make();
	if (!echo)
		ds->set_row_count(result.fit.size());
	intptr_t n = result.fit.size();
	ds->add_numeric_column(String("Fit"), result.fit.data(), n);
	ds->add_numeric_column(String("SE fit"), result.se_fit.data(), n);
	ds->add_numeric_column(String("CI lower"), result.ci_lower.data(), n);
	ds->add_numeric_column(String("CI upper"), result.ci_upper.data(), n);
	return ds;
}

void register_predict(Runtime &rt)
{
	rt.add_function("predict", [](Isolate &iso, const stats::Model &model) -> Handle<Dataset> {
		stats::PredictOptions opts;
		return prediction_dataset(iso, model, stats::predict_at_training(model, opts), nullptr);
	});
	rt.add_function("predict",
	                [](Isolate &iso, const stats::Model &model, DataTable &newdata) -> Handle<Dataset> {
		                stats::PredictOptions opts;
		                return prediction_dataset(iso, model, stats::predict_at(model, newdata, opts), &newdata);
	                });
	rt.add_function("predict",
	                [](Isolate &iso, const stats::Model &model, DataTable &newdata,
	                   const Table &options) -> Handle<Dataset> {
		                auto opts = parse_predict_options(iso, options);
		                auto result = stats::predict_at(model, newdata, opts);
		                return prediction_dataset(iso, model, result, opts.bare ? nullptr : &newdata);
	                });
}

// emmeans(model, factor) and emtrends(model, factor, variable) -> Dataset.
// The application's natives print their table; headless, where they serve the
// validation suites, they return it instead, one row per level of the factor:
// "Level", then on the link scale "Estimate", "SE", "Lower", "Upper" (95%),
// then "Response" (the estimate on the response scale; equal to Estimate for
// trends and identity links) and "df" (infinite for z-based intervals). The
// "_by" variants (emmeans_by, emtrends_by: the Post-hoc tab's "within")
// start with a column "By", the level of the conditioning factor.
static void add_emm_rows(Dataset &ds, const stats::EMMResult &emm)
{
	intptr_t k = emm.levels.size();
	ds.add_text_column(String("Level"), emm.levels);
	ds.add_numeric_column(String("Estimate"), emm.emmean_link.data(), k);
	ds.add_numeric_column(String("SE"), emm.se_link.data(), k);
	ds.add_numeric_column(String("Lower"), emm.lower_link.data(), k);
	ds.add_numeric_column(String("Upper"), emm.upper_link.data(), k);
	ds.add_numeric_column(String("Response"), emm.emmean.data(), k);
	Array<double> df(k, emm.df);
	for (intptr_t i = 0; i < k && i < emm.dfs.size(); i++) df[i] = emm.dfs[i];
	ds.add_numeric_column(String("df"), df.data(), k);
}

Handle<Dataset> emm_dataset(const stats::EMMResult &emm)
{
	auto ds = Handle<Dataset>::make();
	ds->set_row_count(emm.levels.size());
	add_emm_rows(*ds, emm);
	return ds;
}

// pairwise(model, factor, adjustment) and pairwise_trends(model, factor,
// variable, adjustment) -> Dataset: the pairwise contrasts of the EMMs (or
// of the trends), one row per pair: "Contrast", "Estimate", "SE", "df"
// (infinite for z tests), "Stat" and "p" (adjusted by `adjustment`). For a
// Bayesian fit the column "p" is "pd", the probability of direction, which
// is not a p-value and is never adjusted (audit A7-F2), followed by "Lower"
// and "Upper", the credible interval of the contrast (audit A7-F9).
Handle<Dataset> contrast_dataset(const stats::ContrastResult &con)
{
	auto ds = Handle<Dataset>::make();
	intptr_t k = con.label.size();
	ds->set_row_count(k);
	ds->add_text_column(String("Contrast"), con.label);
	ds->add_numeric_column(String("Estimate"), con.estimate.data(), k);
	ds->add_numeric_column(String("SE"), con.se.data(), k);
	Array<double> df(k, con.df);
	for (intptr_t i = 0; i < k && i < con.dfs.size(); i++) df[i] = con.dfs[i];
	ds->add_numeric_column(String("df"), df.data(), k);
	ds->add_numeric_column(String("Stat"), con.stat.data(), k);
	ds->add_numeric_column(String(con.is_bayesian ? "pd" : "p"), con.p_value.data(), k);
	// Bayesian fits: the credible interval of each contrast, from the
	// posterior of the coefficient table (audit A7-F9).
	if (con.is_bayesian && con.lower.size() == k && con.upper.size() == k)
	{
		ds->add_numeric_column(String("Lower"), con.lower.data(), k);
		ds->add_numeric_column(String("Upper"), con.upper.data(), k);
	}
	return ds;
}

// The means (or trends) of emmeans_by()/emtrends_by(), stacked by level of the
// conditioning factor.
static Handle<Dataset> by_emm_dataset(const stats::ByEMMResult &by)
{
	Array<String> by_col, level;
	std::vector<double> cols[6];
	for (intptr_t b = 0; b < by.emms.size(); b++)
	{
		auto &e = by.emms[b];
		for (intptr_t i = 0; i < e.levels.size(); i++)
		{
			by_col.append(by.by_levels[b]);
			level.append(e.levels[i]);
			cols[0].push_back(e.emmean_link[i]);
			cols[1].push_back(e.se_link[i]);
			cols[2].push_back(e.lower_link[i]);
			cols[3].push_back(e.upper_link[i]);
			cols[4].push_back(e.emmean[i]);
			cols[5].push_back(i < e.dfs.size() ? e.dfs[i] : e.df);
		}
	}
	auto ds = Handle<Dataset>::make();
	intptr_t n = level.size();
	ds->set_row_count(n);
	ds->add_text_column(String("By"), by_col);
	ds->add_text_column(String("Level"), level);
	const char *names[6] = {"Estimate", "SE", "Lower", "Upper", "Response", "df"};
	for (int c = 0; c < 6; c++) ds->add_numeric_column(String(names[c]), cols[c].data(), n);
	return ds;
}

// The contrasts of emmeans_by()/emtrends_by(), stacked by level of the
// conditioning factor (the adjustment is applied within each level).
static Handle<Dataset> by_contrast_dataset(const stats::ByEMMResult &by)
{
	Array<String> by_col, label;
	std::vector<double> cols[5];
	bool bayes = false;
	for (intptr_t b = 0; b < by.contrasts.size(); b++)
	{
		auto &c = by.contrasts[b];
		bayes = bayes || c.is_bayesian;
		for (intptr_t i = 0; i < c.label.size(); i++)
		{
			by_col.append(by.by_levels[b]);
			label.append(c.label[i]);
			cols[0].push_back(c.estimate[i]);
			cols[1].push_back(c.se[i]);
			cols[2].push_back(i < c.dfs.size() ? c.dfs[i] : c.df);
			cols[3].push_back(c.stat[i]);
			cols[4].push_back(c.p_value[i]);
		}
	}
	auto ds = Handle<Dataset>::make();
	intptr_t n = label.size();
	ds->set_row_count(n);
	ds->add_text_column(String("By"), by_col);
	ds->add_text_column(String("Contrast"), label);
	const char *names[5] = {"Estimate", "SE", "df", "Stat", bayes ? "pd" : "p"};
	for (int c = 0; c < 5; c++) ds->add_numeric_column(String(names[c]), cols[c].data(), n);
	return ds;
}

void register_emmeans(Runtime &rt)
{
	rt.add_function("emmeans", [](Isolate &iso, const stats::Model &model, const String &factor) -> Handle<Dataset> {
		try
		{
			auto ds = emm_dataset(stats::emmeans(model, factor));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
	rt.add_function("emtrends", [](Isolate &iso, const stats::Model &model, const String &factor,
	                               const String &var) -> Handle<Dataset> {
		try
		{
			auto ds = emm_dataset(stats::emtrends(model, factor, var));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
	rt.add_function("pairwise", [](Isolate &iso, const stats::Model &model, const String &factor,
	                               const String &adjustment) -> Handle<Dataset> {
		try
		{
			auto ds = contrast_dataset(stats::pairwise_contrasts(stats::emmeans(model, factor), model, adjustment));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
	rt.add_function("pairwise_trends", [](Isolate &iso, const stats::Model &model, const String &factor,
	                                      const String &var, const String &adjustment) -> Handle<Dataset> {
		try
		{
			auto ds = contrast_dataset(stats::pairwise_contrasts(stats::emtrends(model, factor, var), model, adjustment));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});

	// The Post-hoc tab's "within" factor: emmeans_by(model, factor, by,
	// adjustment) and pairwise_by(...) give the means and the contrasts;
	// emtrends_by(model, factor, var, by, adjustment) and
	// pairwise_trends_by(...) the slopes of var and their contrasts.
	rt.add_function("emmeans_by", [](Isolate &iso, const stats::Model &model, const String &factor,
	                                 const String &by, const String &adjustment) -> Handle<Dataset> {
		try
		{
			auto ds = by_emm_dataset(stats::emmeans_by(model, factor, by, adjustment));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
	rt.add_function("pairwise_by", [](Isolate &iso, const stats::Model &model, const String &factor,
	                                  const String &by, const String &adjustment) -> Handle<Dataset> {
		try
		{
			auto ds = by_contrast_dataset(stats::emmeans_by(model, factor, by, adjustment));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
	rt.add_function("emtrends_by", [](Isolate &iso, const stats::Model &model, const String &factor,
	                                  const String &var, const String &by, const String &adjustment) -> Handle<Dataset> {
		try
		{
			auto ds = by_emm_dataset(stats::emtrends_by(model, factor, var, by, adjustment));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
	rt.add_function("pairwise_trends_by", [](Isolate &iso, const stats::Model &model, const String &factor,
	                                         const String &var, const String &by,
	                                         const String &adjustment) -> Handle<Dataset> {
		try
		{
			auto ds = by_contrast_dataset(stats::emtrends_by(model, factor, var, by, adjustment));
			print_fit_warning(iso, model);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});

	// emmeans_text(model, factor [, adjustment]) and emtrends_text(model,
	// factor, var [, adjustment]) -> String: the text the application's
	// emmeans() and emtrends() print (posthoc_text.cpp), for the suites.
	auto text = [](const stats::Model &model, const stats::EMMResult &emm, const String *adjustment) {
		String out = stats::format_emm_text(model, emm);
		if (adjustment) out.append(stats::format_contrast_text(model, emm, stats::pairwise_contrasts(emm, model, *adjustment)));
		return out;
	};
	rt.add_function("emmeans_text", [text](Isolate &iso, const stats::Model &model, const String &factor) -> String {
		try { return text(model, stats::emmeans(model, factor), nullptr); }
		catch (std::exception &e) { raise_from(iso, e); }
	});
	rt.add_function("emmeans_text", [text](Isolate &iso, const stats::Model &model, const String &factor,
	                                       const String &adjustment) -> String {
		try { return text(model, stats::emmeans(model, factor), &adjustment); }
		catch (std::exception &e) { raise_from(iso, e); }
	});
	rt.add_function("emtrends_text", [text](Isolate &iso, const stats::Model &model, const String &factor,
	                                        const String &var) -> String {
		try { return text(model, stats::emtrends(model, factor, var), nullptr); }
		catch (std::exception &e) { raise_from(iso, e); }
	});
	rt.add_function("emtrends_text", [text](Isolate &iso, const stats::Model &model, const String &factor,
	                                        const String &var, const String &adjustment) -> String {
		try { return text(model, stats::emtrends(model, factor, var), &adjustment); }
		catch (std::exception &e) { raise_from(iso, e); }
	});

	// joint_tests(model) -> Dataset: the joint tests of the terms of the
	// fixed part (stats::joint_tests), one row per term: "Term", "df1",
	// "df2" (infinite for a Wald chi-square test), "F" and "p".
	// joint_tests_text(model) -> String: the text that the application's
	// joint_tests() prints.
	rt.add_function("joint_tests", [](Isolate &iso, const stats::Model &model) -> Handle<Dataset> {
		try
		{
			auto tests = stats::joint_tests(model);
			auto ds = Handle<Dataset>::make();
			intptr_t k = tests.term.size();
			ds->set_row_count(k);
			ds->add_text_column(String("Term"), tests.term);
			ds->add_numeric_column(String("df1"), tests.df1.data(), k);
			ds->add_numeric_column(String("df2"), tests.df2.data(), k);
			ds->add_numeric_column(String("F"), tests.stat.data(), k);
			ds->add_numeric_column(String("p"), tests.p_value.data(), k);
			return ds;
		}
		catch (std::exception &e) { raise_from(iso, e); }
	});
	rt.add_function("joint_tests_text", [](Isolate &iso, const stats::Model &model) -> String {
		try { return stats::format_joint_tests_text(model, stats::joint_tests(model)); }
		catch (std::exception &e) { raise_from(iso, e); }
	});

	// vif(model) -> Dataset: the variance inflation factors of the terms
	// (stats::collinearity), one row per term: "Term", "df", "GVIF", "VIF",
	// "SE factor", "VIF as coded" (nan for a term that is not in the formula)
	// and "Source".
	// vif_text(model) -> String: the text that the application's vif() prints.
	rt.add_function("vif", [](Isolate &iso, const stats::Model &model) -> Handle<Dataset> {
		try
		{
			auto r = stats::collinearity(model);
			auto ds = Handle<Dataset>::make();
			intptr_t k = r.term.size();
			ds->set_row_count(k);
			ds->add_text_column(String("Term"), r.term);
			ds->add_numeric_column(String("df"), r.df.data(), k);
			ds->add_numeric_column(String("GVIF"), r.gvif.data(), k);
			ds->add_numeric_column(String("VIF"), r.vif.data(), k);
			ds->add_numeric_column(String("SE factor"), r.se_factor.data(), k);
			ds->add_numeric_column(String("VIF as coded"), r.vif_coded.data(), k);
			ds->add_text_column(String("Source"), r.source);
			return ds;
		}
		catch (std::exception &e) { raise_from(iso, e); }
	});
	rt.add_function("vif_text", [](Isolate &iso, const stats::Model &model) -> String {
		try { return stats::format_collinearity_text(model, stats::collinearity(model)); }
		catch (std::exception &e) { raise_from(iso, e); }
	});
}

// evaluate(model) -> Table: the Laplace NLL and its components at the
// fitted point (the application's evaluate() without overrides), for the
// validation suites: { loglik, laplace_nll, cond_nll, prior_nll,
// log_det_Huu, const_term, reml_term, laplace_method }.
// evaluate(model, overrides) -> Table: the same at another point, as the
// application's evaluate(model, table): keys "beta" (List), "Sigma" (List
// of q × q arrays, one per grouping factor), "sigma", "nu", "theta_nb",
// "phi" (numbers) and "refit_u" (the conditional modes solved again at that
// point). Used by test_student_mixed_se.phon to differentiate the Laplace
// log-likelihood independently of the fit (audit A7-F8).
void register_evaluate(Runtime &rt)
{
	auto key = [](const char *k) { return Variant::make(String(k)); };
	auto run = [key](Isolate &iso, const stats::Model &model, const stats::EvaluationOverrides &ov) -> Table {
		stats::EvaluationResult result;
		try
		{
			result = stats::evaluate_at(model, ov);
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		if (!result.ok) iso.raise(String::format("evaluate(): %s", result.error.data()), 0);
		Table out;
		// A model fitted by quadrature of the likelihood: the value of its rule.
		out.set(key("loglik"), Variant::make(std::isfinite(result.quadrature_nll) ? -result.quadrature_nll : -result.laplace_nll));
		out.set(key("laplace_nll"), Variant::make(result.laplace_nll));
		out.set(key("cond_nll"), Variant::make(result.cond_nll));
		out.set(key("prior_nll"), Variant::make(result.prior_nll));
		out.set(key("log_det_Huu"), Variant::make(result.log_det_Huu));
		out.set(key("const_term"), Variant::make(result.const_term));
		out.set(key("reml_term"), Variant::make(result.reml_term));
		out.set(key("laplace_method"), Variant::make(result.laplace_method));
		return out;
	};
	rt.add_function("evaluate", [run](Isolate &iso, const stats::Model &model) -> Table {
		stats::EvaluationOverrides ov;
		return run(iso, model, ov);
	});
	rt.add_function("evaluate", [run, key](Isolate &iso, const stats::Model &model, const Table &table) -> Table {
		Array<double> beta_arr;
		std::vector<Array<double>> sigma_vec;
		stats::EvaluationOverrides ov;
		try
		{
			if (auto v = table.get(key("beta")); !v.is_null())
			{
				auto lst = v.to<List>();
				beta_arr = Array<double>(lst.size(), 0.0);
				for (intptr_t k = 1; k <= lst.size(); k++) beta_arr[k - 1] = lst.get(k).to<double>();
				ov.beta = &beta_arr;
			}
			if (auto v = table.get(key("Sigma")); !v.is_null())
			{
				auto lst = v.to<List>();
				for (intptr_t k = 1; k <= lst.size(); k++)
				{
					NumArray flat = lst.get(k).to<NumArray>().contiguous();
					const double *src = flat.data() + flat.offset();
					Array<double> a = (flat.rank() == 2) ? Array<double>(flat.dim(0), flat.dim(1), 0.0)
					                                     : Array<double>(flat.size(), 0.0);
					for (intptr_t i = 0; i < flat.size(); i++) a[i] = src[i];
					sigma_vec.push_back(std::move(a));
				}
				ov.Sigma = &sigma_vec;
			}
			if (auto v = table.get(key("sigma")); !v.is_null()) { ov.has_sigma = true; ov.sigma_val = v.to<double>(); }
			if (auto v = table.get(key("nu")); !v.is_null()) { ov.has_nu = true; ov.nu_val = v.to<double>(); }
			if (auto v = table.get(key("theta_nb")); !v.is_null()) { ov.has_theta_nb = true; ov.theta_nb_val = v.to<double>(); }
			if (auto v = table.get(key("phi")); !v.is_null()) { ov.has_phi = true; ov.phi_val = v.to<double>(); }
			if (auto v = table.get(key("refit_u")); !v.is_null()) ov.refit_u = v.to<bool>();
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		return run(iso, model, ov);
	});
}

// compare_table(m1, m2) -> Dataset: the frequentist comparison that
// compare() prints, for the validation suites. One row per model, sorted by
// number of parameters: "Model" (1 or 2), "npar", "logLik", "AIC", "BIC",
// "deviance"; on the second row "Chisq", "df" and "p" of the likelihood
// ratio test (NaN on the first, and without a test), and "Status", why there
// is no test ("tested" for a test: see stats::lrt_status_text); "Note" and
// "Warning": the notes of the comparison (e.g. REML fits refitted by ML) and
// its warnings, joined ("none" without any). Models fitted to different rows, an error in
// compare(), give a table without a test, as the interface shows them.
//
// bayes_comparison(m1, m2) -> Table: the same for Bayesian models, model 1
// against model 2 in the order of the arguments: log_bf, se_log_bf (its Monte
// Carlo error), delta_waic, se_waic, delta_loo, se_loo (NaN where there is none), flat_1, flat_2 (number of
// coefficients with a flat prior), notes, warnings.
//
// comparison_text(m1, m2) -> String: the text compare() prints.
void register_compare_table(Runtime &rt)
{
	auto joined = [](const std::vector<String> &lines) {
		String out;
		for (auto &l : lines) { if (!out.empty()) out.append(String(" ")); out.append(l); }
		return out;
	};

	rt.add_function("compare_table", [joined](Isolate &iso, const stats::Model &m1, const stats::Model &m2) -> Handle<Dataset> {
		try
		{
			std::vector<const stats::Model *> models = { &m1, &m2 };
			auto result = stats::anova_compare(models);
			const intptr_t k = (intptr_t) result.rows.size();
			const double nan = std::numeric_limits<double>::quiet_NaN();
			Array<double> idx(k, 0.0), npar(k, 0.0), ll(k, 0.0), aic(k, 0.0), bic(k, 0.0), dev(k, 0.0);
			Array<double> chisq(k, nan), df(k, nan), p(k, nan), score(k, nan), score_df(k, nan);
			Array<String> note(k, result.notes.empty() ? String("none") : joined(result.notes)), status(k, String("tested"));
			Array<String> warning(k, result.warnings.empty() ? String("none") : joined(result.warnings));
			for (intptr_t i = 0; i < k; i++)
			{
				auto &r = result.rows[(size_t) i];
				idx[i] = r.original_index + 1;
				npar[i] = (double) r.npar;
				ll[i] = r.loglik;
				aic[i] = r.aic;
				bic[i] = r.bic;
				dev[i] = r.deviance;
				score[i] = r.ml_score;
				score_df[i] = r.ml_df;
			}
			for (auto &pr : result.pairs)
			{
				chisq[pr.index_b] = pr.chisq;
				df[pr.index_b] = pr.df_diff;
				p[pr.index_b] = pr.p_value;
				if (pr.status != stats::LrtStatus::Tested) status[pr.index_b] = String(stats::lrt_status_text(pr.status));
			}
			auto ds = Handle<Dataset>::make();
			ds->set_row_count(k);
			ds->add_numeric_column(String("Model"), idx.data(), k);
			ds->add_numeric_column(String("npar"), npar.data(), k);
			ds->add_numeric_column(String("logLik"), ll.data(), k);
			ds->add_numeric_column(String("AIC"), aic.data(), k);
			ds->add_numeric_column(String("BIC"), bic.data(), k);
			ds->add_numeric_column(String("deviance"), dev.data(), k);
			ds->add_numeric_column(String("Chisq"), chisq.data(), k);
			ds->add_numeric_column(String("df"), df.data(), k);
			ds->add_numeric_column(String("p"), p.data(), k);
			ds->add_numeric_column(String("MLscore"), score.data(), k);
			ds->add_numeric_column(String("MLdf"), score_df.data(), k);
			ds->add_text_column(String("Status"), status);
			ds->add_text_column(String("Note"), note);
			ds->add_text_column(String("Warning"), warning);
			return ds;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});

	rt.add_function("bayes_comparison", [joined](Isolate &iso, const stats::Model &m1, const stats::Model &m2) -> Table {
		try
		{
			std::vector<const stats::Model *> models = { &m1, &m2 };
			auto result = stats::bayesian_compare(models);
			auto &p = result.pairs.at(0);
			if (result.rows[p.index_a].original_index != 0 || result.rows[p.index_b].original_index != 1)
				throw error("bayesian_compare: the pair is not in the order of the arguments");
			Table out;
			auto put = [&](const char *key, double v) { out.set(Variant::make(String(key)), Variant::make(v)); };
			put("log_bf", p.log_bf);
			put("se_log_bf", p.se_log_bf);
			put("delta_waic", p.delta_waic);
			put("se_waic", p.se_diff);
			put("delta_loo", p.delta_loo);
			put("se_loo", p.se_loo_diff);
			put("flat_1", (double) m1.flat_directions());
			put("flat_2", (double) m2.flat_directions());
			out.set(Variant::make(String("notes")), Variant::make(joined(result.notes)));
			out.set(Variant::make(String("warnings")), Variant::make(joined(result.warnings)));
			return out;
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});

	rt.add_function("comparison_text", [](Isolate &iso, const stats::Model &m1, const stats::Model &m2) -> String {
		try
		{
			return stats::format_comparison_text(m1, m2);
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
	});
}

// scaled_residuals(model) -> Table, scaled_residuals(model, options) -> Table: the simulation-based scaled residuals
// and their tests (phon/analysis/scaled_residuals.hpp), as the Diagnostics tab and dharma() compute them, for the
// validation suites. Options: "nsim" (number of simulated data sets, 2 to 5000, default 1000), "seed" (0 to
// 4294967295, default 42), "random_effects" ("conditional", the default: kept at their estimates, or
// "unconditional": redrawn for every simulated data set), "simulations" (true: also return the simulated responses as an n x nsim array), "threads"
// (1 to 64; the result does not depend on it). Keys of the result:
//   residuals, fixed_predictions, fitted (the fitted values of the model): arrays of n values;
//   has_random_effects (true when the model has random effects: fixed_predictions leave them out);
//   random_effects_redrawn (true when they were redrawn in the simulations);
//   nsim, seed;
//   ks_statistic, ks_p, ks_direction (""): the uniformity test (Monte Carlo);
//   ks_statistic_classical, ks_p_classical: ks.test's statistic and its asymptotic p-value (comparison only);
//   dispersion_ratio, dispersion_p (for the Poisson family corrected for the estimated coefficients: the observed
//   variance times dispersion_correction, by the hat matrix of a GLM or the penalised hat matrix of a GAM without
//   random-effect smooths, or by the hat matrix of the joint fit of the fixed and random effects with conditional
//   simulation (dispersion_correction_method "leverage"), or (n - 1)/(n - p) when the random effects are redrawn
//   ("coefficients"); dispersion_corrected then true),
//   dispersion_ratio_raw, dispersion_p_raw (uncorrected, every family), coefficients (p: estimated coefficients not
//   redrawn, the effective degrees of freedom of the random effects included with conditional simulation:
//   random_effects_counted), obs_per_coefficient (n / p),
//   ks_reliable, outliers_reliable, dispersion_reliable (false when the test is not reliable with this many
//   coefficients: p / sqrt(n) above 3, or 2.5 (0/1 responses: 1.5) with random_effects_counted, for the first two, n / p below the dispersion threshold; the statistic and
//   p-value are returned unchanged, but no verdict should be drawn), guard_note (why, the sentence that replaces
//   the verdicts; "" when every test is reliable),
//   dispersion_informative (true for the Poisson family only),
//   dispersion_direction ("over" for a ratio above 1, "under" below, "" at 1 or when the test is not informative:
//   for the other families the scale is estimated from the same residuals);
//   fit_warning: the warning of a fit that is flagged (not converged, not well identified...), as above the post hoc
//   tables and the residual tests of the Diagnostics tab ("" for a healthy fit);
//   outliers, outliers_p, outliers_expected, outliers_direction ("more", "fewer" or ""): the outlier test (Monte
//   Carlo; expected = mean count over the simulated data sets); outliers_p_binomial: binom.test (comparison only);
//   ks_reference, outlier_reference: the statistics of the nsim simulated data sets;
//   simulations (with the option): n x nsim array, row i the simulations of observation i.
void register_scaled_residuals(Runtime &rt)
{
	auto key = [](const char *k) { return Variant::make(String(k)); };
	auto run = [key](Isolate &iso, const stats::Model &model, const stats::ScaledResidualOptions &opt) -> Table {
		stats::ScaledResidualResult r;
		try
		{
			r = stats::compute_scaled_residuals(model, opt);
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		const intptr_t n = r.residuals.size();
		Table out;
		out.set(key("residuals"), Variant::make(to_numarray(r.residuals)));
		out.set(key("fixed_predictions"), Variant::make(to_numarray(r.fixed_predictions)));
		out.set(key("fitted"), Variant::make(to_numarray(model.fitted)));
		out.set(key("has_random_effects"), Variant::make(r.has_random_effects));
		out.set(key("random_effects_redrawn"), Variant::make(r.random_effects_redrawn));
		out.set(key("random_effects_counted"), Variant::make(r.random_effects_counted));
		out.set(key("nsim"), Variant::make(int64_t(r.nsim)));
		out.set(key("seed"), Variant::make(int64_t(r.seed)));
		out.set(key("ks_statistic"), Variant::make(r.ks_statistic));
		out.set(key("ks_p"), Variant::make(r.ks_pvalue));
		out.set(key("ks_direction"), Variant::make(String()));
		out.set(key("ks_statistic_classical"), Variant::make(r.ks_statistic_classical));
		out.set(key("ks_p_classical"), Variant::make(r.ks_pvalue_classical));
		out.set(key("dispersion_ratio"), Variant::make(r.dispersion_ratio));
		out.set(key("dispersion_p"), Variant::make(r.dispersion_pvalue));
		out.set(key("dispersion_informative"), Variant::make(r.dispersion_informative));
		out.set(key("dispersion_corrected"), Variant::make(r.dispersion_corrected));
		out.set(key("dispersion_correction"), Variant::make(r.dispersion_correction));
		out.set(key("dispersion_correction_method"), Variant::make(String(r.dispersion_correction_method.c_str())));
		out.set(key("guard_note"), Variant::make(String(r.guard_note.c_str())));
		out.set(key("dispersion_ratio_raw"), Variant::make(r.dispersion_ratio_raw));
		out.set(key("dispersion_p_raw"), Variant::make(r.dispersion_pvalue_raw));
		out.set(key("coefficients"), Variant::make(r.coefficients));
		out.set(key("obs_per_coefficient"), Variant::make(r.obs_per_coefficient));
		out.set(key("ks_reliable"), Variant::make(r.ks_reliable));
		out.set(key("outliers_reliable"), Variant::make(r.outliers_reliable));
		out.set(key("dispersion_reliable"), Variant::make(r.dispersion_reliable));
		out.set(key("dispersion_direction"),
		        Variant::make(String(!r.dispersion_informative ? "" : r.dispersion_ratio > 1 ? "over"
		                                                    : r.dispersion_ratio < 1 ? "under" : "")));
		out.set(key("fit_warning"), Variant::make(stats::posthoc_fit_warning(model)));
		out.set(key("outliers"), Variant::make(int64_t(r.n_outliers)));
		out.set(key("outliers_p"), Variant::make(r.outlier_pvalue));
		out.set(key("outliers_expected"), Variant::make(r.outliers_expected));
		out.set(key("outliers_direction"),
		        Variant::make(String(r.outlier_direction > 0 ? "more" : r.outlier_direction < 0 ? "fewer" : "")));
		out.set(key("outliers_p_binomial"), Variant::make(r.outlier_pvalue_binomial));
		NumArray ks_ref = NumArray::make_1d((intptr_t) r.ks_reference.size());
		NumArray out_ref = NumArray::make_1d((intptr_t) r.outlier_reference.size());
		double *kd = ks_ref.detach(), *od = out_ref.detach();
		for (size_t s = 0; s < r.ks_reference.size(); s++) { kd[s] = r.ks_reference[s]; od[s] = r.outlier_reference[s]; }
		out.set(key("ks_reference"), Variant::make(std::move(ks_ref)));
		out.set(key("outlier_reference"), Variant::make(std::move(out_ref)));
		if (!r.simulations.empty())
		{
			NumArray sims = NumArray::make_2d(n, r.nsim);
			double *d = sims.detach();
			// NumArray is column-major: element (i, s) at s * n + i.
			for (intptr_t i = 0; i < n; i++)
				for (int s = 0; s < r.nsim; s++)
					d[(size_t) s * n + i] = r.simulations[(size_t) i * r.nsim + s];
			out.set(key("simulations"), Variant::make(std::move(sims)));
		}
		return out;
	};
	rt.add_function("scaled_residuals", [run](Isolate &iso, const stats::Model &model) -> Table {
		return run(iso, model, stats::ScaledResidualOptions());
	});
	rt.add_function("scaled_residuals", [run, key](Isolate &iso, const stats::Model &model, const Table &table) -> Table {
		stats::ScaledResidualOptions opt;
		List keys = table.keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			Variant k = keys.get(i);
			String name = k.is<String>() ? k.to<String>() : String();
			if (name != "nsim" && name != "seed" && name != "simulations" && name != "threads"
			    && name != "random_effects")
				iso.raise(String::format("[Value error] scaled_residuals() options: unknown key \"%s\". "
				                         "Supported keys: \"nsim\", \"seed\", \"random_effects\", \"simulations\", \"threads\".",
				                         name.data()),
				          0);
		}
		try
		{
			if (auto v = table.get(key("nsim")); !v.is_null())
			{
				double x = v.to<double>();
				if (!(x >= 2 && x <= 5000) || x != std::floor(x))
					throw std::runtime_error("scaled_residuals(): \"nsim\" must be an integer between 2 and 5000");
				opt.nsim = (int) x;
			}
			if (auto v = table.get(key("seed")); !v.is_null())
			{
				double x = v.to<double>();
				if (!(x >= 0 && x <= 4294967295.0) || x != std::floor(x))
					throw std::runtime_error("scaled_residuals(): \"seed\" must be an integer between 0 and 4294967295");
				opt.seed = (unsigned int) x;
			}
			if (auto v = table.get(key("random_effects")); !v.is_null())
			{
				const String s = v.is<String>() ? v.to<String>() : String();
				if (s != "conditional" && s != "unconditional")
					throw std::runtime_error("scaled_residuals(): \"random_effects\" must be \"conditional\" or \"unconditional\"");
				opt.redraw_random_effects = (s == "unconditional");
			}
			if (auto v = table.get(key("simulations")); !v.is_null()) opt.keep_simulations = v.to<bool>();
			if (auto v = table.get(key("threads")); !v.is_null())
			{
				double x = v.to<double>();
				if (!(x >= 1 && x <= 64) || x != std::floor(x))
					throw std::runtime_error("scaled_residuals(): \"threads\" must be an integer between 1 and 64");
				opt.threads = (int) x;
			}
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		return run(iso, model, opt);
	});
}

// posterior_predictive(model) -> Table, posterior_predictive(model, options) -> Table: the posterior predictive check of
// a Bayesian model (phon/analysis/posterior_predictive.hpp) as the Diagnostics tab shows it, for the validation suites.
// Options: "replicates" (1 to 10000, default 200), "seed" (default 42), "simulations" (true: also return the replicated
// responses and their statistics). Keys of the result:
//   kind: "density", "bars" or "rootogram"; replicates, seed; x_label;
//   bars and rootogram: x, obs, lower, median, upper (the observed proportion or square root of a count, and the 5 %,
//   50 % and 95 % quantiles of those of the replicates), bin_width, open_ended;
//   density: x, obs (the density of the observed response on x), rep (a matrix, one column per replicate shown);
//   simulations (with the option): matrix of n rows, one column per replicate, and "mean", "sd", "min", "max" (one value
//   per replicate) and "observed_mean", "observed_sd", "observed_min", "observed_max" (those of the response).
void register_posterior_predictive(Runtime &rt)
{
	auto key = [](const char *k) { return Variant::make(String(k)); };
	auto vec = [](const std::vector<double> &v) {
		NumArray a = NumArray::make_1d((intptr_t) v.size());
		std::copy(v.begin(), v.end(), a.detach());
		return Variant::make(std::move(a));
	};
	auto run = [key, vec](Isolate &iso, const stats::Model &model, const stats::PosteriorPredictiveOptions &opt) -> Table {
		stats::PosteriorPredictiveResult r;
		try
		{
			r = stats::compute_posterior_predictive(model, opt);
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		Table out;
		const bool density = r.kind == stats::PpcKind::Density;
		out.set(key("kind"), Variant::make(String(density ? "density" : r.kind == stats::PpcKind::Rootogram ? "rootogram" : "bars")));
		out.set(key("replicates"), Variant::make(int64_t(r.n_replicates)));
		out.set(key("seed"), Variant::make(int64_t(opt.seed)));
		out.set(key("x_label"), Variant::make(r.x_label));
		if (density)
		{
			out.set(key("x"), vec(r.obs_density.x));
			out.set(key("obs"), vec(r.obs_density.y));
			const intptr_t G = (intptr_t) r.obs_density.x.size();
			NumArray rep = NumArray::make_2d(G, (intptr_t) r.rep_densities.size());
			double *d = rep.detach();   // column-major
			for (size_t s = 0; s < r.rep_densities.size(); s++)
				std::copy(r.rep_densities[s].y.begin(), r.rep_densities[s].y.end(), d + s * (size_t) G);
			out.set(key("rep"), Variant::make(std::move(rep)));
		}
		else
		{
			std::vector<double> x, obs, lo, mid, hi;
			for (auto &p : r.discrete)
			{
				x.push_back(p.x);
				obs.push_back(p.obs);
				lo.push_back(p.exp_lo);
				mid.push_back(p.exp_mean);
				hi.push_back(p.exp_hi);
			}
			out.set(key("x"), vec(x));
			out.set(key("obs"), vec(obs));
			out.set(key("lower"), vec(lo));
			out.set(key("median"), vec(mid));
			out.set(key("upper"), vec(hi));
			out.set(key("bin_width"), Variant::make(int64_t(r.bin_width)));
			out.set(key("open_ended"), Variant::make(r.open_ended));
		}
		if (opt.keep_replicates)
		{
			const intptr_t n = model.nobs, R = r.n_replicates;
			std::vector<double> stat[4];   // mean, SD, minimum, maximum
			auto describe = [&](const double *v) {
				double m = 0, ss = 0;
				for (intptr_t i = 0; i < n; i++) m += v[i];
				m /= (double) n;
				for (intptr_t i = 0; i < n; i++) ss += (v[i] - m) * (v[i] - m);
				stat[0].push_back(m);
				stat[1].push_back(n > 1 ? std::sqrt(ss / (double) (n - 1)) : 0.0);
				stat[2].push_back(*std::min_element(v, v + n));
				stat[3].push_back(*std::max_element(v, v + n));
			};
			const char *names[4] = {"mean", "sd", "min", "max"};
			describe(model.y.data());
			for (int j = 0; j < 4; j++)
			{
				out.set(key((std::string("observed_") + names[j]).c_str()), Variant::make(stat[j][0]));
				stat[j].clear();
			}
			for (intptr_t s = 0; s < R; s++) describe(r.replicates.data() + s * n);
			for (int j = 0; j < 4; j++) out.set(key(names[j]), vec(stat[j]));
			NumArray sims = NumArray::make_2d(n, R);
			std::copy(r.replicates.begin(), r.replicates.end(), sims.detach());   // both one replicate after the other
			out.set(key("simulations"), Variant::make(std::move(sims)));
		}
		return out;
	};
	rt.add_function("posterior_predictive", [run](Isolate &iso, const stats::Model &model) -> Table {
		return run(iso, model, stats::PosteriorPredictiveOptions());
	});
	rt.add_function("posterior_predictive", [run, key](Isolate &iso, const stats::Model &model, const Table &table) -> Table {
		stats::PosteriorPredictiveOptions opt;
		List keys = table.keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			Variant k = keys.get(i);
			String name = k.is<String>() ? k.to<String>() : String();
			if (name != "replicates" && name != "seed" && name != "simulations")
				iso.raise(String::format("[Value error] posterior_predictive() options: unknown key \"%s\". "
				                         "Supported keys: \"replicates\", \"seed\", \"simulations\".", name.data()), 0);
		}
		try
		{
			if (auto v = table.get(key("replicates")); !v.is_null()) opt.replicates = (int) v.to<double>();
			if (auto v = table.get(key("seed")); !v.is_null()) opt.seed = (unsigned int) v.to<double>();
			if (auto v = table.get(key("simulations")); !v.is_null()) opt.keep_replicates = v.to<bool>();
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		return run(iso, model, opt);
	});
}

// posterior_density(model, j) -> Table: the marginal posterior density of the coefficient j (1-based), as the plot of the
// posterior densities draws it (stats::coefficient_posterior_density): x, y (arrays), approximate.
void register_posterior_density(Runtime &rt)
{
	rt.add_function("posterior_density", [](Isolate &iso, const stats::Model &model, int64_t j) -> Table {
		Table out;
		try
		{
			auto d = stats::coefficient_posterior_density(model, (intptr_t) j - 1);
			if (d.x.empty()) throw error("posterior_density(): the model has no posterior density for this coefficient");
			for (auto &[name, v] : {std::pair<const char *, const std::vector<double> &>("x", d.x), {"y", d.y}})
			{
				NumArray a = NumArray::make_1d((intptr_t) v.size());
				std::copy(v.begin(), v.end(), a.detach());
				out.set(Variant::make(String(name)), Variant::make(std::move(a)));
			}
			out.set(Variant::make(String("approximate")), Variant::make(d.approximate));
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		return out;
	});
}

// linear_posterior(model, l) -> Table: the posterior of the linear function l'beta, l an array (stats::posthoc_linear_posterior):
// mean, sd, lower, upper, pd, approximate (a normal approximation, not the posterior of the coefficient table).
//
// posterior_storage(model) -> Table: what a Bayesian model keeps of its mixture (stats::ComponentCovariances): components,
// coefficients, entries (covariances per component; n (n + 1) / 2 when all are kept), and vcov, the covariance matrix of
// all the coefficients under the whole posterior.
void register_linear_posterior(Runtime &rt)
{
	rt.add_function("linear_posterior", [](Isolate &iso, const stats::Model &model, const NumArray &l) -> Table {
		Table out;
		try
		{
			const auto r = stats::posthoc_linear_posterior(model, l.data(), l.size());
			auto put = [&](const char *key, double v) { out.set(Variant::make(String(key)), Variant::make(v)); };
			put("mean", r.mean);
			put("sd", r.sd);
			put("lower", r.lower);
			put("upper", r.upper);
			put("pd", r.pd);
			out.set(Variant::make(String("approximate")), Variant::make(r.approximate));
		}
		catch (std::exception &e)
		{
			raise_from(iso, e);
		}
		return out;
	});
	rt.add_function("posterior_storage", [](Isolate &, const stats::Model &model) -> Table {
		Table out;
		out.set(Variant::make(String("components")), Variant::make(int64_t(model.posterior.cov.components())));
		out.set(Variant::make(String("coefficients")), Variant::make(int64_t(model.posterior.cov.dim())));
		out.set(Variant::make(String("entries")), Variant::make(int64_t(model.posterior.cov.entries())));
		NumArray V = NumArray::make_2d(model.vcov.nrow(), model.vcov.ncol());
		std::copy(model.vcov.data(), model.vcov.data() + model.vcov.size(), V.detach());
		out.set(Variant::make(String("vcov")), Variant::make(std::move(V)));
		return out;
	});
}

void register_bindings(Runtime &rt)
{
	register_classes(rt);
	register_data_natives(rt);
	register_fit(rt);
	register_priors(rt);
	register_model_fields(rt);
	register_export(rt);
	register_predict(rt);
	register_emmeans(rt);
	register_evaluate(rt);
	register_compare_table(rt);
	register_scaled_residuals(rt);
	register_posterior_predictive(rt);
	register_posterior_density(rt);
	register_linear_posterior(rt);
}

} // namespace phonometrica::stats_host
