// Phonometrica — research note, stored in Markdown (.md, or .phon-note; notes written before 1.0 hold HTML).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Its metadata (description and properties) is stored in the note itself, as YAML front matter (see
// phon/utils/front_matter.hpp), not in the project file:
//
//     ---
//     description: Outliers found in the second session
//     Speaker: F03
//     Age: 34
//     ---
//
// The key `description` is the description; every other key whose value is a one-line text, number or boolean is a
// property (a number or a boolean if the value is not quoted, unless the category already has another type). The
// other entries (lists, maps, values whose type does not match their category...) are kept as they are and written
// back unchanged.

#ifndef PHONOMETRICA_NOTE_HPP
#define PHONOMETRICA_NOTE_HPP

#include <phon/application/front_matter_document.hpp>

namespace phonometrica {

class Note final : public FrontMatterDocument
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

	// The front matter that the note is saved with: the entries read from the file, in their order and unchanged when
	// their value did not change, updated with the current description and properties. Empty without metadata.
	String front_matter() const;

	static void initialize(Runtime &rt);

private:

	void preload();

	void load() override;

	void write() override;

	bool content_modified() const override;

	String m_content;

	bool m_preloaded = false;
};



} // namespace phonometrica

#endif // PHONOMETRICA_NOTE_HPP
