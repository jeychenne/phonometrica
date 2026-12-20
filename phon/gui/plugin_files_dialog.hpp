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
 * Purpose: dialog Edit plugin files: choose a plugin, then one of its files to open in an editor (see                 *
 * MainWindow::openPluginFile).                                                                                        *
 *                                                                                                                     *
 **********************************************************************************************************************/


#ifndef PHONOMETRICA_PLUGIN_FILES_DIALOG_HPP
#define PHONOMETRICA_PLUGIN_FILES_DIALOG_HPP

#include <QDialog>
#include <phon/application/plugin_sources.hpp>

class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace phonometrica {

class PluginPicker;

class PluginFilesDialog final : public QDialog
{
	Q_OBJECT

public:

	explicit PluginFilesDialog(PluginSources &sources, QWidget *parent = nullptr);

	// The file to open, once the dialog was accepted.
	QString selectedFile() const { return m_file; }

private:

	// List the files of the chosen plugin and select `name` (a path relative to its folder), if given.
	void refresh(const QString &name = QString());

	void filter();

	void openSelected();

	void newScript();

	PluginPicker *m_picker = nullptr;
	QLineEdit *m_filter = nullptr;
	QTreeWidget *m_tree = nullptr;
	QPushButton *m_open = nullptr;
	QPushButton *m_new = nullptr;
	QPushButton *m_show = nullptr;
	QString m_file;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLUGIN_FILES_DIALOG_HPP
