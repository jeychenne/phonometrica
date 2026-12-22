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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: command palette (Ctrl+K, Cmd+K on macOS): a search field over every command of the menu bar and of the     *
 * current view, and over the project's files. Fuzzy matching; Enter runs the selected command or opens the file.      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_COMMAND_PALETTE_HPP
#define PHONOMETRICA_COMMAND_PALETTE_HPP

#include <vector>
#include <QFrame>
#include <QIcon>
#include <QPointer>

class QAction;
class QLineEdit;
class QListWidget;
class QMainWindow;
class QMenu;

namespace phonometrica {

class Document;
class ScriptEditor;
class View;

class CommandPalette final : public QFrame
{
	Q_OBJECT

public:

	explicit CommandPalette(QMainWindow *window);

	// Gather the commands available now (menu bar, `view`, project files) and show the palette. If the view is a script, `@name`
	// gives its functions and `:120` its lines.
	void popup(View *view);

signals:

	// The user picked a project file.
	void documentRequested(Document *doc);

protected:

	bool eventFilter(QObject *watched, QEvent *event) override;

private:

	struct Entry
	{
		QString title;       // what the command does, or the file name
		QString context;     // where it comes from: menu path, view, folder
		QString shortcut;
		QIcon icon;
		QPointer<QAction> action;
		QString path;        // for files: the document's path in the project
		int line = -1;       // for `@name` and `:120`: a line of the script, from 0
		int column = -1;     // for `@name`: the place of the name in the line (in bytes)
		bool checkable = false;
		bool checked = false;
	};

	void collectMenu(QMenu *menu, const QString &context, std::vector<QAction *> &seen);

	void collectView(View *view, std::vector<QAction *> &seen);

	void collectFiles();

	void addAction(QAction *action, const QString &context, std::vector<QAction *> &seen);

	// The functions and classes of the script (`@`), and one of its lines (`:`).
	void collectOutline(const QString &query);
	void collectLine(const QString &query);

	void refilter();

	void activate(int row);

	void place();

	QMainWindow *m_window;

	QLineEdit *m_input;

	QListWidget *m_list;

	std::vector<Entry> m_entries;

	// The script of the current view, and the entries of `@` and `:`, which take the place of m_entries.
	QPointer<ScriptEditor> m_editor;
	std::vector<Entry> m_places;
};

} // namespace phonometrica

#endif // PHONOMETRICA_COMMAND_PALETTE_HPP
