// Phonometrica engine — spawn implementation (§13).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/concurrency/spawn.hpp>

#include <phon/engine/concurrency/module_snapshot.hpp>
#include <phon/engine/concurrency/transfer.hpp>
#include <phon/engine/core/cell.hpp>
#include <phon/engine/object/generic.hpp> // dispatch_enter_thread/exit (memo concurrency guard)
#include <phon/engine/core/cycle_collector.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/engine/vm/interpreter.hpp>
#include <phon/engine/vm/isolate.hpp>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

namespace phonometrica {

namespace {

// The worker thread and its result. `result`, `errored` and the texts are written by the
// worker before it sets `done`, and read by the spawner once it has seen `done` or joined,
// which provides the happens-before edge. `callee` is the function that the worker runs,
// with a reference that is released at finalize: a closure of its own for a script function,
// the cell of a built-in one, whose count is atomic (see vm_spawn).
struct ThreadState
{
	std::thread thr;
	Value callee = Value::make_null();
	Vector<Variant> slots; // the worker's copy of the module values, until it takes it
	std::shared_ptr<const ThreadModuleInfo> module;
	uint64_t random_key = 0; // the seed of its random numbers
	Isolate *parent = nullptr; // joins the thread before it is destroyed
	Value result = Value::make_null(); // a copy that belongs to the spawner (+1)
	std::string result_type; // the type of a result that cannot be sent
	bool errored = false;
	bool seen = false; // the error was raised by `wait`, or displayed (spawner only)
	std::string error_msg;
	int error_line = 0;

	std::mutex mtx;
	std::condition_variable ended;
	bool done = false; // under `mtx`
};

struct ThreadCell
{
	Cell header;
	ThreadState *state;
};

Class *g_thread = nullptr;

PHON_FORCE_INLINE ThreadState *state_of(Cell *c) noexcept
{
	return reinterpret_cast<ThreadCell *>(c)->state;
}

bool is_thread_handle(Value v) noexcept
{
	return v.is_cell() && g_thread && v.as_cell()->class_id() == g_thread->id;
}

void thread_finalize(Cell *c)
{
	// The Isolate holds a reference until the thread has ended and its error is displayed
	// (service_threads), so this does not block.
	ThreadState *st = state_of(c);
	if (st->thr.joinable())
		st->thr.join();
	if (st->result.is_cell())
		release(st->result.as_cell());
	// The reference on the callee (vm_spawn). The thread has been joined, and no other thread
	// knows the closure of a script function, so this is its last reference.
	if (st->callee.is_cell())
		release(st->callee.as_cell());
	delete st;
}

// The worker thread's entry: a fresh Isolate runs `callee`(args) to completion. `args`
// are the transferred copies (each +1), owned and released here.
void run_worker(Value callee, Value *args, int nargs, ThreadState *st)
{
	Isolate iso;
	iso.forward_output_to(*st->parent);
	iso.seed_random(st->random_key);
	set_current_isolate(&iso);
	set_current_collector(&iso.collector());
	// Mark dispatch as multi-threaded for this worker's lifetime, so the shared per-
	// generic memo is bypassed while more than the main thread may dispatch (§13).
	dispatch_enter_thread();
	install_module_snapshot(iso, std::move(st->slots), std::move(st->module));
	try
	{
		Value r = run_callable(iso, callee, args, nargs);
		// Only `wait` reads the result: one that cannot be sent is not an error by itself.
		if (const Class *k = try_transfer_across_threads(iso, r, st->result))
			st->result_type = k->name;
		if (r.is_cell())
			release(r.as_cell());
	}
	catch (RuntimeError &e)
	{
		st->errored = true;
		st->error_msg.assign(e.message.data(), static_cast<size_t>(e.message.size()));
		st->error_line = e.line;
		if (e.error.is_cell())
			release(e.error.as_cell());
		iso.unwind_on_error();
	}
	catch (...)
	{
		st->errored = true;
		st->error_msg = "[Runtime error] unknown error in spawned thread";
	}
	for (int i = 0; i < nargs; ++i)
		if (args[i].is_cell())
			release(args[i].as_cell());
	delete[] args;
	dispatch_exit_thread();
	set_current_collector(nullptr);
	set_current_isolate(nullptr);
	// iso destructs here: releases its own heap, joins any threads *it* spawned.
}

void worker_main(Value callee, Value *args, int nargs, ThreadState *st)
{
	run_worker(callee, args, nargs, st);
	{
		std::lock_guard<std::mutex> lock(st->mtx);
		st->done = true;
		st->ended.notify_all();
	}
	st->parent->post_thread_end();
}

} // namespace

void register_thread_class()
{
	if (g_thread)
		return;
	// CLASS_BUILTIN, so that `x is Thread` and `x as Thread` work; without a factory, only
	// `spawn` makes one. Acyclic: a handle is confined to the spawner, and its result is a
	// transferred copy, made of values.
	g_thread = add_class("Thread", get_class(CID_OBJECT), CLASS_BUILTIN | CLASS_REF | CLASS_ACYCLIC);
	g_thread->finalize = &thread_finalize;
}

Class *thread_class() noexcept { return g_thread; }

Value builtin_wait(Isolate &iso, NativeCell *, Value *args, int argc)
{
	(void) argc;
	if (!is_thread_handle(args[0]))
		iso.raise(String("[Type error] 'wait' expects a Thread, the value of 'spawn'"), 0);
	ThreadState *st = state_of(args[0].as_cell());
	for (;;)
	{
		{
			std::unique_lock<std::mutex> lock(st->mtx);
			if (st->ended.wait_for(lock, std::chrono::milliseconds(20), [st] { return st->done; }))
				break;
		}
		iso.idle();
	}
	iso.service_posts(); // the thread's output comes before that of the lines that follow
	if (st->errored)
	{
		st->seen = true;
		iso.raise(String(st->error_msg), 0); // on the waiter
	}
	if (!st->result_type.empty())
		iso.raise(String("[Type error] the result of the function is of type '") + String(st->result_type).view() +
		              "', which cannot be sent from a thread to another",
		          0);
	if (st->result.is_cell())
		retain(st->result.as_cell());
	return st->result;
}

bool vm_thread_finished(Cell *handle) noexcept
{
	ThreadState *st = state_of(handle);
	std::lock_guard<std::mutex> lock(st->mtx);
	return st->done;
}

void vm_thread_join(Cell *handle)
{
	ThreadState *st = state_of(handle);
	if (st->thr.joinable())
		st->thr.join();
}

bool vm_thread_error(Cell *handle, bool take, std::string &text)
{
	ThreadState *st = state_of(handle); // it has ended
	if (!st->errored || st->seen)
		return false;
	if (take)
	{
		st->seen = true;
		text = "Error in a thread";
		if (is_closure(st->callee))
			if (Symbol name = reinterpret_cast<ClosureCell *>(st->callee.as_cell())->proto->name; name != NO_SYMBOL)
				text += " (function '" + std::string(symbol_name(name)) + "', line " + std::to_string(st->error_line) + ")";
		text += ": " + st->error_msg + "\n";
	}
	return true;
}

Cell *vm_spawn(Isolate &iso, Value callee, Value *args, int nargs, int line)
{
	// A capturing closure would share its upvalue boxes (mutable, non-atomic) across
	// threads; only a top-level function (no upvalues) or a native may be spawned.
	if (is_closure(callee))
	{
		auto *cl = reinterpret_cast<ClosureCell *>(callee.as_cell());
		if (cl->nupvals != 0)
			iso.raise(String("[Type error] cannot spawn a function that captures variables"), line);
	}
	else if (!is_native(callee))
	{
		iso.raise(String("[Type error] spawn target is not callable"), line);
	}

	// Freeze every constant the worker could touch, so its shared refcounts use the atomic
	// path: the worker (and any sibling worker, or the main thread) may LOADK-retain the
	// same constant concurrently, and a non-frozen cell's refcount is a relaxed load+store
	// that loses updates under contention (a use-after-free). Same guard parallel_map uses.
	// The snapshot does it, and finds the module values the worker needs a copy of.
	ModuleSnapshot snapshot(iso, callee);

	// Transfer the arguments on THIS (the spawner's) thread. May raise on a non-sendable
	// payload; clean up whatever was already transferred before propagating.
	Value *targs = nargs > 0 ? new Value[static_cast<size_t>(nargs)] : nullptr;
	int built = 0;
	try
	{
		for (int i = 0; i < nargs; ++i)
		{
			targs[i] = transfer_across_threads(iso, args[i]);
			++built;
		}
	}
	catch (...)
	{
		for (int i = 0; i < built; ++i)
			if (targs[i].is_cell())
				release(targs[i].as_cell());
		delete[] targs;
		throw;
	}

	// Keep the callee alive for the worker. The function values of the table of functions are
	// shared by all the threads, and any of them may start the same function at the same time,
	// so the worker cannot hold a reference to the closure of a script function: its count is
	// not atomic, and two threads that change it together lose a reference (the closure is
	// then freed while the table still names it). The worker gets a closure of its own instead,
	// as it does for the local functions of the module (ModuleSnapshot::copy): without captured
	// variables, a closure is its prototype alone. The count of a built-in function is atomic
	// (make_native).
	if (is_closure(callee))
		callee = Value::make_cell(
		    reinterpret_cast<Cell *>(make_closure(reinterpret_cast<ClosureCell *>(callee.as_cell())->proto)));
	else
		retain(callee.as_cell());

	auto *st = new ThreadState();
	st->parent = &iso;
	st->random_key = iso.random().bits();
	st->callee = callee;
	st->slots = snapshot.copy();
	st->module = snapshot.info();

	Cell *c = cell_alloc(g_thread->id, static_cast<intptr_t>(sizeof(ThreadCell)));
	reinterpret_cast<ThreadCell *>(c)->state = st;

	st->thr = std::thread(worker_main, callee, targs, nargs, st);
	return c; // +1
}

} // namespace phonometrica
