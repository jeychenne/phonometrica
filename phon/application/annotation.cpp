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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <filesystem>
#include <functional>
#include <limits>
#include <phon/application/annotation.hpp>
#include <phon/regex.hpp>
#include <phon/application/annotation_ops.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/signal_functions.hpp>
#include <phon/application/constants.hpp>
#include <phon/runtime.hpp>

#include <phon/application/bindings.hpp>
#include <phon/index_conversion.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/elan.hpp>
#include <phon/application/layer_fill.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {


Annotation::Annotation(Directory *parent, String path) :
		FrontMatterDocument(parent, std::move(path))
{
	m_type = guess_type();
	if (is_native() && has_path()) preload();
	else if (is_textgrid() && has_path()) preload_textgrid();
}

static const char *SOUND_KEY = "sound_file";

static std::filesystem::path to_path(const String &path)
{
	return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

static String from_path(const std::filesystem::path &path)
{
	auto s = path.generic_u8string();
	return String(reinterpret_cast<const char*>(s.data()), intptr_t(s.size()));
}

void Annotation::preload_textgrid()
{
	if (!may_contain_metadata_tier(m_path))
		return;
	try
	{
		Array<Layer> layers;
		String text;
		read_textgrid(m_path, layers, nullptr, nullptr, &text, &m_metadata_tier);
		if (!text.empty())
			read_metadata_tier(text);
	}
	catch (std::exception &)
	{
		// An invalid TextGrid is reported when it is opened.
	}
}

void Annotation::read_metadata_tier(const String &text)
{
	m_metadata_in_file = true;
	m_has_metadata_tier = true;
	auto fm = markdown::split_front_matter(text.view());

	// The sound is written last.
	for (size_t i = fm.entries.size(); i-- > 0; )
	{
		auto &e = fm.entries[i];
		if (!e.is_scalar() || e.key != SOUND_KEY)
			continue;
		m_sound_entry = e.value;
		fm.entries.erase(fm.entries.begin() + ptrdiff_t(i));
		break;
	}
	read_front_matter(std::move(fm), true);

	if (!m_sound_entry.empty())
	{
		auto folder = std::filesystem::absolute(to_path(m_path)).parent_path();
		m_sound_entry_path = filesystem::nativize(from_path((folder / to_path(m_sound_entry)).lexically_normal()));
		// The TextGrid may have been shared without its sound: this is not an error.
		if (filesystem::exists(m_sound_entry_path))
			bind_stored_sound(m_sound_entry_path);
	}
}

String Annotation::metadata_tier_text(const String &path) const
{
	String text("---\n");
	for (auto &line : metadata_lines())
	{
		text.append(line);
		text.append("\n");
	}

	// A sound that was not found is kept as it was.
	String snd = m_sound_entry;
	if (has_sound())
	{
		auto folder = std::filesystem::absolute(to_path(path)).parent_path();
		auto full = std::filesystem::absolute(to_path(m_sound->path()));
		auto relative = full.lexically_relative(folder);
		snd = from_path(relative.empty() ? full : relative);
	}
	if (!snd.empty())
	{
		text.append(markdown::yaml_line(SOUND_KEY, markdown::yaml_text(snd.view()).view()));
		text.append("\n");
	}
	text.append("---");
	return text;
}

bool Annotation::has_metadata() const
{
	return !properties().empty() || !description().empty() || has_sound() || !m_sound_entry.empty() ||
	       (!m_front_matter.entries.empty() && !metadata_lines().empty());
}

bool Annotation::metadata_in_file() const
{
	if (!is_textgrid())
		return false;
	// The preference only applies to the files of the project, not to those that a script or a dialog creates.
	bool has = has_metadata();
	if (!parent() || m_metadata_in_file == has)
		return m_metadata_in_file;
	return Settings::value_or(String(METADATA_SETTING[0]), String(METADATA_SETTING[1]), false) ? has : m_metadata_in_file;
}

void Annotation::require_metadata_tier()
{
	if (is_textgrid() && !m_has_metadata_tier && !m_metadata_tier_failed && metadata_in_file())
		m_metadata_modified = true;
}

void Annotation::set_metadata_in_file(bool value)
{
	if (!is_textgrid() || value == m_metadata_in_file)
		return;
	m_metadata_in_file = value;
	m_metadata_tier_failed = false;
	// Also for the project, which records it.
	m_metadata_modified = true;
}

intptr_t Annotation::praat_tier(intptr_t layer) const
{
	return (m_metadata_tier >= 0 && layer > m_metadata_tier) ? layer + 1 : layer;
}

void Annotation::preload()
{
	assert(!m_path.empty());
	static std::string_view project_tag("Phonometrica");
	static std::string_view meta_tag = "Metadata";

	xml_document doc;
	auto root = read_xml(doc, m_path);

	if (root.name() != project_tag) {
		throw error("Invalid XML project root in %", m_path);
	}

	auto attr = root.attribute("class");

	if (!attr || class_name() != attr.as_string()) {
		throw error("[Input/Output] Expected an annotation file, got a % file instead", attr.as_string());
	}

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == meta_tag)
		{
			metadata_from_xml(node);
		}
	}
}

void Annotation::load()
{
	// Newly created annotations don't have a path yet.
	if (m_path.empty()) {
		if (m_type == Undefined) {
			m_type = Native;
		}
		return;
	}

	// Clear existing data so load() is idempotent on reload.
	m_layers.clear();
	m_textgrid_xmin = m_textgrid_xmax = std::nan("");

	switch (m_type)
	{
		case Type::Native:
			read_from_native();
			break;
		case Type::TextGrid:
		{
			String text;
			read_textgrid(m_path, m_layers, &m_textgrid_xmin, &m_textgrid_xmax, &text, &m_metadata_tier);
			// Usually read already (see preload_textgrid), unless the tier was added to the file since.
			if (!text.empty() && !m_has_metadata_tier && !m_metadata_modified)
				read_metadata_tier(text);
			else if (!text.empty() && !m_has_metadata_tier)
				m_metadata_in_file = true; // added to the file while its metadata was changed here
			m_has_metadata_tier = !text.empty();
			break;
		}
		default:
			throw error("Cannot load annotation: unsupported format");
	}
}

void Annotation::write()
{
	switch (m_type)
	{
		case Type::Native:
			write_as_native();
			break;
		case Type::TextGrid:
			if (!m_modified && (metadata_in_file() || m_has_metadata_tier) && filesystem::exists(m_path))
			{
				try
				{
					// Only the metadata changed: the layers are those of the file, which may have been edited in Praat
					// since it was read.
					Array<Layer> layers;
					double xmin, xmax;
					String old;
					read_textgrid(m_path, layers, &xmin, &xmax, &old);
					bool with_metadata = metadata_in_file();
					phonometrica::write_textgrid(m_path, layers, xmin, xmax,
					                             with_metadata ? metadata_tier_text(m_path) : String());
					m_metadata_tier = with_metadata ? layers.size() : -1;
					m_has_metadata_tier = with_metadata;
					m_metadata_in_file = with_metadata; // also if the preference changes later
				}
				catch (std::exception &e)
				{
					// A TextGrid that cannot be read or written does not prevent the project from being saved, since the
					// project has the metadata. If the file has a tier, however, that one would be used instead.
					if (m_has_metadata_tier || !Project::get()->report_metadata_failure(m_path, e.what()))
						throw;
					m_metadata_tier_failed = true;
				}
			}
			else
			{
				write_as_textgrid(m_path);
			}
			break;
		default:
			throw error("Cannot write annotation: unsupported format");
	}
}

bool Annotation::has_sound() const
{
	return bool(m_sound);
}

const Handle<Sound> &Annotation::sound() const
{
	return m_sound;
}

void Annotation::set_sound(const Handle<Sound> &value, bool mutate)
{
	m_sound = value;
	m_metadata_modified |= mutate;
	if (mutate && !value)
		m_sound_entry = String();
}

Annotation::Type Annotation::guess_type()
{
	if (!m_path.empty())
	{
		auto ext = filesystem::ext(m_path, true);

		if (ext == PHON_EXT_ANNOTATION) {
			return Type::Native;
		}
		if (ext == ".textgrid") {
			return Type::TextGrid;
		}
		if (ext == ".lab") {
			return Type::WaveSurfer;
		}
	}

	return Type::Undefined;
}

const Array<Event> &Annotation::get_layer_events(intptr_t i) const
{
	return m_layers[i].events;
}

void Annotation::set_path(String path, bool mutate)
{
	Document::set_path(std::move(path), mutate);
	m_type = guess_type();
}

String script_layer_name(const Variant &layer)
{
	if (layer.is<String>()) return String::format("\"%s\"", layer.to<String>().data());
	if (layer.is_number()) return String::convert(intptr_t(layer.to<double>()));
	return String("?");
}

intptr_t script_layer_index(Isolate &iso, Annotation &annot, const Variant &layer, bool allow_end)
{
	annot.open();
	auto n = annot.layer_count();
	if (layer.is<String>())
	{
		auto label = layer.to<String>();
		intptr_t found = -1;
		for (intptr_t i = 0; i < n; i++)
		{
			if (annot.get_layer_label(i) != label) continue;
			if (found >= 0) {
				iso.raise(String::format("[Index error] several layers are named \"%s\": give the layer's number",
				                         label.data()), 0);
			}
			found = i;
		}
		if (found < 0) iso.raise(String::format("[Index error] no layer is named \"%s\"", label.data()), 0);
		return found;
	}
	if (layer.is_number() && !layer.is_bool())
	{
		double x = layer.to<double>();
		auto i = intptr_t(x);
		intptr_t top = allow_end ? n + 1 : n;
		if (x == double(i) && i != 0 && i <= top && i >= -n) return i > 0 ? i - 1 : n + i;
		iso.raise(String::format("[Index error] layer %s does not exist (the annotation has %ld layers)",
		                         script_layer_name(layer).data(), (long) n), 0);
	}
	iso.raise(String("[Type error] a layer is given by its number or its label"), 0);
}

void Annotation::initialize(Runtime &rt)
{
	using namespace bindings;

	// ── Fields (old annot_get_field dispatcher) ─────────────────

	rt.add_field<Annotation>("path", [](const Annotation &annot) -> String {
		return annot.path();
	});
	rt.add_field<Annotation>("sound", [](Annotation &annot) -> Variant {
		annot.open();
		if (annot.has_sound()) {
			return Variant::make(annot.sound());
		}
		return Variant();
	});
	rt.add_field<Annotation>("duration", [](Annotation &annot) -> double { return annot.duration(); });
	rt.add_field<Annotation>("nlayer", [](Annotation &annot) -> intptr_t {
		annot.open();
		return annot.layer_count();
	});

	rt.add_function("bind_to_sound", [](Isolate &iso, Annotation &annot, const String &path) {
		guarded(iso, [&] {
			auto project = Project::get();
			auto full = project->resolve_script_path(path, "bind_to_sound");
			project->import_file(full);
			auto snd = handle_cast<Sound>(project->get(full));
			if (!snd) throw error("bind_to_sound: \"%\" is not a sound file", full);
			annot.set_sound(snd);
			return 0;
		});
	});

	// ── Events ──────────────────────────────────────────────────

	// A layer is given by its number or its label, in every function (script_layers.hpp).
	auto layer_index = [](Isolate &iso, Annotation &annot, const Variant &layer, bool allow_end = false) {
		return script_layer_index(iso, annot, layer, allow_end);
	};
	auto event_index = [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, intptr_t event)
	    -> std::pair<intptr_t, intptr_t> {
		auto i = layer_index(iso, annot, layer);
		auto n = annot.layers()[i].count();
		if (event == 0 || event > n || event < -n) {
			iso.raise(String::format("[Index error] event %ld does not exist on layer %s (it has %ld events)",
			                         (long) event, script_layer_name(layer).data(), (long) n), 0);
		}
		return { i, event > 0 ? event - 1 : n + event };
	};

	rt.add_function("get_event_count", [layer_index](Isolate &iso, Annotation &annot, const Variant &layer) -> intptr_t {
		return annot.layers()[layer_index(iso, annot, layer)].count();
	});
	rt.add_function("get_event_start", [event_index](Isolate &iso, Annotation &annot, const Variant &layer, intptr_t event) -> double {
		auto [i, j] = event_index(iso, annot, layer, event);
		return annot.get_event(i, j).start;
	});
	rt.add_function("get_event_end", [event_index](Isolate &iso, Annotation &annot, const Variant &layer, intptr_t event) -> double {
		auto [i, j] = event_index(iso, annot, layer, event);
		return annot.get_event(i, j).end;
	});
	rt.add_function("get_event_text", [event_index](Isolate &iso, Annotation &annot, const Variant &layer, intptr_t event) -> String {
		auto [i, j] = event_index(iso, annot, layer, event);
		return annot.get_event(i, j).text;
	});
	rt.add_function("get_event_index", [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double time) -> intptr_t {
		auto i = layer_index(iso, annot, layer);
		return guarded(iso, [&] { return index_to_script(annot.get_event_at_time(i, time)); });
	});
	rt.add_function("set_event_text",
	                [event_index](Isolate &iso, Annotation &annot, const Variant &layer, intptr_t event, const String &text) {
		auto [i, j] = event_index(iso, annot, layer, event);
		annot.set_event_text(i, j, text);
	});
	rt.add_function("get_layer_label", [layer_index](Isolate &iso, Annotation &annot, const Variant &layer) -> String {
		return annot.get_layer_label(layer_index(iso, annot, layer));
	});
	rt.add_function("set_layer_label",
	                [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, const String &value) {
		annot.set_layer_label(layer_index(iso, annot, layer), value);
	});
	rt.add_function("add_interval",
	                [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double start, double end, const String &text) {
		auto i = layer_index(iso, annot, layer);
		guarded(iso, [&] { annot.add_interval(i, start, end, text); return 0; });
	});
	rt.add_function("add_instant",
	                [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double time, const String &text) {
		auto i = layer_index(iso, annot, layer);
		guarded(iso, [&] { annot.add_instant(i, time, text); return 0; });
	});
	rt.add_function("remove_interval",
	                [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double start, double end) {
		auto i = layer_index(iso, annot, layer);
		guarded(iso, [&] { annot.remove_interval(i, start, end); return 0; });
	});
	rt.add_function("remove_events", [layer_index](Isolate &iso, Annotation &annot, const Variant &layer) {
		auto i = layer_index(iso, annot, layer);
		guarded(iso, [&] { annot.remove_events(i); return 0; });
	});

	// ── Layer management ────────────────────────────────────────

	// Scripts get an empty layer whether or not the annotation is bound to a sound: they fill layers from data,
	// and the full-duration interval that `Annotation::create_layer` seeds for hand annotation would stay
	// underneath the intervals they add. A script that wants that interval adds it with `add_interval`.
	rt.add_function("create_layer",
	                [layer_index](Isolate &iso, Annotation &annot, intptr_t index, const String &name, bool has_instants) {
		auto i = layer_index(iso, annot, Variant::make(index), /*allow_end=*/true);
		guarded(iso, [&] { annot.create_empty_layer(i, name, has_instants); return 0; });
	});
	rt.add_function("remove_layer", [layer_index](Isolate &iso, Annotation &annot, const Variant &index) {
		auto i = layer_index(iso, annot, index);
		guarded(iso, [&] { annot.remove_layer(i); return 0; });
	});
	rt.add_function("clear_layer", [layer_index](Isolate &iso, Annotation &annot, const Variant &index) {
		auto i = layer_index(iso, annot, index);
		guarded(iso, [&] { annot.clear_layer(i); return 0; });
	});
	rt.add_function("duplicate_layer",
	                [layer_index](Isolate &iso, Annotation &annot, const Variant &index, intptr_t new_index) {
		auto i = layer_index(iso, annot, index);
		auto k = layer_index(iso, annot, Variant::make(new_index), /*allow_end=*/true);
		guarded(iso, [&] { annot.duplicate_layer(i, k); return 0; });
	});
	rt.add_function("move_layer",
	                [layer_index](Isolate &iso, Annotation &annot, const Variant &index, intptr_t new_index) {
		auto i = layer_index(iso, annot, index);
		auto k = layer_index(iso, annot, Variant::make(new_index));
		guarded(iso, [&] { annot.move_layer(i, k); return 0; });
	});
	// merge_layers(annot, layer1, layer2, name [, separator [, fuse_overlaps]]): the merged layer is appended.
	auto merge = [layer_index](Isolate &iso, Annotation &annot, const Variant &layer1, const Variant &layer2, const String &name,
	                           const String &separator, bool fuse) {
		annot.open();
		auto i = layer_index(iso, annot, layer1);
		auto j = layer_index(iso, annot, layer2);
		auto mode = fuse ? LayerMergeMode::FuseOverlaps : LayerMergeMode::SplitOverlaps;
		guarded(iso, [&] {
			annot.append_layer(merge_layers(annot.layers()[i], annot.layers()[j], name, mode, separator));
			return 0;
		});
	};
	rt.add_function("merge_layers",
	                [merge](Isolate &iso, Annotation &annot, const Variant &layer1, const Variant &layer2, const String &name) {
		merge(iso, annot, layer1, layer2, name, String(" "), false);
	});
	// Options: "separator" (" ") and "fuse_overlaps" (false).
	rt.add_function("merge_layers",
	                [merge](Isolate &iso, Annotation &annot, const Variant &layer1, const Variant &layer2, const String &name,
	                        const Table &options) {
		String separator(" ");
		bool fuse_overlaps = false;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			if (key == "separator" && v.is<String>()) separator = v.to<String>();
			else if (key == "fuse_overlaps" && v.is_bool()) fuse_overlaps = v.to<bool>();
			else if (key == "separator" || key == "fuse_overlaps")
				iso.raise(String::format("merge_layers: \"%s\" must be %s", key.data(),
				                         key == "separator" ? "a string" : "true or false"), 0);
			else
				iso.raise(String::format("merge_layers options: unknown key \"%s\". Supported keys: \"separator\", "
				                         "\"fuse_overlaps\".", key.data()), 0);
		}
		merge(iso, annot, layer1, layer2, name, separator, fuse_overlaps);
	});
	// ── Anchors and events ──────────────────────────────────────
	//
	// The editing operations of the annotation view: an anchor (a boundary between intervals, or an instant) is
	// added, removed or moved; the layer's events stay in order.

	rt.add_function("add_anchor", [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double time) {
		auto i = layer_index(iso, annot, layer);
		guarded(iso, [&] { annot.add_anchor(i, time); return 0; });
	});

	// On an interval layer, the two intervals around the anchor are merged; their texts are joined with a space (as
	// in the view), or the left or the right one is kept (option "text": "join", "left" or "right").
	auto remove_anchor = [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double time, const String &mode) {
		auto i = layer_index(iso, annot, layer);
		if (mode != "join" && mode != "left" && mode != "right") {
			iso.raise(String::format("remove_anchor: option \"text\" must be \"join\", \"left\" or \"right\", not \"%s\"",
			                         mode.data()), 0);
		}
		guarded(iso, [&] {
			String kept;
			bool interval = !annot.layer_has_instants(i);
			if (interval && mode != "join")
			{
				auto *left = annot.find_event_ending_at(i, time);
				auto *right = annot.find_event_starting_at(i, time);
				if (left && right) kept = (mode == "left") ? left->text : right->text;
			}
			if (!annot.remove_anchor(i, time)) {
				throw error("remove_anchor: no anchor at time % on layer % (an interval layer's first and last "
				            "boundaries cannot be removed)", time, script_layer_name(layer));
			}
			if (interval && mode != "join")
			{
				auto k = annot.get_event_at_time(i, time);
				if (k >= 0) annot.mutable_layer(i).set_event_text(k, kept);
			}
			return 0;
		});
	};
	rt.add_function("remove_anchor", [remove_anchor](Isolate &iso, Annotation &annot, const Variant &layer, double time) {
		remove_anchor(iso, annot, layer, time, String("join"));
	});
	rt.add_function("remove_anchor", [remove_anchor](Isolate &iso, Annotation &annot, const Variant &layer, double time,
	                                                 const Table &options) {
		String mode("join");
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			auto v = options.get(k);
			if (!k.is<String>() || k.to<String>() != "text") {
				iso.raise(String("remove_anchor options: the only key is \"text\" (\"join\", \"left\" or \"right\")"), 0);
			}
			if (!v.is<String>()) iso.raise(String("remove_anchor: option \"text\" must be a string"), 0);
			mode = v.to<String>();
		}
		remove_anchor(iso, annot, layer, time, mode);
	});

	rt.add_function("move_anchor", [layer_index](Isolate &iso, Annotation &annot, const Variant &layer, double from, double to) {
		auto i = layer_index(iso, annot, layer);
		guarded(iso, [&] { annot.move_anchor(i, from, to); return 0; });
	});

	// Removes one event; on an interval layer this leaves a gap, as remove_interval does.
	rt.add_function("remove_event", [event_index](Isolate &iso, Annotation &annot, const Variant &layer, intptr_t event) {
		auto [i, k] = event_index(iso, annot, layer, event);
		annot.mutable_layer(i).remove_event(k);
		annot.set_graph_modified(true);
	});

	// replace_in_layer(annot, layer, pattern, replacement): the view's Edit > Replace all, on one layer or on every
	// layer (0). The pattern is a Regex (replacement with $1...$9, ${n}, $0, $$, in one pass as replace() does) or a
	// string (every occurrence, case-sensitive; a Regex with the "caseless" flag ignores case). Returns the number of
	// events whose text changed, as the view reports it.
	auto replace_in_layers = [layer_index](Isolate &iso, Annotation &annot, const Variant &layer,
	                                       const std::function<String(const String &)> &transform) -> intptr_t {
		annot.open();
		intptr_t first = 0, last = annot.layer_count() - 1;
		bool all = layer.is_number() && !layer.is_bool() && layer.to<double>() == 0;
		if (!all) first = last = layer_index(iso, annot, layer);
		intptr_t count = 0;
		for (intptr_t l = first; l <= last; l++)
		{
			auto &events = annot.layers()[l].events;
			for (intptr_t e = 0; e < events.size(); e++)
			{
				String text = events[e].text;
				String changed = transform(text);
				if (changed != text)
				{
					annot.set_event_text(l, e, changed);
					count++;
				}
			}
		}
		return count;
	};
	rt.add_function("replace_in_layer", [replace_in_layers](Isolate &iso, Annotation &annot, const Variant &layer,
	                                                        const Regex &re, const String &replacement) -> intptr_t {
		return guarded(iso, [&] {
			return replace_in_layers(iso, annot, layer, [&](const String &text) { return re.substitute(text, replacement); });
		});
	});
	rt.add_function("replace_in_layer", [replace_in_layers](Isolate &iso, Annotation &annot, const Variant &layer,
	                                                        const String &text, const String &replacement) -> intptr_t {
		if (text.empty()) iso.raise(String("replace_in_layer: the text to replace is empty"), 0);
		return guarded(iso, [&] {
			return replace_in_layers(iso, annot, layer, [&](const String &t) {
				String out = t;
				out.replace(text, replacement);
				return out;
			});
		});
	});

	// The number of the first layer whose label is `label`, or 0 if there is none.
	rt.add_function("get_layer_index", [](Isolate &iso, Annotation &annot, const String &label) -> intptr_t {
		return guarded(iso, [&]() -> intptr_t {
			annot.open();
			for (intptr_t i = 0; i < annot.layer_count(); i++) {
				if (annot.get_layer_label(i) == label) return i + 1;
			}
			return 0;
		});
	});

	rt.add_function("layer_has_instants", [layer_index](Isolate &iso, Annotation &annot, const Variant &index) -> bool {
		return annot.layer_has_instants(layer_index(iso, annot, index));
	});

	// ── Annotation I/O ──────────────────────────────────────────

	rt.add_function("save", [](Isolate &iso, Annotation &annot) {
		guarded(iso, [&] { annot.write(); return 0; });
	});
	rt.add_function("write_as_native", [](Isolate &iso, Annotation &annot) {
		guarded(iso, [&] { annot.open(); annot.write_as_native(); return 0; });
	});
	rt.add_function("write_as_native", [](Isolate &iso, Annotation &annot, const String &path) {
		guarded(iso, [&] { annot.open(); annot.write_as_native(path); return 0; });
	});
	rt.add_function("write_as_textgrid", [](Isolate &iso, Annotation &annot) {
		guarded(iso, [&] { annot.open(); annot.write_as_textgrid(); return 0; });
	});
	rt.add_function("write_as_textgrid", [](Isolate &iso, Annotation &annot, const String &path) {
		guarded(iso, [&] { annot.open(); annot.write_as_textgrid(path); return 0; });
	});
	// Option: "metadata" (whether the TextGrid contains the metadata; by default, as the annotation does).
	auto textgrid_with_options = [](Isolate &iso, Annotation &annot, const String &path, const Table &options) {
		bool metadata = annot.metadata_in_file();
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			String key = k.is<String>() ? k.to<String>() : String("?");
			auto v = options.get(k);
			if (key != "metadata")
				iso.raise(String::format("write_as_textgrid options: unknown key \"%s\". Supported key: \"metadata\".", key.data()), 0);
			if (!v.is_bool())
				iso.raise(String("write_as_textgrid: \"metadata\" must be true or false"), 0);
			metadata = v.to<bool>();
		}
		guarded(iso, [&] { annot.write_as_textgrid(path, metadata); return 0; });
	};
	rt.add_function("write_as_textgrid", [textgrid_with_options](Isolate &iso, Annotation &annot, const Table &options) {
		textgrid_with_options(iso, annot, String(), options);
	});
	rt.add_function("write_as_textgrid", [textgrid_with_options](Isolate &iso, Annotation &annot, const String &path, const Table &options) {
		textgrid_with_options(iso, annot, path, options);
	});

	// write_as_elan(annot [, path]): an ELAN file (.eaf), as Export to ELAN. Without a path, next to the annotation
	// with the extension .eaf. Empty intervals are left out; instants become short annotations (see elan.hpp).
	auto write_elan = [](Annotation &annot, String path) {
		annot.open();
		if (path.empty())
		{
			if (annot.path().empty()) throw error("write_as_elan: the annotation has no path: give the path of the file to write");
			path = filesystem::strip_ext(annot.path());
			path.append(".eaf");
		}
		String media = annot.has_sound() ? annot.sound()->path() : String();
		write_eaf(path, annot.layers(), media);
		return 0;
	};
	rt.add_function("write_as_elan", [write_elan](Isolate &iso, Annotation &annot) {
		guarded(iso, [&] { return write_elan(annot, String()); });
	});
	rt.add_function("write_as_elan", [write_elan](Isolate &iso, Annotation &annot, const String &path) {
		guarded(iso, [&] { return write_elan(annot, path); });
	});

	// import_elan(path, output_path [, options]): an ELAN file read into an annotation, written in the native format
	// to output_path and returned (not added to the project), as File > Import ELAN. Every tier becomes a layer. The
	// sound is the media file of the ELAN document if it is found, or the option "sound" (a path); the interval layers
	// then reach the end of the sound.
	auto import_elan = [](const String &path, const String &output, const Table *options) -> Handle<Annotation> {
		String sound_path;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String name = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (name == "sound")
				{
					if (v.is<String>()) sound_path = v.to<String>();
					else if (v.is<Handle<Sound>>()) sound_path = v.to<Handle<Sound>>()->path();
					else throw error("import_elan: \"sound\" must be the path of a sound file or a Sound");
				}
				else throw error("import_elan options: unknown key \"%\". Supported key: \"sound\".", name);
			}
		}
		if (output.empty()) throw error("import_elan: the output path is empty");
		auto elan = read_eaf(path, sound_path);
		if (sound_path.empty()) sound_path = elan.media;
		Handle<Sound> sound;
		if (!sound_path.empty())
		{
			if (!filesystem::is_file(sound_path)) throw error("import_elan: the sound file \"%\" does not exist", sound_path);
			auto project = Project::get();
			project->import_file(sound_path);
			auto doc = project->get(filesystem::nativize(sound_path));
			if (!doc || !doc->is<Sound>()) throw error("import_elan: \"%\" is not a sound file", sound_path);
			sound = handle_cast<Sound>(doc);
			double duration = sound->duration();
			for (auto &layer : elan.layers)
			{
				if (layer.has_instants) continue;
				if (layer.events.empty()) layer.events.append(Event { 0.0, duration, String() });
				else if (layer.events.last().end < duration) layer.events.append(Event { layer.events.last().end, duration, String() });
			}
		}
		auto annot = Handle<Annotation>::make();
		for (auto &layer : elan.layers) annot->append_layer(std::move(layer));
		if (sound) annot->set_sound(sound, false);
		annot->write_as_native(output);
		return annot;
	};
	rt.add_function("import_elan", [import_elan](Isolate &iso, const String &path, const String &output) -> Handle<Annotation> {
		return guarded(iso, [&] { return import_elan(path, output, nullptr); });
	});
	rt.add_function("import_elan", [import_elan](Isolate &iso, const String &path, const String &output,
	                                             const Table &options) -> Handle<Annotation> {
		return guarded(iso, [&] { return import_elan(path, output, &options); });
	});

	// anonymize(annot, layer, sound_path [, options]): the stretches of the annotation's sound marked on a layer
	// replaced, as Speech > Anonymize. The new sound is written to sound_path (format from the extension), and with
	// "annotation_path", a copy of the annotation whose labels inside the stretches are masked, bound to the new sound.
	// Neither is added to the project. Options:
	//   match: which labels mark a stretch: "non_empty" (default), "equals", "contains", "regex"; pattern: the text
	//          for the last three ("regex" if only pattern is given);
	//   signal: "tone" (default), "silence", "formula", "low_pass"; frequency (1000 Hz) and level (-20 dB) of the
	//           tone; formula (of t and x); cutoff (400 Hz) of the low-pass filter; ramp (0.005 s);
	//   annotation_path; labels: "inside" (default), "overlapping", "keep"; replacement ("xxx").
	// Returns a Table: "sound", "annotation" (null without annotation_path), "spans", "labels" (labels masked).
	auto anonymize = [](Isolate &iso, Annotation &annot, const Variant &layer, const String &sound_path, const Table *options) -> Table {
		annot.open();
		auto k = script_layer_index(iso, annot, layer);
		return guarded(iso, [&] {
			AnonymizationSpec spec;
			spec.method = AnonymizationSpec::Method::Tone;
			spec.formula = "0.05 * sin(2*pi*500*t)";
			LabelMatch match = LabelMatch::NonEmpty;
			bool has_match = false, has_pattern = false;
			String pattern, annotation_path, replacement("xxx");
			LabelMasking masking = LabelMasking::Inside;
			if (options)
			{
				List keys = options->keys();
				for (intptr_t n = 1; n <= keys.size(); n++)
				{
					auto key = keys.get(n);
					String name = key.is<String>() ? key.to<String>() : String("?");
					auto v = options->get(key);
					auto text = [&]() {
						if (!v.is<String>()) throw error("anonymize: \"%\" must be a string", name);
						return v.to<String>();
					};
					auto number = [&]() {
						if (!v.is_number()) throw error("anonymize: \"%\" must be a number", name);
						return v.to<double>();
					};
					if (name == "match")
					{
						auto m = text();
						if (m == "non_empty") match = LabelMatch::NonEmpty;
						else if (m == "equals") match = LabelMatch::Equals;
						else if (m == "contains") match = LabelMatch::Contains;
						else if (m == "regex") match = LabelMatch::Regex;
						else throw error("anonymize: \"match\" must be \"non_empty\", \"equals\", \"contains\" or \"regex\"");
						has_match = true;
					}
					else if (name == "pattern") { pattern = text(); has_pattern = true; }
					else if (name == "signal") spec.method = parse_anonymization_method(text());
					else if (name == "frequency") spec.tone_frequency = number();
					else if (name == "level") spec.tone_level = number();
					else if (name == "formula") spec.formula = text();
					else if (name == "cutoff") spec.cutoff = number();
					else if (name == "ramp") spec.ramp = number();
					else if (name == "annotation_path") annotation_path = text();
					else if (name == "replacement") replacement = text();
					else if (name == "labels")
					{
						auto m = text();
						if (m == "inside") masking = LabelMasking::Inside;
						else if (m == "overlapping") masking = LabelMasking::Overlapping;
						else if (m == "keep") masking = LabelMasking::Keep;
						else throw error("anonymize: \"labels\" must be \"inside\", \"overlapping\" or \"keep\"");
					}
					else throw error("anonymize options: unknown key \"%\". Supported keys: \"match\", \"pattern\", \"signal\", "
					                 "\"frequency\", \"level\", \"formula\", \"cutoff\", \"ramp\", \"annotation_path\", \"labels\", "
					                 "\"replacement\".", name);
				}
			}
			if (has_pattern && !has_match) match = LabelMatch::Regex;
			if (match != LabelMatch::NonEmpty && !has_pattern) throw error("anonymize: match \"%\" needs a \"pattern\"", options->get(Variant::make(String("match"))).to<String>());
			if (match == LabelMatch::NonEmpty && has_pattern) throw error("anonymize: \"pattern\" does not apply to match \"non_empty\"");
			if (!annot.has_sound()) throw error("anonymize: the annotation is not bound to a sound");
			auto sound = annot.sound();
			sound->open();
			validate_anonymization(spec, sound->sample_rate());
			auto spans = normalize_spans(find_labelled_spans(annot, k, match, pattern), sound->duration());
			if (spans.empty()) throw error("anonymize: no label of layer % marks a stretch to anonymize", k + 1);
			if (filesystem::nativize(sound_path) == filesystem::nativize(sound->path()))
				throw error("anonymize: the output sound would replace the original");
			SoundProcessingReport report;
			auto result = anonymize_sound(*sound, spans, spec, sound_path, sound_format_from_path(sound_path), {}, &report);
			warn_if_clipped(iso, report, sound_path);
			auto key = [](const char *name) { return Variant::make(String(name)); };
			Table out;
			out.set(key("sound"), Variant::make(result));
			out.set(key("spans"), Variant::make(intptr_t(spans.size())));
			intptr_t masked = 0;
			if (!annotation_path.empty())
			{
				auto copy = anonymize_annotation(annot, spans, masking, replacement, k, annotation_path, Annotation::Type::Undefined, &masked);
				copy->set_sound(result);
				copy->write();
				out.set(key("annotation"), Variant::make(copy));
			}
			else if (options && options->contains(Variant::make(String("labels"))))
			{
				throw error("anonymize: \"labels\" needs an \"annotation_path\"");
			}
			out.set(key("labels"), Variant::make(masked));
			return out;
		});
	};
	rt.add_function("anonymize", [anonymize](Isolate &iso, Annotation &annot, const Variant &layer, const String &sound_path) -> Table {
		return anonymize(iso, annot, layer, sound_path, nullptr);
	});
	rt.add_function("anonymize", [anonymize](Isolate &iso, Annotation &annot, const Variant &layer, const String &sound_path,
	                                         const Table &options) -> Table {
		return anonymize(iso, annot, layer, sound_path, &options);
	});

	// fill_layer(annot, layer, lines [, options]): the lines of a text in the intervals of a layer, in time order, as
	// "Fill intervals from text". Options: "target" ("empty": intervals with no text, the default; "labeled": those
	// whose text is "label", "speech" by default; "all_except": all but those whose text is "label") and "partial"
	// (false: the number of lines must match the number of intervals; true: as many as possible are filled). Returns
	// the number of intervals filled. "labelled", the spelling of version 1.0.0, is still accepted.
	auto fill_layer = [](Isolate &iso, Annotation &annot, const Variant &layer, const List &lines, const Table *options) -> intptr_t {
		annot.open();
		auto k = script_layer_index(iso, annot, layer);
		return guarded(iso, [&]() -> intptr_t {
			auto target = layer_fill::Target::Empty;
			String label;
			bool has_label = false, partial = false;
			if (options)
			{
				List keys = options->keys();
				for (intptr_t n = 1; n <= keys.size(); n++)
				{
					auto key = keys.get(n);
					String name = key.is<String>() ? key.to<String>() : String("?");
					auto v = options->get(key);
					if (name == "target")
					{
						String t = v.is<String>() ? v.to<String>() : String();
						if (t == "empty") target = layer_fill::Target::Empty;
						else if (t == "labeled" || t == "labelled") target = layer_fill::Target::Labelled;
						else if (t == "all_except") target = layer_fill::Target::AllExcept;
						else throw error("fill_layer: \"target\" must be \"empty\", \"labeled\" or \"all_except\"");
					}
					else if (name == "label")
					{
						if (!v.is<String>()) throw error("fill_layer: \"label\" must be a string");
						label = v.to<String>();
						has_label = true;
					}
					else if (name == "partial")
					{
						if (!v.is_bool()) throw error("fill_layer: \"partial\" must be true or false");
						partial = v.to<bool>();
					}
					else throw error("fill_layer options: unknown key \"%\". Supported keys: \"target\", \"label\", \"partial\".", name);
				}
			}
			if (target == layer_fill::Target::Labelled && !has_label) label = "speech";
			if (target == layer_fill::Target::AllExcept && !has_label) throw error("fill_layer: target \"all_except\" needs a \"label\"");
			if (target == layer_fill::Target::Empty && has_label) throw error("fill_layer: \"label\" does not apply to target \"empty\"");
			auto &data = annot.layers()[k];
			if (data.has_instants) throw error("fill_layer: layer % contains instants, not intervals", k + 1);
			Array<String> texts;
			for (intptr_t i = 1; i <= lines.size(); i++)
			{
				auto v = lines.get(i);
				if (!v.is<String>()) throw error("fill_layer: line % is not a string", i);
				texts.append(v.to<String>());
			}
			auto targets = layer_fill::find_targets(data, target, label);
			if (!partial && targets.size() != texts.size())
				throw error("fill_layer: % lines for % intervals (use partial = true to fill as many as possible)", texts.size(), targets.size());
			intptr_t n = std::min(targets.size(), texts.size());
			for (intptr_t i = 0; i < n; i++) annot.set_event_text(k, targets[i], texts[i]);
			return n;
		});
	};
	rt.add_function("fill_layer", [fill_layer](Isolate &iso, Annotation &annot, const Variant &layer, const List &lines) -> intptr_t {
		return fill_layer(iso, annot, layer, lines, nullptr);
	});
	rt.add_function("fill_layer", [fill_layer](Isolate &iso, Annotation &annot, const Variant &layer, const List &lines,
	                                           const Table &options) -> intptr_t {
		return fill_layer(iso, annot, layer, lines, &options);
	});

	// Construct a fresh empty annotation (native format, no path, no layers).
	// Layers and events are added via the normal `create_layer`/`add_interval`/
	// `add_instant` API. Useful for synthetic data generation and for tests
	// that need to round-trip through disk without setting up a fixture file
	// up front.
	rt.add_function("Annotation", []() -> Handle<Annotation> {
		return Handle<Annotation>::make();
	});

	// ── Structural transformations (annotation_ops) ─────────────
	//
	// All of these accept an output path and return a freshly-allocated
	// Annotation/Sound. They do NOT add the result to the project — the
	// caller wanting project integration should do so explicitly (e.g. via
	// Project::import_file or add_file).

	auto to_annotations = [](Isolate &iso, const List &items) {
		std::vector<Handle<Annotation>> out;
		out.reserve(items.size());
		for (intptr_t n = 1; n <= items.size(); n++) {
			out.push_back(guarded(iso, [&] { return items.get(n).to<Handle<Annotation>>(); }));
		}
		return out;
	};

	rt.add_function("duplicate",
	                [](Isolate &iso, Annotation &annot, const String &path) -> Handle<Annotation> {
		return guarded(iso, [&] { return duplicate_annotation(annot, path); });
	});
	rt.add_function("extract_layers",
	                [](Isolate &iso, Annotation &annot, const List &items, const String &path) -> Handle<Annotation> {
		annot.open();
		std::vector<intptr_t> indices;
		indices.reserve(items.size());
		for (intptr_t n = 1; n <= items.size(); n++) {
			indices.push_back(script_layer_index(iso, annot, items.get(n)));
		}
		return guarded(iso, [&] {
			return extract_layers(annot, std::span<const intptr_t>(indices.data(), indices.size()), path);
		});
	});
	rt.add_function("merge",
	                [to_annotations](Isolate &iso, Annotation &base, const List &items, const String &path) -> Handle<Annotation> {
		auto others = to_annotations(iso, items);
		return guarded(iso, [&] {
			return merge_annotations(base, std::span<const Handle<Annotation>>(others.data(), others.size()), path);
		});
	});
	// merge(base, others, path, options): the option "layers" has one list of (1-based) layer indices per
	// annotation, base first.
	rt.add_function("merge",
	                [to_annotations](Isolate &iso, Annotation &base, const List &items, const String &path,
	                                 const Table &options) -> Handle<Annotation> {
		List selection;
		bool has_layers = false;
		List okeys = options.keys();
		for (intptr_t n = 1; n <= okeys.size(); n++)
		{
			auto k = okeys.get(n);
			if (!k.is<String>() || k.to<String>() != "layers")
				iso.raise(String("merge options: the only key is \"layers\" (one list of layers per annotation, base first)"), 0);
			auto v = options.get(k);
			if (!v.is<List>()) iso.raise(String("merge: \"layers\" must be a List of Lists"), 0);
			selection = v.to<List>();
			has_layers = true;
		}
		auto others = to_annotations(iso, items);
		if (!has_layers) {
			return guarded(iso, [&] {
				return merge_annotations(base, std::span<const Handle<Annotation>>(others.data(), others.size()), path);
			});
		}
		base.open();
		for (auto &h : others) guarded(iso, [&] { h->open(); return 0; });
		std::vector<Annotation *> inputs{ &base };
		for (auto &h : others) inputs.push_back(h.get());
		if (selection.size() != intptr_t(inputs.size())) {
			iso.raise(String::format("[Argument error] Expected %ld layer lists (one per annotation, base first), got %ld",
			                         (long) inputs.size(), (long) selection.size()), 0);
		}
		std::vector<std::vector<intptr_t>> layers(inputs.size());
		for (intptr_t n = 1; n <= selection.size(); n++) {
			auto &annot = *inputs[size_t(n - 1)];
			auto indices = guarded(iso, [&] { return selection.get(n).to<List>(); });
			for (intptr_t m = 1; m <= indices.size(); m++) {
				layers[size_t(n - 1)].push_back(script_layer_index(iso, annot, indices.get(m)));
			}
		}
		return guarded(iso, [&] {
			return merge_annotations(base, std::span<const Handle<Annotation>>(others.data(), others.size()),
			                         std::span<const std::vector<intptr_t>>(layers.data(), layers.size()), path);
		});
	});
	// extract_slice(annot, t1, t2, path [, options]): option "clip_partial" (true: events that cross t1 or t2 are cut there).
	rt.add_function("extract_slice",
	                [](Isolate &iso, Annotation &annot, double t1, double t2, const String &path) -> Handle<Annotation> {
		return guarded(iso, [&] { return extract_annotation_slice(annot, t1, t2, /*clip_partial=*/true, path); });
	});
	rt.add_function("extract_slice",
	                [](Isolate &iso, Annotation &annot, double t1, double t2, const String &path,
	                   const Table &options) -> Handle<Annotation> {
		bool clip = true;
		List keys = options.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			auto k = keys.get(n);
			auto v = options.get(k);
			if (!k.is<String>() || k.to<String>() != "clip_partial")
				iso.raise(String("extract_slice options: the only key is \"clip_partial\""), 0);
			if (!v.is_bool()) iso.raise(String("extract_slice: \"clip_partial\" must be true or false"), 0);
			clip = v.to<bool>();
		}
		return guarded(iso, [&] { return extract_annotation_slice(annot, t1, t2, clip, path); });
	});
	// concatenate(items, path [, options]): annotations or sounds, one after the other, written to `path`. For
	// annotations, the option "durations" gives the duration of each one (by default, that of its bound sound).
	auto concatenate = [to_annotations](Isolate &iso, const List &items, const String &path, const Table *options) -> Variant {
		if (items.size() == 0) iso.raise(String("concatenate: the list is empty"), 0);
		bool sounds = items.get(1).is<Handle<Sound>>();
		for (intptr_t n = 1; n <= items.size(); n++)
		{
			auto v = items.get(n);
			bool ok = sounds ? v.is<Handle<Sound>>() : v.is<Handle<Annotation>>();
			if (!ok) iso.raise(String("concatenate: the items must be all annotations or all sounds"), 0);
		}
		std::vector<double> durs;
		bool has_durations = false;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				if (!k.is<String>() || k.to<String>() != "durations")
					iso.raise(String("concatenate options: the only key is \"durations\" (annotations only)"), 0);
				if (sounds) iso.raise(String("concatenate: \"durations\" applies to annotations only"), 0);
				auto v = options->get(k);
				if (!v.is<List>()) iso.raise(String("concatenate: \"durations\" must be a List of numbers"), 0);
				List d = v.to<List>();
				for (intptr_t i = 1; i <= d.size(); i++) durs.push_back(guarded(iso, [&] { return d.get(i).to<double>(); }));
				has_durations = true;
			}
		}
		if (sounds)
		{
			std::vector<Handle<Sound>> srcs;
			for (intptr_t n = 1; n <= items.size(); n++) srcs.push_back(items.get(n).to<Handle<Sound>>());
			return guarded(iso, [&] {
				auto fmt = sound_format_from_path(path);
				SoundProcessingReport report;
				auto result = concatenate_sounds(std::span<const Handle<Sound>>(srcs.data(), srcs.size()), path, fmt, &report);
				warn_if_clipped(iso, report, path);
				return Variant::make(result);
			});
		}
		auto srcs = to_annotations(iso, items);
		return guarded(iso, [&] {
			return Variant::make(concatenate_annotations(std::span<const Handle<Annotation>>(srcs.data(), srcs.size()),
			                                             has_durations ? std::span<const double>(durs.data(), durs.size())
			                                                           : std::span<const double>(), path));
		});
	};
	rt.add_function("concatenate", [concatenate](Isolate &iso, const List &items, const String &path) -> Variant {
		return concatenate(iso, items, path, nullptr);
	});
	rt.add_function("concatenate", [concatenate](Isolate &iso, const List &items, const String &path,
	                                             const Table &options) -> Variant {
		return concatenate(iso, items, path, &options);
	});
	// extract_slice(sound, t1, t2, path) — format inferred from the extension
	rt.add_function("extract_slice",
	                [](Isolate &iso, Sound &snd, double t1, double t2, const String &path) -> Handle<Sound> {
		return guarded(iso, [&] {
			auto fmt = sound_format_from_path(path);
			SoundProcessingReport report;
			auto result = extract_sound_slice(snd, t1, t2, path, fmt, &report);
			warn_if_clipped(iso, report, path);
			return result;
		});
	});
}

bool Annotation::modified() const
{
	return Document::modified() || content_modified();
}

bool Annotation::content_modified() const
{
	// A native annotation keeps its metadata (properties, description, bound sound) in its own file, and so does a
	// TextGrid if the user chose it.
	return m_modified || Document::content_modified() || (is_native() && m_metadata_modified) ||
	       (is_textgrid() && (m_metadata_modified || m_has_metadata_tier) &&
	        (metadata_in_file() ? m_metadata_modified : m_has_metadata_tier));
}

String Annotation::left_context(intptr_t layer, intptr_t event, intptr_t offset, intptr_t length, const String &separator) const
{
	try
	{
		String context(length);
		auto &events = get_layer_events(layer);
		auto it = events[event].text.begin() + offset;
		context.append(events[event].text.rmid(it, length));

		while (context.grapheme_count() != length && --event >= 0)
		{
			auto &label = events[event].text;
			auto prefix = label.right(length - context.grapheme_count() - separator.size());
			context.prepend(separator);
			context.prepend(prefix);
		}

		return context;
	}
	catch (std::exception &e)
	{
		throw error("Could not extract left context in annotation % in event % on layer %: %",
					path(), event + 1, layer + 1, e.what());
	}
}

String Annotation::right_context(intptr_t layer, intptr_t event, intptr_t offset, intptr_t length, const String &separator) const
{
	try
	{
		String context(length);
		auto &events = get_layer_events(layer);
		auto it = events[event].text.begin() + offset;
		context.append(events[event].text.mid(it, length));

		while (context.grapheme_count() != length && ++event < events.size())
		{
			auto &label = events[event].text;
			auto suffix = label.left(length - context.grapheme_count() - separator.size());
			context.append(separator);
			context.append(suffix);
		}

		return context;
	}
	catch (std::exception &e)
	{
		throw error("Could not extract right context in annotation % in event % on layer %: %",
					path(), event + 1, layer + 1, e.what());
	}
}

void Annotation::set_event_text(intptr_t layer, intptr_t event, const String &new_text)
{
	m_layers[layer].set_event_text(event, new_text);
	m_modified = true;
}

void Annotation::metadata_to_xml(xml_node meta_node)
{
	Document::metadata_to_xml(meta_node);
	String snd = has_sound() ? sound()->path() : String();
	auto project = Project::get();
	Project::compress(snd, project->directory());
	add_data_node(meta_node, "Sound", snd);
	// The project keeps a copy of the metadata that a TextGrid contains, in case the tier is lost (see
	// merge_project_metadata).
	if (is_textgrid() && m_has_metadata_tier)
		meta_node.append_attribute("in_file").set_value(true);
}

bool Annotation::needs_metadata_node() const
{
	// A native annotation keeps its metadata in its own file: the project file does not store it. Other annotations
	// (TextGrids) cannot, so the project stores it, including the bound sound.
	if (is_native())
		return false;
	return Document::needs_metadata_node() || has_sound();
}

void Annotation::merge_project_metadata(xml_node meta_node)
{
	if (is_textgrid() && m_has_metadata_tier)
	{
		// A TextGrid with a metadata tier. If the project only has a copy of it, the tier is the reference: it may have
		// been changed in another project. Otherwise, the project adds what the tier does not have.
		if (!meta_node.attribute("in_file").as_bool())
		{
			auto old_properties = properties();
			auto old_description = description();
			Document::metadata_from_xml(meta_node);
			for (auto &p : old_properties)
				add_property(p, false);
			if (!old_description.empty())
				set_description(old_description, false);
			if (properties() != old_properties || description() != old_description)
				m_metadata_modified = true;
		}
		if (m_sound_entry_path.empty() || !filesystem::exists(m_sound_entry_path))
			read_stored_sound(meta_node);
		return;
	}

	if (!is_native())
	{
		metadata_from_xml(meta_node);
		return;
	}

	String sound = m_stored_sound;
	Document::merge_project_metadata(meta_node);
	if (m_stored_sound != sound)
		m_metadata_modified = true;
}

void Annotation::write_as_native(const String &path)
{
	open();
	xml_document doc;

	auto root = doc.append_child("Phonometrica");
	auto attr = root.append_attribute("class");
	attr.set_value(class_name().data());
	auto meta_node = root.append_child("Metadata");
	metadata_to_xml(meta_node);
	meta_node.remove_attribute("in_file");
	auto graph_node = root.append_child("Graph");
	layers_to_xml(graph_node, m_layers);

	auto &p = path.empty() ? m_path : path;
	if (p.empty()) {
		throw error("Cannot write annotation: no file path specified");
	}
	write_xml(doc, p);
	m_modified = false;
}

void Annotation::write_recovery_copy(const String &path)
{
	bool modified = m_modified;
	write_as_native(path);
	m_modified = modified;
}

void Annotation::restore_layers(const String &path)
{
	// Load the annotation first: a lazy load later would replace the restored layers with the saved ones.
	open();

	xml_document doc;
	auto root = read_xml(doc, path);
	auto attr = root.attribute("class");
	if (root.name() != std::string_view("Phonometrica") || !attr || class_name() != attr.as_string()) {
		throw error("Invalid recovery file for an annotation: %", path);
	}

	Array<Layer> layers;
	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == std::string_view("Graph"))
			layers_from_xml(node, layers);
	}
	m_layers = std::move(layers);
	m_modified = true;
}

void Annotation::write_as_textgrid(const String &path)
{
	// An annotation that is not saved yet may have to contain its metadata (see keep_metadata_in_textgrid).
	write_as_textgrid(path, is_textgrid() ? metadata_in_file() : m_metadata_in_file);
}

void Annotation::write_as_textgrid(const String &path, bool with_metadata)
{
	open();
	auto &p = path.empty() ? m_path : path;
	if (p.empty()) {
		throw error("Cannot write annotation: no file path specified");
	}
	// Under the name of a native annotation, the file could not be opened again.
	if (is_native() && p == m_path) {
		throw error("Cannot replace \"%\" with a TextGrid: give the path of the file to write", m_path);
	}
	phonometrica::write_textgrid(p, m_layers, m_textgrid_xmin, m_textgrid_xmax,
	                             with_metadata ? metadata_tier_text(p) : String());
	m_modified = false;

	if (is_textgrid() && p == m_path)
	{
		// The project records whether the metadata is in the file.
		if (m_metadata_in_file != with_metadata)
			m_metadata_modified = true;
		m_metadata_in_file = with_metadata;
		m_has_metadata_tier = with_metadata;
		m_metadata_tier_failed = false;
		m_metadata_tier = with_metadata ? m_layers.size() : -1;
	}
}

void Annotation::read_from_native()
{
	assert(!m_path.empty());
	static std::string_view project_tag("Phonometrica");
	static std::string_view graph_tag = "Graph";

	xml_document doc;
	auto root = read_xml(doc, m_path);

	if (root.name() != project_tag) {
		throw error("Invalid XML project root in %", m_path);
	}

	auto attr = root.attribute("class");

	if (!attr || class_name() != attr.as_string()) {
		throw error("[Input/Output] Expected an annotation file, got a % file instead", attr.as_string());
	}

	for (auto node = root.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == graph_tag)
		{
			layers_from_xml(node, m_layers);
		}
	}
}

void Annotation::metadata_from_xml(xml_node meta_node)
{
	Document::metadata_from_xml(meta_node);
	read_stored_sound(meta_node);
}

void Annotation::read_stored_sound(xml_node meta_node)
{
	static std::string_view sound_tag = "Sound";

	for (auto node = meta_node.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == sound_tag)
		{
			m_stored_sound = node.text().get();

			String sound_path = node.text().get();

			// An empty <Sound></Sound> means the annotation has no associated sound.
			// This is a legitimate state (e.g. an annotation that carries metadata but
			// no audio), so leave it unbound instead of registering a binding that can
			// never resolve — which previously produced a spurious per-file error.
			if (String(sound_path).trim().empty())
				return;

			Project::interpolate(sound_path, Project::get()->directory());
			bind_stored_sound(sound_path);
			return;
		}
	}
}

void Annotation::bind_stored_sound(const String &sound_path)
{
	// Don't import the sound file here — it's already in the corpus (or will be
	// once loading finishes). Instead, record the binding so that bind_annotations()
	// can resolve it after the entire corpus is loaded.
	auto project = Project::get();

	// Try to bind immediately if the sound is already registered.
	auto it = project->files().find(sound_path);
	if (it != project->files().end())
	{
		auto snd = handle_cast<Sound>(it->second);
		if (snd)
			set_sound(snd, false);
	}
	else
	{
		// Defer: the sound might not be registered yet (depends on parse order).
		project->defer_annotation_binding(this, sound_path);
	}
}

const Event &Annotation::get_event(intptr_t layer, intptr_t event) const
{
	return m_layers.at(layer).events.at(event);
}

intptr_t Annotation::layer_count() const
{
	return m_layers.size();
}

void Annotation::create_layer(intptr_t index, const String &name, bool has_instants)
{
	Layer layer(name, has_instants);

	// Seed interval layers with a full-duration interval. See the header for the
	// semantic contract: this is for manual-annotation workflows that start from a
	// single interval and split it with anchors. Data-driven callers should use
	// `create_empty_layer` instead — otherwise this placeholder stays underneath the
	// real events and wins cache-order-based matching in the annotation view.
	if (!has_instants && has_sound())
	{
		layer.add_interval(0, m_sound->duration(), String());
	}

	if (index >= m_layers.size()) {
		m_layers.append(std::move(layer));
	}
	else {
		m_layers.insert(index, std::move(layer));
	}
	m_modified = true;
}

void Annotation::create_empty_layer(intptr_t index, const String &name, bool has_instants)
{
	Layer layer(name, has_instants);

	if (index >= m_layers.size()) {
		m_layers.append(std::move(layer));
	}
	else {
		m_layers.insert(index, std::move(layer));
	}
	m_modified = true;
}

void Annotation::remove_layer(intptr_t index)
{
	m_layers.remove_at(index);
	m_modified = true;
}

void Annotation::clear_layer(intptr_t index)
{
	m_layers[index].clear_texts();
	m_modified = true;
}

void Annotation::discard_changes()
{
	Element::discard_changes();
	m_modified = false;
}

void Annotation::duplicate_layer(intptr_t index, intptr_t new_index)
{
	auto copy = m_layers[index].duplicate(m_layers[index].label);

	if (new_index >= m_layers.size()) {
		m_layers.append(std::move(copy));
	}
	else {
		m_layers.insert(new_index, std::move(copy));
	}
	m_modified = true;
}

void Annotation::append_layer(Layer layer)
{
	m_layers.append(std::move(layer));
	m_modified = true;
}

void Annotation::move_layer(intptr_t from, intptr_t to)
{
	if (from == to) {
		return;
	}
	if (from < 0 || from >= m_layers.size() || to < 0 || to >= m_layers.size()) {
		throw error("Cannot move layer % to position %: the annotation has % layers", from + 1, to + 1, m_layers.size());
	}

	Layer layer = m_layers[from];
	m_layers.remove_at(from);
	if (to >= m_layers.size()) {
		m_layers.append(std::move(layer));
	}
	else {
		m_layers.insert(to, std::move(layer));
	}
	m_modified = true;
}

void Annotation::insert_layer(intptr_t index, Layer layer)
{
	if (index >= m_layers.size()) {
		m_layers.append(std::move(layer));
	}
	else {
		m_layers.insert(index, std::move(layer));
	}
	m_modified = true;
}

String Annotation::get_layer_label(intptr_t index) const
{
	return m_layers.at(index).label;
}

void Annotation::set_layer_label(intptr_t index, String value)
{
	m_layers.at(index).label = std::move(value);
	m_modified = true;
}

const Event *Annotation::find_enclosing_event(double start_time, double end_time, intptr_t layer) const
{
	return m_layers.at(layer).find_enclosing_event(start_time, end_time);
}

std::span<const Event> Annotation::get_slice(intptr_t layer_index, double start_time, double end_time) const
{
	return m_layers.at(layer_index).get_slice(start_time, end_time);
}

const Event *Annotation::find_event_starting_at(intptr_t layer_index, double time) const
{
	return m_layers.at(layer_index).find_event_starting_at(time);
}

const Event *Annotation::find_event_ending_at(intptr_t layer_index, double time) const
{
	return m_layers.at(layer_index).find_event_ending_at(time);
}

const Event *Annotation::find_previous_event(intptr_t layer_index, double time) const
{
	return m_layers.at(layer_index).find_previous_event(time);
}

const Event *Annotation::find_next_event(intptr_t layer_index, double time) const
{
	return m_layers.at(layer_index).find_next_event(time);
}

intptr_t Annotation::get_event_index(intptr_t layer_index, double time) const
{
	return m_layers.at(layer_index).get_event_index(time);
}

intptr_t Annotation::get_event_at_time(intptr_t layer_index, double time) const
{
	return m_layers.at(layer_index).find_index(time);
}

bool Annotation::layer_has_instants(intptr_t index) const
{
	return m_layers.at(index).has_instants;
}

void Annotation::add_interval(intptr_t index, double start, double end, const String &text)
{
	m_layers[index].add_interval(start, end, text);
	m_modified = true;
}

void Annotation::add_instant(intptr_t index, double time, const String &text)
{
	m_layers[index].add_instant(time, text);
	m_modified = true;
}

void Annotation::remove_interval(intptr_t index, double start, double end)
{
	double mid = start + (end - start) / 2;
	auto idx = m_layers[index].find_index(mid);
	if (idx >= 0) {
		m_layers[index].remove_event(idx);
	}
	m_modified = true;
}

void Annotation::remove_events(intptr_t index)
{
	m_layers[index].clear();
	m_modified = true;
}

void Annotation::add_anchor(intptr_t layer_index, double time)
{
	m_layers[layer_index].add_anchor(time);
	m_modified = true;
}

bool Annotation::remove_anchor(intptr_t layer_index, double time)
{
	bool ok = m_layers[layer_index].remove_anchor(time);
	if (ok) m_modified = true;
	return ok;
}

void Annotation::move_anchor(intptr_t layer_index, double from, double to)
{
	auto &layer = m_layers[layer_index];
	auto &ev = layer.events;
	auto n = ev.size();
	if (to < 0) throw error("Cannot move an anchor to a negative time (%)", to);

	if (layer.has_instants)
	{
		for (intptr_t i = 0; i < n; i++)
		{
			if (ev[i].start != from) continue;
			if ((i > 0 && to <= ev[i - 1].start) || (i + 1 < n && to >= ev[i + 1].start)) {
				throw error("Cannot move the instant at % to %: it would reach or pass a neighboring instant", from, to);
			}
			ev[i].start = to;
			ev[i].end = to;
			m_modified = true;
			return;
		}
		throw error("No instant at time % on layer %", from, layer_index + 1);
	}

	// The interval that starts at `from`, and the one that ends there (the previous one, unless there is a gap).
	intptr_t right = -1, left = -1;
	for (intptr_t i = 0; i < n; i++)
	{
		if (ev[i].start == from) right = i;
		if (ev[i].end == from) left = i;
	}
	if (right < 0 && left < 0) throw error("No anchor at time % on layer %", from, layer_index + 1);

	// The anchor can move between the other boundaries of the intervals it belongs to.
	double low = 0, high = std::numeric_limits<double>::infinity();
	if (left >= 0) low = std::max(low, ev[left].start);
	else if (right > 0) low = std::max(low, ev[right - 1].end);
	if (right >= 0) high = std::min(high, ev[right].end);
	else if (left + 1 < n) high = std::min(high, ev[left + 1].start);
	bool ok = (left >= 0 ? to > low : to >= low) && (right >= 0 ? to < high : to <= high);
	if (!ok) {
		throw error("Cannot move the anchor at % to %: it must stay between % and %", from, to, low, high);
	}

	if (left >= 0) ev[left].end = to;
	if (right >= 0) ev[right].start = to;
	m_modified = true;
}

double Annotation::duration()
{
	if (has_sound())
	{
		sound()->open();
		return sound()->duration();
	}
	open();
	double end = 0;
	for (auto &layer : m_layers) {
		if (!layer.events.empty()) end = std::max(end, layer.events.last().end);
	}
	return end;
}

} // namespace phonometrica
