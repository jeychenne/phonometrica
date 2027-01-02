// Phonometrica engine — Isolate implementation.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/vm/isolate.hpp>

#include <phon/engine/object/generic.hpp>
#include <phon/engine/object/instance.hpp>
#include <phon/engine/object/value_ops.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/interpreter.hpp> // the thread seam

#include <chrono>
#include <cstdio>
#include <utility>

namespace phonometrica {

void Isolate::write_output(std::string_view s)
{
	if (output_hook)
		output_hook(s);
	else if (!s.empty())
		std::fwrite(s.data(), 1, s.size(), stdout);
}

void Isolate::write_error_output(std::string_view s)
{
	if (error_output_hook)
		error_output_hook(s);
	else if (!s.empty())
		std::fwrite(s.data(), 1, s.size(), stderr);
}

void Isolate::forward_output_to(Isolate &parent)
{
	is_worker = true;
	output_hook = [&parent](std::string_view s) { parent.post_output(s, false); };
	error_output_hook = [&parent](std::string_view s) { parent.post_output(s, true); };
}

void Isolate::clear_output()
{
	if (clear_output_hook)
		clear_output_hook();
}

Cell *make_error(const String &message)
{
	Cell *e = make_instance(error_class());
	Value mv = message.to_value();
	if (mv.is_cell())
		retain(mv.as_cell()); // the instance's field owns this reference
	instance_fields(e)[0] = mv; // slot 0 = message
	return e;
}

namespace {

// Fixed register stack: 64K Values (512 KiB). Deep recursion overflows with a
// clean error rather than corrupting memory. The stack does
// not grow (architecture §10.2).
constexpr intptr_t STACK_CAPACITY = 1 << 16;

// Thread-local: every script thread (the main one and any spawned Isolate) has its
// own "current Isolate" so native callbacks and upvalue finalizers find the Isolate
// running on *their* thread (architecture §10.1).
thread_local Isolate *g_current = nullptr;

PHON_FORCE_INLINE void retain_value(Value v) noexcept
{
	if (v.owns_cell())
		retain(v.cell_ptr());
}

} // namespace

Isolate *current_isolate() noexcept { return g_current; }
void set_current_isolate(Isolate *iso) noexcept { g_current = iso; }

// value_equivalent() gave up beyond its depth bound: mark the isolate that runs on this thread, if any (a comparison
// made by the host outside of a run stays a comparison by identity, as it was).
namespace {
void note_comparison_too_deep() noexcept
{
	if (g_current)
		g_current->comparison_too_deep = true;
}
const bool g_comparison_hook_installed = (comparison_too_deep_hook = &note_comparison_too_deep, true);
} // namespace

Isolate::Isolate()
{
	m_stack_cap = STACK_CAPACITY;
	m_stack = std::make_unique<Value[]>(static_cast<size_t>(m_stack_cap));
	Value null = Value::make_null();
	for (intptr_t i = 0; i < m_stack_cap; ++i)
		m_stack[i] = null;
}

Isolate::~Isolate()
{
	// The teardown releases below must feed *this* Isolate's collector, whichever
	// Isolate was current (mirrors do_string's current-isolate save/restore).
	CycleCollector *prev = current_collector();
	set_current_collector(&m_collector);

	// Join every spawned worker first, while this Isolate's roots — the channels the
	// workers share, the callee closures the journal still holds — are all still alive.
	// Releasing a thread handle runs its finalizer, which joins the OS thread (structured
	// concurrency, architecture §13).
	for (intptr_t i = 0; i < m_threads.size(); ++i)
		vm_thread_join(m_threads[i]);
	if (!is_worker)
		output_hook = error_output_hook = nullptr; // the windows behind the hooks may be gone
	service_threads();
	for (intptr_t i = 0; i < m_threads.size(); ++i)
		release(m_threads[i]);
	m_threads.clear();

	// Release every root the Isolate still owns BEFORE the final collection, so any
	// garbage cycle they anchored becomes reclaimable. Ordering matters: the module
	// slots hold the module-level values, which are the usual cycle anchors.
	retract_journal();
	for (intptr_t i = 0; i < m_kept.size(); ++i)
		release(m_kept[i]);
	m_kept.clear();
	unwind_on_error();     // drop any live registers/frames from an aborted run
	module_slots.clear();  // release module-level values

	// Reap the cycles those releases orphaned.
	m_collector.collect_until_stable();
	set_current_collector(prev == &m_collector ? nullptr : prev);
}

void Isolate::keep_alive(Cell *c) { m_kept.push_back(c); }

void Isolate::record_class(Class *c, const std::string &file)
{
	m_classes.emplace_back(c, file);
}

void Isolate::retire_classes(const std::function<bool(const std::string &file)> &pred)
{
	for (auto &[c, file] : m_classes)
	{
		if (!(c->flags & CLASS_RETIRED) && pred(file))
			c->flags |= CLASS_RETIRED;
	}
}

const std::string *Isolate::retired_class_file(const Class *c) const
{
	if (!c || !(c->flags & CLASS_RETIRED))
		return nullptr;
	for (auto &[k, file] : m_classes)
	{
		if (k == c)
			return &file;
	}
	return nullptr;
}

void Isolate::adopt_thread(Cell *handle) { m_threads.push_back(handle); }

void Isolate::post(uint32_t reason)
{
	// The hook is only needed for the first of several posts. It is called under the lock,
	// so that it is no longer in use once set_thread_hook() has replaced it.
	std::lock_guard<std::mutex> lock(m_post_mutex);
	if (!(m_poll.fetch_or(reason, std::memory_order_release) & reason) && m_thread_hook)
		m_thread_hook();
}

void Isolate::post_output(std::string_view text, bool is_error)
{
	{
		std::lock_guard<std::mutex> lock(m_post_mutex);
		m_posts.emplace_back(is_error, std::string(text));
	}
	post(POLL_THREADS);
}

void Isolate::post_thread_end() { post(POLL_THREADS); }

void Isolate::set_thread_hook(std::function<void()> hook)
{
	std::lock_guard<std::mutex> lock(m_post_mutex);
	m_thread_hook = std::move(hook);
}

void Isolate::service_threads(bool blocked)
{
	if (m_servicing)
		return; // an output hook let the host process its events
	struct Guard
	{
		bool &flag;
		explicit Guard(bool &f) : flag(f) { flag = true; }
		~Guard() { flag = false; }
	} guard(m_servicing);

	m_poll.fetch_and(~POLL_THREADS, std::memory_order_acquire);

	// Which threads have ended is read first: all that they posted is then written below,
	// before their errors.
	Vector<Cell *> ended;
	bool running = false;
	for (intptr_t i = 0; i < m_threads.size(); ++i)
	{
		if (vm_thread_finished(m_threads[i]))
			ended.push_back(m_threads[i]);
		else
			running = true;
	}

	std::vector<std::pair<bool, std::string>> posts;
	{
		std::lock_guard<std::mutex> lock(m_post_mutex);
		posts.swap(m_posts);
	}
	for (auto &[is_error, text] : posts)
	{
		if (is_error)
			write_error_output(text);
		else
			write_output(text);
	}

	for (intptr_t i = 0; i < ended.size(); ++i)
	{
		Cell *handle = ended[i];
		const bool held = handle->refcount() > 1; // by the script
		const bool take = !held || frames.empty() || (blocked && !running);
		std::string text;
		if (vm_thread_error(handle, take, text))
		{
			if (!take)
				continue;
			write_error_output(text);
		}
		for (intptr_t k = 0; k < m_threads.size(); ++k)
			if (m_threads[k] == handle)
			{
				m_threads.erase_unordered(k);
				break;
			}
		release(handle);
	}
}

void Isolate::record_method(GenericFunction *g, SmallVector<Class *, 4> sig, bool is_vararg,
                            Cell *closure, void *previous)
{
	if (previous && m_redefinition_hook)
	{
		// Only the code of this journal is known to be a closure that is still alive; anything else is a builtin, or belongs
		// to another isolate.
		for (intptr_t i = m_journal.size() - 1; i >= 0; --i)
		{
			if (m_journal[i].closure != previous)
				continue;
			auto *old_proto = reinterpret_cast<ClosureCell *>(previous)->proto;
			auto *new_proto = closure ? reinterpret_cast<ClosureCell *>(closure)->proto : nullptr;
			if (old_proto && new_proto && !old_proto->source_path.empty() && !new_proto->source_path.empty() &&
			    old_proto->source_path != new_proto->source_path)
			{
				String function(symbol_name(g->name));
				function.append("(");
				for (intptr_t k = 0; k < sig.size(); ++k)
				{
					if (k > 0) function.append(", ");
					function.append(String(sig[k]->name));
				}
				function.append(is_vararg ? "...)" : ")");
				m_redefinition_hook(function, old_proto->source_path, new_proto->source_path);
			}
			break;
		}
	}
	m_journal.push_back(MethodRegistration{g, std::move(sig), is_vararg, closure, previous});
}

intptr_t Isolate::retract_methods(const std::function<bool(Cell *closure)> &pred)
{
	// Newest first: a redefinition layers a new registration over an older one with
	// the same signature, so unwinding LIFO restores each layer in turn.
	intptr_t count = 0;
	for (intptr_t i = m_journal.size() - 1; i >= 0; --i)
	{
		MethodRegistration &r = m_journal[i];
		if (!pred(r.closure))
			continue;

		// Only touch the method if this registration's code is the one installed: a
		// later registration (kept) may have replaced it since.
		if (method_code(r.g, r.sig, r.is_vararg) == r.closure)
		{
			// The replaced code can be restored if it is a builtin (natives live for the
			// process), or a closure this journal still owns. A closure owned by another
			// isolate may be gone by now: then the method is removed, as before journals
			// recorded what they replaced.
			bool restorable = false;
			if (r.previous)
			{
				Value prev = Value::make_cell(reinterpret_cast<Cell *>(r.previous));
				restorable = !is_closure(prev);
				for (intptr_t j = 0; !restorable && j < m_journal.size(); ++j)
					restorable = j != i && m_journal[j].closure == r.previous;
			}
			if (restorable)
				set_method_code(r.g, r.sig, r.is_vararg, r.previous);
			else
				remove_method(r.g, r.sig, r.is_vararg);
		}
		// A kept registration that replaced this one would restore it later: point it
		// at what this one replaced instead, since this closure is about to be released.
		for (intptr_t j = 0; j < m_journal.size(); ++j)
		{
			if (j != i && m_journal[j].g == r.g && m_journal[j].previous == r.closure)
				m_journal[j].previous = r.previous;
		}
		if (r.closure)
			release(r.closure);
		m_journal.erase(i);
		++count;
	}
	return count;
}

void Isolate::retract_journal() noexcept
{
	retract_methods([](Cell *) { return true; });
	m_journal.clear();
}

void Isolate::unwind_on_error() noexcept
{
	if (frames.empty())
		return;
	// The live registers form one contiguous span from the root frame's base to the
	// furthest frame end (overlapping call windows are covered exactly once). This may not
	// be the end of the innermost frame: a caller can have more registers than its callee.
	Value *lo = frames.front().base;
	Value *hi = lo;
	for (intptr_t i = 0; i < frames.size(); ++i)
	{
		Value *end = frames[i].base + frames[i].cl->proto->num_regs;
		if (end > hi)
			hi = end;
	}
	close_upvalues(lo); // detach open upvalues from the dying stack
	for (Value *p = lo; p < hi; ++p)
	{
		if (p->owns_cell())
			release(p->cell_ptr());
		*p = Value::make_null();
	}
	frames.clear();
	handlers.clear();
}

void Isolate::unwind_to(intptr_t depth) noexcept
{
	while (static_cast<intptr_t>(frames.size()) > depth)
	{
		CallFrame f = frames.back();
		close_upvalues(f.base);
		for (int i = 0; i < f.cl->proto->num_regs; ++i)
		{
			Value &v = f.base[i];
			if (v.owns_cell())
				release(v.cell_ptr());
			v = Value::make_null();
		}
		frames.pop_back();
	}
	while (!handlers.empty() && handlers.back().frame_depth > depth)
		handlers.pop_back();
}

UpvalueCell *Isolate::find_or_make_open_upvalue(Value *slot)
{
	// Open list is unordered; a linear scan is fine (few open upvalues at once).
	for (UpvalueCell *uv = m_open; uv; uv = uv->next)
		if (uv->slot == slot)
			return uv;
	UpvalueCell *uv = make_upvalue(slot); // rc == 1: this list reference
	uv->next = m_open;
	m_open = uv;
	return uv;
}

void Isolate::close_upvalues(Value *from)
{
	UpvalueCell **link = &m_open;
	while (UpvalueCell *uv = *link)
	{
		if (uv->slot >= from)
		{
			// Close: take ownership of a copy, redirect the slot, unlink, and drop
			// the list's reference (closures keep it alive if any still hold it).
			uv->closed = *uv->slot;
			retain_value(uv->closed);
			uv->slot = &uv->closed;
			*link = uv->next;
			uv->next = nullptr;
			release(reinterpret_cast<Cell *>(uv));
		}
		else
		{
			link = &uv->next;
		}
	}
}

void Isolate::unlink_open_upvalue(UpvalueCell *uv) noexcept
{
	for (UpvalueCell **link = &m_open; *link; link = &(*link)->next)
	{
		if (*link == uv)
		{
			*link = uv->next;
			uv->next = nullptr;
			return;
		}
	}
}

int Isolate::ic_base(Proto *p)
{
	uint64_t k = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(p));
	auto it = m_ic_base.find(k);
	if (it != m_ic_base.end())
		return it->second;
	int base = static_cast<int>(ics.size());
	for (int i = 0; i < p->num_ic; ++i)
		ics.push_back(ICEntry{kICEmpty, nullptr, 0, 0, nullptr});
	m_ic_base.insert(k, base);
	return base;
}

String Isolate::backtrace(int top_line)
{
	String out;
	intptr_t n = frames.size();
	for (intptr_t i = n - 1; i >= 0; --i)
	{
		Proto *p = frames[i].cl->proto;
		int line = top_line;
		if (i != n - 1)
		{
			// A non-innermost frame's active line is where it called the frame above.
			intptr_t idx = (frames[i + 1].ret_ip - p->code.data()) - 1;
			line = static_cast<int>(p->line_at(idx));
		}
		out.append("  at ");
		out.append(p->name == NO_SYMBOL ? String("<module>") : String(symbol_name(p->name)));
		out.append(" (line ");
		out.append(String::convert(static_cast<intptr_t>(line)));
		out.append(")");
		if (!p->source_path.empty())
		{
			out.append(" in ");
			out.append(p->source_path);
		}
		out.append("\n");
	}
	return out;
}

// The same walk as `backtrace`, as structured data: a List of {function, line, file}
// Tables, innermost first. Backs the Error `frames` field (slot 2), so tooling (the
// GUI's clickable trace, the editor's error highlight) needs no string parsing.
List Isolate::backtrace_frames(int top_line)
{
	List out;
	intptr_t n = frames.size();
	String k_function("function"), k_line("line"), k_file("file");
	for (intptr_t i = n - 1; i >= 0; --i)
	{
		Proto *p = frames[i].cl->proto;
		int line = top_line;
		if (i != n - 1)
		{
			intptr_t idx = (frames[i + 1].ret_ip - p->code.data()) - 1;
			line = static_cast<int>(p->line_at(idx));
		}
		Table fr;
		String fn = p->name == NO_SYMBOL ? String("<module>") : String(symbol_name(p->name));
		fr.set(Variant(k_function.to_value()), Variant(fn.to_value()));
		fr.set(Variant(k_line.to_value()), Variant::from_int(line));
		String file(p->source_path);
		fr.set(Variant(k_file.to_value()), Variant(file.to_value()));
		out.append(Variant(fr.to_value()));
	}
	return out;
}

void capture_error_trace(Isolate &iso, Cell *err, int top_line)
{
	Value *f = instance_fields(err);
	if (!f[1].is_null())
		return; // already captured at first raise
	String tr = iso.backtrace(top_line); // keep alive while we take ownership
	Value tv = tr.to_value();
	if (tv.is_cell())
		retain(tv.as_cell()); // the instance's field owns this reference
	f[1] = tv;
	List frames = iso.backtrace_frames(top_line);
	Value fv = frames.to_value();
	retain(fv.as_cell()); // slot 2 owns the frames List
	if (f[2].is_cell())
		release(f[2].as_cell()); // a user-assigned pre-raise value, if any
	f[2] = fv;
}

std::vector<ErrorFrame> extract_error_frames(Value err)
{
	std::vector<ErrorFrame> out;
	if (!err.is_cell())
		return out;
	Cell *c = err.as_cell();
	Class *k = get_class(c->class_id());
	if (!k || !is_a(k, error_class()))
		return out;
	Value fv = instance_fields(c)[2]; // slot 2 == frames
	if (!fv.is_cell())
		return out;
	List frames = List::from_value(fv); // retains while we walk
	auto is_str = [](Value v) { return v.is_cell() && class_of(v) == CID_STRING; };
	String k_function("function"), k_line("line"), k_file("file");
	for (intptr_t i = 1; i <= frames.size(); i++)
	{
		// Raw Value checks: the variant_is/variant_to<Table> specializations are
		// not visible in this TU (cf. the E2 note in the interpreter).
		Variant item = frames.get(i);
		Value tv = item.value();
		if (!(tv.is_cell() && class_of(tv) == CID_TABLE))
			continue;
		Table fr = Table::from_value(tv);
		ErrorFrame ef;
		Value fn = fr.get(Variant(k_function.to_value())).value();
		if (is_str(fn))
		{
			auto s = String::from_value(fn);
			ef.function.assign(s.data(), static_cast<size_t>(s.size()));
		}
		Value fl = fr.get(Variant(k_file.to_value())).value();
		if (is_str(fl))
		{
			auto s = String::from_value(fl);
			ef.file.assign(s.data(), static_cast<size_t>(s.size()));
		}
		Value ln = fr.get(Variant(k_line.to_value())).value();
		if (ln.is_number())
			ef.line = static_cast<int>(ln.to_double());
		out.push_back(std::move(ef));
	}
	return out;
}

// Safepoints between two clock reads of the yield hook: reading the clock at every loop
// back-edge would cost more than the loop body of a tight loop.
static constexpr int YIELD_STRIDE = 1024;

static int64_t monotonic_ns()
{
	return std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Isolate::set_yield_hook(std::function<void()> hook, int interval_ms)
{
	m_yield_hook = std::move(hook);
	m_yield_interval_ns = int64_t(interval_ms) * 1000000;
	m_last_yield_ns = monotonic_ns();
	m_yield_countdown = YIELD_STRIDE;
}

void Isolate::yield_if_due()
{
	m_yield_countdown = YIELD_STRIDE;
	int64_t now = monotonic_ns();
	if (now - m_last_yield_ns >= m_yield_interval_ns)
	{
		m_yield_hook();
		m_last_yield_ns = monotonic_ns();
	}
}

void Isolate::yield_now()
{
	if (m_yield_hook)
	{
		m_yield_hook();
		m_last_yield_ns = monotonic_ns();
	}
}

RandomStream &Isolate::random()
{
	if (!m_random)
	{
		if (!m_random_seeded)
		{
			std::random_device device;
			m_random_key = (uint64_t(device()) << 32) | device();
		}
		m_random = std::make_unique<RandomStream>(m_random_key);
	}
	return *m_random;
}

void Isolate::idle()
{
	if (m_yield_hook)
		yield_if_due();
	service_threads(true);
	if (m_poll.load(std::memory_order_relaxed) & POLL_INTERRUPT)
		safepoint(0);
}

void Isolate::safepoint(int line)
{
	// Give the host a chance to run (it may request an interrupt, honoured just below).
	if (PHON_UNLIKELY(m_yield_hook) && --m_yield_countdown <= 0)
		yield_if_due();

	uint32_t poll = m_poll.load(std::memory_order_relaxed);
	if (PHON_UNLIKELY(poll & POLL_THREADS))
		service_threads();
	if (PHON_UNLIKELY(poll & POLL_INTERRUPT))
	{
		// Consume the request so a caught interrupt does not immediately re-fire, then
		// raise. Uncaught, this unwinds to the do_string boundary as a RuntimeError.
		m_poll.fetch_and(~POLL_INTERRUPT, std::memory_order_relaxed);
		raise(String("[Interrupt] script interrupted"), line);
	}
	m_collector.collect_if_needed();
}

void Isolate::raise(String message, int line)
{
	// A native raises with line 0 (it has no source line of its own): substitute the
	// script line of the call that invoked it, stamped by the interpreter.
	if (line == 0 && native_call_line != 0)
		line = native_call_line;
	// Builtin errors are thrown as Error instances so scripts can `catch` them.
	Cell *e = make_error(message);
	capture_error_trace(*this, e, line);
	throw RuntimeError{std::move(message), line, Value::make_cell(e)};
}

void Isolate::exit_script(int code)
{
	exit_pending = true;
	exit_code = code;
	raise(String("[Exit] the script called exit()"), 0);
}

} // namespace phonometrica
