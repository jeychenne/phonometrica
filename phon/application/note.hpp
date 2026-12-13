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
 * Purpose: Research note, stored in Markdown (.md, or .phon-note; notes written before 1.0 hold HTML). Its metadata   *
 * (description and properties) is stored in the note itself, as YAML front matter (see phon/utils/front_matter.hpp), *
 * not in the project file:                                                                                            *
 *                                                                                                                     *
 *     ---                                                                                                             *
 *     description: Outliers found in the second session                                                               *
 *     Speaker: F03                                                                                                    *
 *     Age: 34                                                                                                         *
 *     ---                                                                                                             *
 *                                                                                                                     *
 * The key `description` is the description; every other key whose value is a one-line text, number or boolean is a  *
 * property (a number or a boolean if the value is not quoted, unless the category already has another type). The    *
 * other entries (lists, maps, values whose type does not match their category...) are kept as they are and written   *
 * back unchanged.                                                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_NOTE_HPP
#define PHONOMETRICA_NOTE_HPP

#include <vector>
#include <phon/application/vfs.hpp>
#include <phon/utils/front_matter.hpp>

namespace phonometrica {

class Note final : public Document
{
public:

	String class_name() const override { return "Note"; }

	// The metadata of a note with a path is read from its file at once (the project shows and searches it), its text
	// when the note is opened.
	explicit Note(Directory *parent, String path = String());

	// The text of the note, without its front matter.
	const String &content() const;

	void set_content(String value, bool mutate = true);

	// Like Script: modifications are deferred until the view is closed.
	void set_pending_modifications() { m_content_modified = true; }

	String label() const override;

	String browser_label() const override;

	// The metadata of a note is in the note: the project file does not store it.
	bool needs_metadata_node() const override { return false; }

	// The front matter that the note is saved with: the entries read from the file, in their order and unchanged when
	// their value did not change, updated with the current description and properties. Empty without metadata.
	String front_matter() const;

	static void initialize(Runtime &rt);

private:

	// What an entry of the front matter was read as.
	enum class Use : uint8_t { Kept, Description, Property };

	void preload();

	void read_front_matter(markdown::FrontMatter fm, bool apply);

	void load() override;

	void write() override;

	bool content_modified() const override;

	String m_content;

	markdown::FrontMatter m_front_matter;

	// One per entry of m_front_matter: its use, and the property or description it was read as (to tell whether it
	// changed since).
	std::vector<Use> m_uses;
	std::vector<Property> m_read_properties;
	String m_read_description;

	bool m_preloaded = false;
};



} // namespace phonometrica

#endif // PHONOMETRICA_NOTE_HPP
