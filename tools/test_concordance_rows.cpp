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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of what the concordance view does with the rows of a concordance in long layout and scripts  *
 * cannot do: undoing the removal of a match, removing a column and putting it back, merging two concordances, editing *
 * cells in wide layout. The rest is in test/sound/test_long_concordances.phon. The measurements are made up: each is  *
 * 100 * match + point.                                                                                                *
 *                                                                                                                     *
 * Usage: test_concordance_rows                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) {
		++g_failures;
	}
}

static std::string error_of(const std::function<void()> &f)
{
	try {
		f();
	}
	catch (std::exception &e) {
		return e.what();
	}
	return std::string();
}

static bool contains(const std::string &s, const char *needle)
{
	return s.find(needle) != std::string::npos;
}

// All the cells of a concordance, with the headers, as displayed.
static std::vector<std::string> cells(const Concordance &conc)
{
	std::vector<std::string> result;
	for (intptr_t j = 0; j < conc.column_count(); j++)
	{
		auto h = conc.get_header(j);
		result.emplace_back(h.data(), size_t(h.size()));
		for (intptr_t i = 0; i < conc.row_count(); i++)
		{
			auto cell = conc.get_cell(i, j);
			result.emplace_back(cell.data(), size_t(cell.size()));
		}
	}
	return result;
}

static double number(const Concordance &conc, intptr_t row, const char *name)
{
	return conc.get_number(row, conc.find_column(String(name)));
}

static void write_textgrid(const String &path, int count)
{
	std::ofstream f(path.data());
	double end = count * 0.1;
	f << "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = " << end
	  << "\ntiers? <exists>\nsize = 1\nitem []:\n    item [1]:\n        class = \"IntervalTier\"\n"
	  << "        name = \"words\"\n        xmin = 0\n        xmax = " << end << "\n        intervals: size = " << count << "\n";
	for (int i = 0; i < count; i++) {
		f << "        intervals [" << i + 1 << "]:\n            xmin = " << i * 0.1 << "\n            xmax = "
		  << (i + 1) * 0.1 << "\n            text = \"w" << i + 1 << "\"\n";
	}
}

static const int MATCHES = 6;

static Handle<Concordance> find_words(const Array<Handle<Annotation>> &annotations)
{
	Constraint c;
	c.op = Constraint::Operator::Matches;
	c.relation = Constraint::Relation::None;
	c.layer_index = 0;
	c.target = "^w";
	auto query = Handle<Query>::make(nullptr, String());
	query->add_constraint(c, false);
	query->set_selection(annotations);
	return query->execute();
}

// A pitch concordance of MATCHES matches with made-up values, in long layout: at `points`, or at a step, with 2 to 4
// points per match. Two columns are added: "Row" (the number of the row) and "Match" (the number of the match, as text).
static Handle<Concordance> make_concordance(const Array<Handle<Annotation>> &annotations, bool step,
                                            const Array<double> &points = { 10, 50, 90 })
{
	auto conc = find_words(annotations);

	for (intptr_t i = 0; i < conc->match_count(); i++)
	{
		auto &meas = conc->get_match(i).measurements;
		int n = step ? 2 + int(i % 3) : int(points.size());
		for (int p = 0; p < n; p++) meas.push_back(100.0 * double(i + 1) + p + 1);
		if (step) meas.push_back(double(i) * 0.1 + 0.01);
	}
	conc->set_pitch_meta(false, 100, false);
	if (step) conc->set_measurement_step(0.02);
	else conc->set_measurement_info(points, false);
	conc->set_layout(Concordance::Layout::Long);
	conc->rebuild_extra_headers();

	std::vector<double> rows;
	std::vector<String> matches;
	for (intptr_t i = 0; i < conc->row_count(); i++)
	{
		rows.push_back(double(i + 1));
		matches.push_back(String::convert(conc->match_for_row(i) + 1));
	}
	conc->add_numeric_column("Row", rows);
	conc->add_text_column("Match", matches);
	return conc;
}

// In long layout, the value made up for each row agrees with its added columns.
static bool consistent(const Concordance &conc)
{
	for (intptr_t i = 0; i < conc.row_count(); i++)
	{
		double f0 = number(conc, i, "F0");
		if (number(conc, i, "Match") != std::floor(f0 / 100)) return false;
		if (number(conc, i, "Step") != f0 - 100 * std::floor(f0 / 100)) return false;
		if (i > 0 && number(conc, i, "Row") <= number(conc, i - 1, "Row")) return false;
	}
	return true;
}

// Remove each match, then several from the last to the first as the view does, and undo.
static void check_removal(Concordance &conc, const std::string &name)
{
	auto before = cells(conc);
	const auto nrow = conc.row_count();
	bool all = true, rows = true, aligned = true;
	for (intptr_t mi = 0; mi < conc.match_count(); mi++)
	{
		auto count = conc.is_long_layout() ? conc.point_count(mi) : 1;
		auto removed = conc.remove_match(mi);
		rows = rows && conc.row_count() == nrow - count;
		aligned = aligned && (!conc.is_long_layout() || consistent(conc));
		conc.restore_match(mi, std::move(removed));
		all = all && cells(conc) == before;
	}
	check(rows, name + ": removing a match removes its rows");
	check(aligned, name + ": the added columns stay aligned with the rows");
	check(all, name + ": undoing it gives the same table");

	auto last = conc.match_count() - 1;
	auto r3 = conc.remove_match(last);
	auto r2 = conc.remove_match(1);
	auto r1 = conc.remove_match(0);
	conc.restore_match(0, std::move(r1));
	conc.restore_match(1, std::move(r2));
	conc.restore_match(last, std::move(r3));
	check(cells(conc) == before, name + ": undoing the removal of several matches gives the same table");

	auto col = conc.extract_aux_column(0);
	conc.restore_aux_column(0, std::move(col));
	check(cells(conc) == before, name + ": a column taken out and put back is the same");
}

int main(int argc, char **argv)
{
	(void) argc;

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));
	Settings::reset_query();

	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_concordance_rows");
	if (!filesystem::exists(dir)) {
		filesystem::create_directory(dir);
	}
	String path = filesystem::join(dir, "words.TextGrid");
	write_textgrid(path, MATCHES);
	Array<Handle<Annotation>> annotations;
	annotations.append(Handle<Annotation>::make(nullptr, path));

	// Rows kept in the subsets: some points of some matches.
	const std::vector<int> some = { 0, 2, 4, 5, 6, 9, 11, 12, 15 };

	// ── Removal and undo ─────────────────────────────────────────────────────────────

	{
		auto conc = make_concordance(annotations, false);
		check(conc->match_count() == MATCHES && conc->row_count() == 3 * MATCHES && consistent(*conc),
		      "points: 6 matches of 3 rows");
		check_removal(*conc, "points");
		conc->set_layout(Concordance::Layout::Wide);
		check(conc->find_column("Row(50%)") >= 0 && conc->find_column("Match") >= 0, "points, wide: names of the added columns");
		check_removal(*conc, "points, wide");

		conc->set_layout(Concordance::Layout::Long);
		auto part = conc->subset(some, "part");
		check(part->row_count() == intptr_t(some.size()) && consistent(*part), "subset of the points: the rows listed");
		check_removal(*part, "subset of the points");
		part->set_layout(Concordance::Layout::Wide);
		check_removal(*part, "subset of the points, wide");
	}
	{
		auto conc = make_concordance(annotations, true);
		check(conc->row_count() == 18 && consistent(*conc), "step: 18 rows");
		check_removal(*conc, "step");
		auto part = conc->subset(some, "part");
		check(part->row_count() == intptr_t(some.size()) && consistent(*part), "subset of a step: the rows listed");
		bool times = true;
		for (intptr_t i = 0; i < part->row_count(); i++)
		{
			times = times && std::abs(number(*part, i, "Time (normalized)") - number(*conc, some[size_t(i)], "Time (normalized)")) < 1e-12;
		}
		check(times, "subset of a step: the times of the points");
		check_removal(*part, "subset of a step");
	}

	// ── Editing in wide layout ───────────────────────────────────────────────────────

	{
		auto conc = make_concordance(annotations, false);
		auto part = conc->subset({ 0, 2, 3, 4, 5 }, "part"); // without the 2nd point of the 1st match
		part->set_layout(Concordance::Layout::Wide);
		auto e1 = error_of([&] { part->set_cell(0, part->find_column("F0(50%)"), "1"); });
		auto e2 = error_of([&] { part->set_cell(0, part->find_column("Row(50%)"), "1"); });
		check(contains(e1, "not in the concordance") && contains(e2, "not in the concordance"),
		      "wide: the cells of a point that was left out cannot be edited");
		part->set_cell(0, part->find_column("Row(90%)"), "33");
		part->set_cell(1, part->find_column("Match"), "two");
		part->set_layout(Concordance::Layout::Long);
		bool rows = number(*part, 0, "Row") == 1 && number(*part, 1, "Row") == 33 && number(*part, 2, "Row") == 4;
		check(rows, "wide: editing a point's cell changes its row");
		auto j = part->find_column("Match");
		check(part->get_cell(1, j) == "1" && part->get_cell(2, j) == "two" && part->get_cell(4, j) == "two",
		      "wide: editing a column that has one value per match changes all its rows");
	}

	// ── The other columns of a subset ────────────────────────────────────────────────

	{
		// Voice quality with the pitch range of each match: [mean F0] [min pitch] [max pitch].
		auto conc = find_words(annotations);
		for (intptr_t i = 0; i < conc->match_count(); i++) conc->get_match(i).measurements = { 100.0 + double(i), 75, 300.0 + double(i) };
		conc->set_voice_quality_meta(false, false, false, true, false, false, false, false, false, false, false, false, false,
		                             false, false);
		conc->set_per_match_pitch_range_available(true);
		conc->set_has_per_match_pitch_range(true);
		auto part = conc->subset({ 2 }, "part");
		check(part->find_column("Max pitch") >= 0 && number(*part, 0, "Max pitch") == 302 && number(*part, 0, "F0(Hz)") == 102,
		      "subset of a voice quality concordance: the pitch range of each match is kept");
	}

	// ── Merge ────────────────────────────────────────────────────────────────────────

	{
		auto a = make_concordance(annotations, false);
		auto b = make_concordance(annotations, false);
		Array<std::pair<String, intptr_t>> columns;
		columns.append({ String("F0 (B)"), b->find_column("F0") });
		columns.append({ String("Match (B)"), b->find_column("Match") });
		auto merged = a->merge(*b, "merged", columns);
		bool same = merged->row_count() == a->row_count();
		for (intptr_t i = 0; i < merged->row_count() && same; i++) {
			same = number(*merged, i, "F0 (B)") == number(*a, i, "F0") && number(*merged, i, "Match (B)") == number(*a, i, "Match");
		}
		check(same, "merge: each row receives the values of the same row");

		auto c = make_concordance(annotations, false, { 20, 50, 80 });
		check(!a->rows_equal(*c) && a->rows_equal(*b), "merge: rows at other points are not the same rows");
		check(contains(error_of([&] { a->merge(*c, "merged", columns); }), "measurement points"), "merge: other points are refused");
		auto p1 = a->subset({ 0, 4 }, "p1"), p2 = b->subset({ 1, 4 }, "p2");
		check(contains(error_of([&] { p1->merge(*p2, "merged", columns); }), "measurement points"),
		      "merge: subsets with other points are refused");
	}

	// ── Set operations on matches measured at other points ───────────────────────────

	{
		auto a = make_concordance(annotations, false);
		auto c = make_concordance(annotations, false, { 20, 50, 80 });
		auto two = c->subset({ 3, 4, 5, 6 }, "two"); // the 2nd match, and one point of the 3rd
		auto common = a->intersect(*two, "common");
		check(common->row_count() == 6 && consistent(*common), "intersection: at other points, whole matches are compared");
		check(a->complement(*two, "rest")->row_count() == 12, "difference: at other points, whole matches are compared");
		auto unsorted = a->subset({ 9, 10, 11, 0, 1, 2 }, "unsorted");
		check(a->intersect(*unsorted, "sorted")->row_count() == 6, "intersection with a subset that is not sorted");
	}

	if (g_failures > 0) {
		std::printf("\n%d check(s) FAILED\n", g_failures);
		return 1;
	}
	std::printf("\nall checks passed\n");
	return 0;
}
