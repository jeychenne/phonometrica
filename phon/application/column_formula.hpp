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
 * Purpose: Compute a numeric column of a data table from a formula over up to nine of its numeric                     *
 *          columns (see FormulaEngine::parse_columns). Shared by the dataset and concordance views and by scripts.    *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_COLUMN_FORMULA_HPP
#define PHONOMETRICA_COLUMN_FORMULA_HPP

#include <phon/application/data_table.hpp>

namespace phonometrica {

/// The result of compute_formula_column().
struct FormulaColumnResult
{
	intptr_t column = -1;     // index of the new column
	intptr_t nan_count = 0;   // rows whose result is missing although all their inputs are numbers
};

/// Values of `formula` over the columns `columns` (those of x1, x2... in that order: see
/// FormulaEngine::parse_columns), one per row, read as stored (get_number). A row with a missing input gives NaN.
std::vector<double> evaluate_formula(const DataTable &table, const String &formula, const Array<intptr_t> &columns,
                                     intptr_t *nan_count = nullptr);

/// Add a numeric column named `name` to `table` (a Dataset or a Concordance) with the values of `formula` over
/// `columns`, and set its unit and its origin. A formula over one column is stored in x, so that results computed
/// from the new column can be shown back on the original scale.
FormulaColumnResult compute_formula_column(DataTable &table, const String &formula, const Array<intptr_t> &columns,
                                           const String &name);

} // namespace phonometrica

#endif // PHONOMETRICA_COLUMN_FORMULA_HPP
