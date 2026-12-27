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
 * Purpose: the commands of plugins in the menus and views where the key "where" of their description puts them, and   *
 * the conditions of the key "when".                                                                                   *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_PLUGIN_COMMANDS_HPP
#define PHONOMETRICA_PLUGIN_COMMANDS_HPP

#include <functional>
#include <vector>
#include <QObject>
#include <QPointer>
#include <phon/application/plugin.hpp>

class QAction;
class QMenu;

namespace phonometrica {

// A command has a single action, which belongs to the menu of its plugin in Tools and is also added to the other places: its
// key exists once, and the action disappears from every open view when the plugin is unloaded.
//
// An action is only disabled while a menu shows it: its conditions change with the current view, the selection... and a
// disabled action would ignore its key. The conditions are therefore checked again when the command runs.
class PluginCommands final : public QObject
{
	Q_OBJECT

public:

	static PluginCommands &instance();

	// `holds` says whether a condition of Plugin::known_conditions() holds at present.
	void setConditions(std::function<bool(const String &)> holds) { m_holds = std::move(holds); }

	void add(QAction *action, const Plugin::Action &command);

	void remove(QAction *action);

	// Whether a command goes in `place` (see Plugin::known_places()).
	bool isUsed(const char *place) const;

	// Adds the commands that go in `place` at the end of `menu`, after a separator, each time that it opens.
	void attach(QMenu *menu, const char *place);

	// Shows in `menu`, each time that it opens, whether its commands are available.
	void watch(QMenu *menu);

	// The reason why a command is not available at present; empty if it is.
	QString problem(const Plugin::Action &command) const;

signals:

	// A command was added or removed.
	void changed();

private:

	struct Entry
	{
		QPointer<QAction> action;
		Plugin::Action command;
	};

	PluginCommands() = default;

	void updateState(QMenu *menu, bool shown);

	std::vector<Entry> m_entries;

	std::function<bool(const String &)> m_holds;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_COMMANDS_HPP
