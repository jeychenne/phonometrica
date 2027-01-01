// Phonometrica — list of places in scripts, grouped by file, with the line of each one: results of a search, uses of a
// name, and choice of the places to change.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_MATCH_LIST_HPP
#define PHONOMETRICA_MATCH_LIST_HPP

#include <QTreeWidget>
#include <phon/gui/script_workspace.hpp>

namespace phonometrica {

class MatchList final : public QTreeWidget
{
	Q_OBJECT

public:

	// `checkable`: each line has a box, unchecked if the place is uncertain.
	explicit MatchList(bool checkable, QWidget *parent = nullptr);

	void setLocations(const QVector<ScriptLocation> &locations);

	const QVector<ScriptLocation> &locations() const { return m_locations; }

	QVector<ScriptLocation> checkedLocations() const;

	int fileCount() const { return topLevelItemCount(); }

signals:

	void locationActivated(const ScriptLocation &location);

private:

	QVector<ScriptLocation> m_locations;
	bool m_checkable;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MATCH_LIST_HPP
