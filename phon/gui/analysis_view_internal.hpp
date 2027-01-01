// Phonometrica — internal header shared by the files that define the methods of AnalysisView (analysis_view*.cpp): the
// helpers and item data that several of them use.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Not to be included elsewhere: analysis_view.hpp is the header of the view.

#ifndef PHONOMETRICA_ANALYSIS_VIEW_INTERNAL_HPP
#define PHONOMETRICA_ANALYSIS_VIEW_INTERNAL_HPP

#include <QByteArray>
#include <QString>

class QWidget;

namespace phonometrica {

// Write an exported text file atomically (QSaveFile), and tell the user if it could not be written. For a table
// (.csv), ask whether to add it to the project.
bool saveTextFile(QWidget *parent, const QString &title, const QString &path, const QByteArray &data);

// Added to the number of levels of a variable in the Columns list ("3 levels, sum").
QString sumContrastsMark();

// Item data of the Columns list.
constexpr int ColumnInFormulaRole = Qt::UserRole + 1;   // bool: the column is used in the formula
constexpr int ColumnNumericRole = Qt::UserRole + 2;     // bool: numeric column
constexpr int ColumnDetailRole = Qt::UserRole + 3;      // QString: "numeric", "12 levels"

// A model as a card: name, the terms it adds to the previous model, its formula and a summary line.
struct ModelCardInfo
{
	QString name, added, formula, meta;
};

} // namespace phonometrica

#endif // PHONOMETRICA_ANALYSIS_VIEW_INTERNAL_HPP
