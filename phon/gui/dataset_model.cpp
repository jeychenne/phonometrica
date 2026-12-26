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
 * Created: 31/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/gui/unit_header_view.hpp>
#include <phon/gui/dataset_model.hpp>

namespace phonometrica {

DatasetModel::DatasetModel(Handle<Dataset> ds, QObject *parent) :
	QAbstractTableModel(parent), m_ds(std::move(ds)),
	m_display([this](intptr_t col) {
		// The dataset knows its column types: numbers may be shortened, text is shown as it is.
		ColumnDisplay::Hint hint;
		hint.kind = m_ds->is_numeric(col) ? ColumnKind::Numeric : ColumnKind::Text;
		return hint;
	})
{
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

int DatasetModel::rowCount(const QModelIndex &) const
{
	return (int) m_ds->row_count();
}

int DatasetModel::columnCount(const QModelIndex &) const
{
	return (int) m_ds->column_count();
}

QVariant DatasetModel::data(const QModelIndex &index, int role) const
{
	if (!index.isValid()) return {};

	intptr_t row = index.row();
	intptr_t col = index.column();

	switch (role)
	{
		case Qt::DisplayRole:
		{
			auto text = m_ds->get_cell(row, col);
			return m_display.display(*m_ds, col, QString::fromUtf8(text.data(), (int) text.size()));
		}
		case Qt::EditRole:
		{
			// The stored value, in full: for editing and copying.
			auto text = m_ds->get_cell(row, col);
			return QString::fromUtf8(text.data(), (int) text.size());
		}
		case NumberRole:
			return m_ds->get_number(row, col);
		case Qt::ToolTipRole:
		{
			// The full value of a number shown rounded.
			auto text = m_ds->get_cell(row, col);
			QString raw = QString::fromUtf8(text.data(), (int) text.size());
			return m_display.display(*m_ds, col, raw) != raw ? QVariant(raw) : QVariant();
		}
		case Qt::FontRole:
			return ColumnDisplay::cellFont();
		case Qt::TextAlignmentRole:
		{
			if (m_ds->is_numeric(col))
				return QVariant(Qt::AlignRight | Qt::AlignVCenter);
			return QVariant(Qt::AlignLeft | Qt::AlignVCenter);
		}
		default:
			return {};
	}
}

bool DatasetModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
	if (!index.isValid() || role != Qt::EditRole) return false;

	auto shown = m_ds->get_cell(index.row(), index.column());
	if (value.toString() == QString::fromUtf8(shown.data(), (int) shown.size())) return true;
	// Numbers are kept in full, so that undoing the change gives back exactly the same value.
	auto old_cell = m_ds->csv_cell(index.row(), index.column());
	auto old_text = QString::fromUtf8(old_cell.data(), (int) old_cell.size());
	if (!applyCellEdit(index.row(), index.column(), value.toString())) return false;

	// The text that was stored, which may be written differently ("NA" is a missing number).
	auto new_cell = m_ds->csv_cell(index.row(), index.column());
	emit cellEdited(index.row(), index.column(), old_text, QString::fromUtf8(new_cell.data(), (int) new_cell.size()));
	return true;
}

bool DatasetModel::applyCellEdit(int row, int col, const QString &value)
{
	if (row < 0 || row >= rowCount() || col < 0 || col >= columnCount()) return false;

	try
	{
		auto text = String(value.toUtf8().constData());
		m_ds->set_cell(row, col, text);
		m_ds->set_content_modified(true);
		Document::file_modified();
		emit dataChanged(this->index(row, 0), this->index(row, columnCount() - 1));
		return true;
	}
	catch (...)
	{
		return false;
	}
}

QVariant DatasetModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (orientation == Qt::Horizontal && (role == Qt::DisplayRole || role == Qt::EditRole))
	{
		auto text = m_ds->get_header(section);
		return QString::fromUtf8(text.data(), (int) text.size());
	}
	if (orientation == Qt::Horizontal && section < columnCount() && role == UnitHeaderView::KindRole)
		return int(m_display.kind(*m_ds, section));
	if (orientation == Qt::Horizontal && section < columnCount() && role == ColumnOriginRole)
		return originText(m_ds->get_origin(section));
	if (orientation == Qt::Horizontal && section < columnCount() && (role == UnitHeaderView::UnitRole || role == Qt::ToolTipRole))
	{
		auto unit = m_ds->get_unit(section);
		QString qunit = QString::fromUtf8(unit.data(), (int) unit.size());
		if (role == UnitHeaderView::UnitRole) return qunit;
		return qunit.isEmpty() ? QVariant() : QVariant(tr("Unit: %1").arg(qunit));
	}

	if (orientation == Qt::Vertical && role == Qt::DisplayRole)
	{
		return section + 1;
	}

	return {};
}

bool DatasetModel::setHeaderData(int section, Qt::Orientation orientation, const QVariant &value, int role)
{
	if (orientation != Qt::Horizontal || role != Qt::EditRole) return false;

	auto new_name = value.toString().trimmed();
	if (new_name.isEmpty()) return false;

	try {
		m_ds->set_header(section, String(new_name.toUtf8().constData()));
	}
	catch (std::exception &) {
		// The name is already used by another column. The view checks this before renaming; an exception must not
		// escape into Qt's event loop.
		return false;
	}
	m_ds->set_content_modified(true);
	Document::file_modified();
	emit headerDataChanged(Qt::Horizontal, section, section);
	return true;
}

Qt::ItemFlags DatasetModel::flags(const QModelIndex &index) const
{
	auto base = QAbstractTableModel::flags(index);
	if (!index.isValid()) return base;

	return base | Qt::ItemIsEditable;
}

void DatasetModel::removeRow(int row)
{
	beginRemoveRows(QModelIndex(), row, row);
	m_ds->remove_row(row);
	endRemoveRows();
}

Dataset::SavedRow DatasetModel::extractRow(int row)
{
	beginRemoveRows(QModelIndex(), row, row);
	auto saved = m_ds->extract_row(row);
	endRemoveRows();
	return saved;
}

void DatasetModel::insertRow(int row, const Dataset::SavedRow &data)
{
	beginInsertRows(QModelIndex(), row, row);
	m_ds->insert_row(row, data);
	endInsertRows();
}

Dataset::SavedColumn DatasetModel::extractColumn(int col)
{
	beginRemoveColumns(QModelIndex(), col, col);
	auto saved = m_ds->extract_column(col);
	endRemoveColumns();
	return saved;
}

void DatasetModel::insertColumn(int col, Dataset::SavedColumn data)
{
	beginInsertColumns(QModelIndex(), col, col);
	m_ds->insert_column(col, std::move(data));
	endInsertColumns();
}

void DatasetModel::refreshAll()
{
	beginResetModel();
	endResetModel();
}

void DatasetModel::setUnit(int section, const QString &unit)
{
	m_ds->set_unit(section, String(unit.toUtf8().constData()));
	Document::file_modified();
	emit headerDataChanged(Qt::Horizontal, section, section);
}

} // namespace phonometrica
