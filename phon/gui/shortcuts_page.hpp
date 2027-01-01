// Phonometrica — the page of the preferences that lists the commands of the application and of the plugins, and changes
// their keys.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SHORTCUTS_PAGE_HPP
#define PHONOMETRICA_SHORTCUTS_PAGE_HPP

#include <QHash>
#include <QWidget>
#include <phon/gui/command_registry.hpp>

class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

// The page works on a copy of the choices, which only replaces them when the dialog is accepted.
class ShortcutsPage final : public QWidget
{
	Q_OBJECT

public:

	explicit ShortcutsPage(QWidget *parent = nullptr);

	// Gives the commands their new keys, and saves them.
	void apply();

	// Gives all the commands their default keys in the list.
	void reset();

private:

	void fill();

	// Shows the keys that result from the choices.
	void updateKeys();

	// Only shows the commands whose name, key or plugin contains the text of the search field.
	void filter();

	void showCurrent();

	// Tries to give a key to the current command: it may be refused, or belong to another command, which then loses it if the
	// user confirms.
	void setKey(QKeySequence key, bool confirmed = false);

	void setMessage(const QString &text, bool problem);

	const CommandRegistry::Command *current() const;

	CommandRegistry::Keys m_chosen, m_keys;
	QHash<QString, QTreeWidgetItem *> m_rows;

	QLineEdit *m_search = nullptr;
	QTreeWidget *m_tree = nullptr;
	QLabel *m_name = nullptr, *m_message = nullptr;
	QKeySequenceEdit *m_edit = nullptr;
	QPushButton *m_remove = nullptr, *m_default = nullptr, *m_reassign = nullptr;
	QKeySequence m_wanted; // the key that belongs to another command
};

} // namespace phonometrica

#endif // PHONOMETRICA_SHORTCUTS_PAGE_HPP
