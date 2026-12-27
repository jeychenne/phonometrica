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
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the plugin manager finds, loads, unloads and reloads plugins. It knows nothing about the interface: the    *
 *          window builds and removes the menus through callbacks.                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_MANAGER_HPP
#define PHONOMETRICA_PLUGIN_MANAGER_HPP

#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <phon/application/plugin.hpp>

namespace phonometrica {

class PluginManager final
{
public:

	struct Callbacks
	{
		// A plugin was loaded (build its menu).
		std::function<void(Plugin &)> loaded;

		// A plugin is about to be unloaded (remove its menu). Its finalize.phon has not run yet.
		std::function<void(Plugin &)> unloading;

		// The plugin in folder `path` was not loaded because it needs a newer Phonometrica (`msg` says which).
		std::function<void(const String &path, const Plugin::Manifest &, const String &msg)> refused;

		// The plugin in folder `path` could not be loaded: `name` is its name if its manifest could be read, otherwise
		// its folder's name.
		std::function<void(const String &path, const String &name, const String &msg)> failed;

		// A plugin replaced public functions of another one (same names and parameter types), which now uses them too:
		// `msg` names the plugins and the functions. Called once the plugin is loaded, or in the middle of a script if the
		// functions are defined later (a module imported by a command): it must not run scripts.
		std::function<void(const String &msg)> conflict;
	};

	// A plugin found in a plugin folder, whose manifest could be read.
	struct Candidate
	{
		String path;
		Plugin::Manifest manifest;
		size_t dir_index; // index of its folder in `dirs`
	};

	// A plugin that is in a plugin folder but could not be loaded, for whatever reason.
	struct Unloaded
	{
		String path;
		String id;      // its folder's name if the manifest cannot be read
		String name;    // same
		String version; // empty if the manifest cannot be read
		String reason;  // the error
	};

	// A plugin that the user disabled. If its manifest cannot be read, it only has an id and a name: those of its folder.
	struct Disabled
	{
		String path;
		Plugin::Manifest manifest;
		bool ignored; // by an ignore.txt file in its folder, rather than in the settings
	};

	// The plugins in `dirs`, without loading them: folders starting with '.' and disabled plugins are skipped, and a
	// plugin replaces the one with the same id in an earlier folder. `failed` (may be null) receives the plugins whose
	// manifest is invalid, or whose id is already taken in the same folder (see Callbacks::failed), and `disabled` (may be
	// null) those that are disabled.
	//
	// A plugin is disabled in the settings by its id, whichever folder it comes from, or by a file ignore.txt in its folder,
	// which only concerns this folder: it does not hide a plugin with the same id in an earlier one.
	static std::vector<Candidate> find_candidates(Runtime &rt, const std::vector<String> &dirs,
		const std::function<void(const String &path, const String &name, const String &msg)> &failed,
		std::vector<Disabled> *disabled = nullptr);

	// Whether the plugin `id` is disabled in the settings (false if there are no settings, as in some tools).
	static bool is_disabled(const String &id);

	// Whether the folder of a plugin contains a file ignore.txt.
	static bool is_ignored(const String &path);

	// Let scripts import the modules in the folder Scripts of the plugins in `dirs`, without loading the plugins (scripts
	// run from the command line). A loaded plugin does it by itself.
	static void add_import_paths(Runtime &rt, const std::vector<String> &dirs);

	PluginManager(Runtime &rt, Callbacks callbacks);

	// Unloads every plugin (running their finalize.phon).
	~PluginManager();

	// The folders that hold plugins, in loading order: the system folder, then the user's. A plugin in a later folder
	// replaces a plugin with the same id in an earlier one.
	void set_directories(std::vector<String> dirs) { m_dirs = std::move(dirs); }

	const std::vector<String> &directories() const { return m_dirs; }

	// Find and load every plugin. Folders starting with '.' and disabled plugins are skipped.
	// Errors are reported through the callbacks; nothing is thrown.
	void load_all();

	// Unload every plugin, newest first: remove it (callback), run its finalize.phon, and make the session forget the
	// code of its folder, so that it can be loaded again from scratch.
	void unload_all();

	// Unload every plugin, then find and load them again, reading every file anew: edits to a plugin's
	// description.phon, initialize.phon, scripts, imported modules and protocols take effect, a plugin that was added
	// to a plugin folder appears, and a deleted one disappears.
	void reload_all();

	// Load the plugin in folder `path`, which is no longer disabled in the settings if it was. Throws if its manifest is
	// invalid, if it needs a newer Phonometrica, or if a loaded plugin has the same id.
	Plugin *load(const String &path);

	// Unload one plugin (see unload_all). `plugin` is invalid afterwards.
	void unload(Plugin *plugin);

	// Disable the plugin in folder `path`, whether it could be loaded or not: it is unloaded, and it will not be loaded
	// again, nor its protocols, dictionaries, models and modules used, until it is enabled.
	void disable(const String &path);

	// Enable the plugin in folder `path` and load it, instead of the plugin with the same id that may be loaded. Its file
	// ignore.txt is deleted. Throws if this file cannot be deleted (the plugin is then still disabled) or if the plugin
	// cannot be loaded (it is then enabled, and listed in unloaded()).
	Plugin *enable(const String &path);

	// A loaded plugin, by id (case-insensitive) or by name; null if none.
	Plugin *find(const String &name) const;

	const Array<AutoPlugin> &plugins() const { return m_plugins; }

	// The plugins that could not be loaded and whose folder still exists. They can be uninstalled or replaced like the
	// others.
	std::vector<Unloaded> unloaded() const;

	// The disabled plugins whose folder still exists.
	std::vector<Disabled> disabled() const;

	// Remember that the plugin in folder `path` is not loaded (see unloaded()).
	void set_unloaded(const String &path, const String &reason);

private:

	Plugin *load(const String &path, Plugin::Manifest manifest);

	static void set_disabled(const String &id, bool value);

	void remove_at(intptr_t index);

	// Make the session forget the code of folder `dir`: its functions, modules, globals and classes
	// (Runtime::unload_directory), and the event handlers it connected.
	void forget_code(const String &dir);

	// A file of the plugin in the canonical folder `new_file` redefines `function`, defined by `old_file`.
	void on_redefinition(const String &function, const std::string &old_file, const std::string &new_file);

	// Report the redefinitions found so far, in one message for each pair of plugins.
	void report_redefinitions();

	struct Folder
	{
		std::string path; // canonical, with a separator at the end
		String label;
	};

	// Forget the folder of a plugin, and the conflicts that involve it.
	void forget_folder(const std::string &path);

	struct Redefinition
	{
		std::string old_folder, new_folder;
		String function;
	};

	Runtime &runtime;

	Callbacks m_callbacks;

	// The plugins that are loaded or being loaded.
	std::vector<Folder> m_folders;

	std::vector<Redefinition> m_redefinitions; // not reported yet

	std::set<std::pair<std::string, std::string>> m_reported; // function and folder of the plugin that redefines it

	bool m_loading = false;

	std::vector<String> m_dirs;

	Array<AutoPlugin> m_plugins;

	std::vector<Unloaded> m_unloaded;

	std::vector<Disabled> m_disabled;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_MANAGER_HPP
