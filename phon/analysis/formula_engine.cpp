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

#include <cmath>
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
//   Primary = NUMBER | 'x' | 'pi' | 'e'
//           | IDENT '(' Expr (',' Expr)* ')'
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
			if (L.vars)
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
		auto arg1 = pExpr(L);

		NodePtr arg2;
		if (L.tok == Tok::Comma)
		{
			L.next();
			arg2 = pExpr(L);
		}

		if (L.tok != Tok::RPar) {
			throw std::runtime_error("expected ')' after function arguments");
		}
		L.next(); // consume ')'

		bool has_arg2 = (arg2 != nullptr);

		// Arity checks.
		if (func == Func::Pow && !has_arg2) {
			throw std::runtime_error("pow() requires 2 arguments");
		}
		if (func != Func::Pow && func != Func::St && has_arg2) {
			throw std::runtime_error(name + "() takes only 1 argument");
		}

		// st() with 1 arg: default reference = 100 Hz.
		if (func == Func::St && !has_arg2)
		{
			arg2 = std::make_unique<Node>();
			arg2->kind = Node::Kind::Num;
			arg2->num = 100.0;
		}

		auto n = std::make_unique<Node>();
		n->kind = Node::Kind::Call;
		n->func = func;
		n->left = std::move(arg1);
		n->right = std::move(arg2);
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
	return count_vars(n->left.get()) + count_vars(n->right.get());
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
		int l = count_vars(n->left.get()), r = count_vars(n->right.get());
		if (l + r != 1) return false;
		switch (n->func)
		{
		case Func::Abs: case Func::Round: case Func::Floor: case Func::Ceil:
		case Func::Sin: case Func::Cos: case Func::Tan:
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

void FormulaEngine::parse_with(const std::string &formula, const std::vector<std::string> *variables)
{
	if (formula.empty()) {
		throw std::runtime_error("empty formula");
	}

	Lex L;
	L.vars = variables;
	L.cur = formula.c_str();
	L.end = L.cur + formula.size();
	L.next();

	m_root = pExpr(L);

	if (L.tok != Tok::End) {
		throw std::runtime_error("unexpected characters after expression");
	}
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
