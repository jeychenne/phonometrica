/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2025 Julien Eychenne <jeychenne@gmail.com>                                                       *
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
 * Created: 20/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: text manipulation routines.                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TEXT_HPP
#define PHONOMETRICA_TEXT_HPP

#include <vector>
#include <phon/string.hpp>

namespace phonometrica { namespace utils {

/// One record of a delimited text file.
struct CsvRecord
{
	Array<String> fields;
	intptr_t line = 1;    // 1-based line of the text on which the record starts (for messages)
	bool quoted = false;  // at least one field is written in quotes
};

/// Split delimited text into records, following RFC 4180: a field that starts with a double quote extends to the closing
/// quote, and may contain the separator, line breaks and doubled quotes (""). A quote elsewhere in a field is an ordinary
/// character. Records end with LF, CRLF or CR; empty lines are skipped, as well as a leading UTF-8 byte order mark.
/// Throws if a quoted field is not closed and, if `strict` is true, if it is followed by anything but a separator or a
/// line break (otherwise, the text that follows is added to the field).
std::vector<CsvRecord> split_csv(std::string_view text, std::string_view separator, bool strict);

/// Read the cells of a delimited text file, with quoted fields (see split_csv()). All the rows must have the same number
/// of columns. A file that cannot be read in this way, but whose lines all have the same number of separators, is read
/// line by line and its quotes are ordinary characters: versions older than 1.0 wrote such files, since they did not
/// quote the cells. If `has_header` is true, the first row is left out.
Array<Array<String>> parse_csv(const String &path, std::string_view splitter = ",", bool has_header = false);

/// A cell as written in a delimited text file: in quotes, its own quotes being doubled, if it contains the separator, a
/// quote or a line break, and unchanged otherwise. If `single_column` is true, an empty cell is written as a pair of
/// quotes, because an empty line would not count as a row.
String csv_field(const String &cell, std::string_view separator, bool single_column = false);

/// Write a delimited text file (see csv_field()).
void write_csv(const String &path, const Array<Array<String>> &csv, std::string_view separator = ",");

Array<double> read_matrix(const String &path, std::string_view splitter = ",", bool has_header = false);

void write_matrix(const Array<double> &matrix, const String &path, std::string_view sep = ",");

String matrix_to_csv(const Array<double> &matrix, std::string_view sep = ",");


}} // namespace phonometrica::utils

#endif // PHONOMETRICA_TEXT_HPP
