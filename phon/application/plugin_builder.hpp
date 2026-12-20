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
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * archive that is sent to users (see PluginInstaller for the other end). No GUI here.                                 *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_BUILDER_HPP
#define PHONOMETRICA_PLUGIN_BUILDER_HPP

#include <vector>
#include <phon/application/plugin.hpp>

namespace phonometrica {

class PluginBuilder final
{
public:

	// The plugin to create. `id` is also the name of its folder.
	struct Template
	{
		String id;
		String name;
		String version;
		String description; // may be empty
		String repository;  // may be empty
		bool protocols = false;     // an empty Protocols folder
		bool documentation = false; // Documentation/help.md, with its action
		bool dictionaries = false;  // an empty Dictionaries folder
		bool resources = false;     // an empty Resources folder
		bool initialize = false;    // an initialize.phon
	};

	enum class FileKind { Description, Script, Protocol, Documentation };

	// A file of a plugin that its author edits.
	struct File
	{
		String path;
		String name; // relative to the plugin's folder, with forward slashes
		FileKind kind;
	};

	struct Problem
	{
		String file; // relative to the plugin's folder
		intptr_t line = 0; // 1-based, 0 if unknown
		String message;
	};

	explicit PluginBuilder(Runtime &rt) : runtime(rt) { }

	// The session in which descriptions and protocols are read.
	Runtime &session() const { return runtime; }

	// Create the plugin in the folder <parent>/<id>, which must not exist, with a small working example. Returns the
	// folder. Nothing is left behind on failure.
	String create(const Template &plugin, const String &parent) const;

	// The files of the plugin in `folder` that can be edited, even if the plugin cannot be loaded: description.phon,
	// the scripts, the protocols and the Markdown pages, in this order.
	static std::vector<File> files(const String &folder);

	// The template of a script added to a plugin.
	static String script_template(const String &name);

	// What would prevent the plugin in `folder` from working once installed: an invalid description, missing files,
	// syntax errors in the scripts, unreadable protocols. Empty if everything is fine. Nothing is run.
	std::vector<Problem> check(const String &folder) const;

	// The files that go in the archive: relative paths with forward slashes, sorted. Hidden files (.git, .DS_Store...),
	// the files that Windows and macOS add to folders, ignore.txt, ZIP files, backup copies and symbolic links are left
	// out.
	static std::vector<String> packaged_files(const String &folder);

	// "<id>-<version>.zip", or "<id>.zip" without a version.
	static String archive_name(const Plugin::Manifest &manifest);

	// Write the plugin in `folder` to the ZIP file `archive` (replaced if it exists), in a single folder named after the
	// plugin's id, then read the archive back as the installer does and compare every file. Throws on failure, in which
	// case an existing archive is left as it was. Returns the number of files.
	intptr_t build(const String &folder, const String &archive) const;

private:

	Runtime &runtime;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_BUILDER_HPP
