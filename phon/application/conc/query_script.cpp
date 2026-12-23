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
 * Created: 19/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: script bindings of queries: Query(spec), create_query(spec), run(query), save(query [, path]),            *
 * get_queries(), get_query(path). A spec is a Table that mirrors the query editors; each key is refused when it is    *
 * unknown or does not apply, as the options of export_figure are. The defaults are those of a new query, written     *
 * once in conc/*.hpp: the editors read them too, so that a script and a dialog left untouched give the same          *
 * concordance.                                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <phon/application/bindings.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/conc/formant_query.hpp>
#include <phon/application/conc/pitch_query.hpp>
#include <phon/application/conc/intensity_query.hpp>
#include <phon/application/conc/spectral_moments_query.hpp>
#include <phon/application/conc/voice_quality_query.hpp>
#include <phon/application/project.hpp>
#include <phon/application/property.hpp>
#include <phon/application/script_events.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

namespace {

using namespace bindings;

enum class Measure
{
	Text,
	Formants,
	Pitch,
	Intensity,
	SpectralMoments,
	VoiceQuality
};

const char *measure_name(Measure m)
{
	switch (m)
	{
		case Measure::Formants: return "formants";
		case Measure::Pitch: return "pitch";
		case Measure::Intensity: return "intensity";
		case Measure::SpectralMoments: return "spectral_moments";
		case Measure::VoiceQuality: return "voice_quality";
		default: return "text";
	}
}

// Reads the keys of a spec. Every key a measure accepts is declared (by being read, whether or not it is present),
// so that check_unknown() can refuse the others and list the valid ones.
struct SpecReader
{
	Isolate &iso;
	const Table &spec;
	const char *fn;
	std::vector<String> declared;

	[[noreturn]] void fail(const String &msg) const
	{
		iso.raise(String::format("%s: %s", fn, msg.data()), 0);
	}

	[[noreturn]] void bad(const char *key, const char *expected) const
	{
		fail(String::format("key \"%s\": expected %s", key, expected));
	}

	static Variant key_of(const char *k) { return Variant::make(String(k)); }

	bool has(const char *k)
	{
		if (std::find(declared.begin(), declared.end(), String(k)) == declared.end()) {
			declared.emplace_back(k);
		}
		return spec.contains(key_of(k));
	}

	// Present without being declared: for the keys whose presence is checked before they are read.
	bool given(const char *k) const { return spec.contains(key_of(k)); }

	Variant get(const char *k) const { return spec.get(key_of(k)); }

	double number(const char *k, double def)
	{
		if (!has(k)) return def;
		auto v = get(k);
		if (!v.is_number()) bad(k, "a number");
		double x = v.to<double>();
		if (!std::isfinite(x)) bad(k, "a finite number");
		return x;
	}

	double positive(const char *k, double def)
	{
		double x = number(k, def);
		if (!(x > 0)) bad(k, "a positive number");
		return x;
	}

	int integer(const char *k, int def, int lo, int hi)
	{
		if (!has(k)) return def;
		auto v = get(k);
		if (!v.is_number()) bad(k, "an integer");
		double x = v.to<double>();
		if (x != std::floor(x) || x < lo || x > hi) {
			fail(String::format("key \"%s\": expected an integer between %d and %d", k, lo, hi));
		}
		return (int) x;
	}

	bool boolean(const char *k, bool def)
	{
		if (!has(k)) return def;
		auto v = get(k);
		if (!v.is_bool()) bad(k, "true or false");
		return v.to<bool>();
	}

	String string(const char *k, const String &def)
	{
		if (!has(k)) return def;
		auto v = get(k);
		if (!v.is<String>()) bad(k, "a string");
		return v.to<String>();
	}

	String choice(const char *k, const char *def, std::initializer_list<const char *> choices)
	{
		String s = string(k, String(def));
		String names;
		for (auto *c : choices)
		{
			if (s == c) return s;
			if (!names.empty()) names.append(", ");
			names.append(String::format("\"%s\"", c));
		}
		fail(String::format("key \"%s\": \"%s\" is not one of %s", k, s.data(), names.data()));
	}

	void check_unknown(Measure measure) const
	{
		check_keys(String::format(" for a %s query", measure_name(measure)));
	}

	// Refuse the keys that were not declared; `where` is added after the key in the message.
	void check_keys(const String &where = String()) const
	{
		List keys = spec.keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			auto k = keys.get(i);
			if (!k.is<String>()) fail("keys must be strings");
			auto name = k.to<String>();
			if (std::find(declared.begin(), declared.end(), name) != declared.end()) continue;

			String names;
			for (auto &d : declared)
			{
				if (!names.empty()) names.append(", ");
				names.append(d);
			}
			fail(String::format("unknown key \"%s\"%s. Keys: %s", name.data(), where.data(), names.data()));
		}
	}
};

// ── Constraints ─────────────────────────────────────────────────────────

// The relation reads from the previous constraint to this one, as in the editor ("#1 dominates #2"). The editor's
// "precedes" is the Subsequence relation and "follows" is Precedence: the enum names the opposite point of view.
Constraint::Relation parse_relation(SpecReader &r, const String &name)
{
	using R = Constraint::Relation;
	if (name == "dominates") return R::Dominance;
	if (name == "strictly_dominates") return R::StrictDominance;
	if (name == "overlaps") return R::Overlap;
	if (name == "aligned") return R::Alignment;
	if (name == "left_aligned") return R::LeftAlignment;
	if (name == "right_aligned") return R::RightAlignment;
	if (name == "precedes") return R::Subsequence;
	if (name == "follows") return R::Precedence;
	r.fail(String::format("invalid relation \"%s\": expected \"dominates\", \"strictly_dominates\", \"overlaps\", "
	                      "\"aligned\", \"left_aligned\", \"right_aligned\", \"precedes\" or \"follows\"", name.data()));
}

Constraint::Operator parse_operator(SpecReader &r, const String &name)
{
	if (name == "equals") return Constraint::Operator::Equals;
	if (name == "contains") return Constraint::Operator::Contains;
	if (name == "matches") return Constraint::Operator::Matches;
	r.fail(String::format("invalid operator \"%s\": expected \"equals\", \"contains\" or \"matches\"", name.data()));
}

// A layer is an index (0 or absent: every layer), or a name, which the editor treats as a pattern that the layer's
// whole name must match.
void parse_layer(SpecReader &r, const Variant &v, Constraint &c)
{
	if (v.is_null())
	{
		c.layer_index = 0;
	}
	else if (v.is_number())
	{
		double x = v.to<double>();
		if (x != std::floor(x) || x < 0) {
			r.fail("a layer must be a positive index, 0 for every layer, or a layer name");
		}
		c.layer_index = (int) x;
	}
	else if (v.is<String>())
	{
		c.layer_index = -1;
		c.layer_pattern = v.to<String>();
		if (c.layer_pattern.empty()) r.fail("a layer name cannot be empty");
	}
	else
	{
		r.fail("a layer must be an index or a name");
	}
}

Constraint parse_constraint(SpecReader &r, const Table &t, intptr_t n)
{
	static const char *keys[] = { "layer", "op", "text", "case_sensitive", "relation" };
	List given = t.keys();
	for (intptr_t i = 1; i <= given.size(); i++)
	{
		auto k = given.get(i);
		bool known = false;
		if (k.is<String>()) {
			auto s = k.to<String>();
			for (auto *name : keys) if (s == name) known = true;
		}
		if (!known) {
			r.fail(String::format("constraint %ld: unknown key \"%s\". Keys of a constraint: layer, op, text, "
			                      "case_sensitive, relation", (long) n, k.is<String>() ? k.to<String>().data() : "?"));
		}
	}

	auto get = [&](const char *k) { return t.get(Variant::make(String(k))); };
	Constraint c;
	parse_layer(r, get("layer"), c);

	auto op = get("op");
	if (op.is_null()) c.op = Constraint::Operator::Contains; // the editor's default
	else if (op.is<String>()) c.op = parse_operator(r, op.to<String>());
	else r.fail(String::format("constraint %ld: \"op\" must be a string", (long) n));

	auto text = get("text");
	if (!text.is<String>() || text.to<String>().empty()) {
		r.fail(String::format("constraint %ld: \"text\" must be a non-empty string (the search text or pattern)",
		                      (long) n));
	}
	c.target = text.to<String>();

	auto cs = get("case_sensitive");
	if (!cs.is_null())
	{
		if (!cs.is_bool()) r.fail(String::format("constraint %ld: \"case_sensitive\" must be true or false", (long) n));
		c.case_sensitive = cs.to<bool>();
	}

	auto rel = get("relation");
	if (n == 1)
	{
		if (!rel.is_null()) r.fail("the first constraint has no relation (a relation links a constraint to the previous one)");
		c.relation = Constraint::Relation::None;
	}
	else
	{
		if (!rel.is<String>()) {
			r.fail(String::format("constraint %ld: \"relation\" is required after the first constraint, e.g. "
			                      "\"dominates\"", (long) n));
		}
		c.relation = parse_relation(r, rel.to<String>());
	}

	return c;
}

void parse_constraints(SpecReader &r, Query &q)
{
	bool list = r.has("constraints");
	bool flat = false;
	for (auto *k : { "layer", "op", "text", "case_sensitive" }) {
		if (r.has(k)) flat = true;
	}

	if (list && flat) {
		r.fail("give either \"constraints\" or the keys of a single constraint (\"layer\", \"op\", \"text\", "
		       "\"case_sensitive\"), not both");
	}

	if (list)
	{
		auto v = r.get("constraints");
		if (!v.is<List>()) r.bad("constraints", "a List of Tables");
		List items = v.to<List>();
		if (items.size() == 0) r.fail("\"constraints\" is empty");
		for (intptr_t i = 1; i <= items.size(); i++)
		{
			auto item = items.get(i);
			if (!item.is<Table>()) r.fail(String::format("constraint %ld is not a Table", (long) i));
			q.add_constraint(parse_constraint(r, item.to<Table>(), i), false);
		}
	}
	else if (flat)
	{
		Table t;
		for (auto *k : { "layer", "op", "text", "case_sensitive" })
		{
			auto key = Variant::make(String(k));
			if (r.spec.contains(key)) t.set(key, r.spec.get(key));
		}
		q.add_constraint(parse_constraint(r, t, 1), false);
	}
	else
	{
		r.fail("a query needs a search: \"text\" (and optionally \"layer\", \"op\", \"case_sensitive\"), or "
		       "\"constraints\"");
	}

	int ref = r.integer("reference", 1, 1, (int) q.constraint_count());
	q.set_reference_constraint(ref);
}

// ── Metadata ────────────────────────────────────────────────────────────

void check_category(SpecReader &r, const String &category)
{
	if (Property::get_categories().count(category) == 0) {
		r.fail(String::format("no file in the project has the property \"%s\"", category.data()));
	}
}

Array<String> text_values(SpecReader &r, const String &category, const Variant &v)
{
	Array<String> values;
	if (v.is<String>())
	{
		values.append(v.to<String>());
	}
	else if (v.is<List>())
	{
		List items = v.to<List>();
		for (intptr_t i = 1; i <= items.size(); i++)
		{
			auto item = items.get(i);
			if (!item.is<String>()) {
				r.fail(String::format("property \"%s\": the values of a text property must be strings",
				                      category.data()));
			}
			values.append(item.to<String>());
		}
	}
	if (values.empty()) {
		r.fail(String::format("property \"%s\": expected a string or a List of strings", category.data()));
	}
	return values;
}

void parse_properties(SpecReader &r, Query &q)
{
	if (!r.has("properties")) return;
	auto v = r.get("properties");
	if (!v.is<Table>()) r.bad("properties", "a Table from property names to values");
	Table props = v.to<Table>();
	List keys = props.keys();

	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		auto k = keys.get(i);
		if (!k.is<String>()) r.fail("property names must be strings");
		auto category = k.to<String>();
		check_category(r, category);
		auto value = props.get(k);

		if (Property::is_text(category))
		{
			q.add_metaconstraint(std::make_shared<TextMetaConstraint>(category, text_values(r, category, value)), false);
		}
		else if (Property::is_numeric(category))
		{
			if (!value.is_number()) {
				r.fail(String::format("property \"%s\" is numeric: expected a number (use \"metadata\" for a "
				                      "comparison or a range)", category.data()));
			}
			double x = value.to<double>();
			q.add_metaconstraint(std::make_shared<NumericMetaConstraint>(category, NumericMetaConstraint::Operator::Equal,
			                                                             std::make_pair(x, 0.0)), false);
		}
		else
		{
			if (!value.is_bool()) {
				r.fail(String::format("property \"%s\" is a boolean: expected true or false", category.data()));
			}
			q.add_metaconstraint(std::make_shared<BooleanMetaConstraint>(category, value.to<bool>()), false);
		}
	}
}

void parse_metadata(SpecReader &r, Query &q)
{
	if (!r.has("metadata")) return;
	auto v = r.get("metadata");
	if (!v.is<List>()) r.bad("metadata", "a List of Tables");
	List items = v.to<List>();

	for (intptr_t n = 1; n <= items.size(); n++)
	{
		auto item = items.get(n);
		if (!item.is<Table>()) r.fail(String::format("metadata %ld is not a Table", (long) n));
		Table t = item.to<Table>();
		auto get = [&](const char *k) { return t.get(Variant::make(String(k))); };

		List keys = t.keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			auto k = keys.get(i);
			String s = k.is<String>() ? k.to<String>() : String("?");
			if (s != "property" && s != "op" && s != "value" && s != "values" && s != "range" && s != "bounds") {
				r.fail(String::format("metadata %ld: unknown key \"%s\". Keys: property, values (text), op and value "
				                      "or range and bounds (numeric), value (boolean)", (long) n, s.data()));
			}
		}

		auto prop = get("property");
		if (!prop.is<String>()) r.fail(String::format("metadata %ld: \"property\" must be a string", (long) n));
		auto category = prop.to<String>();
		check_category(r, category);

		if (Property::is_text(category))
		{
			auto values = get("values");
			if (values.is_null()) values = get("value");
			q.add_metaconstraint(std::make_shared<TextMetaConstraint>(category, text_values(r, category, values)), false);
		}
		else if (Property::is_numeric(category))
		{
			using Op = NumericMetaConstraint::Operator;
			auto range = get("range");
			if (!range.is_null())
			{
				if (!get("op").is_null() || !get("value").is_null()) {
					r.fail(String::format("metadata %ld: give either \"range\" or \"op\" and \"value\"", (long) n));
				}
				List bounds_list;
				if (!range.is<List>() || (bounds_list = range.to<List>()).size() != 2 ||
				    !bounds_list.get(1).is_number() || !bounds_list.get(2).is_number()) {
					r.fail(String::format("metadata %ld: \"range\" must be two numbers, e.g. [20, 40]", (long) n));
				}
				double a = bounds_list.get(1).to<double>(), b = bounds_list.get(2).to<double>();
				if (a > b) r.fail(String::format("metadata %ld: the range is empty (%g > %g)", (long) n, a, b));
				String bounds("[]");
				auto bv = get("bounds");
				if (!bv.is_null()) {
					if (!bv.is<String>()) r.fail(String::format("metadata %ld: \"bounds\" must be a string", (long) n));
					bounds = bv.to<String>();
				}
				Op op;
				if (bounds == "[]") op = Op::InclusiveRange;
				else if (bounds == "()") op = Op::ExclusiveRange;
				else if (bounds == "[)") op = Op::LeftClosedRange;
				else if (bounds == "(]") op = Op::RightClosedRange;
				else r.fail(String::format("metadata %ld: \"bounds\" must be \"[]\", \"()\", \"[)\" or \"(]\"", (long) n));
				q.add_metaconstraint(std::make_shared<NumericMetaConstraint>(category, op, std::make_pair(a, b)), false);
			}
			else
			{
				if (!get("bounds").is_null()) r.fail(String::format("metadata %ld: \"bounds\" needs \"range\"", (long) n));
				auto value = get("value");
				if (!value.is_number()) {
					r.fail(String::format("metadata %ld: property \"%s\" is numeric: expected \"value\" (a number) or "
					                      "\"range\"", (long) n, category.data()));
				}
				String opname("==");
				auto ov = get("op");
				if (!ov.is_null()) {
					if (!ov.is<String>()) r.fail(String::format("metadata %ld: \"op\" must be a string", (long) n));
					opname = ov.to<String>();
				}
				Op op;
				if (opname == "==") op = Op::Equal;
				else if (opname == "!=") op = Op::NotEqual;
				else if (opname == "<") op = Op::Less;
				else if (opname == "<=") op = Op::LessEqual;
				else if (opname == ">") op = Op::Greater;
				else if (opname == ">=") op = Op::GreaterEqual;
				else r.fail(String::format("metadata %ld: \"op\" must be \"==\", \"!=\", \"<\", \"<=\", \">\" or "
				                           "\">=\"", (long) n));
				q.add_metaconstraint(std::make_shared<NumericMetaConstraint>(category, op,
				                     std::make_pair(value.to<double>(), 0.0)), false);
			}
		}
		else
		{
			auto value = get("value");
			if (!value.is_bool()) {
				r.fail(String::format("metadata %ld: property \"%s\" is a boolean: expected \"value\" (true or false)",
				                      (long) n, category.data()));
			}
			q.add_metaconstraint(std::make_shared<BooleanMetaConstraint>(category, value.to<bool>()), false);
		}
	}
}

void parse_description(SpecReader &r, Query &q)
{
	if (!r.has("description")) return;
	auto v = r.get("description");
	if (!v.is<Table>()) r.bad("description", "a Table with \"op\" and \"text\"");
	Table t = v.to<Table>();
	List keys = t.keys();
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		auto k = keys.get(i);
		String s = k.is<String>() ? k.to<String>() : String("?");
		if (s != "op" && s != "text") r.fail(String::format("description: unknown key \"%s\". Keys: op, text", s.data()));
	}

	auto text = t.get(Variant::make(String("text")));
	if (!text.is<String>()) r.fail("description: \"text\" must be a string");

	using Op = DescMetaConstraint::Operator;
	Op op = Op::Contains; // the editor's default
	auto ov = t.get(Variant::make(String("op")));
	if (!ov.is_null())
	{
		if (!ov.is<String>()) r.fail("description: \"op\" must be a string");
		auto name = ov.to<String>();
		if (name == "equals") op = Op::Equal;
		else if (name == "not_equals") op = Op::NotEqual;
		else if (name == "contains") op = Op::Contains;
		else if (name == "not_contains") op = Op::NotContains;
		else if (name == "matches") op = Op::Match;
		else if (name == "not_matches") op = Op::NotMatch;
		else r.fail(String::format("description: invalid operator \"%s\": expected \"equals\", \"not_equals\", "
		                           "\"contains\", \"not_contains\", \"matches\" or \"not_matches\"", name.data()));
	}
	q.add_metaconstraint(std::make_shared<DescMetaConstraint>(op, text.to<String>()), false);
}

// ── Settings shared by every query ──────────────────────────────────────

void parse_files(SpecReader &r, Query &q)
{
	if (!r.has("files")) return;
	auto v = r.get("files");
	if (!v.is<List>()) r.bad("files", "a List of annotations or paths");
	List items = v.to<List>();
	Array<Handle<Annotation>> annotations;

	for (intptr_t i = 1; i <= items.size(); i++)
	{
		auto item = items.get(i);
		if (item.is<String>())
		{
			auto path = item.to<String>();
			auto &files = Project::get()->files();
			auto it = files.find(path);
			if (it == files.end() || !it->second->is<Annotation>()) {
				r.fail(String::format("files: \"%s\" is not an annotation of the project", path.data()));
			}
			annotations.append(handle_cast<Annotation>(it->second));
		}
		else
		{
			try { annotations.append(item.to<Handle<Annotation>>()); }
			catch (std::exception &) { r.fail(String::format("files: item %ld is not an annotation or a path", (long) i)); }
		}
	}
	if (annotations.empty()) {
		r.fail("files: the list is empty (leave \"files\" out to search every annotation of the project)");
	}
	q.set_selection(std::move(annotations));
}

// The context of a concordance: keys "context" and "context_length", with the defaults of the preferences.
void parse_context(SpecReader &r, Query::Context &context, int &length)
{
	String def("kwic");
	try
	{
		auto ctx = Settings::get_string("concordance", "default_context");
		if (ctx == "none" || ctx == "labels" || ctx == "event") def = ctx;
	}
	catch (...) { }
	auto ctx = r.choice("context", def.data(), { "none", "labels", "kwic", "event" });
	if (ctx == "none") context = Query::Context::None;
	else if (ctx == "labels") context = Query::Context::Labels;
	else if (ctx == "event") context = Query::Context::WithinEvent;
	else context = Query::Context::KWIC;

	int len = 40;
	try { len = Settings::get_int("concordance", "context_length"); } catch (...) { }
	len = r.integer("context_length", len, 1, 1000);
	if (r.given("context_length") && ctx != "kwic") r.fail("\"context_length\" applies only to context \"kwic\"");
	length = len;
}

void parse_common(SpecReader &r, Query &q, int query_id)
{
	q.set_label(r.string("label", String::format("Query %d", query_id)), false);

	parse_description(r, q);
	parse_properties(r, q);
	parse_metadata(r, q);
	parse_files(r, q);

	// Run after the query, with its concordance in the variable `concordance` (see run_query_script()).
	String script = r.string("script", String());
	if (!script.empty())
	{
		Project::interpolate(script, Project::get()->directory());
		if (!filesystem::is_file(script)) r.fail(String::format("script: no such file: %s", script.data()));
		q.set_script_path(filesystem::full_path(script));
	}

	q.set_include_duration(r.boolean("include_duration", false));
	q.set_duration_in_ms(r.boolean("duration_in_ms", false));

	Query::Context context;
	int length;
	parse_context(r, context, length);
	q.set_context(context);
	q.set_context_length(length);

	parse_constraints(r, q);
}

// Where an acoustic query measures each match: method, measurement_points (percentages), measurement_step (seconds),
// layout and output_average, with the editor's rules: the method follows from the key given when "method" is left out;
// Step is always long; the average exists only in the wide layout of N-point.
template<class Q>
void parse_location(SpecReader &r, Q &q)
{
	const char *def = "midpoint";
	if (r.given("measurement_points")) def = "npoint";
	else if (r.given("measurement_step")) def = "step";
	auto method = r.choice("method", def, { "midpoint", "npoint", "step" });

	bool has_points = r.has("measurement_points");
	bool has_step = r.has("measurement_step");
	bool has_layout = r.has("layout");
	bool has_average = r.has("output_average");

	if (has_points && method != "npoint") r.fail("\"measurement_points\" applies only to method \"npoint\"");
	if (has_step && method != "step") r.fail("\"measurement_step\" applies only to method \"step\"");
	if (has_layout && method != "npoint") {
		r.fail("\"layout\" applies only to method \"npoint\" (midpoint is wide and step is long)");
	}

	if (method == "midpoint")
	{
		if (has_average) r.fail("\"output_average\" applies only to method \"npoint\"");
		q.set_method(Q::Method::Midpoint);
		q.set_output_series(true);
		q.set_output_average(false);
		q.set_initial_layout(Concordance::Layout::Wide);
	}
	else if (method == "step")
	{
		if (has_average) r.fail("\"output_average\" applies only to method \"npoint\"");
		q.set_method(Q::Method::Step);
		q.set_measurement_step(r.positive("measurement_step", q.measurement_step()));
		q.set_output_series(true);
		q.set_output_average(false);
		q.set_initial_layout(Concordance::Layout::Long);
	}
	else
	{
		q.set_method(Q::Method::NPoint);
		Array<double> points;
		if (has_points)
		{
			auto v = r.get("measurement_points");
			auto add = [&](const Variant &x) {
				if (!x.is_number()) r.bad("measurement_points", "a List of percentages between 0 and 100");
				double p = x.to<double>();
				if (!(p >= 0 && p <= 100)) {
					r.fail(String::format("key \"measurement_points\": %g is not a percentage between 0 and 100", p));
				}
				points.append(p);
			};
			if (v.is<List>()) {
				List items = v.to<List>();
				for (intptr_t i = 1; i <= items.size(); i++) add(items.get(i));
			}
			else if (v.is<NumArray>()) {
				for (double x : to_array_double(v.to<NumArray>())) add(Variant::make(x));
			}
			else {
				r.bad("measurement_points", "a List of percentages between 0 and 100");
			}
			if (points.empty()) r.fail("\"measurement_points\" is empty");
		}
		else
		{
			points = Query::default_measurement_points();
		}
		q.set_measurement_points(std::move(points));

		auto layout = r.choice("layout", "wide", { "wide", "long" });
		q.set_output_series(true);
		if (layout == "long")
		{
			if (has_average) r.fail("\"output_average\" applies only to the wide layout");
			q.set_output_average(false);
			q.set_initial_layout(Concordance::Layout::Long);
		}
		else
		{
			q.set_output_average(r.boolean("output_average", false));
			q.set_initial_layout(Concordance::Layout::Wide);
		}
	}
}

// ── Settings adjusted by property ───────────────────────────────────────

// "overrides": {"property": "Speaker", "values": {"s01": {"max_frequency": 5000}}}: settings that replace those of the query
// in the files with a given value of a property, as in the editor's section "Adjust ... by property". `settings` are the
// two settings accepted, with their value in the query: a missing one keeps this value. If the second one is null, there is
// only one. `apply` receives the value of the property and the settings, 0 for a missing one. "show_params" shows the
// settings of each match in the concordance.
struct AdjustableSetting
{
	const char *key;
	double value;
};

template<class Q, class F>
void parse_overrides(SpecReader &r, Q &q, AdjustableSetting low, AdjustableSetting high, F &&apply)
{
	q.set_override_category(String());
	q.set_show_params(false);
	bool has_show = r.has("show_params");
	if (!r.has("overrides"))
	{
		if (has_show) r.fail("\"show_params\" applies only with \"overrides\"");
		return;
	}
	const char *expected = "a Table with \"property\" and \"values\"";
	auto v = r.get("overrides");
	if (!v.is<Table>()) r.bad("overrides", expected);
	Table spec = v.to<Table>();
	SpecReader o{ r.iso, spec, r.fn, {} };
	auto property = o.string("property", String());
	if (property.empty() || !o.has("values") || !o.get("values").is<Table>()) r.bad("overrides", expected);
	o.check_keys(String(" in \"overrides\""));
	check_category(r, property);

	auto known = Property::get_values(property);
	Table values = o.get("values").to<Table>();
	List keys = values.keys();
	if (keys.empty()) r.fail("overrides: \"values\" is empty");
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		auto k = keys.get(i);
		if (!k.is<String>()) {
			r.fail(String::format("overrides: the values of the property \"%s\" must be written as strings", property.data()));
		}
		auto name = k.to<String>();
		if (known.count(name) == 0)
		{
			r.fail(String::format("overrides: no file in the project has the value \"%s\" for the property \"%s\"", name.data(),
			                      property.data()));
		}
		auto item = values.get(k);
		if (!item.is<Table>()) r.fail(String::format("overrides: expected a Table of settings for \"%s\"", name.data()));
		Table settings = item.to<Table>();
		SpecReader s{ r.iso, settings, r.fn, {} };
		double a = s.positive(low.key, low.value);
		double b = high.key ? s.positive(high.key, high.value) : 0;
		s.check_keys(String::format(" in \"overrides\", for \"%s\"", name.data()));
		if (settings.empty()) r.fail(String::format("overrides: there is no setting for \"%s\"", name.data()));
		if (high.key && !(b > a))
		{
			r.fail(String::format("overrides: for \"%s\", \"%s\" (%g) must be greater than \"%s\" (%g)", name.data(), high.key, b,
			                      low.key, a));
		}
		apply(name, s.given(low.key) ? a : 0, high.key && s.given(high.key) ? b : 0);
	}
	q.set_override_category(property);
	q.set_show_params(r.boolean("show_params", true));   // the editor's default
}

// ── Measures ────────────────────────────────────────────────────────────

void parse_formants(SpecReader &r, FormantQuery &q)
{
	parse_location(r, q);

	// Defaults: those of a new query (formant_query.hpp), which the editor shows too.
	q.set_nformant(r.integer("nformant", q.nformant(), 1, 10));
	q.set_window_size(r.positive("window_size", q.window_size()));

	// Automatic ceiling: FastTrack, the only method the editor offers (Weenink and intrinsic are retired; a loaded
	// query that uses them still runs).
	bool automatic = r.boolean("automatic", false);
	q.set_automatic(automatic);

	const char *manual_keys[] = { "max_frequency", "lpc_order" };
	const char *auto_keys[] = { "max_freq_low", "max_freq_high", "fast_track_steps", "fast_track_coefficients",
	                            "fast_track_smooth" };
	for (auto *k : manual_keys) {
		if (r.has(k) && automatic) {
			r.fail(String::format("\"%s\" applies only when \"automatic\" is false: the automatic method chooses the "
			                      "ceiling between \"max_freq_low\" and \"max_freq_high\"", k));
		}
	}
	for (auto *k : auto_keys) {
		if (r.has(k) && !automatic) r.fail(String::format("\"%s\" applies only when \"automatic\" is true", k));
	}

	if (automatic)
	{
		double low = r.positive("max_freq_low", q.max_freq_low());
		double high = r.positive("max_freq_high", q.max_freq_high());
		if (!(high > low)) r.fail("\"max_freq_high\" must be greater than \"max_freq_low\"");
		q.set_auto_method(FormantQuery::AutoMethod::FastTrack);
		q.set_max_freq_low(low);
		q.set_max_freq_high(high);
		q.set_fast_track_steps(r.integer("fast_track_steps", q.fast_track_steps(), 2, 200));
		q.set_fast_track_coefficients(r.integer("fast_track_coefficients", q.fast_track_coefficients(), 0, 20));
		q.set_fast_track_smooth(r.boolean("fast_track_smooth", q.fast_track_smooth()));
	}
	else
	{
		q.set_max_frequency(r.positive("max_frequency", q.max_frequency()));
		q.set_lpc_order(r.integer("lpc_order", q.lpc_order(), 2, 50));
	}

	q.set_output_bandwidth(r.boolean("output_bandwidth", false));
	q.set_output_erb(r.boolean("output_erb", false));
	q.set_output_bark(r.boolean("output_bark", false));
	q.set_output_time(r.boolean("output_time", false));

	if (automatic)
	{
		parse_overrides(r, q, { "max_freq_low", q.max_freq_low() }, { "max_freq_high", q.max_freq_high() },
		                [&q](const String &value, double low, double high) {
			FormantQuery::LevelOverride o;
			o.max_freq_low = low;
			o.max_freq_high = high;
			q.set_override_level(value, o);
		});
	}
	else
	{
		parse_overrides(r, q, { "max_frequency", q.max_frequency() }, { nullptr, 0 },
		                [&q](const String &value, double ceiling, double) {
			FormantQuery::LevelOverride o;
			o.max_freq = ceiling;
			q.set_override_level(value, o);
		});
	}
}

void parse_pitch(SpecReader &r, PitchQuery &q)
{
	parse_location(r, q);

	auto algorithm = r.choice("algorithm", "praat", { "praat", "harvest", "rapt", "reaper", "swipe" });
	auto tracker = Sound::get_pitch_tracker(algorithm);
	q.set_algorithm(tracker);

	// The default threshold depends on the tracker, as in the editor.
	double threshold = PitchQuery::default_voicing_threshold(tracker);

	double min_pitch = r.positive("min_pitch", q.min_pitch());
	double max_pitch = r.positive("max_pitch", q.max_pitch());
	if (!(max_pitch > min_pitch)) r.fail("\"max_pitch\" must be greater than \"min_pitch\"");
	q.set_min_pitch(min_pitch);
	q.set_max_pitch(max_pitch);
	q.set_voicing_threshold(r.number("voicing_threshold", threshold));
	q.set_time_step(r.positive("time_step", q.time_step()));

	const char *praat_keys[] = { "silence_threshold", "octave_cost", "octave_jump_cost", "voicing_cost", "use_gaussian" };
	bool praat = tracker == speech::PitchTracker::Praat;
	for (auto *k : praat_keys) {
		if (r.has(k) && !praat) r.fail(String::format("\"%s\" applies only to algorithm \"praat\"", k));
	}
	if (praat)
	{
		auto non_negative = [&](const char *k, double def) {
			double x = r.number(k, def);
			if (x < 0) r.bad(k, "a number >= 0");
			return x;
		};
		q.set_silence_threshold(non_negative("silence_threshold", q.silence_threshold()));
		q.set_octave_cost(non_negative("octave_cost", q.octave_cost()));
		q.set_octave_jump_cost(non_negative("octave_jump_cost", q.octave_jump_cost()));
		q.set_voicing_cost(non_negative("voicing_cost", q.voicing_cost()));
		q.set_use_gaussian(r.boolean("use_gaussian", q.use_gaussian()));
	}

	bool semitones = r.boolean("output_semitones", false);
	q.set_output_semitones(semitones);
	if (r.has("semitone_reference") && !semitones) {
		r.fail("\"semitone_reference\" applies only when \"output_semitones\" is true");
	}
	q.set_semitone_reference(r.positive("semitone_reference", q.semitone_reference()));
	q.set_output_erb(r.boolean("output_erb", false));
	q.set_output_time(r.boolean("output_time", false));
	parse_overrides(r, q, { "min_pitch", min_pitch }, { "max_pitch", max_pitch },
	                [&q](const String &value, double low, double high) {
		PitchQuery::LevelOverride o;
		o.min_pitch = low;
		o.max_pitch = high;
		q.set_override_level(value, o);
	});
}

void parse_intensity(SpecReader &r, IntensityQuery &q)
{
	parse_location(r, q);
	q.set_min_pitch(r.positive("min_pitch", q.min_pitch()));
	q.set_output_time(r.boolean("output_time", false));
}

void parse_spectral_moments(SpecReader &r, SpectralMomentsQuery &q)
{
	parse_location(r, q);

	q.set_window_duration(r.positive("window_duration", q.window_duration()));
	auto window = r.choice("window_type", "gaussian",
	                       { "gaussian", "hamming", "hann", "blackman", "bartlett", "rectangular" });
	q.set_window_type(Sound::get_window_type(window));
	q.set_frame_count(r.integer("frame_count", q.frame_count(), 1, 1000));
	q.set_keep_frames_inside(r.boolean("keep_frames_inside", q.keep_frames_inside()));

	double fmin = r.number("min_frequency", q.min_frequency());
	double fmax = r.number("max_frequency", q.max_frequency());
	if (fmin < 0 || fmax < 0) r.fail("\"min_frequency\" and \"max_frequency\" must be >= 0 (0 for no limit)");
	if (fmax > 0 && fmax <= fmin) r.fail("\"max_frequency\" must be greater than \"min_frequency\"");
	q.set_min_frequency(fmin);
	q.set_max_frequency(fmax);

	bool preemph = r.boolean("use_preemphasis", q.use_preemphasis());
	q.set_use_preemphasis(preemph);
	if (r.has("preemphasis") && !preemph) r.fail("\"preemphasis\" applies only when \"use_preemphasis\" is true");
	q.set_preemphasis(r.positive("preemphasis", q.preemphasis()));

	q.set_output_cog(r.boolean("output_cog", true));
	q.set_output_spread(r.boolean("output_spread", true));
	q.set_output_skewness(r.boolean("output_skewness", true));
	q.set_output_kurtosis(r.boolean("output_kurtosis", true));
	bool flatness = r.boolean("output_flatness", true);
	q.set_output_flatness(flatness);
	if (r.has("flatness_linear") && !flatness) r.fail("\"flatness_linear\" applies only when \"output_flatness\" is true");
	q.set_flatness_linear(r.boolean("flatness_linear", false));
	q.set_output_time(r.boolean("output_time", false));

	if (!flatness && !r.spec.get(SpecReader::key_of("output_cog")).is_null() && !q.output_cog() && !q.output_spread() &&
	    !q.output_skewness() && !q.output_kurtosis()) {
		r.fail("at least one measurement must be on (output_cog, output_spread, output_skewness, output_kurtosis, "
		       "output_flatness)");
	}
}

void parse_voice_quality(SpecReader &r, VoiceQualityQuery &q)
{
	double f0_min = r.positive("f0_min", q.f0_min());
	double f0_max = r.positive("f0_max", q.f0_max());
	if (!(f0_max > f0_min)) r.fail("\"f0_max\" must be greater than \"f0_min\"");
	q.set_f0_min(f0_min);
	q.set_f0_max(f0_max);

	// The editor's "Default" selection.
	q.set_output_num_pulses(r.boolean("output_num_pulses", true));
	q.set_output_voicing(r.boolean("output_voicing", true));
	q.set_output_mean_period(r.boolean("output_mean_period", false));
	q.set_output_mean_f0(r.boolean("output_mean_f0", true));
	q.set_output_jitter_local(r.boolean("output_jitter_local", true));
	q.set_output_jitter_local_abs(r.boolean("output_jitter_local_abs", false));
	q.set_output_jitter_rap(r.boolean("output_jitter_rap", false));
	q.set_output_jitter_ppq5(r.boolean("output_jitter_ppq5", false));
	q.set_output_jitter_ddp(r.boolean("output_jitter_ddp", false));
	q.set_output_shimmer_local(r.boolean("output_shimmer_local", true));
	q.set_output_shimmer_local_db(r.boolean("output_shimmer_local_db", false));
	q.set_output_shimmer_apq3(r.boolean("output_shimmer_apq3", false));
	q.set_output_shimmer_apq5(r.boolean("output_shimmer_apq5", false));
	q.set_output_shimmer_apq11(r.boolean("output_shimmer_apq11", false));
	q.set_output_hnr(r.boolean("output_hnr", true));
	q.set_output_h1h2(r.boolean("output_h1h2", false));
	q.set_output_h1h2_corrected(r.boolean("output_h1h2_corrected", false));
	if (q.feature_count() == 0) r.fail("at least one voice quality measurement must be on");

	auto formant = Sound::default_harmonic_settings();
	q.set_max_formant(r.positive("max_formant", formant.max_formant));
	q.set_formant_window(r.positive("formant_window", formant.formant_window));
	q.set_lpc_order(r.integer("lpc_order", formant.lpc_order, 2, 50));
	parse_overrides(r, q, { "f0_min", f0_min }, { "f0_max", f0_max },
	                [&q](const String &value, double low, double high) {
		VoiceQualityQuery::LevelOverride o;
		o.f0_min = low;
		o.f0_max = high;
		q.set_override_level(value, o);
	});
}

// ── Construction ────────────────────────────────────────────────────────

int next_query_id()
{
	static int id = 0;
	return ++id;
}

Handle<Query> build_query(Isolate &iso, const Table &spec, const char *fn)
{
	SpecReader r{ iso, spec, fn, {} };

	Measure measure = Measure::Text;
	auto name = r.choice("measure", "text", { "text", "formants", "pitch", "intensity", "spectral_moments",
	                                          "voice_quality" });
	if (name == "formants") measure = Measure::Formants;
	else if (name == "pitch") measure = Measure::Pitch;
	else if (name == "intensity") measure = Measure::Intensity;
	else if (name == "spectral_moments") measure = Measure::SpectralMoments;
	else if (name == "voice_quality") measure = Measure::VoiceQuality;

	return guarded(iso, [&]() -> Handle<Query> {
		int id = next_query_id();
		Handle<Query> query;
		switch (measure)
		{
			case Measure::Formants:
			{
				auto q = Handle<FormantQuery>::make(nullptr, String());
				parse_common(r, *q, id);
				parse_formants(r, *q);
				query = q;
				break;
			}
			case Measure::Pitch:
			{
				auto q = Handle<PitchQuery>::make(nullptr, String());
				parse_common(r, *q, id);
				parse_pitch(r, *q);
				query = q;
				break;
			}
			case Measure::Intensity:
			{
				auto q = Handle<IntensityQuery>::make(nullptr, String());
				parse_common(r, *q, id);
				parse_intensity(r, *q);
				query = q;
				break;
			}
			case Measure::SpectralMoments:
			{
				auto q = Handle<SpectralMomentsQuery>::make(nullptr, String());
				parse_common(r, *q, id);
				parse_spectral_moments(r, *q);
				query = q;
				break;
			}
			case Measure::VoiceQuality:
			{
				auto q = Handle<VoiceQualityQuery>::make(nullptr, String());
				parse_common(r, *q, id);
				parse_voice_quality(r, *q);
				query = q;
				break;
			}
			default:
			{
				query = Handle<Query>::make(nullptr, String());
				parse_common(r, *query, id);
				break;
			}
		}
		r.check_unknown(measure);
		return query;
	});
}

// A concordance whose rows are given by a script: each row is an Event, or a list of events of the same annotation
// (one per target, as the constraints of a complex query). The text of a target is the whole label of its event.
Handle<Concordance> build_concordance(Isolate &iso, const List &rows, const Table &options)
{
	SpecReader r{iso, options, "create_concordance"};
	String label = r.string("label", String());
	int reference = r.integer("reference", 1, 1, 1000);
	bool duration = r.boolean("include_duration", false);
	bool duration_in_ms = r.boolean("duration_in_ms", false);
	Query::Context context;
	int length;
	parse_context(r, context, length);
	r.check_keys();

	intptr_t target_count = -1;
	Array<AutoMatch> matches;
	matches.reserve(rows.size());

	for (intptr_t i = 1; i <= rows.size(); i++)
	{
		auto row = rows.get(i);
		std::vector<Handle<ScriptEvent>> events;
		if (row.is<Handle<ScriptEvent>>())
		{
			events.push_back(row.to<Handle<ScriptEvent>>());
		}
		else if (row.is<List>())
		{
			auto items = row.to<List>();
			for (intptr_t k = 1; k <= items.size(); k++)
			{
				auto item = items.get(k);
				if (!item.is<Handle<ScriptEvent>>()) {
					r.fail(String::format("row %ld: item %ld is not an Event", (long) i, (long) k));
				}
				events.push_back(item.to<Handle<ScriptEvent>>());
			}
		}
		else
		{
			r.fail(String::format("row %ld: expected an Event or a list of events", (long) i));
		}

		auto n = (intptr_t) events.size();
		if (n == 0) r.fail(String::format("row %ld has no event", (long) i));
		if (target_count < 0)
		{
			target_count = n;
		}
		else if (n != target_count)
		{
			r.fail(String::format("row %ld has %ld event(s), but row 1 has %ld: all the rows must have the same number",
			                      (long) i, (long) n, (long) target_count));
		}

		auto &annot = events.front()->annotation;
		if (annot->path().empty()) {
			r.fail(String::format("row %ld: the annotation has no file yet (save it with write_as_native())", (long) i));
		}

		AutoMatch match;
		for (intptr_t k = 0; k < n; k++)
		{
			auto &e = *events[(size_t) k];
			if (e.annotation.get() != annot.get()) {
				r.fail(String::format("row %ld: the events of a row must belong to the same annotation", (long) i));
			}
			auto index = locate_event(e, "create_concordance"); // the annotation may have been edited since
			auto &event = annot->get_event(e.layer, index);
			auto target = std::make_unique<QueryMatch::Target>(event.start, event.end, event.text, e.layer, 0,
			                                                   k + 1 == reference);
			if (match) match->append(std::move(target));
			else match = std::make_unique<QueryMatch>(annot, std::move(target));
		}
		matches.append(std::move(match));
	}

	if (target_count < 0) target_count = 1; // no row
	if (reference > target_count) {
		r.fail(String::format("reference %d: the rows have only %ld event(s)", reference, (long) target_count));
	}

	auto conc = Handle<Concordance>::make(target_count, context, length, std::move(matches), nullptr);
	if (duration)
	{
		conc->set_has_duration(true);
		conc->set_duration_in_ms(duration_in_ms);
	}
	if (label.empty()) label = String::format("Concordance %d", Concordance::next_id());
	conc->set_label(label, false);
	Project::get()->add_temp_concordance(conc);

	return conc;
}

const char *stage_label(Query::Stage s)
{
	switch (s)
	{
		case Query::Stage::LoadingAnnotations: return "Loading annotations";
		case Query::Stage::Searching: return "Searching";
		case Query::Stage::LoadingSounds: return "Loading sounds";
		default: return "Measuring";
	}
}

} // namespace

void Query::initialize(Runtime &rt)
{
	rt.add_function("Query", [](Isolate &iso, const Table &spec) -> Handle<Query> {
		return build_query(iso, spec, "Query");
	});

	// Same as Query(spec), and added to the project's queries as an unsaved query, as create_dataset adds a dataset:
	// the user can then open it in the editor, change it and save it.
	rt.add_function("create_query", [](Isolate &iso, const Table &spec) -> Handle<Query> {
		auto query = build_query(iso, spec, "create_query");
		Project::get()->add_query(query);
		Project::updated();
		return query;
	});

	// Runs on the calling thread, as from the editor. A long run prints its progress, one line per stage and per
	// 10 %, once it has lasted two seconds: a quick query prints nothing.
	// A concordance whose rows are events chosen by the script, which can then add measurements with add_columns().
	// Options: label, reference, context, context_length, include_duration, duration_in_ms.
	rt.add_function("create_concordance", [](Isolate &iso, const List &rows) -> Handle<Concordance> {
		return guarded(iso, [&] { return build_concordance(iso, rows, Table()); });
	});

	rt.add_function("create_concordance", [](Isolate &iso, const List &rows, const Table &options) -> Handle<Concordance> {
		return guarded(iso, [&] { return build_concordance(iso, rows, options); });
	});

	// The script attached to the query, if any, is run afterwards, as from the editor.
	rt.add_function("run", [&rt](Isolate &iso, Query &query) -> Handle<Concordance> {
		using clock = std::chrono::steady_clock;
		auto start = clock::now();
		int last_stage = -1, last_decile = -1;

		ScopedConnection connection = query.query_progress.connect([&](Query::Stage stage, int current, int total) {
			if (total <= 0) return;
			if (clock::now() - start < std::chrono::seconds(2)) return;
			int decile = (int) ((10LL * current) / total);
			if ((int) stage == last_stage && decile == last_decile) return;
			last_stage = (int) stage;
			last_decile = decile;
			auto line = String::format("%s: %d %% (%d/%d)\n", stage_label(stage), decile * 10, current, total);
			iso.write_output(std::string_view(line.data(), line.size()));
		});

		return guarded(iso, [&] {
			if (query.constraint_count() == 0) throw error("run: the query has no search constraint");
			auto conc = query.execute();
			run_query_script(rt, query, conc);
			return conc;
		});
	});

	rt.add_function("save", [](Isolate &iso, Query &query) {
		guarded(iso, [&] {
			if (!query.has_path()) {
				throw error("save: the query has no file yet: give a path, e.g. save(query, \"vowels.phon-query\")");
			}
			query.set_content_modified(true);
			query.save();
			return 0;
		});
	});

	// Writes the query to `path` and, if it was not in the project yet, adds it to the project's queries.
	rt.add_function("save", [](Isolate &iso, Handle<Query> query, const String &path_arg) {
		guarded(iso, [&] {
			String path = path_arg;
			auto *project = Project::get();
			Project::interpolate(path, project->directory());
			if (!path.ends_with(".phon-query")) path.append(".phon-query");

			bool in_project = false;
			for (auto &q : project->get_queries()) {
				if (q.get() == query.get()) in_project = true;
			}
			if (!in_project && project->files().contains(path)) {
				throw error("save: \"%\" is already a file of the project", path);
			}

			query->set_path(path, true);
			query->set_content_modified(true);
			query->save();

			if (!in_project) project->add_query(query);
			project->register_file(path, query); // so that get_query(path) finds it
			Project::updated();
			return 0;
		});
	});

	rt.add_function("get_queries", []() -> List {
		List result;
		for (auto &q : Project::get()->get_queries()) {
			result.append(Variant::make(q));
		}
		return result;
	});

	rt.add_function("get_query", [](Isolate &iso, const String &path) -> Variant {
		auto &files = Project::get()->files();
		auto file = files.find(path);
		if (file == files.end()) {
			return Variant();
		}
		if (file->second->is<Query>()) {
			return Variant::make(handle_cast<Query>(file->second));
		}
		iso.raise(String::format("get_query: \"%s\" is not a query", path.data()), 0);
	});
}

} // namespace phonometrica
