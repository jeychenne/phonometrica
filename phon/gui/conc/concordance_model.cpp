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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QColor>
#include <phon/gui/unit_header_view.hpp>
#include <phon/gui/conc/concordance_model.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/font_helpers.hpp>

namespace phonometrica {

ConcordanceModel::ConcordanceModel(Handle<Concordance> conc, QObject *parent) :
	QAbstractTableModel(parent), m_conc(std::move(conc)),
	m_display([this](intptr_t col) {
		ColumnDisplay::Hint hint;
		// Measurements, times and durations are already written with the precision of the query (and of the Hz
		// decimals preference): shown as they are.
		if (m_conc->is_measurement_column(col) || m_conc->is_time(col) || m_conc->is_measurement_time_column(col) ||
		    m_conc->is_duration_column(col) || m_conc->is_layer(col))
		{
			hint.kind = ColumnKind::Numeric;
			hint.shorten = false;
		}
		else if (m_conc->is_target(col) || m_conc->is_left_context(col) || m_conc->is_right_context(col) ||
		         m_conc->is_file_info_column(col))
		{
			hint.kind = ColumnKind::Text;
			hint.shorten = false;
		}
		// Other columns (imported, computed, properties): numeric if all their values are numbers.
		return hint;
	})
{
	// The text of the matches (targets and contexts) in a monospaced font that covers the IPA: when the contexts have a
	// given number of characters, they line up from one row to the next, and so do the targets between them. The other
	// columns in the interface font.
	m_match_font = ipaMonoFont();
	m_bold_font = m_match_font;
	m_bold_font.setBold(true);

	// What was learnt about the columns no longer holds once the data or the columns change.
	auto forget = [this]() { m_display.reset(); };
	connect(this, &QAbstractItemModel::dataChanged, this, forget);
	connect(this, &QAbstractItemModel::modelReset, this, forget);
	connect(this, &QAbstractItemModel::rowsInserted, this, forget);
	connect(this, &QAbstractItemModel::rowsRemoved, this, forget);
	connect(this, &QAbstractItemModel::columnsInserted, this, forget);
	connect(this, &QAbstractItemModel::columnsRemoved, this, forget);
	connect(this, &QAbstractItemModel::layoutChanged, this, forget);
	connect(this, &QAbstractItemModel::headerDataChanged, this, forget);
}

int ConcordanceModel::rowCount(const QModelIndex &) const
{
	return (int) m_conc->row_count();
}

int ConcordanceModel::columnCount(const QModelIndex &) const
{
	return (int) m_conc->column_count();
}

QVariant ConcordanceModel::data(const QModelIndex &index, int role) const
{
	if (!index.isValid()) return {};
	// The column set can change before the view is reset (e.g. a file's properties were edited and the resync is
	// still queued): never ask the concordance for a cell that no longer exists.
	if (index.row() >= rowCount() || index.column() >= columnCount()) return {};

	intptr_t row = index.row();
	intptr_t col = index.column();

	switch (role)
	{
		case Qt::DisplayRole:
		{
			auto text = m_conc->get_cell(row, col);
			return m_display.display(*m_conc, col, QString::fromUtf8(text.data(), (int) text.size()));
		}
		case Qt::EditRole:
		{
			// The cell's text: for editing and copying. Measurements are rounded to the display precision here;
			// filtering, sorting and statistics read NumberRole.
			auto text = m_conc->get_cell(row, col);
			return QString::fromUtf8(text.data(), (int) text.size());
		}
		case NumberRole:
			return m_conc->get_number(row, col);
		case Qt::ToolTipRole:
		{
			// The full value of a number shown rounded, and the full text of a context (the column may cut it).
			auto text = m_conc->get_cell(row, col);
			QString raw = QString::fromUtf8(text.data(), (int) text.size());
			if ((m_conc->is_left_context(col) || m_conc->is_right_context(col)) && !raw.isEmpty())
				return raw;
			return m_display.display(*m_conc, col, raw) != raw ? QVariant(raw) : QVariant();
		}
		case Qt::TextAlignmentRole:
		{
			if (m_conc->is_layer(col) || m_conc->is_target(col))
				return QVariant(Qt::AlignCenter);
			// Numbers on the right, so that they line up (as in datasets).
			if (m_conc->is_time(col) || m_conc->is_left_context(col) || m_display.kind(*m_conc, col) == ColumnKind::Numeric)
				return QVariant(Qt::AlignRight | Qt::AlignVCenter);
			return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
		}
		case Qt::FontRole:
		{
			if (m_conc->is_target(col))
				return m_conc->highlight_targets() ? m_bold_font : m_match_font;
			if (m_conc->is_left_context(col) || m_conc->is_right_context(col))
				return m_match_font;
			if (m_display.kind(*m_conc, col) == ColumnKind::Numeric)
				return ColumnDisplay::numberFont();
			return {};
		}
		case MatchRole:
			return m_conc->is_long_layout() ? int(m_conc->match_for_row(row)) : -1;
		case MatchLevelRole:
			return !m_conc->is_measurement_column(col) && !m_conc->is_measurement_time_column(col)
			       && !m_conc->is_point_aux(col);
		case Qt::ForegroundRole:
		{
			if (m_conc->highlight_targets() && m_conc->is_target(col))
				return Theme::color(ThemeRole::Emphasis);
			return {};
		}
		default:
			return {};
	}
}

bool ConcordanceModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
	if (!index.isValid() || role != Qt::EditRole) return false;

	intptr_t row = index.row();
	intptr_t col = index.column();

	if (!m_conc->is_editable_cell(col)) return false;

	// Snapshot the old display text before writing, so the view can record an
	// undoable command that round-trips via get_cell/set_cell.
	auto old_text_utf8 = m_conc->get_cell(row, col);
	QString old_text = QString::fromUtf8(old_text_utf8.data(), (int) old_text_utf8.size());
	QString new_text = value.toString();

	// No-op if nothing changed.
	if (new_text == old_text) return true;

	try
	{
		auto text = String(new_text.toUtf8().constData());
		m_conc->set_cell(row, col, text);
		Document::file_modified();

		emitRowChanged(index.row());

		emit cellEdited(index.row(), index.column(), old_text, new_text);
		return true;
	}
	catch (...)
	{
		return false;
	}
}

bool ConcordanceModel::applyCellEdit(int row, int col, const QString &text)
{
	// Used by EditCellCommand::execute()/undo(). Does the same work as setData()
	// but without emitting cellEdited (which would re-record the command and
	// corrupt the undo stack).
	if (row < 0 || row >= rowCount() || col < 0 || col >= columnCount()) return false;

	if (!m_conc->is_editable_cell(col)) return false;

	try
	{
		auto s = String(text.toUtf8().constData());
		m_conc->set_cell(row, col, s);
		Document::file_modified();

		emitRowChanged(row);
		return true;
	}
	catch (...)
	{
		return false;
	}
}

void ConcordanceModel::emitRowChanged(int row)
{
	// The whole row, so that derived columns (ERB/Bark/ST for measurements and aux measurement columns) update too. In
	// long layout, all the rows of the match: they share the cells that hold one value per match.
	int first = row, last = row;
	if (m_conc->is_long_layout())
	{
		auto match = m_conc->match_for_row(row);
		first = int(m_conc->first_row_for_match(match));
		last = first + int(m_conc->point_count(match)) - 1;
	}
	emit dataChanged(index(first, 0), index(last, columnCount() - 1));
}

QVariant ConcordanceModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (orientation == Qt::Horizontal)
	{
		if (section >= columnCount()) return {};
		if (role == Qt::DisplayRole)
		{
			auto text = m_conc->get_header(section);
			return QString::fromUtf8(text.data(), (int) text.size());
		}
		if (role == UnitHeaderView::KindRole)
			return int(m_display.kind(*m_conc, section));
		if (role == ColumnOriginRole)
			return originText(m_conc->get_origin(section));
		if (role == UnitHeaderView::UnitRole || role == Qt::ToolTipRole)
		{
			auto unit = m_conc->get_unit(section);
			QString qunit = QString::fromUtf8(unit.data(), (int) unit.size());
			if (role == UnitHeaderView::UnitRole) return qunit;
			return qunit.isEmpty() ? QVariant() : QVariant(tr("Unit: %1").arg(qunit));
		}
		if (role == Qt::EditRole)
		{
			// Return the default (non-aliased) header for editing
			auto text = m_conc->get_default_header(section);
			return QString::fromUtf8(text.data(), (int) text.size());
		}
	}

	if (orientation == Qt::Vertical && role == Qt::DisplayRole)
	{
		return section + 1;
	}

	return {};
}

bool ConcordanceModel::setHeaderData(int section, Qt::Orientation orientation, const QVariant &value, int role)
{
	if (orientation != Qt::Horizontal || role != Qt::EditRole) return false;

	auto default_hdr = m_conc->get_default_header(section);
	auto new_name = String(value.toString().toUtf8().constData());

	if (new_name.empty() || new_name == default_hdr) {
		// Revert to default
		m_conc->clear_header_alias(default_hdr);
	}
	else {
		try {
			m_conc->set_header_alias(default_hdr, new_name);
		}
		catch (std::exception &) {
			// The name is already used by another column. The view checks this before renaming; an exception must
			// not escape into Qt's event loop.
			return false;
		}
	}

	// Both alias mutators set m_content_modified on the concordance; broadcast
	// so the file manager and all tab titles pick up the asterisk.
	Document::file_modified();

	emit headerDataChanged(Qt::Horizontal, section, section);
	return true;
}

Qt::ItemFlags ConcordanceModel::flags(const QModelIndex &index) const
{
	auto base = QAbstractTableModel::flags(index);
	if (!index.isValid()) return base;

	intptr_t col = index.column();

	if (m_conc->is_editable_cell(col)) {
		return base | Qt::ItemIsEditable;
	}

	return base;
}

Concordance::RemovedRow ConcordanceModel::removeMatch(int match_index)
{
	if (m_conc->is_long_layout())
	{
		// In long layout a match spans several display rows.
		beginResetModel();
		auto data = m_conc->remove_match(match_index);
		endResetModel();
		return data;
	}
	auto ncol = columnCount();
	beginRemoveRows(QModelIndex(), match_index, match_index);
	auto data = m_conc->remove_match(match_index);
	endRemoveRows();
	// The removed match may have been the only one with a value for some property, whose column then disappears.
	if (columnCount() != ncol) {
		beginResetModel();
		endResetModel();
	}
	return data;
}

void ConcordanceModel::restoreMatch(int match_index, Concordance::RemovedRow data)
{
	if (m_conc->is_long_layout())
	{
		beginResetModel();
		m_conc->restore_match(match_index, std::move(data));
		endResetModel();
		return;
	}
	auto ncol = columnCount();
	beginInsertRows(QModelIndex(), match_index, match_index);
	m_conc->restore_match(match_index, std::move(data));
	endInsertRows();
	if (columnCount() != ncol) {
		beginResetModel();
		endResetModel();
	}
}

void ConcordanceModel::refreshRow(int row)
{
	emit dataChanged(index(row, 0), index(row, columnCount() - 1));
}

void ConcordanceModel::refreshAll()
{
	beginResetModel();
	endResetModel();
}

void ConcordanceModel::setUnit(int section, const QString &unit)
{
	m_conc->set_unit(section, String(unit.toUtf8().constData()));
	Document::file_modified();
	emit headerDataChanged(Qt::Horizontal, section, section);
}

} // namespace phonometrica
