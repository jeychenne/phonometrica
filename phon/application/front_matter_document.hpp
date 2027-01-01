// Phonometrica — a document that keeps its metadata in its own file, as YAML: a note (in its front matter) or a script
// (in a block of comments).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The project file does not store it.
//
// The key `description` is the description; every other key whose value is a one-line text, number or boolean is a
// property (a number or a boolean if the value is not quoted, unless the category already has another type). The
// other entries (lists, maps, values whose type does not match their category...) are kept as they are and written
// back unchanged.

#ifndef PHONOMETRICA_FRONT_MATTER_DOCUMENT_HPP
#define PHONOMETRICA_FRONT_MATTER_DOCUMENT_HPP

#include <vector>
#include <phon/application/vfs.hpp>
#include <phon/utils/front_matter.hpp>

namespace phonometrica {

class FrontMatterDocument : public Document
{
public:

	bool needs_metadata_node() const override { return false; }

protected:

	using Document::Document;

	// Take the entries of a file. With `apply`, the description and the properties are given to the document.
	void read_front_matter(markdown::FrontMatter fm, bool apply);

	// The entries that the file is saved with: those read from the file, in their order and unchanged when their value
	// did not change, updated with the current description and properties. Empty without metadata.
	std::vector<String> metadata_lines() const;

	// What an entry of the front matter was read as.
	enum class Use : uint8_t { Kept, Description, Property };

	markdown::FrontMatter m_front_matter;

	// One per entry of m_front_matter: its use, and the property or description it was read as (to tell whether it
	// changed since).
	std::vector<Use> m_uses;
	std::vector<Property> m_read_properties;
	String m_read_description;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FRONT_MATTER_DOCUMENT_HPP
