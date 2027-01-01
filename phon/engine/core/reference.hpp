// Phonometrica engine — reading through a first-class reference.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// `deref` is the single-branch ZVAL_DEREF of design/references.md §5: it turns a
// reference Value into the value it currently stands for. It lives in this low
// header (rather than vm/function.hpp) so every layer — dispatch, containers,
// value_ops — can read through a reference without depending on the VM. The box
// itself is vm/function.hpp's UpvalueCell; only its first members are needed here
// (a static_assert in vm/function.hpp keeps the two layouts in agreement).

#ifndef PHON_CORE_REFERENCE_HPP
#define PHON_CORE_REFERENCE_HPP

#include <phon/engine/core/cell.hpp>
#include <phon/engine/core/value.hpp>

namespace phonometrica {

// Layout-compatible prefix of the reference box: the value it stands for is *slot,
// which is `closed` unless the box still tracks a stack register.
struct RefBoxView
{
	Cell header;
	Value *slot;
	Value closed;
};

// Read through a first-class reference (identity for a non-reference). One predicted
// branch; an indirection only for actual references.
PHON_FORCE_INLINE Value deref(Value v) noexcept
{
	return v.is_reference() ? *reinterpret_cast<const RefBoxView *>(v.as_reference_box())->slot
	                        : v;
}

// For the value `v` of an element or field: a box that owns its value and that nothing
// but this slot refers to. The reference it was made for (a `ref` argument, the variable
// of a by-reference loop) is gone, so it only stands for a plain value: it must not be
// written through on behalf of a container that others share, nor shared with a copy.
PHON_FORCE_INLINE bool is_spent_reference(Value v) noexcept
{
	if (!v.is_reference())
		return false;
	const auto *box = reinterpret_cast<const RefBoxView *>(v.as_reference_box());
	return box->slot == &box->closed && box->header.refcount() == 1;
}

// The value a copy of a container takes for the element or field `v` (borrowed): the
// plain value of a spent reference; a live reference stays shared (references.md §7).
PHON_FORCE_INLINE Value element_for_copy(Value v) noexcept
{
	return is_spent_reference(v) ? deref(v) : v;
}

} // namespace phonometrica

#endif // PHON_CORE_REFERENCE_HPP
