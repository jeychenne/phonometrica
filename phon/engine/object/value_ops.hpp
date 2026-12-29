// Phonometrica engine — value-level hashing and equality.
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// Structural hash/equality over any Value, dispatched through the per-class
// hooks (§6). Used as key semantics for the script Map/Set and by List search.
// Numeric types are type-exact keys: Integer 1 and Float 1.0 are distinct keys
// (cross-type numeric `==` is a language operator, resolved by dispatch in M2).

#ifndef PHON_OBJECT_VALUE_OPS_HPP
#define PHON_OBJECT_VALUE_OPS_HPP

#include <phon/engine/core/value.hpp>

namespace phonometrica {

// Hash of a key of a table or of a member of a set. Values that are the same key (per value_key_equals) hash equally.
// A String hashes by its bytes; the other cells (a List, a Table, a Set, an Array, an instance) hash by identity.
uint64_t value_hash(Value v) noexcept;

// Structural equality. Numbers are equal by value (2 and 2.0). Two distinct String cells with the same bytes are equal;
// two cells of a class without an equals hook are equal only by identity.
bool value_equals(Value a, Value b) noexcept;

// Whether two values are the same key of a table or the same member of a set: value_equals() for numbers and texts,
// identity for a cell of a class that hashes by identity. A List is found in a set if it is the same one, not one with
// the same content: with value_equals(), a list with the same content was found whenever the two addresses happened
// to hash alike (one lookup in 128 in a small set).
bool value_key_equals(Value a, Value b) noexcept;

// Equality of the script operator `==`: numbers compare by value (2 == 2.0), and the elements of a List, the values
// of a Table and the members of a Set are compared in the same way, so that [2.0] == [2] and {2.0} == {2}. It differs
// from value_equals() only for NaN, which is not equal to itself. The comparison goes MAX_COMPARISON_DEPTH levels deep
// (the hooks of List, Table and Set call back into this function, once per level of nesting). Beyond that, two values
// are equal only if they are the same one, and `comparison_too_deep_hook` is called, for the interpreter to turn the
// comparison into an error of the script: the result is then not that of a comparison of the contents.
bool value_equivalent(Value a, Value b) noexcept;

constexpr int MAX_COMPARISON_DEPTH = 1000;

// Set by the VM (vm/isolate.cpp); null in a program that has none. This layer cannot raise an error of the script.
extern void (*comparison_too_deep_hook)() noexcept;

// Three-way order over two values (references are dereferenced first). Numbers compare
// numerically (cross-type Integer/Float by value); Strings lexicographically. On an
// orderable pair, sets `out` to -1/0/1 and returns true; returns false for a pair with
// no defined order (e.g. mixed number/String, or a type without ordering). This is the
// single source of ordering used by both the interpreter's `<`/`<=` and the sorted list
// functions; the caller decides how to report an unorderable pair. NaN has no order: `out`
// is 0 although value_equivalent() is false. The interpreter makes every comparison with it
// false, and the list functions place it last.
bool value_compare(Value a, Value b, int &out) noexcept;

// Functors for using Value as a FlatHashMap/FlatHashSet key (the script Map/Set).
struct ValueHash
{
	uint64_t operator()(Value v) const noexcept { return value_hash(v); }
};

struct ValueEqual
{
	bool operator()(Value a, Value b) const noexcept { return value_key_equals(a, b); }
};

} // namespace phonometrica

#endif // PHON_OBJECT_VALUE_OPS_HPP
