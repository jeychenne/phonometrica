// Phonometrica engine — class system tests (intervals, renumbering, metaclasses).
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/vm/isolate.hpp>
#include <phon/engine/types/string.hpp>
#include "test_framework.hpp"

#include <string>

using namespace phonometrica;

TEST_CASE("builtin subtype intervals")
{
	Class *obj = get_class(CID_OBJECT);
	Class *integer = get_class(CID_INTEGER);
	Class *flt = get_class(CID_FLOAT);
	Class *str = get_class(CID_STRING);

	CHECK(is_a(integer, obj));
	CHECK(is_a(str, obj));
	CHECK(is_a(obj, obj));
	CHECK(!is_a(obj, integer)); // Object is not a subtype of Integer
	CHECK(!is_a(integer, flt)); // sibling primitives
	CHECK(!is_a(integer, str));
}

TEST_CASE("numeric tower: Object -> Number -> Real -> {Integer, Float}")
{
	Class *obj = get_class(CID_OBJECT);
	Class *number = get_class(CID_NUMBER);
	Class *real = get_class(CID_REAL);
	Class *integer = get_class(CID_INTEGER);
	Class *flt = get_class(CID_FLOAT);
	Class *str = get_class(CID_STRING);

	// Integer and Float are subtypes of Real and Number (and still of Object).
	CHECK(is_a(integer, real));
	CHECK(is_a(flt, real));
	CHECK(is_a(integer, number));
	CHECK(is_a(flt, number));
	CHECK(is_a(integer, obj));
	CHECK(is_a(real, number));
	CHECK(is_a(number, obj));

	// The abstract bases are not subtypes of the leaves, and String is outside the tower.
	CHECK(!is_a(real, integer));
	CHECK(!is_a(number, real));
	CHECK(!is_a(str, number));
	CHECK(!is_a(integer, flt)); // still siblings

	// A concrete value's class is still the leaf, never the abstract base.
	CHECK(class_of(Value::make_int(5)) == CID_INTEGER);
	CHECK(class_of(Value::make(1.5)) == CID_FLOAT);
	CHECK(value_is_a(Value::make_int(5), real));
	CHECK(value_is_a(Value::make(1.5), number));
	CHECK(!value_is_a(Value::make_bool(true), number));
}

TEST_CASE("class_of maps every Value to its class")
{
	CHECK(class_of(Value::make_int(5)) == CID_INTEGER);
	CHECK(class_of(Value::make(1.5)) == CID_FLOAT);
	CHECK(class_of(Value::make_bool(true)) == CID_BOOLEAN);
	CHECK(class_of(Value::make_null()) == CID_NULL);
	CHECK(class_of(Value::make_symbol(Symbol{7})) == CID_SYMBOL);

	String s("hi");
	CHECK(class_of(s.to_value()) == CID_STRING);
}

TEST_CASE("value_is_a uses the interval test")
{
	Class *obj = get_class(CID_OBJECT);
	Class *integer = get_class(CID_INTEGER);
	Class *str = get_class(CID_STRING);

	CHECK(value_is_a(Value::make_int(5), integer));
	CHECK(value_is_a(Value::make_int(5), obj));
	CHECK(!value_is_a(Value::make_int(5), str));

	String s("hi");
	CHECK(value_is_a(s.to_value(), str));
	CHECK(value_is_a(s.to_value(), obj));
	CHECK(!value_is_a(s.to_value(), integer));
}

TEST_CASE("add_class builds a subtype hierarchy")
{
	Class *obj = get_class(CID_OBJECT);
	uint32_t epoch0 = type_epoch();

	Class *animal = add_class("Animal", obj, 0);
	CHECK(type_epoch() > epoch0); // renumbering bumped the epoch
	Class *dog = add_class("Dog", animal, 0);
	Class *cat = add_class("Cat", animal, 0);

	CHECK(is_a(dog, animal));
	CHECK(is_a(dog, obj));
	CHECK(is_a(cat, animal));
	CHECK(!is_a(dog, cat)); // siblings
	CHECK(!is_a(animal, dog));
	CHECK(!is_a(dog, get_class(CID_INTEGER)));

	// Builtins are unaffected by user-class additions.
	CHECK(is_a(get_class(CID_INTEGER), obj));
	CHECK(class_of(Value::make_int(1)) == CID_INTEGER);
}

TEST_CASE("renumbering after a mid-tree insert keeps subtyping correct")
{
	Class *obj = get_class(CID_OBJECT);
	Class *base = add_class("Base", obj, 0);
	Class *a = add_class("A", base, 0);
	Class *b = add_class("B", base, 0);
	CHECK(is_a(a, base));
	CHECK(is_a(b, base));

	uint32_t epoch_before = type_epoch();
	// Insert a subclass of A after B already exists — intervals shift, is_a holds.
	Class *a_child = add_class("AChild", a, 0);
	CHECK(type_epoch() > epoch_before);
	CHECK(is_a(a_child, a));
	CHECK(is_a(a_child, base));
	CHECK(is_a(a_child, obj));
	CHECK(!is_a(a_child, b));
	CHECK(!is_a(b, a_child));
	// Previously-created relationships still correct after the shift.
	CHECK(is_a(a, base));
	CHECK(is_a(b, base));
	CHECK(!is_a(a, b));
}

TEST_CASE("metaclasses and class objects")
{
	Class *flt = get_class(CID_FLOAT);
	Class *integer = get_class(CID_INTEGER);

	Value float_obj = class_object(flt);
	CHECK(float_obj.is_cell());
	// Cached: same class object each time.
	CHECK(class_object(flt).identical(float_obj));
	// The class object denotes Float.
	CHECK(class_denoted_by(float_obj) == flt);
	CHECK(class_denoted_by(Value::make_int(3)) == nullptr);

	// Distinct classes have distinct metaclasses, so their class objects have
	// different dispatch classes — the basis for cast(x, Float) vs cast(x, Integer).
	Value int_obj = class_object(integer);
	CHECK(class_of(float_obj) != class_of(int_obj));
	CHECK(class_of(float_obj) == metaclass_of(flt)->id);
	// The metaclass is a subtype of the root metaclass Class.
	CHECK(is_a(metaclass_of(flt), get_class(CID_CLASS)));
}

// --- `ClassName(args)` on a builtin class (DEVIATIONS 31) ---------------------
//
// A builtin class stays visible to the name resolver (CLASS_BUILTIN), so `is` and
// type annotations work; a *call* on that name is redirected to the factory generic
// of the same name, when the library registers one. NEW is never involved — it would
// allocate a plain instance and skip the C++ constructor entirely.

namespace {

// Compiling `code` must fail with a SyntaxError whose message contains `needle`.
bool compile_error_contains(const char *code, const char *needle)
{
	Runtime rt;
	try
	{
		rt.do_string(code);
	}
	catch (const SyntaxError &e)
	{
		return std::string(e.what()).find(needle) != std::string::npos;
	}
	catch (...)
	{
		return false;
	}
	return false;
}

} // namespace

TEST_CASE("construction: Regex(pattern) reaches the factory and is a Regex")
{
	Runtime rt;
	CHECK(rt.do_string("var re = Regex('^a(..)')\nre is Regex").value().as_bool());
	CHECK(String::from_value(rt.do_string("Regex('^b').pattern").value()) == "^b");
	// The two-argument overload dispatches too.
	CHECK(rt.do_string("get_group(match(Regex('foo', 'caseless'), 'FOOBAR'), 0) == 'FOO'")
	          .value()
	          .as_bool());
}

TEST_CASE("construction: Channel() is a Channel")
{
	// Channel used to be hidden from the resolver so that `Channel(...)` would reach
	// its generic; the price was that `is Channel` answered false. Redirecting the
	// call instead of hiding the class fixes both at once.
	Runtime rt;
	CHECK(rt.do_string("var c = Channel()\nc is Channel").value().as_bool());
	CHECK(rt.do_string("var c = Channel(4)\nc is Channel").value().as_bool());
}

TEST_CASE("construction: a class with no factory gets a diagnostic, not a stub error")
{
	// A registered C++ class could plausibly gain a factory...
	CHECK(compile_error_contains("Match('x')", "no constructor is registered for class 'Match'"));
	// ...a core type never will: its values come from literals and conversions.
	CHECK(compile_error_contains("List(1)", "class 'List' cannot be constructed from a script"));
	CHECK(compile_error_contains("Float(1)", "class 'Float' cannot be constructed from a script"));
	CHECK(compile_error_contains("String(1)", "class 'String' cannot be constructed from a script"));
}

// --- init, typed fields, compound field assignment, global declarations -----------

namespace {

bool runtime_error_contains(const char *code, const char *needle)
{
	Runtime rt;
	try
	{
		rt.do_string(code);
	}
	catch (const RuntimeError &e)
	{
		return std::string(e.what()).find(needle) != std::string::npos;
	}
	catch (...)
	{
		return false;
	}
	return false;
}

} // namespace

TEST_CASE("init: returning a value is a compile error")
{
	CHECK(compile_error_contains("class P\n method init()\n return 3\n end\nend",
	                             "'init' cannot return a value"));
}

TEST_CASE("init: a bare return still yields the instance")
{
	Runtime rt;
	const char *src = "class P\n field x = 0\n method init(v)\n if v < 0 then\n return\n end\n"
	                  " this.x = v\n end\nend\n"
	                  "var a = P(-1)\nvar b = P(4)\n(a is P) and a.x == 0 and b.x == 4";
	CHECK(rt.do_string(src).value().as_bool());
}

TEST_CASE("global: a global declaration inside a function is a compile error")
{
	CHECK(compile_error_contains("function f()\n global var g = 1\nend",
	                             "'global' is only allowed at the top level"));
}

TEST_CASE("fields: a typed field refuses a value of another type, accepts null and subtypes")
{
	Runtime rt;
	CHECK(rt.do_string("class P\n field x as Number = 0\nend\nvar p = P()\np.x = 2.5\np.x = null\n"
	                   "p.x = 3\np.x == 3")
	          .value()
	          .as_bool());
	CHECK(runtime_error_contains("class P\n field x as Number = 0\nend\nvar p = P()\np.x = \"a\"",
	                             "field 'x' of 'P' expects Number, not String"));
	// The default value is checked too, at construction.
	CHECK(runtime_error_contains("class P\n field x as Integer = 1.5\nend\nvar p = P()",
	                             "field 'x' of 'P' expects Integer, not Float"));
}

TEST_CASE("fields: compound assignment to a field keeps value semantics")
{
	Runtime rt;
	const char *src = "class P\n field x = 0\n method init()\n this.x += 2\n end\nend\n"
	                  "var p = P()\np.x += 1\nvar l = [p]\nl[1].x += 10\n"
	                  "var t = {\"q\": {\"r\": 1}}\nt.q.r += 5\n"
	                  "p.x == 3 and l[1].x == 13 and t.q.r == 6";
	CHECK(rt.do_string(src).value().as_bool());
}
