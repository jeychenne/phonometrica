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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the list of the plugins that the user installed, with their version and contents, to uninstall them (Tools *
 * > Plugins > Uninstall plugin).                                                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_UNINSTALL_PLUGIN_DIALOG_HPP
#define PHONOMETRICA_UNINSTALL_PLUGIN_DIALOG_HPP

#include <functional>
#include <vector>
#include <QDialog>
#include <phon/string.hpp>

class QLabel;
class QPushButton;
class QTreeWidget;

namespace phonometrica {

class Plugin;

class UninstallPluginDialog final : public QDialog
{
	Q_OBJECT

public:

	// An installed plugin. `plugin` is null if it could not be loaded: `problem` is then the error.
	struct Item
	{
		Plugin *plugin;
		String path, id, name, version;
		String problem;
	};

	// `list` gives the plugins that can be uninstalled, and `uninstall` removes one of them. `source` gives the folder
	// where the plugin with a given id is developed if it is not the installed one (it is not deleted), otherwise an
	// empty string.
	UninstallPluginDialog(std::function<std::vector<Item>()> list, std::function<void(const Item &)> uninstall,
	                      std::function<QString(const String &)> source, QWidget *parent);

private:

	void fill();
	const Item *current() const;
	void updateDetails();
	void uninstallCurrent();

	std::function<std::vector<Item>()> m_list;
	std::function<void(const Item &)> m_uninstall;
	std::function<QString(const String &)> m_source;
	std::vector<Item> m_plugins; // in the order of the list
	QTreeWidget *m_tree;
	QLabel *m_details;               // description and folder of the selected plugin
	QPushButton *m_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_UNINSTALL_PLUGIN_DIALOG_HPP
