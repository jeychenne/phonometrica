// Phonometrica — compute a numeric column of a data table from a formula over up to nine of its numeric columns (see
// FormulaEngine::parse_columns).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Shared by the dataset and concordance views and by scripts.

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
