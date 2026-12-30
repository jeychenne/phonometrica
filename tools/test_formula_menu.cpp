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
 * Purpose: offscreen test of the commands of the list of columns of an analysis that change the formula when it has no*
 *          response: "Remove from formula" on the response leaves "~ a + b", or nothing if there are no terms left (it*
 *          used to leave "'' ~ a + b"), the other commands still apply to such a formula, and a new response can be set.*
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-110s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	std::fflush(stdout);
	if (!condition) g_failures++;
}

// Two numeric columns, one of them with a space in its name, and two text columns.
static QString write_data(const QString &dir)
{
	const QString path = dir + QStringLiteral("/formula.tsv");
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QString();
	QTextStream out(&f);
	out << "y\tvoice onset\tvowel\tspeaker\tx\n";
	for (int i = 0; i < 24; i++)
		out << 10 + (i * 7) % 5 << "\t" << 20 + (i * 5) % 7 << "\t" << (i % 2 ? "a" : "i") << "\ts" << i % 4 << "\t" << i % 6 << "\n";
	return path;
}

static QListWidgetItem *column(QListWidget *list, const QString &name)
{
	auto items = list->findItems(name, Qt::MatchExactly);
	return items.isEmpty() ? nullptr : items.first();
}

// Choose a command in the context menu of a column. False if the command is missing or greyed out.
static bool choose(QListWidget *list, const QString &name, const QString &command)
{
	auto *item = column(list, name);
	if (!item) return false;
	list->scrollToItem(item);
	bool chosen = false;
	QTimer::singleShot(0, [&]() {
		auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (auto *action : menu->actions())
		{
			if (action->text() != command || !action->isEnabled()) continue;
			chosen = true;
			menu->setActiveAction(action);
			QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
			QApplication::sendEvent(menu, &press);
			return;
		}
		menu->close();
	});
	emit list->customContextMenuRequested(list->visualItemRect(item).center());
	QApplication::processEvents();
	return chosen;
}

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

	QTemporaryDir tmp;
	const QString file = write_data(tmp.path());
	Handle<DataTable> data;
	if (!file.isEmpty())
	{
		auto *project = Project::get();
		String path = project->import_file(String(file.toUtf8().constData()));
		for (auto &ds : project->get_datasets())
			if (ds->path() == path) { ds->open(); data = Handle<DataTable>(ds.get()); }
	}
	if (!data)
	{
		std::fprintf(stderr, "cannot write or open the data\n");
		return 2;
	}

	auto analysis = Handle<Analysis>::make(nullptr, data);
	AnalysisView view(analysis);
	auto *formula = view.findChild<QLineEdit *>(QStringLiteral("fitFormula"));
	auto *fit = view.findChild<QPushButton *>(QStringLiteral("fitButton"));
	QListWidget *list = nullptr;
	for (auto *l : view.findChildren<QListWidget *>())
		if (column(l, QStringLiteral("vowel"))) list = l;
	check(formula && fit && list, "the formula, the button and the list of columns are found");
	if (!(formula && fit && list)) return 1;
	view.resize(1200, 800);
	view.show();
	QApplication::processEvents();

	const QString remove = QStringLiteral("Remove from formula"), response = QStringLiteral("Set as response");
	auto is = [&](const char *expected, const std::string &what) {
		const bool same = formula->text() == QString::fromUtf8(expected);
		check(same, what + ": \"" + expected + "\"");
		if (!same) std::printf("    formula: \"%s\"\n", formula->text().toUtf8().constData());
	};
	// The formula after the response `name` was removed from `before`.
	auto without_response = [&](const char *before, const QString &name, const char *after) {
		formula->setText(QString::fromUtf8(before));
		check(choose(list, name, remove), std::string("the response of \"") + before + "\" can be removed");
		is(after, "... which leaves the right-hand side");
	};

	without_response("y ~ vowel + x", "y", "~ vowel + x");
	without_response("y ~ vowel * x + (1 + x | speaker)", "y", "~ vowel * x + (1 + x | speaker)");
	without_response("y ~ vowel + s(x, by=vowel, k=5)", "y", "~ vowel + s(x, by=vowel, k=5)");
	without_response("y ~ 0 + vowel", "y", "~ 0 + vowel");
	without_response("y ~ 0", "y", "~ 0");
	without_response("y ~ vowel + offset(x)", "y", "~ vowel + offset(x)");
	without_response("y ~ 1 + offset(x)", "y", "~ 1 + offset(x)");
	without_response("'voice onset' ~ x", "voice onset", "~ x");

	// Without a response, the other commands still apply, to a formula with a random term too.
	formula->setText("y ~ vowel + x + (1 | speaker)");
	choose(list, "y", remove);
	check(!choose(list, "y", remove), "the column that was removed is no longer in the formula");
	check(choose(list, "x", remove), "a predictor can be removed from a formula without a response");
	is("~ vowel + (1 | speaker)", "... which keeps the other terms");
	check(choose(list, "voice onset", "Add as predictor"), "a predictor can be added");
	is("~ vowel + (1 | speaker) + 'voice onset'", "... at the end");
	check(choose(list, "speaker", remove), "a grouping factor can be removed");
	is("~ vowel + 'voice onset'", "... with its term");
	check(choose(list, "y", response), "a new response can be set");
	is("y ~ vowel + 'voice onset'", "... before the right-hand side");

	// Nothing left: an empty formula, in which the next column is the response, as in a new analysis.
	without_response("y ~ 1", "y", "");
	emit list->itemDoubleClicked(column(list, "x"));
	is("x ~ 1", "a double-click then sets the response");
	formula->setText("~ x");
	check(choose(list, "x", remove), "the only predictor of a formula without a response can be removed");
	is("", "... which leaves nothing");

	// A formula without a response is refused with an explanation.
	QString message;
	QTimer watch;
	watch.setInterval(20);
	QObject::connect(&watch, &QTimer::timeout, [&]() {
		if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) { message = box->text(); box->reject(); }
	});
	watch.start();
	formula->setText("y ~ vowel");
	choose(list, "y", remove);
	fit->click();
	watch.stop();
	check(message.contains("no response: write it before '~'") && analysis->model_count() == 0,
	      "fitting a formula without a response: the message says what is missing");

	std::printf("\n%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
	return g_failures ? 1 : 0;
}
