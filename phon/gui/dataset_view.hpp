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
 * Purpose: View for displaying and interacting with tabular datasets (CSV files). Provides a toolbar with save,       *
 *          CSV export, delete rows, delete columns, filtering, subset creation, and analysis actions. Data is          *
 *          displayed in a QTableView backed by DatasetModel with a DataFilterProxyModel for sorting and filtering.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_DATASET_VIEW_HPP
#define PHONOMETRICA_DATASET_VIEW_HPP

#include <QTableView>
#include <QToolBar>
#include <QLabel>
#include <QAction>
#include <phon/gui/view.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/dataset_model.hpp>
#include <phon/gui/data_filter.hpp>
#include <phon/gui/filter_bar.hpp>
#include <phon/gui/outlier_dialog.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/third_party/sigslot/signal.hpp>

namespace phonometrica {

class DatasetView final : public View
{
	Q_OBJECT

public:

	explicit DatasetView(Handle<Dataset> ds, QWidget *parent = nullptr);

	QString label() const override;
	String path() const override;
	Document* document() const override { return m_ds.get(); }
	bool isModified() const override;
	bool save() override;
	void discardChanges() override;
	QString helpAnchor() const override { return QStringLiteral("dataset"); }

	QTableView *dataTableView() const override { return m_table; }

	// Public helpers for undo/redo commands.
	DatasetModel *dsModel() const { return m_model; }
	void refreshAfterChange();
	void columnsAdded(int count) override;

	// Select and scroll to a specific source-model row (0-based) and focus
	// the table. Used by AnalysisView's click-to-source flow on the EDA
	// plot. If the row is currently filtered out by an active filter, no
	// selection is made and the function returns false; the caller is
	// expected to surface a message to the user. Returns true on success.
	// Out-of-range row indices are silently ignored (returns false).
	bool selectSourceRow(int source_row);

signals:

	void requestAnalysis(Handle<DataTable> source);
	void datasetCreated(Handle<Dataset> ds);
	void concordanceCreated(Handle<Concordance> conc);

private slots:

	void onDeleteRows();
	void onDeleteColumns();
	void onExport(TableFormat format);
	void updateNotes();

	void onUnion();
	void onIntersection();
	void onComplement();
	void onMerge();

	void onToggleFilter();
	void onClearFilters();
	void onCreateSubset();
	void onAddMetricColumn();
	void onAddBooleanColumn();
	void onNormalizeVowels();
	void onConvertToSemitones();

	void onContextMenu(const QPoint &pos);
	void onRenameColumn(int section);
	void onRecodeColumn(int section);
	void onTransformColumn(int section);
	void onFormulaColumn();
	void openFormulaDialog(const QList<int> &initial);
	void onConvertToText(int section);
	void onDuplicateColumn(int section);
	void onMoveColumn(int section);

private:

	void setupUi();
	void updateCountLabel();
	// Give the filter bar the current columns: its rules stay on theirs. Call it after any change of the columns, once
	// the model is up to date.
	void setupFilterBar();
	QStringList columnHeaders() const;
	void deleteColumns(const QList<int> &cols);   // sorted
	int selectedRow() const;
	int selectedColumn() const;
	QList<int> selectedRows() const;
	QList<int> selectedColumns() const;
	Handle<Dataset> pickDataset(const QString &title);
	Handle<DataTable> pickDataTable(const QString &title);

	DatasetModel *m_model = nullptr;

	// Auto-disconnects when the view is destroyed, so scripts that call
	// append() and trigger Project::updated() will refresh this view.
	sigslot::scoped_connection m_project_update_conn;
	DataFilterProxyModel *m_proxy = nullptr;
	FilterBar *m_filter_bar = nullptr;
	QTableView *m_table = nullptr;
	QToolBar *m_toolbar = nullptr;
	QLabel *m_count_label = nullptr;
	QLabel *m_notes_label = nullptr;  // see Dataset::reading_notes()
	QAction *m_filter_action = nullptr;
	QAction *m_clear_filter_action = nullptr;
	QAction *m_subset_action = nullptr;
	FilterActions m_filter_actions;

	Handle<Dataset> m_ds;
};

} // namespace phonometrica

#endif // PHONOMETRICA_DATASET_VIEW_HPP
