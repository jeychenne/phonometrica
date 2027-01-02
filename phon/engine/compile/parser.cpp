// Phonometrica engine — the parser. See header.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/compile/parser.hpp>

#include <phon/engine/types/atom.hpp>
#include <phon/third_party/fast_float/fast_float.h>

#include <algorithm>
#include <charconv>
#include <string>

namespace phonometrica {

namespace {

// Strip '_' digit separators from a numeric literal's spelling.
std::string strip_underscores(Substring s)
{
	std::string out;
	out.reserve(s.size());
	for (char c : s)
		if (c != '_')
			out.push_back(c);
	return out;
}

bool is_overloadable_operator(Lexeme l) noexcept
{
	switch (l)
	{
	case Lexeme::Plus:
	case Lexeme::Minus:
	case Lexeme::Star:
	case Lexeme::Slash:
	case Lexeme::Caret:
	case Lexeme::Concat:
	case Lexeme::Div:
	case Lexeme::Mod:
	case Lexeme::Eq:
	case Lexeme::NotEq:
	case Lexeme::Less:
	case Lexeme::LessEq:
	case Lexeme::Greater:
	case Lexeme::GreaterEq:
		return true;
	default:
		return false;
	}
}

} // namespace

Parser::Parser(const Source &source, std::vector<SyntaxError> *errors) : m_scanner(source), m_errors(errors) {}

// ---------------------------------------------------------------------------
// Token stream
// ---------------------------------------------------------------------------

void Parser::advance()
{
	if (!m_tok.is_separator())
	{
		m_end_line = static_cast<int>(m_tok.end_line);
		m_end_column = static_cast<int>(m_tok.end_column);
	}
	if (m_has_peek)
	{
		m_tok = std::move(m_peek);
		m_has_peek = false;
	}
	else
	{
		m_scan_failed = true; // until next() returns
		m_tok = m_scanner.next();
		m_scan_failed = false;
	}
}

const Token &Parser::peek()
{
	if (!m_has_peek)
	{
		m_scan_failed = true;
		m_peek = m_scanner.next();
		m_scan_failed = false;
		m_has_peek = true;
	}
	return m_peek;
}

bool Parser::accept(Lexeme l)
{
	if (m_tok.is(l))
	{
		advance();
		return true;
	}
	return false;
}

void Parser::expect(Lexeme l, const char *what)
{
	if (!m_tok.is(l))
		error(std::string("expected ") + what + ", but got " + std::string(m_tok.describe().view()));
	advance();
}

Symbol Parser::expect_identifier(const char *what)
{
	if (!m_tok.is(Lexeme::Identifier))
		error(std::string("expected ") + what + ", but got " + std::string(m_tok.describe().view()));
	Symbol s = intern(m_tok.spelling.view());
	advance();
	return s;
}

void Parser::skip_separators()
{
	while (m_tok.is(Lexeme::Newline) || m_tok.is(Lexeme::Semicolon))
	{
		if (!m_errors)
		{
			advance();
			continue;
		}
		// The first token of the next line can be invalid.
		try
		{
			advance();
		}
		catch (const SyntaxError &e)
		{
			record(e);
			resync_line();
		}
	}
}

bool Parser::is_block_terminator(Lexeme l) noexcept
{
	switch (l)
	{
	case Lexeme::End:
	case Lexeme::Else:
	case Lexeme::Elsif:
	case Lexeme::Until:
	case Lexeme::Catch:
	case Lexeme::Finally:
	case Lexeme::Eot:
		return true;
	default:
		return false;
	}
}

void Parser::expect_end_of_statement()
{
	if (m_tok.is(Lexeme::Newline) || m_tok.is(Lexeme::Semicolon))
	{
		skip_separators();
		return;
	}
	if (is_block_terminator(m_tok.id))
		return; // the enclosing block will consume it
	error("expected the end of the statement (a newline or ';')");
}

void Parser::error(const std::string &message)
{
	error_at(m_tok, message);
}

void Parser::error_at(const Token &tok, const std::string &message)
{
	intptr_t len = tok.spelling.empty() ? 1 : tok.spelling.size();
	error_at(tok.line, tok.column, len, message);
}

void Parser::error_at(intptr_t line, intptr_t col, intptr_t len, const std::string &message)
{
	const Source &src = m_scanner.source();
	std::string full = "[Syntax error] File \"";
	full += src.name();
	full += "\" at line ";
	full += std::to_string(line);
	full += '\n';
	full += src.caret(line, col, len);
	full += '\n';
	full += message;
	throw SyntaxError(std::move(full), line, col, len, src.file());
}

// ---------------------------------------------------------------------------
// Recovery
// ---------------------------------------------------------------------------

Parser::Mark Parser::mark() const
{
	return { m_scanner.block_context(), m_method_depth, m_loop_depth, m_finally_loops, m_conditionals, m_tok.line, m_tok.column };
}

void Parser::restore(const Mark &m)
{
	m_method_depth = m.method_depth;
	m_loop_depth = m.loop_depth;
	m_finally_loops = m.finally_loops;
	m_conditionals = m.conditionals;
	m_scanner.leave_block(m.context);
}

void Parser::record(const SyntaxError &e)
{
	// The rest of the text is inside a string or a comment that is not closed: this is the only error to report.
	if (m_text_lost)
		return;
	if (!m_errors->empty() && m_errors->back().line == e.line && m_errors->back().column == e.column)
		return;
	m_errors->push_back(e);
}

void Parser::soft_error(const std::string &message)
{
	soft_error_at(m_tok.line, m_tok.column, m_tok.spelling.empty() ? 1 : m_tok.spelling.size(), message);
}

void Parser::soft_error_at(intptr_t line, intptr_t col, intptr_t len, const std::string &message)
{
	if (!m_errors)
		error_at(line, col, len, message);
	try
	{
		error_at(line, col, len, message);
	}
	catch (const SyntaxError &e)
	{
		record(e);
	}
}

void Parser::resync_line()
{
	m_scanner.skip_line();
	m_has_peek = false;
	m_scan_failed = false;
	m_tok = m_scanner.next(); // a newline or the end of the text: this cannot fail
	if (m_tok.is(Lexeme::Eot) && !m_errors->empty() && m_tok.line > m_errors->back().line)
	{
		m_text_lost = true;
		m_structure_ok = false;
	}
}

bool Parser::starts_statement(const Mark &m) const
{
	// The error is on a token that begins a line below the statement: a bracket was not closed, most likely, and the
	// statement ended above. A keyword of a statement leaves no doubt. For another token, look at the indentation.
	if (m_tok.line <= m.line || m_tok.line <= m_end_line)
		return false;
	switch (m_tok.id)
	{
	case Lexeme::Var:
	case Lexeme::Const:
	case Lexeme::Local:
	case Lexeme::Global:
	case Lexeme::Class:
	case Lexeme::While:
	case Lexeme::Repeat:
	case Lexeme::Return:
	case Lexeme::Break:
	case Lexeme::Continue:
	case Lexeme::Try:
	case Lexeme::Throw:
	case Lexeme::Import:
	case Lexeme::Debug:
	case Lexeme::Field:
	case Lexeme::Method:
		return true;
	case Lexeme::Identifier:
	case Lexeme::This:
	case Lexeme::If:
	case Lexeme::For:
	case Lexeme::Function:
		return m_tok.column <= m.column;
	default:
		return false;
	}
}

void Parser::skip_statement(const Mark &m, Level level)
{
	int conditionals = m_conditionals - m.conditionals; // `if` expressions whose `end` belongs to the statement
	restore(m);
	if (m_scan_failed || m_scanner.in_interpolation())
	{
		resync_line();
		return;
	}

	for (;;)
	{
		if (starts_statement(m))
		{
			restore(m); // the brackets that are not closed
			return;
		}
		try
		{
			switch (m_tok.id)
			{
			case Lexeme::Eot:
			case Lexeme::Newline:
				return;
			case Lexeme::If:
				++conditionals;
				advance();
				break;
			case Lexeme::Else:
			case Lexeme::Elsif:
			case Lexeme::End:
				if (conditionals > 0)
				{
					if (m_tok.is(Lexeme::End))
						--conditionals;
					advance();
					break;
				}
				if (level == Level::Block || (level == Level::Class && m_tok.is(Lexeme::End)))
					return;
				m_structure_ok = false;
				advance();
				break;
			case Lexeme::Until:
			case Lexeme::Catch:
			case Lexeme::Finally:
				if (level == Level::Block)
					return;
				m_structure_ok = false;
				advance();
				break;
			case Lexeme::Function:
				// An anonymous function: its lines belong to the statement.
				if (peek().is(Lexeme::LParen))
					parse_anonymous_function();
				else
					advance();
				break;
			default:
				advance();
			}
		}
		catch (const SyntaxError &)
		{
			// Only the first error of a statement is reported.
			if (!m_scan_failed)
				continue;
			restore(m);
			resync_line();
			return;
		}
	}
}

void Parser::skip_header(const Mark &m, Lexeme last)
{
	restore(m);
	if (m_scan_failed || m_scanner.in_interpolation())
	{
		resync_line();
		return;
	}
	if (starts_statement(m))
		return;
	try
	{
		while (!m_tok.is(Lexeme::Newline) && !is_block_terminator(m_tok.id))
		{
			bool found = m_tok.is(last);
			advance();
			if (found)
				return;
		}
	}
	catch (const SyntaxError &)
	{
		restore(m);
		resync_line();
	}
}

template<class F>
void Parser::recover(Level level, AstList *stmts, F &&parse)
{
	if (!m_errors)
	{
		parse();
		return;
	}
	const Mark m = mark();
	const bool import = m_tok.is(Lexeme::Import);
	m_salvaged.reset();
	try
	{
		parse();
	}
	catch (const SyntaxError &e)
	{
		record(e);
		m_import_lost = m_import_lost || import;
		if (m_salvaged && stmts)
			stmts->push_back(std::move(m_salvaged));
		m_salvaged.reset();
		skip_statement(m, level);
		skip_separators();
	}
}

template<class F>
bool Parser::header(Lexeme last, F &&parse, Scanner::BlockContext *outer)
{
	if (!m_errors)
	{
		parse();
		return true;
	}
	const Mark m = mark();
	m_salvaged.reset();
	try
	{
		parse();
		return true;
	}
	catch (const SyntaxError &e)
	{
		record(e);
		skip_header(m, last);
		if (outer)
			*outer = m_scanner.enter_block();
		return false;
	}
}

void Parser::close_block(Lexeme l, const char *what, int line)
{
	if (!m_tok.is(l))
	{
		std::string message = std::string("expected ") + what;
		// The end of the text says nothing about the place of the error.
		if (m_tok.is(Lexeme::Eot))
			message += " that starts at line " + std::to_string(line);
		message += ", but got " + std::string(m_tok.describe().view());
		if (m_tok.is(Lexeme::Eot) && m_suspect_line > line)
			message += " (the block that starts at line " + std::to_string(m_suspect_line) + " is probably not closed)";
		if (!m_errors)
			error(message);
		m_structure_ok = false;
		soft_error(message);
		throw Abandoned();
	}
	// A keyword that is less indented than the line of the block that it closes was meant for a block around it.
	if (!m_suspect_line && m_tok.line > line && m_tok.line > m_end_line)
	{
		auto text = m_scanner.source().line(line);
		auto indentation = static_cast<intptr_t>(std::min(text.find_first_not_of(" \t"), text.size()));
		if (m_tok.column < indentation)
			m_suspect_line = line;
	}
	advance();
}

bool Parser::is_assignment_op(Lexeme l) noexcept
{
	switch (l)
	{
	case Lexeme::Assign:
	case Lexeme::PlusEq:
	case Lexeme::MinusEq:
	case Lexeme::StarEq:
	case Lexeme::SlashEq:
	case Lexeme::ConcatEq:
		return true;
	default:
		return false;
	}
}

bool Parser::is_lvalue(const Ast *node) noexcept
{
	return node->kind == NodeKind::Variable || node->kind == NodeKind::IndexExpression
	       || node->kind == NodeKind::FieldAccess;
}

// ---------------------------------------------------------------------------
// Entry
// ---------------------------------------------------------------------------

AutoAst Parser::parse()
{
	AstList stmts;
	try
	{
		// Load the first token.
		recover(Level::Top, nullptr, [this] { advance(); });
		skip_separators();

		while (!m_tok.is(Lexeme::Eot))
		{
			recover(Level::Top, &stmts, [&] {
				stmts.push_back(parse_statement());
				expect_end_of_statement();
			});
		}
	}
	catch (const Abandoned &)
	{
		// The errors found so far have been recorded.
	}
	return make<StatementList>(1, 0, std::move(stmts), /*scope*/ false);
}

AutoAst Parser::parse_debug_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'debug'

	// Two forms: `debug <statement>` on one line, or a `debug` ... `end` block. The
	// separator after `debug` is what tells them apart.
	//
	// The block opens no scope of its own (`scope` false), so `debug` is transparent:
	// including it behaves exactly as if the `debug` and `end` lines were deleted. That
	// keeps the two forms consistent — the one-line form cannot introduce a scope — and
	// lets a binding made in one debug block be used by a later one, as in the common
	//     debug
	//         var t0 = clock()
	//     end
	//     ...
	//     debug
	//         print(clock() - t0)
	//     end
	if (m_tok.is_separator())
	{
		AutoAst body = parse_block(/*scope*/ false);
		close_block(Lexeme::End, "'end' to close the 'debug' block", line);
		return make<DebugStatement>(line, col, std::move(body));
	}
	return make<DebugStatement>(line, col, parse_statement());
}

// ---------------------------------------------------------------------------
// Statements
// ---------------------------------------------------------------------------

AutoAst Parser::parse_statement()
{
	switch (m_tok.id)
	{
	case Lexeme::Local:
	case Lexeme::Global:
	case Lexeme::Ref:
		return parse_modified_declaration();
	case Lexeme::Debug:
		return parse_debug_statement();
	case Lexeme::Option:
		// The word is reserved. The only option that ever existed was `option debug`.
		error("'option debug' no longer exists: debug statements are only executed when the script is debugged. Delete this line");
	case Lexeme::Var:
	case Lexeme::Const:
		return parse_declaration(DeclModifier::None);
	case Lexeme::Function:
		return parse_function(DeclModifier::None);
	case Lexeme::Class:
		return parse_class(DeclModifier::None, /*ref*/ false);
	case Lexeme::If:
		return parse_if_statement();
	case Lexeme::While:
		return parse_while_statement();
	case Lexeme::Repeat:
		return parse_repeat_statement();
	case Lexeme::For:
		return parse_for_statement();
	case Lexeme::Return:
		return parse_return_statement();
	case Lexeme::Break:
	case Lexeme::Continue:
	{
		if (m_loop_depth == 0)
			soft_error(m_tok.is(Lexeme::Break) ? "'break' outside of a loop"
			                                   : "'continue' outside of a loop");
		else if (m_loop_depth <= m_finally_loops)
			soft_error(m_tok.is(Lexeme::Break) ? "'break' cannot leave a 'finally' block"
			                                   : "'continue' cannot leave a 'finally' block");
		Token t = m_tok;
		advance();
		return make<LoopControl>(t.line, t.column, t.id);
	}
	case Lexeme::Try:
		return parse_try_statement();
	case Lexeme::Throw:
		return parse_throw_statement();
	case Lexeme::Spawn:
		return parse_spawn();
	case Lexeme::Import:
		return parse_import_statement();
	default:
		return parse_expression_or_assignment();
	}
}

AutoAst Parser::parse_function_body()
{
	// A function inside a loop is not part of the loop: `break` and `continue` in its body need a loop of its own. Nor
	// is it part of a `finally` block: its `return` does not leave the block. Both come back on every exit, an error
	// included.
	struct Restore
	{
		int &value;
		int saved;
		~Restore() { value = saved; }
	} loops{m_loop_depth, m_loop_depth}, finally_loops{m_finally_loops, m_finally_loops};
	m_loop_depth = 0;
	m_finally_loops = -1;
	return parse_block(/*scope*/ true);
}

AutoAst Parser::parse_finally_body()
{
	// The block runs because something else ends or leaves the `try`: an exit, an error, or the end of the body. An exit
	// that left the block would replace it, and an error would be lost, so `return`, `break` and `continue` are refused,
	// unless they stay in the block (`break` and `continue` of a loop that starts in it, `return` of a function that is
	// defined in it). `throw` is allowed.
	const int saved = m_finally_loops;
	m_finally_loops = m_loop_depth;
	AutoAst body = parse_block(/*scope*/ true);
	m_finally_loops = saved;
	return body;
}

AutoAst Parser::parse_block(bool scope)
{
	int line = m_tok.line, col = m_tok.column;
	AstList stmts;
	skip_separators();
	while (!is_block_terminator(m_tok.id))
	{
		recover(Level::Block, &stmts, [&] {
			stmts.push_back(parse_statement());
			expect_end_of_statement();
		});
	}
	return make<StatementList>(line, col, std::move(stmts), scope);
}

AutoAst Parser::parse_modified_declaration()
{
	// Modifiers come in a fixed order: `local`/`global`, then `ref`, then the
	// declaration keyword. So the canonical spelling is `local ref class Name ...`.
	// Out-of-order or inapplicable modifiers are rejected here, anchored at the
	// offending token.
	DeclModifier modifier = DeclModifier::None;
	bool is_ref = false;

	if (accept(Lexeme::Local))
		modifier = DeclModifier::Local;
	else if (accept(Lexeme::Global))
		modifier = DeclModifier::Global;

	if (accept(Lexeme::Ref))
		is_ref = true;

	switch (m_tok.id)
	{
	case Lexeme::Var:
	case Lexeme::Const:
		if (is_ref)
			soft_error("'ref' cannot apply to a variable");
		return parse_declaration(modifier);
	case Lexeme::Function:
		if (is_ref)
			soft_error("'ref' cannot apply to a function");
		if (modifier == DeclModifier::Global)
			soft_error("'global' cannot apply to a function");
		return parse_function(modifier);
	case Lexeme::Class:
		if (modifier == DeclModifier::Global)
			soft_error("'global' cannot apply to a class");
		return parse_class(modifier, is_ref);
	default:
		error("expected a declaration ('var', 'const', 'function', or 'class'); "
		      "modifiers must be written in the order 'local'/'global', 'ref'");
	}
}

AutoAst Parser::parse_declaration(DeclModifier modifier)
{
	int line = m_tok.line, col = m_tok.column;
	bool is_const = m_tok.is(Lexeme::Const);
	advance(); // 'var' or 'const'

	Symbol name = expect_identifier("a variable name");
	AutoAst init;
	try
	{
		if (m_tok.is(Lexeme::As))
		{
			soft_error("a variable or a constant has no type: only the parameters and the result of a function and the "
			           "fields of a class can have one");
			advance();
			parse_type();
		}
		if (accept(Lexeme::Assign))
			init = parse_expression();
	}
	catch (const SyntaxError &)
	{
		// The name is declared all the same, so that its uses are not reported.
		if (m_errors)
			m_salvaged = make<Declaration>(line, col, name, make<NullLiteral>(line, col), is_const, modifier);
		throw;
	}

	if (is_const && !init)
		soft_error("a 'const' declaration must have an initializer");

	return make<Declaration>(line, col, name, std::move(init), is_const, modifier);
}

AutoAst Parser::parse_function(DeclModifier modifier)
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'function'

	Symbol name = NO_SYMBOL;
	AstList params;
	AutoAst return_type;
	const bool complete = header(Lexeme::Unknown, [&] {
		name = parse_function_name();
		params = parse_parameters();
		if (accept(Lexeme::As))
			return_type = parse_type();
	});

	AutoAst body = parse_function_body();
	close_block(Lexeme::End, "'end' to close the function", line);

	auto node = make<FunctionDefinition>(line, col, name, std::move(params), std::move(return_type),
	                                     std::move(body), modifier, /*method*/ false);
	node->as<FunctionDefinition>()->incomplete = !complete;
	return node;
}

AutoAst Parser::parse_class(DeclModifier modifier, bool is_ref)
{
	int line = m_tok.line, col = m_tok.column;
	expect(Lexeme::Class, "'class'");

	Symbol name = NO_SYMBOL;
	AutoAst parent;
	header(Lexeme::Unknown, [&] {
		name = expect_identifier("a class name");
		if (accept(Lexeme::Is))
			parent = parse_type();
	});

	AstList fields, methods;
	skip_separators();
	while (!m_tok.is(Lexeme::End) && !m_tok.is(Lexeme::Eot))
	{
		recover(Level::Class, nullptr, [&] {
			if (m_tok.is(Lexeme::Local))
			{
				// `local field` — a private field, reachable only through `this`.
				advance();
				if (!m_tok.is(Lexeme::Field))
				{
					soft_error("only 'field' may be marked 'local' in a class body");
					if (m_tok.is(Lexeme::Method))
						methods.push_back(parse_method());
					expect_end_of_statement();
					return;
				}
				auto f = parse_field();
				auto *fd = f->as<FieldDeclaration>();
				fd->is_private = true;
				if (fd->has_accessors())
					soft_error_at(f->line, f->column, 1, "a 'local' field cannot have get/set accessors");
				fields.push_back(std::move(f));
			}
			else if (m_tok.is(Lexeme::Field))
				fields.push_back(parse_field());
			else if (m_tok.is(Lexeme::Method))
				methods.push_back(parse_method());
			else
			{
				soft_error("a class body may only contain 'field' and 'method' declarations");
				if (m_tok.column <= col && m_tok.line > m_end_line)
				{
					// The class is not closed, most likely.
					m_structure_ok = false;
					throw Abandoned();
				}
				++m_method_depth; // a function that should be a method
				parse_statement();
				--m_method_depth;
			}
			expect_end_of_statement();
		});
	}

	close_block(Lexeme::End, "'end' to close the class", line);
	if (name == NO_SYMBOL) // its header has an error, and its methods have been parsed
		return make<StatementList>(line, col, AstList(), /*scope*/ false);
	return make<ClassDeclaration>(line, col, name, std::move(parent), std::move(fields),
	                              std::move(methods), modifier, is_ref);
}

// `get` / `set` are contextual: they matter only at the head of an accessor block
// inside a field body, and remain ordinary identifiers everywhere else.
static bool is_contextual(const Token &t, const char *word)
{
	return t.is(Lexeme::Identifier) && t.spelling.view() == word;
}

AutoAst Parser::parse_field()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'field'
	Symbol name = expect_identifier("a field name");
	AutoAst type;
	if (accept(Lexeme::As))
		type = parse_type();
	AutoAst default_value;
	if (accept(Lexeme::Assign))
		default_value = parse_expression();

	auto node = make<FieldDeclaration>(line, col, name, std::move(type), std::move(default_value));

	// Optional accessor block: the header is followed by a newline and then `get`
	// and/or `set`, closed by the field's own `end`.
	if (m_tok.is(Lexeme::Newline) && (is_contextual(peek(), "get") || is_contextual(peek(), "set")))
	{
		auto *fd = node->as<FieldDeclaration>();
		advance(); // the newline
		skip_separators();
		while (is_contextual(m_tok, "get") || is_contextual(m_tok, "set"))
		{
			bool is_get = is_contextual(m_tok, "get");
			int aline = m_tok.line, acol = m_tok.column;
			advance(); // 'get' / 'set'
			// An accessor body is a method body: `this` is valid inside it.
			++m_method_depth;
			if (is_get)
			{
				if (fd->getter)
					soft_error_at(aline, acol, 3, "duplicate 'get' accessor");
				fd->getter = parse_function_body();
			}
			else
			{
				if (fd->setter)
					soft_error_at(aline, acol, 3, "duplicate 'set' accessor");
				header(Lexeme::Unknown, [&] {
					expect(Lexeme::LParen, "'(' after 'set'");
					fd->setter_param = expect_identifier("the setter's parameter name");
					if (accept(Lexeme::As))
						fd->setter_param_type = parse_type();
					expect(Lexeme::RParen, "')' to close the setter parameter");
				});
				fd->setter = parse_function_body();
			}
			--m_method_depth;
			close_block(Lexeme::End, "'end' to close the accessor", aline);
			skip_separators();
		}
		close_block(Lexeme::End, "'end' to close the field", line);
	}
	return node;
}

AutoAst Parser::parse_method()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'method'
	Symbol name = NO_SYMBOL;
	AstList params;
	AutoAst return_type;
	const bool complete = header(Lexeme::Unknown, [&] {
		name = expect_identifier("a method name");
		params = parse_parameters();
		if (accept(Lexeme::As))
			return_type = parse_type();
	});

	++m_method_depth;
	AutoAst body = parse_function_body();
	--m_method_depth;
	close_block(Lexeme::End, "'end' to close the method", line);

	auto node = make<FunctionDefinition>(line, col, name, std::move(params), std::move(return_type),
	                                     std::move(body), DeclModifier::None, /*method*/ true);
	node->as<FunctionDefinition>()->incomplete = !complete;
	return node;
}

// The condition of an `if`, `elsif` or `while`: an ordinary expression, or a `var`
// declaration whose initializer is the value tested. `var` is a keyword and can never
// begin an expression, so one token of lookahead decides with no backtracking.
//
// Only `var`. The other binding keywords are rejected here rather than left to fail
// further along: a condition binding is scoped to the branch it guards, so it is never
// a module or isolate binding (`local`, `global`), never a write target (`ref`), and
// `const` buys nothing for a name that lives for one branch. `kw` names the enclosing
// statement so the diagnostic can point at it.
AutoAst Parser::parse_condition(const char *kw)
{
	switch (m_tok.id)
	{
	case Lexeme::Var:
	{
		AutoAst d = parse_declaration(DeclModifier::None);
		if (!d->as<Declaration>()->init)
			error_at(d->line, d->column, 3,
			         std::string("the condition of '") + kw +
			             "' declares a variable to test, so it needs an initializer: "
			             "'var name = expression'");
		return d;
	}
	case Lexeme::Const:
	case Lexeme::Local:
	case Lexeme::Global:
	case Lexeme::Ref:
		error(std::string("only 'var' can declare a variable in the condition of '") + kw +
		      "' (the name is scoped to the branch it guards)");
	default:
		return parse_expression();
	}
}

AutoAst Parser::parse_condition_header(const char *kw, Lexeme last, const char *what)
{
	AutoAst cond;
	const int line = m_tok.line, col = m_tok.column;
	const bool complete = header(last, [&] {
		cond = parse_condition(kw);
		expect(last, what);
	});
	if (!complete && !cond)
		cond = m_salvaged ? std::move(m_salvaged) : make<NullLiteral>(line, col);
	return cond;
}

AutoAst Parser::parse_if_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'if'

	AstList conds, bodies;
	conds.push_back(parse_condition_header("if", Lexeme::Then, "'then'"));
	bodies.push_back(parse_block(/*scope*/ true));

	while (accept(Lexeme::Elsif))
	{
		conds.push_back(parse_condition_header("elsif", Lexeme::Then, "'then'"));
		bodies.push_back(parse_block(/*scope*/ true));
	}

	AutoAst else_body;
	if (accept(Lexeme::Else))
		else_body = parse_block(/*scope*/ true);

	close_block(Lexeme::End, "'end' to close the 'if'", line);
	return make<IfStatement>(line, col, std::move(conds), std::move(bodies), std::move(else_body));
}

AutoAst Parser::parse_while_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'while'
	AutoAst cond = parse_condition_header("while", Lexeme::Do, "'do'");
	++m_loop_depth;
	AutoAst body = parse_block(/*scope*/ true);
	--m_loop_depth;
	close_block(Lexeme::End, "'end' to close the 'while'", line);
	return make<WhileStatement>(line, col, std::move(cond), std::move(body));
}

AutoAst Parser::parse_repeat_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'repeat'
	++m_loop_depth;
	AutoAst body = parse_block(/*scope*/ true);
	--m_loop_depth;
	close_block(Lexeme::Until, "'until' to close the 'repeat'", line);
	AutoAst cond = parse_expression();
	return make<RepeatStatement>(line, col, std::move(body), std::move(cond));
}

AutoAst Parser::parse_for_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'for'

	// Three forms, which start alike:
	//     for i = start to stop [step s] do ... end
	//     for [ref] value in collection do ... end
	//     for key, [ref] value in collection do ... end
	Symbol first = NO_SYMBOL, second = NO_SYMBOL; // the names, in the order in which they are written
	bool first_ref = false, second_ref = false, counted = false;
	AutoAst start, stop, step, coll;

	header(Lexeme::Do, [&] {
		// An optional `ref` before the first variable is only meaningful for the
		// single-variable iteration form (`for ref x in`). If the first variable
		// turns out to be a key/index (pair form) or a counted-loop variable, taking
		// it by reference is a syntax error, reported below.
		int first_ref_line = m_tok.line, first_ref_col = m_tok.column;
		first_ref = accept(Lexeme::Ref);
		first = expect_identifier("a loop variable");

		if (accept(Lexeme::Comma))
		{
			if (first_ref)
				soft_error_at(first_ref_line, first_ref_col, 3,
				              "the key/index of a 'for ... in' loop cannot be taken by reference");
			second_ref = accept(Lexeme::Ref);
			second = expect_identifier("a second loop variable");
			expect(Lexeme::In, "'in'");
			coll = parse_expression();
		}
		else if (accept(Lexeme::Assign))
		{
			counted = true;
			if (first_ref)
				soft_error_at(first_ref_line, first_ref_col, 3,
				              "a counted-loop variable cannot be taken by reference");
			start = parse_expression();
			expect(Lexeme::To, "'to'");
			stop = parse_expression();
			if (accept(Lexeme::Step))
				step = parse_expression();
		}
		else if (accept(Lexeme::In))
		{
			coll = parse_expression();
		}
		else
		{
			error("expected '=', 'in', or ',' after the loop variable");
		}
		expect(Lexeme::Do, "'do'");
	});

	++m_loop_depth;
	AutoAst body = parse_block(/*scope*/ true);
	--m_loop_depth;
	close_block(Lexeme::End, "'end' to close the 'for'", line);

	// The parts that an error left out.
	auto complete = [&](AutoAst &part) {
		if (!part)
			part = make<NullLiteral>(line, col);
	};
	if (counted)
	{
		complete(start);
		complete(stop);
		return make<ForNumeric>(line, col, first, std::move(start), std::move(stop),
		                        std::move(step), std::move(body));
	}
	complete(coll);
	if (second != NO_SYMBOL)
		return make<ForEach>(line, col, first, second, second_ref, std::move(coll), std::move(body));
	return make<ForEach>(line, col, NO_SYMBOL, first, first_ref, std::move(coll), std::move(body));
}

AutoAst Parser::parse_return_statement()
{
	int line = m_tok.line, col = m_tok.column;
	if (m_finally_loops >= 0)
		soft_error("'return' cannot leave a 'finally' block");
	advance(); // 'return'
	AutoAst expr;
	if (!m_tok.is(Lexeme::Newline) && !m_tok.is(Lexeme::Semicolon) && !is_block_terminator(m_tok.id))
		expr = parse_expression();
	return make<ReturnStatement>(line, col, std::move(expr));
}

AutoAst Parser::parse_try_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'try'

	AutoAst body = parse_block(/*scope*/ true);

	AstList catches;
	while (m_tok.is(Lexeme::Catch))
	{
		int cline = m_tok.line, ccol = m_tok.column;
		advance(); // 'catch'
		Symbol name = NO_SYMBOL;
		AutoAst type;
		header(Lexeme::Unknown, [&] {
			if (m_tok.is(Lexeme::Identifier))
			{
				name = intern(m_tok.spelling.view());
				advance();
				if (accept(Lexeme::As))
					type = parse_type();
			}
		});
		AutoAst cbody = parse_block(/*scope*/ true);
		catches.push_back(make<CatchClause>(cline, ccol, name, std::move(type), std::move(cbody)));
	}

	AutoAst finally_body;
	if (accept(Lexeme::Finally))
		finally_body = parse_finally_body();

	if (catches.empty() && !finally_body && m_tok.is(Lexeme::End))
		soft_error("a 'try' needs at least one 'catch' or a 'finally'");

	close_block(Lexeme::End, "'end' to close the 'try'", line);
	return make<TryStatement>(line, col, std::move(body), std::move(catches), std::move(finally_body));
}

AutoAst Parser::parse_throw_statement()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'throw'
	AutoAst expr = parse_expression();
	return make<ThrowStatement>(line, col, std::move(expr));
}

AutoAst Parser::parse_spawn()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'spawn'
	AutoAst call = parse_postfix();
	if (call->kind != NodeKind::CallExpression)
		error_at(m_tok, "'spawn' must be followed by a function call");
	return make<SpawnExpression>(line, col, std::move(call));
}

AutoAst Parser::parse_import_statement()
{
	// `import M [as N] [for (X [as Z], … | *)]`, chained with commas (design §11).
	// A `for` name-list greedily eats its commas, so the top-level clause loop and the
	// name loop share the same separator without ambiguity: a non-`*` `for` clause is
	// necessarily the last on the line.
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'import'
	std::vector<ImportClause> clauses;
	do
	{
		ImportClause clause;
		clause.module = expect_identifier("a module name");
		if (accept(Lexeme::As))
			clause.alias = expect_identifier("an alias name after 'as'");
		if (accept(Lexeme::For))
		{
			if (accept(Lexeme::Star))
				clause.for_all = true; // `for *`: bring in every public name
			else
			{
				do
				{
					Symbol name = expect_identifier("a name to import after 'for'");
					Symbol rename = NO_SYMBOL;
					if (accept(Lexeme::As))
						rename = expect_identifier("an alias name after 'as'");
					clause.names.emplace_back(name, rename);
				} while (accept(Lexeme::Comma));
			}
		}
		clauses.push_back(std::move(clause));
	} while (accept(Lexeme::Comma));
	return make<ImportStatement>(line, col, std::move(clauses));
}

AutoAst Parser::parse_expression_or_assignment()
{
	int line = m_tok.line, col = m_tok.column;
	AutoAst expr = parse_expression();

	if (is_assignment_op(m_tok.id))
	{
		Lexeme op = m_tok.id;
		if (!is_lvalue(expr.get()))
			error_at(expr->line, expr->column, 1,
			         "the left-hand side of an assignment must be a variable, field, or index");
		advance();
		AutoAst value = parse_expression();
		return make<Assignment>(line, col, op, std::move(expr), std::move(value));
	}

	return make<ExpressionStatement>(line, col, std::move(expr));
}

// ---------------------------------------------------------------------------
// Parameters and arguments
// ---------------------------------------------------------------------------

AstList Parser::parse_parameters(Scanner::BlockContext *outer)
{
	expect(Lexeme::LParen, "'(' to open the parameter list");
	AstList params;

	bool seen_variadic = false;
	bool seen_option = false;

	if (!m_tok.is(Lexeme::RParen))
	{
		do
		{
			AutoAst p = parse_parameter();
			auto *param = static_cast<Parameter *>(p.get());

			bool is_option = param->default_value != nullptr;
			if (seen_option && !is_option)
				soft_error("a required parameter cannot follow a keyword-only option");
			if (seen_variadic && !is_option)
				soft_error("only keyword-only options may follow a variadic parameter");
			if (param->variadic)
			{
				if (seen_variadic)
					soft_error("a function may have at most one variadic parameter");
				if (param->by_ref)
					soft_error("a variadic parameter cannot be 'ref'");
				if (is_option)
					soft_error("a variadic parameter cannot have a default value");
				seen_variadic = true;
			}
			if (is_option)
				seen_option = true;

			params.push_back(std::move(p));
		} while (accept(Lexeme::Comma));
	}

	if (outer && m_tok.is(Lexeme::RParen))
	{
		PHON_ASSERT(!m_has_peek);
		*outer = m_scanner.enter_block(); // before the first token of the body is read
	}
	expect(Lexeme::RParen, "')' to close the parameter list");
	return params;
}

AutoAst Parser::parse_parameter()
{
	int line = m_tok.line, col = m_tok.column;
	bool by_ref = accept(Lexeme::Ref);
	Symbol name = expect_identifier("a parameter name");
	AutoAst type;
	if (accept(Lexeme::As))
		type = parse_type();
	bool variadic = accept(Lexeme::Ellipsis);
	AutoAst default_value;
	if (accept(Lexeme::Assign))
		default_value = parse_expression();
	return make<Parameter>(line, col, name, std::move(type), by_ref, variadic, std::move(default_value));
}

void Parser::parse_call_arguments(AstList &args, AstList &options)
{
	expect(Lexeme::LParen, "'('");
	if (m_tok.is(Lexeme::RParen))
	{
		advance();
		return;
	}

	do
	{
		// Keyword-only option: `name = value` (an identifier immediately before '='). A word of the language is accepted
		// too, since '=' cannot follow it otherwise: `method = "harvest"`.
		if ((m_tok.is(Lexeme::Identifier) || is_keyword(m_tok.id)) && peek().is(Lexeme::Assign))
		{
			int line = m_tok.line, col = m_tok.column;
			Symbol name = intern(m_tok.is(Lexeme::Identifier) ? std::string_view(m_tok.spelling.view())
			                                                  : std::string_view(lexeme_name(m_tok.id)));
			advance(); // identifier
			advance(); // '='
			for (auto &o : options)
				if (o->as<NamedArgument>()->name == name)
					soft_error_at(line, col, static_cast<intptr_t>(symbol_name(name).size()),
					         "the option '" + std::string(symbol_name(name)) + "' is given twice");
			AutoAst value = parse_expression();
			options.push_back(make<NamedArgument>(line, col, name, std::move(value)));
			continue;
		}

		if (!options.empty())
			soft_error("a positional argument cannot follow a keyword argument");

		int line = m_tok.line, col = m_tok.column;
		// Call-site `ref` is gone (design/references.md §1): whether an argument is
		// passed by reference is determined by the callee's signature, not the call.
		if (check(Lexeme::Ref))
			error("'ref' at a call site is no longer used; pass the argument directly "
			      "(a parameter's 'ref' in the function's signature makes it by-reference)");
		AutoAst e = parse_expression();
		if (accept(Lexeme::Ellipsis))
			e = make<SplatExpression>(line, col, std::move(e)); // `xs...` splat
		args.push_back(std::move(e));
	} while (accept(Lexeme::Comma));

	expect(Lexeme::RParen, "')' to close the argument list");
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

AutoAst Parser::parse_expression()
{
	// Thin-arrow lambda: `identifier -> expr`.
	if (m_tok.is(Lexeme::Identifier) && peek().is(Lexeme::Arrow))
	{
		int line = m_tok.line, col = m_tok.column;
		Symbol param = intern(m_tok.spelling.view());
		advance(); // identifier
		advance(); // '->'
		return parse_lambda(param, line, col);
	}
	return parse_or();
}

AutoAst Parser::parse_lambda(Symbol param, int line, int col)
{
	// Desugar `x -> e` to an anonymous function whose body is `return e`.
	AstList params;
	params.push_back(make<Parameter>(line, col, param, AutoAst(), /*ref*/ false, /*variadic*/ false, AutoAst()));

	AutoAst expr = parse_expression();
	int bl = expr->line, bc = expr->column;
	AstList body_stmts;
	body_stmts.push_back(make<ReturnStatement>(bl, bc, std::move(expr)));
	AutoAst body = make<StatementList>(bl, bc, std::move(body_stmts), /*scope*/ true);

	return make<FunctionDefinition>(line, col, NO_SYMBOL, std::move(params), AutoAst(),
	                                std::move(body), DeclModifier::None, /*method*/ false);
}

AutoAst Parser::parse_or()
{
	AutoAst left = parse_and();
	while (m_tok.is(Lexeme::Or))
	{
		int line = left->line, col = left->column;
		advance();
		AutoAst right = parse_and();
		left = make<BinaryExpression>(line, col, Lexeme::Or, std::move(left), std::move(right));
	}
	return left;
}

AutoAst Parser::parse_and()
{
	AutoAst left = parse_not();
	while (m_tok.is(Lexeme::And))
	{
		int line = left->line, col = left->column;
		advance();
		AutoAst right = parse_not();
		left = make<BinaryExpression>(line, col, Lexeme::And, std::move(left), std::move(right));
	}
	return left;
}

AutoAst Parser::parse_not()
{
	if (m_tok.is(Lexeme::Not))
	{
		int line = m_tok.line, col = m_tok.column;
		advance();
		AutoAst operand = parse_not();
		return make<UnaryExpression>(line, col, Lexeme::Not, std::move(operand));
	}
	return parse_comparison();
}

AutoAst Parser::parse_comparison()
{
	AutoAst left = parse_concat();
	for (;;)
	{
		Lexeme op = m_tok.id;
		if (op == Lexeme::Eq || op == Lexeme::NotEq || op == Lexeme::Less || op == Lexeme::LessEq
		    || op == Lexeme::Greater || op == Lexeme::GreaterEq)
		{
			int line = left->line, col = left->column;
			advance();
			AutoAst right = parse_concat();
			left = make<BinaryExpression>(line, col, op, std::move(left), std::move(right));
		}
		else if (op == Lexeme::Is)
		{
			int line = left->line, col = left->column;
			advance();
			AutoAst type = parse_type();
			left = make<IsExpression>(line, col, std::move(left), std::move(type));
		}
		else
		{
			break;
		}
	}
	return left;
}

AutoAst Parser::parse_concat()
{
	AutoAst left = parse_additive();
	if (!m_tok.is(Lexeme::Concat))
		return left;

	int line = left->line, col = left->column;
	AstList parts;
	parts.push_back(std::move(left));
	while (accept(Lexeme::Concat))
		parts.push_back(parse_additive());
	return make<ConcatExpression>(line, col, std::move(parts));
}

AutoAst Parser::parse_additive()
{
	AutoAst left = parse_multiplicative();
	while (m_tok.is(Lexeme::Plus) || m_tok.is(Lexeme::Minus))
	{
		int line = left->line, col = left->column;
		Lexeme op = m_tok.id;
		advance();
		AutoAst right = parse_multiplicative();
		left = make<BinaryExpression>(line, col, op, std::move(left), std::move(right));
	}
	return left;
}

AutoAst Parser::parse_multiplicative()
{
	AutoAst left = parse_unary();
	while (m_tok.is(Lexeme::Star) || m_tok.is(Lexeme::Slash) || m_tok.is(Lexeme::Div)
	       || m_tok.is(Lexeme::Mod))
	{
		int line = left->line, col = left->column;
		Lexeme op = m_tok.id;
		advance();
		AutoAst right = parse_unary();
		left = make<BinaryExpression>(line, col, op, std::move(left), std::move(right));
	}
	return left;
}

AutoAst Parser::parse_unary()
{
	if (m_tok.is(Lexeme::Minus) || m_tok.is(Lexeme::Plus))
	{
		int line = m_tok.line, col = m_tok.column;
		Lexeme op = m_tok.id;
		advance();
		AutoAst operand = parse_unary();
		return make<UnaryExpression>(line, col, op, std::move(operand));
	}
	return parse_power();
}

AutoAst Parser::parse_power()
{
	AutoAst base = parse_postfix();
	if (m_tok.is(Lexeme::Caret))
	{
		int line = base->line, col = base->column;
		advance();
		AutoAst exponent = parse_unary(); // right-associative; allows 2^-3
		return make<BinaryExpression>(line, col, Lexeme::Caret, std::move(base), std::move(exponent));
	}
	return base;
}

AutoAst Parser::parse_postfix()
{
	AutoAst e = parse_primary();
	for (;;)
	{
		if (m_tok.is(Lexeme::LParen))
		{
			int line = e->line, col = e->column;
			AstList args, options;
			parse_call_arguments(args, options);
			e = make<CallExpression>(line, col, std::move(e), std::move(args), std::move(options));
		}
		else if (m_tok.is(Lexeme::LSquare))
		{
			int line = e->line, col = e->column;
			advance(); // '['
			AstList indices;
			indices.push_back(parse_index_element());
			while (accept(Lexeme::Comma))
				indices.push_back(parse_index_element());
			expect(Lexeme::RSquare, "']' to close the index");
			e = make<IndexExpression>(line, col, std::move(e), std::move(indices));
		}
		else if (m_tok.is(Lexeme::Dot))
		{
			int line = e->line, col = e->column;
			advance(); // '.'
			Symbol name = expect_identifier("a field name after '.'");
			e = make<FieldAccess>(line, col, std::move(e), name);
		}
		else
		{
			break;
		}
	}
	return e;
}

AutoAst Parser::parse_index_element()
{
	int line = m_tok.line, col = m_tok.column;
	AutoAst start;
	if (!m_tok.is(Lexeme::Colon))
		start = parse_expression();

	if (accept(Lexeme::Colon))
	{
		AutoAst stop;
		if (!m_tok.is(Lexeme::Comma) && !m_tok.is(Lexeme::RSquare) && !m_tok.is(Lexeme::Step))
			stop = parse_expression();
		AutoAst step;
		if (accept(Lexeme::Step))
			step = parse_expression();
		return make<SliceExpression>(line, col, std::move(start), std::move(stop), std::move(step));
	}

	return start; // a plain (non-slice) index
}

AutoAst Parser::parse_primary()
{
	int line = m_tok.line, col = m_tok.column;
	switch (m_tok.id)
	{
	case Lexeme::Spawn:
		return parse_spawn();
	case Lexeme::Integer:
	{
		std::string digits = strip_underscores(m_tok.spelling.view());
		int64_t value = 0;
		auto [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
		if (ec != std::errc() || ptr != digits.data() + digits.size())
			soft_error("integer literal is out of range");
		advance();
		return make<IntegerLiteral>(line, col, value);
	}
	case Lexeme::Float:
	{
		std::string digits = strip_underscores(m_tok.spelling.view());
		double value = 0;
		auto [ptr, ec] = fast_float::from_chars(digits.data(), digits.data() + digits.size(), value);
		if (ec != std::errc() || ptr != digits.data() + digits.size())
			error("floating-point literal is malformed");
		advance();
		return make<FloatLiteral>(line, col, value);
	}
	case Lexeme::String:
	{
		String value = m_tok.spelling;
		advance();
		return make<StringLiteral>(line, col, std::move(value));
	}
	case Lexeme::InterpStart:
	{
		AstList parts;
		auto push_chunk = [&](const Token &t) {
			if (!t.spelling.empty())
				parts.push_back(make<StringLiteral>(t.line, t.column, t.spelling));
		};
		push_chunk(m_tok);
		advance();
		for (;;)
		{
			parts.push_back(parse_expression());
			if (m_tok.is(Lexeme::InterpMid))
			{
				push_chunk(m_tok);
				advance();
				continue;
			}
			if (m_tok.is(Lexeme::InterpEnd))
			{
				push_chunk(m_tok);
				advance();
				break;
			}
			error("malformed string interpolation");
		}
		return make<StringInterpolation>(line, col, std::move(parts));
	}
	case Lexeme::True:
		advance();
		return make<BoolLiteral>(line, col, true);
	case Lexeme::False:
		advance();
		return make<BoolLiteral>(line, col, false);
	case Lexeme::Null:
		advance();
		return make<NullLiteral>(line, col);
	case Lexeme::This:
		if (m_method_depth == 0)
			soft_error("'this' is only valid inside a method body");
		advance();
		return make<ThisExpression>(line, col);
	case Lexeme::Identifier:
	{
		Symbol name = intern(m_tok.spelling.view());
		advance();
		return make<Variable>(line, col, name);
	}
	case Lexeme::LParen:
	{
		advance();
		AutoAst e = parse_expression();
		expect(Lexeme::RParen, "')'");
		return e;
	}
	case Lexeme::LSquare:
		return parse_list_literal();
	case Lexeme::At:
		return parse_array_literal();
	case Lexeme::LBrace:
		return parse_brace_literal();
	case Lexeme::Function:
		return parse_anonymous_function();
	case Lexeme::If:
		return parse_conditional_expression();
	case Lexeme::Cast:
		return parse_cast_expression();
	default:
		error(std::string("expected an expression, but got ") + std::string(m_tok.describe().view()));
	}
}

AutoAst Parser::parse_list_literal()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // '['
	AstList items;
	if (!m_tok.is(Lexeme::RSquare))
	{
		AutoAst first = parse_expression();

		// `[ yield for ... ]` is a comprehension rather than a literal. `for` is a
		// keyword and cannot continue an expression, so one token of lookahead settles
		// which it is — no backtracking.
		if (m_tok.is(Lexeme::For))
			return parse_list_comprehension_tail(line, col, std::move(first));

		items.push_back(std::move(first));
		while (accept(Lexeme::Comma))
		{
			if (m_tok.is(Lexeme::RSquare))
				break; // trailing comma
			items.push_back(parse_expression());
		}
	}
	expect(Lexeme::RSquare, "']' to close the list");
	return make<ListLiteral>(line, col, std::move(items));
}

AutoAst Parser::parse_list_comprehension_tail(int line, int col, AutoAst yield_expr)
{
	expect(Lexeme::For, "'for'");

	// Loop variables: `v`, or `k, v` for the pair form. A comprehension takes no `ref`:
	// the variable only feeds the yield expression, so there is nothing to write back.
	if (m_tok.is(Lexeme::Ref))
		error("a comprehension loop variable cannot be taken by reference");
	Symbol key = NO_SYMBOL;
	Symbol value = expect_identifier("a comprehension loop variable");
	if (accept(Lexeme::Comma))
	{
		key = value;
		if (m_tok.is(Lexeme::Ref))
			error("a comprehension loop variable cannot be taken by reference");
		value = expect_identifier("a second comprehension loop variable");
	}

	AutoAst coll, start, stop, step;
	if (key == NO_SYMBOL && accept(Lexeme::Assign))
	{
		// Counted form, as in `for i = 1 to n step s do`.
		start = parse_expression();
		expect(Lexeme::To, "'to'");
		stop = parse_expression();
		if (accept(Lexeme::Step))
			step = parse_expression();
	}
	else if (m_tok.is(Lexeme::In) || key != NO_SYMBOL)
	{
		expect(Lexeme::In, "'in'");
		coll = parse_expression();
	}
	else
	{
		error("expected '=', 'in', or ',' after the variable of a list comprehension");
	}
	// An expression takes a full expression: the conditional is the prefix
	// `if c then a else b end`, so it cannot swallow the comprehension's own `if`.
	AutoAst filter, else_expr;
	if (accept(Lexeme::If))
	{
		filter = parse_expression();
		// `if cond` alone filters. `if cond else e` yields `e` on the false branch
		// instead of dropping the iteration, so the result length equals the iteration
		// count. `else` cannot continue an expression, so peeking here is enough.
		if (accept(Lexeme::Else))
			else_expr = parse_expression();
	}

	expect(Lexeme::RSquare, "']' to close the list comprehension");
	auto node = make<ListComprehension>(line, col, std::move(yield_expr), key, value,
	                                    std::move(coll), std::move(filter), std::move(else_expr));
	auto *c = node->as<ListComprehension>();
	c->start = std::move(start);
	c->stop = std::move(stop);
	c->step = std::move(step);
	return node;
}

AutoAst Parser::parse_array_literal()
{
	// `@[a, b, c]` (1-D) or `@[a, b; c, d]` (2-D). Rows are separated by `;` and must
	// all have the same number of columns (design §9). Elements are in row-major source
	// order; the shape drives the column-major construction at lowering.
	int line = m_tok.line, col = m_tok.column;
	advance(); // '@'
	expect(Lexeme::LSquare, "'[' after '@' to open an array literal");
	AstList elems;
	int rank = 1, nrow = 0, ncol = 0, row_start = 0;
	if (!m_tok.is(Lexeme::RSquare))
	{
		for (;;)
		{
			elems.push_back(parse_expression());
			if (accept(Lexeme::Comma))
			{
				if (m_tok.is(Lexeme::RSquare) || m_tok.is(Lexeme::Semicolon))
					error("expected an array element after ','");
				continue;
			}
			if (accept(Lexeme::Semicolon))
			{
				int this_cols = static_cast<int>(elems.size()) - row_start;
				if (rank == 1)
				{
					rank = 2;
					ncol = this_cols;
					nrow = 1;
				}
				else if (this_cols != ncol)
					soft_error("array rows must all have the same number of columns");
				else
					++nrow;
				row_start = static_cast<int>(elems.size());
				continue;
			}
			break;
		}
		if (rank == 2)
		{
			int last_cols = static_cast<int>(elems.size()) - row_start;
			if (last_cols != ncol)
				soft_error("array rows must all have the same number of columns");
			++nrow;
		}
	}
	expect(Lexeme::RSquare, "']' to close the array literal");
	if (rank == 1)
	{
		nrow = 1;
		ncol = static_cast<int>(elems.size());
	}
	return make<ArrayLiteral>(line, col, std::move(elems), rank, nrow, ncol);
}

AutoAst Parser::parse_brace_literal()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // '{'

	if (accept(Lexeme::RBrace))
		return make<TableLiteral>(line, col, AstList(), AstList()); // {} is an empty Table

	AutoAst first = parse_expression();

	if (accept(Lexeme::Colon))
	{
		// Table literal: { k: v, ... }
		AstList keys, values;
		keys.push_back(std::move(first));
		values.push_back(parse_expression());
		while (accept(Lexeme::Comma))
		{
			if (m_tok.is(Lexeme::RBrace))
				break; // trailing comma
			keys.push_back(parse_expression());
			expect(Lexeme::Colon, "':' between a key and its value");
			values.push_back(parse_expression());
		}
		expect(Lexeme::RBrace, "'}' to close the table");
		return make<TableLiteral>(line, col, std::move(keys), std::move(values));
	}

	// Set literal: { a, b, c }
	AstList items;
	items.push_back(std::move(first));
	while (accept(Lexeme::Comma))
	{
		if (m_tok.is(Lexeme::RBrace))
			break; // trailing comma
		items.push_back(parse_expression());
	}
	expect(Lexeme::RBrace, "'}' to close the set");
	return make<SetLiteral>(line, col, std::move(items));
}

AutoAst Parser::parse_anonymous_function()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'function'

	// The function may be inside brackets, where newlines are ignored, but its body is a block of statements: its
	// newlines count, from the parenthesis that closes the parameters to 'end'.
	Scanner::BlockContext outer{};
	AstList params;
	AutoAst return_type;
	const bool complete = header(Lexeme::Unknown, [&] {
		params = parse_parameters(&outer);
		if (accept(Lexeme::As))
			return_type = parse_type();
	}, &outer);
	AutoAst body = parse_function_body();
	PHON_ASSERT(!m_has_peek);
	m_scanner.leave_block(outer); // before the token that follows 'end' is read
	close_block(Lexeme::End, "'end' to close the function", line);
	auto node = make<FunctionDefinition>(line, col, NO_SYMBOL, std::move(params), std::move(return_type),
	                                     std::move(body), DeclModifier::None, /*method*/ false);
	node->as<FunctionDefinition>()->incomplete = !complete;
	return node;
}

AutoAst Parser::parse_conditional_expression()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'if'

	AstList conds, values;
	++m_conditionals;
	conds.push_back(parse_expression());
	expect(Lexeme::Then, "'then'");
	values.push_back(parse_expression());

	while (accept(Lexeme::Elsif))
	{
		conds.push_back(parse_expression());
		expect(Lexeme::Then, "'then'");
		values.push_back(parse_expression());
	}

	expect(Lexeme::Else, "'else' (an 'if' expression must have an 'else')");
	AutoAst else_value = parse_expression();
	expect(Lexeme::End, "'end' to close the 'if' expression");
	--m_conditionals;
	return make<ConditionalExpression>(line, col, std::move(conds), std::move(values), std::move(else_value));
}

AutoAst Parser::parse_cast_expression()
{
	int line = m_tok.line, col = m_tok.column;
	advance(); // 'cast'
	AutoAst expr = parse_expression();
	expect(Lexeme::As, "'as' in a cast expression");
	AutoAst type = parse_type();
	return make<CastExpression>(line, col, std::move(expr), std::move(type));
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

AutoAst Parser::parse_type()
{
	int line = m_tok.line, col = m_tok.column;
	Symbol name = expect_identifier("a type name");
	AutoAst e = make<Variable>(line, col, name);
	while (accept(Lexeme::Dot))
	{
		int fline = m_tok.line, fcol = m_tok.column;
		Symbol field = expect_identifier("a type name after '.'");
		e = make<FieldAccess>(fline, fcol, std::move(e), field);
	}
	return e;
}

Symbol Parser::parse_function_name()
{
	if (m_tok.is(Lexeme::Identifier))
	{
		Symbol s = intern(m_tok.spelling.view());
		advance();
		return s;
	}
	if (is_overloadable_operator(m_tok.id))
	{
		Symbol s = intern(lexeme_name(m_tok.id));
		advance();
		return s;
	}
	error("expected a function name (an identifier or an overloadable operator)");
}

} // namespace phonometrica
