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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <atomic>
#include <chrono>
#include <filesystem>
#include <phon/application/plugin_installer.hpp>
#include <phon/application/plugin_manager.hpp>
#include <phon/error.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/zip.hpp>

namespace phonometrica {

namespace fs = std::filesystem;

namespace {

fs::path to_path(const String &s)
{
	return fs::path(std::u8string(reinterpret_cast<const char8_t *>(s.data()), (size_t) s.size()));
}

String to_string(const fs::path &p)
{
	auto s = p.u8string();
	return String(reinterpret_cast<const char *>(s.data()), (intptr_t) s.size());
}

// The stem of an archive's file name: "PFC-0.5.zip" -> "PFC-0.5".
String archive_stem(const String &archive)
{
	return to_string(to_path(archive).stem());
}

} // namespace

PluginInstaller::PluginInstaller(Runtime &rt, String plugin_dir) :
	runtime(rt), m_plugin_dir(std::move(plugin_dir))
{

}

String PluginInstaller::target_path(const String &id) const
{
	return filesystem::join(m_plugin_dir, id);
}

String PluginInstaller::backup_path(const String &id) const
{
	return filesystem::join(m_plugin_dir, ".backup", id);
}

bool PluginInstaller::is_user_plugin(const String &path) const
{
	std::error_code ec;
	auto dir = fs::weakly_canonical(to_path(m_plugin_dir), ec);
	auto p = fs::weakly_canonical(to_path(path), ec);
	return !ec && p.parent_path() == dir;
}

PluginInstaller::Staged PluginInstaller::stage(const String &archive, const String &default_id) const
{
	if (!filesystem::is_file(archive)) {
		throw error("Cannot find archive \"%\"", archive);
	}

	// A fresh staging folder for this archive: <plugin_dir>/.staging/<time>-<counter>.
	static std::atomic<int> counter{0};
	auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	auto staging = to_path(m_plugin_dir) / ".staging" / (std::to_string(stamp) + "-" + std::to_string(counter++));
	fs::create_directories(staging);

	Staged result;
	result.staging = to_string(staging);

	try
	{
		utils::unzip(archive, result.staging);

		// The plugin is at the top of the archive, or in its only folder (GitHub archives hold one folder named
		// <repository>-<version>). macOS's resource folder doesn't count.
		fs::path root;
		if (fs::exists(staging / "description.phon"))
		{
			root = staging;
		}
		else
		{
			std::vector<fs::path> dirs;
			for (auto &entry : fs::directory_iterator(staging))
			{
				auto name = entry.path().filename().u8string();
				if (entry.is_directory() && name != u8"__MACOSX")
					dirs.push_back(entry.path());
			}
			if (dirs.size() == 1 && fs::exists(dirs.front() / "description.phon"))
				root = dirs.front();
		}
		if (root.empty()) {
			throw error("The archive \"%\" does not contain a plugin: description.phon must be at its top, or in its "
			            "only folder", archive);
		}
		result.root = to_string(root);

		// The id to use if the manifest has none: the given one, else the archive's folder if it is a valid id, else
		// the archive's name.
		String id = default_id;
		if (id.empty())
		{
			auto folder = root == staging ? String() : to_string(root.filename());
			id = Plugin::is_valid_id(folder) ? folder : archive_stem(archive);
		}

		result.manifest = Plugin::read_manifest(runtime, result.root, id);
		if (auto msg = Plugin::check_requirement(result.manifest); !msg.empty()) {
			throw error(msg);
		}
	}
	catch (...)
	{
		discard(result);
		throw;
	}

	return result;
}

String PluginInstaller::commit(const Staged &staged, const String &replace) const
{
	auto target = to_path(target_path(staged.manifest.id));
	auto backup = to_path(backup_path(staged.manifest.id));

	if (!replace.empty() && is_user_plugin(replace) && fs::exists(to_path(replace)))
	{
		fs::remove_all(backup);
		fs::create_directories(backup.parent_path());
		fs::rename(to_path(replace), backup);
	}
	if (fs::exists(target)) {
		throw error("Cannot install plugin \"%\": the folder % already exists", staged.manifest.name, to_string(target));
	}

	fs::rename(to_path(staged.root), target);
	discard(staged);

	return to_string(target);
}

String PluginInstaller::find_unloaded(const PluginManager &manager, const String &id) const
{
	// The folder that the plugin will be installed in comes first, since it must be free. It may belong to a loaded
	// plugin that has another id.
	auto target = target_path(id);
	if (filesystem::exists(target))
	{
		for (auto &plugin : manager.plugins())
		{
			std::error_code ec;
			if (fs::equivalent(to_path(plugin->path()), to_path(target), ec))
				return String();
		}
		return is_user_plugin(target) ? target : String();
	}
	for (auto &u : manager.unloaded())
	{
		if (Plugin::same_id(u.id, id) && is_user_plugin(u.path))
			return u.path;
	}
	for (auto &d : manager.disabled())
	{
		if (Plugin::same_id(d.manifest.id, id) && is_user_plugin(d.path))
			return d.path;
	}
	return String();
}

void PluginInstaller::discard(const Staged &staged) const
{
	if (staged.staging.empty())
		return;
	std::error_code ec;
	auto staging = to_path(staged.staging);
	fs::remove_all(staging, ec);
	// Remove .staging itself once it is empty.
	fs::remove(staging.parent_path(), ec);
}

bool PluginInstaller::restore_backup(const String &id, const String &failed, const String &original) const
{
	auto backup = to_path(backup_path(id));
	if (!fs::exists(backup))
		return false;
	std::error_code ec;
	if (!failed.empty())
		fs::remove_all(to_path(failed), ec);
	fs::rename(backup, to_path(original));
	return true;
}

void PluginInstaller::remove_backup(const String &id) const
{
	std::error_code ec;
	auto dir = to_path(m_plugin_dir) / ".backup";
	std::vector<fs::path> backups;
	for (auto &entry : fs::directory_iterator(dir, ec))
	{
		if (Plugin::same_id(to_string(entry.path().filename()), id))
			backups.push_back(entry.path());
	}
	for (auto &backup : backups)
		fs::remove_all(backup, ec);
	// Remove .backup itself once it is empty.
	fs::remove(dir, ec);
}

} // namespace phonometrica
