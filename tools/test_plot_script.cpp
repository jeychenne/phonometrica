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
 * Purpose: test of plot() in scripts against the analysis view (phon/gui/plot_script.cpp). Runs offscreen on CSV      *
 * files of test/data, given as the first argument.                                                                    *
 *                                                                                                                     *
 * A plot set in the Explore, Effects or Diagnostics tab is copied as a script (Copy as script), and the script is     *
 * run: the plot it draws must be the tab's, i.e. have the same summary table, and copy as the same script. Each       *
 * plot is also set in a tab from a spec (what view() does in scripts), and read back from the tab unchanged.          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QDir>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/plot_script.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static std::string str(const QString &s)
{
	return s.toStdString();
}

static bool same(const ExploreSummary &a, const ExploreSummary &b)
{
	return a.headers == b.headers && a.rows == b.rows && a.key_count == b.key_count;
}

// The plot drawn by the last view() of a script.
static ScriptPlot g_viewed;
static bool g_was_viewed = false;

// Run a script copied from a tab; false (with the error printed) if it fails.
static bool run(Runtime &rt, const QString &script)
{
	g_was_viewed = false;
	try
	{
		rt.do_string(String(script.toUtf8().constData()));
	}
	catch (std::exception &e)
	{
		std::printf("  script failed: %s\n%s\n", e.what(), script.toUtf8().constData());
		return false;
	}
	return g_was_viewed;
}

// Set an Explore plot in the tab, copy it as a script and run the script.
static void roundTrip(Runtime &rt, AnalysisView &view, const ExploreSpec &spec, const std::string &what)
{
	view.setExploreSpec(spec);
	ExploreSpec shown = view.exploreSpec();
	check(exploreSpecToScript(shown, "data") == exploreSpecToScript(spec, "data"),
	      what + ": the tab shows the spec it was given");

	QString script = view.plotScript(AnalysisView::Page::Exploration);
	bool ran = run(rt, script);
	check(ran, what + ": the copied script runs");
	if (!ran) return;
	check(exploreSpecToScript(g_viewed.spec, "data") == exploreSpecToScript(shown, "data"),
	      what + ": the script draws the tab's plot");
	ExplorePlotter tab(shown, view.analysis()->data());
	check(same(tab.summary(), g_viewed.summary), what + ": same summary as the tab");
	check(!g_viewed.summary.isEmpty(), what + ": the summary is not empty");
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
	// Absolute, as the paths of the files of a project are.
	const String data_dir(QDir(QString::fromLocal8Bit(argv[1])).absolutePath().toUtf8().constData());

	Runtime rt;
	{
		// Preferences come from an empty phon.settings, not from the user's profile (see test_annotation_view.cpp).
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);   // fit(), get_dataset()...
	Settings::initialize(&rt, String(argv[0]));
	registerPlotFunctions(rt, [](const ScriptPlot &plot) { g_viewed = plot; g_was_viewed = true; });

	auto *project = Project::get();
	auto open = [&](const char *name) -> Handle<DataTable> {
		String path = project->import_file(filesystem::join(data_dir, name));
		for (auto &ds : project->get_datasets())
			if (ds->path() == path) { ds->open(); return Handle<DataTable>(ds.get()); }
		std::fprintf(stderr, "cannot open %s\n", name);
		std::exit(2);
	};
	auto vowels = open("gaussian_f1.csv");
	auto gam = open("gam_test.csv");
	auto tracks = open("gam_ar.csv");

	// ── Explore ──────────────────────────────────────────────────────────────────────────────────────────────────────

	{
		AnalysisView view(Handle<Analysis>::make(nullptr, vowels));

		ExploreSpec h;
		h.type = ExplorePlotType::Histogram;
		h.x = "f1";
		h.group = "gender";
		h.hist_show = "both";
		h.bins = 15;
		h.bandwidth = 1.5;
		roundTrip(rt, view, h, "histogram with density curves");

		ExploreSpec m;
		m.type = ExplorePlotType::Means;
		m.x = "vowel";
		m.y = "f1";
		m.group = "gender";
		m.error_bar = eda::ErrorBar::SE;
		m.custom.title = "F1 \"means\"";
		m.custom.y_min = 100;
		m.custom.y_max = 600;
		roundTrip(rt, view, m, "means plot with title and Y range");

		ExploreSpec b;
		b.type = ExplorePlotType::BarChart;
		b.x = "vowel";
		b.group = "gender";
		b.bar_layout = PlotWidget::BarLayout::Fill;
		roundTrip(rt, view, b, "100 % bars");

		ExploreSpec box;
		box.type = ExplorePlotType::BoxPlot;
		box.y = "f1";   // a single variable, set through Y
		box.points = true;
		roundTrip(rt, view, box, "boxplot of a single variable set through Y");

		ExploreSpec hm;
		hm.type = ExplorePlotType::Heatmap;
		hm.x = "gender";
		hm.y = "vowel";
		hm.facet = "speaker";
		hm.custom.facet_ncols = 5;
		roundTrip(rt, view, hm, "faceted heatmap");

		ExploreSpec a;
		a.x = "vowel";
		a.y = "f1";
		roundTrip(rt, view, a, "auto");
	}
	{
		AnalysisView view(Handle<Analysis>::make(nullptr, gam));

		ExploreSpec s;
		s.type = ExplorePlotType::Scatter;
		s.x = "duration";
		s.y = "y_gauss";
		s.group = "vowel";
		s.loess = true;
		s.span = 0.5;
		s.ellipses = true;
		s.ellipse_level = 90;
		s.custom.x_min = 50;
		s.custom.x_max = 250;
		roundTrip(rt, view, s, "scatter with LOESS and ellipses");

		ExploreSpec f;
		f.type = ExplorePlotType::FormantChart;
		f.formant_pair = FormantPair::F1F2F3;
		f.x = "duration";
		f.y = "y_gauss";
		f.z = "age";
		f.group = "vowel";
		f.means = true;
		f.ellipses = true;
		f.yaw = 0.8;
		f.pitch = 0.2;
		roundTrip(rt, view, f, "3D formant chart with its view");

		ExploreSpec f2;
		f2.type = ExplorePlotType::FormantChart;
		f2.x = "duration";
		f2.y = "y_gauss";
		f2.formant_scale = FormantScale::Bark;
		f2.label = "vowel";
		roundTrip(rt, view, f2, "formant chart in Bark with labels");
	}
	{
		AnalysisView view(Handle<Analysis>::make(nullptr, tracks));

		ExploreSpec t;
		t.type = ExplorePlotType::Trajectory;
		t.x = "time";
		t.y = "y";
		t.series = "series";
		t.group = "vowel";
		t.align = eda::TimeAlignment::Normalized;
		t.centre = "median";
		t.tracks = false;
		roundTrip(rt, view, t, "trajectories");
	}

	// ── Effects and Diagnostics ──────────────────────────────────────────────────────────────────────────────────────

	{
		auto analysis = Handle<Analysis>::make(nullptr, vowels);
		analysis->fit("f1 ~ vowel + gender + (1|speaker)");
		AnalysisView view(analysis);

		auto modelTrip = [&](const ModelPlotSpec &spec, AnalysisView::Page page, const std::string &what) {
			QString error = view.setModelPlotSpec(0, spec);
			check(error.isEmpty(), what + ": the tab draws it" + (error.isEmpty() ? "" : " (" + str(error) + ")"));
			auto shown = (page == AnalysisView::Page::Effects) ? view.effectsSpec() : view.diagnosticsSpec();
			QString script = view.plotScript(page);
			bool ran = run(rt, script);
			check(ran, what + ": the copied script runs");
			if (!ran) return;
			check(modelPlotSpecToScript(g_viewed.model_spec, "m", "data") == modelPlotSpecToScript(shown, "m", "data"),
			      what + ": the script draws the tab's plot");
			check(same(view.modelPlotSummary(spec.kind), g_viewed.summary), what + ": same summary as the tab");
		};

		ModelPlotSpec e;
		e.term = "vowel";
		e.by = "gender";
		modelTrip(e, AnalysisView::Page::Effects, "effects by a factor");

		ModelPlotSpec r;
		r.term = "vowel";
		r.re_form = "speaker";
		r.levels = QStringList{ "spk01", "spk03" };
		modelTrip(r, AnalysisView::Page::Effects, "effects per speaker, two levels");

		ModelPlotSpec q;
		q.kind = ModelPlotSpec::Kind::ScaledQQ;
		modelTrip(q, AnalysisView::Page::Diagnostics, "scaled residuals Q-Q");
		check(g_viewed.summary.rows.size() == 3, "scaled residuals Q-Q: three tests in the summary");

		ModelPlotSpec bad;
		bad.term = "duration";
		check(!view.setModelPlotSpec(0, bad).isEmpty(), "an unknown predictor is refused");
		ModelPlotSpec ppc;
		ppc.kind = ModelPlotSpec::Kind::PPC;
		check(!view.setModelPlotSpec(0, ppc).isEmpty(), "a posterior predictive check of a frequentist model is refused");
	}
	{
		auto analysis = Handle<Analysis>::make(nullptr, gam);
		analysis->fit("y_gauss ~ vowel + s(duration, by=vowel)");
		AnalysisView view(analysis);
		ModelPlotSpec e;
		e.term = "duration";
		e.by = "vowel";
		check(view.setModelPlotSpec(0, e).isEmpty(), "GAM: effects of a by-factor smooth");
		bool ran = run(rt, view.plotScript(AnalysisView::Page::Effects));
		check(ran && same(view.modelPlotSummary(e.kind), g_viewed.summary), "GAM: the copied script draws the tab's plot");
		ModelPlotSpec acf;
		acf.kind = ModelPlotSpec::Kind::ACF;
		check(view.setModelPlotSpec(0, acf).isEmpty(), "GAM: residual ACF");
	}

	std::printf("\n%s\n", g_failures == 0 ? "All tests passed." : (std::to_string(g_failures) + " test(s) FAILED.").c_str());
	return g_failures == 0 ? 0 : 1;
}
