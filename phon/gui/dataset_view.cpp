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

#include <cmath>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QAction>
#include <QMessageBox>
#include <QInputDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QGuiApplication>
#include <QClipboard>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/file_dialog.hpp>
#include <QLocale>
#include <phon/gui/dataset_view.hpp>
#include <phon/gui/unit_header_view.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/dataset_commands.hpp>
#include <phon/gui/recode_dialog.hpp>
#include <phon/gui/transform_dialog.hpp>
#include <phon/gui/convert_to_text_dialog.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/application/project.hpp>
#include <phon/analysis/column_metrics.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/application/column_formula.hpp>
#include <phon/gui/vowel_normalization_dialog.hpp>
#include <phon/gui/semitone_dialog.hpp>
#include <phon/application/vowel_normalizer.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>

namespace phonometrica {

DatasetView::DatasetView(Handle<Dataset> ds, QWidget *parent) :
	View(parent), m_ds(std::move(ds))
{
	m_ds->open(); // Ensure data is loaded from disk if not already.
	setupUi();
}

void DatasetView::setupUi()
{
	// The toolbar spans the whole width, like in the other views; the rest has a small margin.
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);
	auto *layout = new QVBoxLayout;
	layout->setContentsMargins(6, 6, 6, 6);

	// ── Toolbar ────────────────────────────────────────
	m_toolbar = new QToolBar;
	ToolbarKit::setupViewToolbar(m_toolbar);

	// Layout (like the sound and annotation views; see phon/gui/theme/README.md, section 7):
	//   Save Export | Filter Clear Subset | Edit▾ Transform▾ Combine▾ ··· Analyze  ?   (the row count is in the strip
	//   under the toolbar)
	// -- File operations (Save always first) --
	auto *save_action = m_toolbar->addAction(Theme::icon(":/icons/save.svg"), tr("Save dataset"));
	CommandRegistry::setToolTip(save_action, tr("Save dataset"), "view.save");

	auto *export_action = addCommand(m_toolbar, "data_table.export_csv", Theme::icon(":/icons/file-spreadsheet.svg"));
	export_action->setToolTip(tr("Export dataset to an Excel workbook or a CSV file..."));

	ToolbarKit::addGap(m_toolbar);

	// -- Filter / Subset --
	// Filter, then Clear and Subset (shown once there are filter rules): the same in the dataset and concordance views.
	m_filter_actions.add(m_toolbar, this, tr("Create a new dataset from the visible (filtered) rows"));
	m_filter_action = m_filter_actions.toggle;
	m_clear_filter_action = m_filter_actions.clear;
	m_subset_action = m_filter_actions.subset;

	ToolbarKit::addGap(m_toolbar);

	// -- Edit menu --
	auto *edit_menu = new QMenu(this);
	edit_menu->setToolTipsVisible(true);
	auto *del_row_action = addCommand(edit_menu, "data_table.delete_rows", Theme::icon(":/icons/grid-2x2-x.svg"));
	del_row_action->setToolTip(tr("Delete selected row(s)"));
	auto *del_col_action = addCommand(edit_menu, "dataset.delete_columns", Theme::icon(":/icons/circle-minus.svg"));
	del_col_action->setToolTip(tr("Delete selected column(s)"));
	ToolbarKit::addMenuButton(m_toolbar, QStringLiteral(":/icons/pencil-line.svg"), tr("Edit"),
	                          tr("Delete rows or columns"), edit_menu);

	// -- Transform menu --
	auto *transform_menu = new QMenu(this);
	transform_menu->setToolTipsVisible(true);
	auto *formula_action = addCommand(transform_menu, "data_table.formula_column", Theme::icon(":/icons/sigma.svg"));
	formula_action->setToolTip(tr("Compute a column from a formula over one or more numeric columns"));
	auto *metric_action = addCommand(transform_menu, "data_table.metric_column", Theme::icon(":/icons/sigma.svg"));
	metric_action->setToolTip(tr("Compute a distance metric (z-score, etc.) for outlier detection"));
	auto *norm_action = addCommand(transform_menu, "data_table.normalize_vowels", Theme::icon(":/icons/vowel-space.svg"));
	norm_action->setToolTip(tr("Apply vowel normalization (Lobanov, Nearey, Watt & Fabricius)"));

	auto *semitone_action = addCommand(transform_menu, "data_table.convert_to_semitones", Theme::icon(":/icons/pitch.svg"));
	semitone_action->setToolTip(tr("Convert pitch values to semitones, with the same reference for all, one per sex or the median of each speaker"));
	ToolbarKit::addMenuButton(m_toolbar, QStringLiteral(":/icons/sigma.svg"), tr("Transform"),
	                          tr("Add computed columns"), transform_menu);

	// -- Combine menu (set operations) --
	auto *combine_menu = new QMenu(this);
	combine_menu->setToolTipsVisible(true);
	auto *union_action = addCommand(combine_menu, "data_table.union", Theme::icon(":/icons/set-union.svg"));
	union_action->setToolTip(tr("Unite with another dataset (A \u222a B)"));
	auto *intersect_action = addCommand(combine_menu, "data_table.intersection", Theme::icon(":/icons/set-intersection.svg"));
	intersect_action->setToolTip(tr("Intersect with another dataset (A \u2229 B)"));
	auto *compl_action = addCommand(combine_menu, "data_table.complement", Theme::icon(":/icons/set-complement.svg"));
	compl_action->setToolTip(tr("Get complement (A \u2216 B)"));
	combine_menu->addSeparator();
	auto *merge_action = addCommand(combine_menu, "data_table.merge_columns", Theme::icon(":/icons/merge-tables.svg"));
	merge_action->setToolTip(tr("Horizontal merge: add columns from another table"));
	ToolbarKit::addMenuButton(m_toolbar, QStringLiteral(":/icons/set-union.svg"), tr("Combine"),
	                          tr("Combine with another dataset"), combine_menu);

	// ── Right: row count, Analyze, Help ──────────────
	ToolbarKit::addSpacer(m_toolbar);

	auto *analyze_action = new QAction(tr("Analyze"), this);
	bindCommand(analyze_action, "data_table.analyze");
	analyze_action->setToolTip(tr("Open analysis view for this dataset"));
	ToolbarKit::addPrimary(m_toolbar, analyze_action, QStringLiteral(":/icons/statistics.svg"));

	auto *help_action = m_toolbar->addAction(Theme::icon(":/icons/circle-help.svg"),
		tr("Help"));
	connect(help_action, &QAction::triggered, this, [this]() {
		HelpBrowser::showPage(helpAnchor(), this);
	});

	outer->addWidget(m_toolbar);
	outer->addLayout(layout, 1);

	// ── Filter bar (hidden by default) ────────────────
	m_model = new DatasetModel(m_ds, this);
	m_proxy = new DataFilterProxyModel(this);
	m_proxy->setSourceModel(m_model);

	// Refresh column layout when a script appends a column (Project::updated()
	// fires notify_update; the scoped_connection auto-disconnects on destruction).
	if (auto *project = Project::get()) {
		m_project_update_conn = project->notify_update.connect([this]() {
			m_model->refreshAll();
			m_table->resizeColumnsToContents();
			if (columnHeaders() != m_filter_bar->columns()) {
				setupFilterBar();
				updateCountLabel();
			}
		});
	}

	m_filter_bar = new FilterBar(m_proxy, this);
	m_filter_bar->hide();
	setupFilterBar();
	layout->addWidget(m_filter_bar);

	// Restore saved filter rules from the document.
	if (!m_ds->filter_rules().empty())
	{
		m_filter_bar->restoreRules(*m_ds);
		m_filter_bar->show();
		m_filter_action->setChecked(true);
	}

	// ── Strip under the toolbar (and the filter bar): the row count, as in the concordance view ──
	layout->addLayout(makeCountStrip(m_count_label));

	// What the user must know about the XLSX file that was read, such as formulas without a value.
	m_notes_label = new QLabel;
	m_notes_label->setObjectName(QStringLiteral("reading_notes"));
	m_notes_label->setWordWrap(true);
	m_notes_label->setTextFormat(Qt::PlainText);
	m_notes_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_notes_label->setContentsMargins(4, 0, 4, 8);
	layout->addWidget(m_notes_label);
	updateNotes();

	// ── Table ──────────────────────────────────────────
	m_table = new QTableView;
	m_table->setHorizontalHeader(new UnitHeaderView(m_table));  // names with their units
	m_table->setModel(m_proxy);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
	setupDataTableView(m_table);  // lines between rows only, rows of 28 px, quiet row numbers
	m_table->horizontalHeader()->setStretchLastSection(false);
	m_table->setContextMenuPolicy(Qt::CustomContextMenu);
	m_table->setSortingEnabled(false);

	// Sorting is handled via the header context menu (right-click),
	// not by clicking — this avoids interfering with other header interactions.
	auto *hdr = m_table->horizontalHeader();
	hdr->setSectionsClickable(false);
	hdr->setSortIndicatorShown(false);
	hdr->setContextMenuPolicy(Qt::CustomContextMenu);
	hdr->setToolTip(tr("Right-click for column options (sort, rename, recode, transform)"));

	m_table->resizeColumnsToContents();

	layout->addWidget(m_table, 1);

	updateCountLabel();

	// ── Connections ────────────────────────────────────
	connect(save_action, &QAction::triggered, this, &DatasetView::save);
	connect(export_action, &QAction::triggered, this, &DatasetView::onExport);
	connect(del_row_action, &QAction::triggered, this, &DatasetView::onDeleteRows);
	connect(del_col_action, &QAction::triggered, this, &DatasetView::onDeleteColumns);
	connect(m_filter_action, &QAction::toggled, this, &DatasetView::onToggleFilter);
	connect(m_clear_filter_action, &QAction::triggered, this, &DatasetView::onClearFilters);
	connect(m_subset_action, &QAction::triggered, this, &DatasetView::onCreateSubset);
	connect(formula_action, &QAction::triggered, this, &DatasetView::onFormulaColumn);
	connect(metric_action, &QAction::triggered, this, &DatasetView::onAddMetricColumn);
	connect(norm_action, &QAction::triggered, this, &DatasetView::onNormalizeVowels);
	connect(semitone_action, &QAction::triggered, this, &DatasetView::onConvertToSemitones);
	connect(analyze_action, &QAction::triggered, this, [this]() {
		emit requestAnalysis(m_ds);
	});
	connect(union_action, &QAction::triggered, this, &DatasetView::onUnion);
	connect(intersect_action, &QAction::triggered, this, &DatasetView::onIntersection);
	connect(compl_action, &QAction::triggered, this, &DatasetView::onComplement);
	connect(merge_action, &QAction::triggered, this, &DatasetView::onMerge);
	connect(m_table, &QTableView::customContextMenuRequested, this, &DatasetView::onContextMenu);

	connect(hdr, &QHeaderView::customContextMenuRequested, this, [this](const QPoint &pos) {
		auto *header = m_table->horizontalHeader();
		int section = header->logicalIndexAt(pos);
		if (section < 0) return;

		auto col_name = m_proxy->headerData(section, Qt::Horizontal).toString();
		QMenu menu(this);

		// ── Sort ───────────────────────────────────────
		menu.addAction(tr("Sort \"%1\" ascending").arg(col_name), this, [this, section, header]() {
			m_proxy->sort(section, Qt::AscendingOrder);
			header->setSortIndicator(section, Qt::AscendingOrder);
			header->setSortIndicatorShown(true);
		});
		menu.addAction(tr("Sort \"%1\" descending").arg(col_name), this, [this, section, header]() {
			m_proxy->sort(section, Qt::DescendingOrder);
			header->setSortIndicator(section, Qt::DescendingOrder);
			header->setSortIndicatorShown(true);
		});
		menu.addSeparator();
		menu.addAction(tr("Remove sort"), this, [this, header]() {
			m_proxy->sort(-1, Qt::AscendingOrder);
			header->setSortIndicatorShown(false);
		});

		// ── Rename ─────────────────────────────────────
		menu.addSeparator();
		menu.addAction(Theme::icon(":/icons/tag.svg"), tr("Rename column..."), this, [this, section]() {
			onRenameColumn(section);
		});
		menu.addAction(Theme::icon(":/icons/ruler.svg"), tr("Set unit..."), this, [this, section, col_name]() {
			auto current = m_ds->get_unit(section);
			QString unit;
			if (askUnit(this, col_name, QString::fromUtf8(current.data(), (int) current.size()), unit))
			{
				m_model->setUnit(section, unit);
				m_table->resizeColumnToContents(section);
				emit titleChanged(label());
			}
		});

		if (m_ds->column_count() > 1)
		{
			menu.addAction(Theme::icon(":/icons/circle-minus.svg"), tr("Delete column \"%1\"").arg(col_name), this, [this, section]() {
				auto name = m_proxy->headerData(section, Qt::Horizontal).toString();
				auto answer = QMessageBox::question(this, tr("Delete column"),
					tr("Delete column \"%1\"?").arg(name),
					QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
				if (answer != QMessageBox::Yes) return;

				deleteColumns({section});
			});
		}

		// ── Duplicate / Move ───────────────────────────
		menu.addSeparator();
		menu.addAction(tr("Duplicate column..."), this, [this, section]() {
			onDuplicateColumn(section);
		});
		menu.addAction(tr("Move column..."), this, [this, section]() {
			onMoveColumn(section);
		});

		// ── Recode (text columns only) ─────────────────
		if (m_ds->is_text(section))
		{
			menu.addSeparator();
			menu.addAction(tr("Recode values..."), this, [this, section]() {
				onRecodeColumn(section);
			});
		}

		// ── Transform (numeric columns only) ───────────
		if (m_ds->is_numeric(section))
		{
			menu.addSeparator();
			menu.addAction(tr("Transform..."), this, [this, section]() {
				onTransformColumn(section);
			});
			menu.addAction(tr("Convert to text..."), this, [this, section]() {
				onConvertToText(section);
			});
		}

		menu.exec(header->mapToGlobal(pos));
	});

	connect(m_proxy, &DataFilterProxyModel::filterChanged, this, [this]() {
		updateCountLabel();
		bool has_rules = m_filter_bar->hasRules();
		bool is_filtered = has_rules && m_proxy->visibleRowCount() < m_model->rowCount();
		m_filter_actions.update(has_rules, is_filtered);

		// Store the rules in the dataset, for the project file.
		m_filter_bar->saveRules(*m_ds);
	});

	// A renamed column keeps its filter rules.
	connect(m_model, &QAbstractItemModel::headerDataChanged, this, [this]() {
		m_filter_bar->renameColumns(columnHeaders());
		m_filter_bar->saveRules(*m_ds);
	});

	// The filter bar's radio buttons push logic changes to the proxy;
	// the proxy then fires filterChanged, which the handler above serializes.
	connect(m_filter_bar, &FilterBar::logicChanged, m_proxy, &DataFilterProxyModel::setLogic);

	connect(m_filter_bar, &FilterBar::addBooleanColumnRequested,
	        this, &DatasetView::onAddBooleanColumn);

	// Update the tab label (adds/removes the modification star) when a cell is edited.
	connect(m_model, &QAbstractItemModel::dataChanged, this, [this]() {
		emit titleChanged(label());
	});
	connect(m_model, &DatasetModel::cellEdited, this, [this](int row, int col, const QString &old_text, const QString &new_text) {
		record(std::make_unique<EditDatasetCellCommand>(this, row, col, old_text, new_text));
	});
}

// ── View interface ──────────────────────────────────────

QString DatasetView::label() const
{
	auto lbl = m_ds->label();
	auto qlabel = tabLabel(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	if (m_ds->modified())
		qlabel += QStringLiteral(" *");
	return qlabel;
}

String DatasetView::path() const
{
	return m_ds->path();
}

bool DatasetView::isModified() const
{
	return m_ds->modified();
}

bool DatasetView::save()
{
	const String old_path = m_ds->path();
	const bool is_new = old_path.empty();
	bool new_file = is_new;

	if (!m_ds->can_save_in_place())
	{
		// Without a modification of the table, only the information stored in the project (properties, filter) is saved.
		if (m_ds->data_modified())
		{
			auto name = QFileInfo(QString::fromUtf8(old_path.data(), (int) old_path.size())).fileName();
			QMessageBox box(QMessageBox::Information, tr("Save dataset"),
				tr("\"%1\" was made by another program. Saving the dataset in this file would remove its other sheets, its "
				   "formulas and its formatting.\n\nSave the dataset to a new file? \"%1\" will not be modified.").arg(name),
				QMessageBox::NoButton, this);
			auto *accept = box.addButton(tr("Save as..."), QMessageBox::AcceptRole);
			box.addButton(QMessageBox::Cancel);
			box.setDefaultButton(accept);
			box.exec();
			if (box.clickedButton() != accept) return false;
			new_file = true;
		}
	}
	else
	{
		m_ds->set_content_modified(true);
	}

	if (new_file)
	{
		QString suggested, directory;
		if (is_new)
		{
			suggested = normalizedSaveLabel(m_ds->label());
		}
		else
		{
			QFileInfo info(QString::fromUtf8(old_path.data(), (int) old_path.size()));
			suggested = info.completeBaseName() + QStringLiteral("_copy");
			directory = info.absolutePath();
		}
		auto path = getSaveTableName(this, tr("Save dataset..."), suggested, false, directory);
		if (path.isEmpty()) return false;

		auto new_path = filesystem::nativize(String(path.toUtf8().constData()));
		auto existing = Project::get()->get(new_path);
		if (existing && existing.get() != m_ds.get())
		{
			QMessageBox::warning(this, tr("Save dataset"),
				tr("\"%1\" is already a file of the project. Choose another name.").arg(QFileInfo(path).fileName()));
			return false;
		}
		m_ds->set_path(new_path, true);
	}

	try
	{
		m_ds->save();
	}
	catch (std::exception &e)
	{
		if (new_file)
			m_ds->set_path(old_path, false);
		return reportSaveError(e);
	}

	if (new_file)
	{
		auto *project = Project::get();
		if (is_new)
		{
			project->data()->append(m_ds, true);
			project->register_file(m_ds->path(), m_ds);
		}
		else
		{
			project->document_moved(old_path, handle_cast<Document>(m_ds));
		}
		Project::updated();
	}

	updateNotes();
	emit titleChanged(label());
	return true;
}

void DatasetView::updateNotes()
{
	auto &notes = m_ds->reading_notes();
	auto text = QString::fromUtf8(notes.data(), (int) notes.size());
	if (m_ds->default_sheet_read())
		text += QLatin1Char('\n') + tr("To read another sheet, right-click the dataset in the file manager and choose Sheet.");
	m_notes_label->setText(text);
	m_notes_label->setVisible(!notes.empty());
}

void DatasetView::discardChanges()
{
	if (m_ds->has_path()) {
		m_ds->reload();
	} else {
		// In-memory document: remove from project tree since there's nothing to revert to.
		m_ds->detach();
		Project::updated();
	}
}

// ── Toolbar actions ─────────────────────────────────────

void DatasetView::onDeleteRows()
{
	auto proxy_rows = selectedRows();
	if (proxy_rows.isEmpty())
	{
		QMessageBox::information(this, tr("Information"),
			tr("Select one or more rows to delete."));
		return;
	}

	// Map proxy rows to source rows.
	QList<int> source_rows;
	for (int pr : proxy_rows) {
		auto source_idx = m_proxy->mapToSource(m_proxy->index(pr, 0));
		source_rows.append(source_idx.row());
	}
	std::sort(source_rows.begin(), source_rows.end());

	// Remove from bottom to top, collecting saved data for undo.
	std::vector<DeleteDatasetRowsCommand::RemovedRow> removed;
	removed.reserve(source_rows.size());
	for (int i = source_rows.size() - 1; i >= 0; i--)
	{
		int row = source_rows[i];
		auto saved = m_model->extractRow(row);
		removed.push_back({row, std::move(saved)});
	}

	// Reverse so they're sorted ascending by source_row.
	std::reverse(removed.begin(), removed.end());

	m_ds->set_content_modified(true);
	Document::file_modified();
	updateCountLabel();
	emit titleChanged(label());

	auto cmd = std::make_unique<DeleteDatasetRowsCommand>(this, std::move(removed));
	record(std::move(cmd));
}

void DatasetView::onDeleteColumns()
{
	auto cols = selectedColumns();
	if (cols.isEmpty())
	{
		QMessageBox::information(this, tr("Information"),
			tr("Select one or more columns to delete."));
		return;
	}

	if (cols.size() >= m_model->columnCount())
	{
		QMessageBox::warning(this, tr("Warning"),
			tr("Cannot delete all columns."));
		return;
	}

	deleteColumns(cols);
}

void DatasetView::deleteColumns(const QList<int> &cols)
{
	// Remove from right to left, collecting saved data for undo.
	std::vector<DeleteDatasetColumnsCommand::RemovedColumn> removed;
	removed.reserve(cols.size());
	for (int i = cols.size() - 1; i >= 0; i--)
	{
		int col = cols[i];
		auto saved = m_model->extractColumn(col);
		removed.push_back({col, std::move(saved)});
	}

	// Reverse so they're sorted ascending by column index.
	std::reverse(removed.begin(), removed.end());

	refreshAfterChange();

	auto cmd = std::make_unique<DeleteDatasetColumnsCommand>(this, std::move(removed));
	record(std::move(cmd));
}

void DatasetView::onExport()
{
	auto base = normalizedSaveLabel(m_ds->label());
	if (m_ds->has_path())
	{
		// Another name than that of the file, which may be a workbook with several sheets.
		base = QFileInfo(QString::fromUtf8(m_ds->path().data(), (int) m_ds->path().size())).completeBaseName();
		if (DataTable::is_xlsx_file(m_ds->path())) base += QStringLiteral("_copy");
	}
	auto path = getSaveTableName(this, tr("Export dataset..."), base, true);
	if (path.isEmpty()) return;

	String table_path(path.toUtf8().constData());
	try
	{
		if (table_path == m_ds->path() && !m_ds->can_save_in_place())
			throw m_ds->save_in_place_error();
		if (DataTable::is_xlsx_file(table_path))
			m_ds->to_xlsx(table_path);
		else
			m_ds->to_csv(table_path, path.endsWith(QLatin1String(".tsv"), Qt::CaseInsensitive) ? "\t" : ",");
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Export error"), QString::fromUtf8(e.what()));
		return;
	}
	MainWindow::addExportedFile(this, tr("Dataset exported successfully."), table_path); // last: this view may be replaced
}

// ── Set operations ─────────────────────────────────────────

Handle<Dataset> DatasetView::pickDataset(const QString &title)
{
	auto datasets = Project::get()->get_datasets();
	QStringList names;

	for (auto &ds : datasets)
	{
		if (ds.get() != m_ds.get())
			names << QString::fromUtf8(ds->label().data(), (int) ds->label().size());
	}

	if (names.isEmpty())
	{
		QMessageBox::information(this, title, tr("No other datasets available."));
		return {};
	}

	bool ok;
	auto choice = QInputDialog::getItem(this, title, tr("Select dataset:"), names, 0, false, &ok);
	if (!ok) return {};

	for (auto &ds : datasets)
	{
		auto lbl = QString::fromUtf8(ds->label().data(), (int) ds->label().size());
		if (lbl == choice && ds.get() != m_ds.get())
		{
			ds->open();
			return ds;
		}
	}

	return {};
}

void DatasetView::onUnion()
{
	auto other = pickDataset(tr("Unite datasets"));
	if (!other) return;

	bool ok;
	auto name = QInputDialog::getText(this, tr("Union"), tr("Name for the result:"),
		QLineEdit::Normal, tr("Union"), &ok);
	if (!ok || name.isEmpty()) return;

	try
	{
		auto result = m_ds->unite(*other, String(name.toUtf8().constData()));
		Project::updated();
		emit datasetCreated(result);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onIntersection()
{
	auto other = pickDataset(tr("Intersect datasets"));
	if (!other) return;

	bool ok;
	auto name = QInputDialog::getText(this, tr("Intersect"), tr("Name for the result:"),
		QLineEdit::Normal, tr("Intersection"), &ok);
	if (!ok || name.isEmpty()) return;

	try
	{
		auto result = m_ds->intersect(*other, String(name.toUtf8().constData()));
		Project::updated();
		emit datasetCreated(result);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onComplement()
{
	auto other = pickDataset(tr("Complement"));
	if (!other) return;

	bool ok;
	auto name = QInputDialog::getText(this, tr("Complement"), tr("Name for the result:"),
		QLineEdit::Normal, tr("Complement"), &ok);
	if (!ok || name.isEmpty()) return;

	try
	{
		auto result = m_ds->complement(*other, String(name.toUtf8().constData()));
		Project::updated();
		emit datasetCreated(result);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

// ── Merge ──────────────────────────────────────────────────

Handle<DataTable> DatasetView::pickDataTable(const QString &title)
{
	auto concordances = Project::get()->get_concordances();
	auto datasets = Project::get()->get_datasets();
	QStringList names;

	for (auto &d : datasets)
	{
		if (d.get() != m_ds.get())
			names << QString::fromUtf8(d->label().data(), (int) d->label().size());
	}
	for (auto &c : concordances)
	{
		names << QString::fromUtf8(c->label().data(), (int) c->label().size());
	}

	if (names.isEmpty())
	{
		QMessageBox::information(this, title, tr("No other data tables available."));
		return {};
	}

	bool ok;
	auto choice = QInputDialog::getItem(this, title, tr("Select data table:"), names, 0, false, &ok);
	if (!ok) return {};

	for (auto &d : datasets)
	{
		auto lbl = QString::fromUtf8(d->label().data(), (int) d->label().size());
		if (lbl == choice && d.get() != m_ds.get())
		{
			d->open();
			return d;
		}
	}
	for (auto &c : concordances)
	{
		auto lbl = QString::fromUtf8(c->label().data(), (int) c->label().size());
		if (lbl == choice)
		{
			c->open();
			return c;
		}
	}

	return {};
}

void DatasetView::onMerge()
{
	auto other = pickDataTable(tr("Merge tables"));
	if (!other) return;

	// Check row count compatibility.
	if (m_ds->row_count() != other->row_count())
	{
		QMessageBox::critical(this, tr("Error"),
			tr("Cannot merge: tables have different numbers of rows (%1 vs %2).")
				.arg((int) m_ds->row_count()).arg((int) other->row_count()));
		return;
	}

	// ── If the other table is a Concordance, the result must be a Concordance. ──
	// We flip the perspective: the concordance is the base and this dataset's columns are merged into it.
	auto *other_conc = dynamic_cast<Concordance *>(other.get());
	if (other_conc)
	{
		auto a_cols = other_conc->column_count(); // A = concordance (base)
		auto b_cols = m_ds->column_count();       // B = this dataset
		auto rows = other_conc->row_count();

		std::map<String, intptr_t> a_headers;
		for (intptr_t j = 0; j < a_cols; j++) {
			a_headers[other_conc->get_header(j)] = j;
		}

		Array<std::pair<String, intptr_t>> columns_to_add;

		for (intptr_t j = 0; j < b_cols; j++)
		{
			auto header = m_ds->get_header(j);
			auto it = a_headers.find(header);

			if (it == a_headers.end())
			{
				columns_to_add.append(std::make_pair(header, j));
			}
			else
			{
				bool same = true;
				for (intptr_t i = 0; i < rows; i++)
				{
					if (other_conc->get_cell(i, it->second) != m_ds->get_cell(i, j)) {
						same = false;
						break;
					}
				}

				if (!same)
				{
					auto qheader = QString::fromUtf8(header.data(), (int) header.size());
					auto answer = QMessageBox::question(this, tr("Column conflict"),
						tr("Column \"%1\" has different values.\nAdd the dataset's values as \"%1 (B)\"?")
							.arg(qheader),
						QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

					if (answer == QMessageBox::Yes)
					{
						auto suffixed = header;
						suffixed.append(" (B)");
						columns_to_add.append(std::make_pair(suffixed, j));
					}
				}
			}
		}

		if (columns_to_add.empty())
		{
			QMessageBox::information(this, tr("Merge"),
				tr("No new columns to add."));
			return;
		}

		bool ok;
		auto name = QInputDialog::getText(this, tr("Merge"), tr("Name for the result:"),
			QLineEdit::Normal, tr("Merged"), &ok);
		if (!ok || name.isEmpty()) return;

		try
		{
			// The concordance merges with this dataset (dataset columns are B).
			auto result = other_conc->merge(*m_ds, String(name.toUtf8().constData()), columns_to_add);
			Project::updated();
			emit concordanceCreated(result);
		}
		catch (std::exception &e)
		{
			QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
		}
		return;
	}

	// ── Other table is a Dataset → result is a Dataset. ──
	auto a_cols = m_ds->column_count();
	auto b_cols = other->column_count();
	auto rows = m_ds->row_count();

	std::map<String, intptr_t> a_headers;
	for (intptr_t j = 0; j < a_cols; j++) {
		a_headers[m_ds->get_header(j)] = j;
	}

	Array<std::pair<String, intptr_t>> columns_to_add;
	Array<std::pair<intptr_t, intptr_t>> columns_to_overwrite;

	for (intptr_t j = 0; j < b_cols; j++)
	{
		auto header = other->get_header(j);
		auto it = a_headers.find(header);

		if (it == a_headers.end())
		{
			columns_to_add.append(std::make_pair(header, j));
		}
		else
		{
			bool same = true;
			for (intptr_t i = 0; i < rows; i++)
			{
				if (m_ds->get_cell(i, it->second) != other->get_cell(i, j)) {
					same = false;
					break;
				}
			}

			if (!same)
			{
				auto qheader = QString::fromUtf8(header.data(), (int) header.size());
				auto answer = QMessageBox::question(this, tr("Column conflict"),
					tr("Column \"%1\" has different values.\nOverwrite with values from B?")
						.arg(qheader),
					QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

				if (answer == QMessageBox::Yes)
				{
					columns_to_overwrite.append(std::make_pair(it->second, j));
				}
			}
		}
	}

	if (columns_to_add.empty() && columns_to_overwrite.empty())
	{
		QMessageBox::information(this, tr("Merge"),
			tr("No new columns to add and no columns to overwrite."));
		return;
	}

	bool ok;
	auto name = QInputDialog::getText(this, tr("Merge"), tr("Name for the result:"),
		QLineEdit::Normal, tr("Merged"), &ok);
	if (!ok || name.isEmpty()) return;

	try
	{
		auto result = m_ds->merge(*other, String(name.toUtf8().constData()), columns_to_add, columns_to_overwrite);
		Project::updated();
		emit datasetCreated(result);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

// ── Filter / Subset ────────────────────────────────────────

QStringList DatasetView::columnHeaders() const
{
	QStringList headers;
	for (intptr_t j = 0; j < m_ds->column_count(); j++) {
		auto h = m_ds->get_header(j);
		headers << QString::fromUtf8(h.data(), (int) h.size());
	}
	return headers;
}

void DatasetView::setupFilterBar()
{
	m_filter_bar->setColumns(columnHeaders(),
		// isNumeric callback
		[this](int col) -> bool {
			return m_ds->is_numeric(col);
		},
		// getLevels callback
		[this](int col) -> QStringList {
			QStringList levels;
			auto arr = m_ds->get_levels(col);
			for (intptr_t i = 0; i < arr.size(); i++) {
				levels << QString::fromUtf8(arr[i].data(), (int) arr[i].size());
			}
			return levels;
		}
	);
}

void DatasetView::onToggleFilter()
{
	bool show = m_filter_action->isChecked();
	m_filter_bar->setVisible(show);
	m_proxy->setFilterEnabled(show);

	// Auto-add a first rule so the user can start filtering immediately.
	if (show && !m_filter_bar->hasRules()) {
		m_filter_bar->appendStrip();
	}
}

void DatasetView::onClearFilters()
{
	m_filter_bar->clearRules();
}

void DatasetView::onCreateSubset()
{
	auto visible = m_proxy->visibleSourceRows();
	if (visible.isEmpty() || visible.size() == m_model->rowCount()) return;

	bool ok;
	auto name = QInputDialog::getText(this, tr("Create subset"),
		tr("Name for the subset:"),
		QLineEdit::Normal, tr("Filtered"), &ok);
	if (!ok || name.isEmpty()) return;

	try
	{
		std::vector<int> rows(visible.begin(), visible.end());
		auto result = m_ds->subset(rows, String(name.toUtf8().constData()));
		Project::updated();
		emit datasetCreated(result);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onAddMetricColumn()
{
	// Collect numeric and text columns.
	QStringList num_names, text_names;
	QVector<int> num_indices, text_indices;

	for (intptr_t j = 0; j < m_ds->column_count(); j++) {
		auto h = m_ds->get_header(j);
		auto qh = QString::fromUtf8(h.data(), (int) h.size());
		if (m_ds->is_numeric(j)) {
			num_names << qh;
			num_indices << (int) j;
		}
		else if (m_ds->is_text(j)) {
			text_names << qh;
			text_indices << (int) j;
		}
	}

	if (num_names.isEmpty()) {
		QMessageBox::information(this, tr("Information"),
			tr("No numeric columns available."));
		return;
	}

	OutlierDialog dlg(num_names, num_indices, text_names, text_indices, this);
	if (dlg.exec() != QDialog::Accepted) return;

	auto metric = dlg.selectedMetric();
	auto group_cols = dlg.groupByColumns();
	auto col_name = dlg.columnName();

	if (col_name.isEmpty()) return;

	try
	{
		// Build composite group labels from selected group-by columns.
		std::vector<std::string> groups;
		if (!group_cols.isEmpty()) {
			auto nrows = m_ds->row_count();
			groups.resize(nrows);
			for (intptr_t i = 0; i < nrows; i++) {
				std::string key;
				for (int gc : group_cols) {
					auto text_span = m_ds->text_column(gc);
					if (gc != group_cols.first()) key += '\x1f';   // no cell contains it: "a|b" and "c", "a" and "b|c" are different groups
					key.append(text_span[i].data(), text_span[i].size());
				}
				groups[i] = std::move(key);
			}
		}

		std::vector<double> result;

		if (stats::is_multivariate(metric))
		{
			// Multi-column metric.
			auto cols = dlg.selectedColumns();
			if (cols.size() < 2) {
				QMessageBox::information(this, tr("Information"),
					tr("Please select at least two columns for this metric."));
				return;
			}
			std::vector<std::vector<double>> columns;
			for (int c : cols) {
				auto span = m_ds->numeric_column(c);
				columns.emplace_back(span.begin(), span.end());
			}
			result = stats::compute_multivariate_metric(columns, groups, metric);
		}
		else
		{
			// Single-column metric.
			int col = dlg.selectedColumn();
			auto span = m_ds->numeric_column(col);
			std::vector<double> values(span.begin(), span.end());
			result = stats::compute_column_metric(values, groups, metric);
		}

		// Add the column.
		m_ds->add_numeric_column(String(col_name.toUtf8().constData()), result);
		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar(); // refresh column list in filter bar
		updateCountLabel();
		emit titleChanged(label());

		record(std::make_unique<AddDatasetColumnCommand>(this));

		// Auto-add filter rule if requested.
		if (dlg.addFilter())
		{
			double threshold = dlg.filterThreshold();
			int new_col_idx = m_ds->column_count() - 1; // 0-based for the proxy

			// For absolute/distance metrics, use ≤ directly.
			// For signed metrics (ZScore, ModifiedZScore), filter on absolute value: add two rules.
			bool is_positive = (metric == stats::ColumnMetric::AbsZScore ||
			                    metric == stats::ColumnMetric::AbsModifiedZScore ||
			                    metric == stats::ColumnMetric::Percentile ||
			                    metric == stats::ColumnMetric::EuclideanDistance ||
			                    metric == stats::ColumnMetric::MahalanobisDistance);

			if (is_positive)
			{
				FilterRule rule;
				rule.column = new_col_idx;
				rule.op = FilterOp::Le;
				rule.value = QString::number(threshold, 'f', 2);
				m_proxy->addRule(rule);
			}
			else
			{
				// For signed z-scores: keep values where -threshold ≤ value ≤ threshold.
				FilterRule rule_ge;
				rule_ge.column = new_col_idx;
				rule_ge.op = FilterOp::Ge;
				rule_ge.value = QString::number(-threshold, 'f', 2);
				m_proxy->addRule(rule_ge);

				FilterRule rule_le;
				rule_le.column = new_col_idx;
				rule_le.op = FilterOp::Le;
				rule_le.value = QString::number(threshold, 'f', 2);
				m_proxy->addRule(rule_le);
			}

			// Show the filter bar and update UI.
			m_filter_action->setChecked(true);
			m_filter_bar->rebuild();
		}
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}


void DatasetView::onAddBooleanColumn()
{
	auto nrows = m_ds->row_count();
	if (nrows == 0) {
		QMessageBox::information(this, tr("Information"), tr("The dataset is empty."));
		return;
	}

	if (m_proxy->ruleCount() == 0) {
		QMessageBox::information(this, tr("Information"),
			tr("There are no filter rules. Add at least one rule before creating a boolean column."));
		return;
	}

	// Prompt for the column name. Default is "flag"; ensure uniqueness against
	// existing headers.
	QString default_name = tr("flag");
	bool ok = false;
	QString col_name;
	while (true)
	{
		col_name = QInputDialog::getText(this,
			tr("Add boolean column"),
			tr("Name for the new column:"),
			QLineEdit::Normal, default_name, &ok);

		if (!ok) return;  // user cancelled

		col_name = col_name.trimmed();
		if (col_name.isEmpty()) {
			QMessageBox::warning(this, tr("Invalid name"),
				tr("The column name cannot be empty."));
			continue;
		}
		if (m_ds->find_column(String(col_name.toUtf8().constData())) >= 0) {
			QMessageBox::warning(this, tr("Duplicate name"),
				tr("A column named \"%1\" already exists. Please choose another name.").arg(col_name));
			default_name = col_name;
			continue;
		}
		break;
	}

	// Evaluate rules directly against every source row. We intentionally use
	// evaluateRow() (which ignores the enabled flag) so that the flag column
	// is a faithful snapshot of the rule set: toggling the filter bar off
	// afterwards doesn't silently change the stored values.
	std::vector<double> flags;
	flags.reserve(static_cast<size_t>(nrows));
	for (intptr_t i = 0; i < nrows; i++) {
		flags.push_back(m_proxy->evaluateRow(static_cast<int>(i)) ? 1.0 : 0.0);
	}

	try
	{
		m_ds->add_numeric_column(String(col_name.toUtf8().constData()), flags);
		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar();
		updateCountLabel();
		emit titleChanged(label());

		record(std::make_unique<AddDatasetColumnCommand>(this));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

// ── Column rename / recode / transform ─────────────────

void DatasetView::onConvertToSemitones()
{
	SemitoneDialog dlg(*m_ds, this);
	if (!dlg.hasNumericColumns())
	{
		QMessageBox::information(this, tr("Convert to semitones"), tr("There is no numeric column."));
		return;
	}
	if (dlg.exec() != QDialog::Accepted) return;

	try
	{
		auto names = add_semitone_columns(*m_ds, dlg.columns(), dlg.groups(), dlg.reference(), dlg.suffix());
		for (intptr_t k = 0; k < names.size(); k++)
			record(std::make_unique<AddDatasetColumnCommand>(this));
		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar();
		updateCountLabel();
		emit titleChanged(label());
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onNormalizeVowels()
{
	// Collect numeric and text columns.
	QStringList num_names, text_names;
	QVector<int> num_indices, text_indices;
	QVector<QStringList> vowel_levels;

	for (intptr_t j = 0; j < m_ds->column_count(); j++) {
		auto h = m_ds->get_header(j);
		auto qh = QString::fromUtf8(h.data(), (int) h.size());
		if (m_ds->is_numeric(j)) {
			num_names << qh;
			num_indices << (int) j;
		}
		else if (m_ds->is_text(j)) {
			text_names << qh;
			text_indices << (int) j;
			auto levels = m_ds->get_levels(j);
			QStringList ql;
			for (intptr_t k = 0; k < levels.size(); k++)
				ql << QString::fromUtf8(levels[k].data(), (int) levels[k].size());
			vowel_levels << ql;
		}
	}

	if (num_names.isEmpty()) {
		QMessageBox::information(this, tr("Information"),
			tr("No numeric columns available."));
		return;
	}
	if (text_names.isEmpty()) {
		QMessageBox::information(this, tr("Information"),
			tr("No text columns available (need at least a speaker column)."));
		return;
	}

	VowelNormalizationDialog dlg(num_names, num_indices, text_names, text_indices, vowel_levels, this);
	if (dlg.exec() != QDialog::Accepted) return;

	try
	{
		auto method = dlg.selectedMethod();
		auto formant_cols = dlg.selectedFormantColumns();
		int spk_col = dlg.speakerColumn();

		// Build formant spans and speaker vector.
		std::vector<std::span<const double>> formants;
		for (int c : formant_cols) {
			formants.push_back(m_ds->numeric_column(c));
		}

		auto spk_span = m_ds->text_column(spk_col);
		std::vector<std::string> speakers(spk_span.size());
		for (size_t i = 0; i < spk_span.size(); i++) {
			speakers[i].assign(spk_span[i].data(), spk_span[i].size());
		}

		std::vector<std::string> vowels;
		if (int vow_col = dlg.vowelColumn(); vow_col >= 0) {
			auto vow_span = m_ds->text_column(vow_col);
			vowels.resize(vow_span.size());
			for (size_t i = 0; i < vow_span.size(); i++) {
				vowels[i].assign(vow_span[i].data(), vow_span[i].size());
			}
		}

		// Before the new columns are added, since the spans point to the columns of the dataset.
		std::string missing_vowels;
		if (method != VowelNormMethod::WattFabricius) {
			missing_vowels = VowelNormalizer::missing_vowels_warning(formants, speakers, vowels);
		}

		std::vector<std::vector<double>> result;

		switch (method) {
			case VowelNormMethod::Lobanov:
				result = VowelNormalizer::lobanov(formants, speakers, vowels);
				break;
			case VowelNormMethod::Nearey1:
				result = VowelNormalizer::nearey1(formants, speakers, vowels);
				break;
			case VowelNormMethod::Nearey2:
				result = VowelNormalizer::nearey2(formants, speakers, vowels);
				break;
			case VowelNormMethod::WattFabricius: {
				auto li = dlg.labelI().toStdString();
				auto la = dlg.labelA().toStdString();
				result = VowelNormalizer::watt_fabricius(formants, speakers, vowels, li, la);
				break;
			}
		}

		// Append result columns. Check all the names first, so that a clash adds none of them.
		auto names = dlg.outputColumnNames();
		Array<String> new_names;
		for (int f = 0; f < (int) result.size(); f++) {
			new_names.append(String(names[f].toUtf8().constData()));
		}
		m_ds->check_new_column_names(new_names, "Cannot add normalized columns");
		for (int f = 0; f < (int) result.size(); f++) {
			m_ds->add_numeric_column(String(names[f].toUtf8().constData()), result[f]);
			record(std::make_unique<AddDatasetColumnCommand>(this));
		}

		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar();
		updateCountLabel();
		emit titleChanged(label());

		if (!missing_vowels.empty()) {
			QMessageBox::warning(this, tr("Vowel normalization"), QString::fromStdString(missing_vowels));
		}
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onRenameColumn(int section)
{
	auto current = m_model->headerData(section, Qt::Horizontal, Qt::DisplayRole).toString();

	bool ok;
	auto new_name = QInputDialog::getText(this,
		tr("Rename column"),
		tr("New name for column \"%1\":").arg(current),
		QLineEdit::Normal, current, &ok);

	if (!ok || new_name.trimmed().isEmpty()) return;

	// Two columns with the same name would be ambiguous.
	if (m_ds->has_column_named(String(new_name.trimmed().toUtf8().constData()), section))
	{
		QMessageBox::critical(this, tr("Rename column"),
			tr("There is already a column named \"%1\" in this dataset.").arg(new_name.trimmed()));
		return;
	}

	auto cmd = std::make_unique<RenameDatasetColumnCommand>(this, section,
		current, new_name.trimmed());
	submit(std::move(cmd));
}

void DatasetView::onRecodeColumn(int section)
{
	intptr_t col = section;
	auto col_name_str = m_ds->get_header(col);
	auto col_name = QString::fromUtf8(col_name_str.data(), (int) col_name_str.size());

	// Collect unique levels.
	auto levels_arr = m_ds->get_levels(col);
	QStringList levels;
	for (intptr_t i = 0; i < levels_arr.size(); i++) {
		levels << QString::fromUtf8(levels_arr[i].data(), (int) levels_arr[i].size());
	}

	RecodeDialog dlg(col_name, levels, this);
	if (dlg.exec() != QDialog::Accepted) return;

	auto new_col_name = dlg.newColumnName();
	if (new_col_name.isEmpty()) return;

	auto mapping = dlg.mapping();

	try
	{
		// Build the new column by mapping each row's value.
		auto text_span = m_ds->text_column(col);
		std::vector<String> new_values(m_ds->row_count());

		for (intptr_t i = 0; i < m_ds->row_count(); i++)
		{
			auto original = QString::fromUtf8(text_span[i].data(), (int) text_span[i].size());
			auto it = mapping.find(original);
			if (it != mapping.end()) {
				new_values[i] = String(it.value().toUtf8().constData());
			}
			else {
				new_values[i] = text_span[i]; // Keep original if not in mapping.
			}
		}

		m_ds->add_text_column(String(new_col_name.toUtf8().constData()), new_values);
		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar();
		updateCountLabel();
		emit titleChanged(label());

		record(std::make_unique<AddDatasetColumnCommand>(this));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onTransformColumn(int section)
{
	// The selected numeric columns, in order, if the clicked column is one of them; otherwise the clicked column.
	QList<int> cols;
	auto sel = selectedColumns();
	if (sel.contains(section))
	{
		for (int c : sel)
			if (m_ds->is_numeric(c)) cols << c;
	}
	if (cols.isEmpty()) cols << section;
	openFormulaDialog(cols);
}

void DatasetView::onFormulaColumn()
{
	// The selected numeric columns, or else the first numeric column.
	QList<int> cols;
	for (int c : selectedColumns())
		if (m_ds->is_numeric(c)) cols << c;
	openFormulaDialog(cols);
}

void DatasetView::openFormulaDialog(const QList<int> &initial)
{
	if (auto result = addFormulaColumn(*m_ds, initial, this))
	{
		columnsAdded(1);
		reportMissingResults(*result, this);
	}
}

void DatasetView::columnsAdded(int count)
{
	if (count <= 0) return;
	m_model->refreshAll();
	refreshAfterChange();
	// Each command undoes the last column.
	for (int i = 0; i < count; i++)
		record(std::make_unique<AddDatasetColumnCommand>(this));
}

void DatasetView::onConvertToText(int section)
{
	intptr_t col = section;
	auto col_name_str = m_ds->get_header(col);
	auto col_name = QString::fromUtf8(col_name_str.data(), (int) col_name_str.size());

	// Collect sample values for the preview (first 8 rows, formatted as strings).
	QStringList samples;
	intptr_t sample_count = std::min(m_ds->row_count(), (intptr_t)8);
	for (intptr_t i = 0; i < sample_count; i++)
	{
		auto cell = m_ds->get_cell(i, col);
		samples.append(QString::fromUtf8(cell.data(), (int) cell.size()));
	}

	ConvertToTextDialog dlg(col_name, samples, this);
	if (dlg.exec() != QDialog::Accepted) return;

	auto new_col_name = dlg.newColumnName();
	if (new_col_name.isEmpty()) return;

	auto tmpl = dlg.templateString();

	try
	{
		std::vector<String> result(m_ds->row_count());

		for (intptr_t i = 0; i < m_ds->row_count(); i++)
		{
			auto cell = m_ds->get_cell(i, col);
			auto cell_q = QString::fromUtf8(cell.data(), (int) cell.size());
			auto text = ConvertToTextDialog::applyTemplate(tmpl, cell_q);
			result[i] = String(text.toUtf8().constData());
		}

		m_ds->add_text_column(String(new_col_name.toUtf8().constData()), result);
		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar();
		updateCountLabel();
		emit titleChanged(label());

		record(std::make_unique<AddDatasetColumnCommand>(this));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

// ── Column position helper ─────────────────────────────

static QStringList buildPositionList(const Handle<Dataset> &ds, int exclude = -1)
{
	QStringList items;
	for (intptr_t j = 0; j < ds->column_count(); j++)
	{
		if ((int) j == exclude) continue;
		auto h = ds->get_header(j);
		auto qh = QString::fromUtf8(h.data(), (int) h.size());
		items << QStringLiteral("%1 \u2014 Before \"%2\"").arg(j + 1).arg(qh);
	}
	int end_pos = (int) ds->column_count() + 1;
	items << QStringLiteral("%1 \u2014 At the end").arg(end_pos);
	return items;
}

void DatasetView::onDuplicateColumn(int section)
{
	intptr_t col = section;
	auto col_name_str = m_ds->get_header(col);
	auto col_name = QString::fromUtf8(col_name_str.data(), (int) col_name_str.size());

	auto items = buildPositionList(m_ds);
	// Default: right after the source column.
	int default_idx = (int) col + 1; // 0-based index in the list

	// Ask for the copy's name and position in one dialog. The name must be free: the dialog stays open until it is.
	QDialog dlg(this);
	dlg.setWindowTitle(tr("Duplicate column"));
	auto *form = new QFormLayout;
	auto *name_edit = new QLineEdit;
	auto suggested = m_ds->copy_name(col);
	name_edit->setText(QString::fromUtf8(suggested.data(), (int) suggested.size()));
	name_edit->selectAll();
	auto *pos_combo = new QComboBox;
	pos_combo->addItems(items);
	pos_combo->setCurrentIndex(default_idx);
	form->addRow(tr("Name of the copy:"), name_edit);
	form->addRow(tr("Insert at:"), pos_combo);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	auto *layout = new QVBoxLayout(&dlg);
	layout->addWidget(new QLabel(tr("Duplicate column \"%1\".").arg(col_name)));
	layout->addLayout(form);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	connect(buttons, &QDialogButtonBox::accepted, &dlg, [&]() {
		auto name = name_edit->text().trimmed();
		if (name.isEmpty())
		{
			QMessageBox::critical(&dlg, tr("Duplicate column"), tr("Please enter a name for the copy."));
			return;
		}
		if (m_ds->has_column_named(String(name.toUtf8().constData())))
		{
			QMessageBox::critical(&dlg, tr("Duplicate column"),
				tr("There is already a column named \"%1\" in this dataset.").arg(name));
			name_edit->setFocus();
			name_edit->selectAll();
			return;
		}
		dlg.accept();
	});
	if (dlg.exec() != QDialog::Accepted) return;

	String new_name(name_edit->text().trimmed().toUtf8().constData());

	// Parse the position number from the chosen item (displayed 1-based).
	auto choice = pos_combo->currentText();
	int dest = choice.left(choice.indexOf(QChar(0x2014)) - 1).trimmed().toInt() - 1;

	try
	{
		m_ds->duplicate_column(col, dest, new_name);
		m_model->refreshAll();
		m_table->resizeColumnsToContents();
		setupFilterBar();
		updateCountLabel();
		Document::file_modified();
		emit titleChanged(label());

		auto cmd = std::make_unique<DuplicateDatasetColumnCommand>(this, dest);
		record(std::move(cmd));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

void DatasetView::onMoveColumn(int section)
{
	intptr_t col = section;
	auto col_name_str = m_ds->get_header(col);
	auto col_name = QString::fromUtf8(col_name_str.data(), (int) col_name_str.size());

	if (m_ds->column_count() < 2) return;

	// Build position list from the perspective of the layout after
	// the source column is removed, so that "Before «X»" means what the user expects.
	QStringList items;
	int slot = 1;
	for (intptr_t j = 0; j < m_ds->column_count(); j++)
	{
		if (j == col) continue; // skip the column being moved
		auto h = m_ds->get_header(j);
		auto qh = QString::fromUtf8(h.data(), (int) h.size());
		items << QStringLiteral("%1 \u2014 Before \"%2\"").arg(slot).arg(qh);
		slot++;
	}
	items << QStringLiteral("%1 \u2014 At the end").arg(slot);

	bool ok;
	auto choice = QInputDialog::getItem(this,
		tr("Move column"),
		tr("Move \"%1\" to:").arg(col_name),
		items, 0, false, &ok);
	if (!ok) return;

	// Parse the slot number (displayed 1-based) — this is the 0-based insert
	// position in the array after removal of the source column.
	int dest = choice.left(choice.indexOf(QChar(0x2014)) - 1).trimmed().toInt() - 1;

	try
	{
		auto cmd = std::make_unique<MoveDatasetColumnCommand>(this, (int)col, dest);
		submit(std::move(cmd));
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), QString::fromUtf8(e.what()));
	}
}

// ── Context menu ────────────────────────────────────────

void DatasetView::onContextMenu(const QPoint &pos)
{
	auto index = m_table->indexAt(pos);
	if (!index.isValid()) return;

	QMenu menu(this);

	// Copy the cell's value to the clipboard, in full (numbers may be shown rounded).
	menu.addAction(Theme::icon(":/icons/clipboard-copy.svg"), tr("Copy value"), this, [index]() {
		auto text = index.data(Qt::EditRole).toString();
		QGuiApplication::clipboard()->setText(text);
	});
	menu.addSeparator();

	menu.addAction(Theme::icon(":/icons/list-x.svg"), tr("Delete row(s)"), this, &DatasetView::onDeleteRows);
	menu.addAction(Theme::icon(":/icons/grid-2x2-x.svg"), tr("Delete column(s)"), this, &DatasetView::onDeleteColumns);
	menu.addSeparator();
	menu.addAction(Theme::icon(":/icons/pencil-line.svg"), tr("Edit cell"), this, [this, index]() {
		m_table->edit(index);
	});

	menu.exec(m_table->viewport()->mapToGlobal(pos));
}

// ── Helpers ─────────────────────────────────────────────

void DatasetView::updateCountLabel()
{
	auto total = m_ds->row_count();
	auto ncols = m_ds->column_count();
	auto visible = m_proxy->visibleRowCount();

	QString columns = countText(ncols, tr("column"), tr("columns"));
	if (visible < (int) total)
		m_count_label->setText(tr("%1 of %2 · %3").arg(QLocale().toString(visible),
		                                               countText(total, tr("row"), tr("rows")), columns));
	else
		m_count_label->setText(tr("%1 · %2").arg(countText(total, tr("row"), tr("rows")), columns));
}

int DatasetView::selectedRow() const
{
	auto sel = m_table->selectionModel()->selectedRows();
	if (sel.size() != 1) return -1;
	return sel.first().row();
}

int DatasetView::selectedColumn() const
{
	auto sel = m_table->selectionModel()->selectedColumns();
	if (sel.size() != 1) return -1;
	return sel.first().column();
}

QList<int> DatasetView::selectedRows() const
{
	QList<int> rows;
	for (auto &idx : m_table->selectionModel()->selectedRows())
		rows.append(idx.row());
	std::sort(rows.begin(), rows.end());
	return rows;
}

QList<int> DatasetView::selectedColumns() const
{
	// Gather unique column indices from the current selection.
	// This works whether the user selected full columns (via header click)
	// or individual cells.
	QSet<int> cols;
	for (auto &idx : m_table->selectionModel()->selectedIndexes())
		cols.insert(idx.column());

	QList<int> result(cols.begin(), cols.end());
	std::sort(result.begin(), result.end());
	return result;
}


// ─────────────────────────────────────────────────
//  Undo/redo helpers
// ─────────────────────────────────────────────────

void DatasetView::refreshAfterChange()
{
	m_ds->set_content_modified(true);
	Document::file_modified();
	m_table->resizeColumnsToContents();
	setupFilterBar();
	updateCountLabel();
	emit titleChanged(label());
}

bool DatasetView::selectSourceRow(int source_row)
{
	if (!m_model || !m_proxy || !m_table)
		return false;
	if (source_row < 0 || source_row >= m_model->rowCount())
		return false;

	QModelIndex src_index = m_model->index(source_row, 0);
	QModelIndex proxy_index = m_proxy->mapFromSource(src_index);
	if (!proxy_index.isValid()) {
		// The row is hidden by an active filter. Caller surfaces the error;
		// here we just refuse to select a non-visible row.
		return false;
	}

	m_table->clearSelection();
	m_table->selectRow(proxy_index.row());
	m_table->scrollTo(proxy_index, QAbstractItemView::PositionAtCenter);
	m_table->setFocus();
	return true;
}

} // namespace phonometrica
