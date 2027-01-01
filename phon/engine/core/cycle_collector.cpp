// Phonometrica engine — the Bacon–Rajan synchronous cycle collector (§8.2).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/core/cycle_collector.hpp>

#include <phon/engine/object/class.hpp>

#include <utility>

namespace phonometrica {

// Each script thread collects its own heap (architecture §8.2): the current
// collector is thread-local, so a spawned Isolate's release()/possible_root traffic
// feeds its own candidate buffer, never another thread's.
namespace {
thread_local CycleCollector *g_collector = nullptr;
} // namespace

CycleCollector *current_collector() noexcept { return g_collector; }
void set_current_collector(CycleCollector *cc) noexcept { g_collector = cc; }

// --- refcount helpers used by trial deletion --------------------------------------
//
// Trial deletion adjusts refcounts *without* the release()/retain() side effects
// (no disposal, no re-buffering): a raw ±1 on the refcount subfield only.

namespace {

PHON_FORCE_INLINE uint32_t cc_rc(Cell *c) noexcept { return c->refcount(); }

PHON_FORCE_INLINE void cc_dec(Cell *c) noexcept { c->set_refcount(c->refcount() - 1); }

PHON_FORCE_INLINE void cc_inc(Cell *c) noexcept { c->set_refcount(c->refcount() + 1); }

// --- the four Bacon–Rajan phases -----------------------------------------------------
//
// The phases go through the object graph with a list of the cells still to visit, not by calling themselves: the depth
// of a value is set by the script (a list nested 200 000 deep, a chain of instances as long), and a call per level
// overflowed the stack of the thread, in a collection that the script did not ask for. Tracing takes a plain function
// pointer, so the list cannot travel as an argument: `t_work` names the list of the collection under way, which
// CycleCollector::collect owns. A collection can start inside another one (a finalizer run by CollectWhite), so the
// pointer is saved and restored there, like `t_condemned` below.
//
// A phase leaves the list as it found it: it visits the cells that it pushed, down to the size at its start. ScanBlack
// runs in the middle of Scan, on the same list, above the cells that Scan still has to visit.
//
// The order of the visits is not that of the recursive form (the children of a cell are visited after the cell, last
// first), and the result does not depend on it: MarkGray subtracts one reference per edge of the gray subgraph, each
// cell is traced once per phase, and a cell ends black if and only if a cell with an external reference reaches it.
//
// GREEN (acyclic) children stay out of the cycle machinery entirely: their
// refcounts are never trial-adjusted and their color is never disturbed. They are
// ordinary reference-counted objects that a garbage cycle merely points at, so
// CollectWhite releases them the normal way (running their finalizers). Everything
// below therefore guards on GREEN before touching a child.

thread_local Vector<Cell *> *t_work = nullptr;

PHON_FORCE_INLINE void trace_children(Cell *s, void (*visit)(Cell *))
{
	Class *k = get_class(s->class_id());
	if (k->trace)
		k->trace(s, visit);
}

PHON_FORCE_INLINE Cell *take_work()
{
	Cell *s = t_work->back();
	t_work->pop_back();
	return s;
}

void mark_gray(Cell *root)
{
	if (root->gc_color() == Cell::COLOR_GRAY)
		return;
	const intptr_t base = t_work->size();
	root->set_gc_color(Cell::COLOR_GRAY);
	t_work->push_back(root);
	while (t_work->size() > base)
		trace_children(take_work(), [](Cell *child) {
			if (child->gc_color() == Cell::COLOR_GREEN)
				return;
			cc_dec(child); // subtract the internal (parent→child) reference
			if (child->gc_color() != Cell::COLOR_GRAY)
			{
				// Gray from now on, so that another parent does not list it again; traced when its turn comes.
				child->set_gc_color(Cell::COLOR_GRAY);
				t_work->push_back(child);
			}
		});
}

void scan_black(Cell *root)
{
	// A live object was reached: repair the refcounts trial deletion subtracted.
	const intptr_t base = t_work->size();
	root->set_gc_color(Cell::COLOR_BLACK);
	t_work->push_back(root);
	while (t_work->size() > base)
		trace_children(take_work(), [](Cell *child) {
			if (child->gc_color() == Cell::COLOR_GREEN)
				return;
			cc_inc(child);
			if (child->gc_color() != Cell::COLOR_BLACK)
			{
				child->set_gc_color(Cell::COLOR_BLACK);
				t_work->push_back(child);
			}
		});
}

void scan(Cell *root)
{
	const intptr_t base = t_work->size();
	t_work->push_back(root);
	while (t_work->size() > base)
	{
		Cell *s = take_work();
		// Not gray any more: ScanBlack reached it from a live cell, or another parent listed it first.
		if (s->gc_color() != Cell::COLOR_GRAY)
			continue;
		if (cc_rc(s) > 0)
		{
			// An external reference survived: this object and all it reaches are live.
			scan_black(s);
		}
		else
		{
			// No external reference: provisionally garbage.
			s->set_gc_color(Cell::COLOR_WHITE);
			trace_children(s, [](Cell *child) {
				if (child->gc_color() == Cell::COLOR_GRAY)
					t_work->push_back(child);
			});
		}
	}
}

// The cells CollectWhite has condemned in the pass under way. Tracing takes a plain function
// pointer, so the list cannot travel as an argument.
thread_local Vector<Cell *> *t_condemned = nullptr;

// A white cell that is not a fresh candidate is garbage: BLACK from now on, so that no other visit takes it again.
PHON_FORCE_INLINE bool condemn(Cell *s)
{
	if (s->gc_color() != Cell::COLOR_WHITE || s->is_buffered())
		return false;
	s->set_gc_color(Cell::COLOR_BLACK);
	return true;
}

void collect_white(Cell *root)
{
	// Condemn a confirmed-garbage cell. A cell still in the candidate buffer is a fresh
	// root added mid-collection — leave it. CollectWhite goes on into the cyclic
	// (non-green) white children and releases green children the ordinary way (their
	// edges were never trial-deleted).
	//
	// The cell is NOT freed here. Garbage is a graph, not a tree: a cell can be reached
	// from two condemned parents, and a candidate root can also be a child of another
	// root's subgraph. Whichever visit comes second finds the cell BLACK and stops —
	// which requires its header to be readable still. Freeing on the first visit made
	// the second one read freed memory (and, once the allocator had reused the header
	// for its own bookkeeping, act on whatever color that happened to spell). So the
	// cell is only recorded, and CycleCollector::collect frees the whole pass at the end,
	// in any order: nothing is read through a condemned cell once it is recorded (gc_free
	// frees the buffer of the cell itself, and no finalizer runs).
	if (!condemn(root))
		return;
	// The release of a green child can run a finalizer, and a finalizer can start a collection, which has a list of
	// its own (see CycleCollector::collect): this pass keeps its list in hand.
	Vector<Cell *> *work = t_work;
	const intptr_t base = work->size();
	work->push_back(root);
	while (work->size() > base)
	{
		Cell *s = work->back();
		work->pop_back();
		trace_children(s, [](Cell *child) {
			if (child->gc_color() == Cell::COLOR_GREEN)
				release(child); // acyclic child: drop the dying cell's reference normally
			else if (condemn(child)) // black (live, or already condemned) children are skipped
				t_work->push_back(child);
		});
		t_condemned->push_back(s);
	}
}

} // namespace

// --- CycleCollector ---------------------------------------------------------------

void CycleCollector::possible_root(Cell *c) noexcept
{
	if (c->gc_color() == Cell::COLOR_PURPLE)
		return; // already a buffered root candidate
	c->set_gc_color(Cell::COLOR_PURPLE);
	if (!c->is_buffered())
	{
		c->set_buffered(true);
		m_candidates.push_back(c);
	}
}

void CycleCollector::collect_deferred(Cell *c) noexcept
{
	// The candidate is dead: nothing but its slot in the buffer names it. If the slot is found, it is given up, and the
	// cell ends like any other one, memory included. A candidate is most often a value that was shared for a moment
	// and dies soon after (the list that a loop makes of a Set, an argument, a result), so its slot is near the end of
	// the buffer, and the search is short; it stops after SEARCH_LIMIT slots, for a buffer that grew while the
	// collector was paused. Otherwise the cell is parked as before: finalized now, its memory freed by the next
	// MarkRoots (see cell_dispose).
	//
	// Not during a collection: the pass under way holds cells in lists of its own (`roots`, `kept`), which a cell
	// buffered again since the pass started may still be on.
	if (!m_collecting)
	{
		const intptr_t n = m_candidates.size();
		const intptr_t stop = n > SEARCH_LIMIT ? n - SEARCH_LIMIT : 0;
		for (intptr_t i = n - 1; i >= stop; --i)
			if (m_candidates[i] == c)
			{
				m_candidates.erase_unordered(i);
				c->set_buffered(false);
				break;
			}
	}
	cell_dispose(c);
}

void CycleCollector::collect()
{
	if (paused)
		return;

	// No candidate leaves the buffer on its own while the pass runs (see collect_deferred). A collection can start
	// inside another one, hence the saved value.
	struct Collecting
	{
		bool &flag;
		bool saved;
		explicit Collecting(bool &f) : flag(f), saved(f) { flag = true; }
		~Collecting() { flag = saved; }
	} collecting(m_collecting);

	// Snapshot the current roots. New candidates buffered during this collection
	// (e.g. a finalizer releasing a shared cell) accumulate in a fresh buffer and
	// are handled next time — keeping this pass's working set stable.
	Vector<Cell *> roots = std::move(m_candidates);
	m_candidates.clear();

	// The cells that the phases still have to visit (see t_work). Empty between two phases and between two roots.
	Vector<Cell *> work;
	struct WorkList
	{
		Vector<Cell *> *outer;
		explicit WorkList(Vector<Cell *> *list) : outer(t_work) { t_work = list; }
		~WorkList() { t_work = outer; }
	} work_list(&work);

	// MarkRoots: keep the live purple roots (painting their subgraphs gray via trial
	// deletion); drop the rest, freeing any parked (black, rc-0) candidate.
	Vector<Cell *> kept;
	Vector<Cell *> deferred;
	for (intptr_t i = 0; i < roots.size(); ++i)
	{
		Cell *s = roots[i];
		s->set_buffered(false); // no longer pending; it is being processed now
		if (s->gc_color() == Cell::COLOR_PURPLE && cc_rc(s) > 0)
		{
			mark_gray(s);
			kept.push_back(s);
		}
		else if (s->gc_color() == Cell::COLOR_BLACK && cc_rc(s) == 0)
		{
			deferred.push_back(s); // parked by collect_deferred; free below
		}
	}

	// Scan: split the gray subgraphs into live (black) and garbage (white).
	for (intptr_t i = 0; i < kept.size(); ++i)
		scan(kept[i]);

	// CollectWhite: condemn the garbage, then free it — only once every root has been
	// walked, since until then a condemned cell may be visited again (see collect_white).
	// Memory is freed bypassing the finalizer (child edges are already accounted for),
	// with the shallow gc_free hook for any auxiliary buffer.
	Vector<Cell *> condemned;
	Vector<Cell *> *outer = t_condemned;
	t_condemned = &condemned;
	for (intptr_t i = 0; i < kept.size(); ++i)
		collect_white(kept[i]);
	t_condemned = outer;
	for (intptr_t i = 0; i < condemned.size(); ++i)
	{
		Cell *c = condemned[i];
		Class *k = get_class(c->class_id());
		if (k->gc_free)
			k->gc_free(c);
		cell_free(c);
	}

	// Finally free the parked cells, whose finalizers have run already (see cell_dispose).
	for (intptr_t i = 0; i < deferred.size(); ++i)
		cell_free(deferred[i]);
}

void CycleCollector::collect_until_stable()
{
	// Garbage is finite and each pass frees some of it; a live purple root is painted
	// black and removed each pass and only re-buffered by a fresh decrement, so this
	// converges. The bound is a backstop against pathological finalizer churn.
	for (int i = 0; i < 32 && !m_candidates.empty(); ++i)
	{
		intptr_t before = m_candidates.size();
		collect();
		if (m_candidates.size() >= before)
			break; // no progress
	}
}

CycleCollector::~CycleCollector()
{
	// Any cells still buffered are unreachable-but-uncollected roots (e.g. teardown
	// order); clear the BUFFERED flag so a later stray release doesn't try to defer
	// against a dead collector. Their memory, if leaked, is reported by ASan.
	for (intptr_t i = 0; i < m_candidates.size(); ++i)
		m_candidates[i]->set_buffered(false);
}

void CycleCollector::cell_moved(Cell *old_ptr, Cell *new_ptr) noexcept
{
	// A buffered cell keeps at most one slot in the candidate buffer; repoint it.
	for (intptr_t i = m_candidates.size() - 1; i >= 0; --i)
		if (m_candidates[i] == old_ptr)
		{
			m_candidates[i] = new_ptr;
			return;
		}
}

// --- seams called from core/cell.hpp release() ------------------------------------

void cc_possible_root(Cell *c) noexcept
{
	if (g_collector)
		g_collector->possible_root(c);
}

void cc_cell_moved(Cell *old_ptr, Cell *new_ptr) noexcept
{
	if (g_collector)
		g_collector->cell_moved(old_ptr, new_ptr);
}

void cc_collect_deferred(Cell *c) noexcept
{
	// Finalize and park the cell (rc 0, BLACK; see cell_dispose) whether or not a
	// collector is current on this thread. The BUFFERED flag proves an owning collector
	// still exists and holds a candidate slot pointing at this cell — ~CycleCollector
	// clears the flag on any leftovers, so "buffered but the collector is gone" cannot
	// occur — and parking needs no collector context. The owning collector's next pass (at
	// the latest its Isolate's final collect_until_stable) frees the parked cell.
	//
	// The no-collector case is real, not theoretical: host code can drop the last
	// reference outside any run — e.g. Runtime::add_global overwriting a global
	// whose old value became a cycle candidate during a script. The previous
	// fallback disposed the cell here, leaving the candidate slot dangling (found
	// as a use-after-free in the Phonometrica GUI's final collection).
	if (g_collector)
	{
		g_collector->collect_deferred(c);
		return;
	}
	cell_dispose(c);
}

} // namespace phonometrica
