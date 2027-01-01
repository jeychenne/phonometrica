// Phonometrica engine — value-level hashing and equality implementation.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/object/value_ops.hpp>

#include <cmath>

#include <phon/engine/base/bits.hpp>
#include <phon/engine/core/cell.hpp>
#include <phon/engine/core/hash.hpp>
#include <phon/engine/core/reference.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/types/string.hpp> // String comparison for value_compare

namespace phonometrica {

uint64_t value_hash(Value v) noexcept
{
	v = deref(v); // a reference hashes as the value it stands for
	if (v.is_double())
	{
		double d = v.as_double();
		// A Float with an integral value hashes like the Integer it equals (2.0 like 2, -0.0 like 0), so that they are
		// the same key of a table or member of a set, as value_equals() says.
		if (d == std::floor(d) && d >= double(Value::INT_MIN_VALUE) && d <= double(Value::INT_MAX_VALUE))
			return hash_mix(Value::make_int(static_cast<int64_t>(d)).bits());
		return hash_mix(bit_cast<uint64_t>(d));
	}
	if (v.is_cell())
	{
		Cell *c = v.as_cell();
		Class *k = get_class(c->class_id());
		if (k->hash)
			return k->hash(c);
		return hash_mix(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(c)));
	}
	// int / symbol / immediate: the bits are the canonical key.
	return hash_mix(v.bits());
}

bool value_equals(Value a, Value b) noexcept
{
	a = deref(a); // compare the values references stand for, not the boxes
	b = deref(b);
	if (a.bits() == b.bits())
		return true; // identical: same immediate/int/symbol/double-bits/cell pointer
	if (a.is_cell() && b.is_cell())
	{
		Cell *ca = a.as_cell();
		Cell *cb = b.as_cell();
		if (ca->class_id() != cb->class_id())
			return false;
		Class *k = get_class(ca->class_id());
		return k->equals ? k->equals(ca, cb) : false;
	}
	// Numbers are equal by value: -0.0 and +0.0, and an Integer and a Float with the same value (2 and 2.0). Integers
	// have 48 bits, so their conversion to double is exact.
	if (a.is_number() && b.is_number())
		return a.to_double() == b.to_double();
	return false;
}

bool value_key_equals(Value a, Value b) noexcept
{
	a = deref(a);
	b = deref(b);
	if (a.bits() == b.bits())
		return true;
	if (a.is_cell() && b.is_cell())
	{
		Cell *ca = a.as_cell();
		Cell *cb = b.as_cell();
		if (ca->class_id() != cb->class_id())
			return false;
		// The hash decides which keys are compared at all: a class without a hash hook is hashed by the address of the
		// cell, so two of its cells are the same key only if they are the same cell.
		Class *k = get_class(ca->class_id());
		return k->hash && k->equals ? k->equals(ca, cb) : false;
	}
	if (a.is_number() && b.is_number())
		return a.to_double() == b.to_double();
	return false;
}

void (*comparison_too_deep_hook)() noexcept = nullptr;

bool value_equivalent(Value a, Value b) noexcept
{
	a = deref(a);
	b = deref(b);
	if (a.is_number() && b.is_number())
		return a.to_double() == b.to_double();

	// The hooks of List and Table call back into this function for their elements: bound the recursion so that a
	// value nested very deep does not overflow the stack. Beyond the bound, only identity counts, and the VM is told,
	// since two values with the same content are then found different (audit of the engine, N16).
	static thread_local int depth = 0;
	if (depth >= MAX_COMPARISON_DEPTH)
	{
		if (a.bits() != b.bits() && comparison_too_deep_hook)
			comparison_too_deep_hook();
		return a.bits() == b.bits();
	}
	++depth;
	bool result = value_equals(a, b);
	--depth;
	return result;
}

bool value_compare(Value a, Value b, int &out) noexcept
{
	a = deref(a);
	b = deref(b);
	if (a.is_number() && b.is_number())
	{
		double x = a.to_double(), y = b.to_double();
		out = x < y ? -1 : (x > y ? 1 : 0);
		return true;
	}
	if (a.is_cell() && b.is_cell() && a.as_cell()->class_id() == CID_STRING &&
	    b.as_cell()->class_id() == CID_STRING)
	{
		int c = String::from_value(a).compare(String::from_value(b).view());
		out = c < 0 ? -1 : (c > 0 ? 1 : 0);
		return true;
	}
	return false;
}

} // namespace phonometrica
