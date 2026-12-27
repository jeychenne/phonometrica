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
 * Purpose: the two dialogs shared by the fields that choose a resource of a plugin (DictionaryField, ModelField): the *
 * license and references of an installed resource, and the list of those that can be downloaded.                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_RESOURCE_DIALOGS_HPP
#define PHONOMETRICA_PLUGIN_RESOURCE_DIALOGS_HPP

#include <functional>
#include <vector>
#include <QString>
#include <phon/application/plugin_resources.hpp>

class QWidget;

namespace phonometrica {

// A resource offered by "Download...".
struct PublishedResource
{
	const char *id;
	const char *name;
	const char *license;
};

// A plugin in a public GitHub repository. The newest version that works with this Phonometrica is installed, so a new
// version of a plugin does not have to be entered in the lists of the fields; a new resource or plugin does.
struct PublishedPlugin
{
	const char *name;
	const char *repository;
	std::vector<PublishedResource> resources;
};

// Let the user choose one of `plugins`, whose resources are listed below its name, and install or update it. `intro` is
// shown above the list, and `installed` says whether a resource is ready to use. Returns the plugin, or null if nothing
// was installed.
const PublishedPlugin *download_published_plugin(QWidget *parent, const QString &title, const QString &intro,
                                                 const std::vector<PublishedPlugin> &plugins,
                                                 const std::function<bool(const PublishedResource &)> &installed);

// Where an installed resource comes from, its license and a link "details", in small print.
QString plugin_resource_hint(const Plugin::Resource &info, const String &plugin, const String &version);

// Shown instead when the resource chosen before belongs to a plugin that is disabled now.
QString disabled_resource_hint(const Plugin::Resource &info, const String &plugin);

// The license and the references of an installed resource. `folder` is opened by a button.
void show_plugin_resource(QWidget *parent, const Plugin::Resource &info, const String &plugin, const String &version, const QString &folder);

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_RESOURCE_DIALOGS_HPP
