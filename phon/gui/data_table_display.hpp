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
 * Purpose: How the data tables (datasets, concordances) are shown, shared by their views: numbers rounded for         *
 *          display, the type of each column, the look of the table, the row counts and the filter actions.            *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_DATA_TABLE_DISPLAY_HPP
#define PHONOMETRICA_DATA_TABLE_DISPLAY_HPP

#include <functional>
#include <vector>
#include <QFont>
#include <QRectF>
#include <QString>
#include <Qt>

class QAction;
class QHBoxLayout;
class QLabel;
class QMenu;
class QPainter;
class QTableView;
class QToolBar;

namespace phonometrica {

class DataTable;
class View;
struct ColumnOrigin;
enum class TableFormat;

// Header data role that gives how a column was computed (a QString such as "log(Duration)", empty if it was not).
constexpr int ColumnOriginRole = Qt::UserRole + 42;

// Cell data role that gives the cell as a number (a double, NaN if the cell is missing or not numeric), at the
// precision the table stores it (DataTable::get_number()). A concordance's text, even in Qt::EditRole, is rounded to
// the display precision: filtering, sorting and statistics compare numbers through this role.
constexpr int NumberRole = Qt::UserRole + 43;

// The formula of a computed column, with its source column in place of x: "log(Duration)".
QString originText(const ColumnOrigin &origin);

// The type of a column, as shown by a badge in its header: "#" for numbers, "Aa" for text.
enum class ColumnKind
{
	Unknown,
	Numeric,
	Text
};

// How a model shows the cells of its table. Long decimals are shortened for display (38.1150677889 → 38.12), with as
// many decimals as the column's magnitude calls for; the full value stays available for editing, filtering, sorting
// and copying (the model's EditRole). Values that already have few decimals, integers and text are shown as they are,
// so that codes such as "002" keep their zeros.
class ColumnDisplay
{
public:

	// What the model knows about a column: its kind if known, and whether its numbers may be shortened. With an
	// Unknown kind, the column is numeric if all its non-missing cells are numbers.
	struct Hint
	{
		ColumnKind kind = ColumnKind::Unknown;
		bool shorten = true;
	};

	using HintFunction = std::function<Hint(intptr_t column)>;

	explicit ColumnDisplay(HintFunction hint);

	// Forget what was learnt about the columns (the data or the columns changed).
	void reset();

	ColumnKind kind(const DataTable &table, intptr_t column);

	// The text to show for the cell whose stored text is `raw`.
	QString display(const DataTable &table, intptr_t column, const QString &raw);

	// The font of the cells of a data table, text and numbers alike: Noto Sans (bundled), which covers the IPA with
	// well-placed diacritics (Inter, the interface font, draws them cramped), then the fonts of ipaFont() for anything
	// it lacks. Digits have equal widths (tabular figures), so that numbers line up; in Noto Sans they look the same as
	// in text, unlike Inter's.
	static QFont cellFont();

private:

	struct Column
	{
		bool known = false;
		ColumnKind kind = ColumnKind::Unknown;
		int decimals = -1;   // decimals shown; -1: show the cells as they are
	};

	const Column &column(const DataTable &table, intptr_t j);

	HintFunction m_hint;
	std::vector<Column> m_columns;
};

// A column's type as a small badge: "#" (numeric) or "Aa" (text), on a rounded tile.
void paintTypeBadge(QPainter *painter, const QRectF &rect, bool numeric);

// Width of the badge, and the gap after it.
constexpr int TYPE_BADGE_WIDTH = 22;
constexpr int TYPE_BADGE_GAP = 6;

// The common look of a data table's view: lines between rows only, row numbers in the secondary colour.
void setupDataTableView(QTableView *table);

// The strip above a data table's rows: the count of rows (or matches) as a chip on the left, with room under it so
// that it does not touch the table's header. Views add their own controls on its right (e.g. the active target of a
// concordance). `count` receives the chip's label.
QHBoxLayout *makeCountStrip(QLabel *&count);

// "1 row", "1,409 rows": a number with the singular or plural noun.
QString countText(qint64 n, const QString &one, const QString &many);

// The filter commands of a data table's toolbar: the Filter toggle, then Clear and Subset, shown only when there
// are filter rules (Subset: when they hide rows).
struct FilterActions
{
	QAction *toggle = nullptr;
	QAction *clear = nullptr;
	QAction *subset = nullptr;

	void add(QToolBar *toolbar, View *view, const QString &subset_tooltip);
	void update(bool has_rules, bool filtered);
};

// Keep the entry of the default format (Preferences > General) first in a menu that starts with the two formats. The
// preference may change while the view is open.
void showDefaultFormatFirst(QMenu *menu, QAction *xlsx, QAction *csv);

// The export button of a data table's toolbar: a click exports in the default format, and its arrow opens a menu with the
// formats, starting with the default one.
void addExportButton(QToolBar *toolbar, View *view, const QString &tooltip, std::function<void(TableFormat)> export_table);

} // namespace phonometrica

#endif // PHONOMETRICA_DATA_TABLE_DISPLAY_HPP
