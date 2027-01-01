// Phonometrica engine — spawn: run a function on a fresh Isolate + OS thread (§13).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// `spawn f(args…)` launches `f` with transferred copies of its arguments on a brand-new
// Isolate (fresh heap, its own collector) running on a dedicated OS thread. The worker is
// asynchronous: the spawning Isolate owns the returned thread handle and joins every
// worker when it is torn down (structured concurrency). Workers coordinate with the rest
// of the program through channels (the design sample), which is the intended pattern.
//
// The SPAWN opcode calls `vm_spawn` (declared in vm/interpreter.hpp as a seam and defined
// here, mirroring the cc_* collector seams) — vm sits below concurrency, so the
// dependency is inverted through that declaration. `var t = spawn f(x)` gives the handle
// to the script, and `wait(t)` returns the result of the function, or raises the error that
// ended it. An error that no `wait` raises is displayed by the Isolate that started the
// thread (Isolate::service_threads).

#ifndef PHON_CONCURRENCY_SPAWN_HPP
#define PHON_CONCURRENCY_SPAWN_HPP

#include <phon/engine/core/value.hpp>

namespace phonometrica {

class Isolate;
struct NativeCell;
struct Class;

// Register the Thread reference class (idempotent; called by init_runtime()).
void register_thread_class();
Class *thread_class() noexcept;

// wait(handle): block until the worker finishes; raise the error that ended it, or return
// a copy of its result.
Value builtin_wait(Isolate &iso, NativeCell *, Value *args, int argc);

} // namespace phonometrica

#endif // PHON_CONCURRENCY_SPAWN_HPP
