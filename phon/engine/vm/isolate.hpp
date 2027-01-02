// Phonometrica engine — Isolate: per-thread execution state (architecture §10.1).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// One Isolate per script thread owns the register stack, the call-frame vector,
// the open-upvalue list, the module namespace, and the current error. Compiled
// Protos are immutable and shared; everything mutable lives here (§10.4).
// A thread-local "current" Isolate lets upvalue finalizers and
// native callbacks find their thread without passing a pointer everywhere.

#ifndef PHON_VM_ISOLATE_HPP
#define PHON_VM_ISOLATE_HPP

#include <phon/engine/base/random_stream.hpp>
#include <phon/engine/core/flat_hash_map.hpp>
#include <phon/engine/core/small_vector.hpp>
#include <phon/engine/core/value.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/core/cycle_collector.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/engine/vm/opcode.hpp>
#include <phon/engine/vm/proto.hpp>

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace phonometrica {

class List; // types/list.hpp (backtrace_frames returns one)

struct Class;
struct GenericFunction;
class Debugger; // vm/debugger.hpp

// One inline-cache slot for a CALLG site (architecture §10.4). Monomorphic:
// caches the last argument-class tuple and the method it resolved to, guarded by
// the type/generic epochs so it self-invalidates when the hierarchy or method set
// changes. `key == kICEmpty` marks a cold slot.
struct ICEntry
{
	uint64_t key;
	void *callable; // resolved Callable cell (ClosureCell* / NativeCell*)
	uint32_t type_epoch;
	uint32_t generic_epoch;
	// The resolved GenericFunction for this call site. A site's callee symbol is a
	// compile-time constant and generics are never deleted, so once populated this is
	// stable — it lets CALLG skip the by-name registry lookup on every call.
	GenericFunction *generic = nullptr;
};

inline constexpr uint64_t kICEmpty = ~uint64_t(0);

// One frame of a script backtrace in plain host data (no engine cells), so an
// embedder can render a trace from a caught RuntimeError after the engine has
// dropped the in-flight error value. Innermost frame first. Mirrors one entry of
// the Error value's `frames` field ({function, line, file} — Isolate::
// backtrace_frames).
struct ErrorFrame
{
	std::string function; // "<module>" for top-level chunks
	std::string file;     // empty for in-memory chunks (do_string)
	int line = 0;
};

// A script error in flight (architecture §10.5). It carries the thrown `Error`
// value (an instance of Error or a subclass); `message`/`line` mirror the error's
// message and its origin line for the embedding boundary and diagnostics. The VM's
// per-Isolate handler stack catches it at a `try`; if none applies it propagates as
// this C++ exception to the `do_string` boundary. `error` holds one reference the
// catcher adopts. At the embedding boundary (State::run / Runtime::call), the
// engine releases `error` and copies its `frames` field into `frames` below, so
// the host sees the structured backtrace without touching engine cells.
struct RuntimeError : std::exception
{
	String message;
	int line = 0;
	Value error = Value::make_null();
	std::vector<ErrorFrame> frames;

	// Derives from std::exception so an embedder's catch-all
	// (`catch (std::exception &)`) catches an uncaught script error instead of letting
	// it reach std::terminate. `what()` returns the message bytes; the copy is built
	// here (the error path is rare) so what() stays trivially noexcept and the pointer
	// stays valid for the exception's lifetime.
	RuntimeError(String msg, int ln, Value err = Value::make_null())
	    : message(std::move(msg)), line(ln), error(err),
	      m_what(message.data(), static_cast<size_t>(message.size()))
	{
	}

	const char *what() const noexcept override { return m_what.c_str(); }

private:
	std::string m_what;
};

// Create an Error instance carrying `message` (refcount 1). Used by `raise` and the
// embedding layer to build the thrown value for a builtin error.
Cell *make_error(const String &message);

// Capture the current backtrace into an Error's `trace` field (slot 1) if it has
// none yet, so a re-thrown error keeps its original origin (`top_line` is the
// raise/throw line).
void capture_error_trace(Isolate &iso, Cell *err, int top_line);

// Read an in-flight error value's `frames` field (slot 2) into plain host data.
// Empty when the value is not an Error instance or carries no frames. Used by the
// embedding boundary to populate RuntimeError::frames before releasing the value.
std::vector<ErrorFrame> extract_error_frames(Value err);

// One journaled generic-method registration (design §11 registration journal).
// The Isolate holds the +1 reference to the closure supplying the method's code;
// retracting the journal removes the method and releases the closure, restoring
// the process-global generics to their pre-run state. This is what keeps reloaded
// modules — and independent unit-test runs — from polluting each other now that
// named functions are generic methods rather than module bindings.
struct MethodRegistration
{
	GenericFunction *g = nullptr;
	SmallVector<Class *, 4> sig;
	bool is_vararg = false;
	Cell *closure = nullptr; // owned (+1)
	void *previous = nullptr; // the code this registration replaced (same signature), or null if it added a method
};

// One activation record. `cl`/`base` drive execution of this frame; `ret_ip`/
// `ret_slot` say where the caller resumes and receives the result.
struct CallFrame
{
	ClosureCell *cl = nullptr;
	Value *base = nullptr;
	const Instruction *ret_ip = nullptr;
	Value *ret_slot = nullptr;
};

// What a worker thread knows about the module variables of the spawner, for its errors.
struct ThreadModuleInfo
{
	std::vector<Symbol> names;                          // by slot
	std::unordered_map<uint32_t, std::string> reasons;  // the slots that could not be copied
};

class Isolate final
{
public:
	Isolate();
	~Isolate();

	Isolate(const Isolate &) = delete;
	Isolate &operator=(const Isolate &) = delete;

	Value *stack() noexcept { return m_stack.get(); }
	intptr_t stack_capacity() const noexcept { return m_stack_cap; }

	// The thread's cycle collector (architecture §8.2). Installed as the current
	// collector for this Isolate's lifetime; the interpreter pokes it at safepoints.
	CycleCollector &collector() noexcept { return m_collector; }

	Vector<CallFrame> frames;

	// The debugger of the session, during a run that has one (see vm/debugger.hpp).
	Debugger *debugger = nullptr;

	// Active `try` handlers (design §12 / architecture §10.5). `PUSHTRY` records where
	// to resume — the frame depth to unwind to, the frame base, the catch-dispatch ip,
	// and the register that receives the thrown error — and a raise walks these to
	// find the innermost applicable handler.
	struct Handler
	{
		intptr_t frame_depth;         // frames.size() when the try was entered
		Value *base;                  // the try frame's register base
		const Instruction *land_ip;   // catch-dispatch code
		int err_reg;                  // register that receives the error
	};
	Vector<Handler> handlers;

	// Module namespace: slot-indexed bindings (design §11). Variant retains cells,
	// keeping module-level functions/values alive for the module's lifetime.
	Vector<Variant> module_slots;

	// The names of the slots, maintained by the Runtime, for the errors of the threads.
	std::vector<Symbol> slot_names;

	// Set in the Isolate of a worker thread, whose module slots are copies held in boxes
	// (concurrency/module_snapshot.hpp).
	std::shared_ptr<const ThreadModuleInfo> thread_module;

	// The file whose code is currently executing, innermost last (host-side paths,
	// maintained by the Runtime around each chunk/module top-level run). Backs the
	// get_script_path() builtin; empty entries mark path-less <string> chunks.
	std::vector<std::string> script_paths;

	// The source line of the script call currently invoking a native, stamped by the
	// interpreter at each native invocation. `raise(msg, 0)` — the way natives raise,
	// having no line of their own — substitutes it, so a native error reports the
	// script call site rather than "line 0".
	int native_call_line = 0;

	// A comparison (`==`, `!=`, or a function that looks for a value, such as find) went beyond
	// MAX_COMPARISON_DEPTH levels of nesting (object/value_ops.hpp): its result is not that of a
	// comparison of the contents. The interpreter raises an error where it sees the mark: after
	// the comparison, or after the built-in function that made it.
	bool comparison_too_deep = false;

	// --- output redirection (embedding) ------------------------------
	//
	// Redirectable sinks for script/host output, which the GUI console replaces
	// (phon/gui/console.cpp).
	// Null by default: write_output goes to stdout and write_error_output to stderr, so
	// a headless run prints normally. The GUI installs hooks (Runtime::set_output_hook /
	// set_error_output_hook / set_clear_output_hook) so `print`, error-styled output, and
	// console-clear land in its panel instead. The `print` builtin and the host-side
	// Runtime::print/print_error/clear_output all funnel through these, so one set of
	// hooks covers script and C++ output alike. Text arrives already formatted (print
	// keeps its trailing newline).
	std::function<void(std::string_view)> output_hook;
	std::function<void(std::string_view)> error_output_hook;
	std::function<void()> clear_output_hook;

	// Whether this Isolate runs a thread of a script. Its output hooks then post to the
	// Isolate that started it.
	bool is_worker = false;
	void forward_output_to(Isolate &parent);

	// Route formatted text to the installed sink, or to stdout/stderr when none is set.
	void write_output(std::string_view s);
	void write_error_output(std::string_view s);
	void clear_output();

	// --- open upvalues (shared while their register is live) ---

	UpvalueCell *find_or_make_open_upvalue(Value *slot);
	void close_upvalues(Value *from); // close every open upvalue at slot >= from
	void unlink_open_upvalue(UpvalueCell *uv) noexcept; // called by the finalizer

	// --- inline caches (per-Proto, isolate-local; chunks stay immutable §10.4) ---

	// The IC base offset for `p`, assigning a fresh block of p->num_ic slots on
	// first execution. CALLG at relative slot r uses ics[ic_base(p) + r].
	int ic_base(Proto *p);
	Vector<ICEntry> ics;

	// --- registration journal (design §11) ---

	// Record a method this run added to a generic. Takes ownership of the closure's
	// +1 reference (the caller must not release it).
	// `previous` is the code the registration replaced (method_code before add_method).
	void record_method(GenericFunction *g, SmallVector<Class *, 4> sig, bool is_vararg, Cell *closure,
	                   void *previous);

	// Called by record_method when a file redefines a function (same name and parameter types) that another file defined
	// in this isolate. `function` is its name with its types, e.g. "scale(Array, Number)". The hook runs in the middle of
	// a script: it must not run scripts on this isolate nor throw. A null hook removes it.
	using RedefinitionHook = std::function<void(const String &function, const std::string &old_file, const std::string &new_file)>;
	void set_redefinition_hook(RedefinitionHook hook) { m_redefinition_hook = std::move(hook); }

	// Undo every journaled registration: remove the methods (or restore the code they
	// replaced) and release the closures. Called by the destructor.
	void retract_journal() noexcept;

	// Undo the journaled registrations whose closure satisfies `pred` (e.g. the code
	// of every file in a plugin's folder), newest first, keeping the others. A method
	// whose current code is a retracted closure gets back the code it replaced (a
	// builtin, or a surviving registration), or is removed if it replaced nothing.
	// Returns the number of registrations retracted.
	intptr_t retract_methods(const std::function<bool(Cell *closure)> &pred);

	// Take ownership of a cell (its current +1) for the Isolate's lifetime; released
	// on teardown. Used for accessor closures held only by a Class's field layout.
	void keep_alive(Cell *c);

	// --- user classes (design §11 journal: "registered classes are marked dead") ---

	// Record a user class registered by the code of `file` (DEFCLASS).
	void record_class(Class *c, const std::string &file);

	// Call `fn` on each user class of this isolate.
	template<class F>
	void for_each_class(F fn) const
	{
		for (auto &entry : m_classes)
			fn(entry.first);
	}

	// Retire the user classes registered by the files that satisfy `pred` (CLASS_RETIRED).
	void retire_classes(const std::function<bool(const std::string &file)> &pred);

	// The file of a retired class, or null if `c` is not a retired user class of this isolate.
	const std::string *retired_class_file(const Class *c) const;

	// Adopt a spawned thread handle (its +1): the Isolate owns it so the worker runs
	// asynchronously past the `spawn` statement, and every spawned worker is joined when
	// the Isolate is torn down (structured concurrency — architecture §13). Called by the
	// SPAWN opcode.
	void adopt_thread(Cell *handle);

	// --- messages from the threads that this Isolate started ---
	//
	// The output hooks belong to this Isolate's thread (the GUI's draw in a window), so a
	// worker never calls them: it posts its text here, and this Isolate writes it at the
	// next safepoint, while it waits for a thread, or at the end of the run.

	// Called by a worker: text to write (to the error output if `is_error`).
	void post_output(std::string_view text, bool is_error);
	// Called by a worker: it has ended.
	void post_thread_end();
	// Write the posted texts, and display the errors that ended threads. An error is left
	// alone as long as a running script holds the handle, since `wait` can still raise it;
	// `blocked` says that the script waits for a value: it is then displayed if no other
	// thread is running, as the value may never come.
	void service_threads(bool blocked = false);
	// Service them only if a worker posted something. Cheap.
	void service_posts()
	{
		if (m_poll.load(std::memory_order_relaxed) & POLL_THREADS)
			service_threads();
	}
	// Called by a native that waits for a thread, every few milliseconds: keep the host
	// alive (the yield hook), and honour an interrupt.
	void idle();
	// `hook` is called on a worker thread when there is something to service, so that a
	// host whose session is idle calls service_threads() on the right thread.
	void set_thread_hook(std::function<void()> hook);

	// --- safepoints & cooperative interruption (architecture §9.4) ---

	// Service the periodic obligations the interpreter defers to safepoints (function
	// entry and loop back-edges): honour a pending interrupt (raising if set), then let
	// the cycle collector run if its candidate buffer has grown past threshold. `line`
	// is the current source line, used as the origin of a raised interrupt error.
	void safepoint(int line);

	// A function was called from `line`: as a safepoint, but only once in a while, since calls are frequent. A function
	// that calls itself can run for a long time without any loop.
	PHON_FORCE_INLINE void count_call(int line)
	{
		if (PHON_UNLIKELY(--m_call_countdown <= 0))
		{
			m_call_countdown = CALL_STRIDE;
			m_yield_countdown = 1; // read the clock now: these calls may be slow
			safepoint(line);
		}
	}

	// Request cooperative interruption of the script running on this Isolate (the GUI's
	// "stop script" button, architecture §9.4). Safe to call from another thread: the
	// poll word is atomic, and the target notices at its next safepoint and raises an
	// "[Interrupt]" error that unwinds to the embedding boundary. Idempotent.
	void request_interrupt() noexcept { m_poll.fetch_or(POLL_INTERRUPT, std::memory_order_relaxed); }

	// Clear any pending interrupt. Called before a fresh run so a stale request from a
	// previous run does not abort the next one.
	void clear_interrupt() noexcept { m_poll.fetch_and(~POLL_INTERRUPT, std::memory_order_relaxed); }

	// Host yield hook: called from safepoints at most every `interval_ms` milliseconds
	// while a script runs, so an embedder can keep its user interface alive (process
	// events, let the user press a stop button that calls request_interrupt()). A null
	// hook disables it. The hook runs on the script's thread, in the middle of the run:
	// it must not run scripts on this Isolate nor throw.
	void set_yield_hook(std::function<void()> hook, int interval_ms);
	// Called by a native before a long computation: the host runs now, so that the text printed so far is shown.
	void yield_now();

	// --- exit() of a script ---

	// exit([code]) ends the script that runs on this Isolate: it sets these and raises an "[Exit]" error, which no
	// `try` of the script lands on (the interpreter lets it through while exit_pending is set), so that it reaches the
	// embedding boundary. The host that ran the script tells it from an error by exit_pending, and reads the code
	// (Runtime::exit_requested). Cleared when the next run starts.
	bool exit_pending = false;
	int exit_code = 0;
	[[noreturn]] void exit_script(int code);

	// --- random numbers ---
	//
	// One stream per Isolate, which all the random functions share (random, shuffle, sample, get_draws). It starts from a
	// seed of the system, unless the script chose one (set_seed). A thread gets a stream of its own, whose key is drawn
	// from the stream of the Isolate that starts it: after set_seed, the numbers of the threads can be reproduced too, and
	// those of parallel_map depend on the item, not on the number of cores.
	RandomStream &random();
	void seed_random(uint64_t key) noexcept
	{
		m_random_key = key;
		m_random_seeded = true;
		m_random.reset();
	}

	// --- errors ---

	[[noreturn]] void raise(String message, int line);

	// A formatted backtrace of the current call stack (`top_line` is the active line
	// of the innermost frame). Captured into an Error's `trace` field at first raise.
	String backtrace(int top_line);

	// The same walk as structured data: a List of {function, line, file} Tables,
	// innermost first. Captured into an Error's `frames` field at first raise.
	List backtrace_frames(int top_line);

	// Release the live register span and drop all frames after an uncaught error, so
	// an aborted run leaves no leaked cells (a minimal stand-in until the full
	// handler-stack unwinding of arch §10.5). Idempotent.
	void unwind_on_error() noexcept;

	// Release the registers of the frames above the first `depth` ones and drop these frames and their handlers, as
	// the handler of a `try` does: a chunk that a native runs while a script is running (Runtime::run_file) leaves
	// the caller's frames as they were when it fails.
	void unwind_to(intptr_t depth) noexcept;

	// Safepoint poll word: a bitset of pending obligations, read at every safepoint.
	// Atomic because request_interrupt() may set it from another thread while this
	// Isolate runs. Bit0 = interrupt requested; more reasons (registry rendezvous)
	// can be folded in later without touching the fast path.
	static constexpr uint32_t POLL_INTERRUPT = 1u << 0;
	static constexpr uint32_t POLL_THREADS = 1u << 1; // a worker posted something

private:
	std::unique_ptr<Value[]> m_stack;
	intptr_t m_stack_cap = 0;
	std::atomic<uint32_t> m_poll{0};
	std::function<void()> m_yield_hook;
	int64_t m_yield_interval_ns = 0;
	int64_t m_last_yield_ns = 0;
	int m_yield_countdown = 0;
	static constexpr int CALL_STRIDE = 256;
	int m_call_countdown = CALL_STRIDE;
	std::unique_ptr<RandomStream> m_random; // created by the first use: it takes 2.5 KB, and time
	uint64_t m_random_key = 0;
	bool m_random_seeded = false;
	CycleCollector m_collector;
	UpvalueCell *m_open = nullptr; // head of the open-upvalue list
	FlatHashMap<uint64_t, int> m_ic_base;
	Vector<MethodRegistration> m_journal;
	RedefinitionHook m_redefinition_hook;
	std::vector<std::pair<Class *, std::string>> m_classes; // user classes and the files that declared them
	Vector<Cell *> m_kept;    // cells owned for the Isolate's lifetime (accessor closures)
	Vector<Cell *> m_threads; // spawned thread handles (+1 each); joined at teardown
	std::mutex m_post_mutex;  // guards the two members below
	std::vector<std::pair<bool, std::string>> m_posts; // (is_error, text)
	std::function<void()> m_thread_hook;
	bool m_servicing = false;
	void post(uint32_t reason);
	void yield_if_due();
};

// The Isolate executing on this thread. Set while a run is in
// progress; used by upvalue finalizers and native callbacks.
Isolate *current_isolate() noexcept;
void set_current_isolate(Isolate *iso) noexcept;

} // namespace phonometrica

#endif // PHON_VM_ISOLATE_HPP
