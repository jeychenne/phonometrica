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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <QAction>
#include <QMenu>
#include <phon/gui/plugin_commands.hpp>

namespace phonometrica {

PluginCommands &PluginCommands::instance()
{
	static PluginCommands commands;
	return commands;
}

void PluginCommands::add(QAction *action, const Plugin::Action &command)
{
	m_entries.push_back({ action, command });
	emit changed();
}

void PluginCommands::remove(QAction *action)
{
	if (std::erase_if(m_entries, [action](const Entry &entry) { return !entry.action || entry.action == action; }))
		emit changed();
}

static bool goes_in(const Plugin::Action &command, const String &place)
{
	return std::find(command.places.begin(), command.places.end(), place) != command.places.end();
}

bool PluginCommands::isUsed(const char *place) const
{
	return std::any_of(m_entries.begin(), m_entries.end(), [place = String(place)](const Entry &entry) {
		return entry.action && goes_in(entry.command, place);
	});
}

void PluginCommands::attach(QMenu *menu, const char *place)
{
	auto *separator = menu->addSeparator();
	separator->setVisible(false);
	connect(menu, &QMenu::aboutToShow, this, [this, menu, separator, place = String(place)]() {
		bool used = false;
		for (auto &entry : m_entries)
		{
			if (!entry.action || !goes_in(entry.command, place))
				continue;
			// Moved to the end, in the order of the plugins, if it is already there.
			menu->addAction(entry.action);
			used = true;
		}
		separator->setVisible(used);
	});
	watch(menu);
}

void PluginCommands::watch(QMenu *menu)
{
	connect(menu, &QMenu::aboutToShow, this, [this, menu]() { updateState(menu, true); });
	connect(menu, &QMenu::aboutToHide, this, [this, menu]() { updateState(menu, false); });
}

void PluginCommands::updateState(QMenu *menu, bool shown)
{
	const auto actions = menu->actions();
	for (auto &entry : m_entries)
	{
		if (entry.action && actions.contains(entry.action))
			entry.action->setEnabled(!shown || problem(entry.command).isEmpty());
	}
}

QString PluginCommands::problem(const Plugin::Action &command) const
{
	for (auto &condition : command.conditions)
	{
		if (!m_holds || m_holds(condition))
			continue;
		if (condition == "project") return tr("the project does not contain any file");
		if (condition == "sound") return tr("the current view does not show a sound");
		if (condition == "annotation") return tr("the current view does not show an annotation");
		if (condition == "selection") return tr("no part of the sound is selected in the current view");
		if (condition == "event") return tr("no event is selected in the current view");
		if (condition == "concordance") return tr("the current view does not show a concordance");
	}
	return {};
}

} // namespace phonometrica
