/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the resources of the installed plugins (pronunciation dictionaries and tagging models), for the dialogs and  *
 * for scripts, which can name them instead of giving a path. The plugins' descriptions are read from their folders,   *
 * so this also works when no plugin is loaded (scripts run from the command line).                                    *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_RESOURCES_HPP
#define PHONOMETRICA_PLUGIN_RESOURCES_HPP

#include <vector>
#include <phon/application/plugin.hpp>

namespace phonometrica {

template<class T>
struct InstalledResource
{
	T info;
	String path;           // the file
	String plugin;         // name and version of the plugin it comes with
	String plugin_version;
	String plugin_path;    // folder and repository of this plugin
	String repository;
};

using InstalledDictionary = InstalledResource<Plugin::Dictionary>;
using InstalledModel = InstalledResource<Plugin::Model>;

// The dictionaries of the installed plugins, in the order of their descriptions. Plugins that are disabled, invalid or
// made for a newer Phonometrica are left out, and so are dictionaries whose file is missing.
std::vector<InstalledDictionary> installed_dictionaries(Runtime &rt);

// The tagging models of the installed plugins. Their path is in the folder of the models, where the file may not have
// been downloaded yet: see is_downloaded().
std::vector<InstalledModel> installed_tagging_models(Runtime &rt);

// Those of the plugins that are disabled: they cannot be chosen, even if they were before.
std::vector<InstalledDictionary> disabled_dictionaries(Runtime &rt);
std::vector<InstalledModel> disabled_tagging_models(Runtime &rt);

// Whether the file of a model is there and complete.
bool is_downloaded(const InstalledModel &model);

// The file meant by `name_or_path`: that of the installed dictionary or model with this id (case-insensitive),
// otherwise `name_or_path` itself. Throws if it is a mere name (no folder, no extension) that is neither the id of an
// installed resource nor a file, if several plugins have a resource with this id, or if the model has not been
// downloaded.
String find_dictionary(Runtime &rt, const String &name_or_path);
String find_tagging_model(Runtime &rt, const String &name_or_path);

// For scripts that name no dictionary or model: `path` is the one saved by the dialogs. Throws if it belongs to a plugin
// that is disabled, as the dialogs no longer offer it.
void check_saved_dictionary(Runtime &rt, const String &path);
void check_saved_tagging_model(Runtime &rt, const String &path);

// Forget the tagging model selected last if it is one of `models`, those of a plugin that was uninstalled. Its file is kept.
void forget_tagging_models(const std::vector<Plugin::Model> &models);

// Scripts: get_dictionaries(), get_tagging_models().
void initialize_plugin_resource_natives(Runtime &rt);

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_RESOURCES_HPP
