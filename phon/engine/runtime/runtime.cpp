// Phonometrica engine — script execution façade + builtin library.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/runtime/runtime.hpp>

#include <phon/engine/compile/disassembler.hpp>
#include <phon/engine/concurrency/channel.hpp>
#include <phon/engine/concurrency/parallel.hpp>
#include <phon/engine/concurrency/spawn.hpp>
#include <phon/engine/compile/lower.hpp>
#include <phon/engine/compile/parser.hpp>
#include <phon/engine/compile/source.hpp>
#include <phon/engine/core/handle.hpp>
#include <phon/engine/core/small_vector.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/lib/lib.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/instance.hpp>
#include <phon/engine/runtime/bootstrap.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/set.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/debugger.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/engine/vm/interpreter.hpp>

#include <phon/engine/compile/diagnostic.hpp>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace phonometrica {

namespace {

// --- builtin natives ----------------------------------------------------------

Value builtin_print(Isolate &iso, NativeCell *, Value *args, int argc)
{
	String out;
	for (int i = 0; i < argc; ++i)
	{
		if (i > 0)
			out.append(" ");
		out.append(stringify(iso, args[i]));
	}
	out.append("\n");
	iso.write_output(std::string_view(out.data(), static_cast<size_t>(out.size())));
	return Value::make_null();
}

Value builtin_to_string(Isolate &iso, NativeCell *, Value *args, int argc)
{
	// The builtin `to_string` methods (one per arity-1 call) stringify any value the
	// way `&`/print do; a user `method to_string()` overrides for its own class.
	(void) argc;
	// A native returns a value carrying +1. `stringify` yields a temporary String, so
	// retain its cell before the temporary drops (otherwise a *freshly built* string —
	// from a NumArray/List/Table — would be freed out from under the returned value).
	String s = stringify(iso, args[0]);
	Value v = s.to_value();
	retain(v.as_cell());
	return v;
}

Value builtin_assert(Isolate &iso, NativeCell *, Value *args, int argc)
{
	Value cond = args[0];
	if (cond.is_null() || cond.is_false())
	{
		String msg("[Assertion failed]");
		if (argc >= 2)
		{
			msg = String("[Assertion failed] ");
			msg.append(stringify(args[1]));
		}
		iso.raise(msg, 0);
	}
	return Value::make_null();
}

Value builtin_len(Isolate &iso, NativeCell *, Value *args, int argc)
{
	(void) argc;
	Value v = args[0];
	if (v.is_cell())
	{
		switch (class_of(v))
		{
		case CID_LIST: return Value::make_int(List::from_value(v).size());
		case CID_STRING: return Value::make_int(String::from_value(v).length());
		case CID_TABLE: return Value::make_int(Table::from_value(v).size());
		case CID_SET: return Value::make_int(Set::from_value(v).size());
		case CID_ARRAY: return Value::make_int(NumArray::from_value(v).size());
		default: break;
		}
	}
	iso.raise(String(v.is_null() ? "[Type error] 'len' expects a List, String, Table, or Set, not null"
	                             : "[Type error] 'len' expects a List, String, Table, or Set"),
	          0);
}

Value builtin_cast(Isolate &iso, NativeCell *, Value *args, int argc)
{
	// `cast x as T` -> cast(x, T) (design §7). The default is a checked,
	// identity-preserving downcast; type-specific conversions are library overloads.
	(void) argc;
	Value x = args[0];
	Class *target = class_denoted_by(args[1]);
	if (!target)
		iso.raise(String("[Type error] 'cast' target is not a class"), 0);
	if (value_is_a(x, target))
	{
		if (x.is_cell())
			retain(x.as_cell());
		return x;
	}
	iso.raise(String("[Type error] cannot cast a ") + String(class_of_desc(x)->name).view() +
	              " to " + String(target->name).view(),
	          0);
}

Value error_init(Isolate &, NativeCell *, Value *args, int argc)
{
	// init(this as Error, message): set the message field (slot 0) and return `this`.
	(void) argc;
	Cell *self = args[0].as_cell();
	Value msg = args[1];
	if (msg.is_cell())
		retain(msg.as_cell());
	Value *f = instance_fields(self);
	if (f[0].is_cell())
		release(f[0].as_cell());
	f[0] = msg;
	retain(self); // native returns a value carrying +1
	return args[0];
}

Value builtin_freeze(Isolate &iso, NativeCell *, Value *args, int argc)
{
	(void) iso;
	(void) argc;
	// freeze(x): make x an immutable, cross-thread-shareable value (§8.3). Strings and
	// NumArray buffers flip to the frozen/shared regime (zero-copy on send); other values
	// are copied on send anyway, so freezing them is a harmless no-op. Returns x.
	Value v = args[0];
	if (v.is_cell())
	{
		switch (class_of(v))
		{
		case CID_STRING: String::from_value(v).make_frozen(); break;
		case CID_ARRAY: NumArray::from_value(v).make_frozen(); break;
		default: break;
		}
		retain(v.as_cell()); // native returns a value carrying +1
	}
	return v;
}

Value builtin_collect_garbage(Isolate &iso, NativeCell *, Value *args, int argc)
{
	(void) args;
	(void) argc;
	// Force a cycle-collection pass (architecture §8.2). Live values are held in counted
	// registers, so a mid-run collection only reclaims genuine garbage.
	if (CycleCollector *cc = current_collector())
		cc->collect();
	(void) iso;
	return Value::make_null();
}

// Keep native cells alive for the process lifetime (they back builtin generics).
// A function-local static releases them at process exit (matching the class/atom
// registries), so leak checkers stay clean.
struct NativeKeepalive
{
	Vector<NativeCell *> cells;
	~NativeKeepalive()
	{
		for (intptr_t i = 0; i < cells.size(); ++i)
			release(reinterpret_cast<Cell *>(cells[i]));
	}
};

NativeKeepalive &native_keepalive()
{
	static NativeKeepalive k;
	return k;
}

void register_native(const char *name, NativeFn fn, int min_arity, int max_arity, Class *result = nullptr)
{
	Symbol s = intern(name);
	GenericFunction *g = get_or_create_generic(s);
	NativeCell *nf = make_native(fn, s, min_arity, max_arity);
	native_keepalive().cells.push_back(nf); // retains via the +1 from make_native

	Class *obj = get_class(CID_OBJECT);
	int lo = min_arity;
	int hi = max_arity < 0 ? min_arity : max_arity;
	// One method per supported arity (variadic dispatch is folded into the fixed
	// arities the native accepts).
	for (int arity = lo; arity <= hi; ++arity)
	{
		SmallVector<Class *, 4> sig;
		for (int k = 0; k < arity; ++k)
			sig.push_back(obj);
		add_method(g, sig, 0, false, nf, result);
	}
}

} // namespace

// The typed registration front end's installation core (native_traits.hpp): install a
// generated thunk as one method on the generic `name`, dispatched on `sig` (the C++
// parameter classes). Unlike register_native (Object-typed, arity-ranged), this adds a
// single precisely-typed overload — C++ registration and script method definition go
// through the same add_method path.
void register_typed_native(const char *name, NativeFn fn, Cell *env,
                           const SmallVector<Class *, 4> &sig, int arity, uint64_t ref_mask, Class *result)
{
	Symbol s = intern(name);
	GenericFunction *g = get_or_create_generic(s);
	NativeCell *nf = make_native(fn, s, arity, arity, env); // adopts env's +1
	native_keepalive().cells.push_back(nf);                 // retains via make_native's +1
	AddMethod res = add_method(g, sig, ref_mask, false, nf, result);
	if (res == AddMethod::RefMaskConflict)
		throw std::runtime_error(std::string("[Registration error] function '") + name +
		                         "' has `ref` parameters that disagree with an existing overload");
	if (res != AddMethod::Ok)
		throw std::runtime_error(std::string("[Registration error] function '") + name +
		                         "' is ambiguous against an existing overload");
}

// Install a read-only field on a registered foreign class (add_field<T>): the getter
// thunk becomes a keepalive-owned NativeCell that GETFIELD invokes with the object as
// its single argument. Duplicate names are an embedding bug, surfaced eagerly.
void register_foreign_field(Class *cls, const char *name, NativeFn fn, Cell *env, Class *result)
{
	PHON_ASSERT_MSG(cls != nullptr, "register_foreign_field: null class");
	Symbol s = intern(name);
	if (find_foreign_field(cls, s))
	{
		// The env cell's +1 has not been adopted yet (make_native below) — release it
		// so the error path doesn't leak the captured callable.
		if (env)
			release(env);
		throw std::runtime_error(std::string("[Registration error] class '") + cls->name +
		                         "' already has a field '" + name + "'");
	}
	NativeCell *nf = make_native(fn, s, 1, 1, env); // adopts env's +1
	native_keepalive().cells.push_back(nf);         // retains via make_native's +1
	add_foreign_field(cls, s, reinterpret_cast<Cell *>(nf), result);
}

void raise_current_exception(Isolate &iso)
{
	try
	{
		throw;
	}
	catch (RuntimeError &)
	{
		throw;
	}
	catch (std::exception &e)
	{
		iso.raise(String(e.what()), 0);
	}
	PHON_UNREACHABLE_MSG("raise() returned");
}

// Register a C++ type as a phon class (native_traits.hpp add_class<T>). Marked
// CLASS_BUILTIN so the compiler's name resolver finds it (usable in `is`/annotations and
// dispatch), which also makes it non-script-constructible — instances come from C++.
Class *register_foreign_class(const char *name, Class *base, bool is_reference,
                              intptr_t instance_size, FinalizeHook finalize, CloneHook clone,
                              TraceHook trace, GcFreeHook gc_free, bool acyclic)
{
	uint16_t flags = CLASS_BUILTIN | CLASS_FOREIGN | (is_reference ? CLASS_REF : CLASS_VALUE);
	if (acyclic)
		flags |= CLASS_ACYCLIC; // no traceable cells: born GREEN, never a cycle candidate
	Class *c = add_class(name, base, flags, instance_size);
	c->finalize = finalize; // ordinary refcount-0 free path (runs ~T)
	c->clone = clone;
	c->trace = trace;     // lets the collector see cells held inside the boxed value
	c->gc_free = gc_free; // cyclic-free path: non-cell cleanup with ~T bypassed (optional)
	return c;
}

namespace {

void register_builtins()
{
	{
		// print(...): any number of values.
		Symbol s = intern("print");
		NativeCell *nf = make_native(builtin_print, s, 0, -1);
		native_keepalive().cells.push_back(nf);
		SmallVector<Class *, 4> sig;
		sig.push_back(get_class(CID_OBJECT));
		add_method(get_or_create_generic(s), sig, 0, /*is_vararg=*/true, nf, get_class(CID_NULL));
	}
	register_native("len", builtin_len, 1, 1, get_class(CID_INTEGER));
	register_native("assert", builtin_assert, 1, 2, get_class(CID_NULL));
	// Load-bearing despite looking unreachable: `cast` is a reserved word, so no script
	// can call it by name. It is reached only from the compiler, which lowers
	// `cast x as T` to a CALLG of this global (Lowerer::compile_cast, lower.cpp).
	register_native("cast", builtin_cast, 2, 2);
	register_native("to_string", builtin_to_string, 1, 1, get_class(CID_STRING));
	register_native("collect_garbage", builtin_collect_garbage, 0, 0);
	register_native("freeze", builtin_freeze, 1, 1);
	register_native("Channel", builtin_channel, 0, 1);
	register_native("send", builtin_send, 2, 2, get_class(CID_NULL));
	register_native("receive", builtin_receive, 1, 1);
	register_native("wait", builtin_wait, 1, 1);

	// Error construction: init(this as Error, message). Registered with a typed
	// signature so subclasses inherit it (constructor inheritance).
	{
		Symbol s = intern("init");
		GenericFunction *g = get_or_create_generic(s);
		NativeCell *nf = make_native(error_init, s, 2, 2);
		native_keepalive().cells.push_back(nf);
		SmallVector<Class *, 4> sig;
		sig.push_back(error_class());
		sig.push_back(get_class(CID_OBJECT));
		add_method(g, sig, 0, false, nf);
	}
}

std::once_flag g_init_once;

// Parse an already-built Source and compile it against `ns` (the persistent
// namespace). `Source` is the compiler-layer text buffer: it holds the script as a
// std::string because it reads files via stdio and scans with std::string_view, so
// engine Strings are converted once at this boundary (cold path).
void compile_source_parsed(Source source, ModuleNamespace &ns, CompiledModule &cm,
                           CompileEnv *env = nullptr)
{
	Parser parser(source);
	AutoAst ast = parser.parse();
	compile_module(ast.get(), ns, cm, env);
}

void compile_source(const String &src, ModuleNamespace &ns, CompiledModule &cm,
                    CompileEnv *env = nullptr)
{
	Source source = Source::from_string(std::string(src.data(), static_cast<size_t>(src.size())));
	compile_source_parsed(std::move(source), ns, cm, env);
}

// Stamp the source file over a compiled Proto tree, so error traces/frames can name
// the file each frame belongs to.
void stamp_source_path(Proto *p, const std::string &path)
{
	p->source_path = path;
	for (auto &child : p->children)
		stamp_source_path(child.get(), path);
}

// The session's module loader (design §11): resolves `import M` to a file, compiles it
// once, caches it, and hands out session-global slots. Modules are compiled here; their
// top-level code is *run* by do_string (which owns the Isolate) before the main chunk.
namespace fs = std::filesystem;

class ModuleManager final : public ModuleLoader
{
public:
	// Debug mode (Runtime::set_debug), for the modules, which are compiled here with their own CompileEnv.
	bool debug = false;

	// With `session`, the modules are only read for their names (Runtime::check): this loader has the search path and
	// the global names of the session, but its own modules, which never run.
	explicit ModuleManager(ModuleManager *session = nullptr) : m_session(session) {}

	// Whether the file of one of the modules loaded so far has been edited since.
	bool is_outdated() const
	{
		return std::any_of(m_cache.begin(), m_cache.end(), [this](const auto &e) { return e.second && is_stale(e.second); });
	}

	void add_import_path(const std::string &dir, bool last)
	{
		if (!last)
			m_paths.push_back(dir);
		else if (std::find(m_last_paths.begin(), m_last_paths.end(), dir) == m_last_paths.end())
			m_last_paths.push_back(dir);
	}
	void remove_import_path(const std::string &dir)
	{
		for (auto *paths : { &m_paths, &m_last_paths })
			paths->erase(std::remove(paths->begin(), paths->end(), dir), paths->end());
	}

	int alloc_slot(Symbol name) override
	{
		m_slot_names.push_back(name);
		return static_cast<int>(m_slot_names.size()) - 1;
	}
	int total_slots() const noexcept { return static_cast<int>(m_slot_names.size()); }
	const std::vector<Symbol> &slot_names() const noexcept { return m_slot_names; }
	const std::vector<LoadedModule *> &load_order() const noexcept { return m_order; }

	// The isolate-global namespace (design §11): session-wide name → shared-slot map,
	// fed by `global var` declarations and Runtime::add_global.
	int find_global(Symbol name) override
	{
		auto it = m_globals.find(name.id);
		if (it != m_globals.end())
			return it->second;
		return m_session ? m_session->find_global(name) : -1;
	}
	int declare_global(Symbol name, const std::string &owner) override
	{
		auto it = m_globals.find(name.id);
		if (it != m_globals.end())
			return it->second;
		int slot = alloc_slot(name);
		m_globals[name.id] = slot;
		if (!owner.empty())
			m_global_owners[name.id] = owner;
		return slot;
	}
	void set_global_const(Symbol name, bool is_const) override
	{
		if (is_const)
			m_global_consts.insert(name.id);
		else
			m_global_consts.erase(name.id);
	}
	bool is_global_const(Symbol name) override
	{
		if (m_session && m_globals.find(name.id) == m_globals.end())
			return m_session->is_global_const(name);
		return m_global_consts.count(name.id) > 0;
	}

	// Forget the globals declared by the files that satisfy `pred`: their names no longer resolve, and their
	// slots are listed by take_dropped_slots so that the Runtime releases their values.
	template<class Pred>
	void drop_globals(Pred pred)
	{
		for (auto it = m_global_owners.begin(); it != m_global_owners.end();)
		{
			if (pred(it->second))
			{
				auto g = m_globals.find(it->first);
				if (g != m_globals.end())
				{
					m_dropped_slots.push_back(g->second);
					m_globals.erase(g);
					m_global_consts.erase(it->first);
				}
				it = m_global_owners.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	std::vector<int> take_dropped_slots() { return std::exchange(m_dropped_slots, {}); }

	LoadedModule *load(Symbol name, const std::string &from_dir,
	                   const std::vector<std::string> *extra_dirs = nullptr) override
	{
		std::string path = resolve(symbol_name(name), from_dir, extra_dirs);
		if (path.empty())
			return nullptr; // compile_import reports "module not found" at the import node

		auto it = m_cache.find(path);
		if (it != m_cache.end())
		{
			if (it->second == nullptr) // still compiling: a cyclic import
				throw SyntaxError("[Compile error] import cycle through module '" +
				                      std::string(symbol_name(name)) + "'",
				                  0, 0, 1);
			// A module whose file was edited since it was compiled (or that imports such a module) is
			// compiled again, as a new instance: the next run sees the edits, in the editor, the console
			// or a plugin, without a restart. An unchanged module keeps its state.
			if (!is_stale(it->second))
				return it->second;
			forget(it->second);
		}

		m_cache[path] = nullptr; // in-progress marker (cycle guard)
		std::unique_ptr<LoadedModule> lm;
		try
		{
			lm = compile_file(path);
		}
		catch (...)
		{
			m_cache.erase(path); // a failed compile must not look like a permanent import cycle
			throw;
		}
		LoadedModule *raw = lm.get();
		m_cache[path] = raw;             // replace the in-progress marker
		m_owned.push_back(std::move(lm));
		m_order.push_back(raw);          // post-order: this module's deps are already listed
		return raw;
	}

	// Forget the cached modules whose file is inside `dir` (a canonical directory path
	// ending with a separator), so that the next `import` reads and compiles them again.
	// The LoadedModule objects stay alive (m_owned): closures created by their code may
	// still be held in variables, and they borrow its Proto tree.
	intptr_t evict(const std::string &dir)
	{
		intptr_t count = 0;
		std::unordered_set<const LoadedModule *> evicted;
		for (auto it = m_cache.begin(); it != m_cache.end();)
		{
			if (it->second && it->first.compare(0, dir.size(), dir) == 0)
			{
				LoadedModule *lm = it->second;
				evicted.insert(lm);
				m_order.erase(std::remove(m_order.begin(), m_order.end(), lm), m_order.end());
				it = m_cache.erase(it);
				++count;
			}
			else
			{
				++it;
			}
		}
		// A module outside `dir` that imports one of them (a module of the user or of another plugin) would keep calling
		// functions that no longer exist: it starts afresh too, at its next import.
		for (bool found = !evicted.empty(); found;)
		{
			found = false;
			for (const auto &e : m_cache)
			{
				LoadedModule *lm = e.second;
				if (lm && std::any_of(lm->deps.begin(), lm->deps.end(), [&](const LoadedModule *d) { return evicted.count(d) > 0; }))
				{
					evicted.insert(lm);
					forget(lm); // invalidates the iterator
					found = true;
					break;
				}
			}
		}
		// The `global var`s declared by files inside `dir` (modules, plugin modules, scripts) go too.
		drop_globals([&dir](const std::string &owner) { return owner.compare(0, dir.size(), dir) == 0; });
		return count;
	}

	// Compile `path` as a new module instance that is NOT cached and not part of the
	// import load order: Runtime::load_module runs its top level itself. Its own imports
	// go through load() as usual. The manager owns the result.
	LoadedModule *compile_instance(const std::string &path, const std::vector<std::string> &search_dirs)
	{
		std::unique_ptr<LoadedModule> lm = compile_file(path, search_dirs);
		LoadedModule *raw = lm.get();
		m_owned.push_back(std::move(lm));
		return raw;
	}

	// Forget the modules whose top level has not completed, after a run failed: the one that failed and those
	// imported by the same chunk that did not get to run. Left in the load order, they would run before every later
	// chunk, which would fail again on an unrelated statement. Forgotten, they are compiled and run again at their
	// next import, and the methods that the failed top level had already defined are retracted (take_stale_paths).
	void forget_unrun()
	{
		std::vector<LoadedModule *> unrun;
		for (LoadedModule *lm : m_order)
			if (!lm->has_run)
				unrun.push_back(lm);
		for (LoadedModule *lm : unrun)
			forget(lm);
	}

	// The files of modules that were dropped because they had been edited (or because their top level failed, see
	// forget_unrun): the Runtime retracts the methods their previous version defined before the new version runs.
	std::vector<std::string> take_stale_paths() { return std::exchange(m_stale_paths, {}); }

private:
	std::unique_ptr<LoadedModule> compile_file(const std::string &path, const std::vector<std::string> &search_dirs = {})
	{
		auto [file_time, file_size] = file_stamp(path);
		Source source = Source::from_file(path);
		Parser parser(source);
		AutoAst ast = parser.parse();

		auto lm = std::make_unique<LoadedModule>();
		lm->path = path;
		lm->dir = fs::path(path).parent_path().string();
		CompileEnv env;
		env.loader = this;
		env.dir = lm->dir;
		env.path = path;
		env.search_dirs = search_dirs;
		env.debug = debug;
		CompiledModule cm;
		compile_module(ast.get(), lm->ns, cm, &env); // recursively loads this module's imports
		lm->functions = std::move(env.public_functions);
		for (intptr_t i = 0; i < env.public_classes.size(); ++i)
			lm->classes.insert(env.public_classes[i]);
		lm->main = std::move(cm.main);
		lm->deps = std::move(env.imports);
		lm->has_debug = env.has_debug;
		lm->debug = debug;
		lm->file_time = file_time;
		lm->file_size = file_size;
		stamp_source_path(lm->main.get(), path);
		return lm;
	}

	// The modification time and size of a file ({0, -1} if it cannot be read).
	static std::pair<int64_t, int64_t> file_stamp(const std::string &path)
	{
		std::error_code ec;
		auto time = fs::last_write_time(path, ec);
		if (ec)
			return {0, -1};
		auto size = fs::file_size(path, ec);
		if (ec)
			return {0, -1};
		return {static_cast<int64_t>(time.time_since_epoch().count()), static_cast<int64_t>(size)};
	}

	// True if the module's file changed since it was compiled, if its `debug` statements are not those of the current mode,
	// or if one of the modules it imports is stale.
	bool is_stale(LoadedModule *lm) const
	{
		auto [file_time, file_size] = file_stamp(lm->path);
		if (file_time != lm->file_time || file_size != lm->file_size)
			return true;
		if (lm->has_debug && lm->debug != debug)
			return true;
		for (intptr_t i = 0; i < lm->deps.size(); ++i)
			if (is_stale(lm->deps[i]))
				return true;
		return false;
	}

	// Drop a module from the cache (it stays owned: closures may still use its code) and remember its file.
	void forget(LoadedModule *lm)
	{
		m_cache.erase(lm->path);
		m_order.erase(std::remove(m_order.begin(), m_order.end(), lm), m_order.end());
		m_stale_paths.push_back(lm->path);
		drop_globals([&lm](const std::string &owner) { return owner == lm->path; });
	}

public:

	// The folders where a module is looked for, in this order.
	std::vector<std::string> search_dirs(const std::string &from_dir, const std::vector<std::string> *extra_dirs = nullptr) const
	{
		std::vector<std::string> dirs;
		if (!from_dir.empty())
			dirs.push_back(from_dir);
		if (extra_dirs)
			dirs.insert(dirs.end(), extra_dirs->begin(), extra_dirs->end());
		for (const auto &p : m_session ? m_session->m_paths : m_paths)
			dirs.push_back(p);
		if (const char *env = std::getenv("PHON_MODULE_PATH"))
		{
			// The usual list separator of the platform: ':' would split "C:\\…" on Windows.
#ifdef _WIN32
			const char sep = ';';
#else
			const char sep = ':';
#endif
			std::string s(env), cur;
			for (char c : s)
			{
				if (c == sep)
				{
					if (!cur.empty())
						dirs.push_back(cur);
					cur.clear();
				}
				else
					cur += c;
			}
			if (!cur.empty())
				dirs.push_back(cur);
		}
		for (const auto &p : m_session ? m_session->m_last_paths : m_last_paths)
			dirs.push_back(p);
		return dirs;
	}

	std::string resolve(std::string_view name, const std::string &from_dir,
	                    const std::vector<std::string> *extra_dirs = nullptr) const
	{
		for (const auto &d : search_dirs(from_dir, extra_dirs))
		{
			fs::path base(d);
			fs::path single = base / (std::string(name) + ".phon");
			if (fs::is_regular_file(single))
				return fs::weakly_canonical(single).string();
			fs::path dirmod = base / std::string(name) / "initialize.phon";
			if (fs::is_regular_file(dirmod))
				return fs::weakly_canonical(dirmod).string();
		}
		return "";
	}

	// The last version of the module in the file `path` (a canonical path), or null.
	const LoadedModule *find_file(const std::string &path) const
	{
		for (auto it = m_owned.rbegin(); it != m_owned.rend(); ++it)
			if ((*it)->path == path)
				return it->get();
		return nullptr;
	}

	std::vector<Symbol> global_names() const
	{
		std::vector<Symbol> names;
		for (const auto &e : m_globals)
			names.push_back(Symbol(e.first));
		return names;
	}

private:

	ModuleManager *m_session;                                // see the constructor
	std::unordered_map<std::string, LoadedModule *> m_cache; // path -> module (null=compiling)
	std::vector<std::string> m_stale_paths;                  // see take_stale_paths
	std::unordered_map<uint32_t, std::string> m_global_owners; // isolate globals: symbol id -> declaring file
	std::vector<int> m_dropped_slots;                        // see take_dropped_slots
	std::vector<std::unique_ptr<LoadedModule>> m_owned;
	std::vector<LoadedModule *> m_order; // dependency order (deps before dependents)
	std::vector<std::string> m_paths;
	std::vector<std::string> m_last_paths; // searched after PHON_MODULE_PATH
	std::unordered_map<uint32_t, int> m_globals; // isolate globals: symbol id -> slot
	std::unordered_set<uint32_t> m_global_consts; // isolate globals declared `global const`
	std::vector<Symbol> m_slot_names; // the names of the slots allocated so far
};

// Keeps Isolate::script_paths balanced around one chunk/module top-level execution,
// so get_script_path() reports the file whose code is currently running.
struct ScriptPathScope
{
	Isolate &iso;
	ScriptPathScope(Isolate &i, const std::string &p) : iso(i) { iso.script_paths.push_back(p); }
	~ScriptPathScope() { iso.script_paths.pop_back(); }
};

} // namespace

void init_runtime()
{
	// Idempotent and thread-safe: multiple Runtimes (even on different threads) share
	// one process-global registry, atom table, and builtin generics, initialized once.
	std::call_once(g_init_once, [] {
		bootstrap();
		register_function_classes();
		register_channel_class();
		register_thread_class();
		register_builtins();
		register_math_lib();
		register_random_lib();
		register_string_lib();
		register_list_lib();
		register_table_lib();
		register_array_lib();
		register_system_lib();
		register_file_lib();
		register_regex_lib();
		register_json_lib();
		// For std/signal.phon's __disconnect_unloaded (plugins): is `f` the code of a file inside `dir`, or a named
		// function without any definition left?
		register_function("__is_unloaded_function", [](Value f, const String &dir) -> bool {
			std::string d(dir.data(), static_cast<size_t>(dir.size()));
			std::error_code ec;
			fs::path canon = fs::weakly_canonical(fs::path(d), ec);
			if (!ec && !canon.empty())
				d = canon.string();
			if (!d.empty() && d.back() != fs::path::preferred_separator)
				d.push_back(fs::path::preferred_separator);
			return is_unloaded_function(f, d);
		});
	});
}

// The session's mutable state: the long-lived Isolate, the persistent module
// namespace, and the compiled-chunk history that keeps every Proto tree alive for
// closures stored in module slots across chunks (a growing session cost).
//
// Declaration order is load-bearing for teardown. Members destruct in reverse, so
// `isolate` (declared last) is destroyed FIRST: ~Isolate joins every outstanding
// spawned worker before anything else is freed (structured concurrency, architecture
// §13). A worker can still be executing bytecode over a Proto owned by `history` right
// up until it is joined, so `history` MUST outlive the Isolate — declare it first so it
// is torn down LAST. Reordering these (e.g. putting `history` last) resurrects a
// shutdown data race where the Proto trees are freed while a worker still reads them.
struct Runtime::State
{
	Vector<std::unique_ptr<CompiledModule>> history;
	ModuleNamespace shell;
	std::unordered_map<uint32_t, int> removed; // the variables removed from `shell`, with their slot
	ModuleManager modules;
	std::unique_ptr<ModuleManager> checked_modules; // the modules imported by the scripts given to Runtime::check
	bool interactive = false;
	bool debug = false;
	Isolate isolate;

	// Compile `source` against the namespace `ns` and run it: the common body behind
	// do_string (`dir`/`path` empty) and do_file (the file's directory feeds import
	// resolution; its path feeds get_script_path()). `interactive` gates the REPL leniencies.
	Variant run(Source source, const std::string &dir, const std::string &path,
	            ModuleNamespace &ns, bool interactive);

	// Run the top level of every imported module that has not run yet (dependency
	// order), then `main` with `path` as the running script. Sets and restores the
	// current isolate/collector and cleans up on error. Returns the trailing value.
	Variant execute_main(Proto *main_proto, const std::string &path);

	// Grow the isolate's module-slot vector to cover every slot handed out so far.
	void grow_slots(int at_least);

	// Release the values of the globals the loader dropped (drop_globals). Needs the isolate context.
	void release_dropped_globals();
};

Runtime::Runtime() : m_state(std::make_unique<State>()) { init_runtime(); }
Runtime::~Runtime()
{
	// The objects of the host that hold engine values go first (at_shutdown).
	while (!m_shutdown.empty())
	{
		auto fn = std::move(m_shutdown.back());
		m_shutdown.pop_back();
		try { fn(); } catch (...) {}
	}
}

void Runtime::at_shutdown(std::function<void()> fn)
{
	m_shutdown.push_back(std::move(fn));
}

Variant Runtime::do_string(const String &code)
{
	Source source =
	    Source::from_string(std::string(code.data(), static_cast<size_t>(code.size())));
	return m_state->run(std::move(source), "", "", m_state->shell, m_state->interactive);
}

Variant Runtime::do_string(const String &code, const String &path)
{
	if (path.empty())
		return do_string(code);
	std::string p(path.data(), static_cast<size_t>(path.size()));
	Source source =
	    Source::from_string(std::string(code.data(), static_cast<size_t>(code.size())), p);
	return m_state->run(std::move(source), fs::path(p).parent_path().string(), p, m_state->shell,
	                    m_state->interactive);
}

namespace {

// Compiles a chunk without leaving anything in the session: what it declares `global` is kept here rather than in the
// session's table. Everything else goes through the session's loader. Slots are never reused, so those that are
// allocated here stay unused.
class DryLoader final : public ModuleLoader
{
public:
	explicit DryLoader(ModuleLoader &loader) : m_loader(loader) {}

	LoadedModule *load(Symbol name, const std::string &from_dir, const std::vector<std::string> *extra_dirs) override
	{
		return m_loader.load(name, from_dir, extra_dirs);
	}
	int alloc_slot(Symbol name) override { return m_loader.alloc_slot(name); }

	int find_global(Symbol name) override
	{
		auto it = m_globals.find(name.id);
		return it != m_globals.end() ? it->second.slot : m_loader.find_global(name);
	}
	int declare_global(Symbol name, const std::string &) override
	{
		auto it = m_globals.find(name.id);
		if (it != m_globals.end())
			return it->second.slot;
		int slot = m_loader.find_global(name);
		bool is_const = slot >= 0 && m_loader.is_global_const(name);
		if (slot < 0)
			slot = m_loader.alloc_slot(name);
		m_globals[name.id] = {slot, is_const};
		return slot;
	}
	void set_global_const(Symbol name, bool is_const) override
	{
		auto it = m_globals.find(name.id);
		if (it != m_globals.end())
			it->second.is_const = is_const;
	}
	bool is_global_const(Symbol name) override
	{
		auto it = m_globals.find(name.id);
		return it != m_globals.end() ? it->second.is_const : m_loader.is_global_const(name);
	}

private:
	struct Global
	{
		int slot = -1;
		bool is_const = false;
	};

	ModuleLoader &m_loader;
	std::unordered_map<uint32_t, Global> m_globals;
};

} // namespace

std::string Runtime::disassemble(const String &code)
{
	State &st = *m_state;
	Source source =
	    Source::from_string(std::string(code.data(), static_cast<size_t>(code.size())));
	auto cm = std::make_unique<CompiledModule>();
	// The chunk does not run: the names it declares must not reach the session, where they would resolve to null.
	DryLoader loader(st.modules);
	ModuleNamespace ns = st.shell;
	CompileEnv env;
	env.loader = &loader;
	env.dir = "";
	env.interactive = st.interactive;
	env.debug = st.debug;
	compile_source_parsed(std::move(source), ns, *cm, &env);
	return phonometrica::disassemble(*cm->main);
}

namespace {

// The loader of a script that is only checked. Its global names and its slots are forgotten with it.
class CheckLoader final : public ModuleLoader
{
public:
	explicit CheckLoader(ModuleManager &modules) : m_modules(modules) {}

	LoadedModule *load(Symbol name, const std::string &from_dir, const std::vector<std::string> *extra_dirs) override
	{
		return m_modules.load(name, from_dir, extra_dirs);
	}
	// The code never runs, so that these numbers only have to differ from one another.
	int alloc_slot(Symbol) override { return m_next_slot++; }

	int find_global(Symbol name) override
	{
		auto it = m_globals.find(name.id);
		return it != m_globals.end() ? it->second.first : m_modules.find_global(name);
	}
	int declare_global(Symbol name, const std::string &) override
	{
		auto it = m_globals.find(name.id);
		if (it == m_globals.end())
			it = m_globals.emplace(name.id, std::make_pair(alloc_slot(name), false)).first;
		return it->second.first;
	}
	void set_global_const(Symbol name, bool is_const) override
	{
		if (auto it = m_globals.find(name.id); it != m_globals.end())
			it->second.second = is_const;
	}
	bool is_global_const(Symbol name) override
	{
		auto it = m_globals.find(name.id);
		return it != m_globals.end() ? it->second.second : m_modules.is_global_const(name);
	}

private:
	ModuleManager &m_modules;
	std::unordered_map<uint32_t, std::pair<int, bool>> m_globals; // slot, const
	int m_next_slot = 1 << 20; // above those of the session
};

void add_statement_lines(const Proto &p, std::set<int> &lines)
{
	for (intptr_t i = 0; i < p.statements.size(); ++i)
		if (p.statements[i])
			lines.insert(static_cast<int>(p.statements[i]));
	for (intptr_t i = 0; i < p.children.size(); ++i)
		add_statement_lines(*p.children[i], lines);
}

// The category and the reason in the message of a SyntaxError: "[Name error] undeclared name 'x'", or for the scanner
// and the parser, "[Syntax error] File … at line N", the line, a caret, and the reason on the last line.

} // namespace

ScriptDiagnostic make_diagnostic(const SyntaxError &e)
{
	ScriptDiagnostic d;
	d.line = e.line;
	d.column = e.column;
	d.length = e.length;
	std::string_view text(e.what());
	if (!text.empty() && text[0] == '[')
	{
		if (auto end = text.find(']'); end != std::string_view::npos)
		{
			d.category = text.substr(1, end - 1);
			text.remove_prefix(std::min(end + 2, text.size()));
		}
	}
	if (d.category == "Syntax error")
	{
		if (auto nl = text.rfind('\n'); nl != std::string_view::npos)
			text.remove_prefix(nl + 1);
	}
	d.message = text;
	return d;
}

std::vector<ScriptDiagnostic> Runtime::check(const String &code, const String &path, const std::vector<ModuleRef> *context,
                                             const std::vector<String> &variables, std::set<int> *statement_lines)
{
	std::vector<ScriptDiagnostic> result;
	State &st = *m_state;
	try
	{
		std::string p(path.data(), static_cast<size_t>(path.size()));
		Source source = Source::from_string(std::string(code.data(), static_cast<size_t>(code.size())), p);
		std::vector<SyntaxError> syntax_errors;
		Parser parser(source, &syntax_errors);
		AutoAst ast = parser.parse();
		for (const auto &e : syntax_errors)
			result.push_back(make_diagnostic(e));

		if (parser.structure_ok())
		{
			if (!st.checked_modules || st.checked_modules->is_outdated())
				st.checked_modules = std::make_unique<ModuleManager>(&st.modules);
			std::vector<CompileDiagnostic> errors;
			// Compile the script as for a run, or for a run in debug mode. Returns whether it has `debug` statements.
			auto compile = [&](Ast *tree, bool debug) {
				CheckLoader loader(*st.checked_modules);
				CompileEnv env;
				env.loader = &loader;
				env.dir = fs::path(p).parent_path().string();
				env.path = p;
				env.debug = debug;
				env.errors = &errors;
				env.names_lost = parser.import_lost();
				ModuleNamespace ns;
				if (context)
				{
					for (const auto &ref : *context)
						if (ref.m_module)
							env.context.push_back(ref.m_module);
				}
				else
				{
					ns = st.shell;
				}
				for (const auto &name : variables)
				{
					Symbol sym = intern(std::string_view(name.data(), static_cast<size_t>(name.size())));
					ns.name_to_slot.insert(sym.id, loader.alloc_slot(sym));
				}
				CompiledModule cm;
				compile_module(tree, ns, cm, &env);
				if (statement_lines)
					add_statement_lines(*cm.main, *statement_lines);
				return env.has_debug;
			};
			// The errors in the `debug` statements would go unnoticed until the script is debugged. The first pass finds the
			// names that only these statements declare. An error that both passes find is only kept once (see below).
			if (compile(ast.get(), false))
			{
				std::vector<SyntaxError> same_errors;
				Parser again(source, &same_errors);
				AutoAst tree = again.parse();
				compile(tree.get(), true);
			}
			for (const auto &e : errors)
			{
				// On a line that has an error of syntax, the names may not be those that the author meant.
				if (std::any_of(syntax_errors.begin(), syntax_errors.end(), [&e](const SyntaxError &s) { return s.line == e.error.line; }))
					continue;
				ScriptDiagnostic d = make_diagnostic(e.error);
				d.suggestion = e.suggestion;
				d.undeclared = e.undeclared;
				d.module_file = e.module_file;
				d.module_line = e.module_line;
				result.push_back(std::move(d));
			}
		}
	}
	catch (const std::exception &e)
	{
		// Not an error of the script: nothing is known beyond the errors found so far.
		(void) e;
	}

	// The order of the text rather than that of the passes of the compiler. One error at each place: a `finally` block is
	// compiled once for each way out of the `try`.
	auto before = [](const ScriptDiagnostic &a, const ScriptDiagnostic &b) {
		return a.line != b.line ? a.line < b.line : a.column < b.column;
	};
	std::stable_sort(result.begin(), result.end(), before);
	result.erase(std::unique(result.begin(), result.end(), [&](const auto &a, const auto &b) { return !before(a, b); }),
	             result.end());
	return result;
}

bool Runtime::is_running() const noexcept { return m_state->isolate.frames.size() > 0; }

Variant Runtime::do_file(const String &path)
{
	std::string p(path.data(), static_cast<size_t>(path.size()));
	std::error_code ec;
	fs::path canon = fs::weakly_canonical(fs::path(p), ec);
	std::string cpath = (ec || canon.empty()) ? p : canon.string();
	Source source = Source::from_file(cpath); // throws std::runtime_error if unreadable
	// A file never gets the REPL leniencies (design §11), whatever the console set.
	return m_state->run(std::move(source), fs::path(cpath).parent_path().string(), cpath,
	                    m_state->shell, false);
}

namespace {

std::string canonical_path(const String &path)
{
	std::string p(path.data(), static_cast<size_t>(path.size()));
	std::error_code ec;
	fs::path canon = fs::weakly_canonical(fs::path(p), ec);
	return (ec || canon.empty()) ? p : canon.string();
}

} // namespace

void Runtime::unload_directory(const String &dir)
{
	State &st = *m_state;
	std::string cdir = canonical_path(dir);
	if (cdir.empty())
		return;
	if (cdir.back() != fs::path::preferred_separator)
		cdir.push_back(fs::path::preferred_separator);
	auto inside = [&cdir](const std::string &path) { return path.compare(0, cdir.size(), cdir) == 0; };

	// Retracting releases closures, which needs the isolate/collector context (as
	// from_json). It never runs script code.
	Isolate &iso = st.isolate;
	const bool owns_run = iso.frames.size() == 0;
	Isolate *prev = current_isolate();
	CycleCollector *prev_cc = current_collector();
	if (owns_run)
	{
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
	}
	iso.retract_methods([&inside](Cell *closure) {
		auto *c = reinterpret_cast<ClosureCell *>(closure);
		return c && c->proto && inside(c->proto->source_path);
	});
	iso.retire_classes(inside);
	st.modules.evict(cdir);
	st.release_dropped_globals();
	if (owns_run)
	{
		set_current_isolate(prev);
		set_current_collector(prev_cc);
	}
}

ModuleRef Runtime::load_module(const String &path, const std::vector<String> &search_dirs)
{
	State &st = *m_state;
	std::string cpath = canonical_path(path);
	if (!fs::is_regular_file(cpath))
		throw std::runtime_error("cannot read module file \"" + cpath + "\"");
	std::vector<std::string> dirs;
	for (auto &d : search_dirs)
		dirs.push_back(canonical_path(d));
	LoadedModule *lm = st.modules.compile_instance(cpath, dirs);
	st.grow_slots(lm->ns.num_slots);
	st.execute_main(lm->main.get(), lm->path);
	lm->has_run = true;
	return ModuleRef(lm);
}

Variant Runtime::run_file(const String &path, const std::vector<ModuleRef> &context, const Variables &variables)
{
	std::string cpath = canonical_path(path);
	return run_source(Source::from_file(cpath), cpath, context, variables); // throws std::runtime_error if unreadable
}

Variant Runtime::run_file_text(const String &code, const String &path, const std::vector<ModuleRef> &context,
                               const Variables &variables)
{
	// The path is kept as it is, like in do_string(code, path): the editor compares it with the frames of error traces.
	std::string p(path.data(), static_cast<size_t>(path.size()));
	std::string text(code.data(), static_cast<size_t>(code.size()));
	return run_source(Source::from_string(std::move(text), p), p, context, variables);
}

Variant Runtime::run_source(Source source, const std::string &path, const std::vector<ModuleRef> &context,
                            const Variables &variables)
{
	// A namespace for this run only. Its slots come from the session allocator, so closures created by the run stay
	// valid after it returns (the compiled chunk is kept in `history`), but nothing else can name them.
	ScriptScope scope;
	struct Release
	{
		Runtime &rt;
		ScriptScope &scope;
		~Release() { rt.release_scope(scope); }
	} release{*this, scope};
	return run_in_scope(scope, std::move(source), path, context, variables, true);
}

struct ScriptScope::Data
{
	ModuleNamespace ns;                     // the names of the last run
	std::unordered_map<uint32_t, int> slots; // those of all the runs: a name always has the same slot
	std::vector<const Proto *> chunks;      // the code of the last run, owned by the history of the session
};

ScriptScope::ScriptScope() : m_data(std::make_unique<Data>()) {}
ScriptScope::~ScriptScope() = default;
ScriptScope::ScriptScope(ScriptScope &&) noexcept = default;
ScriptScope &ScriptScope::operator=(ScriptScope &&) noexcept = default;

namespace {

// Gives a name of a script the slot that it had in the earlier runs.
class ScopeLoader : public ModuleLoader
{
public:
	ScopeLoader(ModuleLoader &loader, std::unordered_map<uint32_t, int> &slots) : m_loader(loader), m_slots(slots) {}

	LoadedModule *load(Symbol name, const std::string &from_dir, const std::vector<std::string> *extra_dirs) override
	{
		return m_loader.load(name, from_dir, extra_dirs);
	}
	int alloc_slot(Symbol name) override
	{
		auto it = m_slots.find(name.id);
		if (it == m_slots.end())
			it = m_slots.emplace(name.id, m_loader.alloc_slot(name)).first;
		return it->second;
	}
	int find_global(Symbol name) override { return m_loader.find_global(name); }
	int declare_global(Symbol name, const std::string &owner) override { return m_loader.declare_global(name, owner); }
	void set_global_const(Symbol name, bool is_const) override { m_loader.set_global_const(name, is_const); }
	bool is_global_const(Symbol name) override { return m_loader.is_global_const(name); }

protected:
	ModuleLoader &m_loader;
	std::unordered_map<uint32_t, int> &m_slots;
};

// Gives a variable of the console that was removed, then declared again, the slot that it had: the functions that use it
// see the new one.
class SessionLoader final : public ScopeLoader
{
public:
	using ScopeLoader::ScopeLoader;

	int alloc_slot(Symbol name) override
	{
		auto it = m_slots.find(name.id);
		return it != m_slots.end() ? it->second : m_loader.alloc_slot(name);
	}
};

// Releasing values needs the isolate and its collector, as a run does.
struct IsolateScope
{
	Isolate *isolate = current_isolate();
	CycleCollector *collector = current_collector();
	explicit IsolateScope(Isolate &iso)
	{
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
	}
	~IsolateScope()
	{
		set_current_isolate(isolate);
		set_current_collector(collector);
	}
};

void collect_protos(const Proto *p, std::unordered_set<const Proto *> &protos)
{
	protos.insert(p);
	for (intptr_t i = 0; i < p->children.size(); ++i)
		collect_protos(p->children[i].get(), protos);
}

// The slots that the functions defined in `p` may use, once `p` has run.
void collect_slots(const Proto *p, bool is_function, std::unordered_set<int> &slots)
{
	if (is_function)
	{
		for (intptr_t i = 0; i < p->code.size(); ++i)
		{
			const Instruction ins = p->code[i];
			const Opcode op = op_of(ins);
			if (op == Opcode::GETMODULE || op == Opcode::SETMODULE || op == Opcode::PROMOTEMODULE)
				slots.insert(static_cast<int>(op_bx(ins)));
		}
	}
	for (intptr_t i = 0; i < p->children.size(); ++i)
		collect_slots(p->children[i].get(), true, slots);
}

std::vector<std::pair<String, Variant>> list_variables(const ModuleNamespace &ns, const Isolate &iso)
{
	std::vector<std::pair<int, Symbol>> names;
	for (auto &e : ns.name_to_slot)
		names.emplace_back(e.second, Symbol(e.first));
	std::sort(names.begin(), names.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
	std::vector<std::pair<String, Variant>> result;
	for (auto &[slot, name] : names)
	{
		if (slot < 0 || static_cast<intptr_t>(slot) >= iso.module_slots.size())
			continue;
		const Value v = deref(iso.module_slots[slot].value());
		if (class_denoted_by(v))
			continue;
		if (is_closure(v) && reinterpret_cast<const ClosureCell *>(v.as_cell())->proto->name == name)
			continue; // a local function
		result.emplace_back(String(symbol_name(name)), Variant(v));
	}
	return result;
}

} // namespace

Variant Runtime::run_in_scope(ScriptScope &scope, Source source, const std::string &path, const std::vector<ModuleRef> &context,
                              const Variables &variables, bool fresh)
{
	State &st = *m_state;
	ScriptScope::Data &data = *scope.m_data;
	ScopeLoader loader(st.modules, data.slots);
	ModuleNamespace ns;
	if (!fresh)
		ns = data.ns;

	// A predefined variable is a binding of the namespace that already holds its value when the chunk runs, as a
	// variable of an earlier chunk at the console: the lowerer resolves the name to its slot.
	std::vector<int> predefined;
	for (const auto &[name, value] : variables)
	{
		Symbol sym = intern(std::string_view(name.data(), static_cast<size_t>(name.size())));
		int slot = loader.alloc_slot(sym);
		ns.name_to_slot.insert(sym.id, slot);
		ns.num_slots = std::max(ns.num_slots, slot + 1);
		predefined.push_back(slot);
	}

	auto cm = std::make_unique<CompiledModule>();
	CompileEnv env;
	env.loader = &loader;
	env.dir = fs::path(path).parent_path().string();
	env.path = path;
	env.debug = st.debug;
	for (const auto &ref : context)
		if (ref.m_module)
			env.context.push_back(ref.m_module);
	compile_source_parsed(std::move(source), ns, *cm, &env);
	st.grow_slots(ns.num_slots);

	{
		IsolateScope isolate(st.isolate);
		if (fresh)
		{
			if (!data.chunks.empty())
			{
				std::unordered_set<const Proto *> protos;
				for (const Proto *p : data.chunks)
					collect_protos(p, protos);
				st.isolate.retract_methods([&protos](Cell *closure) {
					auto *c = reinterpret_cast<ClosureCell *>(closure);
					return c && protos.count(c->proto) > 0;
				});
				data.chunks.clear();
			}
			for (auto &[name, slot] : data.slots)
			{
				if (static_cast<intptr_t>(slot) >= st.isolate.module_slots.size())
					continue;
				// The class of a function of the earlier run may be read again when this function is called.
				if (class_denoted_by(deref(st.isolate.module_slots[slot].value())) && !ns.name_to_slot.contains(name))
					continue;
				st.isolate.module_slots[slot] = Variant();
			}
		}
		for (size_t i = 0; i < predefined.size(); ++i)
			st.isolate.module_slots[predefined[i]] = variables[i].second;
	}

	Proto *main_proto = cm->main.get();
	if (!path.empty())
		stamp_source_path(main_proto, path);
	st.history.push_back(std::move(cm));
	data.ns = std::move(ns);
	data.chunks.push_back(main_proto);
	if (st.isolate.debugger)
		st.isolate.debugger->start_code(st.isolate, main_proto);
	return st.execute_main(main_proto, path);
}

Variant Runtime::run_scoped(ScriptScope &scope, const String &code, const String &path, const std::vector<ModuleRef> &context,
                            const Variables &variables)
{
	std::string p(path.data(), static_cast<size_t>(path.size()));
	std::string text(code.data(), static_cast<size_t>(code.size()));
	return run_in_scope(scope, Source::from_string(std::move(text), p), p, context, variables, true);
}

Variant Runtime::run_part(ScriptScope &scope, const String &code, const String &path, const std::vector<ModuleRef> &context)
{
	std::string p(path.data(), static_cast<size_t>(path.size()));
	std::string text(code.data(), static_cast<size_t>(code.size()));
	return run_in_scope(scope, Source::from_string(std::move(text), p), p, context, {}, false);
}

void Runtime::release_scope(ScriptScope &scope)
{
	State &st = *m_state;
	ScriptScope::Data &data = *scope.m_data;
	std::unordered_set<int> used;
	for (const Proto *p : data.chunks)
		collect_slots(p, false, used);
	IsolateScope isolate(st.isolate);
	for (auto &[name, slot] : data.slots)
	{
		if (static_cast<intptr_t>(slot) >= st.isolate.module_slots.size() || used.count(slot))
			continue;
		if (!class_denoted_by(deref(st.isolate.module_slots[slot].value()))) // see run_in_scope
			st.isolate.module_slots[slot] = Variant();
	}
	data = ScriptScope::Data();
}

std::vector<std::pair<String, Variant>> Runtime::scope_variables(const ScriptScope &scope) const
{
	return list_variables(scope.m_data->ns, m_state->isolate);
}

std::vector<std::pair<String, Variant>> Runtime::session_variables() const
{
	return list_variables(m_state->shell, m_state->isolate);
}

bool Runtime::remove_session_variable(const String &name)
{
	State &st = *m_state;
	if (is_running())
		return false;
	const auto variables = session_variables();
	if (std::none_of(variables.begin(), variables.end(), [&name](const auto &v) { return v.first == name; }))
		return false;
	const Symbol sym = intern(std::string_view(name.data(), static_cast<size_t>(name.size())));
	const int slot = st.shell.name_to_slot.find(sym.id)->second;
	st.shell.name_to_slot.erase(sym.id);
	st.shell.exported.erase(sym.id);
	st.shell.constants.erase(sym.id);
	st.removed[sym.id] = slot;
	// A box without a value: reading it is an error (see read_boxed_slot), at no cost for the other variables.
	IsolateScope isolate(st.isolate);
	st.isolate.module_slots[slot] =
	    Variant::adopt(Value::make_reference(reinterpret_cast<Cell *>(make_reference_box(Value::make_missing()))));
	return true;
}

std::vector<std::pair<String, Variant>> Runtime::module_variables(const String &path) const
{
	const LoadedModule *module = m_state->modules.find_file(canonical_path(path));
	return module ? list_variables(module->ns, m_state->isolate) : std::vector<std::pair<String, Variant>>();
}

void Runtime::set_debugger(Debugger *debugger) noexcept { m_state->isolate.debugger = debugger; }

namespace {

// Build the value of a literal expression from its syntax tree, refusing anything that
// would have to run (read_literal_file). Allocates cells: the caller sets the isolate.
Variant literal_value(Ast *node)
{
	auto refuse = [node](const char *what) {
		throw SyntaxError(std::string("[Syntax error] only literal values are allowed here (strings, numbers, "
		                              "booleans, null, lists and tables), not ") + what,
		                  node->line, node->column, 1);
	};
	auto integer = [node](int64_t v) {
		if (!Value::is_int_range(v))
			throw SyntaxError("[Value error] integer literal out of range (from -140737488355328 to 140737488355327)",
			                  node->line, node->column, 1);
		return Variant::from_int(v);
	};
	switch (node->kind)
	{
		case NodeKind::NullLiteral:
			return Variant();
		case NodeKind::BoolLiteral:
			return Variant(Value::make_bool(node->as<BoolLiteral>()->value));
		case NodeKind::IntegerLiteral:
			return integer(node->as<IntegerLiteral>()->value);
		case NodeKind::FloatLiteral:
			return Variant::from_double(node->as<FloatLiteral>()->value);
		case NodeKind::StringLiteral:
			return Variant::make(node->as<StringLiteral>()->value);
		case NodeKind::UnaryExpression:
		{
			auto *u = node->as<UnaryExpression>();
			bool sign = u->op == Lexeme::Minus || u->op == Lexeme::Plus;
			if (sign && u->operand->is<IntegerLiteral>())
			{
				int64_t v = u->operand->as<IntegerLiteral>()->value;
				return integer(u->op == Lexeme::Minus ? -v : v);
			}
			if (sign && u->operand->is<FloatLiteral>())
			{
				double v = u->operand->as<FloatLiteral>()->value;
				return Variant::from_double(u->op == Lexeme::Minus ? -v : v);
			}
			refuse("an operator");
		}
		case NodeKind::ListLiteral:
		{
			List list;
			for (auto &item : node->as<ListLiteral>()->items)
				list.append(literal_value(item.get()));
			return Variant::make(list);
		}
		case NodeKind::TableLiteral:
		{
			auto *t = node->as<TableLiteral>();
			Table table;
			for (size_t i = 0; i < t->keys.size(); ++i)
				table.set(literal_value(t->keys[i].get()), literal_value(t->values[i].get()));
			return Variant::make(table);
		}
		case NodeKind::StringInterpolation:
			refuse("an interpolated string (\"{...}\" inside a string)");
		case NodeKind::Variable:
			refuse("a variable");
		case NodeKind::CallExpression:
			refuse("a function call");
		default:
			refuse("an expression");
	}
	return Variant(); // unreachable
}

} // namespace

Variant Runtime::read_literal_file(const String &path)
{
	std::string cpath = canonical_path(path);
	return read_literal_source(Source::from_file(cpath)); // throws std::runtime_error if unreadable
}

Variant Runtime::read_literal(const String &code)
{
	return read_literal_source(Source::from_string(std::string(code.data(), static_cast<size_t>(code.size()))));
}

Variant Runtime::read_literal_source(Source source)
{
	Parser parser(source);
	AutoAst ast = parser.parse(); // SyntaxError on malformed text
	auto *list = ast->as<StatementList>();
	Ast *expr = nullptr;
	for (auto &stmt : list->statements)
	{
		auto *es = stmt->as<ExpressionStatement>();
		if (!es || expr)
			throw SyntaxError("[Syntax error] the file must contain a single literal value and no statements",
			                  stmt->line, stmt->column, 1);
		expr = es->expr.get();
	}
	if (!expr)
		throw SyntaxError("[Syntax error] the file is empty: it must contain a literal value", 1, 0, 1);

	// Building tables and lists allocates cells, so it needs the isolate/collector
	// context, as from_json does. Nothing runs, so there is nothing to unwind.
	Isolate &iso = m_state->isolate;
	const bool owns_run = iso.frames.size() == 0;
	Isolate *prev = current_isolate();
	CycleCollector *prev_cc = current_collector();
	if (owns_run)
	{
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
	}
	try
	{
		Variant out = literal_value(expr);
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		return out;
	}
	catch (...)
	{
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
}

void Runtime::set_interactive(bool on) noexcept
{
	m_state->interactive = on;
}

void Runtime::set_debug(bool on) noexcept
{
	m_state->debug = on;
	m_state->modules.debug = on; // imported modules are compiled by the loader, again if they have `debug` statements
}

bool Runtime::debug() const noexcept
{
	return m_state->debug;
}

void Runtime::add_global(const char *name, const Variant &value)
{
	State &st = *m_state;
	int slot = st.modules.declare_global(intern(name), std::string());
	st.grow_slots(slot + 1);
	st.isolate.module_slots[slot] = value;
}

void Runtime::State::release_dropped_globals()
{
	for (int slot : modules.take_dropped_slots())
	{
		if (slot < isolate.module_slots.size())
			isolate.module_slots[slot] = Variant();
	}
}

void Runtime::State::grow_slots(int at_least)
{
	// Design §11: one shared vector; indices never move, so growth preserves values.
	int total = modules.total_slots();
	if (total < at_least)
		total = at_least;
	if (isolate.module_slots.size() < total)
		isolate.module_slots.resize(total);
	const std::vector<Symbol> &names = modules.slot_names();
	if (isolate.slot_names.size() < names.size())
		isolate.slot_names.insert(isolate.slot_names.end(), names.begin() + isolate.slot_names.size(), names.end());
}

Variant Runtime::State::run(Source source, const std::string &dir, const std::string &path,
                            ModuleNamespace &ns, bool interactive_mode)
{
	State &st = *this;

	auto cm = std::make_unique<CompiledModule>();
	CompileEnv env;
	SessionLoader loader(st.modules, st.removed);
	env.loader = &loader;     // resolves `import`, allocates session-global slots
	env.dir = dir;            // "" for a <string> chunk: no file directory
	env.path = path;
	env.interactive = interactive_mode;
	env.debug = st.debug;
	compile_source_parsed(std::move(source), ns, *cm, &env);

	st.grow_slots(ns.num_slots);

	// The removed variables that this chunk declares again are like new ones, null until they get a value.
	std::erase_if(st.removed, [&](const auto &e) {
		if (!ns.name_to_slot.contains(e.first))
			return false;
		IsolateScope scope(st.isolate);
		st.isolate.module_slots[e.second] = Variant();
		return true;
	});

	// Keep the Proto tree alive: module-slot closures created by this chunk outlive
	// the call and borrow their Proto.
	Proto *main_proto = cm->main.get();
	if (!path.empty())
		stamp_source_path(main_proto, path);
	st.history.push_back(std::move(cm));

	return st.execute_main(main_proto, path);
}

Variant Runtime::State::execute_main(Proto *main_proto, const std::string &path)
{
	State &st = *this;
	// A native can run a file while a script is running (run(query) runs the script attached to the query). The
	// chunk then runs above the live frames, like a function that a native calls (Runtime::call). If it fails, only
	// its own frames are unwound, and the error goes on to the outer script, which can catch it.
	const bool nested = st.isolate.frames.size() > 0;
	const intptr_t depth = st.isolate.frames.size();
	auto run_main = [&st, nested](ClosureCell *closure) -> Value {
		if (nested)
			return call_from_host(st.isolate, Value::make_cell(reinterpret_cast<Cell *>(closure)), nullptr, 0);
		return execute(st.isolate, closure);
	};
	Isolate *prev = current_isolate();
	CycleCollector *prev_cc = current_collector();
	set_current_isolate(&st.isolate);
	set_current_collector(&st.isolate.collector());
	if (!nested)
	{
		st.isolate.clear_interrupt(); // a stale request only affects the run it targeted
		st.isolate.exit_pending = false;
	}

	Handle<ClosureCell> main = Handle<ClosureCell>::adopt(make_closure(main_proto));
	Variant out;

	// Modules recompiled because their file was edited: retract the methods of their previous version, so that
	// a function deleted from the file is gone, and a function it had redefined gets its previous code back.
	// The new version registers its own when its top level runs, just below.
	st.release_dropped_globals();
	auto stale = st.modules.take_stale_paths();
	if (!stale.empty())
	{
		st.isolate.retract_methods([&stale](Cell *closure) {
			auto *c = reinterpret_cast<ClosureCell *>(closure);
			return c && c->proto && std::find(stale.begin(), stale.end(), c->proto->source_path) != stale.end();
		});
		st.isolate.retire_classes([&stale](const std::string &file) {
			return std::find(stale.begin(), stale.end(), file) != stale.end();
		});
	}

	// The closure of the module whose top level is running. It is declared outside the try block on purpose: if
	// that top level fails, the frames left on the stack still point to the closure, and the handlers below read
	// them (unwind_on_error, unwind_to) after the try block's locals have been destroyed. Like `main`, it must
	// therefore outlive the handlers.
	Handle<ClosureCell> mc;

	try
	{
		// Run each imported module's top-level once, in dependency order, before the main
		// chunk — so their functions/classes are registered and their state initialized.
		for (LoadedModule *lm : st.modules.load_order())
		{
			if (lm->has_run)
				continue;
			mc = Handle<ClosureCell>::adopt(make_closure(lm->main.get()));
			ScriptPathScope mscope(st.isolate, lm->path);
			Value r = run_main(mc.get());
			if (r.is_cell())
				release(r.as_cell());
			lm->has_run = true;
		}

		ScriptPathScope scope(st.isolate, path);
		Value result = run_main(main.get());
		out = Variant(result);         // retains
		if (result.is_cell())
			release(result.as_cell()); // drop execute's +1
	}
	catch (RuntimeError &e)
	{
		st.modules.forget_unrun();
		if (nested)
		{
			// The outer script may catch the error: its frames stay, the chunk's go (the closure that they run is
			// released when this function returns).
			if (e.frames.empty())
				e.frames = extract_error_frames(e.error);
			st.isolate.unwind_to(depth);
			set_current_isolate(prev);
			set_current_collector(prev_cc);
			throw;
		}
		// An uncaught script error reaches the embedding boundary: release the live
		// register stack and the in-flight error value, keeping the message/line —
		// but first copy the error's structured backtrace into plain host data so
		// the embedder can render a trace (GUI console, script editor).
		if (e.frames.empty())
			e.frames = extract_error_frames(e.error);
		st.isolate.unwind_on_error();
		if (e.error.is_cell())
			release(e.error.as_cell());
		e.error = Value::make_null();
		st.isolate.service_threads();
		set_current_isolate(prev);
		set_current_collector(prev_cc);
		throw;
	}
	catch (...)
	{
		st.modules.forget_unrun();
		if (nested)
			st.isolate.unwind_to(depth);
		else
			st.isolate.unwind_on_error();
		set_current_isolate(prev);
		set_current_collector(prev_cc);
		throw;
	}
	st.isolate.service_threads();
	set_current_isolate(prev);
	set_current_collector(prev_cc);
	return out;
}

void Runtime::add_import_path(const String &dir, bool last)
{
	m_state->modules.add_import_path(std::string(dir.data(), static_cast<size_t>(dir.size())), last);
}

void Runtime::remove_import_path(const String &dir)
{
	m_state->modules.remove_import_path(std::string(dir.data(), static_cast<size_t>(dir.size())));
}

void Runtime::request_interrupt() noexcept { m_state->isolate.request_interrupt(); }

std::optional<int> Runtime::exit_requested() const noexcept
{
	auto &iso = m_state->isolate;
	return iso.exit_pending ? std::optional<int>(iso.exit_code) : std::nullopt;
}

void Runtime::set_redefinition_hook(std::function<void(const String &, const std::string &, const std::string &)> hook)
{
	m_state->isolate.set_redefinition_hook(std::move(hook));
}

void Runtime::set_yield_hook(std::function<void()> hook, int interval_ms)
{
	m_state->isolate.set_yield_hook(std::move(hook), interval_ms);
}

void Runtime::collect_garbage() { m_state->isolate.collector().collect(); }

intptr_t Runtime::gc_candidate_count() const
{
	return m_state->isolate.collector().candidate_count();
}

// --- calling script functions from C++ ---------------------------

Variant Runtime::call(const Variant &fn, const Variant *args, int nargs)
{
	Isolate &iso = m_state->isolate;
	Value callee = fn.value();
	if (!is_closure(callee) && !is_native(callee))
	{
		// A guard at the embedding boundary (not a script-raised error): carry the
		// message only, with a null error value, so a catcher that inspects just
		// e.message needs to release nothing.
		throw RuntimeError{String("[Type error] value is not callable"), 0, Value::make_null()};
	}

	// Stage the positional arguments as raw Values (borrowed; the call retains as needed).
	std::vector<Value> argv;
	argv.reserve(static_cast<size_t>(nargs));
	for (int i = 0; i < nargs; ++i)
		argv.push_back(args[i].value());

	// If a script is already running on this session, re-enter it (vm_call stages above
	// the live frame); otherwise we own the run and drive it from the empty stack. The
	// isolate/collector context and interrupt reset are ours to manage only in the
	// latter case — touching them mid-run would disturb the in-flight script.
	const bool owns_run = iso.frames.size() == 0;
	Isolate *prev = nullptr;
	CycleCollector *prev_cc = nullptr;
	if (owns_run)
	{
		prev = current_isolate();
		prev_cc = current_collector();
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
		iso.clear_interrupt();
		iso.exit_pending = false;
	}
	try
	{
		Value r = call_from_host(iso, callee, argv.data(), nargs);
		Variant out(r);
		if (r.is_cell())
			release(r.as_cell()); // drop the call's +1; `out` holds its own reference
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		return out;
	}
	catch (RuntimeError &e)
	{
		// When we own the run, clean up like State::run does (extract the structured
		// backtrace, then release the live stack and the in-flight error value, keeping
		// message/line) and restore the context. When re-entrant, leave everything for
		// the outer run()'s handler and just propagate.
		if (owns_run)
		{
			if (e.frames.empty())
				e.frames = extract_error_frames(e.error);
			iso.unwind_on_error();
			if (e.error.is_cell())
				release(e.error.as_cell());
			e.error = Value::make_null();
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
	catch (...)
	{
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
}

Variant Runtime::get_function(const char *name) const
{
	Symbol s = intern(name);
	GenericFunction *g = find_generic(s);
	if (!g || g->methods.size() == 0)
		return Variant(); // null: no such function
	return Variant(Value::make_cell(generic_function_value(s)));
}

std::vector<String> Runtime::global_names() const
{
	std::vector<String> names;
	for (Symbol name : m_state->modules.global_names())
		names.emplace_back(symbol_name(name));
	return names;
}

std::vector<std::pair<String, String>> Runtime::session_names() const
{
	const auto &slots = m_state->isolate.module_slots;
	std::vector<std::pair<String, String>> names;
	for (auto &e : m_state->shell.name_to_slot)
	{
		String type;
		if (e.second >= 0 && static_cast<intptr_t>(e.second) < slots.size())
			type = String(class_of_desc(deref(slots[e.second].value()))->name);
		names.emplace_back(String(symbol_name(Symbol(e.first))), std::move(type));
	}
	// The functions are not variables: they are those whose code was typed in the console.
	for_each_generic([](GenericFunction *g, void *ctx) {
		for (intptr_t i = 0; i < g->methods.size(); ++i)
		{
			const Proto *p = script_code(g->methods[i]);
			if (p && p->source_path.empty() && !p->is_method)
			{
				static_cast<std::vector<std::pair<String, String>> *>(ctx)->emplace_back(String(symbol_name(g->name)), String("Function"));
				break;
			}
		}
	}, &names);
	return names;
}

std::vector<std::pair<String, String>> Runtime::file_functions() const
{
	std::vector<std::pair<String, String>> functions;
	for_each_generic([](GenericFunction *g, void *ctx) {
		for (intptr_t i = 0; i < g->methods.size(); ++i)
		{
			const Proto *p = script_code(g->methods[i]);
			if (p && !p->source_path.empty() && !p->is_method)
				static_cast<std::vector<std::pair<String, String>> *>(ctx)->emplace_back(String(symbol_name(g->name)), String(p->source_path));
		}
	}, &functions);
	return functions;
}

std::vector<String> Runtime::find_modules(const String &dir) const
{
	std::vector<std::string> found;
	auto is_name = [](const std::string &s) {
		return !s.empty() && !std::isdigit(static_cast<unsigned char>(s[0]))
		    && std::all_of(s.begin(), s.end(), [](unsigned char c) { return c == '_' || c >= 0x80 || std::isalnum(c); });
	};
	for (const auto &d : m_state->modules.search_dirs(std::string(dir.data(), static_cast<size_t>(dir.size()))))
	{
		std::error_code error;
		for (fs::directory_iterator it(d, error), end; !error && it != end; it.increment(error))
		{
			std::error_code ignored;
			const fs::path &path = it->path();
			const bool is_module = path.extension() == ".phon" ? it->is_regular_file(ignored)
			                                                   : fs::is_regular_file(path / "initialize.phon", ignored);
			std::string name = path.extension() == ".phon" ? path.stem().string() : path.filename().string();
			if (is_module && is_name(name))
				found.push_back(std::move(name));
		}
	}
	std::sort(found.begin(), found.end());
	found.erase(std::unique(found.begin(), found.end()), found.end());
	return {found.begin(), found.end()};
}

String Runtime::module_path(const ModuleRef &module)
{
	return module.m_module ? String(module.m_module->path) : String();
}

String Runtime::find_module(const String &name, const String &dir) const
{
	return String(m_state->modules.resolve(std::string_view(name.data(), static_cast<size_t>(name.size())),
	                                       std::string(dir.data(), static_cast<size_t>(dir.size()))));
}

Variant Runtime::get_global(const char *name) const
{
	State &st = *m_state;
	int slot = st.modules.find_global(intern(name));
	if (slot < 0 || static_cast<intptr_t>(slot) >= st.isolate.module_slots.size())
		return Variant(); // null: not a global
	return st.isolate.module_slots[slot];
}

Variant Runtime::from_json(const String &text)
{
	// The parse allocates cells, so it needs the isolate/collector context — which it
	// owns only when no script is running on this session (same rule as call()). It
	// never re-enters the VM, so there are no frames to unwind on failure; all the
	// error path has to do is release the Error value raise() built and restore the
	// context, leaving the embedder a plain RuntimeError carrying the message.
	Isolate &iso = m_state->isolate;
	const bool owns_run = iso.frames.size() == 0;
	Isolate *prev = nullptr;
	CycleCollector *prev_cc = nullptr;
	if (owns_run)
	{
		prev = current_isolate();
		prev_cc = current_collector();
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
	}
	try
	{
		Variant out = json_parse(iso, text);
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		return out;
	}
	catch (RuntimeError &e)
	{
		if (owns_run)
		{
			if (e.error.is_cell())
				release(e.error.as_cell());
			e.error = Value::make_null();
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
	catch (...)
	{
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
}

String Runtime::to_json(const Variant &value)
{
	// Same bookkeeping as from_json().
	Isolate &iso = m_state->isolate;
	const bool owns_run = iso.frames.size() == 0;
	Isolate *prev = nullptr;
	CycleCollector *prev_cc = nullptr;
	if (owns_run)
	{
		prev = current_isolate();
		prev_cc = current_collector();
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
	}
	try
	{
		String out = json_text(iso, value);
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		return out;
	}
	catch (RuntimeError &e)
	{
		if (owns_run)
		{
			if (e.error.is_cell())
				release(e.error.as_cell());
			e.error = Value::make_null();
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
	catch (...)
	{
		if (owns_run)
		{
			set_current_isolate(prev);
			set_current_collector(prev_cc);
		}
		throw;
	}
}

// --- output redirection ------------------------------------------

void Runtime::set_output_hook(std::function<void(std::string_view)> hook)
{
	m_state->isolate.output_hook = std::move(hook);
}

void Runtime::set_error_output_hook(std::function<void(std::string_view)> hook)
{
	m_state->isolate.error_output_hook = std::move(hook);
}

void Runtime::set_clear_output_hook(std::function<void()> hook)
{
	m_state->isolate.clear_output_hook = std::move(hook);
}

void Runtime::set_thread_hook(std::function<void()> hook)
{
	m_state->isolate.set_thread_hook(std::move(hook));
}

void Runtime::service_threads()
{
	// As in a run: releasing a handle releases script values.
	Isolate *prev = current_isolate();
	CycleCollector *prev_cc = current_collector();
	set_current_isolate(&m_state->isolate);
	set_current_collector(&m_state->isolate.collector());
	m_state->isolate.service_threads();
	set_current_isolate(prev);
	set_current_collector(prev_cc);
}

std::function<void(std::string_view)> Runtime::output_hook() const
{
	return m_state->isolate.output_hook;
}

std::function<void(std::string_view)> Runtime::error_output_hook() const
{
	return m_state->isolate.error_output_hook;
}

std::function<void()> Runtime::clear_output_hook() const
{
	return m_state->isolate.clear_output_hook;
}

void Runtime::print(std::string_view text) { m_state->isolate.write_output(text); }

void Runtime::printf(const char *fmt, ...)
{
	char stack_buf[1024];
	va_list ap;
	va_start(ap, fmt);
	va_list ap2;
	va_copy(ap2, ap);
	int n = std::vsnprintf(stack_buf, sizeof(stack_buf), fmt, ap);
	va_end(ap);
	if (n < 0)
	{
		va_end(ap2);
		return;
	}
	if (static_cast<size_t>(n) < sizeof(stack_buf))
	{
		va_end(ap2);
		print(std::string_view(stack_buf, static_cast<size_t>(n)));
		return;
	}
	std::string big(static_cast<size_t>(n), '\0');
	std::vsnprintf(big.data(), big.size() + 1, fmt, ap2);
	va_end(ap2);
	print(big);
}
void Runtime::print_error(std::string_view text) { m_state->isolate.write_error_output(text); }
void Runtime::clear_output() { m_state->isolate.clear_output(); }

Variant do_string(const String &src)
{
	Runtime rt; // one-shot: a fresh session, discarded on return
	return rt.do_string(src);
}

std::string disassemble_source(const String &src)
{
	init_runtime();
	ModuleNamespace ns;
	CompiledModule cm;
	compile_source(src, ns, cm);
	return disassemble(*cm.main);
}

} // namespace phonometrica
