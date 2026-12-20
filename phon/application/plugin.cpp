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
 * Created: 17/09/2019                                                                                                 *
 *                                                                                                                     *
 * purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/application/constants.hpp>
#include <phon/application/plugin.hpp>
#include <phon/error.hpp>
#include <phon/runtime.hpp>
#include <phon/table.hpp>
#include <phon/list.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/print.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/utils/version.hpp>
#include <algorithm>

namespace phonometrica {

namespace {

Variant key(const char *k)
{
	return Variant::make(String(k));
}

// An optional string field of the manifest: empty if absent, an error if it is not a string.
String string_field(const Table &table, const char *name, const String &plugin)
{
	auto v = table.get(key(name));
	if (v.is_null()) {
		return String();
	}
	if (!v.is<String>()) {
		throw error("Error in plugin %: the \"%\" key in description.phon must be a string", plugin, name);
	}
	return v.to<String>();
}

bool is_version(const String &s)
{
	return utils::parse_version(std::string_view(s.data(), (size_t) s.size())).has_value();
}

char ascii_lower(char c)
{
	return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
}

} // namespace

bool Plugin::is_valid_id(const String &id)
{
	if (id.empty()) return false;
	auto data = id.data();
	auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
	if (!letter(data[0])) return false;
	for (intptr_t i = 1; i < id.size(); i++)
	{
		char c = data[i];
		if (!letter(c) && !(c >= '0' && c <= '9') && c != '-' && c != '_') return false;
	}
	return true;
}

bool Plugin::same_id(const String &a, const String &b)
{
	if (a.size() != b.size()) return false;
	for (intptr_t i = 0; i < a.size(); i++)
	{
		if (ascii_lower(a.data()[i]) != ascii_lower(b.data()[i])) return false;
	}
	return true;
}

Plugin::Manifest Plugin::read_manifest(Runtime &rt, const String &path, const String &default_id)
{
	auto folder = filesystem::base_name(path);
	auto desc_path = filesystem::join(path, "description.phon");

	if (!filesystem::exists(desc_path))
	{
		if (filesystem::exists(filesystem::join(path, "description.json"))) {
			throw error("Plugin \"%\" is not compatible with this version of Phonometrica: \"description.json\" "
			            "should be renamed to \"description.phon\"", folder);
		}
		throw error("File \"description.phon\" does not exist in plugin %", folder);
	}

	// The manifest is data: read_literal_file builds the table from the syntax tree and refuses anything that
	// would have to run, so no plugin code runs before the plugin is accepted.
	Variant result;
	try
	{
		result = rt.read_literal_file(desc_path);
	}
	catch (const SyntaxError &e)
	{
		throw error("Error in %, line %: %", desc_path, (intptr_t) e.line, e.what());
	}
	if (!result.is<Table>()) {
		throw error("File \"%\" must contain a table", desc_path);
	}

	return parse_manifest(result, default_id.empty() ? folder : default_id);
}

Plugin::Manifest Plugin::read_manifest_text(Runtime &rt, const String &text, const String &default_id)
{
	Variant result;
	try
	{
		result = rt.read_literal(text);
	}
	catch (const SyntaxError &e)
	{
		throw error("Error in description.phon, line %: %", (intptr_t) e.line, e.what());
	}
	if (!result.is<Table>()) {
		throw error("description.phon must contain a table");
	}

	return parse_manifest(result, default_id);
}

Plugin::Manifest Plugin::parse_manifest(const Variant &value, const String &folder)
{
	auto table = value.to<Table>();

	Manifest m;
	m.name = string_field(table, "name", folder);
	if (m.name.empty()) {
		throw error("Plugin % has no \"name\" key in description.phon", folder);
	}

	m.id = string_field(table, "id", m.name);
	if (m.id.empty())
	{
		m.id = folder;
		if (!is_valid_id(m.id)) {
			throw error("Error in plugin %: \"%\" cannot be used as its id. Add an \"id\" key to description.phon "
			            "(letters, digits, '-' and '_', starting with a letter)", m.name, folder);
		}
	}
	else if (!is_valid_id(m.id))
	{
		throw error("Error in plugin %: invalid id \"%\" in description.phon (use letters, digits, '-' and '_', "
		            "starting with a letter)", m.name, m.id);
	}

	m.version = string_field(table, "version", m.name);
	if (!m.version.empty() && !is_version(m.version)) {
		throw error("Error in plugin %: invalid version \"%\" in description.phon (expected numbers separated by "
		            "dots, such as \"1.2.0\")", m.name, m.version);
	}

	m.min_version = string_field(table, "requires", m.name);
	if (!m.min_version.empty() && !is_version(m.min_version)) {
		throw error("Error in plugin %: invalid \"requires\" value \"%\" in description.phon (expected a "
		            "Phonometrica version, such as \"1.0\")", m.name, m.min_version);
	}

	m.repository = string_field(table, "repository", m.name);

	auto desc_v = table.get(key("description"));
	if (!desc_v.is_null())
	{
		if (desc_v.is<List>())
		{
			auto list = desc_v.to<List>();
			for (intptr_t i = 1; i <= list.size(); i++)
			{
				auto item = list.get(i);
				if (!item.is<String>()) {
					throw error("Error in plugin %: the \"description\" list must contain strings", m.name);
				}
				m.description.append(item.to<String>());
			}
		}
		else if (desc_v.is<String>())
		{
			m.description = desc_v.to<String>();
		}
		else
		{
			throw error("Error in plugin %: \"description\" must be a string or a list of strings", m.name);
		}
	}

	auto actions_v = table.get(key("actions"));
	if (!actions_v.is_null())
	{
		if (!actions_v.is<List>()) {
			throw error("Error in plugin %: actions must be a list", m.name);
		}
		auto actions = actions_v.to<List>();
		for (intptr_t i = 1; i <= actions.size(); i++)
		{
			auto action_var = actions.get(i);
			if (!action_var.is<Table>()) {
				throw error("Error in plugin %: actions in description.phon must be tables", m.name);
			}
			auto action = action_var.to<Table>();
			Action a;
			a.name = string_field(action, "name", m.name);
			if (a.name.empty()) {
				throw error("Error in plugin %: action in description.phon has no \"name\" key", m.name);
			}
			a.target = string_field(action, "target", m.name);
			if (a.target.empty()) {
				throw error("Error in plugin %: action \"%\" in description.phon has no \"target\" key", m.name, a.name);
			}
			if (auto ext = filesystem::ext(a.target, true); ext == ".html" || ext == ".htm") {
				throw error("Error in plugin %: the page \"%\" of action \"%\" must be written in Markdown (.md)", m.name,
				            a.target, a.name);
			}
			a.shortcut = string_field(action, "shortcut", m.name);
			m.actions.push_back(std::move(a));
		}
	}

	return m;
}

String Plugin::check_requirement(const Manifest &manifest)
{
	if (manifest.min_version.empty()) {
		return String();
	}
	auto needed = utils::parse_version(std::string_view(manifest.min_version.data(), (size_t) manifest.min_version.size()));
	// read_manifest refuses a malformed value, so this only guards against a manifest built elsewhere.
	if (!needed) {
		return utils::format("Plugin % has an invalid \"requires\" value: \"%\"", manifest.name, manifest.min_version);
	}
	// A development build counts as the version it leads up to: the development builds of 1.0 meet "requires": "1.0"
	// (VersionNumber sorts them before the release), so that plugins can be tested before the release. Only a
	// requirement that names a development build itself (a 4th component) is compared with the full version.
	auto running = utils::current_version();
	if (needed->devel == 0) {
		running.devel = 0;
	}
	if (*needed > running)
	{
		String label = manifest.name;
		if (!manifest.version.empty()) {
			label.append(' ');
			label.append(manifest.version);
		}
		return utils::format("Plugin % needs Phonometrica % or later; this is Phonometrica %", label,
		                     manifest.min_version, String(utils::get_version().c_str()));
	}
	return String();
}

Plugin::Plugin(Runtime &rt, String path, Manifest manifest) :
	runtime(rt), m_path(std::move(path)), m_manifest(std::move(manifest))
{
	if (auto msg = check_requirement(m_manifest); !msg.empty()) {
		throw error(msg);
	}

	for (auto &action : m_manifest.actions)
	{
		auto file = target_path(action);
		if (!filesystem::is_file(file)) {
			throw error("Error in plugin %: cannot find file \"%\"", label(), file);
		}
	}

	// initialize.phon is the plugin's module: its top-level names live in their own namespace (not the console's),
	// and the plugin's scripts see its public names bare.
	auto script = filesystem::join(m_path, "initialize.phon");
	if (filesystem::exists(script)) {
		// Its imports are looked for in the plugin folder, then in Scripts/ (where the modules it shares with the
		// actions live).
		m_module = runtime.load_module(script, { get_script_directory() });
	}

	parse_protocols();
}

Plugin::~Plugin()
{
	// Give the plugin a chance to clean up. A destructor must not throw: report the error instead.
	auto script = filesystem::join(m_path, "finalize.phon");
	if (filesystem::exists(script))
	{
		try
		{
			runtime.run_file(script, context());
		}
		catch (std::exception &e)
		{
			auto msg = utils::format("Error in %: %\n", script, e.what());
			runtime.print_error(std::string_view(msg.data(), (size_t) msg.size()));
		}
	}
}

std::vector<ModuleRef> Plugin::context() const
{
	std::vector<ModuleRef> result;
	if (m_module) {
		result.push_back(m_module);
	}
	return result;
}

String Plugin::target_path(const Action &action) const
{
	return is_page(action) ? get_documentation_page(action.target) : get_script(action.target);
}

bool Plugin::is_page(const Action &action)
{
	return filesystem::ext(action.target, true) == PHON_EXT_MARKDOWN;
}

String Plugin::get_documentation_directory() const
{
	return filesystem::join(m_path, "Documentation");
}

String Plugin::get_script_directory() const
{
	return filesystem::join(m_path, "Scripts");
}

String Plugin::get_script(const String &name) const
{
	return filesystem::join(get_script_directory(), name);
}

String Plugin::get_resource_directory() const
{
	return filesystem::join(m_path, "Resources");
}

String Plugin::get_resource(const String &name) const
{
	return filesystem::join(get_resource_directory(), name);
}

String Plugin::get_protocol_directory() const
{
	return filesystem::join(m_path, "Protocols");
}

String Plugin::get_protocol(const String &name) const
{
	return filesystem::join(get_protocol_directory(), name);
}

void Plugin::parse_protocols()
{
	auto protocol_directory = get_protocol_directory();

	if (filesystem::exists(protocol_directory))
	{
		auto names = filesystem::list_directory(protocol_directory);
		std::sort(names.begin(), names.end());

		for (auto &name : names)
		{
			auto path = filesystem::join(protocol_directory, name);
			if (!filesystem::is_file(path) || name.starts_with(".")) {
				continue;
			}

			try
			{
				m_protocols.append(std::make_shared<Protocol>(runtime, path));
			}
			catch (std::exception &e)
			{
				auto msg = utils::format("Error in protocol %: %", path, e.what());
				throw error(msg);
			}
		}
	}
}

bool Plugin::has_entries() const
{
	return !m_manifest.actions.empty() || !m_protocols.empty();
}

String Plugin::get_documentation_page(const String &name) const
{
	return filesystem::join(get_documentation_directory(), name);
}

String Plugin::label() const
{
	return m_manifest.name.empty() ? filesystem::base_name(m_path) : m_manifest.name;
}

} // namespace phonometrica
