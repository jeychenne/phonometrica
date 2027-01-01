// Phonometrica — variables page of the Utilities panel: the variables of the current script after its last run, or
// those of the console, with their type and their value.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_VARIABLES_PANEL_HPP
#define PHONOMETRICA_VARIABLES_PANEL_HPP

#include <set>
#include <string>
#include <QPointer>
#include <QWidget>
#include <phon/runtime.hpp>

class QLabel;
class QListWidget;
class QSplitter;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

class Document;
class ScriptView;

class VariablesPanel final : public QWidget
{
	Q_OBJECT

public:

	explicit VariablesPanel(Runtime &rt, QWidget *parent = nullptr);

	// The script that the user sees, or null if the current view is not a script. The variables of the console are listed
	// after those of the script, under an item of their own, or alone if there is no script.
	void setScript(ScriptView *view);

	// During a pause of the debugger, the panel shows the functions that are being executed, and the variables of the one
	// that is selected, then those of its script.

	// The variables may have changed. The items that the user opened stay open.
	void refresh();

	// Do not list the variables that the console has at this point: they come from the scripts that are run when the
	// application starts.
	void ignoreConsoleVariables();

signals:

	void documentActivated(Document *document);

	// The user removed variables of the console.
	void consoleVariablesRemoved();

private:

	using Variables = std::vector<std::pair<String, Variant>>;

	Variables consoleVariables() const;

	// The variables at the top of the list, and those that are under an item of their own (see refresh).
	Variables ownVariables() const;
	Variables groupVariables() const;

	void updateStack();

	// The panel does not keep the values: a list that it kept would be copied when the script modifies it, and a table that
	// is no longer used would stay in memory. They are read again from the variable at the root of the item.
	Variant valueOf(QTreeWidgetItem *item) const;

	// Add the elements of a value under its item, from the element `first`.
	void addElements(QTreeWidgetItem *parent, const Variant &value, intptr_t first);

	void expand(QTreeWidgetItem *item);

	void activate(QTreeWidgetItem *item);

	void showMenu(const QPoint &pos);

	// Whether an item is a variable of the console, rather than one of a script or an element of a value.
	bool isConsoleVariable(const QTreeWidgetItem *item) const;

	void removeVariable(const QString &name);
	void removeAllVariables();

	Runtime &m_runtime;
	QPointer<ScriptView> m_script;
	std::set<std::string> m_ignored;
	QSplitter *m_splitter = nullptr;
	QListWidget *m_stack = nullptr;
	QTreeWidget *m_tree = nullptr;
	QLabel *m_empty = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_VARIABLES_PANEL_HPP
