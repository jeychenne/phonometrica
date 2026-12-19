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

#include <phon/runtime.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/bindings.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

Bookmark::Bookmark(Directory *parent) :
		Element(parent)
{

}


Bookmark::Bookmark(Directory *parent, String title) :
		Element(parent), m_title(std::move(title))
{

}

String Bookmark::label() const
{
	return m_title;
}

void Bookmark::set_notes(const String &value, bool mutate)
{
	m_notes = value;
	m_content_modified |= mutate;
}

bool Bookmark::quick_search(const String &text) const
{
	return m_title.to_lower().contains(text) || m_notes.to_lower().contains(text);
}

void Bookmark::set_title(const String &value)
{
	m_title = value;
	m_content_modified = true;
}

TimeStamp::TimeStamp(Directory *parent, String title, Handle<Annotation> annot, size_t layer,
					 double start, double end, String match, std::pair<String, String> context) :
		Bookmark(parent, std::move(title)), m_annot(std::move(annot)), m_target(std::move(match)),
		m_context(std::move(context))
{
	m_layer = layer;
	m_start = start;
	m_end = end;
}

void TimeStamp::to_xml(xml_node root)
{
	auto node = root.append_child("Bookmark");
	auto attr = node.append_attribute("type");
	attr.set_value(class_name().data());

	String path(m_annot->path());
	Project::compress(path, Project::get()->directory());

	add_data_node(node, "Title", m_title);
	add_data_node(node, "Notes", m_notes);
	add_data_node(node, "LeftContext", m_context.first);
	add_data_node(node, "Match", m_target);
	add_data_node(node, "RightContext", m_context.second);
	add_data_node(node, "Annotation", path);
	add_data_node(node, "Layer", String::convert(intptr_t(m_layer)));
	add_data_node(node, "Start", String::convert(m_start));
	add_data_node(node, "End", String::convert(m_end));
}

String TimeStamp::tooltip() const
{
	String s("File:\n");
	s.append(filesystem::base_name(m_annot->path()));

	// Build the "Match:" line. Annotation-view bookmarks have no KWIC context
	// (m_context.first and m_context.second are both empty), so we only include
	// the surrounding spaces when there is actually context to show.
	if (!m_target.empty() || !m_context.first.empty() || !m_context.second.empty())
	{
		s.append("\nMatch:\n");
		if (!m_context.first.empty())
		{
			s.append(m_context.first);
			s.append(' ');
		}
		s.append(m_target);
		if (!m_context.second.empty())
		{
			s.append(' ');
			s.append(m_context.second);
		}
	}

	if (!m_notes.empty())
	{
		s.append("\nNotes:\n");
		s.append(m_notes);
	}

	return s;
}

void TimeStamp::initialize(Runtime &rt)
{
	using namespace bindings;
	// add_bookmark(annot, layer, t1, t2, title [, notes]): a bookmark on a stretch of an annotation's layer (by number
	// or name), as "Bookmark this selection" in the annotation view. Returns the bookmark.
	auto add = [](Isolate &iso, Annotation &annot, const Variant &layer, double t1, double t2, const String &title,
	              const String &notes) -> Handle<TimeStamp> {
		annot.open();
		auto k = script_layer_index(iso, annot, layer);
		return guarded(iso, [&] {
			if (!(t1 >= 0 && t2 >= t1)) throw error("add_bookmark: the times must satisfy 0 <= t1 <= t2");
			if (title.empty()) throw error("add_bookmark: the title is empty");
			// The text shown with the bookmark: the event at the middle of the stretch, if there is one.
			auto e = annot.get_event_at_time(k, (t1 + t2) / 2);
			String text = e >= 0 ? annot.get_event(k, e).text : String();
			auto bm = Handle<TimeStamp>::make(nullptr, title, Handle<Annotation>(&annot), (size_t) k, t1, t2, text,
			                                  std::make_pair(String(), String()));
			bm->set_notes(notes);
			Project::get()->add_bookmark(bm);
			Project::get()->modify();
			Project::updated();
			return bm;
		});
	};
	rt.add_function("add_bookmark", [add](Isolate &iso, Annotation &annot, const Variant &layer, double t1, double t2,
	                                      const String &title) -> Handle<TimeStamp> {
		return add(iso, annot, layer, t1, t2, title, String());
	});
	rt.add_function("add_bookmark", [add](Isolate &iso, Annotation &annot, const Variant &layer, double t1, double t2,
	                                      const String &title, const String &notes) -> Handle<TimeStamp> {
		return add(iso, annot, layer, t1, t2, title, notes);
	});
}

} // namespace phonometrica
