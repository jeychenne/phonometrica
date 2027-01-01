// Phonometrica engine — unit tests: breakpoints, steps and pauses on errors (vm/debugger.hpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include "test_framework.hpp"

#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/vm/debugger.hpp>
#include <phon/engine/vm/interpreter.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace phonometrica;

namespace {

using Action = Debugger::Action;

// Runs a script and notes where it pauses. The actions are used one after the other, then the script continues.
struct Session
{
	Runtime rt;
	Debugger debugger;
	ScriptScope scope;
	std::vector<Action> actions;
	std::string trace;  // the reason (b, s, r or e), the function and the line of each pause
	std::string values; // the variables of the innermost frame at each pause
	std::string error;

	std::string text(const std::vector<std::pair<String, Variant>> &variables)
	{
		std::string s;
		for (auto &[name, value] : variables)
		{
			String v = to_string(value.value());
			s += std::string(name.data(), size_t(name.size())) + "=" + std::string(v.data(), size_t(v.size())) + " ";
		}
		return s;
	}
	static std::string to_text(const String &s) { return std::string(s.data(), size_t(s.size())); }
	static String to_string(Value v) { return stringify(v); }

	Session()
	{
		debugger.on_pause = [this](const Debugger::Pause &p) {
			trace += "bsre"[int(p.reason)];
			trace += ":" + p.frames[0].function + ":" + std::to_string(p.frames[0].line) + " ";
			values += text(debugger.variables(0)) + "| ";
			if (on_pause)
				on_pause(p);
			if (actions.empty())
				return Action::Continue;
			Action a = actions.front();
			actions.erase(actions.begin());
			return a;
		};
		rt.set_output_hook([](std::string_view) {});
		rt.set_debugger(&debugger);
	}
	~Session() { rt.set_debugger(nullptr); }

	std::function<void(const Debugger::Pause &)> on_pause;

	void run(const std::string &code, const std::string &path = "")
	{
		trace.clear();
		values.clear();
		error.clear();
		try { rt.run_scoped(scope, String(code), String(path)); }
		catch (const std::exception &e) { error = e.what(); }
	}
};

const char *SCRIPT = "function twice(x)\n"    // 1
                     "	var y = x * 2\n"      // 2
                     "	return y\n"           // 3
                     "end\n"                  // 4
                     "var total = 0\n"        // 5
                     "for i = 1 to 3 do\n"    // 6
                     "	total += twice(i)\n"  // 7
                     "end\n"                  // 8
                     "print(total)\n";        // 9

} // namespace

TEST_CASE("debugger: breakpoints")
{
	Session s;
	s.run(SCRIPT);
	CHECK(s.trace.empty());
	CHECK(s.error.empty());

	s.debugger.set_breakpoints("", {3});
	s.run(SCRIPT);
	CHECK(s.trace == "b:twice:3 b:twice:3 b:twice:3 ");
	CHECK(s.values == "x=1 y=2 | x=2 y=4 | x=3 y=6 | ");
	CHECK(s.rt.scope_variables(s.scope)[0].second.value().as_int() == 12);

	// They can be removed during a pause.
	s.on_pause = [&](const Debugger::Pause &) { s.debugger.clear_breakpoints(); };
	s.run(SCRIPT);
	CHECK(s.trace == "b:twice:3 ");
}

TEST_CASE("debugger: steps")
{
	Session s;
	s.debugger.pause_at_start();
	s.actions = {Action::StepOver, Action::StepOver, Action::StepOver, Action::StepOver, Action::StepOver, Action::StepOver};
	s.run(SCRIPT);
	CHECK(s.trace == "s:<module>:5 s:<module>:6 s:<module>:7 s:<module>:7 s:<module>:7 s:<module>:9 ");
	CHECK(s.values == "| | i=1 | i=2 | i=3 | | ");

	// Only the next run pauses at its start.
	s.actions.clear();
	s.run(SCRIPT);
	CHECK(s.trace.empty());

	s.debugger.set_breakpoints("", {7});
	s.actions = {Action::StepInto, Action::StepInto, Action::StepInto, Action::StepInto, Action::StepOut, Action::Continue};
	s.run(SCRIPT);
	CHECK(s.trace == "b:<module>:7 s:twice:2 s:twice:3 b:<module>:7 s:twice:2 b:<module>:7 ");

	// At the end of a function, the script pauses in the function that has called it.
	s.debugger.set_breakpoints("", {3});
	s.actions = {Action::StepOver, Action::StepOut};
	s.run("function f()\n	var a = 1\n	return a\nend\nvar b = f()\nprint(b)\nprint(b)");
	CHECK(s.trace == "b:f:3 s:<module>:6 ");
}

TEST_CASE("debugger: a line is only counted once, a loop at each turn")
{
	Session s;
	s.debugger.set_breakpoints("", {2});
	s.run("var n = 0\nif n == 0 then n = 1 end\nprint(n)");
	CHECK(s.trace == "b:<module>:2 ");
	s.run("var n = 0\nwhile n < 2 do\n	n += 1\nend");
	CHECK(s.trace == "b:<module>:2 b:<module>:2 b:<module>:2 ");
	s.debugger.set_breakpoints("", {4, 6});
	s.run("var n = 0\nrepeat\n	n += 1\nuntil n == 2\nif n == 1 then print(1)\nelsif n == 2 then\n	print(2)\nend");
	CHECK(s.trace == "b:<module>:4 b:<module>:4 b:<module>:6 ");
}

TEST_CASE("debugger: variables of the frames")
{
	Session s;
	s.debugger.set_breakpoints("", {6});
	std::string callers;
	s.on_pause = [&](const Debugger::Pause &p) {
		for (size_t i = 1; i < p.frames.size(); ++i)
			callers += p.frames[i].function + ":" + std::to_string(p.frames[i].line) + " " + s.text(s.debugger.variables(i));
	};
	s.run("function outer(a, ref b)\n"
	      "	var c = [1, 2]\n"
	      "	function inner(d)\n"
	      "		var a = \"inner\"\n"
	      "		if d then var e = 5 end\n"
	      "		b = c\n"
	      "		var later = 1\n"
	      "		return later\n"
	      "	end\n"
	      "	var r = inner(true)\n"
	      "	return r\n"
	      "end\n"
	      "var z = 0\n"
	      "outer(3, z)\n");
	CHECK(s.error == "");
	CHECK(s.trace == "b:inner:6 ");
	CHECK(s.values == "d=true a=inner b=0 c=[1, 2] | ");
	CHECK(callers == "outer:10 a=3 b=0 c=[1, 2] <module>:14 ");
	CHECK(s.debugger.variables(0).empty()); // not during a pause
}

TEST_CASE("debugger: a script called by a native function")
{
	Session s;
	s.debugger.set_breakpoints("", {3});
	std::string frames;
	s.on_pause = [&](const Debugger::Pause &p) {
		for (auto &f : p.frames)
			frames += f.function + ":" + std::to_string(f.line) + " ";
	};
	s.run("class P\n	method to_string()\n		return \"p\"\n	end\nend\nvar p = P()\nvar t = \"{p}!\"\n");
	CHECK(s.error == "");
	CHECK(frames == "to_string:3 <module>:7 ");
}

TEST_CASE("debugger: errors")
{
	Session s;
	const std::string code = "function f(x)\n	return [1][x]\nend\nfunction g()\n	var k = 7\n	return f(k)\nend\nvar a = g()";
	std::string callers;
	s.on_pause = [&](const Debugger::Pause &p) {
		callers = Session::to_text(p.message) + " / " + s.text(s.debugger.variables(1));
	};
	s.run(code);
	CHECK(s.trace == "e:f:2 ");
	CHECK(s.values == "x=7 | ");
	CHECK(callers == "[Index error] List index out of range / k=7 ");
	CHECK(s.error == "[Index error] List index out of range");

	// An error that is caught does not end the script.
	s.run("function f()\n	throw Error(\"no\")\nend\ntry\n	f()\ncatch e\n	print(e)\nend");
	CHECK(s.trace == "");
	CHECK(s.error == "");
	// An error in a function that a native function has called is shown once.
	s.run("class P\n	method to_string()\n		return [][3]\n	end\nend\nvar t = \"{P()}!\"\n");
	CHECK(s.trace == "e:to_string:3 ");
	s.debugger.pause_on_errors = false;
	s.run(code);
	CHECK(s.trace == "");
	CHECK(!s.error.empty());
}

TEST_CASE("debugger: stop during a pause, and pause on request")
{
	Session s;
	s.debugger.set_breakpoints("", {2});
	s.on_pause = [&](const Debugger::Pause &) { s.rt.request_interrupt(); };
	s.run("var a = 1\na = 2\na = 3");
	CHECK(s.error == "[Interrupt] script interrupted");
	CHECK(s.rt.scope_variables(s.scope)[0].second.value().as_int() == 1);

	s.on_pause = nullptr;
	s.debugger.clear_breakpoints();
	s.rt.add_function("ask_pause", [&s]() { s.debugger.request_pause(); });
	s.run("var a = 1\nask_pause()\na = 3");
	CHECK(s.trace == "r:<module>:3 ");
	CHECK(s.error.empty());
}

TEST_CASE("debugger: breakpoints in a module")
{
	namespace fs = std::filesystem;
	const fs::path dir = fs::temp_directory_path() / "phon_debugger_test";
	fs::create_directories(dir);
	const std::string module = (dir / "dbg_mod.phon").string();
	{
		std::ofstream out(module);
		out << "var factor = 10\nfunction scale(x)\n	var r = x * factor\n	return r\nend\n";
	}
	// The path of a module is canonical; the temporary folder may be reached through a symbolic link (/var on macOS).
	const std::string canonical_module = fs::canonical(module).string();
	const std::string script = (dir / "main.phon").string();
	const std::string code = "import dbg_mod\nvar a = scale(2)\nvar b = scale(3)\n";
	Session s;
	s.run(code, script); // the module is loaded without any breakpoint
	CHECK(s.error == "");
	s.debugger.set_breakpoints((dir / "." / "dbg_mod.phon").string(), {4});
	std::string module_values;
	s.on_pause = [&](const Debugger::Pause &p) {
		CHECK(p.frames[0].file == canonical_module);
		CHECK(p.frames[1].file == script);
		module_values = s.text(s.rt.module_variables(String(p.frames[0].file)));
	};
	s.run(code, script);
	CHECK(s.trace == "b:scale:4 b:scale:4 ");
	CHECK(s.values == "x=2 r=20 | x=3 r=30 | ");
	CHECK(module_values == "factor=10 ");
	fs::remove_all(dir);
}

TEST_CASE("debugger: code without a file is not visible")
{
	Session s;
	s.rt.set_debugger(nullptr);
	s.rt.do_string("function hidden()\n	var a = 1\n	return a\nend");
	s.rt.set_debugger(&s.debugger);
	s.debugger.set_breakpoints("", {2});
	s.debugger.pause_at_start();
	s.actions = {Action::StepInto, Action::StepInto};
	s.run("var u = 1\nvar x = hidden()\nvar y = 2");
	CHECK(s.trace == "s:<module>:1 b:<module>:2 s:<module>:3 ");
}

TEST_CASE("debugger: lines of the statements")
{
	Runtime rt;
	std::set<int> lines;
	rt.check(String("# comment\n\nfunction f(\n	a,\n	b)\n	return a +\n		b\nend\n\nvar x = [\n	1,\n	2]\nclass C\n	field k = 1\n"
	                "	method m()\n		pass_on()\n	end\nend\ntry\n	print(1)\ncatch e\n	print(2)\nend\nf(1, 2)"),
	         String(), nullptr, {String("pass_on")}, &lines);
	CHECK(lines == std::set<int>({6, 10, 16, 20, 22, 24}));
}

TEST_CASE("debugger: the acceptance scripts give the same result one statement at a time")
{
	namespace fs = std::filesystem;
	size_t scripts = 0, pauses = 0, values = 0;
	for (const auto &entry : fs::directory_iterator(PHON_SCRIPTS_DIR))
	{
		if (entry.path().extension() != ".phon")
			continue;
		const String path(entry.path().string());
		std::string expected, output, expected_error, error;
		{
			Runtime rt;
			rt.set_output_hook([&](std::string_view s) { expected += s; });
			try { rt.run_file(path); }
			catch (const std::exception &e) { expected_error = e.what(); }
		}
		Runtime rt;
		Debugger debugger;
		size_t here = 0;
		debugger.on_pause = [&](const Debugger::Pause &p) {
			++pauses;
			// All the values, of all the functions, from time to time in the long loops.
			if (++here < 2000 || here % 500 == 0)
				for (size_t i = 0; i < p.frames.size() && i < 20; ++i)
					values += debugger.variables(i).size();
			return here < 20000 ? Action::StepInto : Action::Continue;
		};
		debugger.pause_at_start();
		rt.set_debugger(&debugger);
		rt.set_output_hook([&](std::string_view s) { output += s; });
		try { rt.run_file(path); }
		catch (const std::exception &e) { error = e.what(); }
		rt.set_debugger(nullptr);
		if (output != expected || error != expected_error)
			std::printf("    %s\n    %s\n    %s\n", path.data(), error.c_str(), expected_error.c_str());
		CHECK(output == expected);
		CHECK(error == expected_error);
		CHECK(here > 0);
		++scripts;
	}
	std::printf("    %zu scripts, %zu pauses, %zu values\n", scripts, pauses, values);
	CHECK(scripts > 20);
}

TEST_CASE("interrupt: a function that calls itself without a loop")
{
	Runtime rt;
	int yields = 0;
	rt.set_yield_hook([&]() { if (++yields == 2) rt.request_interrupt(); }, 1);
	std::string error;
	try { rt.do_string("function fib(n)\n	if n < 2 then return n end\n	return fib(n - 1) + fib(n - 2)\nend\nfib(45)"); }
	catch (const RuntimeError &e) { error = e.what(); }
	CHECK(error == "[Interrupt] script interrupted");
}
