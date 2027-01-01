// Phonometrica — column headers that show each column's unit after its name, in a dimmer colour ("F1  Hz"), for the
// dataset and concordance tables; and the dialog that asks for a unit.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
