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
 * Created: 18/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: offscreen test of the transform dialog (phon/gui/transform_dialog.cpp): live preview and automatic name    *
 *          over one and two columns, an unbound variable, adding and removing columns. With a path as argument, it    *
 *          saves a picture of the dialog over two columns there.                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cstdio>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <phon/gui/transform_dialog.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static QPushButton *findButton(QWidget *parent, const QString &text)
{
	for (auto *b : parent->findChildren<QPushButton*>())
		if (b->text() == text) return b;
	return nullptr;
}

static QPushButton *okButton(QWidget *parent)
{
	for (auto *box : parent->findChildren<QDialogButtonBox*>())
		return box->button(QDialogButtonBox::Ok);
	return nullptr;
}

static bool errorShown(QWidget *parent)
{
	// The error label is the bold label shown under the formula.
	for (auto *label : parent->findChildren<QLabel*>())
		if (label->font().bold() && !label->isHidden() && !label->text().isEmpty()) return true;
	return false;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);

	QStringList names { "F1", "F2", "dur" };
	QVector<QVector<double>> samples { { 300, 500, 700 }, { 2200, 1500, 1100 }, { 100, 40, 50 } };

	// One column.
	{
		TransformDialog dlg(names, samples, { 2 });
		auto *formula = dlg.findChild<QLineEdit*>();
		auto *table = dlg.findChild<QTableWidget*>();
		formula->setText("x / 1000");
		check(table->columnCount() == 2, "one column: preview has the column and the result");
		check(table->item(0, 1)->text() == "0.1", "one column: preview of x / 1000");
		check(dlg.newColumnName() == "dur / 1000", "one column: automatic name");
		check(okButton(&dlg)->isEnabled(), "one column: OK enabled");
		formula->setText("y - x");
		check(errorShown(&dlg) && !okButton(&dlg)->isEnabled(), "one column: y is refused");
	}

	// Two columns, then a third one, then removing one.
	{
		TransformDialog dlg(names, samples, { 0, 1 });
		auto *formula = dlg.findChild<QLineEdit*>();
		auto *table = dlg.findChild<QTableWidget*>();
		formula->setText("y - x");
		check(table->columnCount() == 3, "two columns: preview has both columns and the result");
		check(table->item(0, 2)->text() == "1900", "two columns: preview of y - x");
		check(dlg.newColumnName() == "F2 - F1", "two columns: automatic name");
		check(dlg.boundColumns() == QList<int>({ 0, 1 }), "two columns: bound columns");

		formula->setText("x + z");
		check(errorShown(&dlg), "two columns: z is refused");

		findButton(&dlg, "Add column")->click();
		app.processEvents();
		check(dlg.boundColumns() == QList<int>({ 0, 1, 2 }), "add column: the unused column is bound to z");
		check(!errorShown(&dlg) && okButton(&dlg)->isEnabled(), "add column: x + z is valid now");
		check(table->item(0, 3)->text() == "400", "add column: preview of x + z");
		check(dlg.newColumnName() == "F1 + dur", "add column: automatic name");

		// Remove the column of y: x + z then refers to a missing column.
		auto buttons = dlg.findChildren<QToolButton*>();
		QToolButton *remove_y = nullptr;
		int seen = 0;
		for (auto *b : buttons)
			if (!b->isHidden() && b->toolTip().startsWith("Remove") && seen++ == 1) remove_y = b;
		check(remove_y != nullptr, "remove: a button per column");
		if (remove_y) remove_y->click();
		app.processEvents();
		check(dlg.boundColumns() == QList<int>({ 0, 2 }), "remove: y's column is gone");
		check(errorShown(&dlg), "remove: x + z refers to a column that is no longer there");

		formula->setText("y / x");
		if (argc > 1)
		{
			dlg.resize(dlg.sizeHint());
			dlg.grab().save(QString::fromLocal8Bit(argv[1]));
		}
	}

	if (g_failures == 0)
		std::printf("transform dialog: all tests passed\n");
	else
		std::printf("transform dialog: %d test(s) FAILED\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
