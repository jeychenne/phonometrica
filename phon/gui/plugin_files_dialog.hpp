// Phonometrica — dialog Edit plugin files: choose a plugin, then one of its files to open in an editor (see
// MainWindow::openPluginFile).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
