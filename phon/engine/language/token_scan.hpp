// Phonometrica engine — the scan that the script editor works from.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A script is invalid most of the time while it is being typed, so what the editor shows of its structure cannot come
// from the parser, which stops at the first error. This scan never fails: it splits any text into coloured tokens,
// pairs the words that open and close a block (`function`…`end`, `repeat`…`until`, brackets), and derives from them
// the folds, the indentation and the outline of the script. If blocks are missing or superfluous, it relies on the
// indentation to limit the consequences to the unfinished part.
//
// The tokens are those of the compiler's Scanner (test_token_scan.cpp compares the two). The whole text is scanned each
// time: a script of 5,000 lines takes a few milliseconds. No code is compiled or run.

#ifndef PHON_LANGUAGE_TOKEN_SCAN_HPP
#define PHON_LANGUAGE_TOKEN_SCAN_HPP

#include <phon/engine/compile/token.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace phonometrica {

enum class ScanStyle : uint8_t
{
	Default,
	Comment,
	Section,       // a comment line that starts with `##`: the title of a section
	Keyword,
	Identifier,
	Number,
	String,        // the text of a string, with its quotes
	Escape,        // an escape sequence of a string
	Interpolation, // the braces around an expression in a string
	Operator       // operators and punctuation
};

// A run of characters with the same style. Lines and columns are counted from 0, positions in bytes. Only comments and
// the text of strings can span several lines.
struct ScanToken
{
	intptr_t pos = 0;
	intptr_t length = 0;
	int line = 0;
	int column = 0;
	ScanStyle style = ScanStyle::Default;
	Lexeme id = Lexeme::Unknown; // Unknown for comments and the parts of strings
	bool first = false;          // the first token of its line
};

enum class BlockKind : uint8_t
{
	Function, Method, Class, Field, Accessor, If, Loop, Repeat, Try, Debug, // closed by `end` (Repeat: `until`)
	Bracket
};

struct ScanBlock
{
	BlockKind kind = BlockKind::Function;
	char bracket = 0;    // the opening character of a Bracket
	int line = 0;        // the line of the word that opens it
	int first_line = 0;  // the line where its statement starts: that of `for` or `while` when `do` is on a later one
	int body_line = -1;  // the line where its introduction ends: `then` for `if`, `)` for a function; -1 if it is unfinished
	int end_line = 0;    // the line of the word that closes it or, if there is none, its last line
	bool closed = false;
};

struct ScanLine
{
	int level = 0;       // depth of the line, for folding
	bool header = false; // the following lines can be folded under it
	int indent = 0;      // number of indentation steps that the line should have
	int closes = -1;     // the block (an index) closed or continued (`else`, `catch`…) by the first word of the line
	int opens = -1;      // the innermost open block at the end of the line, if its body starts on the next one
	bool verbatim = false;  // starts inside a string or a comment: its indentation belongs to the text
	bool continued = false; // ends with an operator, so that the statement goes on on the next line
};

enum class OutlineKind : uint8_t
{
	Section, Function, Class, Method, Field, Variable, Constant, Import
};

struct OutlineItem
{
	OutlineKind kind = OutlineKind::Function;
	std::string name;
	std::string detail;   // the parameters of a function with their parentheses, the type of a field…
	int line = 0;
	int column = 0;       // of the name, in bytes
	int end_line = 0;     // the last line of the item (inclusive)
	int parent = -1;      // the item that contains it, or -1
	bool is_local = false;
};

struct TokenScan
{
	std::vector<ScanToken> tokens;
	std::vector<ScanBlock> blocks; // in the order in which they are opened
	std::vector<ScanLine> lines;   // at least one; a trailing newline adds an empty line
	std::vector<OutlineItem> outline;
	bool balanced = true;          // every block is closed and every `end` has a block
};

// Scan a script. Never throws on account of the text.
TokenScan scan_script(std::string_view text);

} // namespace phonometrica

#endif // PHON_LANGUAGE_TOKEN_SCAN_HPP
