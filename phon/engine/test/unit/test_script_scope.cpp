// Phonometrica engine — unit tests: the variables of a script that is run several times (Runtime::run_scoped).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include "test_framework.hpp"

#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/vm/interpreter.hpp>

#include <string>

using namespace phonometrica;

namespace {

int g_probes = 0;

struct ScopeProbe
{
	inline static Class *phon_class = nullptr;
	ScopeProbe() { ++g_probes; }
	~ScopeProbe() { --g_probes; }
};

void add_probe(Runtime &rt)
{
	if (!ScopeProbe::phon_class)
	{
		rt.add_class<ScopeProbe>("ScopeProbe", rt.get_class("Object"));
		rt.add_function("make_probe", []() { return Handle<ScopeProbe>::make(); });
	}
}

// The message of the error, or an empty text.
template<class F>
std::string error_of(F &&f)
{
	try { f(); }
	catch (const std::exception &e) { return e.what(); }
	return "";
}

std::string names(const std::vector<std::pair<String, Variant>> &variables)
{
	std::string s;
	for (auto &v : variables)
		s += std::string(v.first.data(), size_t(v.first.size())) + " ";
	return s;
}

} // namespace

TEST_CASE("script scope: a run starts afresh and does not reach the console")
{
	Runtime rt;
	ScriptScope scope;
	CHECK(rt.run_scoped(scope, "var a = 1\nvar b = a + 1\nb", "").value().as_int() == 2);
	CHECK(names(rt.scope_variables(scope)) == "a b ");
	CHECK(!error_of([&] { rt.do_string("b"); }).empty());
	// A variable whose declaration was removed no longer exists, and those of the console are not seen.
	rt.do_string("var from_console = 3");
	CHECK(error_of([&] { rt.run_scoped(scope, "print(a)", ""); }).find("a") != std::string::npos);
	CHECK(!error_of([&] { rt.run_scoped(scope, "print(from_console)", ""); }).empty());
	// These runs did not start: the variables are still there.
	CHECK(names(rt.scope_variables(scope)) == "a b ");
	CHECK(names(rt.session_variables()) == "from_console ");
	// A variable that is read before it gets its value does not have that of the previous run.
	CHECK(rt.run_scoped(scope, "function early()\n\treturn b\nend\nvar r = early()\nvar b = 5\nr", "").is_null());
}

TEST_CASE("script scope: a part of a script continues the last run")
{
	Runtime rt;
	ScriptScope scope;
	rt.run_part(scope, "var a = 1\nconst k = 2", "");
	CHECK(rt.run_part(scope, "a = a + k\na", "").value().as_int() == 3);
	CHECK(rt.run_part(scope, "var a = 10\na", "").value().as_int() == 10);
	CHECK(!error_of([&] { rt.run_part(scope, "k = 3", ""); }).empty());
	rt.run_part(scope, "class ScopePoint\n\tfield x = 4\nend", "");
	CHECK(rt.run_part(scope, "var p = ScopePoint()\np.x", "").value().as_int() == 4);
	CHECK(names(rt.scope_variables(scope)) == "a k p ");
	CHECK(rt.run_scoped(scope, "const k = 5\nk", "").value().as_int() == 5);
	CHECK(names(rt.scope_variables(scope)) == "k ");
	// The variables remain after an error, up to the line that failed.
	CHECK(!error_of([&] { rt.run_scoped(scope, "var x = 1\nvar y = 2\nassert(false, \"stop\")\nvar z = 3", ""); }).empty());
	CHECK(rt.run_part(scope, "x + y", "").value().as_int() == 3);
}

TEST_CASE("script scope: the functions of the previous run are forgotten")
{
	Runtime rt;
	ScriptScope scope, other;
	rt.run_scoped(scope, "function scope_f() return 1 end\nfunction scope_g() return 2 end", "/tmp/scope.phon");
	CHECK(rt.do_string("scope_f() + scope_g()").value().as_int() == 3);
	rt.run_scoped(scope, "function scope_f() return 10 end", "/tmp/scope.phon");
	CHECK(rt.do_string("scope_f()").value().as_int() == 10);
	CHECK(!error_of([&] { rt.do_string("scope_g()"); }).empty());
	// A function that had been replaced gets its code back.
	rt.run_scoped(scope, "function to_upper(s as String) return \"mine\" end", "");
	CHECK(rt.do_string("to_upper(\"a\")").to<String>() == String("mine"));
	rt.run_scoped(scope, "var a = 1", "");
	CHECK(rt.do_string("to_upper(\"a\")").to<String>() == String("A"));
	// The functions of another script are not touched.
	rt.run_scoped(other, "function scope_h() return 3 end", "");
	rt.run_scoped(scope, "var a = 1", "");
	CHECK(rt.do_string("scope_h()").value().as_int() == 3);
}

TEST_CASE("script scope: a function that is still held sees the variables of the new run")
{
	Runtime rt;
	ScriptScope scope;
	rt.do_string("var handlers = []\nfunction keep_handler(f) append(handlers, f) end");
	const char *code = "var count = 0\nkeep_handler(function() count += 1; return count end)\ncount";
	rt.run_scoped(scope, code, "");
	CHECK(rt.do_string("handlers[1]()\nhandlers[1]()").value().as_int() == 2);
	rt.run_scoped(scope, code, "");
	CHECK(rt.do_string("handlers[1]()\nhandlers[2]()").value().as_int() == 2);
	// Once the script is closed, its functions still work.
	rt.release_scope(scope);
	CHECK(rt.do_string("handlers[2]()").value().as_int() == 3);
}

TEST_CASE("session: variables can be removed")
{
	Runtime rt;
	add_probe(rt);
	rt.do_string("var a = 1\nconst k = 2\nvar big = make_probe()\nvar l = [1]\nfunction rm_f() return 1 end");
	rt.do_string("function rm_get() return a end\nfunction rm_set(x) a = x end\n"
	             "function rm_append() append(l, 2); return len(l) end\nfunction rm_item() l[1] = 5; return l[1] end");
	CHECK(names(rt.session_variables()) == "a k big l ");
	const int probes = g_probes;
	CHECK(rt.remove_session_variable("big"));
	CHECK(g_probes == probes - 1);
	CHECK(rt.remove_session_variable("a"));
	CHECK(rt.remove_session_variable("k"));
	CHECK(rt.remove_session_variable("l"));
	CHECK(rt.session_variables().empty());
	CHECK(!rt.remove_session_variable("a"));
	CHECK(!rt.remove_session_variable("rm_f"));
	CHECK(!rt.remove_session_variable("never_declared"));

	// The names are unknown, and the functions that use them say so rather than use null.
	CHECK(error_of([&] { rt.do_string("print(a)"); }).find("undeclared name 'a'") != std::string::npos);
	for (const char *code : {"rm_get()", "rm_get()", "rm_append()", "rm_append()", "rm_item()"})
		CHECK(error_of([&] { rt.do_string(code); }).find("has been removed from the console") != std::string::npos);
	CHECK(rt.do_string("rm_f()").value().as_int() == 1);

	// A chunk that does not compile does not declare the variable.
	CHECK(!error_of([&] { rt.do_string("var a = 3\nprint(unknown_name)"); }).empty());
	CHECK(rt.session_variables().empty());
	CHECK(!error_of([&] { rt.do_string("rm_get()"); }).empty());

	// A variable that is declared again is the one that the functions use, and a constant can become a variable.
	rt.do_string("var a = 10\nvar k = 1\nk = 3\nvar l = [7, 8]");
	CHECK(names(rt.session_variables()) == "a k l ");
	CHECK(rt.do_string("rm_get()").value().as_int() == 10);
	CHECK(rt.do_string("rm_set(4)\na").value().as_int() == 4);
	CHECK(rt.do_string("rm_append()").value().as_int() == 3);
	CHECK(rt.do_string("rm_item()").value().as_int() == 5);
	CHECK(rt.do_string("k").value().as_int() == 3);
	CHECK(rt.remove_session_variable("a"));
	CHECK(!error_of([&] { rt.do_string("rm_get()"); }).empty());
	// If its first value cannot be computed, it is null, like any other variable.
	CHECK(!error_of([&] { rt.do_string("var a = [1][5]"); }).empty());
	CHECK(rt.do_string("rm_get()").is_null());

	// Not while some code is running.
	bool removed = true;
	rt.add_function("rm_now", [&]() { removed = rt.remove_session_variable("k"); });
	rt.do_string("rm_now()");
	CHECK(!removed);
	CHECK(rt.do_string("k").value().as_int() == 3);
}

TEST_CASE("script scope: values are released")
{
	Runtime rt;
	add_probe(rt);
	ScriptScope scope;
	const char *code = "var big = make_probe()\nvar used = make_probe()\nfunction scope_used() return used end";
	for (int i = 0; i < 5; i++)
	{
		rt.run_scoped(scope, code, "");
		CHECK(g_probes == 2);
	}
	rt.release_scope(scope);
	CHECK(g_probes == 1); // a function uses it
	CHECK(names(rt.scope_variables(scope)).empty());
	CHECK(!rt.do_string("scope_used()").is_null());
	rt.run_scoped(scope, "function scope_used() return null end", "");

	// A script that is run once, such as an action of a plugin, keeps nothing that its functions do not need, even
	// after an error.
	for (int i = 0; i < 3; i++)
	{
		rt.run_file_text("var a = make_probe()\nvar b = [make_probe()]", "/tmp/once.phon");
		CHECK(!error_of([&] { rt.run_file_text("var a = make_probe()\nassert(false, \"stop\")", "/tmp/once.phon"); }).empty());
	}
	CHECK(g_probes == 1);
}

TEST_CASE("script scope: predefined variables and context")
{
	Runtime rt;
	ScriptScope scope;
	Runtime::Variables vars = {{String("n"), Variant::from_int(20)}};
	CHECK(rt.run_scoped(scope, "n + 1", "", {}, vars).value().as_int() == 21);
	CHECK(rt.run_part(scope, "n + 2", "").value().as_int() == 22);
	CHECK(!error_of([&] { rt.run_scoped(scope, "n + 1", ""); }).empty());
	const std::vector<ModuleRef> none;
	rt.do_string("var only_console = 1");
	CHECK(rt.check("print(only_console)", "").empty());
	CHECK(rt.check("print(only_console)", "", &none).size() == 1);
}
