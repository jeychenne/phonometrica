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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Functions common to the plots of the Explore, Effects and Diagnostics tabs of the analysis view: colours,  *
 * order of the levels, detached windows, the plots of a model as a ModelPlotSpec, and the scripts that draw the       *
 * plots. See analysis_view.hpp.                                                                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <phon/statistics/predict.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/plot_colors_dialog.hpp>
#include <phon/gui/plot_script.hpp>
#include <phon/gui/theme/segmented_control.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>

namespace phonometrica {

void AnalysisView::onChooseColors(PlotWidget *plot)
{
	PlotColorsDialog dialog(plot, this);
	connect(&dialog, &PlotColorsDialog::colorsChanged, this, &AnalysisView::setPlotColors);
	if (dialog.exec() == QDialog::Accepted)
		setPlotColors(dialog.colors());
}

void AnalysisView::setPlotColors(const PlotColors &colors)
{
	m_plot_colors = colors;
	for (auto *plot : { m_eda_plot, m_effects_plot, m_plot }) plot->setColors(colors);
}

void AnalysisView::setPlotTextStyle(const QString &family, double size)
{
	m_plot_font = family;
	m_plot_font_size = size;
	for (auto *plot : { m_eda_plot, m_effects_plot, m_plot }) plot->setTextStyle(family, size);
}

void AnalysisView::onOrderLevels(Page page)
{
	if (!m_analysis->has_source()) return;
	if (page == Page::Effects)
	{
		orderLevels(m_effects_level_variables, QString());
		return;
	}
	std::vector<LevelOrderDialog::Variable> variables;
	for (auto &name : m_eda_level_variables)
		variables.push_back({ name, LevelOrderDialog::levelsOf(*m_analysis->data(), name) });
	const auto spec = exploreSpec();
	// A variable whose levels are shown is not the one that they are compared on.
	// Without Y, this is the variable of a histogram.
	const QString &value = spec.y.isEmpty() ? spec.x : spec.y;
	const bool numeric = !m_eda_level_variables.contains(value) && ExplorePlotter::columnIsNumeric(m_analysis->data(), value);
	orderLevels(std::move(variables), numeric ? value : QString());
}

void AnalysisView::orderLevels(std::vector<LevelOrderDialog::Variable> variables, const QString &y)
{
	if (variables.empty()) return;
	LevelOrderDialog dialog(std::move(variables), m_level_orders, m_analysis->data(), y, this);
	connect(&dialog, &LevelOrderDialog::ordersChanged, this, &AnalysisView::setLevelOrders);
	if (dialog.exec() == QDialog::Accepted)
	{
		setLevelOrders(dialog.orders());
		saveLevelOrders();
	}
}

void AnalysisView::setLevelOrders(const LevelOrders &orders)
{
	const auto previous = m_level_orders;
	m_level_orders = orders;
	auto changed = [&](const QString &name) { return previous.value(name) != orders.value(name); };
	if (std::any_of(m_eda_level_variables.begin(), m_eda_level_variables.end(), changed))
	{
		updateEdaPlot();
		updateEdaSummary();
	}
	if (std::any_of(m_effects_level_variables.begin(), m_effects_level_variables.end(),
	                [&](const LevelOrderDialog::Variable &v) { return changed(v.name); }))
		updateEffectsPlot();
}

void AnalysisView::saveLevelOrders()
{
	m_analysis->set_level_orders(toAnalysis(m_level_orders));
}

void AnalysisView::replaceLevelOrders(const LevelOrders &orders)
{
	const bool modified = m_analysis->modified();
	m_level_orders = orders;
	saveLevelOrders();
	if (!modified) m_analysis->set_unmodified();
}

// ── Detach / reattach implementation ─────────────────────────────────
//
// The detachPlot()/reattachPlot() helpers carry the full mechanism.
// The per-panel slots are thin wrappers: they hand the corresponding
// DetachablePlot struct to the helper, which migrates the plot widget
// into a floating QWidget (with its own toolbar exposing the same
// Save... menu the home toolbar provides, plus a Reattach action) and
// inserts a placeholder into the home layout. eventFilter dispatches
// Close events on any of the three floating windows back to the
// matching reattach slot, so closing the window mirrors clicking
// Reattach.

void AnalysisView::detachPlot(DetachablePlot &dp)
{
	if (dp.float_window) {
		// Already detached — just raise the window.
		dp.float_window->raise();
		dp.float_window->activateWindow();
		return;
	}

	// Floating window. Parent is `this` with Qt::Window so it floats
	// independently but is destroyed when the AnalysisView closes.
	dp.float_window = new QWidget(this, Qt::Window);
	dp.float_window->setWindowTitle(dp.window_title);
	dp.float_window->setAttribute(Qt::WA_DeleteOnClose, false);
	dp.float_window->installEventFilter(this);

	auto *layout = new QVBoxLayout(dp.float_window);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// Toolbar: Save... popup menu + Reattach action.
	auto *toolbar = new QToolBar;
	ToolbarKit::setupViewToolbar(toolbar);

	auto *save_menu = new QMenu(dp.float_window);
	dp.add_save_actions(save_menu);

	auto *save_action = new QAction(Theme::icon(":/icons/save.svg"), tr("Save as..."), dp.float_window);
	save_action->setMenu(save_menu);
	toolbar->addAction(save_action);
	if (auto *btn = qobject_cast<QToolButton *>(toolbar->widgetForAction(save_action)))
		btn->setPopupMode(QToolButton::InstantPopup);

	ToolbarKit::addGap(toolbar);
	auto *reattach_action = toolbar->addAction(Theme::icon(":/icons/minimize.svg"), tr("Reattach"));
	reattach_action->setToolTip(tr("Return the plot to the analysis tab"));
	// Dispatch through the matching slot so eventFilter and explicit
	// reattach clicks share one code path.
	if (&dp == &m_eda_detach)
		connect(reattach_action, &QAction::triggered, this, &AnalysisView::onReattachEdaPlot);
	else if (&dp == &m_diag_detach)
		connect(reattach_action, &QAction::triggered, this, &AnalysisView::onReattachDiagPlot);
	else if (&dp == &m_effects_detach)
		connect(reattach_action, &QAction::triggered, this, &AnalysisView::onReattachEffectsPlot);

	layout->addWidget(toolbar);

	// Migrate the plot widget into the floating window.
	dp.home_layout->removeWidget(dp.plot);
	layout->addWidget(dp.plot, 1);
	dp.plot->show();

	// Placeholder in the home tab where the plot used to live.
	dp.placeholder = new QLabel(dp.placeholder_text);
	dp.placeholder->setAlignment(Qt::AlignCenter);
	dp.placeholder->setWordWrap(true);
	QPalette pal = dp.placeholder->palette();
	pal.setColor(QPalette::WindowText, pal.color(QPalette::Disabled, QPalette::WindowText));
	dp.placeholder->setPalette(pal);
	dp.home_layout->insertWidget(dp.home_index, dp.placeholder, dp.home_stretch);

	dp.float_window->resize(700, 500);
	dp.float_window->show();
	dp.float_window->raise();

	updateDetachActionsEnabled();
}

void AnalysisView::reattachPlot(DetachablePlot &dp)
{
	if (!dp.float_window) return;

	auto *float_layout = dp.float_window->layout();
	if (float_layout)
		float_layout->removeWidget(dp.plot);

	if (dp.placeholder) {
		dp.home_layout->removeWidget(dp.placeholder);
		delete dp.placeholder;
		dp.placeholder = nullptr;
	}

	dp.home_layout->insertWidget(dp.home_index, dp.plot, dp.home_stretch);
	dp.plot->show();

	dp.float_window->removeEventFilter(this);
	dp.float_window->hide();
	dp.float_window->deleteLater();
	dp.float_window = nullptr;

	updateDetachActionsEnabled();
}

void AnalysisView::updateDetachActionsEnabled()
{
	// Enable each detach action iff the corresponding plot has data
	// AND it is not already detached. While detached we leave the
	// action enabled so it acts as a "raise the window" shortcut
	// (see the early-out in detachPlot()).
	auto gate = [](const DetachablePlot &dp) {
		if (!dp.detach_action || !dp.plot) return;
		bool detached = (dp.float_window != nullptr);
		dp.detach_action->setEnabled(detached || dp.plot->hasData());
	};
	gate(m_eda_detach);
	gate(m_diag_detach);
	gate(m_effects_detach);
}

void AnalysisView::onDetachEdaPlot()      { detachPlot(m_eda_detach); }
void AnalysisView::onReattachEdaPlot()    { reattachPlot(m_eda_detach); }
void AnalysisView::onDetachDiagPlot()     { detachPlot(m_diag_detach); }
void AnalysisView::onReattachDiagPlot()   { reattachPlot(m_diag_detach); }
void AnalysisView::onDetachEffectsPlot()  { detachPlot(m_effects_detach); }
void AnalysisView::onReattachEffectsPlot(){ reattachPlot(m_effects_detach); }

bool AnalysisView::eventFilter(QObject *obj, QEvent *event)
{
	if (m_eda_controls_scroll && (obj == m_eda_controls_scroll->widget() || obj == m_eda_controls_scroll)
	    && (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Resize))
	{
		// Queued: the layout has not settled yet when these events arrive.
		QMetaObject::invokeMethod(this, &AnalysisView::fitEdaControls, Qt::QueuedConnection);
		return false;
	}

	// When any of the floating plot windows is closed, reattach the
	// matching plot — closing the window is treated as an implicit
	// Reattach.
	if (event->type() == QEvent::Close) {
		if (obj == m_eda_detach.float_window) {
			onReattachEdaPlot();
			return true;
		}
		if (obj == m_diag_detach.float_window) {
			onReattachDiagPlot();
			return true;
		}
		if (obj == m_effects_detach.float_window) {
			onReattachEffectsPlot();
			return true;
		}
	}
	return View::eventFilter(obj, event);
}

// =====================================================================
// Effects and Diagnostics tabs: their plots as a ModelPlotSpec
// =====================================================================

QString AnalysisView::diagnosticPlotName(ModelPlotSpec::Kind kind) const
{
	switch (kind)
	{
	case ModelPlotSpec::Kind::Residuals:       return tr("Residuals vs Fitted");
	case ModelPlotSpec::Kind::QQ:              return tr("Normal Q-Q");
	case ModelPlotSpec::Kind::ScaledResiduals: return tr("Scaled Residuals vs Predicted");
	case ModelPlotSpec::Kind::ScaledQQ:        return tr("Scaled Residuals Q-Q");
	case ModelPlotSpec::Kind::ACF:             return tr("Residual ACF");
	case ModelPlotSpec::Kind::Collinearity:    return tr("Collinearity");
	case ModelPlotSpec::Kind::PPC:             return tr("Posterior Predictive Check");
	case ModelPlotSpec::Kind::Posterior:       return tr("Posterior Densities");
	case ModelPlotSpec::Kind::Effects:         break;
	}
	return QString();
}

ModelPlotSpec AnalysisView::effectsSpec() const
{
	ModelPlotSpec spec;
	spec.kind = ModelPlotSpec::Kind::Effects;
	spec.term = m_effects_focal_combo->currentText();
	if (m_effects_y_combo->currentIndex() > 0) spec.term2 = m_effects_y_combo->currentText();
	spec.term2_given = true;
	if (m_effects_re_combo->currentIndex() > 0)
	{
		spec.re_form = m_effects_re_combo->currentText();
		// All levels: left empty.
		auto checked = m_effects_re_levels->checkedItems();
		if (checked.size() != m_effects_re_levels->count()) spec.levels = checked;
	}
	else if (m_effects_by_combo->currentIndex() > 0)
	{
		spec.by = m_effects_by_combo->currentText();
	}
	if (m_effects_data_combo->isEnabled())
	{
		spec.points = m_effects_data_combo->currentData().toString().section(QLatin1Char(':'), 0, 0);
		spec.pool = effectsData().second;
	}
	spec.intervals = m_effects_show_ci_check->isChecked();
	spec.legend = m_effects_show_legend_check->isChecked();
	spec.original_scale = !m_effects_scale_box->isHidden() && m_effects_scale->currentIndex() == 1;
	QStringList variables;
	for (auto &v : m_effects_level_variables) variables << v.name;
	spec.order = restrictedTo(m_level_orders, variables);
	spec.custom.colors = m_plot_colors;
	spec.custom.font = m_plot_font;
	spec.custom.font_size = m_plot_font_size;
	return spec;
}

ModelPlotSpec AnalysisView::diagnosticsSpec() const
{
	ModelPlotSpec spec;
	const QString name = m_plot_type_combo->currentText();
	for (auto kind : { ModelPlotSpec::Kind::Residuals, ModelPlotSpec::Kind::QQ, ModelPlotSpec::Kind::ScaledResiduals,
	                   ModelPlotSpec::Kind::ScaledQQ, ModelPlotSpec::Kind::ACF, ModelPlotSpec::Kind::Collinearity,
	                   ModelPlotSpec::Kind::PPC, ModelPlotSpec::Kind::Posterior })
	{
		if (diagnosticPlotName(kind) == name) spec.kind = kind;
	}
	if (spec.kind == ModelPlotSpec::Kind::Posterior && !m_posterior_predictors_combo->isHidden())
		spec.coefficients = m_posterior_predictors_combo->checkedItems();
	spec.custom.colors = m_plot_colors;
	spec.custom.font = m_plot_font;
	spec.custom.font_size = m_plot_font_size;
	return spec;
}

QString AnalysisView::setModelPlotSpec(int index, const ModelPlotSpec &spec)
{
	if (index < 0 || index >= m_analysis->model_count())
		return tr("There is no model %1 in this analysis.").arg(index + 1);
	replaceLevelOrders(spec.order);
	setPlotColors(spec.custom.colors);
	setPlotTextStyle(spec.custom.font, spec.custom.font_size);
	if (m_current_model != index)
		m_model_list->setCurrentRow(index);   // displays the model, drawing its plots with the tabs' defaults
	if (m_current_model != index)
		onModelSelected(index);

	auto items = [](const QComboBox *combo, int first) {
		QStringList names;
		for (int i = first; i < combo->count(); i++) names << QStringLiteral("\"%1\"").arg(combo->itemText(i));
		return names.isEmpty() ? tr("none") : names.join(QStringLiteral(", "));
	};
	auto select = [](QComboBox *combo, const QString &text) {
		QSignalBlocker blocker(combo);
		combo->setCurrentIndex(combo->findText(text));
	};

	if (!spec.isEffects())
	{
		const QString name = diagnosticPlotName(spec.kind);
		int i = m_plot_type_combo->findText(name);
		if (i < 0)
		{
			auto &m = m_analysis->model(index);
			if (spec.kind == ModelPlotSpec::Kind::ACF)
				return tr("The residual ACF is only available for frequentist models with smooth terms.");
			if (spec.kind == ModelPlotSpec::Kind::PPC || spec.kind == ModelPlotSpec::Kind::Posterior)
				return m.is_bayesian() ? tr("This plot is not available for this model.")
				                       : tr("This plot is only available for Bayesian models.");
			return tr("This plot is not available for this model.");
		}
		select(m_plot_type_combo, name);
		if (spec.kind == ModelPlotSpec::Kind::ScaledResiduals || spec.kind == ModelPlotSpec::Kind::ScaledQQ)
		{
			// A script's plot is drawn now, with the script's options: the residuals are computed here rather than
			// in the background.
			stats::ScaledResidualOptions options;
			if (spec.nsim) options.nsim = *spec.nsim;
			if (spec.seed) options.seed = *spec.seed;
			options.redraw_random_effects = spec.redraw_random_effects;
			m_display_residual_options = options;
			ensureScaledResiduals(m_analysis->model(index), options);
		}
		updateDiagnosticPlot();
		if (spec.kind == ModelPlotSpec::Kind::Posterior && !spec.coefficients.isEmpty())
		{
			if (m_posterior_predictors_combo->isHidden())
				return tr("The posterior densities of this model cannot be drawn.");
			QStringList available;
			for (int k = 0; k < m_posterior_predictors_combo->count(); k++)
				available << m_posterior_predictors_combo->itemText(k);
			for (auto &c : spec.coefficients)
				if (!available.contains(c))
					return tr("\"%1\" is not a coefficient of the model. Coefficients: %2")
						.arg(c, available.join(QStringLiteral(", ")));
			QSignalBlocker blocker(m_posterior_predictors_combo);
			m_posterior_predictors_combo->setCheckedItems(spec.coefficients);
			updateDiagnosticPlot();
		}
		return QString();
	}

	// Effects. Random group first: choosing one resets the levels, By and the default intervals and legend.
	if (!spec.re_form.isEmpty() && spec.re_form != QLatin1String("none"))
	{
		if (m_effects_re_combo->findText(spec.re_form) <= 0)
			return tr("\"%1\" is not a random-effects grouping factor of the model. Grouping factors: %2")
				.arg(spec.re_form, items(m_effects_re_combo, 1));
		if (!spec.by.isEmpty())
			return tr("\"by\" and \"re_form\" cannot be used together: draw one curve per level of a factor, or of a "
			          "random-effects group.");
		select(m_effects_re_combo, spec.re_form);
	}
	else
	{
		select(m_effects_re_combo, m_effects_re_combo->itemText(0));
	}
	// Populate the levels and set the mode's defaults (intervals, legend, By enabled).
	onEffectsRandomChanged();
	if (!spec.levels.isEmpty())
	{
		if (spec.re_form.isEmpty() || spec.re_form == QLatin1String("none"))
			return tr("\"levels\" needs \"re_form\": the levels of the random-effects group to draw.");
		QStringList available;
		for (int k = 0; k < m_effects_re_levels->count(); k++) available << m_effects_re_levels->itemText(k);
		for (auto &l : spec.levels)
			if (!available.contains(l))
				return tr("\"%1\" is not a level of %2.").arg(l, spec.re_form);
		QSignalBlocker blocker(m_effects_re_levels);
		m_effects_re_levels->setCheckedItems(spec.levels);
	}

	if (!spec.term.isEmpty())
	{
		if (m_effects_focal_combo->findText(spec.term) < 0)
			return tr("\"%1\" is not a predictor of the model. Predictors: %2")
				.arg(spec.term, items(m_effects_focal_combo, 0));
		if (m_effects_focal_combo->currentText() != spec.term)
		{
			select(m_effects_focal_combo, spec.term);
			refreshEffectsSecondAxis();
		}
	}
	if (spec.term2_given)
	{
		if (spec.term2.isEmpty())
			select(m_effects_y_combo, m_effects_y_combo->itemText(0));
		else if (m_effects_y_combo->findText(spec.term2) <= 0)
			return tr("\"%1\" cannot be the second axis of a surface: it must be a numeric predictor other than "
			          "\"%2\". Numeric predictors: %3").arg(spec.term2, m_effects_focal_combo->currentText(),
			                                               items(m_effects_y_combo, 1));
		else
			select(m_effects_y_combo, spec.term2);
	}
	if (!spec.by.isEmpty())
	{
		if (m_effects_by_combo->findText(spec.by) <= 0)
			return tr("\"%1\" is not a categorical predictor of the model. Categorical predictors: %2")
				.arg(spec.by, items(m_effects_by_combo, 1));
		select(m_effects_by_combo, spec.by);
	}
	else if (spec.re_form.isEmpty() || spec.re_form == QLatin1String("none"))
	{
		// Without "by", no curve per level, unless the tab's default for the focal has one (by-factor smooth).
		if (!spec.term.isEmpty())
			select(m_effects_by_combo, m_effects_by_combo->itemText(0));
	}
	selectEffectsData(QString());
	if (!spec.points.isEmpty())
	{
		auto &m = m_analysis->model(index);
		if (m_effects_y_combo->currentIndex() > 0)
			return tr("\"points\" does not apply to a surface, which already shows the observed values of its two predictors.");
		const EffectsData kind = spec.points == QLatin1String("partial") ? EffectsData::PartialResiduals
		                         : spec.points == QLatin1String("means") ? EffectsData::Means : EffectsData::Observations;
		const QString reason = EffectsPoints::unavailable(m, kind);
		if (!reason.isEmpty()) return reason;
		QString id = spec.points;
		if (kind == EffectsData::Means)
		{
			const auto factors = EffectsPoints::groupingFactors(m);
			if (!factors.contains(spec.pool))
				return tr("\"%1\" is not a grouping factor of the model. Grouping factors: \"%2\"")
					.arg(spec.pool, factors.join(QStringLiteral("\", \"")));
			id += QLatin1Char(':') + spec.pool;
		}
		selectEffectsData(id);
	}
	auto set_check = [](QCheckBox *check, std::optional<bool> on) {
		if (!on.has_value()) return;
		QSignalBlocker blocker(check);
		check->setChecked(*on);
	};
	set_check(m_effects_show_ci_check, spec.intervals);
	set_check(m_effects_show_legend_check, spec.legend);
	{
		QSignalBlocker blocker(m_effects_scale);
		m_effects_scale->setCurrentIndex(spec.original_scale ? 1 : 0);
	}
	updateEffectsPlot();
	if (!m_effects_message->isHidden())
		return m_effects_message->text();
	if (spec.original_scale && m_effects_scale_box->isHidden())
		return tr("\"scale\" applies only when the response or the predictor is transformed (e.g. log(ms)).");
	return QString();
}

PlotWidget *AnalysisView::modelPlotWidget(ModelPlotSpec::Kind kind) const
{
	return (kind == ModelPlotSpec::Kind::Effects) ? m_effects_plot : m_plot;
}

const ExploreSummary &AnalysisView::modelPlotSummary(ModelPlotSpec::Kind kind) const
{
	return (kind == ModelPlotSpec::Kind::Effects) ? m_effects_table : m_diag_table;
}

QString AnalysisView::plotScript(Page page) const
{
	// The data: the table of the project the analysis reads, by its path.
	QStringList lines;
	const DataTable *dt = m_analysis->has_source() ? m_analysis->data() : nullptr;
	const QString path = dt ? QString::fromUtf8(dt->path().data(), (int) dt->path().size()) : QString();
	auto literal = [](QString s) {
		s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
		s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
		return QLatin1Char('"') + s + QLatin1Char('"');
	};
	if (path.isEmpty())
		lines << tr("# The data is not saved in a file: save it in the project and give its path below.");
	lines << QStringLiteral("var data = %1(%2)")
		.arg(dt && dt->is<Concordance>() ? QStringLiteral("get_concordance") : QStringLiteral("get_dataset"), literal(path));

	if (page == Page::Exploration)
	{
		auto spec = exploreSpec();
		spec.order = restrictedTo(m_level_orders, m_eda_level_variables);
		spec.custom.colors = m_plot_colors.restrictedTo(m_eda_plot->colorNames());
		const auto [numeric_x, numeric_y] = m_eda_plot->numericAxes();
		spec.custom.references = spec.custom.references.restrictedTo(numeric_x, numeric_y);
		lines << QStringLiteral("var p = ") + exploreSpecToScript(spec, QStringLiteral("data"));
	}
	else
	{
		if (m_current_model < 0 || m_current_model >= m_analysis->model_count())
			return QString();
		// The model, fitted again by the script as the analysis fitted it.
		const auto &m = m_analysis->model(m_current_model);
		QStringList fit_args;
		fit_args << literal(QString::fromUtf8(m.formula.data(), (int) m.formula.size())) << QStringLiteral("data")
		         << literal(QString::fromUtf8(m.family.data(), (int) m.family.size()));
		// The coding of the factors: the reference levels of the analysis, and the contrasts of the model (those of the
		// analysis may have changed since the fit).
		QStringList coding;
		{
			QStringList pairs;
			for (auto &[var, level] : m_analysis->reference_levels())
				pairs << QStringLiteral("%1: %2").arg(literal(QString::fromUtf8(var.data(), (int) var.size())),
				                                      literal(QString::fromUtf8(level.data(), (int) level.size())));
			if (!pairs.isEmpty())
				coding << QStringLiteral("reference_levels = { %1 }").arg(pairs.join(QStringLiteral(", ")));
			pairs.clear();
			for (auto &f : stats::sum_coded_factors(m))
				pairs << QStringLiteral("%1: \"sum\"").arg(literal(QString::fromUtf8(f.first.data(), (int) f.first.size())));
			if (!pairs.isEmpty())
				coding << QStringLiteral("contrasts = { %1 }").arg(pairs.join(QStringLiteral(", ")));
		}
		if (m.is_bayesian())
		{
			// The setters that give the priors of the analysis (none: the defaults).
			auto setters = stats::prior_script_lines(m.priors, "prior");
			QString prior = QStringLiteral("Prior()");
			if (!setters.empty())
			{
				lines << QStringLiteral("var prior = Prior()");
				for (auto &l : setters) lines << QString::fromStdString(l);
				prior = QStringLiteral("prior");
			}
			// With an option, the prior is an option too.
			if (!coding.isEmpty()) prior.prepend(QStringLiteral("prior = "));
			fit_args << prior;
		}
		else
		{
			// REML is the default of GAMs (their smoothing criterion) and of
			// Gaussian mixed models: GCV and an ML mixed model must say so.
			if (m.smoothing_by_gcv()) fit_args << QStringLiteral("fit_method = \"GCV\"");
			else if (m.smoothing_by_ml()) fit_args << QStringLiteral("fit_method = \"ML\"");
			else if (m.has_smooth_terms()) { /* REML, the default */ }
			else if (m.method == stats::Method::REML) fit_args << QStringLiteral("fit_method = \"REML\"");
			else if (m.is_gaussian() && m.has_random_effects()) fit_args << QStringLiteral("fit_method = \"ML\"");
			// The likelihood by quadrature.
			if (m.quadrature > 1) fit_args << QStringLiteral("quadrature = %1").arg(m.quadrature);
		}
		fit_args << coding;
		lines << QStringLiteral("var m = fit(%1)").arg(fit_args.join(QStringLiteral(", ")));
		auto spec = (page == Page::Effects) ? effectsSpec() : diagnosticsSpec();
		spec.custom.colors = m_plot_colors.restrictedTo(modelPlotWidget(spec.kind)->colorNames());
		lines << QStringLiteral("var p = ") + modelPlotSpecToScript(spec, QStringLiteral("m"), QStringLiteral("data"));
	}
	lines << QStringLiteral("view(p)");
	return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

void AnalysisView::copyPlotScript(Page page)
{
	QString text = plotScript(page);
	if (text.isEmpty()) return;
	QApplication::clipboard()->setText(text);
	if (auto *main_win = qobject_cast<QMainWindow *>(window()); main_win && main_win->statusBar())
		main_win->statusBar()->showMessage(tr("Script copied to clipboard"), 2000);
}

} // namespace phonometrica
