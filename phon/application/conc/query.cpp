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
 * Created: 01/02/2021                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/conc/query_pool.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/xml.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

Query::Query(Directory *parent, String path) :
		Document(parent, std::move(path))
{
	if (!m_path.empty()) {
		load();
	}
}

void Query::add_metaconstraint(AutoMetaConstraint m, bool mutate)
{
	m_metaconstraints.append(std::move(m));
	if (mutate) m_content_modified = true;
}

void Query::add_constraint(Constraint c, bool mutate)
{
	m_constraints.append(std::move(c));
	if (mutate) m_content_modified = true;
}

Array<Handle<Annotation>> Query::filter_annotations(Array<Handle<Annotation>> candidates) const
{
	if (m_metaconstraints.empty()) {
		return candidates;
	}
	Array<Handle<Annotation>> result;

	for (auto &candidate : candidates)
	{
		if (filter_metadata(candidate.get())) {
			result.append(std::move(candidate));
		}
	}

	return result;
}

bool Query::filter_metadata(const Document *file) const
{
	// Reject files that do not satisfy all the constraints.
	for (auto &constraint : m_metaconstraints)
	{
		if (!constraint->filter(file)) {
			return false;
		}
	}

	return true;
}

String Query::label() const
{
	return m_label;
}

String Query::browser_label() const
{
	return m_label;
}

void Query::set_label(String value, bool mutate)
{
	m_label = std::move(value);
	if (mutate) m_content_modified = true;
}

void Query::set_selection(Array<Handle<Annotation>> files)
{
	selected_annotations = std::move(files);
	m_content_modified = true;
}

void Query::clear()
{
	m_metaconstraints.clear();
	m_constraints.clear();
	selected_annotations.clear();
	m_label = String();
	m_protocol_source = ProtocolSource();
	m_content_modified = true;
}


void Query::load()
{
	xml_document doc;
	xml_node root;
	using str = std::string_view;

	try
	{
		root = read_xml(doc, m_path);
	}
	catch (...)
	{
		throw error("Cannot open text query \"%\"", m_path);
	}

	if (root.name() != str("Phonometrica")) {
		throw error("Invalid XML project root in %", m_path);
	}

	auto attr = root.attribute("class");

	if (!attr || class_name() != attr.as_string()) {
		throw error("Expected a text query, got a % file instead", attr.as_string());
	}

	attr = root.attribute("label");
	if (attr) {
		set_label(attr.value(), false);
	}
	else {
		set_label(filesystem::base_name(m_path), false);
	}

	// Made with a coding protocol: its name, its file, and the values checked in its fields, as "0110,010" (one
	// group of 0s and 1s per field).
	m_protocol_source = ProtocolSource();
	if (auto protocol = root.attribute("protocol"))
	{
		m_protocol_source.name = protocol.value();
		m_protocol_source.path = root.attribute("protocol_path").value();
		std::vector<bool> field;
		for (const char *c = root.attribute("protocol_fields").value(); ; c++)
		{
			if (*c == '0' || *c == '1')
			{
				field.push_back(*c == '1');
			}
			else if (*c == ',' || *c == '\0')
			{
				m_protocol_source.fields.push_back(std::move(field));
				field.clear();
				if (*c == '\0') break;
			}
		}
	}

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Metadata"))
		{
			metadata_from_xml(node);
		}
		else if (node.name() == str("MetaConstraints"))
		{
			parse_metaconstraints_from_xml(node);
		}
		else if (node.name() == str("Constraints"))
		{
			parse_constraints_from_xml(node);
		}
		else if (node.name() == str("Options"))
		{
			parse_options_from_xml(node);
		}
		else
		{
			throw error("Invalid node in text query: %", node.name());
		}
	}

	m_loaded = true;
}

void Query::parse_metaconstraints_from_xml(xml_node root)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Description"))
		{
			auto attr = node.attribute("operator");
			auto op = DescMetaConstraint::name_to_op(attr.value());
			String value = node.text().get();
			add_metaconstraint(std::make_shared<DescMetaConstraint>(op, std::move(value)), false);
		}
		else if (node.name() == str("FileSelection"))
		{
			for (auto subnode = node.first_child(); subnode; subnode = subnode.next_sibling())
			{
				if (subnode.name() != str("File")) {
					throw error("Invalid XML node in text query file selection");
				}
				String path = subnode.text().get();
				auto vfile = Project::get()->get(path);
				auto annot = handle_cast<Annotation>(vfile);

				if (!annot) {
					throw error("Invalid annotation in text query file selection");
				}
				selected_annotations.append(std::move(annot));
			}
		}
		else if (node.name() == str("Property"))
		{
			auto cat_attr = node.attribute("category");
			if (!cat_attr) {
				throw error("Missing category in text query property");
			}
			String category = cat_attr.value();
			auto type_attr = node.attribute("type");
			if (!type_attr) {
				throw error("Missing type in text query property");
			}
			if (type_attr.value() == str("text"))
			{
				Array<String> values;
				for (auto subnode = node.first_child(); subnode; subnode = subnode.next_sibling())
				{
					if (subnode.name() != str("Value")) {
						throw error("Expected a Value node in text property");
					}
					values.append(subnode.text().get());
				}
				m_metaconstraints.append(std::make_unique<TextMetaConstraint>(category, std::move(values)));
			}
			else if (type_attr.value() == str("numeric"))
			{
				auto op_node = node.attribute("operator");
				auto op = NumericMetaConstraint::name_to_op(op_node.value());
				auto value = std::make_pair<double,double>(0, 0);

				auto first_node = node.first_child();
				if (!first_node || first_node.name() != str("Value")) {
					throw error("Expected a Value node in numeric property");
				}
				String first_value = first_node.text().get();
				bool ok;
				value.first = first_value.to_float(&ok);
				if (!ok) {
					throw error("Invalid numeric value in numeric property");
				}
				if (NumericMetaConstraint::is_range(op))
				{
					auto second_node = first_node.next_sibling();
					if (!second_node || second_node.name() != str("Value")) {
						throw error("Expected a second Value node in numeric property with range operator");
					}
					String second_value = second_node.text().get();
					value.second = second_value.to_float(&ok);
					if (!ok) {
						throw error("Invalid numeric value in numeric property");
					}
				}
				m_metaconstraints.append(std::make_unique<NumericMetaConstraint>(category, op, value));
			}
			else if (type_attr.value() == str("boolean"))
			{
				auto subnode = node.first_child();
				if (!subnode || subnode.name() != str("Value")) {
					throw error("Expected a Value node in Boolean property");
				}
				bool value = subnode.text().as_bool();
				m_metaconstraints.append(std::make_unique<BooleanMetaConstraint>(category, value));
			}
			else
			{
				throw error("Invalid property type in text query: %", node.name());
			}
		}
		else
		{
			throw error("Invalid metaconstraint in text query: %", node.name());
		}
	}
}

void Query::parse_constraints_from_xml(xml_node root)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() != str("Constraint"))
		{
			throw error("Expected a Constraint node in text query, got: %", node.name());
		}

		auto op_attr = node.attribute("operator");
		if (!op_attr) {
			throw error("Missing operator in Constraint node");
		}
		auto rel = Constraint::name_to_relation(op_attr.value());
		Constraint::Operator op = Constraint::Operator::None;
		int layer_index = -1;
		bool case_sensitive = false;
		String layer_pattern, target;

		for (auto subnode = node.first_child(); subnode; subnode = subnode.next_sibling())
		{
			if (subnode.name() == str("Layer"))
			{
				auto attr = subnode.attribute("type");
				if (!attr) {
					throw error("Missing type attribute in Layer node");
				}
				if (attr.value() == str("index"))
				{
					String text = subnode.text().get();
					bool ok;
					layer_index = text.to_int(&ok);
					if (!ok) {
						throw error("Invalid index layer_index in Constraint node");
					}
				}
				else
				{
					layer_pattern = subnode.text().get();
				}
			}
			else if (subnode.name() == str("Target"))
			{
				auto attr = subnode.attribute("operator");
				if (!attr) {
					throw error("Missing attribute 'operator' in Target node");
				}
				op = Constraint::name_to_operator(attr.value());

				attr = subnode.attribute("case_sensitive");
				if (!attr) {
					throw error("Missing attribute 'case_sensitive' in Target Node");
				}
				case_sensitive = attr.value() == str("true");

				target = subnode.text().get();
			}
			else
			{
				throw error("Invalid Constraint subnode in text query: %", subnode.name());
			}
		}

		Constraint c;
		c.case_sensitive = case_sensitive;
		c.op = op;
		c.relation = rel;
		c.layer_index = layer_index;
		c.layer_pattern = layer_pattern;
		c.target = target;
		m_constraints.append(std::move(c));
	}
}

void Query::write()
{
	xml_document doc;

	auto root = doc.append_child("Phonometrica");
	auto attr = root.append_attribute("class");
	attr.set_value(class_name().data());
	attr = root.append_attribute("label");
	attr.set_value(m_label.data());

	if (!m_protocol_source.empty())
	{
		std::string fields;
		for (size_t i = 0; i < m_protocol_source.fields.size(); i++)
		{
			if (i > 0) fields += ',';
			for (bool on : m_protocol_source.fields[i]) fields += on ? '1' : '0';
		}
		root.append_attribute("protocol").set_value(m_protocol_source.name.data());
		root.append_attribute("protocol_path").set_value(m_protocol_source.path.data());
		root.append_attribute("protocol_fields").set_value(fields.c_str());
	}
	auto metadata_node = root.append_child("Metadata");
	metadata_to_xml(metadata_node);

	auto meta_node = root.append_child("MetaConstraints");
	auto file_sel_node = meta_node.append_child("FileSelection");
	for (auto &file : selected_annotations)
	{
		add_data_node(file_sel_node, "File", file->path());
	}
	for (auto &mc : m_metaconstraints)
	{
		mc->to_xml(meta_node);
	}

	// Options
	auto option_node = root.append_child("Options");
	auto ctx_node = option_node.append_child("Context");
	auto type_attr = ctx_node.append_attribute("type");
	ctx_node.append_attribute("ref").set_value(m_ref_constraint);
	switch (m_context)
	{
		case Context::Labels:
		{
			type_attr.set_value("labels");
		} break;
		case Context::KWIC:
		{
			type_attr.set_value("kwic");
			ctx_node.append_attribute("length").set_value(m_context_length);
		} break;
		case Context::WithinEvent:
		{
			type_attr.set_value("event");
		} break;
		default:
			type_attr.set_value("none");
	}

	if (m_include_duration) {
		auto dur_node = option_node.append_child("Duration");
		dur_node.append_attribute("enabled").set_value(true);
		dur_node.append_attribute("unit").set_value(m_duration_in_ms ? "ms" : "s");
	}
	write_script_option(option_node);

	// Constraints
	auto data_node = root.append_child("Constraints");
	for (auto &constraint : m_constraints)
	{
		constraint.to_xml(data_node);
	}

	write_xml(doc, m_path);
}

void Query::write_script_option(xml_node options) const
{
	if (m_script_path.empty()) return;
	String path = m_script_path;
	if (auto *project = Project::get()) {
		Project::compress(path, project->directory());
	}
	options.append_child("Script").append_attribute("path").set_value(path.data());
}

int Query::context_length() const
{
	return m_context_length;
}

void Query::set_context_length(int context_length)
{
	m_context_length = context_length;
}

Query::Context Query::context() const
{
	return m_context;
}

void Query::set_context(Query::Context context)
{
	m_context = context;
}

int Query::reference_constraint() const
{
	return m_ref_constraint;
}

void Query::set_reference_constraint(int value)
{
	m_ref_constraint = value;
}

void Query::parse_options_from_xml(xml_node root)
{
	using str = std::string_view;

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == str("Context"))
		{
			auto type_attr = node.attribute("type");
			if (!type_attr) {
				throw error("Missing type attribute in Context node");
			}
			auto type = str(type_attr.value());

			// Reference constraint: always read if present (new format writes it
			// for all context types; old format only wrote it for labels/kwic).
			auto ref_attr = node.attribute("ref");
			if (ref_attr)
			{
				String text = ref_attr.value();
				bool ok;
				m_ref_constraint = (int) text.to_int(&ok);
				if (!ok || m_ref_constraint < 0) {
					throw error("Invalid index for reference constraint in Context node: %", text);
				}
			}

			if (type == str("none"))
			{
				m_context = Context::None;
			}
			else if (type == str("kwic"))
			{
				auto len_attr = node.attribute("length");
				if (!len_attr) {
					throw error("Missing length attribute in Context node");
				}
				String text = len_attr.value();
				bool ok;
				m_context_length = (int) text.to_int(&ok);
				if (!ok || m_context_length < 0) {
					throw error("Invalid length in Context node: %", text);
				}
				m_context = Context::KWIC;
			}
			else if (type == str("labels"))
			{
				m_context = Context::Labels;
			}
			else if (type == str("event"))
			{
				m_context = Context::WithinEvent;
			}
			else
			{
				throw error("Invalid type in Context node: %", type);
			}
		}
		else if (node.name() == str("Duration"))
		{
			auto attr = node.attribute("enabled");
			m_include_duration = attr && attr.as_bool();
			auto unit_attr = node.attribute("unit");
			m_duration_in_ms = unit_attr && unit_attr.value() == str("ms");
		}
		else if (node.name() == str("Script"))
		{
			// Relative to the project's folder if the script is inside it, so that the project can be moved.
			String path = node.attribute("path").value();
			if (auto *project = Project::get(); project && !path.empty()) {
				Project::interpolate(path, project->directory());
			}
			m_script_path = path;
		}
		else
		{
			throw error("Invalid option in text query: %", node.name());
		}

	}
}

Handle<Query> Query::copy() const
{
	auto copy = Handle<Query>::make(this->parent(), String());
	copy->m_constraints = m_constraints;
	copy->m_metaconstraints = m_metaconstraints;
	copy->selected_annotations = selected_annotations;
	copy->m_label = m_label;

	copy->m_context = m_context;
	copy->m_context_length = m_context_length;
	copy->m_ref_constraint = m_ref_constraint;
	copy->m_include_duration = m_include_duration;
	copy->m_duration_in_ms = m_duration_in_ms;
	copy->m_script_path = m_script_path;
	copy->m_protocol_source = m_protocol_source;
	copy->m_content_modified = true;

	return copy;
}

Handle<Concordance> Query::execute()
{
	auto conc = Handle<Concordance>::make(m_constraints.size(), m_context, m_context_length, search(), nullptr);
	if (m_include_duration) {
		conc->set_has_duration(true);
		conc->set_duration_in_ms(m_duration_in_ms);
	}
	auto label = this->label();
	if (label.starts_with("Query ")) {
		label = String::format("Concordance %d", Concordance::next_id());
	}
	conc->set_label(label, false);
	Project::get()->add_temp_concordance(conc);

	return conc;
}

Array<AutoMatch> Query::search()
{
	// A query object outlives a run and can be executed again, so a cancellation from a
	// previous run must not abort this one before it starts.
	m_cancel_requested.store(false, std::memory_order_relaxed);

	auto annotations = resolve_annotations();

	if (!load_annotations(annotations)) {
		return Array<AutoMatch>();
	}

	auto matches = search_annotations(annotations);

	// A query that measures audio needs the sound files behind its matches. Loading them is
	// part of the front half of the run rather than of the measurement loop, so that all file
	// reading happens here, on the calling thread.
	if (!is_text_query()) {
		load_sounds(matches);
	}

	return matches;
}

Array<Handle<Annotation>> Query::resolve_annotations() const
{
	auto tmp = selected_annotations.empty() ? Project::get()->get_annotations() : selected_annotations;

	return filter_annotations(std::move(tmp));
}

bool Query::load_annotations(const Array<Handle<Annotation>> &annotations)
{
	// Progress is reported before each file rather than after it. The query holds the GUI thread
	// for its whole run, so this callback is the only chance the interface gets to repaint and to
	// notice a click on Cancel; reporting first means that chance comes before the slow part of
	// the iteration, not after it.
	int count = (int) annotations.size(), t = 0;

	for (auto &annot : annotations)
	{
		query_progress(Stage::LoadingAnnotations, t++, count);
		if (m_cancel_requested.load(std::memory_order_relaxed)) {
			return false;
		}
		try
		{
			annot->open();
		}
		catch (std::exception &e)
		{
			throw error("error in annotation %: %", annot->path(), e.what());
		}
	}
	query_progress(Stage::LoadingAnnotations, count, count);

	return true;
}

bool Query::load_sounds(const Array<AutoMatch> &matches)
{
	// Collect the distinct sounds first, so the progress bar has a meaningful total. Matches
	// arrive grouped by annotation, but a set is used anyway: two annotations may be bound to
	// the same sound file. An annotation with no sound is skipped — measuring it will fail and
	// fill the row with NaN, which is the behaviour it already had.
	Array<Handle<Sound>> sounds;
	std::unordered_set<const Sound *> seen;

	// Sounds that are already loaded (an open view, an earlier query) are skipped: there is nothing to read, and a
	// worker must not touch a sound that the GUI may be using.
	for (auto &m : matches)
	{
		auto &sound = m->annotation()->sound();
		if (sound && !sound->loaded() && seen.insert(sound.get()).second) {
			sounds.append(sound);
		}
	}

	int count = (int) sounds.size(), t = 0;

	// Decoding dominates (FLAC above all), not the disk, so this scales with the number of cores: about 6x with 8
	// workers on a real corpus.
	if (use_parallel(count)) {
		return load_sounds_in_parallel(sounds);
	}

	for (auto &sound : sounds)
	{
		query_progress(Stage::LoadingSounds, t++, count);
		if (m_cancel_requested.load(std::memory_order_relaxed)) {
			return false;
		}
		try
		{
			sound->open();
		}
		catch (std::exception &e)
		{
			throw error("error in sound file %: %", sound->path(), e.what());
		}
	}
	query_progress(Stage::LoadingSounds, count, count);

	return true;
}

bool Query::load_sounds_in_parallel(const Array<Handle<Sound>> &sounds)
{
	intptr_t n = sounds.size();

	// Each worker opens distinct sounds, quietly: Sound::load's progress signals are for the GUI thread. The Handles
	// stay in `sounds`, owned by this thread: workers only use the raw pointers.
	QueryPool::get().run(n,
		[&](intptr_t i) {
			if (m_cancel_requested.load(std::memory_order_relaxed)) {
				return;
			}
			auto *sound = sounds[i].get();
			try
			{
				sound->open_quietly();
			}
			catch (std::exception &e)
			{
				// As in the serial loop. The pool keeps the lowest-indexed failure and rethrows it on this thread.
				throw error("error in sound file %: %", sound->path(), e.what());
			}
		},
		// Reported from the submitting thread only (see the note in search_annotations_in_parallel).
		[&](intptr_t finished) {
			query_progress(Stage::LoadingSounds, (int) finished, (int) n);
		});

	if (m_cancel_requested.load(std::memory_order_relaxed)) {
		return false;
	}
	query_progress(Stage::LoadingSounds, (int) n, (int) n);

	return true;
}

Array<AutoMatch> Query::search_annotations(const Array<Handle<Annotation>> &annotations)
{
	// Compiling also freezes the constraints' pattern strings, which is what makes them safe to
	// share with the workers below, so it must happen before either scan starts.
	for (auto &c : m_constraints) {
		c.compile();
	}

	if (use_parallel(annotations.size())) {
		return search_annotations_in_parallel(annotations);
	}

	return search_annotations_serially(annotations);
}

void Query::freeze_match_metadata(const Array<AutoMatch> &matches)
{
	// Measurement reads each annotation's metadata (the per-property parameter overrides), and
	// reading a property copies Strings out of it — both the value and the category. Freeze them
	// here, once, while this is still the only thread: several matches from one annotation are
	// measured at the same time and would otherwise race on the same cells. Idempotent, and
	// properties do not change during a run.
	std::unordered_set<const Document *> seen;

	for (auto &m : matches)
	{
		auto *annot = m->annotation().get();
		if (seen.insert(annot).second) {
			annot->freeze_properties();
		}
	}
}

void Query::measure_matches(Array<AutoMatch> &matches, const std::function<void(QueryMatch &)> &measure_one)
{
	intptr_t n = matches.size();

	if (!use_parallel(n))
	{
		for (intptr_t i = 0; i < n; i++)
		{
			query_progress(Stage::Measuring, (int) i, (int) n);
			if (m_cancel_requested.load(std::memory_order_relaxed)) {
				return;
			}
			measure_one(*matches[i]);
		}
		query_progress(Stage::Measuring, (int) n, (int) n);
		return;
	}

	freeze_match_metadata(matches);

	// No buckets here, unlike the scan: each match already owns the row it writes, so the results
	// stay in order however the work is scheduled.
	QueryPool::get().run(n,
		[&](intptr_t i) {
			if (m_cancel_requested.load(std::memory_order_relaxed)) {
				return;
			}
			measure_one(*matches[i]);
		},
		// Reported from the submitting thread only — see the note in the parallel scan about
		// what a front end may do from here.
		[&](intptr_t finished) {
			query_progress(Stage::Measuring, (int) finished, (int) n);
		});
}

void Query::step_grid(double t1, double t2, double step, intptr_t &n, double &t0)
{
	double dur = t2 - t1;
	if (step <= 0 || dur <= 0)
	{
		n = 1;
		t0 = (t1 + t2) / 2;
		return;
	}
	// Small tolerance so that e.g. 0.1 / 0.01 gives 10 points rather than 9 because of rounding.
	n = std::max<intptr_t>(1, intptr_t(std::floor(dur / step + 1e-6)));
	t0 = t1 + (dur - double(n - 1) * step) / 2;
}

std::pair<double,double> Query::match_interval(const QueryMatch &match)
{
	auto *target = match.reference_target();
	if (!target) {
		target = match.get(1);
	}
	return { target->start_time, target->end_time };
}

void Query::fill_missing_step(QueryMatch &match, double step, int fields_per_point, int tail_count)
{
	intptr_t npoints = 1;
	double t0 = std::nan("");
	try
	{
		auto [t1, t2] = match_interval(match);
		step_grid(t1, t2, step, npoints, t0);
	}
	catch (std::exception &)
	{
		// Keep a single NaN point.
	}
	auto &meas = match.measurements;
	meas.assign(npoints * fields_per_point + tail_count, std::nan(""));
	meas.push_back(t0);
}

bool Query::use_parallel(intptr_t count)
{
	bool enabled = true;
	intptr_t threshold = 8;
	try
	{
		enabled = Settings::get_boolean("query", "parallel");
		threshold = Settings::get_int("query", "parallel_threshold");
	}
	catch (...)
	{
		// No settings (a headless tool, or an older profile): keep the defaults above.
	}

	if (!enabled || count < threshold) {
		return false;
	}

	QueryPool::get().apply_settings();

	return QueryPool::get().worker_count() > 0;
}

Array<AutoMatch> Query::search_annotations_in_parallel(const Array<Handle<Annotation>> &annotations)
{
	intptr_t n = annotations.size();

	// One bucket per annotation. Workers finish in whatever order the scheduler produces, but the
	// buckets are concatenated by index below, so the concordance is byte-for-byte what the serial
	// scan would have built.
	std::vector<Array<AutoMatch>> buckets((size_t) n);

	QueryPool::get().run(n,
		[&](intptr_t i) {
			if (m_cancel_requested.load(std::memory_order_relaxed)) {
				return;
			}
			try
			{
				buckets[(size_t) i] = search_annotation(annotations[i]);
			}
			catch (std::exception &e)
			{
				// Wrapped here, on the worker, exactly as the serial scan wraps it. The pool keeps
				// the lowest-indexed failure and rethrows it on the calling thread.
				throw error("error in annotation %: %", annotations[i]->path(), e.what());
			}
		},
		// Reported from the submitting thread, never from a worker, so a Qt front end can repaint
		// from here.
		//
		// What that front end may do from this callback is limited, and the limit is not obvious.
		// Refcounts on this engine are non-atomic unless a cell has been frozen, so while the
		// workers run, the submitting thread must not copy a Handle to anything they touch — above
		// all the annotations themselves, which each match retains. Repainting the file manager is
		// fine as things stand, because the project model addresses elements through raw pointers
		// and only ever copies their label strings, which no worker reads. Anything that took a
		// Handle<Annotation> on a paint path would break that, quietly.
		[&](intptr_t finished) {
			query_progress(Stage::Searching, (int) finished, (int) n);
		});

	intptr_t total = 0;
	for (auto &bucket : buckets) {
		total += bucket.size();
	}

	Array<AutoMatch> result;
	result.reserve(total);
	for (auto &bucket : buckets)
	{
		for (auto &m : bucket) {
			result.append(std::move(m));
		}
	}

	return result;
}

Array<AutoMatch> Query::search_annotations_serially(const Array<Handle<Annotation>> &annotations)
{
	Array<AutoMatch> result;

	int count = (int) annotations.size(), t = 0;

#ifdef PHON_TIMING
	auto first_time = clock();
#endif

	for (auto &annot : annotations)
	{
		query_progress(Stage::Searching, t++, count);
		if (m_cancel_requested.load(std::memory_order_relaxed)) {
			return result;
		}
		try
		{
			auto matches = search_annotation(annot);

			result.reserve(result.size() + matches.size());
			for (auto &m : matches) {
				result.append(std::move(m));
			}
		}
		catch (std::exception &e)
		{
			throw error("error in annotation %: %", annot->path(), e.what());
		}
	}
	query_progress(Stage::Searching, count, count);

#ifdef PHON_TIMING
	auto last_time = clock();
	auto total = double(last_time-first_time) * 1000 / CLOCKS_PER_SEC;
	std::cerr << "Total search time for " << annotations.size() << " annotations: " << total << " ms\n";
	std::cerr << "Average per annotation: " << (total/annotations.size()) << " ms\n";
#endif

	return result;
}

Array<AutoMatch> Query::search_annotation(const Handle<Annotation> &annot) const
{
	// We maintain a list of the layer indices we have already seen, so that we don't scan the same layer twice
	Array<int> seen;

	auto &constraints = std::as_const(m_constraints);
	auto matches = find_matches(annot, constraints.first(), Array<AutoMatch>(), seen, Constraint::Relation::None, m_ref_constraint == 1);

	for (intptr_t i = 1; i < constraints.size(); i++)
	{
		if (matches.empty()) {
			return matches;
		}
		matches = find_matches(annot, constraints[i], std::move(matches), seen, constraints[i].relation, m_ref_constraint == i + 1);
	}

	return matches;
}

Array <AutoMatch>
Query::find_matches(const Handle<Annotation> &annot, const Constraint &constraint, Array <AutoMatch> matches,
                    Array<int> &blacklist, Constraint::Relation op, bool is_ref) const
{
	if (constraint.use_index())
	{
		if (constraint.layer_index == 0)
		{
			for (intptr_t i = 0; i < annot->layer_count(); i++)
			{
				matches = find_matches(annot, constraint, std::move(matches), i, blacklist, op, is_ref);
			}

			return matches;
		}
		else
		{
			// constraint.layer_index is the user-facing 1-based layer number.
			return find_matches(annot, constraint, std::move(matches), constraint.layer_index - 1, blacklist, op, is_ref);
		}
	}
	else
	{
		auto &layers = annot->layers();

		// Collect every layer whose name matches the constraint's pattern.
		Array<intptr_t> target_layers;
		for (intptr_t i = 0; i < layers.size(); i++)
		{
			if (constraint.layer_regex->match(layers[i].label)) {
				target_layers.append(i);
			}
		}

		// If the pattern matched no layer, the constraint cannot be satisfied in this annotation.
		// For a filtering constraint (op != None) this must drop the incoming matches rather than
		// passing them through unfiltered: otherwise under-length matches (fewer targets than there
		// are constraints) leak into the concordance and crash QueryMatch::get(). For the first
		// constraint (op == None) the incoming set is already empty, so an empty result is correct.
		if (target_layers.empty()) {
			return Array<AutoMatch>();
		}

		// First constraint: matches are *created* on each matching layer, so chaining the calls
		// simply accumulates the hits found on every matching layer.
		if (op == Constraint::Relation::None)
		{
			for (auto layer_index : target_layers) {
				matches = find_matches(annot, constraint, std::move(matches), layer_index, blacklist, op, is_ref);
			}
			return matches;
		}

		// Filtering constraint with one or more candidate layers. A match is kept if it satisfies
		// the relation on ANY matching layer (existential / OR semantics): the user can always
		// prune unwanted layers from the concordance afterwards. Each candidate layer must filter
		// its own copy of the incoming matches, because find_matches consumes (moves and mutates)
		// the set it is given; the per-layer results are then concatenated. When a single layer
		// matches (the common case) the set is moved through without any copying.
		Array<AutoMatch> result;
		for (intptr_t k = 0; k < target_layers.size(); k++)
		{
			Array<AutoMatch> input;
			if (k < target_layers.size() - 1)
			{
				// Earlier candidates need a deep copy so the originals survive for later layers.
				input.reserve(matches.size());
				for (auto &m : matches) {
					input.append(std::make_unique<QueryMatch>(*m));
				}
			}
			else
			{
				// The last candidate consumes the original set.
				input = std::move(matches);
			}

			auto filtered = find_matches(annot, constraint, std::move(input), target_layers[k], blacklist, op, is_ref);
			for (auto &m : filtered) {
				result.append(std::move(m));
			}
		}

		return result;
	}
}

Array <AutoMatch>
Query::find_matches(const Handle<Annotation> &annot, const Constraint &constraint, Array <AutoMatch> matches,
                    intptr_t layer_index, Array<int> &seen, Constraint::Relation op, bool is_ref) const
{
	using Op = Constraint::Relation;

	// Case 1: invalid index
	if (layer_index >= annot->layer_count()) {
		return Array<AutoMatch>();
	}
	// Case 2. First (and possibly unique) constraint: create matches
	if (op == Op::None)
	{
		auto &events = annot->get_layer_events(layer_index);

		for (auto &event : events)
		{
			intptr_t pos = 0;
			std::unique_ptr<QueryMatch::Target> target;
			while (true)
			{
				target = find_target(event, constraint, layer_index, pos, is_ref);
				if (target)
				{
					matches.append(std::make_unique<QueryMatch>(annot, std::move(target)));
					if (pos == -1) {
						break; // found a match with "equals", don't need to search again
					}
				}
				else
				{
					break;
				}
			}
		}
		seen.append(layer_index);

		return matches;
	}
	// Case 3. Second or later constraint: filter existing matches against the new constraint.
	{
		// Hierarchical relations (dominance, alignment, overlap) require different layers.
		// Precedence and subsequence operate on the same layer and skip this check.
		if (Constraint::is_hierarchical(op))
		{
			if (seen.contains(layer_index)) {
				// Layer numbers are displayed 1-based to the user.
				throw error("[Query error] Two constraints in a hierarchical relation refer to the same layer (layer %)", layer_index + 1);
			}
		}
		Array<AutoMatch> new_matches;

		switch (op)
		{
			case Op::Dominance:
			case Op::StrictDominance:
			case Op::Overlap:
			{
				for (auto &match : matches)
				{
					auto start = match->last_target().start_time;
					auto end = match->last_target().end_time;
					// get_slice() is built for display: it returns every event that touches the span,
					// including one that ends exactly at `start` and ones that cross either edge, so
					// each relation must filter it. Its right edge is exclusive (start < end), which
					// would drop an instant lying exactly on `end`, so we widen it by one ulp.
					auto events = annot->get_slice(layer_index, start, std::nextafter(end, HUGE_VAL));

					// Collect all matching targets from the slice.
					std::vector<std::unique_ptr<QueryMatch::Target>> hit_targets;
					for (auto &event : events)
					{
						bool related;
						switch (op)
						{
							case Op::Dominance:
								related = start <= event.start && event.end <= end;
								break;
							case Op::StrictDominance:
								related = start < event.start && event.end < end;
								break;
							default: // Overlap: the two events share a stretch of time of non-zero length.
								related = event.start < end && start < event.end;
								break;
						}
						if (!related) {
							continue;
						}
						intptr_t pos = 0;
						auto target = find_target(event, constraint, layer_index, pos, is_ref);
						if (target)
						{
							hit_targets.push_back(std::move(target));
						}
					}

					if (hit_targets.empty()) continue;

					// Additional hits: copy the original match (before it is modified),
					// then append a different target to each copy.
					for (size_t k = 1; k < hit_targets.size(); k++)
					{
						auto copy = std::make_unique<QueryMatch>(*match);
						copy->append(std::move(hit_targets[k]));
						new_matches.append(std::move(copy));
					}
					// First hit: append to the original match, then move it.
					match->append(std::move(hit_targets[0]));
					new_matches.append(std::move(match));
				}
			} break;
			case Op::Alignment:
			{
				for (auto &match : matches)
				{
					auto start = match->last_target().start_time;
					auto end = match->last_target().end_time;
					auto event = annot->find_event_starting_at(layer_index, start);
					if (event && event->end == end)
					{
						intptr_t pos = 0;
						auto target = find_target(*event, constraint, layer_index, pos, is_ref);
						if (target)
						{
							match->append(std::move(target));
							new_matches.append(std::move(match));
						}
					}
				}
			} break;
			case Op::LeftAlignment:
			{
				for (auto &match : matches)
				{
					auto time = match->last_target().start_time;
					auto event = annot->find_event_starting_at(layer_index, time);
					if (event)
					{
						intptr_t pos = 0;
						auto target = find_target(*event, constraint, layer_index, pos, is_ref);
						if (target)
						{
							match->append(std::move(target));
							new_matches.append(std::move(match));
						}
					}
				}
			} break;
			case Op::RightAlignment:
			{
				for (auto &match : matches)
				{
					auto time = match->last_target().end_time;
					auto event = annot->find_event_ending_at(layer_index, time);
					if (event)
					{
						intptr_t pos = 0;
						auto target = find_target(*event, constraint, layer_index, pos, is_ref);
						if (target)
						{
							match->append(std::move(target));
							new_matches.append(std::move(match));
						}
					}
				}
			} break;
			case Op::Precedence:
			{
				for (auto &match : matches)
				{
					auto time = match->last_target().start_time;
					auto event = annot->find_previous_event(layer_index, time);
					if (!event) continue;

					// Transitive dominance: the candidate must fall within the
					// time bounds of all cross-layer ancestors.
					bool in_scope = true;
					for (auto *t = match->get(1); t != nullptr; t = t->next.get())
					{
						if (t->layer != (int)layer_index && t->start_time != t->end_time)
						{
							if (event->start < t->start_time || event->start >= t->end_time)
							{
								in_scope = false;
								break;
							}
						}
					}
					if (!in_scope) continue;

					intptr_t pos = 0;
					auto target = find_target(*event, constraint, layer_index, pos, is_ref);
					if (target)
					{
						match->append(std::move(target));
						new_matches.append(std::move(match));
					}
				}
			} break;
			case Op::Subsequence:
			{
				for (auto &match : matches)
				{
					auto &last = match->last_target();
					// For intervals (start != end), the next event shares the end
					// boundary: try the exact boundary first.
					// For points (start == end), skip this to avoid finding the
					// current event and go straight to find_next_event.
					const Event *event = nullptr;
					if (last.start_time != last.end_time) {
						event = annot->find_event_starting_at(layer_index, last.end_time);
					}
					if (!event) {
						event = annot->find_next_event(layer_index, last.end_time);
					}
					if (!event) continue;

					// Transitive dominance: the candidate must fall within the
					// time bounds of all cross-layer ancestors.
					bool in_scope = true;
					for (auto *t = match->get(1); t != nullptr; t = t->next.get())
					{
						if (t->layer != (int)layer_index && t->start_time != t->end_time)
						{
							if (event->start < t->start_time || event->start >= t->end_time)
							{
								in_scope = false;
								break;
							}
						}
					}
					if (!in_scope) continue;

					intptr_t pos = 0;
					auto target = find_target(*event, constraint, layer_index, pos, is_ref);
					if (target)
					{
						match->append(std::move(target));
						new_matches.append(std::move(match));
					}
				}
			} break;
			default:
				break;
		}
		// Only mark the layer as seen for hierarchical relations (dominance,
		// alignment). Precedence and subsequence legitimately operate on the
		// same layer as a previous constraint.
		if (Constraint::is_hierarchical(op)) {
			seen.append(layer_index);
		}

		return new_matches;
	}
}

std::unique_ptr<QueryMatch::Target>
Query::find_target(const Event &event, const Constraint &constraint, intptr_t layer_index, intptr_t &pos, bool is_ref) const
{
	switch (constraint.op)
	{
		case Constraint::Operator::Equals:
		{
			if (constraint.case_sensitive)
			{
                if (event.text == constraint.target)
				{
					pos = -1;
                    return std::make_unique<QueryMatch::Target>(event.start, event.end, constraint.target, layer_index, 0, is_ref);
				}
			}
            else if (String::iequals(event.text, constraint.target))
			{
				pos = -1;
                return std::make_unique<QueryMatch::Target>(event.start, event.end, event.text, layer_index, 0, is_ref);
			}
		}
		break;
		case Constraint::Operator::Contains:
		{
			if (constraint.case_sensitive)
			{
                auto &text = event.text;
				auto it = text.begin() + pos;
				if ((it = text.find(constraint.target, it)) != text.end())
				{
					auto offset = intptr_t (it - text.begin());
					pos = offset + constraint.target.size();

                    return std::make_unique<QueryMatch::Target>(event.start, event.end, constraint.target, layer_index, offset, is_ref);
				}
			}
			else
			{
                auto &text = event.text;
				auto it = text.begin() + pos;
				if ((it = text.ifind(constraint.target, it)) != text.end())
				{
					auto offset = intptr_t (it - text.begin());
					String::const_iterator end = it;
					text.advance(end, constraint.target.grapheme_count());
					String value(it, intptr_t(end-it));
					pos = intptr_t(end - text.begin());

                    return  std::make_unique<QueryMatch::Target>(event.start, event.end, std::move(value), layer_index, offset, is_ref);
				}
			}
		}
		break;
		case Constraint::Operator::Matches:
		{
			auto &re = *constraint.regex;
            auto &text = event.text;
			auto it = text.begin() + pos;
            auto m = re.match(event.text, it);
            if (m)
			{
				auto matched_text = m.capture(0);
				auto offset = intptr_t (m.capture_start_iter(0) - text.begin());
				pos = intptr_t (m.capture_end_iter(0) - text.begin());

                return std::make_unique<QueryMatch::Target>(event.start, event.end, std::move(matched_text), layer_index, offset, is_ref);
			}
		}
		break;
		default:
			break;

	}

	return nullptr;
}

bool Query::empty()
{
	return m_constraints.empty() && m_metaconstraints.empty();
}

// Query::initialize (the script bindings) is in query_script.cpp.

} // namespace phonometrica
