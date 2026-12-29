// Phonometrica engine — concurrency (M7): thread-local plumbing, safepoints,
// cooperative interruption. Copyright (C) 2019-2026 Julien Eychenne. GPLv3.
//
// The acceptance bar for M7 is TSan-clean (architecture §15); run the suite under a
// TSan build (-DPHON_TSAN=ON) as well as the normal one.

#include "test_framework.hpp"

#include <phon/engine/concurrency/channel.hpp>
#include <phon/engine/concurrency/thread_pool.hpp>
#include <phon/engine/concurrency/transfer.hpp>
#include <phon/engine/lib/array_kernels.hpp>
#include <phon/engine/core/cell.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/engine/core/cycle_collector.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/set.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/isolate.hpp>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace phonometrica;

namespace {

// A Runtime driven entirely from a *worker* thread must work: current_isolate and
// current_collector are thread-local, so the worker installs its own on entry and
// nothing leaks onto (or from) the main thread's slots.
TEST_CASE("concurrency: a Runtime runs on a spawned OS thread")
{
	int result = 0;
	std::thread worker([&] {
		Runtime rt;
		rt.do_string("var acc = 0\nfor i = 1 to 1000 do acc += i end");
		result = static_cast<int>(rt.do_string("acc").as_int());
	});
	worker.join();
	CHECK(result == 500500);

	// The main thread's isolate slot is untouched by the worker's run.
	CHECK(current_isolate() == nullptr);
}

// Two Runtimes on two threads run concurrently without stepping on each other:
// separate isolates, separate heaps-of-record, separate collectors.
TEST_CASE("concurrency: two Runtimes run concurrently")
{
	std::atomic<int> a{0}, b{0};
	std::thread ta([&] {
		Runtime rt;
		a = static_cast<int>(rt.do_string("var s = 0\nfor i = 1 to 100000 do s += 1 end\ns").as_int());
	});
	std::thread tb([&] {
		Runtime rt;
		b = static_cast<int>(rt.do_string("var s = 0\nfor i = 1 to 100000 do s += 2 end\ns").as_int());
	});
	ta.join();
	tb.join();
	CHECK(a.load() == 100000);
	CHECK(b.load() == 200000);
}

// request_interrupt() from another thread aborts a running loop at its next
// back-edge safepoint, surfacing as a RuntimeError whose message is the interrupt.
TEST_CASE("concurrency: request_interrupt aborts a running loop")
{
	Runtime rt;
	std::atomic<bool> running{false};
	std::atomic<bool> interrupted{false};
	String message;

	std::thread worker([&] {
		try
		{
			running = true;
			// An unbounded loop: only a cooperative interrupt breaks it.
			rt.do_string("var n = 0\nwhile true do n += 1 end");
		}
		catch (const RuntimeError &e)
		{
			interrupted = true;
			message = e.message;
		}
	});

	// Wait until the worker is in its loop, then interrupt it.
	while (!running.load())
		std::this_thread::yield();
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	rt.request_interrupt();
	worker.join();

	CHECK(interrupted.load());
	CHECK(message.starts_with("[Interrupt]"));
}

// A stale interrupt request must not abort a later, unrelated run.
TEST_CASE("concurrency: a consumed interrupt does not leak into the next run")
{
	Runtime rt;
	rt.request_interrupt();       // targets whatever runs next
	bool threw = false;
	int sum = 0;
	try
	{
		// A counted loop hits back-edge safepoints; if the stale request were not
		// cleared at run start, the first back-edge would abort this run.
		sum = static_cast<int>(
		    rt.do_string("var n = 0\nfor i = 1 to 1000 do n += 1 end\nn").as_int());
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(!threw);
	CHECK(sum == 1000);
	// And the session is still usable afterwards.
	CHECK(rt.do_string("40 + 2").as_int() == 42);
}

// --- Stage 2: freeze() + atomic shared-buffer refcounts ------------------------

// Freezing a String flips it into the frozen / shared-buffer regime, eagerly building
// its lazy caches, and leaves it fully readable.
TEST_CASE("concurrency: freeze() makes a String immutable + shared, still readable")
{
	String s("héllo wörld"); // multi-byte: exercises grapheme + breadcrumb caches
	CHECK(!s.cell()->header.is_frozen());
	CHECK(!s.cell()->header.is_shared_buffer());

	s.make_frozen();
	CHECK(s.cell()->header.is_frozen());
	CHECK(s.cell()->header.is_shared_buffer());

	s.make_frozen(); // idempotent
	CHECK(s.cell()->header.is_shared_buffer());

	CHECK(s == "héllo wörld");
	CHECK(s.grapheme_count() == 11);
}

// Freezing a NumArray freezes its buffer; a value copy shares that buffer zero-copy, and
// any mutation copies-on-write off the frozen original.
TEST_CASE("concurrency: freeze() on a NumArray shares the buffer, mutation copies")
{
	NumArray a = NumArray::make_1d(4);
	double *d = a.detach();
	for (int i = 0; i < 4; ++i)
		d[i] = i + 1;

	a.make_frozen();
	auto *ac = reinterpret_cast<ArrayCell *>(a.to_value().as_cell());
	CHECK(ac->buf->header.is_frozen());
	CHECK(ac->buf->header.is_shared_buffer());

	const double *base = a.data();

	// A value copy shares the frozen buffer — zero copy, pointer identity.
	NumArray b = a;
	CHECK(b.data() == base);

	// Mutating b copies-on-write off the frozen buffer; a stays put and stays frozen.
	b.detach()[0] = 99.0;
	CHECK(b.data() != base);
	intptr_t i0 = 0;
	CHECK(a.get(&i0) == 1.0);
	CHECK(b.get(&i0) == 99.0);
	CHECK(ac->buf->header.is_frozen());
}

// The atomic path: many threads hammer retain/release on one shared frozen cell. The
// count returns to its start and the payload is intact. TSan is the real assertion here.
TEST_CASE("concurrency: concurrent retain/release on a frozen cell is race-free")
{
	String s("shared frozen payload");
	s.make_frozen();
	Cell *c = &s.cell()->header;
	CHECK(c->refcount() == 1);

	constexpr int kThreads = 8;
	constexpr int kIters = 200000;
	std::vector<std::thread> ts;
	for (int t = 0; t < kThreads; ++t)
		ts.emplace_back([c] {
			for (int k = 0; k < kIters; ++k)
			{
				retain(c);
				release(c);
			}
		});
	for (auto &th : ts)
		th.join();

	CHECK(c->refcount() == 1); // s still holds the sole reference
	CHECK(s == "shared frozen payload");
}

// The last release of a cross-thread-shared frozen cell must dispose it exactly once —
// under ASan a double free or leak fails the run, under TSan a race does.
TEST_CASE("concurrency: last release of a shared frozen cell disposes once")
{
	String tmp("disposable frozen payload");
	tmp.make_frozen();
	Cell *c = &tmp.cell()->header; // rc == 1 (tmp)

	constexpr int kThreads = 8;
	for (int i = 0; i < kThreads; ++i)
		retain(c); // rc == 1 + kThreads

	std::vector<std::thread> ts;
	for (int i = 0; i < kThreads; ++i)
		ts.emplace_back([c] { release(c); }); // kThreads releases -> rc == 1
	for (auto &th : ts)
		th.join();

	CHECK(c->refcount() == 1);
	// tmp owns the final reference; its destructor disposes exactly once on scope exit.
}

// --- Stage 3: the transfer walk ------------------------------------------------

namespace {

// A transferred cell Value carries +1; drop it.
void drop(Value v)
{
	if (v.is_cell())
		release(v.as_cell());
}

Cell *cell_of_string(const String &s) { return &s.cell()->header; }

} // namespace

TEST_CASE("concurrency: transfer copies immediates trivially")
{
	Isolate iso;
	Value r = transfer_across_threads(iso, Value::make_int(42));
	CHECK(!r.is_cell());
	CHECK(r.as_int() == 42);
}

TEST_CASE("concurrency: transfer deep-copies an unfrozen String")
{
	Isolate iso;
	String s("hello");
	Value r = transfer_across_threads(iso, s.to_value());
	CHECK(r.is_cell());
	CHECK(r.as_cell() != cell_of_string(s)); // a fresh, independent cell
	CHECK(String::from_value(r) == "hello");
	drop(r);
}

TEST_CASE("concurrency: transfer shares a frozen String zero-copy")
{
	Isolate iso;
	String s("frozen payload");
	s.make_frozen();
	Cell *orig = cell_of_string(s);
	uint32_t rc0 = orig->refcount();

	Value r = transfer_across_threads(iso, s.to_value());
	CHECK(r.as_cell() == orig);              // same cell — shared, not copied
	CHECK(orig->refcount() == rc0 + 1);      // and retained (atomically)
	drop(r);
	CHECK(orig->refcount() == rc0);
}

TEST_CASE("concurrency: transfer deep-copies a List")
{
	Isolate iso;
	List l{Variant::from_int(1), Variant::from_int(2), Variant::from_int(3)};
	Value r = transfer_across_threads(iso, l.to_value());
	CHECK(r.as_cell() != reinterpret_cast<Cell *>(l.cell())); // independent cell
	List rl = List::from_value(r);
	CHECK(rl.size() == 3);
	CHECK(rl.get(1).value().as_int() == 1);
	CHECK(rl.get(3).value().as_int() == 3);
	drop(r);
}

TEST_CASE("concurrency: transfer preserves in-graph sharing (seen-map)")
{
	Isolate iso;
	List inner{Variant::from_int(7), Variant::from_int(8)};
	Value innerv = inner.to_value();
	List outer{Variant(innerv), Variant(innerv)}; // the same inner list twice

	Value r = transfer_across_threads(iso, outer.to_value());
	List ro = List::from_value(r);
	Value a = ro.get(1).value();
	Value b = ro.get(2).value();
	CHECK(a.is_cell());
	CHECK(b.is_cell());
	CHECK(a.as_cell() == b.as_cell());          // one copy, referenced twice
	CHECK(a.as_cell() != innerv.as_cell());     // but a copy, not the original
	drop(r);
}

TEST_CASE("concurrency: transfer deep-copies a Table and a Set")
{
	Isolate iso;
	Table t;
	t.set(Variant(String("k").to_value()), Variant::from_int(10));
	Value tr = transfer_across_threads(iso, t.to_value());
	CHECK(tr.as_cell() != reinterpret_cast<Cell *>(t.cell()));
	Table rt = Table::from_value(tr);
	CHECK(rt.get(Variant(String("k").to_value())).value().as_int() == 10);
	drop(tr);

	Set s;
	s.add(Variant::from_int(1));
	s.add(Variant::from_int(2));
	Value sr = transfer_across_threads(iso, s.to_value());
	Set rs = Set::from_value(sr);
	CHECK(rs.size() == 2);
	CHECK(rs.contains(Variant::from_int(1)));
	drop(sr);
}

TEST_CASE("concurrency: transfer of an unfrozen NumArray is an independent copy")
{
	Isolate iso;
	NumArray a = NumArray::make_1d(3);
	double *d = a.detach();
	d[0] = 1, d[1] = 2, d[2] = 3;

	Value r = transfer_across_threads(iso, a.to_value());
	NumArray ra = NumArray::from_value(r);
	CHECK(ra.data() != a.data()); // a fresh, independent buffer
	intptr_t i0 = 0, i2 = 2;
	CHECK(ra.get(&i0) == 1.0);
	CHECK(ra.get(&i2) == 3.0);
	drop(r);
}

TEST_CASE("concurrency: transfer of a frozen NumArray shares the buffer zero-copy")
{
	Isolate iso;
	NumArray f = NumArray::make_1d(3);
	double *fd = f.detach();
	fd[0] = 5, fd[1] = 6, fd[2] = 7;
	f.make_frozen();
	const double *base = f.data();

	Value r = transfer_across_threads(iso, f.to_value());
	NumArray rf = NumArray::from_value(r);
	CHECK(rf.data() == base); // same buffer — zero copy
	drop(r);
}

TEST_CASE("concurrency: transfer rejects a reference-type value")
{
	Isolate iso;
	Value cls = class_object(get_class(CID_STRING)); // a class object: a reference type
	bool raised = false;
	try
	{
		transfer_across_threads(iso, cls);
	}
	catch (RuntimeError &e)
	{
		raised = true;
		if (e.error.is_cell())
			release(e.error.as_cell());
	}
	CHECK(raised);
}

// The integration shape channels/spawn will rely on: build a value on this thread,
// transfer it, and hand the copy to a worker that owns it exclusively. No CHECK runs off
// the main thread (the test harness is single-threaded); results come back via atomics.
TEST_CASE("concurrency: a transferred copy is owned exclusively by the receiver")
{
	Isolate iso;
	List l{Variant::from_int(10), Variant::from_int(20), Variant::from_int(30)};
	Value copy = transfer_across_threads(iso, l.to_value()); // +1, allocated here

	std::atomic<int> worker_sum{0};
	std::thread worker([&] {
		List wl = List::from_value(copy); // the worker now owns the graph
		int sum = 0;
		for (intptr_t i = 1; i <= wl.size(); ++i)
			sum += static_cast<int>(wl.get(i).value().as_int());
		worker_sum = sum;
		drop(copy); // release the transfer's +1 on the worker thread
	});
	worker.join();

	CHECK(worker_sum.load() == 60);
	// The original is untouched and independent.
	CHECK(l.get(1).value().as_int() == 10);
	CHECK(l.size() == 3);
}

// The zero-copy acceptance case: a frozen NumArray buffer is shared across two threads by
// pointer identity, read concurrently, with atomic refcounts. TSan is the assertion.
TEST_CASE("concurrency: a frozen NumArray buffer is shared across threads by identity")
{
	Isolate iso;
	constexpr intptr_t N = 4096;
	NumArray shared = NumArray::make_1d(N);
	double *sd = shared.detach();
	for (intptr_t i = 0; i < N; ++i)
		sd[i] = static_cast<double>(i);
	shared.make_frozen();
	const double *base = shared.data();

	Value copy = transfer_across_threads(iso, shared.to_value()); // shares the buffer

	std::atomic<bool> same_buffer{false};
	std::atomic<double> worker_sum{0};
	std::thread worker([&] {
		NumArray wa = NumArray::from_value(copy);
		same_buffer = (wa.data() == base);
		double s = 0;
		for (intptr_t i = 0; i < N; ++i)
			s += wa.get(&i);
		worker_sum = s;
		drop(copy);
	});

	// The main thread reads the same frozen buffer concurrently.
	double ms = 0;
	for (intptr_t i = 0; i < N; ++i)
		ms += shared.get(&i);
	worker.join();

	CHECK(same_buffer.load());         // pointer identity across threads: zero copy
	CHECK(worker_sum.load() == ms);    // both threads saw the same data
}

// --- Stage 4: Channel (cross-thread producer/consumer) -------------------------

namespace {

// Install a fresh Isolate + collector for the current worker thread, mirroring what a
// spawned Isolate will do (M7 Stage 5). Returned by value; keep it alive for the run.
struct WorkerScope
{
	Isolate iso;
	WorkerScope()
	{
		set_current_isolate(&iso);
		set_current_collector(&iso.collector());
	}
	~WorkerScope()
	{
		set_current_isolate(nullptr);
		set_current_collector(nullptr);
	}
};

} // namespace

// A bounded channel exercises both condition variables: the producer blocks when the
// queue is full, the consumer when it is empty. TSan validates the locking.
TEST_CASE("concurrency: producer/consumer over a bounded Channel")
{
	Isolate main_iso;
	Value cap = Value::make_int(4);
	Value ch = builtin_channel(main_iso, nullptr, &cap, 1);

	constexpr int N = 5000;
	std::atomic<long> total{0};
	std::thread consumer([&] {
		WorkerScope w;
		long sum = 0;
		for (int i = 0; i < N; ++i)
		{
			Value a[1] = {ch};
			Value v = builtin_receive(w.iso, nullptr, a, 1);
			sum += static_cast<long>(v.as_int());
		}
		total = sum;
	});
	std::thread producer([&] {
		WorkerScope w;
		for (int i = 1; i <= N; ++i)
		{
			Value a[2] = {ch, Value::make_int(i)};
			builtin_send(w.iso, nullptr, a, 2);
		}
	});
	producer.join();
	consumer.join();

	CHECK(total.load() == static_cast<long>(N) * (N + 1) / 2);
	drop(ch);
}

// The C++-side receive API (design §11.4): a GUI thread pulls results a worker pushed,
// using a timed poll for event-loop friendliness.
TEST_CASE("concurrency: C++ channel_receive and channel_try_receive")
{
	Isolate main_iso;
	Value none = Value::make_int(0);
	Value ch = builtin_channel(main_iso, nullptr, &none, 0); // unbounded

	// Empty channel: a timed poll returns false without blocking indefinitely.
	Variant out;
	CHECK(channel_try_receive(ch, 0.0, out) == false);
	CHECK(out.is_null());

	std::thread producer([&] {
		WorkerScope w;
		Value a[2] = {ch, Value::make_int(11)};
		builtin_send(w.iso, nullptr, a, 2);
		a[1] = Value::make_int(22);
		builtin_send(w.iso, nullptr, a, 2);
	});

	Variant first = channel_receive(ch); // blocking
	CHECK(first.is_int());

	Variant second;
	bool got = false;
	for (int i = 0; i < 500 && !got; ++i)
		got = channel_try_receive(ch, 0.01, second);
	CHECK(got);
	CHECK(second.is_int());
	CHECK(first.as_int() + second.as_int() == 33);

	producer.join();
	drop(ch);
}

// Payloads with cells: the producer builds Lists and sends them; each is transferred to
// an independent copy the consumer owns and frees. Exercises the transfer walk across a
// real thread boundary with the channel mutex providing the happens-before edge.
TEST_CASE("concurrency: a Channel transfers List payloads across threads")
{
	Isolate main_iso;
	Value none;
	Value ch = builtin_channel(main_iso, nullptr, &none, 0); // unbounded

	constexpr int N = 2000;
	std::atomic<long> total{0};
	std::atomic<bool> shapes_ok{true};
	std::thread consumer([&] {
		WorkerScope w;
		long sum = 0;
		for (int i = 0; i < N; ++i)
		{
			Value a[1] = {ch};
			Value v = builtin_receive(w.iso, nullptr, a, 1);
			List l = List::from_value(v);
			if (l.size() != 2)
				shapes_ok = false;
			else
				sum += static_cast<long>(l.get(1).value().as_int()) +
				       static_cast<long>(l.get(2).value().as_int());
			release(v.as_cell());
		}
		total = sum;
	});
	std::thread producer([&] {
		WorkerScope w;
		for (int i = 1; i <= N; ++i)
		{
			List l{Variant::from_int(i), Variant::from_int(i * 2)};
			Value a[2] = {ch, l.to_value()};
			builtin_send(w.iso, nullptr, a, 2);
		}
	});
	producer.join();
	consumer.join();

	CHECK(shapes_ok.load());
	long expect = 0;
	for (int i = 1; i <= N; ++i)
		expect += i + i * 2;
	CHECK(total.load() == expect);
	drop(ch);
}

// A frozen NumArray sent through a channel is shared zero-copy: the consumer sees the same
// buffer pointer the producer froze, read concurrently while the producer still holds it.
TEST_CASE("concurrency: a frozen NumArray sent through a Channel is shared zero-copy")
{
	Isolate main_iso;
	Value none;
	Value ch = builtin_channel(main_iso, nullptr, &none, 0);

	constexpr intptr_t M = 2048;
	NumArray shared = NumArray::make_1d(M);
	double *sd = shared.detach();
	for (intptr_t i = 0; i < M; ++i)
		sd[i] = static_cast<double>(i);
	shared.make_frozen();
	const double *base = shared.data();

	std::atomic<bool> same{false};
	std::atomic<double> wsum{0};
	std::thread consumer([&] {
		WorkerScope w;
		Value a[1] = {ch};
		Value v = builtin_receive(w.iso, nullptr, a, 1);
		NumArray wa = NumArray::from_value(v);
		same = (wa.data() == base);
		double s = 0;
		for (intptr_t i = 0; i < M; ++i)
			s += wa.get(&i);
		wsum = s;
		release(v.as_cell());
	});

	Value a[2] = {ch, shared.to_value()};
	builtin_send(main_iso, nullptr, a, 2);
	consumer.join();

	CHECK(same.load()); // same frozen buffer across threads: zero copy through the channel
	double ms = 0;
	for (intptr_t i = 0; i < M; ++i)
		ms += shared.get(&i);
	CHECK(wsum.load() == ms);
	drop(ch);
}

// --- Stage 5: spawn (end-to-end through the VM) --------------------------------

// Eight spawned workers each sum a disjoint range and report through one channel; the
// main thread aggregates. Exercises thread creation/teardown, argument transfer, and
// channel coordination all through real script — heavy grist for TSan.
TEST_CASE("concurrency: spawn stress — many workers aggregate via a channel")
{
	Runtime rt;
	const char *src =
	    "function partial(lo, hi, out)\n"
	    "    var s = 0\n"
	    "    for i = lo to hi do s += i end\n"
	    "    send(out, s)\n"
	    "end\n"
	    "var out = Channel()\n"
	    "var workers = 8\n"
	    "for w = 0 to workers - 1 do\n"
	    "    spawn partial(w * 1000 + 1, w * 1000 + 1000, out)\n"
	    "end\n"
	    "var total = 0\n"
	    "for i = 1 to workers do total += receive(out) end\n"
	    "total\n";
	Variant r = rt.do_string(src);
	CHECK(r.as_int() == 32004000); // sum 1..8000
}

// Regression: `spawn` must freeze the constants reachable from the callee before fanning
// out. Many workers running the SAME function each LOADK-retain its shared String
// constant cells; a non-frozen cell's refcount is a thread-confined relaxed load/store,
// so concurrent retain/release across workers loses updates and frees a live constant —
// a heap-use-after-free. TSan misses it (the accesses are "atomic" relaxed, no race);
// ASan catches it reliably. With the freeze in vm_spawn these constants take the atomic
// SHARED_BUFFER refcount path, so this is clean; remove the freeze and ASan flags it
// within a couple of runs. The result is deterministic (each worker returns its loop
// count) so the assertion also guards the value, not just memory safety.
TEST_CASE("concurrency: spawn freezes shared constants (relaxed-refcount UAF guard)")
{
	Runtime rt;
	const char *src =
	    "function churn(n, out)\n"
	    "    var count = 0\n"
	    "    for i = 1 to n do\n"
	    "        var s = \"alpha-shared-constant\"\n"
	    "        var t = \"beta-gamma-delta-shared\"\n"
	    "        var u = \"another-shared-literal-value\"\n"
	    "        count += 1\n"
	    "    end\n"
	    "    send(out, count)\n"
	    "end\n"
	    "var out = Channel()\n"
	    "var workers = 16\n"
	    "for w = 0 to workers - 1 do\n"
	    "    spawn churn(50000, out)\n"
	    "end\n"
	    "var total = 0\n"
	    "for i = 1 to workers do total += receive(out) end\n"
	    "total\n";
	Variant r = rt.do_string(src);
	CHECK(r.as_int() == 16 * 50000); // every worker's 50000-iteration count, aggregated
}

// Regression (N10 of dev/audit-ledger-engine.md): the function that `spawn` starts is the
// cell that the table of functions shares between all the threads. vm_spawn used to add a
// reference to it and the end of the thread to remove it, without atomic operations, so
// two threads that started the same function at the same time lost references: the count
// reached zero while the table still named the function. A thread now runs a closure of
// its own, so the count of the shared one does not change while the thread lives.
TEST_CASE("concurrency: spawn does not count the shared closure of a script function")
{
	Runtime rt;
	rt.do_string("function job(x)\n    return x * 2\nend");
	GenericFunction *g = find_generic(intern("job"));
	CHECK(g != nullptr);
	if (!g || g->methods.size() != 1)
		return;
	Cell *shared = static_cast<Cell *>(g->methods[0].code);
	uint32_t before = shared->refcount();
	rt.do_string("var task = spawn job(21)");
	CHECK(shared->refcount() == before); // the handle is alive: its closure is another cell
	CHECK(rt.do_string("wait(task)").as_int() == 42);
	CHECK(shared->refcount() == before);
}

// A built-in function has no closure to copy: all the threads use the same cell, as a
// function to start or as a value, so its count is atomic from the start.
TEST_CASE("concurrency: the count of a built-in function is atomic")
{
	Runtime rt;
	GenericFunction *g = find_generic(intern("abs"));
	CHECK(g != nullptr);
	if (!g || g->methods.size() == 0)
		return;
	for (intptr_t i = 0; i < g->methods.size(); ++i)
		CHECK(static_cast<Cell *>(g->methods[i].code)->is_shared_buffer());
	Variant value = rt.do_string("abs"); // the value of the function, as `var f = abs`
	CHECK(value.value().is_cell() && value.value().as_cell()->is_shared_buffer());
	const char *src =
	    "function burst(n)\n"
	    "    var total = 0\n"
	    "    for i = 1 to n do\n"
	    "        total += wait(spawn abs(-1))\n"
	    "    end\n"
	    "    return total\n"
	    "end\n"
	    "var tasks = []\n"
	    "for i = 1 to 8 do\n"
	    "    append(tasks, spawn burst(300))\n"
	    "end\n"
	    "var total = 0\n"
	    "for t in tasks do\n"
	    "    total += wait(t)\n"
	    "end\n"
	    "total\n";
	CHECK(rt.do_string(src).as_int() == 8 * 300);
}

// --- Stage 6: pooled elementwise kernels ---------------------------------------

// Above PHON_PARALLEL_THRESHOLD the kernels fan out across the thread pool. Verify they
// compute bit-identically to a serial reference (disjoint output ranges, same arithmetic).
TEST_CASE("concurrency: pooled elementwise kernels match the scalar reference")
{
	constexpr intptr_t N = 100000; // > PHON_PARALLEL_THRESHOLD
	std::vector<double> a(N), b(N), out(N);
	for (intptr_t i = 0; i < N; ++i)
	{
		a[i] = static_cast<double>(i) * 0.5;
		b[i] = static_cast<double>(i % 7) + 1.0;
	}

	array_binop('+', out.data(), a.data(), b.data(), N);
	bool ok = true;
	for (intptr_t i = 0; i < N; ++i)
		ok = ok && out[i] == a[i] + b[i];
	CHECK(ok);

	array_binop('*', out.data(), a.data(), b.data(), N);
	ok = true;
	for (intptr_t i = 0; i < N; ++i)
		ok = ok && out[i] == a[i] * b[i];
	CHECK(ok);

	array_binop_as('-', out.data(), a.data(), 3.0, N);
	ok = true;
	for (intptr_t i = 0; i < N; ++i)
		ok = ok && out[i] == a[i] - 3.0;
	CHECK(ok);

	array_binop_sa('/', out.data(), 10.0, b.data(), N);
	ok = true;
	for (intptr_t i = 0; i < N; ++i)
		ok = ok && out[i] == 10.0 / b[i];
	CHECK(ok);
}

// Two threads driving the shared pool at once: the caller lock serializes them and each
// still fans out correctly. TSan validates the pool's synchronization.
TEST_CASE("concurrency: concurrent pooled kernels are race-free")
{
	constexpr intptr_t N = 80000;
	std::vector<double> a(N), b(N), o1(N), o2(N);
	for (intptr_t i = 0; i < N; ++i)
	{
		a[i] = static_cast<double>(i);
		b[i] = 2.0;
	}
	std::atomic<bool> ok1{true}, ok2{true};
	std::thread t1([&] {
		array_binop('+', o1.data(), a.data(), b.data(), N);
		for (intptr_t i = 0; i < N; ++i)
			if (o1[i] != a[i] + 2.0)
				ok1 = false;
	});
	std::thread t2([&] {
		array_binop('*', o2.data(), a.data(), b.data(), N);
		for (intptr_t i = 0; i < N; ++i)
			if (o2[i] != a[i] * 2.0)
				ok2 = false;
	});
	t1.join();
	t2.join();
	CHECK(ok1.load());
	CHECK(ok2.load());
}

// --- Output and errors of the threads of a script ------------------------------

struct Sinks
{
	std::string out, err;
	std::thread::id thread;
	bool same_thread = true;

	explicit Sinks(Runtime &rt) : thread(std::this_thread::get_id())
	{
		rt.set_output_hook([this](std::string_view s) { add(out, s); });
		rt.set_error_output_hook([this](std::string_view s) { add(err, s); });
	}
	void add(std::string &sink, std::string_view s)
	{
		same_thread = same_thread && std::this_thread::get_id() == thread;
		sink.append(s);
	}
};

bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

const char *FAILING = "function fail(ch)\n"
                      "    print(\"started\")\n"
                      "    throw Error(\"broken\")\n"
                      "end\n";

TEST_CASE("concurrency: threads print and fail through the hooks of the session")
{
	Runtime rt;
	Sinks sinks(rt);
	rt.do_string("function hello(ch)\n    print(\"hello\")\n    send(ch, 1)\nend\n"
	             "var ch = Channel()\nspawn hello(ch)\nreceive(ch)\nprint(\"after\")\n");
	CHECK(sinks.out == "hello\nafter\n");
	rt.do_string("print(parallel_map([1, 1], function(x)\n print(\"m\")\n return x\nend))");
	CHECK(sinks.out == "hello\nafter\nm\nm\n[1, 1]\n");

	// An error raised by `wait` belongs to the script; one that nobody can wait for is displayed.
	rt.do_string(FAILING);
	rt.do_string("var t = spawn fail(null)\ntry\n wait(t)\ncatch e\n print(e.message)\nend");
	CHECK(sinks.err.empty());
	CHECK(has(sinks.out, "started\nbroken\n"));
	rt.do_string("spawn fail(null)\nvar q = Channel()\nfunction ok(c)\n send(c, 1)\nend\nspawn ok(q)\nreceive(q)");
	for (int i = 0; i < 2000 && sinks.err.empty(); ++i)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
		rt.service_threads();
	}
	CHECK(sinks.err == "Error in a thread (function 'fail', line 3): broken\n");
	CHECK(sinks.same_thread);
}

TEST_CASE("concurrency: the error of a thread is displayed while the script waits for its value")
{
	// The script holds the handle but waits for a value that will never come. The host still
	// runs (yield hook), and can interrupt it.
	Runtime rt;
	Sinks sinks(rt);
	rt.set_yield_hook(
	    [&] {
		    if (!sinks.err.empty())
			    rt.request_interrupt();
	    },
	    1);
	for (const char *blocking : {"receive(ch)", "send(ch, 2)"})
	{
		sinks.err.clear();
		std::string message;
		try
		{
			rt.do_string(String(std::string(FAILING) + "var ch = Channel(1)\n" +
			                    (blocking[0] == 's' ? "send(ch, 1)\n" : "") + "var t = spawn fail(ch)\n" + blocking));
		}
		catch (const RuntimeError &e)
		{
			message = e.what();
		}
		CHECK(has(sinks.err, "broken"));
		CHECK(has(message, "[Interrupt]"));
	}
	rt.set_yield_hook(nullptr);
	CHECK(rt.do_string("1 + 1").as_int() == 2);
}

TEST_CASE("concurrency: a thread that outlives the script tells the host")
{
	Runtime rt;
	Sinks sinks(rt);
	std::atomic<int> calls{0};
	rt.set_thread_hook([&calls] { ++calls; });
	rt.do_string("function late(ch)\n    receive(ch)\n    throw Error(\"too late\")\nend\n"
	             "var ch = Channel()\nvar t = spawn late(ch)\n");
	CHECK(sinks.err.empty());
	rt.do_string("send(ch, 1)");
	for (int i = 0; i < 2000 && calls.load() == 0; ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	CHECK(calls.load() > 0);
	rt.service_threads();
	CHECK(has(sinks.err, "(function 'late', line 3): too late"));
	rt.service_threads();
	CHECK(sinks.err.find("too late") == sinks.err.rfind("too late")); // displayed once
	rt.set_thread_hook(nullptr);
}

} // namespace
