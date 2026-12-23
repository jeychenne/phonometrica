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
 * Created: 23/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the IPA keyboard of the query editors. Runs offscreen.                                             *
 *                                                                                                                     *
 * The query editors are modal, so that the IPA panel of the main window cannot be used while one is open: they have   *
 * their own, shown with a button below the constraints. A symbol must go to the field that has the focus (the search  *
 * field of the first constraint if none has), at the cursor or in place of the selected text, and end up in the       *
 * query. Clicks are sent through the window, so that a click that takes the focus away is noticed.                    *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_query_ipa [folder for screenshots]                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QtTest/QTest>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/conc/constraint_list_widget.hpp>
#include <phon/gui/conc/formant_query_editor.hpp>
#include <phon/gui/conc/intensity_query_editor.hpp>
#include <phon/gui/conc/pitch_query_editor.hpp>
#include <phon/gui/conc/query_editor.hpp>
#include <phon/gui/conc/spectral_moments_query_editor.hpp>
#include <phon/gui/conc/voice_quality_query_editor.hpp>
#include <phon/gui/ipa_panel.hpp>
#include <phon/gui/theme/theme.hpp>

using namespace phonometrica;

static int g_failures = 0;
static QString g_folder;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static QList<QLineEdit *> searchFields(QWidget &w)
{
	QList<QLineEdit *> result;
	for (auto *edit : w.findChildren<QLineEdit *>())
		if (edit->placeholderText().startsWith(QStringLiteral("Search text"))) result << edit;
	return result;
}

// Click the key that inserts `symbol` in the IPA keyboard, as the mouse would.
static bool press(QWidget &w, const QString &symbol)
{
	for (auto *key : w.findChildren<QPushButton *>())
	{
		if (key->property("ipaKey").toBool() && key->text() == symbol && key->isVisible())
		{
			QTest::mouseClick(key, Qt::LeftButton);
			return true;
		}
	}
	return false;
}

static void screenshot(QWidget &w, const char *name)
{
	if (!g_folder.isEmpty()) w.grab().save(g_folder + QLatin1Char('/') + QLatin1String(name));
}

template<typename Editor>
static void testEditor(const std::string &name)
{
	Editor editor;
	editor.show();
	editor.activateWindow();
	QApplication::processEvents();

	auto *panel = editor.template findChild<IpaPanel *>();
	auto *button = editor.template findChild<QPushButton *>(QStringLiteral("ipaKeyboardButton"));
	check(panel && button, name + ": there is an IPA keyboard");
	if (!panel || !button) return;
	check(!panel->isVisible() && button->isVisible(), name + ": it is hidden at first");
	const int height = editor.height();

	QTest::mouseClick(button, Qt::LeftButton);
	QApplication::processEvents();
	check(panel->isVisible(), name + ": the button shows it");
	auto *field = searchFields(editor).value(0);
	check(field && press(editor, QStringLiteral("ʃ")) && field->text() == QStringLiteral("ʃ"), name + ": a symbol goes to the search field");
	check(editor.isVisible(), name + ": the click does not run the search");

	QTest::mouseClick(button, Qt::LeftButton);
	QApplication::processEvents();
	check(!panel->isVisible() && editor.height() == height, name + ": the button hides it, and the window is as it was");
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	Theme::instance().initialize(app);
	std::setlocale(LC_NUMERIC, "C");
	if (argc > 1) g_folder = QString::fromLocal8Bit(argv[1]);

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	// The preferences that the editors read (see test_protocol_query.cpp).
	{
		Table concordance;
		concordance.set(Variant::make(String("context_length")), Variant::make(intptr_t(20)));
		Table settings;
		settings.set(Variant::make(String("concordance")), Variant::make(concordance));
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(settings));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));

	testEditor<QueryEditor>("text");
	testEditor<FormantQueryEditor>("formants");
	testEditor<PitchQueryEditor>("pitch");
	testEditor<IntensityQueryEditor>("intensity");
	testEditor<SpectralMomentsQueryEditor>("spectral shape");
	testEditor<VoiceQualityQueryEditor>("voice quality");

	// ── The field that receives the symbol ─────────────────────────────────────────────────────────────────────────

	QueryEditor editor;
	editor.show();
	editor.activateWindow();
	QApplication::processEvents();
	screenshot(editor, "closed.png");

	// Opened from the name field: the symbols go to the constraint all the same.
	QLineEdit *name = nullptr;
	for (auto *edit : editor.findChildren<QLineEdit *>())
		if (edit->placeholderText().startsWith(QStringLiteral("Query"))) name = edit;
	name->setFocus();
	auto *button = editor.findChild<QPushButton *>(QStringLiteral("ipaKeyboardButton"));
	QTest::mouseClick(button, Qt::LeftButton);
	QApplication::processEvents();
	press(editor, QStringLiteral("θ"));
	check(name->text().isEmpty() && searchFields(editor)[0]->text() == QStringLiteral("θ"), "opened from the name field, it writes in the constraint");

	editor.findChild<ConstraintListWidget *>()->insertRow(1);
	QApplication::processEvents();
	auto fields = searchFields(editor);
	check(fields.size() == 2, "a second constraint is added");
	auto *second = fields[1];
	QTest::mouseClick(second, Qt::LeftButton);
	press(editor, QStringLiteral("ʁ"));
	check(second->text() == QStringLiteral("ʁ") && fields[0]->text() == QStringLiteral("θ"), "the symbol goes to the constraint clicked last");
	check(second->hasFocus(), "... which keeps the focus");

	second->setText(QStringLiteral("abc"));
	second->setCursorPosition(1);
	press(editor, QStringLiteral("ʃ"));
	press(editor, QStringLiteral("ʒ"));
	check(second->text() == QStringLiteral("aʃʒbc"), "symbols are inserted at the cursor, one after the other");
	second->setSelection(1, 2);
	press(editor, QStringLiteral("ŋ"));
	check(second->text() == QStringLiteral("aŋbc"), "a symbol replaces the selected text");
	screenshot(editor, "open.png");

	// A diacritic is shown on a dotted circle, but inserted alone.
	auto *tabs = editor.findChild<IpaPanel *>()->findChild<QTabWidget *>();
	tabs->setCurrentIndex(3);
	QApplication::processEvents();
	second->setText(QStringLiteral("a"));
	press(editor, QStringLiteral("\u25CC\u0303"));
	check(second->text() == QStringLiteral("a\u0303"), "a diacritic combines with the letter before the cursor");
	screenshot(editor, "diacritics.png");

	QTest::keyClick(second, Qt::Key_Return);
	QApplication::processEvents();
	check(editor.result() == QDialog::Accepted, "Enter runs the search");
	auto query = editor.query();
	bool found = false;
	if (query && query->constraint_count() == 2)
	{
		auto target = query->get_constraint(1).target;
		found = std::string(target.data(), target.size()) == "a\u0303" || std::string(target.data(), target.size()) == "\u00E3";
	}
	check(found, "the query has the symbols");

	std::printf("\n%s\n", g_failures ? "FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
