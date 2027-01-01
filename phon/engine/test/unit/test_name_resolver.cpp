// Phonometrica engine — tests of the link between the names of a script and their declarations.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/language/name_resolver.hpp>

#include "test_framework.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace phonometrica;

namespace {

ScriptNames resolve(const std::string &code) { return resolve_names(code, scan_script(code)); }

// The places where `name` is written, as letters: the same letter for the same name. Then `*` for a declaration, `=` for an
// assignment, and `?` if it is not certain. "a* b* b a" is a variable that another one hides for a while.
std::string links(const std::string &code, const std::string &name)
{
	ScriptNames r = resolve(code);
	std::map<int, char> letters;
	std::string out;
	for (auto &u : r.uses)
	{
		if (code.substr(size_t(u.pos), size_t(u.length)) != name)
			continue;
		char c = letters.try_emplace(u.name, char('a' + letters.size())).first->second;
		if (!out.empty())
			out += ' ';
		out += c;
		if (u.declaration)
			out += '*';
		if (u.write)
			out += '=';
		if (u.uncertain)
			out += '?';
	}
	return out;
}

NameSort sort_of(const ScriptNames &r, const std::string &name)
{
	for (auto &n : r.names)
		if (n.name == name)
			return n.sort;
	return NameSort::External;
}

template<class T>
std::string show(const T &v)
{
	std::ostringstream ss;
	ss << v;
	return ss.str();
}

template<class A, class B>
void check_equal(const A &actual, const B &expected, const char *file, int line)
{
	++phon_test::stats().checks;
	if (!(actual == expected))
		phon_test::report_failure(file, line, ("got: " + show(actual)).c_str(), ("expected: " + show(expected)).c_str());
}

#define CHECK_EQ(actual, expected) check_equal(actual, expected, __FILE__, __LINE__)

} // namespace

TEST_CASE("name resolver: scopes of the variables")
{
	CHECK_EQ(links("var x = 1\nfunction f(x)\n\tprint(x)\nend\nprint(x)\n", "x"), "a* b* b a");
	// A name of the top level is known before its declaration, and in the functions.
	CHECK_EQ(links("function f()\n\treturn x\nend\nvar x = 1\nx = 2\n", "x"), "a a* a=");
	// Even if it is declared in a block, except by a condition or a loop.
	CHECK_EQ(links("if a then\n\tvar x = 1\nend\nprint(x)\n", "x"), "a* a");
	CHECK_EQ(links("if var x = f() then\n\tprint(x)\nelse\n\tprint(x)\nend\nprint(x)\n", "x"), "a* a b b");
	CHECK_EQ(links("while var x = f() do\n\tprint(x)\nend\nprint(x)\n", "x"), "a* a b");
	CHECK_EQ(links("var x = 3\nfor x = 1 to x do\n\tprint(x)\nend\nprint(x)\n", "x"), "a* b* a b a");
	CHECK_EQ(links("for x in x do\n\tprint(x)\nend\n", "x"), "a* b a");
	CHECK_EQ(links("for x, y in x do\n\tprint(x)\nend\n", "x"), "a* b a");
	// In a function, a block limits a name. The first value of the inner variable is the outer one: the variable exists
	// once this value is calculated (until the audit of December 2026, the name was declared first, and the value was
	// read from the register of the new variable, which this line expected as "a* a b* b b a").
	CHECK_EQ(links("function f()\n\tvar x = 1\n\tif x then\n\t\tvar x = x\n\t\tprint(x)\n\tend\n\tprint(x)\nend\n", "x"),
	         "a* a b* a b a");
	CHECK_EQ(links("function f()\n\tdo_it(x)\n\tvar x = 1\n\treturn x\nend\n", "x"), "a b* b");
	CHECK_EQ(links("function f()\n\trepeat\n\t\tvar x = 1\n\tuntil x\nend\n", "x"), "a* b");
	// A function sees the variables of the one that contains it.
	CHECK_EQ(links("function f(x)\n\tfunction g(y)\n\t\treturn x + y\n\tend\n\treturn map(list, x -> x + 1)\nend\n", "x"),
	         "a* a b* b");
	CHECK_EQ(links("var l = [ x * 2 for x in x if x > 1 ]\n", "x"), "a a* b a");
	CHECK_EQ(links("var l = [ k & x for k, x in t if x > 1 else k ]\n", "k"), "a a* a");
	CHECK_EQ(links("try\n\tf()\ncatch e as Error\n\tprint(e)\nend\nprint(e)\n", "e"), "a* a b");
	CHECK_EQ(links("var x = 1\nprint(\"{x} and {x + 1}\")\n", "x"), "a* a a");
	CHECK_EQ(links("var x = 1\nvar x = 2\n", "x"), "a* a*");
	CHECK_EQ(links("var x = 1\nx += 1\nx[1] = 2\n", "x"), "a* a a");
	CHECK_EQ(links("y = 1\nprint(y)\n", "y"), "a= a");
}

TEST_CASE("name resolver: the first value of a variable does not see the variable")
{
	// `var x = x + 1` reads the variable that the new one hides, as the lowering does.
	CHECK_EQ(links("function f(x)\n\tif true then\n\t\tvar x = x + 1\n\t\treturn x\n\tend\n\treturn x\nend\n", "x"), "a* b* a b a");
	CHECK_EQ(links("function f(m)\n\tif var m = m then\n\t\treturn m\n\tend\n\twhile var m = m do\n\t\treturn m\n\tend\nend\n", "m"),
	         "a* b* a b c* a c");
	// A function calls itself through its variable.
	CHECK_EQ(links("function f()\n\tvar g = function(n)\n\t\treturn g(n - 1)\n\tend\n\treturn g(3)\nend\n", "g"), "a* a a");
}

TEST_CASE("name resolver: functions, their options and their calls")
{
	// All the versions of a function are one name, methods included.
	CHECK_EQ(links("f(1)\nfunction f(x)\nend\nfunction f(x, y)\nend\nclass C\n\tmethod f()\n\tend\nend\n", "f"), "a a* a* a*");
	CHECK_EQ(links("function g()\n\tfunction f()\n\t\tf()\n\tend\n\tf()\nend\nf()\n", "f"), "a* a a b");
	// The options are shared by the versions of a function, and by its calls.
	CHECK_EQ(links("function f(x, size = 1)\n\treturn size\nend\nfunction f(x, y, size = 2)\n\treturn size\nend\n"
	               "var size = 2\nf(1, size = size)\ng(1, size = 3)\nh(size = 1, size)\n", "size"),
	         "a* a a* a b* a b c d b");

	auto r = resolve("import M\nfunction f(x as Integer, y as M.C, opts as Object..., size = 1) as Integer\n\treturn 1\nend\n"
	                 "function g(ref x)\n\tprint(z -> 3)\nend\nclass C\n\tmethod h(a)\n\t\tthrow \"no\"\n\tend\nend\n"
	                 "f(1, 2, size = 3)\nvar a = g(list...)\nM.k(1)\n");
	CHECK_EQ(r.functions.size(), size_t(3));
	CHECK_EQ(r.functions[0].parameters.size(), size_t(3));
	CHECK_EQ(r.functions[0].parameters[0].type, "Integer");
	CHECK_EQ(r.functions[0].parameters[1].type, "M.C");
	CHECK(r.functions[0].variadic);
	CHECK(r.functions[0].gives_value);
	CHECK_EQ(r.functions[0].options.size(), size_t(1));
	CHECK(r.functions[1].parameters[0].by_ref);
	CHECK(!r.functions[1].gives_value); // the value is that of the function in it
	CHECK(r.functions[2].is_method);
	CHECK(r.functions[2].gives_value);
	CHECK_EQ(r.calls.size(), size_t(4));
	CHECK_EQ(r.calls[1].arguments, 2);
	CHECK(!r.calls[1].value_used);
	CHECK_EQ(r.calls[1].options.size(), size_t(1));
	CHECK(r.calls[2].splat);
	CHECK(r.calls[2].value_used);
	CHECK_EQ(r.names[size_t(r.calls[3].name)].name, "k");

	// An option can have the name of a word of the language, which the scan does not mark as a name: its token is found at
	// its own place (it was looked up at index -1 of the tokens).
	const std::string words = "function describe(options as Table)\n\treturn options\nend\n"
	                          "describe(method = \"a\", to = \"b\")\ndescribe(to = \"c\")\n";
	CHECK(resolve(words).valid);
	CHECK_EQ(links(words, "to"), "a a");
	CHECK_EQ(links(words, "method"), "a");
}

TEST_CASE("name resolver: fields of classes")
{
	const std::string classes = "class A\n\tfield x\n\tmethod f()\n\t\treturn this.x\n\tend\nend\n"
	                            "class B is A\n\tfield y\n\tmethod g(o as A)\n\t\tthis.x = o.x\n\tend\nend\n";
	CHECK_EQ(links(classes, "x"), "a* a a= a");
	CHECK_EQ(links(classes + "var b = B()\nprint(b.x)\nprint(c.x)\n", "x"), "a* a a= a a a?");
	// A value of another type.
	CHECK_EQ(links(classes + "function h(s as Sound)\n\treturn s.x\nend\nvar t = {}\nprint(t.x)\n", "x"), "a* a a= a b b");
	// The type of a variable is not certain if it has several.
	CHECK_EQ(links(classes + "var b = null\nb = A()\nprint(b.x)\n", "x"), "a* a a= a a");
	CHECK_EQ(links(classes + "var b = A()\nb = make()\nprint(b.x)\n", "x"), "a* a a= a a?");
	// Two classes that have nothing in common.
	CHECK_EQ(links("class A\n\tfield x\nend\nclass B\n\tfield x\nend\nprint(A().x)\nprint(B().x)\nprint(c.x)\n", "x"), "a* b* a b c?");
	CHECK_EQ(links("class A\n\tfield x\n\t\tget\n\t\t\treturn this.v\n\t\tend\n\t\tset(v)\n\t\t\tthis.v = v\n\t\tend\n\tend\n\tlocal field v\nend\n", "v"),
	         "a b* a= b a*");
	CHECK_EQ(links("class A\n\tfield x as A\nend\nvar a = A()\nprint(a.x.x)\n", "x"), "a* a a");
	CHECK_EQ(links("class A\nend\nfunction f(A, b as A)\n\treturn A\nend\n", "A"), "a* b* a b");
}

TEST_CASE("name resolver: imported names")
{
	const std::string code = "import tools, stats as s for mean, sd as deviation\nprint(tools.x)\nprint(s.mean(1))\nprint(mean(1))\nprint(deviation(1))\ntools.x = 2\n";
	auto r = resolve(code);
	CHECK(r.valid);
	CHECK_EQ(links(code, "tools"), "a* a a");
	CHECK_EQ(links(code, "s"), "a* a");
	CHECK_EQ(links(code, "mean"), "a a a");
	CHECK_EQ(links(code, "deviation"), "a* a");
	CHECK_EQ(links(code, "x"), "a a=");
	CHECK_EQ(r.modules.size(), size_t(2));
	CHECK(sort_of(r, "mean") == NameSort::Imported);
	CHECK(sort_of(r, "tools") == NameSort::Module);
	for (auto &n : r.names)
		if (n.name == "deviation")
		{
			CHECK_EQ(n.module, "stats");
			CHECK_EQ(n.member, "sd");
			CHECK(n.alias);
		}
}

TEST_CASE("name resolver: code after return")
{
	const std::string code = "function f()\n\treturn 1\n\tprint(2)\n\tprint(3)\nend\nfor i = 1 to 2 do\n\tif i then\n\t\tbreak\n\tend\n\tprint(i)\nend\n";
	auto r = resolve(code);
	CHECK_EQ(r.unreachable.size(), size_t(1));
	CHECK_EQ(code.substr(size_t(r.unreachable[0].first), size_t(r.unreachable[0].second)), "print(2)\n\tprint(3)");
}

TEST_CASE("name resolver: scripts with errors")
{
	auto r = resolve("var x = 1\nvar y = = 2\nprint(x, y)\n");
	CHECK(r.complete);
	CHECK(!r.valid);
	CHECK_EQ(links("var x = 1\nvar y = = 2\nprint(x, y)\n", "x"), "a* a");
	CHECK(!resolve("function f(\n").complete);
	CHECK(resolve("").valid);
}

TEST_CASE("name resolver: every name of the scripts of the repository is linked once")
{
	namespace fs = std::filesystem;
	int scripts = 0;
	for (const char *dir : {"phon/engine", "std", "test", "docs"})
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
			const std::string code = ss.str();
			const TokenScan scan = scan_script(code);
			const ScriptNames r = resolve_names(code, scan);
			if (!r.valid)
				continue;
			scripts++;
			std::map<intptr_t, int> count;
			for (auto &u : r.uses)
				count[u.pos]++;
			for (auto &t : scan.tokens)
			{
				if (t.style != ScanStyle::Identifier)
					continue;
				const std::string word = code.substr(size_t(t.pos), size_t(t.length));
				if (t.first && (word == "get" || word == "set") && count[t.pos] == 0)
					continue; // the accessors of a field
				if (count[t.pos] != 1)
				{
					std::fprintf(stderr, "%s:%d:%d %s: %d\n", e.path().c_str(), t.line + 1, t.column, word.c_str(), count[t.pos]);
					CHECK_EQ(count[t.pos], 1);
				}
			}
		}
	}
	CHECK(scripts > 100);
}
