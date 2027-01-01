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
 * Purpose: The Diagnostics tab of the analysis view: plots of the residuals, scaled residuals and their tests,        *
 * collinearity, posterior densities and posterior predictive check. See analysis_view.hpp.                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <algorithm>
#include <numeric>
#include <boost/math/distributions/normal.hpp>
#include <QSet>
#include <QSignalBlocker>
#include <phon/statistics/collinearity.hpp>
#include <phon/statistics/residual_acf.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/gui/report_view.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// =====================================================================
// Diagnostic plots
// =====================================================================

void AnalysisView::onPlotTypeChanged(int)
{
	updateDiagnosticPlot();
}

void AnalysisView::updateDiagnosticPlot()
{
	m_diag_table = ExploreSummary();
	m_plot->setReferences({});
	if (m_current_model < 0 || m_current_model >= m_analysis->model_count())
	{
		m_plot->clear();
		clearTestResults();
		m_collinearity_report->setVisible(false);
		m_posterior_predictors_label->setVisible(false);
		m_posterior_predictors_combo->setVisible(false);
		updateDetachActionsEnabled();
		return;
	}

	auto &m = m_analysis->model(m_current_model);

	// Add or remove the Bayesian-only plot types based on the current model.
	// The two entries are appended in fixed order ("Posterior Predictive
	// Check" before "Posterior Densities") so the user sees the diagnostic
	// (does the family fit?) before the inferential view (where are the
	// coefficients?).  Removed cleanly when switching to a frequentist model.
	{
		QSignalBlocker blocker(m_plot_type_combo);
		const QString ppc_label       = tr("Posterior Predictive Check");
		const QString posterior_label = tr("Posterior Densities");

		auto remove_if_present = [&](const QString &label) {
			int idx = m_plot_type_combo->findText(label);
			if (idx >= 0) {
				if (m_plot_type_combo->currentIndex() == idx)
					m_plot_type_combo->setCurrentIndex(0);
				m_plot_type_combo->removeItem(idx);
			}
		};

		// Residual ACF: frequentist GAMs (with or without AR(1)), inserted
		// after the four residual plots, before any Bayesian entries.
		const QString acf_label = tr("Residual ACF");
		if (m.has_smooth_terms() && m.is_frequentist())
		{
			if (m_plot_type_combo->findText(acf_label) < 0)
				m_plot_type_combo->insertItem(4, acf_label);
		}
		else
		{
			remove_if_present(acf_label);
		}

		if (m.is_bayesian())
		{
			if (m_plot_type_combo->findText(ppc_label) < 0)
				m_plot_type_combo->addItem(ppc_label);
			if (m_plot_type_combo->findText(posterior_label) < 0)
				m_plot_type_combo->addItem(posterior_label);
		}
		else
		{
			remove_if_present(ppc_label);
			remove_if_present(posterior_label);
		}
	}

	const QString plot_text = m_plot_type_combo->currentText();
	const bool is_ppc       = (plot_text == tr("Posterior Predictive Check"));
	const bool is_post_dens = (plot_text == tr("Posterior Densities"));
	const bool is_scaled    = (plot_text == tr("Scaled Residuals vs Predicted"))
	                       || (plot_text == tr("Scaled Residuals Q-Q"));

	// The predictor selector is relevant only for the posterior-densities plot
	// on a Bayesian model that actually carries posterior summaries.
	bool show_predictor_combo = is_post_dens
	                         && m.is_bayesian()
	                         && !m.posterior_mean.empty()
	                         && !m.posterior_sd.empty()
	                         && m.nfixed > 0;
	m_posterior_predictors_label->setVisible(show_predictor_combo);
	m_posterior_predictors_combo->setVisible(show_predictor_combo);

	// The residual-test results panel is shown only for scaled-residual plots.
	// The PPC view writes its own short caption into the same panel, and the
	// posterior densities a note when they are approximate.
	if (!is_scaled && !is_ppc)
		clearTestResults();
	m_collinearity_report->setVisible(false);

	if (plot_text == tr("Residuals vs Fitted"))
		plotResidualsVsFitted(m);
	else if (plot_text == tr("Normal Q-Q"))
		plotQQ(m);
	else if (plot_text == tr("Scaled Residuals vs Predicted"))
		plotScaledResidualsVsFitted(m);
	else if (plot_text == tr("Scaled Residuals Q-Q"))
		plotScaledResidualQQ(m);
	else if (plot_text == tr("Residual ACF"))
		plotResidualACF(m);
	else if (plot_text == tr("Collinearity"))
		plotCollinearity(m);
	else if (is_ppc)
		plotPosteriorPredictiveCheck(m);
	else if (is_post_dens)
		plotPosteriorDensities(m);
	else
		m_plot->clear();

	updateDetachActionsEnabled();
}

void AnalysisView::plotResidualsVsFitted(const stats::Model &m)
{
	intptr_t n = m.nobs;
	if (n == 0 || m.fitted.empty() || m.residuals.empty()) {
		m_plot->clear();
		return;
	}

	std::vector<double> x(n), y(n);
	for (intptr_t i = 0; i < n; i++) {
		x[i] = m.fitted[i];
		y[i] = m.residuals[i];
	}

	// Click-to-source: each plotted point is the i-th fitted observation,
	// whose source row is m.source_rows[i] (0-based DataTable row, same base
	// as the Qt model). Empty source_rows means the feature is silently
	// disabled (older saved analyses).
	std::vector<intptr_t> rows;
	if (m.has_source_rows()) {
		rows.reserve(n);
		for (intptr_t i = 0; i < n; i++)
			rows.push_back(m.source_rows[(size_t) i]);
	}

	m_plot->setData(std::move(x), std::move(y),
	                tr("Fitted values"), tr("Residuals"),
	                tr("Residuals vs Fitted"),
	                PlotWidget::RefLine::HorizontalAtZero,
	                false, false, {}, std::move(rows));
	m_plot->clearFixedYTicks();
}

// Autocorrelation function of the residuals in fitting order (stats::residual_acf). It is calculated within the
// series when they are known: those of the AR(1) model, or the matches of a concordance in long layout. Without them,
// all the rows form one series, as in R's acf(). For a model with AR(1) residuals, the normalized residuals (mgcv's
// std.rsd, as AR.resid computes them; itsadug's resid_gam differs by a factor √(1 − ρ²) and drops the first
// observation of each series) are used: if ρ is right they show no autocorrelation.
// Without AR(1), a large lag-1 value suggests refitting with AR(1)
// residuals, with that value as a first guess for ρ.
void AnalysisView::plotResidualACF(const stats::Model &m)
{
	std::vector<intptr_t> starts;
	if (m.has_ar())
		starts = m.ar_starts;
	else if (m.has_source_rows() && m_analysis->has_source())
	{
		const DataTable *data = m_analysis->data();
		auto series = [&](intptr_t i) {
			const intptr_t row = m.source_rows[(size_t) i];
			return row >= 0 && row < data->row_count() ? data->row_series(row) : -1;
		};
		for (intptr_t i = 1; i < (intptr_t) m.source_rows.size(); i++)
			if (series(i) != series(i - 1)) starts.push_back(i);
	}
	const stats::ResidualAcf acf = stats::residual_acf(m.has_ar() && m.ar_residuals.size() == m.nobs ? m.ar_residuals : m.residuals, starts);
	if (acf.value.empty()) {
		m_plot->clear();
		return;
	}

	// Stems drawn as one path: up and down at each lag, along y = 0 between lags.
	PlotWidget::LineCurve stems, upper, lower;
	stems.name = m.has_ar() ? tr("ACF (normalized residuals)") : tr("ACF (residuals)");
	upper.name = tr("95% bounds (white noise)");
	for (size_t k = 0; k < acf.value.size(); k++)
	{
		const double lag = (double) k;
		stems.x.insert(stems.x.end(), { lag, lag, lag });
		stems.y.insert(stems.y.end(), { 0.0, acf.value[k], 0.0 });
		upper.x.push_back(lag);
		upper.y.push_back(acf.bound[k]);
		lower.x.push_back(lag);
		lower.y.push_back(-acf.bound[k]);
	}
	stems.fill = false;
	for (auto *c : { &upper, &lower })
	{
		c->fill = false;
		c->dashed = true;
		c->color = Theme::color(ThemeRole::Error);
	}

	QString title = m.has_ar()
		? tr("ACF of normalized residuals (AR(1), rho = %1)").arg(m.ar.rho, 0, 'f', 3)
		: tr("ACF of residuals");
	if (acf.series > 1) title += tr(", within %1 series").arg(acf.series);
	m_plot->setLinePlotData({ stems, upper, lower }, tr("Lag"), tr("ACF"), title);
	m_plot->clearFixedYTicks();
}

// The variance inflation factors of the terms (stats::collinearity), one bar per term, with their table under the plot.
void AnalysisView::plotCollinearity(const stats::Model &m)
{
	try
	{
		const auto result = stats::collinearity(m);
		std::vector<QString> labels;
		std::vector<double> values;
		m_diag_table.headers << tr("Term") << tr("df") << tr("VIF") << tr("SE factor") << tr("VIF as coded");
		m_diag_table.key_count = 1;
		for (intptr_t i = 0; i < result.term.size(); i++)
		{
			const QString term = QString::fromUtf8(result.term[i].data(), (int) result.term[i].size());
			labels.push_back(QString(term).replace(QLatin1Char(':'), QStringLiteral(" × ")));
			values.push_back(result.vif[i]);
			auto number = [](double v) { return QString::number(v, 'g', 10); };
			m_diag_table.rows.push_back({ term, number(result.df[i]), number(result.vif[i]), number(result.se_factor[i]),
			                              std::isnan(result.vif_coded[i]) ? QString() : number(result.vif_coded[i]) });
		}
		m_plot->setBarValueData(std::move(labels), {}, { std::move(values) }, {}, {}, tr("Term"),
		                        tr("Variance inflation factor (VIF)"), tr("Collinearity"));
		m_plot->setBarReferenceLines({ stats::vif_moderate, stats::vif_high });
		m_plot->clearFixedYTicks();
		m_collinearity_report->setBlocks(buildCollinearityReport(m, result));
		m_collinearity_report->setVisible(true);
	}
	catch (std::exception &e)
	{
		m_diag_table = ExploreSummary();
		m_plot->clear();
		showDiagnosticNote(QString::fromUtf8(e.what()));
	}
}

void AnalysisView::plotQQ(const stats::Model &m)
{
	intptr_t n = m.nobs;
	if (n == 0 || m.residuals.empty()) {
		m_plot->clear();
		return;
	}

	// Standardize residuals
	std::vector<double> resid(n);
	double sum = 0;
	for (intptr_t i = 0; i < n; i++) {
		resid[i] = m.residuals[i];
		sum += resid[i];
	}
	double mean = sum / n;
	double ss = 0;
	for (intptr_t i = 0; i < n; i++) {
		resid[i] -= mean;
		ss += resid[i] * resid[i];
	}
	double sd = std::sqrt(ss / (n - 1));
	if (sd > 0) {
		for (intptr_t i = 0; i < n; i++)
			resid[i] /= sd;
	}

	// Sort
	std::vector<intptr_t> idx(n);
	std::iota(idx.begin(), idx.end(), 0);
	std::sort(idx.begin(), idx.end(), [&](intptr_t a, intptr_t b) {
		return resid[a] < resid[b];
	});

	// Theoretical quantiles
	boost::math::normal_distribution<double> norm(0.0, 1.0);
	std::vector<double> theoretical(n), sample(n);
	for (intptr_t i = 0; i < n; i++) {
		theoretical[i] = boost::math::quantile(norm, (i + 0.5) / n);
		sample[i] = resid[idx[i]];
	}

	// Click-to-source: plot point i corresponds to the idx[i]-th fitted
	// observation (the one with the i-th smallest standardised residual).
	std::vector<intptr_t> rows;
	if (m.has_source_rows()) {
		rows.reserve(n);
		for (intptr_t i = 0; i < n; i++)
			rows.push_back(m.source_rows[(size_t) idx[i]]);
	}

	m_plot->setData(std::move(theoretical), std::move(sample),
	                tr("Theoretical Quantiles"), tr("Sample Quantiles"),
	                tr("Normal Q-Q"),
	                PlotWidget::RefLine::Diagonal,
	                false, false, {}, std::move(rows));
	m_plot->clearFixedYTicks();
}

static bool sameResidualOptions(const stats::ScaledResidualOptions &a, const stats::ScaledResidualOptions &b)
{
	return a.nsim == b.nsim && a.seed == b.seed && a.redraw_random_effects == b.redraw_random_effects;
}

const stats::ScaledResidualResult *AnalysisView::ensureScaledResiduals(const stats::Model &m,
                                                                       const stats::ScaledResidualOptions &options)
{
	// Cache hit: this model has already been processed with these options. Return the result if the computation
	// succeeded, or null if it failed: the reason is in m_scaled_residuals_error and is shown in the plot views.
	if (m_scaled_residuals_model == m_current_model && sameResidualOptions(m_scaled_residuals_options, options))
		return m_scaled_residuals ? &*m_scaled_residuals : nullptr;

	m_scaled_residuals_options = options;
	m_scaled_residuals_model = m_current_model;
	try
	{
		m_scaled_residuals = stats::compute_scaled_residuals(m, options);
		m_scaled_residuals_error.clear();
		return &*m_scaled_residuals;
	}
	catch (std::exception &e)
	{
		m_scaled_residuals.reset();
		m_scaled_residuals_error = QString::fromUtf8(e.what());
		return nullptr;
	}
}

const stats::ScaledResidualResult *AnalysisView::requestScaledResiduals(const stats::Model &m, bool *failed)
{
	*failed = false;
	const stats::ScaledResidualOptions defaults = m_display_residual_options;
	if (m_scaled_residuals_model == m_current_model && sameResidualOptions(m_scaled_residuals_options, defaults))
	{
		*failed = !m_scaled_residuals;
		return m_scaled_residuals ? &*m_scaled_residuals : nullptr;
	}

	const QString computing = tr("Computing the scaled residuals\u2026");
	if (m_residuals_pending == m_residuals_generation)
	{
		// Already being computed for this model.
		m_plot->showMessage(computing);
		showDiagnosticNote(computing);
		return nullptr;
	}

	// The data the computation needs are copied here, in the interface thread: the worker reads nothing of the model,
	// which may be refitted, removed or moved (the list of models is a vector) while it runs.
	auto cancel = std::make_shared<std::atomic<bool>>(false);
	stats::ScaledResidualOptions options = defaults;
	options.cancel = cancel.get();
	std::shared_ptr<const stats::ScaledResidualInput> input;
	try
	{
		input = stats::prepare_scaled_residuals(m, options);
	}
	catch (std::exception &e)
	{
		m_scaled_residuals.reset();
		m_scaled_residuals_model = m_current_model;
		m_scaled_residuals_options = defaults;
		m_scaled_residuals_error = QString::fromUtf8(e.what());
		*failed = true;
		return nullptr;
	}

	if (m_residuals_cancel) m_residuals_cancel->store(true);   // an earlier request, if it is still running
	m_residuals_cancel = cancel;
	const int generation = m_residuals_generation;
	m_residuals_pending = generation;
	m_plot->showMessage(computing);
	showDiagnosticNote(computing);

	struct Outcome
	{
		std::optional<stats::ScaledResidualResult> result;
		QString error;
	};
	auto outcome = std::make_shared<Outcome>();
	m_residuals_task->run(
		[input, cancel, outcome]() {
			// `cancel` is captured to keep the flag that input->opt.cancel points to alive.
			try
			{
				outcome->result = stats::compute_scaled_residuals(*input);
			}
			catch (stats::ScaledResidualsCancelled &)
			{
			}
			catch (std::exception &e)
			{
				outcome->error = QString::fromUtf8(e.what());
			}
		},
		[this, generation, outcome]() {
			// A result computed for an earlier state of the view (another model, a model since refitted or removed)
			// is discarded.
			if (generation != m_residuals_generation) return;
			m_residuals_pending = -1;
			if (!outcome->result && outcome->error.isEmpty()) return;   // cancelled
			m_scaled_residuals_model = m_current_model;
			m_scaled_residuals_options = m_display_residual_options;
			m_scaled_residuals = std::move(outcome->result);
			m_scaled_residuals_error = outcome->error;
			updateDiagnosticPlot();
		});
	return nullptr;
}

void AnalysisView::invalidateScaledResiduals()
{
	m_scaled_residuals.reset();
	m_scaled_residuals_model = -1;
	m_scaled_residuals_error.clear();
	m_residuals_generation++;
	m_residuals_pending = -1;
	if (m_residuals_cancel)
	{
		m_residuals_cancel->store(true);
		m_residuals_cancel.reset();
	}
}

bool AnalysisView::scaledResidualsPending() const
{
	return m_residuals_pending >= 0 && m_residuals_pending == m_residuals_generation;
}

const stats::ScaledResidualResult *AnalysisView::currentScaledResiduals() const
{
	if (m_scaled_residuals_model != m_current_model || m_current_model < 0) return nullptr;
	return m_scaled_residuals ? &*m_scaled_residuals : nullptr;
}

// Binned quantile lines of the plot of the scaled residuals against the predictions: the residuals, ordered by
// their x value, are cut into k bins of (nearly) equal count, and the empirical 0.25, 0.5 and 0.75 quantiles of each
// bin (R's default, type 7) are joined at the mean x of the bin. Under a correct model the three lines lie near
// 0.25, 0.5 and 0.75 (drawn dashed); a curved or tilted median shows a wrong mean structure, which the tests do not
// detect. k = round(sqrt(n) / 2) between 3 and 20 (bins of about 2 sqrt(n) residuals: 10 at n = 30, 20 at
// n = 100, 80 or more from n = 1,600 on, where k reaches 20); no lines below n = 30. DHARMa draws quantile
// regressions (qgam) here and tests them; these binned quantiles are Phonometrica's simpler substitute, with no test.
static std::vector<PlotWidget::GuideLine> scaledResidualQuantileLines(const std::vector<double> &x,
                                                                      const std::vector<double> &y)
{
	std::vector<PlotWidget::GuideLine> lines;
	const intptr_t n = (intptr_t) std::min(x.size(), y.size());
	for (double q : { 0.25, 0.75 })
	{
		PlotWidget::GuideLine g;
		g.y = { q };
		lines.push_back(std::move(g));
	}
	if (n < 30) return lines;
	const intptr_t k = std::clamp<intptr_t>(std::lround(std::sqrt(double(n)) / 2.0), 3, 20);
	std::vector<intptr_t> order((size_t) n);
	std::iota(order.begin(), order.end(), 0);
	std::stable_sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) { return x[a] < x[b]; });
	PlotWidget::GuideLine lo, mid, hi;
	mid.emphasis = true;
	std::vector<double> v;
	for (intptr_t b = 0; b < k; b++)
	{
		const intptr_t i0 = b * n / k, i1 = (b + 1) * n / k;
		if (i1 <= i0) continue;
		v.clear();
		double xs = 0;
		for (intptr_t i = i0; i < i1; i++) { v.push_back(y[order[i]]); xs += x[order[i]]; }
		std::sort(v.begin(), v.end());
		auto quantile = [&](double p) {
			double h = (double(v.size()) - 1) * p;
			size_t j = (size_t) std::floor(h);
			if (j + 1 >= v.size()) return v.back();
			return v[j] + (h - double(j)) * (v[j + 1] - v[j]);
		};
		const double xm = xs / double(i1 - i0);
		lo.x.push_back(xm); lo.y.push_back(quantile(0.25));
		mid.x.push_back(xm); mid.y.push_back(quantile(0.5));
		hi.x.push_back(xm); hi.y.push_back(quantile(0.75));
	}
	lines.push_back(std::move(lo));
	lines.push_back(std::move(hi));
	lines.push_back(std::move(mid));
	return lines;
}

void AnalysisView::plotScaledResidualsVsFitted(const stats::Model &m)
{
	bool failed = false;
	auto *sr = requestScaledResiduals(m, &failed);
	if (!sr) {
		if (failed) showResidualUnavailable();
		return;
	}

	intptr_t n = m.nobs;

	// Rank-transform the predictions to [0, 1], as DHARMa's x-axis ("Model
	// predictions, rank transformed"; the convention of DHARMa 0.4.7's
	// plotResiduals(rank = TRUE), by Florian Hartig, GPL >= 3; the average
	// ranks are divided here by n + 1, by DHARMa by the largest rank). This
	// spreads observations evenly across the x-axis, making patterns visible
	// even when predictions cluster. The predictions are the fixed-effects
	// predictions (sr->fixed_predictions): for a mixed model, or a model with
	// s(g, bs = "re") terms, they leave out the random effects, which the
	// simulations redraw, as DHARMa's predict(re.form = ~0) for lme4 and
	// glmmTMB fits (for s(g, bs = "re") this is Phonometrica's choice:
	// DHARMa's getFitted.gam keeps the smooths of a gam). Against the
	// fitted values, which contain the estimated random effects, the
	// residuals of a correct mixed model would rise with x (audit A8-F2).
	// For other models they are the fitted values.
	std::vector<double> fitted(n), y(n);
	for (intptr_t i = 0; i < n; i++) {
		fitted[i] = sr->fixed_predictions[i];
		y[i] = sr->residuals[i];
	}

	// Compute ranks (average rank for ties).
	std::vector<intptr_t> order(n);
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(), [&](intptr_t a, intptr_t b) {
		return fitted[a] < fitted[b];
	});

	std::vector<double> x(n);
	intptr_t i = 0;
	while (i < n)
	{
		// Find run of tied values.
		intptr_t j = i + 1;
		while (j < n && fitted[order[j]] == fitted[order[i]])
			j++;
		// Average rank for this group: midpoint of [i+1, j] mapped to (0, 1).
		double avg_rank = 0.5 * (i + 1 + j);
		double rank_scaled = avg_rank / (n + 1);
		for (intptr_t k = i; k < j; k++)
			x[order[k]] = rank_scaled;
		i = j;
	}

	// Click-to-source: plot point i corresponds to the i-th fitted
	// observation, whose source row is m.source_rows[i] (0-based). Empty
	// vector means click-to-source is silently disabled.
	std::vector<intptr_t> rows;
	if (m.has_source_rows()) {
		rows.reserve(n);
		for (intptr_t k = 0; k < n; k++)
			rows.push_back(m.source_rows[(size_t) k]);
	}

	auto lines = scaledResidualQuantileLines(x, y);
	m_plot->setData(std::move(x), std::move(y),
	                sr->has_random_effects ? tr("Fixed-effects predictions (rank transformed)")
	                                           : tr("Model predictions (rank transformed)"),
	                tr("Scaled residual"),
	                tr("Scaled Residuals vs Predicted"),
	                PlotWidget::RefLine::HorizontalAtHalf,
	                false, false, {}, std::move(rows));
	m_plot->setGuideLines(std::move(lines));
	m_plot->setFixedYTicks({0.0, 0.25, 0.50, 0.75, 1.0});

	updateTestResults(m, *sr);
}

void AnalysisView::plotScaledResidualQQ(const stats::Model &m)
{
	bool failed = false;
	auto *sr = requestScaledResiduals(m, &failed);
	if (!sr) {
		if (failed) showResidualUnavailable();
		return;
	}

	intptr_t n = m.nobs;

	// Indexed sort so we can map each plot point back to the original
	// observation (and hence to its source row). idx[i] is the 0-based
	// fitted-observation index whose residual lands at sorted-position i.
	std::vector<intptr_t> idx(n);
	std::iota(idx.begin(), idx.end(), 0);
	std::sort(idx.begin(), idx.end(), [&](intptr_t a, intptr_t b) {
		return sr->residuals[a] < sr->residuals[b];
	});

	std::vector<double> sorted(n);
	for (intptr_t i = 0; i < n; i++)
		sorted[i] = sr->residuals[idx[i]];

	// Theoretical quantiles: (i + 0.5) / n
	std::vector<double> theoretical(n);
	for (intptr_t i = 0; i < n; i++)
		theoretical[i] = (i + 0.5) / n;

	// Click-to-source: plot point i corresponds to fitted obs idx[i].
	std::vector<intptr_t> rows;
	if (m.has_source_rows()) {
		rows.reserve(n);
		for (intptr_t i = 0; i < n; i++)
			rows.push_back(m.source_rows[(size_t) idx[i]]);
	}

	m_plot->setData(std::move(theoretical), std::move(sorted),
	                tr("Theoretical (Uniform)"), tr("Sample"),
	                tr("Scaled Residuals Q-Q"),
	                PlotWidget::RefLine::Diagonal,
	                false, false, {}, std::move(rows));
	m_plot->setFixedYTicks({0.0, 0.25, 0.50, 0.75, 1.0});

	updateTestResults(m, *sr);
}


void AnalysisView::plotPosteriorDensities(const stats::Model &m)
{
	// Defensive guard. The "Posterior Densities" plot type is added to the
	// combo only for Bayesian models in updateDiagnosticPlot(), so this branch
	// is normally unreachable from the GUI; keep it as a safety net.
	if (!m.is_bayesian())
	{
		m_plot->clear();
		return;
	}

	if (m.posterior_mean.empty() || m.posterior_sd.empty())
	{
		m_plot->clear();
		return;
	}

	intptr_t ncoef = m.nfixed;

	// Build the current list of non-intercept coefficient names. This is the
	// universe the user picks from in m_posterior_predictors_combo.
	QStringList current_names;
	current_names.reserve((int)ncoef);
	for (intptr_t j = 0; j < ncoef; j++)
	{
		QString name = (j < m.coef_names.size())
			? QString::fromUtf8(m.coef_names[j].data(), (int)m.coef_names[j].size())
			: QStringLiteral("coef %1").arg(j + 1);
		current_names << name;
	}

	// Repopulate the combo only when the predictor set changes (e.g. another
	// model was selected). In that case default to all-checked. Block signals
	// so the repopulation doesn't re-enter updateDiagnosticPlot().
	if (current_names != m_posterior_last_predictors)
	{
		QSignalBlocker blocker(m_posterior_predictors_combo);
		m_posterior_predictors_combo->setItems(current_names);
		m_posterior_predictors_combo->checkAll(true);
		m_posterior_last_predictors = current_names;
	}

	// Current user selection. NB: CheckableComboBox displays "(all)" when zero
	// items are checked as well as when all are — unchecking everything will
	// simply yield an empty plot, and the user can re-check via "Select all"
	// in the popup.
	QStringList checked = m_posterior_predictors_combo->checkedItems();
	QSet<QString> checked_set(checked.begin(), checked.end());

	std::vector<PlotWidget::LineCurve> curves;
	curves.reserve(ncoef);

	// The distribution that the coefficient table summarises (emmeans.cpp).
	bool approximate = false;
	for (intptr_t j = 0; j < ncoef; j++)
	{
		const QString &name = current_names[(int)j];
		if (!checked_set.contains(name)) continue;
		auto density = stats::coefficient_posterior_density(m, j);
		if (density.x.empty()) continue;
		approximate = approximate || density.approximate;

		PlotWidget::LineCurve curve;
		curve.name = name;
		curve.x = std::move(density.x);
		curve.y = std::move(density.y);
		curves.push_back(std::move(curve));
	}

	if (curves.empty())
	{
		m_plot->clear();
		return;
	}

	// Passing only the selected curves to setLinePlotData causes
	// PlotWidget::renderLinePlot to recompute x/y ranges from the filtered
	// data, so axis scales update automatically on every selection change.
	m_plot->setLinePlotData(std::move(curves),
	                         tr("Coefficient value"), tr("Density"),
	                         tr("Posterior Densities"));
	m_plot->clearFixedYTicks();
	if (approximate)
		showDiagnosticNote(tr("Normal curves with the mean and SD of the coefficient table: the posterior of the coefficients "
		                      "was not saved with this model (an analysis saved by an earlier version). Refit the model to "
		                      "draw its own posterior."));
}


// =====================================================================
// Posterior predictive check
// =====================================================================
//
// Runs a Bayesian posterior-predictive simulation (200 draws) and
// renders the result in a family-appropriate way:
//   • Continuous (Gaussian / Student t / Beta): density overlay
//   • Bernoulli binomial: bar plot with posterior-predictive intervals
//   • Poisson / negative binomial: standing rootogram on the √-scale
// The simulation itself is in phon/statistics/posterior_predictive.cpp.
// Diagnostic-side caching mirrors the scaled-residuals path, so flipping
// between the PPC view and the scaled-residual views does not retrigger
// the (200-replicate) simulation.

const stats::PosteriorPredictiveResult *
AnalysisView::ensurePosteriorPredictive(const stats::Model &m)
{
	if (m_ppc_model == m_current_model)
		return m_ppc ? &*m_ppc : nullptr;

	if (!m.is_bayesian()) {
		m_ppc.reset();
		m_ppc_model = m_current_model;
		m_ppc_error = tr("Posterior predictive checks are only available for Bayesian models.");
		return nullptr;
	}
	if (m.nobs == 0 || m.y.empty()) {
		m_ppc.reset();
		m_ppc_model = m_current_model;
		m_ppc_error = tr("Posterior predictive checks are not available: this model carries no fitted data.");
		return nullptr;
	}

	try
	{
		m_ppc = stats::compute_posterior_predictive(m);
		m_ppc_model = m_current_model;
		m_ppc_error.clear();
		return &*m_ppc;
	}
	catch (std::exception &e)
	{
		m_ppc.reset();
		m_ppc_model = m_current_model;
		m_ppc_error = QString::fromUtf8(e.what());
		return nullptr;
	}
}


void AnalysisView::plotPosteriorPredictiveCheck(const stats::Model &m)
{
	// Defensive guard: the combo entry is only added for Bayesian models.
	if (!m.is_bayesian())
	{
		m_plot->clear();
		clearTestResults();
		return;
	}

	auto *ppc = ensurePosteriorPredictive(m);
	if (!ppc)
	{
		m_plot->clear();
		QString message = m_ppc_error.isEmpty()
			? tr("Posterior predictive checks are not available for this model.")
			: m_ppc_error;
		showDiagnosticNote(message, true);
		return;
	}

	const QString title = QString::fromUtf8(ppc->title.data(), (int)ppc->title.size());
	const QString xlbl  = QString::fromUtf8(ppc->x_label.data(), (int)ppc->x_label.size());
	const QString ylbl  = QString::fromUtf8(ppc->y_label.data(), (int)ppc->y_label.size());

	switch (ppc->kind)
	{
	case stats::PpcKind::Density:
	{
		std::vector<PlotWidget::LineCurve> curves;
		curves.reserve(ppc->rep_densities.size() + 1);

		// Replicates first (background); they will be painted beneath the
		// observed curve regardless of curve order — renderLinePlot
		// partitions by `highlight` and draws backgrounds first.
		for (auto &rd : ppc->rep_densities) {
			PlotWidget::LineCurve c;
			c.x = rd.x;
			c.y = rd.y;
			c.highlight = false;
			curves.push_back(std::move(c));
		}

		// Observed (highlight).
		PlotWidget::LineCurve obs;
		obs.name = tr("y");
		obs.x = ppc->obs_density.x;
		obs.y = ppc->obs_density.y;
		obs.highlight = true;
		curves.push_back(std::move(obs));

		m_plot->setLinePlotData(std::move(curves), xlbl, ylbl, title);
		m_plot->clearFixedYTicks();
		break;
	}
	case stats::PpcKind::BinomialBars:
	case stats::PpcKind::Rootogram:
	{
		std::vector<PlotWidget::PpcBarPoint> points;
		points.reserve(ppc->discrete.size());
		for (auto &pt : ppc->discrete) {
			PlotWidget::PpcBarPoint q;
			q.x = pt.x;
			q.obs = pt.obs;
			q.exp_mean = pt.exp_mean;
			q.exp_lo = pt.exp_lo;
			q.exp_hi = pt.exp_hi;
			points.push_back(q);
		}
		bool integer_ticks = (ppc->kind == stats::PpcKind::Rootogram);
		m_plot->setPpcDiscreteData(std::move(points), xlbl, ylbl, title, integer_ticks);
		m_plot->clearFixedYTicks();
		break;
	}
	}

	// Caption-style note in the test-results panel: brief and self-explanatory.
	// The wording is family-specific because the density overlay has no
	// explicit "band" (the spread of replicate curves is the band visually),
	// whereas the discrete variants do show a 5-95% I-bar at each x.
	QString caption;
	if (ppc->kind == stats::PpcKind::Density)
	{
		caption = tr("%1 posterior draws, %2 replicate curves shown.  "
		             "Dark curve: observed y.  Light curves: replicate densities "
		             "drawn from the posterior.  The most extreme replicated values may lie outside the plot.")
			.arg(ppc->n_replicates)
			.arg(ppc->n_overlay);
	}
	else
	{
		caption = tr("%1 posterior draws.  Bars: observed.  "
		             "Intervals span the 5\u201395% posterior predictive range.")
			.arg(ppc->n_replicates);
	}
	showDiagnosticNote(caption);
}


void AnalysisView::updateTestResults(const stats::Model &m, const stats::ScaledResidualResult &sr)
{
	static const QLocale english(QLocale::English);
	auto number = [](double v, int decimals) {
		QString s = english.toString(v, 'f', decimals);
		if (s.startsWith(QLatin1Char('-'))) s.replace(0, 1, QChar(0x2212));
		return s;
	};
	// APA style: "p < .001", "p = .042".
	auto p_text = [](double p) {
		if (!std::isfinite(p)) return QStringLiteral("p = —");
		if (p < 0.001) return QStringLiteral("p < .001");
		QString s = QString::number(p, 'f', 3);
		if (s.startsWith(QLatin1String("0."))) s.remove(0, 1);
		return QStringLiteral("p = ") + s;
	};
	auto setVerdict = [](TestCard &tc, bool ok, const QString &text) {
		tc.verdict->setText((ok ? QStringLiteral("✓ ") : QStringLiteral("! ")) + text);
		Theme::setTone(tc.verdict, ok ? TextTone::Success : TextTone::Warning);
	};

	// The tests, for plot() in scripts.
	m_diag_table = ExploreSummary();
	m_diag_table.headers << tr("Test") << tr("Statistic") << tr("Value") << tr("p");
	m_diag_table.key_count = 2;
	auto add_test = [this](const QString &test, const QString &stat, double value, double p) {
		m_diag_table.rows.push_back({ test, stat, QString::number(value, 'g', 10), QString::number(p, 'g', 10) });
	};
	add_test(tr("Uniformity (KS)"), QStringLiteral("D"), sr.ks_statistic, sr.ks_pvalue);
	add_test(sr.dispersion_informative ? tr("Dispersion") : tr("Dispersion (not informative for this family)"),
	         tr("ratio"), sr.dispersion_ratio, sr.dispersion_pvalue);
	add_test(tr("Outliers"), tr("count"), double(sr.n_outliers), sr.outlier_pvalue);

	m_test_uniformity.value->setText(QStringLiteral("D = ") + number(sr.ks_statistic, 3));
	m_test_uniformity.p->setText(p_text(sr.ks_pvalue));
	// Too many estimated coefficients for the number of observations for a test (audit A8-F14): its statistic and
	// p-value are shown, with a note in place of the verdict.
	const QString too_few = QString::fromStdString(sr.guard_note);   // not empty when a test is not reliable
	auto setUnreliable = [&too_few](TestCard &tc) {
		tc.verdict->setText(too_few);
		Theme::setTone(tc.verdict, TextTone::Hint);
	};
	bool uniform = !(sr.ks_pvalue < 0.05);
	if (sr.ks_reliable)
		setVerdict(m_test_uniformity, uniform, uniform ? tr("No evidence of misfit") : tr("The residuals are not uniform"));
	else
		setUnreliable(m_test_uniformity);

	m_test_dispersion.value->setText(tr("ratio = %1").arg(number(sr.dispersion_ratio, 2)));
	if (sr.dispersion_informative)
	{
		m_test_dispersion.p->setText(p_text(sr.dispersion_pvalue));
		bool dispersion_ok = !(sr.dispersion_pvalue < 0.05);
		if (!sr.dispersion_reliable)
			setUnreliable(m_test_dispersion);
		else
			setVerdict(m_test_dispersion, dispersion_ok,
			           dispersion_ok ? tr("As expected by the model")
			           : sr.dispersion_ratio > 1.0 ? tr("Overdispersion") : tr("Underdispersion"));
		// Poisson: the observed variance is corrected for the coefficients estimated from the same data (A8-F6).
		if (sr.dispersion_corrected)
			m_test_dispersion.verdict->setText(m_test_dispersion.verdict->text() + QLatin1Char(' ') +
				(sr.dispersion_reliable ? tr("(ratio corrected for the estimated coefficients)")
				                        : tr("The ratio is corrected for the estimated coefficients.")));
	}
	else
	{
		// Gaussian, negative binomial, beta and Student t: the scale is estimated from the same residuals, so the
		// ratio stays near its expected value whatever the data (audit A8-F4). No verdict.
		m_test_dispersion.p->clear();
		m_test_dispersion.verdict->setText(QString::fromUtf8(stats::dispersion_not_informative_note(m.family)));
		Theme::setTone(m_test_dispersion.verdict, TextTone::Hint);
	}

	m_test_outliers.value->setText(sr.n_outliers == 1 ? tr("1 outlier") : tr("%1 outliers").arg(sr.n_outliers));
	m_test_outliers.p->setText(p_text(sr.outlier_pvalue));
	// Two-sided test: the verdict says in which direction the count departs from the simulated data sets.
	bool outliers_ok = !(sr.outlier_pvalue < 0.05) || sr.outlier_direction == 0;
	if (sr.outliers_reliable)
		setVerdict(m_test_outliers, outliers_ok,
		           outliers_ok ? tr("As expected by the model")
		           : sr.outlier_direction > 0 ? tr("More than expected") : tr("Fewer than expected"));
	else
		setUnreliable(m_test_outliers);

	// The fit's warning above the cards, when the fit is flagged (not converged, not well identified: separation, a
	// boundary fit, nu on a bound...), as above the post hoc tables (audit A8-F9).
	const String w = stats::posthoc_fit_warning(m);
	if (!w.empty())
	{
		const String &text = m.fit_warning.empty() ? w : m.fit_warning;
		m_test_message->setText(tr("The fit carries a warning: %1").arg(QString::fromUtf8(text.data(), (int) text.size())));
		Theme::setTone(m_test_message, TextTone::Warning);
		m_test_message->setVisible(true);
	}
	else
	{
		m_test_message->setVisible(false);
	}
	m_test_cards->setVisible(true);
	m_test_results_group->setVisible(true);
}

void AnalysisView::showDiagnosticNote(const QString &text, bool warning)
{
	m_test_message->setText(text);
	Theme::setTone(m_test_message, warning ? TextTone::Warning : TextTone::Hint);
	m_test_message->setVisible(true);
	m_test_cards->setVisible(false);
	m_test_results_group->setVisible(true);
}

void AnalysisView::clearTestResults()
{
	m_test_results_group->setVisible(false);
	m_test_message->clear();
}

void AnalysisView::showResidualUnavailable()
{
	// Inline message used in place of a modal popup when scaled residuals
	// can't be computed for the current model. Confined to the scaled-residual
	// plot views; other diagnostics and the model summary are unaffected.
	m_plot->clear();

	QString message = m_scaled_residuals_error.isEmpty()
		? tr("Residual diagnostics are not available for this model.")
		: m_scaled_residuals_error;

	showDiagnosticNote(message, true);
}

} // namespace phonometrica
