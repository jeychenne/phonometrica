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
 * Purpose: dialog Build plugin ZIP: check a plugin, write its archive, and install it from this archive if it is developed in*
 * another folder (see PluginBuilder::build).                                                                          *
 *                                                                                                                     *
 **********************************************************************************************************************/


#ifndef PHONOMETRICA_BUILD_PLUGIN_DIALOG_HPP
#define PHONOMETRICA_BUILD_PLUGIN_DIALOG_HPP

#include <QDialog>
#include <phon/application/plugin_builder.hpp>
#include <phon/application/plugin_sources.hpp>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace phonometrica {

class PluginPicker;

class BuildPluginDialog final : public QDialog
{
	Q_OBJECT

public:

	BuildPluginDialog(PluginBuilder &builder, PluginSources &sources, QWidget *parent = nullptr);

	// Once the dialog was accepted: the archive, the number of files in it, and whether to install it.
	QString archive() const { return m_archive; }
	intptr_t fileCount() const { return m_count; }
	bool installs() const;

	// The file of the plugin to open, if the user double-clicked a problem, and its line (0 if unknown). The dialog is
	// then rejected.
	QString problemFile() const { return m_problem_file; }
	int problemLine() const { return m_problem_line; }

	void accept() override;

private:

	// Check the chosen plugin, show its problems and propose the name of its archive.
	void refresh();

	PluginBuilder &m_builder;

	PluginSources &m_sources;

	PluginPicker *m_picker = nullptr;
	QLineEdit *m_path = nullptr;
	QCheckBox *m_install = nullptr;
	QLabel *m_summary = nullptr;
	QListWidget *m_problems = nullptr;
	QPushButton *m_build = nullptr;

	QString m_archive;
	intptr_t m_count = 0;
	QString m_problem_file;
	int m_problem_line = 0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_BUILD_PLUGIN_DIALOG_HPP
