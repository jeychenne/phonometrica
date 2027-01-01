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
 * Created: 18/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the formula engine over several columns (phon/statistics/formula_engine.cpp): the x, y, z *
 *          and x1 ... x9 variables, unbound variables, the functions of several values, the substitution of column    *
 *          names and the units of the results.                                                                        *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <phon/statistics/formula_engine.hpp>
#include <phon/application/data_table.hpp>
#include <phon/utils/xml.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static bool close(double a, double b)
{
	return std::abs(a - b) <= 1e-12 * std::max(1.0, std::abs(b));
}

static double eval(const std::string &formula, std::vector<double> values)
{
	FormulaEngine engine;
	engine.parse_columns(formula, int(values.size()));
	return engine.evaluate(values);
}

static void check_unit(const std::string &formula, const std::vector<std::string> &units, const std::string &expected)
{
	auto unit = FormulaEngine::column_unit(formula, units);
	check(unit == expected, "unit of " + formula + ": \"" + unit + "\" (expected \"" + expected + "\")");
}

int main()
{
	// Variables.
	check(close(eval("y - x", { 300, 2200 }), 1900), "y - x");
	check(close(eval("x2 - x1", { 300, 2200 }), 1900), "x2 - x1");
	check(close(eval("x / y", { 120, 80 }), 1.5), "x / y");
	check(close(eval("z", { 1, 2, 3 }), 3), "z is the third column");
	check(close(eval("x9 - x1", { 1, 2, 3, 4, 5, 6, 7, 8, 90 }), 89), "x9 - x1 over nine columns");
	check(close(eval("sqrt((x1-x3)^2 + (x2-x4)^2)", { 3, 4, 0, 0 }), 5), "Euclidean distance over four columns");
	check(close(eval("log(x1)", { std::exp(2.0) }), 2), "x1 over one column");

	// Errors.
	check(!FormulaEngine::validate_columns("y - x", 1).empty(), "y over one column is refused");
	check(FormulaEngine::validate_columns("y - x", 1).find("not bound") != std::string::npos,
	      "the message says the variable is not bound");
	check(!FormulaEngine::validate_columns("x4", 3).empty(), "x4 over three columns is refused");
	check(!FormulaEngine::validate_columns("x + x2", 2).empty(), "x and x2 in one formula are refused");
	check(!FormulaEngine::validate_columns("w + x", 2).empty(), "an unknown variable is refused");
	check(!FormulaEngine::validate_columns("x10", 9).empty(), "x10 is not a variable");
	check(!FormulaEngine::validate_columns("x", 10).empty(), "ten columns are refused");
	check(FormulaEngine::validate_columns("x + e + pi", 1).empty(), "constants are still available");
	check(!FormulaEngine::validate_columns("log(x, y)", 2).empty(), "log() takes one argument");
	check(!FormulaEngine::validate_columns("pow(x)", 1).empty(), "pow() requires two arguments");

	// Columns read.
	{
		FormulaEngine engine;
		engine.parse_columns("x + z", 3);
		auto used = engine.used_columns();
		check(used == std::vector<int>({ 0, 2 }), "x + z reads columns 1 and 3");
	}

	// Functions of several values.
	check(close(eval("min(x, y, z)", { 3, 1, 2 }), 1), "min");
	check(close(eval("max(x, y, z)", { 3, 1, 2 }), 3), "max");
	check(close(eval("mean(x, y, z)", { 3, 1, 2 }), 2), "mean");
	check(close(eval("sum(x, y, z)", { 3, 1, 2 }), 6), "sum");
	check(close(eval("hypot(x, y)", { 3, 4 }), 5), "hypot");
	check(close(eval("max(x)", { 7 }), 7), "max of one value");
	check(std::isnan(eval("min(x, y)", { NAN, 1 })), "min with a missing value is missing");
	check(std::isnan(eval("min(x, y)", { 1, NAN })), "min with a missing value is missing, whatever the order");
	check(std::isnan(eval("y / x", { 0, 1 })), "division by zero is missing");
	{
		FormulaEngine engine;
		engine.parse_columns("max(x, 0)", 1);
		check(!engine.invertible(), "max() cannot be back-transformed");
	}

	// One column: back-transformation still works with x1.
	{
		FormulaEngine engine;
		engine.parse_columns("log(x1)", 1);
		check(engine.invertible() && close(engine.inverse(2.0), std::exp(2.0)), "log(x1) is invertible");
	}

	// Substitution of column names.
	check(FormulaEngine::substitute_columns("y - x", { "F1", "F2" }, false) == "F2 - F1", "y - x names F2 - F1");
	check(FormulaEngine::substitute_columns("x2/x1", { "a", "b" }, false) == "b/a", "x2/x1 names b/a");
	check(FormulaEngine::substitute_columns("exp(x) + 1e3*y", { "dur", "F0" }, false) == "exp(dur) + 1e3*F0",
	      "function names and numbers are kept");
	check(FormulaEngine::substitute_columns("x/y", { "F1 (Hz)", "dur" }, true) == "(F1 (Hz))/dur",
	      "names with spaces are wrapped when asked");
	check(FormulaEngine::substitute_columns("log(x1)", { "x" }, false) == "log(x)", "canonical form of one column");

	// Units.
	check_unit("log(x)", { "ms" }, "log(ms)");
	check_unit("x1/1000", { "ms" }, "s");
	check_unit("y - x", { "Hz", "Hz" }, "Hz");
	check_unit("y / x", { "Hz", "Hz" }, "");
	check_unit("2 * (y - x)", { "Hz", "Hz" }, "Hz");
	check_unit("mean(x, y, z)", { "Hz", "Hz", "Hz" }, "Hz");
	check_unit("hypot(x, y)", { "Hz", "Hz" }, "Hz");
	check_unit("sqrt((x1-x3)^2 + (x2-x4)^2)", { "Hz", "Hz", "Hz", "Hz" }, "Hz");
	check_unit("bark(y) - bark(x)", { "Hz", "Hz" }, "Bark");
	check_unit("log(y / x)", { "ms", "ms" }, "");
	check_unit("x/y", { "syll", "s" }, "syll/s");
	check_unit("x*y", { "Hz", "ms" }, "Hz*ms");
	check_unit("y - x", { "Hz", "" }, "");

	// The further input columns of an origin are saved as <Input> elements and read back.
	{
		ColumnOrigin origin;
		origin.expression = String("y - x");
		origin.source = String("F1");
		origin.source_unit = String("Hz");
		origin.more_sources.append(String("F2 (x)"));
		origin.more_units.append(String("Hz"));
		xml_document doc;
		auto node = doc.append_child("Origin");
		write_origin_inputs(node, origin);
		ColumnOrigin back;
		read_origin_inputs(node, back);
		check(back.more_sources.size() == 1 && back.more_sources[0] == "F2 (x)" && back.more_units[0] == "Hz",
		      "input columns are saved and read back");
		check(!back.single() && origin.more_sources.size() == 1, "an origin over two columns is not single");
		xml_document old_doc;
		ColumnOrigin legacy;
		read_origin_inputs(old_doc.append_child("Origin"), legacy);
		check(legacy.single(), "an origin saved without inputs is single");
	}

	if (g_failures == 0)
		std::printf("formula engine: all tests passed\n");
	else
		std::printf("formula engine: %d test(s) FAILED\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
