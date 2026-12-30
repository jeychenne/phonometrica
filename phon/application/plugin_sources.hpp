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
 * Purpose: the folders where the user's plugins are edited. A plugin is usually edited where it is installed,         *
 * but its source may be elsewhere, such as a clone of its repository: this folder is then remembered, so that the     *
 * source is edited and not the installed copy, which the next installation replaces.                                  *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_SOURCES_HPP
#define PHONOMETRICA_PLUGIN_SOURCES_HPP

#include <vector>
#include <phon/runtime.hpp>
#include <phon/string.hpp>

namespace phonometrica {

class PluginSources final
{
public:

	struct Folder
	{
		String path;
		String id;        // the name of the folder if the description cannot be read
		String name;      // same
		bool in_place;    // edited where it is installed
		bool installed;   // whether a copy of the plugin is installed (always true if it is edited in place)
	};

	// `plugin_dir` is the folder where the user's plugins are installed.
	PluginSources(Runtime &rt, String plugin_dir) : runtime(rt), m_plugin_dir(std::move(plugin_dir)) { }

	// The plugins that can be edited, sorted by name: the remembered sources that still exist, and the installed plugins
	// that have no such source. Plugins that cannot be loaded or that are disabled are listed too.
	std::vector<Folder> folders() const;

	// Remember that `folder` holds the source of a plugin (it must contain description.phon, otherwise an error is
	// thrown). Nothing is remembered for an installed plugin. Another source of the same plugin is forgotten.
	void remember(const String &folder);

	// Remove a source from the list. Its files are left alone.
	void forget(const String &folder);

	// The same, for all the sources of the plugin `id` (after it was uninstalled).
	void forget_plugin(const String &id);

	// The source of the plugin `id` if it is remembered and is not the installed copy, otherwise an empty string.
	String source_folder(const String &id) const;

	// The plugin that the file belongs to, if it is one of folders() or an installed copy of one; `path` is empty if
	// there is none.
	Folder owner(const String &file) const;

	// The file to edit instead of `file`: the same file in the source of the plugin if `file` is in an installed copy
	// whose source is elsewhere, otherwise `file`.
	String source_of(const String &file) const;

	// Whether `folder` is directly in the folder where plugins are installed.
	bool is_installed(const String &folder) const;

	const String &plugin_directory() const { return m_plugin_dir; }

private:

	std::vector<String> remembered() const;

	Folder describe(const String &path, bool in_place) const;

	std::vector<Folder> installed() const;

	Runtime &runtime;

	String m_plugin_dir;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_SOURCES_HPP
