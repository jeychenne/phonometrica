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
 * Purpose: dialog New plugin: the description of a plugin and the folders it starts with (see PluginBuilder::create). *
 *                                                                                                                     *
 **********************************************************************************************************************/


#ifndef PHONOMETRICA_NEW_PLUGIN_DIALOG_HPP
#define PHONOMETRICA_NEW_PLUGIN_DIALOG_HPP

#include <QDialog>
#include <phon/application/plugin_builder.hpp>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace phonometrica {

class NewPluginDialog final : public QDialog
{
	Q_OBJECT

public:

	// `plugin_dir` is the folder where the user's plugins are installed, the default location of a new plugin.
	NewPluginDialog(PluginBuilder &builder, const String &plugin_dir, QWidget *parent = nullptr);

	// The folder of the new plugin, once the dialog was accepted.
	String folder() const { return m_folder; }

	// An identifier made from a name: "Étude n° 2" gives "Etude-n-2".
	static QString suggestId(const QString &name);

	void accept() override;

private:

	// Say why the plugin cannot be created yet, if this is the case.
	void validate();

	PluginBuilder &m_builder;

	QLineEdit *m_name = nullptr;
	QLineEdit *m_id = nullptr;
	QLineEdit *m_version = nullptr;
	QPlainTextEdit *m_description = nullptr;
	QLineEdit *m_repository = nullptr;
	QLineEdit *m_location = nullptr;
	QCheckBox *m_protocols = nullptr;
	QCheckBox *m_documentation = nullptr;
	QCheckBox *m_dictionaries = nullptr;
	QCheckBox *m_resources = nullptr;
	QCheckBox *m_initialize = nullptr;
	QLabel *m_message = nullptr;
	QPushButton *m_create = nullptr;

	bool m_id_edited = false;
	String m_folder;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NEW_PLUGIN_DIALOG_HPP
