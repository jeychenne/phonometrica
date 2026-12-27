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
 * Created: 27/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the page of the preferences that lists the commands of the application and of the plugins, and changes their*
 * keys.                                                                                                               *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_SHORTCUTS_PAGE_HPP
#define PHONOMETRICA_SHORTCUTS_PAGE_HPP

#include <QHash>
#include <QWidget>
#include <phon/gui/command_registry.hpp>

class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

// The page works on a copy of the choices, which only replaces them when the dialog is accepted.
class ShortcutsPage final : public QWidget
{
	Q_OBJECT

public:

	explicit ShortcutsPage(QWidget *parent = nullptr);

	// Gives the commands their new keys, and saves them.
	void apply();

	// Gives all the commands their default keys in the list.
	void reset();

private:

	void fill();

	// Shows the keys that result from the choices.
	void updateKeys();

	// Only shows the commands whose name, key or plugin contains the text of the search field.
	void filter();

	void showCurrent();

	// Tries to give a key to the current command: it may be refused, or belong to another command, which then loses it if the
	// user confirms.
	void setKey(QKeySequence key, bool confirmed = false);

	void setMessage(const QString &text, bool problem);

	const CommandRegistry::Command *current() const;

	CommandRegistry::Keys m_chosen, m_keys;
	QHash<QString, QTreeWidgetItem *> m_rows;

	QLineEdit *m_search = nullptr;
	QTreeWidget *m_tree = nullptr;
	QLabel *m_name = nullptr, *m_message = nullptr;
	QKeySequenceEdit *m_edit = nullptr;
	QPushButton *m_remove = nullptr, *m_default = nullptr, *m_reassign = nullptr;
	QKeySequence m_wanted; // the key that belongs to another command
};

} // namespace phonometrica

#endif // PHONOMETRICA_SHORTCUTS_PAGE_HPP
