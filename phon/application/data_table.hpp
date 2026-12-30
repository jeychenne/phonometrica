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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: Abstract base class for tabular datasets, where each column represents a variable and each row represents  *
 * an observation. Derived classes are Dataset, which represents a CSV file, and Concordance, which is the base        *
 * for all the types of concordances available in Phonometrica.                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_DATA_TABLE_HPP
#define PHONOMETRICA_DATA_TABLE_HPP

#include <phon/application/vfs.hpp>

namespace phonometrica {

class Runtime;


/// Lightweight description of a filter rule, stored in the application layer
/// (no Qt dependency). Serialized in the project XML as view metadata.
struct FilterRuleData
{
	String column;          // column header name
	String op;              // ==, !=, <, <=, >, >=, contains, !contains, matches, in
	String value;           // threshold or pattern (unused for "in")
	Array<String> set_values;  // factor levels (only for "in")
};


/// How a column was computed from other columns by a formula (the Transform dialog): its source column, the formula
/// ("log(x)", "y - x") and the unit of the source. A formula over several columns also has the other columns (those of
/// y, z or x2 ... x9) and their units. The origin of a one-column formula, written in x, lets results be shown back on
/// the original scale.
struct ColumnOrigin
{
	String source;               // the column of x (x1)
	String expression;
	String source_unit;
	Array<String> more_sources;  // the columns of x2, x3... (formulas over several columns)
	Array<String> more_units;    // their units, in the same order

	bool empty() const { return expression.empty(); }

	/// True if the column was computed from a single column.
	bool single() const { return more_sources.empty(); }
};

/// Write the further input columns of `origin` (more_sources) as <Input column="..." unit="..."/> children of `node`.
void write_origin_inputs(xml_node node, const ColumnOrigin &origin);

/// Read the <Input> children of `node` into origin.more_sources and origin.more_units.
void read_origin_inputs(xml_node node, ColumnOrigin &origin);


namespace utils { class XlsxRowWriter; }

class DataTable : public Document
{
public:

	explicit DataTable(Directory *parent, String path = String());

	void from_xml(xml_node root, const String &project_dir);

	virtual String get_header(intptr_t j) const = 0;

	/// Cell (i, j) as text, formatted for display (a concordance rounds measurements to the display precision).
	/// Use it for categorical values and for what the user sees; analyses read numbers with get_number().
	virtual String get_cell(intptr_t i, intptr_t j) const = 0;

	/// Cell (i, j) as a number, at the precision the table stores it, or NaN if the cell is missing or not numeric.
	/// The default parses get_cell(); tables that store numbers return them directly (a concordance does not round
	/// its measurements to the display precision here).
	virtual double get_number(intptr_t i, intptr_t j) const { return parse_numeric_cell(get_cell(i, j).view()); }

	virtual void set_cell(intptr_t i, intptr_t j, const String &value) = 0;

	virtual intptr_t row_count() const = 0;

	virtual intptr_t column_count() const = 0;

	virtual bool empty() const = 0;

	// ── Units ────────────────────────────────────────────────────────
	// A column may have a unit: a free label such as "Hz", "ms" or "log(ms)". It is not part of the column's name
	// (formulas, filters and scripts use the name alone) and values are never converted: it only says how to read
	// them. In CSV files, the unit follows the name in the header: "F1 [Hz]" (written so; "F1::Hz" is read too).

	/// Unit of column j (0-based), or an empty string.
	virtual String get_unit(intptr_t j) const { (void) j; return String(); }

	/// Set the unit of column j (0-based); empty removes it. Tables that cannot store units ignore it.
	virtual void set_unit(intptr_t j, const String &unit) { (void) j; (void) unit; }

	/// Origin of column j (0-based) if it was computed by a transformation; empty otherwise.
	virtual ColumnOrigin get_origin(intptr_t j) const { (void) j; return ColumnOrigin(); }

	/// Record the origin of column j (0-based). Tables that cannot store it ignore it.
	virtual void set_origin(intptr_t j, const ColumnOrigin &origin) { (void) j; (void) origin; }

	/// The header of column j as written in a CSV file: the name followed by " [unit]" if the column has a unit.
	String header_with_unit(intptr_t j) const;

	/// Split a header read from a file into a name and a unit: "F1 [Hz]" and "F1::Hz" give ("F1", "Hz"). The unit is
	/// empty if the header has none (a bracket counts only at the end of the header, after a space).
	static std::pair<String, String> split_unit(const String &header);

	/// Write the table as CSV. With `units`, headers carry their units ("F1 [Hz]").
	virtual void to_csv(const String &path, const String &sep, bool units = true);

	/// Write the table to an XLSX file with one sheet, named `sheet` or, if it is empty, after the table (see
	/// default_sheet_name()). A file with this name is replaced.
	void to_xlsx(const String &path, const String &sheet = String(), bool units = true) const;

	/// Name of the sheet for this table in an XLSX file: its label without the extension of a data file, modified if Excel
	/// does not accept it.
	String default_sheet_name() const;

	/// True if `path` has the extension of an XLSX file.
	static bool is_xlsx_file(const String &path);

	/// Cell (i, j) as written by to_csv(). The default is get_cell(); numbers are written
	/// in full rather than rounded to the display precision.
	virtual String csv_cell(intptr_t i, intptr_t j) const { return get_cell(i, j); }

	/// Write cell (i, j) in an XLSX file, with its type. The default writes csv_cell() as text.
	virtual void write_xlsx_cell(intptr_t i, intptr_t j, utils::XlsxRowWriter &row) const;

	/// A finite number as written to a file: the shortest of 15, 16 or 17 significant digits that reads back as the
	/// same number, and no exponent for an integer.
	static String exact_number(double value);

	/// Series that row `i` (0-based) belongs to, for tables whose rows come in
	/// series: a long-layout concordance returns the 0-based index of the match
	/// the measurement point belongs to. -1 (the default) when the table has no
	/// such structure. Used as the default AR(1) series of a GAM.
	virtual intptr_t row_series(intptr_t i) const { (void) i; return -1; }

	/// Find the 0-based column index whose header matches `name` (case-sensitive).
	/// Returns -1 if not found.
	intptr_t find_column(const String &name) const;

	/// True if `name` is the name of a column of this table, ignoring column `except_col` (0-based, -1 for none, e.g.
	/// for renaming that column). Subclasses with columns known by several names (aliases, layouts) extend it.
	virtual bool has_column_named(const String &name, intptr_t except_col = -1) const;

	/// Throw an error if a name in `names` is empty, is already the name of a column (see has_column_named()), or
	/// appears more than once in `names`. `context` starts the error message (e.g. "Cannot add column"). Callers
	/// check every name before adding any column, so that a clash leaves the table unchanged.
	void check_new_column_names(const Array<String> &names, const char *context) const;

	// ── Numeric cell serialization helpers ───────────────────────────
	// These are the canonical round-trip format for a floating-point cell
	// in any DataTable-based format (Concordance XML, Dataset CSV). "nan"
	// is the canonical write form (same representation as the scripting
	// engine's string conversion). Read is permissive: empty cells and
	// the tokens "nan", "NaN", "NA", "undefined", "--undefined--" (Praat)
	// are all treated as NaN.

	/// True if `cell` is a recognised missing-value sentinel (empty, "nan",
	/// "NaN", "NA", "undefined", "--undefined--"). Used for column-type
	/// auto-detection, to distinguish "numeric missing" from "parse error",
	/// and by the model-fitting code (fitting.cpp) to drop incomplete rows:
	/// this is the single list of missing-value tokens.
	static bool is_missing_value_token(std::string_view cell);

	/// Parse a cell as a finite double or NaN. Never throws: an unparseable
	/// cell yields NaN, matching the convention used for missing-value
	/// sentinels. Callers that need to distinguish "missing" from "parse
	/// error" should check is_missing_value_token() first.
	static double parse_numeric_cell(std::string_view cell);

	/// Serialize a double to a cell string. NaN becomes the literal "nan"
	/// regardless of platform (avoids %.17g producing "-nan(ind)" on some
	/// runtimes). Finite values are written with full round-trip precision.
	static String format_numeric_cell(double value);

	// ── Saved filter rules ───────────────────────────────────────────

	const Array<FilterRuleData> &filter_rules() const { return m_filter_rules; }
	bool filter_enabled() const { return m_filter_enabled; }
	/// Logic used to combine filter rules: "and" (default) or "or".
	const String &filter_logic() const { return m_filter_logic; }

	/// Replace the saved filter rules. Does NOT mark the document as modified
	/// (filters are view metadata, not data changes). `logic` is "and" or "or";
	/// anything else is coerced to "and" on write.
	void set_filter_rules(Array<FilterRuleData> rules, bool enabled,
	                      const String &logic = String("and"));

	/// Clear all saved filter rules.
	void clear_filter_rules();

	static void initialize(Runtime &rt);

protected:

	void metadata_to_xml(xml_node meta_node) override;

	void metadata_from_xml(xml_node meta_node) override;

	bool needs_metadata_node() const override;

private:

	void save_metadata() override;

	bool uses_external_metadata() const override;

	Array<FilterRuleData> m_filter_rules;

	bool m_filter_enabled = true;

	String m_filter_logic = String("and");  // "and" or "or"
};


} // namespace phonometrica

#endif // PHONOMETRICA_DATA_TABLE_HPP
