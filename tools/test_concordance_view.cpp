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
 * Purpose: offscreen test of the commands of the concordance view on a concordance in long layout: a subset of the    *
 * rows that a filter shows (sorted or not), a column of 0s and 1s, removing a match and undoing it, and the switch to *
 * the wide layout, columns added by a script (Transform > Columns from a script) and the Script section of the query  *
 * editors. The dialogs are accepted by the test. See also tools/test_concordance_rows.cpp.                            *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_concordance_view [image of the subset to write]                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include <QAction>
#include <QApplication>
#include <QHeaderView>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QTableView>
#include <QTimer>
#include <QToolButton>

#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script_events.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/conc/concordance_view.hpp>
#include <phon/gui/conc/import_columns_dialog.hpp>
#include <phon/gui/conc/query_editor_kit.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/semitone_dialog.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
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
	  << "        name = \"words\"\n        xmin = 0\n        xmax = " << end
	  << "\n        intervals: size = " << count << "\n";
	for (int i = 0; i < count; i++) {
		f << "        intervals [" << i + 1 << "]:\n            xmin = " << i * 0.1 << "\n            xmax = "
		  << (i + 1) * 0.1 << "\n            text = \"w" << i + 1 << "\"\n";
	}
}

// Accept the next input dialog with `text`.
static void answer(const QString &text)
{
	QTimer::singleShot(0, [text]() {
		auto *dlg = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
		if (!dlg) {
			std::printf("no input dialog\n");
			std::exit(1);
		}
		dlg->setTextValue(text);
		dlg->accept();
	});
}

// Trigger the action of the view whose text (without mnemonics) starts with `text`.
static void trigger(QWidget &view, const QString &text)
{
	for (auto *action : view.findChildren<QAction *>())
	{
		if (!action->text().remove(QLatin1Char('&')).startsWith(text)) continue;
		if (action->isCheckable()) action->toggle();
		else action->trigger();
		return;
	}
	std::printf("no action \"%s\"\n", text.toUtf8().constData());
	std::exit(1);
}

static FilterRule rule(int column, FilterOp op, const char *value)
{
	FilterRule r;
	r.column = column;
	r.op = op;
	r.value = QString::fromUtf8(value);
	return r;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);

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
	initialize_script_events(rt); // add_columns(), get_next()

	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_concordance_view");
	if (!filesystem::exists(dir)) filesystem::create_directory(dir);
	String path = filesystem::join(dir, "words.TextGrid");
	write_textgrid(path, 4);
	Array<Handle<Annotation>> annotations;
	annotations.append(Handle<Annotation>::make(nullptr, path));

	Constraint c;
	c.op = Constraint::Operator::Matches;
	c.relation = Constraint::Relation::None;
	c.layer_index = 0;
	c.target = "^w";
	auto query = Handle<Query>::make(nullptr, String());
	query->add_constraint(c, false);
	query->set_selection(annotations);
	auto conc = query->execute();

	// Four matches of three points, with made-up values: 101, 102, 103, 201, ...
	for (intptr_t i = 0; i < conc->match_count(); i++) {
		for (int p = 1; p <= 3; p++) conc->get_match(i).measurements.push_back(100.0 * double(i + 1) + p);
	}
	conc->set_pitch_meta(false, 100, false);
	conc->set_measurement_info({ 10, 50, 90 }, false);
	conc->set_layout(Concordance::Layout::Long);
	conc->rebuild_extra_headers();

	ConcordanceView view(conc);
	view.resize(1200, 600);
	view.show();
	auto *table = view.dataTableView();
	auto *proxy = qobject_cast<DataFilterProxyModel *>(table->model());
	Handle<Concordance> created;
	QObject::connect(&view, &ConcordanceView::concordanceCreated, [&](Handle<Concordance> result) { created = result; });
	check(proxy && proxy->rowCount() == 12, "12 rows");
	if (!proxy) return 1;

	// ── Subset of the rows shown ─────────────────────────────────────────────────────

	// 202 to 302: the first match has no row left, the second and the third have two.
	const int f0 = int(conc->find_column("F0"));
	proxy->addRule(rule(f0, FilterOp::Ge, "202"));
	proxy->addRule(rule(f0, FilterOp::Le, "302"));
	proxy->setFilterEnabled(true);
	check(proxy->rowCount() == 4, "the filter shows 4 rows");
	auto is_subset = [&]() {
		const double expected[] = { 202, 203, 301, 302 };
		if (!created || created->row_count() != 4 || created->match_count() != 2) return false;
		for (int i = 0; i < 4; i++) {
			if (number(*created, i, "F0") != expected[i]) return false;
		}
		return true;
	};
	answer("part");
	trigger(view, "Subset");
	check(is_subset(), "Subset keeps the rows shown");
	table->sortByColumn(f0, Qt::DescendingOrder);
	created = {};
	answer("part 2");
	trigger(view, "Subset");
	check(is_subset(), "Subset of a sorted table keeps the same rows, in the order of the concordance");
	table->sortByColumn(-1, Qt::AscendingOrder);

	// ── A column of 0s and 1s ────────────────────────────────────────────────────────

	answer("shown");
	QMetaObject::invokeMethod(view.findChild<FilterBar *>(), "addBooleanColumnRequested");
	auto flagged = [&]() {
		if (conc->find_column("shown") < 0) return false;
		for (intptr_t i = 0; i < conc->row_count(); i++)
		{
			double x = number(*conc, i, "F0");
			if (number(*conc, i, "shown") != (x >= 202 && x <= 302 ? 1.0 : 0.0)) return false;
		}
		return true;
	};
	check(flagged(), "Add as a column marks the rows shown");
	view.undo();
	check(conc->find_column("shown") < 0, "undo removes the column");
	view.redo();
	check(flagged(), "redo puts it back");

	// ── The cells repeated from one point to the next ────────────────────────────────

	proxy->clearRules();
	check(proxy->rowCount() == 12, "12 rows without the filter");
	auto *model = view.concModel();
	auto match_level = [&](const char *name) {
		return model->index(0, int(conc->find_column(String(name)))).data(ConcordanceModel::MatchLevelRole).toBool();
	};
	check(match_level("Target") && !match_level("shown"), "a column that differs between the points is shown on every row");

	// ── Removing a match ─────────────────────────────────────────────────────────────

	table->selectRow(4); // a point of the second match
	QMetaObject::invokeMethod(&view, "onDeleteRows");
	check(conc->match_count() == 3 && conc->row_count() == 9 && flagged(), "removing a match leaves the column aligned");
	view.undo();
	check(conc->match_count() == 4 && conc->row_count() == 12 && flagged(), "undo restores the match and its values");

	// ── Wide layout ──────────────────────────────────────────────────────────────────

	trigger(view, "Long format");
	check(table->model()->rowCount() == 4 && number(*conc, 1, "shown(10%)") == 0 && number(*conc, 1, "shown(50%)") == 1,
	      "wide layout: one column per point");
	trigger(view, "Long format");
	check(table->model()->rowCount() == 12 && flagged(), "back to the long layout");

	// ── Filter rules follow their columns ────────────────────────────────────────────

	auto *missing = view.findChild<QLabel *>("missingFilterColumns");
	auto rule_on = [&](int i, const char *name) {
		return i < proxy->ruleCount() && proxy->rules()[i].column == int(conc->find_column(String(name)));
	};
	auto saved_on = [&](std::initializer_list<const char *> names) {
		auto &rules = conc->filter_rules();
		if (rules.size() != intptr_t(names.size())) return false;
		intptr_t i = 0;
		for (auto *name : names) {
			if (rules[i++].column != String(name)) return false;
		}
		return true;
	};
	auto column = [&](const char *name) { return int(conc->find_column(String(name))); };

	// F0 is a column of the long layout only, Start time is in both.
	proxy->addRule(rule(column("F0"), FilterOp::Ge, "202"));
	proxy->addRule(rule(column("Start time"), FilterOp::Ne, "0.2"));
	proxy->addRule(rule(column("F0"), FilterOp::Le, "402"));
	const int long_rows = proxy->rowCount();
	check(long_rows == 4 && missing && missing->isHidden(), "202 to 402 without the third match: 4 rows");
	trigger(view, "Long format");
	check(proxy->ruleCount() == 1 && rule_on(0, "Start time") && proxy->rowCount() == 3,
	      "wide layout: the rules on F0 are set aside, the rule on Start time stays");
	check(missing && !missing->isHidden() && missing->text().endsWith("F0"), "the filter bar names the missing column");
	check(saved_on({ "F0", "Start time", "F0" }), "the concordance keeps all the rules");
	{
		ConcordanceView other(conc);
		auto *other_proxy = qobject_cast<DataFilterProxyModel *>(other.dataTableView()->model());
		auto *label = other.findChild<QLabel *>("missingFilterColumns");
		check(other_proxy->ruleCount() == 1 && other_proxy->rowCount() == 3 && label && !label->isHidden(),
		      "a view opened in wide layout sets the same rules aside");
	}
	if (argc > 2)
	{
		trigger(view, "Filter");
		app.processEvents();
		view.grab().save(QString::fromUtf8(argv[2]));
	}

	// A rule on a column of the wide layout, added meanwhile.
	proxy->addRule(rule(column("F0(90%)"), FilterOp::Ge, "203"));
	check(proxy->rowCount() == 2, "two matches in wide layout");
	trigger(view, "Long format");
	check(proxy->ruleCount() == 3 && rule_on(0, "F0") && rule_on(1, "Start time") && rule_on(2, "F0")
	      && proxy->rowCount() == long_rows, "long layout: the rules on F0 are back in their place");
	check(missing->text().endsWith("F0(90%)"), "the rule on F0(90%) is set aside");
	proxy->removeRule(2);
	proxy->removeRule(0);

	// Columns inserted before or after the column of a rule.
	proxy->addRule(rule(column("shown"), FilterOp::Eq, "1"));
	const int before = proxy->rowCount();
	const int old_column = column("shown");
	conc->set_has_semitones(true);
	Project::updated(); // as a script does
	check(column("shown") == old_column + 1 && rule_on(0, "Start time") && rule_on(1, "shown") && proxy->rowCount() == before,
	      "a new column before the column of a rule");

	view.concModel()->setHeaderData(column("shown"), Qt::Horizontal, "kept", Qt::EditRole);
	check(rule_on(1, "kept") && proxy->rowCount() == before && saved_on({ "Start time", "kept", "F0(90%)" }),
	      "a renamed column keeps its rule");

	answer("flag");
	QMetaObject::invokeMethod(view.findChild<FilterBar *>(), "addBooleanColumnRequested");
	proxy->addRule(rule(column("flag"), FilterOp::Eq, "0"));
	check(proxy->rowCount() == 0, "a rule on an added column");
	view.undo();
	check(column("flag") < 0 && proxy->ruleCount() == 2 && proxy->rowCount() == before, "undo sets the rule aside");
	view.redo();
	check(proxy->ruleCount() == 3 && rule_on(2, "flag") && proxy->rowCount() == 0, "redo puts it back");

	trigger(view, "Clear");
	check(proxy->ruleCount() == 0 && missing->isHidden() && conc->filter_rules().empty() && proxy->rowCount() == 12,
	      "Clear removes all the rules, those set aside included");

	// Pitch in semitones, with the same reference for all: in long format, a value for each point.
	{
		QTimer::singleShot(0, []() {
			auto *dlg = qobject_cast<SemitoneDialog *>(QApplication::activeModalWidget());
			if (!dlg) std::exit(1);
			dlg->accept();
		});
		trigger(view, "Convert to semitones");
		bool same = column("F0_st") >= 0;
		for (intptr_t i = 0; same && i < conc->row_count(); i++)
			same = std::abs(number(*conc, i, "F0_st") - 12 * std::log2(number(*conc, i, "F0") / 100)) < 1e-9;
		check(same, "Convert to semitones, at each point");
		view.undo();
		check(column("F0_st") < 0, "undo removes the column");
	}

	// The header menu of a column of codes made of digits, and that of a measurement.
	{
		std::vector<String> codes;
		for (intptr_t i = 0; i < conc->row_count(); i++) codes.push_back(String("0412"));
		conc->add_text_column(String("Code"), codes);
		view.addScriptColumns(1);
		auto entries = [&](const char *name) {
			auto *header = table->horizontalHeader();
			table->scrollTo(table->model()->index(0, column(name)));
			QStringList texts;
			QTimer::singleShot(0, [&texts]() {
				auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
				if (!menu) std::exit(1);
				for (auto *action : menu->actions()) texts << action->text();
				menu->close();
			});
			emit header->customContextMenuRequested(QPoint(header->sectionViewportPosition(column(name)) + 5, 5));
			return texts;
		};
		check(entries("Code").contains("Apply coding protocol...") && entries("Code").contains("Recode values..."),
		      "codes made of digits can be recoded, or split by a protocol");
		check(!entries("F0").contains("Apply coding protocol..."), "a measurement cannot");
		view.undo();
	}

	// Columns from a script: the menu entry asks for the script, which the main window runs (run_concordance_script);
	// the view then shows the columns that it added, and they can be undone.
	{
		bool has_action = false;
		for (auto *action : view.findChildren<QAction *>()) {
			if (action->text().remove(QLatin1Char('&')).startsWith("Columns from a script")) has_action = true;
		}
		check(has_action, "Transform > Columns from a script");

		String script = filesystem::join(dir, "next.phon");
		std::ofstream(script.data()) << "add_columns(concordance, [\"Next\"], function(m)\n"
		                                "\tvar e = get_next(m.target)\n\tif e then\n\t\treturn e.text\n\tend\n\treturn null\nend)\n";
		auto before = conc->aux_stored_count();
		run_concordance_script(rt, script, conc);
		view.addScriptColumns(int(conc->aux_stored_count() - before));
		check(column("Next") >= 0 && conc->get_cell(0, column("Next")) == String("w2"), "the column added by the script");
		view.undo();
		check(column("Next") < 0, "undo removes it");
		view.redo();
		check(column("Next") >= 0, "redo puts it back");

		String bad = filesystem::join(dir, "bad.phon");
		std::ofstream(bad.data()) << "add_columns(concordance, [\"A\"], m -> 1)\nadd_columns(concordance, [\"B\"], m -> m.nothing)\n";
		bool failed = false;
		try { run_concordance_script(rt, bad, conc); }
		catch (RuntimeError &) { failed = true; }
		check(failed && column("A") < 0 && column("B") < 0 && column("Next") >= 0, "a script that fails adds no column");

		// The Script section of the query editors shows the script of a query and gives it back.
		auto source = Handle<Query>::make(nullptr, String());
		source->set_script_path(script);
		QueryScriptSection section;
		section.load(*source);
		auto target = Handle<Query>::make(nullptr, String());
		check(section.validate(nullptr), "an existing script is valid");
		section.store(*target);
		check(target->script_path() == script, "the section gives the script back");
		section.load(*Handle<Query>::make(nullptr, String()));
		section.store(*target);
		check(target->script_path().empty(), "an empty field removes the script");
	}

	{
		// Import of columns from a workbook with several sheets, then from a text file.
		Constraint whole = c;
		whole.target = "^w.*";
		auto word_query = Handle<Query>::make(nullptr, String());
		word_query->add_constraint(whole, false);
		word_query->set_selection(annotations);
		auto words = word_query->execute();
		ImportColumnsDialog dialog(words, ColumnImportMode::Lookup);
		dialog.show();
		auto *path_edit = dialog.findChild<QLineEdit *>("path");
		auto *sheets = dialog.findChild<QComboBox *>("sheet");
		auto *columns = dialog.findChild<QListWidget *>("columns");
		auto *status = dialog.findChild<QLabel *>("status");
		check(path_edit && sheets && columns && status && !sheets->isVisible(), "import columns: no sheet for a text file");
		auto open_file = [&](const QString &file) {
			path_edit->setText(file);
			emit path_edit->editingFinished();
		};
		open_file(QStringLiteral(TEST_DATA_DIR) + "/xlsx/sheets.xlsx");
		check(sheets->isVisible() && sheets->count() == 3 && sheets->currentText() == "Speakers" && sheets->itemText(2) == "Old (hidden)",
		      "import columns: the sheets of the workbook");
		sheets->setCurrentIndex(1);
		check(columns->count() == 3 && columns->item(1)->text() == "Freq" && status->text().contains("4 of 4 rows") &&
		      status->text().contains("B5"), "import columns: another sheet is read, with its notes");
		app.processEvents();
		if (qEnvironmentVariableIsSet("PHON_TEST_IMAGES")) dialog.grab().save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/import.png");
		dialog.accept();
		check(dialog.importedColumnCount() == 2 && words->get_cell(1, words->find_column("Freq")) == "2.25" &&
		      words->get_unit(words->find_column("Freq")) == "log" && words->get_cell(0, words->find_column("Code")) == "01",
		      "import columns: values, unit, and codes that are texts");

		ImportColumnsDialog other(words, ColumnImportMode::Lookup);
		other.show();
		auto *other_path = other.findChild<QLineEdit *>("path");
		String csv = filesystem::join(dir, "freq.csv");
		std::ofstream(csv.data()) << "Word;Freq\nw1;7\n";
		other_path->setText(QStringLiteral(TEST_DATA_DIR) + "/xlsx/sheets.xlsx");
		emit other_path->editingFinished();
		other_path->setText(QString::fromUtf8(csv.data()));
		emit other_path->editingFinished();
		auto *list = other.findChild<QListWidget *>("columns");
		check(!other.findChild<QComboBox *>("sheet")->isVisible() && list->count() == 2 && list->item(1)->text() == "Freq (CSV)",
		      "import columns: a text file after a workbook");
	}

	// The export button: a click uses the default format, and the menu of its arrow has both, starting with the default one.
	{
		ConcordanceView part(created);
		part.resize(1200, 300);
		part.show();
		QToolButton *button = nullptr;
		for (auto *b : part.findChildren<QToolButton *>())
			if (b->text() == "Export data table") button = b;
		check(button && button->menu() && button->popupMode() == QToolButton::MenuButtonPopup, "the export button has an arrow");
		auto first_format = [&] {
			emit button->menu()->aboutToShow();
			check(button->menu()->actions().size() == 2, "the menu has two formats");
			return button->menu()->actions()[0]->text();
		};
		// Answer the dialogs of the export: file, options (separator and units), then the question about the project.
		auto front = [](auto next) { QTimer::singleShot(0, [next]() { next(QApplication::activeModalWidget()); }); };
		auto answer = [&](const QString &file, const QString &filter) {
			front([=](QWidget *w) {
				auto *files = qobject_cast<QFileDialog *>(w);
				check(files && files->nameFilters().value(0).contains(filter), "export: the dialog starts with " + filter.toStdString());
				if (!files) std::exit(1);
				front([=](QWidget *w) {
					auto question = [](QWidget *w) {
						auto *box = qobject_cast<QMessageBox *>(w);
						check(box, "the user is asked whether to add the file");
						if (!box) std::exit(1);
						box->button(QMessageBox::No)->click();
					};
					// There may be no options for a workbook.
					if (qobject_cast<QMessageBox *>(w)) return question(w);
					front(question);
					qobject_cast<QDialog *>(w)->accept();
				});
				files->selectFile(file);
				static_cast<QDialog *>(files)->accept();
			});
		};
		const QString base = QString::fromUtf8(dir.data());
		check(first_format().startsWith("Excel"), "XLSX comes first by default");
		answer(base + "/click", "*.xlsx");
		button->click();
		check(QFileInfo::exists(base + "/click.xlsx"), "a click exports in XLSX");
		answer(base + "/menu", "*.csv");
		button->menu()->actions()[1]->trigger();
		check(QFileInfo::exists(base + "/menu.csv"), "the menu exports in CSV");
		Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("csv"));
		check(first_format().startsWith("CSV"), "CSV comes first if it is the default format");
		answer(base + "/click2", "*.csv");
		button->click();
		check(QFileInfo::exists(base + "/click2.csv"), "a click exports in CSV");
		Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("xlsx"));
	}

	if (argc > 1)
	{
		ConcordanceView part(created);
		part.resize(1200, 300);
		part.show();
		app.processEvents();
		part.grab().save(QString::fromUtf8(argv[1]));
	}

	if (g_failures > 0) {
		std::printf("\n%d check(s) FAILED\n", g_failures);
		return 1;
	}
	std::printf("\nall checks passed\n");
	return 0;
}
