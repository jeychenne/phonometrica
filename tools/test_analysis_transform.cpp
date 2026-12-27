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
 * Created: 27/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: offscreen test of the command "Transform..." of the list of variables of an analysis, in the main window:  *
 *          the variable is added to the source (a dataset, a concordance) and to the list, the formula and the        *
 *          choices of the Explore tab are kept, the open tab of the source displays the column and can undo it, and   *
 *          the list follows. Also the text and LaTeX summaries, which have the tests of the terms under the same       *
 *          conditions as the report. Optional arguments: files for a picture of the analysis and for a LaTeX summary.  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/definitions.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/conc/concordance_view.hpp>
#include <phon/gui/dataset_view.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/transform_dialog.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	std::fflush(stdout);
	if (!condition) g_failures++;
}

[[noreturn]] static void fail(const char *what)
{
	std::printf("FAILED: %s\n", what);
	std::fflush(stdout);
	std::_Exit(1);
}

static String str(const QString &s) { return String(s.toUtf8().constData()); }

static void trigger(QWidget &view, const QString &text)
{
	for (auto *action : view.findChildren<QAction *>())
		if (action->text() == text) { action->trigger(); return; }
	fail("action not found");
}

static QListWidgetItem *variable(QListWidget *list, const QString &name)
{
	auto items = list->findItems(name, Qt::MatchExactly);
	return items.isEmpty() ? nullptr : items.first();
}

// Whether the menu of a variable has the command "Transform..."; if `formula` is given, choose it, enter the formula and
// the name of the new column, and accept (or cancel).
static bool transform(QListWidget *list, const QString &name, const QString &formula = {}, const QString &column = {},
                      bool accept = true)
{
	auto *item = variable(list, name);
	if (!item) fail("variable not in the list");
	list->scrollToItem(item);
	bool found = false;
	QTimer::singleShot(0, [&]() {
		auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) fail("no menu");
		for (auto *action : menu->actions())
		{
			if (action->text() != QLatin1String("Transform...")) continue;
			found = true;
			if (formula.isEmpty()) break;
			QTimer::singleShot(0, [&]() {
				auto *dlg = qobject_cast<TransformDialog *>(QApplication::activeModalWidget());
				if (!dlg) fail("no transform dialog");
				auto edits = dlg->findChildren<QLineEdit *>();
				edits[0]->setText(formula);
				check(!dlg->newColumnName().isEmpty(), "the dialog suggests a name for " + formula.toStdString());
				check(dlg->boundColumns().size() == 1, "x is the variable");
				edits[1]->setText(column);
				if (accept) dlg->accept(); else dlg->reject();
			});
			menu->setActiveAction(action);
			QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
			QApplication::sendEvent(menu, &press);
			return;
		}
		menu->close();
	});
	emit list->customContextMenuRequested(list->visualItemRect(item).center());
	QApplication::processEvents();
	return found;
}

static QListWidget *variables(AnalysisView *view)
{
	for (auto *list : view->findChildren<QListWidget *>())
		if (!list->property("modelList").toBool() && list->contextMenuPolicy() == Qt::CustomContextMenu) return list;
	fail("no list of variables");
}

static QLineEdit *formulaField(AnalysisView *view)
{
	for (auto *edit : view->findChildren<QLineEdit *>())
		if (edit->placeholderText().contains(QLatin1Char('~'))) return edit;
	fail("no formula field");
}

// The checks common to the two types of sources. `numeric` and `text` are columns of the source.
static AnalysisView *checkSource(MainWindow &window, View *source_view, DataTable &table, const QString &numeric,
                                 const QString &text)
{
	const std::string kind = table.is<Dataset>() ? "dataset: " : "concordance: ";
	trigger(*source_view, QStringLiteral("Analyze"));
	QApplication::processEvents();
	AnalysisView *view = nullptr;
	for (auto *v : window.findChildren<AnalysisView *>())
		if (v->analysis()->data() == &table) view = v;
	if (!view) fail("no analysis");
	view->setActiveTab(AnalysisView::Page::Exploration);
	auto *list = variables(view);
	auto *formula = formulaField(view);
	formula->setText(QStringLiteral("%1 ~ 1").arg(numeric));
	ExploreSpec spec;
	spec.type = ExplorePlotType::Histogram;
	spec.x = numeric;
	view->setExploreSpec(spec);

	const auto count = table.column_count();
	check(!transform(list, text), kind + "no transformation of a text variable");
	check(transform(list, numeric, "log(x)", "cancelled", false) && table.column_count() == count, kind + "cancelled: no column");
	check(!source_view->canUndo(), kind + "... and nothing to undo");
	check(transform(list, numeric, "log(x)", "log_v"), kind + "the menu of a numeric variable has Transform...");
	const auto src = table.find_column(str(numeric)), col = table.find_column("log_v");
	check(table.column_count() == count + 1 && col >= 0, kind + "the column is added to the source");
	bool same = col >= 0;
	for (intptr_t i = 0; same && i < table.row_count(); i++)
		same = std::abs(table.get_number(i, col) - std::log(table.get_number(i, src))) < 1e-9;
	check(same, kind + "... with the values of the formula");
	check(table.modified(), kind + "... which has unsaved changes");
	check(variable(list, "log_v") && list->count() == table.column_count(), kind + "the variable is in the list");
	check(list->currentItem() == variable(list, "log_v"), kind + "... and selected");
	check(transform(list, "log_v"), kind + "... as a numeric variable");
	check(formula->text() == QStringLiteral("%1 ~ 1").arg(numeric), kind + "the formula is kept");
	check(view->exploreSpec().x == numeric, kind + "the choices of the Explore tab are kept");

	// The tab of the source: the column is displayed, and undone from there; the analysis follows when it is shown.
	auto *table_view = source_view->dataTableView();
	check(table_view->model()->columnCount() == count + 1, kind + "the open tab of the source displays the column");
	check(source_view->canUndo(), kind + "... and can undo it");
	spec.x = "log_v";
	view->setExploreSpec(spec);
	source_view->undo();
	check(table.column_count() == count && table.find_column("log_v") < 0, kind + "undo removes the column");
	window.openDocument(QString::fromUtf8(table.path().data()));
	QApplication::processEvents();
	check(!view->isVisible(), kind + "(the tab of the source is in front)");
	source_view->redo();
	source_view->undo();
	for (QWidget *w = view; w; w = w->parentWidget())
		if (auto *tabs = qobject_cast<QTabWidget *>(w))
			for (int i = 0; i < tabs->count(); i++)
				if (tabs->widget(i)->isAncestorOf(view)) tabs->setCurrentIndex(i);
	QApplication::processEvents();
	check(view->isVisible() && !variable(list, "log_v"), kind + "the list of variables follows");
	check(view->exploreSpec().x.isEmpty(), kind + "the plot no longer uses the variable");
	source_view->redo();
	view->hide();
	view->show();
	check(variable(list, "log_v"), kind + "redo: the variable is back");

	// The analysis of a source whose response was transformed.
	formula->setText("log_v ~ 1");
	view->analysis()->fit("log_v ~ 1");
	check(view->analysis()->model(0).response_unit.transformed(), kind + "a model of the variable knows its original scale");
	return view;
}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: %s <folder std> <folder test/data> [picture [LaTeX file]]\n", argv[0]);
		return 2;
	}

	// Settings of its own (see test_api_index.cpp).
	QTemporaryDir home;
	QDir(home.path()).mkpath(QStringLiteral(".config"));
	QDir(home.path()).mkpath(QStringLiteral(".local/share"));
	qputenv("HOME", home.path().toLocal8Bit());
	qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral(".config")).toLocal8Bit());
	qputenv("XDG_DATA_HOME", home.filePath(QStringLiteral(".local/share")).toLocal8Bit());
	qputenv("PHON_GUI_SMOKE", "1");

	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");
	const QString scripts = QString::fromLocal8Bit(argv[1]);
	Settings::load_script = [scripts](const String &name) -> String {
		QFile file(QStringLiteral("%1/%2.phon").arg(scripts, QString::fromUtf8(name.data(), (int) name.size())));
		(void) file.open(QIODevice::ReadOnly);
		auto bytes = file.readAll();
		return String(bytes.constData(), bytes.size());
	};
	Runtime rt;
	rt.add_global("phon", Variant::make(Table()));
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));
	Settings::read();
	QDir().mkpath(QString::fromUtf8(filesystem::application_directory().data()));
	run_script(rt, initialize);
	run_script(rt, signal);
	Theme::instance().initialize(app);
	{
		MainWindow window(rt);
		Settings::post_initialize();
		window.postInitialize();
		window.show();
		auto *project = Project::get();

		// ── A dataset ──
		const QString csv = home.filePath("data.csv");
		QFile::copy(QDir(QString::fromLocal8Bit(argv[2])).filePath("sum_contrasts.csv"), csv);
		window.openDocument(csv);
		QApplication::processEvents();
		auto *ds_view = window.findChild<DatasetView *>();
		if (!ds_view) fail("no dataset view");
		auto &ds = dynamic_cast<Dataset &>(*ds_view->document());
		{
			// A positive variable, without a missing value in its logarithm.
			std::vector<double> v;
			for (intptr_t i = 0; i < ds.row_count(); i++) v.push_back(100.0 + double(i % 17));
			ds.add_numeric_column("dur", v);
			ds.set_unit(ds.column_count() - 1, "ms");
		}
		ds_view->refreshAfterChange();
		auto *view = checkSource(window, ds_view, ds, "dur", "vowel");

		// ── The two forms of the summary ──
		QString latex;   // of the last summary
		const QString tex_path = home.filePath("summary.tex");
		auto summary = [&](const char *formula, const char *family = "gaussian", bool bayes = false) {
			stats::PriorSpec priors;
			auto a = Handle<Analysis>::make(nullptr, view->analysis()->source());
			a->fit(formula, family, nullptr, bayes ? &priors : nullptr);
			AnalysisView other(a);
			for (auto *list : other.findChildren<QListWidget *>())
				if (list->property("modelList").toBool()) list->setCurrentRow(0);
			QFile::remove(tex_path);
			QTimer::singleShot(0, [&]() {
				auto *dlg = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
				if (!dlg) fail("no file dialog");
				dlg->selectFile(tex_path);
				static_cast<QDialog *>(dlg)->accept();
			});
			trigger(other, QString::fromUtf8("As LaTeX table…"));
			QFile tex(tex_path);
			if (!tex.open(QIODevice::ReadOnly)) fail("no LaTeX file");
			latex = QString::fromUtf8(tex.readAll());
			for (auto *edit : other.findChildren<QPlainTextEdit *>())
				if (edit->toPlainText().startsWith("Family:")) return edit->toPlainText();
			fail("no text summary");
		};
		const QString title = "Tests of the terms";
		QString text = summary("y ~ vowel * context");
		std::printf("%s\n", text.toUtf8().constData());
		check(text.contains(title + " (F tests)") && text.contains("vowel:context  "), "text: tests of the terms of a linear model");
		check(latex.contains("Term & df$_1$ & df$_2$ & $F$ & $p$ \\\\") && latex.contains("vowel:context & 2 & 420.00 & 9.086 & $<$\\,0.001 \\\\"),
		      "LaTeX: the same tests");
		text = summary("y ~ vowel * context + (1 | speaker)");
		check(latex.indexOf("Term & df") > 0 && latex.indexOf("Term & df") < latex.indexOf("Group & Variance"),
		      "LaTeX: mixed model, before the random effects");
		check(latex.contains("\\caption{y $\\sim$ vowel * context + (1 $|$ speaker)."), "LaTeX: the bar of a random effect in the caption");
		if (argc > 4) QFile::copy(tex_path, QString::fromLocal8Bit(argv[4]));
		std::printf("%s\n", text.toUtf8().constData());
		check(text.contains(title + " (F tests, Satterthwaite's") && text.indexOf(title) > text.indexOf("Fixed effects")
		      && text.indexOf(title) < text.indexOf("Random effects"), "text: mixed model, between the fixed and random effects");
		check(!summary("y ~ x").contains(title) && !latex.contains("Term & df"),
		      "text and LaTeX: no table for a single coefficient per term, as in the report");
		check(!summary("y ~ vowel * context", "gaussian", true).contains(title) && !latex.contains("Term & df"),
		      "text and LaTeX: no table for a Bayesian model");
		summary("context ~ vowel", "binomial");
		check(latex.contains("Term & df & $\\chi^2$ & $p$ \\\\"), "LaTeX: chi-square tests of a logistic model");

		if (argc > 3)
		{
			view->resize(1100, 700);
			view->grab().save(QString::fromLocal8Bit(argv[3]));
		}

		// ── A concordance ──
		const QString grid = home.filePath("words.TextGrid");
		{
			std::ofstream f(grid.toUtf8().constData());
			f << "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 1.2\ntiers? <exists>\nsize = 1\n"
			     "item []:\n    item [1]:\n        class = \"IntervalTier\"\n        name = \"words\"\n        xmin = 0\n"
			     "        xmax = 1.2\n        intervals: size = 12\n";
			for (int i = 0; i < 12; i++)
				f << "        intervals [" << i + 1 << "]:\n            xmin = " << i * 0.1 << "\n            xmax = "
				  << (i + 1) * 0.1 << "\n            text = \"w" << i + 1 << "\"\n";
		}
		project->import_file(str(grid));
		const QString conc_path = home.filePath("words.phon-conc");
		{
			Settings::reset_query();
			Constraint c;
			c.op = Constraint::Operator::Matches;
			c.relation = Constraint::Relation::None;
			c.layer_index = 0;
			c.target = "^w";
			Array<Handle<Annotation>> annotations;
			annotations.append(handle_cast<Annotation>(project->get(str(grid))));
			auto query = Handle<Query>::make(nullptr, String());
			query->add_constraint(c, false);
			query->set_selection(annotations);
			auto conc = query->execute();
			std::vector<double> v;
			std::vector<String> t;
			for (intptr_t i = 0; i < conc->row_count(); i++) { v.push_back(50.0 + i); t.push_back(i % 2 ? "a" : "b"); }
			conc->add_numeric_column("dur", v);
			conc->add_text_column("group", t);
			conc->set_path(str(conc_path), true);
			conc->save();
		}
		window.openDocument(conc_path);
		QApplication::processEvents();
		auto *conc_view = window.findChild<ConcordanceView *>();
		if (!conc_view) fail("no concordance view");
		checkSource(window, conc_view, dynamic_cast<DataTable &>(*conc_view->document()), "dur", "group");
	}

	std::printf(g_failures == 0 ? "analysis transform: all tests passed\n" : "analysis transform: tests FAILED\n");
	std::fflush(stdout);
	return g_failures == 0 ? 0 : 1;
}
