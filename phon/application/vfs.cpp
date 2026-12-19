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

#include <phon/application/vfs.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/project.hpp>
#include <phon/runtime.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

Signal<const String &, const String &, int> Element::request_progress;
Signal<int> Element::update_progress;
Signal<> Document::file_modified;

Element::Element(Directory *parent) :
		m_parent(parent)
{

}

void Element::set_parent(Directory *parent, bool mutate)
{
	if (m_parent) m_parent->remove(Handle<Element>(this), mutate);
	m_parent = parent;
}

bool Element::modified() const
{
	return m_content_modified;
}

void Element::discard_changes()
{
	m_content_modified = false;
}

void Element::detach(bool mutate)
{
	if (m_parent)
	{
		m_parent->remove(Handle<Element>(this), mutate);
		set_parent(nullptr, mutate);
	}
}

void Element::move_to(Directory *new_parent, intptr_t pos)
{
	new_parent->insert(pos, Handle<Element>(this));
}

const Directory *Element::toplevel() const
{
    return m_parent ? m_parent->toplevel() : nullptr;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

Directory::Directory(Directory *parent, String label) :
		Element(parent), m_label(std::move(label))
{

}

String Directory::label() const
{
	return m_label;
}

Directory::iterator Directory::begin() noexcept
{
	return m_content.begin();
}

Directory::const_iterator Directory::begin() const noexcept
{
	return m_content.begin();
}

Directory::iterator Directory::end() noexcept
{
	return m_content.end();
}

Directory::const_iterator Directory::end() const noexcept
{
	return m_content.end();
}

Directory::reverse_iterator Directory::rbegin() noexcept
{
	return m_content.rbegin();
}

Directory::const_reverse_iterator Directory::rbegin() const noexcept
{
	return m_content.rbegin();
}

Directory::reverse_iterator Directory::rend() noexcept
{
	return m_content.rend();
}

Directory::const_reverse_iterator Directory::rend() const noexcept
{
	return m_content.rend();
}

bool Directory::empty() const
{
	return m_content.empty();
}

Handle<Element> &Directory::get(intptr_t i)
{
	return m_content[i];
}

const Handle<Element> &Directory::get(intptr_t i) const
{
	return m_content[i];
}

void Directory::append(Handle<Element> node, bool mutate)
{
	node->set_parent(this, mutate);
	m_content.push_back(std::move(node));
	set_modified(mutate);
}

void Directory::insert(intptr_t pos, Handle<Element> node)
{
	node->set_parent(this);
	if (pos < 0) {
		m_content.append(std::move(node));
	}
	else {
		m_content.insert(pos, std::move(node));
	}
	// insertion is always triggered by the user, so it always mutates the folder.
	set_modified(true);
}

bool Directory::modified() const
{
	for (auto &f : m_content) {
		if (f->modified()) {
			return true;
		}
	}

	return m_content_modified;
}

void Directory::remove(const Handle<Element> &node, bool mutate)
{
	m_content.remove(node);
	set_modified(mutate);
}

void Directory::discard_changes()
{
	for (auto &f : m_content) {
		f->discard_changes();
	}

	Element::discard_changes();
}

void Directory::to_xml(xml_node root)
{
	auto node = root.append_child(class_name().data());
	auto attr = node.append_attribute("label");
	attr.set_value(label().data());

	for (auto &file : m_content) {
		file->to_xml(node);
	}
}

intptr_t Directory::size() const
{
	return m_content.size();
}

void Directory::save_content()
{
	for (auto &file : m_content)
	{
		if (file->is<Document>() && file->modified())
		{
			// A document without a file (such as a dataset made by predict() or filter() in a script) lives in
			// memory only: there is nowhere to save it.
			auto vf = static_cast<Document*>(file.get());
			if (vf->has_path())
				vf->save();
		}
		else if (file->is<Directory>())
        {
		    auto folder = static_cast<Directory*>(file.get());
		    folder->save_content();
        }
	}

	m_content_modified = false;
}

bool Directory::expanded() const
{
	return m_expanded;
}

void Directory::set_expanded(bool value)
{
	m_expanded = value;
}

void Directory::set_label(String value)
{
	m_label = std::move(value);
	m_content_modified = true;
}

void Directory::clear(bool mutate)
{
	m_content.clear();
	m_content_modified |= mutate;
	m_expanded = false;
}

const Directory *Directory::toplevel() const
{
    auto root = this;

    while (root->parent()) {
        root = root->parent();
    }

    return root;
}

void Directory::add_subfolder(const String &name)
{
	append(Handle<Directory>::make(this, name));
}

void Directory::set_modified(bool value)
{
    m_content_modified |= value;
    // Expand modified directories so that changes are easier to see in the file manager.
    m_expanded |= value;
}

bool Directory::contains(const Element *node) const
{
	for (auto &item : m_content)
	{
		if (item.get() == node) {
			return true;
		}
	}

	return false;
}

bool Directory::quick_search(const String &text) const
{
	for (auto &vnode : m_content)
	{
		if (vnode->quick_search(text)) {
			return true;
		}
	}

	return label().icontains(text);
}

void Directory::sort()
{
	auto sorter = [](const Handle<Element> &n1, const Handle<Element> &n2) { return n1->label() < n2->label(); };
	std::sort(m_content.begin(), m_content.end(), sorter);
	m_content_modified = true;
}


////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

Document::Document(Directory *parent, String path) :
		Element(parent), m_path(std::move(path))
{

}

String Document::label() const
{
	return m_path.empty() ? "Untitled" : filesystem::split_ext(filesystem::base_name(m_path)).first;
}

String Document::browser_label() const
{
	return m_path.empty() ? "Untitled" : filesystem::base_name(m_path);
}

const String &Document::path() const
{
	return m_path;
}

void Document::set_path(String path, bool mutate)
{
	m_path = std::move(path);
	m_metadata_modified |= mutate;
}

MissingFile::MissingFile(Directory *parent, String kind, String path, xml_node entry) :
	Element(parent), m_kind(std::move(kind)), m_path(std::move(path)), m_entry(std::make_shared<xml_document>())
{
	m_entry->append_copy(entry);
}

String MissingFile::label() const
{
	return filesystem::base_name(m_path);
}

xml_node MissingFile::entry() const
{
	return m_entry->first_child();
}

void MissingFile::to_xml(xml_node root)
{
	root.append_copy(entry());
}

bool MissingFile::quick_search(const String &text) const
{
	return label().icontains(text);
}

void Document::write_recovery_copy(const String &path)
{
	open();
	String own_path = m_path;
	ModifiedFlag content = m_content_modified;
	m_path = path;
	try
	{
		write();
	}
	catch (...)
	{
		m_path = std::move(own_path);
		m_content_modified = content;
		throw;
	}
	m_path = std::move(own_path);
	m_content_modified = content;
}

void Document::restore_content(const String &path)
{
	String own_path = m_path;
	m_path = path;
	try
	{
		load();
	}
	catch (...)
	{
		m_path = std::move(own_path);
		throw;
	}
	m_path = std::move(own_path);
	m_loaded = true;
	m_content_modified = true;
}

void Document::open()
{
	if (!m_loaded)
	{
		try
		{
			load();
			m_loaded = true;
		}
		catch (std::exception &e)
		{
			throw error("Cannot open file \"%\": %", this->path(), e.what());
		}
	}
}

void Document::save()
{
	try
	{
		if (!modified()) return;

		save_metadata();

		if (content_modified())
		{
			assert(!m_path.empty());
			write();
		}

		m_content_modified = false;
		m_metadata_modified = false;
	}
	catch (SaveError &)
	{
		// Already names the file and the reason. The document stays modified.
		throw;
	}
	catch (std::exception &e)
	{
		throw error("Could not save file \"%\": %", m_path, e.what());
	}
}

void Document::add_property(Property p, bool mutate)
{
	// There can only be one property per category.
	remove_property(p.category());
	m_properties.insert(std::move(p));
	m_metadata_modified |= mutate;
	Property::touch();
}

bool Document::remove_property(const Property &p)
{
	bool erased = m_properties.erase(p) > 0;
	m_metadata_modified |= erased;
	if (erased) Property::touch();

	return erased;
}

bool Document::remove_property(const String &category)
{
	for (auto &p : m_properties)
	{
		if (p.category() == category) {
			return remove_property(p);
		}
	}

	return false;
}

String Document::get_property_value(const String &category) const
{
	for (auto &p : m_properties)
	{
		if (p.category() == category) {
			return p.value();
		}
	}

	return String();
}

void Document::freeze_properties() const
{
	for (auto &p : m_properties) {
		p.freeze();
	}
}

Property Document::get_property(const String &category) const
{
	for (auto &p : m_properties)
	{
		if (p.category() == category) {
			return p;
		}
	}

	return Property();
}

const String &Document::description() const
{
	return m_description;
}

void Document::set_description(String value, bool mutate)
{
	m_description = std::move(value);
	m_metadata_modified |= mutate;
}

void Document::to_xml(xml_node root)
{
	// A document in memory only (see Directory::save_content) is not part of the saved project: it could not be
	// loaded again from an empty path.
	if (!has_path())
		return;

	auto node = root.append_child("Document");
	auto cls_attr = node.append_attribute("class");
	cls_attr.set_value(class_name().data());

	// Always store the path as a child <Path> node for consistency.
	String path = m_path;
	auto project = Project::get();
	Project::compress(path, project->directory());
	add_data_node(node, "Path", path);

	// Embed metadata (description + properties) directly in the project file.
	// Subclasses like Annotation may always need a Metadata node (e.g. for the
	// bound sound path), so we ask them via needs_metadata_node().
	if (needs_metadata_node())
	{
		auto meta_node = node.append_child("Metadata");
		metadata_to_xml(meta_node);
	}
}

bool Document::has_path() const
{
	return !m_path.empty();
}

bool Document::needs_metadata_node() const
{
	return has_properties() || !m_description.empty();
}

const std::set<Property> &Document::properties() const
{
	return m_properties;
}

bool Document::has_category(const String &category) const
{
	for (auto &p : m_properties)
	{
		if (p.category() == category) {
			return true;
		}
	}

	return false;
}

void Document::remove_property(const String &category, const String &value)
{
	for (auto it = m_properties.begin(); it != m_properties.end(); it++)
	{
		if (it->category() == category && it->value() == value)
		{
			m_properties.erase(it);
			m_metadata_modified = true;
			Property::touch();

			return;
		}
	}
}

bool Document::has_properties() const
{
	return !m_properties.empty();
}

void Document::save_metadata()
{
	// Metadata for all files is now embedded in the project file via to_xml().
	// Native formats (e.g. .phon-annot) additionally write metadata in their own files
	// via their write() override, but the base implementation is a no-op.
}

bool Document::loaded() const
{
	return m_loaded;
}

bool Document::modified() const
{
	return m_metadata_modified || Element::modified();
}

bool Document::uses_external_metadata() const
{
	// All metadata is now embedded in the project file.
	return false;
}

Array<String> Document::property_list() const
{
    Array<String> result;

    for (auto &p : m_properties)
    {
        result.append(p.to_string());
    }

    return result;
}

bool Document::content_modified() const
{
	return m_content_modified;
}

void Document::metadata_to_xml(xml_node meta_node)
{
	// The root node is "Metadata" so that subclasses can add additional metadata.
	add_data_node(meta_node, "Description", description());
	auto properties_node = meta_node.append_child("Properties");

	for (auto &prop : properties())
	{
		auto prop_node = properties_node.append_child("Property");
		auto attr = prop_node.append_attribute("type");
		attr.set_value(prop.xml_type_name());
		add_data_node(prop_node, "Category", prop.category());
		add_data_node(prop_node, "Value", prop.value());
	}
}

void Document::metadata_from_xml(xml_node meta_node)
{
	static std::string_view desc_tag = "Description";
	static std::string_view properties_tag = "Properties";
	static std::string_view property_tag = "Property";

	for (auto node = meta_node.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == desc_tag)
		{
			set_description(node.text().get(), false);
		}
		else if (node.name() == properties_tag)
		{
			for (auto subnode = node.first_child(); subnode; subnode = subnode.next_sibling())
			{
				if (subnode.name() == property_tag)
				{
					auto attr = subnode.attribute("type");
					auto &type = Property::parse_xml_type_name(attr.value());
					auto prop = parse_property(subnode, type);
					add_property(std::move(prop), false);
				}
			}
		}
	}
}

void Document::merge_project_metadata(xml_node meta_node)
{
	auto properties = m_properties;
	auto description = m_description;
	metadata_from_xml(meta_node);
	if (m_properties != properties || m_description != description)
		m_metadata_modified = true;
}

Property Document::parse_property(xml_node prop_node, const std::type_info &type)
{
	static std::string_view category_tag = "Category";
	static std::string_view value_tag = "Value";
	String category;

	for (auto node = prop_node.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == category_tag)
		{
			category = node.text().get();
		}
		else if (node.name() == value_tag)
		{
			if (category.empty()) {
				throw error("Empty property category in annotation file");
			}

			String value = node.text().get();

			if (type == typeid(String))
			{
				return Property(category, value);
			}
			if (type == typeid(double))
			{
				return Property(category, value.to_float());
			}
			assert(type == typeid(bool));

			return Property(category, value.to_bool(true));
		}
	}

	throw error("Invalid property node in annotation file");
}

void Document::reload()
{
	m_loaded = false;
	discard_changes();
	load();
	m_loaded = true;
}

bool Document::quick_search(const String &text) const
{
	for (auto &prop : m_properties)
	{
		if (prop.value().icontains(text)) {
			return true;
		}
	}

	return label().icontains(text) ||  m_description.icontains(text);
}

bool Document::anchored() const
{
	return has_path();
}

void Document::initialize(Runtime &rt)
{
	using namespace bindings;

	// add_property(doc, category, value): value may be a String, Boolean or Number
	// (the old native took Object and type-checked at runtime; typed overloads now).
	rt.add_function("add_property", [](Isolate &iso, Document &doc, const String &category, const String &value) {
		guarded(iso, [&] {
			doc.add_property(Property(category, std::any(value)));
			Document::file_modified();
			return 0;
		});
	});
	rt.add_function("add_property", [](Isolate &iso, Document &doc, const String &category, bool value) {
		guarded(iso, [&] {
			doc.add_property(Property(category, std::any(value)));
			Document::file_modified();
			return 0;
		});
	});
	rt.add_function("add_property", [](Isolate &iso, Document &doc, const String &category, double value) {
		guarded(iso, [&] {
			doc.add_property(Property(category, std::any(value)));
			Document::file_modified();
			return 0;
		});
	});

	rt.add_function("remove_property", [](Isolate &iso, Document &doc, const String &category) {
		guarded(iso, [&] {
			doc.remove_property(category);
			Document::file_modified();
			return 0;
		});
	});

	rt.add_function("get_property", [](Isolate &iso, Document &doc, const String &category) -> Variant {
		return guarded(iso, [&]() -> Variant {
			auto prop = doc.get_property(category);
			if (prop.valid())
			{
				if (prop.is_text())
					return Variant::make(prop.value());
				else if (prop.is_numeric())
					return Variant::make(prop.numeric_value());
				else if (prop.is_boolean())
					return Variant::make(prop.boolean_value());
				else
					throw error("[Internal error] Invalid property type");
			}
			return Variant();
		});
	});
	// get_properties(doc): every property of a document, as a Table from category to value (text, number or Boolean).
	rt.add_function("get_properties", [](Document &doc) -> Table {
		Table out;
		for (auto &prop : doc.properties())
		{
			Variant value;
			if (prop.is_numeric()) value = Variant::make(prop.numeric_value());
			else if (prop.is_boolean()) value = Variant::make(prop.boolean_value());
			else value = Variant::make(prop.value());
			out.set(Variant::make(prop.category()), value);
		}
		return out;
	});
}


} // namespace phonometrica
