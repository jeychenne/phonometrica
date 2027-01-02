// Phonometrica engine — the scan that the script editor works from. See header.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/language/token_scan.hpp>

#include <phon/engine/base/unicode.hpp>
#include <phon/engine/compile/scanner.hpp>

#include <algorithm>

namespace phonometrica {

namespace {

bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

bool is_blank(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }

// ---------------------------------------------------------------------------
// Tokens
// ---------------------------------------------------------------------------

// Splits the text into tokens by the rules of Scanner, except that nothing is an error: a string that is not closed ends
// with its line (or with the text, if it is triple-quoted), and an unexpected character is skipped.
class Tokenizer final
{
public:
	Tokenizer(std::string_view text, std::vector<ScanToken> &out) : m_text(text), m_out(out) {}

	void run()
	{
		while (m_pos < m_text.size())
		{
			char c = m_text[m_pos];
			if (c == '\n')
			{
				// The expression inside a string that ends with its line ends there too: `"a {x` is an unfinished
				// string, and the following lines are code.
				while (!m_strings.empty() && !m_strings.back().triple)
					m_strings.pop_back();
				new_line();
			}
			else if (is_blank(c))
				++m_pos;
			else
				token(c);
		}
	}

	int line_count() const noexcept { return m_line + 1; }

private:
	struct OpenString
	{
		bool triple = false;
		int braces = 0; // braces opened inside the current expression
	};

	char at(size_t pos) const noexcept { return pos < m_text.size() ? m_text[pos] : '\0'; }

	bool starts_with(std::string_view s) const noexcept { return m_text.substr(m_pos, s.size()) == s; }

	void new_line()
	{
		++m_pos;
		++m_line;
		m_line_start = m_pos;
		m_first = true;
	}

	void begin()
	{
		m_start = m_pos;
		m_start_line = m_line;
		m_start_column = static_cast<int>(m_pos - m_line_start);
		m_start_first = m_first;
		m_first = false;
	}

	void emit(ScanStyle style, Lexeme id = Lexeme::Unknown)
	{
		if (m_pos == m_start)
			return;
		ScanToken t;
		t.pos = static_cast<intptr_t>(m_start);
		t.length = static_cast<intptr_t>(m_pos - m_start);
		t.line = m_start_line;
		t.column = m_start_column;
		t.style = style;
		t.id = id;
		t.first = m_start_first;
		m_out.push_back(t);
	}

	void token(char c)
	{
		begin();
		if (c == '#')
			comment();
		else if (is_digit(c))
			number();
		else if (c == '"')
		{
			bool triple = starts_with("\"\"\"");
			m_pos += triple ? 3 : 1;
			string_text(triple);
		}
		else if (c == '\'')
			raw_string();
		else if (c == '}' && !m_strings.empty() && m_strings.back().braces == 0)
		{
			// Back to the text of the string.
			bool triple = m_strings.back().triple;
			m_strings.pop_back();
			++m_pos;
			emit(ScanStyle::Interpolation);
			begin();
			string_text(triple);
		}
		else if (!identifier())
			punctuation(c);
	}

	void comment()
	{
		if (at(m_pos + 1) == '*')
		{
			m_pos += 2;
			while (m_pos < m_text.size() && !starts_with("*#"))
			{
				if (m_text[m_pos] == '\n')
				{
					new_line();
					m_first = false;
				}
				else
					++m_pos;
			}
			m_pos = std::min(m_pos + 2, m_text.size());
			emit(ScanStyle::Comment);
			return;
		}
		size_t end = m_text.find('\n', m_pos);
		m_pos = end == std::string_view::npos ? m_text.size() : end;
		bool section = m_start_first && at(m_start + 1) == '#' && !section_title(m_start, m_pos).empty();
		emit(section ? ScanStyle::Section : ScanStyle::Comment);
	}

public:
	// The title of the section comment in [start, end), without the signs around it, or nothing if it is an ordinary
	// comment (`###…` is a decoration).
	std::string_view section_title(size_t start, size_t end) const
	{
		if (end - start < 3 || m_text[start] != '#' || m_text[start + 1] != '#' || m_text[start + 2] == '#')
			return {};
		auto text = m_text.substr(start + 2, end - start - 2);
		auto is_decoration = [](char c) { return is_blank(c) || c == '#' || c == '-' || c == '=' || c == '*'; };
		while (!text.empty() && is_decoration(text.front()))
			text.remove_prefix(1);
		while (!text.empty() && is_decoration(text.back()))
			text.remove_suffix(1);
		return text;
	}

private:
	void number()
	{
		auto digits = [this] {
			while (is_digit(at(m_pos)) || at(m_pos) == '_')
				++m_pos;
		};
		bool is_float = false;
		digits();
		if (at(m_pos) == '.' && is_digit(at(m_pos + 1)))
		{
			is_float = true;
			++m_pos;
			digits();
		}
		if (at(m_pos) == 'e' || at(m_pos) == 'E')
		{
			size_t p = m_pos + 1;
			if (at(p) == '+' || at(p) == '-')
				++p;
			if (is_digit(at(p)))
			{
				is_float = true;
				m_pos = p;
				digits();
			}
		}
		emit(ScanStyle::Number, is_float ? Lexeme::Float : Lexeme::Integer);
	}

	// The text of a double-quoted string, from the current position to its end or to the next expression.
	void string_text(bool triple)
	{
		while (m_pos < m_text.size())
		{
			char c = m_text[m_pos];
			if (c == '\n')
			{
				if (!triple)
					break;
				new_line();
				m_first = false;
			}
			else if (c == '"' && (!triple || starts_with("\"\"\"")))
			{
				m_pos += triple ? 3 : 1;
				break;
			}
			else if (c == '\\' && at(m_pos + 1) != '\n' && m_pos + 1 < m_text.size())
			{
				emit(ScanStyle::String);
				begin();
				m_pos += 1 + char_length(m_pos + 1);
				emit(ScanStyle::Escape);
				begin();
			}
			else if (c == '{')
			{
				emit(ScanStyle::String);
				begin();
				++m_pos;
				emit(ScanStyle::Interpolation);
				m_strings.push_back({triple, 0});
				return;
			}
			else
				++m_pos;
		}
		emit(ScanStyle::String);
	}

	void raw_string()
	{
		bool triple = starts_with("'''");
		m_pos += triple ? 3 : 1;
		while (m_pos < m_text.size())
		{
			char c = m_text[m_pos];
			if (c == '\n')
			{
				if (!triple)
					break;
				new_line();
				m_first = false;
			}
			else if (c == '\'' && (!triple || starts_with("'''")))
			{
				m_pos += triple ? 3 : 1;
				break;
			}
			else
				++m_pos;
		}
		emit(ScanStyle::String);
	}

	char32_t decode(size_t pos, size_t &length) const
	{
		char32_t cp = 0;
		bool valid = false;
		length = static_cast<size_t>(
		    unicode::decode(m_text.data() + pos, m_text.data() + m_text.size(), &cp, &valid));
		if (length == 0)
			length = 1;
		return cp;
	}

	size_t char_length(size_t pos) const
	{
		size_t length = 1;
		decode(pos, length);
		return length;
	}

	bool identifier()
	{
		size_t length = 0;
		char32_t cp = decode(m_pos, length);
		if (cp != U'_' && !unicode::is_id_start(cp))
			return false;
		do
		{
			m_pos += length;
			if (m_pos >= m_text.size())
				break;
			cp = decode(m_pos, length);
		} while (cp == U'_' || unicode::is_id_continue(cp));

		Lexeme id = keyword_lexeme(m_text.substr(m_start, m_pos - m_start));
		emit(id == Lexeme::Identifier ? ScanStyle::Identifier : ScanStyle::Keyword, id);
		return true;
	}

	void punctuation(char c)
	{
		static constexpr struct { const char *text; Lexeme id; } TABLE[] = {
		    {"...", Lexeme::Ellipsis}, {"==", Lexeme::Eq},      {"!=", Lexeme::NotEq},    {"<=", Lexeme::LessEq},
		    {">=", Lexeme::GreaterEq}, {"+=", Lexeme::PlusEq},  {"-=", Lexeme::MinusEq},  {"*=", Lexeme::StarEq},
		    {"/=", Lexeme::SlashEq},   {"&=", Lexeme::ConcatEq}, {"->", Lexeme::Arrow},   {"=", Lexeme::Assign},
		    {"+", Lexeme::Plus},       {"-", Lexeme::Minus},    {"*", Lexeme::Star},      {"/", Lexeme::Slash},
		    {"^", Lexeme::Caret},      {"&", Lexeme::Concat},   {"<", Lexeme::Less},      {">", Lexeme::Greater},
		    {"(", Lexeme::LParen},     {")", Lexeme::RParen},   {"[", Lexeme::LSquare},   {"]", Lexeme::RSquare},
		    {"{", Lexeme::LBrace},     {"}", Lexeme::RBrace},   {",", Lexeme::Comma},     {":", Lexeme::Colon},
		    {".", Lexeme::Dot},        {";", Lexeme::Semicolon}, {"@", Lexeme::At}};

		for (const auto &p : TABLE)
		{
			std::string_view text(p.text);
			if (starts_with(text))
			{
				if (!m_strings.empty())
					m_strings.back().braces += c == '{' ? 1 : c == '}' ? -1 : 0;
				m_pos += text.size();
				emit(ScanStyle::Operator, p.id);
				return;
			}
		}
		m_pos += char_length(m_pos);
		emit(ScanStyle::Default);
	}

	std::string_view m_text;
	std::vector<ScanToken> &m_out;
	std::vector<OpenString> m_strings; // the strings whose expression is being read
	size_t m_pos = 0;
	size_t m_line_start = 0;
	int m_line = 0;
	bool m_first = true;

	size_t m_start = 0;
	int m_start_line = 0;
	int m_start_column = 0;
	bool m_start_first = false;
};

// ---------------------------------------------------------------------------
// Blocks, lines and outline
// ---------------------------------------------------------------------------

class BlockMatcher final
{
public:
	// With `recover`, blocks are paired with the help of the indentation (see scan_script).
	BlockMatcher(std::string_view text, const Tokenizer &tokenizer, TokenScan &scan, bool recover)
	    : m_text(text), m_tokenizer(tokenizer), m_scan(scan), m_tokens(scan.tokens), m_recover(recover)
	{
	}

	void run()
	{
		m_scan.blocks.clear();
		m_scan.outline.clear();
		m_scan.balanced = true;
		m_scan.lines.assign(static_cast<size_t>(m_tokenizer.line_count()), ScanLine());
		m_comment_line.assign(m_scan.lines.size(), 0);
		m_section_line.assign(m_scan.lines.size(), 0);
		measure_lines();

		for (size_t i = 0; i < m_tokens.size(); ++i)
		{
			const ScanToken &t = m_tokens[i];
			go_to_line(t.line);
			if (m_recover && t.first)
				close_unfinished_blocks(i);
			bool leading = t.first || m_leading;
			m_leading = false;
			apply(i, leading);
			if (t.style != ScanStyle::Comment && t.style != ScanStyle::Section)
				m_last = t.id;
			skip_lines(t);
		}
		go_to_line(static_cast<int>(m_scan.lines.size())); // finishes the last line

		const int last = static_cast<int>(m_scan.lines.size()) - 1;
		while (!m_stack.empty())
			pop(last, false);
		fold_comments();
		fold_sections();
		for (size_t i = 0; i + 1 < m_scan.lines.size(); ++i)
			m_scan.lines[i].header = m_scan.lines[i + 1].level > m_scan.lines[i].level;
		for (auto &item : m_scan.outline)
		{
			auto n = &item - m_scan.outline.data();
			int block = m_item_blocks[static_cast<size_t>(n)];
			if (block >= 0)
				item.end_line = m_scan.blocks[static_cast<size_t>(block)].end_line;
		}
	}

private:
	int depth() const noexcept { return static_cast<int>(m_stack.size()); }
	ScanBlock &block(int index) { return m_scan.blocks[static_cast<size_t>(index)]; }
	ScanLine &line(int index) { return m_scan.lines[static_cast<size_t>(index)]; }
	int width(int index) const { return m_width[static_cast<size_t>(index)]; }

	// The width of the indentation of each line, a tab counting for 4 spaces.
	void measure_lines()
	{
		m_width.clear();
		size_t pos = 0;
		for (;;)
		{
			int w = 0;
			while (pos < m_text.size() && is_blank(m_text[pos]))
				w += m_text[pos++] == '\t' ? 4 : 1;
			m_width.push_back(w);
			pos = m_text.find('\n', pos);
			if (pos == std::string_view::npos)
				return;
			++pos;
		}
	}

	// Finish the current line and start `target`. The lines in between are blank.
	void go_to_line(int target)
	{
		while (m_line < target)
		{
			ScanLine &l = line(m_line);
			// A line that closes a block and opens another (`else`) starts a fold. A line that only closes a block
			// (`end`) is folded with it.
			l.level = m_min < depth() ? m_min : m_line_depth;
			if (!m_stack.empty() && block(m_stack.back()).body_line == m_line)
				l.opens = m_stack.back();
			// Brackets indent the lines inside them: only what is outside of them continues a statement.
			bool in_bracket = !m_stack.empty() && block(m_stack.back()).kind == BlockKind::Bracket;
			bool all = m_last == Lexeme::Star && m_import; // `import M for *`
			m_continued = !in_bracket && !all && Scanner::continues_line(m_last);
			l.continued = m_continued;

			++m_line;
			m_line_depth = m_min = depth();
			m_leading = false;
			if (!m_continued)
				m_import = false;
			if (m_line < static_cast<int>(m_scan.lines.size()))
				set_indent(m_line);
		}
	}

	// After a comment or a string that spans several lines: the lines after the first are folded under it.
	void skip_lines(const ScanToken &t)
	{
		auto text = m_text.substr(static_cast<size_t>(t.pos), static_cast<size_t>(t.length));
		int count = static_cast<int>(std::count(text.begin(), text.end(), '\n'));
		for (int i = 0; i < count; ++i)
		{
			go_to_line(m_line + 1);
			line(m_line).verbatim = true;
			m_line_depth = depth() + 1;
		}
	}

	void set_indent(int n)
	{
		int indent = 0;
		if (!m_stack.empty())
		{
			// The condition of an `if` that goes on on the next line is a continuation, not yet its body.
			const ScanBlock &b = block(m_stack.back());
			bool in_condition = b.kind == BlockKind::If && b.body_line < 0;
			indent = line(b.first_line).indent + (in_condition ? 0 : 1);
		}
		line(n).indent = indent + (m_continued ? 1 : 0);
	}

	// Blocks that were unfinished have been closed before the first word of the current line.
	void restart_line()
	{
		m_line_depth = m_min = depth();
		set_indent(m_line);
	}

	void push(BlockKind kind, const ScanToken &t, int first_line, char bracket = 0)
	{
		ScanBlock b;
		b.kind = kind;
		b.bracket = bracket;
		b.line = t.line;
		b.first_line = first_line;
		b.end_line = t.line;
		if (kind != BlockKind::If && kind != BlockKind::Function && kind != BlockKind::Method)
			b.body_line = t.line;
		m_scan.blocks.push_back(b);
		m_stack.push_back(static_cast<int>(m_scan.blocks.size()) - 1);
	}

	void pop(int end_line, bool closed)
	{
		ScanBlock &b = block(m_stack.back());
		b.end_line = std::max(b.line, end_line);
		b.closed = closed;
		if (!closed)
			m_scan.balanced = false;
		m_stack.pop_back();
		m_min = std::min(m_min, depth());
	}

	// Drop the brackets that are still open at the end of a block or at the start of a statement: they are unfinished.
	void drop_brackets(int at_line)
	{
		while (!m_stack.empty() && block(m_stack.back()).kind == BlockKind::Bracket)
			pop(std::max(at_line - 1, 0), false);
	}

	template<class Pred>
	int find_open(Pred pred)
	{
		for (int i = depth() - 1; i >= 0; --i)
			if (pred(block(m_stack[static_cast<size_t>(i)])))
				return i;
		return -1;
	}

	// A declaration that is not indented more than an open function starts after it: the function has lost its `end`.
	void close_unfinished_blocks(size_t i)
	{
		const ScanToken &t = m_tokens[i];
		size_t k = i;
		if (is(k, Lexeme::Local) || is(k, Lexeme::Global))
			++k;
		if (is(k, Lexeme::Ref))
			++k;
		if (!is(k, Lexeme::Function) && !is(k, Lexeme::Method) && !is(k, Lexeme::Class))
			return;
		const int w = width(t.line);
		for (;;)
		{
			int n = find_open([&](const ScanBlock &b) {
				return (b.kind == BlockKind::Function || b.kind == BlockKind::Method || b.kind == BlockKind::Class)
				       && b.line < t.line && width(b.first_line) >= w;
			});
			if (n < 0)
				return;
			while (depth() > n)
				pop(t.line - 1, false);
			restart_line();
		}
	}

	bool is(size_t i, Lexeme id) const noexcept { return i < m_tokens.size() && m_tokens[i].id == id; }

	std::string_view text(const ScanToken &t) const
	{
		return m_text.substr(static_cast<size_t>(t.pos), static_cast<size_t>(t.length));
	}

	// The first word of a line closes or continues block `index`: the line is aligned with it.
	void align(const ScanToken &t, bool leading, int index)
	{
		if (!leading)
			return;
		line(t.line).indent = line(block(index).first_line).indent;
		line(t.line).closes = index;
	}

	// The block that `end`, `until` or a word like `else` belongs to: the innermost one, unless a block is unfinished
	// and the indentation shows that the word goes with an outer one. Returns its place in the stack, or -1.
	template<class Pred>
	int owner(const ScanToken &t, Pred pred)
	{
		int n = find_open(pred);
		if (n < 0 || !m_recover || !t.first)
			return n;
		const int w = width(t.line);
		if (width(block(m_stack[static_cast<size_t>(n)]).first_line) <= w)
			return n;
		int outer = find_open([&](const ScanBlock &b) { return pred(b) && width(b.first_line) == w; });
		return outer >= 0 ? outer : n;
	}

	void close(const ScanToken &t, bool leading, int n)
	{
		if (n < 0)
		{
			m_scan.balanced = false;
			return;
		}
		while (depth() > n + 1)
			pop(std::max(t.line - 1, 0), false);
		int index = m_stack.back();
		pop(t.line, true);
		align(t, leading, index);
		m_leading = leading; // `end)`: the next word can be aligned as well
	}

	bool precedes_assignment(size_t i) const
	{
		for (++i; i < m_tokens.size(); ++i)
			if (m_tokens[i].style != ScanStyle::Comment)
				return m_tokens[i].id == Lexeme::Assign;
		return false;
	}

	// `leading`: only words that close a block precede the token on its line.
	void apply(size_t i, bool leading)
	{
		const ScanToken &t = m_tokens[i];
		if (t.style == ScanStyle::Comment)
		{
			if (t.first && (t.length < 2 || m_text[static_cast<size_t>(t.pos) + 1] != '*'))
				m_comment_line[static_cast<size_t>(t.line)] = 1;
			return;
		}
		if (t.style == ScanStyle::Section)
		{
			if (m_stack.empty())
				add_section(t);
			else
				m_comment_line[static_cast<size_t>(t.line)] = 1;
			return;
		}

		// An option can be named like a keyword, which then opens or closes nothing: `f(method = "harvest")`.
		if (is_keyword(t.id) && !m_stack.empty() && m_scan.blocks[static_cast<size_t>(m_stack.back())].bracket == '(' &&
		    precedes_assignment(i))
			return;

		switch (t.id)
		{
		case Lexeme::LParen: push(BlockKind::Bracket, t, t.line, '('); return;
		case Lexeme::LSquare: push(BlockKind::Bracket, t, t.line, '['); return;
		case Lexeme::LBrace: push(BlockKind::Bracket, t, t.line, '{'); return;
		case Lexeme::RParen: close_bracket(t, leading, '('); return;
		case Lexeme::RSquare: close_bracket(t, leading, '['); return;
		case Lexeme::RBrace: close_bracket(t, leading, '{'); return;

		case Lexeme::Function:
			push_after_brackets(BlockKind::Function, t);
			add_function(i, OutlineKind::Function);
			return;
		case Lexeme::Method:
			start_statement(t);
			push(BlockKind::Method, t, t.line);
			add_function(i, OutlineKind::Method);
			return;
		case Lexeme::Class:
			start_statement(t);
			push(BlockKind::Class, t, t.line);
			add_class(i);
			return;
		case Lexeme::Field:
			start_statement(t);
			add_field(i);
			if (has_accessors(i))
			{
				push(BlockKind::Field, t, t.line);
				m_item_blocks.back() = m_stack.back();
			}
			return;
		case Lexeme::Identifier:
			if (t.first && !m_stack.empty() && block(m_stack.back()).kind == BlockKind::Field
			    && (text(t) == "get" || text(t) == "set"))
				push(BlockKind::Accessor, t, t.line);
			return;
		case Lexeme::If:
			// The filter of a list comprehension has no `end`, unlike a conditional expression.
			if (!in_comprehension() || is(i - 1, Lexeme::In) || is(i - 1, Lexeme::Assign) || is(i - 1, Lexeme::To)
			    || is(i - 1, Lexeme::Step))
				push(BlockKind::If, t, t.line);
			return;
		case Lexeme::While:
			start_statement(t);
			m_loop_line = t.line;
			return;
		case Lexeme::For:
			if (!m_stack.empty() && block(m_stack.back()).kind == BlockKind::Bracket)
				m_comprehension = m_stack.back();
			else
				m_loop_line = t.line;
			return;
		case Lexeme::Then:
			if (!m_stack.empty() && block(m_stack.back()).kind == BlockKind::If && block(m_stack.back()).body_line < 0)
				block(m_stack.back()).body_line = t.line;
			return;
		case Lexeme::Do:
			drop_brackets(t.line);
			push(BlockKind::Loop, t, m_loop_line >= 0 ? m_loop_line : t.line);
			m_loop_line = -1;
			return;
		case Lexeme::Repeat:
			start_statement(t);
			push(BlockKind::Repeat, t, t.line);
			return;
		case Lexeme::Try:
			start_statement(t);
			push(BlockKind::Try, t, t.line);
			return;
		case Lexeme::Debug:
			// `debug` alone on its line opens a block, unlike `debug statement` and `option debug`.
			if (!(i > 0 && is(i - 1, Lexeme::Option)) && ends_line(i))
			{
				start_statement(t);
				push(BlockKind::Debug, t, t.line);
			}
			return;

		case Lexeme::Else:
		case Lexeme::Elsif:
			if (in_comprehension())
				return;
			go_on(t, leading, owner(t, [](const ScanBlock &b) { return b.kind == BlockKind::If; }));
			return;
		case Lexeme::Catch:
		case Lexeme::Finally:
			go_on(t, leading, owner(t, [](const ScanBlock &b) { return b.kind == BlockKind::Try; }));
			return;

		case Lexeme::End:
			close(t, leading, owner(t, [](const ScanBlock &b) {
				return b.kind != BlockKind::Bracket && b.kind != BlockKind::Repeat;
			}));
			return;
		case Lexeme::Until:
			close(t, leading, owner(t, [](const ScanBlock &b) { return b.kind == BlockKind::Repeat; }));
			return;

		case Lexeme::Var:
		case Lexeme::Const:
			start_statement(t);
			if (m_stack.empty() && starts_declaration(i))
				add_variable(i);
			return;
		case Lexeme::Import:
			start_statement(t);
			m_import = true;
			if (m_stack.empty())
				add_import(i);
			return;
		case Lexeme::Return:
		case Lexeme::Throw:
		case Lexeme::Local:
		case Lexeme::Global:
		case Lexeme::Break:
		case Lexeme::Continue:
			start_statement(t);
			return;
		default:
			return;
		}
	}

	// After the `for` of a list comprehension, directly in its brackets.
	bool in_comprehension() const { return !m_stack.empty() && m_stack.back() == m_comprehension; }

	// A word that can only start a statement: any open bracket is unfinished.
	void start_statement(const ScanToken &t)
	{
		if (!t.first)
			return;
		if (!m_stack.empty() && block(m_stack.back()).kind == BlockKind::Bracket)
		{
			drop_brackets(t.line);
			restart_line();
		}
	}

	// `function name` starts a statement, unlike `function(`.
	void push_after_brackets(BlockKind kind, const ScanToken &t)
	{
		size_t i = static_cast<size_t>(&t - m_tokens.data());
		if (!is(i + 1, Lexeme::LParen))
			start_statement(t);
		push(kind, t, t.line);
	}

	void close_bracket(const ScanToken &t, bool leading, char bracket)
	{
		int n = -1;
		for (int i = depth() - 1; i >= 0; --i)
		{
			const ScanBlock &b = block(m_stack[static_cast<size_t>(i)]);
			if (b.kind != BlockKind::Bracket)
				break;
			if (b.bracket == bracket)
			{
				n = i;
				break;
			}
		}
		close(t, leading, n);
		// The end of the parameters of a function.
		if (n >= 0 && bracket == '(' && !m_stack.empty())
		{
			ScanBlock &b = block(m_stack.back());
			if (b.body_line < 0 && b.kind != BlockKind::If)
				b.body_line = t.line;
		}
	}

	// `else`, `catch`…: the end of a branch and the start of another.
	void go_on(const ScanToken &t, bool leading, int n)
	{
		if (n < 0)
		{
			m_scan.balanced = false;
			return;
		}
		while (depth() > n + 1)
			pop(std::max(t.line - 1, 0), false);
		m_min = std::min(m_min, n);
		align(t, leading, m_stack.back());
	}

	// True if nothing but a comment follows token `i` on its line.
	bool ends_line(size_t i) const
	{
		return i + 1 >= m_tokens.size() || m_tokens[i + 1].line > m_tokens[i].line
		       || m_tokens[i + 1].style == ScanStyle::Comment || m_tokens[i + 1].id == Lexeme::Semicolon;
	}

	// A field has accessors if the statement that follows it is `get` or `set`.
	bool has_accessors(size_t i) const
	{
		int brackets = 0;
		for (size_t k = i + 1; k < m_tokens.size(); ++k)
		{
			const ScanToken &t = m_tokens[k];
			if (t.style == ScanStyle::Comment || t.style == ScanStyle::Section)
				continue;
			if (t.first && brackets <= 0)
				return t.id == Lexeme::Identifier && (text(t) == "get" || text(t) == "set");
			if (t.id == Lexeme::LParen || t.id == Lexeme::LSquare || t.id == Lexeme::LBrace)
				++brackets;
			else if (t.id == Lexeme::RParen || t.id == Lexeme::RSquare || t.id == Lexeme::RBrace)
				--brackets;
			else if (t.id == Lexeme::Field || t.id == Lexeme::Method || t.id == Lexeme::End)
				return false;
		}
		return false;
	}

	// --- outline ---

	bool is_local(size_t i) const { return i > 0 && is(i - 1, Lexeme::Local) && m_tokens[i - 1].line == m_tokens[i].line; }

	// `var` in the condition of an `if` does not declare a variable of the script.
	bool starts_declaration(size_t i) const
	{
		return m_tokens[i].first || is(i - 1, Lexeme::Semicolon) || is(i - 1, Lexeme::Local) || is(i - 1, Lexeme::Global);
	}

	OutlineItem &add_item(OutlineKind kind, std::string name, const ScanToken &where, int at_line)
	{
		OutlineItem item;
		item.kind = kind;
		item.name = std::move(name);
		item.line = where.line;
		item.column = where.column;
		item.end_line = at_line;
		// The innermost function or class that is open (this item's own block is not listed yet), or the section.
		item.parent = m_section;
		for (int i = depth() - 1; i >= 0; --i)
		{
			auto it = std::find(m_item_blocks.begin(), m_item_blocks.end(), m_stack[static_cast<size_t>(i)]);
			if (it != m_item_blocks.end())
			{
				item.parent = static_cast<int>(it - m_item_blocks.begin());
				break;
			}
		}
		m_scan.outline.push_back(std::move(item));
		m_item_blocks.push_back(-1);
		return m_scan.outline.back();
	}

	// The source of tokens [from, to), with single spaces between words.
	std::string source(size_t from, size_t to) const
	{
		if (from >= to || from >= m_tokens.size())
			return {};
		to = std::min(to, m_tokens.size());
		std::string out;
		intptr_t end = m_tokens[from].pos;
		for (size_t k = from; k < to; ++k)
		{
			const ScanToken &t = m_tokens[k];
			if (t.style == ScanStyle::Comment || t.style == ScanStyle::Section)
				continue;
			if (t.pos > end && !out.empty() && out.back() != '(' && t.id != Lexeme::RParen)
				out += ' ';
			out += text(t);
			end = t.pos + t.length;
		}
		return out;
	}

	// The end of a type (`Name`, `module.Name`) that starts at token `i`.
	size_t type_end(size_t i) const
	{
		while (is(i, Lexeme::Identifier) && is(i + 1, Lexeme::Dot) && is(i + 2, Lexeme::Identifier))
			i += 2;
		return is(i, Lexeme::Identifier) || is(i, Lexeme::Null) ? i + 1 : i;
	}

	void add_function(size_t i, OutlineKind kind)
	{
		size_t n = i + 1;
		if (n >= m_tokens.size() || m_tokens[n].line != m_tokens[i].line || is(n, Lexeme::LParen))
			return;
		// A name, or the operator that the function defines.
		if (!is(n, Lexeme::Identifier) && !(is(n + 1, Lexeme::LParen) && m_tokens[n].id != Lexeme::Unknown))
			return;
		std::string detail;
		if (is(n + 1, Lexeme::LParen))
		{
			int brackets = 0;
			size_t k = n + 1;
			for (; k < m_tokens.size(); ++k)
			{
				Lexeme id = m_tokens[k].id;
				if (id == Lexeme::LParen || id == Lexeme::LSquare || id == Lexeme::LBrace)
					++brackets;
				else if (id == Lexeme::RParen || id == Lexeme::RSquare || id == Lexeme::RBrace)
				{
					if (--brackets == 0)
					{
						++k;
						break;
					}
				}
				else if (m_tokens[k].first && m_tokens[k].style == ScanStyle::Keyword && id != Lexeme::Ref)
					break; // the list is not closed: this is the body
			}
			if (is(k, Lexeme::As) && m_tokens[k].line == m_tokens[k - 1].line)
				k = type_end(k + 1);
			detail = source(n + 1, k);
		}
		// The parent is looked for without the function's own block.
		int own = m_stack.back();
		m_stack.pop_back();
		auto &item = add_item(kind, std::string(text(m_tokens[n])), m_tokens[n], m_tokens[i].line);
		m_stack.push_back(own);
		item.detail = std::move(detail);
		item.is_local = is_local(i);
		m_item_blocks.back() = own;
	}

	void add_class(size_t i)
	{
		if (!is(i + 1, Lexeme::Identifier))
			return;
		std::string detail;
		if (is(i + 2, Lexeme::Is))
			detail = source(i + 2, type_end(i + 3));
		int own = m_stack.back();
		m_stack.pop_back();
		auto &item = add_item(OutlineKind::Class, std::string(text(m_tokens[i + 1])), m_tokens[i + 1], m_tokens[i].line);
		m_stack.push_back(own);
		item.detail = std::move(detail);
		item.is_local = is_local(i) || (i > 1 && is(i - 1, Lexeme::Ref) && is(i - 2, Lexeme::Local));
		m_item_blocks.back() = own;
	}

	void add_field(size_t i)
	{
		bool named = is(i + 1, Lexeme::Identifier);
		const ScanToken &where = m_tokens[named ? i + 1 : i];
		auto &item = add_item(OutlineKind::Field, named ? std::string(text(where)) : std::string(), where, where.line);
		if (named && is(i + 2, Lexeme::As))
			item.detail = source(i + 2, type_end(i + 3));
		item.is_local = is_local(i);
	}

	void add_variable(size_t i)
	{
		if (!is(i + 1, Lexeme::Identifier))
			return;
		const ScanToken &where = m_tokens[i + 1];
		auto &item = add_item(is(i, Lexeme::Const) ? OutlineKind::Constant : OutlineKind::Variable,
		                      std::string(text(where)), where, where.line);
		item.is_local = is_local(i);
	}

	void add_import(size_t i)
	{
		// `import M1 as A, M2 for x, y`: the names after `for` are not modules.
		for (size_t k = i + 1; is(k, Lexeme::Identifier); ++k)
		{
			const ScanToken &where = m_tokens[k];
			auto &item = add_item(OutlineKind::Import, std::string(text(where)), where, where.line);
			if (is(k + 1, Lexeme::As) && is(k + 2, Lexeme::Identifier))
			{
				item.detail = source(k + 1, k + 3);
				k += 2;
			}
			if (!is(k + 1, Lexeme::Comma))
				return;
			++k;
		}
	}

	void add_section(const ScanToken &t)
	{
		m_section_line[static_cast<size_t>(t.line)] = 1;
		end_section(t.line - 1);
		m_section = -1;
		auto title = m_tokenizer.section_title(static_cast<size_t>(t.pos), static_cast<size_t>(t.pos + t.length));
		add_item(OutlineKind::Section, std::string(title), t, t.line);
		m_section = static_cast<int>(m_scan.outline.size()) - 1;
	}

	void end_section(int at_line)
	{
		if (m_section >= 0)
			m_scan.outline[static_cast<size_t>(m_section)].end_line = at_line;
	}

	// --- folds that are not blocks ---

	// Three comment lines or more in a row are folded under the first one.
	void fold_comments()
	{
		for (size_t i = 0; i < m_comment_line.size();)
		{
			size_t end = i;
			while (end < m_comment_line.size() && m_comment_line[end])
				++end;
			if (end - i >= 3)
				for (size_t k = i + 1; k < end; ++k)
					++m_scan.lines[k].level;
			i = std::max(end, i + 1);
		}
	}

	void fold_sections()
	{
		end_section(static_cast<int>(m_scan.lines.size()) - 1);
		bool inside = false;
		for (size_t i = 0; i < m_section_line.size(); ++i)
		{
			if (m_section_line[i])
				inside = true;
			else if (inside)
				++m_scan.lines[i].level;
		}
	}

	std::string_view m_text;
	const Tokenizer &m_tokenizer;
	TokenScan &m_scan;
	const std::vector<ScanToken> &m_tokens;
	bool m_recover;

	std::vector<int> m_stack;       // indices of the open blocks
	std::vector<int> m_width;
	std::vector<char> m_comment_line;
	std::vector<char> m_section_line;
	std::vector<int> m_item_blocks; // for each item of the outline, its block or -1

	int m_line = 0;
	int m_line_depth = 0;           // depth at the start of the current line
	int m_min = 0;                  // smallest depth reached on it
	bool m_leading = false;         // only words that close a block so far on this line
	bool m_continued = false;       // the last line with code ended with an operator
	bool m_import = false;
	Lexeme m_last = Lexeme::Unknown;
	int m_loop_line = -1;           // the line of a `for` or `while` whose `do` was not reached yet
	int m_comprehension = -1;       // the last bracket that contains a `for`
	int m_section = -1;             // the current section, an index into the outline
};

} // namespace

TokenScan scan_script(std::string_view text)
{
	TokenScan scan;
	Tokenizer tokenizer(text, scan.tokens);
	tokenizer.run();
	BlockMatcher(text, tokenizer, scan, false).run();
	// Something is missing. The words alone would shift all the pairs that follow, so use the indentation.
	if (!scan.balanced)
	{
		BlockMatcher(text, tokenizer, scan, true).run();
		scan.balanced = false;
	}
	return scan;
}

} // namespace phonometrica
