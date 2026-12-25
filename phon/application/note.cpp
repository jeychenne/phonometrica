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

#include <phon/file.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/runtime.hpp>
#include <phon/application/note.hpp>
#include <phon/application/project.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

Note::Note(Directory *parent, String path) :
		FrontMatterDocument(parent, std::move(path))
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

String Note::front_matter() const
{
	return markdown::write_front_matter(metadata_lines());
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
