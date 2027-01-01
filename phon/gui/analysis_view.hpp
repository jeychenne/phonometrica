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
 * Created: 30/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Visual analysis workspace. Allows users to build formulas, fit models, compare results,                    *
 *          and inspect diagnostic plots starting from a concordance or dataset.                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ANALYSIS_VIEW_HPP
#define PHONOMETRICA_ANALYSIS_VIEW_HPP

#include <functional>
#include <optional>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QToolButton>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QSlider>
#include <QLabel>
#include <QTableWidget>
#include <QGroupBox>
#include <QTextEdit>
#include <QIcon>
#include <QAction>
#include <atomic>
#include <memory>
#include <phon/gui/effects_points.hpp>
#include <phon/gui/background_task.hpp>
#include <phon/gui/view.hpp>
#include <phon/gui/plot_widget.hpp>
#include <phon/gui/checkable_combo_box.hpp>
#include <phon/gui/eda_bars.hpp>
#include <phon/gui/eda_trajectory.hpp>
#include <phon/gui/explore_plot.hpp>
#include <phon/gui/level_order_dialog.hpp>
#include <phon/gui/model_plot.hpp>
#include <phon/application/analysis.hpp>
#include <phon/statistics/formula.hpp>
#include <phon/statistics/scaled_residuals.hpp>
#include <phon/statistics/posterior_predictive.hpp>
#include <phon/statistics/emmeans.hpp>

class QStackedWidget;
class QScrollArea;

namespace phonometrica {

class ReportView;
class SegmentedControl;
enum class TableFormat;
struct ModelCardInfo;

class AnalysisView final : public View
{
	Q_OBJECT

public:

	// Open a new analysis from a data source (no path yet).
	explicit AnalysisView(Handle<Analysis> analysis, QWidget *parent = nullptr);

	// Cancels and waits for the computation of the scaled residuals, if one is running.
	~AnalysisView() override;

	Handle<Analysis> analysis() const { return m_analysis; }

	// Pages of the right panel that other parts of the application open.
	enum class Page { Summary, Comparison, Exploration, Effects, Diagnostics };

	void setActiveTab(Page page);

	// The plot of the Explore tab, as a spec (see explore_plot.hpp).
	ExploreSpec exploreSpec() const;

	// Set the choices of the Explore tab to those of `spec` and draw its plot. Columns that the data does not have
	// are left empty.
	void setExploreSpec(const ExploreSpec &spec);

	// The script that draws the plot of the Explore, Effects or Diagnostics tab: the data, the model (fitted again)
	// and the plot() call, then view(). Empty if the tab has no plot. copyPlotScript() puts it on the clipboard.
	QString plotScript(Page page) const;
	void copyPlotScript(Page page);

	// The plot of the Effects tab (kind Effects) or of the Diagnostics tab of the current model, as a spec.
	ModelPlotSpec effectsSpec() const;
	ModelPlotSpec diagnosticsSpec() const;

	// Select the model at `index` and draw the plot of `spec` in its tab. Returns why it cannot be drawn (a predictor
	// that the model does not have, a plot that does not apply to it...), or an empty string.
	QString setModelPlotSpec(int index, const ModelPlotSpec &spec);

	// The widget in which a model plot of this kind is drawn, and the numbers behind it: the predictions of an
	// effects plot, the tests of the scaled residuals. Empty if the tab draws nothing.
	PlotWidget *modelPlotWidget(ModelPlotSpec::Kind kind) const;
	const ExploreSummary &modelPlotSummary(ModelPlotSpec::Kind kind) const;

	// The scaled residuals of the Diagnostics tab are computed in the background (audit A8-F8): true while a
	// computation for the current model is running, and the residuals of the current model once they are known
	// (null otherwise, or when they cannot be computed). For tools/test_scaled_residuals_view.cpp.
	bool scaledResidualsPending() const;
	const stats::ScaledResidualResult *currentScaledResiduals() const;

	QString label() const override;
	String path() const override;
	bool isModified() const override;
	bool save() override;
	void discardChanges() override;

signals:

	// Emitted when the user clicks an observation in the EDA plot. MainWindow
	// connects this in openAnalysis() to find or open the source view, then
	// scroll/select the corresponding row.
	//
	// `source` is the analysis source (Dataset or Concordance, both
	// DataTable subclasses); `source_row` is a 0-based source-model row
	// index. Never emitted with INVALID_ROW.
	void requestOpenSourceRow(Handle<DataTable> source, intptr_t source_row);

	// Emitted when this view appended `count` columns to its source (a transformed variable, values of a model).
	// MainWindow passes it on to the view of the source, if it is open.
	void sourceColumnsAdded(Handle<DataTable> source, int count);

protected:

	// The columns of the source may have changed in another tab (column added, renamed or removed, undo...).
	void showEvent(QShowEvent *event) override;

private slots:

	void onFit();
	void onModelSelected(int row);
	void onDeleteModel();
	void onRefitModel(int row);
	void onExportToR();
	void onRenameModel(QListWidgetItem *item);
	void onCompareModels();
	void onAddToData();
	void onModelListContextMenu(const QPoint &pos);
	void onColumnDoubleClicked(QListWidgetItem *item);
	void onColumnContextMenu(const QPoint &pos);
	void onPlotTypeChanged(int index);
	void onCopySummary();
	void onSaveSummaryText();
	void onSaveSummaryLatex();
	void onEdaChanged();
	void onEdaPlotTypeChanged();
	void onCustomizeEda();
	void onChooseColors(PlotWidget *plot);
	void onOrderLevels(Page page);
	void onRefreshEdaPlot();
	void onDetachEdaPlot();
	void onReattachEdaPlot();
	void onDetachDiagPlot();
	void onReattachDiagPlot();
	void onDetachEffectsPlot();
	void onReattachEffectsPlot();
	void onPostHocChanged();
	void onExportPostHoc();
	void onExportPostHocLatex();
	void onEffectsFocalChanged();
	void onEffectsRandomChanged();
	void onCopyEdaSummary();
	void onSaveEdaSummary(TableFormat format);
	void onEdaSummaryContextMenu(const QPoint &pos);

private:

	void setupUi();
	void populateColumns();

	// Fill the Columns list and the other lists of columns again if the columns of the source are no longer those
	// displayed. The choices of the Explore tab are kept.
	void refreshColumns();

	// Add a column computed from the variable `name` with a formula to the source, and to the Columns list.
	void transformColumn(const QString &name);

	// Show a message in the status bar of the main window for a few seconds.
	void showStatusMessage(const QString &message);
	void populateModelList();
	void displayModel(int index);
	QString formatSummary(const stats::Model &m) const;

	// The report (painted) version of the summary of `m`.
	void updateSummaryReport(const stats::Model &m);

	// Compare the models at `indices` (2 or more): report and text in the Comparison tab, shown if `show`.
	void compareModels(const std::vector<int> &indices, bool show);

	// Forget the comparison (its models changed).
	void clearComparison();

	// Show the reports or the R-style text in the Summary and Comparison tabs.
	void setTextMode(bool text);
	QString formatLatex(const stats::Model &m) const;

	// Tab title without the " *" modified marker. Used both by label() (for
	// the tab header) and by save() (for the default filename suggestion in
	// the Save-as dialog), so the two cannot drift apart. For an unsaved
	// analysis with a source this is "Analysis — <source-label>"; once the
	// analysis has a path on disk it is the file's base name.
	QString baseLabel() const;

	// Returns the user label if set, otherwise "Model N" (1-based).
	QString modelDisplayLabel(int index) const;

	// What the card of a model shows in the Models list.
	ModelCardInfo modelCardInfo(int index) const;
	// Models that cannot be exported to R, as "label: reason" lines.
	QStringList exportRSkipped(int *n_exportable = nullptr) const;
	// Enable/disable the Models panel's Export to R button.
	void updateExportRButton();
	// Returns the full text for a model list item: "label: formula" or "label (B): formula".
	QString modelListText(int index) const;
	void updateDiagnosticPlot();
	void updateFitEnabled();
	bool eventFilter(QObject *obj, QEvent *event) override;

	// Height of the Explore tab's strip of choices: its visible rows, and the horizontal scroll bar if needed.
	void fitEdaControls();

	// Formula building helpers
	void setResponse(const QString &name);
	void addPredictor(const QString &name);
	// With a factor `by`, the factor is also added as a fixed effect if the
	// formula lacks it (see formulaHasMainEffect): by-factor smooths are
	// centred, so the level means must come from the parametric term.
	void addSmoothTerm(const QString &name, int k = 10, const QString &by = QString());
	// Whether the formula has `name` as a fixed main effect (a whole-word
	// search of the right-hand side when it does not parse yet).
	bool formulaHasMainEffect(const QString &name);
	// Append a term to the formula's right-hand side as text: "~ term" if
	// the formula is empty, "lhs ~ term" if it has no '~', the term in place
	// of an empty or intercept-only ("1") right-hand side, else " + term".
	// A trailing '+' of an incomplete formula ("y ~ a +") is dropped first.
	void appendFormulaTerm(const QString &term);
	// Add a tensor product term of x and z: kind "te" (te(x, z)), or "ti"
	// (ti(x, z), with s(x) + s(z) if with_main_effects). With a by-variable,
	// every added term carries it. Terms the new one would overlap with are
	// removed first (the fitter refuses them).
	void addTensorTerm(const QString &x, const QString &z, const QString &kind,
	                   bool with_main_effects, const QString &by = QString());
	void addRandomIntercept(const QString &name);
	void addNestedGroupingFactor(const QString &inner, const QString &outer);
	void addInteraction(const QString &name, const QString &other, bool withMainEffects);
	void addRandomSlope(const QString &variable, const QString &group, bool correlated);
	void removeFromFormula(const QString &name);
	void updateColumnMarkers();

	// Serialize the current EDA summary table (whatever its state) to a
	// single string with `sep` between fields and "\n" between rows. Used
	// by onCopyEdaSummary (sep="\t") and onSaveEdaSummary (text files). CSV
	// mode also quotes fields containing the separator, double-quotes, or
	// newlines per RFC 4180. Returns an empty string if the table is empty.
	QString edaSummaryToText(QChar sep, bool csv_quote) const;

	// Parse the current formula bar text. Returns nullopt on parse failure.
	std::optional<stats::Formula> tryParseFormula();

	// Set the formula bar text from a Formula struct.
	void applyFormula(const stats::Formula &formula);

	void plotResidualsVsFitted(const stats::Model &m);
	void plotQQ(const stats::Model &m);
	void plotResidualACF(const stats::Model &m);  // GAMs: ACF of (normalized) residuals
	void plotScaledResidualsVsFitted(const stats::Model &m);
	void plotScaledResidualQQ(const stats::Model &m);
	void plotCollinearity(const stats::Model &m);
	void plotPosteriorDensities(const stats::Model &m);
	void plotPosteriorPredictiveCheck(const stats::Model &m);
	// The scaled residuals of the current model, computed now if they are not known (Add to data, the Explore tab,
	// plots drawn by scripts, with the options of the script's plot). Null when they cannot be computed
	// (m_scaled_residuals_error says why).
	const stats::ScaledResidualResult *ensureScaledResiduals(const stats::Model &m,
	                                                         const stats::ScaledResidualOptions &options = {});
	// For the plots of the Diagnostics tab: the scaled residuals of the current model if they are known; otherwise
	// starts computing them in the background, shows that they are being computed, and returns null (the tab is
	// drawn again when they arrive). Also null when they cannot be computed (*failed is then set).
	const stats::ScaledResidualResult *requestScaledResiduals(const stats::Model &m, bool *failed);
	// Forget the scaled residuals of the current model and cancel their computation (model changed, refitted or
	// removed): a result that arrives later is discarded.
	void invalidateScaledResiduals();
	const stats::PosteriorPredictiveResult *ensurePosteriorPredictive(const stats::Model &m);
	void updateTestResults(const stats::Model &m, const stats::ScaledResidualResult &sr);
	void clearTestResults();
	// Inline replacement for the old modal "could not compute residuals"
	// popup. Confined to plotScaledResiduals* views — clears the plot and
	// shows m_scaled_residuals_error in the test-results text area.
	void showResidualUnavailable();

	// Effects tab plumbing.
	void populateEffectsFocalCombo();
	// Rebuild the Second axis list (numeric predictors other than the focal),
	// keeping the current choice; if the focal moved onto the second axis's
	// variable, the two axes swap.
	void refreshEffectsSecondAxis();
	// The data shown behind the predictions: the choices for the current model, one of them (false and None if it is not
	// available), and the current one, with the grouping factor of the means.
	void populateEffectsDataCombo();
	bool selectEffectsData(const QString &id);
	std::pair<EffectsData, QString> effectsData() const;
	void updateEffectsPlot();
	void updateEdaPlot();
	void updateEdaSummary();
	bool isColumnNumeric(const String &col_name) const;

	// EDA virtual-column support. "Virtual" columns are per-observation model
	// quantities (fitted values, residuals, scaled residuals) that appear in
	// the X and Y combos of the EDA tab alongside real data columns. They are
	// resolved on the fly against the current model; they do not mutate the
	// source DataTable.
	static bool isVirtualEdaColumn(const QString &name);
	// Build an Array<String> of length source->row_count() holding the virtual
	// column's values formatted for the cell-access path ("nan" for source
	// rows that were excluded from fitting). Returns an empty Array if no
	// current model, if the model has no source_rows, or if the name is not a
	// recognized virtual column. Non-const because scaled residuals are
	// computed lazily via ensureScaledResiduals().
	Array<String> buildVirtualEdaCells(const QString &name);
	// Add the virtual-column entries (with a disabled separator) to the X
	// and Y EDA combos, preserving the current text selection if it remains
	// valid. No-op for the other EDA combos (group/pool/style/label).
	void refreshEdaVirtualColumns();

	// Enable/disable the "Add to data" button based on the current model and
	// whether the source is available. Called from onModelSelected,
	// onDeleteModel, and after fitting a model.
	void updateAddToDataButton();

	void updatePostHoc();
	void populatePostHocFactors();
	stats::PriorSpec buildPriorSpec() const;
	void resetPriorPanel();
	void updatePriorDefaultsLabel();
	void updatePriorResidualVisibility();
	void updatePriorPcAlphaVisibility();
	void updateArVisibility();       // show the AR(1) panel for frequentist Gaussian GAMs (formula has s())
	void refreshArColumns();         // fill the AR(1) series/time combos with the source columns
	bool arApplicable() const;       // formula has s(), family Gaussian, frequentist estimation
	void updateMethodVisibility();   // enable ML/REML row for Gaussian LMMs (formula has (|)) and GAMs (formula has s())
	void updateQuadratureVisibility();   // enable the quadrature row for frequentist binomial, Poisson and negbin mixed models

	// ── Detachable-plot helper ───────────────────────────────────────
	//
	// All three plot panels (EDA, Diagnostics, Effects) share one
	// detach/reattach mechanism. Each panel owns one DetachablePlot
	// describing its plot widget, the layout that holds it, and the
	// per-format export callbacks used by the floating window's Save…
	// menu. detachPlot() migrates the plot into a top-level QWindow
	// with its own toolbar; reattachPlot() returns it to the home
	// layout. The detach action is gated on plot->hasData() across
	// the three panels via updateDetachActionsEnabled().
	struct DetachablePlot
	{
		PlotWidget  *plot         = nullptr;   // widget being migrated
		QBoxLayout  *home_layout  = nullptr;   // layout it lives in
		int          home_index   = 0;         // re-insertion index
		int          home_stretch = 1;         // re-insertion stretch
		QString      window_title;             // floating-window title
		QAction     *detach_action = nullptr;  // home-toolbar trigger
		QWidget     *float_window  = nullptr;  // populated when detached
		QLabel      *placeholder   = nullptr;  // shown in home tab while detached
		QString      placeholder_text;         // localised placeholder message
		// Adds the actions that save the plot to a menu: that of the home toolbar and that of the floating window.
		std::function<void(QMenu *)> add_save_actions;
	};

	void detachPlot(DetachablePlot &dp);
	void reattachPlot(DetachablePlot &dp);
	// Enable/disable each panel's detach action based on the current
	// plot state (hasData()). Called whenever a plot is populated or
	// cleared so the action greys out cleanly.
	void updateDetachActionsEnabled();

	Handle<Analysis> m_analysis;
	int m_current_model = -1;

	// Scaled residual cache (lazy, invalidated on model change), and the options it was computed with.
	int m_scaled_residuals_model = -1;
	std::optional<stats::ScaledResidualResult> m_scaled_residuals;
	stats::ScaledResidualOptions m_scaled_residuals_options;
	// The options of the residuals the Diagnostics tab shows: the defaults, or those of a script's plot
	// (setModelPlotSpec).
	stats::ScaledResidualOptions m_display_residual_options;
	// The computation in the background: the generation of the cache (incremented by invalidateScaledResiduals; a
	// result computed for an earlier generation is discarded), the generation being computed (-1: none), and the
	// flag that cancels it.
	BackgroundTask *m_residuals_task = nullptr;
	int m_residuals_generation = 0;
	int m_residuals_pending = -1;
	std::shared_ptr<std::atomic<bool>> m_residuals_cancel;
	// When residual computation fails, this carries the explanation that
	// is shown inline in the scaled-residual plot views (no modal popup).
	QString m_scaled_residuals_error;

	// Posterior predictive cache (lazy, invalidated on model change).
	// Lives next to the scaled-residual cache because both are derived
	// quantities that the Diagnostics tab consumes — keeping them parallel
	// makes invalidation easy: m_current_model changes → both reset.
	int m_ppc_model = -1;
	std::optional<stats::PosteriorPredictiveResult> m_ppc;
	QString m_ppc_error;

	// Top bar
	QLineEdit *m_formula_edit = nullptr;
	QComboBox *m_family_combo = nullptr;
	QComboBox *m_estimation_combo = nullptr;
	QPushButton *m_fit_button = nullptr;
	QToolButton *m_options_button = nullptr;

	// Fitting options popup
	QSpinBox *m_max_iter_spin = nullptr;
	QComboBox *m_default_est_combo = nullptr;
	QComboBox *m_method_combo = nullptr;          // ML / REML (Gaussian LMMs only)
	int m_method_mode = 0;                        // what the method row applies to: 0 nothing, 1 LMM, 2 GAM
	QLabel *m_method_label = nullptr;             // its form-row label, hidden when N/A
	// Nodes of the quadrature of the likelihood (frequentist binomial, Poisson and negative binomial mixed
	// models); 1: the Laplace approximation.
	QSpinBox *m_quadrature_spin = nullptr;
	QLabel *m_quadrature_label = nullptr;
	// AR(1) residuals panel for Gaussian GAMs (mgcv's bam(rho, AR.start)).
	QComboBox *m_ar_mode_combo = nullptr;         // none / fixed rho / estimated rho
	QDoubleSpinBox *m_ar_rho_spin = nullptr;      // rho when fixed
	QComboBox *m_ar_series_combo = nullptr;       // series column ("" = one series)
	QCheckBox *m_ar_start_check = nullptr;        // series column is a logical AR.start column
	QComboBox *m_ar_time_combo = nullptr;         // time column ("" = data order)
	QToolButton *m_ar_toggle = nullptr;           // collapsible header, like Priors
	QLabel *m_ar_summary_label = nullptr;         // one-line summary beside the header
	QWidget *m_ar_header = nullptr;               // header row, shown only when AR(1) applies
	QWidget *m_ar_panel = nullptr;                // the controls

	// Prior customization panel (visible only when Bayesian is selected)
	QToolButton *m_prior_toggle = nullptr;
	QWidget *m_prior_panel = nullptr;
	QLabel *m_prior_defaults_label = nullptr;
	QCheckBox *m_prior_fixed_auto = nullptr;
	QDoubleSpinBox *m_prior_fixed_mean = nullptr;
	QDoubleSpinBox *m_prior_fixed_sd = nullptr;
	QCheckBox *m_prior_variance_auto = nullptr;
	QComboBox *m_prior_variance_type = nullptr;
	QDoubleSpinBox *m_prior_variance_scale = nullptr;
	QLabel *m_prior_variance_alpha_label = nullptr;
	QDoubleSpinBox *m_prior_variance_alpha = nullptr;
	QCheckBox *m_prior_residual_auto = nullptr;
	QComboBox *m_prior_residual_type = nullptr;
	QDoubleSpinBox *m_prior_residual_scale = nullptr;
	QLabel *m_prior_residual_alpha_label = nullptr;
	QDoubleSpinBox *m_prior_residual_alpha = nullptr;
	QList<QWidget *> m_prior_residual_widgets; // all widgets in the residual grid row
	QPushButton *m_prior_reset_button = nullptr;

	// Left panel
	QListWidget *m_column_list = nullptr;
	QListWidget *m_model_list = nullptr;
	QAction *m_delete_action = nullptr;
	QPushButton *m_compare_button = nullptr;
	QAction *m_add_to_data_action = nullptr;

	// Right panel (tabbed)
	QTabWidget *m_right_tabs = nullptr;
	QWidget *m_summary_tab = nullptr;
	QWidget *m_comparison_tab = nullptr;
	QWidget *m_eda_tab = nullptr;
	QWidget *m_effects_tab = nullptr;
	QWidget *m_diag_tab = nullptr;
	// The numbers behind the Effects and Diagnostics plots (see modelPlotSummary).
	ExploreSummary m_effects_table;
	ExploreSummary m_diag_table;
	// The label of a plot of the Diagnostics tab in its Plot menu.
	QString diagnosticPlotName(ModelPlotSpec::Kind kind) const;
	QPlainTextEdit *m_summary = nullptr;
	QStackedWidget *m_summary_stack = nullptr;
	ReportView *m_summary_report = nullptr;
	SegmentedControl *m_summary_mode = nullptr;
	QStackedWidget *m_comparison_stack = nullptr;
	ReportView *m_comparison_report = nullptr;
	QPlainTextEdit *m_comparison_text = nullptr;
	SegmentedControl *m_comparison_mode = nullptr;
	std::vector<int> m_comparison_indices;  // models of the comparison shown (empty: none)
	QCheckBox *m_blup_check = nullptr;
	QAction *m_export_r_action = nullptr;  // export the analysis to R (Export menu, Models ⋯ menu)

	// Diagnostics tab
	QComboBox *m_plot_type_combo = nullptr;
	ReportView *m_collinearity_report = nullptr;   // under the plot of the variance inflation factors
	QLabel *m_posterior_predictors_label = nullptr;
	CheckableComboBox *m_posterior_predictors_combo = nullptr;
	// Tracks the predictor list (non-intercept coef names) last shown in the
	// posterior combo, so we only repopulate (resetting selection to "all")
	// when the model's predictor set actually changes.
	QStringList m_posterior_last_predictors;
	PlotWidget *m_plot = nullptr;
	// Under the diagnostic plot: the residual tests as cards, or a note (posterior predictive checks, errors).
	QWidget *m_test_results_group = nullptr;
	QWidget *m_test_cards = nullptr;
	QLabel *m_test_message = nullptr;
	struct TestCard { QLabel *value = nullptr, *p = nullptr, *verdict = nullptr; QWidget *card = nullptr; };
	TestCard m_test_uniformity, m_test_dispersion, m_test_outliers;

	// Show a note under the plot instead of the test cards.
	void showDiagnosticNote(const QString &text, bool warning = false);

	// Effects tab — model-implied effect of a focal predictor with CI ribbon
	// (numeric focal) or points + error bars (categorical focal); the other
	// predictors are held fixed at their reference level / mean.
	// The optional By-factor combo shows one curve per level of a second,
	// categorical predictor, revealing how the focal effect differs across
	// by-levels (selected automatically for a by-factor smooth).
	// Conditional-prediction controls let the user pick a random-effects
	// group to condition on, with a checkable list of levels.
	QComboBox *m_effects_focal_combo = nullptr;
	QComboBox *m_effects_by_combo = nullptr;
	QComboBox *m_effects_y_combo = nullptr;   // second numeric predictor: surface plot
	QString m_effects_prev_focal;             // focal before the last change (axis swap)
	QComboBox *m_effects_re_combo = nullptr;
	CheckableComboBox *m_effects_re_levels = nullptr;
	QComboBox *m_effects_data_combo = nullptr;   // the data behind the predictions
	QCheckBox *m_effects_show_ci_check = nullptr;
	QCheckBox *m_effects_show_legend_check = nullptr;
	// Model scale or original scale (back-transformed), shown when the response or the focal predictor is transformed.
	QWidget *m_effects_scale_box = nullptr;
	SegmentedControl *m_effects_scale = nullptr;
	PlotWidget *m_effects_plot = nullptr;
	QLabel *m_effects_message = nullptr;

	// EDA tab
	//
	// Chart-first dispatch: the user picks a plot type up front; "Auto" preserves
	// the original data-driven inference behavior bit-for-bit. Explicit choices
	// constrain which variable slots are required (validation at render time,
	// not at column-population time — see updateEdaPlot). Each new plot type
	// adds one enum entry plus its own row in updateEdaPlot's dispatch.
	using EdaPlotType = ExplorePlotType;
	EdaPlotType currentEdaPlotType() const;
	QLabel *m_eda_plot_type_label = nullptr;
	QComboBox *m_eda_plot_type_combo = nullptr;
	EdaPlotType m_last_eda_plot_type = EdaPlotType::Auto;
	void applyEdaPlotTypeDefaults(EdaPlotType type);
	// Validation hint shown under the plot when the user picks an explicit
	// plot type and the selected variables don't fit. Cleared on successful
	// render.
	void setEdaHint(const QString &msg);
	// Show the choices of the strip that apply to the current plot (see ExploreControls).
	void applyEdaControls(const ExploreControls &ctl);
	// A plotter for the current choices of the tab.
	ExplorePlotter edaPlotter();


	// Per-plot customization captured from the toolbar's Customize dialog.
	// Empty strings / unset optionals / 0 mean "use computed defaults"; any
	// non-default value overrides the auto-built title, axis labels, axis
	// range, or facet panel-per-row count. The struct is reset whenever the
	// plot type changes (variable changes leave it alone — labels you wrote
	// for the data you're looking at usually still apply after, say, picking
	// a different Group column).
	using EdaCustomization = ExploreCustomization;
	EdaCustomization m_eda_customization;

	// The colours chosen by the user, shared by the plots of the Explore, Effects and Diagnostics tabs so that a group
	// looks the same in all of them.
	PlotColors m_plot_colors;
	void setPlotColors(const PlotColors &colors);

	// The font and the size of the text of these plots, chosen in the Customize dialog of the Explore tab (see
	// PlotWidget::setTextStyle).
	QString m_plot_font;
	double m_plot_font_size = 0;
	void setPlotTextStyle(const QString &family, double size);

	// The order of the levels of categorical variables, shared by the plots of the Explore and Effects tabs. The
	// analysis saves it.
	LevelOrders m_level_orders;
	// Redraw the plots with these orders. They are saved with the analysis by saveLevelOrders().
	void setLevelOrders(const LevelOrders &orders);
	void saveLevelOrders();
	// Show the dialog in which the user orders these variables. `y` is the numeric variable whose median can be used.
	void orderLevels(std::vector<LevelOrderDialog::Variable> variables, const QString &y);
	// The orders of the plot in view() and plot() in scripts: they replace those of the analysis, which has nothing to
	// save if it had nothing to save before.
	void replaceLevelOrders(const LevelOrders &orders);
	// The variables whose levels the plots show (Effects: with their levels in the default order).
	QStringList m_eda_level_variables;
	std::vector<LevelOrderDialog::Variable> m_effects_level_variables;
	QAction *m_eda_order_action = nullptr;
	QAction *m_effects_order_action = nullptr;

	QComboBox *m_eda_y_combo = nullptr;
	QComboBox *m_eda_x_combo = nullptr;
	// Slot labels stored as members so applyEdaPlotTypeDefaults can rename
	// them to "F2:" / "F1:" for Formant chart and back to "X:" / "Y:" for
	// every other type.
	QLabel *m_eda_x_slot_label = nullptr;
	QScrollArea *m_eda_controls_scroll = nullptr;

	// Left panel: the counts beside the Columns and Models headings, the columns' filter, and the hint shown
	// before the first model is fitted.
	QLabel *m_column_count = nullptr;
	QLabel *m_model_count = nullptr;
	QLineEdit *m_column_filter = nullptr;
	QLabel *m_no_models = nullptr;
	QLabel *m_eda_y_slot_label = nullptr;
	QLabel *m_bins_label = nullptr;
	QSpinBox *m_bins_spin = nullptr;
	QCheckBox *m_eda_regline_check = nullptr;
	// Histogram: bars, bars with density curves, or density curves only.
	QLabel *m_eda_hist_show_label = nullptr;
	QComboBox *m_eda_hist_show_combo = nullptr;
	QLabel *m_eda_bw_label = nullptr;
	QSlider *m_eda_bw_slider = nullptr;
	QDoubleSpinBox *m_eda_bw_spin = nullptr;
	QLabel *m_eda_group_label = nullptr;
	QComboBox *m_eda_group_combo = nullptr;
	QLabel *m_eda_pool_label = nullptr;
	QComboBox *m_eda_pool_combo = nullptr;
	QLabel *m_eda_style_label = nullptr;
	QComboBox *m_eda_style_combo = nullptr;
	QLabel *m_eda_label_label = nullptr;
	QComboBox *m_eda_label_combo = nullptr;
	QLabel *m_eda_path_label = nullptr;
	QComboBox *m_eda_path_combo = nullptr;   // formant chart: the variable that the paths follow
	// The numeric variable shown by a color scale. It excludes Group: choosing one resets the other.
	QLabel *m_eda_color_label = nullptr;
	QComboBox *m_eda_color_combo = nullptr;
	void onEdaGroupChanged();
	void onEdaColorChanged();
	QLabel *m_eda_facet_label = nullptr;
	QComboBox *m_eda_facet_combo = nullptr;
	// The rows of a table of panels, and the axes that the panels share.
	QLabel *m_eda_facet_rows_label = nullptr;
	QComboBox *m_eda_facet_rows_combo = nullptr;
	QLabel *m_eda_axes_label = nullptr;
	QComboBox *m_eda_axes_combo = nullptr;
	bool m_eda_facet_ncols = false;    // the number of panels per row can be chosen (see onCustomizeEda)
	// Other measurements than Y: each has a menu and a button that removes it. The first m_eda_more_y_count are shown.
	struct Measurement { QWidget *box = nullptr; QComboBox *combo = nullptr; };
	std::array<Measurement, 3> m_eda_more_y;
	size_t m_eda_more_y_count = 0;
	QToolButton *m_eda_add_y_button = nullptr;
	QCheckBox *m_eda_same_panel_check = nullptr;
	void setMeasurements(const QStringList &names);
	void removeMeasurement(size_t i);
	// The scales of the axes. The limits chosen by the user are in semitones on a scale of semitones, and in the original
	// unit otherwise: they are converted when the scale changes.
	QLabel *m_eda_x_scale_label = nullptr;
	QComboBox *m_eda_x_scale_combo = nullptr;
	QLabel *m_eda_y_scale_label = nullptr;
	QComboBox *m_eda_y_scale_combo = nullptr;
	AxisScale m_eda_x_scale = AxisScale::Linear, m_eda_y_scale = AxisScale::Linear;   // those of the limits
	void onEdaScaleChanged();
	// Heatmap: what the cells show, and the variable of their means.
	QLabel *m_eda_cells_label = nullptr;
	QComboBox *m_eda_cells_combo = nullptr;
	QLabel *m_eda_value_label = nullptr;
	QComboBox *m_eda_value_combo = nullptr;
	bool m_eda_color_limits = false;   // the plot has a color scale (see onCustomizeEda)
	QCheckBox *m_eda_mean_check = nullptr;
	QCheckBox *m_eda_ellipse_check = nullptr;
	QSpinBox *m_eda_ellipse_spin = nullptr;
	// Scatter and formant chart: density contours (their levels can only be changed in scripts), and whether the points
	// are drawn.
	QCheckBox *m_eda_contour_check = nullptr;
	std::vector<double> m_eda_contour_levels = ExploreSpec().contour_levels;
	QCheckBox *m_eda_show_points_check = nullptr;
	QCheckBox *m_eda_formant_check = nullptr;
	// Trajectory plot: the column that identifies each track (by default, each match of a concordance in long
	// layout), how the time of each track is aligned, and whether the individual tracks are drawn.
	QLabel *m_eda_series_label = nullptr;
	QComboBox *m_eda_series_combo = nullptr;
	QLabel *m_eda_align_label = nullptr;
	QComboBox *m_eda_align_combo = nullptr;
	QCheckBox *m_eda_tracks_check = nullptr;
	QCheckBox *m_eda_smooth_check = nullptr;
	// The central track of each group: mean, median (robust to tracking errors) or none.
	QLabel *m_eda_centre_label = nullptr;
	QComboBox *m_eda_centre_combo = nullptr;
	// Bar chart: the layout of grouped bars of counts (side by side, stacked, 100 %), and the error bars of bars of
	// means (when Y is set).
	QLabel *m_eda_bar_layout_label = nullptr;
	QComboBox *m_eda_bar_layout_combo = nullptr;
	QLabel *m_eda_errbar_label = nullptr;
	QComboBox *m_eda_errbar_combo = nullptr;
	// Boxplot: every value as a jittered point, and a violin behind each box.
	QCheckBox *m_eda_points_check = nullptr;
	QCheckBox *m_eda_violin_check = nullptr;
	// Formant chart: the pair of formants (or the three, in 3D), the third variable of the 3D chart, and the scale
	// of the frequencies (Hz, Bark, ERB).
	QLabel *m_eda_formant_pair_label = nullptr;
	QComboBox *m_eda_formant_pair_combo = nullptr;
	QLabel *m_eda_z_slot_label = nullptr;
	QComboBox *m_eda_z_combo = nullptr;
	QLabel *m_eda_scale_label = nullptr;
	QComboBox *m_eda_scale_combo = nullptr;
	// Rename the X/Y/Z slots after the formants of the chosen pair, and pick the columns F1, F2, F3 if they exist.
	void applyFormantPair(bool select_columns);
	FormantPair edaFormantPair() const;
	// Proportion with a numeric X: a logistic curve per group.
	QCheckBox *m_eda_logistic_check = nullptr;
	// Scatter: a LOESS smoother per group, and its span.
	QCheckBox *m_eda_loess_check = nullptr;
	QLabel *m_eda_span_label = nullptr;
	QDoubleSpinBox *m_eda_span_spin = nullptr;
	PlotWidget *m_eda_plot = nullptr;
	QLabel *m_eda_hint_label = nullptr;   // empty-state hint shown under the plot
	QTableWidget *m_eda_summary = nullptr;
	ExploreSummary m_eda_summary_data;  // the contents of the table

	// Detach state for each plot panel. The DetachablePlot struct
	// captures the home-layout / floating-window / placeholder / save-
	// callback wiring that all three panels share; see the helper
	// declarations above (detachPlot / reattachPlot).
	DetachablePlot m_eda_detach;
	DetachablePlot m_diag_detach;
	DetachablePlot m_effects_detach;

	// Column list check mark icon for variables used in the formula.
	QIcon m_check_icon;

	// Post-hoc tab
	QComboBox *m_posthoc_factor_combo = nullptr;
	QComboBox *m_posthoc_by_combo = nullptr;
	QComboBox *m_posthoc_trend_combo = nullptr;
	QComboBox *m_posthoc_adj_combo = nullptr;
	QDoubleSpinBox *m_posthoc_conf_spin = nullptr;
	QTableWidget *m_posthoc_emm_table = nullptr;
	QTableWidget *m_posthoc_contrast_table = nullptr;
	ReportView *m_posthoc_report = nullptr;

	// The post-hoc results as tab-separated text and as LaTeX tables (empty if there are none).
	QString postHocText() const;
	QString postHocLatex() const;
};

} // namespace phonometrica

#endif // PHONOMETRICA_ANALYSIS_VIEW_HPP
