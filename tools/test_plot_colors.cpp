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
 * Purpose: the colors of plots chosen by the user: palettes and colors by group in every type of plot, the dialog, the *
 * options palette and colors of plot(), and Copy as script. The first argument is the test/data directory; pictures are *
 * saved in the second one, if it is given.                                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <string>
#include <QAction>
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/explore_plot.hpp>
#include <phon/gui/plot_colors_dialog.hpp>
#include <phon/gui/plot_script.hpp>
#include <phon/gui/theme/theme.hpp>

using namespace phonometrica;
using T = ExplorePlotType;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%s %s\n", condition ? "ok  " : "FAIL", what.c_str());
	if (!condition) g_failures++;
}

static ScriptPlot g_viewed;
static std::string g_error;

static bool run(Runtime &rt, const QString &script)
{
	g_viewed = ScriptPlot();
	g_error.clear();
	try { rt.do_string(String(script.toUtf8().constData())); }
	catch (std::exception &e) { g_error = e.what(); return false; }
	return true;
}

static QImage draw(PlotWidget &plot)
{
	auto figure = plot.figure(QSizeF(600, 400));
	figure.dpi = 72;
	return figureImage(figure);
}

static bool allGray(const QImage &image)
{
	for (int y = 0; y < image.height(); y++)
		for (int x = 0; x < image.width(); x++)
		{
			const QRgb c = image.pixel(x, y);
			const int lo = std::min({ qRed(c), qGreen(c), qBlue(c) }), hi = std::max({ qRed(c), qGreen(c), qBlue(c) });
			if (hi - lo > 3) return false;
		}
	return true;
}

// Number of pixels of about this hue. Fills are translucent and lines are antialiased, so only the hue is compared.
static int count(const QImage &image, const QColor &color)
{
	int n = 0;
	for (int y = 0; y < image.height(); y++)
		for (int x = 0; x < image.width(); x++)
		{
			const QColor c(image.pixel(x, y));
			if (c.hsvSaturation() < 25) continue;
			const int d = std::abs(c.hsvHue() - color.hsvHue());
			if (std::min(d, 360 - d) <= 6) n++;
		}
	return n;
}

static QStringList names(const PlotWidget &plot)
{
	QStringList list;
	for (auto &name : plot.colorNames()) list << name;
	return list;
}

// Click a button of the dialog that opens a color dialog, and choose this color.
static void choose(QPushButton *button, const QColor &color)
{
	QTimer::singleShot(0, [color]() {
		auto *dialog = qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
		check(dialog, "the button of a group opens a color dialog");
		if (!dialog) return;
		dialog->setCurrentColor(color);
		dialog->accept();
	});
	button->click();
}

int main(int argc, char **argv)
{
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	QApplication app(argc, argv);
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	std::setlocale(LC_NUMERIC, "C");
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <test/data directory> [output directory]\n", argv[0]);
		return 2;
	}
	QTemporaryDir temp;
	const QString pictures = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString();
	auto keep = [&](const QImage &image, const QString &name) {
		if (!pictures.isEmpty()) image.save(pictures + '/' + name + ".png");
	};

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
	Theme::instance().initialize(app);
	Theme::instance().setMode(ThemeMode::Light);
	registerPlotFunctions(rt, [](const ScriptPlot &plot) { g_viewed = plot; });

	const QColor red("#E00000"), green("#00A000"), violet("#9000E0");

	// ── The rules ────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		for (bool dark : { false, true })
		{
			auto p = plotPalette(dark, PlotColors(), { "a", "b" });
			check(p.groups == plotPalette(dark).groups && p.box_fill == plotPalette(dark).box_fill && !p.customized,
			      "without a choice, the colors are the built-in ones");
			PlotColors custom;
			custom.custom["b"] = red;
			p = plotPalette(dark, custom, { "a", "b", "c" });
			check(p.groups[0] == plotPalette(dark).groups[0] && p.groups[2] == plotPalette(dark).groups[2] && p.groups[1] != plotPalette(dark).groups[1],
			      "a color chosen for a group changes this group only");
			check(p.box_border == plotPalette(dark).box_border, "... and not the main color of plots without groups");
		}
		PlotColors black;
		black.custom["a"] = QColor("#101010");
		check(plotPalette(false, black, { "a" }).groups[0] == QColor("#101010"), "saved figures have the exact color");
		check(plotPalette(true, black, { "a" }).groups[0].lightness() > 80, "a dark color is lighter on a dark background");

		PlotColors sequence;
		sequence.sequence = { red, green };
		auto p = plotPalette(false, sequence, { "a", "b", "c" });
		check(p.groups == std::vector<QColor>({ red, green, red }), "colors in order are repeated");

		std::vector<QString> many;
		for (int i = 0; i < 25; i++) many.push_back(QString::number(i));
		PlotColors last;
		last.custom["24"] = red;
		p = plotPalette(false, last, many);
		check(p.groups.size() == 25 && p.groups[24] == red && p.groups[14] == p.groups[4], "more groups than colors");

		for (auto &id : plotPaletteIds())
		{
			PlotColors colors;
			colors.palette = id == "default" ? QString() : id;
			for (bool dark : { false, true })
			{
				auto groups = plotPalette(dark, colors, { "a", "b" }).groups;
				std::set<QRgb> distinct;
				for (auto &c : groups) distinct.insert(c.rgb());
				check(distinct.size() == groups.size() && groups.size() >= 8, "palette " + id.toStdString() + ": distinct colors");
			}
		}
	}

	// ── Every type of plot ───────────────────────────────────────────────────────────────────────────────────────────
	const QString csv = temp.filePath("vowels.csv");
	{
		std::ofstream out(csv.toStdString());
		out << "F1,F2,F3,vowel,gender,time,token,yes\n";
		const char *vowels[] = { "i", "a", "u" };
		const double centre[3][3] = { { 300, 2300, 3000 }, { 750, 1400, 2500 }, { 330, 900, 2300 } };
		unsigned seed = 1;
		auto noise = [&seed](double range) { seed = seed * 1103515245u + 12345u; return range * (double((seed >> 16) % 1000) / 500 - 1); };
		for (int i = 0; i < 240; i++)
		{
			const int v = i % 3;
			out << centre[v][0] + noise(60) << ',' << centre[v][1] + noise(150) << ',' << centre[v][2] + noise(150) << ',' << vowels[v]
			    << ',' << ((i / 3) % 2 ? "f" : "m") << ',' << (i / 24) << ',' << "t" << (i % 24) << ',' << ((i * 7 / 3) % 5 < 2 + v ? 1 : 0) << '\n';
		}
	}
	String path = Project::get()->import_file(String(csv.toUtf8().constData()));
	Handle<DataTable> data;
	for (auto &ds : Project::get()->get_datasets())
		if (ds->path() == path) { ds->open(); data = Handle<DataTable>(ds.get()); }

	PlotColors by_name;
	by_name.custom = { { "i", red }, { "a", green }, { "u", violet }, { QString(), green } };
	PlotColors gray;
	gray.palette = "grayscale";

	struct Case { const char *name; ExploreSpec spec; bool can_group; };
	std::vector<Case> cases;
	auto add = [&](const char *name, T type, const char *x, const char *y, bool can_group, auto &&set) {
		ExploreSpec spec;
		spec.type = type;
		spec.x = x;
		spec.y = y;
		set(spec);
		cases.push_back({ name, spec, can_group });
	};
	auto nothing = [](ExploreSpec &) {};
	add("histogram", T::Histogram, "F1", "", true, [](ExploreSpec &s) { s.hist_show = "both"; });
	add("density", T::Histogram, "F1", "", true, [](ExploreSpec &s) { s.hist_show = "density"; });
	add("bars", T::BarChart, "gender", "", true, nothing);
	add("stacked bars", T::BarChart, "gender", "", true, [](ExploreSpec &s) { s.bar_layout = PlotWidget::BarLayout::Fill; });
	add("bars of means", T::BarChart, "gender", "F1", true, nothing);
	add("means", T::Means, "gender", "F1", true, nothing);
	add("proportion", T::Proportion, "gender", "yes", true, nothing);
	add("boxplot", T::BoxPlot, "gender", "F1", true, [](ExploreSpec &s) { s.means = true; s.points = true; });
	add("violins", T::BoxPlot, "gender", "F1", true, [](ExploreSpec &s) { s.violins = true; });
	add("scatter", T::Scatter, "F2", "F1", true, [](ExploreSpec &s) { s.regression = true; s.means = true; s.ellipses = true; });
	add("loess", T::Scatter, "F2", "F1", true, [](ExploreSpec &s) { s.loess = true; });
	add("heatmap", T::Heatmap, "vowel", "gender", false, nothing);
	add("formant", T::FormantChart, "F2", "F1", true, [](ExploreSpec &s) { s.means = true; });
	add("formant 3D", T::FormantChart, "F2", "F1", true, [](ExploreSpec &s) { s.z = "F3"; s.formant_pair = FormantPair::F1F2F3; s.ellipses = true; });
	add("trajectory", T::Trajectory, "time", "F1", true, [](ExploreSpec &s) { s.series = "token"; });

	for (auto &c : cases)
	{
		for (int mode = 0; mode < 4; mode++)   // 1: groups, 2: panels
		{
			const bool grouped = mode & 1, faceted = mode & 2;
			if (grouped && !c.can_group) continue;
			if (faceted && c.spec.formant_pair == FormantPair::F1F2F3) continue;
			ExploreSpec spec = c.spec;
			if (grouped) spec.group = "vowel";
			if (faceted) spec.facet = "gender";
			std::string what = c.name;
			if (grouped) what += ", groups";
			if (faceted) what += ", panels";
			const QString file = QString::fromStdString(what).remove(',').replace(' ', '_');

			PlotWidget plot;
			plot.resize(600, 400);
			auto render = [&](const PlotColors &colors) {
				spec.custom.colors = colors;
				ExplorePlotter plotter(spec, data.get());
				plotter.render(&plot);
				if (!plot.hasData()) std::printf("  %s\n", plotter.hint().toUtf8().constData());
				return plot.hasData() ? draw(plot) : QImage();
			};
			const QImage usual = render(PlotColors());
			if (!plot.hasData()) { check(false, what + ": no plot"); continue; }

			auto groups = names(plot);
			groups.sort();
			check(groups == (grouped ? QStringList{ "a", "i", "u" } : QStringList{ QString() }),
			      what + ": the groups (" + groups.join(' ').toStdString() + ")");

			const QImage colored = render(by_name);
			keep(colored, file);
			if (grouped)
				check(count(colored, red) > 15 && count(colored, green) > 15 && count(colored, violet) > 15, what + ": each group has its color");
			else
				check(count(colored, green) > 40 && count(colored, QColor(0, 80, 180)) == 0, what + ": the main color");

			const QImage in_gray = render(gray);
			keep(in_gray, file + "_gray");
			check(allGray(in_gray), what + ": grayscale");
			check(render(PlotColors()) == usual, what + ": back to the default");
		}
	}

	// ── The analysis view: the same colors in its three plots ────────────────────────────────────────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, data);
		analysis->fit("F1 ~ vowel * F2", "gaussian");
		AnalysisView view(analysis);
		view.resize(1200, 800);
		view.show();
		int actions = 0;
		for (auto *action : view.findChildren<QAction *>()) actions += action->text().startsWith("Colors");
		check(actions == 3, "the Explore, Effects and Diagnostics tabs have the action Colors");

		ModelPlotSpec effects;
		effects.term = "F2";
		effects.by = "vowel";
		effects.custom.colors = by_name;
		check(view.setModelPlotSpec(0, effects).isEmpty(), "effects plot with colors");
		auto *plot = view.modelPlotWidget(ModelPlotSpec::Kind::Effects);
		auto groups = names(*plot);
		groups.sort();
		check(groups == QStringList({ "a", "i", "u" }), "effects: the groups");
		QImage image = draw(*plot);
		keep(image, "effects");
		check(count(image, red) > 15 && count(image, green) > 15 && count(image, violet) > 15, "effects: each group has its color");
		check(view.exploreSpec().custom.colors == by_name, "the Explore tab has the same colors");
		check(view.plotScript(AnalysisView::Page::Effects).contains("colors = {\"a\": \"#00a000\", \"i\": \"#e00000\", \"u\": \"#9000e0\"}"),
		      "Copy as script: only the groups of the plot");

		// The dialog.
		{
			PlotColorsDialog dialog(plot);
			QObject::connect(&dialog, &PlotColorsDialog::colorsChanged, [&](const PlotColors &c) { plot->setColors(c); });
			std::vector<QPushButton *> buttons;
			for (auto *b : dialog.findChildren<QPushButton *>())
				if (b->property("group").isValid()) buttons.push_back(b);
			check(buttons.size() == 3, "the dialog has a button for each group");
			if (!pictures.isEmpty()) { dialog.show(); dialog.grab().save(pictures + "/dialog.png"); }
			auto *palette = dialog.findChild<QComboBox *>("palette");
			palette->setCurrentIndex(1);
			emit palette->activated(1);
			check(plot->colors().palette == "colorblind" && plot->colors().custom.isEmpty(), "a palette replaces the colors, and the plot shows it");
			choose(buttons.at(1), QColor("#123456"));
			check(plot->colors().custom.size() == 1 && plot->colorOf(1, false) == QColor("#123456") && plot->colorOf(0, false) == QColor("#0072B2"),
			      "then the color of one group changes");
			dialog.reject();
			check(plot->colors() == by_name, "Cancel restores the colors");
		}
		{
			PlotColors ordered;
			ordered.sequence = { red, green };
			plot->setColors(ordered);
			const QImage before = draw(*plot);
			PlotColorsDialog dialog(plot);
			plot->setColors(dialog.colors());
			check(dialog.colors().sequence.isEmpty() && dialog.colors().custom.size() == 3 && draw(*plot) == before,
			      "colors given in order become those of the groups");
		}

		for (auto kind : { ModelPlotSpec::Kind::Effects, ModelPlotSpec::Kind::Residuals, ModelPlotSpec::Kind::QQ,
		                   ModelPlotSpec::Kind::ScaledResiduals, ModelPlotSpec::Kind::ScaledQQ })
		{
			ModelPlotSpec spec;
			spec.kind = kind;
			spec.custom.colors = gray;
			check(view.setModelPlotSpec(0, spec).isEmpty() && allGray(draw(*view.modelPlotWidget(kind))),
			      "model plot " + std::to_string(int(kind)) + ": grayscale");
		}
	}
	{
		stats::PriorSpec priors;
		auto analysis = Handle<Analysis>::make(nullptr, data);
		analysis->fit("F1 ~ vowel", "gaussian", nullptr, &priors);
		AnalysisView view(analysis);
		for (auto kind : { ModelPlotSpec::Kind::PPC, ModelPlotSpec::Kind::Posterior })
		{
			ModelPlotSpec spec;
			spec.kind = kind;
			spec.custom.colors = gray;
			check(view.setModelPlotSpec(0, spec).isEmpty(), "Bayesian plot " + std::to_string(int(kind)));
			const QImage image = draw(*view.modelPlotWidget(kind));
			keep(image, QStringLiteral("bayes_%1").arg(int(kind)));
			check(allGray(image), "Bayesian plot " + std::to_string(int(kind)) + ": grayscale");
		}
	}

	// ── Scripts ──────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		const QString get = QStringLiteral("var data = get_dataset(\"%1\")\n").arg(QString::fromUtf8(path.data(), (int) path.size()));
		auto colors = [&](const QString &options) {
			const QString script = get + "view(plot(\"F1 ~ gender\", data, \"boxplot\"" + options + "))\n";
			return run(rt, script) ? g_viewed.spec.custom.colors : PlotColors();
		};
		check(colors(", group = \"vowel\", palette = \"colorblind\"").palette == "colorblind", "palette");
		check(colors(", palette = \"default\"").isDefault() && g_error.empty(), "palette = \"default\"");
		check(colors(", group = \"vowel\", colors = [\"red\", \"#00ff00\"]").sequence == QList<QColor>({ QColor("red"), QColor("#00ff00") }), "colors in order");
		check(colors(", group = \"vowel\", colors = {\"a\": \"red\"}").custom == QMap<QString, QColor>({ { "a", QColor("red") } }), "colors by name");
		check(colors(", colors = \"darkred\"").custom == QMap<QString, QColor>({ { QString(), QColor("darkred") } }), "the color of a plot without groups");
		struct { const char *options, *message; } errors[] = {
			{ ", palette = \"rainbow\"", "\"colorblind\"" },
			{ ", colors = \"rde\"", "expected colors" },
			{ ", colors = []", "at least one" },
			{ ", colors = 3", "or a List or a Table" },
			{ ", group = \"vowel\", colors = \"red\"", "the colors of the groups" },
			{ ", group = \"vowel\", colors = {\"e\": \"red\"}", "the colors of the groups" },
			{ ", colors = {\"a\": \"red\"}", "no groups" },
		};
		for (auto &e : errors)
		{
			colors(e.options);
			check(g_error.find(e.message) != std::string::npos, std::string("error for") + e.options + ": " + g_error);
		}

		// Copy as script draws the same plot.
		AnalysisView view(Handle<Analysis>::make(nullptr, data));
		PlotColors mixed;
		mixed.palette = "deep";
		mixed.custom["u"] = red;
		mixed.custom["not in the plot"] = green;
		PlotColors single;
		single.custom[QString()] = violet;
		PlotColors ordered;
		ordered.sequence = { violet, green, red };
		for (auto &c : { mixed, gray, ordered, single })
		{
			ExploreSpec spec;
			spec.type = T::BoxPlot;
			spec.x = "gender";
			spec.y = "F1";
			if (!(c == single)) spec.group = "vowel";
			spec.custom.colors = c;
			view.setExploreSpec(spec);
			const QString script = view.plotScript(AnalysisView::Page::Exploration);
			check(run(rt, script), "the copied script runs: " + script.section('\n', 1, 1).toStdString() + g_error);
			PlotWidget a, b;
			ExplorePlotter(spec, data.get()).render(&a);
			ExplorePlotter(g_viewed.spec, data.get()).render(&b);
			check(draw(a) == draw(b), "... and draws the same plot");
		}
	}

	std::printf(g_failures ? "%d FAILURES\n" : "All tests passed.\n", g_failures);
	return g_failures != 0;
}
