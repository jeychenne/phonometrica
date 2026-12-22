/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: list of places in scripts, grouped by file, with the line of each one: results of a search, uses of a      *
 * name, and choice of the places to change.                                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
