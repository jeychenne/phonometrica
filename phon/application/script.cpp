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

#include <iterator>
#include <vector>
#include <phon/file.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/runtime.hpp>
#include <phon/application/script.hpp>
#include <phon/application/project.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

Script::Script(Directory *parent, String path) :
		FrontMatterDocument(parent, std::move(path))
{
	if (!has_path())
		return;
	// A missing or unreadable file is reported when the script is opened (or by the project, as a missing file).
	try
	{
		merge_metadata(File::read_all(m_path));
	}
	catch (std::exception &)
	{
	}
}

void Script::set_metadata(const std::set<Property> &properties, const String &description)
{
	bool modified = m_metadata_modified;
	const auto current = m_properties;
	for (auto &p : current)
	{
		if (!properties.count(p))
			remove_property(p);
	}
	for (auto &p : properties)
	{
		if (!m_properties.count(p))
			add_property(p, false);
	}
	m_description = description;
	m_metadata_modified = modified;
}

bool Script::has_metadata_changes() const
{
	return m_properties != m_merged_properties || m_description != m_merged_description;
}

String Script::merge_metadata(const String &text)
{
	// The changes made since the last call.
	const bool new_description = m_description != m_merged_description;
	std::vector<Property> added;
	std::vector<String> removed;
	for (auto &p : m_properties)
	{
		if (!m_merged_properties.count(p))
			added.push_back(p);
	}
	for (auto &p : m_merged_properties)
	{
		if (!has_category(p.category()))
			removed.push_back(p.category());
	}

	auto block = markdown::find_comment_block(text.view());
	read_front_matter(block.front_matter, false);

	// The metadata of the text, with these changes.
	std::set<Property> properties;
	auto erase = [&](const String &category) {
		for (auto it = properties.begin(); it != properties.end();)
			it = it->category() == category ? properties.erase(it) : std::next(it);
	};
	for (auto &p : m_read_properties)
	{
		if (p.valid())
			properties.insert(p);
	}
	for (auto &category : removed)
		erase(category);
	for (auto &p : added)
	{
		erase(p.category());
		properties.insert(p);
	}
	set_metadata(properties, new_description ? m_description : m_read_description);
	m_merged_properties = m_properties;
	m_merged_description = m_description;

	if (!new_description && added.empty() && removed.empty())
		return text;
	return markdown::replace_comment_block(text.view(), block, metadata_lines());
}

void Script::merge_project_metadata(xml_node meta_node)
{
	const auto properties = m_properties;
	const auto description = m_description;
	metadata_from_xml(meta_node);
	// The file wins: the project may have been saved by an older version since then.
	for (auto &p : properties)
		add_property(p, false);
	if (!description.empty())
		m_description = description;
	if (m_properties != properties || m_description != description)
		m_metadata_modified = true;
}

void Script::discard_changes()
{
	Document::discard_changes();
	m_text_in_view = false;
	set_metadata(m_merged_properties, m_merged_description);
	m_metadata_modified = false;
}

void Script::load()
{
	m_content = File::read_all(m_path);
	merge_metadata(m_content);
	m_text_in_view = false;
}

void Script::write()
{
	const auto properties = m_merged_properties;
	const auto description = m_merged_description;
	try
	{
		// Only the metadata changed: the file may be more recent than the text in memory, which may not have been read.
		if ((!m_content_modified || m_text_in_view) && filesystem::is_file(m_path))
			m_content = File::read_all(m_path);
		m_content = merge_metadata(m_content);
		write_file_atomically(m_path, std::string_view(m_content.data(), size_t(m_content.size())));
	}
	catch (...)
	{
		// The changes are still to be written.
		m_merged_properties = properties;
		m_merged_description = description;
		throw;
	}
}

bool Script::content_modified() const
{
	// The metadata is in the file.
	return m_content_modified || m_metadata_modified;
}

const String &Script::content() const
{
	return m_content;
}

void Script::set_content(String value, bool mutate)
{
	m_content = std::move(value);
	m_content_modified |= mutate;
	m_text_in_view = false;
}

String Script::label() const
{
	using namespace filesystem;
	return m_path.empty() ? "Untitled script" :  split_ext(base_name(m_path)).first;
}

String Script::browser_label() const
{
	using namespace filesystem;
	return m_path.empty() ? "Untitled script" : base_name(m_path);
}

void Script::initialize(Runtime &rt)
{

}

} // namespace phonometrica
