// Phonometrica engine — Table: a value-semantic dictionary.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// The script Table is a stable cell wrapping the engine's one hash table
// (FlatHashMap), keyed by Value with structural hashing/equality (architecture
// §4). The cell provides copy-on-write value semantics and drives retain/release
// on the contained key/value cells; the FlatHashMap provides the algorithm. The
// cell never moves on growth (only the table's own buffer does), so no slot
// rewriting is needed (§5.0). Iteration order is unspecified.

#ifndef PHON_TYPES_TABLE_HPP
#define PHON_TYPES_TABLE_HPP

#include <phon/engine/core/cell.hpp>
#include <phon/engine/core/flat_hash_map.hpp>
#include <phon/engine/core/handle.hpp>
#include <phon/engine/core/value.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/engine/object/value_ops.hpp>

#include <utility>

namespace phonometrica {

class List;

using TableStorage = FlatHashMap<Value, Value, ValueHash, ValueEqual>;

struct TableCell
{
	Cell header;
	TableStorage table;
};

void register_table_class();

class Table final
{
public:
	Table();

	Table(const Table &) = default;
	Table(Table &&) noexcept = default;
	Table &operator=(const Table &) = default;
	Table &operator=(Table &&) noexcept = default;

	intptr_t size() const noexcept { return m_impl->table.size(); }
	bool empty() const noexcept { return m_impl->table.empty(); }
	uint32_t use_count() const noexcept { return m_impl.use_count(); }
	bool unique() const noexcept { return m_impl.unique(); }

	void set(const Variant &key, const Variant &value);
	Variant get(const Variant &key) const; // null if absent
	bool contains(const Variant &key) const;
	// Detach (CoW) and return a pointer to the stored value for `key`, or nullptr if
	// absent — used to promote a Table value to a reference (design/references.md §7).
	Value *detached_value_slot(const Variant &key);
	// Ensure this Table is uniquely owned (CoW), so its values may be boxed in place
	// for by-reference iteration.
	void make_unique() { detach(); }
	bool remove(const Variant &key);
	void clear();

	// Keys / values as Lists (iteration order unspecified).
	List keys() const;
	List values() const;

	bool operator==(const Table &o) const noexcept;
	bool operator!=(const Table &o) const noexcept { return !(*this == o); }

	Value to_value() const noexcept { return Value::make_cell(m_impl.cell()); }
	static Table from_value(Value v) noexcept;
	// Take over a Table value's existing reference without retaining (see List::adopt):
	// the caller has already removed it from its prior owner.
	static Table adopt(Value v) noexcept;
	TableCell *cell() const noexcept { return m_impl.get(); }

private:
	explicit Table(Handle<TableCell> h) noexcept : m_impl(std::move(h)) {}
	TableCell *detach();

	Handle<TableCell> m_impl;
};

} // namespace phonometrica

#endif // PHON_TYPES_TABLE_HPP
