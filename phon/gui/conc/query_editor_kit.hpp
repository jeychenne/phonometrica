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
 *          the header (query name, help), the footer (save, cancel, search) and the script run after the query.       *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_QUERY_EDITOR_KIT_HPP
#define PHONOMETRICA_QUERY_EDITOR_KIT_HPP

#include <functional>
#include <QList>
#include <phon/application/property.hpp>
#include <phon/application/conc/query.hpp>
#include <QString>
#include <QWidget>

class QRadioButton;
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

class ConstraintListWidget;
class PropertyWidget;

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

// The "Script" section: a script that is run after the search, with the concordance in the variable `concordance`, so
// that it can add columns with add_columns(). It is chosen among the scripts of the project, or in another file.
class QueryScriptSection : public QuerySection
{
public:

	explicit QueryScriptSection(QWidget *parent = nullptr);

	void load(const Query &query);

	// Sets the script of `query`, or removes it if none is chosen.
	void store(Query &query) const;

	// False, after telling the user, if the file of the script does not exist.
	bool validate(QWidget *parent) const;

private:

	// The path of the script; empty if there is none.
	QString path() const;

	// Choose the script `path` (none if it is empty), after adding it to the list if it is not in it.
	void select(const QString &path);

	// Choose a script that is not in the list.
	void browse();

	QComboBox *m_combo;
};

// The query editors' window: margins, the header with the query name and a help button, two columns that scroll
// independently (search and measurement settings on the left, file filters on the right) and the button row.
namespace query_kit {

// Margins and spacing of the dialog, and its header row. Returns the main layout.
QVBoxLayout *setupDialog(QDialog *dialog, QLineEdit *name_edit, const QString &help_page);

// The two columns, left wider than right.
QWidget *makeColumns(const QList<QWidget *> &left, const QList<QWidget *> &right);

// The IPA keyboard, added at the end of `layout` (the main layout of the dialog) and hidden until the user switches it on
// with the button of `constraints`. The IPA panel of the main window cannot be used while a query editor is open, since
// the editors are modal.
void addIpaKeyboard(QDialog *dialog, QVBoxLayout *layout, ConstraintListWidget *constraints);

// Save and Save as on the left, Cancel and Search (the default, primary button) on the right.
QWidget *makeFooter(QPushButton *&save, QPushButton *&save_as, QPushButton *&cancel, QPushButton *&search);

// "Save as" of the query editors. Asks for a file and writes the query shown in the editor to it; `parse` stores what the
// editor shows in its query (the one that `set_query` last gave it).
//
// A query that already has a file keeps it and stays in the project, without the changes made in the editor: the new file
// is a second query, added to the same folder, and `set_query` makes it the one being edited. If its name was not changed, the new query is
// named after its file, since the file manager shows the names of the queries.
void saveQueryAs(QWidget *parent, QLineEdit *name_edit, const QString &title, Handle<Query> query,
                 const std::function<void(const Handle<Query> &)> &set_query, const std::function<void()> &parse);

// The same, for an editor whose query is `query`, of any of the query classes.
template<class T>
void saveQueryAs(QWidget *parent, QLineEdit *name_edit, const QString &title, Handle<T> &query, const std::function<void()> &parse)
{
	saveQueryAs(parent, name_edit, title, handle_cast<Query>(query),
	            [&query](const Handle<Query> &other) { query = handle_cast<T>(other); }, parse);
}

// Give the dialog a comfortable size: at least what its columns need (the layout keeps that as the minimum).
void fitDialog(QDialog *dialog);

// The "File properties" section: one filter per property category of the annotations, one below the other. Each
// filter is appended to `properties`; `modified` is called when the user changes one.
QWidget *makePropertiesSection(Array<PropertyWidget *> &properties, QObject *context, std::function<void()> modified);

// Show the file filters of `query` in an editor: the description filter, the property filters and the checked files.
void loadFilters(const Query &query, QComboBox *desc_op, QLineEdit *desc_edit, const Array<PropertyWidget *> &properties,
                 QListWidget *files);

// A label for a field of a section, in the secondary text colour.
QLabel *fieldLabel(const QString &text, QWidget *parent = nullptr);

// Check the kind of context chosen in the preferences.
void selectDefaultContext(QRadioButton *none, QRadioButton *labels, QRadioButton *event, QRadioButton *kwic);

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
