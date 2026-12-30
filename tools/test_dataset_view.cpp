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
 * Purpose: offscreen test of the filter rules of the dataset view: they stay on their columns when columns are added, *
 * deleted, moved, duplicated or renamed, by the view, its undo commands or a script, and a rule whose column is gone  *
 * is set aside. The dialogs are answered by the test. Also the choice of columns in two dialogs of the Transform menu.  *
 * See also tools/test_concordance_view.cpp.                                                                           *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_dataset_view [images of the filter bar and of the two dialogs to write]       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <string>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QFileDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>

#include <phon/runtime.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/csv_dialog.hpp>
#include <phon/gui/dataset_view.hpp>
#include <phon/gui/file_manager.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/outlier_dialog.hpp>
#include <phon/gui/semitone_dialog.hpp>
#include <phon/gui/vowel_normalization_dialog.hpp>
#include <phon/utils/xlsx.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// Call `answer` on the next dialog or menu of type T.
template<typename T, typename F>
static void whenOpen(F answer)
{
	QTimer::singleShot(0, [answer]() {
		QWidget *front = QApplication::activePopupWidget();
		if (!front) front = QApplication::activeModalWidget();
		auto *widget = qobject_cast<T *>(front);
		if (!widget) {
			std::printf("the expected dialog did not open\n");
			std::exit(1);
		}
		answer(widget);
	});
}

// Accept the next input dialog with `text`.
static void answerText(const QString &text)
{
	whenOpen<QInputDialog>([text](QInputDialog *dlg) {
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

static FilterRuleData savedRule(const char *column, const char *op, const char *value)
{
	FilterRuleData r;
	r.column = String(column);
	r.op = String(op);
	r.value = String(value);
	return r;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C"); // as the application does

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

	QTemporaryDir dir;
	const QString path = dir.filePath("tokens.csv");
	{
		std::ofstream f(path.toUtf8().constData());
		f << "word,vowel,F1,F2,speaker\n";
		for (int i = 1; i <= 6; i++)
			f << "w" << i << "," << (i % 2 ? "a" : "i") << "," << i * 100 << "," << i * 1000 << ",s" << (i + 1) / 2 << "\n";
	}
	auto ds = Handle<Dataset>::make(nullptr, String(path.toUtf8().constData()));
	ds->open();

	auto column = [&](const char *name) { return int(ds->find_column(String(name))); };
	auto saved_on = [&](std::initializer_list<const char *> names) {
		auto &rules = ds->filter_rules();
		if (rules.size() != intptr_t(names.size())) return false;
		intptr_t i = 0;
		for (auto *name : names) {
			if (rules[i++].column != String(name)) return false;
		}
		return true;
	};

	// ── A saved rule on a column that the dataset does not have ──────────────────────

	{
		// "w1" is in the first column: applied to it, the first rule would show one row.
		Array<FilterRuleData> rules;
		rules.append(savedRule("note", "==", "w1"));
		rules.append(savedRule("F1", ">=", "300"));
		ds->set_filter_rules(std::move(rules), true);
	}
	DatasetView view(ds);
	view.resize(1000, 500);
	view.show();
	auto *table = view.dataTableView();
	auto *proxy = qobject_cast<DataFilterProxyModel *>(table->model());
	auto *missing = view.findChild<QLabel *>("missingFilterColumns");
	if (!proxy || !missing) return 1;
	auto rule_on = [&](int i, const char *name) {
		return i < proxy->ruleCount() && proxy->rules()[i].column == column(name);
	};

	check(proxy->ruleCount() == 1 && rule_on(0, "F1") && proxy->rowCount() == 4, "the rule on an unknown column is not applied");
	check(!missing->isHidden() && missing->text().endsWith("note"), "the filter bar names the column");
	check(saved_on({ "note", "F1" }), "the dataset keeps the two rules");
	if (argc > 1)
	{
		app.processEvents();
		view.grab().save(QString::fromUtf8(argv[1]));
	}

	// Any change of the filter stores the rules again.
	view.findChild<FilterBar *>()->appendStrip();
	proxy->removeRule(1);
	check(saved_on({ "note", "F1" }), "they are kept when the filter changes");

	// A script adds the column.
	std::vector<String> notes;
	for (int i = 0; i < 6; i++) notes.push_back(String(i == 2 ? "w1" : "other"));
	ds->add_text_column(String("note"), notes);
	Project::updated();
	check(proxy->ruleCount() == 2 && rule_on(0, "note") && rule_on(1, "F1") && proxy->rowCount() == 1 && missing->isHidden(),
	      "the rule applies again once the column is there");
	proxy->removeRule(0);
	check(proxy->rowCount() == 4 && saved_on({ "F1" }), "one rule on F1: 4 rows");

	// ── Deleting columns ─────────────────────────────────────────────────────────────

	auto select_column = [&](const char *name) {
		table->clearSelection();
		for (int i = 0; i < table->model()->rowCount(); i++)
			table->selectionModel()->select(table->model()->index(i, column(name)), QItemSelectionModel::Select);
	};
	select_column("word");
	QMetaObject::invokeMethod(&view, "onDeleteColumns");
	check(column("word") < 0 && rule_on(0, "F1") && proxy->rowCount() == 4, "Delete columns, before the column of a rule");
	view.undo();
	check(column("word") == 0 && rule_on(0, "F1") && proxy->rowCount() == 4, "undo");
	view.redo();
	check(column("word") < 0 && rule_on(0, "F1") && proxy->rowCount() == 4, "redo");
	view.undo();

	select_column("F1");
	QMetaObject::invokeMethod(&view, "onDeleteColumns");
	check(column("F1") < 0 && proxy->ruleCount() == 0 && proxy->rowCount() == 6 && missing->text().endsWith("F1")
	      && !missing->isHidden() && saved_on({ "F1" }), "Delete columns on the column of a rule sets it aside");
	view.undo();
	check(rule_on(0, "F1") && proxy->rowCount() == 4 && missing->isHidden(), "undo puts it back");

	// The menu of a column header.
	auto delete_from_header = [&](const char *name) {
		auto *header = table->horizontalHeader();
		table->scrollTo(table->model()->index(0, column(name)));
		QPoint pos(header->sectionViewportPosition(column(name)) + 5, 5);
		whenOpen<QMenu>([](QMenu *menu) {
			for (auto *action : menu->actions())
			{
				if (!action->text().startsWith("Delete column")) continue;
				whenOpen<QMessageBox>([](QMessageBox *box) { box->button(QMessageBox::Yes)->click(); });
				action->trigger();
				menu->close();
				return;
			}
			std::printf("no Delete column in the menu\n");
			std::exit(1);
		});
		emit header->customContextMenuRequested(pos);
		app.processEvents();
	};
	delete_from_header("vowel");
	check(column("vowel") < 0 && rule_on(0, "F1") && proxy->rowCount() == 4, "Delete column in the header's menu, before the column of a rule");
	view.undo();
	check(column("vowel") == 1 && rule_on(0, "F1") && proxy->rowCount() == 4, "undo restores that column");
	delete_from_header("F1");
	check(column("F1") < 0 && proxy->ruleCount() == 0 && proxy->rowCount() == 6 && missing->text().endsWith("F1"),
	      "Delete column in the header's menu on the column of a rule sets it aside");
	view.undo();
	check(column("F1") == 2 && rule_on(0, "F1") && proxy->rowCount() == 4, "undo puts it back");

	// ── Moving, duplicating, renaming ────────────────────────────────────────────────

	answerText(QString::fromUtf8("1 — Before \"word\""));
	QMetaObject::invokeMethod(&view, "onMoveColumn", Q_ARG(int, column("F1")));
	check(column("F1") == 0 && rule_on(0, "F1") && proxy->rowCount() == 4, "the column of a rule moved to the left");
	answerText(QString::fromUtf8("5 — Before \"note\""));
	QMetaObject::invokeMethod(&view, "onMoveColumn", Q_ARG(int, column("word")));
	check(column("word") == 4 && column("F1") == 0 && rule_on(0, "F1") && proxy->rowCount() == 4, "another column moved");
	view.undo();
	view.undo();
	check(column("F1") == 2 && rule_on(0, "F1") && proxy->rowCount() == 4, "undo of the two moves");

	whenOpen<QDialog>([](QDialog *dlg) {
		dlg->findChild<QComboBox *>()->setCurrentIndex(0);
		dlg->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
	});
	QMetaObject::invokeMethod(&view, "onDuplicateColumn", Q_ARG(int, column("vowel")));
	check(column("F1") == 3 && rule_on(0, "F1") && proxy->rowCount() == 4, "a copy of a column inserted first");
	view.undo();
	check(column("F1") == 2 && rule_on(0, "F1") && proxy->rowCount() == 4, "undo of the copy");

	answerText("height");
	QMetaObject::invokeMethod(&view, "onRenameColumn", Q_ARG(int, column("F1")));
	check(rule_on(0, "height") && proxy->rowCount() == 4 && saved_on({ "height" }) && missing->isHidden(),
	      "a renamed column keeps its rule");
	view.undo();
	check(rule_on(0, "F1") && proxy->rowCount() == 4 && saved_on({ "F1" }), "undo of the new name");

	// ── An added column ──────────────────────────────────────────────────────────────

	answerText("shown");
	QMetaObject::invokeMethod(view.findChild<FilterBar *>(), "addBooleanColumnRequested");
	FilterRule shown;
	shown.column = column("shown");
	shown.op = FilterOp::Eq;
	shown.value = "0";
	proxy->addRule(shown);
	check(shown.column == 6 && proxy->rowCount() == 0, "a rule on an added column");
	view.undo();
	check(column("shown") < 0 && proxy->ruleCount() == 1 && proxy->rowCount() == 4 && saved_on({ "F1", "shown" }),
	      "undo of the new column sets its rule aside");
	view.redo();
	check(rule_on(1, "shown") && proxy->rowCount() == 0, "redo puts it back");
	view.undo();

	// ── Clear ────────────────────────────────────────────────────────────────────────

	check(!missing->isHidden(), "a rule is set aside");
	trigger(view, "Clear");
	check(proxy->ruleCount() == 0 && missing->isHidden() && ds->filter_rules().empty() && proxy->rowCount() == 6,
	      "Clear removes all the rules, those set aside included");

	// ── A cell that is edited, and pitch in semitones ────────────────────────────────

	{
		auto csv = dir.filePath("pitch.csv");
		std::ofstream(csv.toUtf8().constData()) << "word,F0,Sex,Speaker\na,150.123456789,F,s1\nb,300,F,s1\nc,200,M,s2\nd,100,M,s2\ne,,M,s2\n";
		auto pitch = Handle<Dataset>::make(nullptr, String(csv.toUtf8().constData()));
		pitch->open();
		DatasetView v(pitch);
		v.show();
		auto *model = v.dataTableView()->model();
		auto cell = [&](int row, const char *name) { return std::string(pitch->csv_cell(row, pitch->find_column(String(name))).data()); };
		check(model->setData(model->index(0, 1), "7") && cell(0, "F0") == "7", "a cell is edited");
		v.undo();
		check(cell(0, "F0") == "150.123456789", "undo gives back all the digits of the number");
		v.redo();
		check(cell(0, "F0") == "7", "redo");
		v.undo();
		model->setData(model->index(0, 0), "x");
		v.undo();
		check(cell(0, "word") == "a", "undo of a text");

		auto convert = [&](const char *kind) {
			whenOpen<SemitoneDialog>([kind](SemitoneDialog *dlg) {
				auto *combo = dlg->findChild<QComboBox *>("semitone_reference");
				combo->setCurrentIndex(combo->findText(QString::fromUtf8(kind), Qt::MatchStartsWith));
				dlg->accept();
			});
			trigger(v, "Convert to semitones");
		};
		auto st = [&](int row) { return pitch->get_number(row, pitch->find_column(String("F0_st"))); };
		auto near = [](double x, double y) { return std::abs(x - y) < 1e-9; };
		convert("Same frequency");
		check(near(st(1), 12 * std::log2(3)) && near(st(3), 0) && std::isnan(st(4)), "semitones relative to 100 Hz, for all");
		v.undo();
		check(pitch->find_column(String("F0_st")) < 0, "undo removes the column");
		convert("One frequency per group");
		check(near(st(1), 12) && near(st(2), 12), "women relative to 150 Hz and men to 100 Hz");
		v.undo();
		convert("Median");
		check(near(st(2), 12 * std::log2(200 / 150.0)) && near(st(3), 12 * std::log2(100 / 150.0)), "relative to the median of the speaker");
	}

	// ── Vowel normalization dialog ───────────────────────────────────────────────────

	{
		QStringList names { "duration", "F0", "F1(50%)", "F2(50%)", "B1(50%)", "F1_lob", "F3", "F2 [Hz]", "F10" };
		VowelNormalizationDialog dlg(names, { 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { "speaker" }, { 1 }, { { "s1", "s2" } });
		auto *columns = dlg.findChild<CheckableComboBox *>();
		auto *ok = dlg.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
		check(columns->checkedItems() == QStringList { "F1(50%)", "F2(50%)", "F3", "F2 [Hz]" } && ok->isEnabled()
		      && dlg.selectedFormantColumns() == QVector<int> { 5, 6, 9, 10 } && dlg.outputColumnNames().size() == 4,
		      "the formant columns are ticked at first");
		columns->checkAll(false);
		check(!ok->isEnabled() && dlg.outputColumnNames().isEmpty(), "no OK without a column");
		if (argc > 2) dlg.grab().save(QString::fromLocal8Bit(argv[2]));
		columns->setCheckedItems({ "duration" });
		check(ok->isEnabled() && dlg.selectedFormantColumns() == QVector<int> { 3 }, "OK with any column");
	}
	{
		VowelNormalizationDialog dlg({ "F1", "F2" }, { 3, 4 }, { "speaker", "vowel" }, { 1, 2 }, { { "s1", "s2" }, { "a", "i", "u" } });
		QComboBox *vowel = nullptr;
		for (auto *combo : dlg.findChildren<QComboBox *>())
			if (combo->findText("(none)") >= 0) vowel = combo;
		check(vowel && dlg.vowelColumn() == -1 && dlg.speakerColumn() == 1, "no vowel column at first");
		vowel->setCurrentText("vowel");
		check(dlg.vowelColumn() == 2 && dlg.labelI() == "i" && dlg.labelA() == "a", "vowel column and its point vowels");
		vowel->setCurrentIndex(0);
		check(dlg.vowelColumn() == -1 && dlg.labelI().isEmpty(), "no vowel column again");
	}

	// ── Warning about the speakers who lack some of the vowels ───────────────────────

	{
		const double na = std::nan("");
		std::vector<double> f1 { 300, 700, 320, 310, 710, 330, 305, 450, na };
		std::vector<double> f2 { 2300, 1200, 800, 2200, 1100, na, 2100, 1500, na };
		std::vector<std::string> speakers { "s2", "s2", "s2", "s10", "s10", "s10", "s3", "s3", "s4" };
		std::vector<std::string> vowels { "i", "a", "u", "i", "a", "u", "i", "", "a" };
		auto lines = [&](const std::vector<std::span<const double>> &formants, const std::vector<std::string> &v) {
			return QString::fromStdString(VowelNormalizer::missing_vowels_warning(formants, speakers, v)).split('\n').mid(1);
		};
		check(lines({ f1 }, vowels) == QStringList { "s3: a, u" }, "a speaker who lacks two vowels");
		check(lines({ f1, f2 }, vowels) == QStringList { "s10: u", "s3: a, u" }, "a vowel without F2 is missing too");
		check(VowelNormalizer::missing_vowels_warning({ f1, f2 }, speakers, {}).empty(), "no warning without a vowel column");
		std::vector<std::string> same(vowels.size(), "a");
		check(VowelNormalizer::missing_vowels_warning({ f1, f2 }, speakers, same).empty(), "no warning with the same vowels");

		std::vector<double> many(13, 500);
		std::vector<std::string> spk, vow;
		for (int i = 0; i < 13; i++) { spk.push_back("p" + std::to_string(std::max(i, 1))); vow.push_back(i == 0 ? "i" : "a"); }
		auto text = QString::fromStdString(VowelNormalizer::missing_vowels_warning({ many }, spk, vow)).split('\n');
		check(text.size() == 12 && text[1] == "p2: i" && text.last() == "... and 1 more speaker", "ten speakers at most");
	}

	// ── Exported tables join the project if the user wants ────────────────────────────

	{
		auto *project = Project::get();
		auto in_project = [&](const QString &file) {
			auto doc = project->get(String(file.toUtf8().constData()));
			return doc && doc->is<Dataset>() ? handle_cast<Dataset>(doc) : Handle<Dataset>();
		};
		auto write = [&](const QString &file, const char *text) {
			std::ofstream f(file.toUtf8().constData());
			f << text;
		};
		auto saved = [](const QString &file) { MainWindow::addSavedFile(String(file.toUtf8().constData())); };

		const QString exported = dir.filePath("exported.csv");
		auto source = Handle<Dataset>::make(nullptr, String(path.toUtf8().constData()));
		DatasetView view(source);
		auto export_to = [&view](const QString &file, QMessageBox::StandardButton answer) {
			whenOpen<QFileDialog>([file, answer](QFileDialog *dlg) {
				whenOpen<QMessageBox>([answer](QMessageBox *box) {
					auto *button = box->button(answer);
					check(button, "the user is asked whether to add an exported table");
					if (button) button->click();
					else box->accept();
				});
				dlg->selectFile(file);
				static_cast<QDialog *>(dlg)->accept();
			});
			trigger(view, "Export data table");
		};
		const QString refused = dir.filePath("refused.csv");
		export_to(refused, QMessageBox::No);
		check(QFileInfo::exists(refused) && !in_project(refused), "No: the table is only written to the disk");
		export_to(exported, QMessageBox::Yes);
		auto doc = in_project(exported);
		check(doc && doc->parent() == project->data().get() && project->modified(), "Yes: it is added to the data tables");
		doc->open();
		check(doc->row_count() == source->row_count() && doc->column_count() == source->column_count(), "... with its content");

		write(exported, "a;b\n1;2\n");
		saved(exported);
		check(in_project(exported).get() == doc.get() && doc->column_count() == 2 && doc->row_count() == 1
		      && project->get_datasets().size() == 1, "exported again: the dataset is read again, not added twice");

		doc->set_cell(0, 0, String("5"));
		doc->set_content_modified(true);
		write(exported, "a,b,c\n1,2,3\n");
		saved(exported);
		check(doc->column_count() == 2, "... but not if it has unsaved changes");

		const QString text = dir.filePath("summary.txt");
		write(text, "text\n");
		saved(text);
		check(!project->get(String(text.toUtf8().constData())), "a file that the project cannot list is left out");
	}

	// ── XLSX files: default format, file made by another program ───────────────────────

	{
		// Answer the file dialog with `file`, after checking the format it proposes first.
		auto choose = [](const QString &file, const QString &filter, const QString &extension) {
			whenOpen<QFileDialog>([=](QFileDialog *dlg) {
				check(dlg->nameFilters().value(0).contains(filter) && dlg->nameFilters().size() == 2, "the dialog proposes " + filter.toStdString() + " first, and another format");
				check(dlg->selectedFiles().value(0).endsWith(extension), "... with a name in " + extension.toStdString());
				dlg->selectFile(file);
				static_cast<QDialog *>(dlg)->accept();
			});
		};
		auto text = [](const QString &file) { return String(file.toUtf8().constData()); };
		auto make = [] {
			auto ds = Dataset::create_empty(2);
			ds->add_numeric_column("x", { 1, 0.5 });
			ds->mark_loaded();
			return ds;
		};

		auto first = make();
		DatasetView view(first);
		choose(dir.filePath("first"), "*.xlsx", ".xlsx");
		check(view.save() && first->path() == text(dir.filePath("first.xlsx")) && utils::XlsxReader(first->path()).sheets()[0].name == "first",
		      "XLSX is the default format, and the extension is added");
		check(Project::get()->get(first->path()).get() == first.get(), "the dataset is in the project");

		Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("csv"));
		auto second = make();
		DatasetView view2(second);
		choose(dir.filePath("second"), "*.csv", ".csv");
		check(view2.save() && second->path() == text(dir.filePath("second.csv")), "CSV if it is chosen in the preferences");
		auto third = make();
		DatasetView view3(third);
		choose(dir.filePath("third.xlsx"), "*.csv", ".csv");
		check(view3.save() && third->path() == text(dir.filePath("third.xlsx")), "an extension that is typed has priority");
		Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("xlsx"));

		// The export button: a click uses the default format, and the menu of its arrow has both, starting with the default one.
		{
			DatasetView view5(third);
			view5.resize(1000, 500);
			view5.show();
			QToolButton *button = nullptr;
			for (auto *b : view5.findChildren<QToolButton *>())
				if (b->text() == "Export data table") button = b;
			check(button && button->menu() && button->popupMode() == QToolButton::MenuButtonPopup, "the export button has an arrow");
			auto formats = [&] {
				emit button->menu()->aboutToShow();
				QStringList list;
				for (auto *a : button->menu()->actions()) list << a->text();
				return list;
			};
			const QStringList xlsx_first = { "Excel workbook (XLSX)...", "CSV file..." }, csv_first = { "CSV file...", "Excel workbook (XLSX)..." };
			auto exported = [&](const char *name) { return QFileInfo::exists(dir.filePath(name)); };
			// The question about the project comes after the file dialog.
			auto choose_and_refuse = [&](const char *name, const QString &filter, const QString &extension) {
				whenOpen<QFileDialog>([=, &dir](QFileDialog *dlg) {
					check(dlg->nameFilters().value(0).contains(filter) && dlg->selectedFiles().value(0).endsWith(extension),
					      "export: the dialog starts with " + filter.toStdString());
					whenOpen<QMessageBox>([](QMessageBox *box) { box->button(QMessageBox::No)->click(); });
					dlg->selectFile(dir.filePath(name));
					static_cast<QDialog *>(dlg)->accept();
				});
			};
			check(formats() == xlsx_first, "XLSX comes first by default");
			choose_and_refuse("click1", "*.xlsx", ".xlsx");
			button->click();
			check(exported("click1.xlsx"), "a click exports in XLSX");
			choose_and_refuse("menu1", "*.csv", ".csv");
			button->menu()->actions()[1]->trigger();
			check(exported("menu1.csv"), "the menu exports in CSV");
			if (qEnvironmentVariableIsSet("PHON_TEST_IMAGES"))
			{
				view5.grab(QRect(0, 0, 500, 60)).save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/export_button.png");
				button->menu()->grab().save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/export_menu.png");
			}

			// The preference changes while the view is open.
			Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("csv"));
			check(formats() == csv_first, "CSV comes first if it is the default format");
			choose_and_refuse("click2", "*.csv", ".csv");
			button->click();
			check(exported("click2.csv"), "a click exports in CSV");
			choose_and_refuse("menu2", "*.xlsx", ".xlsx");
			button->menu()->actions()[1]->trigger();
			check(exported("menu2.xlsx"), "the menu exports in XLSX");
			Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("xlsx"));
			check(formats() == xlsx_first, "... and XLSX is first again");
		}

		// The file of another program.
		const QString foreign = dir.filePath("foreign.xlsx");
		QFile::copy(QStringLiteral(TEST_DATA_DIR) + "/xlsx/openpyxl.xlsx", foreign);
		auto content = [&] { QFile f(foreign); (void) f.open(QIODevice::ReadOnly); return f.readAll(); };
		const QByteArray before = content();
		Project::get()->import_file(text(foreign));
		auto ds = handle_cast<Dataset>(Project::get()->get(text(foreign)));
		DatasetView view4(ds);
		view4.resize(1000, 500);
		view4.show();
		auto *notes = view4.findChild<QLabel *>("reading_notes");
		check(notes && notes->isVisible() && notes->text().contains("G2"), "the view tells about the formulas without a value");
		check(view4.save() && ds->path() == text(foreign), "no modification: nothing to save, no question");
		app.processEvents();
		if (qEnvironmentVariableIsSet("PHON_TEST_IMAGES")) view4.grab().save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/foreign.png");

		ds->set_cell(0, 1, "1");
		ds->set_content_modified(true);
		auto answer = [](bool accept, std::function<void()> next = {}) {
			whenOpen<QMessageBox>([=](QMessageBox *box) {
				check(box->text().contains("made by another program"), "the user is told that the file cannot be replaced");
				if (next) next();
				for (auto *button : box->buttons())
					if ((box->buttonRole(button) == QMessageBox::AcceptRole) == accept) { button->click(); return; }
			});
		};
		answer(false);
		check(!view4.save() && ds->path() == text(foreign) && ds->data_modified(), "Cancel: the dataset is still modified");
		answer(true, [&] { choose(dir.filePath("foreign_copy.xlsx"), "*.xlsx", "foreign_copy.xlsx"); });
		check(view4.save() && ds->path() == text(dir.filePath("foreign_copy.xlsx")) && !ds->data_modified(), "Save as: the dataset has a new file");
		check(content() == before, "the original is intact");
		check(notes->isHidden() && Project::get()->get(ds->path()).get() == ds.get(), "the notes disappear, and the project has the new path");
	}

	// ── Sheets, metadata and summary of a plot ─────────────────────────────────────────

	{
		auto text = [](const QString &file) { return String(file.toUtf8().constData()); };
		auto *project = Project::get();
		const QString file = dir.filePath("sheets.xlsx");
		QFile::copy(QStringLiteral(TEST_DATA_DIR) + "/xlsx/sheets.xlsx", file);
		auto path = project->import_file(text(file));
		auto ds = handle_cast<Dataset>(project->get(path));

		bool asked = false;
		whenOpen<QInputDialog>([&](QInputDialog *dlg) {
			asked = dlg->comboBoxItems() == QStringList{ "Speakers", "Words & codes" };
			dlg->setTextValue("Words & codes");
			dlg->accept();
		});
		FileManager::chooseSheet(nullptr, path);
		ds->open();
		check(asked && ds->loaded_sheet() == "Words & codes" && ds->row_count() == 4 && !ds->default_sheet_read(),
		      "a workbook with several sheets: the user chooses, hidden sheets are left out");

		FileManager manager(project);
		manager.resize(400, 600);
		manager.show();
		manager.refresh();
		manager.expandAll();
		auto *tree = manager.findChild<QTreeView *>();
		Document *reloaded = nullptr;
		QObject::connect(&manager, &FileManager::documentReloadRequested, [&](Document *doc) { reloaded = doc; });
		auto found = tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, QString("sheets"), 1, Qt::MatchStartsWith | Qt::MatchRecursive);
		QStringList items;
		// Choose a sheet in the menu, after an answer to the question if the dataset is modified.
		auto choose = [&](const QString &name) {
			items.clear();
			whenOpen<QMenu>([&](QMenu *menu) {
				for (auto *action : menu->actions())
				{
					if (!action->menu() || action->text() != "Sheet") continue;
					QAction *chosen = nullptr;
					for (auto *item : action->menu()->actions())
					{
						items << (item->isChecked() ? "*" : "") + item->text();
						if (item->text() == name) chosen = item;
					}
					if (chosen) chosen->trigger();
				}
				menu->close();
			});
			tree->selectionModel()->select(found.first(), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
			tree->scrollTo(found.first());
			emit tree->customContextMenuRequested(tree->visualRect(found.first()).center());
		};
		check(!found.isEmpty(), "the workbook is in the file manager");
		choose("Speakers");
		check(items == QStringList{ "Speakers", "*Words && codes", "Old (hidden)" }, "the menu Sheet shows the current sheet");
		ds->open();
		check(reloaded == ds.get() && ds->loaded_sheet() == "Speakers" && ds->get_header(1) == "Age", "another sheet is read");

		// Metadata: the dialog, then the round trip.
		ds->add_property(Property("Style", std::any(String("007"))), true);
		{
			CsvDialog save(QStringLiteral("Export"), false, nullptr, "metadata");
			save.show();
			auto *edit = save.findChild<QLineEdit *>("path");
			check(save.findChild<QComboBox *>("separator")->isVisible() && !save.findChild<QComboBox *>("sheet")->isVisible(), "metadata: a separator");
			edit->setText(dir.filePath("meta"));
			save.accept();
			check(save.result() == QDialog::Accepted && save.filePath() == text(dir.filePath("meta.xlsx")), "metadata: XLSX by default");
			project->export_metadata(save.filePath(), save.separator());

			bool question = false;
			whenOpen<QMessageBox>([&](QMessageBox *box) { question = true; box->button(QMessageBox::No)->click(); });
			CsvDialog again(QStringLiteral("Export"), false);
			again.findChild<QLineEdit *>("path")->setText(dir.filePath("meta"));
			again.accept();
			check(question && again.result() != QDialog::Accepted, "metadata: a file is not replaced without a question");
		}
		ds->remove_property("Style");
		{
			CsvDialog read(QStringLiteral("Import"), true);
			read.show();
			auto *edit = read.findChild<QLineEdit *>("path");
			edit->setText(file);
			emit edit->editingFinished();
			auto *sheets = read.findChild<QComboBox *>("sheet");
			check(sheets->isVisible() && sheets->count() == 3 && !read.findChild<QComboBox *>("separator")->isVisible(), "metadata: the sheets of the workbook");
			if (qEnvironmentVariableIsSet("PHON_TEST_IMAGES")) read.grab().save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/metadata.png");
			edit->setText(dir.filePath("meta.xlsx"));
			check(sheets->count() == 0, "metadata: the sheets of the previous file are forgotten");
			read.accept();
			check(read.sheet() == "Metadata", "metadata: the sheet is known without leaving the field");
			auto notes = project->import_metadata(read.filePath(), read.separator(), read.sheet());
			check(notes.empty() && ds->get_property("Style").value() == "007", "metadata: read back from the workbook");
		}

		// The summary of a plot.
		auto data = Dataset::create_empty(4);
		data->add_text_column("Group", { "a", "a", "b", "b" });
		data->add_numeric_column("F1", { 1, 2, 3, 5 });
		data->mark_loaded();
		AnalysisView view(Handle<Analysis>::make(nullptr, handle_cast<DataTable>(data)));
		view.resize(1200, 800);
		ExploreSpec spec;
		spec.type = ExplorePlotType::BoxPlot;
		spec.x = "Group";
		spec.y = "F1";
		view.setExploreSpec(spec);
		const QString summary = dir.filePath("summary");
		whenOpen<QFileDialog>([&](QFileDialog *dlg) {
			check(dlg->nameFilters().value(0).contains("*.xlsx"), "summary: XLSX is proposed first");
			dlg->selectFile(summary);
			whenOpen<QMessageBox>([](QMessageBox *box) {
				check(box->text().contains("add \"summary.xlsx\" to the project"), "summary: the file can join the project");
				box->button(QMessageBox::No)->click();
			});
			static_cast<QDialog *>(dlg)->accept();
		});
		trigger(view, "Summary");
		auto table = Handle<Dataset>::make(nullptr, text(summary + ".xlsx"));
		table->open();
		auto mean = table->find_column("Mean");
		check(table->row_count() == 2 && table->get_cell(1, 0) == "b" && mean >= 0 && table->get_number(1, mean) == 4, "summary: the statistics are numbers");
	}

	// ── Metric column dialog ─────────────────────────────────────────────────────────

	{
		OutlierDialog dlg({ "duration", "F1", "F2" }, { 3, 4, 5 }, { "speaker" }, { 1 });
		auto *ok = dlg.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
		QComboBox *metric = nullptr;
		for (auto *combo : dlg.findChildren<QComboBox *>())
			if (combo->findText("Mahalanobis distance") >= 0) metric = combo;
		CheckableComboBox *columns = nullptr;
		for (auto *combo : dlg.findChildren<CheckableComboBox *>())
			if (combo->findText("F1") >= 0) columns = combo;
		check(metric && columns && ok->isEnabled(), "metric of one column: OK");
		metric->setCurrentIndex(metric->findText("Mahalanobis distance"));
		check(!ok->isEnabled(), "a distance: no OK without a column");
		if (argc > 3) dlg.grab().save(QString::fromLocal8Bit(argv[3]));
		columns->setCheckedItems({ "F1" });
		check(!ok->isEnabled(), "nor with one column");
		columns->setCheckedItems({ "F1", "F2" });
		check(ok->isEnabled() && dlg.selectedColumns() == QVector<int> { 4, 5 }, "OK with two columns");
		columns->checkAll(false);
		metric->setCurrentIndex(metric->findText("Z-score"));
		check(ok->isEnabled(), "back to a metric of one column: OK");
	}

	if (g_failures > 0) {
		std::printf("\n%d check(s) FAILED\n", g_failures);
		return 1;
	}
	std::printf("\nall checks passed\n");
	return 0;
}
