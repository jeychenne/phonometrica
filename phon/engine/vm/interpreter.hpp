// Phonometrica engine — the bytecode interpreter (architecture §10.3).
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// A register machine over the Isolate's stack. M4 uses a switch-dispatch loop
// (computed-goto threading is an M8 performance concern, recorded in DEVIATIONS);
// each opcode body is a self-contained unit so the door to a copy-and-patch JIT
// stays open. Register reference counting is manual (design §3.1): every write
// releases the previous occupant and retains the new one; frames release their
// registers on return. Refcount elision on borrowed locals is an M8 optimization.

#ifndef PHON_VM_INTERPRETER_HPP
#define PHON_VM_INTERPRETER_HPP

#include <phon/engine/core/value.hpp>
#include <phon/engine/types/string.hpp>

#include <string>

namespace phonometrica {

class Isolate;
struct ClosureCell;

// Execute `main` (a closure over a module Proto) to completion on `iso`, returning
// the module result with one reference the caller adopts. Throws RuntimeError on a
// script-level error (division by zero, bad type, arity mismatch, …).
Value execute(Isolate &iso, ClosureCell *main);

// True if `f` is a function whose code is gone or about to go: a script function declared in a file whose path starts
// with `dir_prefix` (a folder being unloaded), or a named function that no longer has any definition. Used to
// disconnect the event handlers of an unloaded plugin.
bool is_unloaded_function(Value f, const std::string &dir_prefix);

// Run a callable (closure or native) with `argc` arguments to completion on a *fresh*
// Isolate that has no frames yet — the entry point a spawned worker thread uses to run
// its target function (architecture §13). Sets up a root frame at the base of the stack.
// The args are borrowed (retained into the frame as needed); the result carries +1.
// Throws RuntimeError on an uncaught worker error.
Value run_callable(Isolate &iso, Value callee, Value *args, int argc);

// Call `callee`(args) on `iso` from the embedding boundary (Runtime::call, roadmap E1),
// transparently choosing the fresh-stack path when `iso` has no live frame or the
// re-entrant path (staging above the caller's registers) when a script is already
// running on it. The args are borrowed; the result carries +1. Throws RuntimeError on
// an uncaught error.
Value call_from_host(Isolate &iso, Value callee, Value *args, int argc);

// Spawn seam (architecture §1: concurrency provides thread entry, vm calls it). Launches
// `callee`(transferred `args`) on a fresh Isolate + OS thread and returns a thread-handle
// cell (+1) joinable via `wait`. Declared here so the SPAWN opcode can call it; DEFINED in
// concurrency/spawn.cpp (like the cc_* collector seams). Raises through `iso` if `callee`
// captures upvalues or an argument is not sendable.
Cell *vm_spawn(Isolate &iso, Value callee, Value *args, int nargs, int line);

// The same seam for the threads that an Isolate owns (Isolate::service_threads).
// Whether the thread has ended.
bool vm_thread_finished(Cell *handle) noexcept;
// Join the thread, which blocks if it is running.
void vm_thread_join(Cell *handle);
// The error that ended the thread, if no `wait` raised it and it was not taken yet: true, with
// the text to display. `take` marks it as displayed.
bool vm_thread_error(Cell *handle, bool take, std::string &text);

// Stringify a value the way `&`, print, and interpolation do. The Isolate overload
// dispatches a user-class `to_string` method (design §12); the plain overload is the
// builtin representation only (no script dispatch), for contexts without an Isolate.
//
// A value nested more than 1000 levels deep is not written whole: the plain overload, which the host uses to show a
// value, writes "..." in place of the deeper levels; the Isolate overload and stringify_builtin raise an error of the
// script. stringify_builtin is the builtin representation for a function of the library (join, write_lines).
String stringify(Value v);
String stringify(Isolate &iso, Value v);
String stringify_builtin(Isolate &iso, Value v);

// Before a worker thread starts: resolve the classes that type the parameters of `p`, since the worker has no access to
// the module variables that hold them. Only what the slots of `iso` can tell is updated.
struct Proto;
void pin_param_classes(Isolate &iso, Proto *p);

// The public function that `v` stands for when a named function is used as a value, or null.
struct GenericFunction;
GenericFunction *named_function(Value v);

} // namespace phonometrica

#endif // PHON_VM_INTERPRETER_HPP
