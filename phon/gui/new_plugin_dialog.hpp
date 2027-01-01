// Phonometrica — dialog New plugin: the description of a plugin and the folders it starts with (see
// PluginBuilder::create).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
