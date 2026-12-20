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
 * Purpose: View for displaying and interacting with query results (concordances). Provides a toolbar with play,       *
 *          stop, view-in-annotation, bookmark, edit, delete, set operations, CSV export, rename, and scale toggle.   *
 *          Results are displayed in a QTableView backed by ConcordanceModel.                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_CONCORDANCE_VIEW_HPP
#define PHONOMETRICA_CONCORDANCE_VIEW_HPP

#include <atomic>
#include <QTableView>
#include <QToolBar>
#include <QLabel>
#include <QSpinBox>
#include <phon/gui/view.hpp>
#include <phon/gui/data_table_display.hpp>
#include <phon/gui/conc/concordance_model.hpp>
#include <phon/gui/data_filter.hpp>
#include <phon/gui/filter_bar.hpp>
#include <phon/gui/outlier_dialog.hpp>
#include <phon/application/audio_player.hpp>
#include <phon/third_party/sigslot/signal.hpp>

namespace phonometrica {

enum class ColumnImportMode;

class ConcordanceView final : public View
{
	Q_OBJECT

public:

	explicit ConcordanceView(Handle<Concordance> conc, QWidget *parent = nullptr);

	~ConcordanceView() override;

	Handle<Concordance> concordance() const { return m_conc; }

	QString label() const override;
	String path() const override;
	Document* document() const override { return m_conc.get(); }
	bool isModified() const override;
	bool save() override;
	void discardChanges() override;
	void execute() override;
	void escape() override;
	QString helpAnchor() const override { return QStringLiteral("concordance"); }

	QTableView *dataTableView() const override { return m_table; }

	// Filters mouse-move events on the table's viewport to switch the cursor to
	// IBeam over editable cells. This is our "you can type here" affordance —
	// discovered on hover without adding any visual clutter at rest.
	bool eventFilter(QObject *watched, QEvent *event) override;

	// Focus the match table when the view becomes visible so keyboard
	// shortcuts reach it. Qt's tab machinery focuses the ViewPanel, not this
	// view, so setFocusProxy alone isn't enough.
	void showEvent(QShowEvent *event) override;

	// Public helpers for undo/redo commands.
	ConcordanceModel *concModel() const { return m_model; }
	void refreshAfterRowChange();

	// If the concordance's columns changed (for instance its property columns, see Concordance::property_columns()),
	// rebuild the view; otherwise just repaint (values may have changed).
	void syncColumns();
	void refreshAfterStructuralChange();

	// Select and scroll to a specific source-model row (0-based) and focus
	// the table. Used by AnalysisView's click-to-source flow on the EDA
	// plot. If the row is currently filtered out by an active filter, no
	// selection is made and the function returns false; the caller is
	// expected to surface a message to the user. Returns true on success.
	// Out-of-range row indices are silently ignored (returns false).
	bool selectSourceRow(int source_row);

	// The match of the current row, for the inspector.
	struct MatchSummary
	{
		int match = -1;                  // 0-based
		int match_count = 0;
		int point = -1;                  // long layout: 0-based point of the row; -1 otherwise
		int point_count = 0;
		int active_target = 1;           // 1-based
		QStringList targets;             // value of each target
		QString file, file_path;
		intptr_t layer = 0;              // layer of the active target
		double start = 0, end = 0;       // times of the active target
		QString left_context, right_context;
		bool has_sound = false;
		// The measurements of the row: column name, unit and value as shown.
		struct Value { QString name, unit, text; };
		QList<Value> values;
	};

	// Summary of the match of the current row; false if there is none.
	bool currentMatch(MatchSummary &summary) const;

	// Act on the match of the current row (the inspector's buttons).
	void playCurrentMatch();
	void viewCurrentMatch();
	void bookmarkCurrentMatch();

signals:

	// The current row moved to another match or point, or its values changed.
	void currentMatchChanged();

	void openAnnotation(const Handle<Annotation> &annot, intptr_t layer, double start, double end, bool split);
	void requestAnalysis(Handle<DataTable> source);
	void concordanceCreated(Handle<Concordance> conc);

private slots:

	void onPlay();
	void onStop();
	void onViewMatch();
	void onBookmark();
	void onDeleteRows();
	void onEditEvent();
	void onEditMatchText();

private:

	void onExportCsv();
	void onRename();

	void onUnion();
	void onIntersection();
	void onComplement();
	void onMerge();
	void onImportColumns(ColumnImportMode mode);

	void onToggleFilter();
	void onClearFilters();
	void onCreateSubset();
	void onAddMetricColumn();
	void onAddBooleanColumn();
	void onNormalizeVowels();

	void onDoubleClick(const QModelIndex &index);
	void onContextMenu(const QPoint &pos);
	void onRecodeColumn(int section);
	void onTransformColumn(int section);
	void openFormulaDialog(const QList<int> &initial);
	void onConvertToText(int section);

	void onToggleMatchInfo(bool visible);
	void onToggleContext(bool visible);
	void onToggleMetadata(bool visible);
	void onToggleLayout(bool long_format);

	void onToggleMeasurementTime(bool checked);

	void onToggleErb(bool checked);
	void onToggleBark(bool checked);

	void onTogglePitchSemitones(bool checked);
	void onTogglePitchErb(bool checked);

	void onToggleAuxPitchSemitones(bool checked);
	void onToggleAuxPitchErb(bool checked);
	void onToggleAuxFormantErb(bool checked);
	void onToggleAuxFormantBark(bool checked);

	// Show/hide trailing per-match parameter columns (Max freq for formants,
	// Min/Max pitch for pitch concordances). Enabled iff the corresponding data
	// is available on the concordance (set at query exec time when a per-property
	// parameter override was active).
	void onToggleParamValues(bool checked);

	void onHeaderDoubleClick(int section);

	// Select the entire column at `section` using the selection model. The Columns
	// flag overrides the view's SelectRows behavior for programmatic selection, so
	// cell clicks continue to select rows normally.
	void selectWholeColumn(int section);

	// Record an EditCellCommand after ConcordanceModel emits cellEdited. Row and
	// column are source-model indices.
	void onCellEdited(int row, int col, const QString &old_text, const QString &new_text);

private:

	void setupUi();
	// Shared dialog for single- and multi-target editing.
	// Returns one QString per target (1-based); empty list means cancelled.
	QVector<QString> promptTargetTexts(QueryMatch &match, int target_count,
	                                   const QString &title, bool edit_annotation);
	void updateCountLabel();
	void updateColumnVisibility();

	// Give the filter bar the current columns, and put the filter rules back on their columns. Call it after any change
	// of the columns, once the model is up to date.
	void setupFilterBar();

	// Refresh the view after a change of layout, or after showing or hiding columns of derived values.
	void refreshAfterDisplayChange();

	// The proxy's rules hold column numbers, which change with the layout, the scales shown and the added columns.
	// m_filter_columns has the headers these numbers refer to. A rule whose column is gone is set aside, instead of
	// being applied to another column, and comes back with the column.
	struct SetAsideRule
	{
		int position;      // among all the rules, so that it comes back to the same place
		QString column;
		int occurrence;    // 0 for the first column of that name
		FilterRule rule;   // its column number is meaningless
	};
	QStringList columnHeaders() const;
	void syncFilterRules();
	void updateMissingFilterColumns();
	// Store the rules (set aside or not) in the concordance, for the project file.
	void saveFilterRules();
	// Size the columns to their contents, without letting one column take the whole width.
	void fitColumns();
	static constexpr int MAX_COLUMN_WIDTH = 320;
	static constexpr int MAX_CONTEXT_WIDTH = 300;

	void stopPlayer();
	void playMatch(int row);
	void viewMatch(int row);
	int selectedRow() const;

	// Bookmark the match of a source row (asks for a title and notes).
	void bookmarkRow(int src);

	// Source row of the current cell, or -1.
	int currentSourceRow() const;
	QList<int> selectedRows() const;
	int mapToSourceRow(int proxyRow) const;

	// Map source (display) rows to sorted, unique 0-based match indices. In long layout several rows map to one match.
	std::vector<int> rowsToMatches(const QList<int> &source_rows) const;
	Handle<Concordance> pickConcordance(const QString &title);
	Handle<DataTable> pickDataTable(const QString &title);

	ConcordanceModel *m_model = nullptr;

	// Auto-disconnects when the view is destroyed, so scripts that call
	// append() and trigger Project::updated() will refresh this view.
	sigslot::scoped_connection m_project_update_conn;

	// Property columns only exist for categories that some match's file has a value for, so editing a file's
	// properties can add or remove columns. This connection schedules syncColumns() when that happens.
	sigslot::scoped_connection m_property_conn;
	QStringList m_filter_columns;
	QVector<SetAsideRule> m_set_aside_rules;   // by position
	std::atomic<bool> m_property_sync_pending{false};
	DataFilterProxyModel *m_proxy = nullptr;
	FilterBar *m_filter_bar = nullptr;
	QTableView *m_table = nullptr;
	QToolBar *m_toolbar = nullptr;
	QLabel *m_count_label = nullptr;
	QSpinBox *m_target_spin = nullptr;
	QAction *m_filter_action = nullptr;
	QAction *m_clear_filter_action = nullptr;
	QAction *m_subset_action = nullptr;
	FilterActions m_filter_actions;

	// Native scales menu actions
	QAction *m_erb_action = nullptr;
	QAction *m_bark_action = nullptr;
	QAction *m_pitch_st_action = nullptr;
	QAction *m_pitch_erb_action = nullptr;

	// Merged aux scales menu actions
	QAction *m_aux_pitch_st_action = nullptr;
	QAction *m_aux_pitch_erb_action = nullptr;
	QAction *m_aux_formant_erb_action = nullptr;
	QAction *m_aux_formant_bark_action = nullptr;

	// Show/hide per-match parameter-override columns
	QAction *m_param_values_action = nullptr;

	std::unique_ptr<AudioPlayer> m_player;
	Handle<Concordance> m_conc;

	bool m_show_match_info = true;
	bool m_show_context = true;
	bool m_show_metadata = true;
	bool m_open_in_split = true;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONCORDANCE_VIEW_HPP
