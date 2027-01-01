// Phonometrica — implementation of plugin_commands.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
