// Phonometrica engine — the names of a script (see name_resolver.hpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/language/name_resolver.hpp>

#include <phon/engine/compile/ast.hpp>
#include <phon/engine/compile/parser.hpp>
#include <phon/engine/compile/source.hpp>
#include <phon/engine/types/atom.hpp>

#include <algorithm>
#include <map>
#include <unordered_map>

namespace phonometrica {

namespace {

// The class of the value of an expression.
constexpr int UNKNOWN = -1;
constexpr int NO_VALUE = -2;      // null, which says nothing about the class of a variable
constexpr int OTHER_CLASS = -3;   // a class that the script does not declare

class Resolver final
{
public:

	Resolver(std::string_view text, const TokenScan &scan, ScriptNames &out) : m_text(text), m_scan(scan), m_out(out) {}

	void run(StatementList *script)
	{
		declare_top_level(script);
		walk_statements(script->statements);
		link_fields();
		link_options();
		std::stable_sort(m_out.uses.begin(), m_out.uses.end(), [](const NameUse &a, const NameUse &b) { return a.pos < b.pos; });
	}

private:

	struct Local
	{
		uint32_t id;
		int name;
	};

	// What is known of the value of a variable.
	struct Value
	{
		int klass = UNKNOWN;         // from its declaration (`x as T`)
		std::vector<Ast *> values;   // all those that it gets
		bool opaque = false;         // it also gets values that are not known
		bool visited = false;
	};

	// --- tokens ---
	std::string_view text_of(int token) const
	{
		auto &t = m_scan.tokens[size_t(token)];
		return m_text.substr(size_t(t.pos), size_t(t.length));
	}

	// The first token at (line, column) or after it. A line of the tree is counted from 1.
	int token_from(int line, int column) const
	{
		auto it = std::lower_bound(m_scan.tokens.begin(), m_scan.tokens.end(), std::pair(line - 1, column),
		                           [](const ScanToken &t, const std::pair<int, int> &p) {
			                           return t.line != p.first ? t.line < p.first : t.column < p.second;
		                           });
		return int(it - m_scan.tokens.begin());
	}

	// The first token from (line, column) that is the name `name`, or -1. A name always follows a few keywords.
	int name_token(int line, int column, Symbol name) const
	{
		return name_token(token_from(line, column), name);
	}
	int name_token(int from, Symbol name) const
	{
		const std::string_view want = symbol_name(name);
		for (int i = from; i < int(m_scan.tokens.size()); i++)
			if (m_scan.tokens[size_t(i)].style == ScanStyle::Identifier && text_of(i) == want)
				return i;
		return -1;
	}

	// The token of the name of an option given in a call, or -1. The name may be a word of the language (`to = "b"`), which
	// the scan does not mark as a name: it is found at its own place.
	int option_token(NamedArgument *n) const
	{
		const int at = token_from(n->line, n->column);
		if (at < int(m_scan.tokens.size()) && text_of(at) == symbol_name(n->name))
			return at;
		return name_token(at, n->name);
	}

	// The last token before the end of a node.
	int last_token(const Ast *node) const { return token_from(node->end_line, node->end_column) - 1; }

	// --- names ---
	int add_name(NameSort sort, std::string_view name)
	{
		ScriptName n;
		n.sort = sort;
		n.name = std::string(name);
		m_out.names.push_back(std::move(n));
		m_values.emplace_back();
		return int(m_out.names.size()) - 1;
	}

	NameUse *use(int token, int name, bool declaration = false)
	{
		if (token < 0 || token >= int(m_scan.tokens.size()))
			return nullptr;
		auto &t = m_scan.tokens[size_t(token)];
		NameUse u;
		u.pos = t.pos;
		u.length = t.length;
		u.line = t.line;
		u.column = t.column;
		u.name = name;
		u.declaration = declaration;
		m_out.uses.push_back(u);
		return &m_out.uses.back();
	}

	int external(Symbol name)
	{
		auto [it, added] = m_external.try_emplace(name.id, 0);
		if (added)
			it->second = add_name(NameSort::External, symbol_name(name));
		return it->second;
	}

	// A name declared at the top level, once for all its declarations.
	int module_name(Symbol name, NameSort sort)
	{
		auto [it, added] = m_module.try_emplace(name.id, 0);
		if (added)
			it->second = add_name(sort, symbol_name(name));
		return it->second;
	}

	int member(const std::string &module, Symbol name)
	{
		auto [it, added] = m_members.try_emplace({module, name.id}, 0);
		if (added)
		{
			it->second = add_name(NameSort::Imported, symbol_name(name));
			m_out.names.back().module = module;
			m_out.names.back().member = std::string(symbol_name(name));
		}
		return it->second;
	}

	int find(Symbol name)
	{
		for (auto it = m_locals.rbegin(); it != m_locals.rend(); ++it)
			if (it->id == name.id)
				return it->name;
		if (auto it = m_module.find(name.id); it != m_module.end())
			return it->second;
		if (auto it = m_imported.find(name.id); it != m_imported.end())
			return it->second;
		if (auto it = m_aliases.find(name.id); it != m_aliases.end())
			return it->second;
		return external(name);
	}

	int declare_local(Symbol name, NameSort sort, int token)
	{
		int n = add_name(sort, symbol_name(name));
		m_out.names.back().local = true;
		m_locals.push_back({name.id, n});
		use(token, n, true);
		return n;
	}

	// The names declared at the top level can be used before their declaration.
	void declare_top_level(StatementList *script)
	{
		for (auto &s : script->statements)
			if (auto *i = s->as<ImportStatement>())
				declare_import(i);
		m_top_level = true;
		declare_variables(script);
		for (auto &s : script->statements)
		{
			if (auto *f = s->as<FunctionDefinition>(); f && !f->is_anonymous())
			{
				int n = module_name(f->name, NameSort::Function);
				if (f->modifier == DeclModifier::Local)
					m_out.names[size_t(n)].is_private = true;
			}
			else if (auto *c = s->as<ClassDeclaration>())
			{
				int n = module_name(c->name, NameSort::Class);
				if (c->modifier == DeclModifier::Local)
					m_out.names[size_t(n)].is_private = true;
				m_classes[n] = c;
				for (auto &m : c->methods)
					if (auto *f = m->as<FunctionDefinition>(); f && !f->is_anonymous())
						module_name(f->name, NameSort::Function);
				for (auto &f : c->fields)
					if (auto *fd = f->as<FieldDeclaration>())
						field(n, fd->name);
			}
		}
	}

	// `var` in a block of the top level declares a name that is known in the whole script, except in a condition.
	void declare_variables(Ast *node)
	{
		if (!node)
			return;
		switch (node->kind)
		{
		case NodeKind::StatementList:
			for (auto &s : node->as<StatementList>()->statements)
				declare_variables(s.get());
			break;
		case NodeKind::Declaration:
		{
			auto *d = node->as<Declaration>();
			int n = module_name(d->name, d->is_const ? NameSort::Constant : NameSort::Variable);
			if (d->modifier == DeclModifier::Local)
				m_out.names[size_t(n)].is_private = true;
			else if (d->modifier == DeclModifier::Global)
				m_out.names[size_t(n)].is_global = true;
			break;
		}
		case NodeKind::IfStatement:
			for (auto &b : node->as<IfStatement>()->bodies)
				declare_variables(b.get());
			declare_variables(node->as<IfStatement>()->else_body.get());
			break;
		case NodeKind::WhileStatement: declare_variables(node->as<WhileStatement>()->body.get()); break;
		case NodeKind::RepeatStatement: declare_variables(node->as<RepeatStatement>()->body.get()); break;
		case NodeKind::ForNumeric: declare_variables(node->as<ForNumeric>()->body.get()); break;
		case NodeKind::ForEach: declare_variables(node->as<ForEach>()->body.get()); break;
		case NodeKind::DebugStatement: declare_variables(node->as<DebugStatement>()->body.get()); break;
		case NodeKind::TryStatement:
			declare_variables(node->as<TryStatement>()->body.get());
			for (auto &c : node->as<TryStatement>()->catches)
				declare_variables(c->as<CatchClause>()->body.get());
			declare_variables(node->as<TryStatement>()->finally_body.get());
			break;
		default: break;
		}
	}

	void declare_import(ImportStatement *s)
	{
		int token = token_from(s->line, s->column) + 1;
		for (auto &c : s->clauses)
		{
			const std::string module(symbol_name(c.module));
			m_out.modules.push_back(module);
			token = name_token(token, c.module);
			if (token < 0)
				return;
			int m = add_name(NameSort::Module, module);
			m_out.names.back().module = module;
			use(token++, m, true);
			if (c.alias != NO_SYMBOL)
			{
				token = name_token(token, c.alias);
				m = add_name(NameSort::Module, symbol_name(c.alias));
				m_out.names.back().module = module;
				m_out.names.back().alias = true;
				use(token++, m, true);
			}
			m_aliases[(c.alias != NO_SYMBOL ? c.alias : c.module).id] = m;
			if (c.for_all)
				m_out.opened.push_back(module);
			for (auto [name, rename] : c.names)
			{
				token = name_token(token, name);
				int n = member(module, name);
				use(token++, n);
				if (rename != NO_SYMBOL)
				{
					token = name_token(token, rename);
					n = add_name(NameSort::Imported, symbol_name(rename));
					m_out.names.back().module = module;
					m_out.names.back().member = std::string(symbol_name(name));
					m_out.names.back().alias = true;
					use(token++, n, true);
				}
				m_imported[(rename != NO_SYMBOL ? rename : name).id] = n;
			}
		}
	}

	// --- fields ---
	int field(int klass, Symbol name)
	{
		auto [it, added] = m_fields.try_emplace({klass, name.id}, 0);
		if (added)
		{
			it->second = add_name(NameSort::Field, symbol_name(name));
			m_out.names.back().parent = klass;
		}
		return it->second;
	}

	int parent_class(int klass) const
	{
		auto it = m_classes.find(klass);
		if (it == m_classes.end() || !it->second->parent)
			return UNKNOWN;
		auto *v = it->second->parent->as<Variable>();
		if (!v)
			return OTHER_CLASS;
		auto p = m_module.find(v->name.id);
		return p != m_module.end() && m_classes.count(p->second) ? p->second : OTHER_CLASS;
	}

	// The class of an expression: a ScriptName, or one of the constants above.
	int class_of(Ast *node, int depth = 0)
	{
		if (!node || depth > 20)
			return UNKNOWN;
		switch (node->kind)
		{
		case NodeKind::NullLiteral: return NO_VALUE;
		case NodeKind::BoolLiteral: case NodeKind::IntegerLiteral: case NodeKind::FloatLiteral: case NodeKind::StringLiteral:
		case NodeKind::StringInterpolation: case NodeKind::ListLiteral: case NodeKind::ListComprehension:
		case NodeKind::ArrayLiteral: case NodeKind::TableLiteral: case NodeKind::SetLiteral: case NodeKind::ConcatExpression:
			return OTHER_CLASS;
		case NodeKind::ThisExpression:
		{
			auto it = m_this.find(node);
			return it != m_this.end() ? it->second : UNKNOWN;
		}
		case NodeKind::Variable:
		{
			auto it = m_resolved.find(node);
			return it != m_resolved.end() ? class_of_name(it->second, depth) : UNKNOWN;
		}
		case NodeKind::CastExpression: return class_of_type(node->as<CastExpression>()->type.get());
		case NodeKind::CallExpression:
		{
			auto it = m_resolved.find(node->as<CallExpression>()->callee.get());
			return it != m_resolved.end() && m_classes.count(it->second) ? it->second : UNKNOWN;
		}
		case NodeKind::FieldAccess:
		{
			auto it = m_field_types.find(field_of(node->as<FieldAccess>(), depth + 1).first);
			return it != m_field_types.end() ? class_of_type(it->second) : UNKNOWN;
		}
		default: return UNKNOWN;
		}
	}

	int class_of_name(int name, int depth)
	{
		if (m_classes.count(name))
			return OTHER_CLASS; // the class itself, not one of its objects
		if (m_values[size_t(name)].klass != UNKNOWN)
			return m_values[size_t(name)].klass;
		if (m_values[size_t(name)].opaque || m_values[size_t(name)].visited)
			return UNKNOWN;
		m_values[size_t(name)].visited = true;
		int result = UNKNOWN;
		bool first = true;
		for (Ast *value : m_values[size_t(name)].values)
		{
			int c = class_of(value, depth + 1);
			if (c == NO_VALUE)
				continue;
			if (c == UNKNOWN || (!first && c != result))
			{
				result = UNKNOWN;
				break;
			}
			result = c;
			first = false;
		}
		m_values[size_t(name)].visited = false;
		return result;
	}

	int class_of_type(Ast *type) const
	{
		if (!type)
			return UNKNOWN;
		if (auto *v = type->as<Variable>())
		{
			if (symbol_name(v->name) == "Object")
				return UNKNOWN;
			if (auto it = m_module.find(v->name.id); it != m_module.end() && m_classes.count(it->second))
				return it->second;
			// It may be the class of a module.
			return m_imported.count(v->name.id) || !m_out.opened.empty() ? UNKNOWN : OTHER_CLASS;
		}
		return UNKNOWN;
	}

	// The field that `x.name` is, and whether this is a guess.
	std::pair<int, bool> field_of(FieldAccess *node, int depth = 0)
	{
		const int klass = class_of(node->object.get(), depth);
		if (klass >= 0)
		{
			for (int c = klass, n = 0; c >= 0 && n < 100; c = parent_class(c), n++)
				if (auto it = m_fields.find({c, node->name.id}); it != m_fields.end())
					return {it->second, false};
			// Also in a class that is based on it: `this.x` in a method of the base class.
			return {other_field(node->name), true};
		}
		if (klass == UNKNOWN)
		{
			int found = -1, count = 0;
			for (auto &[key, name] : m_fields)
				if (key.second == node->name.id && key.first >= 0)
					found = name, count++;
			if (count == 1)
				return {found, true};
		}
		return {other_field(node->name), klass == UNKNOWN};
	}

	int other_field(Symbol name) { return field(-1, name); }

	void link_fields()
	{
		for (auto *node : m_accesses)
		{
			auto [name, uncertain] = field_of(node);
			if (auto *u = use(last_token(node), name))
			{
				u->uncertain = uncertain;
				u->write = m_written.count(node) > 0;
			}
		}
	}

	// `f(x, size = 2)`: the option is that of a function of the script, whose versions share the names of their options.
	void link_options()
	{
		for (auto &[name, node] : m_classes)
		{
			ScriptClass c;
			c.name = name;
			if (auto it = m_resolved.find(node->parent.get()); node->parent && it != m_resolved.end())
				c.base = it->second;
			if (const int parent = parent_class(name); parent >= 0)
				c.parent = parent;
			else if (parent == OTHER_CLASS)
			{
				auto *v = node->parent->as<Variable>();
				const auto base = v ? symbol_name(v->name) : std::string_view();
				c.is_error = base == "Error";
				c.unknown_base = !c.is_error && base != "Object";
			}
			for (auto &m : node->methods)
				if (auto *f = m->as<FunctionDefinition>(); f && !f->is_anonymous())
					c.has_init = c.has_init || symbol_name(f->name) == "init";
			m_out.classes.push_back(c);
		}
		std::map<std::pair<int, std::string>, int> external;
		for (auto &o : m_options)
		{
			if (o.token < 0)
				continue; // the name was not found among the tokens
			auto &call = m_out.calls[o.call];
			const std::string name(text_of(o.token));
			int target = -1;
			if (call.name >= 0 && m_classes.count(call.name))
			{
				// `Vowel(label = "i")`: a field, or an option of `init`.
				target = m_out.named_argument(call.name, name);
				const ScriptClass *c = m_out.class_of(call.name);
				for (int n = 0; c->parent >= 0 && n < 100; n++)
					c = m_out.class_of(c->parent);
				// If the class is based on one of a module, the workspace knows its fields.
				const bool other = target < 0 && c->is_error && name == "message";
				if (other)
					target = other_field(intern(name));
				if (target >= 0)
				{
					if (auto *u = use(o.token, target))
					{
						u->uncertain = other;
						u->write = m_out.names[size_t(target)].sort == NameSort::Field;
						call.options.push_back(*u);
					}
					continue;
				}
			}
			if (auto it = m_option_names.find({call.name, name}); it != m_option_names.end())
				target = it->second;
			else
			{
				auto [pos, added] = external.try_emplace({call.name, name}, 0);
				if (added)
				{
					pos->second = add_name(NameSort::Option, name);
					m_out.names.back().parent = call.name;
				}
				target = pos->second;
			}
			if (auto *u = use(o.token, target))
				call.options.push_back(*u);
		}
	}

	// --- statements ---
	void walk_statements(AstList &statements)
	{
		bool over = false;
		for (auto &s : statements)
		{
			if (over)
			{
				int first = token_from(s->line, s->column), last = last_token(statements.back().get());
				if (first >= 0 && last >= first)
				{
					auto &a = m_scan.tokens[size_t(first)], &b = m_scan.tokens[size_t(last)];
					m_out.unreachable.emplace_back(a.pos, b.pos + b.length - a.pos);
				}
				over = false;
				for (auto it = &s; it != statements.data() + statements.size(); ++it)
					walk(it->get());
				return;
			}
			walk(s.get());
			over = s->is<ReturnStatement>() || s->is<ThrowStatement>() || s->is<LoopControl>();
		}
	}

	void walk_all(AstList &list)
	{
		for (auto &n : list)
			walk(n.get());
	}

	template<class F>
	void block(F &&f)
	{
		const size_t count = m_locals.size();
		const bool top = m_top_level, in_function = m_in_function;
		m_top_level = false;
		f();
		m_top_level = top;
		m_in_function = in_function;
		m_locals.resize(count);
	}

	void walk_type(Ast *type)
	{
		if (auto *v = type ? type->as<Variable>() : nullptr)
			walk_variable(v, true);
		else
			walk(type);
	}

	void walk_variable(Variable *v, bool type = false)
	{
		int n = -1;
		if (type) // a variable of a function does not hide a type
		{
			auto it = m_module.find(v->name.id);
			auto im = m_imported.find(v->name.id);
			n = it != m_module.end() ? it->second : im != m_imported.end() ? im->second : external(v->name);
		}
		else
			n = find(v->name);
		m_resolved[v] = n;
		if (auto *u = use(name_token(v->line, v->column, v->name), n))
			u->write = m_written.count(v) > 0;
	}

	// The name of the type, as it is written.
	std::string type_text(Ast *type) const
	{
		if (!type)
			return std::string();
		int first = token_from(type->line, type->column), last = last_token(type);
		if (type->is<FieldAccess>() && first >= 2)
			first -= 2;
		std::string s;
		for (int i = std::max(first, 0); i <= last && i < int(m_scan.tokens.size()); i++)
			s += text_of(i);
		return s;
	}

	void set_type(int name, Ast *type)
	{
		if (type)
			m_values[size_t(name)].klass = class_of_type(type);
	}

	// A variable declared by a condition, which also gives its value.
	void walk_condition(Ast *cond)
	{
		if (auto *d = cond->as<Declaration>())
		{
			// The value is calculated in the scope around the condition, then the variable exists (as in the lowering).
			walk(d->init.get());
			int n = declare_local(d->name, NameSort::Variable, name_token(d->line, d->column, d->name));
			m_values[size_t(n)].values.push_back(d->init.get());
		}
		else
			walk(cond);
	}

	void walk_function(FunctionDefinition *f, int name, bool is_method = false)
	{
		const size_t index = m_out.functions.size();
		if (name >= 0)
		{
			FunctionVersion v;
			v.name = name;
			v.is_method = is_method;
			v.klass = is_method ? m_class : -1;
			int token = name_token(f->line, f->column, f->name);
			if (token >= 0)
				v.pos = m_scan.tokens[size_t(token)].pos;
			m_out.functions.push_back(std::move(v));
		}
		block([&] {
			m_in_function = true;
			for (auto &a : f->params)
			{
				auto *p = a->as<Parameter>();
				const int token = name_token(p->line, p->column, p->name);
				int n = -1;
				const std::string text(symbol_name(p->name));
				if (p->default_value && name >= 0)
				{
					// The versions of a function share their options, since a call names them.
					if (auto it = m_option_names.find({name, text}); it != m_option_names.end())
					{
						n = it->second;
						m_locals.push_back({p->name.id, n});
						use(token, n, true);
					}
				}
				// Those of the versions of `init` of a class too, which can be given by name.
				const bool of_init = is_method && !p->default_value && symbol_name(f->name) == "init";
				if (auto it = m_init_names.find({m_class, text}); of_init && it != m_init_names.end())
				{
					n = it->second;
					m_locals.push_back({p->name.id, n});
					use(token, n, true);
					// Its type may be another one in each version.
					m_values[size_t(n)].klass = UNKNOWN;
					m_values[size_t(n)].opaque = true;
				}
				const bool again = n >= 0 && of_init;
				if (n < 0)
					n = declare_local(p->name, NameSort::Parameter, token);
				if (of_init)
					m_init_names[{m_class, text}] = n;
				walk_type(p->type.get());
				if (p->variadic)
					m_values[size_t(n)].klass = OTHER_CLASS;
				else if (!again)
					set_type(n, p->type.get());
				if (!p->type)
					m_values[size_t(n)].opaque = true;
				if (name >= 0)
				{
					auto &v = m_out.functions[index];
					if (p->default_value)
					{
						v.options.push_back({text, n});
						m_option_names[{name, text}] = n;
					}
					else
						v.parameters.push_back({text, type_text(p->type.get()), p->by_ref, n});
					v.variadic = v.variadic || p->variadic;
				}
			}
			for (auto &a : f->params)
				walk(a->as<Parameter>()->default_value.get());
			walk_type(f->return_type.get());
			const bool saved = m_gives_value;
			m_gives_value = false;
			walk(f->body.get());
			auto *body = f->body ? f->body->as<StatementList>() : nullptr;
			if (body && !body->statements.empty() && body->statements.back()->is<ThrowStatement>())
				m_gives_value = true;
			if (name >= 0)
				m_out.functions[index].gives_value = m_gives_value || f->incomplete;
			m_gives_value = saved;
		});
	}

	void walk_class(ClassDeclaration *c)
	{
		const int klass = m_module[c->name.id];
		use(name_token(c->line, c->column, c->name), klass, true);
		walk_type(c->parent.get());
		const int saved = m_class;
		m_class = klass;
		for (auto &a : c->fields)
		{
			auto *f = a->as<FieldDeclaration>();
			if (!f)
				continue;
			const int n = field(klass, f->name);
			m_out.names[size_t(n)].is_private = f->is_private;
			use(name_token(f->line, f->column, f->name), n, true);
			walk_type(f->type.get());
			if (f->type)
				m_field_types[n] = f->type.get();
			block([&] {
				m_in_function = true;
				walk(f->default_value.get());
			});
			block([&] {
				m_in_function = true;
				walk(f->getter.get());
			});
			block([&] {
				m_in_function = true;
				if (f->setter_param != NO_SYMBOL)
				{
					// `set(v)`: the parameter is the third token of the accessor, whose position is not in the tree.
					int token = setter_token(f);
					int p = declare_local(f->setter_param, NameSort::Parameter, token);
					set_type(p, f->setter_param_type ? f->setter_param_type.get() : f->type.get());
					walk_type(f->setter_param_type.get());
				}
				walk(f->setter.get());
			});
		}
		for (auto &a : c->methods)
			if (auto *f = a->as<FunctionDefinition>(); f && !f->is_anonymous())
			{
				const int n = m_module[f->name.id];
				use(name_token(f->line, f->column, f->name), n, true);
				walk_function(f, n, true);
			}
		m_class = saved;
	}

	int setter_token(FieldDeclaration *f) const
	{
		for (int i = token_from(f->line, f->column); i + 2 < int(m_scan.tokens.size()); i++)
			if (m_scan.tokens[size_t(i)].first && text_of(i) == "set" && text_of(i + 1) == "(")
				return name_token(i + 2, f->setter_param);
		return -1;
	}

	void walk_call(CallExpression *c, bool value_used)
	{
		walk(c->callee.get());
		auto *v = c->callee->as<Variable>();
		int name = v ? m_resolved[v] : -1;
		if (auto *f = c->callee->as<FieldAccess>())
			if (auto it = m_resolved.find(f); it != m_resolved.end())
				name = it->second; // `module.f(x)`
		const size_t index = m_out.calls.size();
		FunctionCall call;
		call.name = name;
		int token = v ? name_token(v->line, v->column, v->name) : last_token(c->callee.get());
		if (token >= 0 && token < int(m_scan.tokens.size()))
		{
			call.pos = m_scan.tokens[size_t(token)].pos;
			call.length = m_scan.tokens[size_t(token)].length;
		}
		call.arguments = int(c->args.size());
		call.value_used = value_used;
		for (auto &a : c->args)
			call.splat = call.splat || a->is<SplatExpression>();
		m_out.calls.push_back(std::move(call));
		walk_all(c->args);
		for (auto &o : c->options)
		{
			auto *n = o->as<NamedArgument>();
			m_options.push_back({index, option_token(n)});
			walk(n->value.get());
		}
	}

	void walk(Ast *node)
	{
		if (!node)
			return;
		switch (node->kind)
		{
		case NodeKind::NullLiteral: case NodeKind::BoolLiteral: case NodeKind::IntegerLiteral: case NodeKind::FloatLiteral:
		case NodeKind::StringLiteral: case NodeKind::LoopControl:
		case NodeKind::ImportStatement: // see declare_import()
			break;
		case NodeKind::ThisExpression: m_this[node] = m_class; break;
		case NodeKind::Variable: walk_variable(node->as<Variable>()); break;
		case NodeKind::StringInterpolation: walk_all(node->as<StringInterpolation>()->parts); break;
		case NodeKind::ListLiteral: walk_all(node->as<ListLiteral>()->items); break;
		case NodeKind::ArrayLiteral: walk_all(node->as<ArrayLiteral>()->elems); break;
		case NodeKind::SetLiteral: walk_all(node->as<SetLiteral>()->items); break;
		case NodeKind::ConcatExpression: walk_all(node->as<ConcatExpression>()->parts); break;
		case NodeKind::TableLiteral:
			walk_all(node->as<TableLiteral>()->keys);
			walk_all(node->as<TableLiteral>()->values);
			break;
		case NodeKind::ListComprehension:
		{
			auto *c = node->as<ListComprehension>();
			walk(c->collection.get());
			walk(c->start.get());
			walk(c->stop.get());
			walk(c->step.get());
			block([&] {
				int token = token_from(c->yield_expr->end_line, c->yield_expr->end_column) + 1; // after `for`
				if (c->key != NO_SYMBOL)
				{
					token = name_token(token, c->key);
					m_values[size_t(declare_local(c->key, NameSort::Variable, token++))].opaque = true;
				}
				m_values[size_t(declare_local(c->value, NameSort::Variable, name_token(token, c->value)))].opaque = true;
				walk(c->filter.get());
				walk(c->yield_expr.get());
				walk(c->else_expr.get());
			});
			break;
		}
		case NodeKind::UnaryExpression: walk(node->as<UnaryExpression>()->operand.get()); break;
		case NodeKind::BinaryExpression:
			walk(node->as<BinaryExpression>()->lhs.get());
			walk(node->as<BinaryExpression>()->rhs.get());
			break;
		case NodeKind::IsExpression:
			walk(node->as<IsExpression>()->expr.get());
			walk_type(node->as<IsExpression>()->type.get());
			break;
		case NodeKind::CastExpression:
			walk(node->as<CastExpression>()->expr.get());
			walk_type(node->as<CastExpression>()->type.get());
			break;
		case NodeKind::IndexExpression:
			walk(node->as<IndexExpression>()->object.get());
			walk_all(node->as<IndexExpression>()->indices);
			break;
		case NodeKind::SliceExpression:
			walk(node->as<SliceExpression>()->start.get());
			walk(node->as<SliceExpression>()->stop.get());
			walk(node->as<SliceExpression>()->step.get());
			break;
		case NodeKind::FieldAccess:
		{
			auto *f = node->as<FieldAccess>();
			walk(f->object.get());
			if (auto *v = f->object->as<Variable>())
			{
				auto &n = m_out.names[size_t(m_resolved[v])];
				if (n.sort == NameSort::Module)
				{
					const std::string module = n.module;
					const int m = member(module, f->name);
					m_resolved[f] = m;
					if (auto *u = use(last_token(f), m))
						u->write = m_written.count(f) > 0;
					break;
				}
			}
			m_accesses.push_back(f);
			break;
		}
		case NodeKind::CallExpression: walk_call(node->as<CallExpression>(), true); break;
		case NodeKind::SplatExpression: walk(node->as<SplatExpression>()->expr.get()); break;
		case NodeKind::RefExpression:
			walk(node->as<RefExpression>()->expr.get());
			break;
		case NodeKind::NamedArgument: walk(node->as<NamedArgument>()->value.get()); break;
		case NodeKind::ConditionalExpression:
			walk_all(node->as<ConditionalExpression>()->conds);
			walk_all(node->as<ConditionalExpression>()->values);
			walk(node->as<ConditionalExpression>()->else_value.get());
			break;
		case NodeKind::FunctionDefinition:
		{
			auto *f = node->as<FunctionDefinition>();
			if (f->is_anonymous())
			{
				walk_function(f, -1);
				break;
			}
			const int token = name_token(f->line, f->column, f->name);
			// In a block, even at the top level, a function is a variable of the block.
			int n = m_top_level ? m_module[f->name.id] : -1;
			if (n >= 0)
				use(token, n, true);
			else
				n = declare_local(f->name, NameSort::Function, token);
			walk_function(f, n);
			break;
		}
		case NodeKind::StatementList:
		{
			auto *list = node->as<StatementList>();
			block([&] {
				walk_statements(list->statements);
			});
			break;
		}
		case NodeKind::Declaration:
		{
			auto *d = node->as<Declaration>();
			const int token = name_token(d->line, d->column, d->name);
			int n = -1;
			if (!m_in_function)
			{
				n = m_module[d->name.id];
				use(token, n, true);
			}
			else
			{
				// As in the lowering: the variable exists once its first value is calculated, so that a use of its name
				// in this value (`var x = x + 1`, `if var m = next(m) then`) is the variable that it hides. A function is
				// the exception: its body calls the function through the variable.
				const bool in_scope = d->init && d->init->is<FunctionDefinition>();
				if (!in_scope)
					walk(d->init.get());
				n = declare_local(d->name, d->is_const ? NameSort::Constant : NameSort::Variable, token);
				m_out.names[size_t(n)].plain = true;
				if (d->init)
					m_values[size_t(n)].values.push_back(d->init.get());
				if (in_scope)
					walk(d->init.get());
				break;
			}
			if (d->init)
				m_values[size_t(n)].values.push_back(d->init.get());
			walk(d->init.get());
			break;
		}
		case NodeKind::Assignment:
		{
			auto *a = node->as<Assignment>();
			if (a->op == Lexeme::Assign)
				m_written.insert({a->target.get(), true});
			walk(a->target.get());
			walk(a->value.get());
			if (auto *v = a->target->as<Variable>())
			{
				auto &value = m_values[size_t(m_resolved[v])];
				if (a->op == Lexeme::Assign)
					value.values.push_back(a->value.get());
			}
			break;
		}
		case NodeKind::ExpressionStatement:
			if (auto *c = node->as<ExpressionStatement>()->expr->as<CallExpression>())
				walk_call(c, false);
			else
				walk(node->as<ExpressionStatement>()->expr.get());
			break;
		case NodeKind::IfStatement:
		{
			auto *s = node->as<IfStatement>();
			for (size_t i = 0; i < s->conds.size(); i++)
				block([&] {
					walk_condition(s->conds[i].get());
					walk(s->bodies[i].get());
				});
			walk(s->else_body.get());
			break;
		}
		case NodeKind::WhileStatement:
			block([&] {
				walk_condition(node->as<WhileStatement>()->cond.get());
				walk(node->as<WhileStatement>()->body.get());
			});
			break;
		case NodeKind::RepeatStatement:
			walk(node->as<RepeatStatement>()->body.get());
			walk(node->as<RepeatStatement>()->cond.get());
			break;
		case NodeKind::ForNumeric:
		{
			auto *s = node->as<ForNumeric>();
			walk(s->start.get());
			walk(s->stop.get());
			walk(s->step.get());
			block([&] {
				int n = declare_local(s->var, NameSort::Variable, name_token(s->line, s->column, s->var));
				m_values[size_t(n)].klass = OTHER_CLASS;
				walk(s->body.get());
			});
			break;
		}
		case NodeKind::ForEach:
		{
			auto *s = node->as<ForEach>();
			walk(s->collection.get());
			block([&] {
				int token = token_from(s->line, s->column);
				if (s->key != NO_SYMBOL)
				{
					token = name_token(token, s->key);
					m_values[size_t(declare_local(s->key, NameSort::Variable, token++))].opaque = true;
				}
				m_values[size_t(declare_local(s->value, NameSort::Variable, name_token(token, s->value)))].opaque = true;
				walk(s->body.get());
			});
			break;
		}
		case NodeKind::ReturnStatement:
			if (node->as<ReturnStatement>()->expr)
				m_gives_value = true;
			walk(node->as<ReturnStatement>()->expr.get());
			break;
		case NodeKind::ClassDeclaration:
			if (m_classes.count(m_module.count(node->as<ClassDeclaration>()->name.id) ? m_module[node->as<ClassDeclaration>()->name.id] : -1))
				walk_class(node->as<ClassDeclaration>());
			break;
		case NodeKind::TryStatement:
		{
			auto *s = node->as<TryStatement>();
			walk(s->body.get());
			for (auto &a : s->catches)
			{
				auto *c = a->as<CatchClause>();
				walk_type(c->type.get());
				block([&] {
					if (c->name != NO_SYMBOL)
					{
						int n = declare_local(c->name, NameSort::Variable, name_token(c->line, c->column, c->name));
						set_type(n, c->type.get());
						m_values[size_t(n)].opaque = true;
					}
					walk(c->body.get());
				});
			}
			walk(s->finally_body.get());
			break;
		}
		case NodeKind::ThrowStatement: walk(node->as<ThrowStatement>()->expr.get()); break;
		case NodeKind::SpawnExpression:
			// The result of the call is that of the thread.
			if (auto *c = node->as<SpawnExpression>()->call->as<CallExpression>())
				walk_call(c, false);
			else
				walk(node->as<SpawnExpression>()->call.get());
			break;
		case NodeKind::DebugStatement: block([&] { walk(node->as<DebugStatement>()->body.get()); }); break;
		case NodeKind::Parameter: case NodeKind::FieldDeclaration: case NodeKind::CatchClause:
			break; // walked with their parent
		}
	}

	struct Option
	{
		size_t call;
		int token;
	};

	std::string_view m_text;
	const TokenScan &m_scan;
	ScriptNames &m_out;

	std::vector<Local> m_locals;
	std::unordered_map<uint32_t, int> m_module, m_imported, m_aliases, m_external;
	std::map<std::pair<std::string, uint32_t>, int> m_members;
	std::map<int, ClassDeclaration *> m_classes;               // by the number of their name
	std::map<std::pair<int, uint32_t>, int> m_fields;          // by class (-1: another one) and name
	std::unordered_map<int, Ast *> m_field_types;
	std::vector<Value> m_values;                               // for each name
	std::unordered_map<Ast *, int> m_resolved;                 // the names of the variables of the tree
	std::unordered_map<Ast *, int> m_this;
	std::unordered_map<Ast *, bool> m_written;
	std::vector<FieldAccess *> m_accesses;
	std::vector<Option> m_options;
	std::map<std::pair<int, std::string>, int> m_option_names; // of the functions of the script
	std::map<std::pair<int, std::string>, int> m_init_names;   // the parameters of the methods `init`, by class
	int m_class = UNKNOWN;
	bool m_top_level = false;    // directly at the top level, not in a block
	bool m_in_function = false;
	bool m_gives_value = false;
};

} // namespace

const NameUse *ScriptNames::at(intptr_t pos) const
{
	auto it = std::upper_bound(uses.begin(), uses.end(), pos, [](intptr_t p, const NameUse &u) { return p < u.pos; });
	if (it == uses.begin())
		return nullptr;
	--it;
	return pos <= it->pos + it->length ? &*it : nullptr;
}

std::vector<NameUse> ScriptNames::uses_of(int name) const
{
	std::vector<NameUse> result;
	for (auto &u : uses)
		if (u.name == name)
			result.push_back(u);
	return result;
}

const NameUse *ScriptNames::declaration(int name) const
{
	for (auto &u : uses)
		if (u.name == name && u.declaration)
			return &u;
	return nullptr;
}

int ScriptNames::public_name(std::string_view name) const
{
	for (size_t i = 0; i < names.size(); i++)
	{
		auto &n = names[i];
		if (n.name == name && !n.local && !n.is_private && (n.sort == NameSort::Function || n.sort == NameSort::Class ||
		                                                    n.sort == NameSort::Variable || n.sort == NameSort::Constant))
			return int(i);
	}
	return -1;
}

const ScriptClass *ScriptNames::class_of(int name) const
{
	for (auto &c : classes)
		if (c.name == name)
			return &c;
	return nullptr;
}

int ScriptNames::init_argument(int klass, std::string_view name) const
{
	for (auto &f : functions)
		if (f.klass == klass && names[size_t(f.name)].name == "init")
		{
			for (size_t i = 0; i < f.parameters.size(); i++)
				if (f.parameters[i].name == name && !(f.variadic && i + 1 == f.parameters.size()))
					return f.parameters[i].id;
			for (auto &o : f.options)
				if (o.name == name)
					return o.id;
		}
	return -1;
}

int ScriptNames::own_field(int klass, std::string_view name) const
{
	for (size_t i = 0; i < names.size(); i++)
		if (names[i].sort == NameSort::Field && names[i].parent == klass && names[i].name == name)
			return int(i);
	return -1;
}

int ScriptNames::named_argument(int klass, std::string_view name) const
{
	std::vector<int> chain;
	bool has_init = false;
	for (auto *c = class_of(klass); c && chain.size() < 100; c = c->parent < 0 ? nullptr : class_of(c->parent))
	{
		chain.push_back(c->name);
		has_init = has_init || c->has_init;
	}
	for (int c : chain)
		if (const int n = has_init ? init_argument(c, name) : own_field(c, name); n >= 0)
			return n;
	return -1;
}

bool ScriptNames::is_init_parameter(int name) const
{
	for (auto &f : functions)
		if (f.klass >= 0 && names[size_t(f.name)].name == "init")
			for (auto &p : f.parameters)
				if (p.id == name)
					return true;
	return false;
}

int ScriptNames::external(std::string_view name) const
{
	for (size_t i = 0; i < names.size(); i++)
		if (names[i].sort == NameSort::External && names[i].name == name)
			return int(i);
	return -1;
}

ScriptNames resolve_names(std::string_view text, const TokenScan &scan)
{
	ScriptNames result;
	try
	{
		auto source = Source::from_string(std::string(text), "script");
		std::vector<SyntaxError> errors;
		Parser parser(source, &errors);
		AutoAst tree = parser.parse();
		if (!parser.structure_ok())
			return result;
		if (auto *script = tree->as<StatementList>())
		{
			Resolver(text, scan, result).run(script);
			result.complete = true;
			result.valid = errors.empty();
		}
	}
	catch (const std::exception &)
	{
		result = ScriptNames();
	}
	return result;
}

} // namespace phonometrica
