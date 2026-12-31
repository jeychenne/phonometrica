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
 * Purpose: the order of the levels of categorical variables in plots, chosen in the interface or by a script. In every*
 *          type of plot, choosing an order gives the plot and the summary of the same data with its rows sorted in    *
 *          that order. The order is shared by the Explore and Effects tabs, saved with the analysis, and does not     *
 *          change the models.                                                                                         *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/explore_plot.hpp>
#include <phon/gui/level_order_dialog.hpp>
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

static bool same(const ExploreSummary &a, const ExploreSummary &b)
{
	return a.headers == b.headers && a.rows == b.rows && a.key_count == b.key_count;
}

// The levels in a column of the summary, in the order in which they appear.
static QStringList levelsIn(const ExploreSummary &table, const QString &header)
{
	QStringList levels;
	const int j = table.headers.indexOf(header);
	for (auto &row : table.rows)
		if (j >= 0 && !levels.contains(row[j])) levels << row[j];
	return levels;
}

struct Drawn
{
	QImage image;
	ExploreSummary summary;
	QStringList groups;
};

static Drawn draw(const ExploreSpec &spec, const DataTable *data)
{
	PlotWidget plot;
	plot.resize(700, 450);
	ExplorePlotter plotter(spec, data);
	plotter.render(&plot);
	auto figure = plot.figure(QSizeF(700, 450));
	figure.dpi = 72;
	Drawn out{ figureImage(figure), plotter.summary(), {} };
	for (auto &name : plot.colorNames()) out.groups << name;
	return out;
}

// The proportion of pixels that differ visibly.
static double difference(const QImage &a, const QImage &b)
{
	if (a.size() != b.size()) return 1;
	int n = 0;
	for (int y = 0; y < a.height(); y++)
		for (int x = 0; x < a.width(); x++)
		{
			const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
			if (std::max({ std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q)) }) > 8) n++;
		}
	return double(n) / (a.width() * a.height());
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	std::setlocale(LC_NUMERIC, "C");
	const QString pictures = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
	auto keep = [&](const QImage &image, const std::string &name) {
		if (!pictures.isEmpty()) image.save(pictures + '/' + QString::fromStdString(name).remove(',').replace(' ', '_') + ".png");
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

	// ── The rules ────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		using V = std::vector<QString>;
		const LevelOrders orders = { { "vowel", { "u", "x", "a" } } };
		check(arrangeLevels(orders, "vowel", { "i", "a", "o", "u" }) == V({ "u", "a", "i", "o" }),
		      "chosen levels first, then the others as they were; levels that are not there are ignored");
		check(arrangeLevels(orders, "sex", { "m", "f" }) == V({ "m", "f" }), "a variable without an order is left as it is");
		QStringList numbered = { "s10", "s2", "s1" };
		sortLevels(numbered);
		check(numbered == QStringList({ "s1", "s2", "s10" }), "numbers are sorted by value");
		QStringList symbols = { "u", "ɛ", "a", "e", "ɑ" }, again = { "ɑ", "e", "u", "a", "ɛ" };
		sortLevels(symbols);
		sortLevels(again);
		check(symbols == again && symbols.size() == 5, "phonetic symbols have a definite order");
	}

	// ── Data: the same rows in two orders ────────────────────────────────────────────────────────────────────────────
	// The levels are first seen in the order i a u, m f, p1 p2 in one file, and in the chosen order in the other.
	struct Row { std::string text; int vowel, gender, place; };
	std::vector<Row> rows;
	{
		const char *vowels[] = { "i", "a", "u" }, *genders[] = { "m", "f" }, *places[] = { "p1", "p2" };
		const double centre[3][3] = { { 300, 2300, 3000 }, { 750, 1400, 2500 }, { 330, 900, 2300 } };
		unsigned seed = 1;
		auto noise = [&seed](double range) { seed = seed * 1103515245u + 12345u; return range * (double((seed >> 16) % 1000) / 500 - 1); };
		for (int i = 0; i < 360; i++)
		{
			// Unequal numbers of observations: i 180, a 120, u 60.
			const int v = (i % 6 < 3) ? 0 : (i % 6 < 5) ? 1 : 2, g = (i / 6) % 2, p = (i / 12) % 2;
			char line[200];
			std::snprintf(line, sizeof line, "%.1f,%.1f,%.1f,%s,%s,%s,%d,t%d,%d,sp%d", centre[v][0] + noise(60) + 60 * g,
			              centre[v][1] + noise(150), centre[v][2] + noise(150), vowels[v], genders[g], places[p], i / 36, i % 36,
			              (i * 7 / 3) % 5 < 2 + v ? 1 : 0, 1 + (i / 7) % 12);
			rows.push_back({ line, v, g, p });
		}
	}
	const int vowel_rank[] = { 2, 1, 0 };   // u a i
	const LevelOrders chosen = { { "vowel", { "u", "a", "i" } }, { "gender", { "f", "m" } }, { "place", { "p2", "p1" } } };
	const LevelOrders of_data = { { "vowel", { "i", "a", "u" } }, { "gender", { "m", "f" } }, { "place", { "p1", "p2" } } };

	QTemporaryDir temp;
	auto table = [&](const char *name, const std::vector<Row> &content) -> Handle<DataTable> {
		const QString csv = temp.filePath(name);
		{
			std::ofstream out(csv.toStdString());
			out << "F1,F2,F3,vowel,gender,place,time,token,yes,speaker\n";
			for (auto &r : content) out << r.text << '\n';
		}
		String path = Project::get()->import_file(String(csv.toUtf8().constData()));
		for (auto &ds : Project::get()->get_datasets())
			if (ds->path() == path) { ds->open(); return Handle<DataTable>(ds.get()); }
		std::exit(2);
	};
	auto data = table("data.csv", rows);
	auto sorted_rows = rows;
	std::stable_sort(sorted_rows.begin(), sorted_rows.end(), [&](const Row &a, const Row &b) {
		return std::make_tuple(vowel_rank[a.vowel], -a.gender, -a.place) < std::make_tuple(vowel_rank[b.vowel], -b.gender, -b.place);
	});
	auto sorted = table("sorted.csv", sorted_rows);

	// ── Every type of plot ───────────────────────────────────────────────────────────────────────────────────────────
	// `levels` is the variable on the X axis or in the groups; `exact`: the picture does not depend on the order of the rows
	// (points and tracks are drawn over one another in that order).
	struct Case { const char *name; ExploreSpec spec; bool can_group, exact; };
	std::vector<Case> cases;
	auto add = [&](const char *name, T type, const char *x, const char *y, bool can_group, bool exact, auto &&set) {
		ExploreSpec spec;
		spec.type = type;
		spec.x = x;
		spec.y = y;
		set(spec);
		cases.push_back({ name, spec, can_group, exact });
	};
	auto nothing = [](ExploreSpec &) {};
	add("histogram", T::Histogram, "F1", "", true, true, nothing);
	add("density", T::Histogram, "F1", "", true, true, [](ExploreSpec &s) { s.hist_show = "both"; });
	add("bars", T::BarChart, "vowel", "", true, true, nothing);
	add("stacked bars", T::BarChart, "vowel", "", true, true, [](ExploreSpec &s) { s.bar_layout = PlotWidget::BarLayout::Stack; });
	add("bars of means", T::BarChart, "vowel", "F1", true, true, nothing);
	add("means", T::Means, "vowel", "F1", true, true, nothing);
	add("proportion", T::Proportion, "vowel", "yes", true, true, nothing);
	add("boxplot", T::BoxPlot, "vowel", "F1", true, true, [](ExploreSpec &s) { s.means = true; });
	add("heatmap", T::Heatmap, "vowel", "gender", false, true, nothing);
	add("scatter", T::Scatter, "F2", "F1", true, false, [](ExploreSpec &s) { s.regression = true; s.means = true; s.ellipses = true; });
	add("styled scatter", T::Scatter, "F2", "F1", true, false, [](ExploreSpec &s) { s.style = "vowel"; });
	add("formant", T::FormantChart, "F2", "F1", true, false, [](ExploreSpec &s) { s.means = true; });
	add("pooled formant", T::FormantChart, "F2", "F1", true, false, [](ExploreSpec &s) { s.pool = "speaker"; });
	add("formant 3D", T::FormantChart, "F2", "F1", true, false, [](ExploreSpec &s) { s.z = "F3"; s.formant_pair = FormantPair::F1F2F3; });
	add("trajectory", T::Trajectory, "time", "F1", true, false, [](ExploreSpec &s) { s.tracks = false; });

	for (auto &c : cases)
	{
		for (int mode = 0; mode < 4; mode++)   // 1: groups, 2: panels
		{
			const bool grouped = mode & 1, faceted = mode & 2;
			if (grouped && !c.can_group) continue;
			if (faceted && c.spec.formant_pair == FormantPair::F1F2F3) continue;
			ExploreSpec spec = c.spec;
			if (grouped) spec.group = "gender";
			if (faceted) spec.facet = "place";
			const bool x_levels = spec.x == "vowel";
			if (!grouped && !faceted && !x_levels) continue;
			std::string what = c.name;
			if (grouped) what += ", groups";
			if (faceted) what += ", panels";

			const auto usual = draw(spec, data.get());
			const auto reference = draw(spec, sorted.get());
			spec.order = of_data;
			const auto explicit_default = draw(spec, data.get());
			spec.order = chosen;
			const auto ordered = draw(spec, data.get());
			keep(usual.image, what + " 1");
			keep(ordered.image, what + " 2");

			check(same(explicit_default.summary, usual.summary) && explicit_default.groups == usual.groups
			      && (!c.exact || explicit_default.image == usual.image), what + ": the order of the data is the default");
			check(!usual.summary.isEmpty() && same(ordered.summary, reference.summary), what + ": the summary of the sorted data");
			check(ordered.groups == reference.groups && (!grouped || ordered.groups == QStringList({ "f", "m" })),
			      what + ": the groups (" + ordered.groups.join(' ').toStdString() + ")");
			if (faceted) check(levelsIn(ordered.summary, "place").mid(0, 2) == QStringList({ "p2", "p1" }), what + ": the panels");
			const double off = difference(ordered.image, reference.image), moved = difference(ordered.image, usual.image);
			char numbers[100];
			std::snprintf(numbers, sizeof numbers, " (%.2f %%, from the default: %.2f %%)", 100 * off, 100 * moved);
			check(off <= (c.exact ? 0.0005 : 0.5 * moved), what + ": the plot of the sorted data" + numbers);
			check(moved > 0.001, what + ": not the default plot");
		}
	}

	// Without a chosen order, the panels do not change the order of the axes of a heatmap.
	{
		auto pick = [&](int v, int p) { return *std::find_if(rows.begin(), rows.end(), [&](const Row &r) { return r.vowel == v && r.place == p; }); };
		// Rows: i a u. Panel after panel: i u in p1, then a in p2.
		std::vector<Row> few = { pick(0, 0), pick(1, 1), pick(2, 0), pick(0, 1), pick(1, 0), pick(2, 1) };
		few.erase(few.begin() + 4);
		auto small = table("small.csv", few);
		ExploreSpec s;
		s.type = T::Heatmap;
		s.x = "vowel";
		s.y = "gender";
		const auto plain = draw(s, small.get()).summary;
		s.facet = "place";
		const auto panels = draw(s, small.get()).summary;
		check(plain.headers.contains("i") && plain.headers.mid(1) == panels.headers.mid(2),
		      "heatmap: the same columns with and without panels (" + panels.headers.join(' ').toStdString() + ")");
	}

	// ── The analysis view ────────────────────────────────────────────────────────────────────────────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, data);
		analysis->fit("F1 ~ vowel * gender + (1|speaker)", "gaussian");
		const auto coefficients = analysis->model(0).beta;
		analysis->set_unmodified();
		AnalysisView view(analysis);
		view.resize(1200, 800);
		view.show();

		std::vector<QAction *> actions;
		for (auto *action : view.findChildren<QAction *>())
			if (action->text() == QString::fromUtf8("Order…")) actions.push_back(action);
		check(actions.size() == 2, "the Explore and Effects tabs have the action Order");
		// The first is that of the Effects tab, which has a plot of the model.
		std::sort(actions.begin(), actions.end(), [](QAction *a, QAction *b) { return a->isEnabled() < b->isEnabled(); });
		if (actions.size() != 2) return 1;
		check(!actions[0]->isEnabled() && actions[1]->isEnabled(), "Order is not available without categorical variables");
		QAction *explore_action = actions[0], *effects_action = actions[1];

		ExploreSpec spec;
		spec.type = T::BoxPlot;
		spec.x = "vowel";
		spec.y = "F1";
		spec.group = "gender";
		view.setExploreSpec(spec);
		check(explore_action->isEnabled(), "Order is available for a boxplot");
		check(!analysis->modified(), "showing a plot leaves nothing to save");

		ModelPlotSpec effects;
		effects.term = "vowel";
		effects.by = "gender";
		check(view.setModelPlotSpec(0, effects).isEmpty(), "the effects are drawn");
		auto fits = [&]() {
			std::map<QString, QString> values;
			for (auto &row : view.modelPlotSummary(ModelPlotSpec::Kind::Effects).rows) values[row[0] + " " + row[1]] = row.mid(2).join(' ');
			return values;
		};
		const auto fits_before = fits();
		check(levelsIn(view.modelPlotSummary(effects.kind), "vowel") == QStringList({ "a", "i", "u" }), "effects: alphabetical order by default");

		// Drive the dialog opened by an action.
		auto drive = [&](QAction *action, auto &&steps) {
			bool done = false;
			QTimer::singleShot(0, [&]() {
				auto *dialog = qobject_cast<LevelOrderDialog *>(QApplication::activeModalWidget());
				check(dialog, "the action opens the dialog");
				if (!dialog) return;
				steps(*dialog);
				done = true;
			});
			action->trigger();
			return done;
		};
		auto levels = [](LevelOrderDialog &d) {
			QStringList out;
			auto *list = d.findChild<QListWidget *>("levels");
			for (int i = 0; i < list->count(); i++) out << list->item(i)->text();
			return out;
		};
		auto choose = [](LevelOrderDialog &d, const char *name) { d.findChild<QAction *>(name)->trigger(); };
		auto explored = [&](const char *variable) { return levelsIn(ExplorePlotter(view.exploreSpec(), data.get()).summary(), variable); };

		drive(explore_action, [&](LevelOrderDialog &d) {
			auto *combo = d.findChild<QComboBox *>("variable");
			auto *list = d.findChild<QListWidget *>("levels");
			check(combo->count() == 2 && combo->itemText(0) == "vowel" && combo->itemText(1) == "gender", "dialog: the variables of the plot");
			check(levels(d) == QStringList({ "i", "a", "u" }), "dialog: the order of the data");
			check(!d.findChild<QPushButton *>("up")->isEnabled() && d.findChild<QPushButton *>("down")->isEnabled(), "dialog: the first level can only go down");
			keep(d.grab().toImage(), "dialog");
			view.setActiveTab(AnalysisView::Page::Exploration);
			keep(view.grab().toImage(), "explore");
			d.findChild<QPushButton *>("down")->click();
			check(levels(d) == QStringList({ "a", "i", "u" }) && list->currentRow() == 1, "dialog: Down moves the level");
			check(explored("vowel") == QStringList({ "a", "i", "u" }), "dialog: the plot follows at once");
			choose(d, "median");
			check(levels(d) == QStringList({ "i", "u", "a" }) || levels(d) == QStringList({ "u", "i", "a" }), "dialog: median of Y");
			choose(d, "count");
			check(levels(d) == QStringList({ "i", "a", "u" }), "dialog: number of observations");
			choose(d, "alphabetical");
			check(levels(d) == QStringList({ "a", "i", "u" }), "dialog: alphabetical");
			choose(d, "reverse");
			check(levels(d) == QStringList({ "u", "i", "a" }), "dialog: reverse");
			d.reject();
		});
		check(explored("vowel") == QStringList({ "i", "a", "u" }) && !analysis->modified() && analysis->level_orders().empty(),
		      "Cancel restores the order, and nothing is to be saved");

		// The rows of ridgelines are ordered by the median of the variable that they show.
		{
			ExploreSpec ridges;
			ridges.type = T::Histogram;
			ridges.x = "F1";
			ridges.group = "vowel";
			ridges.hist_show = "ridges";
			view.setExploreSpec(ridges);
			drive(explore_action, [&](LevelOrderDialog &d) {
				check(d.findChild<QAction *>("median")->isEnabled(), "ridgelines: the median of X is available");
				choose(d, "median");
				check(levels(d).size() == 3 && levels(d).last() == "a", "ridgelines: median of X");
				d.reject();
			});
			view.setExploreSpec(spec);
		}

		drive(explore_action, [&](LevelOrderDialog &d) {
			auto *list = d.findChild<QListWidget *>("levels");
			list->model()->moveRow(QModelIndex(), 2, QModelIndex(), 0);   // as when the level is dragged
			check(d.orders().value("vowel") == QStringList({ "u", "i", "a" }), "dialog: a level is dragged");
			d.findChild<QComboBox *>("variable")->setCurrentIndex(1);
			choose(d, "reverse");
			d.accept();
		});
		check(explored("vowel") == QStringList({ "u", "i", "a" }) && explored("gender") == QStringList({ "f", "m" }), "OK keeps the orders");
		check(analysis->modified() && analysis->level_orders().size() == 2, "the orders are to be saved");

		view.setActiveTab(AnalysisView::Page::Effects);
		keep(view.grab().toImage(), "effects");
		const auto &table = view.modelPlotSummary(effects.kind);
		check(levelsIn(table, "vowel") == QStringList({ "u", "i", "a" }) && levelsIn(table, "gender") == QStringList({ "f", "m" }),
		      "the Effects tab has the same orders");
		check(fits() == fits_before && fits_before.size() == 6, "effects: each level keeps its prediction");
		check(std::equal(coefficients.begin(), coefficients.end(), analysis->model(0).beta.begin()), "the model is the same");

		// A new plot type keeps the order.
		{
			auto other = view.exploreSpec();
			check(other.order.value("vowel") == QStringList({ "u", "i", "a" }), "the order belongs to the variable, not to the type of plot");
		}

		// Copy as script.
		for (auto page : { AnalysisView::Page::Exploration, AnalysisView::Page::Effects })
		{
			const QString script = view.plotScript(page);
			check(script.contains("order = {\"gender\": [\"f\", \"m\"], \"vowel\": [\"u\", \"i\", \"a\"]}"), "Copy as script: the orders");
			const bool ran = run(rt, script);
			const auto expected = page == AnalysisView::Page::Effects ? view.modelPlotSummary(effects.kind)
			                                                          : ExplorePlotter(view.exploreSpec(), data.get()).summary();
			check(ran && same(g_viewed.summary, expected), "Copy as script: the same plot" + g_error);
		}

		// Save and reload.
		const QString file = temp.filePath("orders.phon-analysis");
		analysis->write_recovery_copy(String(file.toUtf8().constData()));
		auto reloaded = Handle<Analysis>::make(nullptr, String(file.toUtf8().constData()));
		reloaded->open();
		check(fromAnalysis(reloaded->level_orders()) == fromAnalysis(analysis->level_orders()), "the orders are saved with the analysis");
		AnalysisView second(reloaded);
		check(second.exploreSpec().order == view.exploreSpec().order, "... and used when it is opened again");

		// Curves per speaker, one per level of a random effect, and the default order again.
		effects.by.clear();
		effects.re_form = "speaker";
		effects.levels = { "sp1", "sp2", "sp10" };
		effects.order = { { "speaker", { "sp10", "sp2" } } };
		check(view.setModelPlotSpec(0, effects).isEmpty()
		      && levelsIn(view.modelPlotSummary(effects.kind), "speaker") == QStringList({ "sp10", "sp2", "sp1" }), "effects: the levels of a random effect");
		drive(effects_action, [&](LevelOrderDialog &d) {
			d.findChild<QComboBox *>("variable")->setCurrentText("speaker");
			check(levels(d).size() == 12 && levels(d).first() == "sp10", "dialog: all the levels of the random effect (" + levels(d).join(' ').toStdString() + ")");
			choose(d, "default");
			check(!d.orders().contains("speaker"), "dialog: default order");
			d.accept();
		});
		check(levelsIn(view.modelPlotSummary(effects.kind), "vowel") == QStringList({ "a", "i", "u" }), "effects: the default order is back");
	}

	// ── Scripts ──────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		const QString path = temp.filePath("data.csv");
		auto plot = [&](const QString &options) {
			return run(rt, QStringLiteral("var data = get_dataset(\"%1\")\nview(plot(\"F1 ~ vowel\", data, \"boxplot\", %2))\n").arg(path, options));
		};
		check(plot("order = {\"vowel\": [\"a\", \"u\"]}") && levelsIn(g_viewed.summary, "vowel") == QStringList({ "a", "u", "i" }),
		      "script: the levels that are left out come last");
		check(plot("order = {\"vowel\": [\"y\", \"u\"]}") && levelsIn(g_viewed.summary, "vowel") == QStringList({ "u", "i", "a" }),
		      "script: a level that the data does not have is ignored");
		auto refused = [&](const char *options, const char *message, const char *what) {
			check(!plot(options) && g_error.find(message) != std::string::npos, std::string("script: ") + what + ": " + g_error);
		};
		refused("order = {\"vowels\": [\"a\"]}", "no column \"vowels\"", "unknown column");
		refused("order = {\"vowel\": [\"A\", \"U\"]}", "none of the levels", "no level of the data");
		refused("order = {\"vowel\": [\"a\", \"a\"]}", "several times", "a level given twice");
		refused("order = [\"a\", \"u\"]", "expected a Table", "not a table");
	}

	std::printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
