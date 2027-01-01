// Phonometrica — choice of one of the plugins that the user can edit, or of the folder of another one (used by the
// dialogs Edit plugin files and Build plugin ZIP).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
