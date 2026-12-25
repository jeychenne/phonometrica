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
 * Purpose: Script file.                                                                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_HPP
#define PHONOMETRICA_SCRIPT_HPP

#include <set>
#include <phon/application/front_matter_document.hpp>

namespace phonometrica {

class Script final : public FrontMatterDocument
{
public:

	String class_name() const override { return "Script"; }

	// The metadata of a script with a path is read from its file at once: the project shows and searches it.
	explicit Script(Directory *parent, String path = String());

	// The text of the script, including the block of comments that holds its metadata.
	const String &content() const;

	void set_content(String value, bool mutate = true);

    // A script can only be modified in a script view. We don't update the script's content every time the text is
    // changed in the view. Instead, we inform the script that it has been modified with this method. When the view
    // is closed, the user will be asked whether they want to save the modifications or not. Modifications can also
    // be saved via the save button in the script view.
    void set_pending_modifications() { m_content_modified = true; m_text_in_view = true; }

	// The metadata of a script is in a block of comments at the top of its text (see markdown::CommentBlock), which can
	// be edited like the rest of the text. This function brings both sides together: the changes made to the metadata
	// since the last call (in the inspector, by a script...) are written into `text`, which is returned, and the script
	// takes all the other values from `text`. Without such changes, `text` is returned as it is.
	String merge_metadata(const String &text);

	// Whether the metadata changed since the last call of merge_metadata().
	bool has_metadata_changes() const;

	// Metadata that a project saved before version 1.0 stored: it completes the metadata of the file, and moves to the
	// file at the next save.
	void merge_project_metadata(xml_node meta_node) override;

	// The metadata goes back to the values of the last call of merge_metadata().
	void discard_changes() override;

	String label() const override;

	String browser_label() const override;

    static void initialize(Runtime &rt);

private:

	void load() override;

	void write() override;

	bool content_modified() const override;

	void set_metadata(const std::set<Property> &properties, const String &description);

	String m_content;

	// The metadata at the last call of merge_metadata().
	std::set<Property> m_merged_properties;
	String m_merged_description;

	// The view has a more recent text than m_content.
	bool m_text_in_view = false;

};



} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_HPP
