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
 * Purpose: the commands of the interface, under identifiers that do not change, with their label, their default key   *
 * and the actions that run them.                                                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_COMMAND_REGISTRY_HPP
#define PHONOMETRICA_COMMAND_REGISTRY_HPP

#include <vector>
#include <QAction>
#include <QCoreApplication>
#include <QKeySequence>
#include <QList>
#include <QMenu>
#include <QString>

namespace phonometrica {

// The registry names the commands, it does not run them: an action keeps its slot, its icon and its enabled state. It is
// bound to its command when it is created, which gives it the key of the command.
//
// The identifiers are permanent, as the settings of the users refer to them: a command can change its label, its key or
// its menu, but not its identifier. They read `<subject>.<name>`; those that start with `plugin.` are kept for the
// commands of plugins.
//
// Not commands: the entries that depend on the data (recent projects, templates, coding protocols) and the keys that
// cannot be changed (Escape...).
class CommandRegistry final
{
	Q_DECLARE_TR_FUNCTIONS(CommandRegistry)

public:

	// Where the key of a command works.
	enum class Scope
	{
		Window // anywhere in the main window
	};

	struct Command
	{
		QString id;
		QString label;
		Scope scope;
		QKeySequence key; // by default; may be empty
	};

	// In the order of the menus.
	static const std::vector<Command> &commands();

	// Null if there is no such command.
	static const Command *find(const QString &id);

	// Binds `action`, which keeps its text, to the command `id`, and gives it its key.
	static void bind(QAction *action, const char *id);

	// Adds an entry for the command `id` to `menu`, with its label and its key.
	static QAction *add(QMenu *menu, const char *id);

	template<class Receiver, class Slot>
	static QAction *add(QMenu *menu, const char *id, Receiver *receiver, Slot slot)
	{
		auto *action = add(menu, id);
		QObject::connect(action, &QAction::triggered, receiver, slot);
		return action;
	}

	// The command an action is bound to; empty if there is none.
	static QString id(const QAction *action);

	// The actions bound to a command, as long as they exist.
	static QList<QAction *> actions(const QString &id);
};

} // namespace phonometrica

#endif // PHONOMETRICA_COMMAND_REGISTRY_HPP
