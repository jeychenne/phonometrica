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
 * Created: 06/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <set>
#include <phon/file.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/runtime.hpp>
#include <phon/application/note.hpp>
#include <phon/application/project.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

using markdown::FrontMatterEntry;

static const char *DESCRIPTION_KEY = "description";

Note::Note(Directory *parent, String path) :
		Document(parent, std::move(path))
{
	if (has_path())
		preload();
}

void Note::preload()
{
	// A missing or unreadable file is reported when the note is opened (or by the project, as a missing file).
	try
	{
		String text = File::read_all(m_path);
		read_front_matter(markdown::split_front_matter(text.view()), true);
		m_preloaded = true;
	}
	catch (std::exception &)
	{
	}
}

// The property that an entry of the front matter stands for, or an invalid property if it does not stand for one.
static Property to_property(const FrontMatterEntry &e)
{
	try
	{
		const String &key = e.key;
		auto v = e.value.view();
		bool plain = e.kind == FrontMatterEntry::Kind::Plain;
		bool b = false;

		// A category has one type in the whole project: a value of another type is not a property.
		if (Property::has_category(key))
		{
			auto &type = Property::get_type(key);
			if (type == typeid(bool))
				return (plain && markdown::is_yaml_boolean(v, &b)) ? Property(key, b) : Property();
			if (type == typeid(double))
				return (plain && markdown::is_yaml_number(v)) ? Property(key, e.value.to_float()) : Property();
			return Property(key, e.value);
		}

		if (plain && markdown::is_yaml_boolean(v, &b))
			return Property(key, b);
		if (plain && markdown::is_yaml_number(v))
			return Property(key, e.value.to_float());
		return Property(key, e.value);
	}
	catch (std::exception &)
	{
		return Property();
	}
}

void Note::read_front_matter(markdown::FrontMatter fm, bool apply)
{
	m_front_matter = std::move(fm);
	m_uses.assign(m_front_matter.entries.size(), Use::Kept);
	m_read_properties.assign(m_front_matter.entries.size(), Property());
	m_read_description = String();

	bool has_description = false;
	std::set<String> categories;
	for (size_t i = 0; i < m_front_matter.entries.size(); i++)
	{
		auto &e = m_front_matter.entries[i];
		if (!e.is_scalar() || e.key.empty())
			continue;

		if (e.key == DESCRIPTION_KEY)
		{
			if (has_description)
				continue;
			has_description = true;
			m_uses[i] = Use::Description;
			m_read_description = e.value;
			if (apply)
				set_description(e.value, false);
			continue;
		}

		// A key that appears twice: the first one is the property, the other is kept.
		if (categories.count(e.key))
			continue;
		Property p = to_property(e);
		if (!p.valid())
			continue;
		categories.insert(e.key);
		m_uses[i] = Use::Property;
		m_read_properties[i] = p;
		if (apply)
			add_property(std::move(p), false);
	}
}

void Note::load()
{
	String text = File::read_all(m_path);
	std::string_view body;
	auto fm = markdown::split_front_matter(text.view(), &body);
	// The metadata read when the project was loaded may have been changed since: it is not read again.
	if (!m_preloaded)
	{
		read_front_matter(std::move(fm), true);
		m_preloaded = true;
	}
	m_content = String(body.data(), intptr_t(body.size()));
}

static String yaml_value(const Property &p)
{
	if (p.is_boolean())
		return p.boolean_value() ? String("true") : String("false");
	if (p.is_numeric())
		return p.value();
	return markdown::yaml_text(p.text_value().view());
}

String Note::front_matter() const
{
	std::vector<String> lines;
	std::set<String> written;
	bool description_written = false;

	auto current = [this](const String &category) -> Property {
		for (auto &p : properties())
		{
			if (p.category() == category)
				return p;
		}
		return Property();
	};

	for (size_t i = 0; i < m_front_matter.entries.size(); i++)
	{
		auto &e = m_front_matter.entries[i];
		switch (m_uses[i])
		{
			case Use::Description:
				if (description_written || description().empty())
					break;
				lines.push_back(description() == m_read_description
				                ? e.source : markdown::yaml_line(DESCRIPTION_KEY, markdown::yaml_text(description().view()).view()));
				description_written = true;
				break;
			case Use::Property:
			{
				Property p = current(e.key);
				if (!p.valid() || written.count(e.key))
					break; // removed since
				lines.push_back(p == m_read_properties[i] ? e.source : markdown::yaml_line(e.key.view(), yaml_value(p).view()));
				written.insert(e.key);
				break;
			}
			case Use::Kept:
				// An entry that is not metadata, unless the note now has a property (or a description) with its key.
				if (!e.key.empty() && (has_category(e.key) || (e.key == DESCRIPTION_KEY && !description().empty())))
					break;
				lines.push_back(e.source);
				break;
		}
	}

	if (!description_written && !description().empty())
	{
		lines.insert(lines.begin(), markdown::yaml_line(DESCRIPTION_KEY, markdown::yaml_text(description().view()).view()));
	}
	for (auto &p : properties())
	{
		if (!written.count(p.category()))
			lines.push_back(markdown::yaml_line(p.category().view(), yaml_value(p).view()));
	}

	return markdown::write_front_matter(lines);
}

void Note::write()
{
	// A change of metadata saves a note that was never opened: its text is needed.
	if (!loaded())
		open();

	String text = front_matter();
	if (!text.empty() && !m_content.empty())
		text.append("\n");
	text.append(m_content.view());
	write_file_atomically(m_path, std::string_view(text.data(), size_t(text.size())));

	// What was written is now what the file holds.
	read_front_matter(markdown::split_front_matter(text.view()), false);
}

bool Note::content_modified() const
{
	// The metadata is in the file.
	return m_content_modified || m_metadata_modified;
}

const String &Note::content() const
{
	return m_content;
}

void Note::set_content(String value, bool mutate)
{
	m_content = std::move(value);
	m_content_modified |= mutate;
}

String Note::label() const
{
	using namespace filesystem;
	return m_path.empty() ? "Untitled note" : split_ext(base_name(m_path)).first;
}

String Note::browser_label() const
{
	using namespace filesystem;
	return m_path.empty() ? "Untitled note" : base_name(m_path);
}

void Note::initialize(Runtime &rt)
{

}

} // namespace phonometrica
