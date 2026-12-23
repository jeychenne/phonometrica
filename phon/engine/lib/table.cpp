// Phonometrica engine — Table standard library (architecture §12).
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// Ported from the old engine's func_table.hpp. Queries take `const Table &`;
// mutators take `Table &` (write-back ref, copy-on-write like the List module).
// Table/Set are unordered (DEVIATIONS M1 #7), so keys()/values() come back in
// unspecified order. `contains` distinguishes a stored null from a missing key —
// the one thing an indexed read (which yields null for both) cannot do.

#include <phon/engine/lib/lib.hpp>
#include <phon/engine/runtime/native_traits.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/set.hpp>
#include <phon/engine/types/table.hpp>

#include <algorithm>
#include <iterator>

namespace phonometrica {

void register_table_lib()
{
	// --- queries ---
	register_function("contains", [](const Table &t, Variant key) { return t.contains(key); });
	register_function("is_empty", [](const Table &t) { return t.empty(); });
	// get(t, key, default): the default replaces a missing key only. A stored false or null is returned as it is, contrary
	// to `t[key] or default`.
	register_function("get", [](const Table &t, Variant key, Variant fallback) {
		return t.contains(key) ? t.get(key) : fallback;
	});
	register_function("keys", [](const Table &t) { return t.keys(); });
	register_function("values", [](const Table &t) { return t.values(); });

	// --- in-place mutators (the `Table &` parameter writes back to the caller) ---
	register_function("remove", [](Table &t, Variant key) { t.remove(key); });
	register_function("clear", [](Table &t) { t.clear(); });

	// --- Set: `Set()` and `Set(list)` make one (a literal cannot be empty, since `{}`
	// is a Table); the queries and mutators mirror the Table ones ---
	register_function("Set", []() { return Set(); });
	register_function("Set", [](const List &items) {
		Set s;
		for (intptr_t i = 1; i <= items.size(); ++i)
			s.add(items.get(i));
		return s;
	});
	register_function("contains", [](const Set &s, Variant item) { return s.contains(item); });
	register_function("is_empty", [](const Set &s) { return s.empty(); });
	register_function("insert", [](Set &s, Variant item) { s.add(item); });
	register_function("remove", [](Set &s, Variant item) { s.remove(item); });
	register_function("clear", [](Set &s) { s.clear(); });

	// Set operations: a new set. An item that is in both sets is that of the first one ({2} and {2.0}). The items have no
	// order, so std::set_union() and the like, which need sorted ranges, cannot be used.
	register_function("unite", [](const Set &a, const Set &b) {
		Set out = a;
		std::copy(b.begin(), b.end(), std::inserter(out, out.end()));
		return out;
	});
	register_function("intersect", [](const Set &a, const Set &b) {
		Set out;
		std::copy_if(a.begin(), a.end(), std::inserter(out, out.end()), [&b](const Value &item) { return b.contains(item); });
		return out;
	});
	register_function("subtract", [](const Set &a, const Set &b) {
		Set out;
		std::copy_if(a.begin(), a.end(), std::inserter(out, out.end()), [&b](const Value &item) { return !b.contains(item); });
		return out;
	});

	// Not a version of contains(), since a set can be an item of another set.
	register_function("is_subset", [](const Set &a, const Set &b) {
		return a.size() <= b.size() && std::all_of(a.begin(), a.end(), [&b](const Value &item) { return b.contains(item); });
	});
}

} // namespace phonometrica
