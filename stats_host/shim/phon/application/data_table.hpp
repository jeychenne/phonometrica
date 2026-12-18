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
 * Created: 19/07/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless stand-in for the application's DataTable (MIGRATION_NOTES step 4b). This header SHADOWS           *
 * phon/application/data_table.hpp in the phon_stats build (the shim include directory precedes the repository root),  *
 * so the analysis layer compiles against the NEW engine without dragging in the old-engine Document/VFS hierarchy.    *
 * It provides exactly the surface phon/analysis consumes — get_cell / row_count / column_count / get_header, all      *
 * 0-based, cells as strings — backed by a separator-delimited text file (tab by default, like the real Dataset).      *
 * Column-type suffixes (.num/.bool/.text) are stripped from headers for name parity; cells keep their raw file text   *
 * (the real Dataset re-stringifies parsed numerics, which only differs for cosmetic forms like "2.0" vs "2";          *
 * the fitting layer re-parses numerics from text either way). Boolean columns are NOT normalized to "true"/"false"    *
 * — none of the statistics test data uses .bool columns.                                                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_HEADLESS_DATA_TABLE_HPP
#define PHONOMETRICA_HEADLESS_DATA_TABLE_HPP

#include <string_view>
#include <phon/array.hpp>
#include <phon/string.hpp>

namespace phonometrica {

// Real-API parity (see the application's DataTable): how a column was computed by a transformation.
struct ColumnOrigin
{
	String source;
	String expression;
	String source_unit;
	Array<String> more_sources;
	Array<String> more_units;

	bool empty() const { return expression.empty(); }
	bool single() const { return more_sources.empty(); }
};

class DataTable
{
public:
	DataTable() = default;

	// Load `path` immediately (tab-separated unless the extension is ".csv2"-style
	// comma data; the statistics test data is tab-separated with a .csv extension,
	// exactly like the real Dataset's default separator).
	explicit DataTable(String path, String separator = String("\t"));

	intptr_t row_count() const { return m_rows.size(); }

	intptr_t column_count() const { return m_labels.size(); }

	String get_header(intptr_t j) const { return m_labels.at(j); }

	String get_cell(intptr_t i, intptr_t j) const { return m_rows.at(i).at(j); }

	// Real-API parity: the cell as a number, NaN if missing or not numeric. Headless cells are the file's text, so
	// this parses it (the application's concordances return their stored values instead).
	double get_number(intptr_t i, intptr_t j) const;

	const String &path() const { return m_path; }

	// Real-API parity: headless tables have no units or column origins.
	String get_unit(intptr_t) const { return String(); }
	ColumnOrigin get_origin(intptr_t) const { return ColumnOrigin(); }

	// Real-API parity: headless tables have no row series (only long-layout
	// concordances do), so AR(1) GAMs default to one series.
	intptr_t row_series(intptr_t) const { return -1; }

	// Real-API parity: the missing-value tokens (empty, "nan", "NaN", "NA",
	// "undefined", "--undefined--"), shared with the fitting code.
	static bool is_missing_value_token(std::string_view cell);

	// Lazy-load parity with the real Document API: data is already in memory.
	void open() {}

	// True if every non-missing cell in column `j` parses as a finite double
	// (the same rule the fitting layer applies row-wise). Used by get_column.
	bool is_numeric(intptr_t j) const;

	// Append a column (the old add_text_column/add_numeric_column surface used by
	// the script-level add_column native). Sizes are checked by the caller.
	void add_text_column(const String &name, const Array<String> &cells);
	// Numeric cells serialize like the real Dataset::get_cell: NaN -> "nan",
	// integral -> integer form, else the double's default conversion.
	void add_numeric_column(const String &name, const double *values, intptr_t n);

	// Give a column-less table `n` empty rows, so columns can then be added
	// (the real Dataset::create_empty). No-op on a table that has columns.
	void set_row_count(intptr_t n)
	{
		if (m_labels.size() == 0) m_rows = Array<Array<String>>(n, Array<String>());
	}

private:
	String m_path;
	Array<String> m_labels;
	Array<Array<String>> m_rows;
};

// The script-visible subtype `load()` returns (the real app's CSV-backed table).
// Single non-virtual inheritance so the boxed payload upcasts to DataTable at the
// dispatch boundary.
struct Dataset final : DataTable
{
	using DataTable::DataTable;
	Dataset() = default;
	explicit Dataset(const DataTable &other) : DataTable(other) {}
};

} // namespace phonometrica

#endif // PHONOMETRICA_HEADLESS_DATA_TABLE_HPP
