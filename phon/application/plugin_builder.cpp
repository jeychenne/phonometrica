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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <phon/application/constants.hpp>
#include <phon/application/plugin_builder.hpp>
#include <phon/application/plugin_installer.hpp>
#include <phon/application/pronunciation.hpp>
#include <phon/engine/compile/parser.hpp>
#include <phon/engine/compile/source.hpp>
#include <phon/error.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/utils/version.hpp>
#include <phon/utils/zip.hpp>

namespace phonometrica {

namespace fs = std::filesystem;

namespace {

fs::path to_path(const String &s)
{
	return fs::path(std::u8string(reinterpret_cast<const char8_t *>(s.data()), (size_t) s.size()));
}

String to_string(const std::u8string &s)
{
	return String(reinterpret_cast<const char *>(s.data()), (intptr_t) s.size());
}

std::string lower(std::string s)
{
	for (char &c : s)
		if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return s;
}

std::string lower_name(const fs::path &p)
{
	auto name = p.filename().u8string();
	return lower(std::string(reinterpret_cast<const char *>(name.data()), name.size()));
}

bool ends_with(const std::string &s, std::string_view suffix)
{
	return s.size() >= suffix.size() && std::string_view(s).substr(s.size() - suffix.size()) == suffix;
}

// Files and folders that are never part of a plugin.
bool is_junk(const fs::path &path, bool at_top)
{
	auto name = lower_name(path);
	return name.empty() || name.front() == '.' || name.back() == '~' || name == "__macosx" || name == "thumbs.db" ||
	       name == "desktop.ini" || ends_with(name, ".zip") || (at_top && name == "ignore.txt");
}

// Walk `folder`, leaving out the junk and the symbolic links; `links` receives the latter.
void walk(const fs::path &folder, const fs::path &relative, std::vector<fs::path> &files, std::vector<fs::path> *links)
{
	for (auto &entry : fs::directory_iterator(folder / relative))
	{
		if (is_junk(entry.path(), relative.empty()))
			continue;
		auto rel = relative / entry.path().filename();
		if (entry.is_symlink())
		{
			if (links) links->push_back(rel);
		}
		else if (entry.is_directory())
		{
			walk(folder, rel, files, links);
		}
		else if (entry.is_regular_file())
		{
			files.push_back(rel);
		}
	}
}

std::string read_bytes(const fs::path &path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		throw error("Cannot read file \"%\"", to_string(path.u8string()));
	}
	return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A text as a literal of description.phon: braces would start an interpolation, which is refused there.
String quoted(const String &text)
{
	std::string out = "\"";
	for (char c : text.view())
	{
		switch (c)
		{
			case '\\': out += "\\\\"; break;
			case '"':  out += "\\\""; break;
			case '{':  out += "\\{"; break;
			case '}':  out += "\\}"; break;
			case '\n': out += "\\n"; break;
			case '\t': out += "\\t"; break;
			case '\r': break;
			default:   out += c;
		}
	}
	out += '"';
	return String(out);
}

// A text on one line of a Markdown page or of a comment.
String one_line(const String &text)
{
	std::string out(text.view());
	for (char &c : out)
		if (c == '\n' || c == '\r' || c == '\t') c = ' ';
	return String(out);
}

const char *EXAMPLE_SCRIPT =
R"(# Example of a command: it counts the empty labels
# in the first layer of the current annotation.
# The name of the command in the menu Tools is in description.phon.

var annot = get_current_annotation()

if not annot then
    alert("Open an annotation first")
else
    var n = 0
    for i = 1 to get_event_count(annot, 1) do
        if is_empty(get_event_text(annot, 1, i)) then
            n += 1
        end
    end
    info("{n} empty labels in the first layer")
end
)";

const char *INITIALIZE_SCRIPT =
R"(# This script is executed when the plugin is loaded. Its public variables and functions are available in the scripts of
# the plugin, and the variables keep their value until Phonometrica is closed. For example:
#
# var count = 0
)";

void check_license(const Plugin::Resource &resource, const char *what, std::vector<PluginBuilder::Problem> &problems)
{
	if (resource.license.empty())
	{
		problems.push_back({"description.phon", 0, utils::format("The % \"%\" has no \"license\" key: users must "
		                    "know under which conditions they can use and share it", what, resource.id)});
	}
}

// What would make a dictionary unusable, or impossible to redistribute.
void check_dictionary(const Plugin::Dictionary &dictionary, const String &path, std::vector<PluginBuilder::Problem> &problems)
{
	check_license(dictionary, "dictionary", problems);
	String name = utils::format("Dictionaries/%", dictionary.file);
	if (!fs::is_regular_file(to_path(path)))
	{
		problems.push_back({"description.phon", 0, utils::format("The file of the dictionary \"%\" does not exist: %",
		                    dictionary.id, name)});
		return;
	}
	alignment::PronunciationDictionary entries;
	entries.load_text(read_bytes(to_path(path)));
	if (entries.empty())
		problems.push_back({name, 0, String("This dictionary has no entries")});
}

} // namespace

String PluginBuilder::create(const Template &plugin, const String &parent) const
{
	if (!Plugin::is_valid_id(plugin.id)) {
		throw error("\"%\" is not a valid identifier (use letters, digits, '-' and '_', starting with a letter)", plugin.id);
	}
	auto folder = to_path(parent) / to_path(plugin.id);
	if (fs::exists(folder)) {
		throw error("The folder \"%\" already exists", to_string(folder.u8string()));
	}
	fs::create_directories(to_path(parent));
	fs::create_directory(folder);
	auto result = to_string(folder.u8string());

	try
	{
		auto write = [&](const char *name, const String &text) {
			write_file_atomically(to_string((folder / name).u8string()), text.view());
		};

		auto version = utils::current_version();
		String desc("# The description of the plugin: see Tools > Plugins > Plugin guide. Choose Tools > Plugins > Reload all plugins\n"
		            "# after changing it.\n{\n");
		auto field = [&desc](const char *key, const String &value) {
			desc.append(utils::format("    \"%\": %,\n", key, quoted(value)));
		};
		field("id", plugin.id);
		field("name", plugin.name);
		if (!plugin.version.empty()) field("version", plugin.version);
		field("requires", utils::format("%.%", (intptr_t) version.major, (intptr_t) version.minor));
		if (!plugin.repository.empty()) field("repository", plugin.repository);
		if (!plugin.description.empty()) field("description", plugin.description);
		desc.append("\n    \"actions\": [\n        { \"name\": \"Count empty labels\", \"target\": \"example.phon\" }");
		if (plugin.documentation) desc.append(",\n        { \"name\": \"Help\", \"target\": \"help.md\" }");
		desc.append("\n    ]\n}\n");
		write("description.phon", desc);

		auto name = one_line(plugin.name);
		auto about = plugin.description.empty() ? String("A plugin for Phonometrica.") : plugin.description;
		String readme = utils::format("# %\n\n%\n\n## Installation\n\nIn [Phonometrica](https://www.phonometrica-ling.org), choose "
		                              "`Tools > Plugins > Install plugin from ", name, about);
		if (plugin.repository.empty())
			readme.append("ZIP...` and select the ZIP file of the plugin.\n");
		else
			readme.append(utils::format("GitHub...` and enter the address <%>.\n", plugin.repository));
		readme.append("\n## Commands\n\n- **Count empty labels**: counts the empty labels in the first layer of the current "
		              "annotation.\n");
		write("README.md", readme);

		fs::create_directory(folder / "Scripts");
		write("Scripts/example.phon", String(EXAMPLE_SCRIPT));
		if (plugin.protocols) fs::create_directory(folder / "Protocols");
		if (plugin.dictionaries) fs::create_directory(folder / "Dictionaries");
		if (plugin.resources) fs::create_directory(folder / "Resources");
		if (plugin.initialize) write("initialize.phon", String(INITIALIZE_SCRIPT));
		if (plugin.documentation)
		{
			fs::create_directory(folder / "Documentation");
			write("Documentation/help.md", utils::format("# %\n\n%\n\n## Count empty labels\n\nOpen an annotation, then choose "
				"`Tools > % > Count empty labels`. The number of empty labels in the first layer is displayed.\n", name, about, name));
		}

		// The description must be readable, whatever was typed in its fields.
		Plugin::read_manifest(runtime, result);
	}
	catch (...)
	{
		std::error_code ec;
		fs::remove_all(folder, ec);
		throw;
	}

	return result;
}

String PluginBuilder::script_template(const String &name)
{
	return utils::format("# %\n\n", one_line(name));
}

std::vector<PluginBuilder::File> PluginBuilder::files(const String &folder)
{
	auto root = to_path(folder);
	std::vector<fs::path> found;
	if (fs::is_directory(root))
		walk(root, fs::path(), found, nullptr);

	std::vector<File> result;
	for (auto &rel : found)
	{
		auto name = lower_name(rel);
		auto top = rel.has_parent_path() ? lower_name(*rel.begin()) : std::string();
		bool markdown = ends_with(name, PHON_EXT_MARKDOWN);
		FileKind kind;
		if (top.empty() && name == "description.phon")
			kind = FileKind::Description;
		else if (ends_with(name, PHON_EXT_SCRIPT))
			kind = FileKind::Script;
		else if (top == "protocols" && (ends_with(name, PHON_EXT_PROTOCOL) || ends_with(name, ".json")))
			kind = FileKind::Protocol;
		else if (markdown)
			kind = FileKind::Documentation;
		else
			continue;
		result.push_back({to_string((root / rel).u8string()), to_string(rel.generic_u8string()), kind});
	}
	std::sort(result.begin(), result.end(), [](const File &a, const File &b) {
		return a.kind != b.kind ? a.kind < b.kind : a.name.view() < b.name.view();
	});
	return result;
}

std::vector<PluginBuilder::Problem> PluginBuilder::check(const String &folder) const
{
	std::vector<Problem> problems;
	auto root = to_path(folder);

	// The description.
	auto description = filesystem::join(folder, "description.phon");
	bool readable = true;
	if (fs::is_regular_file(to_path(description)))
	{
		try
		{
			runtime.read_literal_file(description);
		}
		catch (const SyntaxError &e)
		{
			problems.push_back({"description.phon", (intptr_t) e.line, String(e.what())});
			readable = false;
		}
		catch (const std::exception &)
		{
			// Reported by read_manifest below.
		}
	}
	if (readable)
	{
		try
		{
			auto manifest = Plugin::read_manifest(runtime, folder);
			if (auto msg = Plugin::check_requirement(manifest); !msg.empty())
				problems.push_back({"description.phon", 0, msg});
			for (auto &action : manifest.actions)
			{
				auto relative = filesystem::join(Plugin::is_page(action) ? "Documentation" : "Scripts", action.target);
				if (!fs::is_regular_file(root / to_path(relative)))
				{
					problems.push_back({"description.phon", 0, utils::format("The file of the action \"%\" does not exist: %",
					                    action.name, to_string(to_path(relative).generic_u8string()))});
				}
				for (auto &msg : Plugin::unknown_values(action))
					problems.push_back({"description.phon", 0, msg});
			}
			for (auto &dictionary : manifest.dictionaries)
				check_dictionary(dictionary, Plugin::dictionary_path(folder, dictionary), problems);
			for (auto &model : manifest.models)
			{
				check_license(model, "model", problems);
				if (model.type != "tagging")
				{
					problems.push_back({"description.phon", 0, utils::format("The model \"%\" has the type \"%\", which this "
					                    "version of Phonometrica does not know (use \"tagging\")", model.id, model.type)});
				}
			}
		}
		catch (const std::exception &e)
		{
			problems.push_back({"description.phon", 0, String(e.what())});
		}
	}

	for (auto &file : files(folder))
	{
		try
		{
			if (file.kind == FileKind::Script)
			{
				auto source = Source::from_file(std::string(file.path.view()));
				Parser parser(source);
				parser.parse();
			}
			else if (file.kind == FileKind::Protocol)
			{
				Protocol protocol(runtime, file.path);
			}
		}
		catch (const SyntaxError &e)
		{
			problems.push_back({file.name, (intptr_t) e.line, String(e.what())});
		}
		catch (const std::exception &e)
		{
			problems.push_back({file.name, 0, String(e.what())});
		}
	}

	if (fs::is_directory(root))
	{
		std::vector<fs::path> found, links;
		walk(root, fs::path(), found, &links);
		for (auto &link : links)
		{
			problems.push_back({to_string(link.generic_u8string()), 0,
			                    String("This is a symbolic link, which cannot be included in the archive")});
		}
	}

	return problems;
}

std::vector<String> PluginBuilder::packaged_files(const String &folder)
{
	std::vector<fs::path> found;
	walk(to_path(folder), fs::path(), found, nullptr);
	std::vector<String> result;
	for (auto &rel : found)
		result.push_back(to_string(rel.generic_u8string()));
	std::sort(result.begin(), result.end(), [](const String &a, const String &b) { return a.view() < b.view(); });
	return result;
}

String PluginBuilder::archive_name(const Plugin::Manifest &manifest)
{
	return manifest.version.empty() ? utils::format("%.zip", manifest.id)
	                                : utils::format("%-%.zip", manifest.id, manifest.version);
}

intptr_t PluginBuilder::build(const String &folder, const String &archive) const
{
	auto manifest = Plugin::read_manifest(runtime, folder);
	auto root = to_path(folder);
	auto names = packaged_files(folder);

	// A single folder named after the id: the installer finds the plugin there, and so does a user who unpacks the
	// archive by hand.
	std::vector<utils::ZipEntry> entries;
	for (auto &name : names)
		entries.push_back({utils::format("%/%", manifest.id, name), to_string((root / to_path(name)).u8string())});

	// Written next to the archive, and renamed once it was read back.
	auto part = archive;
	part.append(".part");
	auto scratch = fs::temp_directory_path() /
		("phon-plugin-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	try
	{
		utils::zip(part, entries);

		PluginInstaller installer(runtime, to_string(scratch.u8string()));
		auto staged = installer.stage(part);
		if (staged.manifest.id != manifest.id) {
			throw error("The identifier of the plugin in the archive is \"%\" instead of \"%\"", staged.manifest.id, manifest.id);
		}
		if (packaged_files(staged.root).size() != names.size()) {
			throw error("The archive does not contain all the files of the plugin");
		}
		for (auto &name : names)
		{
			if (read_bytes(root / to_path(name)) != read_bytes(to_path(staged.root) / to_path(name))) {
				throw error("The file \"%\" is damaged in the archive", name);
			}
		}
		fs::rename(to_path(part), to_path(archive));
	}
	catch (...)
	{
		std::error_code ec;
		fs::remove(to_path(part), ec);
		fs::remove_all(scratch, ec);
		throw;
	}
	std::error_code ec;
	fs::remove_all(scratch, ec);

	return (intptr_t) names.size();
}

} // namespace phonometrica
