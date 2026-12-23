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

// --- the method set: get_item/set_item, iterate/next; other names refused -----------

TEST_CASE("methods: a name outside the method set is refused")
{
	CHECK(compile_error_contains("class P\n method size()\n return 1\n end\nend",
	                             "'size' cannot be a method"));
	CHECK(compile_error_contains("class P\n method iterate(x)\n end\nend",
	                             "method 'iterate' takes no parameter"));
	CHECK(compile_error_contains("class P\n method set_item(i)\n end\nend",
	                             "method 'set_item' takes the index"));
	CHECK(compile_error_contains("class P\n method set_item(i, v)\n return 1\n end\nend",
	                             "'set_item' cannot return a value"));
}

TEST_CASE("methods: to_string always returns a String")
{
	auto with = [](const std::string &type, const std::string &body) {
		return "class P\n method to_string()" + type + "\n " + body + "\n end\nend\nprint(P())";
	};
	const char *declared = "'to_string' always returns a String: it cannot declare another type";
	for (const char *type : {" as Number", " as Object", " as List", " as P", " as Null"})
		CHECK(compile_error_contains(with(type, "return \"a\"").c_str(), declared));
	CHECK(compile_error_contains(with(" as Strng", "return \"a\"").c_str(), "unknown type 'Strng'"));
	CHECK(compile_error_contains(with("", "return").c_str(), "'to_string' must return a String"));
	for (const char *type : {"", " as String"})
	{
		CHECK(runtime_error_contains(with(type, "return 1").c_str(), "'to_string' must return String, not Integer"));
		CHECK(runtime_error_contains(with(type, "return null").c_str(), "'to_string' must return String, not Null"));
		CHECK(runtime_error_contains(with(type, "var a = 1").c_str(), "'to_string' must return String, not Null"));
		Runtime rt;
		CHECK(rt.do_string((with(type, "try\n return \"a\"\n finally\n var b = 1\n end") + "\n\"{P()}\" & to_string(P()) == \"aa\"").c_str())
		          .value().as_bool());
	}
	// A function in the method, and the other methods, keep their own rules.
	Runtime rt;
	CHECK(rt.do_string("class P\n method to_string()\n var f = function() return 1 end\n return \"{f()}\"\n end\n"
	                   " method get_item(i) as Number\n return null\n end\nend\nto_string(P()) == \"1\" and P()[1] == null")
	          .value().as_bool());
}

TEST_CASE("methods: iterate returns a value that a loop can go through")
{
	auto with = [](const std::string &type, const std::string &value) {
		return "class P\n method iterate()" + type + "\n return " + value + "\n end\nend\nvar n = 0\nfor x in P() do\n n += 1\nend\nn == 2";
	};
	for (const char *type : {" as Number", " as Boolean", " as Function", " as Null"})
		CHECK(compile_error_contains(with(type, "[1, 2]").c_str(), "'iterate' must return a value that a loop can go through"));
	CHECK(runtime_error_contains(with("", "5").c_str(), "'iterate' must return a value that a loop can go through, not Integer"));
	CHECK(runtime_error_contains(with(" as List", "null").c_str(), "'iterate' must return a value that a loop can go through, not Null"));
	CHECK(runtime_error_contains(with(" as List", "\"ab\"").c_str(), "'iterate' must return List, not String"));
	for (auto &ok : {with("", "[1, 2]"), with(" as Object", "[1, 2]"), with(" as List", "[1, 2]"), with(" as Table", "{\"a\": 1, \"b\": 2}"),
	                 with(" as Set", "Set([1, 2])"), with(" as String", "\"ab\""), with(" as Array", "Array([1, 2])")})
	{
		Runtime rt;
		CHECK(rt.do_string(ok.c_str()).value().as_bool());
	}
	Runtime rt;
	CHECK(rt.do_string("ref class I\n field n = 0\n method next() as Integer\n this.n += 1\n return if this.n > 2 then null else this.n end\n end\nend\n"
	                   "class P\n method iterate() as I\n return I()\n end\nend\nvar s = 0\nfor x in P() do\n s += x\nend\ns == 3")
	          .value().as_bool());
}

TEST_CASE("methods: get_item and set_item give an instance square brackets")
{
	Runtime rt;
	const char *src = "class Grid\n field cells = [0, 0, 0, 0]\n"
	                  " method get_item(i)\n return this.cells[i]\n end\n"
	                  " method get_item(i, j)\n return this.cells[(i - 1) * 2 + j]\n end\n"
	                  " method set_item(i, v)\n this.cells[i] = v\n end\n"
	                  " method set_item(i, j, v)\n this.cells[(i - 1) * 2 + j] = v\n end\nend\n"
	                  "var g = Grid()\ng[1] = 5\ng[2, 1] = 7\ng[1] += 1\n"
	                  "var copy = g\ncopy[4] = 9\n"                       // value semantics
	                  "var l = [g]\nl[1][2] = 3\n"                         // nested write-back
	                  "g[1] == 6 and g[3] == 7 and g[2, 1] == 7 and g[4] == 0 and copy[4] == 9"
	                  " and l[1][2] == 3 and g[2] == 0";
	CHECK(rt.do_string(src).value().as_bool());
	CHECK(runtime_error_contains("class P\nend\nvar p = P()\np[1]",
	                             "'P' is not indexable (it has no method 'get_item')"));
}

TEST_CASE("methods: iterate returns the collection that a for loop walks")
{
	Runtime rt;
	const char *src = "class Corpus\n field names = [\"a\", \"b\", \"c\"]\n"
	                  " method iterate()\n return this.names\n end\nend\n"
	                  "var s = \"\"\nfor i, n in Corpus() do\n s &= \"{i}{n}\"\nend\n"
	                  "s == \"1a2b3c\" and len([n for n in Corpus()]) == 3";
	CHECK(rt.do_string(src).value().as_bool());
}

TEST_CASE("methods: next is called until it returns null, lazily")
{
	Runtime rt;
	const char *src = "ref class Countdown\n field n = 0\n"
	                  " method init(n)\n this.n = n\n end\n"
	                  " method next()\n if this.n == 0 then\n return null\n end\n"
	                  " this.n -= 1\n return this.n + 1\n end\nend\n"
	                  "class Launch\n method iterate()\n return Countdown(3)\n end\nend\n"
	                  "var got = []\nfor x in Countdown(3) do\n append(got, x)\nend\n"
	                  "var c = Countdown(100)\nfor x in c do\n if x == 98 then\n break\n end\nend\n"
	                  "var keys = []\nfor k, x in Launch() do\n append(keys, k)\nend\n"
	                  "got == [3, 2, 1] and c.n == 97 and keys == [1, 2, 3]";
	CHECK(rt.do_string(src).value().as_bool());
	CHECK(runtime_error_contains("class C\n method next()\n return null\n end\nend\nfor x in C() do\nend",
	                             "must be declared as a ref class"));
	CHECK(runtime_error_contains("class C\nend\nfor x in C() do\nend",
	                             "'C' is not iterable"));
}

// --- typed options ------------------------------------------------------------------

TEST_CASE("options: a typed option is checked, given or defaulted; null is allowed")
{
	Runtime rt;
	const char *ok = "class Seg\nend\nclass Cons is Seg\nend\n"
	                 "function f(x, unit as String = \"ms\", n as Number = 1, s as Seg = null)\n"
	                 " return \"{unit}{n}\"\nend\n"
	                 "f(1) == \"ms1\" and f(1, unit = \"s\", n = 2.5) == \"s2.5\" and f(1, unit = null) == \"null1\""
	                 " and f(1, s = Cons()) == \"ms1\"";
	CHECK(rt.do_string(ok).value().as_bool());
	CHECK(runtime_error_contains("function f(x, unit as String = \"ms\")\n return unit\nend\nf(1, unit = 3)",
	                             "option 'unit' expects String, not Integer"));
	CHECK(runtime_error_contains("function f(x, n as Integer = 1.5)\n return n\nend\nf(1)",
	                             "option 'n' expects Integer, not Float"));
	CHECK(runtime_error_contains("class A\nend\nclass B\nend\nfunction f(x, a as A = null)\n return 0\nend\nf(1, a = B())",
	                             "option 'a' expects A, not B"));
}

TEST_CASE("options: the type of an option is a type, whatever the names of the parameters and variables")
{
	// A parameter with the name of the type does not hide it.
	CHECK(runtime_error_contains("function f(String, u as String = \"ms\")\n return u\nend\nf(1, u = 2)",
	                             "option 'u' expects String, not Integer"));
	CHECK(runtime_error_contains("class Seg\nend\nfunction f(Seg, s as Seg = null)\n return s\nend\nf(1, s = 2)",
	                             "option 's' expects Seg, not Integer"));
	CHECK(runtime_error_contains("function f(String, u as String = String)\n return u\nend\nf(1)",
	                             "option 'u' expects String, not Integer"));
	// A nested function, where the type has the name of a captured variable.
	CHECK(runtime_error_contains("function o(String)\n var g = function(x, u as String = \"ms\") return u end\n"
	                             " return g(String, u = 2)\nend\no(1)",
	                             "option 'u' expects String, not Integer"));
	Runtime rt;
	const char *ok = "class Seg\nend\nclass Cons is Seg\nend\n"
	                 "function f(Seg, String, s as Seg = null, u as String = \"ms\", v as Object = 1)\n"
	                 " return [Seg, String, s is Cons, u, v]\nend\n"
	                 "f(1, 2) == [1, 2, false, \"ms\", 1]"
	                 " and f(1, 2, s = Cons(), u = \"s\", v = \"x\") == [1, 2, true, \"s\", \"x\"]";
	CHECK(rt.do_string(ok).value().as_bool());

	// Anything else than a type is an error, even if the function is not called or the default is null.
	auto rejects = [](const char *code, const char *type) {
		Runtime r;
		try
		{
			r.do_string(code);
		}
		catch (const std::exception &e)
		{
			return std::string(e.what()).find(std::string("unknown type '") + type + "'") != std::string::npos;
		}
		return false;
	};
	CHECK(rejects("var Bad = 1\nfunction f(x, u as Bad = 1)\n return u\nend", "Bad"));
	CHECK(rejects("var Bad = 1\nfunction f(x, u as Bad = null)\n return u\nend", "Bad"));
	CHECK(rejects("function f(x, u as u = 2)\n return u\nend", "u"));
	CHECK(rejects("local function f(x, u as Strng = null)\n return u\nend", "Strng"));
}
