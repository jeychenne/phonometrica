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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * Purpose: choice of one of the plugins that the user can edit, or of the folder of another one (used by the dialogs  *
 * Edit plugin files and Build plugin ZIP).                                                                            *
 *                                                                                                                     *
 **********************************************************************************************************************/


#ifndef PHONOMETRICA_PLUGIN_PICKER_HPP
#define PHONOMETRICA_PLUGIN_PICKER_HPP

#include <vector>
#include <QWidget>
#include <phon/application/plugin_sources.hpp>

class QComboBox;
class QPushButton;

namespace phonometrica {

class PluginPicker final : public QWidget
{
	Q_OBJECT

public:

	// The plugin chosen last, in either dialog, is selected first.
	explicit PluginPicker(PluginSources &sources, QWidget *parent = nullptr);

	// The chosen plugin, or null if there is none.
	const PluginSources::Folder *current() const;

signals:

	void changed();

private:

	void fill(const String &selected);

	void chooseFolder();

	// Remove the chosen folder from the list, without deleting it.
	void removeFolder();

	void updateButtons();

	PluginSources &m_sources;

	std::vector<PluginSources::Folder> m_folders;

	QComboBox *m_combo = nullptr;

	QPushButton *m_remove = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_PICKER_HPP
