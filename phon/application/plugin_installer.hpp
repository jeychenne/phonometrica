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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: install a plugin from a ZIP archive: unpack it into a staging folder, check it without running any of its  *
 *          code, then move it into the user's plugin folder, keeping the previous version as a backup.                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_INSTALLER_HPP
#define PHONOMETRICA_PLUGIN_INSTALLER_HPP

#include <phon/application/plugin.hpp>

namespace phonometrica {

class PluginManager;

class PluginInstaller final
{
public:

	// A plugin unpacked and checked, not yet installed.
	struct Staged
	{
		String staging;            // the staging folder, removed by commit() or discard()
		String root;               // the plugin's folder inside it
		Plugin::Manifest manifest; // read and checked, "requires" included
	};

	// `plugin_dir` is the user's plugin folder: plugins are installed in <plugin_dir>/<id>, unpacked in
	// <plugin_dir>/.staging and backed up in <plugin_dir>/.backup (folders starting with a dot are never loaded).
	PluginInstaller(Runtime &rt, String plugin_dir);

	// Unpack the ZIP archive `archive` and check the plugin it holds. The plugin is either at the top of the archive or
	// in its only folder (as in a GitHub archive). Without an "id" key in its manifest, its id is `default_id` (e.g. the
	// repository's name) if given, otherwise the name of the archive's folder or of the archive. Throws if the archive
	// holds no valid plugin or if the plugin needs a newer Phonometrica; nothing is left behind then.
	Staged stage(const String &archive, const String &default_id = String()) const;

	// Move the staged plugin to <plugin_dir>/<id>. If `replace` is the folder of an installed user plugin, it is moved
	// to <plugin_dir>/.backup/<id> first (replacing an older backup). Returns the folder of the installed plugin.
	String commit(const Staged &staged, const String &replace = String()) const;

	// The folder of the user plugin `id` if it is installed but not loaded (it has an error, needs a newer Phonometrica or
	// is disabled): commit() can replace it. Empty if there is none.
	String find_unloaded(const PluginManager &manager, const String &id) const;

	// Remove the staging folder of a plugin that will not be installed.
	void discard(const Staged &staged) const;

	// After a failed update: remove `failed` (the folder of the new version) and put the backup of plugin `id` back at
	// `original`. Returns false if there is no backup.
	bool restore_backup(const String &id, const String &failed, const String &original) const;

	// Delete the backup of plugin `id`, if there is one (after it was uninstalled).
	void remove_backup(const String &id) const;

	String target_path(const String &id) const;

	String backup_path(const String &id) const;

	// True if `path` is inside the user's plugin folder (a plugin that can be replaced or removed).
	bool is_user_plugin(const String &path) const;

private:

	Runtime &runtime;

	String m_plugin_dir;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_INSTALLER_HPP
