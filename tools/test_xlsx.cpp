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
 * Purpose: test of the reader and writer of XLSX files (phon/utils/xlsx.hpp): files saved by several programs         *
 * (test/data/xlsx), workbooks built here for the special cases (calendars, formats of dates, prefixes, phonetic       *
 * guides...), damaged files, round trips, limits of Excel. Usage: test_xlsx <test/data>. With --dump <file> [sheet],  *
 * print the cells of a file; with --copy <file> <copy>, write its first visible sheet to another file (first row as   *
 * header).                                                                                                            *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <phon/error.hpp>
#include <phon/utils/xlsx.hpp>

#define MINIZ_HEADER_FILE_ONLY
#include <phon/third_party/zip/miniz.h>

#ifdef __linux__
#	include <sys/resource.h>
#endif

using namespace phonometrica;
using namespace phonometrica::utils;
namespace fs = std::filesystem;

using Parts = std::vector<std::pair<std::string, std::string>>;
using Type = XlsxCell::Type;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static void check_equal(const std::string &found, const std::string &expected, const std::string &what)
{
	check(found == expected, what);
	if (found != expected) std::printf("--- expected\n%s\n--- found\n%s\n---\n", expected.c_str(), found.c_str());
}

static String str(const fs::path &p)
{
	auto s = p.u8string();
	return String(reinterpret_cast<const char *>(s.data()), intptr_t(s.size()));
}

static std::string slurp(const fs::path &p)
{
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

static void spit(const fs::path &p, const std::string &content)
{
	std::ofstream out(p, std::ios::binary | std::ios::trunc);
	out << content;
}

// Message of the exception thrown by `f`, or an empty string.
static std::string message_of(const std::function<void()> &f)
{
	try {
		f();
	}
	catch (std::exception &e) {
		return e.what();
	}
	return std::string();
}

static void check_error(const std::function<void()> &f, const std::string &expected, const std::string &what)
{
	auto message = message_of(f);
	check(message.find(expected) != std::string::npos, what);
	if (message.find(expected) == std::string::npos) std::printf("    message: \"%s\"\n", message.c_str());
}

// One line per row: its number, an asterisk if it is hidden, then the cells, such as "B:N512.25".
static std::string dump(XlsxReader &reader, intptr_t sheet, XlsxNotes *notes = nullptr)
{
	std::string out;
	auto result = reader.read(sheet, [&](XlsxRow &row)
	{
		out += std::to_string(row.number) + (row.hidden ? "*" : "");
		for (auto &cell : row.cells)
		{
			auto name = xlsx_cell_name(0, cell.column);
			out += " | " + std::string(name.data(), size_t(name.size()) - 1) + ":";
			char buffer[40];
			std::snprintf(buffer, sizeof(buffer), "%.17g", cell.number);
			std::string text(cell.text.data(), size_t(cell.text.size()));
			for (size_t i; (i = text.find('\n')) != std::string::npos; ) text.replace(i, 1, "\\n");
			switch (cell.type)
			{
				case Type::Number:  out += "N" + std::string(buffer); break;
				case Type::Boolean: out += "B" + std::string(buffer); break;
				case Type::Text:    out += "T" + text; break;
				case Type::Date:    out += "D" + text; break;
				case Type::Error:   out += "E" + text; break;
				case Type::Missing: out += "-"; break;
			}
		}
		out += "\n";
	});
	if (notes) *notes = result;
	return out;
}

static std::string dump(const fs::path &path)
{
	XlsxReader reader(str(path));
	return dump(reader, reader.default_sheet());
}

static void make_zip(const fs::path &path, const Parts &parts)
{
	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	mz_zip_writer_init_heap(&zip, 0, 0);
	for (auto &[name, content] : parts) mz_zip_writer_add_mem(&zip, name.c_str(), content.data(), content.size(), 6);
	void *data = nullptr;
	size_t size = 0;
	mz_zip_writer_finalize_heap_archive(&zip, &data, &size);
	spit(path, std::string(static_cast<char *>(data), size));
	mz_free(data);
	mz_zip_writer_end(&zip);
}

static const std::string MAIN = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
static const std::string REL = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

static std::string relationship(const std::string &id, const std::string &type, const std::string &target)
{
	return "<Relationship Id=\"" + id + "\" Type=\"" + REL + "/" + type + "\" Target=\"" + target + "\"/>";
}

static std::string relationships(const std::string &content)
{
	return "<?xml version=\"1.0\"?><Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">" + content + "</Relationships>";
}

// A minimal workbook with one sheet. `rows` is the content of <sheetData>, `after` follows it.
static Parts workbook(const std::string &rows, const std::string &styles = "", const std::string &strings = "",
                      const std::string &properties = "", const std::string &after = "")
{
	return {
		{ "_rels/.rels", relationships(relationship("r1", "officeDocument", "xl/workbook.xml")) },
		{ "xl/workbook.xml", "<workbook xmlns=\"" + MAIN + "\" xmlns:r=\"" + REL + "\">" + properties +
		                     "<sheets><sheet name=\"S\" sheetId=\"1\" r:id=\"r1\"/></sheets></workbook>" },
		{ "xl/_rels/workbook.xml.rels", relationships(relationship("r1", "worksheet", "worksheets/sheet1.xml") +
		                                              relationship("r2", "styles", "styles.xml") +
		                                              relationship("r3", "sharedStrings", "/xl/sharedStrings.xml")) },
		{ "xl/styles.xml", "<styleSheet xmlns=\"" + MAIN + "\">" + styles + "</styleSheet>" },
		{ "xl/sharedStrings.xml", "<sst xmlns=\"" + MAIN + "\">" + strings + "</sst>" },
		{ "xl/worksheets/sheet1.xml", "<worksheet xmlns=\"" + MAIN + "\"><sheetData>" + rows + "</sheetData>" + after + "</worksheet>" },
	};
}

static std::string &part(Parts &parts, const std::string &name)
{
	for (auto &p : parts) if (p.first == name) return p.second;
	throw std::runtime_error("no part named " + name);
}

static void replace(std::string &text, const std::string &before, const std::string &after)
{
	for (size_t i = 0; (i = text.find(before, i)) != std::string::npos; i += after.size()) text.replace(i, before.size(), after);
}


static void test_programs(const fs::path &data)
{
	std::puts("\nFiles saved by other programs");
	const std::string start =
		"1 | A:Tmot | B:TF1 [Hz] | C:Tvoisé | D:Tdate | E:Theure | F:Tmoment | G:Tformule | H:Terreur | I:Tlocuteur\n"
		"2 | A:Tɛ̃fɑ̃ 😀 <&> | B:N512.25 | C:B1 | D:D2026-12-30 | E:D14:05:00 | F:D2026-12-30 14:05:30 | ";
	{
		XlsxReader reader(str(data / "openpyxl.xlsx"));
		check(reader.sheets().size() == 2 && reader.sheets()[0].name == "Notes" && reader.sheets()[0].hidden &&
		      reader.sheets()[1].name == "Données é & <1>" && !reader.sheets()[1].hidden, "openpyxl: names of the sheets");
		check(reader.default_sheet() == 1, "openpyxl: the hidden sheet is not the default one");
		check(reader.find_sheet("données é & <1>") == 1 && reader.find_sheet("x") == -1, "openpyxl: sheet found by name");
		check(!(reader.application() == XLSX_APPLICATION), "openpyxl: not written by Phonometrica");
		check_equal(dump(reader, 0), "1 | A:Thidden sheet\n", "openpyxl: hidden sheet");
		XlsxNotes notes;
		check_equal(dump(reader, 1, &notes), start + "G:- | H:E#N/A | I:T007\n"
			"4 | A:T deux\\nlignes  | B:N0.10000000000000001 | C:B0 | D:D1900-01-01 | E:D00:00:01 | F:D1999-01-01 00:00:00 | G:- | H:E#DIV/0! | I:Ts\u00a01\n"
			"5 | A:Ten gras ici | B:N-1e-300 | I:T\r\n"
			"6 | A:Tfusion | D:N46386\n"
			"7* | A:Tmasquée | B:N3\n", "openpyxl: cells");
		check(notes.uncalculated == 2 && notes.first_uncalculated == "G2" && notes.errors == 1 && notes.first_error == "H4" &&
		      notes.merged == 1 && notes.first_merged == "A6:C6" && notes.hidden_rows == 1, "openpyxl: notes");
	}
	{
		XlsxReader reader(str(data / "libreoffice.xlsx"));
		check(reader.default_sheet() == 1 && reader.application().starts_with("LibreOffice"), "LibreOffice: sheets and program");
		XlsxNotes notes;
		auto cells = dump(reader, 1, &notes);
		check(cells.starts_with(start + "G:N1024.5 | H:E#N/A | I:T007\n"), "LibreOffice: first rows, with the value of the formula");
		check(cells.find("4 | A:T deux\\nlignes  | B:N0.1") != std::string::npos && cells.find("| G:Tab |") != std::string::npos &&
		      cells.find("5 | A:Ten gras ici") != std::string::npos && cells.find("7* | A:Tmasquée | B:N3") != std::string::npos, "LibreOffice: other rows");
		check(notes.uncalculated == 0 && notes.merged == 1 && notes.hidden_rows == 1, "LibreOffice: notes");
	}
	for (auto *name : { "writexl", "openxlsx" })
	{
		auto cells = dump(data / (std::string(name) + ".xlsx"));
		// openxlsx writes the empty text of the third row, which is an empty cell for us.
		check_equal(cells, "1 | A:Tmot | B:TF1 | C:Tvoisé | D:Tdate | E:Tmoment | F:Tlocuteur\n"
			"2 | A:Tɛ̃fɑ̃ | B:N512.25 | C:B1 | D:D2026-12-30 | E:D2026-12-30 14:05:30 | F:T007\n"
			"3 | A:Ta & b | C:B0 | D:D1970-01-01 | E:D2000-02-29 00:00:00\n"
			"4 | B:N0.10000000000000001 | F:Tx\n", std::string("R, package ") + name);
	}
}

// Number and format of a cell, and the value expected.
struct DateCase { const char *format; const char *value; const char *expected; };

static void check_dates(const fs::path &file, const std::vector<DateCase> &cases, const std::string &properties, const std::string &what)
{
	std::string formats, xfs, rows;
	for (size_t i = 0; i < cases.size(); i++)
	{
		std::string code = cases[i].format, id = std::to_string(200 + i);
		if (code[0] == '#' && code.size() > 1 && std::isdigit((unsigned char) code[1])) {
			id = code.substr(1);  // predefined format
		}
		else
		{
			replace(code, "&", "&amp;"); replace(code, "\"", "&quot;"); replace(code, "<", "&lt;");
			formats += "<numFmt numFmtId=\"" + id + "\" formatCode=\"" + code + "\"/>";
		}
		xfs += "<xf numFmtId=\"" + id + "\"/>";
		rows += "<row><c s=\"" + std::to_string(i) + "\"><v>" + cases[i].value + "</v></c></row>";
	}
	make_zip(file, workbook(rows, "<numFmts>" + formats + "</numFmts><cellStyleXfs><xf numFmtId=\"14\"/></cellStyleXfs><cellXfs>" + xfs + "</cellXfs>", "", properties));
	XlsxReader reader(str(file));
	std::istringstream lines(dump(reader, 0));
	for (auto &c : cases)
	{
		std::string line;
		std::getline(lines, line);
		check_equal(line.substr(line.find("A:") + 2), c.expected, what + ": " + c.value + " as " + c.format);
	}
}

static void test_dates(const fs::path &dir)
{
	std::puts("\nDates");
	check_dates(dir / "dates.xlsx", {
		{ "#14", "46386", "D2026-12-30" }, { "#14", "1", "D1900-01-01" }, { "#14", "59", "D1900-02-28" },
		{ "#14", "60", "D1900-02-29" }, { "#14", "61", "D1900-03-01" }, { "#14", "2958465", "D9999-12-31" },
		{ "#14", "2958466", "N2958466" }, { "#14", "0", "D1899-12-31" }, { "#14", "-1", "D1899-12-29" },
		{ "#14", "36585", "D2000-02-29" }, { "#14", "46386.25", "D2026-12-30 06:00:00" },
		{ "#22", "46386", "D2026-12-30 00:00:00" }, { "#22", "46386.999999999", "D2026-12-31 00:00:00" },
		{ "#20", "0.5868055555555556", "D14:05:00" }, { "#20", "0", "D00:00:00" }, { "#21", "46386.5", "D2026-12-30 12:00:00" },
		{ "#47", "0.000011574074074074", "D00:00:01" }, { "#47", "0.00001736111111111", "D00:00:01.500" },
		{ "#46", "2.0625", "D49:30:00" }, { "[h]:mm:ss", "-0.0625", "D-01:30:00" }, { "[mm]:ss", "0.5", "D12:00:00" },
		{ "#30", "46386", "D2026-12-30" }, { "#0", "46386", "N46386" }, { "#2", "46386", "N46386" }, { "#9", "0.5", "N0.5" }, { "#49", "46386", "N46386" },
		{ "yyyy\\-mm\\-dd", "46386", "D2026-12-30" }, { "mmm", "46386", "D2026-12-30" }, { "mm:ss.0", "0.5", "D12:00:00" },
		{ "h:mm AM/PM", "0.5", "D12:00:00" }, { "[$-409]d\\-mmm\\-yy;@", "46386", "D2026-12-30" },
		{ "[$-F800]dddd\\,\\ mmmm\\ dd\\,\\ yyyy", "46386", "D2026-12-30" }, { "dd/mm/yyyy hh:mm", "46386.5", "D2026-12-30 12:00:00" },
		{ "[$-411]ggge\"年\"m\"月\"d\"日\"", "46386", "D2026-12-30" }, { "D/M/YYYY", "46386", "D2026-12-30" },
		{ "General", "46386", "N46386" }, { "0.00", "46386", "N46386" }, { "0.00E+00", "46386", "N46386" },
		{ "#,##0 \"days\"", "12", "N12" }, { "0\\d", "12", "N12" }, { "0_s", "12", "N12" }, { "[Red]0.0;[Magenta]-0.0", "12", "N12" },
		{ "0;dd", "12", "N12" }, { "[<100]0;0", "12", "N12" }, { "@", "12", "N12" },
	}, "", "1900");
	check_dates(dir / "dates1904.xlsx", { { "#14", "44924", "D2026-12-30" }, { "#14", "0", "D1904-01-01" }, { "#22", "0.5", "D1904-01-01 12:00:00" },
		{ "#14", "-1", "D1903-12-31" }, { "#14", "60", "D1904-03-01" }, { "#20", "0.5", "D12:00:00" } }, "<workbookPr date1904=\"1\"/>", "1904");
}

static void test_special_cases(const fs::path &dir)
{
	std::puts("\nSpecial cases");
	auto file = dir / "case.xlsx";
	auto cells = [&](const Parts &parts, XlsxNotes *notes = nullptr) {
		make_zip(file, parts);
		XlsxReader reader(str(file));
		return dump(reader, 0, notes);
	};

	check_equal(cells(workbook("")), "", "an empty sheet");
	check_equal(cells(workbook("<row><c><v>1</v></c><c/><c><v>3</v></c></row><row/><row r=\"9\"><c r=\"XFD9\"><v>4</v></c></row><row><c><v>5</v></c></row>")),
		"1 | A:N1 | C:N3\n9 | XFD:N4\n10 | A:N5\n", "cells and rows without a position");
	check_equal(cells(workbook("<row r='1'><c r='C1'><v>3</v></c><c r='A1'><v>1</v></c></row>")), "1 | A:N1 | C:N3\n", "cells in another order, simple quotes");
	check_equal(cells(workbook("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"B1\" t=\"s\"><v>1</v></c><c r=\"C1\" t=\"s\"><v>2</v></c><c r=\"D1\" t=\"s\"><v>3</v></c><c r=\"E1\" t=\"s\"><v>4</v></c></row>", "",
		"<si><t>東京</t><rPh sb=\"0\" eb=\"2\"><t>トウキョウ</t></rPh><phoneticPr fontId=\"1\"/></si><si><r><t xml:space=\"preserve\">a </t></r><r><rPr><b/></rPr><t>b</t></r></si><si><t/></si>"
		"<si><t>_x005F_x0041_ _xD83D__xDE00_ _x00e9_ _x12_ &#x25B;&#38;</t></si><si><t><![CDATA[<a&b>]]></t></si>")),
		"1 | A:T東京 | B:Ta b | D:T_x0041_ 😀 é _x12_ ɛ& | E:T<a&b>\n", "phonetic guide, rich text, empty text, escapes, CDATA");
	check_equal(cells(workbook("<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><r><t>a</t></r><r><t>b</t></r><rPh sb=\"0\" eb=\"1\"><t>x</t></rPh></is></c><c r=\"B1\" t=\"str\"><f>A1&amp;\"&lt;\"</f><v>ab&lt;</v></c>"
		"<c r=\"C1\" t=\"str\"><f>\"\"</f><v></v></c><c r=\"D1\"><f>1+1</f><v/></c><c r=\"E1\"><f t=\"shared\" si=\"0\"/><v>2</v></c><c r=\"F1\" t=\"b\"><v>1</v></c><c r=\"G1\" t=\"e\"><v>#REF!</v></c></row>")),
		"1 | A:Tab | B:Tab< | D:- | E:N2 | F:B1 | G:E#REF!\n", "inline text, results of formulas");
	check_equal(cells(workbook("<row r=\"1\"><c r=\"A1\"><v>1.7976931348623157E+308</v></c><c r=\"B1\"><v>4.9406564584124654E-324</v></c><c r=\"C1\"><v>1028.0999999999999</v></c><c r=\"D1\"><v>-0</v></c></row>")),
		"1 | A:N1.7976931348623157e+308 | B:N4.9406564584124654e-324 | C:N1028.0999999999999 | D:N-0\n", "extreme numbers");
	check_equal(cells(workbook("<!-- a > b --><?x y?><row r=\"1\" note=\"a > b\" ><c r = \"A1\"\n><v>1</v ></c></row>")), "1 | A:N1\n", "comments, instructions, '>' in an attribute");
	check_equal(cells(workbook("<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>a\r\nb</t></is></c></row>")), "1 | A:Ta\\nb\n", "line breaks of Windows");

	// Cells of other elements must not be mistaken for those of the table.
	XlsxNotes notes;
	check_equal(cells(workbook("<row r=\"1\"><c r=\"A1\"><v>1</v></c></row>", "", "", "", "<mergeCells count=\"2\"><mergeCell ref=\"A1:B1\"/><mergeCell ref=\"C1:D1\"/></mergeCells>"
		"<extLst><ext><row r=\"5\"><c r=\"A5\"><v>7</v></c></row></ext></extLst>"), &notes), "1 | A:N1\n", "extensions after the table");
	check(notes.merged == 2 && notes.first_merged == "A1:B1", "merged cells");

	// The strict version of the standard: other addresses, dates written as text.
	auto strict = workbook("<row r=\"1\"><c r=\"A1\" s=\"0\" t=\"d\"><v>2026-12-30</v></c><c r=\"B1\" s=\"1\" t=\"d\"><v>2026-12-30T14:05:30.000</v></c><c r=\"C1\" s=\"0\" t=\"d\"><v>2026-12-30T00:00:00Z</v></c></row>",
		"<cellXfs><xf numFmtId=\"14\"/><xf numFmtId=\"22\"/></cellXfs>");
	for (auto &p : strict)
	{
		replace(p.second, MAIN, "http://purl.oclc.org/ooxml/spreadsheetml/main");
		replace(p.second, REL, "http://purl.oclc.org/ooxml/officeDocument/relationships");
	}
	check_equal(cells(strict), "1 | A:D2026-12-30 | B:D2026-12-30 14:05:30 | C:D2026-12-30\n", "Strict Open XML");

	// Prefixed names, BOM, names of parts with another case, text longer than a block.
	auto prefixed = workbook("<x:row r=\"1\"><x:c r=\"A1\" t=\"s\"><x:v>0</x:v></x:c><x:c r=\"B1\" s=\"0\"><x:v>46386</x:v></x:c></x:row>", "", "");
	for (auto *name : { "xl/worksheets/sheet1.xml", "xl/styles.xml", "xl/sharedStrings.xml", "xl/workbook.xml" })
	{
		auto &text = part(prefixed, name);
		replace(text, "<", "<x:"); replace(text, "<x:/", "</x:"); replace(text, "x:x:", "x:"); replace(text, "xmlns=", "xmlns:x=");
	}
	const std::string longtext(700000, 'z');
	replace(part(prefixed, "xl/sharedStrings.xml"), "</x:sst>", "<x:si><x:t>" + longtext + "</x:t></x:si></x:sst>");
	replace(part(prefixed, "xl/styles.xml"), "</x:styleSheet>", "<x:numFmts><x:numFmt numFmtId=\"170\" formatCode=\"yyyy\"/></x:numFmts><x:cellXfs><x:xf numFmtId=\"170\"/></x:cellXfs></x:styleSheet>");
	part(prefixed, "xl/worksheets/sheet1.xml").insert(0, "\xEF\xBB\xBF");
	for (auto &p : prefixed) if (p.first == "xl/sharedStrings.xml") p.first = "xl/SharedStrings.xml";
	check(cells(prefixed) == "1 | A:T" + longtext + " | B:D2026-12-30\n", "prefixed names, byte order mark, long text, case of the names of parts");

	// Blocks: rows of varied lengths, so that the boundaries fall anywhere in the tags.
	std::string rows, expected;
	for (int i = 1; i <= 60000; i++)
	{
		auto n = std::to_string(i);
		std::string pad(size_t(i % 37), 'p');
		rows += "<row r=\"" + n + "\" spans=\"" + pad + "\"><c r=\"A" + n + "\"><v>" + n + "</v></c><c r=\"B" + n + "\" t=\"inlineStr\"><is><t>é&amp;" + pad + "</t></is></c></row>";
		expected += n + " | A:N" + n + " | B:Té&" + pad + "\n";
	}
	check(cells(workbook(rows)) == expected, "60,000 rows across the boundaries of the blocks");
}

static void test_errors(const fs::path &dir, const fs::path &data)
{
	std::puts("\nFiles that cannot be read");
	auto file = dir / "error.xlsx";
	auto open = [&] { XlsxReader reader(str(file)); dump(reader, 0); };
	auto rejected = [&](const Parts &parts, const std::string &expected, const std::string &what) {
		make_zip(file, parts);
		check_error(open, expected, what);
	};
	const std::string row = "<row r=\"1\"><c r=\"A1\"><v>1</v></c></row>";

	check_error([&] { XlsxReader reader(str(dir / "none.xlsx")); }, "Cannot open", "missing file");
	check_error([&] { XlsxReader reader(str(dir)); }, "Cannot", "a folder");
	spit(file, ""); check_error(open, "not an XLSX file", "empty file");
	spit(file, "a,b\n1,2\n and some more text to have a file of a certain size"); check_error(open, "not an XLSX file", "CSV file");
	spit(file, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1" + std::string(600, '\0')); check_error(open, "password", "old format, or password");
	rejected({ { "mimetype", "application/vnd.oasis.opendocument.spreadsheet" } }, "not an XLSX file", "another kind of archive");
	rejected({ { "_rels/.rels", relationships(relationship("r1", "officeDocument", "xl/workbook.bin")) } }, "xlsb", "binary workbook");

	auto whole = slurp(data / "openpyxl.xlsx");
	spit(file, whole.substr(0, whole.size() / 2)); check_error(open, "damaged or incomplete", "truncated archive");
	bool quiet = true;
	int refused = 0;
	for (size_t i = 0; i < whole.size(); i += 7)  // any outcome but a crash, a hang or a foreign exception
	{
		auto altered = whole;
		altered[i] = char(altered[i] ^ 0x55);
		spit(file, altered);
		try { XlsxReader reader(str(file)); for (size_t s = 0; s < reader.sheets().size(); s++) dump(reader, intptr_t(s)); }
		catch (std::runtime_error &) { refused++; }
		catch (...) { quiet = false; }
	}
	check(quiet && refused > 100, "altered bytes (" + std::to_string(refused) + " files refused)");
	{
		// Altered data in a stored part: only the checksum reveals it.
		make_zip(file, workbook(row));
		auto bytes = slurp(file);
		mz_zip_archive zip; mz_zip_zero_struct(&zip);
		mz_zip_writer_init_heap(&zip, 0, 0);
		for (auto &p : workbook(row)) mz_zip_writer_add_mem(&zip, p.first.c_str(), p.second.data(), p.second.size(), 0);
		void *data_ = nullptr; size_t size = 0;
		mz_zip_writer_finalize_heap_archive(&zip, &data_, &size);
		std::string stored(static_cast<char *>(data_), size);
		mz_free(data_); mz_zip_writer_end(&zip);
		replace(stored, "<v>1</v>", "<v>2</v>");
		spit(file, stored);
		check_error(open, "cannot be decompressed", "wrong checksum");
	}

	auto parts = workbook(row);
	parts.pop_back();
	rejected(parts, "does not contain xl/worksheets/sheet1.xml", "missing sheet");
	rejected(workbook("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>3</v></c></row>"), "cell A1", "index of a text that does not exist");
	rejected(workbook("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>-1</v></c></row>"), "cell A1", "negative index of a text");
	rejected(workbook("<row r=\"1\"><c r=\"A1\"><v>1,5</v></c></row>"), "cell A1", "invalid number");
	rejected(workbook("<row r=\"1\"><c r=\"A1\"><v>nan</v></c></row>"), "cell A1", "nan");
	rejected(workbook("<row r=\"1\"><c r=\"XFE1\"><v>1</v></c></row>"), "invalid position", "column beyond the limit");
	rejected(workbook("<row r=\"1048577\"/>"), "not in order", "row beyond the limit");
	rejected(workbook("<row r=\"2\"/><row r=\"1\"/>"), "not in order", "rows in the wrong order");
	rejected(workbook("<row r=\"1\"><c r=\"A2\"><v>1</v></c></row>"), "invalid position", "cell of another row");
	rejected(workbook("<row r=\"1\"><c r=\"A1\"><v>1</v></c><c r=\"A1\"><v>1</v></c></row>"), "twice", "cell defined twice");
	rejected(workbook("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>&xxe;</v></c></row>"), "entity", "unknown entity");
	parts = workbook(row);
	auto &sheet = part(parts, "xl/worksheets/sheet1.xml");
	auto complete = sheet;
	sheet = complete.substr(0, complete.size() / 2); rejected(parts, "unfinished", "unfinished sheet");
	sheet = "<!DOCTYPE x [<!ENTITY a \"b\">]>" + complete; rejected(parts, "document type", "document type declaration");
	sheet = "\xFF\xFE<" + std::string(1, '\0'); rejected(parts, "UTF-16", "UTF-16");
	parts = workbook(row);
	replace(part(parts, "xl/_rels/workbook.xml.rels"), "/worksheet\"", "/chartsheet\"");
	rejected(parts, "any sheet", "only a chart");
}

static void test_writer(const fs::path &dir)
{
	std::puts("\nWriter");
	auto file = dir / fs::path(u8"écrit ɛ̃.xlsx");
	const double inf = std::numeric_limits<double>::infinity();
	const std::vector<double> numbers = { 0, -0.0, 1, -1, 0.1, 1.0 / 3, 1e-300, 5e-324, 1.7976931348623157e308, 9007199254740993.0, 1e20, 123456789012345678.0, 3.141592653589793 };
	const std::vector<std::string> texts = { "ɛ̃fɑ̃", " a ", "a\nb", "a\tb", "a\r\nb", "<&>\"'", "=1+1", "-s", "1-2", "007", "true", "_x0041_", "_x", "a_x000D_b", "\x01\x1F", "😀", "NA", "]]>", "\xEF\xBF\xBE",
		std::string(size_t(XLSX_MAX_TEXT), 'x') };

	write_xlsx(str(file), "Données & <1>", { "nombre", "texte", "bool", "vide", "F1 [Hz]", "" }, intptr_t(texts.size()), [&](intptr_t i, XlsxRowWriter &row) {
		row.number(size_t(i) < numbers.size() ? numbers[size_t(i)] : std::nan(""));
		row.text(texts[size_t(i)]);
		row.boolean(i % 2 == 0);
		row.skip();
		if (i == 0) row.number(inf);
		if (i == 1) row.number(-inf);
	});
	XlsxReader reader(str(file));
	check(reader.application() == XLSX_APPLICATION, "the program is recorded");
	check(reader.sheets().size() == 1 && reader.sheets()[0].name == "Données & <1>", "name of the sheet");
	bool same = true;
	intptr_t count = 0;
	auto notes = reader.read(0, [&](XlsxRow &row)
	{
		size_t i = size_t(row.number - 2);
		count++;
		if (row.number == 1)
		{
			same = same && row.cells.size() == 5 && row.cells[4].text == "F1 [Hz]" && row.cells[3].text == "vide";
			return;
		}
		size_t j = 0;
		if (i < numbers.size())
		{
			auto &c = row.cells[j++];
			if (c.type != Type::Number || std::memcmp(&c.number, &numbers[i], sizeof(double)) != 0) { same = false; std::printf("    number %g\n", numbers[i]); }
		}
		auto &t = row.cells[j++];
		if (t.type != Type::Text || t.column != 1 || !(t.text == std::string_view(texts[i]))) { same = false; std::printf("    text %zu\n", i); }
		auto &b = row.cells[j++];
		if (b.type != Type::Boolean || b.number != (i % 2 == 0)) same = false;
		if (i < 2 && !(row.cells[j].column == 4 && row.cells[j].text == (i ? "-inf" : "inf"))) same = false;
	});
	check(same && count == intptr_t(texts.size()) + 1, "every value is read again exactly");
	check(notes.uncalculated + notes.errors + notes.merged + notes.hidden_rows == 0, "nothing to report");

	{
		mz_zip_archive zip; mz_zip_zero_struct(&zip);
		auto bytes = slurp(file);
		mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0);
		bool permissions = true, sizes = true;
		for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); i++)
		{
			mz_zip_archive_file_stat info;
			mz_zip_reader_file_stat(&zip, i, &info);
			permissions = permissions && (info.m_external_attr >> 16) == 0100644;
			sizes = sizes && !(info.m_bit_flag & 8);
		}
		check(permissions && sizes && mz_zip_reader_get_num_files(&zip) == 7, "archive: permissions, sizes in the headers");
		check(mz_zip_validate_archive(&zip, 0), "archive: valid");
		mz_zip_reader_end(&zip);
	}

	write_xlsx(str(file), "S", { "a" }, 0, [](intptr_t, XlsxRowWriter &) { });
	check_equal(dump(file), "1 | A:Ta\n", "a table without rows");
	write_xlsx(str(file), "S", { }, 0, [](intptr_t, XlsxRowWriter &) { });
	check_equal(dump(file), "", "a table without columns");
	write_xlsx(str(file), "S", { "a", "b" }, 3, [](intptr_t i, XlsxRowWriter &row) { if (i == 1) row.text("caf\xE9 \xF0\x9F"); });
	check_equal(dump(file), "1 | A:Ta | B:Tb\n3 | A:Tcaf\uFFFD \uFFFD\uFFFD\n", "short rows, bytes that are not UTF-8");

	std::puts("\nLimits and failures");
	auto before = slurp(file);
	auto none = [](intptr_t, XlsxRowWriter &) { };
	auto refused = [&](const std::function<void()> &f, const std::string &expected, const std::string &what)
	{
		check_error(f, expected, what);
		size_t files = 0;
		for (auto &entry : fs::directory_iterator(dir)) if (entry.path().u8string().find(u8"écrit") != std::u8string::npos) files++;
		check(slurp(file) == before && files == 1, "    the previous file is untouched");
	};
	refused([&] { write_xlsx(str(file), "S", { "a" }, XLSX_MAX_ROWS, none); }, "1048576 rows", "too many rows");
	refused([&] { write_xlsx(str(file), "S", std::vector<String>(size_t(XLSX_MAX_COLUMNS) + 1, "a"), 0, none); }, "16385 columns", "too many columns");
	refused([&] { write_xlsx(str(file), "S", { "a", "b" }, 1, [](intptr_t, XlsxRowWriter &row) { row.skip(); row.text(std::string(size_t(XLSX_MAX_TEXT) + 1, 'x')); }); }, "cell B2", "text too long");
	refused([&] { write_xlsx(str(file), "S", { "a" }, 1, [](intptr_t, XlsxRowWriter &row) { std::string s; for (int i = 0; i < 16384; i++) s += "😀"; row.text(s); }); }, "cell A2", "text too long, counted as Excel does");
	refused([&] { write_xlsx(str(file), "S", { "a" }, 1, [](intptr_t, XlsxRowWriter &row) { row.skip(); row.number(1); }); }, "more cells", "too many cells in a row");
	refused([&] { write_xlsx(str(file), "S", { "a" }, 50000, [](intptr_t i, XlsxRowWriter &row) { if (i == 40000) throw std::runtime_error("stop"); row.number(double(i)); }); }, "stop", "exception of the caller");
	for (auto *name : { "", "a/b", "a:b", "[a", "'a", "a'", "history", "12345678901234567890123456789012", "a\nb" })
		refused([&] { write_xlsx(str(file), name, { "a" }, 0, none); }, "Invalid name", std::string("name of a sheet: \"") + (std::strchr(name, '\n') ? "a\\nb" : name) + "\"");
	check(message_of([] { check_xlsx_sheet_name("1234567890123456789012345678901"); }).empty(), "name of 31 characters");
	check_error([&] { write_xlsx(str(dir / "none" / "a.xlsx"), "S", { "a" }, 0, none); }, "none", "folder that does not exist");
	check(xlsx_cell_name(12, 1) == "B12" && xlsx_cell_name(1, 25) == "Z1" && xlsx_cell_name(1, 26) == "AA1" && xlsx_cell_name(1, 16383) == "XFD1", "names of the cells");

	// The last row and the last column.
	auto last = dir / "last.xlsx";
	write_xlsx(str(last), "S", { "a" }, XLSX_MAX_ROWS - 1, [](intptr_t i, XlsxRowWriter &row) { if (i >= XLSX_MAX_ROWS - 3) row.number(double(i)); });
	check_equal(dump(last), "1 | A:Ta\n1048575 | A:N1048573\n1048576 | A:N1048574\n", "the last row");
}

#ifdef __linux__
static void test_disk_error(const fs::path &dir)
{
	// A real write error, in the middle of the file.
	auto file = dir / "full.xlsx";
	spit(file, "before");
	signal(SIGXFSZ, SIG_IGN);
	rlimit old, limit;
	getrlimit(RLIMIT_FSIZE, &old);
	limit = old;
	limit.rlim_cur = 100000;
	setrlimit(RLIMIT_FSIZE, &limit);
	auto message = message_of([&] { write_xlsx(str(file), "S", { "a" }, 200000, [](intptr_t i, XlsxRowWriter &row) { row.number(std::sin(double(i))); }); });
	setrlimit(RLIMIT_FSIZE, &old);
	check(!message.empty() && slurp(file) == "before", "disk error: \"" + message.substr(0, 14) + "...\"");
}
#endif

static int copy_file(const char *from, const char *to)
{
	XlsxReader reader{String(from)};
	std::vector<XlsxRow> rows;
	auto start = std::chrono::steady_clock::now();
	size_t ncol = 0, count = 0;
	reader.read(reader.default_sheet(), [&](XlsxRow &row) {
		ncol = std::max(ncol, size_t(row.cells.back().column) + 1);
		count += row.cells.size();
		rows.push_back(std::move(row));
	});
	auto middle = std::chrono::steady_clock::now();
	std::vector<String> header(ncol);
	for (auto &c : rows[0].cells) header[size_t(c.column)] = c.text;
	write_xlsx(to, reader.sheets()[size_t(reader.default_sheet())].name, header, rows.back().number - 1, [&, k = size_t(1)](intptr_t i, XlsxRowWriter &row) mutable
	{
		if (k >= rows.size() || rows[k].number != i + 2) return;
		intptr_t j = 0;
		for (auto &c : rows[k++].cells)
		{
			for (; j < c.column; j++) row.skip();
			if (c.type == Type::Number) row.number(c.number);
			else if (c.type == Type::Boolean) row.boolean(c.number != 0);
			else row.text(c.text.view());
			j++;
		}
	});
	auto end = std::chrono::steady_clock::now();
	std::printf("%zu cells, read in %.2f s, written in %.2f s\n", count, std::chrono::duration<double>(middle - start).count(), std::chrono::duration<double>(end - middle).count());
	return 0;
}

int main(int argc, char **argv)
{
	try
	{
		if (argc >= 3 && std::string_view(argv[1]) == "--dump")
		{
			XlsxReader reader{String(argv[2])};
			auto sheet = argc > 3 ? reader.find_sheet(argv[3]) : reader.default_sheet();
			std::fputs(dump(reader, sheet).c_str(), stdout);
			return 0;
		}
		if (argc == 4 && std::string_view(argv[1]) == "--copy") return copy_file(argv[2], argv[3]);
		if (argc != 2)
		{
			std::fprintf(stderr, "Usage: test_xlsx <test/data>\n");
			return 2;
		}

		auto dir = fs::temp_directory_path() / ("phon-test-xlsx-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		fs::create_directories(dir);
		auto data = fs::path(argv[1]) / "xlsx";
		test_programs(data);
		test_dates(dir);
		test_special_cases(dir);
		test_errors(dir, data);
		test_writer(dir);
#ifdef __linux__
		test_disk_error(dir);
#endif
		std::error_code ec;
		fs::remove_all(dir, ec);
	}
	catch (std::exception &e)
	{
		std::printf("Unexpected error: %s\n", e.what());
		return 1;
	}

	std::printf("\n%s\n", g_failures ? (std::to_string(g_failures) + " check(s) failed").c_str() : "All the checks passed");
	return g_failures ? 1 : 0;
}
