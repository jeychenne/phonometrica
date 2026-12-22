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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Problems page of the Utilities panel: the errors of the script that is shown, as the script editor finds   *
 * them while the user types.                                                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PROBLEMS_PANEL_HPP
#define PHONOMETRICA_PROBLEMS_PANEL_HPP

#include <QPointer>
#include <QWidget>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

class ScriptEditor;
struct ScriptProblem;

class ProblemsPanel final : public QWidget
{
	Q_OBJECT

public:

	explicit ProblemsPanel(QWidget *parent = nullptr);

	// The script whose errors are listed, or null if the current view is not a script.
	void setEditor(ScriptEditor *editor);

	int count() const;

signals:

	void countChanged(int count);

	// The user wants to see a line (1-based) of a module that the script imports.
	void locationActivated(const QString &file, int line);

private:

	void refresh();

	// Move the caret to the error of a row.
	void goTo(QTreeWidgetItem *row);

	// The file name of a module that does not compile, for the link that opens it.
	static QString moduleName(const ScriptProblem &problem);

	void openModule(int problem);

	void applyCorrection(int problem, int correction);

	void showMenu(const QPoint &pos);

	QPointer<ScriptEditor> m_editor;
	QTreeWidget *m_list = nullptr;
	QLabel *m_empty = nullptr;
	int m_count = 0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PROBLEMS_PANEL_HPP
