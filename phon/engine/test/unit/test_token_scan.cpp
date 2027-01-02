// Phonometrica engine — tests of the scan that the script editor works from.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/compile/parser.hpp>
#include <phon/engine/language/token_scan.hpp>

#include "test_framework.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace phonometrica;

namespace {

// All the scripts of the repository, except those in build folders and in third-party code.
std::vector<std::pair<std::string, std::string>> repository_scripts()
{
	namespace fs = std::filesystem;
	std::vector<std::pair<std::string, std::string>> out;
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
			out.emplace_back(e.path().string(), ss.str());
		}
	}
	return out;
}

// The tokens with a lexeme, as "line:column id". The parts of strings are left out: the scan splits them differently.
std::vector<std::string> scanned(const std::string &code)
{
	std::vector<std::string> out;
	for (const auto &t : scan_script(code).tokens)
		if (t.id != Lexeme::Unknown)
			out.push_back(std::to_string(t.line + 1) + ":" + std::to_string(t.column) + " " + lexeme_name(t.id));
	return out;
}

bool compiled_tokens(const std::string &code, std::vector<std::string> &out)
{
	try
	{
		Source src = Source::from_string(code, "<test>");
		Scanner scanner(src);
		for (;;)
		{
			Token t = scanner.next();
			switch (t.id)
			{
			case Lexeme::Eot: return true;
			case Lexeme::Newline:
			case Lexeme::String:
			case Lexeme::InterpStart:
			case Lexeme::InterpMid:
			case Lexeme::InterpEnd: break;
			default:
				out.push_back(std::to_string(t.line) + ":" + std::to_string(t.column) + " " + lexeme_name(t.id));
			}
		}
	}
	catch (const SyntaxError &)
	{
		return false;
	}
}

bool parses(const std::string &code)
{
	try
	{
		Source src = Source::from_string(code, "<test>");
		Parser parser(src);
		parser.parse();
		return true;
	}
	catch (const SyntaxError &)
	{
		return false;
	}
}

// One character per line: the level, followed by `+` for a header.
std::string levels(const std::string &code)
{
	std::string out;
	for (const auto &l : scan_script(code).lines)
	{
		if (!out.empty())
			out += ' ';
		out += std::to_string(l.level);
		if (l.header)
			out += '+';
	}
	return out;
}

std::string indents(const std::string &code)
{
	std::string out;
	for (const auto &l : scan_script(code).lines)
		out += l.verbatim ? std::string("v") : std::to_string(l.indent);
	return out;
}

std::string outline(const std::string &code)
{
	static const char *KINDS[] = {"section", "function", "class", "method", "field", "var", "const", "import"};
	std::string out;
	auto scan = scan_script(code);
	for (const auto &item : scan.outline)
	{
		for (int p = item.parent; p >= 0; p = scan.outline[size_t(p)].parent)
			out += "  ";
		out += std::string(item.is_local ? "local " : "") + KINDS[int(item.kind)] + " " + item.name;
		if (!item.detail.empty())
			out += " | " + item.detail;
		out += " @" + std::to_string(item.line + 1) + "-" + std::to_string(item.end_line + 1) + "\n";
	}
	return out;
}

void check_equal(const std::string &actual, const std::string &expected, const char *file, int line)
{
	++phon_test::stats().checks;
	if (actual != expected)
		phon_test::report_failure(file, line, ("got:\n" + actual).c_str(), ("expected:\n" + expected).c_str());
}

#define CHECK_TEXT(actual, expected) check_equal(actual, expected, __FILE__, __LINE__)

} // namespace

TEST_CASE("token scan: same tokens as the compiler, and all blocks paired, in the scripts of the repository")
{
	int count = 0;
	for (const auto &[path, code] : repository_scripts())
	{
		std::vector<std::string> expected;
		if (!compiled_tokens(code, expected))
			continue;
		++count;
		auto actual = scanned(code);
		if (actual != expected)
		{
			size_t i = 0;
			while (i < actual.size() && i < expected.size() && actual[i] == expected[i])
				++i;
			phon_test::report_failure(__FILE__, __LINE__, path.c_str(),
			    ("got " + (i < actual.size() ? actual[i] : "nothing") + ", expected " +
			     (i < expected.size() ? expected[i] : "nothing")).c_str());
		}
		if (parses(code) && !scan_script(code).balanced)
			phon_test::report_failure(__FILE__, __LINE__, path.c_str(), "blocks are not balanced");
	}
	CHECK(count > 50);
}

TEST_CASE("token scan: the tokens cover the text in order, whatever it is")
{
	for (const auto &[path, code] : repository_scripts())
	{
		// Whole, and cut at arbitrary places: in a string, in a comment, in a character.
		for (size_t cut : {code.size(), code.size() / 2, code.size() / 3, code.size() / 7})
		{
			auto text = code.substr(0, cut);
			auto scan = scan_script(text);
			intptr_t end = 0;
			bool ok = true;
			for (const auto &t : scan.tokens)
			{
				ok = ok && t.pos >= end && t.length > 0;
				end = t.pos + t.length;
			}
			ok = ok && end <= intptr_t(text.size());
			ok = ok && scan.lines.size() == size_t(std::count(text.begin(), text.end(), '\n')) + 1;
			for (const auto &b : scan.blocks)
				ok = ok && b.end_line >= b.line && b.end_line < int(scan.lines.size());
			if (!ok)
				phon_test::report_failure(__FILE__, __LINE__, path.c_str(), ("cut at " + std::to_string(cut)).c_str());
		}
	}
	CHECK(scan_script("").lines.size() == 1);
	CHECK(scan_script("\"\\").tokens.size() == 1);
}

TEST_CASE("token scan: strings, expressions in strings and comments")
{
	auto styles = [](const std::string &code) {
		std::string out(code.size(), ' ');
		for (const auto &t : scan_script(code).tokens)
		{
			char c = '?';
			switch (t.style)
			{
			case ScanStyle::Default: c = '?'; break;
			case ScanStyle::Comment: c = 'c'; break;
			case ScanStyle::Section: c = '#'; break;
			case ScanStyle::Keyword: c = 'k'; break;
			case ScanStyle::Identifier: c = 'i'; break;
			case ScanStyle::Number: c = 'n'; break;
			case ScanStyle::String: c = 's'; break;
			case ScanStyle::Escape: c = 'e'; break;
			case ScanStyle::Interpolation: c = 'x'; break;
			case ScanStyle::Operator: c = 'o'; break;
			}
			for (intptr_t i = 0; i < t.length; ++i)
				out[size_t(t.pos + i)] = c;
		}
		return out;
	};
	CHECK_TEXT(styles("var s = \"a {x + 1} b\""), "kkk i o sssxi o nxsss");
	CHECK_TEXT(styles("\"{t[{1}]}\\n\" 1"), "sxioonooxees n");
	CHECK_TEXT(styles("'a\\n{x}' end"), "ssssssss kkk");
	CHECK_TEXT(styles("#* a\nend *# var"), "ccccccccccc kkk");
	CHECK_TEXT(styles("\"\"\"a \"b\nend\"\"\" end"), "ssssssssssssss kkk");
	CHECK_TEXT(styles("\"open\nend"), "sssss kkk");
	CHECK_TEXT(styles("\"open {x\nend"), "ssssssxi kkk");
	CHECK_TEXT(styles("1.5e-3 a.b"), "nnnnnn ioi");
}

TEST_CASE("token scan: folds")
{
	CHECK_TEXT(levels("function f()\n\tvar x = 1\nend\nprint(1)"), "0+ 1 1 0");
	// Each branch folds separately; `end` goes with the last one.
	CHECK_TEXT(levels("if a then\n\tb()\nelsif c then\n\td()\nelse\n\te()\nend\nf()"), "0+ 1 0+ 1 0+ 1 1 0");
	CHECK_TEXT(levels("try\n\ta()\ncatch e\n\tb()\nfinally\n\tc()\nend"), "0+ 1 0+ 1 0+ 1 1");
	CHECK_TEXT(levels("repeat\n\ta()\nuntil b\nc()"), "0+ 1 1 0");
	CHECK_TEXT(levels("a(method = 1, end = 2, if = 3)\nb()"), "0 0"); // options named like keywords
	CHECK_TEXT(levels("for i = 1 to 3 do\n\twhile b do\n\t\tc()\n\tend\nend"), "0+ 1+ 2 2 1");
	// Nothing to fold on one line.
	CHECK_TEXT(levels("if a then b() end\nvar x = [y for y in z]\ndebug print(1)\noption debug"), "0 0 0 0");
	// A conditional expression in a counted comprehension has an `end`, unlike the filter.
	CHECK_TEXT(levels("var x = [y for y = if a then 1 else 2 end to if a then 3 else 4 end if y > 1]\ndebug print(1)"), "0 0");
	CHECK_TEXT(levels("debug\n\tprint(1)\nend\nx()"), "0+ 1 1 0");
	// Lists, function arguments, strings, comments.
	CHECK_TEXT(levels("var x = [\n\t1,\n\t2\n]\ny()"), "0+ 1 1 1 0");
	CHECK_TEXT(levels("apply(function(z)\n\treturn z\nend)\ny()"), "0+ 2 2 0");
	CHECK_TEXT(levels("var s = \"\"\"a\nb\nc\"\"\"\nd()"), "0+ 1 1 0");
	CHECK_TEXT(levels("#* a\nb *#\nd()"), "0+ 1 0");
	CHECK_TEXT(levels("# a\n# b\n# c\nd()\n# a\n# b\ne()"), "0+ 1 1 0 0 0 0");
	// Sections.
	CHECK_TEXT(levels("a()\n## One\nb()\nif c then\n\td()\nend\n## Two\n######\ne()"), "0 0+ 1 1+ 2 2 0+ 1 1");
	// Accessors: `get` and `set` are ordinary names elsewhere.
	CHECK_TEXT(levels("class C\n\tfield a as Integer\n\t\tget\n\t\t\treturn 1\n\t\tend\n\tend\n\tfield b = 2\nend\nget(1)"),
	           "0+ 1+ 2+ 3 3 2 1 1 0");
}

TEST_CASE("token scan: indentation")
{
	CHECK_TEXT(indents("function f()\nif a then\nb()\nelse\nc()\nend\nend\nd()"), "01212100");
	CHECK_TEXT(indents("apply(function(z)\nreturn z\nend)\ny()"), "0100");
	CHECK_TEXT(indents("var x = [\n1,\n[\n2\n]\n]\ny()"), "0112100");
	// A statement that goes on on the next line.
	CHECK_TEXT(indents("var x = a +\nb\nc()"), "010");
	CHECK_TEXT(indents("import m for *\nc()"), "00");
	CHECK_TEXT(indents("var s = \"\"\"a\nb\"\"\"\nd()"), "0v0");
	CHECK_TEXT(indents("while a and\nb do\nc()\nend"), "0110");
	CHECK_TEXT(indents("if a and\nb then\nc()\nend"), "0110");
}

TEST_CASE("token scan: the lines where a block starts")
{
	auto opens = [](const std::string &code, int line) {
		auto scan = scan_script(code);
		int n = scan.lines[size_t(line)].opens;
		return n < 0 ? -1 : int(scan.blocks[size_t(n)].kind);
	};
	CHECK(opens("if a then\n", 0) == int(BlockKind::If));
	CHECK(opens("if a\n", 0) == -1);
	CHECK(opens("if a and\nb then\n", 0) == -1);
	CHECK(opens("if a and\nb then\n", 1) == int(BlockKind::If));
	CHECK(opens("if a then\nelse\n", 1) == -1);
	CHECK(opens("if a then b() end\n", 0) == -1);
	CHECK(opens("function f(x)\n", 0) == int(BlockKind::Function));
	CHECK(opens("function f(x) as Integer\n", 0) == int(BlockKind::Function));
	CHECK(opens("function f(\nx)\n", 0) == int(BlockKind::Bracket));
	CHECK(opens("function f(\nx)\n", 1) == int(BlockKind::Function));
	CHECK(opens("while a and\nb do\n", 1) == int(BlockKind::Loop));
	CHECK(opens("class C is B\n", 0) == int(BlockKind::Class));
}

TEST_CASE("token scan: outline")
{
	CHECK_TEXT(outline("import maths, stats as st for mean, sd\n"
	                   "var count = 0\n"
	                   "local const LIMIT = 1\n"
	                   "## Helpers ----\n"
	                   "local function f(ref a as List, b = [1, 2]) as Integer\n"
	                   "\tvar hidden = 1\n"
	                   "\tfunction inner(\n"
	                   "\t\tx,\n"
	                   "\t\ty)\n"
	                   "\tend\n"
	                   "end\n"
	                   "function +(a as P, b as P)\n"
	                   "end\n"
	                   "class C is Base\n"
	                   "\tlocal field n as Integer = 0\n"
	                   "\tmethod bump(by)\n"
	                   "\tend\n"
	                   "end\n"
	                   "## Main\n"
	                   "if var y = f() then print(y) end\n"
	                   "apply(function(z) var inner = z; return inner end)\n"),
	           "import maths @1-1\n"
	           "import stats | as st @1-1\n"
	           "var count @2-2\n"
	           "local const LIMIT @3-3\n"
	           "section Helpers @4-18\n"
	           "  local function f | (ref a as List, b = [1, 2]) as Integer @5-11\n"
	           "    function inner | (x, y) @7-10\n"
	           "  function + | (a as P, b as P) @12-13\n"
	           "  class C | is Base @14-18\n"
	           "    local field n | as Integer @15-15\n"
	           "    method bump | (by) @16-17\n"
	           "section Main @19-22\n");
}

TEST_CASE("token scan: an unfinished block only affects itself")
{
	const std::string before = "function a()\n\tprint(1)\nend\n\nfunction b(x)\n";
	const std::string after = "\tfor i in x do\n\t\tprint(i)\n\tend\nend\n\nclass C\n\tmethod m()\n\tend\nend\n\nfunction d()\nend\n";
	auto names = [](const std::string &code) {
		std::string out;
		for (const auto &item : scan_script(code).outline)
			out += item.name + (item.parent >= 0 ? "< " : " ");
		return out;
	};
	for (const char *typed : {"", "\tif x\n", "\tif x then\n", "\tprint(x\n", "\tvar y = [1, 2\n", "\tx = \"abc\n",
	                          "\twhile true do\n", "\trepeat\n", "\ttry\n", "\tend\n", "\tx = f(function(z)\n", "\t)\n",
	                          "\tclass\n", "\tfunction\n", "\"a {x\n"})
	{
		auto text = names(before + typed + after);
		if (text != "a b C m< d ")
			phon_test::report_failure(__FILE__, __LINE__, typed, text.c_str());
	}

	// The unfinished block is the new one, not the one around it.
	auto scan = scan_script("function f()\n\tif a then\nend\ng()");
	REQUIRE(scan.blocks.size() >= 3); // the function, its parentheses, the `if`
	CHECK(!scan.balanced);
	CHECK(scan.blocks[0].closed && scan.blocks[0].end_line == 2);
	CHECK(scan.blocks[2].kind == BlockKind::If && !scan.blocks[2].closed);

	// Removing any line of a script leaves the functions that do not contain it in the outline.
	const std::string code = before + after;
	std::vector<std::string> lines;
	std::istringstream in(code);
	for (std::string l; std::getline(in, l);)
		lines.push_back(l);
	for (size_t skip = 0; skip < lines.size(); ++skip)
	{
		std::string text;
		for (size_t i = 0; i < lines.size(); ++i)
			if (i != skip)
				text += lines[i] + "\n";
		auto found = names(text);
		std::vector<std::pair<std::string, std::string>> all = {
		    {"function a()", "a "}, {"function b(x)", "b "}, {"class C", "C "}, {"function d()", "d "}};
		for (const auto &[line, name] : all)
			if (lines[skip] != line && (" " + found).find(" " + name) == std::string::npos)
				phon_test::report_failure(__FILE__, __LINE__, ("without line " + std::to_string(skip + 1)).c_str(),
				                          found.c_str());
	}
}
