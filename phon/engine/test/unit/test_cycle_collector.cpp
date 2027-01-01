// Phonometrica engine — cycle collector unit tests (architecture §8.2).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// These exercise the Bacon–Rajan collector directly on a tiny instrumented cell
// type, so reclamation is observable without the whole VM. A garbage cycle is
// reclaimed by CollectWhite, which frees memory *without* running the finalizer
// (the child edges were already accounted for), so the node counts its own death
// in BOTH the finalizer (ordinary RC free) and the gc_free hook (cycle free).

#include "test_framework.hpp"

#include <phon/engine/core/cell.hpp>
#include <phon/engine/core/value.hpp>
#include <phon/engine/core/cycle_collector.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/runtime/bootstrap.hpp>
#include <phon/engine/runtime/runtime.hpp>

using namespace phonometrica;

namespace {

int g_live = 0; // number of live GcNode cells

// A cell with two child slots — enough to build cycles that also point at a
// separate live node.
struct NodeCell
{
	Cell header;
	Value child[2];
};

void node_finalize(Cell *c)
{
	--g_live;
	auto *n = reinterpret_cast<NodeCell *>(c);
	for (Value &v : n->child)
		if (v.is_cell())
			release(v.as_cell());
}

void node_trace(Cell *c, void (*visit)(Cell *))
{
	auto *n = reinterpret_cast<NodeCell *>(c);
	for (Value &v : n->child)
		if (v.is_cell())
			visit(v.as_cell());
}

// Cycle-collector free: account for this node's death but do NOT release the child
// (the collector already balanced the child edges).
void node_gc_free(Cell *c)
{
	(void) c;
	--g_live;
}

// An acyclic (GREEN) leaf with a real finalizer — models String/File. It must be
// reclaimed *through its finalizer* even when its only referrer is a garbage cycle.
int g_leaf_live = 0;

struct LeafCell
{
	Cell header;
};

void leaf_finalize(Cell *)
{
	--g_leaf_live;
}

uint32_t leaf_cid()
{
	static uint32_t cid = [] {
		bootstrap();
		Class *k = add_class("GcLeaf", get_class(CID_OBJECT), CLASS_REF | CLASS_ACYCLIC);
		k->instance_size = static_cast<intptr_t>(sizeof(LeafCell));
		k->finalize = &leaf_finalize; // no trace / gc_free: it is acyclic
		return k->id;
	}();
	return cid;
}

Cell *make_leaf()
{
	Cell *c = cell_alloc(leaf_cid(), static_cast<intptr_t>(sizeof(LeafCell)));
	++g_leaf_live;
	return c;
}

uint32_t node_cid()
{
	static uint32_t cid = [] {
		bootstrap(); // ensure the base classes exist
		Class *k = add_class("GcNode", get_class(CID_OBJECT), CLASS_REF);
		k->instance_size = static_cast<intptr_t>(sizeof(NodeCell));
		k->finalize = &node_finalize;
		k->trace = &node_trace;
		k->gc_free = &node_gc_free;
		return k->id;
	}();
	return cid;
}

Cell *make_node()
{
	Cell *c = cell_alloc(node_cid(), static_cast<intptr_t>(sizeof(NodeCell)));
	auto *n = reinterpret_cast<NodeCell *>(c);
	n->child[0] = Value::make_null();
	n->child[1] = Value::make_null();
	++g_live;
	return c;
}

// Point `parent`'s child slot `i` at `val` (retaining it, releasing the previous).
void set_child(Cell *parent, Cell *val, int i = 0)
{
	auto *n = reinterpret_cast<NodeCell *>(parent);
	if (val)
		retain(val);
	if (n->child[i].is_cell())
		release(n->child[i].as_cell());
	n->child[i] = val ? Value::make_cell(val) : Value::make_null();
}

// RAII: install a fresh collector for a test and detach it afterwards, so no
// dangling collector pointer leaks into later test files that run scripts.
struct CollectorScope
{
	CycleCollector cc;
	CycleCollector *prev;
	CollectorScope() : prev(current_collector())
	{
		g_live = 0;
		g_leaf_live = 0;
		set_current_collector(&cc);
	}
	~CollectorScope() { set_current_collector(prev); }
};

} // namespace

TEST_CASE("gc: a self-referential node is reclaimed")
{
	CollectorScope scope;
	Cell *n = make_node();
	set_child(n, n);   // n->child = n, rc == 2 (external + self)
	release(n);        // drop the external ref: rc 1, buffered as a purple root
	CHECK(g_live == 1);
	CHECK(scope.cc.candidate_count() == 1);

	scope.cc.collect();
	CHECK(g_live == 0); // the cycle was broken and reclaimed
	CHECK(scope.cc.candidate_count() == 0);
}

TEST_CASE("gc: a two-node mutual cycle is reclaimed")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	set_child(a, b); // a->b
	set_child(b, a); // b->a  (now a.rc==2, b.rc==2)
	release(a);
	release(b); // both unreachable, each rc 1, buffered
	CHECK(g_live == 2);

	scope.cc.collect();
	CHECK(g_live == 0);
}

TEST_CASE("gc: a live cycle is NOT reclaimed while externally referenced")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	set_child(a, b);
	set_child(b, a);
	// Keep `a` externally reachable (do not release it). Only drop b's spare ref.
	release(b);
	CHECK(g_live == 2);

	scope.cc.collect();
	CHECK(g_live == 2); // both survive: `a` is a live root, `b` reachable from it

	// Now drop the external reference; the cycle becomes garbage.
	release(a);
	scope.cc.collect();
	CHECK(g_live == 0);
}

TEST_CASE("gc: a garbage cycle keeps an externally-shared live node alive")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	Cell *live = make_node(); // reachable from the cycle AND externally

	set_child(a, b, 0);    // a->b
	set_child(b, a, 0);    // b->a  (the garbage cycle)
	set_child(a, live, 1); // a->live  (an edge out of the cycle to a live node)

	release(a);
	release(b);
	// `live` is now held by a's edge and by our external ref (rc 2).
	CHECK(g_live == 3);

	scope.cc.collect();
	CHECK(g_live == 1); // a and b reclaimed; `live` survived the trial deletion
	release(live);
	CHECK(g_live == 0);
}

TEST_CASE("gc: an acyclic child of a garbage cycle is finalized, not just freed")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	Cell *leaf = make_leaf(); // GREEN, with a finalizer that must run

	set_child(a, b, 0);    // a<->b garbage cycle
	set_child(b, a, 0);
	set_child(a, leaf, 1); // the cycle's only edge to the leaf
	release(leaf);         // drop our external ref: leaf held only by the cycle now
	release(a);
	release(b);
	CHECK(g_live == 2);
	CHECK(g_leaf_live == 1);

	scope.cc.collect();
	CHECK(g_live == 0);      // the cycle is gone
	CHECK(g_leaf_live == 0); // and the acyclic leaf was finalized via normal release
}

TEST_CASE("gc: a garbage cycle keeps an externally-shared acyclic leaf alive")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	Cell *leaf = make_leaf(); // shared: referenced by the cycle AND externally

	set_child(a, b, 0);
	set_child(b, a, 0);
	set_child(a, leaf, 1); // cycle -> leaf  (leaf.rc == 2: our ref + a's edge)
	release(a);
	release(b);
	CHECK(g_leaf_live == 1);

	scope.cc.collect();
	CHECK(g_live == 0);      // cycle reclaimed
	CHECK(g_leaf_live == 1); // leaf survives — still held by our external reference
	release(leaf);
	CHECK(g_leaf_live == 0);
}

// Garbage is a graph: a condemned cell can be reached more than once in a pass. The
// collector used to free each cell on its first visit, so the second visit read a freed
// header. These three shapes cover the ways that happens; the counts are right either
// way, and it is the ASan build of this suite that fails if the early free comes back.

TEST_CASE("gc: a garbage node shared by two garbage parents is visited after it is condemned")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	Cell *shared = make_node();

	set_child(a, b, 0);      // a->b
	set_child(b, a, 0);      // b->a  (the cycle)
	set_child(a, shared, 1); // a->shared
	set_child(b, shared, 1); // b->shared  (a diamond below the cycle)

	// Drop our own reference to `shared` and let a pass find it alive, so that it is
	// no longer a candidate: it must be reached only through its two parents.
	release(shared);
	scope.cc.collect();
	CHECK(g_live == 3);
	CHECK(scope.cc.candidate_count() == 0);

	release(a);
	release(b);
	scope.cc.collect();
	CHECK(g_live == 0);
}

TEST_CASE("gc: a garbage candidate reachable from a later candidate is freed once")
{
	CollectorScope scope;
	Cell *owner = make_node();
	Cell *held = make_node();

	set_child(owner, owner, 0); // a self-cycle...
	set_child(owner, held, 1);  // ...that also holds `held`

	// `held` becomes a candidate first, then `owner`: the pass condemns `held` as a
	// root, then walks into it again from `owner`.
	release(held);
	release(owner);
	CHECK(scope.cc.candidate_count() == 2);
	scope.cc.collect();
	CHECK(g_live == 0);
}

TEST_CASE("gc: a garbage candidate reachable from an earlier candidate is freed once")
{
	CollectorScope scope;
	Cell *owner = make_node();
	Cell *held = make_node();

	set_child(owner, owner, 0);
	set_child(owner, held, 1);

	// The other order: `held` is condemned through `owner`, then met again as a root.
	release(owner);
	release(held);
	CHECK(scope.cc.candidate_count() == 2);
	scope.cc.collect();
	CHECK(g_live == 0);
}

TEST_CASE("gc: a buffered node released to zero leaves the buffer and is freed")
{
	CollectorScope scope;
	Cell *a = make_node();
	Cell *b = make_node();
	set_child(a, b); // a->b, b.rc == 2 (a's edge + our ref)

	// Decrement `b` once so it becomes a buffered (purple) candidate, then drop the
	// last reference: the collector gives up its slot, and `b` ends like any other cell.
	release(b);      // b.rc 2->1, buffered as purple candidate
	CHECK(scope.cc.candidate_count() == 1);
	set_child(a, nullptr); // a drops its edge: b.rc 1->0 while buffered
	CHECK(g_live == 1);    // b is finalized at once...
	CHECK(scope.cc.candidate_count() == 0); // ...and its memory freed (ASan checks that it is, once)

	scope.cc.collect();
	CHECK(g_live == 1);    // a still live (our ref)
	release(a);
	CHECK(g_live == 0);
}

TEST_CASE("gc: a dead candidate beyond the reach of the search is parked")
{
	// The slot of a candidate is looked for among the last SEARCH_LIMIT ones. Further back, the cell is finalized at
	// once and its memory is left to the next collection, as every dead candidate was before (audit of the engine, N13).
	CollectorScope scope;
	const intptr_t limit = CycleCollector::SEARCH_LIMIT;
	Cell *owner = make_node();
	Cell *old = make_node();
	set_child(owner, old);
	release(old); // the first candidate; `owner` holds the last reference

	Vector<Cell *> later;
	for (intptr_t i = 0; i < limit; ++i)
	{
		Cell *n = make_node();
		retain(n);
		release(n); // a live candidate, after `old` in the buffer
		later.push_back(n);
	}
	CHECK(scope.cc.candidate_count() == limit + 1);
	CHECK(g_live == limit + 2);

	set_child(owner, nullptr); // `old` dies, out of reach: parked
	CHECK(g_live == limit + 1);
	CHECK(scope.cc.candidate_count() == limit + 1);

	scope.cc.collect(); // frees `old`, keeps the others alive
	CHECK(scope.cc.candidate_count() == 0);
	CHECK(g_live == limit + 1);
	for (intptr_t i = 0; i < later.size(); ++i)
		release(later[i]);
	release(owner);
	CHECK(g_live == 0);
}

TEST_CASE("gc: a candidate that dies outside of any run is parked")
{
	// Host code can drop the last reference while no collector is current (see cc_collect_deferred): the slot stays,
	// and so does the memory, until the collector that owns the slot runs.
	CollectorScope scope;
	Cell *n = make_node();
	retain(n);
	release(n); // buffered
	set_current_collector(nullptr);
	release(n); // dead, and no collector to give the slot up
	set_current_collector(&scope.cc);
	CHECK(g_live == 0);
	CHECK(scope.cc.candidate_count() == 1);
	scope.cc.collect();
	CHECK(scope.cc.candidate_count() == 0);
}

TEST_CASE("gc: the list that a loop makes of a Set is freed when the loop ends")
{
	// The loop shares the list for a moment, which makes it a candidate; it was then parked when the loop ended, and
	// its memory waited for the next collection, which the number of candidates starts, whatever their size: 640 loops
	// over a Set of 200 000 texts held 1 GB (audit of the engine, N13).
	Runtime rt;
	rt.do_string("var words = Set()\n"
	             "for i = 1 to 50 do\n"
	             "    insert(words, \"w\" & i)\n"
	             "end\n"
	             "var seen = 0\n");
	const intptr_t before = rt.gc_candidate_count();
	rt.do_string("for k = 1 to 200 do\n"
	             "    for w in words do\n"
	             "        seen += 1\n"
	             "    end\n"
	             "end\n");
	CHECK(rt.do_string("seen").value().as_int() == 200 * 50);
	CHECK(rt.gc_candidate_count() <= before + 8); // not one per loop
}

TEST_CASE("gc: collect_if_needed respects the threshold")
{
	CollectorScope scope;
	scope.cc.threshold = 4;
	Cell *nodes[3];
	for (int i = 0; i < 3; ++i)
	{
		nodes[i] = make_node();
		set_child(nodes[i], nodes[i]);
		release(nodes[i]); // buffered
	}
	CHECK(scope.cc.candidate_count() == 3);
	scope.cc.collect_if_needed(); // below threshold (4): no collection
	CHECK(scope.cc.candidate_count() == 3);
	CHECK(g_live == 3);

	Cell *extra = make_node();
	set_child(extra, extra);
	release(extra); // 4th candidate reaches the threshold
	scope.cc.collect_if_needed();
	CHECK(g_live == 0);
}

// The depth of a value is not a limit (audit of the engine, N09): the phases of the collector and the finalizers
// took a call per level, and a chain of this length overflowed the stack of the thread.
namespace {

constexpr int DEEP = 300000;

// first -> ... -> last, DEEP nodes, with one reference on `first` held by the caller.
Cell *make_chain(Cell **last_out = nullptr)
{
	Cell *first = make_node();
	Cell *last = first;
	for (int i = 1; i < DEEP; ++i)
	{
		Cell *n = make_node();
		set_child(last, n);
		release(n); // owned by its parent only
		last = n;
	}
	if (last_out)
		*last_out = last;
	return first;
}

} // namespace

TEST_CASE("gc: a garbage ring of any length is reclaimed")
{
	CollectorScope scope;
	Cell *last = nullptr;
	Cell *first = make_chain(&last);
	set_child(last, first); // close the ring
	CHECK(g_live == DEEP);
	release(first); // garbage, and a candidate: MarkGray, Scan and CollectWhite go round the ring
	CHECK(g_live == DEEP);
	scope.cc.collect();
	CHECK(g_live == 0);
	CHECK(scope.cc.candidate_count() == 0);
}

TEST_CASE("gc: a live chain of any length is scanned, then released")
{
	CollectorScope scope;
	Cell *first = make_chain(); // every node is a candidate with a reference left (release in make_chain)
	retain(first);
	release(first); // the first one too: MarkGray, then ScanBlack over the whole chain
	CHECK(scope.cc.candidate_count() == DEEP);
	scope.cc.collect();
	CHECK(scope.cc.candidate_count() == 0);
	CHECK(g_live == DEEP);
	CHECK(first->refcount() == 1);
	auto *n = reinterpret_cast<NodeCell *>(first);
	CHECK(n->child[0].as_cell()->refcount() == 1); // the counts that trial deletion took are back

	release(first); // DEEP finalizers, each started by the one before; no candidate is left, so all are freed
	CHECK(g_live == 0);
}

TEST_CASE("gc: a parked chain of any length is released")
{
	CollectorScope scope;
	Cell *first = make_chain(); // every node is a candidate
	retain(first);
	release(first);
	release(first); // last reference of a candidate, DEEP times: finalized now, and the memory left to the collector
	CHECK(g_live == 0); // for all but the first node and the last ones, whose slots are within reach of the search
	CHECK(scope.cc.candidate_count() == DEEP - 1 - CycleCollector::SEARCH_LIMIT);
	scope.cc.collect();
	CHECK(scope.cc.candidate_count() == 0);
}

TEST_CASE("gc: finalizers beyond the depth limit all run before release returns")
{
	// Two children per node, to a depth beyond the limit on the left, and leaves along the way: every node and
	// every leaf is ended by the one release.
	CollectorScope scope;
	Cell *root = make_node();
	Cell *cur = root;
	for (int i = 0; i < 1000; ++i)
	{
		Cell *left = make_node();
		Cell *leaf = make_leaf();
		set_child(cur, left, 0);
		set_child(cur, leaf, 1);
		release(left);
		release(leaf);
		cur = left;
	}
	CHECK(g_live == 1001);
	CHECK(g_leaf_live == 1000);
	release(root);
	CHECK(g_live == 0);
	CHECK(g_leaf_live == 0);
}
