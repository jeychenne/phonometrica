// Phonometrica engine — the bytecode interpreter implementation.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/base/unicode.hpp>
#include <phon/engine/vm/interpreter.hpp>

#include <phon/engine/base/bits.hpp>
#include <phon/engine/base/script_error.hpp>
#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/indexer.hpp>
#include <phon/engine/object/instance.hpp>
#include <phon/engine/object/value_ops.hpp>
#include <phon/engine/lib/array_kernels.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/set.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/types/table.hpp>
#include <phon/engine/vm/debugger.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/engine/vm/isolate.hpp>
#include <phon/engine/vm/opcode.hpp>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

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

// Store into a register by *copying* a borrowed value (retain new, release old).
PHON_FORCE_INLINE void reg_copy(Value *base, int a, Value v) noexcept
{
	retain_value(v);
	release_value(base[a]);
	base[a] = v;
}
// Store into a register by *moving* an already-owned value (release old only).
PHON_FORCE_INLINE void reg_move(Value *base, int a, Value v) noexcept
{
	release_value(base[a]);
	base[a] = v;
}

// Read a stored slot (a container element or field), auto-collapsing a spent
// reference: when the slot holds a *closed* box that no one else references, move the
// value back out and drop the box, so a temporary borrow does not leave the element
// permanently boxed (design/references.md §2). Returns the
// value the slot now holds (borrowed; the caller reg_copy's it). Open boxes and shared
// boxes are read through but left in place.
PHON_FORCE_INLINE Value deref_collapse(Value *slot) noexcept
{
	Value v = *slot;
	if (!v.is_reference())
		return v;
	Value inner = deref(v);
	if (is_spent_reference(v))
	{
		retain_value(inner);          // the slot takes over the value
		*slot = inner;                // replace the reference in place
		release(v.as_reference_box()); // rc 1 -> 0: drops the box and its copy
	}
	return inner;
}

// Before a store into a stored slot: whether it holds a live reference, which must be
// written through. A spent one is collapsed, and the slot is then an ordinary one: its
// container may be shared, and must be detached before the store.
PHON_FORCE_INLINE bool holds_live_reference(Value *slot) noexcept
{
	deref_collapse(slot);
	return slot->is_reference();
}

PHON_FORCE_INLINE bool truthy(Value v) noexcept { return !(v.is_null() || v.is_false()); }

bool is_string(Value v) { return v.is_cell() && class_of(v) == CID_STRING; }
bool is_list(Value v) { return v.is_cell() && class_of(v) == CID_LIST; }
bool is_table(Value v) { return v.is_cell() && class_of(v) == CID_TABLE; }
bool is_set(Value v) { return v.is_cell() && class_of(v) == CID_SET; }
bool is_array(Value v) { return v.is_cell() && class_of(v) == CID_ARRAY; }

// Render a numeric NumArray (design §9). 1-D as `[a, b, c]`, 2-D row-major (natural
// reading order) with `;` between rows; higher ranks list elements column-major with a
// shape prefix. Elements are doubles.
String array_to_string(const ArrayCell *a)
{
	auto elem = [&](intptr_t off) { return String::convert(a->buf->data[off]); };
	if (a->rank == 1)
	{
		String out("[");
		for (intptr_t i = 0; i < a->dim[0]; ++i)
		{
			if (i > 0)
				out.append(", ");
			out.append(elem(a->offset + i * a->stride[0]));
		}
		out.append("]");
		return out;
	}
	if (a->rank == 2)
	{
		String out("[");
		for (intptr_t r = 0; r < a->dim[0]; ++r)
		{
			if (r > 0)
				out.append("; ");
			for (intptr_t c = 0; c < a->dim[1]; ++c)
			{
				if (c > 0)
					out.append(", ");
				out.append(elem(a->offset + r * a->stride[0] + c * a->stride[1]));
			}
		}
		out.append("]");
		return out;
	}
	String out("Array(");
	for (int k = 0; k < a->rank; ++k)
	{
		if (k > 0)
			out.append("x");
		out.append(String::convert(static_cast<intptr_t>(a->dim[k])));
	}
	out.append(")");
	return out;
}

// Validate `nidx` 1-based indices (negatives count from the end) against a NumArray's
// shape and return the buffer element offset (design §9). The index count must equal
// the rank. Raises an Index/Type error otherwise.
intptr_t array_index_offset(Isolate &iso, int line, const ArrayCell *arr, const Value *idx,
                            int nidx)
{
	if (nidx != arr->rank)
		iso.raise(String("[Index error] an Array of rank ") +
		              String::convert(static_cast<intptr_t>(arr->rank)).view() +
		              " was indexed with " + String::convert(static_cast<intptr_t>(nidx)).view() +
		              " indices",
		          line);
	intptr_t off = arr->offset;
	for (int k = 0; k < arr->rank; ++k)
	{
		if (!idx[k].is_int())
			iso.raise(String("[Index error] Array index must be an Integer"), line);
		int64_t i = idx[k].as_int();
		int64_t d = arr->dim[k];
		int64_t z = i < 0 ? d + i : i - 1; // 1-based, negatives from the end -> 0-based
		if (z < 0 || z >= d)
			iso.raise(String("[Index error] Array index out of range"), line);
		off += z * arr->stride[k];
	}
	return off;
}

// Elementwise NumArray arithmetic (design §9): array⊕array (shape-checked), array⊕scalar
// and scalar⊕array (broadcast). Strided operands are gathered contiguous first; the
// result is a fresh contiguous NumArray. `op` is one of '+','-','*','/','^'. Returns a
// Value carrying +1. Raises on a shape or type mismatch.
Value array_arith(Isolate &iso, int line, char op, Value x, Value y)
{
	auto owned = [](NumArray &res) {
		Value v = res.to_value();
		retain(v.as_cell()); // the caller reg_move's this (+1)
		return v;
	};
	if (is_array(x) && is_array(y))
	{
		auto *ax = reinterpret_cast<const ArrayCell *>(x.as_cell());
		auto *ay = reinterpret_cast<const ArrayCell *>(y.as_cell());
		bool same = ax->rank == ay->rank;
		for (int k = 0; same && k < ax->rank; ++k)
			same = ax->dim[k] == ay->dim[k];
		if (!same)
			iso.raise(String("[Shape error] Array operands must have the same shape"), line);
		// The operands are only read: a packed view is read where it is in its buffer (NumArray::packed).
		NumArray cx = NumArray::from_value(x).packed();
		NumArray cy = NumArray::from_value(y).packed();
		NumArray res = NumArray::make(ax->rank, ax->dim);
		double *out = res.detach();
		array_binop(op, out, cx.values(), cy.values(), res.size());
		return owned(res);
	}
	if (is_array(x))
	{
		if (!y.is_number())
			iso.raise(String("[Type error] an Array combines only with a number or another Array"),
			          line);
		auto *ax = reinterpret_cast<const ArrayCell *>(x.as_cell());
		NumArray cx = NumArray::from_value(x).packed();
		NumArray res = NumArray::make(ax->rank, ax->dim);
		double *out = res.detach();
		array_binop_as(op, out, cx.values(), y.to_double(), res.size());
		return owned(res);
	}
	// y is the NumArray, x a scalar.
	if (!x.is_number())
		iso.raise(String("[Type error] an Array combines only with a number or another Array"), line);
	auto *ay = reinterpret_cast<const ArrayCell *>(y.as_cell());
	NumArray cy = NumArray::from_value(y).packed();
	NumArray res = NumArray::make(ay->rank, ay->dim);
	double *out = res.detach();
	array_binop_sa(op, out, x.to_double(), cy.values(), res.size());
	return owned(res);
}

// A field-bearing instance (architecture §5.6): a cell laid out by the instance machinery
// — every user class and the builtin Error hierarchy — identified by its finalizer.
bool is_instance(Value v) noexcept
{
	return v.is_cell() && get_class(class_of(v))->finalize == &instance_finalize;
}

// Resolve a compile-time type annotation to its Class* at module-load time. A
// builtin/`Object` is a concrete id; a user class is read from the module slot
// holding its class object (registered by the preceding DEFCLASS).
Class *resolve_type_ref(const TypeRef &t, Isolate &iso, uint32_t line)
{
	if (t.kind == TypeRef::Concrete)
		return get_class(t.value);
	Class *c = class_denoted_by(iso.module_slots[t.value].value());
	// The class was never registered: the chunk that declares it failed before (an imported module raised an error).
	if (!c)
		iso.raise(String("[Type error] a type used here is not a class, or its declaration failed"), line);
	return c;
}

// --- stringification (the to_string generic) ------

// The conversion calls itself once per level of nesting: a list nested 200 000 deep overflowed the stack (audit of the
// engine, N17). Beyond MAX_TEXT_DEPTH levels, the value is written as "..." and the fact is recorded: the conversions
// that a script asks for (print, to_string, `&`, join...) turn it into an error (text_or_raise), and those of the host
// (the console, the inspector of variables), which do not expect an error, show the text as it is.
constexpr int MAX_TEXT_DEPTH = 1000;
thread_local int t_text_depth = 0;
thread_local bool t_text_too_deep = false;

String to_string_value(Value v)
{
	if (v.is_null())
		return String("null");
	if (v.is_true())
		return String("true");
	if (v.is_false())
		return String("false");
	if (v.is_int())
		return String::convert(static_cast<intptr_t>(v.as_int()));
	if (v.is_double())
		return String::convert(v.as_double());
	if (v.is_symbol())
		return String(symbol_name(v.as_symbol()));
	if (is_string(v))
		return String::from_value(v);
	if (is_array(v))
		return array_to_string(reinterpret_cast<ArrayCell *>(v.as_cell()));
	if (t_text_depth >= MAX_TEXT_DEPTH)
	{
		t_text_too_deep = true;
		return String("...");
	}
	struct Level
	{
		Level() { ++t_text_depth; }
		~Level() { --t_text_depth; }
	} level;
	if (is_list(v))
	{
		List l = List::from_value(v);
		String out("[");
		for (intptr_t i = 1; i <= l.size(); ++i)
		{
			if (i > 1)
				out.append(", ");
			out.append(to_string_value(l.get(i).value()));
		}
		out.append("]");
		return out;
	}
	if (is_table(v))
	{
		Table t = Table::from_value(v);
		List keys = t.keys();
		String out("{");
		for (intptr_t i = 1; i <= keys.size(); ++i)
		{
			if (i > 1)
				out.append(", ");
			Variant k = keys.get(i);
			out.append(to_string_value(k.value()));
			out.append(": ");
			out.append(to_string_value(t.get(k).value()));
		}
		out.append("}");
		return out;
	}
	if (v.is_cell() && class_of(v) == CID_SET)
	{
		Set s = Set::from_value(v);
		List items = s.to_list();
		String out("{");
		for (intptr_t i = 1; i <= items.size(); ++i)
		{
			if (i > 1)
				out.append(", ");
			out.append(to_string_value(items.get(i).value()));
		}
		out.append("}");
		return out;
	}
	if (is_callable(v))
		return String("<function>");
	if (Class *c = class_denoted_by(v))
		return String(c->name ? c->name : "<class>");
	// A user-class instance. Auto-dispatching a user `to_string` from `&`/print is a
	// follow-up (it needs CONCAT to lower through the generic); explicit
	// `to_string(x)` already works. For now show the class name.
	if (v.is_cell())
	{
		Class *c = get_class(class_of(v));
		for (Class *k = c; k; k = k->base)
		{
			if (k->to_string)
				return k->to_string(v.as_cell());
		}
		if (c->name)
			return String("<") + String(c->name).view() + ">";
	}
	return String("<object>");
}

} // namespace

// Exposed for the print/string library (lib/) without pulling in the whole VM.
String stringify(Value v)
{
	String text = to_string_value(v);
	t_text_too_deep = false; // the host shows the text with its "..."
	return text;
}

namespace {

// --- comparisons --------------------------------------------------------------

bool values_equal(Value a, Value b)
{
	return value_equivalent(a, b);
}

// A comparison went beyond MAX_COMPARISON_DEPTH levels (see Isolate::comparison_too_deep): beyond that depth it is made
// by identity, so two values with the same content were found different. An error says so, instead of a wrong result.
[[noreturn]] PHON_NOINLINE void raise_comparison_too_deep(Isolate &iso, int line)
{
	iso.comparison_too_deep = false;
	iso.raise(String("[Value error] Cannot compare values that are nested more than ") +
	              String::convert(intptr_t(MAX_COMPARISON_DEPTH)).view() + " levels deep",
	          line);
}

// -1 / 0 / 1, or 2 if a number is NaN, so that `<` and `<=` are both false, as in IEEE 754;
// raises on incomparable operands. Ordering itself lives in value_compare (object/value_ops)
// so `<`/`<=` and the sorted list functions agree.
int compare_ordered(Isolate &iso, int line, Value a, Value b)
{
	int c;
	if (value_compare(a, b, c))
		return (c == 0 && !value_equivalent(a, b)) ? 2 : c;
	iso.raise(String("[Type error] values are not ordered/comparable"), line);
}

// --- arithmetic slow paths ----------------------------------------------------

Value list_concat(Value a, Value b)
{
	List la = List::from_value(a);
	List lb = List::from_value(b);
	List r(0);
	r.reserve(la.size() + lb.size());
	for (intptr_t i = 1; i <= la.size(); ++i)
		r.append(la.get(i));
	for (intptr_t i = 1; i <= lb.size(); ++i)
		r.append(lb.get(i));
	Value v = r.to_value();
	retain_value(v);
	return v; // carries +1 (caller reg_move's it)
}

// Re-entrant C++→script calls (used by CONCAT/print to dispatch the to_string
// generic to a user method).
Value run(Isolate &iso);
Value vm_call(Isolate &iso, Value callee, Value *args, int argc);
Value generic_value_trampoline(Isolate &iso, NativeCell *self, Value *args, int argc);
String stringify_dispatch(Isolate &iso, Value v, int line = 0);

// Reading a key that is not in a Table, with t[key] or t.key.
[[noreturn]] void raise_missing_key(Isolate &iso, Value key, int line)
{
	String text = is_string(key) ? String("\"") + String::from_value(key).view() + "\"" : stringify_dispatch(iso, key);
	iso.raise(String("[Key error] the table has no key ") + text.view(), line);
}

// The generic behind a named function used as a value (`var f = increment`), or nullptr if
// `v` is anything else or if the function has no version left (the trampoline then says so).
GenericFunction *wrapped_generic(Value v)
{
	if (!is_native(v))
		return nullptr;
	auto *nf = reinterpret_cast<NativeCell *>(v.as_cell());
	if (nf->fn != &generic_value_trampoline)
		return nullptr;
	GenericFunction *g = find_generic(nf->name);
	return g && g->methods.size() > 0 ? g : nullptr;
}

static Symbol init_symbol()
{
	static const Symbol s = intern("init");
	return s;
}

// The uniform `ref` mask of a callable Value. Read at an *indirect* call to decide
// argument promotion at runtime (design/references.md §6.2). A plain native has none: a
// native with `ref` parameters is always reached through its generic.
uint64_t callable_ref_mask(const Value *callee)
{
	Value v = *callee;
	if (v.is_symbol()) // `init`, followed by the new instance (Lowerer::construct)
		return v.as_symbol() != init_symbol() ? 0 : get_class(class_of(callee[1]))->init_ref_mask;
	if (is_closure(v))
		return reinterpret_cast<ClosureCell *>(v.as_cell())->proto->ref_mask;
	GenericFunction *g = wrapped_generic(v);
	return g ? g->ref_mask : 0;
}

// The hooks a user class defines as methods (architecture §5.6): `x[i]` calls get_item,
// `x[i] = v` calls set_item, and `for` calls iterate, then next. Interned once.
struct ProtocolSymbols
{
	Symbol get_item, set_item, iterate, next;
};
static const ProtocolSymbols &protocol_symbols()
{
	static const ProtocolSymbols s{intern("get_item"), intern("set_item"), intern("iterate"),
	                               intern("next")};
	return s;
}

// The script method `name` that applies to `args` (the instance first), or null if the
// class does not define it. Only a closure counts: these hooks are never native, and a
// builtin generic of the same name must not be mistaken for one.
static Value user_method(Symbol name, const Value *args, int argc)
{
	GenericFunction *g = find_generic(name);
	if (!g)
		return Value::make_null();
	Method *m = resolve(g, args, argc);
	if (!m)
		return Value::make_null();
	Value code = Value::make_cell(reinterpret_cast<Cell *>(m->code));
	return is_closure(code) ? code : Value::make_null();
}

static uint64_t code_ref_mask(const void *code)
{
	Value v = Value::make_cell(reinterpret_cast<Cell *>(const_cast<void *>(code)));
	return is_closure(v) ? reinterpret_cast<ClosureCell *>(v.as_cell())->proto->ref_mask : 0;
}

// Record the `ref` parameters of an `init` that the class defines. As for a function, the versions of `init` in a class
// must agree on the positions they share. Returns false if they do not.
static bool join_init_ref_mask(Class *c, const GenericFunction *g, const MethodDef &md)
{
	const int fixed = static_cast<int>(md.sig.size()) - (md.is_vararg ? 1 : 0);
	for (intptr_t i = 0; i < g->methods.size(); ++i)
	{
		const Method &m = g->methods[i];
		if (m.sig.size() == 0 || m.sig[0] != c)
			continue;
		const uint64_t differs = code_ref_mask(m.code) ^ md.ref_mask;
		for (int k = 1; k < fixed && k < m.fixed_count() && k < 64; ++k)
			if ((differs >> k) & 1u)
				return false;
	}
	c->init_ref_mask |= md.ref_mask;
	return true;
}

// Whether an instance of `c` can be created without arguments (options left aside) by an `init` among those of `g`.
static bool accepts_no_arguments(const GenericFunction *g, const Class *c)
{
	for (intptr_t i = 0; i < g->methods.size(); ++i)
	{
		const Method &m = g->methods[i];
		if (m.sig.size() != 0 && m.fixed_count() == 1 && is_a(c, m.sig[0]))
			return true;
	}
	return false;
}

// The arguments of a construction were passed by reference where any version of `init` that the class can use, the
// inherited ones included, has a `ref` parameter. The version that applies gets values for its other parameters.
PHON_NOINLINE static void drop_unwanted_references(const void *code, Value *argv, int nargs)
{
	const uint64_t mask = code_ref_mask(code);
	for (int i = 1; i < nargs; ++i)
		if (argv[i].is_reference() && !(i < 64 && ((mask >> i) & 1u)))
		{
			Value v = deref(argv[i]);
			retain_value(v);
			release_value(argv[i]);
			argv[i] = v;
		}
}

static String class_name_of(Value v) { return String(get_class(class_of(v))->name); }

// The message of a failed dispatch, with the types of the arguments. For users, a method is defined in a class: what the
// engine calls the methods of a generic function are versions of a function, and the message must not say "method".
// When an argument is an object of a retired class (its file was unloaded or reloaded, design §11), say so: the
// functions defined for it are gone, which is otherwise puzzling.
// `options` says that the call also passed keyword options.
static String no_method_message(Isolate &iso, Symbol name, const Value *argv, int nargs, bool options = false)
{
	String msg("[Dispatch error] ");
	const bool construction = nargs > 0 && is_instance(argv[0]) && name == init_symbol();
	int position = 0;
	GenericFunction *g = find_generic(name);
	switch (g ? explain_null_failure(g, argv, nargs, &position) : NullFailure::None)
	{
	case NullFailure::NotNull:
		msg.append(Substring("argument "));
		msg.append(String::convert(static_cast<intptr_t>(position + 1)).view());
		msg.append(Substring(" of '"));
		msg.append(String(symbol_name(name)).view());
		msg.append(Substring("' cannot be null"));
		return msg;
	case NullFailure::Ambiguous:
		msg.append(Substring("ambiguous call: null fits several versions of '"));
		msg.append(construction ? class_name_of(argv[0]).view() : String(symbol_name(name)).view());
		msg.append(Substring("'"));
		return msg;
	case NullFailure::None:
		break;
	}
	int first = 0;
	if (construction)
	{
		// `Vowel(...)` calls init with the new instance, which the user did not write.
		msg.append(Substring("cannot create a '"));
		msg.append(Substring(get_class(class_of(argv[0]))->name));
		msg.append(Substring("' "));
		first = 1;
	}
	else
	{
		msg.append(Substring("function '"));
		msg.append(String(symbol_name(name)).view());
		msg.append(Substring("' cannot be called "));
	}
	if (nargs == first)
		msg.append(Substring(options ? "with keyword options only" : "without arguments"));
	for (int i = first; i < nargs; ++i)
	{
		Value v = argv[i].is_reference() ? deref(argv[i]) : argv[i];
		Class *c = get_class(class_of(v));
		msg.append(Substring(i == first ? "with (" : ", "));
		msg.append(Substring(v.is_null() ? "null" : c && c->name ? c->name : "?"));
	}
	if (nargs > first)
		msg.append(Substring(options ? ") and keyword options" : ")"));
	if (construction && nargs > first)
		if (const Class *c = get_class(class_of(argv[0])); !c->has_init && !(c->flags & CLASS_BUILTIN) && c->field_count > 0)
			msg.append(Substring(": the class has no method 'init', so the values of its fields are given by name"));
	for (int i = first; i < nargs; ++i)
	{
		Class *c = get_class(class_of(argv[i]));
		if (const std::string *file = iso.retired_class_file(c))
		{
			msg.append(Substring(": argument "));
			msg.append(String::convert(static_cast<intptr_t>(i - first + 1)).view());
			msg.append(Substring(" is an object of class '"));
			msg.append(Substring(c->name ? c->name : "?"));
			msg.append(Substring("' from a previous version of "));
			msg.append(Substring(file->data(), static_cast<intptr_t>(file->size())));
			msg.append(Substring(", which has been reloaded or unloaded since. Create the object again."));
			break;
		}
	}
	return msg;
}

// Whether a version of the function takes keyword options: a script function that declares some, or a native whose last
// parameter is the options Table (see pack_keyword_table).
static bool accepts_options(const GenericFunction *g)
{
	for (intptr_t i = 0; i < g->methods.size(); ++i)
	{
		const Method &m = g->methods[i];
		Value code = Value::make_cell(reinterpret_cast<Cell *>(m.code));
		if (is_closure(code))
		{
			auto *proto = reinterpret_cast<ClosureCell *>(code.as_cell())->proto;
			if (proto && !proto->option_names.empty())
				return true;
		}
		else if (m.sig.size() > 0 && m.sig[m.sig.size() - 1] == get_class(CID_TABLE))
			return true;
	}
	return false;
}

// `Vowel(label = "i", f1 = 280)`, for a class that has a method `init`: the names are those of its parameters or of its
// options. Finds the version of `init` that has them all and accepts their values, then gives the arguments their places:
// those that name a parameter join the positional ones (whose number `nargs` includes `this`), and the pairs that name an
// option remain after them. Returns the version, or null if the names may stand for a final Table. Fails otherwise.
PHON_NOINLINE static Method *bind_init_arguments(Isolate &iso, GenericFunction *g, Value *argv, int &nargs, int &nnamed, int line)
{
	const Class *c = get_class(class_of(argv[0]));
	auto fail = [&](const String &reason) {
		iso.raise(String("[Argument error] cannot create a '") + String(c->name).view() + "': " + reason.view(), line);
	};
	auto quoted = [](Symbol s) { return String("'") + String(symbol_name(s)).view() + "'"; };

	Method *found = nullptr;
	SmallVector<Value, 8> args, refused, chosen; // borrowed
	SmallVector<int, 8> options, chosen_options; // the numbers of the pairs that are options
	SmallVector<bool, 8> known;                  // the names that a version has
	for (int j = 0; j < nnamed; ++j)
		known.push_back(false);
	String reason;                               // why the last version does not apply
	int versions = 0;
	bool takes_table = false;
	for (intptr_t i = 0; i < g->methods.size(); ++i)
	{
		Method &m = g->methods[i];
		if (m.sig.size() == 0 || !is_a(c, m.sig[0]))
			continue;
		takes_table = takes_table || m.sig[m.sig.size() - 1] == get_class(CID_TABLE);
		Value code = Value::make_cell(reinterpret_cast<Cell *>(m.code));
		if (!is_closure(code))
			continue;
		const Proto *proto = reinterpret_cast<ClosureCell *>(code.as_cell())->proto;
		const int fixed = m.fixed_count();
		if (proto->param_names.size() != fixed || (fixed == 1 && proto->option_names.empty()))
			continue; // it has no name to give
		versions++;
		bool fits = m.is_vararg || nargs <= fixed;
		if (!fits)
			reason = String("'init' does not accept so many arguments");
		args.clear();
		options.clear();
		SmallVector<bool, 8> filled;
		for (int k = 0; k < fixed || k < nargs; ++k)
		{
			args.push_back(k < nargs ? argv[k] : Value::make_null());
			if (k < fixed)
				filled.push_back(k < nargs);
		}
		for (int j = 0; j < nnamed; ++j)
		{
			const Symbol name = argv[nargs + 2 * j].as_symbol();
			int slot = 0;
			for (int k = 1; k < fixed; ++k)
				if (proto->param_names[k] == name)
					slot = k;
			if (slot == 0)
			{
				bool option = false;
				for (intptr_t k = 0; k < proto->option_names.size(); ++k)
					option = option || proto->option_names[k] == name;
				if (option)
				{
					known[j] = true;
					options.push_back(j);
				}
				fits = fits && option;
				continue;
			}
			known[j] = true;
			if (filled[slot])
			{
				reason = String("the argument ") + quoted(name).view() + " is given twice";
				fits = false;
			}
			else if (slot < 64 && ((proto->ref_mask >> slot) & 1u))
			{
				reason = String("the parameter ") + quoted(name).view() + " is declared with 'ref', and cannot be given by name";
				fits = false;
			}
			filled[slot] = true;
			args[slot] = argv[nargs + 2 * j + 1];
		}
		for (int k = 1; k < fixed && fits; ++k)
			if (!filled[k])
			{
				reason = String("the argument ") + quoted(proto->param_names[k]).view() + " is missing";
				fits = false;
			}
		if (!fits)
			continue;
		if (resolve(g, args.data(), static_cast<int>(args.size())) != &m)
		{
			refused = args; // the types, or another version is more precise
			continue;
		}
		if (found)
			fail(String("several versions of 'init' accept these arguments"));
		found = &m;
		chosen = args;
		chosen_options = options;
	}

	if (!found)
	{
		if (takes_table)
			return nullptr;
		for (int j = 0; j < nnamed; ++j)
			if (!known[j])
				fail(String("'init' has no parameter ") + quoted(argv[nargs + 2 * j].as_symbol()).view());
		if (refused.size() != 0)
			iso.raise(no_method_message(iso, g->name, refused.data(), static_cast<int>(refused.size())), line);
		fail(versions == 1 ? reason : String("no version of 'init' accepts these arguments"));
	}

	// The slots own their values, which only change places.
	const int total = nargs + 2 * nnamed;
	for (int j : chosen_options)
	{
		chosen.push_back(argv[nargs + 2 * j]);
		chosen.push_back(argv[nargs + 2 * j + 1]);
	}
	for (int k = 0; k < total; ++k)
		argv[k] = k < static_cast<int>(chosen.size()) ? chosen[k] : Value::make_null();
	nnamed = static_cast<int>(chosen_options.size());
	nargs = static_cast<int>(chosen.size()) - 2 * nnamed;
	return found;
}

// Natives have no keyword-only options: a call that passes keyword arguments to one hands them over as a single
// trailing Table (name → value), as Phonometrica 0.9 did, e.g. `get_pitch(snd, 1, 0.5, min_pitch = 80)` calls the
// method that takes an options Table. The `nnamed` (Symbol, value) pairs staged at argv[npos..npos + 2*nnamed) are
// replaced by that Table at argv[npos] (which owns it) and the other pair slots are nulled. Returns the new number of
// positional arguments.
static int pack_keyword_table(Value *argv, int npos, int nnamed)
{
	Table t;
	for (int j = 0; j < nnamed; ++j)
	{
		Value key = argv[npos + 2 * j];      // a Symbol immediate
		Value val = argv[npos + 2 * j + 1];  // carries the caller's +1
		String name(symbol_name(key.as_symbol()));
		t.set(Variant(name.to_value()), Variant(val)); // the Table retains the key and the value
		release_value(val);
		argv[npos + 2 * j] = Value::make_null();
		argv[npos + 2 * j + 1] = Value::make_null();
	}
	Value tv = t.to_value();
	retain_value(tv); // the slot owns the Table; `t` releases its handle on scope exit
	argv[npos] = tv;
	return npos + 1;
}

// --- module slots that hold a box: a variable passed by `ref`, or any slot in a worker --

// "the variable 'x'", for the errors of the threads.
static String thread_variable(Isolate &iso, uint32_t slot)
{
	const auto &names = iso.thread_module->names;
	if (slot >= names.size())
		return String("a variable of the script");
	return String("the variable '") + String(symbol_name(names[slot])).view() + "'";
}

// A function uses a variable of the console that has been removed since (Runtime::remove_session_variable).
[[noreturn]] PHON_NOINLINE void refuse_removed_variable(Isolate &iso, uint32_t slot, int line)
{
	String name = static_cast<size_t>(slot) < iso.slot_names.size() ? String(symbol_name(iso.slot_names[slot])) : String();
	iso.raise(String("[Name error] the variable '") + name.view() + "' has been removed from the console", line);
}

// The value of such a slot. A worker thread has a copy, unless the value cannot be copied.
PHON_NOINLINE Value read_boxed_slot(Isolate &iso, uint32_t slot, int line)
{
	auto *home = reinterpret_cast<Value *>(&iso.module_slots[slot]);
	Value v = deref(*home);
	if (!iso.thread_module)
	{
		if (v.is_missing())
			refuse_removed_variable(iso, slot, line);
		return deref_collapse(home); // passed by `ref`: a spent reference collapses (§2)
	}
	if (v.is_missing())
	{
		String msg = String("[Runtime error] ") + thread_variable(iso, slot).view() + " is not available in a thread";
		auto it = iso.thread_module->reasons.find(slot);
		if (it != iso.thread_module->reasons.end())
			msg.append(String(": " + it->second).view());
		iso.raise(msg, line);
	}
	return v;
}

// A thread works on copies: a change would be lost, so it is refused.
[[noreturn]] PHON_NOINLINE void refuse_thread_store(Isolate &iso, uint32_t slot, int line)
{
	iso.raise(String("[Runtime error] ") + thread_variable(iso, slot).view() +
	              " cannot be modified in a thread, which works on a copy of it",
	          line);
}

// The class that types the parameter `pc`.
static Class *param_class(Isolate &iso, const ParamCheck &pc, int line)
{
	if (pc.type.kind == TypeRef::Concrete || !iso.thread_module)
		return resolve_type_ref(pc.type, iso, line);
	Class *c = pc.pinned.load(std::memory_order_relaxed); // in a worker thread
	if (!c)
		iso.raise(String("[Type error] the type of the parameter '") + String(symbol_name(pc.name)).view() +
		              "' is not available in a thread",
		          line);
	return c;
}

// The types of the arguments of a function called without dispatch (see check_arguments).
PHON_NOINLINE void check_argument_types(Isolate &iso, const Proto *cp, const Value *args, int npos, int line)
{
	const int fixed = cp->num_params;
	for (intptr_t k = 0; k < cp->param_checks.size(); ++k)
	{
		const ParamCheck &pc = cp->param_checks[k];
		Class *c = param_class(iso, pc, line);
		const int end = pc.index < fixed ? pc.index + 1 : npos; // a variadic parameter types each argument
		for (int i = pc.index; i < end; ++i)
		{
			Value v = deref(args[i]);
			if (v.is_null() || value_is_a(v, c))
				continue;
			String msg("[Type error] argument '");
			msg.append(String(symbol_name(pc.name)).view());
			msg.append(Substring("'"));
			if (cp->name != NO_SYMBOL)
			{
				msg.append(Substring(" of '"));
				msg.append(String(symbol_name(cp->name)).view());
				msg.append(Substring("'"));
			}
			msg.append(Substring(" expects "));
			msg.append(String(c->name).view());
			msg.append(Substring(", not "));
			msg.append(class_name_of(v).view());
			iso.raise(msg, line);
		}
	}
}

// Check the arguments of a call against the parameters of the closure: their number, and
// their types if it is a function called without dispatch. Dispatch applies the same rule
// to the versions of a public function: an argument has the declared type or a subtype, or
// is null. Done before the arguments are staged in a new frame, so that
// a refused call leaves nothing behind.
PHON_FORCE_INLINE void check_arguments(Isolate &iso, const Proto *cp, const Value *args, int npos, int line)
{
	const int fixed = cp->num_params; // fixed positional slots (this + fixed explicit)
	if (cp->is_vararg ? npos < fixed : npos != fixed)
		iso.raise(String("[Argument error] function called with the wrong number of arguments"),
		          line);
	if (PHON_UNLIKELY(cp->param_checks.size() != 0))
		check_argument_types(iso, cp, args, npos, line);
}

// A field with a declared type (`field f as Number`) holds a value of this type, or null.
PHON_NOINLINE void check_field_value(Isolate &iso, const Class *c, int32_t slot, Value val, int line)
{
	const FieldInfo *fi = field_at(c, slot);
	Value v = deref(val);
	if (fi->type && !v.is_null() && !value_is_a(v, fi->type))
		iso.raise(String("[Type error] field '") + String(symbol_name(fi->name)).view() + "' of '" +
		              String(c->name).view() + "' expects " + String(fi->type->name).view() + ", not " +
		              class_name_of(v).view(),
		          line);
}

// An operator applied to values that it does not accept. Say so if one of them is null, since the cause is then
// elsewhere: a function that found nothing.
[[noreturn]] PHON_NOINLINE void refuse_operands(Isolate &iso, const char *msg, Value x, Value y, int line)
{
	String s("[Type error] ");
	s.append(Substring(msg));
	if (x.is_null() || y.is_null())
		s.append(Substring(", not null"));
	iso.raise(s, line);
}

// Store `v` in the variable, element or field that the reference `box` stands for.
PHON_FORCE_INLINE void store_through(Isolate &iso, UpvalueCell *box, Value v, int line)
{
	if (PHON_UNLIKELY(box->field_class != nullptr)) // the box of a typed field
		check_field_value(iso, box->field_class, box->field_slot, v, line);
	retain_value(v);
	release_value(*box->slot);
	*box->slot = v;
}

// Adapt the arguments already staged in a callee's register window to the closure's
// parameter layout, then null its non-parameter locals. Shared by the inline `invoke`
// path and the re-entrant `vm_call`. Layout of the staged window: `npos` positional
// args at new_base[0..npos), then `nnamed` keyword (Symbol,value) pairs. A variadic
// callee packs its trailing positional args into a List at the vararg slot; keyword
// options are matched by name into their slots (unmatched → the missing sentinel, so
// the prologue evaluates the default) — design §6. The caller has run check_arguments;
// this raises on an unknown option. `new_base` addresses register 0 of the callee frame.
PHON_FORCE_INLINE void setup_callee_frame(Isolate &iso, Proto *cp, Value *new_base, int npos, int nnamed, int line)
{
	const int fixed = cp->num_params; // fixed positional slots (this + fixed explicit)

	// The body reads and writes a `ref` parameter through a reference. The callers that know
	// the source of the argument pass one; the others (a native callback, `spawn`, a splat
	// call, the hooks of a class) pass a value, which gets a box of its own: the function
	// works, and its changes have nowhere to go.
	if (PHON_UNLIKELY(cp->ref_mask != 0))
		for (int i = 0; i < fixed && i < 64; ++i)
			if (((cp->ref_mask >> i) & 1u) && !new_base[i].is_reference())
			{
				UpvalueCell *box = make_reference_box(new_base[i]);
				release_value(new_base[i]); // the box owns the value now
				new_base[i] = Value::make_reference(reinterpret_cast<Cell *>(box));
			}

	// Snapshot the keyword pairs out of the window first: the option slots we fill
	// below overlap the region where the caller staged these pairs. Symbols are
	// immediates; each value carries the caller's +1, borrowed into the snapshot, and
	// its source slots are raw-cleared (their ownership now lives in `named`).
	struct NamedPair { Symbol name; Value val; };
	SmallVector<NamedPair, 8> named;
	named.reserve(nnamed);
	for (int j = 0; j < nnamed; ++j)
	{
		named.push_back({new_base[npos + 2 * j].as_symbol(), new_base[npos + 2 * j + 1]});
		new_base[npos + 2 * j] = Value::make_null();
		new_base[npos + 2 * j + 1] = Value::make_null();
	}

	int option_base = fixed;
	if (cp->is_vararg)
	{
		// Pack the trailing positional args new_base[fixed..npos) into a List at the
		// vararg slot new_base[fixed]. Each staged arg carries the caller's +1;
		// Variant(e) retains it into the List, so the staged +1 is then dropped.
		const int vcount = npos - fixed;
		List xs(0);
		xs.reserve(vcount);
		for (int i = 0; i < vcount; ++i)
		{
			Value e = new_base[fixed + i];
			xs.append(Variant(e));
			release_value(e);
			new_base[fixed + i] = Value::make_null();
		}
		release_value(new_base[fixed]); // vcount==0: a stale slot; else already null
		Value lv = xs.to_value();
		retain_value(lv); // the slot owns the List; xs releases its handle on scope exit
		new_base[fixed] = lv;
		option_base = fixed + 1;
	}

	const int nopt = static_cast<int>(cp->option_names.size());
	// Initialise every option slot to the missing sentinel (releasing any stale value
	// the slot held), then bind each supplied keyword into its slot.
	for (int k = 0; k < nopt; ++k)
	{
		release_value(new_base[option_base + k]);
		new_base[option_base + k] = Value::make_missing();
	}
	for (int j = 0; j < static_cast<int>(named.size()); ++j)
	{
		int slot = -1;
		for (int k = 0; k < nopt; ++k)
			if (cp->option_names[k] == named[j].name)
			{
				slot = option_base + k;
				break;
			}
		if (slot < 0)
		{
			// Unknown option: release every value still held only by the snapshot
			// (the already-bound ones live in option slots and unwind with the frame),
			// then raise.
			for (int r = j; r < static_cast<int>(named.size()); ++r)
				release_value(named[r].val);
			iso.raise(String("[Argument error] no such option '") +
			              String(symbol_name(named[j].name)).view() + "'",
			          line);
		}
		new_base[slot] = named[j].val; // transfer the snapshot's +1 (slot held MISSING)
	}

	for (int i = option_base + nopt; i < cp->num_regs; ++i)
	{
		release_value(new_base[i]);
		new_base[i] = Value::make_null();
	}
}

// The value that a field declared with this type has before its default value, if any, is applied: the empty value of the
// basic types, and null for the others, as for a field without type. The script editor shows the same values (see
// initial_value() in class_init.cpp).
Variant initial_value(const Class *type)
{
	if (!type)
		return Variant();
	switch (type->id)
	{
	case CID_BOOLEAN: return Variant(Value::make_bool(false));
	case CID_INTEGER: return Variant(Value::make_int(0));
	case CID_FLOAT:
	case CID_REAL:
	case CID_NUMBER: return Variant(Value::make(0.0));
	case CID_STRING: return Variant(String().to_value());
	case CID_LIST: return Variant(List(0).to_value());
	case CID_TABLE: return Variant(Table().to_value());
	case CID_SET: return Variant(Set().to_value());
	case CID_ARRAY: return Variant(NumArray::make_1d(0).to_value());
	default: return Variant();
	}
}

// Give the typed fields of the fresh instance `cell` (all null) their initial value. The fields of `Error` stay null:
// an error without message is displayed as such.
void init_typed_fields(Cell *cell, const Class *c)
{
	const Class *builtin = c;
	while (!(builtin->flags & CLASS_BUILTIN))
		builtin = builtin->base;
	Value *f = instance_fields(cell);
	for (int32_t i = builtin->field_count; i < c->field_count; ++i)
		if (c->fields[i].type)
		{
			Variant v = initial_value(c->fields[i].type);
			retain_value(v.value());
			f[i] = v.value();
		}
}

// Apply a fresh instance's field-default initializers, base→derived, by running each
// ancestor class's `@defaults` thunk on it (architecture §5.6, design §11). Each thunk mutates the
// instance in place (ref class) or returns a detached copy (value class), so the running
// value is threaded through the chain and written back into R[A]. A class with no own
// defaults has a null thunk and is skipped, so the chain covers exactly the classes that
// declare initializers — including bases defined in other modules.
void apply_default_chain(Isolate &iso, Value *base, int a)
{
	if (!base[a].is_cell())
		return;
	Class *c = get_class(base[a].as_cell()->class_id());
	// Collect the ancestor classes carrying a thunk, then apply them base→derived.
	SmallVector<Cell *, 8> thunks; // derived→base as gathered
	for (Class *k = c; k; k = k->base)
		if (k->defaults)
			thunks.push_back(k->defaults);
	Value cur = base[a]; // borrowed; `owned` tracks whether it carries a +1 to manage
	bool owned = false;
	for (intptr_t i = thunks.size() - 1; i >= 0; --i) // reverse → base→derived
	{
		Value r = vm_call(iso, Value::make_cell(thunks[i]), &cur, 1); // returns +1
		if (owned)
			release_value(cur);
		cur = r;
		owned = true;
	}
	if (owned)
		reg_move(base, a, cur); // release the original instance, install the finalized one
}

// The interpreter loop. Executes from the current top frame until the frame stack
// unwinds to the depth it had on entry, then returns that frame's result (+1).
// execute() drives the module root; vm_call() drives a nested re-entrant call.
// The loop with `Debug` tells the debugger of the session about each statement (see vm/debugger.hpp).
template<bool Debug>
Value run_loop(Isolate &iso)
{
	Value *stack_end = iso.stack() + iso.stack_capacity();
	intptr_t stop_depth = iso.frames.size() - 1;

	CallFrame &top = iso.frames.back();
	ClosureCell *cl = top.cl;
	Proto *proto = cl->proto;
	const Instruction *ip = proto->code.data();
	Value *base = top.base;
	const Variant *K = proto->constants.data();
	int ic_base_cur = iso.ic_base(proto);

	auto cur_line = [&]() -> int {
		intptr_t idx = (ip - proto->code.data()) - 1;
		return static_cast<int>(proto->line_at(idx));
	};

	// Invoke a callable with `nargs` arguments at base[a+1..], result -> base[a].
	// For a closure this pushes a frame and rebinds the execution locals; for a
	// native it runs inline. `pushed` reports whether a new frame was entered.
	auto invoke = [&](Value callee, int a, int nargs, int nnamed) {
		if (is_native(callee))
		{
			auto *nf = reinterpret_cast<NativeCell *>(callee.as_cell());
			// Keyword arguments reach a native as one trailing options Table.
			if (nnamed != 0)
				nargs = pack_keyword_table(&base[a + 1], nargs, nnamed);
			if (nargs < nf->min_arity || (nf->max_arity >= 0 && nargs > nf->max_arity))
				iso.raise(String("[Argument error] '") + String(symbol_name(nf->name)).view() +
				              "' called with the wrong number of arguments",
				          cur_line());
			// Record the call line so a native that raises without one (natives pass
			// line 0) reports this call site instead of "line 0".
			iso.native_call_line = cur_line();
			Value result = nf->fn(iso, nf, &base[a + 1], nargs);
			if (PHON_UNLIKELY(iso.comparison_too_deep))
			{
				// The function compared values nested too deep (find, contains, remove...): its result is not to be used.
				release_value(result);
				raise_comparison_too_deep(iso, cur_line());
			}
			for (int i = 0; i <= nargs; ++i)
			{
				release_value(base[a + i]);
				base[a + i] = Value::make_null();
			}
			base[a] = result; // native returns a value carrying +1
		}
		else if (is_closure(callee))
		{
			auto *callee_cl = reinterpret_cast<ClosureCell *>(callee.as_cell());
			Proto *cp = callee_cl->proto;
			Value *new_base = &base[a + 1];
			// The window must hold the positional args, the staged keyword pairs, and
			// the frame's registers — whichever reaches highest.
			int span = nargs + 2 * nnamed;
			if (span < cp->num_regs)
				span = cp->num_regs;
			if (new_base + span > stack_end)
				iso.raise(String("[Runtime error] stack overflow"), cur_line());
			check_arguments(iso, cp, new_base, nargs, cur_line());
			const int line = cur_line();
			setup_callee_frame(iso, cp, new_base, nargs, nnamed, line);
			iso.frames.push_back(CallFrame{callee_cl, new_base, ip, &base[a]});
			iso.count_call(line);
			cl = callee_cl;
			proto = cp;
			base = new_base;
			K = proto->constants.data();
			ip = proto->code.data();
			ic_base_cur = iso.ic_base(proto);
		}
		else
		{
			iso.raise(String("[Type error] value is not callable"), cur_line());
		}
	};

	// Dispatch on the arguments at base[a+1..] and invoke the version of `g` they select.
	// Keyword arguments bind to the options of a script function. Otherwise (a native, or no
	// method for the positional arguments alone) they become one trailing options Table, and
	// the call is dispatched with it — e.g. get_pitch(snd, 1, 0.5, min_pitch = 80) reaches the
	// overload that takes an options Table.
	auto invoke_generic = [&](GenericFunction *g, int a, int nargs, int nnamed) {
		Value *argv = &base[a + 1];
		Method *m = resolve(g, argv, nargs);
		if (nnamed != 0 && (!m || !is_closure(Value::make_cell(reinterpret_cast<Cell *>(m->code)))))
		{
			const int npos = nargs;
			nargs = pack_keyword_table(argv, nargs, nnamed);
			nnamed = 0;
			m = resolve(g, argv, nargs);
			if (!m)
			{
				// The options are not to blame if the function takes some: the other arguments are.
				const bool construction = g->name == init_symbol() && npos > 0 && is_instance(argv[0]);
				const bool by_name = construction && !get_class(class_of(argv[0]))->has_init && !(get_class(class_of(argv[0]))->flags & CLASS_BUILTIN);
				iso.raise(by_name || (accepts_options(g) && !construction)
				              ? no_method_message(iso, g->name, argv, npos, true)
				              : String("[Argument error] '") +
				                    (construction ? class_name_of(argv[0]) : String(symbol_name(g->name))).view() +
				                    "' does not accept keyword options",
				          cur_line());
			}
		}
		if (!m)
			iso.raise(no_method_message(iso, g->name, argv, nargs), cur_line());
		if (g->name == init_symbol())
			drop_unwanted_references(m->code, argv, nargs);
		invoke(Value::make_cell(reinterpret_cast<Cell *>(m->code)), a, nargs, nnamed);
	};

	// Call the value in base[a]. A named function used as a value is dispatched here, as a
	// direct call is, rather than by its trampoline: references and options reach the version
	// that is selected.
	auto invoke_value = [&](int a, int nargs, int nnamed) {
		if (GenericFunction *g = wrapped_generic(base[a]))
			invoke_generic(g, a, nargs, nnamed);
		else
			invoke(base[a], a, nargs, nnamed);
	};

	// Resolve the three slice parts (a null part = default, direction-dependent) to
	// concrete 1-based bounds. Validates Integer parts and a non-zero step; raises on
	// error. Used by GETSLICE/SETSLICE; the caller generates and bounds-checks the
	// stepped positions (design §9: inclusive both ends, negatives from the end).
	struct SliceSpec { int64_t start, stop, step; };
	auto slice_spec = [&](Value vstart, Value vstop, Value vstep, int64_t n) -> SliceSpec {
		int64_t step = 1;
		if (!vstep.is_null())
		{
			if (!vstep.is_int())
				iso.raise(String("[Index error] slice step must be an Integer"), cur_line());
			step = vstep.as_int();
			if (step == 0)
				iso.raise(String("[Index error] slice step cannot be zero"), cur_line());
		}
		auto norm = [&](Value v) -> int64_t {
			if (!v.is_int())
				iso.raise(String("[Index error] slice bound must be an Integer"), cur_line());
			int64_t i = v.as_int();
			return i < 0 ? n + i + 1 : i; // 1-based, negatives count from the end
		};
		int64_t start = vstart.is_null() ? (step > 0 ? 1 : n) : norm(vstart);
		int64_t stop = vstop.is_null() ? (step > 0 ? n : 1) : norm(vstop);
		return {start, stop, step};
	};
	// The stride of the view that a slice with `count` positions gives of an axis with this stride. With two positions or
	// more, both are inside the buffer, so the product is at most its size. With one or none, the step is never applied,
	// and it can be any Integer (`a[1:1 step 10000000000]`, taken twice, overflowed the product): the stride of the
	// axis is kept, which also lets a view of one value be recognized as packed.
	auto slice_stride = [](intptr_t stride, int64_t step, int64_t count) -> intptr_t {
		return count > 1 ? static_cast<intptr_t>(stride * step) : stride;
	};
	// Invoke `body(pos0)` for each selected 0-based position, bounds-checking each
	// generated index against [1, n] (an empty range visits nothing).
	auto for_each_slice_pos = [&](const SliceSpec &s, int64_t n, auto &&body) {
		if (s.step > 0)
			for (int64_t i = s.start; i <= s.stop; i += s.step)
			{
				if (i < 1 || i > n)
					iso.raise(String("[Index error] List slice index out of range"), cur_line());
				body(i - 1);
			}
		else
			for (int64_t i = s.start; i >= s.stop; i += s.step)
			{
				if (i < 1 || i > n)
					iso.raise(String("[Index error] List slice index out of range"), cur_line());
				body(i - 1);
			}
	};

	// How many positions a slice selects among `n`, and the first of them (0-based; 0 if there is none), without going
	// through them. The positions go one way, by equal steps: they are all inside [1, n] if the first and the last are,
	// and the last one is the first plus as many steps as fit before the stop. The stop itself may be outside: it is
	// only refused if it is reached. Raises the error of for_each_slice_pos in the same cases (checked for the lengths
	// 0 to 10 and every start, stop and step around them by test_slices.phon).
	struct SliceRange { int64_t count, first; };
	// `unit` names what is counted, for the error of a registered class.
	auto slice_range = [&](const SliceSpec &s, int64_t n, const char *unit = nullptr) -> SliceRange {
		const bool up = s.step > 0;
		if (up ? s.start > s.stop : s.start < s.stop)
			return {0, 0}; // the step goes away from the stop: no position, and no error
		// Starts and stops are Integers moved by at most n, and steps are Integers: no overflow in 64 bits.
		const int64_t steps = up ? (s.stop - s.start) / s.step : (s.start - s.stop) / -s.step;
		const int64_t last = s.start + steps * s.step;
		if (s.start < 1 || s.start > n || last < 1 || last > n)
		{
			if (unit)
				iso.raise(String("[Index error] slice out of range: there are " + std::to_string(n) + " " + unit), cur_line());
			iso.raise(String("[Index error] List slice index out of range"), cur_line());
		}
		return {steps + 1, s.start - 1};
	};

	// The part of an Array that several indices select, as the shape of a view of its buffer. Each axis has a 3-register
	// block in `parts`: a slice (start, stop, step), or an index in the first register if the axis is marked in
	// `scalar_mask`, in which case it drops from the shape. Used by GETVIEW/SETVIEW.
	struct ArrayRegion
	{
		intptr_t offset;
		int rank;
		intptr_t dim[PHON_MAX_RANK], stride[PHON_MAX_RANK];
	};
	auto array_region = [&](const ArrayCell *arr, const Value *parts, int rank, uint32_t scalar_mask) -> ArrayRegion {
		if (rank != arr->rank)
			iso.raise(String("[Index error] Array indexed with the wrong number of axes"), cur_line());
		ArrayRegion v;
		v.offset = arr->offset;
		v.rank = 0;
		for (int k = 0; k < rank; ++k, parts += 3)
		{
			if (scalar_mask & (1u << k))
			{
				// Scalar axis: fold the (validated) index into the offset and drop the axis.
				if (!parts[0].is_int())
					iso.raise(String("[Index error] Array index must be an Integer"), cur_line());
				int64_t i = parts[0].as_int();
				int64_t d = arr->dim[k];
				int64_t z = i < 0 ? d + i : i - 1;
				if (z < 0 || z >= d)
					iso.raise(String("[Index error] Array index out of range"), cur_line());
				v.offset += z * arr->stride[k];
			}
			else
			{
				SliceSpec s = slice_spec(parts[0], parts[1], parts[2], arr->dim[k]);
				const SliceRange r = slice_range(s, arr->dim[k]);
				v.offset += r.first * arr->stride[k];
				v.dim[v.rank] = r.count;
				v.stride[v.rank] = slice_stride(arr->stride[k], s.step, r.count);
				++v.rank;
			}
		}
		return v;
	};

	// The brackets of a registered C++ class (object/indexer.hpp), or null if `obj` is something else or has none.
	auto foreign_indexer = [&](Value obj) -> const ForeignIndexer * {
		if (!obj.is_cell())
			return nullptr;
		const Class *c = get_class(class_of(obj));
		return (c->flags & CLASS_FOREIGN) ? find_foreign_indexer(c) : nullptr;
	};
	// Its indices: `count` blocks of `width` registers, 1 if they are all values, or 3 (start, stop, step) as for
	// array_region, where `scalar_mask` marks the blocks that hold a value.
	auto foreign_axes = [&](const ForeignIndexer *ix, Value obj, const Value *parts, int count, int width,
	                        uint32_t scalar_mask) -> std::vector<IndexAxis> {
		// As in invoke(): an error raised without a line reports this one.
		iso.native_call_line = cur_line();
		if (count != static_cast<int>(ix->axes.size()))
			iso.raise(String(ix->usage), cur_line());
		std::vector<IndexAxis> axes(static_cast<size_t>(count));
		for (int k = 0; k < count; ++k, parts += width)
		{
			IndexAxis &axis = axes[static_cast<size_t>(k)];
			if (width == 1 || (scalar_mask & (1u << k)))
			{
				axis.index = Variant(deref(parts[0]));
				continue;
			}
			const int64_t n = ix->size(iso, obj, k);
			const SliceSpec s = slice_spec(parts[0], parts[1], parts[2], n);
			const SliceRange r = slice_range(s, n, ix->axes[static_cast<size_t>(k)].c_str());
			axis.is_slice = true;
			axis.is_full = parts[0].is_null() && parts[1].is_null() && parts[2].is_null();
			axis.first = r.first;
			axis.count = r.count;
			axis.step = s.step;
		}
		return axes;
	};
	auto foreign_get = [&](const ForeignIndexer *ix, Value obj, const Value *parts, int count, int width,
	                       uint32_t scalar_mask, int dest) {
		auto axes = foreign_axes(ix, obj, parts, count, width, scalar_mask);
		Variant r = ix->get(iso, obj, axes);
		reg_copy(base, dest, r.value());
	};
	// The object is modified in place: the slot that holds it does not change.
	auto foreign_set = [&](const ForeignIndexer *ix, Value obj, const Value *parts, int count, int width,
	                       uint32_t scalar_mask, Value val) {
		Variant keep(obj);
		auto axes = foreign_axes(ix, obj, parts, count, width, scalar_mask);
		ix->set(iso, obj, axes, Variant(val));
	};

	// --- Stores ---------------------------------------------------------------------
	// Each store mutates the aggregate held in `*tgt`: the object register for an
	// ordinary store, or the slot the aggregate lives in (a binding, a container
	// element, a field) once INPLACE has shown that slot to be its only owner. A shared
	// aggregate detaches (copy-on-write) and the copy replaces `*tgt`. A store either
	// completes or raises with `*tgt` unchanged: everything that can fail is checked
	// before the value is taken out of the slot, so a caught error never leaves a
	// variable emptied.

	// Write `val` through the box of a reference-valued element or field: the shared
	// mutable identity is updated and its container is not detached (references.md §7).
	auto store_through_box = [](Value ref, Value val) {
		UpvalueCell *box = reference_box(ref);
		retain_value(val);
		release_value(*box->slot);
		*box->slot = val;
	};

	// (*tgt)[idx] = val
	auto store_index = [&](Value *tgt, Value idx, Value val) {
		Value obj = *tgt;
		if (is_list(obj))
		{
			if (!idx.is_int())
				iso.raise(String("[Index error] List index must be an Integer"), cur_line());
			auto *l = reinterpret_cast<ListCell *>(obj.as_cell());
			int64_t i = idx.as_int();
			int64_t k = i < 0 ? l->size + i : i - 1; // 1-based, negatives from end
			if (k < 0 || k >= l->size)
				iso.raise(String("[Index error] List index out of range"), cur_line());
			if (holds_live_reference(&l->data[k]))
			{
				store_through_box(l->data[k], val);
				return;
			}
			*tgt = Value::make_null();
			List lst = List::adopt(obj); // the slot's own reference, moved
			lst.set(i, Variant(val));    // in range: cannot raise
			reg_copy(tgt, 0, lst.to_value());
		}
		else if (is_table(obj))
		{
			auto *tc = reinterpret_cast<TableCell *>(obj.as_cell());
			auto it = tc->table.find(idx);
			if (it != tc->table.end() && holds_live_reference(&it->second))
			{
				store_through_box(it->second, val);
				return;
			}
			*tgt = Value::make_null();
			Table t = Table::adopt(obj); // the slot's own reference, moved
			t.set(Variant(idx), Variant(val));
			reg_copy(tgt, 0, t.to_value());
		}
		else if (is_array(obj))
		{
			// Write one element (rank 1, single scalar index). Copy-on-write: detach to
			// a private contiguous buffer, then store; the offset is recomputed on the
			// detached view since detach may compact/relocate the buffer.
			if (!val.is_number())
				iso.raise(String("[Type error] Array elements must be numbers"), cur_line());
			double x = val.to_double();
			auto *arr0 = reinterpret_cast<ArrayCell *>(obj.as_cell());
			(void) array_index_offset(iso, cur_line(), arr0, &idx, 1); // validate pre-detach
			*tgt = Value::make_null();
			NumArray arr = NumArray::adopt(obj);
			arr.detach();
			intptr_t off = array_index_offset(iso, cur_line(), arr.cell(), &idx, 1);
			arr.cell()->buf->data[off] = x;
			reg_copy(tgt, 0, arr.to_value());
		}
		else if (is_instance(obj))
		{
			// `x[i] = v` on a user class: set_item returns the (possibly detached)
			// instance, which replaces *tgt, as a field setter does.
			Value args3[3] = {obj, idx, val};
			Value code = user_method(protocol_symbols().set_item, args3, 3);
			if (code.is_null())
				iso.raise(String("[Type error] '") + class_name_of(obj).view() +
				              "' does not support indexed assignment (it has no method 'set_item')",
				          cur_line());
			Value r = vm_call(iso, code, args3, 3);
			reg_move(tgt, 0, r);
		}
		else if (auto *ix = foreign_indexer(obj))
			foreign_set(ix, obj, &idx, 1, 1, 0, val);
		else
			iso.raise(String("[Type error] value does not support indexed assignment"), cur_line());
	};

	// (*tgt)[ idx[0 .. nidx) ] = val — a scalar NumArray element.
	auto store_indices = [&](Value *tgt, const Value *idx, int nidx, Value val) {
		Value obj = *tgt;
		if (is_instance(obj))
		{
			SmallVector<Value, 8> args;
			args.push_back(obj);
			for (int i = 0; i < nidx; ++i)
				args.push_back(idx[i]);
			args.push_back(val);
			int n = static_cast<int>(args.size());
			Value code = user_method(protocol_symbols().set_item, args.data(), n);
			if (code.is_null())
				iso.raise(String("[Type error] '") + class_name_of(obj).view() +
				              "' has no method 'set_item' for " + String(std::to_string(nidx)).view() +
				              " indices",
				          cur_line());
			Value r = vm_call(iso, code, args.data(), n);
			reg_move(tgt, 0, r);
			return;
		}
		if (!is_array(obj))
		{
			if (auto *ix = foreign_indexer(obj))
			{
				foreign_set(ix, obj, idx, nidx, 1, 0, val);
				return;
			}
			iso.raise(String("[Type error] multi-dimensional indexing requires an Array"),
			          cur_line());
		}
		if (!val.is_number())
			iso.raise(String("[Type error] Array elements must be numbers"), cur_line());
		double x = val.to_double();
		auto *arr0 = reinterpret_cast<ArrayCell *>(obj.as_cell());
		(void) array_index_offset(iso, cur_line(), arr0, idx, nidx); // validate pre-detach
		*tgt = Value::make_null();
		NumArray arr = NumArray::adopt(obj);
		arr.detach();
		intptr_t off = array_index_offset(iso, cur_line(), arr.cell(), idx, nidx);
		arr.cell()->buf->data[off] = x;
		reg_copy(tgt, 0, arr.to_value());
	};

	// (*tgt)[ slice(parts[0], parts[1], parts[2]) ] = val
	auto store_slice = [&](Value *tgt, const Value *parts, Value val) {
		Value obj = *tgt;
		if (is_string(obj))
			iso.raise(String("[Type error] a String slice is read-only"), cur_line());
		if (is_array(obj))
		{
			// 1-D NumArray slice assignment: element-wise from a same-length 1-D NumArray rhs,
			// or a scalar broadcast (mirrors the List slice-assign rule). CoW-detached.
			auto *arr0 = reinterpret_cast<ArrayCell *>(obj.as_cell());
			if (arr0->rank != 1)
				iso.raise(String("[Index error] slice assignment to an Array with several dimensions requires one index "
				                 "or slice per dimension, as in m[:, 1]"),
				          cur_line());
			SliceSpec s = slice_spec(parts[0], parts[1], parts[2], arr0->dim[0]);
			const int64_t count = slice_range(s, arr0->dim[0]).count;
			bool rhs_array = is_array(val);
			const ArrayCell *rc = rhs_array ? reinterpret_cast<const ArrayCell *>(val.as_cell())
			                                : nullptr;
			double scalar = 0;
			if (rhs_array)
			{
				if (rc->rank != 1 || rc->dim[0] != count)
					iso.raise(String("[Index error] slice-assignment length mismatch"), cur_line());
			}
			else if (val.is_number())
				scalar = val.to_double();
			else
				iso.raise(String("[Type error] Array elements must be numbers"), cur_line());
			// The value may be the target itself (`x[3:1 step -1] = x`): a second owner makes detach() copy it, so that
			// no element is read after it was written.
			Variant keep(val);
			*tgt = Value::make_null();
			NumArray arr = NumArray::adopt(obj);
			arr.detach();
			ArrayCell *v = arr.cell();
			int64_t j = 0;
			for_each_slice_pos(s, v->dim[0], [&](int64_t z) {
				double x = rhs_array ? rc->buf->data[rc->offset + j * rc->stride[0]] : scalar;
				v->buf->data[v->offset + z * v->stride[0]] = x;
				++j;
			});
			reg_copy(tgt, 0, arr.to_value());
			return;
		}
		if (auto *ix = foreign_indexer(obj))
		{
			foreign_set(ix, obj, parts, 1, 3, 0, val);
			return;
		}
		if (!is_list(obj))
			iso.raise(String("[Type error] value does not support sliced assignment"), cur_line());
		int64_t n = reinterpret_cast<ListCell *>(obj.as_cell())->size;
		SliceSpec s = slice_spec(parts[0], parts[1], parts[2], n);
		// Validate the positions and count the selected slots, before anything is written.
		const int64_t count = slice_range(s, n).count;
		// The right-hand side is either a same-length List (element-wise replace) or a
		// scalar broadcast to every selected position.
		bool rhs_list = is_list(val);
		ListCell *rl = rhs_list ? reinterpret_cast<ListCell *>(val.as_cell()) : nullptr;
		if (rhs_list && rl->size != count)
			iso.raise(String("[Index error] slice-assignment length mismatch"), cur_line());
		// Detach once (CoW), then write in place. Reference-valued targets write through
		// their box (the shared mutable identity), mirroring store_index (§7).
		Variant keep(val); // as for an Array: the value may be the target itself
		*tgt = Value::make_null();
		List lst = List::adopt(obj); // the slot's own reference, moved
		Value *slots = lst.writable_slots();
		int64_t j = 0;
		for_each_slice_pos(s, n, [&](int64_t k) {
			Value nv = rhs_list ? deref(rl->data[j]) : val;
			if (holds_live_reference(&slots[k]))
				store_through_box(slots[k], nv);
			else
			{
				retain_value(nv);
				release_value(slots[k]);
				slots[k] = nv;
			}
			++j;
		});
		reg_copy(tgt, 0, lst.to_value());
	};

	// (*tgt)[ axes of `parts`, see array_region ] = val, e.g. m[:, 1] = val: from an Array that has the shape of the
	// selected part, or a number that replaces each of its elements.
	auto store_view = [&](Value *tgt, const Value *parts, int rank, uint32_t scalar_mask, Value val) {
		Value obj = *tgt;
		if (!is_array(obj))
		{
			if (auto *ix = foreign_indexer(obj))
			{
				foreign_set(ix, obj, parts, rank, 3, scalar_mask, val);
				return;
			}
			iso.raise(String("[Type error] multi-dimensional slicing requires an Array"), cur_line());
		}
		ArrayRegion v = array_region(reinterpret_cast<ArrayCell *>(obj.as_cell()), parts, rank, scalar_mask);
		const ArrayCell *rc = nullptr;
		double scalar = 0;
		if (is_array(val))
		{
			rc = reinterpret_cast<const ArrayCell *>(val.as_cell());
			if (rc->rank != v.rank || !std::equal(v.dim, v.dim + v.rank, rc->dim))
			{
				auto shape = [](int n, const intptr_t *dim) {
					std::string out;
					for (int k = 0; k < n; ++k)
						out += (k ? " x " : "") + std::to_string(dim[k]);
					return out;
				};
				iso.raise(String("[Index error] slice assignment: the slice has " + shape(v.rank, v.dim) +
				                 " element(s) and the Array " + shape(rc->rank, rc->dim)),
				          cur_line());
			}
		}
		else if (val.is_number())
			scalar = val.to_double();
		else
			iso.raise(String("[Type error] Array elements must be numbers"), cur_line());

		Variant keep(val); // see store_slice
		*tgt = Value::make_null();
		NumArray arr = NumArray::adopt(obj);
		double *data = arr.detach(); // may move the elements, so the place of the region changes
		v = array_region(arr.cell(), parts, rank, scalar_mask);
		intptr_t total = 1;
		for (int k = 0; k < v.rank; ++k)
			total *= v.dim[k];
		intptr_t idx[PHON_MAX_RANK] = {0};
		intptr_t to = v.offset, from = rc ? rc->offset : 0;
		for (intptr_t n = 0; n < total; ++n)
		{
			data[to] = rc ? rc->buf->data[from] : scalar;
			for (int k = 0; k < v.rank; ++k) // the first axis varies fastest
			{
				to += v.stride[k];
				if (rc)
					from += rc->stride[k];
				if (++idx[k] < v.dim[k])
					break;
				idx[k] = 0;
				to -= v.dim[k] * v.stride[k];
				if (rc)
					from -= v.dim[k] * rc->stride[k];
			}
		}
		reg_copy(tgt, 0, arr.to_value());
	};

	// Replace the value of `key` in the Table of R[b] by a reference to it, in R[a]. R[b] receives the (possibly
	// detached) Table, for write-back to its binding.
	auto promote_table_value = [&](int a, int b, Value key) {
		Value obj = base[b];
		if (!reinterpret_cast<TableCell *>(obj.as_cell())->table.contains(key))
			iso.raise(String("[Key error] cannot take a reference to a missing Table key"), cur_line());
		base[b] = Value::make_null();
		Table t = Table::from_value(obj);
		release(obj.as_cell());
		Value *slot = t.detached_value_slot(Variant(key)); // exists (checked); detaches
		Cell *box;
		if (slot->is_reference())
			box = slot->as_reference_box();
		else
		{
			box = reinterpret_cast<Cell *>(make_reference_box(*slot));
			release_value(*slot);
			*slot = Value::make_reference(box);
		}
		retain(box);
		reg_move(base, a, Value::make_reference(box));
		reg_copy(base, b, t.to_value());
	};

	// (*tgt).fname = val. The routed form goes through accessors; the raw form (used
	// inside a field's own accessor) reaches the slot directly.
	auto store_field = [&](Value *tgt, Symbol fname, Value val, bool raw) {
		Value target = *tgt;
		if (!is_instance(target))
		{
			// Foreign-class fields (add_field<T>) are read-only: a known field
			// raises the accessor read-only error, an unknown one the name error.
			if (target.is_cell() && (get_class(class_of(target))->flags & CLASS_FOREIGN))
			{
				Class *fc = get_class(class_of(target));
				if (find_foreign_field(fc, fname))
					iso.raise(String("[Name error] field '") +
					              String(symbol_name(fname)).view() + "' of '" +
					              String(fc->name).view() + "' is read-only",
					          cur_line());
				iso.raise(String("[Name error] '") + String(fc->name).view() +
				              "' has no field '" + String(symbol_name(fname)).view() + "'",
				          cur_line());
			}
			if (is_table(target))
			{
				// Table dot-sugar: t.name = v sets the string key "name".
				// Mirrors store_index on a Table — a reference value is written through
				// its box (no detach), otherwise the CoW table detaches if shared and
				// the (possibly new) table replaces *tgt.
				String kname(symbol_name(fname));
				Variant key(kname.to_value());
				auto *tc = reinterpret_cast<TableCell *>(target.as_cell());
				auto it = tc->table.find(key.value());
				if (it != tc->table.end() && it->second.is_reference())
				{
					store_through_box(it->second, val);
					return;
				}
				*tgt = Value::make_null();
				Table t = Table::adopt(target); // the slot's own reference, moved
				t.set(key, Variant(val));
				reg_copy(tgt, 0, t.to_value());
				return;
			}
			iso.raise(String(target.is_null() ? "[Type error] null has no fields" : "[Type error] value has no fields"), cur_line());
		}
		Cell *obj = target.as_cell();
		Class *c = get_class(obj->class_id());
		int32_t slot = field_slot(c, fname);
		if (slot < 0)
			iso.raise(String("[Name error] '") + String(c->name).view() +
			              "' has no field '" + String(symbol_name(fname)).view() + "'",
			          cur_line());
		const FieldInfo *fi = field_at(c, slot);
		if (!raw && fi->is_private)
			iso.raise(String("[Name error] field '") + String(symbol_name(fname)).view() +
			              "' of '" + String(c->name).view() + "' is private",
			          cur_line());
		if (!raw && fi->setter)
		{
			// Route through the setter, which returns the (mutated, possibly
			// detached) instance so the caller writes it back to its binding.
			Value args2[2] = {target, val};
			Value r = vm_call(iso, Value::make_cell(fi->setter), args2, 2);
			reg_move(tgt, 0, r);
			return;
		}
		if (!raw && fi->getter)
			iso.raise(String("[Name error] field '") + String(symbol_name(fname)).view() +
			              "' of '" + String(c->name).view() + "' is read-only",
			          cur_line());
		if (fi->type)
			check_field_value(iso, c, slot, val, cur_line());
		// If the field is a reference, write through its box (the shared mutable
		// identity); the instance is not detached (design/references.md §7).
		if (holds_live_reference(&instance_fields(obj)[slot]))
		{
			store_through_box(instance_fields(obj)[slot], val);
			return;
		}
		// Raw slot store: a shared value class detaches a private copy first (the
		// detached cell replaces *tgt); a ref class mutates in place.
		if (c->is_value() && obj->refcount() > 1)
		{
			Cell *copy = instance_clone(obj); // rc==1
			release(obj);                      // drop this slot's share
			*tgt = Value::make_cell(copy);
			obj = copy;
		}
		Value *f = instance_fields(obj);
		retain_value(val);
		release_value(f[slot]);
		f[slot] = val;
	};

	// --- INPLACE: storing through a write-back chain without copying it -----------------
	//
	// A store whose object is not a plain local is compiled as: read each level of the
	// path into its own register (GETMODULE, GETINDEX, …), store into the last one, then
	// write every level back where it came from. Each read shares its value with the slot
	// it was read from, so each store on the way detaches a full copy — a loop filling a
	// module-level Table one key at a time copied the Table at every key.
	//
	// INPLACE precedes such a store and examines the path first. Every level has a *home*
	// (the binding, element or field it was read from) and a register. If each home still
	// holds the very cell its register holds, and that cell has no owner besides those two,
	// then the copy the ordinary sequence would make could not be told apart from mutating
	// the original: nothing else can see it, and the write-backs would install it in the
	// homes it replaced. So the registers give up their references, the store runs
	// directly on the innermost home — its sole owner now — and the write-backs are
	// skipped. Otherwise nothing is touched and the ordinary sequence that follows runs.
	//
	// This is why no restore is needed when the store raises: no home is ever emptied, so
	// a caught error finds every binding as it was. The registers that were given up are
	// temporaries of the assignment, dead once it ends either way.

	// The class of the value has reference semantics: its aliases are meant to observe a
	// mutation, so neither it nor anything it is reached through needs a single owner.
	auto has_identity = [](Value v) {
		return is_instance(v) && !get_class(class_of(v))->is_value();
	};

	// Drop the stale references of registers nothing will read again: the current frame's
	// from `first_dead` up, and everything above this frame's window that a suspended
	// frame still counts among its own registers (frames overlap: a callee's window
	// starts inside its caller's, so whatever lies above the innermost one is out of use
	// by all of them). A register freed by the compiler keeps its last value until it is
	// reused, and a leftover copy of a container is indistinguishable from a real alias.
	auto drop_dead_registers = [&](int first_dead) {
		Value *hi = base + proto->num_regs;
		for (const CallFrame &f : iso.frames)
			if (f.base + f.cl->proto->num_regs > hi)
				hi = f.base + f.cl->proto->num_regs;
		for (Value *p = base + first_dead; p < hi; ++p)
			if (p->owns_cell())
			{
				Value dead = *p;
				*p = Value::make_null();
				release_value(dead);
			}
	};

	// `st` is the store INPLACE precedes and `wb` its `nwb` write-backs, innermost level
	// first. Returns the innermost home, with the chain's registers released, when the
	// store may run there; nullptr (and no change) when the ordinary sequence must run.
	auto inplace_home = [&](const Instruction *st, const Instruction *wb, int nwb,
	                        int first_dead) -> Value * {
		const Instruction s = *st;
		const Value stored = base[op_c(s)];
		// A routed setter is script: it could reach the path while the store is under way.
		if (op_of(s) == Opcode::SETFIELD && is_instance(base[op_a(s)]))
		{
			Class *c = get_class(class_of(base[op_a(s)]));
			int32_t slot = field_slot(c, base[op_b(s)].as_symbol());
			if (slot >= 0 && field_at(c, slot)->setter)
				return nullptr;
		}
		// The slot a container keeps the value for `key` in, or nullptr.
		auto element_home = [&](Value cont, Value key) -> Value * {
			if (is_list(cont))
			{
				if (!key.is_int())
					return nullptr;
				auto *l = reinterpret_cast<ListCell *>(cont.as_cell());
				int64_t i = key.as_int();
				int64_t k = i < 0 ? l->size + i : i - 1;
				return (k < 0 || k >= l->size) ? nullptr : &l->data[k];
			}
			if (is_table(cont))
			{
				auto *tc = reinterpret_cast<TableCell *>(cont.as_cell());
				auto it = tc->table.find(key);
				return it == tc->table.end() ? nullptr : &it->second;
			}
			return nullptr;
		};
		// The slot an object keeps the field `name` in, or nullptr when the field is
		// not a plain slot (an accessor stands between it and its value).
		auto field_home = [&](Value cont, Symbol name, bool raw) -> Value * {
			if (is_instance(cont))
			{
				Class *c = get_class(class_of(cont));
				int32_t slot = field_slot(c, name);
				if (slot < 0)
					return nullptr;
				const FieldInfo *fi = field_at(c, slot);
				if (!raw && (fi->getter || fi->setter || fi->is_private))
					return nullptr;
				return &instance_fields(cont.as_cell())[slot];
			}
			if (is_table(cont)) // dot sugar: t.name is t["name"]
			{
				String kname(symbol_name(name));
				return element_home(cont, kname.to_value());
			}
			return nullptr;
		};

		for (bool retried = false;; retried = true)
		{
			Value *innermost = nullptr;
			bool ok = true;
			bool stale = false;       // failed only because of an owner too many
			bool need_unique = true;  // until a level with reference identity is crossed
			for (int i = 0; i < nwb && ok; ++i)
			{
				const Instruction w = wb[i];
				int src = 0;
				Value *home = nullptr;
				Value cont = Value::make_null(); // the container, for an element or a field
				bool has_cont = false;
				switch (op_of(w))
				{
				case Opcode::SETMODULE:
					src = op_a(w);
					home = reinterpret_cast<Value *>(&iso.module_slots[op_bx(w)]);
					if (iso.thread_module)
						home = nullptr; // refused by SETMODULE
					else if (home->is_reference()) // the binding was passed by `ref`
						home = reference_box(*home)->slot;
					break;
				case Opcode::SETUPVAL:
					src = op_a(w);
					home = cl->upvals[op_b(w)]->slot;
					if (home->is_reference()) // a captured `ref` parameter
						home = reference_box(*home)->slot;
					break;
				case Opcode::SETREF:
					src = op_b(w);
					if (base[op_a(w)].is_reference())
						home = reference_box(base[op_a(w)])->slot;
					break;
				case Opcode::SETINDEX:
					src = op_c(w);
					cont = base[op_a(w)];
					has_cont = true;
					home = element_home(cont, base[op_b(w)]);
					break;
				case Opcode::SETFIELD:
				case Opcode::SETFIELDRAW:
					src = op_c(w);
					cont = base[op_a(w)];
					has_cont = true;
					home = field_home(cont, base[op_b(w)].as_symbol(),
					                  op_of(w) == Opcode::SETFIELDRAW);
					break;
				default:
					break;
				}
				const Value x = base[src];
				// The home must still hold what was read from it (the value expression
				// may have rebound it since), and that must be a heap value.
				if (!home || !x.is_cell() || home->bits() != x.bits())
				{
					ok = false;
					break;
				}
				if (has_identity(x))
					need_unique = false; // this level and every one outside it
				else if (need_unique)
				{
					// Exactly the home and the register; a frozen cell may be visible
					// to another thread whatever its count says.
					const Cell *xc = x.as_cell();
					if (xc->refcount() != 2 || xc->is_frozen())
					{
						ok = false;
						stale = xc->refcount() > 2;
						break;
					}
				}
				// The outermost level of a path rooted in a local (or a temporary) has no
				// write-back of its own: the root register is that container's storage,
				// and must be its only owner. Storing the root into itself would close
				// a cycle a copy would not.
				if (i == nwb - 1 && has_cont && need_unique && !has_identity(cont))
				{
					if (cont.bits() == stored.bits() || cont.as_cell()->is_frozen())
						ok = false;
					else if (cont.as_cell()->refcount() != 1)
					{
						ok = false;
						stale = true;
					}
				}
				if (i == 0)
					innermost = home;
			}
			if (ok)
			{
				for (int i = 0; i < nwb; ++i)
				{
					const Instruction w = wb[i];
					Opcode o = op_of(w);
					int src = (o == Opcode::SETMODULE || o == Opcode::SETUPVAL) ? op_a(w)
					          : (o == Opcode::SETREF) ? op_b(w) : op_c(w);
					reg_move(base, src, Value::make_null());
				}
				return innermost;
			}
			if (!stale || retried)
				return nullptr;
			drop_dead_registers(first_dead);
		}
	};

	// Land an in-flight error on the innermost handler belonging to this run: unwind
	// the frames above the try, rebind the dispatch state, and bind the error into the
	// handler's register. Returns false when no handler of this run applies (the
	// caller propagates the error). Shared by the RuntimeError and std::exception paths.
	auto land_on_handler = [&](RuntimeError &err) -> bool {
		if (iso.handlers.empty() || iso.handlers.back().frame_depth <= stop_depth)
			return false;

		Isolate::Handler h = iso.handlers.back();
		iso.handlers.pop_back();

		// Unwind the frames above the try's frame, releasing their registers.
		while (static_cast<intptr_t>(iso.frames.size()) > h.frame_depth)
		{
			CallFrame f = iso.frames.back();
			iso.close_upvalues(f.base);
			for (int i = 0; i < f.cl->proto->num_regs; ++i)
			{
				release_value(f.base[i]);
				f.base[i] = Value::make_null();
			}
			iso.frames.pop_back();
		}

		// Resume in the try's frame at its catch dispatch, with the error bound.
		CallFrame &top = iso.frames.back();
		cl = top.cl;
		proto = cl->proto;
		base = top.base;
		K = proto->constants.data();
		ic_base_cur = iso.ic_base(proto);
		ip = h.land_ip;
		release_value(base[h.err_reg]);
		base[h.err_reg] = err.error; // adopt the in-flight error's reference
		// The registers above belong to the body that was interrupted. Close the variables a
		// closure captured there, and drop the rest: the reference a failed call was given to an
		// element would otherwise make this element look shared.
		iso.close_upvalues(&base[h.err_reg + 1]);
		for (int i = h.err_reg + 1; i < proto->num_regs; ++i)
		{
			release_value(base[i]);
			base[i] = Value::make_null();
		}
		return true;
	};

	// Outer retry loop: the inner interpreter loop runs until it returns (RET/HALT at
	// this run's root) or throws. A RuntimeError is caught here; if an active handler
	// belongs to this run we unwind to it and re-enter the inner loop at its catch
	// dispatch, otherwise it propagates (architecture §10.5).
	for (;;)
	{
		try
		{

	for (;;)
	{
		if constexpr (Debug)
		{
			if (const uint32_t line = proto->statements[ip - proto->code.data()]; line != 0)
			{
				if (iso.debugger)
					iso.debugger->at_statement(iso, proto, ip, static_cast<int>(line));
				iso.safepoint(static_cast<int>(line)); // the user may have stopped the script
			}
		}

		Instruction ins = *ip++;
		Opcode op = op_of(ins);
		int a = op_a(ins);

		switch (op)
		{
		case Opcode::MOVE:
			reg_copy(base, a, base[op_b(ins)]);
			break;
		case Opcode::LOADK:
			reg_copy(base, a, K[op_bx(ins)].value());
			break;
		case Opcode::LOADI:
			reg_move(base, a, Value::make_int(op_sbx(ins)));
			break;
		case Opcode::LOADBOOL:
			reg_move(base, a, Value::make_bool(op_b(ins) != 0));
			break;
		case Opcode::LOADNULL:
		{
			int n = op_b(ins);
			for (int i = 0; i <= n; ++i)
				reg_move(base, a + i, Value::make_null());
			break;
		}
		case Opcode::GETUPVAL:
			// A captured `ref` parameter (or by-ref loop variable) holds a reference.
			reg_copy(base, a, deref(*cl->upvals[op_b(ins)]->slot));
			break;
		case Opcode::SETUPVAL:
		{
			Value *slot = cl->upvals[op_b(ins)]->slot;
			if (PHON_UNLIKELY(slot->is_reference()))
			{
				store_through(iso, reference_box(*slot), base[a], cur_line());
				break;
			}
			retain_value(base[a]);
			release_value(*slot);
			*slot = base[a];
			break;
		}
		case Opcode::GETMODULE:
		{
			// The slot may hold a reference: a module variable passed by `ref`, or any slot
			// in a worker thread.
			Value v = iso.module_slots[op_bx(ins)].value();
			if (PHON_UNLIKELY(v.is_reference()))
				v = read_boxed_slot(iso, op_bx(ins), cur_line());
			reg_copy(base, a, v);
			break;
		}
		case Opcode::SETMODULE:
		{
			Value *slot = reinterpret_cast<Value *>(&iso.module_slots[op_bx(ins)]);
			if (slot->is_reference())
			{
				if (iso.thread_module)
					refuse_thread_store(iso, op_bx(ins), cur_line());
				UpvalueCell *box = reference_box(*slot);
				retain_value(base[a]);
				release_value(*box->slot);
				*box->slot = base[a];
			}
			else
				iso.module_slots[op_bx(ins)] = Variant(base[a]);
			break;
		}

		case Opcode::ADD:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_int() && y.is_int())
			{
				int64_t r;
				if (add_overflow(x.as_int(), y.as_int(), &r) || !Value::is_int_range(r))
					iso.raise(String("[Math error] integer overflow"), cur_line());
				reg_move(base, a, Value::make_int(r));
			}
			else if (x.is_number() && y.is_number())
				reg_move(base, a, Value::make(x.to_double() + y.to_double()));
			else if (is_list(x) && is_list(y))
				reg_move(base, a, list_concat(x, y));
			else if (is_array(x) || is_array(y))
				reg_move(base, a, array_arith(iso, cur_line(), '+', x, y));
			else
				refuse_operands(iso, "'+' expects two numbers, two lists, or an Array", x, y, cur_line());
			break;
		}
		case Opcode::SUB:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_int() && y.is_int())
			{
				int64_t r;
				if (sub_overflow(x.as_int(), y.as_int(), &r) || !Value::is_int_range(r))
					iso.raise(String("[Math error] integer overflow"), cur_line());
				reg_move(base, a, Value::make_int(r));
			}
			else if (x.is_number() && y.is_number())
				reg_move(base, a, Value::make(x.to_double() - y.to_double()));
			else if (is_array(x) || is_array(y))
				reg_move(base, a, array_arith(iso, cur_line(), '-', x, y));
			else
				refuse_operands(iso, "'-' expects two numbers or an Array", x, y, cur_line());
			break;
		}
		case Opcode::MUL:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_int() && y.is_int())
			{
				int64_t r;
				if (mul_overflow(x.as_int(), y.as_int(), &r) || !Value::is_int_range(r))
					iso.raise(String("[Math error] integer overflow"), cur_line());
				reg_move(base, a, Value::make_int(r));
			}
			else if (x.is_number() && y.is_number())
				reg_move(base, a, Value::make(x.to_double() * y.to_double()));
			else if (is_array(x) || is_array(y))
				reg_move(base, a, array_arith(iso, cur_line(), '*', x, y));
			else
				refuse_operands(iso, "'*' expects two numbers or an Array", x, y, cur_line());
			break;
		}
		case Opcode::DIV:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_number() && y.is_number())
				reg_move(base, a, Value::make(x.to_double() / y.to_double())); // '/' always Float
			else if (is_array(x) || is_array(y))
				reg_move(base, a, array_arith(iso, cur_line(), '/', x, y));
			else
				refuse_operands(iso, "'/' expects two numbers or an Array", x, y, cur_line());
			break;
		}
		case Opcode::POW:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_number() && y.is_number())
				reg_move(base, a, Value::make(std::pow(x.to_double(), y.to_double())));
			else if (is_array(x) || is_array(y))
				reg_move(base, a, array_arith(iso, cur_line(), '^', x, y));
			else
				refuse_operands(iso, "'^' expects two numbers or an Array", x, y, cur_line());
			break;
		}
		case Opcode::IDIV:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_int() && y.is_int())
			{
				if (y.as_int() == 0)
					iso.raise(String("[Math error] division by zero"), cur_line());
				if (x.as_int() == Value::INT_MIN_VALUE && y.as_int() == -1)
					iso.raise(String("[Math error] integer overflow"), cur_line());
				reg_move(base, a, Value::make_int(x.as_int() / y.as_int()));
			}
			else
				iso.raise(String("[Type error] 'div' expects integers"), cur_line());
			break;
		}
		case Opcode::MOD:
		{
			Value x = base[op_b(ins)], y = base[op_c(ins)];
			if (x.is_int() && y.is_int())
			{
				if (y.as_int() == 0)
					iso.raise(String("[Math error] division by zero"), cur_line());
				reg_move(base, a, Value::make_int(x.as_int() % y.as_int()));
			}
			else
				iso.raise(String("[Type error] 'mod' expects integers"), cur_line());
			break;
		}
		case Opcode::NEG:
		{
			Value x = base[op_b(ins)];
			if (x.is_int())
			{
				if (x.as_int() == Value::INT_MIN_VALUE)
					iso.raise(String("[Math error] integer overflow"), cur_line());
				reg_move(base, a, Value::make_int(-x.as_int()));
			}
			else if (x.is_double())
				reg_move(base, a, Value::make(-x.as_double()));
			else
				iso.raise(String("[Type error] unary '-' expects a number"), cur_line());
			break;
		}
		case Opcode::EQ:
		case Opcode::NE:
		{
			const Value x = base[op_b(ins)], y = base[op_c(ins)];
			bool equal;
			if (x.is_number() && y.is_number())
				equal = x.to_double() == y.to_double(); // as value_equivalent, without the call
			else
			{
				equal = values_equal(x, y);
				if (PHON_UNLIKELY(iso.comparison_too_deep))
					raise_comparison_too_deep(iso, cur_line());
			}
			reg_move(base, a, Value::make_bool(equal == (op == Opcode::EQ)));
			break;
		}
		case Opcode::LT:
			reg_move(base, a,
			         Value::make_bool(compare_ordered(iso, cur_line(), base[op_b(ins)],
			                                           base[op_c(ins)]) < 0));
			break;
		case Opcode::LE:
			reg_move(base, a,
			         Value::make_bool(compare_ordered(iso, cur_line(), base[op_b(ins)],
			                                           base[op_c(ins)]) <= 0));
			break;
		case Opcode::NOT:
			reg_move(base, a, Value::make_bool(!truthy(base[op_b(ins)])));
			break;
		case Opcode::CONCAT:
		{
			String out;
			for (int r = op_b(ins); r <= op_c(ins); ++r)
				out.append(stringify_dispatch(iso, base[r], cur_line()));
			reg_copy(base, a, out.to_value());
			break;
		}

		case Opcode::JMP:
		{
			int32_t off = op_sbx(ins);
			// Loop back-edges are safepoints (architecture §8.2/§9.4): honour a pending
			// interrupt and service the cycle collector so a long-running loop that
			// produces garbage cycles reclaims them mid-run. All live values sit in
			// counted registers, so raising here unwinds cleanly. The line is read before
			// the jump: afterwards `ip` points before the loop, at the previous statement.
			if (off < 0)
			{
				int line = cur_line();
				ip += off;
				iso.safepoint(line);
			}
			else
				ip += off;
			break;
		}
		case Opcode::JMPF:
			if (!truthy(base[a]))
				ip += op_sbx(ins);
			break;
		case Opcode::JMPT:
			if (truthy(base[a]))
				ip += op_sbx(ins);
			break;
		case Opcode::JMPSET:
			// Option prologue: skip the default-value evaluation when the slot was
			// supplied (i.e. it is not the missing sentinel).
			if (!base[a].is_missing())
				ip += op_sbx(ins);
			break;

		case Opcode::FORPREP:
		{
			// The first pass. The loop runs if the start is within the limit in the direction of the step: the start is
			// then the first value of the variable, as it is written, and the body follows. Otherwise the jump leaves the
			// loop. (The start was stored minus the step, for FORLOOP to add the step back before the first test: in
			// Floats, `(1.0 - 1e20) + 1e20` is 0, and `(0.1 - 1.0) + 1.0` is not 0.1.)
			Value start = base[a], limit = base[a + 1], step = base[a + 2];
			if (!start.is_number() || !limit.is_number() || !step.is_number())
				iso.raise(String("[Type error] numeric 'for' bounds must be numbers"), cur_line());
			bool runs;
			if (start.is_int() && limit.is_int() && step.is_int())
			{
				if (step.as_int() == 0)
					iso.raise(String("[Value error] 'for' step must not be zero"), cur_line());
				runs = step.as_int() > 0 ? start.as_int() <= limit.as_int() : start.as_int() >= limit.as_int();
			}
			else
			{
				const double i = start.to_double(), l = limit.to_double(), s = step.to_double();
				// No comparison with nan is true: the loop would not run, without a word about the missing value.
				if (PHON_UNLIKELY(std::isnan(i) || std::isnan(l) || std::isnan(s)))
					iso.raise(String(std::isnan(i)   ? "[Value error] 'for' start must not be nan"
					                 : std::isnan(l) ? "[Value error] 'for' end must not be nan"
					                                 : "[Value error] 'for' step must not be nan"),
					          cur_line());
				if (s == 0.0)
					iso.raise(String("[Value error] 'for' step must not be zero"), cur_line());
				reg_move(base, a, Value::make(i));
				reg_move(base, a + 1, Value::make(l));
				reg_move(base, a + 2, Value::make(s));
				runs = s > 0 ? i <= l : i >= l;
			}
			if (runs)
				reg_copy(base, a + 3, base[a]); // user-visible loop variable
			else
				ip += op_sbx(ins);
			break;
		}
		case Opcode::FORLOOP:
		{
			// The next passes: add the step, and go back to the body while the result is within the limit.
			Value idx = base[a], limit = base[a + 1], step = base[a + 2];
			bool cont;
			Value next;
			if (PHON_LIKELY(idx.is_int())) // then the limit and the step are Integers too (FORPREP)
			{
				// A sum of two Integers fits in 64 bits; within the limit, it is an Integer.
				int64_t ni = idx.as_int() + step.as_int();
				cont = step.as_int() > 0 ? ni <= limit.as_int() : ni >= limit.as_int();
				if (cont)
					next = Value::make_int(ni);
			}
			else
			{
				const double i = idx.as_double(), l = limit.as_double(), s = step.as_double();
				const double ni = i + s;
				next = Value::make(ni);
				// The limit itself was the last value: nothing is left, whatever the step adds to it.
				cont = i != l && (s > 0 ? ni <= l : ni >= l);
				// More passes are due, but the step is too small to change the variable (1.0 + 1e-20 is 1.0), or the
				// variable is infinite: the loop would never end.
				if (PHON_UNLIKELY(cont && ni == i))
					iso.raise(String("[Value error] the step of the 'for' loop (") + String::convert(s).view() +
					              ") is too small to change its variable (" + String::convert(i).view() + ")",
					          cur_line());
			}
			if (cont)
			{
				reg_move(base, a, next);        // internal index
				reg_copy(base, a + 3, next);    // user-visible loop variable
				// Counted-loop back-edge is a safepoint too, so a long `for` is both
				// interruptible and cycle-collected mid-run (architecture §9.4). Line read
				// before the jump, as for JMP.
				int line = cur_line();
				ip += op_sbx(ins);
				iso.safepoint(line);
			}
			break;
		}

		case Opcode::ITER_INIT:
		{
			// Normalize the collection to an index-walkable form (design §12). A Set
			// is materialized to a List; a Table keeps its cell and stashes its key
			// List in R[A+2]; a List walks in place. Cursor (R[A+1]) starts at 0.
			//
			// A user-class instance is iterated through its methods (architecture §5.6):
			// `iterate()` returns the value to walk instead (a collection, or an object
			// with `next`), and an object with `next` is an iterator, called once per
			// element until it returns null; R[A+2] = true marks that mode.
			Value coll = base[a];
			if (is_instance(coll))
			{
				Value code = user_method(protocol_symbols().iterate, &coll, 1);
				if (!code.is_null())
				{
					Value r = vm_call(iso, code, &coll, 1);
					if (!is_instance(r) && !is_list(r) && !is_set(r) && !is_table(r) && !is_string(r) && !is_array(r))
					{
						const String type = class_name_of(r);
						release_value(r);
						iso.raise(String("[Type error] 'iterate' must return a value that a loop can go through, not ") + type.view(),
						          cur_line());
					}
					reg_move(base, a, r);
					coll = base[a];
				}
				if (is_instance(coll))
				{
					if (user_method(protocol_symbols().next, &coll, 1).is_null())
						iso.raise(String("[Type error] '") + class_name_of(coll).view() +
						              (code.is_null()
						                   ? "' is not iterable (it has no method 'iterate' or 'next')"
						                   : "' is returned by 'iterate' but has no method 'next'"),
						          cur_line());
					// next() advances the object's own state, which a value class would
					// lose at each call (the method works on a copy).
					if (get_class(class_of(coll))->is_value())
						iso.raise(String("[Type error] '") + class_name_of(coll).view() +
						              "' defines 'next', so it must be declared as a ref class",
						          cur_line());
					reg_move(base, a + 2, Value::make_bool(true));
					reg_move(base, a + 1, Value::make_int(0));
					break;
				}
			}
			if (is_list(coll))
				reg_move(base, a + 2, Value::make_null());
			else if (is_set(coll))
			{
				reg_copy(base, a, Set::from_value(coll).to_list().to_value());
				reg_move(base, a + 2, Value::make_null());
			}
			else if (is_table(coll))
				reg_copy(base, a + 2, Table::from_value(coll).keys().to_value());
			else if (is_string(coll))
			{
				// A String iterates its graphemes (design §12), one at each pass: R[A] keeps the text as it is when
				// the loop starts (a later change to the variable makes a copy for the variable, not for the loop),
				// and R[A+2] the place of the next character among its bytes. The 1-based loop keys are grapheme
				// positions. (The characters were all made into a List of one-character texts before the first pass,
				// whether the loop went through them or not.)
				reg_move(base, a + 2, Value::make_int(0));
			}
			else if (is_array(coll))
			{
				if (NumArray::from_value(coll).rank() != 1)
					iso.raise(String("[Type error] a loop cannot go through an Array with two dimensions: use the "
					                 "positions of its rows and columns"),
					          cur_line());
				reg_move(base, a + 2, Value::make_null());
			}
			else
				iso.raise(String(coll.is_null() ? "[Type error] null is not iterable" : "[Type error] value is not iterable"),
				          cur_line());
			// reg_move: R[A+1] may still hold a temporary from the collection expression.
			reg_move(base, a + 1, Value::make_int(0));
			break;
		}

		case Opcode::ITER_NEXT:
		{
			// Advance one element. R[B] receives whether the sequence is exhausted;
			// otherwise R[A+3] = value and (when C == 2) R[A+4] = key/index.
			int ib = a, donereg = op_b(ins), arity = op_c(ins);
			Value src = base[ib];
			int64_t cursor = base[ib + 1].as_int();
			bool exhausted = false;
			if (base[ib + 2].is_bool())
			{
				// An iterator object (ITER_INIT): next() gives the element, null ends.
				Value code = user_method(protocol_symbols().next, &src, 1);
				if (code.is_null())
					iso.raise(String("[Type error] '") + class_name_of(src).view() +
					              "' has no method 'next'",
					          cur_line());
				Value r = vm_call(iso, code, &src, 1);
				if (r.is_null())
					exhausted = true;
				else
				{
					reg_move(base, ib + 3, r);
					if (arity == 2)
						reg_move(base, ib + 4, Value::make_int(cursor + 1)); // 1-based count
				}
			}
			else if (is_table(src))
			{
				List ks = List::from_value(base[ib + 2]);
				if (cursor >= ks.size())
					exhausted = true;
				else
				{
					Variant kv = ks.get(cursor + 1);
					Variant vv = Table::from_value(src).get(kv);
					reg_copy(base, ib + 3, vv.value());
					if (arity == 2)
						reg_copy(base, ib + 4, kv.value());
				}
			}
			else if (is_string(src))
			{
				// The next character starts where the last one ended. A character is found from its own start, as
				// String::at() finds it: the rules that group code points do not look before the start of a group.
				auto *text = reinterpret_cast<StringCell *>(src.as_cell());
				const intptr_t at = static_cast<intptr_t>(base[ib + 2].as_int());
				if (at >= text->byte_size)
					exhausted = true;
				else
				{
					unicode::GraphemeIter it;
					unicode::grapheme_init(it, text->data + at, static_cast<size_t>(text->byte_size - at));
					size_t n = unicode::grapheme_next(it);
					if (n == 0) // cannot happen before the end; never stay in place
						n = static_cast<size_t>(text->byte_size - at);
					String g(Substring(text->data + at, n));
					reg_copy(base, ib + 3, g.to_value());
					if (arity == 2)
						reg_move(base, ib + 4, Value::make_int(cursor + 1));
					base[ib + 2] = Value::make_int(at + static_cast<intptr_t>(n));
				}
			}
			else if (is_array(src))
			{
				NumArray arr = NumArray::from_value(src);
				const intptr_t at = static_cast<intptr_t>(cursor);
				if (cursor >= arr.size())
					exhausted = true;
				else
				{
					reg_move(base, ib + 3, Value::make(arr.get(&at)));
					if (arity == 2)
						reg_move(base, ib + 4, Value::make_int(cursor + 1));
				}
			}
			else // List (a materialized Set is a List)
			{
				List l = List::from_value(src);
				if (cursor >= l.size())
					exhausted = true;
				else
				{
					Variant ev = l.get(cursor + 1);
					reg_copy(base, ib + 3, ev.value());
					if (arity == 2)
						reg_move(base, ib + 4, Value::make_int(cursor + 1)); // 1-based index
				}
			}
			if (exhausted)
			{
				reg_move(base, donereg, Value::make_bool(true));
				break;
			}
			base[ib + 1] = Value::make_int(cursor + 1); // advance
			reg_move(base, donereg, Value::make_bool(false));
			break;
		}

		case Opcode::ITER_INITREF:
		{
			// By-reference iteration (design §12): a List (value by index) or a Table
			// (value by key), made uniquely owned so boxing a slot (and mutation through
			// it) does not disturb any alias. The lowerer writes the collection back to
			// its binding after the loop. Table R[A+2] stashes the key List.
			Value coll = base[a];
			if (is_list(coll))
			{
				base[a] = Value::make_null();
				List l = List::from_value(coll);
				release(coll.as_cell());
				l.reserve(l.size());             // force a private copy if shared
				reg_copy(base, a, l.to_value()); // base[A] = the unique list
				reg_move(base, a + 2, Value::make_null());
			}
			else if (is_table(coll))
			{
				base[a] = Value::make_null();
				Table t = Table::from_value(coll);
				release(coll.as_cell());
				t.make_unique();                          // private copy if shared
				reg_copy(base, a + 2, t.keys().to_value()); // iterate a snapshot of keys
				reg_copy(base, a, t.to_value());
			}
			else if (is_array(coll))
				iso.raise(String("[Type error] cannot iterate an Array by reference "
				                 "(a numeric element is not a boxable value)"),
				          cur_line());
			else
				iso.raise(String("[Type error] by-reference iteration requires a List or Table"),
				          cur_line());
			reg_move(base, a + 1, Value::make_int(0));
			break;
		}

		case Opcode::ITER_NEXTREF:
		{
			// Advance and bind R[A+3] to a *reference* to the current slot (its box), so
			// the loop body mutates it in place; the index/key (C == 2) is by value. The
			// container in R[A] is uniquely owned (ITER_INITREF).
			int ib = a, donereg = op_b(ins), arity = op_c(ins);
			int64_t cursor = base[ib + 1].as_int();
			Value *slot;
			Value keyval;             // the index/key to expose when arity == 2
			if (is_table(base[ib]))
			{
				List ks = List::from_value(base[ib + 2]);
				if (cursor >= ks.size())
				{
					reg_move(base, donereg, Value::make_bool(true));
					break;
				}
				Variant kv = ks.get(cursor + 1);
				auto *tc = reinterpret_cast<TableCell *>(base[ib].as_cell());
				auto it = tc->table.find(kv.value());
				slot = &it->second; // the key came from keys(), so it exists
				keyval = kv.value();
			}
			else // List
			{
				auto *l = reinterpret_cast<ListCell *>(base[ib].as_cell());
				if (cursor >= l->size)
				{
					reg_move(base, donereg, Value::make_bool(true));
					break;
				}
				slot = &l->data[cursor];
				keyval = Value::make_int(cursor + 1); // 1-based index
			}
			Cell *box;
			if (slot->is_reference())
			{
				box = slot->as_reference_box();
			}
			else
			{
				box = reinterpret_cast<Cell *>(make_reference_box(*slot));
				release_value(*slot);
				*slot = Value::make_reference(box);
			}
			retain(box);
			reg_move(base, ib + 3, Value::make_reference(box));
			if (arity == 2)
				reg_copy(base, ib + 4, keyval);
			base[ib + 1] = Value::make_int(cursor + 1);
			reg_move(base, donereg, Value::make_bool(false));
			break;
		}

		case Opcode::CALL:
			invoke_value(a, op_b(ins), op_c(ins));
			break;
		case Opcode::CALLG:
		{
			int nargs = op_b(ins);
			int nnamed = op_c(ins);
			Instruction extra = *ip++; // EXTRA_ARG carries the IC index
			int slot = ic_base_cur + static_cast<int>(op_ax(extra));
			Symbol sym = base[a].as_symbol();
			Value *argv = &base[a + 1];
			ICEntry &ic = iso.ics[slot];
			// The callee symbol is invariant for this site, so the resolved generic is
			// cached in the IC after the first call — skipping find_generic's registry
			// lookup on every subsequent call (the CALLG hot path).
			GenericFunction *g = ic.generic;
			if (PHON_UNLIKELY(!g))
			{
				g = find_generic(sym);
				if (!g)
					iso.raise(String("[Name error] no function named '") +
					              String(symbol_name(sym)).view() + "'",
					          cur_line());
				ic.generic = g;
			}
			void *callable = nullptr;
			if (PHON_UNLIKELY(nnamed != 0))
			{
				const bool construction = sym == init_symbol() && is_instance(argv[0]);
				const bool has_init = construction && get_class(class_of(argv[0]))->has_init;
				if (has_init)
				{
					if (Method *m = bind_init_arguments(iso, g, argv, nargs, nnamed, cur_line()))
					{
						drop_unwanted_references(m->code, argv, nargs);
						invoke(Value::make_cell(reinterpret_cast<Cell *>(m->code)), a, nargs, nnamed);
						break;
					}
				}
				else if (construction && nargs == 1)
				{
					// `Vowel(label = "i", f1 = 280)`, for a class without `init`: the names are those of the
					// fields, which are set as by an assignment from outside of the class.
					for (int j = 0; j < nnamed; ++j)
						store_field(&argv[0], argv[1 + 2 * j].as_symbol(), argv[2 + 2 * j], false);
					Value instance = argv[0];
					argv[0] = Value::make_null();
					for (int j = 1; j <= 2 * nnamed; ++j)
					{
						release_value(argv[j]);
						argv[j] = Value::make_null();
					}
					reg_move(base, a, instance);
					break;
				}
				invoke_generic(g, a, nargs, nnamed); // does not use the inline cache
				break;
			}
			// The inline cache keys on argument classes read directly; a reference
			// argument dispatches on its referent, so those calls take the full-resolve
			// path (which derefs).
			bool has_ref = argv[0].is_reference() || (nargs == 2 && argv[1].is_reference());
			if ((nargs == 1 || nargs == 2) && !has_ref)
			{
				uint64_t c0 = class_of(argv[0]);
				uint64_t key = (c0 << 1);
				if (nargs == 2)
					key = ((c0 << 1) << 25) | (static_cast<uint64_t>(class_of(argv[1])) << 1);
				if (ic.key == key && ic.type_epoch == type_epoch() &&
				    ic.generic_epoch == g->generic_epoch)
				{
					callable = ic.callable;
				}
				else
				{
					Method *m = resolve(g, argv, nargs);
					if (!m)
						iso.raise(no_method_message(iso, sym, argv, nargs), cur_line());
					callable = m->code;
					ic.key = key;
					ic.callable = callable;
					ic.type_epoch = type_epoch();
					ic.generic_epoch = g->generic_epoch;
				}
			}
			else
			{
				Method *m = resolve(g, argv, nargs);
				if (!m)
					iso.raise(no_method_message(iso, sym, argv, nargs), cur_line());
				callable = m->code;
				if (sym == init_symbol())
					drop_unwanted_references(callable, argv, nargs);
			}
			invoke(Value::make_cell(reinterpret_cast<Cell *>(callable)), a, nargs, nnamed);
			break;
		}
		case Opcode::CALLD:
		{
			// Splat call: R[B] is a List of all positional arguments (design §6). Unpack
			// it into base[a+1..] to give the call its dynamic arity, then dispatch (via
			// the generic memo, never the inline cache) or invoke directly.
			int listreg = op_b(ins);
			Value listv = base[listreg];
			if (!is_list(listv))
				iso.raise(String("[Type error] a splat argument ('...') must be a List"), cur_line());
			auto *lc = reinterpret_cast<ListCell *>(listv.as_cell());
			int64_t len = lc->size;
			if (&base[a + 1 + len] > stack_end)
				iso.raise(String("[Runtime error] stack overflow"), cur_line());
			retain_value(listv); // keep the List alive while we overwrite its source slot
			for (int64_t k = 0; k < len; ++k)
			{
				Value e = deref(lc->data[k]); // splat passes values
				retain_value(e);
				release_value(base[a + 1 + k]); // release stale (k==0: the List's own slot +1)
				base[a + 1 + k] = e;
			}
			if (len == 0)
			{
				release_value(base[listreg]); // no element overwrote the source slot
				base[listreg] = Value::make_null();
			}
			release_value(listv);
			int npos = static_cast<int>(len);

			Value callee = base[a];
			if (callee.is_symbol())
			{
				GenericFunction *g = find_generic(callee.as_symbol());
				if (!g)
					iso.raise(String("[Name error] no function named '") +
					              String(symbol_name(callee.as_symbol())).view() + "'",
					          cur_line());
				invoke_generic(g, a, npos, 0);
			}
			else
			{
				invoke_value(a, npos, 0);
			}
			break;
		}
		case Opcode::EXTRA_ARG:
			PHON_UNREACHABLE_MSG("EXTRA_ARG executed on its own");
			break;

		case Opcode::CLOSURE:
		{
			Proto *child = proto->children[op_bx(ins)].get();
			ClosureCell *nc = make_closure(child);
			for (intptr_t i = 0; i < child->upvals.size(); ++i)
			{
				const UpvalDesc &d = child->upvals[i];
				UpvalueCell *uv = d.in_stack ? iso.find_or_make_open_upvalue(&base[d.index])
				                             : cl->upvals[d.index];
				retain(reinterpret_cast<Cell *>(uv));
				nc->upvals[i] = uv;
			}
			reg_move(base, a, Value::make_cell(reinterpret_cast<Cell *>(nc)));
			break;
		}
		case Opcode::CLOSE:
			iso.close_upvalues(&base[a]);
			break;

		case Opcode::MAKEREF:
		{
			// Promote the caller's local R[B] to a first-class boxed reference
			// (design/references.md §2/§6). The box shares the register while the
			// frame lives (open upvalue), so the caller and callee alias one value —
			// mutation writes back with no copy. The same cell serves upvalue capture,
			// so a captured-and-referenced local shares a single box.
			UpvalueCell *box = iso.find_or_make_open_upvalue(&base[op_b(ins)]);
			retain(reinterpret_cast<Cell *>(box)); // R[A] owns a reference to the box
			reg_move(base, a, Value::make_reference(reinterpret_cast<Cell *>(box)));
			break;
		}
		case Opcode::DEREF:
			// Read through a reference (identity if R[B] is not one).
			reg_copy(base, a, deref(base[op_b(ins)]));
			break;
		case Opcode::SETREF:
		{
			// Write through the reference in R[A] into the box's slot.
			store_through(iso, reference_box(base[a]), base[op_b(ins)], cur_line());
			break;
		}
		case Opcode::MAYBEPROMOTE:
		{
			// Indirect-call argument load (design/references.md §6.2): the source local
			// R[B] feeds argument position A-C-1 (args sit right after the callee R[C]).
			// If the callee marks that position `ref`, pass a reference — forwarding an
			// existing box, or promoting a plain local into a fresh one; otherwise pass
			// the value (dereferencing the source if it is itself a reference).
			int c_reg = op_c(ins);
			int argpos = a - c_reg - 1;
			Value src = base[op_b(ins)];
			if ((callable_ref_mask(&base[c_reg]) >> argpos) & 1u)
			{
				if (src.is_reference())
				{
					reg_copy(base, a, src); // forward the existing box
				}
				else
				{
					UpvalueCell *box = iso.find_or_make_open_upvalue(&base[op_b(ins)]);
					retain(reinterpret_cast<Cell *>(box));
					reg_move(base, a, Value::make_reference(reinterpret_cast<Cell *>(box)));
				}
			}
			else
			{
				reg_copy(base, a, deref(src));
			}
			break;
		}
		case Opcode::MAYBEBOX:
		{
			// A non-lvalue argument already computed into R[A]: if the callee R[C]
			// marks this position `ref`, box the value (closed, no write-back) so the
			// callee still receives a reference; else leave it a plain value.
			int c_reg = op_c(ins);
			int argpos = a - c_reg - 1;
			if ((callable_ref_mask(&base[c_reg]) >> argpos) & 1u)
			{
				UpvalueCell *box = make_reference_box(base[a]);
				reg_move(base, a, Value::make_reference(reinterpret_cast<Cell *>(box)));
			}
			break;
		}
		case Opcode::NOREF:
		{
			// The argument that follows can only be passed by value (a constant, say): refuse it
			// if the callee R[C] marks its position `ref`. R[A] holds the message.
			int c_reg = op_c(ins);
			if ((callable_ref_mask(&base[c_reg]) >> (a - c_reg - 1)) & 1u)
				iso.raise(String::from_value(base[a]), cur_line());
			break;
		}
		case Opcode::PROMOTEINDEX:
		{
			// Promote a List element or Table value to a first-class reference
			// (design/references.md §7): detach the (value-semantic) container so aliases
			// keep the plain value, then box the slot in place. R[A] and the slot share the
			// box, so mutation through the reference is visible via the container. R[B]
			// receives the (possibly detached) container for write-back to its binding.
			// A Table *key* can never be referenced (owner invariant), so only its value is.
			Value obj = base[op_b(ins)], idx = base[op_c(ins)];
			if (is_list(obj))
			{
				if (!idx.is_int())
					iso.raise(String("[Index error] List index must be an Integer"), cur_line());
				base[op_b(ins)] = Value::make_null();
				List lst = List::from_value(obj);
				release(obj.as_cell());
				Value *slot = reinterpret_cast<Value *>(&lst.ref(idx.as_int())); // detaches
				Cell *box;
				if (slot->is_reference())
					box = slot->as_reference_box();
				else
				{
					box = reinterpret_cast<Cell *>(make_reference_box(*slot));
					release_value(*slot);
					*slot = Value::make_reference(box);
				}
				retain(box);
				reg_move(base, a, Value::make_reference(box));
				reg_copy(base, op_b(ins), lst.to_value());
				break;
			}
			if (is_table(obj))
			{
				promote_table_value(a, op_b(ins), idx);
				break;
			}
			if (is_array(obj))
				iso.raise(String("[Type error] cannot take a reference to an Array element "
				                 "(a numeric element is not a boxable value)"),
				          cur_line());
			iso.raise(String("[Type error] only a List element or Table value can be passed by "
			                 "reference"),
			          cur_line());
			break;
		}
		case Opcode::PROMOTEFIELD:
		case Opcode::PROMOTEFIELDRAW:
		{
			// Promote an instance field to a reference (as PROMOTEINDEX, for a field slot).
			// The rules of GETFIELD and SETFIELD apply: a private field is only reachable
			// through `this`, and the box of a typed field remembers its type.
			const bool raw = op == Opcode::PROMOTEFIELDRAW;
			Value obj = base[op_b(ins)];
			if (is_table(obj)) // `t.name` is `t["name"]`
			{
				String key(symbol_name(base[op_c(ins)].as_symbol()));
				promote_table_value(a, op_b(ins), key.to_value());
				break;
			}
			if (!is_instance(obj))
				iso.raise(String(obj.is_null() ? "[Type error] null has no fields" : "[Type error] value has no fields"), cur_line());
			Symbol fname = base[op_c(ins)].as_symbol();
			Cell *inst = obj.as_cell();
			Class *c = get_class(inst->class_id());
			int32_t slotno = field_slot(c, fname);
			if (slotno < 0)
				iso.raise(String("[Name error] '") + String(c->name).view() + "' has no field '" +
				              String(symbol_name(fname)).view() + "'",
				          cur_line());
			const FieldInfo *fi = field_at(c, slotno);
			if (!raw && fi->is_private)
				iso.raise(String("[Name error] field '") + String(symbol_name(fname)).view() +
				              "' of '" + String(c->name).view() + "' is private",
				          cur_line());
			if (!raw && (fi->getter || fi->setter))
				iso.raise(String("[Type error] a computed field cannot be passed by reference"),
				          cur_line());
			// Detach a shared value-class instance so aliases keep the plain field value.
			base[op_b(ins)] = Value::make_null();
			if (c->is_value() && inst->refcount() > 1)
			{
				Cell *copy = instance_clone(inst);
				release(inst);
				inst = copy;
			}
			Value *slot = &instance_fields(inst)[slotno];
			Cell *box;
			if (slot->is_reference())
			{
				box = slot->as_reference_box();
			}
			else
			{
				UpvalueCell *fresh = make_reference_box(*slot);
				if (fi->type)
				{
					fresh->field_class = c;
					fresh->field_slot = slotno;
				}
				box = reinterpret_cast<Cell *>(fresh);
				release_value(*slot);
				*slot = Value::make_reference(box);
			}
			retain(box);
			reg_move(base, a, Value::make_reference(box));
			reg_copy(base, op_b(ins), Value::make_cell(inst)); // (possibly detached) instance back
			release(inst); // reg_copy retained; drop our transient reference
			break;
		}
		case Opcode::PROMOTEUPVAL:
		{
			// An upvalue *is* a reference box (design/references.md §3), so a reference
			// to a captured variable is simply a reference to that box — writes through
			// it reach the captured variable's storage. A captured `ref` parameter already
			// holds a reference, which is forwarded.
			Value captured = *cl->upvals[op_b(ins)]->slot;
			Cell *box = captured.is_reference() ? captured.as_reference_box()
			                                    : reinterpret_cast<Cell *>(cl->upvals[op_b(ins)]);
			retain(box);
			reg_move(base, a, Value::make_reference(box));
			break;
		}
		case Opcode::PROMOTEMODULE:
		{
			// Box the module slot in place (a persistent slot needs no write-back); a
			// later GETMODULE derefs and eventually auto-collapses it.
			if (iso.thread_module)
				refuse_thread_store(iso, op_bx(ins), cur_line());
			Value *slot = reinterpret_cast<Value *>(&iso.module_slots[op_bx(ins)]);
			Cell *box;
			if (slot->is_reference())
			{
				if (PHON_UNLIKELY(deref(*slot).is_missing()))
					refuse_removed_variable(iso, op_bx(ins), cur_line());
				box = slot->as_reference_box();
			}
			else
			{
				box = reinterpret_cast<Cell *>(make_reference_box(*slot));
				release_value(*slot);
				*slot = Value::make_reference(box);
			}
			retain(box);
			reg_move(base, a, Value::make_reference(box));
			break;
		}

		case Opcode::DEFMETHOD:
		{
			// Register R[A] (a closure) as a method on the generic named by the
			// method-def, then journal it so the Isolate owns the closure and can
			// retract the whole run's registrations on teardown (design §11).
			const MethodDef &md = proto->method_defs[op_bx(ins)];
			GenericFunction *g = get_or_create_generic(md.name);
			SmallVector<Class *, 4> sig;
			for (intptr_t i = 0; i < md.sig.size(); ++i)
				sig.push_back(resolve_type_ref(md.sig[i], iso, cur_line()));
			// `ref` is meaningful only for value types; a `ref` on a reference-class
			// parameter would be a silent no-op, so it is rejected (§4).
			for (intptr_t i = 0; i < sig.size(); ++i)
				if ((md.ref_mask & (uint64_t(1) << i)) && sig[i]->is_ref())
				{
					release_value(base[a]);
					base[a] = Value::make_null();
					iso.raise(String("[Type error] 'ref' is not allowed on the reference-class "
					                 "parameter of '") +
					              String(symbol_name(md.name)).view() + "'",
					          cur_line());
				}
			if (md.default_init && accepts_no_arguments(g, sig[0]->base))
			{
				release_value(base[a]);
				base[a] = Value::make_null();
				break;
			}
			Cell *clo = base[a].as_cell(); // the closure holds this register's +1
			void *previous = method_code(g, sig, md.is_vararg); // what a redefinition replaces
			// The methods of a class are independent of those of the other classes, so their `ref`
			// parameters are left out of the mask of the generic function, which is uniform. The
			// engine calls them with values, which setup_callee_frame boxes as the code requires;
			// a construction consults the class (Class::init_ref_mask).
			AddMethod res = md.of_class && md.name == init_symbol() && !join_init_ref_mask(sig[0], g, md)
			    ? AddMethod::RefMaskConflict
			    : add_method(g, sig, md.of_class ? 0 : md.ref_mask, md.is_vararg, clo);
			if (res != AddMethod::Ok)
			{
				release_value(base[a]);
				base[a] = Value::make_null();
				const char *why = res == AddMethod::RefMaskConflict
				    ? "[Type error] all the versions of a function must have the same 'ref' parameters: '"
				    : "[Type error] ambiguous definition of '";
				iso.raise(String(why) + String(symbol_name(md.name)).view() + "'", cur_line());
			}
			if (md.of_class && md.name == init_symbol() && !md.default_init)
				sig[0]->has_init = true;
			iso.record_method(g, std::move(sig), md.is_vararg, clo, previous); // takes the +1
			base[a] = Value::make_null();              // ownership moved
			break;
		}

		case Opcode::DEFCLASS:
		{
			// Register a user class at module load: resolve its base, build the field
			// layout, and place the class object in R[A] (the caller SETMODULEs it into
			// the class's binding). Its methods register via the following DEFMETHODs.
			const ClassDef &cd = proto->class_defs[op_bx(ins)];
			Class *base_cls = resolve_type_ref(cd.base, iso, cur_line());
			SmallVector<FieldInfo, 4> fields;
			for (intptr_t i = 0; i < cd.fields.size(); ++i)
			{
				const FieldDef &fdef = cd.fields[i];
				FieldInfo fi;
				fi.name = fdef.name;
				fi.type = resolve_type_ref(fdef.type, iso, cur_line());
				fi.is_private = fdef.is_private;
				// Accessor closures capture nothing (top-level protos), so make_closure
				// is complete; the Isolate owns them for its lifetime.
				if (fdef.getter_proto >= 0)
				{
					Cell *g = reinterpret_cast<Cell *>(
					    make_closure(proto->children[fdef.getter_proto].get()));
					iso.keep_alive(g);
					fi.getter = g;
				}
				if (fdef.setter_proto >= 0)
				{
					Cell *s = reinterpret_cast<Cell *>(
					    make_closure(proto->children[fdef.setter_proto].get()));
					iso.keep_alive(s);
					fi.setter = s;
				}
				fields.push_back(fi);
			}
			std::string name(symbol_name(cd.name));
			Class *c = add_user_class(name.c_str(), base_cls, cd.is_ref,
			                          fields.data(), static_cast<int32_t>(fields.size()));
			c->init_ref_mask = base_cls->init_ref_mask; // it can use the inits of its base class
			c->has_init = base_cls->has_init;
			iso.record_class(c, proto->source_path); // retired if this file is unloaded or reloaded
			// The field-defaults thunk (like the accessors, a nothing-capturing top-level
			// proto): compiled in this module, invoked at every construction site via
			// INITDEFAULTS so the initializers resolve in this module's scope.
			if (cd.defaults_proto >= 0)
			{
				Cell *d = reinterpret_cast<Cell *>(
				    make_closure(proto->children[cd.defaults_proto].get()));
				iso.keep_alive(d);
				c->defaults = d;
			}
			reg_copy(base, a, class_object(c));
			break;
		}

		case Opcode::INITDEFAULTS:
		{
			// Apply the field-default initializers for the fresh instance in R[A], walking
			// its class hierarchy base→derived and running each class's `@defaults` thunk
			// (compiled in that class's own module, so cross-module construction resolves
			// each initializer in the right scope). Each thunk returns the possibly-detached
			// instance (value classes copy-on-write), so the result is threaded back into
			// R[A]. Reuses vm_call, exactly like a routed field setter.
			apply_default_chain(iso, base, a);
			break;
		}

		case Opcode::NEW:
		{
			Class *c = class_denoted_by(base[op_b(ins)]);
			// User classes and the Error hierarchy are constructible; other builtins
			// (List, Float, …) are not — their `T(x)` is conversion, not construction.
			if (!c || ((c->flags & CLASS_BUILTIN) && !is_a(c, error_class())))
				iso.raise(String("[Type error] value is not a constructible class"), cur_line());
			Cell *cell = make_instance(c); // fresh, rc==1
			reg_move(base, a, Value::make_cell(cell));
			init_typed_fields(cell, c);
			break;
		}

		case Opcode::GETFIELD:
		case Opcode::GETFIELDRAW:
		{
			Value obj = base[op_b(ins)];
			if (!is_instance(obj))
			{
				// A registered C++ class (add_class<T>) exposes read-only fields whose
				// getters are typed natives (architecture §11.2, add_field<T>): route the read
				// through the getter, exactly like an accessor'd user field. RAW cannot
				// occur here (no script accessor bodies on a foreign class) but routes
				// identically for safety.
				if (obj.is_cell() && (get_class(class_of(obj))->flags & CLASS_FOREIGN))
				{
					Class *fc = get_class(class_of(obj));
					Symbol fn = base[op_c(ins)].as_symbol();
					const FieldInfo *ffi = find_foreign_field(fc, fn);
					if (!ffi)
						iso.raise(String("[Name error] '") + String(fc->name).view() +
						              "' has no field '" + String(symbol_name(fn)).view() + "'",
						          cur_line());
					// As in invoke(): a getter that raises without a line reports this one.
					iso.native_call_line = cur_line();
					Value r = vm_call(iso, Value::make_cell(ffi->getter), &obj, 1);
					reg_move(base, a, r); // r carries +1
					break;
				}
				if (is_table(obj))
				{
					// Table dot-sugar: t.name reads the string key "name",
					// so an injected namespace like `phon` exposes phon.get_version() /
					// phon.settings. A missing key is a [Key error] — dot implies a known
					// member. t["name"] is the same read.
					Variant key(String(symbol_name(base[op_c(ins)].as_symbol())).to_value());
					Table tbl = Table::from_value(obj);
					if (!tbl.contains(key))
						raise_missing_key(iso, key.value(), cur_line());
					reg_copy(base, a, tbl.get(key).value());
					break;
				}
				iso.raise(String(obj.is_null() ? "[Type error] null has no fields" : "[Type error] value has no fields"), cur_line());
			}
			Symbol fname = base[op_c(ins)].as_symbol();
			Class *c = get_class(class_of(obj));
			int32_t slot = field_slot(c, fname);
			if (slot < 0)
				iso.raise(String("[Name error] '") + String(c->name).view() +
				              "' has no field '" + String(symbol_name(fname)).view() + "'",
				          cur_line());
			const FieldInfo *fi = field_at(c, slot);
			if (op == Opcode::GETFIELD && fi->is_private)
				iso.raise(String("[Name error] field '") + String(symbol_name(fname)).view() +
				              "' of '" + String(c->name).view() + "' is private",
				          cur_line());
			if (op == Opcode::GETFIELD && fi->getter)
			{
				// Route through the getter: get(obj) -> value.
				Value r = vm_call(iso, Value::make_cell(fi->getter), &obj, 1);
				reg_move(base, a, r); // r carries +1
			}
			else
				reg_copy(base, a, deref_collapse(&instance_fields(obj.as_cell())[slot])); // may be a ref
			break;
		}

		case Opcode::SETFIELD:
		case Opcode::SETFIELDRAW:
			// R[A].field(R[B]) = R[C]
			store_field(&base[a], base[op_b(ins)].as_symbol(), base[op_c(ins)],
			            op == Opcode::SETFIELDRAW);
			break;

		case Opcode::NEWLIST:
		{
			int n = op_b(ins);
			List lst(0);
			lst.reserve(n);
			for (int i = 1; i <= n; ++i)
				lst.append(Variant(base[a + i]));
			reg_copy(base, a, lst.to_value());
			break;
		}
		case Opcode::NEWARRAY:
		{
			// R[A+1..A+B] are the elements in row-major source order; C = nrow (0 => a
			// 1-D array of B elements). Stored column-major, integers promoted to Float.
			int count = op_b(ins);
			int nrow_code = op_c(ins);
			int rank = (nrow_code == 0) ? 1 : 2;
			intptr_t nrow = (rank == 1) ? 1 : nrow_code;
			intptr_t ncol = (rank == 1) ? count : (nrow_code ? count / nrow_code : 0);
			intptr_t dims[2];
			if (rank == 1)
				dims[0] = count;
			else
			{
				dims[0] = nrow;
				dims[1] = ncol;
			}
			NumArray arr = NumArray::make(rank, dims);
			double *d = arr.detach(); // fresh, unique, contiguous
			for (intptr_t r = 0; r < nrow; ++r)
				for (intptr_t c = 0; c < ncol; ++c)
				{
					Value ev = base[a + 1 + r * ncol + c]; // row-major source
					double x;
					if (ev.is_int())
						x = static_cast<double>(ev.as_int()); // Integer -> Float
					else if (ev.is_double())
						x = ev.as_double();
					else
						iso.raise(String("[Type error] array elements must be numbers"), cur_line());
					d[r + c * nrow] = x; // column-major destination
				}
			reg_copy(base, a, arr.to_value());
			break;
		}
		case Opcode::NEWTABLE:
		{
			int n = op_b(ins);
			Table t;
			for (int i = 0; i < n; ++i)
				t.set(Variant(base[a + 1 + 2 * i]), Variant(base[a + 2 + 2 * i]));
			reg_copy(base, a, t.to_value());
			break;
		}
		case Opcode::NEWSET:
		{
			int n = op_b(ins);
			Set s;
			for (int i = 1; i <= n; ++i)
				s.add(Variant(base[a + i]));
			reg_copy(base, a, s.to_value());
			break;
		}
		case Opcode::LISTAPPEND:
		{
			Value lv = base[a];
			if (!is_list(lv))
				iso.raise(String("[Type error] '+=' target is not a List"), cur_line());
			base[a] = Value::make_null();   // hand ownership to the wrapper (adopt: no buffering)
			List lst = List::adopt(lv);
			lst.append(Variant(base[op_b(ins)]));
			reg_copy(base, a, lst.to_value());
			break;
		}
		case Opcode::LISTEXTEND:
		{
			// Append every element of List R[B] to List R[A] (the splat expansion that
			// builds a call's positional-argument list). R[B] is a distinct List.
			Value lv = base[a];
			if (!is_list(lv))
				iso.raise(String("[Type error] splat target is not a List"), cur_line());
			Value src = base[op_b(ins)];
			if (!is_list(src))
				iso.raise(String("[Type error] a splat argument ('...') must be a List"), cur_line());
			auto *sc = reinterpret_cast<ListCell *>(src.as_cell());
			int64_t n = sc->size;
			base[a] = Value::make_null(); // hand ownership to the wrapper (adopt: no buffering)
			List lst = List::adopt(lv);
			lst.reserve(lst.size() + n);
			for (int64_t k = 0; k < n; ++k)
				lst.append(Variant(deref(sc->data[k]))); // splat passes values, not references
			reg_copy(base, a, lst.to_value());
			break;
		}
		case Opcode::GETINDEX:
		{
			Value obj = base[op_b(ins)], idx = base[op_c(ins)];
			if (is_list(obj))
			{
				if (!idx.is_int())
					iso.raise(String("[Index error] List index must be an Integer"), cur_line());
				auto *l = reinterpret_cast<ListCell *>(obj.as_cell());
				int64_t i = idx.as_int();
				int64_t k = i < 0 ? l->size + i : i - 1; // 1-based, negatives from end
				if (k < 0 || k >= l->size)
					iso.raise(String("[Index error] List index out of range"), cur_line());
				reg_copy(base, a, deref_collapse(&l->data[k])); // element may be a reference (§7)
			}
			else if (is_table(obj))
			{
				// A missing key is an error, as a position outside a list: a script that expects one uses contains(t, key)
				// or get(t, key, default).
				auto *tc = reinterpret_cast<TableCell *>(obj.as_cell());
				auto it = tc->table.find(idx);
				if (it == tc->table.end())
					raise_missing_key(iso, idx, cur_line());
				reg_copy(base, a, deref_collapse(&it->second)); // a value may be a reference (§7)
			}
			else if (is_string(obj))
			{
				if (!idx.is_int())
					iso.raise(String("[Index error] String index must be an Integer"), cur_line());
				String s = String::from_value(obj);
				Substring g = s.at(idx.as_int());
				reg_copy(base, a, String(g).to_value());
			}
			else if (is_array(obj))
			{
				// A single scalar index reads one element (a Float); rank must be 1.
				auto *arr = reinterpret_cast<ArrayCell *>(obj.as_cell());
				intptr_t off = array_index_offset(iso, cur_line(), arr, &idx, 1);
				reg_move(base, a, Value::make(arr->buf->data[off]));
			}
			else if (is_instance(obj))
			{
				Value args2[2] = {obj, idx};
				Value code = user_method(protocol_symbols().get_item, args2, 2);
				if (code.is_null())
					iso.raise(String("[Type error] '") + class_name_of(obj).view() +
					              "' is not indexable (it has no method 'get_item')",
					          cur_line());
				Value r = vm_call(iso, code, args2, 2);
				reg_move(base, a, r);
			}
			else if (auto *ix = foreign_indexer(obj))
				foreign_get(ix, obj, &idx, 1, 1, 0, a);
			else
				iso.raise(String("[Type error] value is not indexable"), cur_line());
			break;
		}
		case Opcode::GETIDXN:
		{
			// R[A] = R[B][ R[B+1 .. B+C] ] — a scalar element of a NumArray (C indices).
			int objreg = op_b(ins), nidx = op_c(ins);
			Value obj = base[objreg];
			if (is_instance(obj))
			{
				// The object and its indices are consecutive registers: the call's arguments.
				Value code = user_method(protocol_symbols().get_item, &base[objreg], nidx + 1);
				if (code.is_null())
					iso.raise(String("[Type error] '") + class_name_of(obj).view() +
					              "' has no method 'get_item' for " + String(std::to_string(nidx)).view() +
					              " indices",
					          cur_line());
				Value r = vm_call(iso, code, &base[objreg], nidx + 1);
				reg_move(base, a, r);
				break;
			}
			if (!is_array(obj))
			{
				if (auto *ix = foreign_indexer(obj))
				{
					foreign_get(ix, obj, &base[objreg + 1], nidx, 1, 0, a);
					break;
				}
				iso.raise(String("[Type error] multi-dimensional indexing requires an Array"),
				          cur_line());
			}
			auto *arr = reinterpret_cast<ArrayCell *>(obj.as_cell());
			intptr_t off = array_index_offset(iso, cur_line(), arr, &base[objreg + 1], nidx);
			reg_move(base, a, Value::make(arr->buf->data[off]));
			break;
		}
		case Opcode::SETINDEX:
			store_index(&base[a], base[op_b(ins)], base[op_c(ins)]);
			break;
		case Opcode::SETIDXN:
		{
			// R[A][ R[B .. B+rank) ] = R[C]; the rank is in EXTRA_ARG.
			Instruction extra = *ip++;
			store_indices(&base[a], &base[op_b(ins)], static_cast<int>(op_ax(extra)), base[op_c(ins)]);
			break;
		}
		case Opcode::GETSLICE:
		{
			// R[A] = R[B][ slice(R[C], R[C+1], R[C+2]) ]  (start, stop, step; null = default)
			Value obj = base[op_b(ins)];
			int c = op_c(ins);
			if (is_list(obj))
			{
				auto *l = reinterpret_cast<ListCell *>(obj.as_cell());
				SliceSpec s = slice_spec(base[c], base[c + 1], base[c + 2], l->size);
				List out(0);
				for_each_slice_pos(s, l->size, [&](int64_t k) {
					out.append(Variant(deref(l->data[k]))); // element may be a reference (§7)
				});
				reg_copy(base, a, out.to_value());
			}
			else if (is_string(obj))
			{
				String str = String::from_value(obj);
				SliceSpec s = slice_spec(base[c], base[c + 1], base[c + 2], str.length());
				String out;
				for_each_slice_pos(s, str.length(), [&](int64_t k) { out.append(str.at(k + 1)); });
				reg_copy(base, a, out.to_value());
			}
			else if (is_array(obj))
			{
				// A single slice indexes a 1-D NumArray, producing a **zero-copy view** that
				// shares the buffer (design §9). start0 = 0-based first position; count and
				// step give the new dim/stride.
				auto *arr = reinterpret_cast<ArrayCell *>(obj.as_cell());
				if (arr->rank != 1)
					iso.raise(String("[Index error] a single slice requires a 1-D Array"), cur_line());
				SliceSpec s = slice_spec(base[c], base[c + 1], base[c + 2], arr->dim[0]);
				const SliceRange r = slice_range(s, arr->dim[0]);
				intptr_t new_off = arr->offset + r.first * arr->stride[0];
				intptr_t new_dim = r.count;
				intptr_t new_stride = slice_stride(arr->stride[0], s.step, r.count);
				NumArray view = NumArray::make_view(arr->buf, new_off, 1, &new_dim, &new_stride);
				reg_copy(base, a, view.to_value());
			}
			else if (auto *ix = foreign_indexer(obj))
				foreign_get(ix, obj, &base[c], 1, 3, 0, a);
			else
				iso.raise(String("[Type error] value is not sliceable"), cur_line());
			break;
		}
		case Opcode::GETVIEW:
		{
			// R[A] = a view of NumArray R[B] over C axes. Each axis has a 3-register slice-part
			// block at R[B+1+3k]; a scalar axis (marked in the EXTRA_ARG mask) collapses —
			// its index is R[B+1+3k] and it drops from the result rank. Zero-copy: the view
			// shares the buffer (design §9).
			int objreg = op_b(ins), rank = op_c(ins);
			Instruction extra = *ip++; // EXTRA_ARG: scalar-axis bitmask
			uint32_t scalar_mask = op_ax(extra);
			Value obj = base[objreg];
			if (!is_array(obj))
			{
				if (auto *ix = foreign_indexer(obj))
				{
					foreign_get(ix, obj, &base[objreg + 1], rank, 3, scalar_mask, a);
					break;
				}
				iso.raise(String("[Type error] multi-dimensional slicing requires an Array"),
				          cur_line());
			}
			auto *arr = reinterpret_cast<ArrayCell *>(obj.as_cell());
			ArrayRegion v = array_region(arr, &base[objreg + 1], rank, scalar_mask);
			if (v.rank == 0) // every axis was scalar: a single element (a Float)
				reg_move(base, a, Value::make(arr->buf->data[v.offset]));
			else
			{
				NumArray view = NumArray::make_view(arr->buf, v.offset, v.rank, v.dim, v.stride);
				reg_copy(base, a, view.to_value());
			}
			break;
		}
		case Opcode::INPLACE:
		{
			// The store that follows, and the B write-backs after it, in one step when the
			// path they cover is the aggregate's only owner (see inplace_home). R[A] and up
			// are dead. When the path is shared this does nothing and they run as written.
			const Instruction *st = ip;
			const Instruction s = *st;
			const Instruction *wb = st + (op_of(s) == Opcode::SETIDXN || op_of(s) == Opcode::SETVIEW ? 2 : 1);
			int nwb = op_b(ins);
			Value *home = inplace_home(st, wb, nwb, a);
			if (!home)
				break;
			switch (op_of(s))
			{
			case Opcode::SETINDEX:
				store_index(home, base[op_b(s)], base[op_c(s)]);
				break;
			case Opcode::SETIDXN:
				store_indices(home, &base[op_b(s)], static_cast<int>(op_ax(st[1])), base[op_c(s)]);
				break;
			case Opcode::SETSLICE:
				store_slice(home, &base[op_b(s)], base[op_c(s)]);
				break;
			case Opcode::SETVIEW:
				store_view(home, &base[op_b(s)], static_cast<int>(op_ax(st[1]) & 0xFF), op_ax(st[1]) >> 8, base[op_c(s)]);
				break;
			case Opcode::SETFIELD:
			case Opcode::SETFIELDRAW:
				store_field(home, base[op_b(s)].as_symbol(), base[op_c(s)],
				            op_of(s) == Opcode::SETFIELDRAW);
				break;
			default:
				PHON_UNREACHABLE_MSG("INPLACE before something that is not a store");
			}
			ip = wb + nwb;
			break;
		}
		case Opcode::SETSLICE:
			// R[A][ slice(R[B], R[B+1], R[B+2]) ] = R[C]
			store_slice(&base[a], &base[op_b(ins)], base[op_c(ins)]);
			break;
		case Opcode::SETVIEW:
		{
			// R[A][ axes at R[B], 3 registers each ] = R[C]; EXTRA_ARG: the rank, then the mask of the scalar axes.
			uint32_t extra = op_ax(*ip++);
			store_view(&base[a], &base[op_b(ins)], static_cast<int>(extra & 0xFF), extra >> 8, base[op_c(ins)]);
			break;
		}
		case Opcode::IS:
		{
			Class *c = class_denoted_by(base[op_c(ins)]);
			// The name is an ordinary one (a type can be stored in a variable), so it may stand
			// for anything. `false` would hide the mistake, and a `catch` would miss the error.
			if (PHON_UNLIKELY(!c))
				iso.raise(String("[Type error] 'is' and 'catch' expect a type, not a value of type ") +
				              class_name_of(deref(base[op_c(ins)])).view(),
				          cur_line());
			bool r = value_is_a(base[op_b(ins)], c);
			reg_move(base, a, Value::make_bool(r));
			break;
		}

		case Opcode::CHKOPT:
		{
			Value v = deref(base[a]);
			if (v.is_null())
				break;
			Class *c = class_denoted_by(base[op_b(ins)]);
			if (!c) // as in resolve_type_ref: the declaration of the class has not run
				iso.raise(String("[Type error] a type used here is not a class, or its declaration failed"), cur_line());
			if (!value_is_a(v, c))
				iso.raise(String("[Type error] option '") +
				              String(symbol_name(proto->option_names[op_c(ins)])).view() + "' expects " +
				              String(c->name).view() + ", not " + class_name_of(v).view(),
				          cur_line());
			break;
		}

		case Opcode::CHKRET:
		{
			Value v = deref(base[a]);
			if (v.is_null() && op_c(ins) == 0)
				break;
			Class *c = class_denoted_by(base[op_b(ins)]);
			if (!c)
				iso.raise(String("[Type error] a type used here is not a class, or its declaration failed"), cur_line());
			if (!value_is_a(v, c))
			{
				String who("this function");
				if (proto->name != NO_SYMBOL)
					who = String("'") + String(symbol_name(proto->name)).view() + "'";
				iso.raise(String("[Type error] ") + who.view() + " must return " + String(c->name).view() +
				              ", not " + class_name_of(v).view(),
				          cur_line());
			}
			break;
		}

		case Opcode::SPAWN:
		{
			// base[a] holds the generic name symbol; base[a+1..a+B] the arguments. Resolve
			// the method here (arg classes are unchanged by transfer), then hand the
			// callable + args to the concurrency seam, which transfers the args and launches
			// the worker. The Isolate owns the resulting handle (async; joined at teardown);
			// C tells whether R[A] receives it too.
			int nargs = op_b(ins);
			Symbol sym = base[a].as_symbol();
			Value *argv = &base[a + 1];
			GenericFunction *g = find_generic(sym);
			if (!g)
				iso.raise(String("[Name error] no function named '") +
				              String(symbol_name(sym)).view() + "'",
				          cur_line());
			Method *m = resolve(g, argv, nargs);
			if (!m)
				iso.raise(no_method_message(iso, sym, argv, nargs), cur_line());
			Value code = Value::make_cell(reinterpret_cast<Cell *>(m->code));
			Cell *handle = vm_spawn(iso, code, argv, nargs, cur_line());
			iso.adopt_thread(handle); // Isolate owns the worker (joined at teardown)
			for (int i = 0; i <= nargs; ++i)
			{
				release_value(base[a + i]);
				base[a + i] = Value::make_null();
			}
			if (op_c(ins)) // the script uses the handle
				reg_copy(base, a, Value::make_cell(handle));
			break;
		}

		case Opcode::RET:
		case Opcode::HALT:
		{
			int b = op_b(ins);
			Value result = (b == 1) ? base[a] : Value::make_null();
			retain_value(result);
			iso.close_upvalues(base);
			for (int i = 0; i < proto->num_regs; ++i)
			{
				release_value(base[i]);
				base[i] = Value::make_null();
			}
			CallFrame f = iso.frames.back();
			iso.frames.pop_back();
			// Discard any handlers belonging to the frame that just returned (a return
			// from within a try emits POPTRY, but this keeps the stack sound regardless).
			while (!iso.handlers.empty() &&
			       iso.handlers.back().frame_depth > static_cast<intptr_t>(iso.frames.size()))
				iso.handlers.pop_back();
			if (iso.frames.size() == stop_depth)
				return result; // this run's top frame returned; caller adopts the +1
			release_value(*f.ret_slot);
			*f.ret_slot = result; // adopt the retain into the caller slot
			CallFrame &caller = iso.frames.back();
			cl = caller.cl;
			proto = cl->proto;
			base = caller.base;
			K = proto->constants.data();
			ic_base_cur = iso.ic_base(proto);
			ip = f.ret_ip;
			break;
		}

		case Opcode::PUSHTRY:
			iso.handlers.push_back(Isolate::Handler{static_cast<intptr_t>(iso.frames.size()), base,
			                                        ip + op_sbx(ins), a});
			break;
		case Opcode::POPTRY:
			iso.handlers.pop_back();
			break;
		case Opcode::THROW:
		{
			Value ev = base[a];
			Class *ec = ev.is_cell() ? get_class(class_of(ev)) : nullptr;
			if (!ec || !is_a(ec, error_class()))
				iso.raise(String("[Type error] only an Error can be thrown"), cur_line());
			Value msgv = instance_fields(ev.as_cell())[0]; // slot 0 == message
			String msg = is_string(msgv) ? String::from_value(msgv) : String(ec->name);
			capture_error_trace(iso, ev.as_cell(), cur_line()); // origin, if not already set
			retain_value(ev);                                    // the in-flight error owns a reference
			throw RuntimeError{msg, cur_line(), ev};
		}

		default:
			PHON_UNREACHABLE_MSG("unknown opcode");
		}
	}

		}
		catch (RuntimeError &err)
		{
			// exit(): not an error of the script, and no `try` stops it.
			if (iso.exit_pending)
				throw;
			if constexpr (Debug)
				if (iso.debugger)
					iso.debugger->at_error(iso, err);
			// No handler belongs to this run -> propagate to the caller / do_string.
			if (!land_on_handler(err))
				throw;
		}
		catch (const SyntaxError &)
		{
			// Keeps its type on the way to the embedder, which shows the position in the
			// file; natives that compile code report it to scripts themselves.
			throw;
		}
		catch (const std::exception &e)
		{
			// A recoverable types-layer failure (ScriptError: bad index, empty container, …)
			// or any other exception of the host thrown by a native function or a field
			// getter (a file that cannot be read when a field loads it, for instance):
			// convert it to a thrown script Error at the current line — mirroring
			// Isolate::raise, but built here so it can be dispatched to a handler of
			// this run without re-throwing through the enclosing try.
			String msg(e.what());
			Cell *ec = make_error(msg);
			capture_error_trace(iso, ec, cur_line());
			RuntimeError err{std::move(msg), cur_line(), Value::make_cell(ec)};
			// exit() in a function of the script that a native called, which reported it as its own error.
			if (iso.exit_pending)
				throw err;
			if constexpr (Debug)
				if (iso.debugger)
					iso.debugger->at_error(iso, err);
			if (!land_on_handler(err))
				throw err;
		}
	}
}

Value run(Isolate &iso)
{
	return PHON_UNLIKELY(iso.debugger != nullptr) ? run_loop<true>(iso) : run_loop<false>(iso);
}

// Call `callee` with `argc` borrowed args and run it to completion, returning its
// result (+1). A native runs inline; a closure gets a fresh frame placed above the
// current top frame's registers, then run() executes it re-entrantly. This is the
// C++→script seam used for to_string dispatch (and any native→generic callback).
Value vm_call(Isolate &iso, Value callee, Value *args, int argc)
{
	if (is_native(callee))
	{
		auto *nf = reinterpret_cast<NativeCell *>(callee.as_cell());
		return nf->fn(iso, nf, args, argc);
	}
	PHON_ASSERT_MSG(is_closure(callee), "vm_call on a non-callable");
	auto *cl = reinterpret_cast<ClosureCell *>(callee.as_cell());
	Proto *cp = cl->proto;

	// Base the new frame above the caller's live registers, or — when invoked at the host
	// boundary with no live frame (Runtime::call on an idle session, via call_from_host) —
	// at the stack root, the same base execute() uses. run()'s stop_depth is derived from
	// the frame count at entry, so it terminates correctly either way.
	Value *nb = iso.frames.size() == 0 ? iso.stack() + 1
	                                   : iso.frames.back().base + iso.frames.back().cl->proto->num_regs;
	Value *stack_end = iso.stack() + iso.stack_capacity();
	// The frame needs room for its registers *and* the staged args (a variadic callee
	// stages more positional args than its packed frame holds).
	int span = argc > cp->num_regs ? argc : cp->num_regs;
	if (nb + span > stack_end)
		iso.raise(String("[Runtime error] stack overflow"), 0);
	check_arguments(iso, cp, args, argc, 0);
	for (int i = 0; i < argc; ++i)
	{
		nb[i] = args[i];
		if (args[i].is_cell())
			retain(args[i].as_cell());
	}
	// This window is fresh (uninitialized) stack, so raw-null the non-arg slots before
	// setup_callee_frame — its release loop assumes every slot holds a releasable value.
	for (int i = argc; i < cp->num_regs; ++i)
		nb[i] = Value::make_null();
	setup_callee_frame(iso, cp, nb, argc, /*nnamed=*/0, 0);
	iso.frames.push_back(CallFrame{cl, nb, nullptr, nullptr}); // ret slot unused: run() stops here
	return run(iso);
}

// --- named functions as first-class values (design §6) -------------------------
// `var f = twice` loads the singleton Function cell for the generic `twice`; a call
// through the variable lands here, resolves the generic by name on the actual
// argument types, and invokes the selected method — so the value stays correct as
// overloads are added (or retracted by the registration journal) after it was taken.

Value generic_value_trampoline(Isolate &iso, NativeCell *self, Value *args, int argc)
{
	GenericFunction *g = find_generic(self->name);
	if (!g || g->methods.size() == 0)
		iso.raise(String("[Name error] function '") + String(symbol_name(self->name)).view() +
		              "' is not defined",
		          0);
	Method *m = resolve(g, args, argc);
	if (!m)
		iso.raise(no_method_message(iso, self->name, args, argc), 0);
	return vm_call(iso, Value::make_cell(reinterpret_cast<Cell *>(m->code)), args, argc);
}

// A conversion that a script asked for met a value nested too deep to be written whole (see MAX_TEXT_DEPTH): an error,
// instead of a text with "...". `line` is 0 for a built-in function, which reports the line of its call.
[[noreturn]] PHON_NOINLINE void raise_text_too_deep(Isolate &iso, int line)
{
	t_text_too_deep = false;
	iso.raise(String("[Value error] Cannot convert to text a value that is nested more than ") +
	              String::convert(intptr_t(MAX_TEXT_DEPTH)).view() + " levels deep",
	          line);
}

// The builtin representation, for a script.
PHON_FORCE_INLINE String text_for_script(Isolate &iso, Value v, int line)
{
	// A text is its own representation, and the most frequent operand of `&`.
	if (is_string(v))
		return String::from_value(v);
	String text = to_string_value(v);
	if (PHON_UNLIKELY(t_text_too_deep))
		raise_text_too_deep(iso, line);
	return text;
}

String stringify_dispatch(Isolate &iso, Value v, int line)
{
	// A user class with a `to_string` method stringifies through it (design §12);
	// everything else uses the builtin representation. Only a *script* (closure)
	// method is invoked — the builtin `to_string` native forwards back here, so
	// calling it would recurse.
	if (is_instance(v))
	{
		if (GenericFunction *g = find_generic(intern("to_string")))
		{
			Method *m = resolve(g, &v, 1);
			if (m)
			{
				Value code = Value::make_cell(reinterpret_cast<Cell *>(m->code));
				if (is_closure(code))
				{
					Value r = vm_call(iso, code, &v, 1);
					String s = is_string(r) ? String::from_value(r) : to_string_value(r);
					release_value(r);
					if (PHON_UNLIKELY(t_text_too_deep))
						raise_text_too_deep(iso, line);
					return s;
				}
			}
		}
	}
	return text_for_script(iso, v, line);
}

} // namespace

bool is_unloaded_function(Value f, const std::string &dir_prefix)
{
	if (is_closure(f))
	{
		auto *c = reinterpret_cast<ClosureCell *>(f.as_cell());
		return c->proto && c->proto->source_path.compare(0, dir_prefix.size(), dir_prefix) == 0;
	}
	if (is_native(f))
	{
		auto *n = reinterpret_cast<NativeCell *>(f.as_cell());
		if (n->fn == &generic_value_trampoline)
		{
			GenericFunction *g = find_generic(n->name);
			return !g || g->methods.size() == 0;
		}
	}
	return false;
}

Cell *generic_function_value(Symbol name)
{
	// One cell per name, for the life of the process (generics are never destroyed;
	// the mutex covers the rare concurrent-compilation case). The map is a
	// deliberately never-destroyed heap root, reachable from the static pointer: a
	// value-typed static would run its destructor at exit *before* LeakSanitizer's
	// check (atexit LIFO vs. the early-registered LSan hook), orphaning these
	// process-lifetime cells and reporting each as a leak. Keeping the map alive keeps
	// the cells reachable, so a legitimate function-value (script `var f = g`, or the
	// embedding get_function) is clean under ASan.
	static std::mutex mu;
	static auto *cells = new std::unordered_map<uint32_t, Cell *>();
	std::lock_guard<std::mutex> lock(mu);
	auto it = cells->find(name.id);
	if (it != cells->end())
		return it->second;
	NativeCell *nf = make_native(&generic_value_trampoline, name, 0, -1);
	Cell *c = reinterpret_cast<Cell *>(nf); // the map keeps the creation reference
	cells->emplace(name.id, c);
	return c;
}

Value execute(Isolate &iso, ClosureCell *main)
{
	Value *stack = iso.stack();
	Value *stack_end = stack + iso.stack_capacity();

	// Root frame: leave stack[0] as the result sink; registers start at stack[1].
	Value *root_base = stack + 1;
	Proto *mp = main->proto;
	PHON_CHECK(root_base + mp->num_regs <= stack_end, "[Runtime error] stack overflow");
	for (int i = 0; i < mp->num_regs; ++i)
		root_base[i] = Value::make_null();
	iso.frames.push_back(CallFrame{main, root_base, nullptr, &stack[0]});
	return run(iso);
}

Value run_callable(Isolate &iso, Value callee, Value *args, int argc)
{
	if (is_native(callee))
	{
		auto *nf = reinterpret_cast<NativeCell *>(callee.as_cell());
		return nf->fn(iso, nf, args, argc);
	}
	PHON_ASSERT_MSG(is_closure(callee), "run_callable on a non-callable");
	auto *cl = reinterpret_cast<ClosureCell *>(callee.as_cell());
	Proto *cp = cl->proto;

	// A fresh Isolate has no frames: build the root frame at the base of the stack, the
	// same layout execute() uses for a module main (stack[0] is the result sink).
	Value *stack = iso.stack();
	Value *stack_end = stack + iso.stack_capacity();
	Value *base = stack + 1;
	int span = argc > cp->num_regs ? argc : cp->num_regs;
	PHON_CHECK(base + span <= stack_end, "[Runtime error] stack overflow");
	check_arguments(iso, cp, args, argc, 0);
	for (int i = 0; i < argc; ++i)
	{
		base[i] = args[i];
		if (args[i].is_cell())
			retain(args[i].as_cell());
	}
	for (int i = argc; i < cp->num_regs; ++i)
		base[i] = Value::make_null();
	setup_callee_frame(iso, cp, base, argc, /*nnamed=*/0, 0);
	iso.frames.push_back(CallFrame{cl, base, nullptr, &stack[0]});
	return run(iso);
}

Value call_from_host(Isolate &iso, Value callee, Value *args, int argc)
{
	// vm_call handles both the re-entrant case (a script is running on `iso`) and the
	// idle case (no live frame — it bases the frame at the stack root, like execute()).
	// Unlike run_callable it also works when `callee` is a native that re-enters the VM
	// (a named-function value's dispatch trampoline), which is exactly what a fetched
	// script function is.
	return vm_call(iso, callee, args, argc);
}

// Stringify dispatching a user to_string (for print and the string library).
String stringify(Isolate &iso, Value v) { return stringify_dispatch(iso, v); }

String stringify_builtin(Isolate &iso, Value v) { return text_for_script(iso, v, 0); }

// Declared in runtime/native_traits.hpp, for the thunks of the native functions.
namespace detail {

void raise_integer_overflow(Isolate &iso) { iso.raise(String("[Math error] integer overflow"), 0); }

void check_native_store(Isolate &iso, UpvalueCell *box, Value v)
{
	if (box->field_class)
		check_field_value(iso, box->field_class, box->field_slot, v, 0);
}

} // namespace detail

GenericFunction *named_function(Value v) { return wrapped_generic(v); }

void pin_param_classes(Isolate &iso, Proto *p)
{
	if (iso.thread_module)
		return; // a worker that starts another one: its own spawner has done it
	for (intptr_t i = 0; i < p->param_checks.size(); ++i)
	{
		ParamCheck &pc = p->param_checks[i];
		if (pc.type.kind == TypeRef::ModuleSlot && static_cast<intptr_t>(pc.type.value) < iso.module_slots.size())
			pc.pinned.store(class_denoted_by(iso.module_slots[pc.type.value].value()), std::memory_order_relaxed);
	}
}

} // namespace phonometrica
