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
 * Purpose: Building blocks shared by the query editors: sections drawn as cards, the two scrolling columns,           *
 *          the header (query name, help) and the footer (save, cancel, search).                                       *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_QUERY_EDITOR_KIT_HPP
#define PHONOMETRICA_QUERY_EDITOR_KIT_HPP

#include <functional>
#include <QList>
#include <phon/application/property.hpp>
#include <QString>
#include <QWidget>

class QDialog;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;

class QComboBox;
class QLineEdit;
class QListWidget;

namespace phonometrica {

class PropertyWidget;
class Query;

// A titled part of a query editor: a heading in small capitals above a card. Lay out the content on body().
class QuerySection : public QWidget
{
	Q_OBJECT

public:

	explicit QuerySection(const QString &title, QWidget *parent = nullptr);

	QWidget *body() const { return m_body; }

private:

	QWidget *m_body;
};

// The query editors' window: margins, the header with the query name and a help button, two columns that scroll
// independently (search and measurement settings on the left, file filters on the right) and the button row.
namespace query_kit {

// Margins and spacing of the dialog, and its header row. Returns the main layout.
QVBoxLayout *setupDialog(QDialog *dialog, QLineEdit *name_edit, const QString &help_page);

// The two columns, left wider than right.
QWidget *makeColumns(const QList<QWidget *> &left, const QList<QWidget *> &right);

// Save and Save as on the left, Cancel and Search (the default, primary button) on the right.
QWidget *makeFooter(QPushButton *&save, QPushButton *&save_as, QPushButton *&cancel, QPushButton *&search);

// Give the dialog a comfortable size: at least what its columns need (the layout keeps that as the minimum).
void fitDialog(QDialog *dialog);

// The "File properties" section: one filter per property category of the project, one below the other. Each
// filter is appended to `properties`; `modified` is called when the user changes one.
QWidget *makePropertiesSection(Array<PropertyWidget *> &properties, QObject *context, std::function<void()> modified);

// Show the file filters of `query` in an editor: the description filter, the property filters and the checked files.
void loadFilters(const Query &query, QComboBox *desc_op, QLineEdit *desc_edit, const Array<PropertyWidget *> &properties,
                 QListWidget *files);

// A label for a field of a section, in the secondary text colour.
QLabel *fieldLabel(const QString &text, QWidget *parent = nullptr);

// The default measurement points ("25 50 75") and step in milliseconds ("5"), as the query classes define them.
QString defaultPointsText();
QString defaultStepText();

// Spacing inside a section's card.
constexpr int CARD_SPACING = 8;

// How narrow the splitter can make a column (it then scrolls horizontally).
constexpr int MIN_COLUMN_WIDTH = 160;

} // namespace query_kit

} // namespace phonometrica

#endif // PHONOMETRICA_QUERY_EDITOR_KIT_HPP
