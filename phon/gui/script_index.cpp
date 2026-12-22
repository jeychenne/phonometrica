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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/gui/script_index.hpp>
#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/compile/parser.hpp>
#include <phon/engine/compile/source.hpp>
#include <phon/engine/types/atom.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace phonometrica {

namespace {

bool is_word_byte(char c) noexcept
{
	auto u = static_cast<unsigned char>(c);
	return u >= 0x80 || u == '_' || (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z');
}

// A name that can be typed as an identifier (operator overloads such as `function +(...)` are skipped).
bool is_identifier(std::string_view name) noexcept
{
	if (name.empty() || (name[0] >= '0' && name[0] <= '9'))
		return false;
	for (char c : name)
		if (!is_word_byte(c))
			return false;
	return true;
}

// ─────────────────────────────────────────────────
//  Indexer
// ─────────────────────────────────────────────────
//
// Walks the AST and emits a symbol for every name a script declares. AST nodes record the position of their first
// token (`var`, `function`, `for`...), not that of the name they declare, so each name is looked up in the source
// line to give go-to-definition the exact column. Scopes are not tracked: for autocompletion, a flat list of names is
// what the user wants.

class Indexer final
{
public:

	Indexer(ScriptIndex &index, const Source &source) : m_index(index), m_source(source) { }

	void walk(Ast *node)
	{
		if (!node) return;

		switch (node->kind)
		{
		// ── Nodes that declare names ──
		case NodeKind::Declaration:
		{
			auto n = node->as<Declaration>();
			declare(n->name, SymbolKind::Variable, n->line, n->column);
			walk(n->init.get());
			break;
		}
		case NodeKind::FunctionDefinition:
		{
			auto n = node->as<FunctionDefinition>();
			if (!n->is_anonymous())
			{
				declare(n->name, n->is_method ? SymbolKind::Method : SymbolKind::Function, n->line, n->column,
				     &n->params);
			}
			walk_all(n->params);
			walk(n->body.get());
			break;
		}
		case NodeKind::Parameter:
		{
			auto n = node->as<Parameter>();
			declare(n->name, SymbolKind::Parameter, n->line, n->column);
			walk(n->default_value.get());
			break;
		}
		case NodeKind::ClassDeclaration:
		{
			auto n = node->as<ClassDeclaration>();
			declare(n->name, SymbolKind::Class, n->line, n->column);
			walk_all(n->fields);
			walk_all(n->methods);
			break;
		}
		case NodeKind::FieldDeclaration:
		{
			auto n = node->as<FieldDeclaration>();
			declare(n->name, SymbolKind::Field, n->line, n->column);
			walk(n->default_value.get());
			walk(n->getter.get());
			walk(n->setter.get());
			break;
		}
		case NodeKind::ForNumeric:
		{
			auto n = node->as<ForNumeric>();
			declare(n->var, SymbolKind::Variable, n->line, n->column);
			walk(n->start.get());
			walk(n->stop.get());
			walk(n->step.get());
			walk(n->body.get());
			break;
		}
		case NodeKind::ForEach:
		{
			auto n = node->as<ForEach>();
			int col = declare(n->key, SymbolKind::Variable, n->line, n->column);
			declare(n->value, SymbolKind::Variable, n->line, col);
			walk(n->collection.get());
			walk(n->body.get());
			break;
		}
		case NodeKind::ListComprehension:
		{
			// `[yield for k, v in coll if ...]`: the variables come after the yield expression, so look for
			// them after the `for` keyword.
			auto n = node->as<ListComprehension>();
			int col = find_word(n->line, n->column, "for");
			col = (col < 0) ? n->column : col + 3;
			col = declare(n->key, SymbolKind::Variable, n->line, col);
			declare(n->value, SymbolKind::Variable, n->line, col);
			walk(n->yield_expr.get());
			walk(n->collection.get());
			walk(n->filter.get());
			walk(n->else_expr.get());
			break;
		}
		case NodeKind::CatchClause:
		{
			auto n = node->as<CatchClause>();
			declare(n->name, SymbolKind::Variable, n->line, n->column);
			walk(n->body.get());
			break;
		}
		case NodeKind::ImportStatement:
		{
			// Names bound by an import: the module (or its alias) and the names brought in with `for`.
			auto n = node->as<ImportStatement>();
			int col = n->column;
			for (auto &clause : n->clauses)
			{
				col = declare(clause.alias ? clause.alias : clause.module, SymbolKind::Variable, n->line, col);
				for (auto &[name, rename] : clause.names)
					col = declare(rename ? rename : name, SymbolKind::Variable, n->line, col);
			}
			break;
		}

		// ── Nodes that only contain other nodes ──
		case NodeKind::StringInterpolation: walk_all(node->as<StringInterpolation>()->parts); break;
		case NodeKind::ListLiteral:         walk_all(node->as<ListLiteral>()->items); break;
		case NodeKind::ArrayLiteral:        walk_all(node->as<ArrayLiteral>()->elems); break;
		case NodeKind::SetLiteral:          walk_all(node->as<SetLiteral>()->items); break;
		case NodeKind::ConcatExpression:    walk_all(node->as<ConcatExpression>()->parts); break;
		case NodeKind::TableLiteral:
		{
			auto n = node->as<TableLiteral>();
			walk_all(n->keys);
			walk_all(n->values);
			break;
		}
		case NodeKind::UnaryExpression:     walk(node->as<UnaryExpression>()->operand.get()); break;
		case NodeKind::BinaryExpression:
		{
			auto n = node->as<BinaryExpression>();
			walk(n->lhs.get());
			walk(n->rhs.get());
			break;
		}
		case NodeKind::IsExpression:        walk(node->as<IsExpression>()->expr.get()); break;
		case NodeKind::CastExpression:      walk(node->as<CastExpression>()->expr.get()); break;
		case NodeKind::IndexExpression:
		{
			auto n = node->as<IndexExpression>();
			walk(n->object.get());
			walk_all(n->indices);
			break;
		}
		case NodeKind::SliceExpression:
		{
			auto n = node->as<SliceExpression>();
			walk(n->start.get());
			walk(n->stop.get());
			walk(n->step.get());
			break;
		}
		case NodeKind::FieldAccess:         walk(node->as<FieldAccess>()->object.get()); break;
		case NodeKind::CallExpression:
		{
			auto n = node->as<CallExpression>();
			walk(n->callee.get());
			walk_all(n->args);
			walk_all(n->options);
			break;
		}
		case NodeKind::SplatExpression:     walk(node->as<SplatExpression>()->expr.get()); break;
		case NodeKind::RefExpression:       walk(node->as<RefExpression>()->expr.get()); break;
		case NodeKind::NamedArgument:       walk(node->as<NamedArgument>()->value.get()); break;
		case NodeKind::ConditionalExpression:
		{
			auto n = node->as<ConditionalExpression>();
			walk_all(n->conds);
			walk_all(n->values);
			walk(n->else_value.get());
			break;
		}
		case NodeKind::StatementList:       walk_all(node->as<StatementList>()->statements); break;
		case NodeKind::Assignment:
		{
			auto n = node->as<Assignment>();
			walk(n->target.get());
			walk(n->value.get());
			break;
		}
		case NodeKind::ExpressionStatement: walk(node->as<ExpressionStatement>()->expr.get()); break;
		case NodeKind::IfStatement:
		{
			// Conditions may declare variables: `if var x = f() then`.
			auto n = node->as<IfStatement>();
			walk_all(n->conds);
			walk_all(n->bodies);
			walk(n->else_body.get());
			break;
		}
		case NodeKind::WhileStatement:
		{
			auto n = node->as<WhileStatement>();
			walk(n->cond.get());
			walk(n->body.get());
			break;
		}
		case NodeKind::RepeatStatement:
		{
			auto n = node->as<RepeatStatement>();
			walk(n->body.get());
			walk(n->cond.get());
			break;
		}
		case NodeKind::ReturnStatement:     walk(node->as<ReturnStatement>()->expr.get()); break;
		case NodeKind::TryStatement:
		{
			auto n = node->as<TryStatement>();
			walk(n->body.get());
			walk_all(n->catches);
			walk(n->finally_body.get());
			break;
		}
		case NodeKind::ThrowStatement:      walk(node->as<ThrowStatement>()->expr.get()); break;
		case NodeKind::SpawnExpression:      walk(node->as<SpawnExpression>()->call.get()); break;
		case NodeKind::DebugStatement:      walk(node->as<DebugStatement>()->body.get()); break;

		// ── Leaves ──
		case NodeKind::NullLiteral:
		case NodeKind::BoolLiteral:
		case NodeKind::IntegerLiteral:
		case NodeKind::FloatLiteral:
		case NodeKind::StringLiteral:
		case NodeKind::Variable:
		case NodeKind::ThisExpression:
		case NodeKind::LoopControl:
		case NodeKind::OptionStatement:
			break;
		}
	}

private:

	void walk_all(AstList &nodes)
	{
		for (auto &n : nodes)
			walk(n.get());
	}

	// Add a symbol for `name` (if any), looking for it on `line` from `from_col`; routines pass their parameters
	// to get a call tip. Returns the column just after the name, so that the next name declared by the same node
	// is looked for after this one.
	int declare(Symbol name, SymbolKind kind, int line, int from_col, AstList *params = nullptr)
	{
		if (!name) return from_col;
		auto text = symbol_name(name);
		if (!is_identifier(text)) return from_col;
		int col = find_word(line, from_col, text);
		ScriptSymbol sym{ String(text.data(), intptr_t(text.size())), kind, line, col < 0 ? from_col : col, String() };
		if (params) sym.signature = format_signature(text, *params);
		m_index.add(std::move(sym));
		return col < 0 ? from_col : col + int(text.size());
	}

	// Column of the first whole-word occurrence of `word` on `line` at or after `from_col`, or -1. Comments and
	// strings are not skipped, which is harmless since the search starts at the declaring node.
	int find_word(int line, int from_col, std::string_view word) const
	{
		auto text = m_source.line(line);
		if (from_col < 0 || size_t(from_col) > text.size()) return -1;
		size_t pos = size_t(from_col);
		while ((pos = text.find(word, pos)) != std::string_view::npos)
		{
			size_t end = pos + word.size();
			bool starts = (pos == 0 || !is_word_byte(text[pos - 1]));
			bool ends = (end == text.size() || !is_word_byte(text[end]));
			if (starts && ends) return int(pos);
			pos = end;
		}
		return -1;
	}

	static void append_type(std::string &out, Ast *type)
	{
		if (auto v = type->as<Variable>())
		{
			out += symbol_name(v->name);
		}
		else if (auto f = type->as<FieldAccess>())
		{
			append_type(out, f->object.get());
			out += '.';
			out += symbol_name(f->name);
		}
	}

	// Call-tip signature in the same shape as the built-ins', e.g. "compute(ref values as List, mode as String)".
	static String format_signature(std::string_view routine_name, AstList &params)
	{
		std::string out(routine_name);
		out += '(';
		bool first = true;
		for (auto &p : params)
		{
			auto param = p ? p->as<Parameter>() : nullptr;
			if (!param) continue;
			if (!first) out += ", ";
			first = false;
			if (param->by_ref) out += "ref ";
			out += symbol_name(param->name);
			if (param->type)
			{
				out += " as ";
				append_type(out, param->type.get());
			}
			if (param->variadic) out += "...";
			if (param->default_value) out += " = …";
		}
		out += ')';
		return String(out.data(), intptr_t(out.size()));
	}

	ScriptIndex &m_index;
	const Source &m_source;
};

} // namespace


// ─────────────────────────────────────────────────
//  Entry point
// ─────────────────────────────────────────────────

ScriptIndex index_script(const String &source) noexcept
{
	ScriptIndex index;
	try
	{
		auto src = Source::from_string(std::string(source.data(), size_t(source.size())), "script");
		std::vector<SyntaxError> errors;
		Parser parser(src, &errors);
		auto ast = parser.parse();
		index.complete = parser.structure_ok();
		if (index.complete)
		{
			Indexer indexer(index, src);
			indexer.walk(ast.get());
		}
		if (!errors.empty())
		{
			// The engine's message is "[Syntax error] File ... at line N", the offending line with a caret, then the
			// description, which is all that is needed here.
			const SyntaxError &e = errors.front();
			std::string_view msg(e.what());
			auto nl = msg.rfind('\n');
			if (nl != std::string_view::npos) msg.remove_prefix(nl + 1);
			std::string text = "Syntax error: ";
			text += msg;

			index.has_error = true;
			index.error_line = int(e.line);
			index.error_column = int(e.column);
			index.error_length = int(e.length);
			index.error_message = String(text.data(), intptr_t(text.size()));
		}
	}
	catch (...)
	{
		// Indexing must never take the editor down: anything else just leaves the index empty.
		index = ScriptIndex();
	}
	return index;
}

} // namespace phonometrica
