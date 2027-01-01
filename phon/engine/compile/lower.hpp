// Phonometrica engine — lowering: AST -> bytecode (architecture §9.2).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A single pass over the AST that resolves lexical scope, allocates registers for
// locals, analyses upvalue captures for closures, folds a few constants, and emits
// specialized opcodes. The module top level and every function become a Proto; the
// module also gets a namespace (design §11): top-level var/const/function bindings
// are slot-indexed (GET_MODULE/SET_MODULE), function locals are registers.
//
// Semantic errors (unresolved names, features not yet implemented) throw
// SyntaxError with a `[…]` message and the offending node's position, so the
// embedding layer renders them exactly like scanner/parser errors.

#ifndef PHON_COMPILE_LOWER_HPP
#define PHON_COMPILE_LOWER_HPP

#include <phon/engine/compile/ast.hpp>
#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/core/flat_hash_map.hpp>
#include <phon/engine/core/flat_hash_set.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/vm/proto.hpp>

#include <memory>
#include <string>
#include <vector>

namespace phonometrica {

// An error of a chunk that is compiled only to be checked (CompileEnv::errors).
struct CompileDiagnostic
{
	SyntaxError error;
	std::string suggestion;       // for an unknown name: the closest name that is known, or an empty string
	bool undeclared = false;      // an assignment to a name that was never declared: `var` is probably missing
	std::string module_file;      // for an import, the file that does not compile, and its line
	intptr_t module_line = 0;
};

// A module's persistent namespace: the name->slot map plus the slot count (design
// §11). A REPL/editor session keeps one of these across runs so that a binding
// declared in one chunk resolves to the same slot in the next; new declarations
// append slots and existing indices never move.
//
// With multiple modules (design §11 imports) the slot indices are **session-global**:
// every module draws its slots from one shared allocator, so `M.x` from an importer is
// just a GET_MODULE of x's slot in the isolate's single, shared slot vector. `exported`
// records which top-level names are public (everything not declared `local`), so an
// importer can reach `M.x` but not `M`'s privates.
struct ModuleNamespace
{
	FlatHashMap<uint32_t, int> name_to_slot; // Symbol id -> session-global slot index
	FlatHashSet<uint32_t> exported;          // Symbol ids visible to importers
	FlatHashSet<uint32_t> constants;         // Symbol ids of `const` bindings (never reassigned)
	FlatHashSet<uint32_t> classes;           // Symbol ids bound to a class, so that a later chunk of the session
	                                         // can create instances, annotate with it and derive from it
	int num_slots = 0;                       // high-water slot count (session-global)
};

// The abstract seam the lowerer uses to pull in `import`ed modules during compilation:
// the Runtime implements it (resolve the file, compile it once, cache the result) and
// hands out the session-global module slots so bindings never collide across modules.
struct LoadedModule;
struct ModuleLoader
{
	virtual ~ModuleLoader() = default;

	// Resolve + compile (once, cached) the module named `name` as seen from the importing
	// file's directory `from_dir`. Returns the cached module. Throws SyntaxError if the
	// module cannot be found or fails to compile.
	// `extra_dirs` (may be null) are searched after `from_dir`, before the session's search path.
	virtual LoadedModule *load(Symbol name, const std::string &from_dir,
	                           const std::vector<std::string> *extra_dirs = nullptr) = 0;

	// Hand out the next session-global module slot (shared across all modules).
	virtual int alloc_slot(Symbol name) = 0; // the name is kept for the errors

	// The isolate-global namespace (design §11): `global var` bindings and values the
	// embedder injects with Runtime::add_global. Globals live in the same shared slot
	// vector as module bindings (access is plain GET/SET_MODULE), but their name→slot
	// map is session-wide, so a global declared by one module resolves from every
	// later-compiled module. The defaults keep loaders that provide no global
	// namespace working: `global var` then falls back to a module binding.
	virtual int find_global(Symbol name) { (void) name; return -1; }    // -1: not a global
	// `owner` is the file that declares it ("" for the console): the loader can drop the globals of
	// files that are unloaded or edited.
	virtual int declare_global(Symbol name, const std::string &owner) { (void) name; (void) owner; return -1; } // find-or-create
	// Whether a global was declared `global const`, so that no module can reassign it.
	virtual void set_global_const(Symbol name, bool is_const) { (void) name; (void) is_const; }
	virtual bool is_global_const(Symbol name) { (void) name; return false; }
};

// The result of compiling one chunk: the top-level Proto (owns its nested
// prototypes). `num_slots` is the total namespace size after this chunk (so the
// Isolate can size/grow its module-slot vector to match).
struct CompiledModule
{
	std::unique_ptr<Proto> main;
	int num_slots = 0;
};

// A module the loader has compiled and cached: its namespace (public vars/consts/classes
// as session-global slots), the public generic-function names it contributes (so an
// importer can call them bare — functions live in the shared dispatch table, design §6),
// its top-level Proto, and whether that top-level has run yet this session.
struct LoadedModule
{
	std::string path;                // canonical path (the cache key)
	std::string dir;                 // directory, for resolving this module's own imports
	ModuleNamespace ns;           // vars/consts/classes: name -> session-global slot
	Vector<uint32_t> functions;   // public function/method names (global generics)
	FlatHashSet<uint32_t> classes;   // public class names (subset of ns.exported)
	std::unique_ptr<Proto> main;  // top-level code
	bool has_run = false;         // its top-level statements have executed
	Vector<LoadedModule *> deps;  // the modules it imports (set by the loader)
	int64_t file_time = 0;        // the file's modification time and size when it was compiled, so that
	int64_t file_size = -1;       // the loader can tell when it has been edited since (set by the loader)
	bool has_debug = false;       // it has `debug` statements, which were compiled if `debug` is true: the loader compiles
	bool debug = false;           // it again in the other mode (set by the loader)
};

// Compile a parsed chunk (the top-level StatementList from Parser::parse()) against
// the persistent namespace `ns`, appending any new bindings to it. `loader` (may be null
// for one-shot compiles that forbid `import`) resolves imported modules and allocates the
// session-global slots; `dir` is the importing file's directory. On return, `imports`
// lists the modules this chunk imported (dependency order) and `public_functions` the
// non-`local` top-level function/method names it defines.
struct CompileEnv
{
	ModuleLoader *loader = nullptr;
	std::string dir;                    // importing module's directory ("" for <string>)
	std::string path;                   // the chunk's file ("" for <string>): owner of its `global var`s
	std::vector<std::string> search_dirs; // more directories where its imports are looked for, after `dir`
	bool interactive = false;           // REPL leniencies (design §11): bare assignment
	                                    // to an unresolved name auto-declares a binding
	bool debug = false;                 // debug mode: the `debug` statements are compiled (Runtime::set_debug)
	Vector<LoadedModule *> context;     // in: modules imported implicitly, as if the chunk began
	                                    // with `import M for *` (a plugin's module, seen by the
	                                    // plugin's scripts). They must already have run.
	Vector<LoadedModule *> imports;     // out: modules imported (in encounter order)
	Vector<uint32_t> public_functions;  // out: this module's public generic names
	Vector<uint32_t> public_classes;    // out: this module's public class names
	bool has_debug = false;             // out: the chunk has `debug` statements, compiled or not
	std::vector<CompileDiagnostic> *errors = nullptr; // when set, the chunk is only checked: all its errors are added
	                                    // to this list instead of the first being thrown, and the code is not usable
	bool names_lost = false;            // with `errors`: an import could not be read, so that a name that seems to be
	                                    // undeclared may come from it: these errors are left out
};

void compile_module(Ast *module_ast, ModuleNamespace &ns, CompiledModule &out,
                    CompileEnv *env = nullptr);

// Convenience for one-shot compilation against a fresh (throwaway) namespace.
void compile_module(Ast *module_ast, CompiledModule &out);

} // namespace phonometrica

#endif // PHON_COMPILE_LOWER_HPP
