// Phonometrica engine — VM (M4) acceptance tests: compile + execute scripts.
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).

#include "test_framework.hpp"

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/types/list.hpp>
#include <phon/engine/types/string.hpp>

#include <string>

using namespace phonometrica;

namespace {

Variant run(const char *src) { return do_string(src); }

int64_t run_int(const char *src)
{
	Variant v = run(src);
	return v.is_int() ? v.as_int() : static_cast<int64_t>(v.to_double());
}

double run_double(const char *src) { return run(src).to_double(); }

std::string run_str(const char *src)
{
	Variant v = run(src);
	String s = String::from_value(v.value());
	return std::string(s.data(), static_cast<size_t>(s.size()));
}

bool run_bool(const char *src) { return run(src).as_bool(); }

} // namespace

// --- arithmetic ---------------------------------------------------------------

TEST_CASE("vm: integer arithmetic")
{
	CHECK(run_int("1 + 2") == 3);
	CHECK(run_int("10 - 4 * 2") == 2);
	CHECK(run_int("2 ^ 10") == 1024 || run_double("2 ^ 10") == 1024.0);
	CHECK(run_int("17 div 5") == 3);
	CHECK(run_int("17 mod 5") == 2);
	CHECK(run_int("-(3 + 4)") == -7);
}

TEST_CASE("vm: float arithmetic and division")
{
	CHECK(run_double("1 / 2") == 0.5);
	CHECK(run_double("3.0 * 2") == 6.0);
	CHECK(run_double("1.5 + 2.5") == 4.0);
}

TEST_CASE("vm: scientific notation")
{
	CHECK(run_double("1e3") == 1000.0);
	CHECK(run_double("2.5e-1") == 0.25);
}

TEST_CASE("vm: comparison and logic")
{
	CHECK(run_bool("1 < 2") == true);
	CHECK(run_bool("2 <= 2") == true);
	CHECK(run_bool("3 > 5") == false);
	CHECK(run_bool("2 == 2.0") == true);
	CHECK(run_bool("1 != 2") == true);
	CHECK(run_bool("true and false") == false);
	CHECK(run_bool("true or false") == true);
	CHECK(run_bool("not false") == true);
	CHECK(run_int("false or 7") == 7); // and/or yield operands, not just bools
	CHECK(run_int("3 and 4") == 4);
}

// --- strings ------------------------------------------------------------------

TEST_CASE("vm: concatenation stringifies")
{
	CHECK(run_str("\"n=\" & 5") == "n=5");
	CHECK(run_str("\"a\" & \"b\" & \"c\"") == "abc");
	CHECK(run_str("\"x=\" & (1 + 2) & \"!\"") == "x=3!");
}

TEST_CASE("vm: string interpolation")
{
	CHECK(run_str("var name = \"world\"\n\"hello {name}\"") == "hello world");
	CHECK(run_str("var n = 3\n\"n squared is {n * n}\"") == "n squared is 9");
}

// --- variables and scope ------------------------------------------------------

TEST_CASE("vm: module variables")
{
	CHECK(run_int("var x = 5\nx + 1") == 6);
	CHECK(run_int("var a = 10\nvar b = 20\na + b") == 30);
	CHECK(run_int("var x = 1\nx = x + 41\nx") == 42);
}

TEST_CASE("vm: compound assignment")
{
	CHECK(run_int("var x = 10\nx += 5\nx") == 15);
	CHECK(run_int("var x = 10\nx -= 3\nx") == 7);
	CHECK(run_int("var x = 4\nx *= 4\nx") == 16);
	CHECK(run_str("var s = \"a\"\ns &= \"b\"\ns &= \"c\"\ns") == "abc");
}

// --- control flow -------------------------------------------------------------

TEST_CASE("vm: if / elsif / else")
{
	const char *src = "var x = 7\n"
	                  "var r = 0\n"
	                  "if x < 5 then r = 1 elsif x < 10 then r = 2 else r = 3 end\n"
	                  "r";
	CHECK(run_int(src) == 2);
}

TEST_CASE("vm: if-expression")
{
	CHECK(run_int("var r = if 1 < 2 then 10 else 20 end\nr") == 10);
	CHECK(run_int("var n = 0 - 5\nvar m = if n > 0 then n else 0 - n end\nm") == 5);
}

TEST_CASE("vm: while loop")
{
	CHECK(run_int("var i = 0\nvar s = 0\nwhile i < 5 do s += i\ni += 1 end\ns") == 10);
}

TEST_CASE("vm: repeat loop")
{
	CHECK(run_int("var i = 0\nrepeat i += 1 until i >= 3\ni") == 3);
}

TEST_CASE("vm: numeric for")
{
	CHECK(run_int("var t = 0\nfor i = 1 to 10 do t += i end\nt") == 55);
	CHECK(run_int("var t = 0\nfor i = 1 to 10 step 2 do t += i end\nt") == 25);
	CHECK(run_int("var t = 0\nfor i = 5 to 1 step -1 do t += i end\nt") == 15);
}

TEST_CASE("vm: break and continue")
{
	CHECK(run_int("var s = 0\nfor i = 1 to 100 do if i > 5 then break end\ns += i end\ns") == 15);
	CHECK(run_int("var s = 0\nfor i = 1 to 10 do if i mod 2 == 0 then continue end\ns += i end\ns") ==
	      25);
}

// --- functions ----------------------------------------------------------------

TEST_CASE("vm: functions and recursion")
{
	CHECK(run_int("function sq(x) return x * x end\nsq(6)") == 36);
	const char *fib = "function fib(n)\n"
	                  "  if n < 2 then return n end\n"
	                  "  return fib(n - 1) + fib(n - 2)\n"
	                  "end\n"
	                  "fib(10)";
	CHECK(run_int(fib) == 55);
}

TEST_CASE("vm: mutual recursion via hoisting")
{
	const char *src = "function is_even(n) if n == 0 then return true end\nreturn is_odd(n - 1) end\n"
	                  "function is_odd(n) if n == 0 then return false end\nreturn is_even(n - 1) end\n"
	                  "is_even(10)";
	CHECK(run_bool(src) == true);
}

TEST_CASE("vm: anonymous functions and lambdas")
{
	CHECK(run_int("var f = function(x) return x + 1 end\nf(41)") == 42);
	CHECK(run_int("var g = x -> x * 2\ng(21)") == 42);
}

// --- closures and upvalues ----------------------------------------------------

TEST_CASE("vm: closure counter")
{
	const char *src = "function make_counter()\n"
	                  "  var count = 0\n"
	                  "  function inc()\n"
	                  "    count += 1\n"
	                  "    return count\n"
	                  "  end\n"
	                  "  return inc\n"
	                  "end\n"
	                  "var c = make_counter()\n"
	                  "c()\n"
	                  "c()\n"
	                  "c()";
	CHECK(run_int(src) == 3);
}

TEST_CASE("vm: shared upvalue between closures")
{
	const char *src = "function make()\n"
	                  "  var n = 0\n"
	                  "  function get() return n end\n"
	                  "  function set(v) n = v end\n"
	                  "  return [get, set]\n"
	                  "end\n"
	                  "var pair = make()\n"
	                  "var get = pair[1]\n"
	                  "var set = pair[2]\n"
	                  "set(42)\n"
	                  "get()";
	CHECK(run_int(src) == 42);
}

// --- aggregates and indexing --------------------------------------------------

TEST_CASE("vm: list literal and indexing")
{
	CHECK(run_int("var a = [10, 20, 30]\na[2]") == 20);
	CHECK(run_int("var a = [10, 20, 30]\na[-1]") == 30);
	CHECK(run_int("var a = [1, 2, 3]\na[1] += 100\na[1]") == 101);
	CHECK(run_int("len([1, 2, 3, 4])") == 4);
}

TEST_CASE("vm: table literal and indexing")
{
	CHECK(run_int("var t = {\"a\": 1, \"b\": 2}\nt[\"b\"]") == 2);
	CHECK(run_int("var t = {}\nt[\"k\"] = 9\nt[\"k\"]") == 9);
}

TEST_CASE("vm: string indexing by grapheme")
{
	CHECK(run_str("var s = \"abc\"\ns[1]") == "a");
	CHECK(run_str("\"hello\"[5]") == "o");
	CHECK(run_int("len(\"hello\")") == 5);
}

// --- type tests ---------------------------------------------------------------

TEST_CASE("vm: is operator")
{
	CHECK(run_bool("5 is Integer") == true);
	CHECK(run_bool("5 is Float") == false);
	CHECK(run_bool("1.5 is Float") == true);
	CHECK(run_bool("\"x\" is String") == true);
	CHECK(run_bool("[1] is List") == true);
}

// --- errors -------------------------------------------------------------------

TEST_CASE("vm: runtime errors are raised")
{
	bool threw = false;
	try
	{
		run("1 div 0");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

// --- persistent sessions (REPL / editor surface) ------------------------------

TEST_CASE("vm: Runtime persists module bindings across do_string")
{
	Runtime rt;
	rt.do_string("var x = 5");
	rt.do_string("var y = 10");
	CHECK(rt.do_string("x + y").as_int() == 15);

	// Assignment persists and resolves to the existing binding.
	rt.do_string("x = 100");
	CHECK(rt.do_string("x").as_int() == 100);

	// A function defined in one chunk is callable in a later one.
	rt.do_string("function inc(n) return n + 1 end");
	CHECK(rt.do_string("inc(41)").as_int() == 42);
}

TEST_CASE("vm: closures stored in module slots survive across chunks")
{
	// The Proto backing `counter` was compiled in an earlier chunk; the Runtime
	// keeps it alive, so the closure keeps working call after call.
	Runtime rt;
	rt.do_string("function make() var c = 0\nfunction f() c += 1\nreturn c end\nreturn f end");
	rt.do_string("var counter = make()");
	rt.do_string("counter()");
	rt.do_string("counter()");
	CHECK(rt.do_string("counter()").as_int() == 3);
}

TEST_CASE("vm: separate Runtimes have independent namespaces")
{
	Runtime a;
	Runtime b;
	a.do_string("var shared = 1");
	b.do_string("var shared = 2");
	CHECK(a.do_string("shared").as_int() == 1);
	CHECK(b.do_string("shared").as_int() == 2);
}

// --- named functions are generic methods (design §6) --------------------------

TEST_CASE("vm: top-level functions overload by arity")
{
	CHECK(run_int("function f() return 0 end\nfunction f(x) return x end\nf() + f(7)") == 7);
}

TEST_CASE("vm: top-level functions dispatch on argument type")
{
	const char *src = "function kind(x as Integer) return 1 end\n"
	                  "function kind(x as String) return 2 end\n"
	                  "kind(3) + kind(\"a\") * 10";
	CHECK(run_int(src) == 21);
}

TEST_CASE("vm: a type overload extends a builtin generic, then retracts")
{
	{
		// `len` is a builtin generic; a more-specific Boolean method overloads it.
		Runtime rt;
		CHECK(rt.do_string("function len(x as Boolean) return 99 end\nlen(true)").as_int() == 99);
	}
	// The overload was journaled to that Runtime's Isolate and retracted on
	// teardown, so a fresh run sees the builtin `len` unchanged.
	CHECK(run_int("len([1, 2, 3])") == 3);
}

TEST_CASE("vm: `local function` stays a module-private binding")
{
	CHECK(run_int("local function twice(x) return x * 2 end\ntwice(21)") == 42);
}

TEST_CASE("vm: a run's generic methods do not leak into a later run")
{
	{
		Runtime rt;
		CHECK(rt.do_string("function only_here() return 1 end\nonly_here()").as_int() == 1);
	}
	// After the Runtime is gone its journal is retracted, emptying the generic, so
	// the name resolves as undeclared again — a compile error, not a stale call.
	bool threw = false;
	try
	{
		run("only_here()");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

// --- user-defined classes (design §5.6/§6) ------------------------------------

TEST_CASE("vm: construct an instance and read its fields")
{
	const char *src = "class P\n field x as Float = 0.0\n field y as Float = 0.0\n"
	                  " method init(x as Float, y as Float)\n this.x = x\n this.y = y\n end\n"
	                  "end\n var p = P(2.0, 5.0)\n p.x + p.y";
	CHECK(run_double(src) == 7.0);
}

TEST_CASE("vm: field defaults apply via the default constructor")
{
	CHECK(run_int("class B\n field n as Integer = 42\nend\nB().n") == 42);
	// No initializer defaults to null.
	CHECK(run("class B\n field label\nend\nB().label").is_null());
}

TEST_CASE("vm: a value class detaches on mutation (copy-on-write)")
{
	// q aliases p; mutating p must not change q.
	const char *src = "class P\n field x as Integer = 0\nend\n"
	                  "var p = P()\n var q = p\n p.x = 9\n q.x";
	CHECK(run_int(src) == 0);
}

TEST_CASE("vm: a ref class has identity semantics (no detach)")
{
	const char *src = "ref class C\n field n as Integer = 0\nend\n"
	                  "var a = C()\n var b = a\n a.n = 5\n b.n";
	CHECK(run_int(src) == 5);
}

TEST_CASE("vm: methods and free functions dispatch on user classes")
{
	const char *src = "class Dog\nend\nclass Cat\nend\n"
	                  "function speak(d as Dog) return 1 end\n"
	                  "function speak(c as Cat) return 2 end\n"
	                  "speak(Dog()) + speak(Cat()) * 10";
	CHECK(run_int(src) == 21);
}

TEST_CASE("vm: `is` and `cast` work on user classes")
{
	CHECK(run_bool("class P\nend\nP() is P"));
	CHECK(run_bool("class P\nend\nclass Q\nend\nnot (Q() is P)"));
	CHECK(run_bool("class P\nend\nvar p = P()\n(cast p as P) is P"));
}

TEST_CASE("vm: a subclass inherits base fields and is-a its base")
{
	const char *src = "class A\n field a as Integer = 0\nend\n"
	                  "class B is A\n field b as Integer = 0\nend\n"
	                  "var x = B()\n x.a = 3\n x.b = 4\n x.a + x.b";
	CHECK(run_int(src) == 7);
	CHECK(run_bool("class A\nend\nclass B is A\nend\nB() is A"));
}

TEST_CASE("vm: inherited field defaults chain at construction")
{
	const char *src = "class Base\n field a as Integer = 5\nend\n"
	                  "class Derived is Base\n field b as Integer = 9\nend\n"
	                  "var d = Derived()\n d.a + d.b";
	CHECK(run_int(src) == 14);
}

TEST_CASE("vm: constructor inheritance applies the full field layout")
{
	// Sub has no init, so Base's init runs; Sub's own default must still apply.
	const char *src = "class Base\n field a as Integer = 0\n"
	                  " method init(x as Integer)\n this.a = x\n end\nend\n"
	                  "class Sub is Base\n field b as Integer = 20\nend\n"
	                  "var s = Sub(7)\n s.a + s.b";
	CHECK(run_int(src) == 27);
}

TEST_CASE("vm: user to_string is dispatched by & and interpolation")
{
	const char *src = "class F\n field n as Integer = 0\n"
	                  " method init(n as Integer)\n this.n = n\n end\n"
	                  " method to_string() as String\n return \"F\" & this.n\n end\nend\n"
	                  "var f = F(3)\n \"<\" & f & \">\"";
	CHECK(run_str(src) == "<F3>");
	CHECK(run_str("class F\n method to_string() as String\n return \"hi\"\n end\nend\n"
	              "\"{F()}!\"") == "hi!");
}

// --- field accessors (design "Field accessors") -------------------------------

TEST_CASE("vm: a getter computes on read")
{
	const char *src = "class C\n field r as Integer = 3\n"
	                  " field sq as Integer\n get\n return this.r * this.r\n end\n end\nend\n"
	                  "C().sq";
	CHECK(run_int(src) == 9);
}

TEST_CASE("vm: a setter runs on write and can update another field")
{
	const char *src = "class C\n field r as Integer = 0\n"
	                  " field twice as Integer\n"
	                  "  get\n return this.r * 2\n end\n"
	                  "  set(v as Integer)\n this.r = v div 2\n end\n"
	                  " end\nend\n"
	                  "var c = C()\n c.twice = 10\n c.r";
	CHECK(run_int(src) == 5);
}

TEST_CASE("vm: a validated setter reaches the raw slot without recursing")
{
	const char *src = "class C\n field n as Integer = 0\n"
	                  "  set(v as Integer)\n this.n = v\n end\n end\nend\n"
	                  "var c = C()\n c.n = 42\n c.n";
	CHECK(run_int(src) == 42);
}

TEST_CASE("vm: writing a getter-only field is a runtime error")
{
	bool threw = false;
	try
	{
		run("class C\n field r as Integer = 1\n"
		    " field ro as Integer\n get\n return this.r\n end\n end\nend\n"
		    "var c = C()\n c.ro = 5");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: a subclass inherits its base's accessors")
{
	const char *src = "class Base\n field r as Integer = 4\n"
	                  " field dbl as Integer\n get\n return this.r * 2\n end\n end\nend\n"
	                  "class Sub is Base\nend\n"
	                  "Sub().dbl";
	CHECK(run_int(src) == 8);
}

// --- private (local) fields ---------------------------------------------------

TEST_CASE("vm: a private field is reachable through this")
{
	const char *src = "class A\n local field n as Integer = 0\n"
	                  " method init(x as Integer)\n this.n = x\n end\n"
	                  " method get() as Integer\n return this.n\n end\nend\n"
	                  "get(A(9))";
	CHECK(run_int(src) == 9);
}

TEST_CASE("vm: external access to a private field is an error")
{
	auto denied = [](const char *src) {
		bool threw = false;
		try
		{
			run(src);
		}
		catch (const RuntimeError &)
		{
			threw = true;
		}
		return threw;
	};
	CHECK(denied("class A\n local field s as Integer = 1\nend\n A().s"));
	CHECK(denied("class A\n local field s as Integer = 1\nend\n var a = A()\n a.s = 2"));
}

TEST_CASE("vm: a subclass reaches a base private field through this (protected)")
{
	const char *src = "class Base\n local field n as Integer = 5\nend\n"
	                  "class Sub is Base\n method get() as Integer\n return this.n\n end\nend\n"
	                  "get(Sub())";
	CHECK(run_int(src) == 5);
}

TEST_CASE("vm: a private field with accessors is a syntax error")
{
	bool threw = false;
	try
	{
		run("class A\n local field x as Integer\n get\n return 1\n end\n end\nend");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: user classes do not leak across runs")
{
	{
		Runtime rt;
		CHECK(rt.do_string("class Widget\n field v as Integer = 1\nend\nWidget().v").as_int() == 1);
	}
	// The class was module-scoped; a fresh run does not see it.
	bool threw = false;
	try
	{
		run("Widget()");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

// --- errors: throw / try / catch / finally (design §12) -----------------------

TEST_CASE("vm: throw is caught by a matching catch clause")
{
	const char *src = "class IOError is Error\nend\n"
	                  "var r = \"\"\n"
	                  "try\n throw IOError(\"disk\")\n"
	                  "catch e as IOError\n r = e.message\n"
	                  "catch e as Error\n r = \"other\"\n end\n r";
	CHECK(run_str(src) == "disk");
}

TEST_CASE("vm: the first matching catch wins; base Error matches subclasses")
{
	const char *src = "class AErr is Error\nend\n"
	                  "var r = 0\n"
	                  "try\n throw AErr(\"x\")\n"
	                  "catch e as Error\n r = 1\n"
	                  "catch e as AErr\n r = 2\n end\n r";
	CHECK(run_int(src) == 1);
}

TEST_CASE("vm: a builtin error is catchable as Error")
{
	CHECK(run_int("var r = 0\n try\n var x = 1 div 0\n catch e as Error\n r = 1\n end\n r") == 1);
}

TEST_CASE("vm: finally runs on the normal, caught, and propagating paths")
{
	// normal + caught
	CHECK(run_str("var s = \"\"\n try\n s = s & \"a\"\n finally\n s = s & \"f\"\n end\n"
	              "try\n throw Error(\"x\")\n catch e as Error\n s = s & \"c\"\n"
	              "finally\n s = s & \"F\"\n end\n s") == "afcF");
}

TEST_CASE("vm: an unmatched inner catch runs finally then propagates")
{
	const char *src = "class A1 is Error\nend\nclass B1 is Error\nend\n"
	                  "var t = \"\"\n"
	                  "try\n"
	                  "  try\n throw B1(\"b\")\n catch e as A1\n t = t & \"A\"\n"
	                  "  finally\n t = t & \"f\"\n end\n"
	                  "catch e as Error\n t = t & \"o\"\n end\n t";
	CHECK(run_str(src) == "fo");
}

TEST_CASE("vm: an error thrown across a call frame is caught in the caller")
{
	const char *src = "function boom()\n throw Error(\"deep\")\nend\n"
	                  "var m = \"\"\n"
	                  "try\n boom()\n catch e as Error\n m = e.message\n end\n m";
	CHECK(run_str(src) == "deep");
}

TEST_CASE("vm: throw re-raises a caught error to an outer handler")
{
	const char *src = "var g = \"\"\n"
	                  "try\n"
	                  "  try\n throw Error(\"boom\")\n catch e as Error\n throw e\n end\n"
	                  "catch e as Error\n g = e.message\n end\n g";
	CHECK(run_str(src) == "boom");
}

TEST_CASE("vm: an uncaught throw reaches the embedding boundary")
{
	bool threw = false;
	try
	{
		run("throw Error(\"nope\")");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: finally runs when a try body returns")
{
	const char *src = "var log = \"\"\n"
	                  "function f() as Integer\n"
	                  "  try\n log = log & \"t\"\n return 7\n finally\n log = log & \"F\"\n end\n"
	                  "end\n"
	                  "var r = f()\n log & r";
	CHECK(run_str(src) == "tF7");
}

TEST_CASE("vm: nested-try return runs both finallys, innermost first")
{
	const char *src = "var log = \"\"\n"
	                  "function f() as Integer\n"
	                  "  try\n try\n return 1\n finally\n log = log & \"i\"\n end\n"
	                  "  finally\n log = log & \"o\"\n end\n"
	                  "end\n f()\n log";
	CHECK(run_str(src) == "io");
}

TEST_CASE("vm: break inside a try runs its finally and leaves no stale handler")
{
	const char *src = "var log = \"\"\n"
	                  "for i = 1 to 3 do\n"
	                  "  try\n if i == 2 then break end\n log = log & \"b\"\n"
	                  "  finally\n log = log & \"f\"\n end\n end\n"
	                  "log";
	CHECK(run_str(src) == "bff");
}

TEST_CASE("vm: throwing a non-Error is a type error")
{
	bool threw = false;
	try
	{
		run("throw 42");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: an error carries a backtrace captured at first raise")
{
	const char *src = "function inner()\n throw Error(\"x\")\nend\n"
	                  "function outer()\n inner()\nend\n"
	                  "var t = \"\"\n"
	                  "try\n outer()\n catch e as Error\n t = e.trace\n end\n t";
	CHECK(run_str(src) == "  at inner (line 2)\n  at outer (line 5)\n  at <module> (line 9)\n");
}

TEST_CASE("vm: re-throwing preserves the original backtrace")
{
	const char *src = "function inner()\n throw Error(\"x\")\nend\n"
	                  "var t = \"\"\n"
	                  "try\n"
	                  "  try\n inner()\n catch e as Error\n throw e\n end\n"
	                  "catch e as Error\n t = e.trace\n end\n t";
	// Origin is `inner` at line 2 and the outer call at line 7 — not the re-throw site.
	CHECK(run_str(src) == "  at inner (line 2)\n  at <module> (line 7)\n");
}

// --- iteration protocol: for … in (design §12) --------------------------------

TEST_CASE("vm: for x in list sums its elements")
{
	CHECK(run_int("var s = 0\n for x in [10, 20, 30] do s += x end\n s") == 60);
}

TEST_CASE("vm: for i, v in list binds index and value")
{
	CHECK(run_str("var r = \"\"\n for i, v in [7, 8, 9] do r = r & i & \":\" & v & \" \" end\n r") ==
	      "1:7 2:8 3:9 ");
}

TEST_CASE("vm: for k, v in table iterates pairs")
{
	// Order is unspecified, so check the aggregate.
	CHECK(run_int("var s = 0\n for k, v in {\"a\": 1, \"b\": 2, \"c\": 3} do s += v end\n s") == 6);
}

TEST_CASE("vm: for x in set iterates the members")
{
	CHECK(run_int("var s = 0\n for x in {2, 4, 6, 8} do s += x end\n s") == 20);
}

TEST_CASE("vm: break and continue work inside for … in")
{
	const char *src = "var s = 0\n"
	                  "for x in [1, 2, 3, 4, 5, 6] do\n"
	                  "  if x == 2 then continue end\n if x == 5 then break end\n s += x\n end\n s";
	CHECK(run_int(src) == 1 + 3 + 4);
}

TEST_CASE("vm: for ref v in list mutates elements in place")
{
	// The value variable aliases each element (design §12): writes propagate back.
	CHECK(run_int("var xs = [1, 2, 3, 4]\n for ref v in xs do v *= 2 end\n"
	              " var s = 0\n for x in xs do s += x end\n s") == 20);
}

TEST_CASE("vm: for i, ref v in list binds index by value, value by reference")
{
	CHECK(run_int("var xs = [10, 20, 30]\n for i, ref v in xs do v += i end\n"
	              " xs[1] * 100 + xs[2] * 10 + xs[3]") == (11 * 100 + 22 * 10 + 33));
}

TEST_CASE("vm: for ref detaches an alias (value semantics)")
{
	// Mutating xs by reference must not disturb an earlier copy.
	const char *src = "var xs = [5, 6, 7]\n var ys = xs\n"
	                  " for ref v in xs do v = 0 end\n"
	                  " xs[1] + xs[2] + xs[3] + ys[1] + ys[2] + ys[3]";
	CHECK(run_int(src) == 0 + 0 + 0 + 5 + 6 + 7);
}

TEST_CASE("vm: break and continue work inside for ref … in")
{
	const char *src = "var xs = [1, 2, 3, 4, 5]\n"
	                  " for ref v in xs do\n"
	                  "  if v == 2 then continue end\n if v == 5 then break end\n v = v * 10\n end\n"
	                  " xs[1] * 10000 + xs[2] * 1000 + xs[3] * 100 + xs[4] * 10 + xs[5]";
	// v=1 ->10; v=2 continue (unchanged); v=3 ->30; v=4 ->40; v=5 break (unchanged).
	CHECK(run_int(src) == 10 * 10000 + 2 * 1000 + 30 * 100 + 40 * 10 + 5);
}

TEST_CASE("vm: for k, ref v in table mutates values in place")
{
	// The value aliases each table entry (design §12); the key stays by value.
	const char *src = "var t = {\"a\": 1, \"b\": 2, \"c\": 3}\n"
	                  " for k, ref v in t do v *= 10 end\n"
	                  " t[\"a\"] + t[\"b\"] + t[\"c\"]";
	CHECK(run_int(src) == 60);
}

TEST_CASE("vm: by-reference iteration requires a List or Table")
{
	bool threw = false;
	try
	{
		run("for ref v in 42 do end");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: iterating a non-collection is a type error")
{
	bool threw = false;
	try
	{
		run("for x in 42 do end");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

// --- ref parameters (design §7) -----------------------------------------------

TEST_CASE("vm: a ref parameter mutates the caller's local")
{
	const char *src = "function inc(ref x) x = x + 1 end\n"
	                  "function run() as Integer\n var n = 5\n inc(n)\n inc(n)\n return n\nend\n"
	                  "run()";
	CHECK(run_int(src) == 7);
}

TEST_CASE("vm: compound assignment through a ref parameter")
{
	const char *src = "function scale(ref x, k) x *= k end\n"
	                  "function run() as Integer\n var v = 10\n scale(v, 3)\n return v\nend\n"
	                  "run()";
	CHECK(run_int(src) == 30);
}

TEST_CASE("vm: mutating a list element through a ref detaches an alias (CoW)")
{
	const char *src = "function put(ref a, i, val) a[i] = val end\n"
	                  "function run() as Integer\n"
	                  "  var xs = [1, 2, 3]\n var ys = xs\n put(xs, 1, 99)\n"
	                  "  return xs[1] * 100 + ys[1]\nend\n"
	                  "run()";
	// xs[1] became 99; ys stayed 1 (detached).
	CHECK(run_int(src) == 99 * 100 + 1);
}

TEST_CASE("vm: a ref is forwarded through a call chain")
{
	const char *src = "function bump(ref x) x = x + 100 end\n"
	                  "function via(ref y) bump(y) end\n"
	                  "function run() as Integer\n var z = 1\n via(z)\n return z\nend\n"
	                  "run()";
	CHECK(run_int(src) == 101);
}

TEST_CASE("vm: a list element passed by reference")
{
	// Promoting xs[2] boxes the element; the mutation is visible via the list, and
	// promoting it detaches any alias (value semantics, design/references.md §7).
	const char *src = "function inc(ref x) x = x + 1 end\n"
	                  "function run() as Integer\n"
	                  "  var xs = [10, 20, 30]\n var ys = xs\n inc(xs[2])\n inc(xs[2])\n"
	                  "  return xs[2] * 100 + ys[2]\nend\n"
	                  "run()";
	CHECK(run_int(src) == 22 * 100 + 20);
}

TEST_CASE("vm: a borrowed element auto-collapses back to a plain value")
{
	// After a `ref` borrow, reading the element drops the now-unreferenced box so the
	// element is a plain value again (design/references.md §2). Observed white-box:
	// the returned list's element must not be a reference.
	Variant r = run("function inc(ref x) x = x + 1 end\n"
	                "function run() as List\n var xs = [10, 20, 30]\n inc(xs[2])\n"
	                "  var v = xs[2]\n return xs\nend\n"
	                "run()");
	List xs = List::from_value(r.value());
	CHECK(xs.get(2).value().as_int() == 21);
	CHECK(!xs.cell()->data[1].is_reference()); // collapsed: element 2 is plain again
}

TEST_CASE("vm: an object field passed by reference")
{
	const char *src = "class Box\n field n as Integer = 0\nend\n"
	                  "function inc(ref x) x = x + 1 end\n"
	                  "function run() as Integer\n var b = Box()\n inc(b.n)\n inc(b.n)\n"
	                  "  return b.n\nend\n"
	                  "run()";
	CHECK(run_int(src) == 2);
}

TEST_CASE("vm: a module (global) variable passed by reference")
{
	// A top-level `var` is a module binding; passing it by reference boxes the slot,
	// and the mutation is visible through later reads.
	const char *src = "var n = 5\n"
	                  "function inc(ref x) x = x + 1 end\n"
	                  "inc(n)\n inc(n)\n"
	                  "n";
	CHECK(run_int(src) == 7);
}

TEST_CASE("vm: an upvalue passed by reference")
{
	// An inner function captures `n` and passes it by reference to a mutator; the
	// upvalue is itself the box, so the write reaches the captured variable.
	const char *src = "function outer() as Integer\n"
	                  "  var n = 10\n"
	                  "  function inner() inc(n) end\n"
	                  "  inner()\n inner()\n"
	                  "  return n\n"
	                  "end\n"
	                  "function inc(ref x) x = x + 1 end\n"
	                  "outer()";
	CHECK(run_int(src) == 12);
}

TEST_CASE("vm: a table value passed by reference")
{
	// Promoting t[k] boxes the value; the mutation is visible via the table, and
	// promoting it detaches any alias (value semantics, keys are never references).
	const char *src = "function inc(ref x) x = x + 1 end\n"
	                  "function run() as Integer\n"
	                  "  var t = {\"a\": 10, \"b\": 20}\n var u = t\n inc(t[\"a\"])\n inc(t[\"a\"])\n"
	                  "  return t[\"a\"] * 100 + u[\"a\"]\nend\n"
	                  "run()";
	CHECK(run_int(src) == 12 * 100 + 10);
}

TEST_CASE("vm: referencing a missing table key is an error")
{
	bool threw = false;
	try
	{
		run("function inc(ref x) x = x + 1 end\n"
		    "var t = {\"a\": 1}\n inc(t[\"missing\"])");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: a ref parameter works through an indirect call")
{
	// The callee is a closure held in a variable, so its ref-mask is only known at
	// runtime (design/references.md §6.2): the maybe-promote load still boxes the
	// caller's local so the mutation writes back.
	const char *lvalue = "var f = function(ref x) x = x + 1 end\n"
	                     "function run() as Integer\n var n = 5\n f(n)\n f(n)\n return n\nend\n"
	                     "run()";
	CHECK(run_int(lvalue) == 7);

	// A non-lvalue at a `ref` position of an indirectly-called function is boxed
	// without a write-back target: it runs (no crash), the mutation is just discarded.
	const char *rvalue = "var g = function(ref x) x = x + 1\nreturn x end\n"
	                     "function run() as Integer\n return g(41)\nend\n"
	                     "run()";
	CHECK(run_int(rvalue) == 42);
}

TEST_CASE("vm: ref-ness is uniform per generic")
{
	// Ref-ness is uniform per generic (design/references.md §4): it is not a dispatch
	// dimension, and all overloads of a name must agree on their `ref` positions.
	const char *src = "function bump(ref x as Integer) x = x + 100 end\n"
	                  "function bump(ref x as String) x = x & \"!\" end\n"
	                  "function run() as Integer\n var n = 1\n bump(n)\n return n\nend\n"
	                  "run()";
	CHECK(run_int(src) == 101);

	// Two overloads that disagree on ref-ness are rejected at definition (load time).
	bool threw = false;
	try
	{
		run("function tag(ref x) return 1 end\nfunction tag(x) return 2 end");
	}
	catch (const RuntimeError &)
	{
		threw = true;
	}
	CHECK(threw);
}

TEST_CASE("vm: compile errors for undeclared names")
{
	bool threw = false;
	try
	{
		run("y = 5");
	}
	catch (const SyntaxError &)
	{
		threw = true;
	}
	CHECK(threw);
}

// --- scope of a condition declaration (DEVIATIONS 32) ------------------------

namespace {

// Compiling `code` must fail with a SyntaxError whose message mentions `needle`.
bool cond_scope_error(const char *code, const char *needle)
{
	try
	{
		do_string(code);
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

TEST_CASE("vm: a condition binding is confined to the branch it guards")
{
	// Visible in the body...
	CHECK(run_int("var t = 0\nif var m = 5 then\nt = m\nend\nt") == 5);
	CHECK(run_int("var t = 0\nif var m = null then\nt = 1\nelse\nt = 2\nend\nt") == 2);

	// ...and nowhere else. At module top level this also pins that the binding is a
	// plain local: an ordinary `var` there would take a module slot and stay visible.
	CHECK(cond_scope_error("if var m = 1 then\nend\nprint(m)", "'m'"));
	CHECK(cond_scope_error("while var m = null do\nend\nprint(m)", "'m'"));
	// Not in `else`, where the name is known null and every use is a null deref.
	CHECK(cond_scope_error("if var m = null then\nelse\nprint(m)\nend", "'m'"));
	// Not in a later `elsif` condition, which would be reading an earlier arm's name.
	CHECK(cond_scope_error("if var m = null then\nelsif m == null then\nend", "'m'"));
}

TEST_CASE("vm: a declaring `while` re-runs its initializer each iteration")
{
	const char *src = "function advance(i as Integer)\n"
	                  "    if i < 3 then\n"
	                  "        return i + 1\n"
	                  "    end\n"
	                  "    return null\n"
	                  "end\n"
	                  "var i = 0\n"
	                  "var total = 0\n"
	                  "while var v = advance(i) do\n"
	                  "    i += 1\n"
	                  "    total += v\n"
	                  "end\n"
	                  "total";
	CHECK(run_int(src) == 6); // 1 + 2 + 3
}

// --- stores through a binding are made in place -------------------------------------

// A store into a container that is not a plain local is compiled as read / store /
// write back, and executed in place when the path owns the container alone
// (Opcode::INPLACE). A copy is invisible to a script, so the container's address is
// exposed here: it must not change across a store unless something else really shares
// the container. Without this a loop filling a container element by element is
// quadratic, which is how it went unnoticed once.
TEST_CASE("vm: a store through a binding does not copy the container")
{
	Runtime rt;
	rt.add_function("cell_id", [](Variant v) {
		return static_cast<int64_t>(reinterpret_cast<uintptr_t>(v.as_cell()) >> 3);
	});
	const char *src = R"phon(
ref class Bag
    field items as Table = {}
    field n = 0
    method put(k, v)
        this.items[k] = v
    end
end
class Pt
    field a = 0
    field items as List = [0, 0]
end

# module binding: Table, List, Array
var t = {"a": 1}
var xs = [1, 2, 3]
var arr = @[1, 2, 3, 4]
var mat = @[1, 2; 3, 4]
var t_id = cell_id(t)
var xs_id = cell_id(xs)
var arr_id = cell_id(arr)
var mat_id = cell_id(mat)
for i = 1 to 200 do
    t[i] = i
    t["a"] += 1
    t.a = t.a + 1
    xs[1 + i mod 3] = i
    xs[1:2] = [i, i]
    arr[1 + i mod 4] = i
    arr[2:3] = 0
    mat[1, 2] = i
end
assert(cell_id(t) == t_id, "module table")
assert(cell_id(xs) == xs_id, "module list")
assert(cell_id(arr) == arr_id, "module array")
assert(cell_id(mat) == mat_id, "module matrix")
assert(len(t) == 201 and t.a == 401, "the stores landed")

# captured variable
function captured()
    var u = {}
    var id = cell_id(u)
    var put = function(k)
        u[k] = k
    end
    for i = 1 to 50 do
        put(i)
    end
    return cell_id(u) == id and len(u) == 50
end
assert(captured(), "captured table")

# ref parameter
function fill(ref r)
    for i = 1 to 50 do
        r[i] = i
    end
end
var by_ref = {}
var by_ref_id = cell_id(by_ref)
fill(by_ref)
assert(cell_id(by_ref) == by_ref_id and len(by_ref) == 50, "table behind a ref parameter")

# fields: of a local object, through `this`, of a module-held object
function fields()
    var b = Bag()
    var id = cell_id(b.items)
    for i = 1 to 50 do
        b.items[i] = i
        put(b, -i, i)
    end
    return cell_id(b.items) == id and len(b.items) == 100
end
assert(fields(), "field of a local object")
var bag = Bag()
var bag_items_id = cell_id(bag.items)
for i = 1 to 50 do
    bag.items[i] = i
end
assert(cell_id(bag.items) == bag_items_id, "field of a module-held object")

# nested containers: neither level is copied
var o = {"mid": {"deep": [0, 0]}}
var o_id = cell_id(o)
var mid_id = cell_id(o["mid"])
var deep_id = cell_id(o["mid"]["deep"])
for i = 1 to 50 do
    o["mid"][i] = i
    o["mid"]["deep"][2] = i
    o.mid.deep[1] += 1
end
assert(cell_id(o) == o_id, "outer table")
assert(cell_id(o["mid"]) == mid_id, "inner table")
assert(cell_id(o["mid"]["deep"]) == deep_id, "innermost list")
function nested_local()
    var h = {"mid": {}}
    var id = cell_id(h)
    var inner = cell_id(h["mid"])
    for i = 1 to 50 do
        h["mid"][i] = i
    end
    return cell_id(h) == id and cell_id(h["mid"]) == inner
end
assert(nested_local(), "nested tables in a local")

# objects held in a list: the list is not copied to write a field of an element
var bags = [Bag(), Bag()]
var bags_id = cell_id(bags)
var pts = [Pt(), Pt()]
var pts_id = cell_id(pts)
var pt_id = cell_id(pts[1])
for i = 1 to 50 do
    bags[1].n = i
    bags[2].items[i] = i
    pts[1].a = i
    pts[1].items[2] = i
end
assert(cell_id(bags) == bags_id, "list of ref objects")
assert(cell_id(pts) == pts_id and cell_id(pts[1]) == pt_id, "list of value objects")

# a leftover temporary is not an owner: here, in an earlier statement, in a caller
var busy = {"a": 1}
var busy_id = cell_id(busy)
function poke(k, v)
    busy[k] = v
end
for i = 1 to 50 do
    var s = 0 + (1 * (2 + (3 * busy["a"])))
    busy["b"] = 0 + (1 * (2 + (3 * busy["a"])))
    s = 0 + (1 * (2 + (3 * (4 + busy["a"]))))
    poke("c", i)
    busy["a"] = busy["a"] + busy["b"] - busy["b"]
end
assert(cell_id(busy) == busy_id, "container read into temporaries around its stores")

# a value that itself stores into the container: read after the value, so the caller
# holds no copy of it meanwhile and neither store has to detach
var memo = {}
var memo_id = cell_id(memo)
function fill_memo(k)
    if k == 0 then
        return 0
    end
    memo[k] = fill_memo(k - 1) + 1
    memo["last"] = k
    memo[k] += fill_memo(0)
    return memo[k]
end
assert(fill_memo(50) == 50 and len(memo) == 51, "recursive fill")
assert(cell_id(memo) == memo_id, "table filled by a recursive function")

# a real second owner does force the copy, once
var owned = {"a": 1}
var owned_id = cell_id(owned)
var other = owned
owned["a"] = 2
var copy_id = cell_id(owned)
assert(copy_id != owned_id and cell_id(other) == owned_id, "an alias keeps the original")
assert(other["a"] == 1 and owned["a"] == 2, "and its contents")
owned["a"] = 3
assert(cell_id(owned) == copy_id, "the copy is then owned alone")
true
)phon";
	Variant ok = rt.do_string(src);
	CHECK(ok.is_bool() && ok.as_bool());
}

// --- `const` bindings are never rebound -----------------------------------------
//
// Const-ness used to be checked for function locals only: a top-level `const` (a
// module binding) or one captured by a closure (an upvalue) could be reassigned.

TEST_CASE("vm: a const cannot be reassigned, wherever it lives")
{
	// Function local.
	CHECK(cond_scope_error("function f()\nconst C = 1\nC = 2\nend", "cannot assign to const 'C'"));
	CHECK(cond_scope_error("function f()\nconst C = 1\nC += 2\nend", "cannot assign to const 'C'"));
	// Module binding, from the top level, a nested block and a function.
	CHECK(cond_scope_error("const C = 5500\nC = 1", "cannot assign to const 'C'"));
	CHECK(cond_scope_error("const C = 5500\nC += 1", "cannot assign to const 'C'"));
	CHECK(cond_scope_error("if true then\nconst C = 1\nC = 2\nend", "cannot assign to const 'C'"));
	CHECK(cond_scope_error("function f()\nC = 2\nend\nconst C = 1", "cannot assign to const 'C'"));
	// Captured by a closure, one and two levels deep.
	CHECK(cond_scope_error("function f()\nconst C = 1\nvar k = function() C = 2 end\nend",
	                       "cannot assign to const 'C'"));
	CHECK(cond_scope_error("function f()\nconst C = 1\nvar k = function()\n"
	                       "var j = function() C *= 2 end\nend\nend",
	                       "cannot assign to const 'C'"));
	// Isolate global.
	CHECK(cond_scope_error("global const G = 1\nG = 2", "cannot assign to const 'G'"));
	// Through a `ref` parameter.
	CHECK(cond_scope_error("function inc(ref x)\nx += 1\nend\nconst C = 1\ninc(C)",
	                       "cannot pass const 'C' by reference"));
	// Reading is unaffected, and a `var` of the same shape still assigns.
	CHECK(run_int("const C = 2\nvar v = 5500\nv += C\nv") == 5502);
	CHECK(run_int("function f()\nconst C = 1\nvar k = function() return C + 1 end\nreturn k()\nend\nf()") == 2);
}

TEST_CASE("vm: a later chunk sees a module const, and may redeclare it as a var")
{
	Runtime rt;
	rt.do_string("const A = 1");
	bool threw = false;
	try
	{
		rt.do_string("A = 2");
	}
	catch (const SyntaxError &e)
	{
		threw = std::string(e.what()).find("cannot assign to const 'A'") != std::string::npos;
	}
	CHECK(threw);
	CHECK(rt.do_string("var A = 5\nA = 6\nA").as_int() == 6);
}

TEST_CASE("vm: a class cannot be based on a builtin class other than Object and Error")
{
	// Such a subclass used to be accepted: its instances were `Integer`s with no number in them.
	CHECK(cond_scope_error("class X is Integer\nend", "cannot be based on the builtin class 'Integer'"));
	CHECK(cond_scope_error("class X is Number\nend", "cannot be based on the builtin class 'Number'"));
	CHECK(cond_scope_error("class X is List\nend", "cannot be based on the builtin class 'List'"));
	CHECK(cond_scope_error("class X is Regex\nend", "cannot be based on the builtin class 'Regex'"));
	// Object, Error and user classes remain valid bases.
	CHECK(run_int("class A is Object\nend\nclass B is A\nend\nclass E is Error\nend\nclass F is E\nend\n"
	              "var n = 0\nif B() is A then\nn = 1\nend\nn") == 1);
}

TEST_CASE("vm: Set() and the Set functions")
{
	Runtime rt;
	const char *src = "var s = Set()\ninsert(s, \"a\")\ninsert(s, \"a\")\ninsert(s, \"b\")\n"
	                  "var ok = len(s) == 2 and contains(s, \"a\") and not is_empty(s)\n"
	                  "remove(s, \"a\")\nok = ok and not contains(s, \"a\") and len(s) == 1\n"
	                  "clear(s)\nok = ok and is_empty(s) and len(Set([1, 2, 1])) == 2\nok";
	CHECK(rt.do_string(src).value().as_bool());
}
