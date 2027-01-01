// Phonometrica — the Search page of the Utilities panel: a text or the uses of a name in the scripts of the project.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_SEARCH_PANEL_HPP
#define PHONOMETRICA_SEARCH_PANEL_HPP

#include <QWidget>
#include <phon/gui/script_workspace.hpp>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace phonometrica {

class MatchList;

class SearchPanel final : public QWidget
{
	Q_OBJECT

public:

	explicit SearchPanel(QWidget *parent = nullptr);

	// The script that is being edited: the scripts of its folder and of its plugin are searched too.
	void setScript(const QString &file) { m_file = file; }

	// Let the user type a text, which is `text` at first if it is not empty.
	void startSearch(const QString &text);

	// List the uses of a name.
	void showUses(const QString &name, const QVector<ScriptLocation> &uses);

	void search();

signals:

	void locationActivated(const ScriptLocation &location);

	// The user wants to search the annotations, not the scripts.
	void annotationSearchRequested();

private:

	void showLocations(const QVector<ScriptLocation> &locations);

	// Empty the list, and explain the search instead.
	void clearResults();

	QString m_file;
	QLineEdit *m_edit;
	QCheckBox *m_case;
	QCheckBox *m_regex;
	QLabel *m_summary;
	QLabel *m_empty;
	MatchList *m_list;
	bool m_uses = false; // the list shows the uses of a name, not the matches of the text
};

} // namespace phonometrica

#endif // PHONOMETRICA_SEARCH_PANEL_HPP
