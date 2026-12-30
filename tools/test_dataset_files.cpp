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
 * Purpose: test of the files of datasets: XLSX and CSV files read by Dataset, types of the columns, protection of     *
 * the files made by other programs, sheet recorded in a project, projects saved and opened again. The XLSX module     *
 * itself is tested by test_xlsx.cpp. Usage: test_dataset_files <test/data>.                                           *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/xlsx.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;
using Type = Dataset::ColumnType;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static void check_error(const std::function<void()> &f, const std::string &expected, const std::string &what)
{
	std::string message;
	try { f(); } catch (std::exception &e) { message = e.what(); }
	check(message.find(expected) != std::string::npos, what);
	if (message.find(expected) == std::string::npos) std::printf("    message: \"%s\"\n", message.c_str());
}

static bool message_free(const std::function<void()> &f)
{
	try { f(); } catch (std::exception &) { return false; }
	return true;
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

static Handle<Dataset> read(const fs::path &p)
{
	auto ds = Handle<Dataset>::make(nullptr, str(p));
	ds->open();
	return ds;
}

static bool contains(const String &text, const char *part)
{
	return std::string_view(text.data(), size_t(text.size())).find(part) != std::string_view::npos;
}

static bool same(const Dataset &a, const Dataset &b)
{
	if (a.row_count() != b.row_count() || a.column_count() != b.column_count()) return false;
	for (intptr_t j = 0; j < a.column_count(); j++)
	{
		if (a.get_header(j) != b.get_header(j) || a.get_unit(j) != b.get_unit(j) || a.column_type(j) != b.column_type(j)) return false;
		for (intptr_t i = 0; i < a.row_count(); i++)
			if (a.csv_cell(i, j) != b.csv_cell(i, j)) return false;
	}
	return true;
}

using Fill = std::function<void(intptr_t, utils::XlsxRowWriter &)>;

static void test_types(const fs::path &dir)
{
	std::puts("\nTypes of the columns");
	auto file = dir / "types.xlsx";
	auto one = [&](const char *header, const std::vector<std::function<void(utils::XlsxRowWriter &)>> &cells) {
		// A second column, so that the rows whose first cell is empty are part of the table.
		utils::write_xlsx(str(file), "S", { header, "end" }, intptr_t(cells.size()), [&](intptr_t i, utils::XlsxRowWriter &row) {
			cells[size_t(i)](row);
			row.number(1);
		});
		return read(file);
	};
	auto n = [](double x) { return [x](utils::XlsxRowWriter &row) { row.number(x); }; };
	auto t = [](const char *x) { return [x](utils::XlsxRowWriter &row) { row.text(x); }; };
	auto b = [](bool x) { return [x](utils::XlsxRowWriter &row) { row.boolean(x); }; };
	auto none = [](utils::XlsxRowWriter &row) { row.skip(); };

	auto ds = one("x", { n(1.5), none, t("NA"), t("--undefined--"), t("inf"), t("-inf") });
	check(ds->column_type(0) == Type::Numeric && ds->get_number(0, 0) == 1.5 && std::isnan(ds->get_number(1, 0)) && std::isnan(ds->get_number(2, 0)) &&
	      std::isnan(ds->get_number(3, 0)) && ds->get_number(4, 0) == INFINITY && ds->get_number(5, 0) == -INFINITY, "numbers, missing and infinite values");
	ds = one("x", { t("007"), t("12") });
	check(ds->column_type(0) == Type::Text && ds->get_cell(0, 0) == "007", "digits stored as text");
	ds = one("x", { n(1), t("a"), n(0.1), b(true), none });
	check(ds->column_type(0) == Type::Text && ds->get_cell(0, 0) == "1" && ds->get_cell(2, 0) == "0.1" && ds->get_cell(3, 0) == "true" &&
	      ds->get_cell(4, 0).empty(), "numbers and text: text");
	ds = one("x", { b(true), b(false) });
	check(ds->column_type(0) == Type::Boolean && ds->get_cell(0, 0) == "true" && ds->get_cell(1, 0) == "false", "Booleans");
	ds = one("x", { b(true), none });
	check(ds->column_type(0) == Type::Text && ds->get_cell(1, 0).empty(), "Booleans and missing values: text, as in a CSV file");
	ds = one("x", { t("inf"), t("fut") });
	check(ds->column_type(0) == Type::Text && ds->get_cell(0, 0) == "inf", "\"inf\" among other texts");
	ds = one("x", { t("inf"), t("inf") });
	check(ds->column_type(0) == Type::Text, "\"inf\" without numbers");
	ds = one("x", { none, none });
	check(ds->column_type(0) == Type::Numeric && std::isnan(ds->get_number(0, 0)), "a column without values is numeric, as in a CSV file");
	ds = one("F1 [Hz].num", { t("12"), t("x") });
	check(ds->column_type(0) == Type::Numeric && ds->get_header(0) == "F1" && ds->get_unit(0) == "Hz" && ds->get_number(0, 0) == 12 &&
	      std::isnan(ds->get_number(1, 0)), "type in the header");
	ds = one("ok.bool", { t("true"), n(0) });
	check(ds->column_type(0) == Type::Boolean && ds->get_cell(0, 0) == "true" && ds->get_cell(1, 0) == "false", "Boolean type in the header");
	check_error([&] { one("end", { n(1) }); }, "more than one column named \"end\"", "two columns with the same name");

	// Position of the table in the sheet: an empty column at each edge, rows that are empty in the middle.
	utils::write_xlsx(str(file), "S", { "", "a", "", "b", "" }, 4, [](intptr_t i, utils::XlsxRowWriter &row) {
		if (i == 1 || i == 3) return;
		row.skip(); row.number(double(i)); row.skip(); row.text("x");
	});
	ds = read(file);
	check(ds->column_count() == 3 && ds->get_header(1) == "Column 2" && ds->row_count() == 3 && std::isnan(ds->get_number(1, 0)) &&
	      ds->get_cell(1, 2).empty() && ds->get_number(2, 0) == 2, "empty rows and columns: kept in the middle, not at the edges");
	utils::write_xlsx(str(file), "S", { "a", "b" }, 0, [](intptr_t, utils::XlsxRowWriter &) { });
	ds = read(file);
	check(ds->column_count() == 2 && ds->row_count() == 0, "a header without rows");
	utils::write_xlsx(str(file), "S", { }, 0, [](intptr_t, utils::XlsxRowWriter &) { });
	ds = read(file);
	check(ds->column_count() == 0 && ds->row_count() == 0, "an empty sheet");
}

static void test_round_trip(const fs::path &dir, const fs::path &data)
{
	std::puts("\nRound trips");
	for (auto *name : { "binomial_schwa.csv", "gam_phonetic.csv", "beta_voicing.csv" })
	{
		auto csv = read(data / name);
		auto file = dir / "round.xlsx";
		csv->to_xlsx(str(file));
		check(csv->row_count() > 0 && same(*csv, *read(file)), std::string("CSV to XLSX and back: ") + name);
	}
	auto ds = Dataset::create_empty(3);
	ds->add_numeric_column("x", { 1.0 / 3, std::nan(""), -INFINITY });
	ds->add_text_column("y", { "a\nb", "", "1.0" });
	ds->set_unit(0, "log(ms)");
	auto file = dir / "round2.xlsx";
	ds->to_xlsx(str(file));
	check(same(*ds, *read(file)), "extreme values, line breaks, units");
	ds->set_label("a/very: long [name] of a dataset with \xF0\x9F\x98\x80 \xF0\x9F\x98\x80.csv", false);
	auto title = ds->default_sheet_name();
	check(title == "a_very_ long _name_ of a datase", "name of the sheet from the label");
	std::printf("    %s\n", title.data());
	for (auto *label : { "", "'", "history", "   " })
	{
		ds->set_label(label, false);
		check(message_free([&] { utils::check_xlsx_sheet_name(ds->default_sheet_name()); }), std::string("... for the label \"") + label + "\": " + ds->default_sheet_name().data());
	}
}

static void test_other_programs(const fs::path &dir, const fs::path &data)
{
	std::puts("\nFiles of other programs");
	auto ds = read(data / "xlsx" / "openpyxl.xlsx");
	auto &notes = ds->reading_notes();
	check(ds->row_count() == 6 && ds->column_count() == 9 && ds->get_header(1) == "F1" && ds->get_unit(1) == "Hz", "size and header");
	check(ds->is_numeric(1) && ds->get_number(0, 1) == 512.25 && std::isnan(ds->get_number(1, 1)), "numbers");
	check(ds->get_cell(0, 3) == "2026-12-30" && ds->get_cell(2, 4) == "00:00:01" && ds->get_cell(0, 8) == "007", "dates, times and digits");
	check(contains(notes, "2 formulas have") && contains(notes, "G2") && contains(notes, "The cell H4 contains an error") && contains(notes, "A6:C6") &&
	      contains(notes, "One row is hidden") && !contains(notes, "sheets"), "notes for the user");
	std::printf("%s\n", notes.data());
	check(ds->sheet() == "Données é & <1>", "the sheet is recorded when there are several");

	// Never rewritten.
	auto file = dir / "other.xlsx";
	fs::copy_file(data / "xlsx" / "openpyxl.xlsx", file);
	auto before = slurp(file);
	ds = read(file);
	check(!ds->can_save_in_place(), "it cannot be saved in place");
	ds->set_cell(0, 1, "1");
	ds->set_content_modified(true);
	check_error([&] { ds->save(); }, "made by another program", "saving gives an error");
	check(slurp(file) == before && ds->data_modified(), "... and the file and the modifications are intact");
	ds->set_path(str(dir / "mine.xlsx"), true);
	ds->save();
	check(ds->can_save_in_place() && ds->sheet().empty() && ds->reading_notes().empty(), "saved to a new file, then in place");
	auto mine = read(dir / "mine.xlsx");
	check(mine->loaded_sheet() == "Données é & <1>" && mine->get_number(0, 1) == 1 && mine->can_save_in_place(), "read again");
	ds->set_cell(0, 1, "2");
	ds->set_content_modified(true);
	ds->save();
	check(read(dir / "mine.xlsx")->get_number(0, 1) == 2, "saved in place");

	// Our file, saved by another program while the dataset is open.
	fs::copy_file(file, dir / "mine.xlsx", fs::copy_options::overwrite_existing);
	ds->set_content_modified(true);
	check_error([&] { ds->save(); }, "made by another program", "modified by another program since it was read");

	ds = read(data / "xlsx" / "openpyxl.xlsx");
	ds->set_sheet("notes");
	ds->open();
	check(ds->column_count() == 1 && ds->get_header(0) == "hidden sheet" && ds->sheet() == "Notes", "another sheet");
	ds->set_sheet("nothing");
	check_error([&] { ds->open(); }, "no sheet named \"nothing\"", "a sheet that does not exist");
	std::ofstream(dir / "bad.xlsx") << "a,b\n1,2\n";
	check_error([&] { read(dir / "bad.xlsx"); }, "not an XLSX file", "a file that is not a workbook");
}

static void test_project(const fs::path &dir, const fs::path &data)
{
	std::puts("\nProject");
	auto *project = Project::get();
	auto folder = dir / "files";
	fs::create_directories(folder);
	fs::copy_file(data / "xlsx" / "libreoffice.xlsx", folder / "other.xlsx");
	std::ofstream(folder / "~$other.xlsx") << "lock";
	std::ofstream(folder / "other.csv") << "a;b\n1;2\n";
	project->import_directory(str(folder));
	check(project->get_datasets().size() == 2, "the XLSX file of a folder is added, but not the temporary file of Excel");

	auto other = str(folder / "other.xlsx");
	auto ds = handle_cast<Dataset>(project->get(other));
	check(ds && ds->parent() == project->data().get(), "it is one of the data tables");
	ds->set_sheet("Notes");
	ds->open();
	auto project_file = str(dir / "p.phon-project");
	project->save(project_file);
	check(slurp(dir / "p.phon-project").find("<Sheet>Notes</Sheet>") != std::string::npos, "the sheet is in the project file");
	Project::close();
	project = Project::get();
	project->open(project_file);
	ds = handle_cast<Dataset>(project->get(other));
	ds->open();
	check(ds->get_header(0) == "hidden sheet", "opened again with the same sheet");

	// A dataset that cannot be saved stops the project before anything is written.
	ds->set_header(0, "renamed");
	ds->set_content_modified(true);
	auto csv = handle_cast<Dataset>(project->get(str(folder / "other.csv")));
	csv->open();
	csv->set_cell(0, 0, "5");
	csv->set_content_modified(true);
	auto text = slurp(folder / "other.csv");
	check_error([&] { project->save(); }, "made by another program", "the project is not saved without the modifications of the dataset");
	check(ds->data_modified() && csv->data_modified() && slurp(folder / "other.csv") == text, "... and nothing is lost");

	// Saved to another file: an analysis finds it.
	auto analysis = Handle<Analysis>::make(nullptr, handle_cast<DataTable>(ds));
	analysis->set_path(str(dir / "a.phon-analysis"), true);
	analysis->save();
	auto new_path = str(folder / "new.xlsx");
	ds->set_path(new_path, true);
	ds->save();
	project->document_moved(other, handle_cast<Document>(ds));
	check(project->files().contains(new_path) && !project->files().contains(other), "the dataset has a new path in the project");
	check(project->get(other).get() == ds.get(), "the files that refer to the old one find it");
	project->save();
	check(!ds->data_modified() && !csv->data_modified(), "the project is saved");
	analysis->set_content_modified(true);
	analysis->save();
	check(slurp(dir / "a.phon-analysis").find("new.xlsx") != std::string::npos, "an analysis saved afterwards has the new path");
	Project::close();
	project = Project::get();
	project->open(project_file);
	ds = handle_cast<Dataset>(project->get(new_path));
	check(ds && project->get_datasets().size() == 2, "opened again with the new file");
	ds->open();
	check(ds->get_header(0) == "renamed" && ds->sheet().empty(), "... and its content");
	Project::close();
}

int main(int argc, char **argv)
{
	if (argc != 2)
	{
		std::fprintf(stderr, "Usage: test_dataset_files <test/data>\n");
		return 2;
	}
	auto dir = fs::temp_directory_path() / ("phon-test-dataset-files-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	fs::create_directories(dir);

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

	try
	{
		auto data = fs::absolute(argv[1]);
		test_types(dir);
		test_round_trip(dir, data);
		test_other_programs(dir, data);
		test_project(dir, data);
	}
	catch (std::exception &e)
	{
		std::printf("Unexpected error: %s\n", e.what());
		g_failures++;
	}
	std::error_code ec;
	fs::remove_all(dir, ec);
	std::printf("\n%s\n", g_failures ? (std::to_string(g_failures) + " check(s) failed").c_str() : "All the checks passed");
	return g_failures ? 1 : 0;
}
