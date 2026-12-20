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
 * The charts pooled with Pool by, in one panel or faceted, are compared with those of a table of the means.           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMouseEvent>
#include <QTemporaryDir>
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

// ── Pool by ──────────────────────────────────────────────────────────────────────────────────────────────────────────

struct Token
{
	std::string task, speaker, vowel, word;
	double f[3] = { 0, 0, 0 };
	bool has_f1 = true;
};

// Formants of 9 speakers, 3 vowels and 2 tasks: 5 tokens per cell in a shuffled order, some without a speaker or F1.
static std::vector<Token> simulateTokens()
{
	const char *vowels[] = { "i", "a", "u" };
	const double centre[3][3] = { { 300, 2300, 3000 }, { 750, 1400, 2500 }, { 330, 900, 2300 } };
	std::mt19937 gen(17);
	auto noise = [&gen](double range) { return range * (double(gen() % 10001) / 5000.0 - 1.0); };
	std::vector<Token> tokens;
	for (int t = 0; t < 2; t++)
		for (int s = 0; s < 9; s++)
		{
			double shift = noise(0.1);
			for (int v = 0; v < 3; v++)
				for (int k = 0; k < 5; k++)
				{
					Token tok;
					tok.task = t ? "talk" : "read";
					tok.speaker = "s" + std::to_string(s + 1);
					tok.vowel = vowels[v];
					tok.word = k < 2 ? "w1" : "w2";
					for (int a = 0; a < 3; a++)
						tok.f[a] = centre[v][a] * (1.0 + shift + noise(0.1) + (t ? 0.05 : 0.0));
					tokens.push_back(tok);
				}
		}
	for (size_t i = tokens.size() - 1; i > 0; i--) std::swap(tokens[i], tokens[gen() % (i + 1)]);
	tokens[5].speaker.clear();
	tokens[40].speaker.clear();
	tokens[60].has_f1 = false;
	return tokens;
}

// The means of the tokens per speaker, and per task and vowel if asked, in the order in which the cells first appear.
static std::vector<Token> poolTokens(const std::vector<Token> &tokens, bool by_task, bool by_vowel)
{
	struct Cell { double sum[3] = { 0, 0, 0 }; int n = 0, w2 = 0; size_t pos = 0; };
	std::map<std::string, Cell> cells;
	std::vector<Token> means;
	for (auto &tok : tokens)
	{
		if (tok.speaker.empty() || !tok.has_f1) continue;
		auto &c = cells[tok.speaker + "/" + (by_task ? tok.task : "") + "/" + (by_vowel ? tok.vowel : "")];
		if (c.n == 0) { c.pos = means.size(); means.push_back(tok); }
		for (int a = 0; a < 3; a++) c.sum[a] += tok.f[a];
		c.n++;
		if (tok.word == "w2") c.w2++;
		for (int a = 0; a < 3; a++) means[c.pos].f[a] = c.sum[a] / c.n;
		means[c.pos].word = 2 * c.w2 > c.n ? "w2" : "w1";   // the most frequent label
	}
	return means;
}

static void writeTokens(const QString &path, const std::vector<Token> &tokens)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) { std::fprintf(stderr, "cannot write the simulated tokens\n"); std::exit(2); }
	file.write("task\tspeaker\tvowel\tword\tF1\tF2\tF3\n");
	for (auto &tok : tokens)
	{
		auto num = [](double v) { return QByteArray::number(v, 'g', 17); };
		file.write(QByteArray::fromStdString(tok.task + "\t" + tok.speaker + "\t" + tok.vowel + "\t" + tok.word) + "\t"
		           + (tok.has_f1 ? num(tok.f[0]) : QByteArray()) + "\t" + num(tok.f[1]) + "\t" + num(tok.f[2]) + "\n");
	}
}

struct Drawing
{
	QImage image;
	QString title;
	int clicks = 0;           // positions of a grid over the plot where a click opens a row
	ExploreSummary summary;
};

static Drawing draw(const ExploreSpec &spec, const DataTable *data)
{
	Drawing d;
	PlotWidget plot;
	plot.resize(900, 500);
	ExplorePlotter plotter(spec, data);
	plotter.render(&plot);
	d.title = plot.title();
	d.summary = plotter.summary();
	d.image = plot.grab().toImage();
	QObject::connect(&plot, &PlotWidget::pointClicked, [&d](intptr_t) { d.clicks++; });
	for (int x = 0; x < plot.width(); x += 4)
		for (int y = 0; y < plot.height(); y += 4)
			for (auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
			{
				QMouseEvent e(type, QPointF(x, y), plot.mapToGlobal(QPointF(x, y)), Qt::LeftButton,
				              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(&plot, &e);
			}
	return d;
}

// A chart pooled by speaker is the chart of the table of the speakers' means: same points, axes, fits and ellipses,
// and same summary (but for the rows left out, which the table of means does not have).
static void checkPooled(ExploreSpec spec, const DataTable *tokens, const DataTable *means, const std::string &what)
{
	auto raw = draw(spec, tokens);
	spec.pool = "speaker";
	auto pooled = draw(spec, tokens);
	check(pooled.title == raw.title + " [pooled by speaker]", what + ": the title says so");
	check(raw.clicks > 0 && pooled.clicks == 0, what + ": pooled points are not clickable");

	spec.custom.title = "Means";
	pooled = draw(spec, tokens);
	spec.pool.clear();
	raw = draw(spec, tokens);
	auto expected = draw(spec, means);
	check(pooled.image != raw.image, what + ": not the chart of the tokens");
	check(pooled.image == expected.image, what + ": the chart of the means");

	auto summary = pooled.summary;
	if (!summary.headers.isEmpty() && summary.headers.last() == "Missing")
	{
		summary.headers.removeLast();
		if (!summary.rows.empty()) summary.rows[0].removeLast();
	}
	check(same(summary, expected.summary) && !summary.isEmpty(), what + ": the summary of the means");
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
	auto open_path = [&](const String &file) -> Handle<DataTable> {
		String path = project->import_file(file);
		for (auto &ds : project->get_datasets())
			if (ds->path() == path) { ds->open(); return Handle<DataTable>(ds.get()); }
		std::fprintf(stderr, "cannot open %s\n", file.data());
		std::exit(2);
	};
	auto open = [&](const char *name) { return open_path(filesystem::join(data_dir, name)); };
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

	// ── Pool by, in one panel and faceted ────────────────────────────────────────────────────────────────────────────

	{
		QTemporaryDir dir;
		const auto all = simulateTokens();
		auto table = [&](const QString &name, const std::vector<Token> &rows) {
			QString path = dir.filePath(name);
			writeTokens(path, rows);
			return open_path(String(path.toUtf8().constData()));
		};
		auto tokens = table("tokens.csv", all);

		for (bool faceted : { false, true })
		{
			const std::string panels = faceted ? "faceted " : "";
			const QString suffix = faceted ? "_by_task.csv" : ".csv";
			auto by_speaker = table("speakers" + suffix, poolTokens(all, faceted, false));
			auto by_vowel = table("vowels" + suffix, poolTokens(all, faceted, true));

			ExploreSpec s;
			s.type = ExplorePlotType::Scatter;
			s.x = "F2";
			s.y = "F1";
			if (faceted) s.facet = "task";
			checkPooled(s, tokens.get(), by_speaker.get(), panels + "scatter");
			s.regression = true;
			s.loess = true;
			s.span = 1;
			checkPooled(s, tokens.get(), by_speaker.get(), panels + "scatter with fits");
			s.loess = false;
			s.label = "word";
			checkPooled(s, tokens.get(), by_speaker.get(), panels + "scatter with labels");
			s.label.clear();
			s.group = "vowel";
			checkPooled(s, tokens.get(), by_vowel.get(), panels + "grouped scatter with fits");

			// The regression line of an ungrouped scatter is drawn.
			s.group.clear();
			auto with_line = draw(s, tokens.get());
			s.regression = false;
			check(with_line.image != draw(s, tokens.get()).image, panels + "scatter: the regression line is drawn");

			ExploreSpec f;
			f.type = ExplorePlotType::FormantChart;
			f.x = "F2";
			f.y = "F1";
			if (faceted) f.facet = "task";
			f.group = "vowel";
			f.means = true;
			f.ellipses = true;
			checkPooled(f, tokens.get(), by_vowel.get(), panels + "formant chart with ellipses");
			f.formant_scale = FormantScale::Hz;
			f.label = "vowel";
			checkPooled(f, tokens.get(), by_vowel.get(), panels + "formant chart with labels");

			if (!faceted)
			{
				f.formant_pair = FormantPair::F1F2F3;
				f.z = "F3";
				checkPooled(f, tokens.get(), by_vowel.get(), "3D formant chart");
				f.label = "word";
				checkPooled(f, tokens.get(), by_vowel.get(), "3D formant chart with labels that vary");
			}
		}

		AnalysisView view(Handle<Analysis>::make(nullptr, tokens));
		ExploreSpec f;
		f.type = ExplorePlotType::FormantChart;
		f.x = "F2";
		f.y = "F1";
		f.group = "vowel";
		f.facet = "task";
		f.pool = "speaker";
		roundTrip(rt, view, f, "faceted formant chart pooled by speaker");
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
