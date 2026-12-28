// Phonometrica engine — tests of the lowering: scopes and jumps of the control flow, limits of the encoding.
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// The cases come from the audit of the scripting engine of December 2026 (dev/AUDIT-scripting-engine.md): each one
// failed before its fix. Those that concern the bytecode only compile the script, or read its listing: a wrong jump
// must not be executed.

#include "test_framework.hpp"

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/interpreter.hpp> // stringify

#include <string>

using namespace phonometrica;

namespace {

// The message of the error that compiling `code` raises, or an empty string if it compiles.
std::string compile_error(const std::string &code)
{
	try
	{
		(void) disassemble_source(String(code));
	}
	catch (const SyntaxError &e)
	{
		return e.what();
	}
	return std::string();
}

bool refused(const std::string &code, const char *needle)
{
	return compile_error(code).find(needle) != std::string::npos;
}

std::string run_text(const std::string &code)
{
	Variant v = do_string(String(code));
	String s = stringify(v.value());
	return std::string(s.data(), static_cast<size_t>(s.size()));
}

} // namespace

// --- finding 3: a loop of the enclosing function is not a loop of a nested function --------------------------------

TEST_CASE("lowering: break and continue do not reach a loop of the enclosing function")
{
	// The jump of the nested function was added to the loop of `outer` and patched in its code: the first instruction
	// of `outer` was rewritten.
	CHECK(refused("function outer()\n\twhile true do\n\t\tvar f = function()\n\t\t\tbreak\n\t\tend\n\t\tbreak\n\tend\nend\n",
	              "'break' outside of a loop"));
	CHECK(refused("function outer()\n\tfor i = 1 to 3 do\n\t\tvar f = function()\n\t\t\tcontinue\n\t\tend\n\tend\nend\n",
	              "'continue' outside of a loop"));
	// A named function, at the top level and inside another function.
	CHECK(refused("while true do\n\tfunction f()\n\t\tbreak\n\tend\n\tbreak\nend\n", "'break' outside of a loop"));
	CHECK(refused("function outer()\n\trepeat\n\t\tfunction inner()\n\t\t\tcontinue\n\t\tend\n\tuntil true\nend\n",
	              "'continue' outside of a loop"));
	CHECK(refused("for x in [1] do\n\tvar f = function()\n\t\tif true then\n\t\t\tbreak\n\t\tend\n\tend\nend\n",
	              "'break' outside of a loop"));
	// The error is that of the line of the keyword.
	try
	{
		(void) disassemble_source(String("while true do\n\tvar f = function()\n\t\tbreak\n\tend\n\tbreak\nend\n"));
		CHECK_MESSAGE(false, "a break of a nested function was accepted");
	}
	catch (const SyntaxError &e)
	{
		CHECK(e.line == 3);
	}

	// A loop of the nested function is one, and the loop around the function still has its own exits.
	CHECK(run_text("function outer()\n\tvar total = 0\n\tfor i = 1 to 5 do\n\t\tvar f = function(n)\n\t\t\tvar k = 0\n"
	                  "\t\t\twhile true do\n\t\t\t\tk += 1\n\t\t\t\tif k >= n then\n\t\t\t\t\tbreak\n\t\t\t\tend\n\t\t\tend\n"
	                  "\t\t\treturn k\n\t\tend\n\t\tif i == 2 then\n\t\t\tcontinue\n\t\tend\n\t\tif i == 4 then\n\t\t\tbreak\n\t\tend\n"
	                  "\t\ttotal += f(i)\n\tend\n\treturn total\nend\nouter()\n") == "4");
}
