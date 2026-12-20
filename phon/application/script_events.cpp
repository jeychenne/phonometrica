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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cmath>
#include <functional>
#include <phon/application/bindings.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script_events.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/sound.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/instance.hpp>
#include <phon/engine/vm/interpreter.hpp> // call_from_host(), stringify()

namespace phonometrica {

namespace {

// Set by a ColumnProgressScope: add_columns() reports its progress there instead of printing it.
std::function<void(intptr_t, intptr_t)> column_progress;

using namespace bindings;

Handle<ScriptEvent> make_event(const Handle<Annotation> &annot, intptr_t layer, intptr_t index)
{
	return Handle<ScriptEvent>::make(annot, layer, index, annot->get_event(layer, index));
}

// ── Equality of events ──────────────────────────────────────────

bool events_equal(const Cell *a, const Cell *b)
{
	auto &x = *box_value<ScriptEvent>(const_cast<Cell *>(a));
	auto &y = *box_value<ScriptEvent>(const_cast<Cell *>(b));

	return x.annotation.get() == y.annotation.get() && x.layer == y.layer && x.start == y.start && x.end == y.end;
}

// Consistent with events_equal(), for events used as the keys of a table or the elements of a set.
uint64_t hash_event(const Cell *c)
{
	auto &e = *box_value<ScriptEvent>(const_cast<Cell *>(c));
	uint64_t h = std::hash<const void *>()(e.annotation.get());
	h = h * 1000003u ^ (uint64_t) e.layer;
	h = h * 1000003u ^ std::hash<double>()(e.start);

	return h * 1000003u ^ std::hash<double>()(e.end);
}

String describe(const ScriptEvent &e)
{
	auto where = (e.start == e.end) ? String::format("%.4g s", e.start) : String::format("%.4g-%.4g s", e.start, e.end);

	return String::format("event \"%s\" (layer %ld, %s)", e.text.data(), (long) e.layer + 1, where.data());
}

// The text of an Event and of a QueryMatch for print() and string interpolation.
String event_to_string(const Cell *c)
{
	auto &e = *box_value<ScriptEvent>(const_cast<Cell *>(c));
	auto where = (e.start == e.end) ? String::format("%g s", e.start) : String::format("%g-%g s", e.start, e.end);

	return String::format("<Event \"%s\", layer %ld, %s>", e.text.data(), (long) e.layer + 1, where.data());
}

String match_to_string(const Cell *c)
{
	auto &m = *box_value<ScriptMatch>(const_cast<Cell *>(c));
	auto file = filesystem::base_name(m.annotation->path());
	String texts;
	for (auto &t : m.texts)
	{
		if (!texts.empty()) texts.append(", ");
		texts.append(String::format("\"%s\"", t.data()));
	}

	return String::format("<QueryMatch %s in %s>", texts.data(), file.data());
}

// ── Navigation ──────────────────────────────────────────────────

Variant neighbor(ScriptEvent &e, intptr_t offset, const char *fn)
{
	auto i = locate_event(e, fn) + offset;
	if (i < 0 || i >= e.annotation->layers()[e.layer].count()) {
		return Variant();
	}

	return Variant::make(make_event(e.annotation, e.layer, i));
}

// The events of a layer that have a part in common with the span from t1 to t2. An event that only touches the span (an
// interval that ends at t1 or starts at t2) is left out, but an instant at t1 or t2 is included. If t1 == t2, it is the
// interval that contains this time or starts there.
List events_between(const Handle<Annotation> &annot, intptr_t layer, double t1, double t2)
{
	List out;
	auto n = annot->layers()[layer].count();

	for (intptr_t i = 0; i < n; i++)
	{
		auto &e = annot->get_event(layer, i);
		if (e.start > t2) break;
		bool inside = e.is_instant() ? e.start >= t1 : (e.end > t1 && (e.start < t2 || e.start == t1));
		if (inside) out.append(Variant::make(make_event(annot, layer, i)));
	}

	return out;
}

// ── Matches ─────────────────────────────────────────────────────

Handle<ScriptMatch> make_match(Concordance &conc, QueryMatch &m)
{
	auto out = Handle<ScriptMatch>::make();
	out->annotation = m.annotation();
	auto &annot = *out->annotation;
	annot.open();
	auto ref = m.reference_index();
	out->reference = (ref > 0) ? ref - 1 : 0;

	for (intptr_t i = 1; i <= conc.target_count(); i++)
	{
		auto layer = m.get_layer(i); // 0-based, as stored
		double start = m.get_start_time(i), end = m.get_end_time(i);
		intptr_t k = -1;
		if (layer < annot.layer_count())
		{
			k = annot.get_event_index(layer, start);
			// If the start of an interval was moved since the query was run, it still contains the middle of the match.
			if (k < 0 && end > start) k = annot.get_event_at_time(layer, start + (end - start) / 2);
		}
		if (k >= 0) {
			out->targets.push_back(make_event(out->annotation, layer, k));
		}
		else {
			Event gone{ start, end, String() };
			out->targets.push_back(Handle<ScriptEvent>::make(out->annotation, layer, intptr_t(-1), gone));
		}
		out->texts.push_back(m.get_value(i));
	}

	return out;
}

// Rethrow an error of the script function with the row at which it occurred. The error keeps its trace, which leads to
// the line of the function.
[[noreturn]] void rethrow_with_row(const RuntimeError &e, const String &row)
{
	String message(e.message);
	message.append(" (in ");
	message.append(row);
	message.append(")");

	if (e.error.is_cell())
	{
		auto *cell = e.error.as_cell();
		if (is_a(get_class(cell->class_id()), error_class()))
		{
			// Slot 0 of an Error is its message (see make_error()).
			auto value = message.to_value();
			if (value.is_cell()) retain(value.as_cell());
			auto &slot = instance_fields(cell)[0];
			auto old = slot;
			slot = value;
			if (old.is_cell()) release(old.as_cell());
		}
	}
	RuntimeError out(std::move(message), e.line, e.error);
	out.frames = e.frames;
	throw out;
}

// The values that the function returned for one match: a List, a 1-D Array, or a single value if there is one column.
// Nothing (null) leaves all the columns empty.
std::vector<Variant> row_values(const Variant &result, intptr_t count)
{
	std::vector<Variant> out;

	if (result.is_null())
	{
		out.resize((size_t) count);
		return out;
	}
	if (result.is<List>())
	{
		auto lst = result.to<List>();
		for (intptr_t i = 1; i <= lst.size(); i++) out.push_back(lst.get(i));
	}
	else if (result.is<NumArray>())
	{
		NumArray a = result.to<NumArray>().contiguous();
		if (a.rank() != 1) throw error("the function must return a list of values, not an array with several dimensions");
		const double *d = a.data() + a.offset();
		for (intptr_t i = 0; i < a.size(); i++) out.push_back(Variant::make(d[i]));
	}
	else if (count == 1)
	{
		out.push_back(result);
	}
	else
	{
		throw error("the function must return a list of % values, one for each column", count);
	}
	if ((intptr_t) out.size() != count) {
		throw error("the function returned % value(s) for % column(s)", (intptr_t) out.size(), count);
	}

	return out;
}

bool is_numeric(const Variant &v)
{
	return v.is_null() || (v.is_number() && !v.is_bool());
}

// As add_column() does: a column is numeric if all its values are numbers or missing, and a text column otherwise.
Concordance::AuxColumn make_column(Isolate &iso, const String &name, const std::vector<Variant> &values)
{
	Concordance::AuxColumn col;
	col.header = name;
	bool numeric = true;
	for (auto &v : values) {
		if (!is_numeric(v)) { numeric = false; break; }
	}

	if (numeric)
	{
		col.type = Concordance::AuxColumnType::Numeric;
		for (auto &v : values) col.num_data.append(v.is_null() ? std::nan("") : v.to<double>());
	}
	else
	{
		col.type = Concordance::AuxColumnType::Text;
		for (auto &v : values) col.text_data.append(v.is_null() ? String() : stringify(iso, v.value()));
	}

	return col;
}

void add_columns(Isolate &iso, Concordance &conc, const List &names, const Variant &function)
{
	using clock = std::chrono::steady_clock;

	if (!is_closure(function.value()) && !is_native(function.value())) {
		throw error("add_columns: the third argument must be a function");
	}
	conc.open();

	// The names are checked before the function is called: measurements can take long.
	Array<String> headers;
	for (intptr_t i = 1; i <= names.size(); i++)
	{
		auto v = names.get(i);
		if (!v.is<String>()) throw error("add_columns: column names must be strings");
		headers.append(v.to<String>());
	}
	if (headers.empty()) throw error("add_columns: at least one column name is needed");
	conc.check_new_column_names(headers, "add_columns");

	const intptr_t n = conc.match_count();
	const intptr_t ncol = headers.size();
	std::vector<std::vector<Variant>> columns((size_t) ncol);
	for (auto &c : columns) c.reserve((size_t) n);

	// As run(): progress is printed, one line per 10 %, once the work has lasted two seconds.
	auto start = clock::now();
	int last_decile = -1;

	for (intptr_t i = 0; i < n; i++)
	{
		// Lets the interface process its events and stop the script, as at each turn of a loop in a script.
		iso.safepoint(0);

		if (conc.match_count() != n) {
			throw error("add_columns: the function must not add or remove rows");
		}
		int decile = int((10 * i) / n);
		if (column_progress)
		{
			column_progress(i, n);
		}
		else if (decile != last_decile && clock::now() - start >= std::chrono::seconds(2))
		{
			last_decile = decile;
			auto line = String::format("Adding columns: %d %% (%ld/%ld)\n", decile * 10, (long) i, (long) n);
			iso.write_output(std::string_view(line.data(), line.size()));
		}

		auto row = conc.first_row_for_match(i);
		auto match = make_match(conc, conc.get_match(row));
		auto &target = *match->targets[(size_t) match->reference];
		auto where = [&]() {
			return String::format("row %ld: %s, %.4g s", (long) row + 1, filesystem::base_name(match->annotation->path()).data(),
			                      target.start);
		};
		try
		{
			auto arg = Variant::make(match);
			Value args[1] = { arg.value() };
			auto result = Variant::adopt(call_from_host(iso, function.value(), args, 1));
			auto values = row_values(result, ncol);
			for (size_t j = 0; j < columns.size(); j++) columns[j].push_back(std::move(values[j]));
		}
		catch (RuntimeError &e)
		{
			if (e.message.starts_with("[Interrupt]")) throw;
			rethrow_with_row(e, where());
		}
		catch (std::exception &e)
		{
			throw error("add_columns: % (in %)", e.what(), where());
		}
	}

	Array<Concordance::AuxColumn> added;
	for (intptr_t j = 0; j < ncol; j++) {
		added.append(make_column(iso, headers[j], columns[(size_t) j]));
	}
	conc.append_aux_columns(std::move(added)); // one value per match, whatever the layout
	Project::updated();
}

Variant sound_of(const Handle<Annotation> &annot)
{
	annot->open();

	return annot->has_sound() ? Variant::make(annot->sound()) : Variant();
}

} // namespace

intptr_t locate_event(ScriptEvent &e, const char *fn)
{
	auto &annot = *e.annotation;
	annot.open();

	if (e.layer < annot.layer_count())
	{
		auto &layer = annot.layers()[e.layer];
		if (e.index >= 0 && e.index < layer.count() && annot.get_event(e.layer, e.index).start == e.start) {
			return e.index;
		}
		auto i = layer.get_event_index(e.start);
		if (i >= 0) return i;
	}
	throw error("%: the % is no longer in the annotation", fn, describe(e));
}

void register_script_event_classes(Runtime &rt)
{
	Class *object = rt.get_class("Object");
	Class *event_type = rt.add_class<ScriptEvent>("Event", object);
	event_type->equals = &events_equal;
	event_type->hash = &hash_event;
	event_type->to_string = &event_to_string;
	Class *match_type = rt.add_class<ScriptMatch>("QueryMatch", object);
	match_type->to_string = &match_to_string;
}

ColumnProgressScope::ColumnProgressScope(std::function<void(intptr_t, intptr_t)> report) :
	m_previous(std::move(column_progress))
{
	column_progress = std::move(report);
}

ColumnProgressScope::~ColumnProgressScope()
{
	column_progress = std::move(m_previous);
}

void run_concordance_script(Runtime &rt, const String &path, const Handle<Concordance> &conc)
{
	if (!filesystem::is_file(path)) {
		throw error("The script cannot be found: %", path);
	}
	conc->open();
	const intptr_t columns = conc->aux_stored_count();

	try
	{
		rt.run_file(path, {}, { { String("concordance"), Variant::make(conc) } });
	}
	catch (...)
	{
		// The columns of an add_columns() call are added all at once, but a script can call it several times.
		while (conc->aux_stored_count() > columns) {
			conc->remove_aux_column(conc->aux_stored_count() - 1);
		}
		throw;
	}
}

void run_query_script(Runtime &rt, const Query &query, const Handle<Concordance> &conc)
{
	const auto &path = query.script_path();
	if (path.empty()) return;
	if (!filesystem::is_file(path)) {
		throw error("The script of the query \"%\" cannot be found: %", query.label(), path);
	}
	run_concordance_script(rt, path, conc);
}

void initialize_script_events(Runtime &rt)
{
	// ── Events ──────────────────────────────────────────────────

	rt.add_field<ScriptEvent>("annotation", [](const ScriptEvent &e) -> Handle<Annotation> { return e.annotation; });
	rt.add_field<ScriptEvent>("layer", [](const ScriptEvent &e) -> intptr_t { return e.layer + 1; });
	rt.add_field<ScriptEvent>("index", [](const ScriptEvent &e) -> intptr_t { return e.index + 1; });
	rt.add_field<ScriptEvent>("start_time", [](const ScriptEvent &e) -> double { return e.start; });
	rt.add_field<ScriptEvent>("end_time", [](const ScriptEvent &e) -> double { return e.end; });
	rt.add_field<ScriptEvent>("text", [](const ScriptEvent &e) -> String { return e.text; });

	// get_event(annot, layer, index): an event given by its number, from the end if it is negative.
	rt.add_function("get_event", [](Isolate &iso, Handle<Annotation> annot, const Variant &layer, intptr_t index) -> Handle<ScriptEvent> {
		auto l = script_layer_index(iso, *annot, layer);
		auto n = annot->layers()[l].count();
		if (index == 0 || index > n || index < -n) {
			iso.raise(String::format("[Index error] event %ld does not exist on layer %s (it has %ld events)",
			                         (long) index, script_layer_name(layer).data(), (long) n), 0);
		}
		return make_event(annot, l, index > 0 ? index - 1 : n + index);
	});

	// get_events(annot, layer [, t1, t2]): all the events of a layer, or those between two times (see events_between()).
	rt.add_function("get_events", [](Isolate &iso, Handle<Annotation> annot, const Variant &layer) -> List {
		auto l = script_layer_index(iso, *annot, layer);
		List out;
		for (intptr_t i = 0; i < annot->layers()[l].count(); i++) {
			out.append(Variant::make(make_event(annot, l, i)));
		}
		return out;
	});
	rt.add_function("get_events", [](Isolate &iso, Handle<Annotation> annot, const Variant &layer, double t1, double t2) -> List {
		auto l = script_layer_index(iso, *annot, layer);
		return guarded(iso, [&] {
			if (!(t1 <= t2)) throw error("get_events: the start time (%) must not be after the end time (%)", t1, t2);
			return events_between(annot, l, t1, t2);
		});
	});

	// The neighbors of an event on its layer; null at either end of the layer.
	rt.add_function("get_previous", [](Isolate &iso, ScriptEvent &e) -> Variant {
		return guarded(iso, [&] { return neighbor(e, -1, "get_previous"); });
	});
	rt.add_function("get_next", [](Isolate &iso, ScriptEvent &e) -> Variant {
		return guarded(iso, [&] { return neighbor(e, 1, "get_next"); });
	});

	// ── Matches ─────────────────────────────────────────────────

	rt.add_field<ScriptMatch>("annotation", [](const ScriptMatch &m) -> Handle<Annotation> { return m.annotation; });
	rt.add_field<ScriptMatch>("sound", [](const ScriptMatch &m) -> Variant { return sound_of(m.annotation); });
	rt.add_field<ScriptMatch>("target", [](const ScriptMatch &m) -> Handle<ScriptEvent> {
		return m.targets[(size_t) m.reference];
	});
	rt.add_field<ScriptMatch>("targets", [](const ScriptMatch &m) -> List {
		List out;
		for (auto &t : m.targets) out.append(Variant::make(t));
		return out;
	});
	rt.add_field<ScriptMatch>("text", [](const ScriptMatch &m) -> String { return m.texts[(size_t) m.reference]; });
	rt.add_field<ScriptMatch>("texts", [](const ScriptMatch &m) -> List {
		List out;
		for (auto &t : m.texts) out.append(Variant::make(t));
		return out;
	});

	// get_match(conc, row): the match of a row. In the long layout, a row is a point of a match: its match is returned.
	rt.add_function("get_match", [](Isolate &iso, Concordance &conc, intptr_t row) -> Handle<ScriptMatch> {
		return guarded(iso, [&] {
			conc.open();
			auto n = conc.row_count();
			if (row == 0 || row > n || row < -n) throw error("get_match: row % is out of range (the table has % rows)", row, n);
			return make_match(conc, conc.get_match(row > 0 ? row - 1 : n + row));
		});
	});

	// add_columns(conc, names, f): f is called with the match of each row and returns the values of the new columns. All
	// the columns are added once the last match is done, or none if there is an error.
	rt.add_function("add_columns", [](Isolate &iso, Concordance &conc, const List &names, const Variant &f) {
		guarded(iso, [&] { add_columns(iso, conc, names, f); return 0; });
	});
}

} // namespace phonometrica
