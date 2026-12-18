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
 * Created: 03/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 * Note: The core architecture and integration logic were designed and authored by Julien Eychenne. Portions of the    *
 * statistical estimation logic in this file were developed with the assistance of Claude Opus 4.6 (Anthropic), based  *
 * on published statistical literature and reference R implementations.                                                *
 * All AI-assisted logic has been manually audited, refactored, and validated against a diverse suite of datasets and  *
 * reference R packages to ensure mathematical accuracy and implementation integrity.                                  *
 * While every effort has been made to ensure reliability, this software is provided without a guarantee of being      *
 * bug-free. In the event that discrepancies or errors are discovered, the author will do his best to address them.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <functional>
#include <cstdlib>
#include <cctype>
#include <limits>
#include <stdexcept>
#include <phon/analysis/formula_engine.hpp>

namespace phonometrica {

static constexpr double PI = 3.14159265358979323846;
static constexpr double E  = 2.71828182845904523536;
static constexpr double NAN_VAL = std::numeric_limits<double>::quiet_NaN();
static constexpr double ZERO = 0.0;

// ── Lexer ──────────────────────────────────────────────────

void FormulaEngine::Lex::next()
{
	// Skip whitespace.
	while (cur < end && std::isspace(static_cast<unsigned char>(*cur))) cur++;

	if (cur >= end) { tok = Tok::End; return; }

	char c = *cur;

	// Number literal.
	if (std::isdigit(static_cast<unsigned char>(c)) ||
	    (c == '.' && cur + 1 < end && std::isdigit(static_cast<unsigned char>(cur[1]))))
	{
		char *ep;
		num = std::strtod(cur, &ep);
		cur = ep;
		tok = Tok::Num;
		return;
	}

	// Identifier (variable, constant, or function name).
	if (std::isalpha(static_cast<unsigned char>(c)) || c == '_')
	{
		const char *start = cur;
		while (cur < end && (std::isalnum(static_cast<unsigned char>(*cur)) || *cur == '_')) cur++;
		id.assign(start, cur);
		tok = Tok::Id;
		return;
	}

	// Single-character tokens.
	cur++;
	switch (c) {
	case '+': tok = Tok::Plus;  return;
	case '-': tok = Tok::Minus; return;
	case '*': tok = Tok::Star;  return;
	case '/': tok = Tok::Slash; return;
	case '^': tok = Tok::Caret; return;
	case '(': tok = Tok::LPar;  return;
	case ')': tok = Tok::RPar;  return;
	case ',': tok = Tok::Comma; return;
	default:
		throw std::runtime_error(std::string("unexpected character: '") + c + "'");
	}
}

// ── Parser ─────────────────────────────────────────────────
//
// Grammar (precedence low → high):
//   Expr   = Term (('+' | '-') Term)*
//   Term   = Unary (('*' | '/') Unary)*
//   Unary  = ('-' | '+') Unary | Power
//   Power  = Primary ('^' Unary)?          (right-associative)
//   Primary = NUMBER | VARIABLE | 'pi' | 'e'
//           | IDENT '(' Expr (',' Expr)* ')'
// VARIABLE is x (parse), one of the names given (parse with variables), or x, y, z / x1 ... x9 (parse_columns).
//           | '(' Expr ')'

FormulaEngine::NodePtr FormulaEngine::pExpr(Lex &L)
{
	auto left = pTerm(L);
	while (L.tok == Tok::Plus || L.tok == Tok::Minus)
	{
		char op = (L.tok == Tok::Plus) ? '+' : '-';
		L.next();
		auto right = pTerm(L);
		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::BinOp;
		n->op = op;
		n->left = std::move(left);
		n->right = std::move(right);
		left = std::move(n);
	}
	return left;
}

FormulaEngine::NodePtr FormulaEngine::pTerm(Lex &L)
{
	auto left = pUnary(L);
	while (L.tok == Tok::Star || L.tok == Tok::Slash)
	{
		char op = (L.tok == Tok::Star) ? '*' : '/';
		L.next();
		auto right = pUnary(L);
		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::BinOp;
		n->op = op;
		n->left = std::move(left);
		n->right = std::move(right);
		left = std::move(n);
	}
	return left;
}

FormulaEngine::NodePtr FormulaEngine::pUnary(Lex &L)
{
	if (L.tok == Tok::Minus)
	{
		L.next();
		auto child = pUnary(L);
		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::Neg;
		n->left = std::move(child);
		return n;
	}
	if (L.tok == Tok::Plus)
	{
		L.next();
		return pUnary(L); // unary + is a no-op
	}
	return pPower(L);
}

FormulaEngine::NodePtr FormulaEngine::pPower(Lex &L)
{
	auto left = pPrimary(L);
	if (L.tok == Tok::Caret)
	{
		L.next();
		auto right = pUnary(L); // right-associative
		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::BinOp;
		n->op = '^';
		n->left = std::move(left);
		n->right = std::move(right);
		return n;
	}
	return left;
}

FormulaEngine::NodePtr FormulaEngine::pPrimary(Lex &L)
{
	// Number literal.
	if (L.tok == Tok::Num)
	{
		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::Num;
		n->num = L.num;
		L.next();
		return n;
	}

	// Identifier: variable, constant, or function call.
	if (L.tok == Tok::Id)
	{
		auto name = L.id;
		L.next();

		// Not followed by '(' → variable or constant.
		if (L.tok != Tok::LPar)
		{
			if (L.columns > 0)
			{
				bool letter = false;
				int col = column_of(name, &letter);
				if (col >= 0)
				{
					if (col >= L.columns)
						throw std::runtime_error("variable '" + name + "' is not bound to a column");
					(letter ? L.letters : L.numbered) = true;
					if (L.letters && L.numbered)
						throw std::runtime_error("use either x, y, z or x1, x2, x3... in a formula, not both");
					L.used |= 1u << col;
					auto n = std::make_unique<Node>();
					n->kind = Node::Kind::Var;
					n->var = col;
					return n;
				}
			}
			else if (L.vars)
			{
				for (size_t i = 0; i < L.vars->size(); i++)
				{
					if ((*L.vars)[i] == name)
					{
						auto n = std::make_unique<Node>();
						n->kind = Node::Kind::Var;
						n->var = int(i);
						return n;
					}
				}
			}
			else if (name == "x")
			{
				auto n = std::make_unique<Node>();
				n->kind = Node::Kind::Var;
				return n;
			}
			if (name == "pi")
			{
				auto n = std::make_unique<Node>();
				n->kind = Node::Kind::Num;
				n->num = PI;
				return n;
			}
			if (name == "e")
			{
				auto n = std::make_unique<Node>();
				n->kind = Node::Kind::Num;
				n->num = E;
				return n;
			}
			throw std::runtime_error("unknown variable: '" + name + "'");
		}

		// Function call.
		auto func = lookupFunc(name);
		L.next(); // consume '('
		std::vector<NodePtr> args;
		args.push_back(pExpr(L));
		while (L.tok == Tok::Comma)
		{
			L.next();
			args.push_back(pExpr(L));
		}

		if (L.tok != Tok::RPar) {
			throw std::runtime_error("expected ')' after function arguments");
		}
		L.next(); // consume ')'

		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::Call;
		n->func = func;

		if (is_variadic(func))
		{
			n->args = std::move(args);
			return n;
		}

		// Arity checks.
		if (func == Func::Pow && args.size() != 2) {
			throw std::runtime_error("pow() requires 2 arguments");
		}
		if (func == Func::St && args.size() > 2) {
			throw std::runtime_error("st() takes 1 or 2 arguments");
		}
		if (func != Func::Pow && func != Func::St && args.size() > 1) {
			throw std::runtime_error(name + "() takes only 1 argument");
		}

		// st() with 1 arg: default reference = 100 Hz.
		if (func == Func::St && args.size() == 1)
		{
			auto ref = std::make_unique<Node>();
			ref->kind = Node::Kind::Num;
			ref->num = 100.0;
			args.push_back(std::move(ref));
		}

		n->left = std::move(args[0]);
		if (args.size() > 1) n->right = std::move(args[1]);
		return n;
	}

	// Parenthesized expression.
	if (L.tok == Tok::LPar)
	{
		L.next();
		auto expr = pExpr(L);
		if (L.tok != Tok::RPar) {
			throw std::runtime_error("expected ')'");
		}
		L.next();
		return expr;
	}

	throw std::runtime_error("expected a number, variable, or function call");
}

// ── Function lookup ────────────────────────────────────────

FormulaEngine::Func FormulaEngine::lookupFunc(const std::string &name)
{
	if (name == "log")   return Func::Log;
	if (name == "log10") return Func::Log10;
	if (name == "log2")  return Func::Log2;
	if (name == "sqrt")  return Func::Sqrt;
	if (name == "abs")   return Func::Abs;
	if (name == "exp")   return Func::Exp;
	if (name == "round") return Func::Round;
	if (name == "floor") return Func::Floor;
	if (name == "ceil")  return Func::Ceil;
	if (name == "bark")  return Func::Bark;
	if (name == "erb")   return Func::Erb;
	if (name == "mel")   return Func::Mel;
	if (name == "st")    return Func::St;
	if (name == "pow")   return Func::Pow;
	if (name == "sin")   return Func::Sin;
	if (name == "cos")   return Func::Cos;
	if (name == "tan")   return Func::Tan;
	if (name == "min")   return Func::Min;
	if (name == "max")   return Func::Max;
	if (name == "mean")  return Func::Mean;
	if (name == "sum")   return Func::Sum;
	if (name == "hypot") return Func::Hypot;
	throw std::runtime_error("unknown function: '" + name + "'");
}

// ── Evaluator ──────────────────────────────────────────────

double FormulaEngine::eval(const Node *n, const double *x)
{
	switch (n->kind)
	{
	case Node::Kind::Num:
		return n->num;

	case Node::Kind::Var:
		return x[n->var];

	case Node::Kind::Neg:
		return -eval(n->left.get(), x);

	case Node::Kind::BinOp:
	{
		double l = eval(n->left.get(), x);
		double r = eval(n->right.get(), x);
		switch (n->op) {
		case '+': return l + r;
		case '-': return l - r;
		case '*': return l * r;
		case '/': return (r == 0.0) ? NAN_VAL : l / r;
		case '^': return std::pow(l, r);
		default:  return NAN_VAL;
		}
	}

	case Node::Kind::Call:
	{
		if (is_variadic(n->func))
		{
			// Any missing argument makes the result missing (std::min and std::max would depend on the order).
			double acc = 0;
			for (size_t i = 0; i < n->args.size(); i++)
			{
				double v = eval(n->args[i].get(), x);
				if (std::isnan(v)) return NAN_VAL;
				switch (n->func)
				{
				case Func::Min:   acc = (i == 0) ? v : std::min(acc, v); break;
				case Func::Max:   acc = (i == 0) ? v : std::max(acc, v); break;
				case Func::Mean:
				case Func::Sum:   acc += v; break;
				case Func::Hypot: acc += v * v; break;
				default: break;
				}
			}
			if (n->func == Func::Mean) return acc / double(n->args.size());
			if (n->func == Func::Hypot) return std::sqrt(acc);
			return acc;
		}

		double a = eval(n->left.get(), x);
		double b = n->right ? eval(n->right.get(), x) : 0.0;

		switch (n->func) {
		case Func::Log:   return (a > 0) ? std::log(a) : NAN_VAL;
		case Func::Log10: return (a > 0) ? std::log10(a) : NAN_VAL;
		case Func::Log2:  return (a > 0) ? std::log2(a) : NAN_VAL;
		case Func::Sqrt:  return (a >= 0) ? std::sqrt(a) : NAN_VAL;
		case Func::Abs:   return std::abs(a);
		case Func::Exp:   return std::exp(a);
		case Func::Round: return std::round(a);
		case Func::Floor: return std::floor(a);
		case Func::Ceil:  return std::ceil(a);
		// Traunmüller (1990): Hz → Bark
		case Func::Bark:  return (a > 0) ? 26.81 / (1.0 + 1960.0 / a) - 0.53 : NAN_VAL;
		// Glasberg & Moore (1990): Hz → ERB-rate
		case Func::Erb:   return 21.4 * std::log10(0.00437 * a + 1.0);
		// O'Shaughnessy (1987): Hz → mel
		case Func::Mel:   return 2595.0 * std::log10(1.0 + a / 700.0);
		// Semitones: st(x) = 12·log₂(x/100), st(x, ref) = 12·log₂(x/ref)
		case Func::St:    return (a > 0 && b > 0) ? 12.0 * std::log2(a / b) : NAN_VAL;
		case Func::Pow:   return std::pow(a, b);
		case Func::Sin:   return std::sin(a);
		case Func::Cos:   return std::cos(a);
		case Func::Tan:   return std::tan(a);
		default:          return NAN_VAL;
		}
	}

	default:
		return NAN_VAL;
	}
}

// ── Inverse ────────────────────────────────────────────────

int FormulaEngine::count_vars(const Node *n)
{
	if (!n) return 0;
	if (n->kind == Node::Kind::Var) return 1;
	int count = count_vars(n->left.get()) + count_vars(n->right.get());
	for (auto &arg : n->args) count += count_vars(arg.get());
	return count;
}

bool FormulaEngine::invertible(const Node *n)
{
	switch (n->kind)
	{
	case Node::Kind::Var:
		return true;
	case Node::Kind::Num:
		return false;
	case Node::Kind::Neg:
		return invertible(n->left.get());
	case Node::Kind::BinOp:
	{
		int l = count_vars(n->left.get()), r = count_vars(n->right.get());
		if (l + r != 1) return false;
		return invertible(l ? n->left.get() : n->right.get());
	}
	case Node::Kind::Call:
	{
		if (is_variadic(n->func)) return false;
		int l = count_vars(n->left.get()), r = count_vars(n->right.get());
		if (l + r != 1) return false;
		switch (n->func)
		{
		case Func::Abs: case Func::Round: case Func::Floor: case Func::Ceil:
		case Func::Sin: case Func::Cos: case Func::Tan:
		case Func::Min: case Func::Max: case Func::Mean: case Func::Sum: case Func::Hypot:
			return false;
		case Func::St:
			return l == 1 && invertible(n->left.get());
		default:
			return invertible(l ? n->left.get() : n->right.get());
		}
	}
	}
	return false;
}

double FormulaEngine::invert(const Node *n, double y)
{
	// Undo the outermost operation, then recurse into the side that holds x.
	switch (n->kind)
	{
	case Node::Kind::Var:
		return y;
	case Node::Kind::Num:
		return NAN_VAL;
	case Node::Kind::Neg:
		return invert(n->left.get(), -y);
	case Node::Kind::BinOp:
	{
		const bool var_left = count_vars(n->left.get()) == 1;
		const Node *v = var_left ? n->left.get() : n->right.get();
		const double c = eval(var_left ? n->right.get() : n->left.get(), &ZERO);
		double target = NAN_VAL;
		switch (n->op)
		{
		case '+': target = y - c; break;
		case '-': target = var_left ? y + c : c - y; break;
		case '*': target = (c == 0.0) ? NAN_VAL : y / c; break;
		case '/': target = var_left ? y * c : ((y == 0.0) ? NAN_VAL : c / y); break;
		case '^':
			if (var_left) target = (c == 0.0) ? NAN_VAL : std::pow(y, 1.0 / c);
			else target = (c > 0 && c != 1.0 && y > 0) ? std::log(y) / std::log(c) : NAN_VAL;
			break;
		default: break;
		}
		return std::isnan(target) ? NAN_VAL : invert(v, target);
	}
	case Node::Kind::Call:
	{
		const bool var_left = count_vars(n->left.get()) == 1;
		const double b = (n->right && var_left) ? eval(n->right.get(), &ZERO) : 0.0;
		double a = NAN_VAL;
		switch (n->func)
		{
		case Func::Log:   a = std::exp(y); break;
		case Func::Log10: a = std::pow(10.0, y); break;
		case Func::Log2:  a = std::pow(2.0, y); break;
		case Func::Sqrt:  a = (y >= 0) ? y * y : NAN_VAL; break;
		case Func::Exp:   a = (y > 0) ? std::log(y) : NAN_VAL; break;
		case Func::Bark:
		{
			double d = 26.81 / (y + 0.53) - 1.0;
			a = (d > 0) ? 1960.0 / d : NAN_VAL;
			break;
		}
		case Func::Erb:   a = (std::pow(10.0, y / 21.4) - 1.0) / 0.00437; break;
		case Func::Mel:   a = 700.0 * (std::pow(10.0, y / 2595.0) - 1.0); break;
		case Func::St:    a = b * std::pow(2.0, y / 12.0); break;
		case Func::Pow:
			if (var_left) a = (b == 0.0) ? NAN_VAL : std::pow(y, 1.0 / b);
			else
			{
				double base = eval(n->left.get(), &ZERO);
				return (base > 0 && base != 1.0 && y > 0) ? invert(n->right.get(), std::log(y) / std::log(base)) : NAN_VAL;
			}
			break;
		default:
			return NAN_VAL;
		}
		return std::isnan(a) ? NAN_VAL : invert(n->left.get(), a);
	}
	}
	return NAN_VAL;
}

bool FormulaEngine::invertible() const
{
	return m_root && invertible(m_root.get());
}

double FormulaEngine::inverse(double y) const
{
	if (!invertible()) return NAN_VAL;
	return invert(m_root.get(), y);
}

std::string FormulaEngine::transformed_unit(const std::string &formula, const std::string &unit)
{
	FormulaEngine engine;
	try { engine.parse(formula); } catch (...) { return unit; }
	const Node *root = engine.m_root.get();
	auto is_x = [](const Node *n) { return n && n->kind == Node::Kind::Var; };
	auto is_num = [](const Node *n) { return n && n->kind == Node::Kind::Num; };

	// f(x)
	if (root->kind == Node::Kind::Call && is_x(root->left.get()))
	{
		switch (root->func)
		{
		case Func::Bark: return "Bark";
		case Func::Erb:  return "ERB";
		case Func::Mel:  return "mel";
		case Func::St:   return "st";
		case Func::Abs: case Func::Round: case Func::Floor: case Func::Ceil:
			return unit;
		case Func::Sin: case Func::Cos: case Func::Tan:
			return std::string();
		case Func::Min: case Func::Max: case Func::Mean: case Func::Sum: case Func::Hypot:
			break;
		case Func::Pow:
			if (is_num(root->right.get()) && !unit.empty())
			{
				double k = root->right->num;
				if (k == 2) return unit + "²";
				if (k == 3) return unit + "³";
			}
			break;
		case Func::Log:   return unit.empty() ? std::string() : "log(" + unit + ")";
		case Func::Log10: return unit.empty() ? std::string() : "log10(" + unit + ")";
		case Func::Log2:  return unit.empty() ? std::string() : "log2(" + unit + ")";
		case Func::Sqrt:  return unit.empty() ? std::string() : "sqrt(" + unit + ")";
		case Func::Exp:   return unit.empty() ? std::string() : "exp(" + unit + ")";
		}
	}
	if (unit.empty()) return std::string();

	// x op c: shifts keep the unit; known scale changes convert it.
	if (root->kind == Node::Kind::BinOp && is_x(root->left.get()) && is_num(root->right.get()))
	{
		const double c = root->right->num;
		switch (root->op)
		{
		case '+': case '-':
			return unit;
		case '/':
			if (c == 1000 && unit == "ms") return "s";
			if (c == 1000 && unit == "Hz") return "kHz";
			if (c == 1000 && unit == "s") return "ks";
			break;
		case '*':
			if (c == 1000 && unit == "s") return "ms";
			if (c == 1000 && unit == "kHz") return "Hz";
			if (c == 0.001 && unit == "ms") return "s";
			if (c == 0.001 && unit == "Hz") return "kHz";
			break;
		case '^':
			if (c == 2) return unit + "²";
			if (c == 3) return unit + "³";
			break;
		default: break;
		}
	}

	// Anything else: the formula, with the unit in place of x (in parentheses if it has operators, like "syll/s").
	const bool wrap = unit.find_first_of(" +-*/^()") != std::string::npos;
	std::string result;
	for (size_t i = 0; i < formula.size(); i++)
	{
		char ch = formula[i];
		bool standalone = ch == 'x'
		        && (i == 0 || !(std::isalnum((unsigned char) formula[i - 1]) || formula[i - 1] == '_'))
		        && (i + 1 >= formula.size() || !(std::isalnum((unsigned char) formula[i + 1]) || formula[i + 1] == '_'));
		if (standalone) result += wrap ? "(" + unit + ")" : unit;
		else result += ch;
	}
	return result;
}

// ── Public interface ───────────────────────────────────────

void FormulaEngine::parse(const std::string &formula)
{
	parse_with(formula, nullptr);
}

void FormulaEngine::parse(const std::string &formula, const std::vector<std::string> &variables)
{
	parse_with(formula, &variables);
}

void FormulaEngine::parse_columns(const std::string &formula, int n)
{
	if (n < 1 || n > max_columns)
		throw std::runtime_error("a formula takes 1 to " + std::to_string(max_columns) + " columns");
	parse_with(formula, nullptr, n);
}

std::vector<int> FormulaEngine::used_columns() const
{
	std::vector<int> result;
	for (int i = 0; i < max_columns; i++)
		if (m_used & (1u << i)) result.push_back(i);
	return result;
}

int FormulaEngine::column_of(const std::string &name, bool *letter)
{
	if (name.size() == 1 && name[0] >= 'x' && name[0] <= 'z')
	{
		if (letter) *letter = true;
		return name[0] - 'x';
	}
	if (name.size() == 2 && name[0] == 'x' && name[1] >= '1' && name[1] <= '9')
	{
		if (letter) *letter = false;
		return name[1] - '1';
	}
	return -1;
}

std::string FormulaEngine::substitute_columns(const std::string &formula, const std::vector<std::string> &names, bool wrap)
{
	const int n = int(names.size());
	std::string result;
	const char *cur = formula.c_str(), *end = cur + formula.size();
	while (cur < end)
	{
		char c = *cur;
		// Numbers are copied whole (so that the e of 1e-3 is not taken for an identifier).
		if (std::isdigit((unsigned char) c) || (c == '.' && cur + 1 < end && std::isdigit((unsigned char) cur[1])))
		{
			char *ep;
			(void) std::strtod(cur, &ep);
			const char *stop = (ep > cur) ? ep : cur + 1;
			result.append(cur, size_t(stop - cur));
			cur = stop;
		}
		else if (std::isalpha((unsigned char) c) || c == '_')
		{
			const char *start = cur;
			while (cur < end && (std::isalnum((unsigned char) *cur) || *cur == '_')) cur++;
			std::string id(start, cur);
			int col = column_of(id);
			if (col >= 0 && col < n)
			{
				auto &name = names[size_t(col)];
				bool paren = wrap && name.find_first_of(" +-*/^(),") != std::string::npos;
				result += paren ? "(" + name + ")" : name;
			}
			else
			{
				result += id;
			}
		}
		else
		{
			result += c;
			cur++;
		}
	}
	return result;
}

std::string FormulaEngine::column_unit(const std::string &formula, const std::vector<std::string> &units)
{
	if (units.empty()) return std::string();
	if (units.size() == 1)
		return transformed_unit(substitute_columns(formula, { "x" }, false), units[0]);

	FormulaEngine engine;
	try { engine.parse_columns(formula, int(units.size())); } catch (...) { return std::string(); }

	// Unit of a sub-expression: known (an empty unit is then "no unit", as for a ratio of two durations), unknown, or
	// a constant (which takes the unit of what it is combined with).
	struct U { bool known = false; bool constant = false; std::string unit; };
	auto known = [](std::string u) { U r; r.known = true; r.unit = std::move(u); return r; };
	auto unknown = []() { return U(); };
	auto constant = []() { U r; r.known = true; r.constant = true; return r; };

	std::function<U(const Node *)> infer = [&](const Node *n) -> U {
		switch (n->kind)
		{
		case Node::Kind::Num:
			return constant();
		case Node::Kind::Var:
		{
			auto &u = units[size_t(n->var)];
			return u.empty() ? unknown() : known(u);
		}
		case Node::Kind::Neg:
			return infer(n->left.get());
		case Node::Kind::BinOp:
		{
			U l = infer(n->left.get()), r = infer(n->right.get());
			if (!l.known || !r.known) return unknown();
			if (l.constant && r.constant) return constant();
			switch (n->op)
			{
			case '+': case '-':
				if (l.constant) return r;
				if (r.constant) return l;
				return (l.unit == r.unit) ? l : unknown();
			case '*':
				if (l.constant) return r;
				if (r.constant) return l;
				if (l.unit.empty()) return r;
				if (r.unit.empty()) return l;
				return unknown();
			case '/':
				if (r.constant) return l;
				if (l.unit == r.unit && !l.constant) return known(std::string());
				if (r.unit.empty() && !r.constant) return l;
				return unknown();
			case '^':
				if (!r.constant || l.constant) return unknown();
				if (l.unit.empty()) return l;
				if (n->right->kind == Node::Kind::Num && n->right->num == 2) return known(l.unit + "²");
				if (n->right->kind == Node::Kind::Num && n->right->num == 3) return known(l.unit + "³");
				return unknown();
			default:
				return unknown();
			}
		}
		case Node::Kind::Call:
		{
			if (is_variadic(n->func))
			{
				U result = constant();
				for (auto &arg : n->args)
				{
					U a = infer(arg.get());
					if (!a.known) return unknown();
					if (a.constant) continue;
					if (result.constant) result = a;
					else if (result.unit != a.unit) return unknown();
				}
				return result;
			}
			U a = infer(n->left.get());
			switch (n->func)
			{
			case Func::Bark: return known("Bark");
			case Func::Erb:  return known("ERB");
			case Func::Mel:  return known("mel");
			case Func::St:   return known("st");
			case Func::Abs: case Func::Round: case Func::Floor: case Func::Ceil:
				return a;
			case Func::Sqrt:
				if (a.known && !a.constant)
				{
					const std::string sq = "²";
					if (a.unit.empty()) return a;
					if (a.unit.size() > sq.size() && a.unit.compare(a.unit.size() - sq.size(), sq.size(), sq) == 0)
						return known(a.unit.substr(0, a.unit.size() - sq.size()));
				}
				return a.constant ? a : unknown();
			default:
				// log, exp, trigonometry: no unit for an argument that has none.
				if (a.known && (a.constant || a.unit.empty())) return a;
				return unknown();
			}
		}
		}
		return unknown();
	};

	U u = infer(engine.m_root.get());
	if (u.known) return u.constant ? std::string() : u.unit;
	for (auto &unit : units)
		if (unit.empty()) return std::string();
	return substitute_columns(formula, units, true);
}

void FormulaEngine::parse_with(const std::string &formula, const std::vector<std::string> *variables, int columns)
{
	if (formula.empty()) {
		throw std::runtime_error("empty formula");
	}

	Lex L;
	L.vars = variables;
	L.columns = columns;
	L.cur = formula.c_str();
	L.end = L.cur + formula.size();
	L.next();

	m_root = pExpr(L);

	if (L.tok != Tok::End) {
		throw std::runtime_error("unexpected characters after expression");
	}
	m_used = L.used;
}

double FormulaEngine::evaluate(double x) const
{
	if (!m_root) return NAN_VAL;
	return eval(m_root.get(), &x);
}

double FormulaEngine::evaluate(std::span<const double> values) const
{
	if (!m_root) return NAN_VAL;
	return eval(m_root.get(), values.data());
}

std::string FormulaEngine::validate(const std::string &formula)
{
	try {
		FormulaEngine engine;
		engine.parse(formula);
		return {};
	}
	catch (const std::runtime_error &e) {
		return e.what();
	}
}

std::string FormulaEngine::validate_columns(const std::string &formula, int n)
{
	try {
		FormulaEngine engine;
		engine.parse_columns(formula, n);
		return {};
	}
	catch (const std::runtime_error &e) {
		return e.what();
	}
}

std::string FormulaEngine::validate(const std::string &formula, const std::vector<std::string> &variables)
{
	try {
		FormulaEngine engine;
		engine.parse(formula, variables);
		return {};
	}
	catch (const std::runtime_error &e) {
		return e.what();
	}
}

} // namespace phonometrica
