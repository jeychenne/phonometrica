// Phonometrica — QAbstractTableModel adapter around a Dataset object.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Provides free sorting/selection through QTableView.

#ifndef PHONOMETRICA_DATASET_MODEL_HPP
#define PHONOMETRICA_DATASET_MODEL_HPP

#include <QAbstractTableModel>
#include <phon/application/dataset.hpp>
#include <phon/gui/data_table_display.hpp>

namespace phonometrica {

class DatasetModel final : public QAbstractTableModel
{
	Q_OBJECT

public:

	explicit DatasetModel(Handle<Dataset> ds, QObject *parent = nullptr);

	int rowCount(const QModelIndex &parent = QModelIndex()) const override;

	int columnCount(const QModelIndex &parent = QModelIndex()) const override;

	QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

	bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;

	// Write a cell without emitting cellEdited: used by undo and redo.
	bool applyCellEdit(int row, int col, const QString &text);

	QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

	bool setHeaderData(int section, Qt::Orientation orientation, const QVariant &value, int role = Qt::EditRole) override;

	// Set the unit of column `section` (empty removes it) and update the header.
	void setUnit(int section, const QString &unit);

	Qt::ItemFlags flags(const QModelIndex &index) const override;

	// Remove a row and notify the view.
	void removeRow(int row);

	// Remove a row and return saved state for undo.
	Dataset::SavedRow extractRow(int row);

	// Restore a previously extracted row.
	void insertRow(int row, const Dataset::SavedRow &data);

	// Remove a column and return saved state for undo.
	Dataset::SavedColumn extractColumn(int col);

	// Restore a previously extracted column.
	void insertColumn(int col, Dataset::SavedColumn data);

	// Refresh all data (e.g. after structural changes).
	void refreshAll();

	Handle<Dataset> dataset() const { return m_ds; }

signals:

	// The user changed a cell: the view records the change, so that it can be undone.
	void cellEdited(int row, int col, QString old_text, QString new_text);

private:

	Handle<Dataset> m_ds;

	// How the cells are shown (numbers rounded for display, column types); learnt lazily, forgotten on changes.
	mutable ColumnDisplay m_display;
};

} // namespace phonometrica

#endif // PHONOMETRICA_DATASET_MODEL_HPP
