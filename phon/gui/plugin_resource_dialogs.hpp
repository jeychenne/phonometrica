// Phonometrica — the two dialogs shared by the fields that choose a resource of a plugin (DictionaryField, ModelField):
// the license and references of an installed resource, and the list of those that can be downloaded.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
