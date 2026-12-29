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

void cell_dispose(Cell *cell) noexcept
{
	Class *k = get_class(cell->class_id());
	if (k->finalize)
		k->finalize(cell);
	cell_free(cell);
}

} // namespace phonometrica
