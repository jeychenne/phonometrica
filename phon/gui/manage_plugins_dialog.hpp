// Phonometrica — the installed plugins, which can be enabled, disabled, reloaded or uninstalled.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_MANAGE_PLUGINS_DIALOG_HPP
#define PHONOMETRICA_MANAGE_PLUGINS_DIALOG_HPP

#include <functional>
#include <vector>
#include <QDialog>
#include <phon/application/plugin.hpp>

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

class ManagePluginsDialog final : public QDialog
{
	Q_OBJECT

public:

	enum class Status
	{
		Loaded,
		Failed,  // enabled, but it could not be loaded: `problem` is the error
		Disabled
	};

	struct Item
	{
		Status status = Status::Loaded;
		String path;
		Plugin::Manifest manifest;  // only the id, the name and the version if it cannot be read
		qsizetype commands = 0;     // with those that initialize.phon added, if it is loaded
		qsizetype protocols = 0;
		String problem;
		bool ignored = false;       // disabled by a file ignore.txt
		bool system = false;        // it comes with Phonometrica, and cannot be uninstalled
	};

	// The commands of the dialog, which lists the plugins again after each of them.
	struct Commands
	{
		std::function<std::vector<Item>()> list;

		std::function<void(const Item &, bool)> set_enabled;

		// Load a plugin again, or for the first time if it had an error.
		std::function<void(const Item &)> reload;

		std::function<void(const Item &)> uninstall;

		// The folder where the plugin with a given id is developed if it is not the installed one (it is not deleted),
		// otherwise an empty string.
		std::function<QString(const String &)> source;
	};

	ManagePluginsDialog(Commands commands, QWidget *parent);

private:

	// List the plugins, and select the one in folder `path`, or else the one that is at the same place as the current one.
	void fill(const String &path = String());

	const Item *current() const;
	const Item *itemOf(QTreeWidgetItem *row) const;

	// Whether another plugin with the same id is loaded: this one cannot be enabled or disabled separately.
	bool isDuplicate(const Item &item) const;

	void updateDetails();
	void onItemChanged(QTreeWidgetItem *row, int column);
	void reloadCurrent();
	void uninstallCurrent();

	Commands m_commands;
	std::vector<Item> m_plugins; // in the order of the list
	QTreeWidget *m_tree;
	QLabel *m_details;           // description, error and folder of the selected plugin
	QPushButton *m_show;
	QPushButton *m_reload;
	QPushButton *m_uninstall;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MANAGE_PLUGINS_DIALOG_HPP
