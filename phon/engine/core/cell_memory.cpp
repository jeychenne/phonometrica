// Phonometrica engine — cell allocation backend and finalizer dispatch.
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// M1 uses the FOREIGN allocation path exclusively (design/architecture.md §11.5):
// cells are sys_alloc'd and carry size-class byte SC_FOREIGN, so growth is a
// realloc and deallocation is a sys_free that can happen on any thread. The
// Isolate-arena path (real size classes, arena free lists) replaces this in M4;
// only this file changes.

#include <phon/engine/core/cell.hpp>

#include <phon/engine/base/alloc.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/object/class.hpp>

#ifdef PHON_CELL_THREAD_GUARD
#include <cstdio>
#include <cstdlib>
#include <unordered_set>
#if defined(__GLIBC__) || defined(__APPLE__)
#include <execinfo.h>
#endif
#endif

namespace phonometrica {

#ifdef PHON_CELL_THREAD_GUARD
// See cell.hpp. The cells that a guest thread allocated inside its scope are its own;
// those still alive when the scope ends were handed to the owner (a result, the message
// of an exception), which is a transfer and not a concurrent use.
namespace {
thread_local int t_guest_depth = 0;
thread_local std::unordered_set<const Cell *> *t_guest_cells = nullptr;
} // namespace

CellGuestScope::CellGuestScope() noexcept
{
	if (t_guest_depth++ == 0)
		t_guest_cells = new std::unordered_set<const Cell *>();
}

CellGuestScope::~CellGuestScope()
{
	if (--t_guest_depth == 0)
	{
		delete t_guest_cells;
		t_guest_cells = nullptr;
	}
}

bool cell_guest_active() noexcept
{
	return t_guest_depth > 0;
}

void cell_guest_check(const Cell *cell, const char *operation) noexcept
{
	if (t_guest_depth == 0 || cell->is_frozen() || t_guest_cells->count(cell))
		return;
	std::fprintf(stderr, "PHON_CELL_THREAD_GUARD: %s on a cell of another thread (class %u) from a guest thread\n",
	             operation, static_cast<unsigned>(cell->class_id()));
#if defined(__GLIBC__) || defined(__APPLE__)
	void *frames[48];
	backtrace_symbols_fd(frames, backtrace(frames, 48), 2);
#endif
	std::abort();
}

static void guest_owns(const Cell *cell) noexcept
{
	if (t_guest_depth > 0)
		t_guest_cells->insert(cell);
}

static void guest_forgets(const Cell *cell) noexcept
{
	if (t_guest_depth > 0)
		t_guest_cells->erase(cell);
}
#else
static inline void guest_owns(const Cell *) noexcept {}
static inline void guest_forgets(const Cell *) noexcept {}
#endif

static Cell *cell_init(void *memory, uint32_t class_id)
{
	Cell *c = static_cast<Cell *>(memory);
	c->set_header(class_id, Cell::SC_FOREIGN);
	// Refcount 1, no flags. The persistent GC color is fixed at birth from the
	// class: acyclic classes are GREEN forever (so `release` never buffers them as
	// cycle candidates); potentially-cyclic classes start BLACK ("assumed live").
	uint32_t color = get_class(class_id)->is_acyclic() ? Cell::COLOR_GREEN : Cell::COLOR_BLACK;
	c->rc_bits = 1u | (color << Cell::COLOR_SHIFT);
	guest_owns(c);
	return c;
}

Cell *cell_alloc(uint32_t class_id, intptr_t total_size)
{
	PHON_ASSERT(total_size >= static_cast<intptr_t>(sizeof(Cell)));
	return cell_init(sys_alloc(total_size), class_id);
}

Cell *cell_try_alloc(uint32_t class_id, intptr_t total_size) noexcept
{
	PHON_ASSERT(total_size >= static_cast<intptr_t>(sizeof(Cell)));
	void *memory = sys_try_alloc(total_size);
	return memory ? cell_init(memory, class_id) : nullptr;
}

Cell *cell_realloc(Cell *cell, intptr_t new_total_size)
{
	PHON_ASSERT(cell != nullptr);
	PHON_ASSERT_MSG(cell->size_class() == Cell::SC_FOREIGN,
	                "cell_realloc: only FOREIGN cells realloc in place (M1)");
	PHON_ASSERT_MSG(cell->is_unique(), "cell_realloc: cell must be uniquely owned");
	PHON_ASSERT(new_total_size >= static_cast<intptr_t>(sizeof(Cell)));
	// A buffered cell (a live cycle-collection candidate) may move here; the collector
	// holds a raw pointer to it, so repoint that slot if realloc relocates the cell.
	bool was_buffered = cell->is_buffered();
	PHON_CELL_GUEST_CHECK(cell, "reallocation");
	guest_forgets(cell);
	Cell *moved = static_cast<Cell *>(sys_realloc(cell, new_total_size));
	guest_owns(moved);
	if (was_buffered && moved != cell)
		cc_cell_moved(cell, moved);
	return moved;
}

void cell_free(Cell *cell) noexcept
{
	if (cell == nullptr)
		return;
	guest_forgets(cell);
	switch (cell->size_class())
	{
	case Cell::SC_FOREIGN:
		sys_free(cell);
		break;
	default:
		// The Isolate-arena and large paths land here in M4.
		PHON_UNREACHABLE_MSG("cell_free: non-FOREIGN size class not supported until M4");
	}
}

// --- the end of a cell ---
//
// A finalizer releases the cells that its cell owns, and their finalizers run inside it: the finalizer of a List
// inside that of the List that holds it, and so on. The depth of these calls is the depth of the value, which the
// script sets (a list nested 200 000 deep, a chain of instances as long), and a call per level overflowed the stack of
// the thread when the value was released. Beyond FINALIZER_DEPTH levels, a cell is therefore listed instead, and the
// call that started the chain ends the listed cells one after the other, each with the same allowance. All of them are
// ended before that first call returns, so the caller of release() sees no difference; within the limit, the order is
// the one that it always was.
//
// A listed cell keeps the header that it had when its last reference went away (a count of 1, which nothing will
// decrement again), and `finish` reads the BUFFERED bit when its turn comes: a collection that ran in between (started
// by a finalizer) has seen a candidate with a reference, kept it, and taken it out of the buffer.

namespace {

constexpr int FINALIZER_DEPTH = 64;

thread_local int t_finalizer_depth = 0;
// The cells listed by the chain under way, or null: the list is only made when a chain reaches the limit, and the
// first call of the chain frees it.
thread_local Vector<Cell *> *t_dying = nullptr;

PHON_FORCE_INLINE void finish(Cell *cell, Class *k) noexcept
{
	if (PHON_UNLIKELY(cell->is_buffered()))
	{
		// A candidate of the cycle collector. Its memory cannot be freed (it still sits in the candidate vector), so
		// it is parked: refcount 0, color BLACK, freed by the next MarkRoots. Its finalizer runs now, as for any other
		// cell: a dead container must not go on owning its elements, whose refcounts say whether they are shared
		// (copy on write, is_spent_reference).
		cell->set_refcount(0);
		cell->set_gc_color(Cell::COLOR_BLACK);
		if (k->finalize)
			k->finalize(cell);
		return;
	}
	if (k->finalize)
		k->finalize(cell);
	cell_free(cell);
}

PHON_NOINLINE void list_dying(Cell *cell) noexcept
{
	if (!t_dying)
		t_dying = new Vector<Cell *>();
	t_dying->push_back(cell);
}

PHON_NOINLINE void finish_dying() noexcept
{
	// The finalizers that run here can list more cells, on the same list.
	Vector<Cell *> *dying = t_dying;
	while (!dying->empty())
	{
		Cell *c = dying->back();
		dying->pop_back();
		finish(c, get_class(c->class_id()));
	}
	t_dying = nullptr;
	delete dying;
}

} // namespace

void cell_dispose(Cell *cell) noexcept
{
	Class *k = get_class(cell->class_id());
	// A cell of an acyclic class (a text, a file, an Array) holds no value that can hold it in turn: its finalizer
	// goes as deep as the classes go, not as the data, and it is never a candidate of the collector. It ends as it
	// always did.
	if (k->is_acyclic())
	{
		if (k->finalize)
			k->finalize(cell);
		cell_free(cell);
		return;
	}
	if (!k->finalize)
	{
		finish(cell, k); // nothing runs inside
		return;
	}
	if (t_finalizer_depth == 0)
	{
		t_finalizer_depth = 1;
		finish(cell, k);
		if (PHON_UNLIKELY(t_dying != nullptr))
			finish_dying();
		t_finalizer_depth = 0;
		return;
	}
	if (PHON_UNLIKELY(t_finalizer_depth >= FINALIZER_DEPTH))
	{
		list_dying(cell);
		return;
	}
	++t_finalizer_depth;
	finish(cell, k);
	--t_finalizer_depth;
}

} // namespace phonometrica
