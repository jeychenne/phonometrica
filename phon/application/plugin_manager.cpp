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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <filesystem>
#include <phon/application/plugin_manager.hpp>
#include <phon/error.hpp>
#include <phon/runtime.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/print.hpp>

namespace phonometrica {

namespace {

String script_directory(const String &plugin_path) { return filesystem::join(plugin_path, "Scripts"); }

// The engine gives canonical paths.
std::string canonical_folder(const String &path)
{
	std::error_code ec;
	auto folder = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(path.data()), size_t(path.size())));
	auto canonical = std::filesystem::weakly_canonical(folder, ec);
	auto text = (ec ? folder : canonical).u8string();
	std::string result(reinterpret_cast<const char *>(text.data()), text.size());
	auto separator = char(std::filesystem::path::preferred_separator);
	if (!result.empty() && result.back() != separator) result.push_back(separator);
	return result;
}

} // namespace

PluginManager::PluginManager(Runtime &rt, Callbacks callbacks) :
	runtime(rt), m_callbacks(std::move(callbacks))
{
	runtime.set_redefinition_hook([this](const String &function, const std::string &old_file, const std::string &new_file) {
		on_redefinition(function, old_file, new_file);
	});
}

PluginManager::~PluginManager()
{
	runtime.set_redefinition_hook(nullptr);
	// At exit, only finalize.phon matters: the session is going away, so there is nothing to retract.
	while (!m_plugins.empty())
	{
		auto scripts = m_plugins[m_plugins.size() - 1]->get_script_directory();
		m_plugins.remove_at(m_plugins.size() - 1);
		runtime.remove_import_path(scripts);
	}
}

void PluginManager::add_import_paths(Runtime &rt, const std::vector<String> &dirs)
{
	for (auto &c : find_candidates(rt, dirs, nullptr))
	{
		if (Plugin::check_requirement(c.manifest).empty()) {
			rt.add_import_path(script_directory(c.path), true);
		}
	}
}

std::vector<PluginManager::Candidate> PluginManager::find_candidates(Runtime &rt, const std::vector<String> &dirs,
	const std::function<void(const String &, const String &, const String &)> &failed)
{
	std::vector<Candidate> candidates;

	// Later directories (the user's) replace earlier ones (the system's) when ids match; within one directory, a duplicate
	// id is an error.
	for (size_t d = 0; d < dirs.size(); d++)
	{
		auto &plugin_dir = dirs[d];
		if (!filesystem::exists(plugin_dir))
			continue;

		auto files = filesystem::list_directory(plugin_dir);
		std::sort(files.begin(), files.end());

		for (auto &name : files)
		{
			String path = filesystem::join(plugin_dir, name);
			// Folders starting with a dot are reserved (staging and backup folders of the plugin installer).
			if (name.starts_with('.') || !filesystem::is_directory(path))
				continue;
			if (filesystem::exists(filesystem::join(path, "ignore.txt")))
				continue;

			String label = name;
			try
			{
				auto manifest = Plugin::read_manifest(rt, path);
				label = manifest.name;
				auto it = std::find_if(candidates.begin(), candidates.end(), [&](const Candidate &c) {
					return Plugin::same_id(c.manifest.id, manifest.id);
				});
				if (it == candidates.end())
				{
					candidates.push_back({path, std::move(manifest), d});
				}
				else if (it->dir_index < d)
				{
					// A user plugin replaces the system plugin with the same id.
					*it = {path, std::move(manifest), d};
				}
				else
				{
					throw error("Plugin \"%\" in % has the same id (\"%\") as the plugin in %. Plugin ids must be "
					            "unique.", manifest.name, path, manifest.id, it->path);
				}
			}
			catch (std::exception &e)
			{
				if (failed) failed(path, label, String(e.what()));
			}
		}
	}

	return candidates;
}

void PluginManager::load_all()
{
	m_unloaded.clear();
	auto failed = [this](const String &path, const String &name, const String &msg) {
		set_unloaded(path, msg);
		if (m_callbacks.failed) m_callbacks.failed(path, name, msg);
	};
	auto candidates = find_candidates(runtime, m_dirs, failed);

	// The modules of all the plugins can be imported by the initialize.phon of any of them, whatever their order.
	for (auto &c : candidates)
	{
		if (Plugin::check_requirement(c.manifest).empty()) {
			runtime.add_import_path(script_directory(c.path), true);
		}
	}

	for (auto &c : candidates)
	{
		// A plugin written for a newer Phonometrica is not loaded.
		auto msg = Plugin::check_requirement(c.manifest);
		if (!msg.empty())
		{
			set_unloaded(c.path, msg);
			if (m_callbacks.refused) m_callbacks.refused(c.path, c.manifest, msg);
			continue;
		}

		String name = c.manifest.name;
		try
		{
			load(c.path, std::move(c.manifest));
		}
		catch (std::exception &e)
		{
			failed(c.path, name, String(e.what()));
		}
	}
}

std::vector<PluginManager::Unloaded> PluginManager::unloaded() const
{
	std::vector<Unloaded> result;
	for (auto &u : m_unloaded)
	{
		if (filesystem::exists(u.path))
			result.push_back(u);
	}
	return result;
}

void PluginManager::set_unloaded(const String &path, const String &reason)
{
	Unloaded u;
	u.path = path;
	u.id = u.name = filesystem::base_name(path);
	u.reason = reason;
	try
	{
		auto manifest = Plugin::read_manifest(runtime, path);
		u.id = manifest.id;
		u.name = manifest.name;
		u.version = manifest.version;
	}
	catch (std::exception &)
	{
		// The folder's name is all that is known.
	}
	std::erase_if(m_unloaded, [&](const Unloaded &other) { return other.path == path; });
	m_unloaded.push_back(std::move(u));
}

void PluginManager::unload_all()
{
	while (!m_plugins.empty()) {
		remove_at(m_plugins.size() - 1);
	}
}

void PluginManager::reload_all()
{
	unload_all();
	// A plugin that failed to load left code behind too (initialize.phon may have run halfway): forget everything that
	// came from the plugin folders, loaded or not.
	for (auto &dir : m_dirs)
	{
		if (filesystem::exists(dir)) {
			forget_code(dir);
		}
	}
	load_all();
}

void PluginManager::forget_code(const String &dir)
{
	runtime.unload_directory(dir);
	// Event handlers connected by the code of that folder (std/signal.phon), now that its functions are gone.
	auto disconnect = runtime.get_function("__disconnect_unloaded");
	if (disconnect.is_null())
		return;
	try
	{
		Variant arg = Variant::make(dir);
		runtime.call(disconnect, &arg, 1);
	}
	catch (std::exception &e)
	{
		auto msg = utils::format("Error while disconnecting the event handlers of %: %\n", dir, e.what());
		runtime.print_error(std::string_view(msg.data(), (size_t) msg.size()));
	}
}

Plugin *PluginManager::load(const String &path)
{
	try
	{
		auto manifest = Plugin::read_manifest(runtime, path);
		if (auto msg = Plugin::check_requirement(manifest); !msg.empty()) {
			throw error(msg);
		}
		return load(path, std::move(manifest));
	}
	catch (std::exception &e)
	{
		set_unloaded(path, String(e.what()));
		throw;
	}
}

Plugin *PluginManager::load(const String &path, Plugin::Manifest manifest)
{
	if (auto *other = find(manifest.id))
	{
		throw error("Plugin \"%\" in % has the same id (\"%\") as the plugin in %. Plugin ids must be unique.",
		            manifest.name, path, manifest.id, other->path());
	}

	// Any script can import the modules of the plugin. They come last, so that installing a plugin does not change the
	// meaning of an `import` that already worked.
	auto scripts = script_directory(path);
	runtime.add_import_path(scripts, true);

	const auto folder = canonical_folder(path);
	m_folders.push_back({ folder, manifest.name });
	m_loading = true;
	AutoPlugin plugin;
	try
	{
		plugin = std::make_shared<Plugin>(runtime, path, std::move(manifest));
		m_loading = false;
	}
	catch (...)
	{
		m_loading = false;
		forget_folder(folder);
		// initialize.phon may have defined functions or connected handlers before it failed: take them back, so that a
		// plugin that failed to load leaves nothing behind.
		runtime.remove_import_path(scripts);
		forget_code(path);
		throw;
	}

	m_plugins.append(plugin);
	std::erase_if(m_unloaded, [&](const Unloaded &u) { return u.path == path; });
	if (m_callbacks.loaded) m_callbacks.loaded(*plugin);
	report_redefinitions();

	return plugin.get();
}

void PluginManager::unload(Plugin *plugin)
{
	for (intptr_t i = 0; i < m_plugins.size(); i++)
	{
		if (m_plugins[i].get() == plugin)
		{
			remove_at(i);
			return;
		}
	}
}

void PluginManager::remove_at(intptr_t index)
{
	auto plugin = m_plugins[index];
	auto path = plugin->path();
	auto scripts = plugin->get_script_directory();
	if (m_callbacks.unloading) m_callbacks.unloading(*plugin);
	m_plugins.remove_at(index);
	// The last reference: ~Plugin runs finalize.phon, which may still call the plugin's functions, so the session
	// forgets the folder's code only afterwards.
	plugin.reset();
	runtime.remove_import_path(scripts);
	forget_code(path);
	forget_folder(canonical_folder(path));
}

void PluginManager::on_redefinition(const String &function, const std::string &old_file, const std::string &new_file)
{
	auto folder_of = [this](const std::string &file) -> const Folder * {
		for (auto &f : m_folders)
			if (file.compare(0, f.path.size(), f.path) == 0) return &f;
		return nullptr;
	};
	auto *before = folder_of(old_file), *after = folder_of(new_file);
	// A script of the user that redefines a function is not a conflict between plugins.
	if (!before || !after || before == after)
		return;
	// The scripts of the commands define their functions each time they are executed.
	if (!m_reported.emplace(std::string(function.data(), size_t(function.size())), after->path).second)
		return;
	m_redefinitions.push_back({ before->path, after->path, function });
	if (!m_loading) report_redefinitions();
}

void PluginManager::report_redefinitions()
{
	auto label = [this](const std::string &folder) {
		for (auto &f : m_folders)
			if (f.path == folder) return f.label;
		return String();
	};

	while (!m_redefinitions.empty())
	{
		// All the functions of the first pair of plugins.
		const auto before = m_redefinitions.front().old_folder, after = m_redefinitions.front().new_folder;
		std::vector<String> functions;
		std::erase_if(m_redefinitions, [&](const Redefinition &r) {
			if (r.old_folder != before || r.new_folder != after) return false;
			functions.push_back(r.function);
			return true;
		});

		constexpr size_t MAX_NAMES = 5;
		String names;
		for (size_t i = 0; i < std::min(functions.size(), MAX_NAMES); i++)
		{
			if (i > 0) names.append(", ");
			names.append(functions[i]);
		}
		if (functions.size() > MAX_NAMES)
			names.append(utils::format(" and % more", functions.size() - MAX_NAMES));

		const bool one = functions.size() == 1;
		auto msg = utils::format("Warning: the plugins \"%\" and \"%\" both define the function% %. Only the version% of "
		                         "\"%\" can be used.", label(before), label(after), one ? "" : "s", names, one ? "" : "s", label(after));
		if (m_callbacks.conflict) m_callbacks.conflict(msg);
	}
}

void PluginManager::forget_folder(const std::string &path)
{
	std::erase_if(m_folders, [&](const Folder &f) { return f.path == path; });
	std::erase_if(m_redefinitions, [&](const Redefinition &r) { return r.old_folder == path || r.new_folder == path; });
	// If the plugin is loaded again, it redefines the functions again.
	std::erase_if(m_reported, [&](const auto &r) { return r.second == path; });
}

Plugin *PluginManager::find(const String &name) const
{
	// By id first (case-insensitive), then by display name.
	for (auto &plugin : m_plugins)
	{
		if (Plugin::same_id(plugin->id(), name))
			return plugin.get();
	}
	for (auto &plugin : m_plugins)
	{
		if (plugin->label() == name)
			return plugin.get();
	}
	return nullptr;
}

} // namespace phonometrica
