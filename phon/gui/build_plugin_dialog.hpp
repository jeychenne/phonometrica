// Phonometrica — dialog Build plugin ZIP: check a plugin, write its archive, and install it from this archive if it is
// developed in another folder (see PluginBuilder::build).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
