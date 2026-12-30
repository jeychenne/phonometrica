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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: internal header shared by the files that define the methods of AnalysisView (analysis_view*.cpp): the      *
 * helpers and item data that several of them use. Not to be included elsewhere: analysis_view.hpp is the header of    *
 * the view.                                                                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
