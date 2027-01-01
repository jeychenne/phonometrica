// Phonometrica — the models of the analysis view: selection, deletion, renaming and comparison (Comparison tab),
// context menu of the list of models, and values of a model added to the data.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// See analysis_view.hpp.

#include <cmath>
#include <algorithm>
#include <functional>
#include <numeric>
#include <QAction>
#include <QApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <phon/statistics/model_comparison.hpp>
#include <phon/statistics/text_table.hpp>
#include <phon/gui/add_model_values_dialog.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/gui/report_view.hpp>
#include <phon/gui/theme/segmented_control.hpp>

namespace phonometrica {

// The labels of the models in the text of a comparison, which the user can edit: their width, and the label padded to
// the width of its column.
static int label_width(const QString &label)
{
	return (int) stats::display_width(label.toStdString());
}

static std::string padded_label(const QString &label, int width)
{
	return stats::pad_label(label.toStdString(), (size_t) width);
}

// =====================================================================
// Model selection
// =====================================================================

void AnalysisView::onModelSelected(int row)
{
	if (row >= 0 && row < m_analysis->model_count())
	{
		m_current_model = row;
		invalidateScaledResiduals();
		m_ppc.reset();
		m_ppc_model = -1;
		displayModel(row);

		// Update the formula bar to match the selected model.
		auto &m = m_analysis->model(row);
		m_formula_edit->setText(QString::fromUtf8(m.formula.data(), (int)m.formula.size()));

		// Update the family combo to match.
		QString family = QString::fromUtf8(m.family.data(), (int)m.family.size());
		int idx = m_family_combo->findData(family);
		if (idx >= 0) m_family_combo->setCurrentIndex(idx);

		// Update the estimation combo to match.
		m_estimation_combo->setCurrentIndex(m.is_bayesian() ? 1 : 0);

		// Restore prior panel widgets from the model's stored priors.
		if (m.is_bayesian())
		{
			auto &pr = m.priors;

			m_prior_fixed_auto->setChecked(pr.fixed_auto);
			m_prior_fixed_mean->setValue(pr.fixed_effects.mean);
			m_prior_fixed_sd->setValue(pr.fixed_effects.sd);

			m_prior_variance_auto->setChecked(pr.variance_auto);
			switch (pr.variance_components.type)
			{
			case stats::VariancePriorType::PC:         m_prior_variance_type->setCurrentIndex(0); break;
			case stats::VariancePriorType::HalfCauchy:  m_prior_variance_type->setCurrentIndex(1); break;
			case stats::VariancePriorType::HalfNormal:  m_prior_variance_type->setCurrentIndex(2); break;
			}
			m_prior_variance_scale->setValue(pr.variance_components.param1);
			if (pr.variance_components.type == stats::VariancePriorType::PC) {
				m_prior_variance_alpha->setValue(pr.variance_components.param2);
			}

			m_prior_residual_auto->setChecked(pr.residual_auto);
			switch (pr.residual.type)
			{
			case stats::VariancePriorType::PC:         m_prior_residual_type->setCurrentIndex(0); break;
			case stats::VariancePriorType::HalfCauchy:  m_prior_residual_type->setCurrentIndex(1); break;
			case stats::VariancePriorType::HalfNormal:  m_prior_residual_type->setCurrentIndex(2); break;
			}
			m_prior_residual_scale->setValue(pr.residual.param1);
			if (pr.residual.type == stats::VariancePriorType::PC) {
				m_prior_residual_alpha->setValue(pr.residual.param2);
			}
		}
	}
}

void AnalysisView::displayModel(int index)
{
	auto &m = m_analysis->model(index);
	m_blup_check->setEnabled(m.has_random_effects());
	m_summary->setPlainText(formatSummary(m));
	updateSummaryReport(m);
	updateDiagnosticPlot();
	populatePostHocFactors();
	populateEffectsFocalCombo();
	updateEffectsPlot();
	refreshEdaVirtualColumns();
	updateAddToDataButton();
}


// =====================================================================
// Delete / Compare
// =====================================================================

void AnalysisView::onDeleteModel()
{
	auto selected = m_model_list->selectedItems();
	if (selected.isEmpty()) return;

	// Collect rows in descending order so removals don't shift subsequent indices.
	QList<int> rows;
	for (auto *item : selected)
		rows.append(m_model_list->row(item));
	std::sort(rows.begin(), rows.end(), std::greater<int>());

	for (int row : rows)
	{
		m_analysis->remove_model(row);
		delete m_model_list->takeItem(row);
	}

	// Re-number remaining models.
	for (int i = 0; i < m_model_list->count(); i++)
		m_model_list->item(i)->setText(modelListText(i));

	m_delete_action->setEnabled(m_analysis->model_count() > 0);
	m_compare_button->setEnabled(m_analysis->model_count() >= 2);
	updateExportRButton();
	clearComparison();
	invalidateScaledResiduals();
	m_ppc.reset();
	m_ppc_model = -1;

	if (m_model_list->count() > 0) {
		// Select the nearest remaining model.
		int select = std::min(rows.last(), m_model_list->count() - 1);
		m_model_list->setCurrentRow(select);
	}
	else {
		m_current_model = -1;
		m_summary->clear();
		m_summary_report->setPlaceholder(tr("Fit a model to see results here."));
		m_plot->clear();
		clearTestResults();
		m_blup_check->setEnabled(false);
		m_posthoc_factor_combo->clear();
		m_posthoc_by_combo->clear();
		m_posthoc_trend_combo->clear();
		m_posthoc_emm_table->clear();
		m_posthoc_emm_table->setRowCount(0);
		m_posthoc_emm_table->setColumnCount(0);
		m_posthoc_contrast_table->clear();
		m_posthoc_contrast_table->setRowCount(0);
		m_posthoc_contrast_table->setColumnCount(0);
		m_posthoc_report->setBlocks({});
		// Effects panel goes through its standard "no model" path, which
		// auto-reattaches a detached float window if one is up.
		updateEffectsPlot();
		refreshEdaVirtualColumns();
		updateAddToDataButton();
		updateDetachActionsEnabled();
	}

	emit titleChanged(label());
}

void AnalysisView::onRenameModel(QListWidgetItem *item)
{
	int row = m_model_list->row(item);
	if (row < 0 || row >= m_analysis->model_count()) return;

	auto &m = m_analysis->model(row);
	QString current = m.label.empty()
		? QStringLiteral("Model %1").arg(row + 1)
		: QString::fromUtf8(m.label.data(), (int)m.label.size());

	bool ok = false;
	QString newLabel = QInputDialog::getText(this, tr("Rename model"),
		tr("Label:"), QLineEdit::Normal, current, &ok);
	if (!ok || newLabel.isEmpty()) return;

	auto bytes = newLabel.toUtf8();
	m.label = String(bytes.constData(), bytes.size());
	item->setText(modelListText(row));
	emit titleChanged(label());
}

void AnalysisView::onCompareModels()
{
	if (m_analysis->model_count() < 2) return;

	// Determine which models to compare: if 2+ are selected, use those;
	// otherwise compare all models.
	std::vector<int> indices;
	auto selected = m_model_list->selectedItems();
	if (selected.size() >= 2)
	{
		for (auto *item : selected)
			indices.push_back(m_model_list->row(item));
		std::sort(indices.begin(), indices.end());
	}
	else
	{
		indices.resize(m_analysis->model_count());
		std::iota(indices.begin(), indices.end(), 0);
	}

	if ((int)indices.size() < 2) return;
	compareModels(indices, true);
}

bool AnalysisView::refitForComparison(const std::vector<const stats::Model *> &models, const std::vector<int> &indices)
{
	const std::vector<int> refits = stats::models_to_refit(models, indices);
	if (refits.empty()) return true;

	// The fits run in the interface's thread and cannot be stopped: ask before.
	QStringList names;
	for (int i : refits) names << modelDisplayLabel(indices[(size_t) i]);
	QMessageBox box(QMessageBox::Question, tr("Compare models"),
	                refits.size() == 1
	                    ? tr("This model must be refitted by maximum likelihood (ML) for the comparison: %1.").arg(names.first())
	                    : tr("These models must be refitted by maximum likelihood (ML) for the comparison: %1.").arg(names.join(QStringLiteral(", "))),
	                QMessageBox::NoButton, this);
	box.setObjectName(QStringLiteral("comparisonRefit"));   // for tools/test_model_comparison.cpp
	box.setInformativeText(tr("This can take as long as the original fits, or longer, and cannot be interrupted once it has "
	                          "started. The models in the list are not modified."));
	QPushButton *go = box.addButton(tr("Refit"), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(go);
	box.exec();
	if (box.clickedButton() != go) return false;

	auto *main_win = qobject_cast<QMainWindow *>(window());
	QStatusBar *status = main_win ? main_win->statusBar() : nullptr;
	QProgressBar *progress = main_win ? main_win->findChild<QProgressBar *>(QStringLiteral("taskProgress")) : nullptr;

	// Restores the interface, whether the fits succeed or throw.
	struct Busy
	{
		QStatusBar *status;
		QProgressBar *progress;

		Busy(QStatusBar *s, QProgressBar *p) : status(s), progress(p) { QApplication::setOverrideCursor(Qt::WaitCursor); }
		~Busy()
		{
			QApplication::restoreOverrideCursor();
			if (progress) progress->setVisible(false);
			if (status) status->clearMessage();
		}
	} busy(status, progress);

	// The window repaints, but ignores the user: the models must not be removed while they are fitted.
	auto repaint = [] { QApplication::processEvents(QEventLoop::ExcludeUserInputEvents); };
	for (size_t k = 0; k < refits.size(); k++)
	{
		if (status)
			status->showMessage(tr("Refitting %1 by ML (%2 of %3)...").arg(names[(int) k]).arg(k + 1).arg(refits.size()));
		if (progress) progress->setVisible(false);
		repaint();
		bool shown = false;
		stats::ml_refit_for_comparison(*models[(size_t) refits[k]], [progress, repaint, &shown](int current, int maximum) {
			if (progress)
			{
				progress->setMaximum(maximum);
				progress->setValue(current);
				if (!shown) progress->setVisible(true);
				shown = true;
			}
			repaint();
		});
	}
	return true;
}

void AnalysisView::compareModels(const std::vector<int> &indices, bool show)
{
	// Whole, or with two decimals (the effective degrees of freedom of a GAM).
	auto parameter_count = [](double k) { return QString::number(k, 'f', k == std::round(k) ? 0 : 2); };

	for (int i : indices)
		if (i < 0 || i >= m_analysis->model_count()) return;

	// ── Guard: check that all models share the same estimation method ──

	bool has_freq = false, has_bayes = false;
	for (int i : indices)
	{
		if (m_analysis->model(i).is_bayesian())
			has_bayes = true;
		else
			has_freq = true;
	}

	if (has_freq && has_bayes)
	{
		if (show)
		QMessageBox::warning(this, tr("Compare models"),
			tr("The selected models mix frequentist and Bayesian estimation. "
			   "These use different criteria and cannot be directly compared.\n\n"
			   "Please select only frequentist or only Bayesian models."));
		return;
	}

	// ── Bayesian comparison ─────────────────────────────────────────

	if (has_bayes)
	{
		// Collect model pointers.
		std::vector<const stats::Model *> models;
		models.reserve(indices.size());
		for (int i : indices)
			models.push_back(&m_analysis->model(i));

		auto result = stats::bayesian_compare(models, indices);

		// ── Determine layout flags ──────────────────────────────────
		bool any_have_waic = false;
		bool any_have_loo = false;
		for (auto &row : result.rows)
		{
			if (!std::isnan(row.waic))   any_have_waic = true;
			if (!std::isnan(row.loo_ic)) any_have_loo = true;
		}
		bool any_have_ic = any_have_waic || any_have_loo;

		// ── Format output ───────────────────────────────────────────

		QString text;
		text += QStringLiteral("Bayesian model comparison\n");
		text += QStringLiteral("=========================\n\n");

		// ── Model legend ───────────────────────────────────────────
		for (size_t i = 0; i < indices.size(); i++)
		{
			int idx = indices[i];
			auto &m = m_analysis->model(idx);
			text += modelDisplayLabel(idx) + QStringLiteral(": ")
				+ QString::fromUtf8(m.formula.data(), (int)m.formula.size())
				+ QStringLiteral("\n");
		}
		text += QStringLiteral("\n");

		for (auto &note : result.notes)
			text += QStringLiteral("Note: ") + QString::fromUtf8(note.data(), (int) note.size()) + QStringLiteral("\n\n");

		// ── Summary table ───────────────────────────────────────────

		// Helper to map a result row back to the Analysis model index.
		auto model_idx = [&](int row_i) {
			return indices[result.rows[row_i].original_index];
		};

		// Helper for NaN-safe formatted strings.
		auto fmt_or_dash = [](double v, char f, int prec) -> QString {
			return std::isnan(v) ? QStringLiteral("--") : QString::number(v, f, prec);
		};

		// Compute label column width.
		int lbl_width = 8;
		for (int idx : indices)
		{
			int len = label_width(modelDisplayLabel(idx));
			if (len + 2 > lbl_width) lbl_width = len + 2;
		}

		// ── Summary table: always show logLik; optionally log p(y|M), WAIC, LOO-IC ──
		{
			// Build header dynamically.
			QString hdr = QString::asprintf("%*s %6s %12s", lbl_width, "", "npar", "logLik");
			QString sep = QString(lbl_width + 6 + 12 + 2, QChar('-'));

			if (result.has_bayes_factors) {
				hdr += QString::asprintf(" %14s", "log p(y|M)");
				sep += QStringLiteral("---------------");
			}
			if (any_have_waic) {
				hdr += QString::asprintf(" %10s %8s", "WAIC", "p_WAIC");
				sep += QStringLiteral("-------------------");
			}
			if (any_have_loo) {
				hdr += QString::asprintf(" %10s %8s", "LOO-IC", "p_LOO");
				sep += QStringLiteral("-------------------");
			}
			text += hdr + QStringLiteral("\n") + sep + QStringLiteral("\n");

			const char *row_base = "%s %6s %12.1f";

			for (size_t i = 0; i < result.rows.size(); i++)
			{
				auto &row = result.rows[i];
				QString mlabel = modelDisplayLabel(model_idx((int)i));

				QString line = QString::asprintf(row_base,
				                                  padded_label(mlabel, lbl_width).c_str(),
				                                  parameter_count(row.npar).toUtf8().constData(), row.loglik);
				if (result.has_bayes_factors)
					line += QString::asprintf(" %14.2f", row.log_marginal);
				if (any_have_waic)
					line += QString::asprintf(" %10s %8s",
					                           fmt_or_dash(row.waic, 'f', 1).toUtf8().constData(),
					                           fmt_or_dash(row.p_waic, 'f', 1).toUtf8().constData());
				if (any_have_loo)
					line += QString::asprintf(" %10s %8s",
					                           fmt_or_dash(row.loo_ic, 'f', 1).toUtf8().constData(),
					                           fmt_or_dash(row.p_loo, 'f', 1).toUtf8().constData());
				text += line + QStringLiteral("\n");
			}
		}

		// ── Pairwise log Bayes factors ──────────────────────────────

		if (result.has_bayes_factors)
		{
			text += QStringLiteral("\n\nPairwise log Bayes factors\n");
			text += QStringLiteral("==========================\n\n");
			text += QStringLiteral("log BF_ij = log p(y|M_i) - log p(y|M_j)\n");
			text += QStringLiteral("Positive values favor model i.\n\n");

			// Compute pair label width.
			int pair_width = 18;
			for (auto &pair : result.pairs)
			{
				int idx_a = model_idx(pair.index_a);
				int idx_b = model_idx(pair.index_b);
				int len = label_width(modelDisplayLabel(idx_a) + " vs " + modelDisplayLabel(idx_b));
				if (len + 2 > pair_width) pair_width = len + 2;
			}

			text += QString::asprintf("%*s %12s   %s\n", pair_width, "", "log BF", "Evidence (Kass & Raftery 1995)");
			text += QString(pair_width + 12 + 3 + 35, QChar('-')) + QStringLiteral("\n");

			auto bayes_label = [](double log_bf) -> const char * {
				double twice = 2.0 * std::abs(log_bf);
				if (twice < 2)  return "negligible";
				if (twice < 6)  return "positive";
				if (twice < 10) return "strong";
				return "very strong";
			};

			for (auto &pair : result.pairs)
			{
				if (std::isnan(pair.log_bf)) continue;

				int idx_a = model_idx(pair.index_a);
				int idx_b = model_idx(pair.index_b);
				QString lbl_a = modelDisplayLabel(idx_a);
				QString lbl_b = modelDisplayLabel(idx_b);
				QString plabel = lbl_a + QStringLiteral(" vs ") + lbl_b;

				const char *label = bayes_label(pair.log_bf);
				QString direction = (pair.log_bf > 0)
					? QStringLiteral("favors ") + lbl_a
					: (pair.log_bf < 0)
						? QStringLiteral("favors ") + lbl_b
						: QStringLiteral("--");

				text += QString::asprintf("%s %12.2f   %s (%s)\n",
				                           padded_label(plabel, pair_width).c_str(),
				                           pair.log_bf,
				                           label,
				                           direction.toUtf8().constData());
			}
		}

		// ── Pairwise information criteria differences ────────────────

		const bool any_ic_pair = std::any_of(result.pairs.begin(), result.pairs.end(), [](const stats::WaicPair &p) {
			return !std::isnan(p.delta_waic) || !std::isnan(p.delta_loo);
		});
		if (any_have_ic && any_ic_pair)
		{
			text += QStringLiteral("\n\nPairwise information criteria\n");
			text += QStringLiteral("=============================\n\n");
			text += QStringLiteral("Negative values favor model i.\n\n");

			// Compute pair label width.
			int pw = 18;
			for (auto &pair : result.pairs)
			{
				int idx_a = model_idx(pair.index_a);
				int idx_b = model_idx(pair.index_b);
				int len = label_width(modelDisplayLabel(idx_a) + " vs " + modelDisplayLabel(idx_b));
				if (len + 2 > pw) pw = len + 2;
			}

			// Build header based on available ICs.
			QString hdr = QString(pw, QChar(' '));
			QString sep;
			if (any_have_waic) {
				hdr += QString::asprintf(" %10s %10s", "\u0394WAIC", "SE");
				sep += QStringLiteral("---------------------");
			}
			if (any_have_loo) {
				hdr += QString::asprintf(" %10s %10s", "\u0394LOO-IC", "SE");
				sep += QStringLiteral("---------------------");
			}
			text += hdr + QStringLiteral("\n");
			text += QString(pw, QChar('-')) + sep + QStringLiteral("\n");

			for (auto &pair : result.pairs)
			{
				bool has_waic_pair = !std::isnan(pair.delta_waic);
				bool has_loo_pair = !std::isnan(pair.delta_loo);
				if (!has_waic_pair && !has_loo_pair) continue;

				int idx_a = model_idx(pair.index_a);
				int idx_b = model_idx(pair.index_b);
				QString plabel = modelDisplayLabel(idx_a) + QStringLiteral(" vs ") + modelDisplayLabel(idx_b);

				QString line = QString::fromStdString(padded_label(plabel, pw));
				if (any_have_waic)
				{
					if (has_waic_pair)
						line += QString::asprintf(" %10.1f %10.1f", pair.delta_waic, pair.se_diff);
					else
						line += QString::asprintf(" %10s %10s", "--", "--");
				}
				if (any_have_loo)
				{
					if (has_loo_pair)
						line += QString::asprintf(" %10.1f %10.1f", pair.delta_loo, pair.se_loo_diff);
					else
						line += QString::asprintf(" %10s %10s", "--", "--");
				}
				text += line + QStringLiteral("\n");
			}
		}

		// ── Pareto k and p_WAIC diagnostics ─────────────────────────

		{
			QString diagnostics;
			for (size_t i = 0; i < result.rows.size(); i++)
			{
				const int idx = model_idx((int) i);
				const QByteArray prefix = (modelDisplayLabel(idx) + QStringLiteral(": ")).toUtf8();
				diagnostics += QString::fromUtf8(stats::format_loo_diagnostics(m_analysis->model(idx),
				                                                               String(prefix.constData(), prefix.size())).data());
			}
			if (!diagnostics.isEmpty())
			{
				text += QStringLiteral("\n\nReliability of LOO-IC and WAIC\n");
				text += QStringLiteral("==============================\n\n");
				text += diagnostics;
			}
		}

		// ── Warnings ────────────────────────────────────────────────

		if (result.has_warnings())
		{
			text += QStringLiteral("\n\nWarnings:\n");
			for (auto &w : result.warnings)
				text += QStringLiteral("- ") + QString::fromUtf8(w.data(), (int)w.size()) + QStringLiteral("\n");
		}

		QStringList labels;
		for (int idx : indices)
			labels << modelDisplayLabel(idx);
		m_comparison_report->setBlocks(buildBayesianComparisonReport(models, labels, result));
		m_comparison_text->setPlainText(text);
		m_comparison_indices = indices;
		if (show)
			m_right_tabs->setCurrentWidget(m_comparison_tab);
		return;
	}

	// ── Frequentist comparison (existing LRT machinery) ─────────────

	// Collect model pointers.
	std::vector<const stats::Model *> models;
	models.reserve(indices.size());
	for (int i : indices)
		models.push_back(&m_analysis->model(i));

	stats::AnovaResult result;
	try
	{
		if (show)
		{
			if (!refitForComparison(models, indices)) return;
		}
		else if (!stats::models_to_refit(models, indices).empty())
		{
			// The comparison is only drawn again, but one of its models has been refitted since.
			clearComparison();
			return;
		}
		result = stats::anova_compare(models, indices);
	}
	catch (std::exception &e)
	{
		// For instance a REML fit loaded from a saved analysis, which cannot be refitted by ML.
		if (show)
			QMessageBox::warning(this, tr("Compare models"), QString::fromUtf8(e.what()));
		else
			clearComparison();
		return;
	}

	// ── Format the output ────────────────────────────────────────────

	auto format_p = [](double p) -> QString {
		if (std::isnan(p)) return QString();
		if (p < 2.2e-16) return QStringLiteral("< 2.2e-16");
		if (p < 0.001)   return QString::asprintf("%.2e", p);
		return QString::number(p, 'f', 4);
	};

	auto signif_stars = [](double p) -> const char * {
		if (std::isnan(p)) return "";
		if (p < 0.001) return " ***";
		if (p < 0.01)  return " **";
		if (p < 0.05)  return " *";
		if (p < 0.1)   return " .";
		return "";
	};

	QString text;

	// ── Model legend ───────────────────────────────────────────────
	text += QStringLiteral("Model comparison\n");
	text += QStringLiteral("================\n\n");

	for (int idx : indices)
	{
		auto &m = m_analysis->model(idx);
		text += modelDisplayLabel(idx) + QStringLiteral(": ")
			+ QString::fromUtf8(m.formula.data(), (int)m.formula.size())
			+ QStringLiteral("\n");
	}
	text += QStringLiteral("\n");

	// ── Information criteria table ───────────────────────────────────

	// Compute label column width.
	int flbl_width = 8;
	for (int idx : indices)
	{
		int len = label_width(modelDisplayLabel(idx));
		if (len + 2 > flbl_width) flbl_width = len + 2;
	}

	// Models with smooth terms compared by their ML scores (itsadug's
	// compareML): the score and compareML's degrees of freedom.
	const bool ml_scores = std::any_of(result.rows.begin(), result.rows.end(),
	                                   [](const stats::AnovaRow &r) { return std::isfinite(r.ml_score); });
	text += QString::asprintf("%*s %6s %10s %10s %12s",
	                           flbl_width, "", "npar", "AIC", "BIC", "logLik");
	if (ml_scores) text += QString::asprintf(" %12s %6s", "ML score", "df");
	text += QStringLiteral("\n");
	text += QString(flbl_width + 6 + 10 + 10 + 12 + 4 + (ml_scores ? 20 : 0), QChar('-')) + QStringLiteral("\n");

	const char *frow_fmt = "%s %6s %10.1f %10.1f %12.1f";

	for (auto &row : result.rows)
	{
		int midx = indices[row.original_index];
		QString mlabel = modelDisplayLabel(midx);

		text += QString::asprintf(frow_fmt,
		                           padded_label(mlabel, flbl_width).c_str(),
		                           parameter_count(row.npar).toUtf8().constData(),
		                           row.aic, row.bic, row.loglik);
		if (ml_scores)
		{
			if (std::isfinite(row.ml_score))
				text += QString::asprintf(" %12.2f %6s", row.ml_score, parameter_count(row.ml_df).toUtf8().constData());
			else
				text += QString::asprintf(" %12s %6s", "--", "--");
		}
		text += QStringLiteral("\n");
	}

	// ── Pairwise likelihood ratio tests ──────────────────────────────

	if (result.has_tests())
	{
		const bool score_tests = std::any_of(result.pairs.begin(), result.pairs.end(), [](const stats::AnovaPair &p) {
			return p.ml_scores && p.status == stats::LrtStatus::Tested;
		});
		if (score_tests)
		{
			// Chi-square tests of ML scores (models with smooth terms), and
			// likelihood ratio tests if the comparison has other models.
			text += QStringLiteral("\n\nPairwise chi-square tests\n");
			text += QStringLiteral("=========================\n\n");
		}
		else
		{
			text += QStringLiteral("\n\nPairwise likelihood ratio tests\n");
			text += QStringLiteral("===============================\n\n");
		}

		// Compute pair label width.
		int fpw = 18;
		for (auto &pair : result.pairs)
		{
			int idx_a = indices[result.rows[pair.index_a].original_index];
			int idx_b = indices[result.rows[pair.index_b].original_index];
			// Label is built complex-vs-simpler (idx_b vs idx_a).
			int len = label_width(modelDisplayLabel(idx_b) + " vs " + modelDisplayLabel(idx_a));
			if (len + 2 > fpw) fpw = len + 2;
		}

		text += QString::asprintf("%*s %6s %10s %12s\n",
		                           fpw, "", "Df", "Chisq", "Pr(>Chisq)");
		text += QString(fpw + 6 + 10 + 12 + 3, QChar('-')) + QStringLiteral("\n");

		for (auto &pair : result.pairs)
		{
			int idx_a = indices[result.rows[pair.index_a].original_index];
			int idx_b = indices[result.rows[pair.index_b].original_index];
			// Complex-vs-simpler order: significant test favours the model named first.
			QString plabel = modelDisplayLabel(idx_b) + QStringLiteral(" vs ") + modelDisplayLabel(idx_a);

			if (pair.status == stats::LrtStatus::Tested)
			{
				QString pstr = format_p(pair.p_value);
				const char *stars = signif_stars(pair.p_value);

				text += QString::asprintf("%s %6.0f %10.4f   %-12s%s\n",
				                           padded_label(plabel, fpw).c_str(),
				                           pair.df_diff,
				                           pair.chisq,
				                           pstr.toUtf8().constData(),
				                           stars);
			}
			else
			{
				// No test: the status says why.
				text += QString::asprintf("%s %6s %10s   %s\n",
				                           padded_label(plabel, fpw).c_str(),
				                           "--", "--", (std::string("(") + stats::lrt_status_text(pair.status) + ")").c_str());
			}
		}

		text += QStringLiteral("---\nSignif. codes: 0 '***' 0.001 '**' 0.01 '*' 0.05 '.' 0.1 ' ' 1\n");
		text += QStringLiteral("Note: a significant test favors the more complex model (named first).\n");
	}

	// ── Notes (models refitted by ML for the comparison) ─────────────

	for (auto &note : result.notes)
	{
		text += QStringLiteral("\nNote: ");
		text += QString::fromUtf8(note.data(), (int)note.size());
		text += QStringLiteral("\n");
	}

	// ── Warnings (if any) ────────────────────────────────────────────

	if (result.has_warnings())
	{
		text += QStringLiteral("\nWARNING\n");
		for (auto &w : result.warnings)
		{
			text += QStringLiteral("  \u2022 "); // bullet
			text += QString::fromUtf8(w.data(), (int)w.size());
			text += QStringLiteral("\n");
		}
	}

	QStringList labels;
	for (int idx : indices)
		labels << modelDisplayLabel(idx);
	m_comparison_report->setBlocks(buildComparisonReport(models, labels, result));
	m_comparison_text->setPlainText(text);
	m_comparison_indices = indices;
	if (show)
		m_right_tabs->setCurrentWidget(m_comparison_tab);
}

void AnalysisView::clearComparison()
{
	m_comparison_indices.clear();
	m_comparison_text->clear();
	m_comparison_report->setPlaceholder(tr("Select two or more models in the Models list and click Compare "
	                                       "(with fewer selected, all the models are compared)."));
}

void AnalysisView::setTextMode(bool text)
{
	m_summary_stack->setCurrentIndex(text ? 1 : 0);
	m_comparison_stack->setCurrentIndex(text ? 1 : 0);
	m_summary_mode->setCurrentIndex(text ? 1 : 0);
	m_comparison_mode->setCurrentIndex(text ? 1 : 0);
	// The default for new views is a preference (General > Statistics); switching here applies to this view only.
}

// =====================================================================
// Add to data (Layer 4)
// =====================================================================

void AnalysisView::updateAddToDataButton()
{
	bool can_add = false;
	if (m_current_model >= 0 && m_current_model < m_analysis->model_count()
	    && m_analysis->has_source())
	{
		auto &m = m_analysis->model(m_current_model);
		can_add = m.has_source_rows() && !m.fitted.empty();
	}
	m_add_to_data_action->setEnabled(can_add);
}

void AnalysisView::onAddToData()
{
	if (m_current_model < 0 || m_current_model >= m_analysis->model_count())
		return;
	if (!m_analysis->has_source())
		return;

	auto &m = m_analysis->model(m_current_model);
	if (!m.has_source_rows()) {
		QMessageBox::warning(this, tr("Add to data"),
			tr("This model does not carry source-row indices (it may have been "
			   "loaded from a file saved by an older version of Phonometrica). "
			   "Refit the model to enable this action."));
		return;
	}

	// The scaled residuals, computed now (in this thread) unless the
	// Diagnostics tab already has them: the same values as its plot (same
	// seed and number of simulations). The result is cached on
	// m_scaled_residuals, so the call on accept is free; null when they cannot
	// be computed for this model.
	const stats::ScaledResidualResult *pre_sr = ensureScaledResiduals(m);
	bool scaled_available = (pre_sr != nullptr) && !pre_sr->residuals.empty();

	// Gather existing source headers for collision checking.
	QStringList existing;
	auto names = m_analysis->column_names();
	for (intptr_t i = 0; i < names.size(); i++)
		existing << QString::fromUtf8(names[i].data(), (int)names[i].size());

	QString model_label = modelDisplayLabel(m_current_model);
	QString source_name = m_analysis->has_source()
		? QString::fromUtf8(m_analysis->data()->label().data(),
		                     (int)m_analysis->data()->label().size())
		: tr("source");

	AddModelValuesDialog dlg(model_label, source_name, existing,
	                          scaled_available, this);
	if (dlg.exec() != QDialog::Accepted)
		return;

	// Build the request. For each selected value type, fetch an aligned vector
	// of length source->row_count() (NaN for rows excluded from fitting).
	intptr_t nr = m_analysis->data()->row_count();
	Analysis::AppendColumnsRequest req;

	auto q_to_string = [](const QString &s) -> String {
		QByteArray utf8 = s.toUtf8();
		return String(utf8.constData(), utf8.size());
	};

	if (dlg.wantsFitted())
	{
		Analysis::AppendColumnsRequest::Column c;
		c.header = q_to_string(dlg.fittedColumnName());
		c.values = m.fitted_aligned(nr);
		if (c.values.empty()) {
			QMessageBox::warning(this, tr("Add to data"),
				tr("Could not align fitted values to source rows."));
			return;
		}
		req.columns.push_back(std::move(c));
	}
	if (dlg.wantsResiduals())
	{
		Analysis::AppendColumnsRequest::Column c;
		c.header = q_to_string(dlg.residualsColumnName());
		c.values = m.residuals_aligned(nr);
		if (c.values.empty()) {
			QMessageBox::warning(this, tr("Add to data"),
				tr("Could not align residuals to source rows."));
			return;
		}
		req.columns.push_back(std::move(c));
	}
	if (dlg.wantsScaledResiduals())
	{
		// Scaled residuals were cached above via ensureScaledResiduals.
		auto *sr = ensureScaledResiduals(m);
		if (!sr || sr->residuals.empty()) {
			QMessageBox::warning(this, tr("Add to data"),
				tr("Scaled residuals are not available for this model."));
			return;
		}
		Analysis::AppendColumnsRequest::Column c;
		c.header = q_to_string(dlg.scaledResidualsColumnName());
		c.values = m.align_to_source(sr->residuals, nr);
		if (c.values.empty()) {
			QMessageBox::warning(this, tr("Add to data"),
				tr("Could not align scaled residuals to source rows."));
			return;
		}
		req.columns.push_back(std::move(c));
	}

	if (req.columns.empty())
		return; // dialog OK would have been disabled, but be defensive

	try
	{
		m_analysis->append_columns_to_source(req);
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Add to data"),
			tr("Could not add columns:\n%1").arg(QString::fromUtf8(e.what())));
		return;
	}

	emit sourceColumnsAdded(m_analysis->source(), (int) req.columns.size());
	Document::file_modified();
	refreshColumns();
	showStatusMessage(tr("Added %n column(s) to %1", nullptr, (int) req.columns.size()).arg(source_name));
}

void AnalysisView::onModelListContextMenu(const QPoint &pos)
{
	auto *item = m_model_list->itemAt(pos);
	if (!item) return;

	int row = m_model_list->row(item);
	// Make sure the right-clicked row is the current selection, so slot
	// handlers operate on the intended model.
	if (m_model_list->currentRow() != row)
		m_model_list->setCurrentRow(row);

	QMenu menu(this);
	QAction *refit_act = menu.addAction(tr("Refit"));
	menu.addSeparator();
	QAction *rename_act = menu.addAction(tr("Rename…"));
	QAction *add_act = menu.addAction(tr("Add to data…"));
	add_act->setEnabled(m_add_to_data_action->isEnabled());
	menu.addSeparator();
	QAction *delete_act = menu.addAction(tr("Delete"));

	QAction *chosen = menu.exec(m_model_list->viewport()->mapToGlobal(pos));
	if (chosen == refit_act) {
		onRefitModel(row);
	}
	else if (chosen == rename_act) {
		onRenameModel(item);
	}
	else if (chosen == add_act) {
		onAddToData();
	}

	else if (chosen == delete_act) {
		onDeleteModel();
	}
}

} // namespace phonometrica
