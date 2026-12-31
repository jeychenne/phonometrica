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
 * Created: 10/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Test of the data behind the predictions of the Effects tab (observations, means by speaker, proportions,   *
 * partial residuals) against lm(), lme4, glm() and prop.test() in R: see test/data/effects_points/reference.R.        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <QApplication>
#include <QDir>
#include <QMouseEvent>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/plot_script.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static double g_worst = 0;

static bool same(const std::vector<double> &values, const std::vector<double> &expected, double tolerance)
{
	bool ok = values.size() == expected.size() && !values.empty();
	if (!ok) std::printf("  %zu values instead of %zu\n", values.size(), expected.size());
	g_worst = 0;
	for (size_t i = 0; ok && i < values.size(); i++) g_worst = std::max(g_worst, std::abs(values[i] - expected[i]));
	if (ok && !(g_worst <= tolerance)) { std::printf("  largest difference: %g\n", g_worst); ok = false; }
	return ok;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <test/data directory>\n", argv[0]);
		return 2;
	}
	const QString folder = QDir(QString::fromLocal8Bit(argv[1])).absolutePath() + QStringLiteral("/effects_points/");
	std::map<std::string, std::vector<double>> reference;
	{
		std::ifstream file((folder + QStringLiteral("reference.txt")).toStdString());
		std::string line, name;
		while (std::getline(file, line))
		{
			std::istringstream words(line);
			words >> name;
			double v;
			while (words >> v) reference[name].push_back(v);
		}
	}

	Runtime rt;
	{
		Table phon_namespace;   // no preferences: those of the user are not read
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));

	Handle<DataTable> data;
	{
		String path = Project::get()->import_file(String((folder + QStringLiteral("data.tsv")).toUtf8().constData()));
		for (auto &ds : Project::get()->get_datasets())
			if (ds->path() == path) { ds->open(); data = Handle<DataTable>(ds.get()); }
	}
	if (!data) { std::fprintf(stderr, "cannot open the data\n"); return 2; }

	auto analysis = Handle<Analysis>::make(nullptr, data);
	analysis->fit("y ~ x + g");
	analysis->fit("y ~ x + g + (1|u)");
	analysis->fit("k ~ x + offset(ln)", "poisson");
	analysis->fit("b ~ x + g", "binomial");
	analysis->fit("y ~ g", "student");
	stats::PriorSpec priors;
	analysis->fit("y ~ g", "gaussian", nullptr, &priors);
	analysis->fit("y ~ g + s(x) + s(u, bs=re)");
	enum { Linear, Mixed, Poisson, Binomial, Student, Bayesian, Gam };
	AnalysisView view(analysis);
	view.resize(1000, 700);
	auto *plot = view.modelPlotWidget(ModelPlotSpec::Kind::Effects);

	auto draw = [&](int model, const char *term, const char *points, const char *by = "", const char *pool = "",
	                const char *per = "", QStringList levels = {}) {
		ModelPlotSpec spec;
		spec.term = term;
		spec.term2_given = true;
		spec.points = points;
		spec.by = by;
		spec.pool = pool;
		spec.re_form = per;
		spec.levels = levels;
		const QString error = view.setModelPlotSpec(model, spec);
		if (!error.isEmpty()) std::printf("  %s\n", qPrintable(error));
		return error.isEmpty();
	};
	// The points of all the curves, in the order of the rows.
	auto by_row = [&](bool x = false) {
		std::map<intptr_t, double> rows;
		for (auto &c : plot->effectsCurves())
			for (size_t i = 0; i < c.points.source_rows.size(); i++)
				rows[c.points.source_rows[i]] = x ? c.points.x[i] : c.points.y[i];
		std::vector<double> values;
		for (auto &[row, v] : rows) values.push_back(v);
		return values;
	};

	// ── Partial residuals ──
	check(draw(Linear, "x", "partial") && same(by_row(), reference["lm_x"], 1e-7), "linear model: partial residuals along x");
	check(draw(Linear, "g", "partial") && same(by_row(), reference["lm_g"], 1e-7), "linear model: partial residuals by category");
	check(draw(Mixed, "x", "partial") && same(by_row(), reference["mm_x"], 1e-3), "mixed model: partial residuals at the population level");
	check(draw(Mixed, "x", "partial", "", "", "u", { "s4", "s2" }) && same(by_row(), reference["mm_per"], 1e-3),
	      "mixed model: partial residuals of two speakers");
	check(plot->effectsCurves().size() == 2, "mixed model: one curve per speaker");

	// ── Observations ──
	check(draw(Linear, "x", "observations") && same(by_row(), reference["obs"], 1e-9), "observations: those of the fit");
	{
		auto x = by_row(true);
		check(x.size() == 34 && x[0] == 3.9 && x[1] == 2.0, "observations: at their value of x");
		const auto points = plot->effectsCurves()[0].points.source_rows;
		check(std::find(points.begin(), points.end(), 4) == points.end() && std::find(points.begin(), points.end(), 8) == points.end(),
		      "observations: not the rows with a missing value");
	}
	check(draw(Linear, "x", "observations", "g") && plot->effectsCurves().size() == 3 && same(by_row(), reference["obs"], 1e-9),
	      "observations: on the curves of a factor");
	{
		bool right = true;
		for (auto &c : plot->effectsCurves())
			for (intptr_t r : c.points.source_rows)
				right = right && QString::fromUtf8(data->get_cell(r, data->find_column("g")).data()) == c.label;
		check(right, "observations: each on the curve of its level");
	}
	check(draw(Linear, "g", "observations", "g"), "observations: categories");
	check(draw(Mixed, "g", "observations"), "observations: categories, one curve");
	{
		bool near = true;
		for (auto &c : plot->effectsCurves())
			for (size_t i = 0; i < c.points.x.size(); i++)
			{
				const char *names[] = { "a", "b", "c" };
				const String level = data->get_cell(c.points.source_rows[i], data->find_column("g"));
				near = near && level == names[std::lround(c.points.x[i])] && std::abs(c.points.x[i] - std::round(c.points.x[i])) <= 0.2;
			}
		check(near, "observations: spread around their category");
	}
	check(draw(Poisson, "x", "observations") && same(by_row(), reference["pois"], 1e-9), "counts: converted to the mean offset");

	// ── Statistics ──
	check(draw(Binomial, "g", "observations"), "binary response: proportions");
	for (size_t g = 0; g < 3; g++)
	{
		auto &pts = plot->effectsCurves()[0].points;
		const std::string level = std::string("bin_") + "abc"[g];
		// Row 5, without a value for x, is not in the numbers of /a/.
		check(pts.x.size() == 3 && same({ pts.y[g], pts.lower[g], pts.upper[g] }, reference[level], 1e-9), "binary response: " + level);
	}
	check(draw(Binomial, "x", "observations") && plot->effectsCurves()[0].points.x.size() == 10, "binary response: ten bins of x");
	check(draw(Mixed, "g", "means", "", "u"), "means by speaker");
	{
		auto &pts = plot->effectsCurves()[0].points;
		std::vector<double> values[3];
		for (size_t i = 0; i < pts.x.size(); i++) values[size_t(std::lround(pts.x[i]))].push_back(pts.y[i]);
		for (size_t g = 0; g < 3; g++)
			check(same(values[g], reference[std::string("means_") + "abc"[g]], 1e-9), std::string("means by speaker: ") + "abc"[g]);
		check(pts.labels.size() == pts.x.size() && pts.labels[0].startsWith("u: s"), "means by speaker: named");
	}

	// ── Other models: if the focal is the only predictor, the partial residuals are the observations ──
	auto y = [&](const char *kind, int model) { return draw(model, "g", kind) ? by_row() : std::vector<double>(); };
	check(same(y("partial", Student), y("observations", Student), 1e-9), "Student t: partial residuals of the only predictor");
	// The residuals of a Bayesian model are those at the mode of the posterior, and the predictions its mean: the difference
	// is small beside the standard errors (about 10).
	check(same(y("partial", Bayesian), y("observations", Bayesian), 1), "Bayesian: partial residuals of the only predictor");
	check(draw(Gam, "x", "partial", "g") && by_row().size() == 34, "GAM: partial residuals");
	check(draw(Gam, "x", "means", "", "u"), "GAM: means by the levels of a random smooth");

	// ── Refusals, and choices that do not stay ──
	check(!draw(Binomial, "x", "partial"), "partial residuals of a binary response: refused");
	check(!draw(Linear, "x", "means", "", "u"), "means without a grouping factor: refused");
	check(!draw(Mixed, "x", "means", "", "g"), "means by another variable: refused");
	check(draw(Linear, "x", "") && plot->effectsCurves()[0].points.x.empty(), "no data by default");

	// ── A click on an observation opens its row ──
	{
		draw(Linear, "x", "observations");
		plot->resize(700, 450);
		plot->grab();
		std::set<intptr_t> clicked;
		QObject::connect(&view, &AnalysisView::requestOpenSourceRow, [&](auto, intptr_t row) { clicked.insert(row); });
		for (int px = 0; px < 700; px += 3)
			for (int py = 0; py < 450; py += 3)
			{
				QMouseEvent press(QEvent::MouseButtonPress, QPointF(px, py), plot->mapToGlobal(QPointF(px, py)), Qt::LeftButton,
				                  Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(plot, &press);
				QMouseEvent release(QEvent::MouseButtonRelease, QPointF(px, py), plot->mapToGlobal(QPointF(px, py)), Qt::LeftButton,
				                    Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(plot, &release);
			}
		check(clicked.size() == 34 && !clicked.count(4) && !clicked.count(8), "a click on an observation opens its row");
	}

	std::printf("\n%s\n", g_failures ? "SOME CHECKS FAILED" : "All checks passed");
	return g_failures ? 1 : 0;
}
