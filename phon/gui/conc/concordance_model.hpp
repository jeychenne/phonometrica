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
 * Created: 27/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: QAbstractTableModel adapter around a Concordance object. This avoids the manual wxGrid synchronisation     *
 *          of the wx version and gives us free sorting/selection through QTableView.                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_CONCORDANCE_MODEL_HPP
#define PHONOMETRICA_CONCORDANCE_MODEL_HPP

#include <QAbstractTableModel>
#include <phon/gui/data_table_display.hpp>
#include <QFont>
#include <phon/application/conc/concordance.hpp>

namespace phonometrica {

class ConcordanceModel final : public QAbstractTableModel
{
	Q_OBJECT

public:

	explicit ConcordanceModel(Handle<Concordance> conc, QObject *parent = nullptr);

	// The match a row belongs to, in long layout (an int; -1 in wide layout, where each row is a match).
	static constexpr int MatchRole = Qt::UserRole + 50;

	// Whether a cell is the same on every row of its match in long layout (file, times, context...): everything but
	// the measurements and their times (a bool). The view shows such cells on the first row of each match only.
	static constexpr int MatchLevelRole = Qt::UserRole + 51;

	int rowCount(const QModelIndex &parent = QModelIndex()) const override;

	int columnCount(const QModelIndex &parent = QModelIndex()) const override;

	QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

	bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;

	QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

	bool setHeaderData(int section, Qt::Orientation orientation, const QVariant &value, int role = Qt::EditRole) override;

	// Set the unit of column `section` (empty removes it) and update the header.
	void setUnit(int section, const QString &unit);

	Qt::ItemFlags flags(const QModelIndex &index) const override;

	// Remove a match (0-based match index, not a display row: in long layout a match spans several rows) and
	// notify the view. Returns the removed match data (match + context cache + aux-column cells) for undo support.
	Concordance::RemovedRow removeMatch(int match_index);

	// Restore a previously removed match at the given 0-based match index.
	void restoreMatch(int match_index, Concordance::RemovedRow data);

	// Refresh a single row (e.g. after editing an event).
	void refreshRow(int row);

	/// Emit dataChanged() after a cell of `row` was edited (for all the rows of the match in long layout).
	void emitRowChanged(int row);

	// Refresh all data (e.g. after a set operation or column structure change).
	void refreshAll();

	Handle<Concordance> concordance() const { return m_conc; }

	// Write a cell directly, bypassing the cellEdited signal. Used by undo/redo
	// commands to re-apply or revert an edit without re-recording it.
	bool applyCellEdit(int row, int col, const QString &text);

signals:

	// Emitted after a successful user-driven cell edit via setData(). The view
	// catches this to push an EditCellCommand onto the undo stack. Not emitted
	// for applyCellEdit() calls from undo/redo machinery itself.
	void cellEdited(int row, int col, QString old_text, QString new_text);

private:

	Handle<Concordance> m_conc;

	// How the cells are shown (numbers rounded for display, column types); learnt lazily, forgotten on changes.
	mutable ColumnDisplay m_display;
	QFont m_bold_font;
	QFont m_match_font;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONCORDANCE_MODEL_HPP
