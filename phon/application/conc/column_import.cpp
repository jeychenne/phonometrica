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
 * Created: 24/11/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see column_import.hpp.                                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <phon/file.hpp>
#include <phon/application/conc/column_import.hpp>
#include <phon/utils/text.hpp>
#include <phon/utils/xlsx.hpp>

namespace phonometrica {

namespace {

constexpr std::string_view utf8_bom("\xEF\xBB\xBF");

String trimmed(const String &s)
{
	String t = s;
	t.trim();
	return t;
}

String default_column_name(intptr_t j)
{
	String name("Column ");
	name.append(String::convert(j + 1).view());
	return name;
}

// Keys are compared after trimming, and optionally case-insensitively.
std::string normalize_key(const String &s, bool ignore_case)
{
	String key = trimmed(s);
	if (ignore_case) key = key.to_lower();
	return std::string(key.data(), size_t(key.size()));
}

bool is_missing_cell(const String &trimmed_value)
{
	return DataTable::is_missing_value_token(trimmed_value.view());
}

} // namespace


CsvTable parse_csv_table(std::string_view text, std::string_view sep, bool has_header)
{
	CsvTable table;
	intptr_t width = -1;
	bool header_pending = has_header;

	for (auto &[record, line, quoted] : utils::split_csv(text, sep, false))
	{
		// Skip lines made of separators and white space only (spreadsheets sometimes write them at the end).
		if (!quoted)
		{
			bool blank = true;
			for (auto &f : record)
			{
				if (!trimmed(f).empty()) {
					blank = false;
					break;
				}
			}
			if (blank) continue;
		}

		if (width < 0) {
			width = record.size();
		}
		else if (record.size() != width) {
			throw error("Line %: expected % fields but found % (is the separator correct?)",
			            line, width, record.size());
		}

		if (header_pending)
		{
			header_pending = false;
			for (intptr_t j = 0; j < record.size(); j++)
			{
				String name = trimmed(record[j]);
				table.headers.append(name.empty() ? default_column_name(j) : name);
			}
			continue;
		}

		table.rows.append(std::move(record));
		table.line_numbers.append(line);
	}

	if (!has_header)
	{
		for (intptr_t j = 0; j < width; j++) {
			table.headers.append(default_column_name(j));
		}
	}

	return table;
}

CsvTable read_csv_table(const String &path, std::string_view separator, bool has_header)
{
	String text = File::read_all(path);
	return parse_csv_table(text.view(), separator, has_header);
}

CsvTable read_xlsx_table(const String &path, const String &sheet, bool has_header, String *notes)
{
	utils::XlsxReader reader(path);
	intptr_t index = 0;
	try { index = reader.sheet_index(sheet); }
	catch (std::exception &e) { throw error("\"%\": %", path, e.what()); }

	std::vector<std::vector<String>> rows;
	std::vector<bool> used, texts;
	intptr_t first_row = 0;

	auto xlsx_notes = reader.read(index, [&](utils::XlsxRow &row)
	{
		using Type = utils::XlsxCell::Type;
		if (row.cells.empty()) return;
		if (first_row == 0) first_row = row.number;
		rows.resize(size_t(row.number - first_row) + 1);
		auto &fields = rows.back();
		fields.resize(size_t(row.cells.back().column) + 1);
		if (used.size() < fields.size())
		{
			used.resize(fields.size(), false);
			texts.resize(fields.size(), false);
		}
		const bool header = has_header && rows.size() == 1;

		for (auto &cell : row.cells)
		{
			const auto j = size_t(cell.column);
			used[j] = true;
			switch (cell.type)
			{
			case Type::Number:
				fields[j] = DataTable::exact_number(cell.number);
				break;
			case Type::Boolean:
				fields[j] = cell.number != 0 ? "true" : "false";
				break;
			case Type::Text:
			case Type::Date:
				if (!header && !is_missing_cell(trimmed(cell.text)) && cell.text != "inf" && cell.text != "-inf") texts[j] = true;
				fields[j] = std::move(cell.text);
				break;
			case Type::Error:
			case Type::Missing:
				break;
			}
		}
	});
	if (notes) *notes = utils::describe_xlsx_notes(reader, index, !sheet.empty(), xlsx_notes);

	CsvTable table;
	const auto first_column = size_t(std::find(used.begin(), used.end(), true) - used.begin());
	for (size_t j = first_column; j < used.size(); j++)
	{
		if (!used[j]) continue;
		String name;
		if (has_header && j < rows[0].size()) name = trimmed(rows[0][j]);
		table.headers.append(name.empty() ? default_column_name(intptr_t(j - first_column)) : name);
		table.text_columns.push_back(texts[j]);
		table.named_columns.push_back(!name.empty());
	}
	for (size_t i = has_header ? 1 : 0; i < rows.size(); i++)
	{
		Array<String> record;
		for (size_t j = first_column; j < used.size(); j++)
		{
			if (used[j]) record.append(j < rows[i].size() ? std::move(rows[i][j]) : String());
		}
		rows[i] = std::vector<String>(); // free the memory row by row
		table.rows.append(std::move(record));
		table.line_numbers.append(first_row + intptr_t(i));
	}
	return table;
}

String guess_csv_separator(std::string_view text)
{
	if (text.starts_with(utf8_bom)) text.remove_prefix(utf8_bom.size());

	// Count the separators of the first non-blank line, which is the header. A quoted field starts right after a
	// separator or a line break; returns false if it is not closed.
	intptr_t tabs = 0, semicolons = 0, commas = 0;
	auto count = [&](bool quotes) {
		bool in_quotes = false, field_start = true, seen_content = false;
		tabs = semicolons = commas = 0;

		for (char c : text)
		{
			if (c == '"' && quotes && (in_quotes || field_start))
			{
				// A doubled quote inside a quoted field closes it and opens it again.
				in_quotes = !in_quotes;
				field_start = true;
				seen_content = true;
				continue;
			}
			if (in_quotes) continue;

			field_start = true;
			if (c == '\n' || c == '\r')
			{
				if (seen_content) break;
				continue;
			}
			if (c == '\t') tabs++;
			else if (c == ';') semicolons++;
			else if (c == ',') commas++;
			else field_start = false;
			if (c != ' ') seen_content = true;
		}

		return !in_quotes;
	};

	if (!count(true)) count(false);
	if (tabs >= semicolons && tabs >= commas) return String("\t");
	return (semicolons >= commas) ? String(";") : String(",");
}

String guess_csv_file_separator(const String &path)
{
	// The header may hold line breaks (in quotes), so read more than one line.
	File file(path);
	String head;
	while (head.size() < 16384 && !file.at_end())
	{
		head.append(file.read_line());
		head.push_back('\n');
	}
	return guess_csv_separator(head.view());
}


ColumnImportPlan plan_column_import(const Concordance &conc, const CsvTable &csv, const ColumnImportOptions &opts)
{
	const intptr_t nmatch = conc.match_count();
	const intptr_t nrow = csv.row_count();

	for (auto &col : opts.columns)
	{
		if (col.second < 0 || col.second >= csv.column_count()) {
			throw error("Invalid column number % in the file", col.second + 1);
		}
	}

	ColumnImportPlan plan;
	plan.csv_rows.resize(nmatch);
	for (intptr_t mi = 0; mi < nmatch; mi++) {
		plan.csv_rows[mi] = -1;
	}

	// Row numbers shown to the user: the match's first display row, 1-based (rows differ from matches in long layout).
	auto row_number = [&](intptr_t mi) { return conc.first_row_for_match(mi) + 1; };
	auto add_example = [&](String msg) {
		if (plan.examples.size() < 5) plan.examples.append(std::move(msg));
	};

	// Keys of the matches, as displayed (ById and Lookup only), for messages.
	std::vector<String> match_keys;

	if (opts.mode == ColumnImportMode::ByLine)
	{
		if (nrow != nmatch)
		{
			throw error("The file has % data rows but the concordance has % matches: importing by line requires "
			            "exactly one row per match", nrow, nmatch);
		}
		for (intptr_t mi = 0; mi < nmatch; mi++) {
			plan.csv_rows[mi] = mi;
		}
	}
	else
	{
		if (opts.conc_key_column < 0 || opts.conc_key_column >= conc.column_count()) {
			throw error("Invalid key column in the concordance");
		}
		if (opts.csv_key_column < 0 || opts.csv_key_column >= csv.column_count()) {
			throw error("Invalid key column in the file");
		}

		// Index the file's rows by key. Rows with an empty key can't be matched.
		std::unordered_map<std::string, std::vector<intptr_t>> index;
		index.reserve(size_t(nrow));
		for (intptr_t r = 0; r < nrow; r++)
		{
			auto key = normalize_key(csv.rows[r][opts.csv_key_column], opts.ignore_case);
			if (!key.empty()) index[key].push_back(r);
		}

		// A key that occurs on several rows is only a problem if those rows disagree on an imported column.
		std::unordered_set<std::string> checked_keys;
		auto check_duplicates = [&](const std::string &key, const std::vector<intptr_t> &rows, const String &shown) {
			if (!checked_keys.insert(key).second) return;
			auto &first = csv.rows[rows[0]];
			for (size_t k = 1; k < rows.size(); k++)
			{
				auto &other = csv.rows[rows[k]];
				for (auto &col : opts.columns)
				{
					if (trimmed(first[col.second]) != trimmed(other[col.second]))
					{
						throw error("\"%\" occurs on several lines of the file (lines % and %) with different values "
						            "in column \"%\", so it is not clear which line to use",
						            shown, csv.line_numbers[rows[0]], csv.line_numbers[rows[k]],
						            csv.headers[col.second]);
					}
				}
			}
		};

		std::unordered_map<std::string, intptr_t> seen_ids;  // ById: first match carrying each ID
		std::vector<char> used(size_t(nrow), 0);
		match_keys.reserve(size_t(nmatch));

		for (intptr_t mi = 0; mi < nmatch; mi++)
		{
			String shown = trimmed(conc.get_cell(conc.first_row_for_match(mi), opts.conc_key_column));
			match_keys.push_back(shown);
			auto key = normalize_key(shown, opts.ignore_case);
			if (key.empty()) continue;

			if (opts.mode == ColumnImportMode::ById)
			{
				auto [it, inserted] = seen_ids.emplace(key, mi);
				if (!inserted)
				{
					throw error("The ID \"%\" occurs more than once in the concordance (rows % and %). IDs must be "
					            "unique: to copy the same values to several rows, look up by key instead",
					            shown, row_number(it->second), row_number(mi));
				}
			}

			auto it = index.find(key);
			if (it == index.end()) continue;

			auto &rows = it->second;
			if (rows.size() > 1) check_duplicates(key, rows, shown);
			plan.csv_rows[mi] = rows[0];
			for (auto r : rows) used[size_t(r)] = 1;
		}

		if (opts.mode == ColumnImportMode::ById)
		{
			for (intptr_t r = 0; r < nrow; r++)
			{
				if (!used[size_t(r)] && !normalize_key(csv.rows[r][opts.csv_key_column], false).empty()) {
					plan.unused_rows++;
				}
			}
		}
	}

	// Count (and describe a few) missing values.
	for (intptr_t mi = 0; mi < nmatch; mi++)
	{
		intptr_t r = plan.csv_rows[mi];

		if (r < 0)
		{
			plan.unmatched++;
			if (match_keys[size_t(mi)].empty()) {
				add_example(String::format("Row %d: the key is empty", int(row_number(mi))));
			}
			else
			{
				String msg = String::format("Row %d: \"", int(row_number(mi)));
				msg.append(match_keys[size_t(mi)].view());
				msg.append("\" was not found in the file");
				add_example(std::move(msg));
			}
			continue;
		}

		plan.matched++;
		for (auto &col : opts.columns)
		{
			if (is_missing_cell(trimmed(csv.rows[r][col.second])))
			{
				plan.missing_cells++;
				String msg = String::format("Row %d: column \"", int(row_number(mi)));
				msg.append(csv.headers[col.second].view());
				msg.append(String::format("\" has no value on line %d of the file", int(csv.line_numbers[r])).view());
				add_example(std::move(msg));
			}
		}
	}

	return plan;
}

ColumnImportPlan import_columns(Concordance &conc, const CsvTable &csv, const ColumnImportOptions &opts)
{
	if (opts.columns.empty()) {
		throw error("Cannot import columns: no column was selected");
	}

	{
		Array<String> names;
		for (auto &col : opts.columns) names.append(col.first);
		conc.check_new_column_names(names, "Cannot import columns");
	}

	auto plan = plan_column_import(conc, csv, opts);

	if (opts.missing == MissingValuePolicy::Error && plan.has_missing())
	{
		String msg("Cannot import columns because some values are missing:");
		if (plan.unmatched > 0) {
			msg.append(String::format("\n- %d row(s) of the concordance have no matching line in the file",
			                          int(plan.unmatched)).view());
		}
		if (plan.missing_cells > 0) {
			msg.append(String::format("\n- %d cell(s) are empty or NA in the file", int(plan.missing_cells)).view());
		}
		msg.append("\n\nFor example:");
		for (auto &ex : plan.examples)
		{
			msg.append("\n");
			msg.append(ex.view());
		}
		throw error(msg.data());
	}

	String fill;
	switch (opts.missing)
	{
	case MissingValuePolicy::NaN:    fill = String("nan"); break;
	case MissingValuePolicy::Custom: fill = opts.custom_value; break;
	default:                         break;  // empty
	}

	const intptr_t nmatch = conc.match_count();
	Array<Concordance::AuxColumn> columns;

	for (intptr_t ci = 0; ci < opts.columns.size(); ci++)
	{
		auto &col = opts.columns[ci];
		std::vector<String> cells;
		cells.reserve(size_t(nmatch));

		for (intptr_t mi = 0; mi < nmatch; mi++)
		{
			intptr_t r = plan.csv_rows[mi];
			if (r < 0) {
				cells.push_back(fill);
				continue;
			}
			String value = trimmed(csv.rows[r][col.second]);
			cells.push_back(is_missing_cell(value) ? fill : value);
		}

		// The column is numeric if every non-missing value is a number.
		const bool is_text = size_t(col.second) < csv.text_columns.size() && csv.text_columns[size_t(col.second)];
		bool any_value = false, numeric = !is_text;
		for (auto &v : cells)
		{
			if (DataTable::is_missing_value_token(v.view())) continue;
			any_value = true;
			bool ok = false;
			String::to_float(v.view(), &ok);
			if (!ok) {
				numeric = false;
				break;
			}
		}

		Concordance::AuxColumn aux;
		aux.header = col.first;
		if (ci < opts.units.size()) aux.unit = opts.units[ci];

		if (any_value && numeric)
		{
			aux.type = Concordance::AuxColumnType::Numeric;
			aux.num_data.resize(nmatch);
			for (intptr_t mi = 0; mi < nmatch; mi++) {
				aux.num_data[mi] = DataTable::parse_numeric_cell(cells[size_t(mi)].view());
			}
		}
		else
		{
			aux.type = Concordance::AuxColumnType::Text;
			aux.text_data.resize(nmatch);
			for (intptr_t mi = 0; mi < nmatch; mi++) {
				aux.text_data[mi] = std::move(cells[size_t(mi)]);
			}
		}

		columns.append(std::move(aux));
	}

	conc.append_aux_columns(std::move(columns));

	return plan;
}

} // namespace phonometrica
