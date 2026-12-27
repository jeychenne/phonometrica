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
#include <phon/application/bindings.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/list.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/print.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/utils/version.hpp>
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <string_view>
#include <utility>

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

// An optional field that holds a string or a list of strings; empty if absent.
std::vector<String> string_list_field(const Table &table, const char *name, const String &plugin)
{
	std::vector<String> result;
	auto v = table.get(key(name));
	if (v.is<String>()) {
		result.push_back(v.to<String>());
	}
	else if (v.is<List>())
	{
		auto list = v.to<List>();
		for (intptr_t i = 1; i <= list.size(); i++)
		{
			auto item = list.get(i);
			if (!item.is<String>()) {
				throw error("Error in plugin %: the \"%\" list in description.phon must contain strings", plugin, name);
			}
			result.push_back(item.to<String>());
		}
	}
	else if (!v.is_null()) {
		throw error("Error in plugin %: the \"%\" key in description.phon must be a string or a list of strings", plugin, name);
	}
	return result;
}

bool is_version(const String &s)
{
	return utils::parse_version(std::string_view(s.data(), (size_t) s.size())).has_value();
}

char ascii_lower(char c)
{
	return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
}

bool is_command_char(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

bool is_command_id(const String &s)
{
	bool ok = !s.empty();
	for (char c : s.view()) ok = ok && (is_command_char(c) || c == '_');
	return ok;
}

// The identifier of a command that has none, from the name of its file: "Add metadata.phon" becomes add_metadata, or
// add_metadata_2 if it is already in `taken`.
String default_command_id(const String &file, std::set<std::string> &taken)
{
	auto name = filesystem::base_name(file);
	auto text = std::string(name.view());
	if (auto dot = text.rfind('.'); dot != std::string::npos && dot > 0) text.resize(dot);
	std::string id;
	for (char c : text)
	{
		c = ascii_lower(c);
		if (is_command_char(c)) id += c;
		else if (!id.empty() && id.back() != '_') id += '_';
	}
	while (!id.empty() && id.back() == '_') id.pop_back();
	if (id.empty()) id = "command";
	auto result = id;
	for (int i = 2; !taken.insert(result).second; i++) result = id + "_" + std::to_string(i);
	return String(result.c_str());
}

String lower_case(const String &s)
{
	std::string result(s.view());
	for (char &c : result) c = ascii_lower(c);
	return String(result.c_str());
}

// The keys that an action of the manifest shares with the options of add_command().
void read_options(const Table &table, Plugin::Action &action, const String &plugin)
{
	action.shortcut = string_field(table, "shortcut", plugin);
	action.places = string_list_field(table, "where", plugin);
	action.conditions = string_list_field(table, "when", plugin);
}

} // namespace

Plugin *Plugin::the_loading_plugin = nullptr;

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
		std::set<std::string> ids;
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
			read_options(action, a, m.name);
			a.id = string_field(action, "id", m.name);
			if (!a.id.empty())
			{
				if (!is_command_id(a.id)) {
					throw error("Error in plugin %: invalid id \"%\" of action \"%\" in description.phon (use lower-case letters, "
					            "digits and '_')", m.name, a.id, a.name);
				}
				if (!ids.insert(std::string(a.id.view())).second) {
					throw error("Error in plugin %: two actions have the id \"%\" in description.phon", m.name, a.id);
				}
			}
			m.actions.push_back(std::move(a));
		}
		// Once those that are given are known.
		for (auto &a : m.actions)
			if (a.id.empty()) a.id = default_command_id(a.target, ids);
	}

	m.dictionaries = parse_dictionaries(table, m.name);
	m.models = parse_models(table, m.name);

	return m;
}

// The resources listed under `list_key` in description.phon ("dictionaries", "models"), with the keys that they share.
// `what` names one of them in messages, and `parse` reads the keys that are specific to this kind of resource.
template<class T, class Parse>
static std::vector<T> parse_resources(const Table &manifest, const String &plugin, const char *list_key, const char *what, Parse parse)
{
	std::vector<T> result;
	auto value = manifest.get(key(list_key));
	if (value.is_null()) {
		return result;
	}
	if (!value.is<List>()) {
		throw error("Error in plugin %: \"%\" must be a list", plugin, list_key);
	}
	auto list = value.to<List>();
	for (intptr_t i = 1; i <= list.size(); i++)
	{
		auto item = list.get(i);
		if (!item.is<Table>()) {
			throw error("Error in plugin %: the % in description.phon must be tables", plugin, list_key);
		}
		auto table = item.to<Table>();
		T r;
		r.id = string_field(table, "id", plugin);
		if (!Plugin::is_valid_id(r.id)) {
			throw error("Error in plugin %: a % in description.phon has the id \"%\" (use letters, digits, '-' "
			            "and '_', starting with a letter)", plugin, what, r.id);
		}
		for (auto &other : result)
		{
			if (Plugin::same_id(other.id, r.id)) {
				throw error("Error in plugin %: two % in description.phon have the id \"%\"", plugin, list_key, r.id);
			}
		}
		r.name = string_field(table, "name", plugin);
		if (r.name.empty()) r.name = r.id;
		r.description = string_field(table, "description", plugin);
		r.language = string_field(table, "language", plugin);
		r.license = string_field(table, "license", plugin);

		// One reference, or a list of them.
		auto citation = table.get(key("citation"));
		if (citation.is<String>())
		{
			r.citation.push_back(citation.to<String>());
		}
		else if (citation.is<List>())
		{
			auto references = citation.to<List>();
			for (intptr_t j = 1; j <= references.size(); j++)
			{
				auto reference = references.get(j);
				if (!reference.is<String>()) {
					throw error("Error in plugin %: the \"citation\" list of % \"%\" must contain strings", plugin, what, r.id);
				}
				r.citation.push_back(reference.to<String>());
			}
		}
		else if (!citation.is_null())
		{
			throw error("Error in plugin %: the \"citation\" of % \"%\" must be a string or a list of strings",
			            plugin, what, r.id);
		}
		parse(table, r);
		result.push_back(std::move(r));
	}

	return result;
}

std::vector<Plugin::Dictionary> Plugin::parse_dictionaries(const Table &manifest, const String &plugin)
{
	return parse_resources<Dictionary>(manifest, plugin, "dictionaries", "dictionary", [&](const Table &table, Dictionary &d) {
		d.file = string_field(table, "file", plugin);
		if (d.file.empty()) {
			throw error("Error in plugin %: dictionary \"%\" in description.phon has no \"file\" key", plugin, d.id);
		}
		if (d.file.starts_with("/") || d.file.contains("..") || d.file.contains("\\") || d.file.contains(":")) {
			throw error("Error in plugin %: the file of dictionary \"%\" must be a path in the folder Dictionaries, with "
			            "forward slashes", plugin, d.id);
		}
	});
}

std::vector<Plugin::Model> Plugin::parse_models(const Table &manifest, const String &plugin)
{
	return parse_resources<Model>(manifest, plugin, "models", "model", [&](const Table &table, Model &m) {
		m.type = string_field(table, "type", plugin);
		if (m.type.empty()) {
			throw error("Error in plugin %: model \"%\" in description.phon has no \"type\" key", plugin, m.id);
		}

		// The address gives the name of the file, which must be a plain one: the file is written to the folder of the
		// models.
		m.url = string_field(table, "url", plugin);
		std::string url(m.url.data(), size_t(m.url.size()));
		auto name = url.substr(url.rfind('/') + 1);
		bool plain = !name.empty() && name[0] != '.' && std::all_of(name.begin(), name.end(), [](unsigned char c) {
			return c < 128 && (std::isalnum(c) || c == '-' || c == '_' || c == '.');
		});
		if (!url.starts_with("https://") || !plain || !name.ends_with(".gguf")) {
			throw error("Error in plugin %: the \"url\" of model \"%\" must be the https address of a .gguf file", plugin, m.id);
		}
		m.file_name = String(name.c_str());

		// Without them, an incomplete or altered file could not be recognized.
		auto size = table.get(key("size"));
		if (!size.is<intptr_t>() || size.to<intptr_t>() <= 0) {
			throw error("Error in plugin %: the \"size\" of model \"%\" must be the number of bytes of the file", plugin, m.id);
		}
		m.size = int64_t(size.to<intptr_t>());
		auto digest = string_field(table, "sha256", plugin).to_lower();
		std::string_view hex(digest.data(), size_t(digest.size()));
		if (hex.size() != 64 || hex.find_first_not_of("0123456789abcdef") != std::string_view::npos) {
			throw error("Error in plugin %: the \"sha256\" of model \"%\" must be the checksum of the file (64 hexadecimal "
			            "digits)", plugin, m.id);
		}
		m.sha256 = digest;
	});
}

String Plugin::dictionary_path(const String &plugin_path, const Dictionary &dictionary)
{
	// `file` is written with forward slashes on every system.
	return filesystem::nativize(filesystem::join(filesystem::join(plugin_path, "Dictionaries"), dictionary.file));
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

	for (auto &dictionary : m_manifest.dictionaries)
	{
		auto file = dictionary_path(m_path, dictionary);
		if (!filesystem::is_file(file)) {
			throw error("Error in plugin %: cannot find dictionary \"%\"", label(), file);
		}
	}

	// initialize.phon is the plugin's module: its top-level names live in their own namespace (not the console's),
	// and the plugin's scripts see its public names bare.
	m_actions = m_manifest.actions;
	auto script = filesystem::join(m_path, "initialize.phon");
	if (filesystem::exists(script))
	{
		struct Loading
		{
			explicit Loading(Plugin *plugin) : previous(std::exchange(the_loading_plugin, plugin)) { }
			~Loading() { the_loading_plugin = previous; }
			Plugin *previous;
		} loading(this);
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

void Plugin::initialize(Runtime &rt)
{
	auto add = [](const String &id, const String &name, const Variant &function, const Table *options) {
		if (!the_loading_plugin) {
			throw error("add_command: this function can only be called by the initialize.phon of a plugin, while it is loaded");
		}
		the_loading_plugin->add_command(id, name, function, options);
	};
	rt.add_function("add_command", [add](Isolate &iso, const String &id, const String &name, const Variant &function) {
		bindings::guarded(iso, [&] { add(id, name, function, nullptr); return 0; });
	});
	rt.add_function("add_command", [add](Isolate &iso, const String &id, const String &name, const Variant &function, const Table &options) {
		bindings::guarded(iso, [&] { add(id, name, function, &options); return 0; });
	});
}

void Plugin::add_command(const String &id, const String &name, const Variant &function, const Table *options)
{
	if (!is_command_id(id)) {
		throw error("add_command: invalid id \"%\" (use lower-case letters, digits and '_')", id);
	}
	if (std::any_of(m_actions.begin(), m_actions.end(), [&](const Action &a) { return a.id == id; })) {
		throw error("add_command: the plugin already has a command with the id \"%\"", id);
	}
	if (name.empty()) {
		throw error("add_command: the command \"%\" has no name", id);
	}
	if (!is_callable(function.value())) {
		throw error("add_command: the third argument of the command \"%\" must be a function", id);
	}

	Action action;
	action.id = id;
	action.name = name;
	if (options)
	{
		auto keys = options->keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			auto k = keys.get(i);
			auto option = k.is<String>() ? k.to<String>() : String("?");
			if (option != "shortcut" && option != "where" && option != "when") {
				throw error("add_command: unknown option \"%\" (use shortcut, where or when)", option);
			}
			auto value = options->get(k);
			bool valid = value.is<String>();
			if (value.is<List>() && option != "shortcut")
			{
				auto list = value.to<List>();
				valid = true;
				for (intptr_t j = 1; j <= list.size(); j++) valid = valid && list.get(j).is<String>();
			}
			if (!valid)
			{
				throw error("add_command: the option \"%\" must be a string%", option,
				            option == "shortcut" ? "" : " or a list of strings");
			}
		}
		read_options(*options, action, label());
	}
	m_functions.emplace(id, function);
	m_actions.push_back(std::move(action));
}

Variant Plugin::function(const Action &action) const
{
	auto it = m_functions.find(action.id);
	return it == m_functions.end() ? Variant() : it->second;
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

String Plugin::command_id(const Action &action) const
{
	return utils::format("plugin.%.%", lower_case(id()), action.id);
}

const std::vector<String> &Plugin::known_places()
{
	static const std::vector<String> places = { "file.import", "file.export", "speech", "analysis", "annotation.layer",
	                                            "annotation.toolbar", "sound.measure" };
	return places;
}

const std::vector<String> &Plugin::known_conditions()
{
	static const std::vector<String> conditions = { "project", "sound", "annotation", "selection", "event", "concordance" };
	return conditions;
}

std::vector<String> Plugin::unknown_values(const Action &action)
{
	std::vector<String> result;
	auto check = [&](const std::vector<String> &values, const std::vector<String> &known, const char *name) {
		String list;
		for (auto &value : known)
		{
			if (!list.empty()) list.append(", ");
			list.append(value);
		}
		for (auto &value : values)
		{
			if (std::find(known.begin(), known.end(), value) == known.end())
			{
				result.push_back(utils::format("The action \"%\" has the value \"%\" in \"%\", which this version of Phonometrica "
				                               "does not know (use %)", action.name, value, name, list));
			}
		}
	};
	check(action.places, known_places(), "where");
	check(action.conditions, known_conditions(), "when");
	return result;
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

std::vector<String> Plugin::protocol_files(const String &path)
{
	std::vector<String> result;
	auto folder = filesystem::join(path, "Protocols");
	if (!filesystem::is_directory(folder))
		return result;
	auto names = filesystem::list_directory(folder);
	std::sort(names.begin(), names.end());
	for (auto &name : names)
	{
		auto file = filesystem::join(folder, name);
		if (filesystem::is_file(file) && !name.starts_with(".")) result.push_back(file);
	}
	return result;
}

void Plugin::parse_protocols()
{
	std::set<std::string> ids;
	for (auto &path : protocol_files(m_path))
	{
		try
		{
			m_protocols.append(std::make_shared<Protocol>(runtime, path));
			auto name = default_command_id(filesystem::base_name(path), ids);
			m_protocol_ids.push_back(utils::format("plugin.%.protocol.%", lower_case(id()), name));
		}
		catch (std::exception &e)
		{
			auto msg = utils::format("Error in protocol %: %", path, e.what());
			throw error(msg);
		}
	}
}

bool Plugin::has_entries() const
{
	return !m_actions.empty() || !m_protocols.empty();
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
