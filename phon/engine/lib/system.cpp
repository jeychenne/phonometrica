// Phonometrica engine — system / filesystem standard library (architecture §12).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Path and directory functions. Every
// operation goes through base/file_system.* — the Unicode-correct path
// layer — so a script manipulates UTF-8 paths that resolve to the right file on Linux,
// macOS, and Windows alike. OS failures surface as FileSystemError and are re-raised
// here as a script `[System error]`.

#include <chrono>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
#include <phon/engine/lib/lib.hpp>
#include <phon/engine/base/file_system.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/isolate.hpp>

namespace phonometrica {

namespace fs = filesystem;

namespace {

// The arguments of the script given on the command line (set_script_arguments).
std::vector<String> &script_arguments()
{
	static std::vector<String> args;
	return args;
}

// Run a filesystem op, converting a FileSystemError into a script [System error].
template<class F>
auto guarded(Isolate &iso, F &&f) -> decltype(f())
{
	try
	{
		return f();
	}
	catch (const FileSystemError &e)
	{
		iso.raise(String("[System error] ") + e.what(), 0);
	}
}

// The value of the only option of a function whose options table holds one boolean key (written as a named argument:
// `list_directory(dir, include_hidden = true)`).
bool bool_option(Isolate &iso, const Table &options, const char *fn, const char *name)
{
	bool value = false;
	List keys = options.keys();
	for (intptr_t n = 1; n <= keys.size(); n++)
	{
		Variant k = keys.get(n);
		Variant v = options.get(k);
		if (!k.is<String>() || k.to<String>() != name)
			iso.raise(String("[Value error] ") + fn + " options: the only key is \"" + name + "\"", 0);
		if (!v.is_bool())
			iso.raise(String("[Type error] ") + fn + ": \"" + name + "\" must be true or false", 0);
		value = v.to<bool>();
	}
	return value;
}

// The current local date and time, in a format made of numbers only: the names of days and months depend on the
// language of the system, and strftime ends the program on Windows if a code is unknown.
String format_date(Isolate &iso, const String &format)
{
	const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
	std::tm t{};
#if PHON_WINDOWS
	localtime_s(&t, &now);
#else
	localtime_r(&now, &t);
#endif
	std::string out;
	auto add = [&out](int value, int width) {
		char buf[16];
		std::snprintf(buf, sizeof buf, "%0*d", width, value);
		out += buf;
	};
	const std::string f(format.data(), static_cast<size_t>(format.size()));
	for (size_t i = 0; i < f.size(); i++)
	{
		if (f[i] != '%')
		{
			out += f[i];
			continue;
		}
		const char code = ++i < f.size() ? f[i] : '\0';
		switch (code)
		{
		case 'Y': add(t.tm_year + 1900, 4); break;
		case 'm': add(t.tm_mon + 1, 2); break;
		case 'd': add(t.tm_mday, 2); break;
		case 'H': add(t.tm_hour, 2); break;
		case 'M': add(t.tm_min, 2); break;
		case 'S': add(t.tm_sec, 2); break;
		case '%': out += '%'; break;
		default:
			iso.raise(String("[Value error] get_date: the codes of the format are %Y, %m, %d, %H, %M, %S and %%"), 0);
		}
	}
	return String(out);
}

} // namespace

void set_script_arguments(std::vector<String> args)
{
	script_arguments() = std::move(args);
}

void register_system_lib()
{
	// The arguments that follow the path of the script on the command line (`phonometrica -r script.phon a b`), as
	// strings; an empty list in the application, where scripts are not started with arguments.
	register_function("get_arguments", [] {
		List out;
		for (auto &a : script_arguments()) out.append(Variant(a.to_value()));
		return out;
	});

	// get_clock(): seconds since a fixed moment, for the measurement of durations: it does not jump if the time of the
	// system is changed.
	const auto origin = std::chrono::steady_clock::now();
	register_function("get_clock", [origin] {
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - origin).count();
	});
	// get_date([format]): the current local date, as 2027-01-31, or in another format.
	register_function("get_date", [](Isolate &iso) { return format_date(iso, "%Y-%m-%d"); });
	register_function("get_date", [](Isolate &iso, const String &format) { return format_date(iso, format); });

	// exit([code]): end the script here. On the command line, `code` (0 by default) is the exit code of the process;
	// in the application the script stops, and the application keeps running. See Isolate::exit_script.
	register_function("exit", [](Isolate &iso) { iso.exit_script(0); });
	register_function("exit", [](Isolate &iso, intptr_t code) {
		if (code < 0 || code > 255)
			iso.raise(String("[Value error] exit: the code must be between 0 and 255"), 0);
		iso.exit_script(static_cast<int>(code));
	});

	// The file whose code is currently running (maintained by the Runtime around
	// each do_file chunk / imported module top-level), so scripts can locate data
	// relative to themselves. A path-less context (do_string, the REPL) raises.
	register_function("get_script_path", [](Isolate &iso) {
		if (iso.script_paths.empty() || iso.script_paths.back().empty())
			iso.raise(String("[Runtime error] no script file is associated with this code"), 0);
		return String(iso.script_paths.back());
	});

	// --- pure path manipulation (no OS access, cannot fail) ---
	register_function("get_path_separator", [] { return fs::separator(); });
	register_function("get_base_name", [](const String &p) { return fs::base_name(p.view()); });
	register_function("get_directory", [](const String &p) { return fs::directory_name(p); });
	register_function("join_path",
	                  [](const String &a, const String &b) { return fs::join(a.view(), b.view()); });
	register_function("strip_extension", [](const String &p) { return fs::strip_ext(p); });
	register_function("get_extension", [](const String &p) { return fs::ext(p); });
	register_function("get_extension", [](Isolate &iso, const String &p, const Table &options) {
		return fs::ext(p, bool_option(iso, options, "get_extension", "lower"));
	});
	register_function("nativize", [](const String &p) { return fs::nativize(p); });
	register_function("genericize", [](const String &p) { return fs::genericize(p); });
	register_function("split_extension", [](const String &p) {
		auto pair = fs::split_ext(p);
		List out;
		out.append(Variant(pair.first.to_value()));
		out.append(Variant(pair.second.to_value()));
		return out;
	});
	register_function("get_os_name", [] {
#if PHON_WINDOWS
		return String("windows");
#elif defined(__APPLE__)
		return String("macos");
#else
		return String("linux");
#endif
	});

	// --- directory/location queries (may hit the OS) ---
	register_function("get_current_directory",
	                  [](Isolate &iso) { return guarded(iso, [] { return fs::current_directory(); }); });
	register_function("get_user_directory", [] { return fs::user_directory(); });
	register_function("get_temp_directory", [] { return fs::temp_directory(); });
	register_function("get_temp_name", [] { return fs::temp_filename(); });
	register_function("get_full_path", [](Isolate &iso, const String &p) {
		return guarded(iso, [&] { return fs::full_path(p); });
	});
	register_function("exists", [](const String &p) { return fs::exists(p); });
	register_function("is_directory", [](const String &p) { return fs::is_directory(p); });
	register_function("is_document", [](const String &p) { return fs::is_file(p); });
	auto entry_list = [](Array<String> names) {
		List out;
		for (auto &n : names)
			out.append(Variant(n.to_value()));
		return out;
	};
	register_function("list_directory", [entry_list](Isolate &iso, const String &p) {
		return guarded(iso, [&] { return entry_list(fs::list_directory(p, false)); });
	});
	register_function("list_directory", [entry_list](Isolate &iso, const String &p, const Table &options) {
		bool hidden = bool_option(iso, options, "list_directory", "include_hidden");
		return guarded(iso, [&] { return entry_list(fs::list_directory(p, hidden)); });
	});

	// --- mutating operations ---
	register_function("set_current_directory", [](Isolate &iso, const String &p) {
		guarded(iso, [&] {
			fs::set_current_directory(p);
			return 0;
		});
	});
	register_function("create_directory", [](Isolate &iso, const String &p) {
		guarded(iso, [&] { return fs::create_directory(p); });
	});
	register_function("remove_directory", [](Isolate &iso, const String &p) {
		guarded(iso, [&] { return fs::remove_directory(p, false); });
	});
	register_function("remove_directory", [](Isolate &iso, const String &p, const Table &options) {
		bool recursive = bool_option(iso, options, "remove_directory", "recursive");
		guarded(iso, [&] { return fs::remove_directory(p, recursive); });
	});
	register_function("remove_file", [](Isolate &iso, const String &p) {
		guarded(iso, [&] { return fs::remove_file(p); });
	});
	register_function("remove_path", [](Isolate &iso, const String &p) {
		guarded(iso, [&] { return fs::remove(p, false); });
	});
	register_function("remove_path", [](Isolate &iso, const String &p, const Table &options) {
		bool recursive = bool_option(iso, options, "remove_path", "recursive");
		guarded(iso, [&] { return fs::remove(p, recursive); });
	});
	register_function("rename", [](Isolate &iso, const String &from, const String &to) {
		guarded(iso, [&] {
			fs::rename(from, to);
			return 0;
		});
	});
}

} // namespace phonometrica
