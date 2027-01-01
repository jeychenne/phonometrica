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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cmath>
#include <phon/statistics/formula_engine.hpp>
#include <phon/application/column_formula.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/dataset.hpp>

namespace phonometrica {

static std::string to_std(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

std::vector<double> evaluate_formula(const DataTable &table, const String &formula, const Array<intptr_t> &columns,
                                     intptr_t *nan_count)
{
	const intptr_t ncol = columns.size();
	for (intptr_t k = 0; k < ncol; k++)
	{
		if (columns[k] < 0 || columns[k] >= table.column_count())
			throw error("Column index % is out of range", columns[k] + 1);
		if (auto ds = dynamic_cast<const Dataset*>(&table); ds && !ds->is_numeric(columns[k]))
			throw error("Column \"%\" is not numeric", table.get_header(columns[k]));
	}

	FormulaEngine engine;
	engine.parse_columns(to_std(formula), int(ncol));

	const intptr_t nrow = table.row_count();
	std::vector<double> result(static_cast<size_t>(nrow));
	std::vector<double> values(static_cast<size_t>(ncol));
	intptr_t nans = 0;

	for (intptr_t i = 0; i < nrow; i++)
	{
		bool missing = false;
		for (intptr_t k = 0; k < ncol; k++)
		{
			values[size_t(k)] = table.get_number(i, columns[k]);
			missing = missing || std::isnan(values[size_t(k)]);
		}
		double y = missing ? std::nan("") : engine.evaluate(values);
		result[size_t(i)] = y;
		if (std::isnan(y) && !missing) nans++;
	}

	if (nan_count) *nan_count = nans;
	return result;
}

FormulaColumnResult compute_formula_column(DataTable &table, const String &formula, const Array<intptr_t> &columns,
                                           const String &name)
{
	if (name.empty())
		throw error("The new column needs a name");

	FormulaColumnResult result;
	auto values = evaluate_formula(table, formula, columns, &result.nan_count);

	// One column: the canonical form in x (x1 → x), which back-transformation reads.
	std::string expression = to_std(formula);
	if (columns.size() == 1)
		expression = FormulaEngine::substitute_columns(expression, { "x" }, false);

	if (auto ds = dynamic_cast<Dataset*>(&table))
		ds->add_numeric_column(name, values);
	else if (auto conc = dynamic_cast<Concordance*>(&table))
		conc->add_numeric_column(name, values);
	else
		throw error("Cannot add a column to this kind of table");

	result.column = table.find_column(name);
	if (result.column < 0) return result;

	std::vector<std::string> units;
	for (auto j : columns)
		units.push_back(to_std(table.get_unit(j)));
	table.set_unit(result.column, String(FormulaEngine::column_unit(expression, units).c_str()));

	ColumnOrigin origin;
	origin.expression = String(expression.c_str());
	origin.source = table.get_header(columns[0]);
	origin.source_unit = table.get_unit(columns[0]);
	for (intptr_t k = 1; k < columns.size(); k++)
	{
		origin.more_sources.append(table.get_header(columns[k]));
		origin.more_units.append(table.get_unit(columns[k]));
	}
	table.set_origin(result.column, origin);

	return result;
}

} // namespace phonometrica
