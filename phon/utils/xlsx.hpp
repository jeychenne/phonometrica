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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: tables of values in XLSX files (Excel, LibreOffice, Google Sheets). The reader decompresses a sheet by     *
 * blocks and gives it row by row, so that the memory used does not depend on the size of the sheet; the writer        *
 * creates a file with a single sheet in the same way. Formulas are not calculated: only their last value is read.     *
 * See dev/PLAN-xlsx.md.                                                                                               *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_XLSX_HPP
#define PHONOMETRICA_XLSX_HPP

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <phon/string.hpp>

namespace phonometrica::utils {

/// The limits of a sheet in Excel.
constexpr intptr_t XLSX_MAX_ROWS = 1048576;
constexpr intptr_t XLSX_MAX_COLUMNS = 16384;
constexpr intptr_t XLSX_MAX_TEXT = 32767;       // characters in a cell (UTF-16 code units)
constexpr intptr_t XLSX_MAX_SHEET_NAME = 31;    // same unit

struct XlsxCell
{
	enum class Type
	{
		Number,   // `number`
		Text,     // `text`, never empty
		Boolean,  // `number` is 1 or 0
		Date,     // `text`: a date (2026-12-30), a time (14:05:30) or both, separated by a space; `number` as stored
		Error,    // `text`: the code of the error, such as #N/A or #DIV/0!
		Missing   // a formula whose value was never calculated
	};

	intptr_t column = 0;  // 0-based
	Type type = Type::Missing;
	double number = 0;
	String text;
};

/// A row with at least one cell that is not empty. Empty cells are left out.
struct XlsxRow
{
	intptr_t number = 0;          // 1-based, as displayed by Excel
	bool hidden = false;          // by the user or by a filter
	std::vector<XlsxCell> cells;  // in the order of the columns
};

/// Particularities of a sheet that the user may have to be told about. A position is that of the first case, such as
/// "B12", and is empty if there is none.
struct XlsxNotes
{
	intptr_t uncalculated = 0;  // formulas without a value
	String first_uncalculated;
	intptr_t errors = 0;        // error values, except #N/A
	String first_error;
	intptr_t merged = 0;        // merged ranges: only their first cell has a value
	String first_merged;        // a range, such as "A1:C1"
	intptr_t hidden_rows = 0;   // rows that are hidden and not empty (they are read like the others)
};

struct XlsxSheet
{
	String name;
	bool hidden = false;
	std::string part;  // name of the XML file in the archive
};

/// Name of a cell from its 1-based row and its 0-based column: (12, 1) gives "B12".
String xlsx_cell_name(intptr_t row, intptr_t column);

class XlsxReader final
{
public:

	/// Open a workbook and read the list of its sheets. Throws if the file cannot be read, with a specific message for the
	/// other formats of spreadsheets and for files protected by a password.
	explicit XlsxReader(const String &path);

	XlsxReader(const XlsxReader &) = delete;
	XlsxReader &operator=(const XlsxReader &) = delete;

	~XlsxReader();

	/// Sheets that contain cells (chart sheets are left out), in the order of the tabs. There is at least one.
	const std::vector<XlsxSheet> &sheets() const;

	/// The first sheet that is not hidden, or the first one if they all are.
	intptr_t default_sheet() const;

	/// Index of the sheet with this name (case is ignored, as in Excel), or -1.
	intptr_t find_sheet(const String &name) const;

	/// Same as find_sheet(), but an empty name is the default sheet, and an unknown one throws an error that lists the sheets.
	intptr_t sheet_index(const String &name) const;

	/// Name of the program that saved the file, or an empty string if it is not known.
	const String &application() const;

	/// Read a sheet: `receive` is called for each row that is not empty, from top to bottom. The row may be modified, for
	/// instance to move its texts. Throws if the sheet is damaged; the rows given before must then be discarded.
	XlsxNotes read(intptr_t sheet, const std::function<void(XlsxRow &)> &receive);

private:

	struct Impl;
	std::unique_ptr<Impl> m_impl;
};


/// The notes on a sheet that was read, for the user: one sentence per line, or an empty string. `chosen` is false if the sheet
/// is the default one, in which case the first sentence says that the others were not read.
String describe_xlsx_notes(const XlsxReader &reader, intptr_t sheet, bool chosen, const XlsxNotes &notes);


/// Name of the program in the files written by Phonometrica (see XlsxReader::application()). Other programs replace it when
/// they save the file.
constexpr const char *XLSX_APPLICATION = "Phonometrica";

/// Receives the cells of a row from left to right.
class XlsxRowWriter final
{
public:

	/// A number, with all its digits. NaN is a missing value, hence an empty cell; the format has no infinite numbers, which
	/// are written as text ("inf", "-inf").
	void number(double value);

	/// Text, which is never interpreted. An empty text gives an empty cell. Throws if it is too long.
	void text(std::string_view value);

	void boolean(bool value);

	/// Leave a cell empty.
	void skip();

private:

	friend class XlsxSheetSource;

	XlsxRowWriter(std::string &xml, intptr_t ncol);

	void start_row(intptr_t number, bool header);
	void end_row();
	void open_cell(const char *type);
	void close_cell(std::string_view end);

	std::string &m_xml;
	std::vector<std::string> m_letters;  // names of the columns
	std::string m_number;                // of the current row
	size_t m_column = 0;
	bool m_header = false;
};

/// Throw if a sheet cannot have this name in Excel.
void check_xlsx_sheet_name(const String &name);

/// Write a workbook with a single sheet, whose first row contains `header`, in bold and frozen. `fill(i, row)` writes the cells
/// of the row `i` (0-based, without the header); the cells it does not write are empty. The file is replaced
/// atomically (see AtomicFile): if anything fails, including `fill`, the previous one is untouched. Throws if the table exceeds
/// the limits of Excel.
void write_xlsx(const String &path, const String &sheet_name, const std::vector<String> &header, intptr_t row_count,
                const std::function<void(intptr_t, XlsxRowWriter &)> &fill);

} // namespace phonometrica::utils

#endif // PHONOMETRICA_XLSX_HPP
