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
 * Purpose: a plugin is a dynamically loaded add-on that extends Phonometrica. Plugins are loaded in the Tools menu.   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_HPP
#define PHONOMETRICA_PLUGIN_HPP

#include <vector>
#include <phon/application/protocol.hpp>

namespace phonometrica {

class Plugin final
{
public:

	// An entry of the plugin's menu: runs a script from Scripts/, or opens a page from Documentation/ (a Markdown file,
	// .md).
	struct Action
	{
		String name;
		String target;   // as written in description.phon
		String shortcut; // optional key sequence, e.g. "Ctrl+Shift+M"
	};

	// Data that comes with the plugin and that users choose by name. Each resource has its own license and references,
	// since a plugin may gather resources from several sources.
	struct Resource
	{
		String id;           // name used in scripts, e.g. "lexicon-french"
		String name;         // name shown in the dialogs; defaults to the id
		String description;  // may be empty
		String language;     // may be empty
		String license;      // may be empty
		std::vector<String> citation; // the references to cite; may be empty
	};

	// A pronunciation dictionary, in the folder Dictionaries. A phone map with the same name (.phonemap) next to it is
	// used with it. Its language is that of espeak-ng for the words it lacks, e.g. "fr-fr".
	struct Dictionary : Resource
	{
		String file;         // path in the folder Dictionaries, e.g. "lexicon-french/french.dict"
	};

	// A model. The file is too large for the plugin: it is downloaded from `url` into the folder of the models, when the
	// user chooses it.
	struct Model : Resource
	{
		String type;         // purpose of the model: "tagging" is the only one so far; others are ignored
		String url;          // https address of the file
		String file_name;    // name of the file in the folder of the models: the last part of the address
		String sha256;       // its checksum, in lower-case hexadecimal
		int64_t size = 0;    // its size in bytes
	};

	// The contents of description.phon. The file must hold a literal table: it is read as data, never run.
	struct Manifest
	{
		String id;          // stable identity; defaults to the plugin folder's name
		String name;        // display name (menu title)
		String version;     // "1" to "1.2.3.4"; may be empty
		String min_version;   // oldest Phonometrica version the plugin works with; may be empty
		String repository;  // https://github.com/<owner>/<repo>; may be empty
		String description;
		std::vector<Action> actions;
		std::vector<Dictionary> dictionaries;
		std::vector<Model> models;
	};

	// Read and check the manifest of the plugin in folder `path`, without running any of its code. Throws a
	// descriptive error if the file is missing, holds anything but literal values, or has an invalid key. Without an
	// "id" key, the id is `default_id`, or the folder's name if `default_id` is empty.
	static Manifest read_manifest(Runtime &rt, const String &path, const String &default_id = String());

	// Same as read_manifest, for the text of a description.phon (e.g. downloaded from a repository).
	static Manifest read_manifest_text(Runtime &rt, const String &text, const String &default_id);

	// An empty string if the running Phonometrica satisfies the manifest's "requires" key, otherwise the message
	// to show the user.
	static String check_requirement(const Manifest &manifest);

	// Letters, digits, '-' and '_', starting with a letter.
	static bool is_valid_id(const String &id);

	// Ids are compared case-insensitively.
	static bool same_id(const String &a, const String &b);

	// Load the plugin in folder `path`: its manifest must have been read with read_manifest() and pass
	// check_requirement(). Loads initialize.phon as the plugin's module, and reads its protocols.
	Plugin(Runtime &rt, String path, Manifest manifest);

	// Runs finalize.phon, if any, in the plugin's context.
	~Plugin();

	String path() const { return m_path; }

	String id() const { return m_manifest.id; }

	String label() const;

	String description() const { return m_manifest.description; }

	String version() const { return m_manifest.version; }

	const Manifest &manifest() const { return m_manifest; }

	// The plugin's actions; target_path() gives the file an action refers to.
	const std::vector<Action> &actions() const { return m_manifest.actions; }

	String target_path(const Action &action) const;

	// Whether an action opens a page of the documentation (otherwise it runs a script).
	static bool is_page(const Action &action);

	const std::vector<Dictionary> &dictionaries() const { return m_manifest.dictionaries; }

	// Path of a dictionary of the plugin in folder `plugin_path`.
	static String dictionary_path(const String &plugin_path, const Dictionary &dictionary);

	const Array<AutoProtocol> &protocols() const { return m_protocols; }

	bool has_entries() const;

	// The modules a script of this plugin runs with (Runtime::run_file): the plugin's module, if it has an
	// initialize.phon. Its public names are visible bare in the plugin's scripts.
	std::vector<ModuleRef> context() const;

	String get_script_directory() const;

	String get_script(const String &name) const;

	String get_resource_directory() const;

	String get_documentation_directory() const;

	String get_documentation_page(const String &name) const;

	String get_resource(const String &name) const;

	String get_protocol_directory() const;

	String get_protocol(const String &name) const;

private:

	// Check the manifest table; `folder` is the id to use if it has no "id" key.
	static Manifest parse_manifest(const Variant &table, const String &folder);

	static std::vector<Dictionary> parse_dictionaries(const Table &manifest, const String &plugin);
	static std::vector<Model> parse_models(const Table &manifest, const String &plugin);

	void parse_protocols();

	Runtime &runtime;

	String m_path;

	Manifest m_manifest;

	ModuleRef m_module;

	Array<AutoProtocol> m_protocols;
};

using AutoPlugin = std::shared_ptr<Plugin>;

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_HPP
