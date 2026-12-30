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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * purpose: see header. Since the A1 base-type swap the settings store lives in the NEW engine: `phon` is a Table      *
 * held as an isolate global and `phon.settings` is a nested Table. Both are CoW values (engine roadmap E2), so        *
 * every C++-side mutation is a read-modify-write: fetch the tables from the global, set the key (which may detach),   *
 * and write the result back through add_global. Never cache a Table across calls.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>
#include <phon/application/constants.hpp>
#include <phon/application/settings.hpp>
#include <phon/definitions.hpp>
#include <phon/error.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/file.hpp>
#include <phon/utils/atomic_file.hpp>

namespace phonometrica {

Runtime *Settings::runtime = nullptr;
String Settings::std_resource_path;
static String program_dir; // see Settings::program_directory()
std::function<String(const String &)> Settings::load_script;

static String settings_key("settings");
static String last_dir_key("last_directory");

static bool saving_enabled = false; // see Settings::save()

// Engine values cannot be shared between threads. Threads other than the one that initialized the settings read this copy
// of the "category.name" settings instead of phon.settings (see Settings::value_or()).
using PlainValue = std::variant<bool, double, std::string>;
static std::thread::id owner_thread;
static std::mutex plain_mutex;
static std::map<std::string, PlainValue> plain_values;

// --- CoW plumbing -----------------------------------------------------------------

static Variant str_key(const String &s)
{
	return Variant::make(s);
}

static Variant str_key(const char *s)
{
	return Variant::make(String(s));
}

// Fetch phon.settings. Throws if the phon namespace or the settings table is missing.
static Table fetch_settings(Runtime *rt)
{
	if (!rt) {
		throw error("[Internal error] The settings are not initialized");
	}
	auto phon = rt->get_global("phon");
	if (phon.is_null()) {
		throw error("[Internal error] The 'phon' namespace is not loaded");
	}
	return phon.to<Table>().get(str_key(settings_key)).to<Table>();
}

static std::string plain_text(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

static std::optional<PlainValue> to_plain(const Variant &v)
{
	if (v.is_null()) return std::nullopt;
	if (v.is_bool()) return v.to<bool>();
	if (v.is_number()) return v.to<double>();
	if (v.is<String>()) return plain_text(v.to<String>());
	return std::nullopt;
}

// Bring the copy that the other threads read up to date.
static void update_plain_values(const Table &settings)
{
	std::map<std::string, PlainValue> values;
	List categories = settings.keys();
	for (intptr_t i = 1; i <= categories.size(); i++)
	{
		auto category = categories.get(i);
		auto content = settings.get(category);
		if (!category.is<String>() || !content.is<Table>()) continue;
		auto table = content.to<Table>();
		List keys = table.keys();
		for (intptr_t j = 1; j <= keys.size(); j++)
		{
			auto key = keys.get(j);
			if (!key.is<String>()) continue;
			if (auto value = to_plain(table.get(key)))
				values.emplace(plain_text(category.to<String>()) + '/' + plain_text(key.to<String>()), std::move(*value));
		}
	}
	std::lock_guard<std::mutex> lock(plain_mutex);
	plain_values = std::move(values);
}

// Store a (possibly detached) settings table back into the phon global.
static void store_settings(Runtime *rt, const Table &settings)
{
	auto phon = rt->get_global("phon").to<Table>();
	phon.set(str_key(settings_key), Variant::make(settings));
	rt->add_global("phon", Variant::make(phon));
	update_plain_values(settings);
}

void Settings::initialize(Runtime *rt, const String &program_path)
{
	runtime = rt;
	owner_thread = std::this_thread::get_id();
	using namespace filesystem;

	try {
		program_dir = String(std::filesystem::absolute(std::filesystem::path(program_path.data())).parent_path().string());
	}
	catch (...) { }
#if PHON_LINUX
	// argv[0] is a bare name when the program is started from PATH (the menu, a terminal), which would make the folder
	// above the current directory: take the executable's real path instead.
	{
		std::error_code ec;
		auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
		if (!ec)
			program_dir = String(exe.parent_path().string());
	}
#endif

#if PHON_WINDOWS
	// The executable sits next to the resources it ships with.
	std_resource_path = directory_name(program_path);
#elif PHON_MACOS
	// Phonometrica.app/Contents/MacOS/phonometrica -> Phonometrica.app: three levels
	// up from the executable, which is where macdeployqt leaves the bundled tree.
	std_resource_path = directory_name(directory_name(directory_name(program_path)));
#else
	// <prefix>/bin/phonometrica -> <prefix>/share/phonometrica, where the manual, the models and the espeak-ng data are
	// also looked for. The .deb installs to /usr.
	std_resource_path = join(directory_name(program_dir), "share/phonometrica");
#endif

	// Create global functions related to settings
	rt->add_function("get_settings_directory", []() -> String {
		return Settings::settings_directory();
	});
	rt->add_function("get_plugin_directory", []() -> String {
		return Settings::plugin_directory();
	});
	rt->add_function("get_script_directory", []() -> String {
		return Settings::user_script_directory();
	});
	rt->add_function("get_config_path", []() -> String {
		return Settings::config_path();
	});
	// reset_settings(category): the default values of a category of phon.settings, as "Reset" in the preferences.
	rt->add_function("reset_settings", [](Isolate &iso, const String &category) {
		static const std::pair<const char *, void (*)()> resets[] = {
			{ "formants", reset_formants }, { "pitch_tracking", reset_pitch_tracking }, { "intensity", reset_intensity },
			{ "spectrogram", reset_spectrogram }, { "waveform", reset_waveform }, { "sound_plots", reset_sound_plots },
			{ "concordance", reset_concordance }, { "query", reset_query }, { "statistics", reset_statistics },
			{ "display", reset_display }, { "appearance", reset_appearance }, { "font", reset_mono_font },
			{ "recording", reset_recording },
		};
		for (auto &[name, reset] : resets)
		{
			if (category == name) { reset(); return; }
		}
		String names;
		for (auto &[name, reset] : resets) { if (!names.empty()) names.append(", "); names.append("\""); names.append(name); names.append("\""); }
		iso.raise(String::format("[Value error] reset_settings: unknown category \"%s\". Categories: %s.", category.data(), names.data()), 0);
	});
}

String Settings::settings_directory()
{
#if PHON_LINUX
	auto name = "phonometrica";
#else
	auto name = "Phonometrica";
#endif

	return filesystem::join(filesystem::application_directory(), name);
}

String Settings::plugin_directory()
{
	auto path = settings_directory();
	filesystem::append(path, "Plugins");

	return path;
}

String Settings::user_script_directory()
{
	auto path = settings_directory();
	filesystem::append(path, "Scripts");

	return path;
}

String Settings::config_path()
{
	auto path = settings_directory();
	filesystem::append(path, "settings.phon");

	return path;
}

String Settings::get_string(const String &name)
{
	try
	{
		// Get "phon.settings.name"
		return fetch_settings(runtime).get(str_key(name)).to<String>();
	}
	catch (std::runtime_error &e)
	{
		throw error("Invalid setting \"%\": %", name, e.what());
	}
}

bool Settings::get_boolean(const String &name)
{
	try
	{
		return fetch_settings(runtime).get(str_key(name)).to<bool>();
	}
	catch (std::runtime_error &e)
	{
		throw error("Invalid setting \"%\": %", name, e.what());
	}
}

double Settings::get_number(const String &name)
{
	try
	{
		return fetch_settings(runtime).get(str_key(name)).to<double>();
	}
	catch (std::runtime_error &e)
	{
		throw error("Invalid setting \"%\": %", name, e.what());
	}
}

List Settings::get_list(const String &name)
{
	try
	{
		return fetch_settings(runtime).get(str_key(name)).to<List>();
	}
	catch (std::runtime_error &e)
	{
		throw error("Invalid setting \"%\": %", name, e.what());
	}
}

String Settings::get_std_script(String name)
{
	auto path = Settings::resources_directory();
	filesystem::append(path, "std");
	name = filesystem::nativize(name);
	name.append(PHON_EXT_SCRIPT);
	filesystem::append(path, name);

	return path;
}

String Settings::get_last_directory()
{
	return get_string(last_dir_key);
}

void Settings::set_value(const String &key, Variant value)
{
	auto settings = fetch_settings(runtime);
	settings.set(str_key(key), std::move(value));
	store_settings(runtime, settings);
}

void Settings::set_value(const String &key, Array<Variant> value)
{
	List list;
	for (auto &v : value) {
		list.append(v);
	}
	set_value(key, Variant::make(list));
}


void Settings::set_last_directory(const String &path)
{
	if (!path.empty()) {
		set_value(last_dir_key, Variant::make(filesystem::directory_name(path)));
	}
}

int Settings::get_int(const String &name)
{
	return int(get_number(name));
}

// The value of phon.settings[category][name]. Scripts can write anything into phon.settings, which is a plain Table:
// the typed getters below check what they read, so that a wrong value gives an error that names the setting rather
// than a bare conversion error in a measurement function.
static Variant setting_value(Runtime *rt, const String &category, const String &name, const char *expected)
{
	auto cat = fetch_settings(rt).get(str_key(category));
	if (!cat.is<Table>())
		throw error("[Type error] phon.settings[\"%\"] must be a table of settings (see reset_settings)", category);
	auto v = cat.to<Table>().get(str_key(name));
	auto what = [&]() -> const char * {
		if (v.is_null()) return "missing";
		if (v.is_bool()) return "a Boolean";
		if (v.is_number()) return "a number";
		if (v.is<String>()) return "a string";
		return "another kind of value";
	};
	bool ok = false;
	std::string_view e(expected);
	if (e == "an integer") ok = v.is_number() && !v.is_bool() && std::floor(v.to<double>()) == v.to<double>();
	else if (e == "a number") ok = v.is_number() && !v.is_bool();
	else if (e == "true or false") ok = v.is_bool();
	else ok = v.is<String>();
	if (!ok)
		throw error("[Type error] phon.settings[\"%\"][\"%\"] must be %, not %", category, name, expected, what());
	return v;
}

int Settings::get_int(const String &category, const String &name)
{
	// Get "phon.settings.category.name"
	return (int) std::llround(setting_value(runtime, category, name, "an integer").to<double>());
}

bool Settings::get_boolean(const String &category, const String &name)
{
	return setting_value(runtime, category, name, "true or false").to<bool>();
}

double Settings::get_number(const String &category, const String &name)
{
	return setting_value(runtime, category, name, "a number").to<double>();
}

String Settings::get_string(const String &category, const String &name)
{
	return setting_value(runtime, category, name, "a string").to<String>();
}

Variant Settings::get_value(const String &category, const String &name)
{
	auto cat_v = fetch_settings(runtime).get(str_key(category));
	if (!cat_v.is<Table>()) {
		return Variant();
	}
	return cat_v.to<Table>().get(str_key(name));
}

static std::optional<PlainValue> find_plain_value(Runtime *rt, const String &category, const String &name)
{
	if (std::this_thread::get_id() != owner_thread)
	{
		std::lock_guard<std::mutex> lock(plain_mutex);
		auto it = plain_values.find(plain_text(category) + '/' + plain_text(name));
		if (it == plain_values.end()) return std::nullopt;
		return it->second;
	}
	try
	{
		auto table = fetch_settings(rt).get(str_key(category));
		if (table.is<Table>()) return to_plain(table.to<Table>().get(str_key(name)));
	}
	catch (std::exception &) { } // no settings (a tool without them)
	return std::nullopt;
}

void Settings::read_value(const String &category, const String &name, bool &value)
{
	auto v = find_plain_value(runtime, category, name);
	if (v && std::holds_alternative<bool>(*v)) value = std::get<bool>(*v);
}

void Settings::read_value(const String &category, const String &name, double &value)
{
	auto v = find_plain_value(runtime, category, name);
	if (v && std::holds_alternative<double>(*v)) value = std::get<double>(*v);
}

void Settings::read_value(const String &category, const String &name, int &value)
{
	double number = value;
	read_value(category, name, number);
	if (std::abs(number) < 1e9) value = int(std::lround(number)); // false for NaN as well
}

void Settings::read_value(const String &category, const String &name, String &value)
{
	auto v = find_plain_value(runtime, category, name);
	if (v && std::holds_alternative<std::string>(*v)) value = String(std::get<std::string>(*v));
}

bool Settings::contains(const String &category, const String &name)
{
	auto cat = fetch_settings(runtime).get(str_key(category));
	return cat.is<Table>() && cat.to<Table>().contains(str_key(name));
}

void Settings::remove_value(const String &category, const String &name)
{
	auto settings = fetch_settings(runtime);
	auto cat = settings.get(str_key(category));
	if (!cat.is<Table>()) return;
	auto table = cat.to<Table>();
	if (!table.remove(str_key(name))) return;
	settings.set(str_key(category), Variant::make(table));
	store_settings(runtime, settings);
}

std::vector<String> Settings::names(const String &category)
{
	std::vector<String> result;
	auto cat = fetch_settings(runtime).get(str_key(category));
	if (!cat.is<Table>()) return result;
	auto keys = cat.to<Table>().keys();
	for (intptr_t i = 1; i <= keys.size(); i++)
	{
		auto key = keys.get(i);
		if (key.is<String>()) result.push_back(key.to<String>());
	}
	return result;
}

// Absolute, without symbolic links; empty if `s` is not an absolute path.
static std::filesystem::path absolute_path(const String &s)
{
	std::filesystem::path p(std::u8string(reinterpret_cast<const char8_t *>(s.data()), size_t(s.size())));
	if (!p.is_absolute()) return {};
	std::error_code ec;
	auto result = std::filesystem::weakly_canonical(p, ec);
	if (ec) result = p.lexically_normal();
	// "folder/" and "folder" are the same folder.
	return result.has_filename() ? result : result.parent_path();
}

void Settings::forget_folder(const String &folder)
{
	const auto root = absolute_path(folder);
	if (root.empty()) return;

	auto is_inside = [&root](const Variant &v) {
		if (!v.is<String>()) return false;
		auto path = absolute_path(v.to<String>());
		return !path.empty() && std::mismatch(path.begin(), path.end(), root.begin(), root.end()).second == root.end();
	};
	// Returns whether `value` was modified.
	auto clean = [&](Variant &value) {
		if (is_inside(value))
		{
			value = Variant::make(String());
			return true;
		}
		if (!value.is<List>()) return false;
		auto list = value.to<List>();
		List kept;
		for (intptr_t i = 1; i <= list.size(); i++)
			if (!is_inside(list.get(i))) kept.append(list.get(i));
		if (kept.size() == list.size()) return false;
		value = Variant::make(kept);
		return true;
	};
	auto clean_table = [](Table &table, auto &&clean_value) {
		bool modified = false;
		auto keys = table.keys();
		for (intptr_t i = 1; i <= keys.size(); i++)
		{
			auto value = table.get(keys.get(i));
			if (!clean_value(value)) continue;
			table.set(keys.get(i), std::move(value));
			modified = true;
		}
		return modified;
	};

	auto settings = fetch_settings(runtime);
	const bool modified = clean_table(settings, [&](Variant &value) {
		if (!value.is<Table>()) return clean(value);
		auto category = value.to<Table>();
		if (!clean_table(category, clean)) return false;
		value = Variant::make(category);
		return true;
	});
	if (modified) store_settings(runtime, settings);
}

void Settings::set_value(const String &category, const String &key, Variant value)
{
	auto settings = fetch_settings(runtime);
	auto cat_v = settings.get(str_key(category));
	// Self-heal: if the category table does not exist yet, create it. This can happen
	// when a settings file written by an earlier version is loaded and a new category
	// (e.g. "font") has been added since.
	Table mod = cat_v.is_null() ? Table() : cat_v.to<Table>();
	mod.set(str_key(key), std::move(value));
	settings.set(str_key(category), Variant::make(mod));
	store_settings(runtime, settings);
}

String Settings::get_std_plugin_directory()
{
#if PHON_LINUX
	String name("plugins");
#else
	String name("Plugins");
#endif

	return filesystem::join(Settings::resources_directory(), name);
}

// The old engine's dump_json wrote floats with a bare trailing decimal point
// ("2259.", "0."). The new engine's lexer treats '.' as a decimal point only
// when a digit follows (so `1.method()` is never mis-lexed), which makes such
// files syntax errors — and Settings::read would silently reset the user's
// settings to defaults. Settings files are machine-written, so repair them by
// inserting the missing '0'. String-aware: quoted values (e.g. paths like
// "take1.wav") are copied verbatim.
static String normalize_legacy_floats(const String &content)
{
	std::string out;
	out.reserve(content.size() + 16);
	const char *s = content.data();
	intptr_t n = content.size();
	bool in_string = false;

	for (intptr_t i = 0; i < n; i++)
	{
		char c = s[i];
		out.push_back(c);

		if (in_string)
		{
			if (c == '\\' && i + 1 < n)
				out.push_back(s[++i]); // copy escape pair verbatim
			else if (c == '"')
				in_string = false;
		}
		else if (c == '"')
		{
			in_string = true;
		}
		else if (c == '.' && i > 0 && isdigit((unsigned char) s[i-1])
				 && (i + 1 == n || !isdigit((unsigned char) s[i+1])))
		{
			out.push_back('0');
		}
	}

	return String(out);
}

// The settings file is data — a JSON object written by Settings::write() — but every
// version so far wrapped it in enough script to make it executable: a comment banner,
// and (before this) a leading `phon.settings =` so that running the file installed the
// table by itself. Strip that wrapper so what is left is a JSON document.
//
// This matters beyond tidiness: the file used to be *run* by the scripting engine, which
// reads its string literals as script literals. A setting whose value contained a brace —
// `last_directory` is whatever directory the user last opened a file from — was either
// silently changed ("…/corpus {2024}" came back as "…/corpus 2024", a path that does not
// exist) or turned the whole file into a syntax error, on which read() below quietly
// reinitialized every preference the user had.
static String strip_legacy_wrapper(const String &content)
{
	const char *s = content.data();
	intptr_t n = content.size();
	intptr_t i = 0;

	for (;;)
	{
		while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
			i++;
		if (i < n && s[i] == '#') // a whole comment line, banner or hand-written
		{
			while (i < n && s[i] != '\n')
				i++;
			continue;
		}
		break;
	}

	// `phon.settings =` (any spacing), written by versions up to and including 0.8.
	static const char prefix[] = "phon.settings";
	intptr_t plen = static_cast<intptr_t>(sizeof(prefix) - 1);
	if (n - i >= plen && std::memcmp(s + i, prefix, static_cast<size_t>(plen)) == 0)
	{
		intptr_t j = i + plen;
		while (j < n && (s[j] == ' ' || s[j] == '\t'))
			j++;
		if (j < n && s[j] == '=')
			i = j + 1;
	}

	return String(std::string_view(s + i, static_cast<size_t>(n - i)));
}

void Settings::read()
{
	// The defaults are a script (ours, with comments), and must always be embedded
	// because we need the resources directory to be set before we can load a script from
	// disk. The user's file, in contrast, is parsed as the JSON it is: it holds the
	// user's own strings, and running those through the compiler is what corrupted them.
	auto path = config_path();
	Variant settings; // null until we have a table to install

	if (filesystem::exists(path))
	{
		String content = strip_legacy_wrapper(normalize_legacy_floats(File::read_all(path)));
		if (!content.trim().empty())
		{
			try
			{
				settings = runtime->from_json(content);
				if (!settings.is<Table>()) {
					// A JSON document, but not the object we store. Treat it as
					// unreadable rather than installing something the rest of the
					// application would fail on much later.
					settings = Variant();
					throw error("the file does not contain a settings table");
				}
			}
			catch (std::exception &e)
			{
				// TODO: notify the user in the GUI. There is no window yet at this point
				// in startup, so the console hooks are not installed either; stderr is
				// the only sink that exists.
				auto msg = utils::format("Could not read the settings file '%': %\n"
				                         "Preferences have been reset to their defaults.\n",
				                         path, String(e.what()));
				runtime->print_error(std::string_view(msg.data(), (size_t) msg.size()));
			}
		}
	}

	if (settings.is_null())
	{
		// Fall back to (or start from) the defaults, which install phon.settings
		// themselves rather than evaluating to it.
		runtime->do_string(load_script("read_settings"));
		auto phon = runtime->get_global("phon");
		if (phon.is_null() || phon.to<Table>().get(str_key(settings_key)).is_null()) {
			throw error("Settings could not be initialized properly: check the file '%'", config_path());
		}
		update_plain_values(fetch_settings(runtime));
		return;
	}

	store_settings(runtime, settings.to<Table>());
}

void Settings::write()
{
	// The file is written atomically, so that a crash or a full disk cannot leave a truncated settings file (which would
	// reset every preference). The content is data, not a script: see strip_legacy_wrapper().
	auto json = runtime->to_json(Variant::make(fetch_settings(runtime)));
	std::string content = "# This file was generated automatically.\n"
	                      "# Do not edit it unless you know what you are doing.\n";
	content.append(json.data(), size_t(json.size()));
	write_file_atomically(config_path(), content);
}

void Settings::enable_saving()
{
	saving_enabled = true;
}

void Settings::save()
{
	if (!saving_enabled) return;
	try { write(); }
	catch (std::exception &) { }
}

String Settings::get_documentation_page(String page)
{
	page = filesystem::nativize(page);
	auto path = filesystem::join(resources_directory(), "html", page);
	if (!path.ends_with(".html")) {
		filesystem::append(path, "index.html");
	}
	path.prepend("file://");

	return path;
}

String Settings::resources_directory()
{
	return std_resource_path;
}

String Settings::program_directory()
{
	return program_dir;
}

void Settings::post_initialize()
{
	// Ensure that every settings category used by the application is
	// present. This is the migration path for users upgrading from an
	// earlier version whose settings file predates one or more categories.
	//
	// Philosophy: we check whether the top-level key exists and, if not,
	// run the corresponding reset_* function to populate platform defaults.
	// We never overwrite an existing table, so user customisations are
	// preserved across upgrades. A few categories have grown new sub-keys
	// over time; for those, we additionally probe a representative newer
	// key and reset the whole table if that key is absent.
	//
	// The self-healing Settings::set_value(category, key, value) is the
	// second line of defence: writes to a category whose table is present
	// but missing the sub-key no longer crash — they insert the sub-key
	// lazily. This migration just guarantees sensible defaults on reads.
	//
	// The settings table is CoW: re-fetch it on every probe (a reset_*
	// call replaces the stored table, so a cached copy would be stale).

	auto contains = [](const char *k) {
		return fetch_settings(Settings::runtime).contains(str_key(k));
	};

	// --- Window layout and session state ---------------------------------
	// reset_geometry writes eight scalars directly at the top level of
	// `settings`. "project_ratio" is used as the canary for the whole set.
	if (!contains("project_ratio")) {
		reset_geometry();
	}
	if (!contains("restore_views")) {
		reset_recent_views();
	}
	if (!contains("recent_projects")) {
		reset_recent_projects();
	}

	// --- Top-level scalar preferences ------------------------------------
	if (!contains("autohints")) {
		reset_autohints();
	}
	if (!contains("autoload")) {
		reset_autoload();
	}
	if (!contains("autosave")) {
		reset_autosave();
	}
	if (!contains("last_directory")) {
		reset_last_directory();
	}
	if (!contains("enable_mouse_tracking")) {
		reset_mouse_tracking();
	}
	if (!contains("check_for_updates")) {
		reset_check_for_updates();
	}
	if (!contains("check_plugin_updates")) {
		reset_check_plugin_updates();
	}

	// --- Appearance ------------------------------------------------------
	if (!contains("font")) {
		// Added after initial release: users upgrading from a version that
		// predates the font preference will not have this table. Without
		// this migration, reading "font"/"name" or "font"/"size" throws,
		// and saving preferences would crash before set_value became
		// self-healing.
		reset_mono_font();
	}
	if (!contains("appearance")) {
		// Theme preferences, added with the redesigned interface.
		reset_appearance();
	}

	// --- Signal analysis tables ------------------------------------------
	if (!contains("waveform")) {
		reset_waveform();
	}
	// The Praat tracker became the default and added several sub-keys
	// (voicing_cost, octave_cost, use_gaussian, …) that older configs
	// predate. Those older configs also carry the previous default method
	// ("reaper"), so probe a Praat-only key and reset the whole table when it
	// is absent: upgrading users then get the Praat defaults instead of a
	// stale method. Configs already on the new engine keep their choices.
	if (!contains("pitch_tracking")) {
		reset_pitch_tracking();
	}
	else {
		try {
			Settings::get_boolean("pitch_tracking", "use_gaussian");
		}
		catch (...) {
			reset_pitch_tracking();
		}
	}

	// The default spectrogram frequency range was corrected from 5500 Hz to
	// 5000 Hz. Older configs that still carry the old default are updated once
	// (guarded by a one-shot flag so a deliberate 5500 Hz choice made later is
	// not repeatedly overwritten).
	if (!contains("spectrogram")) {
		reset_spectrogram();
	}
	if (!contains("spectrogram_range_corrected")) {
		try {
			if (Settings::get_int("spectrogram", "frequency_range") == 5500)
				Settings::set_value("spectrogram", "frequency_range", Variant::make<int64_t>(5000));
		}
		catch (...) {
			reset_spectrogram();
		}
		Settings::set_value("spectrogram_range_corrected", Variant::make(true));
	}
	if (!contains("intensity")) {
		reset_intensity();
	}
	else {
		migrate_intensity();
	}

	// sound_plots gained "formants", "pitch" and "intensity" sub-keys in
	// 0.8; probe a late-added key so that pre-0.8 tables are refreshed
	// rather than silently carrying partial state.
	if (!contains("sound_plots")) {
		reset_sound_plots();
	}
	else {
		try {
			Settings::get_boolean("sound_plots", "intensity");
		}
		catch (...) {
			reset_sound_plots();
		}
	}

	// formants gained "time_step" in 0.8.
	if (!contains("formants")) {
		reset_formants();
	}
	else {
		try {
			Settings::get_number("formants", "time_step");
		}
		catch (...) {
			reset_formants();
		}
	}

	// --- Concordance, display, statistics --------------------------------
	if (!contains("concordance")) {
		reset_concordance();
	}
	if (!contains("display")) {
		reset_display();
	}
	if (!contains("statistics")) {
		reset_statistics();
	}
	// New in 0.9.6: parallel query execution.
	if (!contains("query")) {
		reset_query();
	}
	if (!contains("whisper_log")) {
		reset_whisper_log();
	}

	if (!contains("recording")) {
		reset_recording();
	}

	// concordance gained "default_context" in 0.9.
	try {
		Settings::get_string("concordance", "default_context");
	}
	catch (...) {
		Settings::set_value("concordance", "default_context", Variant::make(String("kwic")));
	}
}

void Settings::reset()
{
	reset_geometry();
	reset_recent_projects();
	reset_mono_font();
	reset_appearance();
	reset_autohints();
	reset_autoload();
	reset_autosave();
	reset_last_directory();
	reset_waveform();
	reset_sound_plots();
	reset_pitch_tracking();
	reset_formants();
	reset_spectrogram();
	reset_intensity();
	reset_mouse_tracking();
	reset_concordance();
	reset_display();
	reset_statistics();
	reset_query();
	reset_whisper_log();
	reset_check_for_updates();
	reset_check_plugin_updates();
	reset_recording();
}

void Settings::reset_waveform()
{
	Table table;
	table.set(str_key("magnitude"), Variant::make(1.0));
	table.set(str_key("scaling"), Variant::make(String("local")));

	Settings::set_value("waveform", Variant::make(table));
}

void Settings::reset_mono_font()
{
	// JetBrains Mono NL is bundled with the application (see fonts/README.md), so it exists on every platform.
	// Users who chose another font keep it: this only runs for new or reset settings.
	Table table;
	table.set(str_key("name"), Variant::make(String("JetBrains Mono NL")));
#if PHON_MACOS
	table.set(str_key("size"), Variant::make<int64_t>(13));
#elif PHON_WINDOWS
	table.set(str_key("size"), Variant::make<int64_t>(10));
#else
	table.set(str_key("size"), Variant::make<int64_t>(12));
#endif
	Settings::set_value("font", Variant::make(table));
}

void Settings::reset_appearance()
{
	Table table;
	// "system" follows the operating system's light/dark setting; "light" and "dark" force a theme.
	table.set(str_key("theme"), Variant::make(String("system")));
	// Spectrogram colour map: "auto" picks the theme's default (ice in dark, grey in light).
	table.set(str_key("spectrogram_colormap"), Variant::make(String("auto")));
	// Accent colour: "auto" (system accent on macOS, amber elsewhere), a preset name or "#rrggbb".
	table.set(str_key("accent"), Variant::make(String("auto")));
	Settings::set_value("appearance", Variant::make(table));
}

void Settings::reset_autohints()
{
	Settings::set_value("autohints", Variant::make(true));
}

void Settings::reset_whisper_log()
{
	// Whisper + ggml normally print diagnostic output to stderr (model load sizes, compute
	// buffer allocations, etc.). Silenced by default; when toggled on, routed to the
	// Phonometrica output panel — never back to stderr/stdout.
	Settings::set_value("whisper_log", Variant::make(false));
}

void Settings::reset_check_for_updates()
{
	Settings::set_value("check_for_updates", Variant::make(true));
}

void Settings::reset_check_plugin_updates()
{
	Settings::set_value("check_plugin_updates", Variant::make(true));
}

void Settings::reset_autoload()
{
	Settings::set_value("autoload", Variant::make(false));
}

void Settings::reset_autosave()
{
	Settings::set_value("autosave", Variant::make(false));
}

void Settings::reset_recent_views()
{
	auto settings = fetch_settings(runtime);
	settings.set(str_key("restore_views"), Variant::make(false));
	settings.set(str_key("recent_views"), Variant::make(List()));
	settings.set(str_key("selected_view"), Variant::make<int64_t>(-1));
	store_settings(runtime, settings);
}

void Settings::reset_geometry()
{
	auto settings = fetch_settings(runtime);
	settings.set(str_key("project_ratio"), Variant::make(0.17));
	settings.set(str_key("console_ratio"), Variant::make(0.80));
	settings.set(str_key("info_ratio"), Variant::make(0.80));
	settings.set(str_key("full_screen"), Variant::make(true));
	settings.set(str_key("hide_project"), Variant::make(false));
	settings.set(str_key("hide_console"), Variant::make(false));
	settings.set(str_key("hide_info"), Variant::make(false));
	List geo = { Variant::make(0.0), Variant::make(0.0), Variant::make(0.0), Variant::make(0.0) };
	settings.set(str_key("geometry"), Variant::make(geo));
	store_settings(runtime, settings);
}

void Settings::reset_concordance()
{
	Table table;
	table.set(str_key("context_length"), Variant::make<int64_t>(40));
	table.set(str_key("default_context"), Variant::make(String("kwic")));
	table.set(str_key("discard_empty"), Variant::make(true));
	Settings::set_value("concordance", Variant::make(table));
}

void Settings::reset_display()
{
	Table table;
	table.set(str_key("hz_decimals"), Variant::make<int64_t>(0)); // 0 = round to nearest Hz
	Settings::set_value("display", Variant::make(table));
}

void Settings::reset_statistics()
{
	Table table;
	table.set(str_key("estimation"), Variant::make(String("frequentist")));
	table.set(str_key("max_iterations"), Variant::make<int64_t>(200));
	Settings::set_value("statistics", Variant::make(table));
}

void Settings::reset_query()
{
	Table table;
	// Whether to scan annotations on several threads at once.
	table.set(str_key("parallel"), Variant::make(true));
	// Number of scanning threads; 0 means "decide from the machine" (hardware concurrency - 1,
	// leaving the submitting thread a core to keep the interface responsive on).
	table.set(str_key("threads"), Variant::make<int64_t>(0));
	// Below this many annotations a query stays on one thread: handing a handful of small files
	// to a pool costs more in coordination than it saves.
	table.set(str_key("parallel_threshold"), Variant::make<int64_t>(8));
	Settings::set_value("query", Variant::make(table));
}

void Settings::reset_mouse_tracking()
{
	Settings::set_value("enable_mouse_tracking", Variant::make(true));
}

void Settings::reset_sound_plots()
{
	Table table;
	table.set(str_key("waveform"), Variant::make(true));
	table.set(str_key("spectrogram"), Variant::make(true));
	table.set(str_key("formants"), Variant::make(true));
	table.set(str_key("pitch"), Variant::make(true));
	table.set(str_key("pitch_overlay"), Variant::make(false));
	table.set(str_key("intensity"), Variant::make(true));

	Settings::set_value("sound_plots", Variant::make(table));
}

void Settings::reset_last_directory()
{
	Settings::set_value("last_directory", Variant::make(String()));
}

void Settings::reset_pitch_tracking()
{
	Table table;
	table.set(str_key("method"), Variant::make(String("praat")));
	table.set(str_key("minimum_pitch"), Variant::make<int64_t>(70));
	table.set(str_key("maximum_pitch"), Variant::make<int64_t>(500));
	table.set(str_key("time_step"), Variant::make(0.01));
	table.set(str_key("voicing_threshold"), Variant::make(0.45));
	table.set(str_key("octave_jump_cost"), Variant::make(0.35));
	table.set(str_key("voicing_cost"), Variant::make(0.14));
	table.set(str_key("silence_threshold"), Variant::make(0.03));
	table.set(str_key("octave_cost"), Variant::make(0.01));
	table.set(str_key("use_gaussian"), Variant::make(false));

	Settings::set_value("pitch_tracking", Variant::make(table));
}

void Settings::reset_formants()
{
	Table table;
	table.set(str_key("number_of_formants"), Variant::make<int64_t>(4));
	table.set(str_key("window_size"), Variant::make(0.025));
	table.set(str_key("lpc_order"), Variant::make<int64_t>(10));
	table.set(str_key("max_frequency"), Variant::make<int64_t>(5500));
	table.set(str_key("time_step"), Variant::make(0.01));

	Settings::set_value("formants", Variant::make(table));
}

void Settings::reset_spectrogram()
{
	Table table;
	table.set(str_key("window_size"), Variant::make(0.005));
	table.set(str_key("frequency_range"), Variant::make<int64_t>(5000));
	table.set(str_key("window_type"), Variant::make(String("Gaussian")));
	table.set(str_key("dynamic_range"), Variant::make<int64_t>(70));
	table.set(str_key("preemphasis_threshold"), Variant::make<int64_t>(1000));

	Settings::set_value("spectrogram", Variant::make(table));
}

void Settings::migrate_intensity()
{
	// 0.9.12 replaced the intensity algorithm with Praat's and added "minimum_pitch". The time step became automatic
	// (0 = 0.8 / minimum pitch), which suits the new window. Settings files written by earlier versions lack
	// "minimum_pitch": add it, and move a time step left at the old default of 10 ms to automatic, since nobody
	// chose it. A time step the user did set is kept. Missing or unreadable keys get their default one by one, so that
	// a customised intensity range survives.
	auto has_number = [](const char *key) {
		try {
			auto value = Settings::get_number("intensity", key);
			return std::isfinite(value);
		}
		catch (...) {
			return false;
		}
	};

	if (!has_number("minimum_intensity")) Settings::set_value("intensity", "minimum_intensity", Variant::make<int64_t>(50));
	if (!has_number("maximum_intensity")) Settings::set_value("intensity", "maximum_intensity", Variant::make<int64_t>(100));

	bool upgrading = !has_number("minimum_pitch");
	if (upgrading || Settings::get_number("intensity", "minimum_pitch") <= 0) {
		Settings::set_value("intensity", "minimum_pitch", Variant::make(75.0));
	}

	if (!has_number("time_step") || Settings::get_number("intensity", "time_step") < 0
	    || (upgrading && std::abs(Settings::get_number("intensity", "time_step") - 0.01) < 1e-9)) {
		Settings::set_value("intensity", "time_step", Variant::make(0.0));
	}
}

void Settings::reset_intensity()
{
	Table table;
	table.set(str_key("minimum_intensity"), Variant::make<int64_t>(50));
	table.set(str_key("maximum_intensity"), Variant::make<int64_t>(100));
	table.set(str_key("minimum_pitch"), Variant::make(75.0));
	table.set(str_key("time_step"), Variant::make(0.0));   // 0 = automatic (0.8 / minimum pitch)

	Settings::set_value("intensity", Variant::make(table));
}

void Settings::reset_recording()
{
	// Tunables for the SoundRecorder. block_frames is the chunk size handed to
	// libsndfile per write; 4096 frames at 44.1 kHz mono float = 16 KB, well
	// matched to filesystem block sizes. pool_blocks * block_frames bounds the
	// in-flight buffer between the audio thread and the writer thread; the
	// default ~5 s of headroom at 48 kHz stereo absorbs typical disk stalls
	// (filesystem journal flush, antivirus scan) without dropping frames.
	Table table;
	table.set(str_key("block_frames"), Variant::make<int64_t>(4096));
	table.set(str_key("pool_blocks"), Variant::make<int64_t>(64));
	table.set(str_key("default_format"), Variant::make(String("WAV")));
	table.set(str_key("default_sample_rate"), Variant::make<int64_t>(44100));

	Settings::set_value("recording", Variant::make(table));
}

void Settings::reset_recent_projects()
{
	Settings::set_value("recent_projects", Variant::make(List()));
}

} // namespace phonometrica
