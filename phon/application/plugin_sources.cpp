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
#include <filesystem>
#include <phon/application/plugin.hpp>
#include <phon/application/plugin_sources.hpp>
#include <phon/application/settings.hpp>
#include <phon/error.hpp>
#include <phon/list.hpp>
#include <phon/utils/file_system.hpp>

namespace phonometrica {

namespace fs = std::filesystem;

static const char *SETTING = "plugin_sources";

static fs::path canonical(const String &s)
{
	fs::path p(std::u8string(reinterpret_cast<const char8_t *>(s.data()), (size_t) s.size()));
	std::error_code ec;
	auto result = fs::weakly_canonical(p, ec);
	if (ec) result = p.lexically_normal();
	// "folder/" and "folder" are the same folder.
	return result.has_filename() ? result : result.parent_path();
}

static String to_string(const fs::path &p)
{
	auto s = p.u8string();
	return String(reinterpret_cast<const char *>(s.data()), (intptr_t) s.size());
}

// The path of `file` in `folder`, empty if it is not inside.
static fs::path relative_to(const fs::path &file, const fs::path &folder)
{
	auto [f, d] = std::mismatch(file.begin(), file.end(), folder.begin(), folder.end());
	if (d != folder.end())
		return {};
	fs::path result;
	for (; f != file.end(); ++f)
		result /= *f;
	return result;
}

std::vector<String> PluginSources::remembered() const
{
	std::vector<String> result;
	try
	{
		auto list = Settings::get_list(SETTING);
		for (intptr_t i = 1; i <= list.size(); i++)
		{
			auto item = list.get(i);
			if (item.is<String>())
				result.push_back(item.to<String>());
		}
	}
	catch (std::exception &)
	{
		// Nothing remembered yet.
	}
	return result;
}

PluginSources::Folder PluginSources::describe(const String &path, bool in_place) const
{
	auto base = to_string(canonical(path).filename());
	Folder folder{path, base, base, in_place, in_place};
	try
	{
		auto manifest = Plugin::read_manifest(runtime, to_string(canonical(path)));
		folder.id = manifest.id;
		folder.name = manifest.name;
	}
	catch (std::exception &)
	{
		// A plugin whose description has an error still has to be edited.
	}
	return folder;
}

std::vector<PluginSources::Folder> PluginSources::installed() const
{
	std::vector<Folder> result;
	if (!filesystem::is_directory(m_plugin_dir))
		return result;
	for (auto &name : filesystem::list_directory(m_plugin_dir))
	{
		auto path = filesystem::join(m_plugin_dir, name);
		if (!name.starts_with('.') && filesystem::is_directory(path))
			result.push_back(describe(path, true));
	}
	return result;
}

std::vector<PluginSources::Folder> PluginSources::folders() const
{
	std::vector<Folder> result;
	for (auto &path : remembered())
	{
		if (filesystem::is_file(filesystem::join(path, "description.phon")))
			result.push_back(describe(path, false));
	}
	auto sources = result.size();
	for (auto &folder : installed())
	{
		bool elsewhere = false;
		for (size_t i = 0; i < sources; i++)
		{
			if (Plugin::same_id(result[i].id, folder.id))
				result[i].installed = elsewhere = true;
		}
		if (!elsewhere)
			result.push_back(folder);
	}
	std::sort(result.begin(), result.end(), [](const Folder &a, const Folder &b) {
		return a.name == b.name ? a.path < b.path : a.name < b.name;
	});
	return result;
}

bool PluginSources::is_installed(const String &folder) const
{
	return canonical(folder).parent_path() == canonical(m_plugin_dir);
}

void PluginSources::remember(const String &folder)
{
	auto path = to_string(canonical(folder));
	if (!filesystem::is_file(filesystem::join(path, "description.phon"))) {
		throw error("The folder \"%\" is not a plugin: it has no file description.phon", path);
	}
	if (is_installed(path))
		return;

	auto id = describe(path, false).id;
	Array<Variant> paths;
	for (auto &other : remembered())
	{
		if (canonical(other) != canonical(path) && !Plugin::same_id(describe(other, false).id, id))
			paths.append(Variant::make(other));
	}
	paths.append(Variant::make(path));
	Settings::set_value(SETTING, std::move(paths));
}

void PluginSources::forget(const String &folder)
{
	auto path = canonical(folder);
	Array<Variant> paths;
	for (auto &other : remembered())
	{
		if (canonical(other) != path)
			paths.append(Variant::make(other));
	}
	Settings::set_value(SETTING, std::move(paths));
}

void PluginSources::forget_plugin(const String &id)
{
	auto all = remembered();
	Array<Variant> paths;
	for (auto &path : all)
	{
		if (!Plugin::same_id(describe(path, false).id, id))
			paths.append(Variant::make(path));
	}
	if (size_t(paths.size()) != all.size())
		Settings::set_value(SETTING, std::move(paths));
}

String PluginSources::source_folder(const String &id) const
{
	for (auto &folder : folders())
	{
		if (!folder.in_place && Plugin::same_id(folder.id, id))
			return folder.path;
	}
	return String();
}

PluginSources::Folder PluginSources::owner(const String &file) const
{
	auto path = canonical(file);
	auto all = folders();
	auto copies = installed();
	all.insert(all.end(), copies.begin(), copies.end());
	for (auto &folder : all)
	{
		if (!relative_to(path, canonical(folder.path)).empty())
			return folder;
	}
	return Folder{String(), String(), String(), false, false};
}

String PluginSources::source_of(const String &file) const
{
	auto folder = owner(file);
	if (folder.path.empty() || !folder.in_place)
		return file;
	for (auto &source : folders())
	{
		if (source.in_place || !Plugin::same_id(source.id, folder.id))
			continue;
		auto candidate = canonical(source.path) / relative_to(canonical(file), canonical(folder.path));
		if (fs::is_regular_file(candidate))
			return to_string(candidate);
	}
	return file;
}

} // namespace phonometrica
