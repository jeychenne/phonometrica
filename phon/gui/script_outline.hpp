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
 * Purpose: Outline of a script for the inspector: its sections, functions, classes, variables and imports.            *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_OUTLINE_HPP
#define PHONOMETRICA_SCRIPT_OUTLINE_HPP

#include <QPointer>
#include <QSet>
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;
class QLineEdit;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

class ScriptEditor;
class ScriptHelpCard;

class ScriptOutline final : public QWidget
{
	Q_OBJECT

public:

	explicit ScriptOutline(ScriptEditor *editor, QWidget *parent = nullptr);

protected:

	void showEvent(QShowEvent *e) override;

private:

	// Follow the script. The tree is only built again if the names, the parameters or the order have changed.
	void refresh();

	// An item was removed, added or renamed: build the tree again, with the same items closed.
	void rebuild();

	void applyFilter();

	// Highlight the item that contains the caret.
	void followCaret();

	// Describe the name at the caret in the card.
	void updateHelp();

	// Mark the items that contain an error.
	void markError();

	// The innermost item that contains a line (0-based), or -1. A variable only contains its own line.
	int itemAt(int line) const;

	void goTo(int item);

	void showMenu(const QPoint &pos);

	// Identifies an item across changes of the script: its name and those of the items that contain it.
	QString keyOf(int item) const;

	struct Item
	{
		int kind = 0;
		QString name;
		QString detail;
		int line = 0; // 0-based
		int column = 0;
		int end_line = 0;
		int parent = -1;
		bool is_local = false;
	};

	QPointer<ScriptEditor> m_editor;

	QVector<Item> m_items;
	QVector<QTreeWidgetItem *> m_nodes; // one for each item
	QSet<QString> m_collapsed;
	bool m_rebuilding = false;

	QLineEdit *m_filter = nullptr;
	QToolButton *m_sort = nullptr;
	QTreeWidget *m_tree = nullptr;
	QLabel *m_empty = nullptr;
	QTimer *m_timer = nullptr;
	ScriptHelpCard *m_help = nullptr;
	QTimer *m_help_timer = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_OUTLINE_HPP
