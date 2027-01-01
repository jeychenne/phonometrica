// Phonometrica engine — Table and Set implementation.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Both wrap the engine's one hash table (FlatHashMap/FlatHashSet) in a stable,
// copy-on-write cell. The wrapper drives retain/release on the contained cells;
// the table drives the hashing. Structural-equality keys mean the *stored* cell
// may differ from a query cell, so mutators release the stored value found via
// the table, never the caller's argument.

#include <phon/engine/types/table.hpp>
#include <phon/engine/types/set.hpp>

#include <phon/engine/core/reference.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/value_ops.hpp>
#include <phon/engine/types/list.hpp>

#include <new>

namespace phonometrica {

namespace {

PHON_FORCE_INLINE void retain_value(Value v) noexcept
{
	if (v.owns_cell())
		retain(v.cell_ptr());
}
PHON_FORCE_INLINE void release_value(Value v) noexcept
{
	if (v.owns_cell())
		release(v.cell_ptr());
}

// --- Table cell hooks ---

void table_finalize(Cell *c)
{
	auto *m = reinterpret_cast<TableCell *>(c);
	for (auto &e : m->table)
	{
		release_value(e.first);
		release_value(e.second);
	}
	m->table.~TableStorage();
}

// Enumerate contained cells (keys and values) for the cycle collector (§8.2). A key
// can never be a reference — you cannot take a `ref` to a Table key — so `is_cell`
// suffices for it and duplication (table_clone) need not treat keys specially. Only a
// *value* could become a reference box (not yet supported); that would use `owns_cell`.
void table_trace(Cell *c, void (*visit)(Cell *))
{
	auto *m = reinterpret_cast<TableCell *>(c);
	for (auto &e : m->table)
	{
		if (e.first.is_cell()) // a key is never a reference
			visit(e.first.as_cell());
		if (e.second.owns_cell()) // a value may be a reference box (§7)
			visit(e.second.cell_ptr());
	}
}

// Free the hash buffer of a white (garbage) table WITHOUT releasing its entries —
// the collector already accounted for those edges (§8.2 collect_white).
void table_gc_free(Cell *c)
{
	reinterpret_cast<TableCell *>(c)->table.~TableStorage();
}

TableCell *table_alloc()
{
	Cell *c = cell_alloc(CID_TABLE, static_cast<intptr_t>(sizeof(TableCell)));
	auto *m = reinterpret_cast<TableCell *>(c);
	::new (&m->table) TableStorage();
	return m;
}

TableCell *table_clone(TableCell *s)
{
	Cell *c = cell_alloc(CID_TABLE, static_cast<intptr_t>(sizeof(TableCell)));
	auto *m = reinterpret_cast<TableCell *>(c);
	::new (&m->table) TableStorage(s->table); // copies Value bits (no refcount)
	for (auto &e : m->table)               // now claim references on the copies
	{
		e.second = element_for_copy(e.second);
		retain_value(e.first);
		retain_value(e.second);
	}
	return m;
}

bool table_structural_equals(const Cell *a, const Cell *b)
{
	auto *ma = reinterpret_cast<TableCell *>(const_cast<Cell *>(a));
	auto *mb = reinterpret_cast<TableCell *>(const_cast<Cell *>(b));
	if (ma->table.size() != mb->table.size())
		return false;
	for (auto &e : ma->table)
	{
		auto it = mb->table.find(e.first);
		if (it == mb->table.end() || !value_equivalent(e.second, it->second))
			return false;
	}
	return true;
}

// --- Set cell hooks ---

void set_finalize(Cell *c)
{
	auto *s = reinterpret_cast<SetCell *>(c);
	for (const Value &k : s->table)
		release_value(k);
	s->table.~SetTable();
}

// Enumerate contained cells (members) for the cycle collector (§8.2).
void set_trace(Cell *c, void (*visit)(Cell *))
{
	auto *s = reinterpret_cast<SetCell *>(c);
	for (const Value &k : s->table)
		if (k.is_cell())
			visit(k.as_cell());
}

// Free the hash buffer of a white (garbage) set WITHOUT releasing its members.
void set_gc_free(Cell *c)
{
	reinterpret_cast<SetCell *>(c)->table.~SetTable();
}

SetCell *set_alloc()
{
	Cell *c = cell_alloc(CID_SET, static_cast<intptr_t>(sizeof(SetCell)));
	auto *s = reinterpret_cast<SetCell *>(c);
	::new (&s->table) SetTable();
	return s;
}

SetCell *set_clone(SetCell *src)
{
	Cell *c = cell_alloc(CID_SET, static_cast<intptr_t>(sizeof(SetCell)));
	auto *s = reinterpret_cast<SetCell *>(c);
	::new (&s->table) SetTable(src->table);
	for (const Value &k : s->table)
		retain_value(k);
	return s;
}

// Whether every member of `a` has a member of `b` that compares equal as with `==`. Hashing finds it first; members
// that hash by identity (a list, a table...) can be equal without being the same member, so they are then looked for
// one by one.
bool set_members_in(SetCell *a, SetCell *b)
{
	for (const Value &k : a->table)
	{
		if (b->table.contains(k))
			continue;
		bool found = false;
		for (const Value &m : b->table)
		{
			if (value_equivalent(k, m))
			{
				found = true;
				break;
			}
		}
		if (!found)
			return false;
	}
	return true;
}

// Two sets are equal if they have the same size and every member of each one has a member of the other one that
// compares equal (both ways: {[2], [2]} has two distinct lists and must not equal {[2], [3]}).
bool set_structural_equals(const Cell *a, const Cell *b)
{
	auto *sa = reinterpret_cast<SetCell *>(const_cast<Cell *>(a));
	auto *sb = reinterpret_cast<SetCell *>(const_cast<Cell *>(b));
	if (sa->table.size() != sb->table.size())
		return false;
	return set_members_in(sa, sb) && set_members_in(sb, sa);
}

Class g_table_class;
Class g_set_class;

} // namespace

void register_table_class()
{
	g_table_class.id = CID_TABLE;
	g_table_class.name = "Table";
	g_table_class.base = get_class(CID_OBJECT);
	g_table_class.flags = CLASS_BUILTIN | CLASS_VALUE; // may contain itself -> cyclic
	g_table_class.instance_size = static_cast<intptr_t>(sizeof(TableCell));
	g_table_class.finalize = &table_finalize;
	g_table_class.trace = &table_trace;
	g_table_class.gc_free = &table_gc_free;
	g_table_class.equals = &table_structural_equals;
	register_class(&g_table_class);
}

void register_set_class()
{
	g_set_class.id = CID_SET;
	g_set_class.name = "Set";
	g_set_class.base = get_class(CID_OBJECT);
	g_set_class.flags = CLASS_BUILTIN | CLASS_VALUE;
	g_set_class.instance_size = static_cast<intptr_t>(sizeof(SetCell));
	g_set_class.finalize = &set_finalize;
	g_set_class.trace = &set_trace;
	g_set_class.gc_free = &set_gc_free;
	g_set_class.equals = &set_structural_equals;
	register_class(&g_set_class);
}

// ---------------------------------------------------------------------------
// Table
// ---------------------------------------------------------------------------

Table::Table() : m_impl(Handle<TableCell>::adopt(table_alloc())) {}

Table Table::from_value(Value v) noexcept
{
	PHON_ASSERT(v.is_cell() && v.as_cell()->class_id() == CID_TABLE);
	return Table(Handle<TableCell>(reinterpret_cast<TableCell *>(v.as_cell())));
}

Table Table::adopt(Value v) noexcept
{
	PHON_ASSERT(v.is_cell() && v.as_cell()->class_id() == CID_TABLE);
	return Table(Handle<TableCell>::adopt(reinterpret_cast<TableCell *>(v.as_cell())));
}

TableCell *Table::detach()
{
	if (m_impl.unique())
		return m_impl.get();
	TableCell *clone = table_clone(m_impl.get());
	m_impl = Handle<TableCell>::adopt(clone);
	return clone;
}

void Table::set(const Variant &key, const Variant &value)
{
	TableCell *m = detach();
	Value k = key.value();
	Value v = value.value();
	auto it = m->table.find(k);
	if (it != m->table.end())
	{
		retain_value(v);
		release_value(it->second);
		it->second = v;
	}
	else
	{
		retain_value(k);
		retain_value(v);
		m->table.insert(k, v);
	}
}

Variant Table::get(const Variant &key) const
{
	TableCell *m = m_impl.get();
	auto it = m->table.find(key.value());
	if (it == m->table.end())
		return Variant();
	return Variant(deref(it->second)); // a value may be a reference (§7)
}

Value *Table::detached_value_slot(const Variant &key)
{
	TableCell *m = detach();
	auto it = m->table.find(key.value());
	return it == m->table.end() ? nullptr : &it->second;
}

bool Table::contains(const Variant &key) const
{
	return m_impl->table.contains(key.value());
}

bool Table::remove(const Variant &key)
{
	TableCell *m = detach();
	auto it = m->table.find(key.value());
	if (it == m->table.end())
		return false;
	release_value(it->first); // stored key (may differ from the query cell)
	release_value(it->second);
	m->table.erase(key.value());
	return true;
}

void Table::clear()
{
	if (m_impl->table.empty())
		return;
	TableCell *m = detach();
	for (auto &e : m->table)
	{
		release_value(e.first);
		release_value(e.second);
	}
	m->table.clear();
}

List Table::keys() const
{
	List out;
	for (auto &e : m_impl->table)
		out.append(Variant(e.first));
	return out;
}

List Table::values() const
{
	List out;
	for (auto &e : m_impl->table)
		out.append(Variant(e.second));
	return out;
}

bool Table::operator==(const Table &o) const noexcept
{
	if (m_impl.get() == o.m_impl.get())
		return true;
	return table_structural_equals(&m_impl->header, &o.m_impl->header);
}

// ---------------------------------------------------------------------------
// Set
// ---------------------------------------------------------------------------

Set::Set() : m_impl(Handle<SetCell>::adopt(set_alloc())) {}

Set Set::from_value(Value v) noexcept
{
	PHON_ASSERT(v.is_cell() && v.as_cell()->class_id() == CID_SET);
	return Set(Handle<SetCell>(reinterpret_cast<SetCell *>(v.as_cell())));
}

SetCell *Set::detach()
{
	if (m_impl.unique())
		return m_impl.get();
	SetCell *clone = set_clone(m_impl.get());
	m_impl = Handle<SetCell>::adopt(clone);
	return clone;
}

std::pair<SetTable::iterator, bool> Set::insert_value(Value v)
{
	auto r = detach()->table.insert(v);
	if (r.second)
		retain_value(v);
	return r;
}

bool Set::add(const Variant &v)
{
	return insert_value(v.value()).second;
}

Set::const_iterator Set::insert(const_iterator, const Variant &v)
{
	return insert_value(v.value()).first;
}

bool Set::contains(const Variant &v) const
{
	return m_impl->table.contains(v.value());
}

bool Set::remove(const Variant &v)
{
	SetCell *s = detach();
	auto it = s->table.find(v.value());
	if (it == s->table.end())
		return false;
	Value stored = *it; // the actual stored cell (structural-equality keys)
	s->table.erase(v.value());
	release_value(stored);
	return true;
}

void Set::clear()
{
	if (m_impl->table.empty())
		return;
	SetCell *s = detach();
	for (const Value &k : s->table)
		release_value(k);
	s->table.clear();
}

List Set::to_list() const
{
	List out;
	for (const Value &k : m_impl->table)
		out.append(Variant(k));
	return out;
}

bool Set::operator==(const Set &o) const noexcept
{
	if (m_impl.get() == o.m_impl.get())
		return true;
	return set_structural_equals(&m_impl->header, &o.m_impl->header);
}

} // namespace phonometrica
