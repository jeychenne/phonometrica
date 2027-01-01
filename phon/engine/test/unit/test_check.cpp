// Phonometrica engine — tests of Runtime::check: all the errors of a script, without running it.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/types/string.hpp>

#include "test_framework.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#define FAIL_CHECK(msg) CHECK_MESSAGE(false, std::string(msg).c_str())
#define CHECK_EQ(a, b) check_equal((a), (b), __LINE__)

using namespace phonometrica;
namespace fs = std::filesystem;

namespace {

std::string show(const std::string &s) { return "\"" + s + "\""; }
std::string show(const char *s) { return show(std::string(s)); }
template<class T>
std::string show(const T &x) { return std::to_string(x); }

template<class A, class B>
void check_equal(const A &a, const B &b, int line)
{
	std::string message = "line " + std::to_string(line) + ": got " + show(a) + ", expected " + show(b);
	CHECK_MESSAGE(a == b, message.c_str());
}

String str(const std::string &s) { return String(s.data(), static_cast<intptr_t>(s.size())); }

// The errors as "line:column+length message", separated by "; ".
std::string errors(Runtime &rt, const std::string &code)
{
	std::string out;
	for (const auto &d : rt.check(str(code)))
	{
		if (!out.empty())
			out += "; ";
		out += std::to_string(d.line) + ":" + std::to_string(d.column) + "+" + std::to_string(d.length) + " " + d.message;
	}
	return out;
}

// Only their lines.
std::string lines(Runtime &rt, const std::string &code)
{
	std::string out;
	for (const auto &d : rt.check(str(code)))
		out += (out.empty() ? "" : " ") + std::to_string(d.line);
	return out;
}

struct Failure
{
	bool failed = false;
	intptr_t line = 0, column = 0;
	std::string message;
};

// The error that the script gives when it is run, or when it is debugged: it is compiled, which finds all the errors that
// check() looks for.
Failure compile(Runtime &rt, const std::string &code, bool debug)
{
	Failure f;
	rt.set_debug(debug);
	try
	{
		rt.disassemble(str(code));
	}
	catch (const SyntaxError &e)
	{
		f = {true, e.line, e.column, e.what()};
	}
	rt.set_debug(false);
	return f;
}

std::vector<std::pair<std::string, std::string>> all_scripts()
{
	std::vector<std::pair<std::string, std::string>> out;
	for (const char *dir : {"phon/engine/test", "phon/engine/examples", "phon/engine/bench", "test", "std", "plugins"})
	{
		fs::path root = fs::path(PHON_REPOSITORY_DIR) / dir;
		if (!fs::exists(root))
			continue;
		for (const auto &e : fs::recursive_directory_iterator(root))
		{
			if (!e.is_regular_file() || e.path().extension() != ".phon")
				continue;
			std::ifstream in(e.path(), std::ios::binary);
			std::ostringstream ss;
			ss << in.rdbuf();
			out.emplace_back(e.path().string(), ss.str());
		}
	}
	return out;
}

// The error of the compiler is one of those that check() returns, and check() returns none for a script that compiles.
bool agrees(Runtime &rt, const std::string &code, std::string &why)
{
	// A run ignores the `debug` statements, but check() reports their errors too, as they appear when the script is debugged.
	Failure f = compile(rt, code, false);
	if (!f.failed)
		f = compile(rt, code, true);
	auto found = rt.check(str(code));
	if (!f.failed)
	{
		if (found.empty())
			return true;
		why = "false error at line " + std::to_string(found[0].line) + ": " + found[0].message;
		return false;
	}
	for (const auto &d : found)
		if (d.line == f.line && d.column == f.column)
			return true;
	why = "missing error at " + std::to_string(f.line) + ":" + std::to_string(f.column) + ": " + f.message;
	return false;
}

} // namespace

TEST_CASE("check: several errors of syntax")
{
	Runtime rt;
	CHECK_EQ(errors(rt, "var x = 1\nprint(x)\n"), "");
	CHECK_EQ(lines(rt, "var x = = 1\nprint(x)\nvar y = )\nprint(y)\n"), "1 3");
	// An error inside a block does not end the block.
	CHECK_EQ(lines(rt, "function f(a)\n\tvar b = a +* 2\n\tif b > 1 then\n\t\tfoo bar\n\tend\n\treturn b\nend\nprint(f(1) 2)\n"),
	         "2 4 8");
	// An error in the first line of a block.
	CHECK_EQ(lines(rt, "for i = 1 too 3 do\n\tprint(i)\nend\nprint(1)\n"), "1");
	CHECK_EQ(lines(rt, "var x = 1\nif x == then\n\tprint(x)\nelsif x 2 then\n\tprint(x)\nelse\n\tprint(x)\nend\nprint(x)\n"), "2 4");
	CHECK_EQ(lines(rt, "while true\n\tprint(1)\nend\nfor x on [1] do\n\tprint(x)\nend\n"), "1 4");
	// The parameters of the function are not known, and its body is not reported.
	CHECK_EQ(lines(rt, "function f(a, 2)\n\treturn a\nend\nprint(f(1))\n"), "1");
	CHECK_EQ(lines(rt, "var f = function(a b)\n\treturn a + b\nend\nprint(f(1))\n"), "1");
	CHECK_EQ(lines(rt, "print(map([1], function(a b)\n\treturn a + b\nend))\nvar = 2\n"), "1 4");
	// A bracket that is not closed: the error is where the next statement starts, and what follows is checked.
	CHECK_EQ(lines(rt, "print(1\nvar x = 2\nprint(x\nx = )\n"), "2 4 4");
	// Strings.
	CHECK_EQ(lines(rt, "var a = \"abc\nvar b = 'x\nprint(a, b)\nvar c = \"{a b}\"\nprint(c, zz)\n"), "1 2 4 5");
	CHECK_EQ(lines(rt, "var a = 1\nvar b = \"\"\"abc\nprint(a)\nprint(zz)\n"), "2");
	CHECK_EQ(lines(rt, "var x = 1 $ 2\n$\nprint(x)\n$"), "1 2 4");
	// Classes.
	CHECK_EQ(lines(rt, "class P\n\tfield x =\n\tvar z = 1\n\tmethod init(x y)\n\t\tthis.x = x\n\tend\n\tmethod to_string()\n"
	                   "\t\treturn \"{this.x}\"\n\tend\nend\nprint(P())\n"),
	         "3 4");
	CHECK_EQ(lines(rt, "class P\n\tfunction init()\n\t\tprint(1)\n\tend\nend\nprint(P())\n"), "2");
	CHECK_EQ(lines(rt, "class\n\tmethod init()\n\tend\nend\nprint(1, 2 3)\n"), "1 5");
	// `break` outside of a loop, `this` outside of a method: nothing else is wrong.
	CHECK_EQ(lines(rt, "break\nprint(this)\nvar c as Integer = 3\nprint(c)\nconst d\nprint(d)\n"), "1 2 3 5");
	// An exit that leaves a `finally` block: the same, once for each exit, whatever runs the block.
	CHECK_EQ(errors(rt, "while true do\n\ttry\n\t\tbreak\n\tfinally\n\t\tbreak\n\t\tprint(zz)\n\tend\nend\n"),
	         "5:2+5 'break' cannot leave a 'finally' block; 6:8+2 undeclared name 'zz'");
	CHECK_EQ(lines(rt, "function f()\n\ttry\n\t\treturn 1\n\tfinally\n\t\treturn 2\n\tend\nend\ntry\n\tprint(1)\nfinally\n\treturn\nend\nprint(zz)\n"),
	         "5 11 13");
	// The rule ends with the block, also when the block has an error.
	CHECK_EQ(lines(rt, "function f()\n\ttry\n\t\tprint(1)\n\tfinally\n\t\tprint(1 2)\n\tend\n\treturn 1\nend\nprint(f())\n"), "5");
	CHECK_EQ(lines(rt, "var x = if 1 > 2 thn 3 else 4 end\nprint(x)\nvar y = if 1 > 2 then 3 end\nprint(y)\n"), "1 3");
}

TEST_CASE("check: blocks that are not closed properly")
{
	Runtime rt;
	// The scopes of the names are unknown: they are not checked.
	auto found = rt.check(String("function f()\n\tif true then\n\t\tprint(1)\nend\nprint(zz)\n"));
	REQUIRE(found.size() == 1);
	CHECK_EQ(found[0].category, "Syntax error");
	CHECK_EQ(found[0].message, "expected 'end' to close the function that starts at line 1, but got end of text (the block that starts at line 2 is "
	                           "probably not closed)");
	CHECK_EQ(lines(rt, "class P\n\tfield x\n\nfunction f()\n\tprint(1)\nend\nvar y = 1\n"), "4");
	CHECK_EQ(lines(rt, "print(zz)\nend\nprint(1 2)\n"), "2 3");
	CHECK_EQ(lines(rt, "print(zz)\nwhile true do\n\tprint(1 2)\nelse\nend\n"), "3 4");
}

TEST_CASE("check: unknown names")
{
	Runtime rt;
	CHECK_EQ(errors(rt, "prnt(1)\nvar count = 1\nprint(cuont, 2, zzzz)\n"),
	         "1:0+4 call to undeclared function 'prnt'; 3:6+5 undeclared name 'cuont'; 3:16+4 undeclared name 'zzzz'");
	// The predefined values are declared, and are not variables.
	CHECK_EQ(errors(rt, "print(nan, [inf, -inf], PI)"), "");
	CHECK_EQ(errors(rt, "function chk_ref(ref x)\nend\nchk_ref(nan)"),
	         "3:8+3 a 'ref' parameter requires a variable, and 'nan' is a predefined constant");
}

TEST_CASE("check: the predefined constants cannot be redefined")
{
	Runtime rt;
	const std::string message = "' is a predefined constant and cannot be redefined";
	for (std::string name : {"nan", "inf", "PI", "E"})
		for (std::string code : {
		         "var @ = 3\nprint(@)",
		         "const @ = 3",
		         "local var @ = 3",
		         "global var @ = 3",
		         "if true then\n\tvar @ = 3\nend",
		         "if var @ = 3 then\nend",
		         "function chk_f()\n\tvar @ = 3\n\treturn @\nend",
		         "function chk_f(@)\nend",
		         "function chk_f(x, @ = 2)\nend",
		         "function chk_f(@...)\nend",
		         "var chk = @ -> 1",
		         "function @(x)\nend",
		         "local function @(x)\nend",
		         "function chk_f()\n\tlocal function @(x)\n\tend\nend",
		         "class @\nend",
		         "for @ = 1 to 3 do\nend",
		         "for @ in [1] do\nend",
		         "for @, x in [1] do\nend",
		         "var l = [1]\nfor ref @ in l do\nend",
		         "print([@ for @ in [1]])",
		         "try\n\tprint(1)\ncatch @\nend"})
		{
			for (size_t at; (at = code.find('@')) != std::string::npos;)
				code.replace(at, 1, name);
			const std::string found = errors(rt, code);
			CHECK_MESSAGE(found.find("'" + name + message) != std::string::npos, (code + ": " + found).c_str());
			CHECK_MESSAGE(found.find(';') == std::string::npos, (code + ": " + found).c_str()); // one error only
		}

	// Neither can they be assigned, and `var` is not suggested. The console is no exception.
	CHECK_EQ(errors(rt, "nan = 3\nprint(nan)"), "1:0+3 cannot assign to 'nan', which is a predefined constant");
	CHECK_EQ(errors(rt, "PI += 1"), "1:0+2 cannot assign to 'PI', which is a predefined constant");

	// Names that are written after a dot, or that belong to a call, are not variables.
	CHECK_EQ(errors(rt, "class ChkF\n\tfield nan = 1\n\tfield E = 2\nend\nvar c = ChkF()\nc.nan = 3\nprint(c.E, keys(nan = 1))"), "");

	// A refused `global` leaves nothing behind.
	bool refused = false;
	try { rt.do_string("global var nan = 3"); }
	catch (const std::exception &) { refused = true; }
	CHECK(refused);
	CHECK(rt.do_string("is_nan(nan)").value().as_bool());
	auto found = rt.check(String("prnt(1)\nvar count = 1\nprint(cuont, zzzz)\nprint(Lenght([1]))\nfunction f(x as Strng)\nend\n"));
	REQUIRE(found.size() == 5);
	CHECK_EQ(found[0].category, "Name error");
	CHECK_EQ(found[0].suggestion, "print");
	CHECK_EQ(found[1].suggestion, "count");
	CHECK_EQ(found[2].suggestion, "");
	CHECK_EQ(found[4].category, "Type error");
	CHECK_EQ(found[4].suggestion, "String");
	CHECK(!found[0].undeclared);

	// A name that is assigned without `var` is reported once.
	found = rt.check(String("total = 0\nfor i = 1 to 3 do\n\ttotal = total + i\nend\nprint(total)\n"));
	REQUIRE(found.size() == 1);
	CHECK_EQ(found[0].line, intptr_t(1));
	CHECK(found[0].undeclared);
	CHECK_EQ(lines(rt, "function f()\n\tn += 1\n\treturn n\nend\nf()\n"), "2");

	// The body of a function, whether it is called or not, and after an error.
	CHECK_EQ(lines(rt, "function f(a)\n\tvar b = aa\n\tif bb then\n\t\tprint(cc)\n\tend\n\treturn b\nend\n"), "2 3 4");
	CHECK_EQ(lines(rt, "var x = foo(\nprint(x)\nvar g = function(k)\n\treturn kk\nend\n"), "3 4");
	CHECK_EQ(lines(rt, "class P\n\tfield a as Foo\n\tmethod init(x)\n\t\tthis.a = y\n\tend\n\tmethod area()\n\t\treturn z\n\tend\nend\n"),
	         "2 4 6 7");
	CHECK_EQ(lines(rt, "const c = 1\nc = 2\nc = 3\nprint(c)\n"), "2 3");
	CHECK_EQ(lines(rt, "try\n\treturn\nfinally\n\tprint(aa)\nend\n"), "4");
	CHECK_EQ(lines(rt, "while true do\n\tvar f = function()\n\t\tprint(aa)\n\tend\n\tbreak\nend\n"), "3");
}

TEST_CASE("check: no trace in the session")
{
	Runtime rt;
	rt.do_string(String("var chk_session = 1\nfunction chk_known()\n\treturn 1\nend"));
	rt.add_global("chk_global", Variant::make<int64_t>(5));
	CHECK_EQ(errors(rt, "print(chk_session, chk_known(), chk_global)"), "");
	CHECK_EQ(errors(rt, "var chk_new = 1\nglobal var chk_g = 2\nglobal const chk_c = 3\nclass ChkClass\nend\n"
	                    "function chk_f()\nend\nprint(chk_new, chk_g, ChkClass())\nchk_f()\n"), "");
	for (const char *name : {"chk_new", "chk_g", "chk_c", "ChkClass", "chk_f"})
		CHECK_EQ(rt.check(String(name)).size(), size_t(1));
	auto resolves = [&rt](const char *code) {
		try { rt.do_string(String(code)); return true; }
		catch (const SyntaxError &) { return false; }
	};
	CHECK(!resolves("chk_new"));
	CHECK(!resolves("chk_g"));
	CHECK(!resolves("chk_f()"));
	// A constant of the script does not make a constant of the session.
	CHECK_EQ(errors(rt, "const chk_session = 1\nglobal const chk_global = 1\n"), "");
	CHECK(resolves("chk_session = 2\nchk_global = 3"));
	CHECK(!rt.is_running());

	// A module of its own does not see the variables of the console, unlike a script run in the session.
	std::vector<ModuleRef> none;
	CHECK_EQ(rt.check(String("chk_session"), String(), &none).size(), size_t(1));
	CHECK_EQ(rt.check(String("print(concordance)"), String(), &none, {String("concordance")}).size(), size_t(0));
}

TEST_CASE("check: debug statements")
{
	Runtime rt;
	// A run ignores them, but their errors are found.
	CHECK_EQ(errors(rt, "var n = 1\ndebug print(m)\nprint(n)"), "2:12+1 undeclared name 'm'");
	CHECK_EQ(errors(rt, "debug\n\tprint(m)\nend\nprint(k)"), "2:7+1 undeclared name 'm'; 4:6+1 undeclared name 'k'");
	CHECK_EQ(errors(rt, "debug\n\tvar t = 1\nend\ndebug print(t)"), "");
	// A name that only exists when the script is debugged.
	CHECK_EQ(errors(rt, "debug var t = 1\nprint(t)"), "2:6+1 undeclared name 't'");
	CHECK_EQ(lines(rt, "debug = 1\nvar x = 1"), "1");
	// A breakpoint can be placed on them.
	std::set<int> statements;
	rt.check(str("var n = 1\ndebug print(n)\ndebug\n\tprint(n)\nend"), String(), nullptr, {}, &statements);
	CHECK(statements == std::set<int>({1, 2, 4}));
}

TEST_CASE("check: imported modules")
{
	fs::path dir = fs::temp_directory_path() / ("phon_check_" + std::to_string(std::random_device{}()));
	fs::create_directories(dir);
	auto write = [&](const char *name, const std::string &text) { std::ofstream(dir / name, std::ios::binary) << text; };
	write("chkmod.phon", "var state = 0\nlocal var hidden = 1\nprint(\"chkmod runs\")\nfunction chkmod_bump()\n\tstate += 1\n"
	                     "\treturn state\nend\nclass Box\n\tfield v = 1\nend\nglobal var chkmod_global = 1\n");
	write("chkbad.phon", "var x = 1\nvar y = )\n");

	Runtime rt;
	std::string output;
	rt.set_output_hook([&](std::string_view s) { output += s; });
	const String path = str((dir / "main.phon").string());
	auto check = [&](const std::string &code) {
		std::string out;
		for (const auto &d : rt.check(str(code), path))
			out += (out.empty() ? "" : "; ") + std::to_string(d.line) + " " + d.message;
		return out;
	};
	const std::string script = "import chkmod for Box\nprint(chkmod_bump(), chkmod.state, Box(), chkmod_global)\n";
	CHECK_EQ(check(script), "");
	CHECK_EQ(output, ""); // the module was not run
	CHECK_EQ(check("import chkmod\nprint(chkmod.hidden)\nprint(Box())\n"),
	         "2 module 'chkmod' has no public member 'hidden'; 3 call to undeclared function 'Box'");

	// The module of the session keeps its state, even when the file is edited and the script is checked again.
	CHECK_EQ(rt.do_string(String("import chkmod\nchkmod_bump()"), path).to<int64_t>(), int64_t(1));
	CHECK_EQ(check(script), "");
	CHECK_EQ(rt.do_string(String("import chkmod\nchkmod_bump()"), path).to<int64_t>(), int64_t(2));
	write("chkother.phon", "var one = 1\n");
	CHECK_EQ(check("import chkother\nprint(chkother.one)\nprint(chkother.three)\n"), "3 module 'chkother' has no public member 'three'");
	write("chkother.phon", "var one = 1\nvar three = 3\n");
	CHECK_EQ(check("import chkother\nprint(chkother.one)\nprint(chkother.three)\n"), "");

	// Without the module, the names that may come from it are not reported.
	CHECK_EQ(check("import chkmissing\nprint(whatever)\nvar x = )\n"), "1 module 'chkmissing' not found; 3 expected an expression, but got ')'");
	CHECK_EQ(check("import chkbad\nprint(whatever)\n"),
	         "1 module 'chkbad' does not compile. Line 2: expected an expression, but got ')'");
	auto broken = rt.check(str("import chkbad\n"), path);
	CHECK(broken.size() == 1 && broken[0].module_line == 2 && fs::path(broken[0].module_file).filename() == "chkbad.phon");
	CHECK(rt.check(str("import chkmissing\n"), path).at(0).module_file.empty());
	CHECK_EQ(check("import chkmod fr Box\nprint(Box())\n").substr(0, 2), "1 ");
	CHECK_EQ(rt.check(str("import chkmod fr Box\nprint(Box())\n"), path).size(), size_t(1));
	std::error_code ec;
	fs::remove_all(dir, ec);
}

TEST_CASE("check: agrees with the compiler on the scripts of the repository")
{
	Runtime rt;
	int n = 0;
	for (const auto &[path, code] : all_scripts())
	{
		std::string why;
		if (!agrees(rt, code, why))
			FAIL_CHECK(path + ": " + why);
		++n;
	}
	CHECK(n > 50);
}

TEST_CASE("check: agrees with the compiler on scripts that are damaged")
{
	Runtime rt;
	std::mt19937 rng(20261222);
	size_t most = 0;
	int count = 0, bad = 0;
	for (const auto &[path, code] : all_scripts())
	{
		if (code.empty() || code.size() > 20000)
			continue;
		for (int k = 0; k < 12; ++k)
		{
			// Remove, replace or add a few characters, as someone who is typing does.
			std::string text = code;
			static const char *const pieces[] = {"(", ")", "[", "}", "\"", "'", "end", " end ", "if ", "function ", "then", "\n",
			                                     "=", ",", "$", "{", "#*", "else\n", "class ", "until", "var ", ".", "\"\"\""};
			size_t at = rng() % text.size();
			switch (rng() % 3)
			{
			case 0: text.erase(at, 1 + rng() % 12); break;
			case 1: text.insert(at, pieces[rng() % std::size(pieces)]); break;
			default: text.resize(at); break;
			}
			std::string why;
			if (!agrees(rt, text, why) && ++bad <= 5)
				FAIL_CHECK(path + " (" + std::to_string(k) + "): " + why);
			most = std::max(most, rt.check(str(text)).size());
			++count;
		}
	}
	CHECK_EQ(bad, 0);
	CHECK(count > 500);
	(void) most;
}
