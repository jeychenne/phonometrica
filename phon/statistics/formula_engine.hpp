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
 * Purpose: Lightweight expression evaluator for column transformations. Parses a formula string into an AST and       *
 *          evaluates it for a given value of x. Supports standard math functions, phonetic scale conversions          *
 *          (bark, erb, mel, st), and the constants pi and e.                                                          *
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

#ifndef PHONOMETRICA_FORMULA_ENGINE_HPP
#define PHONOMETRICA_FORMULA_ENGINE_HPP

#include <memory>
#include <span>
#include <string>
#include <vector>

namespace phonometrica {

class FormulaEngine
{
public:

	/// Parse a formula string (e.g. "log(x)", "bark(x)", "x / 1000").
	/// The variable `x` represents the cell value.
	/// Throws std::runtime_error on syntax errors.
	void parse(const std::string &formula);

	/// Parse a formula of several variables, named in `variables` (e.g. {"t", "x"}): evaluate them with
	/// evaluate(values), whose values come in the same order. invertible(), inverse() and transformed_unit() are
	/// meant for formulas of x only.
	void parse(const std::string &formula, const std::vector<std::string> &variables);

	/// Parse a formula over `n` columns (1 ≤ n ≤ 9): the variables are x1 ... xn, and x, y, z are aliases of x1, x2,
	/// x3. A formula uses one style or the other, and a variable beyond xn is an error ("not bound to a column").
	/// Evaluate it with evaluate(values), the values of x1 ... xn in that order.
	void parse_columns(const std::string &formula, int n);

	/// Indices (0-based) of the columns read by a formula parsed with parse_columns().
	std::vector<int> used_columns() const;

	/// Evaluate the parsed formula for a given value of x.
	/// Returns NaN for domain errors (e.g. log of a negative number).
	double evaluate(double x) const;

	/// Evaluate a formula parsed with variable names, given their values in the same order.
	double evaluate(std::span<const double> values) const;

	/// True if the formula can be undone: x appears once, and only through invertible operations (log, exp, sqrt,
	/// powers, bark, erb, mel, st, + − × ÷), not through abs, round, floor or ceil.
	bool invertible() const;

	/// The value of x for which evaluate(x) would give `y`: the back-transformation (NaN if there is none).
	double inverse(double y) const;

	/// Unit of the values computed by `formula` from values whose unit is `unit`: "log(ms)" for log(x) on "ms", "Bark"
	/// for bark(x), "s" for x/1000 on "ms", "ms²" for x^2... Empty if `unit` is empty and the formula gives no unit of
	/// its own.
	static std::string transformed_unit(const std::string &formula, const std::string &unit);

	/// Validate a formula without keeping the result.
	/// Returns an empty string on success, or an error message on failure.
	static std::string validate(const std::string &formula);
	static std::string validate(const std::string &formula, const std::vector<std::string> &variables);
	static std::string validate_columns(const std::string &formula, int n);

	/// `formula` (over `names.size()` columns, see parse_columns()) with each variable replaced by the name in `names`,
	/// e.g. "y - x" with {"F1", "F2"} gives "F2 - F1". With `wrap`, a name that holds a space or an operator is put in
	/// parentheses. Numbers, function names and constants are kept as they are.
	static std::string substitute_columns(const std::string &formula, const std::vector<std::string> &names, bool wrap);

	/// Unit of the values computed by `formula` over columns whose units are `units` (see parse_columns()). One column:
	/// transformed_unit(). Several: "Hz" for y - x on two columns in Hz, no unit for y / x on two columns in Hz, "Hz²"
	/// for x^2 on Hz; otherwise the formula with the units in place of the variables if every column has one.
	static std::string column_unit(const std::string &formula, const std::vector<std::string> &units);

	/// Maximum number of columns of a formula.
	static constexpr int max_columns = 9;

private:

	struct Node;
	using NodePtr = std::unique_ptr<Node>;

	enum class Func {
		Log, Log10, Log2, Sqrt, Abs, Exp, Round, Floor, Ceil,
		Bark, Erb, Mel, St, Pow, Sin, Cos, Tan,
		// Functions of any number of arguments (in Node::args).
		Min, Max, Mean, Sum, Hypot
	};

	static bool is_variadic(Func f) { return f >= Func::Min; }

	struct Node {
		enum class Kind { Num, Var, BinOp, Neg, Call };
		Kind kind;
		double num = 0;
		char op = 0;
		Func func = Func::Log;
		int var = 0;          // index of the variable (Kind::Var)
		NodePtr left, right;
		std::vector<NodePtr> args;   // arguments of a variadic function
	};

	enum class Tok { Num, Id, Plus, Minus, Star, Slash, Caret, LPar, RPar, Comma, End };

	struct Lex {
		const char *cur = nullptr;
		const char *end = nullptr;
		Tok tok = Tok::End;
		double num = 0;
		std::string id;
		const std::vector<std::string> *vars = nullptr;   // variable names; null: x only
		int columns = 0;          // parse_columns(): number of columns (x1 ... xn, aliases x, y, z)
		unsigned used = 0;        // parse_columns(): bit mask of the columns read
		bool letters = false;     // parse_columns(): the formula uses x, y, z
		bool numbered = false;    // parse_columns(): the formula uses x1, x2...

		void next();
	};

	void parse_with(const std::string &formula, const std::vector<std::string> *variables, int columns = 0);

	// Column of the variable `name` in a formula over columns (x, y, z: 0, 1, 2; x1 ... x9: 0 ... 8), or -1. `letter`
	// says which style the name has.
	static int column_of(const std::string &name, bool *letter = nullptr);

	static NodePtr pExpr(Lex &L);
	static NodePtr pTerm(Lex &L);
	static NodePtr pUnary(Lex &L);
	static NodePtr pPower(Lex &L);
	static NodePtr pPrimary(Lex &L);

	static double eval(const Node *n, const double *x);
	static int count_vars(const Node *n);
	static bool invertible(const Node *n);
	static double invert(const Node *n, double y);
	static Func lookupFunc(const std::string &name);

	NodePtr m_root;
	unsigned m_used = 0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FORMULA_ENGINE_HPP
