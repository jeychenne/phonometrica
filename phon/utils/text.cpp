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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cassert>
#include <phon/file.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/error.hpp>
#include <phon/utils/text.hpp>

namespace phonometrica { namespace utils {

std::vector<CsvRecord> split_csv(std::string_view text, std::string_view sep, bool strict)
{
	if (sep.empty()) {
		throw error("The separator cannot be empty");
	}
	if (sep.find_first_of("\"\r\n") != std::string_view::npos) {
		throw error("The separator cannot contain quotes or line breaks");
	}

	constexpr std::string_view utf8_bom("\xEF\xBB\xBF");
	std::vector<CsvRecord> records;
	const size_t n = text.size();
	size_t i = text.starts_with(utf8_bom) ? utf8_bom.size() : 0;
	intptr_t line = 1;

	auto separator_at = [&](size_t k) {
		return text.compare(k, sep.size(), sep) == 0;
	};
	auto at_field_end = [&](size_t k) {
		return text[k] == '\n' || text[k] == '\r' || separator_at(k);
	};

	while (i < n)
	{
		CsvRecord record;
		record.line = line;

		for (;;)
		{
			String field;

			if (i < n && text[i] == '"')
			{
				record.quoted = true;
				const intptr_t quote_line = line;
				i++;

				for (;;)
				{
					size_t q = text.find('"', i);
					if (q == std::string_view::npos) {
						throw error("Line %: a quoted field is not closed", quote_line);
					}
					auto chunk = text.substr(i, q - i);
					line += std::count(chunk.begin(), chunk.end(), '\n');
					field.append(chunk);
					i = q + 1;

					// A doubled quote stands for a literal quote.
					if (i < n && text[i] == '"') {
						field.push_back('"');
						i++;
					}
					else {
						break;
					}
				}

				if (strict && i < n && !at_field_end(i)) {
					throw error("Line %: unexpected text after a quoted field", line);
				}
			}

			// Unquoted field, or text after a closing quote.
			size_t start = i;
			while (i < n && !at_field_end(i)) i++;
			field.append(text.substr(start, i - start));
			record.fields.append(std::move(field));

			if (i < n && separator_at(i))
			{
				i += sep.size();
				continue;
			}

			// End of record: line break (LF, CRLF or CR) or end of text.
			if (i < n && text[i] == '\r') i++;
			if (i < n && text[i] == '\n') i++;
			line++;
			break;
		}

		bool empty_line = !record.quoted && record.fields.size() == 1 && record.fields.first().empty();
		if (!empty_line) records.push_back(std::move(record));
	}

	return records;
}

// Split delimited text on line feeds and separators, quotes being ordinary characters.
static std::vector<CsvRecord> split_unquoted_csv(std::string_view text, std::string_view sep)
{
	std::vector<CsvRecord> records;
	intptr_t line_number = 0;

	for (size_t start = 0; start < text.size(); )
	{
		size_t end = std::min(text.find('\n', start), text.size());
		String line(text.substr(start, end - start));
		start = end + 1;
		line_number++;
		line.trim_new_line();
		if (line.empty()) continue;

		CsvRecord record;
		record.fields = line.split(sep);
		record.line = line_number;
		records.push_back(std::move(record));
	}

	return records;
}

Array<Array<String>> parse_csv(const String &path, std::string_view splitter, bool has_header)
{
	const String text = File::read_all(path);
	const size_t first = has_header ? 1 : 0;

	// The first record whose width differs from that of the first one, or null.
	auto odd_record = [first](const std::vector<CsvRecord> &records) -> const CsvRecord* {
		for (size_t i = first + 1; i < records.size(); i++) {
			if (records[i].fields.size() != records[first].fields.size()) return &records[i];
		}
		return nullptr;
	};

	std::vector<CsvRecord> records;
	try
	{
		records = split_csv(text.view(), splitter, true);
		if (auto *odd = odd_record(records))
		{
			throw error("Inconsistent number of columns in CSV file on line % (expected %, got %)",
					odd->line, records[first].fields.size(), odd->fields.size());
		}
	}
	catch (std::exception &)
	{
		// Files in which cells were written without quoting them, such as the datasets saved before version 1.0.
		auto unquoted = split_unquoted_csv(text.view(), splitter);
		if (splitter.empty() || odd_record(unquoted)) throw;
		records = std::move(unquoted);
	}

	Array<Array<String>> csv;
	for (size_t i = first; i < records.size(); i++) {
		csv.append(std::move(records[i].fields));
	}

	return csv;
}

String csv_field(const String &cell, std::string_view separator, bool single_column)
{
	auto text = cell.view();
	bool quote = text.find_first_of("\"\r\n") != std::string_view::npos ||
			(!separator.empty() && text.find(separator) != std::string_view::npos) ||
			(single_column && text.empty());
	if (!quote) return cell;

	String field("\"");
	for (size_t start = 0; ; )
	{
		size_t q = text.find('"', start);
		if (q == std::string_view::npos)
		{
			field.append(text.substr(start));
			break;
		}
		field.append(text.substr(start, q - start));
		field.append("\"\"");
		start = q + 1;
	}
	field.append("\"");

	return field;
}

void write_csv(const String &path, const Array<Array<String>> &csv, std::string_view separator)
{
	AtomicFile atomic(path);
	File &outfile = atomic.file();

	for (auto &row : csv)
	{
		for (intptr_t j = 0; j < row.size(); j++)
		{
			if (j > 0) outfile.write(separator);
			outfile.write(csv_field(row[j], separator, row.size() == 1));
		}
		outfile.write('\n');
	}

	atomic.commit();
}

Array<double> read_matrix(const String &path, std::string_view splitter, bool has_header)
{
	auto csv = parse_csv(path, splitter, has_header);
	auto nrow = csv.size();
	if (nrow == 0) {
		throw error("Empty matrix");
	}
	auto ncol = csv.first().size();
	Array<double> M(nrow, ncol);

	for (intptr_t i = 0; i < nrow; i++)
	{
		auto &row = csv[i];

		for (intptr_t j = 0; j < ncol; j++)
		{
			try {
				M(i,j) = row[j].to_float();
			}
			catch (std::exception &) {
				throw error("Invalid numeric value at row %, column %", i + 1, j + 1);
			}
		}
	}

	return M;
}

void write_matrix(const Array<double> &matrix, const String &path, std::string_view sep)
{
	auto csv = matrix_to_csv(matrix, sep);
	write_file_atomically(path, std::string_view(csv.data(), size_t(csv.size())));
}


String matrix_to_csv(const Array<double> &matrix, std::string_view sep)
{
	assert(matrix.ndim() == 2);
	String result(matrix.size() * 2); // guesstimate capacity.

	for (intptr_t i = 0; i < matrix.nrow(); i++)
	{
		for (intptr_t j = 0; j < matrix.ncol(); j++)
		{
			result.append(String::convert(matrix(i,j)));

			if (j < matrix.ncol() - 1)
			{
				result.append(sep);
			}
			else
			{
				result.append("\n");
			}
		}
	}

	return result;
}

}} // namespace phonometrica::utils
