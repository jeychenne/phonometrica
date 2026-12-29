// Phonometrica engine — tests of the lowering: scopes and jumps of the control flow, limits of the encoding.
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// The cases come from the audit of the scripting engine of December 2026 (dev/audit-ledger-engine.md, a working file
// kept outside the repository): each one failed before its fix. Those that concern the bytecode only compile the
// script, or read its listing: a wrong jump must not be executed.

#include "test_framework.hpp"

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/runtime/runtime.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/interpreter.hpp> // stringify

#include <string>

using namespace phonometrica;

// Whether the tests are built with AddressSanitizer or ThreadSanitizer (GCC and MSVC define a macro, Clang has a feature).
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define PHON_TEST_WITH_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define PHON_TEST_WITH_SANITIZER 1
#endif
#endif
#ifndef PHON_TEST_WITH_SANITIZER
#define PHON_TEST_WITH_SANITIZER 0
#endif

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

// The line of the error that compiling `code` raises, or 0.
intptr_t error_line(const std::string &code)
{
	try
	{
		(void) disassemble_source(String(code));
	}
	catch (const SyntaxError &e)
	{
		return e.line;
	}
	return 0;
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

// --- finding 1: `return`, `break` and `continue` cannot leave a finally block --------------------------------------

TEST_CASE("lowering: an exit cannot leave a finally block")
{
	const char *RETURN = "'return' cannot leave a 'finally' block";
	const char *BREAK = "'break' cannot leave a 'finally' block";
	const char *CONTINUE = "'continue' cannot leave a 'finally' block";

	// The case of the audit: the block asked for a copy of itself, until the function had no register left.
	CHECK(refused("function f()\n\ttry\n\t\treturn 1\n\tfinally\n\t\treturn 2\n\tend\nend\n", RETURN));
	CHECK(refused("while true do\n\ttry\n\t\tbreak\n\tfinally\n\t\tbreak\n\tend\nend\n", BREAK));
	CHECK(refused("for i = 1 to 3 do\n\ttry\n\t\tcontinue\n\tfinally\n\t\tcontinue\n\tend\nend\n", CONTINUE));

	// Whatever the body does, with a catch clause or not, with a value or not, in a function or not.
	CHECK(refused("function f()\n\ttry\n\t\tthrow Error(\"a\")\n\tfinally\n\t\treturn 2\n\tend\nend\n", RETURN));
	CHECK(refused("function f()\n\ttry\n\t\tprint(1)\n\tcatch e\n\t\tprint(2)\n\tfinally\n\t\treturn\n\tend\nend\n", RETURN));
	CHECK(refused("try\n\tprint(1)\nfinally\n\treturn\nend\n", RETURN));
	CHECK(refused("for x in [1, 2] do\n\ttry\n\t\tprint(x)\n\tfinally\n\t\tbreak\n\tend\nend\n", BREAK));
	CHECK(refused("repeat\n\ttry\n\t\tprint(1)\n\tfinally\n\t\tcontinue\n\tend\nuntil true\n", CONTINUE));
	CHECK(refused("class ExitP\n\tmethod to_string()\n\t\ttry\n\t\t\tprint(1)\n\t\tfinally\n\t\t\treturn \"a\"\n\t\tend\n\tend\nend\n", RETURN));

	// In the blocks inside the finally block: a condition, a loop (which a `return` leaves), each part of a `try`.
	CHECK(refused("while true do\n\ttry\n\t\tprint(1)\n\tfinally\n\t\tif 1 < 2 then\n\t\t\tbreak\n\t\tend\n\tend\nend\n", BREAK));
	CHECK(refused("function f()\n\ttry\n\t\tprint(1)\n\tfinally\n\t\twhile true do\n\t\t\treturn 1\n\t\tend\n\tend\nend\n", RETURN));
	for (const char *part : {"\t\t\treturn 1\n\t\tcatch e\n\t\t\tprint(2)\n\t\tfinally\n\t\t\tprint(3)\n",
	                         "\t\t\tprint(1)\n\t\tcatch e\n\t\t\treturn 2\n\t\tfinally\n\t\t\tprint(3)\n",
	                         "\t\t\tprint(1)\n\t\tcatch e\n\t\t\tprint(2)\n\t\tfinally\n\t\t\treturn 3\n"})
		CHECK(refused(std::string("function f()\n\ttry\n\t\tprint(0)\n\tfinally\n\t\ttry\n") + part + "\t\tend\n\tend\nend\n", RETURN));
	// A loop of the outer block is around the `try` of the inner one, whose own block cannot leave it.
	CHECK(refused("try\n\tprint(1)\nfinally\n\twhile true do\n\t\ttry\n\t\t\tprint(2)\n\t\tfinally\n\t\t\tbreak\n\t\tend\n\tend\nend\n", BREAK));
	// The rule is back after an inner block, a loop and a function.
	CHECK(refused("while true do\n\ttry\n\t\tprint(1)\n\tfinally\n\t\ttry\n\t\t\tprint(2)\n\t\tfinally\n\t\t\tprint(3)\n\t\tend\n"
	              "\t\tbreak\n\tend\nend\n", BREAK));
	CHECK(refused("while true do\n\ttry\n\t\tprint(1)\n\tfinally\n\t\tfor i = 1 to 2 do\n\t\t\tbreak\n\t\tend\n\t\tcontinue\n\tend\nend\n", CONTINUE));
	CHECK(refused("function f()\n\ttry\n\t\tprint(1)\n\tfinally\n\t\tvar g = function()\n\t\t\treturn 1\n\t\tend\n\t\treturn g()\n\tend\nend\n", RETURN));
	// A function defined in the block has a rule of its own.
	CHECK(refused("try\n\tprint(1)\nfinally\n\tvar g = function()\n\t\ttry\n\t\t\tprint(2)\n\t\tfinally\n\t\t\treturn 1\n\t\tend\n\tend\nend\n", RETURN));

	// The error is that of the line of the keyword.
	CHECK(error_line("function f()\n\ttry\n\t\treturn 1\n\tfinally\n\t\tprint(1)\n\t\treturn 2\n\tend\nend\n") == 6);
	CHECK(error_line("while true do\n\ttry\n\t\tbreak\n\tfinally\n\t\tbreak\n\tend\nend\n") == 5);

	// Without a loop, there is nothing to leave.
	CHECK(refused("try\n\tprint(1)\nfinally\n\tbreak\nend\n", "'break' outside of a loop"));
	CHECK(refused("while true do\n\ttry\n\t\tprint(1)\n\tfinally\n\t\tvar g = function()\n\t\t\tcontinue\n\t\tend\n\tend\nend\n",
	              "'continue' outside of a loop"));

	// The exits of the body, of a catch clause and of the code after the `try` are allowed, in a function defined in the
	// block as well. (Those of the loops and the functions inside the block are in scripts/test_control_flow.phon.)
	CHECK(compile_error("function f()\n\twhile true do\n\t\ttry\n\t\t\tif 1 < 2 then\n\t\t\t\tbreak\n\t\t\tend\n\t\t\tcontinue\n\t\tcatch e\n"
	                       "\t\t\treturn 1\n\t\tfinally\n\t\t\tprint(1)\n\t\tend\n\t\tif 1 < 2 then\n\t\t\tcontinue\n\t\tend\n\t\tbreak\n\tend\n\treturn 2\nend\n") == "");
	CHECK(compile_error("try\n\tprint(1)\nfinally\n\tvar g = function()\n\t\twhile true do\n\t\t\ttry\n\t\t\t\tbreak\n\t\t\tcatch e\n\t\t\t\treturn 1\n"
	                       "\t\t\tfinally\n\t\t\t\tprint(2)\n\t\t\tend\n\t\tend\n\t\treturn 2\n\tend\nend\n") == "");
}

// --- finding 4: operands that do not fit their field ----------------------------------------------------------------

namespace {

std::string repeat(const std::string &line, int n)
{
	std::string s;
	s.reserve(line.size() * static_cast<size_t>(n));
	for (int i = 0; i < n; ++i)
		s += line;
	return s;
}

// `if c then` jumps forward over `n` instructions when `c` is false (each `x = 1` is one LOADI).
std::string forward_jump(int n)
{
	return "function f(c)\n\tvar x = 0\n\tif c then\n" + repeat("\t\tx = 1\n", n) + "\tend\n\treturn x\nend\n";
}

// The loop jumps back over `n + 6` instructions: 3 for its condition, `n`, 2 for the counter, and the jump itself.
std::string backward_jump(int n)
{
	return "function f()\n\tvar x = 0\n\tvar i = 0\n\twhile i < 2 do\n" + repeat("\t\tx = 1\n", n) +
	       "\t\ti = i + 1\n\tend\n\treturn i\nend\n";
}

// A function with `n` different constants.
std::string constants(int n)
{
	std::string s = "function f()\n\tvar x = 0.5\n";
	for (int i = 1; i < n; ++i)
		s += "\tx = " + std::to_string(i) + ".5\n";
	return s + "\treturn x\nend\n";
}

} // namespace

TEST_CASE("lowering: a jump that does not fit in 16 bits is refused")
{
	// The distance was reduced to 16 bits without a check: +32768 was read as -32768, and the function jumped out of
	// its code.
	const char *too_long = "this block is too long";

	// Forward: +32767 is the longest jump.
	const std::string longest = forward_jump(32767);
	CHECK(compile_error(longest).empty());
	CHECK(disassemble_source(String(longest)).find(" 32767 ") != std::string::npos);
	CHECK(run_text(longest + "[f(false), f(true)]\n") == "[0, 1]");
	CHECK(refused(forward_jump(32768), too_long));
	CHECK(error_line(forward_jump(32768)) == 3); // the line of the `if`
	CHECK(refused(forward_jump(40000), too_long));

	// Backward: -32768 is the longest jump.
	const std::string back = backward_jump(32762);
	CHECK(compile_error(back).empty());
	CHECK(disassemble_source(String(back)).find(" -32768 ") != std::string::npos);
	CHECK(run_text(back + "f()\n") == "2");
	CHECK(refused(backward_jump(32763), too_long));
	CHECK(error_line(backward_jump(32763)) == 4); // the line of the `while`

	// The jumps that are written after their instruction: the start of a counted loop, the handler of a `try`, and the
	// exits of a loop.
	CHECK(refused("function f()\n\tvar x = 0\n\tfor i = 1 to 2 do\n" + repeat("\t\tx = 1\n", 32770) + "\tend\nend\n", too_long));
	CHECK(refused("function f()\n\tvar x = 0\n\ttry\n" + repeat("\t\tx = 1\n", 32770) + "\tcatch e\n\t\tx = 2\n\tend\nend\n", too_long));
	CHECK(refused("function f()\n\tvar x = 0\n\trepeat\n\t\tif x == 0 then\n\t\t\tcontinue\n\t\tend\n" + repeat("\t\tx = 1\n", 32770) +
	              "\tuntil true\nend\n", too_long));
	CHECK(refused("function f()\n\tvar x = 0\n\tfor v in [1] do\n\t\tif x == 0 then\n\t\t\tbreak\n\t\tend\n" + repeat("\t\tx = 1\n", 32770) +
	              "\tend\nend\n", too_long));
	// A function of the same length without a long jump is not limited.
	CHECK(compile_error("function f()\n\tvar x = 0\n" + repeat("\tx = 1\n", 70000) + "\treturn x\nend\n").empty());
}

TEST_CASE("lowering: a constant whose index does not fit in 16 bits is refused")
{
	// The 65537th constant took the index 0: `x = 65535.5` loaded 0.5.
	const std::string full = constants(65536);
	CHECK(compile_error(full).empty());
	CHECK(run_text(full + "f()\n") == "65535.5");
	CHECK(refused(constants(65537), "too many constants"));
	CHECK(error_line(constants(65537)) == 65538); // the line of the constant that does not fit
	// A text is a constant of its own each time it is written.
	CHECK(refused("function f()\n\tvar s = \"\"\n" + repeat("\ts = \"a\"\n", 65537) + "\treturn s\nend\n", "too many constants"));
}

TEST_CASE("lowering: a function cannot use more than 256 variables of the functions around it")
{
	// The index of a captured variable has 8 bits: the 257th one was read as the first.
	auto script = [](int n, int m) {
		std::string s = "function outer()\n";
		for (int i = 1; i <= n; ++i)
			s += "\tvar a" + std::to_string(i) + " = " + std::to_string(i) + "\n";
		s += "\tvar mid = function()\n";
		for (int j = 1; j <= m; ++j)
			s += "\t\tvar b" + std::to_string(j) + " = " + std::to_string(1000 + j) + "\n";
		s += "\t\tvar inner = function()\n\t\t\tvar s = 0\n";
		for (int i = 1; i <= n; ++i)
			s += "\t\t\ts = s + a" + std::to_string(i) + "\n";
		for (int j = 1; j <= m; ++j)
			s += "\t\t\ts = s + b" + std::to_string(j) + "\n";
		return s + "\t\t\treturn s\n\t\tend\n\t\treturn inner()\n\tend\n\treturn mid()\nend\n";
	};
	CHECK(run_text(script(128, 128) + "outer()\n") == "144512"); // 256 variables: the sum of all of them
	CHECK(refused(script(129, 128), "too many variables of the functions around it"));
}

// --- finding 11: the number of axes of a part of an Array ------------------------------------------------------------

TEST_CASE("lowering: a part of an Array cannot have more than 8 axes, read or written")
{
	// The read had no limit: with 33 axes, the bit of the last one was shifted out of a 32-bit mask.
	auto axes = [](int n) {
		std::string s = ":";
		for (int i = 1; i < n; ++i)
			s += ", 1";
		return s;
	};
	const char *too_many = "an Array cannot have so many dimensions";
	CHECK(compile_error("var m = zeros(2, 2)\nvar v = m[" + axes(8) + "]\n").empty()); // refused when it runs: m has 2 axes
	CHECK(refused("var m = zeros(2, 2)\nvar v = m[" + axes(9) + "]\n", too_many));
	CHECK(refused("var m = zeros(2, 2)\nvar v = m[" + axes(33) + "]\n", too_many));
	CHECK(refused("var m = zeros(2, 2)\nm[" + axes(9) + "] = 0\n", too_many));
	CHECK(refused("var m = zeros(2, 2)\nm[" + axes(9) + "] += 1\n", too_many));
	CHECK(error_line("var m = zeros(2, 2)\nvar v = m[" + axes(33) + "]\n") == 2);
}

// --- finding 5: an Array that cannot be allocated ---------------------------------------------------------------------

TEST_CASE("arrays: a size that cannot be allocated is an error of the script")
{
	// The number of values is checked before the buffer is made (test_array.phon has the sizes that do not fit). A
	// size that fits but that the system refuses ended the process: it is an error that the script can catch.
	const char *code = "var message = \"\"\ntry\n\tvar a = zeros(100000000000000)\ncatch e\n\tmessage = e.message\nend\nmessage\n";
#if PHON_TEST_WITH_SANITIZER
	(void) code; // the allocator of a sanitizer stops the process instead of returning null
#else
	CHECK(run_text(code) == "[Runtime error] not enough memory for an Array of 100000000000000 values");
#endif
}

// --- finding 10, N01, N04: a name is not in scope in its own first value --------------------------------------------

TEST_CASE("lowering: the first value of a variable does not see the variable")
{
	// The name was declared before its first value was lowered: without an outer variable of this name, the value was
	// read from the register of the new variable (whatever was left there) instead of being an undeclared name.
	const char *undeclared = "undeclared name";
	CHECK(refused("function f()\n\tvar c = c\n\treturn c\nend\n", "undeclared name 'c'"));
	CHECK(refused("function f()\n\tif var m = m then\n\t\treturn m\n\tend\nend\n", "undeclared name 'm'"));
	CHECK(refused("function f()\n\twhile var m = m do\n\t\treturn m\n\tend\nend\n", "undeclared name 'm'"));
	CHECK(refused("function f()\n\tvar g = [function() return 1 end, g]\nend\n", undeclared));
	CHECK(error_line("function f()\n\tvar a = 1\n\tvar c = c\nend\n") == 3);
	// A function is in scope in its own body, and a variable of the script in its own first value (it exists from
	// the start of the script).
	CHECK(compile_error("function f()\n\tvar g = function(n)\n\t\treturn g(n)\n\tend\nend\n").empty());
	CHECK(compile_error("var y = y\n").empty());
	// The default value of an option sees the parameters and the options before it, not the option itself or the next
	// ones, which may not have a value yet (their register held the mark of an option that was not given).
	CHECK(compile_error("function f(a, b = a)\n\treturn b\nend\n").empty());
	CHECK(refused("function f(a = b, b = 2)\n\treturn a\nend\n", "undeclared name 'b'"));
	CHECK(refused("function f(a = a)\n\treturn a\nend\n", "undeclared name 'a'"));
}

// --- finding 21: the pool of constants of a large function ------------------------------------------------------------

TEST_CASE("lowering: a constant that is written again has the index of the first one, in a pool of any size")
{
	// Beyond a few constants, the lowerer finds them in a table instead of reading the whole pool: same bits, same index.
	// 300 assignments of 60 different numbers, then of 60 different texts (a text is a constant of its own each time).
	std::string numbers = "function f()\n\tvar x = 0\n";
	for (int i = 0; i < 300; ++i)
		numbers += "\tx = x + " + std::to_string(i % 60) + ".5\n";
	numbers += "\treturn x\nend\n";
	const std::string listing = disassemble_source(String(numbers));
	CHECK(listing.find("consts=60\n") != std::string::npos);
	CHECK(listing.find("consts=61") == std::string::npos);
	CHECK(run_text(numbers + "f()\n") == "9000"); // 5 times the sum of 0.5 to 59.5

	std::string texts = "function g()\n\tvar s = \"\"\n";
	for (int i = 0; i < 300; ++i)
		texts += "\ts = \"t" + std::to_string(i % 60) + "\"\n";
	texts += "\treturn s\nend\n";
	CHECK(disassemble_source(String(texts)).find("consts=301\n") != std::string::npos);

	// The first and the last use of a constant load the same index, with 100 other constants between them; two numbers
	// that are equal but not written with the same bits (an Integer and a Float) are two constants.
	std::string far = "function h()\n\tvar x = 123456.75\n";
	for (int i = 0; i < 100; ++i)
		far += "\tx = " + std::to_string(1000 + i) + ".125\n";
	far += "\tx = 123456.75\n\tx = 70000\n\tx = 70000.0\n\tx = 70000\n\treturn x\nend\n";
	const std::string far_listing = disassemble_source(String(far));
	CHECK(far_listing.find("consts=103\n") != std::string::npos); // 123456.75, 100 numbers, 70000 and 70000.0
	const std::string first = "LOADK      0 0 "; // the first constant of the pool, loaded in the variable
	const size_t at = far_listing.find(first);
	CHECK(at != std::string::npos);
	CHECK(far_listing.find(first, at + 1) != std::string::npos);
	CHECK(run_text(far + "h()\n") == "70000");
}
