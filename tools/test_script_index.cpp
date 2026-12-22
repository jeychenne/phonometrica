/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 02/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the script editor's symbol index (phon/gui/script_index.hpp): declared names, their       *
 * positions for go-to-definition, call-tip signatures, and syntax errors for the live squiggle.                       *
 *                                                                                                                     *
 * Usage: test_script_index                                                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <string>

#include <phon/engine/runtime/bootstrap.hpp>
#include <phon/gui/script_index.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) {
		++g_failures;
	}
}

static std::string str(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

static ScriptIndex index_of(const std::string &code)
{
	return index_script(String(code.data(), intptr_t(code.size())));
}

// The first declaration of `name`, checked for kind and position (1-based line, 0-based byte column).
static void check_symbol(const ScriptIndex &idx, const char *name, SymbolKind kind, int line, int column)
{
	auto sym = idx.find(String(name));
	std::string what = std::string("symbol '") + name + "'";
	if (!sym) {
		check(false, what + " is indexed");
		return;
	}
	check(sym->kind == kind && sym->line == line && sym->column == column,
	      what + " at " + std::to_string(line) + ":" + std::to_string(column) +
	      " (got " + std::to_string(sym->line) + ":" + std::to_string(sym->column) + ")");
}

static std::string signature_of(const ScriptIndex &idx, const char *name)
{
	auto sym = idx.find(String(name));
	return sym ? str(sym->signature) : std::string("<missing>");
}

int main()
{
	bootstrap();

	// ── Declarations and their positions ─────────────────────────────────────────────

	{
		auto idx = index_of(
			"var count = 0\n"                                          // 1
			"local var hidden = 1\n"                                   // 2
			"const LIMIT = 10\n"                                       // 3
			"function compute(ref values as List, mode as String)\n"   // 4
			"    var total = 0\n"                                      // 5
			"    for i = 1 to 10 do\n"                                 // 6
			"        total += i\n"                                     // 7
			"    end\n"                                                // 8
			"    for k, v in values do\n"                              // 9
			"        print(k)\n"                                       // 10
			"    end\n"                                                // 11
			"    return total\n"                                       // 12
			"end\n"                                                    // 13
			"class Counter\n"                                          // 14
			"    field n as Integer = 0\n"                             // 15
			"    method bump(by as Integer)\n"                         // 16
			"        this.n += by\n"                                   // 17
			"    end\n"                                                // 18
			"end\n"                                                    // 19
			"var xs = [x * 2 for x in [1, 2, 3]]\n"                    // 20
			"try\n"                                                    // 21
			"    var y = 1\n"                                          // 22
			"catch err\n"                                              // 23
			"    print(err)\n"                                         // 24
			"end\n"                                                    // 25
			"import maths as m for mean\n"                             // 26
			"if true then\n"                                           // 27
			"    function nested() return 1 end\n"                     // 28
			"end\n"                                                    // 29
			"apply(function(z) var inner = z; return inner end)\n");    // 30

		check(!idx.has_error, "valid script parses without error");
		check_symbol(idx, "count", SymbolKind::Variable, 1, 4);
		check_symbol(idx, "hidden", SymbolKind::Variable, 2, 10);
		check_symbol(idx, "LIMIT", SymbolKind::Variable, 3, 6);
		check_symbol(idx, "compute", SymbolKind::Function, 4, 9);
		check_symbol(idx, "values", SymbolKind::Parameter, 4, 21);
		check_symbol(idx, "mode", SymbolKind::Parameter, 4, 37);
		check_symbol(idx, "total", SymbolKind::Variable, 5, 8);
		check_symbol(idx, "i", SymbolKind::Variable, 6, 8);
		check_symbol(idx, "k", SymbolKind::Variable, 9, 8);
		check_symbol(idx, "v", SymbolKind::Variable, 9, 11);
		check_symbol(idx, "Counter", SymbolKind::Class, 14, 6);
		check_symbol(idx, "n", SymbolKind::Field, 15, 10);
		check_symbol(idx, "bump", SymbolKind::Method, 16, 11);
		check_symbol(idx, "by", SymbolKind::Parameter, 16, 16);
		check_symbol(idx, "xs", SymbolKind::Variable, 20, 4);
		check_symbol(idx, "x", SymbolKind::Variable, 20, 20);   // the loop variable, not the yield's `x`
		check_symbol(idx, "y", SymbolKind::Variable, 22, 8);
		check_symbol(idx, "err", SymbolKind::Variable, 23, 6);
		check_symbol(idx, "m", SymbolKind::Variable, 26, 16);
		check_symbol(idx, "mean", SymbolKind::Variable, 26, 22);
		check_symbol(idx, "nested", SymbolKind::Function, 28, 13);
		check_symbol(idx, "z", SymbolKind::Parameter, 30, 15);
		check_symbol(idx, "inner", SymbolKind::Variable, 30, 22);

		check(signature_of(idx, "compute") == "compute(ref values as List, mode as String)",
		      "function signature: " + signature_of(idx, "compute"));
		check(signature_of(idx, "bump") == "bump(by as Integer)", "method signature: " + signature_of(idx, "bump"));
		check(signature_of(idx, "count").empty(), "variables have no signature");
		check(idx.find(String("print")) == nullptr, "names that are only used are not indexed");
	}

	// ── Parameter kinds, operators, columns in bytes ─────────────────────────────────

	{
		auto idx = index_of(
			"function f(first, rest as List..., sep as String = \", \")\n"
			"end\n"
			"function +(a as Point, b as Point)\n"
			"end\n"
			"var s = \"\xC3\xA9t\xC3\xA9\"; var after = 1\n");

		check(!idx.has_error, "variadic, options and operators parse");
		check(signature_of(idx, "f") == "f(first, rest as List..., sep as String = …)",
		      "variadic and option parameters: " + signature_of(idx, "f"));
		check(idx.find(String("+")) == nullptr, "operator overloads are not completion candidates");
		check_symbol(idx, "a", SymbolKind::Parameter, 3, 11);
		// "été" is 5 bytes: columns are byte offsets, as Scintilla expects.
		check_symbol(idx, "after", SymbolKind::Variable, 5, 21);
	}

	// ── Repeated names ───────────────────────────────────────────────────────────────

	{
		auto idx = index_of("var a = 1\nfunction g(a)\nend\n");
		check(idx.size() == 3, "every declaration is indexed (" + std::to_string(idx.size()) + " symbols)");
		check(idx.distinct_names().size() == 2, "distinct names are listed once");
		check_symbol(idx, "a", SymbolKind::Variable, 1, 4);    // find() returns the first declaration
	}

	// ── Syntax errors ────────────────────────────────────────────────────────────────

	{
		auto idx = index_of("var ok = 1\nprint(ok\nvar later = 2\n");
		check(idx.has_error, "unclosed call is a syntax error");
		check(idx.error_line == 3, "error line (got " + std::to_string(idx.error_line) + ")");
		check(idx.error_column >= 0 && idx.error_length > 0, "error has a column and a length");
		auto msg = str(idx.error_message);
		check(msg.rfind("Syntax error: ", 0) == 0 && msg.find('\n') == std::string::npos,
		      "error message is one line: " + msg);
		check(idx.complete && idx.find(String("ok")) && idx.find(String("later")), "the symbols around an error are kept");
	}

	{
		auto idx = index_of("function f()\n\tif a then\nend\nvar b = 1\n");
		check(idx.has_error && !idx.complete && idx.empty(), "no symbols if the end of a block is missing");
	}

	{
		auto idx = index_of("function broken(\n");
		check(idx.has_error && idx.error_line >= 1, "truncated function header is a syntax error");
	}

	{
		auto idx = index_of("");
		check(!idx.has_error && idx.empty(), "empty script: no error, no symbols");
	}

	if (g_failures > 0) {
		std::printf("\n%d check(s) FAILED\n", g_failures);
		return 1;
	}
	std::printf("\nAll checks passed\n");
	return 0;
}
