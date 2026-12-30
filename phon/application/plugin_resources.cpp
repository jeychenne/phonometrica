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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <filesystem>
#include <phon/application/bindings.hpp>
#include <phon/application/plugin_resources.hpp>
#include <phon/application/plugin_manager.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/error.hpp>
#include <phon/list.hpp>
#include <phon/runtime.hpp>
#include <phon/table.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/print.hpp>

namespace phonometrica {

// Plugins that can be used, in the folders that the main window loads plugins from.
static std::vector<PluginManager::Candidate> usable_plugins(Runtime &rt, std::vector<PluginManager::Disabled> *disabled = nullptr)
{
	std::vector<String> dirs = { filesystem::join(Settings::resources_directory(), "Plugins"), Settings::plugin_directory() };
	auto plugins = PluginManager::find_candidates(rt, dirs, nullptr, disabled);
	std::erase_if(plugins, [](auto &plugin) { return !Plugin::check_requirement(plugin.manifest).empty(); });
	return plugins;
}

// P is a plugin that can be used, or one that is disabled.
template<class P>
static std::vector<InstalledDictionary> dictionaries_of(const std::vector<P> &plugins)
{
	std::vector<InstalledDictionary> result;
	for (auto &plugin : plugins)
	{
		auto &m = plugin.manifest;
		for (auto &d : m.dictionaries)
		{
			auto path = Plugin::dictionary_path(plugin.path, d);
			if (filesystem::is_file(path))
				result.push_back({d, path, m.name, m.version, plugin.path, m.repository});
		}
	}
	return result;
}

template<class P>
static std::vector<InstalledModel> tagging_models_of(const std::vector<P> &plugins)
{
	std::vector<InstalledModel> result;
	for (auto &plugin : plugins)
	{
		auto &m = plugin.manifest;
		for (auto &model : m.models)
		{
			if (model.type == "tagging")
			{
				auto path = filesystem::nativize(filesystem::join(Transcriber::model_directory(), model.file_name));
				result.push_back({model, path, m.name, m.version, plugin.path, m.repository});
			}
		}
	}
	return result;
}

std::vector<InstalledDictionary> installed_dictionaries(Runtime &rt)
{
	return dictionaries_of(usable_plugins(rt));
}

std::vector<InstalledModel> installed_tagging_models(Runtime &rt)
{
	return tagging_models_of(usable_plugins(rt));
}

static std::vector<PluginManager::Disabled> disabled_plugins(Runtime &rt)
{
	std::vector<PluginManager::Disabled> result;
	usable_plugins(rt, &result);
	return result;
}

std::vector<InstalledDictionary> disabled_dictionaries(Runtime &rt)
{
	return dictionaries_of(disabled_plugins(rt));
}

std::vector<InstalledModel> disabled_tagging_models(Runtime &rt)
{
	return tagging_models_of(disabled_plugins(rt));
}

bool is_downloaded(const InstalledModel &model)
{
	std::error_code ec;
	auto *path = reinterpret_cast<const char8_t *>(model.path.data());
	auto size = std::filesystem::file_size(std::filesystem::path(path, path + model.path.size()), ec);
	return !ec && int64_t(size) == model.info.size;
}

// The resource with the id `name_or_path`, or null if `name_or_path` is the path of a file. `what` names the kind of
// resource in messages, and `list` is the list of these resources in the description of a plugin.
template<class T, class R>
static const T *find_resource(Runtime &rt, const std::vector<T> &resources, std::vector<R> Plugin::Manifest::*list,
                              const String &name_or_path, const char *what)
{
	const T *found = nullptr;
	for (auto &r : resources)
	{
		if (!Plugin::same_id(r.info.id, name_or_path))
			continue;
		if (found)
		{
			throw error("The plugins \"%\" and \"%\" both have a % named \"%\": give the path of the file instead",
			            found->plugin, r.plugin, what, name_or_path);
		}
		found = &r;
	}
	if (found || filesystem::is_file(name_or_path))
		return found;

	for (auto &plugin : disabled_plugins(rt))
	{
		for (auto &r : plugin.manifest.*list)
		{
			if (Plugin::same_id(r.id, name_or_path))
			{
				throw error("The % \"%\" belongs to the plugin \"%\", which is disabled: enable it in Tools > Plugins > "
				            "Manage plugins", what, name_or_path, plugin.manifest.name);
			}
		}
	}

	String names;
	for (auto &r : resources)
	{
		if (!names.empty()) names.append(", ");
		names.append(r.info.id);
	}
	throw error("No % named \"%\" is installed (%)", what, name_or_path,
	            names.empty() ? String("there is none") : utils::format("installed: %", names));
}

String find_dictionary(Runtime &rt, const String &name_or_path)
{
	// A path never looks like an id, unless it is a file without an extension in the current folder.
	if (!Plugin::is_valid_id(name_or_path))
		return name_or_path;

	auto dictionaries = installed_dictionaries(rt);
	auto *d = find_resource(rt, dictionaries, &Plugin::Manifest::dictionaries, name_or_path, "dictionary");
	return d ? d->path : name_or_path;
}

String find_tagging_model(Runtime &rt, const String &name_or_path)
{
	if (!Plugin::is_valid_id(name_or_path))
		return name_or_path;

	auto models = installed_tagging_models(rt);
	auto *m = find_resource(rt, models, &Plugin::Manifest::models, name_or_path, "tagging model");
	if (!m)
		return name_or_path;
	if (!is_downloaded(*m))
	{
		throw error("The file of the tagging model \"%\" has not been downloaded yet: select this model in Speech > Tag "
		            "transcriptions, and click Download", m->info.id);
	}
	return m->path;
}

// The file may not exist, and the settings may write its path in another way.
static bool is_same_path(const String &a, const String &b)
{
	auto canonical = [](const String &s) {
		auto *text = reinterpret_cast<const char8_t *>(s.data());
		std::filesystem::path path(text, text + s.size());
		std::error_code ec;
		auto result = std::filesystem::weakly_canonical(path, ec);
		return ec ? path.lexically_normal() : result;
	};
	return canonical(a) == canonical(b);
}

template<class T>
static void check_not_disabled(const std::vector<T> &installed, const std::vector<T> &disabled, const String &path,
                               const char *what, const char *option)
{
	if (path.empty())
		return;
	auto has_path = [&](const T &r) { return is_same_path(r.path, path); };
	auto it = std::find_if(disabled.begin(), disabled.end(), has_path);
	// The files of the models are all in the same folder: an enabled plugin may have the same one.
	if (it == disabled.end() || std::any_of(installed.begin(), installed.end(), has_path))
		return;
	throw error("The % \"%\", which was selected last, belongs to the plugin \"%\", which is disabled: enable it in "
	            "Tools > Plugins > Manage plugins, or choose another one with the option \"%\"",
	            what, it->info.name, it->plugin, option);
}

void check_saved_dictionary(Runtime &rt, const String &path)
{
	check_not_disabled(installed_dictionaries(rt), disabled_dictionaries(rt), path, "dictionary", "dictionary");
}

void check_saved_tagging_model(Runtime &rt, const String &path)
{
	check_not_disabled(installed_tagging_models(rt), disabled_tagging_models(rt), path, "tagging model", "model");
}

void forget_tagging_models(const std::vector<Plugin::Model> &models)
{
	// Saved by TaggingModelField (phon/gui/tagging_model_field.cpp).
	const String category("tag");
	const auto id = Settings::value_or(category, String("model_id"), String());
	if (id.empty() || std::none_of(models.begin(), models.end(), [&](auto &m) { return Plugin::same_id(m.id, id); }))
		return;
	Settings::remove_value(category, "model_id");
	Settings::remove_value(category, "model_path");
}

static void set(Table &table, const char *key, const String &value)
{
	table.set(Variant::make(String(key)), Variant::make(value));
}

// What scripts see of a resource.
template<class T>
static Table to_table(const InstalledResource<T> &r)
{
	Table t;
	set(t, "id", r.info.id);
	set(t, "name", r.info.name);
	set(t, "description", r.info.description);
	set(t, "path", r.path);
	set(t, "language", r.info.language);
	set(t, "license", r.info.license);
	List citation;
	for (auto &reference : r.info.citation) citation.append(Variant::make(reference));
	t.set(Variant::make(String("citation")), Variant::make(citation));
	set(t, "plugin", r.plugin);
	set(t, "version", r.plugin_version);
	return t;
}

void initialize_plugin_resource_natives(Runtime &rt)
{
	using namespace bindings;

	// get_dictionaries(): the installed dictionaries, as a list of tables.
	rt.add_function("get_dictionaries", [&rt](Isolate &iso) -> List {
		return guarded(iso, [&]() -> List {
			List result;
			for (auto &d : installed_dictionaries(rt)) result.append(Variant::make(to_table(d)));
			return result;
		});
	});

	// get_tagging_models(): likewise; the path is empty if the file has not been downloaded.
	rt.add_function("get_tagging_models", [&rt](Isolate &iso) -> List {
		return guarded(iso, [&]() -> List {
			List result;
			for (auto &m : installed_tagging_models(rt))
			{
				auto t = to_table(m);
				if (!is_downloaded(m)) set(t, "path", String());
				result.append(Variant::make(t));
			}
			return result;
		});
	});
}

} // namespace phonometrica
