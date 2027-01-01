// Phonometrica engine — the parser (design/design.md §12).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Recursive descent with Pratt-style precedence climbing for expressions
// (architecture §9.1). Drives the Scanner one token at a time with a single-token
// lookahead (`peek()`), and builds the AST (ast.hpp). Errors throw SyntaxError,
// unless the caller asks for all of them (the script editor): see `errors` below.
//
// A module parses to a top-level StatementList; the two-pass top-level treatment
// (design §11) is a lowering concern — the parser only produces the tree.

#ifndef PHON_COMPILE_PARSER_HPP
#define PHON_COMPILE_PARSER_HPP

#include <phon/engine/compile/ast.hpp>
#include <phon/engine/compile/scanner.hpp>
#include <phon/engine/compile/source.hpp>

#include <string>
#include <vector>

namespace phonometrica {

class Parser final
{
public:
	// Without `errors`, the first error is thrown. With it, parse() throws no SyntaxError: an error is added to the
	// list, and the parser goes on after the statement that contains it (or with the block, if the error is in the
	// first line of a loop, a function...).
	explicit Parser(const Source &source, std::vector<SyntaxError> *errors = nullptr);

	// Parse the whole source into a module-level StatementList. With a list of errors, the tree lacks the statements
	// that contain one, except for the names they declare.
	AutoAst parse();

	// With a list of errors: false if the end of a block is missing or unexpected. The blocks of the tree are then not
	// those that the author meant, and the scopes of the names are unknown.
	bool structure_ok() const noexcept { return m_structure_ok; }

	// With a list of errors: true if an `import` statement has a syntax error, so that the names it brings are unknown.
	bool import_lost() const noexcept { return m_import_lost; }

private:
	// --- recovery (only with a list of errors) ---
	// The state of the parser at the start of a statement or of the header of a block.
	struct Mark
	{
		Scanner::BlockContext context;
		int method_depth, loop_depth, finally_loops, conditionals;
		intptr_t line, column;
	};
	// Thrown when nothing sensible can follow (the end of a block is missing): ends parse().
	struct Abandoned {};
	// The kind of statements among which the parser goes on.
	enum class Level { Top, Class, Block };

	Mark mark() const;
	void restore(const Mark &m);
	void record(const SyntaxError &e);
	// An error after which the parser can go on as if nothing had happened: thrown without a list of errors.
	void soft_error(const std::string &message);
	void soft_error_at(intptr_t line, intptr_t col, intptr_t len, const std::string &message);
	// Go to the end of the line after an error of the scanner.
	void resync_line();
	// Go to the end of the statement (or of the header) that has an error.
	void skip_statement(const Mark &m, Level level);
	void skip_header(const Mark &m, Lexeme last);
	bool starts_statement(const Mark &m) const;
	// Run `parse`, which parses a statement and the separator after it. An error is recorded, and the rest of the
	// statement is skipped.
	template<class F>
	void recover(Level level, AstList *stmts, F &&parse);
	// The same for the header of a block, which ends with the keyword `last`, if any (`then`, `do`). Returns false if
	// it has an error. `outer`: see parse_parameters().
	template<class F>
	bool header(Lexeme last, F &&parse, Scanner::BlockContext *outer = nullptr);
	// The keyword that closes a block, which starts at `line`.
	void close_block(Lexeme l, const char *what, int line);

	// --- token stream (current + one lookahead) ---
	void advance();
	const Token &peek();
	bool check(Lexeme l) const noexcept { return m_tok.is(l); }
	bool accept(Lexeme l);                 // consume if current is `l`
	void expect(Lexeme l, const char *what);
	void skip_separators();                // newlines / semicolons
	void expect_end_of_statement();
	static bool is_block_terminator(Lexeme l) noexcept;

	[[noreturn]] void error(const std::string &message);
	[[noreturn]] void error_at(const Token &tok, const std::string &message);
	[[noreturn]] void error_at(intptr_t line, intptr_t col, intptr_t len, const std::string &message);

	template<class T, class... Args>
	AutoAst make(int line, int col, Args &&...args)
	{
		auto node = std::make_unique<T>(line, col, std::forward<Args>(args)...);
		node->end_line = m_end_line;
		node->end_column = m_end_column;
		return node;
	}

	// --- statements ---
	AutoAst parse_statement();
	AutoAst parse_block(bool scope);
	// The body of a function, a method or an accessor: the loops around it are not those of `break` and `continue` in it.
	AutoAst parse_function_body();
	AutoAst parse_finally_body();
	AutoAst parse_modified_declaration();
	AutoAst parse_declaration(DeclModifier modifier);
	AutoAst parse_function(DeclModifier modifier);
	AutoAst parse_class(DeclModifier modifier, bool is_ref);
	AutoAst parse_field();
	AutoAst parse_method();
	AutoAst parse_condition(const char *kw);
	// The condition and the keyword after it (`then`, `do`).
	AutoAst parse_condition_header(const char *kw, Lexeme last, const char *what);
	AutoAst parse_if_statement();
	AutoAst parse_while_statement();
	AutoAst parse_repeat_statement();
	AutoAst parse_for_statement();
	AutoAst parse_return_statement();
	AutoAst parse_try_statement();
	AutoAst parse_throw_statement();
	AutoAst parse_spawn();
	AutoAst parse_import_statement();
	AutoAst parse_expression_or_assignment();

	// --- parameters / arguments ---
	// With `outer`, the scanner starts a block (Scanner::enter_block) at the closing parenthesis, and the context to
	// give back to leave_block() is stored there.
	AstList parse_parameters(Scanner::BlockContext *outer = nullptr);
	AutoAst parse_parameter();
	void parse_call_arguments(AstList &args, AstList &options);

	// --- expressions (precedence climbing) ---
	AutoAst parse_expression();
	AutoAst parse_or();
	AutoAst parse_and();
	AutoAst parse_not();
	AutoAst parse_comparison();
	AutoAst parse_concat();
	AutoAst parse_additive();
	AutoAst parse_multiplicative();
	AutoAst parse_unary();
	AutoAst parse_power();
	AutoAst parse_postfix();
	AutoAst parse_primary();
	// `debug <stmt>` / `debug ... end`, and the chunk-head `option name [= bool]`.
	AutoAst parse_debug_statement();
	AutoAst parse_list_literal();
	// Called from parse_list_literal once `for` is seen, with the already-parsed
	// yield expression and the `[`'s position.
	AutoAst parse_list_comprehension_tail(int line, int col, AutoAst yield_expr);
	AutoAst parse_array_literal();
	AutoAst parse_brace_literal();
	AutoAst parse_anonymous_function();
	AutoAst parse_conditional_expression();
	AutoAst parse_cast_expression();
	AutoAst parse_lambda(Symbol param, int line, int col);
	AutoAst parse_index_element();

	// --- helpers ---
	AutoAst parse_type();
	Symbol parse_function_name();
	Symbol expect_identifier(const char *what);
	static bool is_assignment_op(Lexeme l) noexcept;
	static bool is_lvalue(const Ast *node) noexcept;

	Scanner m_scanner;
	Token m_tok;          // current token
	Token m_peek;         // lookahead (valid iff m_has_peek)
	bool m_has_peek = false;

	// Nesting depth of enclosing method bodies, so `this` outside a method errors.
	int m_method_depth = 0;
	// Nesting depth of enclosing loops, so break/continue outside a loop errors.
	int m_loop_depth = 0;
	// The loops around the innermost enclosing `finally` block of the function (their nesting depth), which `break` and
	// `continue` cannot reach from the block, or -1 outside of such a block. `return` always leaves the block.
	int m_finally_loops = -1;
	// Nesting depth of enclosing `if` expressions.
	int m_conditionals = 0;

	// The end of the last token consumed (separators excepted): that of the node that make() creates.
	int m_end_line = 0;
	int m_end_column = 0;

	// The first line of the first block whose end is not aligned with it: if the end of a block is missing, it is
	// probably that of this one (0: there is none).
	int m_suspect_line = 0;

	// --- recovery ---
	std::vector<SyntaxError> *m_errors;
	AutoAst m_salvaged;          // the declaration of the name of a variable whose initial value has an error
	bool m_scan_failed = false;  // the last error comes from the scanner: there is no current token
	bool m_text_lost = false;    // the end of the text was reached inside a string or a comment
	bool m_structure_ok = true;
	bool m_import_lost = false;
};

} // namespace phonometrica

#endif // PHON_COMPILE_PARSER_HPP
