// Phonometrica — problems page of the Utilities panel: the errors of the script that is shown, as the script editor
// finds them while the user types.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_PROBLEMS_PANEL_HPP
#define PHONOMETRICA_PROBLEMS_PANEL_HPP

#include <QPointer>
#include <QWidget>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace phonometrica {

class ScriptEditor;
struct ScriptProblem;

class ProblemsPanel final : public QWidget
{
	Q_OBJECT

public:

	explicit ProblemsPanel(QWidget *parent = nullptr);

	// The script whose errors are listed, or null if the current view is not a script.
	void setEditor(ScriptEditor *editor);

	int count() const;

signals:

	void countChanged(int count);

	// The user wants to see a line (1-based) of a module that the script imports.
	void locationActivated(const QString &file, int line);

private:

	void refresh();

	// Move the caret to the error of a row.
	void goTo(QTreeWidgetItem *row);

	// The file name of a module that does not compile, for the link that opens it.
	static QString moduleName(const ScriptProblem &problem);

	void openModule(int problem);

	void applyCorrection(int problem, int correction);

	void showMenu(const QPoint &pos);

	QPointer<ScriptEditor> m_editor;
	QTreeWidget *m_list = nullptr;
	QLabel *m_empty = nullptr;
	int m_count = 0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PROBLEMS_PANEL_HPP
