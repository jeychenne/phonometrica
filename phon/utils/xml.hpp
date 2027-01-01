// Phonometrica — XML processing.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_XML_HPP
#define PHONOMETRICA_XML_HPP

#include <phon/third_party/pugixml/pugixml.hpp>
#include <phon/error.hpp>
#include <phon/utils/atomic_file.hpp>

namespace phonometrica {

using namespace pugi;

static inline
void add_data_node(xml_node root, std::string_view name, std::string_view data)
{
	auto node = root.append_child(name.data());
	auto data_node = node.append_child(node_pcdata);
	data_node.set_value(data.data());
}


static inline
xml_node read_xml(xml_document &doc, const String &path)
{
	xml_node root;

#if PHON_WINDOWS
	auto wpath = path.to_wide();
	auto result = doc.load_file(wpath.data());
#else
	auto result = doc.load_file(path.data());
#endif

	if (!result) {
		throw error(result.description());
	}

	do {
		root = doc.first_child();
	}
	while (root.type() == node_declaration || root.type() == node_doctype);

	return root;
}


// Save an XML document atomically (see atomic_file.hpp): the file is replaced only once the whole document has been
// written and flushed. Throws SaveError, naming the file and the reason, if it cannot be saved.
static inline
void write_xml(const xml_document &doc, const String &path, const char *indent = "\t",
               unsigned int flags = format_default, xml_encoding encoding = encoding_auto)
{
	AtomicFile file(path);
	xml_writer_file writer(file.handle());
	doc.save(writer, indent, flags, encoding);
	file.commit();
}

} // namespace phonometrica

#endif // PHONOMETRICA_XML_HPP
