/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 26/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the predictions drawn in the Effects tab against predict_at() (findings 05 and 09 of the external  *
 * audit, audit-ledger.md). Runs offscreen on data made here.                                                          *
 *                                                                                                                     *
 *  - The range of a curve and the means of the other predictors are those of the rows of the fit: a row left out      *
 *    because its response is missing does not count.                                                                  *
 *  - One curve per level of a nested group g1:g2, also when a value contains a colon, of the group of a random slope  *
 *    that is not in the fixed part, and a message for a predictor that is one of the factors of the nested group.     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <string>
#include <vector>
#include <QApplication>
#include <phon/runtime.hpp>
#include <phon/analysis/fitting.hpp>
#include <phon/analysis/predict.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-110s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static bool close(double a, double b) { return std::abs(a - b) <= 1e-7 * std::max(1.0, std::abs(b)); }

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	{
		// Preferences come from an empty phon.settings, not from the user's profile (see test_annotation_view.cpp).
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));

	// 8 groups of 10 rows, then a row without a response, whose predictors are far from the others.
	const std::vector<std::pair<const char *, const char *>> groups = {
		{"a:b", "c"}, {"a", "b:c"}, {"u", "f"}, {"u", "g"}, {"v", "f"}, {"v", "g"}, {"w", "f"}, {"w", "g"}
	};
	std::vector<double> x, z, y;
	std::vector<String> school, room;
	double sum_z = 0;
	for (size_t g = 0; g < groups.size(); g++)
		for (int i = 0; i < 10; i++)
		{
			const double k = double(g * 10 + i);
			x.push_back(std::sin(1.7 * k) + 0.1 * double(i));
			z.push_back(std::cos(2.3 * k));
			sum_z += z.back();
			y.push_back(5 + 0.8 * x.back() - 0.6 * z.back() + 2 * std::sin(3.1 * double(g)) + x.back() * std::cos(double(g))
			            + 0.3 * std::sin(12.9 * k));
			school.push_back(groups[g].first);
			room.push_back(groups[g].second);
		}
	const double lo = *std::min_element(x.begin(), x.end()), hi = *std::max_element(x.begin(), x.end());
	const double mean_x = [&] { double s = 0; for (double v : x) s += v; return s / double(x.size()); }();
	const double mean_z = sum_z / double(z.size());
	x.push_back(1000); z.push_back(500); y.push_back(std::nan("")); school.push_back("u"); room.push_back("f");
	const intptr_t n = (intptr_t) x.size();
	auto data = Dataset::create_empty(n);
	data->add_numeric_column("x", x);
	data->add_numeric_column("z", z);
	data->add_numeric_column("y", y);
	data->add_text_column("school", school);
	data->add_text_column("room", room);
	data->mark_loaded();

	auto analysis = Handle<Analysis>::make(nullptr, Handle<DataTable>(data.get()));
	analysis->fit("y ~ x + z");                              // 0
	analysis->fit("y ~ x + z + (1 | school/room)");          // 1
	analysis->fit("y ~ z + (1 + x | school)");               // 2
	analysis->fit("y ~ room + z + (1 | school:room)");       // 3
	AnalysisView view(analysis);

	// The prediction at one point, computed from the model.
	auto predicted = [&](int model, double vx, double vz, const char *s, const char *r, const char *re_form) {
		auto at = Dataset::create_empty(1);
		at->add_numeric_column("x", {vx});
		at->add_numeric_column("z", {vz});
		at->add_text_column("school", {String(s)});
		at->add_text_column("room", {String(r)});
		at->mark_loaded();
		stats::PredictOptions opts;
		opts.re_form = re_form;
		auto p = stats::predict_at(analysis->model(model), *at, opts);
		return p.ok ? p.fit[0] : std::nan("");
	};
	// The rows of the plot: for a curve per level, the level first.
	auto rows_of = [&](int model, const ModelPlotSpec &spec, const std::string &what) {
		QString error = view.setModelPlotSpec(model, spec);
		check(error.isEmpty(), what + ": the tab draws it" + (error.isEmpty() ? "" : " (" + error.toStdString() + ")"));
		return error.isEmpty() ? view.modelPlotSummary(spec.kind).rows : decltype(view.modelPlotSummary(spec.kind).rows)();
	};

	// ── 09 ───────────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		check(analysis->model(0).nobs == n - 1, "the row without a response is left out of the fit");
		ModelPlotSpec e;
		e.term = "x";
		auto rows = rows_of(0, e, "x");
		check(rows.size() == 100 && close(rows.front()[0].toDouble(), lo) && close(rows.back()[0].toDouble(), hi),
		      "x: the curve covers the rows of the fit" + (rows.empty() ? "" : " (to " + rows.back()[0].toStdString() + ")"));
		check(!rows.empty() && close(rows.front()[1].toDouble(), predicted(0, lo, mean_z, "u", "f", "none")),
		      "x: z is held at its mean over the rows of the fit");
	}

	// ── 05 ───────────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		ModelPlotSpec e;
		e.term = "x";
		e.re_form = "room:school";
		auto rows = rows_of(1, e, "x per room:school");
		check(rows.size() == groups.size() * 100, "x per room:school: a curve for each of the 8 groups");
		const auto &names = analysis->model(1).random_effects[1].level_names;
		std::map<std::string, double> first;
		for (auto &row : rows) first.emplace(row[0].toStdString(), row[2].toDouble());
		check(first.size() == groups.size() && names.size() == (intptr_t) groups.size(), "x per room:school: 8 different names");
		for (auto &g : groups)
		{
			const auto name = stats::nested_level_name({String(g.second), String(g.first)});
			auto it = first.find(std::string(name.data(), (size_t) name.size()));
			check(it != first.end() && close(it->second, predicted(1, lo, mean_z, g.first, g.second, "room:school")),
			      std::string("x per room:school: the curve of ") + name.data());
		}
	}
	{
		ModelPlotSpec e;
		e.term = "z";
		e.re_form = "school";
		auto rows = rows_of(2, e, "z per school, random slopes of x");
		check(!rows.empty() && close(rows.front()[2].toDouble(),
		                            predicted(2, mean_x, rows.front()[1].toDouble(), rows.front()[0].toUtf8().constData(), "f", "school")),
		      "z per school: x is held at its mean");
	}
	{
		ModelPlotSpec e;
		e.term = "room";
		e.re_form = "school:room";
		QString error = view.setModelPlotSpec(3, e);
		check(error.contains(QStringLiteral("differ by their value of room")), "room per school:room: a message says why there is no curve ("
		      + error.toStdString() + ")");
		e.term = "z";
		auto rows = rows_of(3, e, "z per school:room, room in the fixed part");
		bool same = !rows.empty();
		for (auto &row : rows)
		{
			auto v = stats::split_nested_level(String(row[0].toUtf8().constData()), 2);
			same = same && v.size() == 2 && close(row[2].toDouble(), predicted(3, 0, row[1].toDouble(), v[0].data(), v[1].data(), "school:room"));
		}
		check(same, "z per school:room: each curve is that of the room of its group");
	}

	// ── The names of nested levels ───────────────────────────────────────────────────────────────────────────────────
	{
		const std::vector<std::vector<String>> tuples = {
			{"a", "b"}, {"a:b", "c"}, {"a", "b:c"}, {"\"a", "b\":c"}, {"\"a:b\"", "c"}, {"5\"", "x"}, {"", "a"}, {":", ":"}, {"\"", "\"\""}, {"é:", "ü"}
		};
		std::map<std::string, int> seen;
		bool back = true;
		for (auto &t : tuples)
		{
			auto name = stats::nested_level_name(t);
			seen[std::string(name.data(), (size_t) name.size())]++;
			back = back && stats::split_nested_level(name, 2) == t;
		}
		check(seen.size() == tuples.size() && back, "names of nested levels: distinct, and read back");
		check(stats::nested_level_name({"a", "b"}) == "a:b" && stats::nested_level_name({"5\"", "x"}) == "5\":x", "no quotes without a colon");
		check(stats::split_nested_level("a:b:c", 2).empty() && stats::split_nested_level("a:b", 1) == std::vector<String>{"a:b"},
		      "a former name that can be read in two ways is not split");
	}

	std::printf("\n%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
