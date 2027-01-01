// Phonometrica engine — the runtime façade: a persistent session that compiles
// and runs scripts (architecture §11).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// This is the orchestration layer above the VM (`phon/engine/vm/`, the register machine
// that runs bytecode): a long-lived object that runs scripts, resolves imports and
// registers the functions and classes of the host.
//
// A `Runtime` owns one long-lived Isolate (the main thread's, §10.1) and a
// persistent module namespace, so it is the right surface for the REPL/console and
// the script editor's "run selection": module-level bindings declared in one call
// remain visible in the next (design §11). `do_string` returns the value of the
// chunk's trailing expression (REPL-style), so a bare expression yields its value.
// Compile errors surface as SyntaxError; runtime errors as RuntimeError (both carry
// a source line).

#ifndef PHON_RUNTIME_RUNTIME_HPP
#define PHON_RUNTIME_RUNTIME_HPP

#include <optional>
#include <phon/engine/core/variant.hpp>
#include <phon/engine/runtime/native_traits.hpp> // typed add_function front end (§11.3)
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/isolate.hpp> // RuntimeError (the error embedders catch)

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace phonometrica {

struct LoadedModule;
class Source;

// A module loaded by path with Runtime::load_module (e.g. a plugin's initialize.phon).
// The Runtime owns the module; the handle stays valid as long as the Runtime lives.
// A default-constructed handle is empty.
class ModuleRef final
{
public:
	ModuleRef() = default;
	explicit operator bool() const noexcept { return m_module != nullptr; }
	bool operator==(const ModuleRef &other) const noexcept { return m_module == other.m_module; }

private:
	friend class Runtime;
	explicit ModuleRef(LoadedModule *m) noexcept : m_module(m) {}
	LoadedModule *m_module = nullptr;
};

// Boot the process-global engine state: register the builtin classes, the callable
// classes, and the builtin generic library (print, len, assert). Idempotent; a
// Runtime calls it on construction.
void init_runtime();

class SyntaxError;
class Debugger;

// An error found by Runtime::check.
struct ScriptDiagnostic
{
	intptr_t line = 0;       // from 1
	intptr_t column = 0;     // in bytes, from 0
	intptr_t length = 1;     // in bytes, on the same line
	std::string category;    // "Syntax error", "Name error", "Type error"...
	std::string message;     // the reason, without the category
	std::string suggestion;  // for an unknown name: the closest known name, if there is one
	bool undeclared = false; // an assignment to a name that was never declared: `var` before it is a correction
	std::string module_file; // for an import, the file that does not compile (which may be imported by the module)
	intptr_t module_line = 0;
};

// The variables of a script that is run several times, from an editor (see Runtime::run_scoped). It must not be used
// after the Runtime is gone.
class ScriptScope final
{
public:
	ScriptScope();
	~ScriptScope();
	ScriptScope(ScriptScope &&) noexcept;
	ScriptScope &operator=(ScriptScope &&) noexcept;

private:
	friend class Runtime;
	struct Data;
	std::unique_ptr<Data> m_data;
};

// The place and the text of an error raised by a run, as Runtime::check would give them.
ScriptDiagnostic make_diagnostic(const SyntaxError &e);

class Runtime final
{
public:
	Runtime();
	~Runtime();
	Runtime(const Runtime &) = delete;
	Runtime &operator=(const Runtime &) = delete;

	// Call `fn` when this session is destroyed, before its state is released. For an object of the host that holds
	// values of the engine (strings, handles) and would otherwise outlive the session: a singleton left to its static
	// destructor is destroyed at the exit of the process, after the classes of the engine, which the release of any
	// value needs. The functions are called in the reverse order of their registration; they must not throw.
	void at_shutdown(std::function<void()> fn);

	// Compile `code` against this session's persistent module namespace and run it
	// on this session's Isolate, returning the value of its trailing expression (or
	// null). Bindings persist across calls: `do_string("var x = 5")` then
	// `do_string("x + 1")` yields 6, and a function defined in one call is callable
	// in a later one.
	Variant do_string(const String &code);

	// Run an in-memory chunk that is attributed to a source file (a saved editor
	// buffer executed without re-reading the disk): get_script_path() and error
	// backtraces report `path`, and `import` resolves relative to its directory.
	// An empty path behaves exactly like do_string(code).
	Variant do_string(const String &code, const String &path);

	// Compile a chunk against this session's namespace and return its bytecode
	// listing WITHOUT running it: the names it declares do not reach the session. Imports referenced by the chunk are resolved
	// (and compiled) through the session's module loader; their top-levels run
	// on the next do_string/do_file, not here. The result is a std::string on
	// purpose (a textual debug listing, cf. disassemble_source below).
	std::string disassemble(const String &code);

	// Compile a script WITHOUT running it and return all its errors, in the order of the text: the errors of syntax, and
	// the unknown names and types and the other errors that prevent it from running. For an editor, which calls this
	// function while the script is being written. It leaves no trace: the names that the script declares do not reach
	// the session, and the modules that it imports are read for their names only, apart from those of the session (which
	// keep their state). A line with an error of syntax has no other error, and if blocks are not closed properly, only
	// the errors of syntax are returned. The `debug` statements are checked too, although a run ignores them.
	// The names are resolved as in a run: with `context` (which may be empty), as run_scoped and run_file_text do; without
	// it, as do_string(code, path) does, in the namespace of the session. `variables` are names that the host defines before
	// it runs the script. Never throws.
	// `statement_lines` receives the lines where a statement starts, i.e. those where a breakpoint has an effect. If the
	// script has errors, some may be missing.
	std::vector<ScriptDiagnostic> check(const String &code, const String &path = String(),
	                                    const std::vector<ModuleRef> *context = nullptr,
	                                    const std::vector<String> &variables = {}, std::set<int> *statement_lines = nullptr);

	// True while a script runs (seen from the yield hook, or from a native function).
	bool is_running() const noexcept;

	// Run a script file. Unlike do_string, the chunk knows its source file: `import`
	// resolves in the script's own directory (before any add_import_path directory
	// and $PHON_MODULE_PATH), and get_script_path() reports the file, so scripts can
	// locate sibling data. Throws std::runtime_error if the file cannot be read.
	Variant do_file(const String &path);

	// Load a file as a module of its own and run its top level (design §11). Unlike
	// do_file, its top-level bindings live in the module's own namespace, not in the
	// session's (console) namespace, and the REPL leniencies never apply. Every call
	// makes a new instance, even for a path loaded before: the file is read and compiled
	// again and its state starts afresh. Modules it imports go through the usual
	// loader and cache; `search_dirs` are searched for them after the file's own folder (a
	// plugin's Scripts/ folder, for its initialize.phon). Throws SyntaxError or RuntimeError
	// like do_file.
	ModuleRef load_module(const String &path, const std::vector<String> &search_dirs = {});

	// Run a script file as a fresh module of its own: its top-level variables live in
	// a new namespace for this run only (they do not reach the console, and a second
	// run starts afresh), and the REPL leniencies never apply. Each module in
	// `context` is imported implicitly, as if the file began with `import M for *`:
	// its public names are visible bare and assignments to them write through to the
	// module, so state persists across runs there. The file's own declarations shadow
	// them. Returns the value of a trailing expression, like do_file.
	// `variables` are predefined in the file's namespace, as if it began with `var name = value` for each of them
	// (a script attached to a query gets its concordance this way).
	using Variables = std::vector<std::pair<String, Variant>>;
	Variant run_file(const String &path, const std::vector<ModuleRef> &context = {}, const Variables &variables = {});

	// Same as run_file, for `code`, the text of the file `path` as it is in an editor (the file is not read).
	Variant run_file_text(const String &code, const String &path, const std::vector<ModuleRef> &context = {},
	                      const Variables &variables = {});

	// Run a script as run_file_text does (`path` is empty for a script that has no file), but keep its variables in
	// `scope`, where they can be read and used by run_part. If the scope comes from an earlier run of the script, that
	// run is forgotten first: its variables are released, and the functions that it defined are retracted (a function
	// gets back the code that it had replaced, or no longer exists). The variables that have the same names keep the same
	// place, so that a function of the earlier run that is still held somewhere, such as a handler connected to a signal,
	// sees those of the new run. Nothing changes if the script does not compile.
	Variant run_scoped(ScriptScope &scope, const String &code, const String &path, const std::vector<ModuleRef> &context = {},
	                   const Variables &variables = {});

	// Run a part of a script with the variables of `scope`, to which it adds those that it declares.
	Variant run_part(ScriptScope &scope, const String &code, const String &path, const std::vector<ModuleRef> &context = {});

	// Release the variables of a script that will not be run again, apart from those that its functions use: these
	// functions can still be called.
	void release_scope(ScriptScope &scope);

	// The variables of a script, or those of the session (the console), with their values, in the order of their
	// declarations. The functions and the classes are left out.
	std::vector<std::pair<String, Variant>> scope_variables(const ScriptScope &scope) const;
	std::vector<std::pair<String, Variant>> session_variables() const;

	// Remove a variable of the session and release its value: its name can no longer be used, and a function of the
	// session that uses it gets an error, unless a variable of the same name is declared again. Returns false if there
	// is no such variable, or if some code is running.
	bool remove_session_variable(const String &name);

	// Those of the module in the file `path`, if it has been imported or loaded (see load_module).
	std::vector<std::pair<String, Variant>> module_variables(const String &path) const;

	// Run the next scripts under the control of `debugger` (see vm/debugger.hpp), or normally if it is null. It must not
	// change while a script runs.
	void set_debugger(Debugger *debugger) noexcept;

	// Forget what the files inside `dir` (a plugin's folder) contributed to the session,
	// so that their code can be loaded again from scratch (Reload all plugins):
	// - the generic methods their code defined (named functions, class methods) are
	//   retracted: a method gets back the code it replaced, or is removed if it was new;
	// - the modules imported from there are dropped from the import cache, so the next
	//   `import` reads and compiles the file again.
	// Values that scripts still hold are untouched: closures stored in variables keep
	// working. The `global var`s these files declared are dropped (their names no longer
	// resolve). Their classes are retired: no code can name them any more, and an object
	// created from one gets an error that says so when it is used. Modules loaded with
	// load_module are never cached, so a new load_module gets a fresh one.
	void unload_directory(const String &dir);

	// Call `hook` when a file redefines a public function (same name and parameter types) that another file defined in
	// this session: the last definition replaces the other one for every script. `function` is the name with the types,
	// e.g. "scale(Array, Number)"; the paths are canonical. The hook runs in the middle of a script: it must not run
	// scripts on this session nor throw. Redefinitions of builtins, and those of the console, are not reported. A null
	// hook removes it.
	void set_redefinition_hook(std::function<void(const String &function, const std::string &old_file,
	                                              const std::string &new_file)> hook);

	// Read a file that holds a single literal value (a table, list, string, number,
	// boolean or null, nested freely), such as a plugin manifest, WITHOUT running
	// it: the file is parsed and the value is built from the syntax tree. Comments
	// are allowed, a leading minus sign on a number too. Anything else (variables,
	// calls, operators, interpolated strings, statements) throws a SyntaxError that
	// names the line. Throws std::runtime_error if the file cannot be read.
	Variant read_literal_file(const String &path);

	// Same as read_literal_file, for text in memory.
	Variant read_literal(const String &code);

	// Toggle the interactive (REPL) leniencies for subsequent do_string calls
	// (design §11): bare assignment to an unresolved name auto-declares a session
	// binding. Off by default; never applies to do_file.
	void set_interactive(bool on) noexcept;

	// Debug mode, off by default: the `debug` statements are only compiled, and executed, in this mode. The host turns it
	// on for the time of a run with a debugger. It applies to the chunks compiled after the call, and to the modules that
	// they import: a module that has `debug` statements is compiled again, as a new instance, when the mode has changed.
	void set_debug(bool on) noexcept;
	bool debug() const noexcept;

	// Inject a value into this session's isolate-global namespace (design §11): the
	// embedder's channel for app state (`phon`, the current selection, …). The name
	// resolves from every chunk and module compiled after the call, like a
	// script-side `global var`. Re-injecting an existing name rebinds it.
	void add_global(const char *name, const Variant &value);

	// Expose a C++ callable to scripts as a method on the generic `name` (the typed
	// registration front end, architecture §11.3). The callable's parameter types map to a
	// dispatch signature and its return type is boxed automatically:
	//
	//     rt.add_function("duration", [](Handle<Interval> i) -> double {
	//         return i->xmax - i->xmin;
	//     });
	//
	// Each call with an existing name adds an overload (same mechanism as script method
	// definition). An optional leading `Isolate &` parameter is passed through and is not
	// part of the signature. See native_traits.hpp for the supported parameter/return
	// types. Registration is process-global; a Runtime is required only to guarantee the
	// engine is initialized.
	template<class F>
	void add_function(const char *name, F &&f)
	{
		register_function(name, std::forward<F>(f));
	}

	// Register a C++ type `T` as a phon class named `name` deriving from `base` (design
	// §11.2), e.g. `rt.add_class<Sound>("Sound", rt.get_class("Object"))`. Records
	// sizeof(T), wires ~T() (and, for a Value class, a CoW clone), and binds
	// `T::phon_class` so Handle<T> arguments/returns and `is`/annotation dispatch work.
	// Instances are created from C++ via Handle<T>::make; the class is not
	// script-constructible. Registration is process-global.
	template<class T>
	Class *add_class(const char *name, Class *base, ClassKind kind = ClassKind::Reference)
	{
		return phonometrica::add_class<T>(name, base, kind);
	}

	// Expose a read-only field on a class registered with add_class<T>: scripts read
	// `obj.name`, routed to the getter (writes raise read-only). See register_field in
	// native_traits.hpp for the supported getter shapes.
	//
	//     rt.add_field<Model>("loglik", [](const Model &m) { return m.loglik; });
	template<class T, class F>
	void add_field(const char *name, F &&f)
	{
		register_field<T>(name, std::forward<F>(f));
	}

	// Let scripts use brackets on a class registered with add_class<T>: one index or slice for each name in `axes`.
	// See register_index in native_traits.hpp for the callables.
	template<class T, class Size, class Get, class Set>
	void add_index(std::vector<std::string> axes, std::string usage, Size size, Get get, Set set)
	{
		register_index<T>(std::move(axes), std::move(usage), std::move(size), std::move(get), std::move(set));
	}

	// Look up a registered class by name (e.g. "Object" for a base). Null if none.
	Class *get_class(const char *name) const noexcept { return find_class(name); }

	// Add a directory to this session's module search path (design §11). `import M`
	// looks for `M.phon` or `M/initialize.phon` in the importing file's directory, then
	// in each directory added here, then in $PHON_MODULE_PATH, then in the directories
	// added with `last` (each of them once).
	void add_import_path(const String &dir, bool last = false);
	void remove_import_path(const String &dir);

	// Names for completion: the globals of the session (see add_global), the variables and functions declared in the
	// console with the types of their values (a class has its own name as type), and the modules that a file of the folder `dir` can import (none of them is
	// read).
	std::vector<String> global_names() const;
	std::vector<std::pair<String, String>> session_names() const;
	std::vector<String> find_modules(const String &dir) const;

	// The public functions declared in files, with their file: one entry per version. Those of a module are only known
	// once it has been imported.
	std::vector<std::pair<String, String>> file_functions() const;

	// The file of a module.
	static String module_path(const ModuleRef &module);

	// The file of the module that `import name` gives in a file of the folder `dir`, or an empty string.
	String find_module(const String &name, const String &dir) const;

	// Cooperatively interrupt the script currently running on this session (the GUI's
	// "stop script" button, architecture §9.4). Safe to call from another thread while
	// do_string runs: the interpreter notices at its next safepoint and the in-flight
	// do_string throws a RuntimeError carrying an "[Interrupt]" message. A no-op if no
	// run is in progress by the time the next run clears it.
	void request_interrupt() noexcept;

	// The script that last ran on this session ended with exit([code]): the code it gave (0 by default). The run then
	// threw a RuntimeError whose message starts with "[Exit]", which is not an error to report. Empty otherwise.
	std::optional<int> exit_requested() const noexcept;

	// Call `hook` every `interval_ms` milliseconds or so while a script runs on this
	// session (at loop back-edges), so the GUI can process its events during a long run
	// and offer a stop button. A null hook removes it. The hook must not run scripts on
	// this session nor throw. Native functions do not yield: a long native call keeps
	// the host waiting until it returns.
	void set_yield_hook(std::function<void()> hook, int interval_ms = 50);

	// --- calling script functions from C++ (architecture §11) --------------

	// Call a script-callable value `fn` with `nargs` positional arguments and return
	// its result (null for a void/no-return callable). `fn` is a function value —
	// typically from get_function(name) or get_global(name), or any Variant holding a
	// closure/native. Works whether or not a script is currently running on this
	// session (it re-enters an in-progress run, or drives a fresh call when idle).
	// Throws RuntimeError on an uncaught script error, and on a non-callable `fn`.
	//
	// Limitation: keyword options and `ref` promotion do
	// NOT flow through an indirect call — pass only positional arguments, and the
	// callee must not declare keyword/ref parameters. This suffices for the app's
	// signal dispatch (Project::emit_signal calls `emit(event, payload)`).
	Variant call(const Variant &fn, const Variant *args, int nargs);
	Variant call(const Variant &fn) { return call(fn, nullptr, 0); }

	// The first-class value of a named generic function (design §6: named functions are
	// values), for feeding to call(). Returns a null Variant if no such function is
	// defined. This is how C++ reaches a script-defined top-level function such as the
	// signal system's `emit`.
	Variant get_function(const char *name) const;

	// Read a value from this session's isolate-global namespace — the inverse of
	// add_global, also resolving script-side `global var` bindings. Returns a null
	// Variant if the name is not a global.
	Variant get_global(const char *name) const;

	// Parse a JSON document into a value (the `from_json` builtin, reachable from C++).
	// This is how an embedder reads back data it stored as JSON. Prefer it to running
	// the file with do_string: a data file is not a script, and treating it as one both
	// executes whatever it contains and reads its string literals as *script* literals —
	// where `{` opens an interpolation and JSON's `\uXXXX` is not an escape at all.
	// Throws RuntimeError (a std::exception) if the text is not a JSON document.
	Variant from_json(const String &text);

	// The inverse: the compact JSON text of a value (the `to_json` builtin, reachable from C++, also while a script is
	// running). Throws RuntimeError if the value contains something that JSON cannot represent.
	String to_json(const Variant &value);

	// --- output redirection -----------------------------------------
	//
	// Install sinks for script/host output, which the GUI console replaces. A null hook restores the
	// default (stdout/stderr; clear is a no-op). The `print` builtin and the emitters
	// below all route through these.
	void set_output_hook(std::function<void(std::string_view)> hook);
	void set_error_output_hook(std::function<void(std::string_view)> hook);
	void set_clear_output_hook(std::function<void()> hook);

	// Threads started by scripts (`spawn`) never call the output hooks: their output and
	// their errors are written by the thread of this session, at the next safepoint or at the
	// end of the run. If a thread outlives the script, `hook` tells the host that there is
	// something to write. It is called on another thread, and must only arrange for the
	// host to call service_threads() on the thread of this session (a queued event).
	void set_thread_hook(std::function<void()> hook);
	void service_threads();

	// Read back the currently installed hooks (null when the default sink is active),
	// so an embedder can swap sinks temporarily and restore them (the GUI's script
	// view redirects print/clear to its output panel for the duration of a run).
	std::function<void(std::string_view)> output_hook() const;
	std::function<void(std::string_view)> error_output_hook() const;
	std::function<void()> clear_output_hook() const;

	// Emit host-side output through the same sinks the `print` builtin uses (the
	// statistics printers, diagnostics, …). `print` writes the text verbatim (add your
	// own newline); `print_error` routes to the error sink; `clear_output` empties the
	// console.
	void print(std::string_view text);
	void print_error(std::string_view text);
	// printf-style formatting routed through the output sink (used by the
	// printers of the statistics summaries).
	void printf(const char *fmt, ...);
	void clear_output();

	// Force a cycle-collection pass now (architecture §8.2). Normally the
	// collector runs itself at safepoints; this is the explicit hook for the
	// `collect_garbage()` builtin and for tests that assert reclamation.
	void collect_garbage();

	// Number of live cycle-collection candidates buffered on this session (tests).
	intptr_t gc_candidate_count() const;

private:
	Variant read_literal_source(Source source);

	// Run `source` as the file `path`, in a new namespace, with the modules of `context` (see run_file).
	Variant run_source(Source source, const std::string &path, const std::vector<ModuleRef> &context,
	                   const Variables &variables);

	// Run a script (`fresh`) or a part of it in `scope`.
	Variant run_in_scope(ScriptScope &scope, Source source, const std::string &path, const std::vector<ModuleRef> &context,
	                     const Variables &variables, bool fresh);

	struct State;
	std::unique_ptr<State> m_state;
	std::vector<std::function<void()>> m_shutdown;   // see at_shutdown()
};

// One-shot convenience: run `src` in a fresh, throwaway session and return the
// trailing expression's value. Use a Runtime instance when state must persist
// across calls (REPL, editor).
Variant do_string(const String &src);

// Compile `src` and return its disassembly. The result is a std::string on
// purpose: it is a textual debug listing built for tooling and diffed against
// golden files (like the AST dumper), not engine value data.
std::string disassemble_source(const String &src);

} // namespace phonometrica

#endif // PHON_RUNTIME_RUNTIME_HPP
