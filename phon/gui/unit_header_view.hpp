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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Column headers that show each column's unit after its name, in a dimmer colour ("F1  Hz"), for the        *
 *          dataset and concordance tables; and the dialog that asks for a unit.                                       *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_UNIT_HEADER_VIEW_HPP
#define PHONOMETRICA_UNIT_HEADER_VIEW_HPP

#include <QHeaderView>

namespace phonometrica {

class UnitHeaderView : public QHeaderView
{
	Q_OBJECT

public:

	// Header data role that gives a column's unit (a QString, empty if none).
	static constexpr int UnitRole = Qt::UserRole + 40;

	// Header data role that gives a column's type (an int: a ColumnKind, see data_table_display.hpp), shown as a badge
	// before its name.
	static constexpr int KindRole = Qt::UserRole + 41;

	explicit UnitHeaderView(QWidget *parent = nullptr);

	// True if `name` already ends with its unit, as in "Duration (ms)" or "F1 [ERB]": the unit is then not repeated.
	static bool nameShowsUnit(const QString &name, const QString &unit);

protected:

	void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const override;

	QSize sectionSizeFromContents(int logicalIndex) const override;
};

// Ask for the unit of column `column` (current unit `current`, empty if none). Returns false if the user cancels;
// otherwise `unit` is the new unit (empty to remove it).
bool askUnit(QWidget *parent, const QString &column, const QString &current, QString &unit);

} // namespace phonometrica

#endif // PHONOMETRICA_UNIT_HEADER_VIEW_HPP
