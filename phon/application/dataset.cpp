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
 * Created: 12/09/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <set>
#include <phon/application/dataset.hpp>
#include <phon/application/conc/column_import.hpp>
#include <phon/application/project.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/text.hpp>
#include <phon/utils/xlsx.hpp>

namespace phonometrica {

Dataset::Column::~Column()
{

}

Dataset::Dataset(Directory *parent, String path) :
		DataTable(parent, std::move(path))
{

}

Dataset::Dataset(const Dataset &other) :
		DataTable(other.parent(), String()), m_labels(other.m_labels), m_units(other.m_units), m_origins(other.m_origins)
{
	for (auto &col : other.m_columns) {
		m_columns.append(std::unique_ptr<Column>(col->clone()));
	}

	nrow = other.nrow;
	ncol = other.ncol;

	m_content_modified = true;
}

String Dataset::label() const
{
	return m_label.empty() ? Document::label() : m_label;
}

String Dataset::browser_label() const
{
	return m_label.empty() ? Document::browser_label() : m_label;
}

void Dataset::set_label(String value, bool mutate)
{
	m_label = std::move(value);
	if (mutate) m_content_modified = true;
}


void Dataset::load()
{
	// Clear existing data so load() is idempotent on reload.
	m_columns.clear();
	m_labels.clear();
	m_units.clear();
	m_reading_notes = String();
	m_default_sheet = false;
	nrow = 0;
	ncol = 0;

	auto ext = filesystem::ext(m_path, true);

	if (ext == ".csv" || ext == ".tsv")
	{
		if (!m_separator_known)
		{
			// A .tsv file is tab-separated; a .csv file may use tabs, semicolons or commas.
			if (ext == ".csv") m_separator = guess_csv_file_separator(m_path);
			m_separator_known = true;
		}
		read_from_csv(m_separator.view());
	}
	else if (ext == ".xlsx")
	{
		read_from_xlsx();
	}
	else
	{
		throw error("Cannot load spreadsheet with '%' extension", ext);
	}
}

void Dataset::write()
{
	if (is_xlsx_file(m_path))
	{
		// Checked again here, whatever the caller: the file may have been modified in another program since it was read.
		if (!can_save_in_place()) throw save_in_place_error();
		String title = m_sheet_title.empty() ? default_sheet_name() : m_sheet_title;
		to_xlsx(m_path, title);
		m_sheet_title = title;
		m_xlsx_source = m_path;
	}
	else
	{
		to_csv(m_path, m_separator);
		m_sheet_title = String();
	}
	// The file now contains this table alone.
	m_sheet = String();
	m_reading_notes = String();
	m_default_sheet = false;
}

bool Dataset::can_save_in_place() const
{
	if (!is_xlsx_file(m_path) || m_path != m_xlsx_source || !filesystem::exists(m_path)) return true;
	try
	{
		utils::XlsxReader reader(m_path);
		return reader.application() == utils::XLSX_APPLICATION && reader.sheets().size() == 1;
	}
	catch (std::exception &)
	{
		return false;
	}
}

std::runtime_error Dataset::save_in_place_error() const
{
	return error("the file \"%\" was made by another program, and saving the dataset would remove its other sheets, its "
	             "formulas and its formatting. Save the dataset to a new file", m_path);
}

void Dataset::set_sheet(String name)
{
	// The origins are those of the columns of the other sheet.
	if (name != m_sheet) m_origins.clear();
	m_sheet = std::move(name);
	// Force a reload the next time the dataset is accessed.
	m_loaded = false;
}

void Dataset::set_separator(String sep)
{
	m_separator = std::move(sep);
	m_separator_known = true;
	// Force a reload the next time the dataset is accessed.
	m_loaded = false;
}

void Dataset::file_replaced()
{
	m_separator = "\t";
	m_separator_known = false;
	m_sheet = String();
	m_origins.clear();
	if (m_loaded)
		reload();
}

bool Dataset::needs_metadata_node() const
{
	return m_separator != "\t" || !m_sheet.empty() || !m_origins.empty() || DataTable::needs_metadata_node();
}

void Dataset::metadata_to_xml(xml_node meta_node)
{
	DataTable::metadata_to_xml(meta_node);

	if (m_separator != "\t")
	{
		auto sep_node = meta_node.append_child("Separator");
		// Store a human-readable name so the project XML remains legible.
		const char *name = (m_separator == ",")  ? "comma" :
		                   (m_separator == ";")  ? "semicolon" : "tab";
		sep_node.text().set(name);
	}

	if (!m_sheet.empty())
		add_data_node(meta_node, "Sheet", m_sheet);

	// Origins of transformed columns (the units themselves are in the CSV header).
	if (!m_origins.empty())
	{
		auto origins_node = meta_node.append_child("ColumnOrigins");
		for (auto &[column, origin] : m_origins)
		{
			auto node = origins_node.append_child("Origin");
			node.append_attribute("column").set_value(column.data());
			node.append_attribute("source").set_value(origin.source.data());
			node.append_attribute("expression").set_value(origin.expression.data());
			node.append_attribute("unit").set_value(origin.source_unit.data());
			write_origin_inputs(node, origin);
		}
	}
}

void Dataset::metadata_from_xml(xml_node meta_node)
{
	DataTable::metadata_from_xml(meta_node);

	static const std::string_view sep_tag("Separator");

	for (auto node = meta_node.first_child(); node; node = node.next_sibling())
	{
		if (node.name() == std::string_view("ColumnOrigins"))
		{
			m_origins.clear();
			for (auto child = node.first_child(); child; child = child.next_sibling())
			{
				ColumnOrigin origin;
				origin.source = String(child.attribute("source").value());
				origin.expression = String(child.attribute("expression").value());
				origin.source_unit = String(child.attribute("unit").value());
				read_origin_inputs(child, origin);
				String column(child.attribute("column").value());
				if (!column.empty() && !origin.empty()) m_origins[column] = origin;
			}
		}
		else if (node.name() == std::string_view("Sheet"))
		{
			m_sheet = String(node.text().get());
		}
		else if (node.name() == sep_tag)
		{
			std::string_view val = node.text().get();
			if (val == "comma")          m_separator = ",";
			else if (val == "semicolon") m_separator = ";";
			else                         m_separator = "\t";
			m_separator_known = true;
		}
	}
}

void Dataset::read_from_csv(std::string_view sep)
{
    assert(!m_path.empty());
    auto raw_data = utils::parse_csv(m_path, sep);
    if (raw_data.empty()) return;

    create_columns(raw_data.take_first());

    // Parse data. A file that only has a header is a table with columns and no rows.
    ncol = m_labels.size();
    nrow = raw_data.size();
    if (raw_data.empty()) return;
    for (auto &col : m_columns) col->resize(nrow);


    for (intptr_t i = 0; i < nrow; i++)
    {
        auto &row = raw_data[i];

        for (intptr_t j = 0; j < ncol; j++)
        {
            auto col = m_columns[j].get();

            switch (m_columns[j]->type())
            {
            case ColumnType::Numeric:
            {
                // Tolerant parse: missing-value sentinels become NaN, as do unparseable
                // cells (consistent with silent CSV import semantics).
                cast_num(col)->set(i, parse_numeric_cell(row[j].view()));
                break;
            }
            case ColumnType::Boolean:
            {
                bool value = row[j].to_bool();
                cast_bool(col)->set(i, value);
                break;
            }
            default:
            {
                cast_string(col)->set(i, std::move(row[j]));
            }
            }
        }
    }

    // Second pass: auto-detect column types for columns that had no type suffix.
    for (intptr_t j = 0; j < ncol; j++)
    {
        auto col = m_columns[j].get();
        if (col->type() != ColumnType::Text) continue;

        auto *text_col = cast_string(col);
        bool all_numeric = true;
        bool all_boolean = true;

        for (intptr_t i = 0; i < nrow; i++)
        {
            auto &val = text_col->get(i);
            // Missing-value sentinels (empty, "nan", "NaN", "NA", "undefined", "--undefined--") are
            // compatible with a Numeric column but not with Boolean.
            if (is_missing_value_token(val.view()))
            {
                all_boolean = false;
                continue;
            }

            bool ok;
            val.to_float(&ok);
            if (!ok) all_numeric = false;

            if (val != "true" && val != "false") all_boolean = false;

            if (!all_numeric && !all_boolean) break;
        }

        if (all_numeric)
        {
            auto num_col = std::make_unique<TColumn<double>>(nrow);
            for (intptr_t i = 0; i < nrow; i++)
            {
                auto &val = text_col->get(i);
                num_col->set(i, parse_numeric_cell(val.view()));
            }
            m_columns[j] = std::move(num_col);
        }
        else if (all_boolean)
        {
            auto bool_col = std::make_unique<TColumn<bool>>(nrow);
            for (intptr_t i = 0; i < nrow; i++)
            {
                auto &val = text_col->get(i);
                bool_col->set(i, val == "true");
            }
            m_columns[j] = std::move(bool_col);
        }
    }
}

void Dataset::create_columns(const Array<String> &headers)
{
    std::vector<String> units;
    for (auto &header : headers)
    {
        // A unit may follow the name ("F1 [Hz]", "F1::Hz"), before or after a type suffix ("F1 [Hz].num").
        auto [label, unit] = split_unit(header);
        if (label.ends_with(".num"))
        {
            label.remove_last(".num");
            m_columns.append(std::make_unique<TColumn<double>>());
        }
        else if (label.ends_with(".bool"))
        {
            label.remove_last(".bool");
            m_columns.append(std::make_unique<TColumn<bool>>());
        }
        else
        {
            if (label.ends_with(".text")) label.remove_last(".text");
            m_columns.append(std::make_unique<TColumn<String>>());
        }
        if (unit.empty())
            std::tie(label, unit) = split_unit(label);
        m_labels.append(std::move(label));
        units.push_back(std::move(unit));
    }

    // A unit that makes a name clash with an earlier column's is part of the name: in an exported concordance,
    // "F1 [Hz]" is F1 in Hz and a later "F1 [ERB]" is the column of that name.
    for (intptr_t j = 0; j < m_labels.size(); j++)
    {
        if (units[j].empty()) continue;
        for (intptr_t k = 0; k < j; k++)
        {
            if (m_labels[k] == m_labels[j])
            {
                String name = headers[j];
                for (const char *suffix : {".num", ".bool", ".text"})
                    if (name.ends_with(suffix)) { name.remove_last(suffix); break; }
                m_labels[j] = name;
                units[j] = String();
                break;
            }
        }
    }
    for (intptr_t j = 0; j < m_labels.size(); j++)
        if (!units[j].empty()) m_units[m_labels[j]] = units[j];

    // Two columns with the same name would be ambiguous (in scripts, filters, merges and models). Note that "x.num"
    // and "x.text" both name a column "x".
    for (intptr_t j = 0; j < m_labels.size(); j++)
    {
        for (intptr_t k = 0; k < j; k++)
        {
            if (m_labels[k] == m_labels[j]) {
                // The caller (Document::open) already names the file.
                throw error("there is more than one column named \"%\"", m_labels[j]);
            }
        }
    }
}

namespace {

// The cells of a column of a sheet, kept with their types until the type of the whole column is known.
struct SheetColumn
{
	enum Kind : unsigned char { Missing, Number, Boolean, Text };

	std::vector<unsigned char> kinds;
	std::vector<double> values;    // the number, or the index of the text
	std::vector<String> texts;
	String header;
	bool used = false;             // the column has a header or a value

	void set(intptr_t row, Kind kind, double value)
	{
		// The rows without a cell in this column are missing values.
		kinds.resize(size_t(row) + 1, Missing);
		values.resize(size_t(row) + 1, 0);
		kinds.back() = kind;
		values.back() = value;
	}

	Kind kind(intptr_t row) const { return size_t(row) < kinds.size() ? Kind(kinds[size_t(row)]) : Missing; }

	const String &text(intptr_t row) const { return texts[size_t(values[size_t(row)])]; }
};

} // namespace

// "inf" and "-inf": the format of XLSX files has no infinite numbers, and write_xlsx() writes them as text.
static bool is_infinite_text(const String &text)
{
	return text == "inf" || text == "-inf";
}

void Dataset::read_from_xlsx()
{
	assert(!m_path.empty());
	utils::XlsxReader reader(m_path);
	const auto &sheets = reader.sheets();
	const bool chosen = !m_sheet.empty();
	const intptr_t index = reader.sheet_index(m_sheet);

	std::vector<SheetColumn> columns;
	intptr_t header_row = 0, last_row = 0;
	auto notes = reader.read(index, [&](utils::XlsxRow &row)
	{
		if (row.cells.empty()) return;
		const auto width = size_t(row.cells.back().column) + 1;
		if (columns.size() < width) columns.resize(width);
		const bool header = (header_row == 0);
		if (header) header_row = row.number;
		last_row = row.number;

		for (auto &cell : row.cells)
		{
			using Type = utils::XlsxCell::Type;
			auto &col = columns[size_t(cell.column)];
			col.used = true;
			if (header)
			{
				if (cell.type == Type::Number) col.header = exact_number(cell.number);
				else if (cell.type == Type::Boolean) col.header = cell.number != 0 ? "true" : "false";
				else if (cell.type == Type::Text || cell.type == Type::Date) col.header = std::move(cell.text);
				continue;
			}
			// A row that is empty in the middle of the table has missing values, so that no row is lost silently.
			const intptr_t i = row.number - header_row - 1;
			switch (cell.type)
			{
			case Type::Number:
				col.set(i, SheetColumn::Number, cell.number);
				break;
			case Type::Boolean:
				col.set(i, SheetColumn::Boolean, cell.number);
				break;
			case Type::Text:
			case Type::Date:
				col.set(i, SheetColumn::Text, double(col.texts.size()));
				col.texts.push_back(std::move(cell.text));
				break;
			case Type::Error:
			case Type::Missing:
				break;
			}
		}
	});

	m_xlsx_source = m_path;
	m_sheet_title = sheets[size_t(index)].name;
	// Recorded in the project if the file has several sheets, so that the dataset remains the same if they are reordered.
	if (sheets.size() > 1) m_sheet = m_sheet_title;
	else m_sheet = String();

	// The empty columns at the edges of the sheet are not part of the table.
	auto is_used = [](const SheetColumn &col) { return col.used; };
	columns.erase(std::find_if(columns.rbegin(), columns.rend(), is_used).base(), columns.end());
	columns.erase(columns.begin(), std::find_if(columns.begin(), columns.end(), is_used));

	Array<String> headers;
	for (size_t j = 0; j < columns.size(); j++)
		headers.append(columns[j].header.empty() ? String(utils::format("Column %", intptr_t(j) + 1)) : columns[j].header);
	create_columns(headers);
	ncol = m_labels.size();
	nrow = last_row - header_row;

	for (intptr_t j = 0; j < ncol; j++)
	{
		auto &col = columns[size_t(j)];
		auto type = m_columns[j]->type();

		if (type == ColumnType::Text)
		{
			// No type in the header. Contrary to a CSV file, a text is known to be one: "007" is not the number 7. Only the
			// texts that represent a missing or an infinite value are compatible with a numeric column.
			intptr_t numbers = 0, booleans = 0, infinite = 0, texts = 0;
			for (intptr_t i = 0; i < nrow; i++)
			{
				auto kind = col.kind(i);
				if (kind == SheetColumn::Number) numbers++;
				else if (kind == SheetColumn::Boolean) booleans++;
				else if (kind == SheetColumn::Text)
				{
					if (is_infinite_text(col.text(i))) infinite++;
					else if (!is_missing_value_token(col.text(i).view())) texts++;
				}
			}
			if (nrow > 0 && booleans == nrow) type = ColumnType::Boolean;
			else if (texts == 0 && booleans == 0 && (infinite == 0 || numbers > 0)) type = ColumnType::Numeric;
		}

		switch (type)
		{
		case ColumnType::Numeric:
		{
			auto result = std::make_unique<TColumn<double>>(nrow);
			for (intptr_t i = 0; i < nrow; i++)
			{
				double value = std::nan("");
				auto kind = col.kind(i);
				if (kind == SheetColumn::Number || kind == SheetColumn::Boolean) value = col.values[size_t(i)];
				else if (kind == SheetColumn::Text)
				{
					auto &text = col.text(i);
					if (is_infinite_text(text)) value = text == "inf" ? INFINITY : -INFINITY;
					else value = parse_numeric_cell(text.view());
				}
				result->set(i, value);
			}
			m_columns[j] = std::move(result);
			break;
		}
		case ColumnType::Boolean:
		{
			auto result = std::make_unique<TColumn<bool>>(nrow);
			for (intptr_t i = 0; i < nrow; i++)
			{
				auto kind = col.kind(i);
				bool value = false;
				if (kind == SheetColumn::Number || kind == SheetColumn::Boolean) value = col.values[size_t(i)] != 0;
				else if (kind == SheetColumn::Text) value = col.text(i).to_bool();
				result->set(i, value);
			}
			m_columns[j] = std::move(result);
			break;
		}
		default:
		{
			auto result = std::make_unique<TColumn<String>>(nrow);
			for (intptr_t i = 0; i < nrow; i++)
			{
				auto kind = col.kind(i);
				if (kind == SheetColumn::Text) result->set(i, col.text(i));
				else if (kind == SheetColumn::Number) result->set(i, exact_number(col.values[size_t(i)]));
				else if (kind == SheetColumn::Boolean) result->set(i, String(col.values[size_t(i)] != 0 ? "true" : "false"));
			}
			m_columns[j] = std::move(result);
		}
		}
		col = SheetColumn(); // free the memory column by column
	}

	m_default_sheet = !chosen && !m_sheet.empty();
	m_reading_notes = utils::describe_xlsx_notes(reader, index, chosen, notes);
}

String Dataset::get_unit(intptr_t j) const
{
	if (j < 0 || j >= m_labels.size()) return String();
	auto it = m_units.find(m_labels[j]);
	return it == m_units.end() ? String() : it->second;
}

void Dataset::set_unit(intptr_t j, const String &unit)
{
	if (j < 0 || j >= m_labels.size()) return;
	if (get_unit(j) == unit) return;
	if (unit.empty())
		m_units.erase(m_labels[j]);
	else
		m_units[m_labels[j]] = unit;
	m_content_modified = true;
}

ColumnOrigin Dataset::get_origin(intptr_t j) const
{
	if (j < 0 || j >= m_labels.size()) return ColumnOrigin();
	auto it = m_origins.find(m_labels[j]);
	return it == m_origins.end() ? ColumnOrigin() : it->second;
}

void Dataset::set_origin(intptr_t j, const ColumnOrigin &origin)
{
	if (j < 0 || j >= m_labels.size()) return;
	if (origin.empty())
		m_origins.erase(m_labels[j]);
	else
		m_origins[m_labels[j]] = origin;
	m_content_modified = true;
}

String Dataset::get_header(intptr_t j) const
{
	return m_labels[j];
}

String Dataset::get_cell(intptr_t i, intptr_t j) const
{
	auto col = m_columns[j].get();

	switch (col->type())
	{
        case ColumnType::Numeric:
		{
			double val = cast_num(col)->get(i);
			if (std::isnan(val)) return String("nan");
			if (val == std::floor(val) && std::abs(val) < 9.2e18)
				return String::convert(intptr_t(val));
			return String::convert(val);
		}
        case ColumnType::Boolean:
			return String::convert(cast_bool(col)->get(i));
		default:
			return cast_string(col)->get(i);
	}
}

String Dataset::csv_cell(intptr_t i, intptr_t j) const
{
	auto col = m_columns[j].get();
	if (col->type() == ColumnType::Numeric)
	{
		double val = cast_num(col)->get(i);
		if (std::isfinite(val)) return exact_number(val);
	}
	return get_cell(i, j);
}

void Dataset::write_xlsx_cell(intptr_t i, intptr_t j, utils::XlsxRowWriter &row) const
{
	auto col = m_columns[j].get();
	if (col->type() == ColumnType::Numeric) row.number(cast_num(col)->get(i));
	else if (col->type() == ColumnType::Boolean) row.boolean(cast_bool(col)->get(i));
	else row.text(cast_string(col)->get(i).view());
}

double Dataset::get_number(intptr_t i, intptr_t j) const
{
	auto col = m_columns[j].get();
	if (col->type() == ColumnType::Numeric)
		return cast_num(col)->get(i);
	return parse_numeric_cell(get_cell(i, j).view());
}

void Dataset::set_cell(intptr_t i, intptr_t j, const String &value)
{
	auto col = m_columns[j].get();

	switch (col->type())
	{
        case ColumnType::Numeric:
		{
			if (is_missing_value_token(value.view())) {
				cast_num(col)->set(i, std::nan(""));
			}
			else {
				bool ok;
				double result = value.to_float(&ok);
				if (!ok) {
					throw error("Invalid numeric value in cell (%, %)", i, j);
				}
				cast_num(col)->set(i, result);
			}
		}
		break;
        case ColumnType::Boolean:
		{
			cast_bool(col)->set(i, value.to_bool());
		}
		break;
		default:
			cast_string(col)->set(i, value);
	}
}

void Dataset::initialize(Runtime &)
{

}

Dataset::ColumnType Dataset::Column::find_type(const std::type_info &t) const
{
	if (t == typeid(String))
        return ColumnType::Text;
	if (t == typeid(double))
        return ColumnType::Numeric;
	assert(t == typeid(bool));
    return ColumnType::Boolean;
}

Dataset::ColumnType Dataset::column_type(intptr_t j) const
{
    return m_columns[j]->type();
}

bool Dataset::is_numeric(intptr_t j) const
{
    return m_columns[j]->type() == ColumnType::Numeric;
}

bool Dataset::is_text(intptr_t j) const
{
    return m_columns[j]->type() == ColumnType::Text;
}

bool Dataset::is_boolean(intptr_t j) const
{
    return m_columns[j]->type() == ColumnType::Boolean;
}

std::span<const double> Dataset::numeric_column(intptr_t j) const
{
    auto col = m_columns[j].get();
    if (col->type() != ColumnType::Numeric) {
        throw error("Column '%' is not numeric", m_labels[j]);
    }
    auto &data = cast_num(col)->data;
    return { data.begin(), data.end() };
}

std::span<const String> Dataset::text_column(intptr_t j) const
{
    auto col = m_columns[j].get();
    if (col->type() != ColumnType::Text) {
        throw error("Column '%' is not text", m_labels[j]);
    }
    auto &data = cast_string(col)->data;
    return { data.begin(), data.end() };
}

std::span<const bool> Dataset::boolean_column(intptr_t j) const
{
    auto col = m_columns[j].get();
    if (col->type() != ColumnType::Boolean) {
        throw error("Column '%' is not boolean", m_labels[j]);
    }
    auto &data = cast_bool(col)->data;
    return { data.begin(), data.end() };
}

Array<String> Dataset::get_levels(intptr_t j) const
{
    auto col = m_columns[j].get();
    if (col->type() != ColumnType::Text) {
        throw error("Column '%' is not text", m_labels[j]);
    }
    auto &data = cast_string(col)->data;
    std::set<String> unique;
    for (auto &val : data) {
        unique.insert(val);
    }
    Array<String> levels;
    for (auto &val : unique) {
        levels.append(val);
    }
    return levels;
}

void Dataset::remove_row(intptr_t i)
{
    assert(i >= 0 && i < nrow);

    for (intptr_t j = 0; j < ncol; j++)
    {
        auto col = m_columns[j].get();

        switch (col->type())
        {
        case ColumnType::Numeric:
            cast_num(col)->data.remove_at(i);
            break;
        case ColumnType::Boolean:
            cast_bool(col)->data.remove_at(i);
            break;
        default:
            cast_string(col)->data.remove_at(i);
            break;
        }
    }

    nrow--;
}

void Dataset::remove_column(intptr_t j)
{
    assert(j >= 0 && j < ncol);
    m_units.erase(m_labels[j]);
    m_origins.erase(m_labels[j]);
    m_labels.remove_at(j);
    m_columns.remove_at(j);
    ncol--;
}

String Dataset::copy_name(intptr_t src) const
{
    assert(src >= 0 && src < ncol);
    String label = m_labels[src];
    label.append(" (copy)");
    for (int n = 2; has_column_named(label); n++)
    {
        label = m_labels[src];
        label.append(String::format(" (copy %d)", n));
    }
    return label;
}

void Dataset::duplicate_column(intptr_t src, intptr_t dest, const String &name)
{
    assert(src >= 0 && src < ncol);
    assert(dest >= 0 && dest <= ncol);
    check_new_column_names({ name }, "Cannot duplicate column");

    auto cloned = std::unique_ptr<Column>(m_columns[src]->clone());

    auto unit = get_unit(src);
    if (!unit.empty()) m_units[name] = unit;
    auto origin = get_origin(src);
    if (!origin.empty()) m_origins[name] = origin;

    // Inserting at dest == ncol appends at the end.
    m_labels.insert(dest, name);
    m_columns.insert(dest, std::move(cloned));
    ncol++;
    m_content_modified = true;
}

void Dataset::move_column(intptr_t src, intptr_t dest)
{
    assert(src >= 0 && src < ncol);
    assert(dest >= 0 && dest < ncol);
    if (src == dest) return;

    // Extract the column and label from the source position.
    auto col = std::move(m_columns[src]);
    auto label = m_labels[src];
    m_labels.remove_at(src);
    m_columns.remove_at(src);

    // After removal the array has ncol-1 elements. Inserting at the
    // original dest position produces the correct final ordering because
    // inserting at dest == ncol-1 appends at the end.
    m_labels.insert(dest, std::move(label));
    m_columns.insert(dest, std::move(col));
    m_content_modified = true;
}


// ── Undo/redo support ─────────────────────────────────────

Dataset::SavedRow Dataset::extract_row(intptr_t i)
{
	assert(i >= 0 && i < nrow);

	SavedRow row;
	row.cells.resize(ncol);

	for (intptr_t j = 0; j < ncol; j++)
	{
		auto col = m_columns[j].get();
		CellValue &cv = row.cells[j];
		cv.type = col->type();

		switch (cv.type)
		{
		case ColumnType::Numeric:
			cv.num = cast_num(col)->get(i);
			break;
		case ColumnType::Boolean:
			cv.flag = cast_bool(col)->get(i);
			break;
		default:
			cv.str = cast_string(col)->get(i);
			break;
		}
	}

	// Now remove the row (shifts subsequent rows up).
	remove_row(i);
	return row;
}

void Dataset::insert_row(intptr_t i, const SavedRow &row)
{
	assert(i >= 0 && i <= nrow);
	assert(row.cells.size() == ncol);

	for (intptr_t j = 0; j < ncol; j++)
	{
		auto col = m_columns[j].get();
		auto &cv = row.cells[j];

		switch (cv.type)
		{
		case ColumnType::Numeric:
			cast_num(col)->data.insert(i, cv.num);
			break;
		case ColumnType::Boolean:
			cast_bool(col)->data.insert(i, cv.flag);
			break;
		default:
			cast_string(col)->data.insert(i, cv.str);
			break;
		}
	}

	nrow++;
}

Dataset::SavedColumn Dataset::extract_column(intptr_t j)
{
	assert(j >= 0 && j < ncol);
	SavedColumn sc;
	sc.label = m_labels[j];
	sc.unit = get_unit(j);
	sc.origin = get_origin(j);
	m_units.erase(m_labels[j]);
	m_origins.erase(m_labels[j]);
	sc.data = std::move(m_columns[j]);
	m_labels.remove_at(j);
	m_columns.remove_at(j);
	ncol--;
	return sc;
}

void Dataset::insert_column(intptr_t j, SavedColumn col)
{
	assert(j >= 0 && j <= ncol);

	// Inserting at j == ncol appends at the end.
	if (!col.unit.empty()) m_units[col.label] = col.unit;
	if (!col.origin.empty()) m_origins[col.label] = col.origin;
	m_labels.insert(j, std::move(col.label));
	m_columns.insert(j, std::move(col.data));
	ncol++;
}


// ── Set operations ─────────────────────────────────────────

String Dataset::row_key(intptr_t i) const
{
	String key;
	for (intptr_t j = 0; j < ncol; j++) {
		if (j > 0) key.append('\t');
		key.append(get_cell(i, j));
	}
	return key;
}

void Dataset::append_row_from(const Dataset &source, intptr_t i)
{
	for (intptr_t j = 0; j < ncol; j++)
	{
		auto *dst = m_columns[j].get();
		auto *src = source.m_columns[j].get();

		switch (dst->type())
		{
		case ColumnType::Numeric:
			cast_num(dst)->data.append(cast_num(src)->get(i));
			break;
		case ColumnType::Boolean:
			cast_bool(dst)->data.append(cast_bool(src)->get(i));
			break;
		default:
			cast_string(dst)->data.append(cast_string(src)->get(i));
			break;
		}
	}
	nrow++;
}

void Dataset::check_columns_compatible(const Dataset &other) const
{
	if (ncol != other.ncol) {
		throw error("Cannot combine datasets: they have different numbers of columns (% vs %)", ncol, other.ncol);
	}
	for (intptr_t j = 0; j < ncol; j++) {
		if (m_labels[j] != other.m_labels[j]) {
			throw error("Cannot combine datasets: column % has different names (\"%\" vs \"%\")", j + 1, m_labels[j], other.m_labels[j]);
		}
		if (m_columns[j]->type() != other.m_columns[j]->type()) {
			throw error("Cannot combine datasets: column \"%\" has different types", m_labels[j]);
		}
	}
}

Handle<Dataset> Dataset::unite(const Dataset &other, const String &label) const
{
	check_columns_compatible(other);

	// Start with a copy of this dataset.
	auto result = Handle<Dataset>::make(*this);
	result->m_loaded = true;
	result->set_label(label, false);

	// Build a set of row keys from this dataset.
	std::set<String> keys;
	for (intptr_t i = 0; i < nrow; i++) {
		keys.insert(row_key(i));
	}

	// Add rows from other that are not already present.
	for (intptr_t i = 0; i < other.nrow; i++) {
		auto key = other.row_key(i);
		if (keys.find(key) == keys.end()) {
			keys.insert(std::move(key));
			result->append_row_from(other, i);
		}
	}

	auto parent = Project::get()->data().get();
	parent->append(result, false);

	return result;
}

Handle<Dataset> Dataset::intersect(const Dataset &other, const String &label) const
{
	check_columns_compatible(other);

	// Build a set of row keys from B.
	std::set<String> other_keys;
	for (intptr_t i = 0; i < other.nrow; i++) {
		other_keys.insert(other.row_key(i));
	}

	// Create an empty result with the same column structure.
	auto result = Handle<Dataset>::make(nullptr);
	result->m_labels = m_labels;
	result->m_units = m_units;
	result->m_origins = m_origins;
	result->ncol = ncol;
	result->m_loaded = true;
	result->m_content_modified = true;
	result->set_label(label, false);

	for (intptr_t j = 0; j < ncol; j++) {
		result->m_columns.append(std::unique_ptr<Column>(m_columns[j]->clone()));
	}
	// Columns were cloned with all rows — reset them to empty.
	for (intptr_t j = 0; j < ncol; j++) {
		result->m_columns[j]->resize(0);
	}

	// Keep rows from A that also appear in B.
	for (intptr_t i = 0; i < nrow; i++) {
		if (other_keys.count(row_key(i))) {
			result->append_row_from(*this, i);
		}
	}

	auto parent = Project::get()->data().get();
	parent->append(result, false);

	return result;
}

Handle<Dataset> Dataset::complement(const Dataset &other, const String &label) const
{
	check_columns_compatible(other);

	// Build a set of row keys from B.
	std::set<String> other_keys;
	for (intptr_t i = 0; i < other.nrow; i++) {
		other_keys.insert(other.row_key(i));
	}

	// Create an empty result with the same column structure.
	auto result = Handle<Dataset>::make(nullptr);
	result->m_labels = m_labels;
	result->m_units = m_units;
	result->m_origins = m_origins;
	result->ncol = ncol;
	result->m_loaded = true;
	result->m_content_modified = true;
	result->set_label(label, false);

	for (intptr_t j = 0; j < ncol; j++) {
		result->m_columns.append(std::unique_ptr<Column>(m_columns[j]->clone()));
	}
	for (intptr_t j = 0; j < ncol; j++) {
		result->m_columns[j]->resize(0);
	}

	// Keep rows from A that do NOT appear in B.
	for (intptr_t i = 0; i < nrow; i++) {
		if (!other_keys.count(row_key(i))) {
			result->append_row_from(*this, i);
		}
	}

	auto parent = Project::get()->data().get();
	parent->append(result, false);

	return result;
}

Handle<Dataset> Dataset::merge(const DataTable &other, const String &label,
                               const Array<std::pair<String, intptr_t>> &columns_to_add,
                               const Array<std::pair<intptr_t, intptr_t>> &columns_to_overwrite) const
{
	if (nrow != other.row_count()) {
		throw error("Cannot merge: tables have different numbers of rows (% vs %)", nrow, other.row_count());
	}
	{
		Array<String> names;
		for (auto &entry : columns_to_add) names.append(entry.first);
		check_new_column_names(names, "Cannot merge");
	}

	// Start with a copy of this dataset.
	auto result = Handle<Dataset>::make(*this);
	result->m_loaded = true;
	result->set_label(label, false);

	// Overwrite columns: replace A's column data with B's cell values.
	for (auto &[a_col, b_col] : columns_to_overwrite)
	{
		auto *col = result->m_columns[a_col].get();
		for (intptr_t i = 0; i < nrow; i++)
		{
			auto val = other.get_cell(i, b_col);
			switch (col->type())
			{
			case ColumnType::Numeric:
			{
				// As stored, not rounded for display (a concordance rounds its measurements in get_cell()).
				bool ok;
				val.to_float(&ok);
				result->cast_num(col)->set(i, ok ? other.get_number(i, b_col) : std::nan(""));
				break;
			}
			case ColumnType::Boolean:
				result->cast_bool(col)->set(i, val.to_bool());
				break;
			default:
				result->cast_string(col)->set(i, val);
				break;
			}
		}
	}

	// Add new columns from B, keeping their type. A dataset's columns have one; for other tables (concordances), a
	// column is numeric if every non-missing cell is a number, as when a CSV file is read. Numbers are copied as stored
	// (get_number()), not as a concordance displays them.
	auto *other_ds = dynamic_cast<const Dataset *>(&other);
	for (auto &[hdr, b_col] : columns_to_add)
	{
		ColumnType type;
		if (other_ds)
		{
			type = other_ds->column_type(b_col);
		}
		else
		{
			type = ColumnType::Numeric;
			for (intptr_t i = 0; i < nrow; i++)
			{
				auto cell = other.get_cell(i, b_col);
				if (is_missing_value_token(cell.view())) continue;
				bool ok;
				cell.to_float(&ok);
				if (!ok) { type = ColumnType::Text; break; }
			}
		}

		std::unique_ptr<Column> new_col;
		switch (type)
		{
		case ColumnType::Numeric:
		{
			auto col = std::make_unique<TColumn<double>>(nrow);
			for (intptr_t i = 0; i < nrow; i++) {
				col->set(i, other.get_number(i, b_col));
			}
			new_col = std::move(col);
			break;
		}
		case ColumnType::Boolean:
		{
			auto col = std::make_unique<TColumn<bool>>(nrow);
			for (intptr_t i = 0; i < nrow; i++) {
				col->set(i, other.get_cell(i, b_col).to_bool());
			}
			new_col = std::move(col);
			break;
		}
		default:
		{
			auto col = std::make_unique<TColumn<String>>(nrow);
			for (intptr_t i = 0; i < nrow; i++) {
				col->set(i, other.get_cell(i, b_col));
			}
			new_col = std::move(col);
			break;
		}
		}

		auto unit = other.get_unit(b_col);
		if (!unit.empty()) result->m_units[hdr] = unit;
		auto origin = other.get_origin(b_col);
		if (!origin.empty()) result->m_origins[hdr] = origin;
		result->m_labels.append(hdr);
		result->m_columns.append(std::move(new_col));
		result->ncol++;
	}

	auto parent = Project::get()->data().get();
	parent->append(result, false);

	return result;
}

Handle<Dataset> Dataset::subset(const std::vector<int> &rows_0based, const String &label) const
{
	// Create an empty result with the same column structure.
	auto result = Handle<Dataset>::make(nullptr);
	result->m_labels = m_labels;
	result->m_units = m_units;
	result->m_origins = m_origins;
	result->ncol = ncol;
	result->m_loaded = true;
	result->m_content_modified = true;
	result->set_label(label, false);

	for (intptr_t j = 0; j < ncol; j++) {
		result->m_columns.append(std::unique_ptr<Column>(m_columns[j]->clone()));
	}
	// Columns were cloned with all rows — reset them to empty.
	for (intptr_t j = 0; j < ncol; j++) {
		result->m_columns[j]->resize(0);
	}

	// Append selected rows.
	for (int row : rows_0based) {
		result->append_row_from(*this, row);
	}

	auto parent = Project::get()->data().get();
	parent->append(result, false);

	return result;
}

void Dataset::set_header(intptr_t j, const String &name)
{
	if (j < 0 || j >= ncol) {
		throw error("Column index % is out of range", j);
	}
	if (name.empty()) {
		throw error("Cannot rename column \"%\": column names cannot be empty", m_labels[j]);
	}
	if (has_column_named(name, j)) {
		throw error("Cannot rename column \"%\": there is already a column named \"%\"", m_labels[j], name);
	}
	auto unit = get_unit(j);
	auto origin = get_origin(j);
	m_units.erase(m_labels[j]);
	m_origins.erase(m_labels[j]);
	m_labels[j] = name;
	if (!unit.empty()) m_units[name] = unit;
	if (!origin.empty()) m_origins[name] = origin;
	m_content_modified = true;
}

void Dataset::add_numeric_column(const String &header, const std::vector<double> &values)
{
	if ((intptr_t)values.size() != nrow) {
		throw error("Cannot add column '%': expected % values, got %", header, nrow, (intptr_t)values.size());
	}
	check_new_column_names({ header }, "Cannot add column");

	auto new_col = std::make_unique<TColumn<double>>(nrow);
	for (intptr_t i = 0; i < nrow; i++) {
		new_col->set(i, values[i]);
	}

	m_labels.append(header);
	m_columns.append(std::move(new_col));
	ncol++;
	m_content_modified = true;
}

void Dataset::add_text_column(const String &header, const std::vector<String> &values)
{
	if ((intptr_t)values.size() != nrow) {
		throw error("Cannot add column '%': expected % values, got %", header, nrow, (intptr_t)values.size());
	}
	check_new_column_names({ header }, "Cannot add column");

	auto new_col = std::make_unique<TColumn<String>>(nrow);
	for (intptr_t i = 0; i < nrow; i++) {
		new_col->set(i, values[i]);
	}

	m_labels.append(header);
	m_columns.append(std::move(new_col));
	ncol++;
	m_content_modified = true;
}

Handle<Dataset> Dataset::create_empty(intptr_t nrow)
{
	auto result = Handle<Dataset>::make(nullptr);
	result->nrow = nrow;
	result->ncol = 0;
	result->m_loaded = true;
	result->m_content_modified = true;
	return result;
}

} // namespace phonometrica
