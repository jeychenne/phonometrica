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
 * Purpose: The Post-hoc tab of the analysis view: estimated marginal means, slopes and contrasts, and their export    *
 * as text and LaTeX. See analysis_view.hpp.                                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <memory>
#include <QApplication>
#include <QClipboard>
#include <QFont>
#include <QMainWindow>
#include <QStatusBar>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/gui/report_view.hpp>

namespace phonometrica {

// =====================================================================
// Post-hoc: Estimated Marginal Means and Pairwise Contrasts
// =====================================================================

static QString formatPValue(double p)
{
	if (std::isnan(p))
		return QStringLiteral("NA");
	if (p < 0.001)
		return QStringLiteral("< 0.001");
	if (p < 0.01)
		return QString::asprintf("%.4f", p);
	return QString::asprintf("%.3f", p);
}

static QString formatSignificance(double p)
{
	if (p < 0.001) return QStringLiteral("***");
	if (p < 0.01)  return QStringLiteral("**");
	if (p < 0.05)  return QStringLiteral("*");
	if (p < 0.1)   return QStringLiteral(".");
	return QString();
}

// Format a probability of direction (pd) value for Bayesian contrasts.
static QString formatPd(double pd)
{
	if (std::isnan(pd))
		return QStringLiteral("NA");
	if (pd >= 0.99995)
		return QStringLiteral("1.0000");
	return QString::asprintf("%.4f", pd);
}

// Significance stars for pd, using the same thresholds as the model summary.
static QString formatPdSignificance(double pd)
{
	if (pd >= 0.999)  return QStringLiteral("***");
	if (pd >= 0.99)   return QStringLiteral("**");
	if (pd >= 0.975)  return QStringLiteral("*");
	if (pd >= 0.95)   return QStringLiteral(".");
	return QString();
}

void AnalysisView::populatePostHocFactors()
{
	// Nothing from the previously selected model stays on screen.
	m_posthoc_report->setPlaceholder(tr("Fit a model with a categorical factor to compare its levels."));
	m_posthoc_report->setBlocks({});
	m_posthoc_factor_combo->blockSignals(true);
	m_posthoc_by_combo->blockSignals(true);
	m_posthoc_trend_combo->blockSignals(true);
	m_posthoc_factor_combo->clear();
	m_posthoc_by_combo->clear();
	m_posthoc_by_combo->addItem(tr("(None)"));
	m_posthoc_trend_combo->clear();
	m_posthoc_trend_combo->addItem(tr("(None)"));

	if (m_current_model < 0 || m_current_model >= m_analysis->model_count())
	{
		m_posthoc_factor_combo->blockSignals(false);
		m_posthoc_by_combo->blockSignals(false);
		m_posthoc_trend_combo->blockSignals(false);
		return;
	}

	auto &m = m_analysis->model(m_current_model);

	if (!m.has_variable_info())
	{
		m_posthoc_factor_combo->blockSignals(false);
		m_posthoc_by_combo->blockSignals(false);
		m_posthoc_trend_combo->blockSignals(false);
		return;
	}

	for (intptr_t i = 0; i < m.variable_info.size(); i++)
	{
		auto &vi = m.variable_info[i];
		auto qname = QString::fromUtf8(vi.name.data(), (int)vi.name.size());

		if (!vi.numeric && vi.levels.size() >= 2) {
			m_posthoc_factor_combo->addItem(qname);
			m_posthoc_by_combo->addItem(qname);
		}
		if (vi.numeric) {
			m_posthoc_trend_combo->addItem(qname);
		}
	}
	// The covariates of smooth terms (not in variable_info): their slopes are
	// the derivatives of the smooths at the grid point (audit A7-F7).
	for (intptr_t i = 0; i < m.smooth_terms.size(); i++)
	{
		auto key = stats::smooth_term_key(m.smooth_terms[i]);
		if (key.is_random()) continue;
		auto cov = key.covariates();
		for (intptr_t c = 0; c < cov.size(); c++)
		{
			auto qname = QString::fromUtf8(cov[c].data(), (int) cov[c].size());
			if (!qname.isEmpty() && m_posthoc_trend_combo->findText(qname) < 0)
				m_posthoc_trend_combo->addItem(qname);
		}
	}

	m_posthoc_factor_combo->blockSignals(false);
	m_posthoc_by_combo->blockSignals(false);
	m_posthoc_trend_combo->blockSignals(false);

	if (m_posthoc_factor_combo->count() > 0) {
		updatePostHoc();
	}
	else {
		m_posthoc_report->setPlaceholder(tr("This model has no categorical factor whose levels could be compared."));
		m_posthoc_report->setBlocks({});
		m_posthoc_emm_table->clear();
		m_posthoc_emm_table->setRowCount(0);
		m_posthoc_emm_table->setColumnCount(0);
		m_posthoc_contrast_table->clear();
		m_posthoc_contrast_table->setRowCount(0);
		m_posthoc_contrast_table->setColumnCount(0);
	}
}


void AnalysisView::onPostHocChanged()
{
	updatePostHoc();
}


void AnalysisView::updatePostHoc()
{
	m_posthoc_report->setPlaceholder(tr("Fit a model with a categorical factor to compare its levels."));
	m_posthoc_report->setBlocks({});
	m_posthoc_emm_table->clear();
	m_posthoc_emm_table->setRowCount(0);
	m_posthoc_emm_table->setColumnCount(0);
	m_posthoc_contrast_table->clear();
	m_posthoc_contrast_table->setRowCount(0);
	m_posthoc_contrast_table->setColumnCount(0);

	if (m_current_model < 0 || m_current_model >= m_analysis->model_count())
		return;
	if (m_posthoc_factor_combo->count() == 0 || m_posthoc_factor_combo->currentIndex() < 0)
		return;

	auto &model = m_analysis->model(m_current_model);

	if (!model.has_vcov() || !model.has_variable_info())
		return;

	std::vector<PostHocGroup> groups;
	PostHocSpec spec;

	QString factor_qstr = m_posthoc_factor_combo->currentText();
	String factor(factor_qstr.toUtf8().constData());

	QString adj_qstr = m_posthoc_adj_combo->currentData().toString();
	String adjustment(adj_qstr.toUtf8().constData());

	double conf_level = m_posthoc_conf_spin->value();

	bool is_identity = (model.link == "identity");
	bool bayesian = model.is_bayesian();

	// For Bayesian models, force adjustment to "none" (pd is a posterior
	// probability, not an error rate — multiplicity adjustment does not apply).
	if (bayesian) {
		adjustment = "none";
	}

	// Disable the adjustment combo for Bayesian models (pd is a posterior
	// probability — multiplicity adjustment does not apply).
	m_posthoc_adj_combo->setEnabled(!bayesian);
	if (bayesian) {
		m_posthoc_adj_combo->blockSignals(true);
		m_posthoc_adj_combo->setCurrentIndex(m_posthoc_adj_combo->findData(QStringLiteral("none")));
		m_posthoc_adj_combo->blockSignals(false);
	}

	// Determine whether we are in emtrends mode.
	bool trend_mode = (m_posthoc_trend_combo->currentIndex() > 0);
	QString trend_var_qstr;
	if (trend_mode) {
		trend_var_qstr = m_posthoc_trend_combo->currentText();
	}

	// Determine whether we have a by-factor.
	bool by_mode = (m_posthoc_by_combo->currentIndex() > 0);
	QString by_qstr;
	if (by_mode) {
		by_qstr = m_posthoc_by_combo->currentText();
		// If the by-factor is the same as the target factor, ignore it.
		if (by_qstr == factor_qstr) {
			by_mode = false;
		}
	}

	try
	{
		// Column headers for EMM table.
		QString value_header = trend_mode ? tr("Slope") : tr("EMM");
		QString value_link_header = trend_mode ? tr("Slope (link)") : tr("EMM (link)");
		bool show_link_cols = !is_identity && !trend_mode;

		// Use "CrI" (credible interval) for Bayesian, "CI" for frequentist.
		QString ci_lower = bayesian ? tr("Lower CrI") : tr("Lower CI");
		QString ci_upper = bayesian ? tr("Upper CrI") : tr("Upper CI");

		QStringList emm_headers;
		if (by_mode) {
			emm_headers << by_qstr;
		}
		emm_headers << tr("Level") << value_header << tr("SE")
		            << ci_lower << ci_upper;
		if (show_link_cols) {
			emm_headers << value_link_header << tr("SE (link)");
		}

		// Column headers for contrast table.
		QString stat_header;
		QString pval_header = bayesian ? tr("pd") : tr("p value");

		QStringList con_headers;
		if (by_mode) {
			con_headers << by_qstr;
		}
		con_headers << tr("Contrast") << tr("Estimate") << tr("SE");
		int stat_header_col = con_headers.size();
		con_headers << QString() << pval_header << QString();

		// ── Helper lambda to populate one EMMResult + ContrastResult ──

		auto appendResults = [&](const stats::EMMResult &emm, const stats::ContrastResult &contrasts,
		                         int emm_row0, int con_row0, const QString &by_label)
		{
			intptr_t K = emm.levels.size();
			int by_offset = by_mode ? 1 : 0;

			for (intptr_t i = 0; i < K; i++)
			{
				int row = emm_row0 + (int)i;

				if (by_mode) {
					m_posthoc_emm_table->setItem(row, 0, new QTableWidgetItem(by_label));
				}

				m_posthoc_emm_table->setItem(row, by_offset + 0,
					new QTableWidgetItem(QString::fromUtf8(emm.levels[i].data(),
					                                       (int)emm.levels[i].size())));

				auto *emm_item = new QTableWidgetItem(QString::asprintf("%.4f", emm.emmean[i]));
				emm_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_emm_table->setItem(row, by_offset + 1, emm_item);

				auto *se_item = new QTableWidgetItem(QString::asprintf("%.4f", emm.se[i]));
				se_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_emm_table->setItem(row, by_offset + 2, se_item);

				auto *lo_item = new QTableWidgetItem(QString::asprintf("%.4f", emm.lower_ci[i]));
				lo_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_emm_table->setItem(row, by_offset + 3, lo_item);

				auto *hi_item = new QTableWidgetItem(QString::asprintf("%.4f", emm.upper_ci[i]));
				hi_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_emm_table->setItem(row, by_offset + 4, hi_item);

				if (show_link_cols)
				{
					auto *emm_link_item = new QTableWidgetItem(QString::asprintf("%.4f", emm.emmean_link[i]));
					emm_link_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
					m_posthoc_emm_table->setItem(row, by_offset + 5, emm_link_item);

					auto *se_link_item = new QTableWidgetItem(QString::asprintf("%.4f", emm.se_link[i]));
					se_link_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
					m_posthoc_emm_table->setItem(row, by_offset + 6, se_link_item);
				}
			}

			intptr_t npairs = contrasts.label.size();
			for (intptr_t i = 0; i < npairs; i++)
			{
				int row = con_row0 + (int)i;
				double pval = contrasts.p_value[i];
				bool is_bayesian_contrast = contrasts.is_bayesian;

				// Highlight: for frequentist, p < 0.05; for Bayesian, pd >= 0.975 ("*" threshold).
				bool sig = is_bayesian_contrast ? (pval >= 0.975) : (pval < 0.05);

				if (by_mode) {
					m_posthoc_contrast_table->setItem(row, 0, new QTableWidgetItem(by_label));
				}

				m_posthoc_contrast_table->setItem(row, by_offset + 0,
					new QTableWidgetItem(QString::fromUtf8(contrasts.label[i].data(),
					                                       (int)contrasts.label[i].size())));

				auto *est_item = new QTableWidgetItem(QString::asprintf("%.4f", contrasts.estimate[i]));
				est_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_contrast_table->setItem(row, by_offset + 1, est_item);

				auto *se_item = new QTableWidgetItem(QString::asprintf("%.4f", contrasts.se[i]));
				se_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_contrast_table->setItem(row, by_offset + 2, se_item);

				auto *stat_item = new QTableWidgetItem(std::isnan(contrasts.stat[i])
					? QStringLiteral("NA") : QString::asprintf("%.3f", contrasts.stat[i]));
				stat_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_contrast_table->setItem(row, by_offset + 3, stat_item);

				auto *p_item = new QTableWidgetItem(
					is_bayesian_contrast ? formatPd(pval) : formatPValue(pval));
				p_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
				m_posthoc_contrast_table->setItem(row, by_offset + 4, p_item);

				auto *sig_item = new QTableWidgetItem(
					is_bayesian_contrast ? formatPdSignificance(pval) : formatSignificance(pval));
				sig_item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
				m_posthoc_contrast_table->setItem(row, by_offset + 5, sig_item);

				if (sig) {
					QFont bold = m_posthoc_contrast_table->font();
					bold.setBold(true);
					for (int c = 0; c < m_posthoc_contrast_table->columnCount(); c++) {
						if (auto *item = m_posthoc_contrast_table->item(row, c))
							item->setFont(bold);
					}
				}
			}
		};

		// The heading of the statistic: z if every contrast is referred to
		// the standard normal (df = +∞), t otherwise (a finite df, or a
		// Satterthwaite df that could not be computed); over every group, not
		// only the first (audit A7-F13).
		auto statHeader = [this](const std::vector<const stats::ContrastResult *> &cs) {
			bool z = true;
			for (auto *c : cs)
			{
				for (intptr_t i = 0; i < c->label.size(); i++)
				{
					const double df = i < c->dfs.size() ? c->dfs[i] : c->df;
					if (!std::isinf(df)) z = false;
				}
			}
			return z ? tr("z value") : tr("t value");
		};

		if (by_mode)
		{
			// ── By-factor mode: EMMs (or slopes, audit A7-F4) at each level of the by-factor ──
			String by_factor(by_qstr.toUtf8().constData());
			stats::ByEMMResult by_result;
			if (trend_mode)
			{
				String trend_var(trend_var_qstr.toUtf8().constData());
				by_result = stats::emtrends_by(model, factor, trend_var, by_factor, adjustment, conf_level);
			}
			else
			{
				by_result = stats::emmeans_by(model, factor, by_factor, adjustment, conf_level);
			}

			intptr_t B = by_result.by_levels.size();

			int total_emm_rows = 0;
			int total_con_rows = 0;
			std::vector<const stats::ContrastResult *> all_contrasts;
			for (intptr_t b = 0; b < B; b++) {
				total_emm_rows += (int)by_result.emms[b].levels.size();
				total_con_rows += (int)by_result.contrasts[b].label.size();
				all_contrasts.push_back(&by_result.contrasts[b]);
			}

			if (B > 0) {
				stat_header = statHeader(all_contrasts);
				con_headers[stat_header_col] = stat_header;
			}

			m_posthoc_emm_table->setColumnCount(emm_headers.size());
			m_posthoc_emm_table->setHorizontalHeaderLabels(emm_headers);
			m_posthoc_emm_table->setRowCount(total_emm_rows);

			m_posthoc_contrast_table->setColumnCount(con_headers.size());
			m_posthoc_contrast_table->setHorizontalHeaderLabels(con_headers);
			m_posthoc_contrast_table->setRowCount(total_con_rows);

			int emm_row = 0;
			int con_row = 0;
			for (intptr_t b = 0; b < B; b++)
			{
				auto &emm = by_result.emms[b];
				auto &con = by_result.contrasts[b];
				QString by_label = QString::fromUtf8(by_result.by_levels[b].data(),
				                                      (int)by_result.by_levels[b].size());

				appendResults(emm, con, emm_row, con_row, by_label);
				groups.push_back({by_label, emm, con});
				emm_row += (int)emm.levels.size();
				con_row += (int)con.label.size();
			}
		}
		else
		{
			// ── Standard mode (no by-factor) ──
			stats::EMMResult emm;
			if (trend_mode) {
				String trend_var(trend_var_qstr.toUtf8().constData());
				emm = stats::emtrends(model, factor, trend_var, conf_level);
			}
			else {
				emm = stats::emmeans(model, factor, conf_level);
			}

			auto contrasts = stats::pairwise_contrasts(emm, model, adjustment);

			stat_header = statHeader({&contrasts});
			con_headers[stat_header_col] = stat_header;

			intptr_t K = emm.levels.size();
			intptr_t npairs = contrasts.label.size();

			m_posthoc_emm_table->setColumnCount(emm_headers.size());
			m_posthoc_emm_table->setHorizontalHeaderLabels(emm_headers);
			m_posthoc_emm_table->setRowCount((int)K);

			m_posthoc_contrast_table->setColumnCount(con_headers.size());
			m_posthoc_contrast_table->setHorizontalHeaderLabels(con_headers);
			m_posthoc_contrast_table->setRowCount((int)npairs);

			appendResults(emm, contrasts, 0, 0, QString());
			groups.push_back({QString(), emm, contrasts});
		}

		m_posthoc_emm_table->resizeColumnsToContents();
		m_posthoc_contrast_table->resizeColumnsToContents();

		spec.factor = factor_qstr;
		spec.by = by_mode ? by_qstr : QString();
		spec.trend = trend_mode ? trend_var_qstr : QString();
		spec.adjustment = QString::fromUtf8(adjustment.data(), (int) adjustment.size());
		spec.conf_level = conf_level;
		m_posthoc_report->setBlocks(buildPostHocReport(model, modelDisplayLabel(m_current_model), spec, groups));
	}
	catch (std::exception &e)
	{
		m_posthoc_emm_table->clear();
		m_posthoc_emm_table->setRowCount(0);
		m_posthoc_emm_table->setColumnCount(0);
		m_posthoc_contrast_table->clear();
		m_posthoc_contrast_table->setRowCount(0);
		m_posthoc_contrast_table->setColumnCount(0);
		std::vector<ReportBlockPtr> blocks;
		blocks.push_back(std::make_unique<BannerBlock>(ReportTone::Warning, tr("The comparisons could not be computed"),
		                                               QString::fromUtf8(e.what())));
		m_posthoc_report->setBlocks(std::move(blocks));
	}
}


QString AnalysisView::postHocText() const
{
	if (m_posthoc_emm_table->rowCount() == 0) return {};

	QString text;

	// EMM table
	// Slopes (emtrends) are not means.
	const bool slopes = m_posthoc_trend_combo->currentIndex() > 0;
	text += (slopes ? tr("Slopes") : tr("Estimated Marginal Means")) + QStringLiteral("\n");
	for (int c = 0; c < m_posthoc_emm_table->columnCount(); c++) {
		if (c > 0) text += QStringLiteral("\t");
		text += m_posthoc_emm_table->horizontalHeaderItem(c)->text();
	}
	text += QStringLiteral("\n");
	for (int r = 0; r < m_posthoc_emm_table->rowCount(); r++) {
		for (int c = 0; c < m_posthoc_emm_table->columnCount(); c++) {
			if (c > 0) text += QStringLiteral("\t");
			if (auto *item = m_posthoc_emm_table->item(r, c))
				text += item->text();
		}
		text += QStringLiteral("\n");
	}

	// Contrast table
	if (m_posthoc_contrast_table->rowCount() > 0)
	{
		text += QStringLiteral("\n") + tr("Pairwise Contrasts") + QStringLiteral("\n");
		for (int c = 0; c < m_posthoc_contrast_table->columnCount(); c++) {
			if (c > 0) text += QStringLiteral("\t");
			text += m_posthoc_contrast_table->horizontalHeaderItem(c)->text();
		}
		text += QStringLiteral("\n");
		for (int r = 0; r < m_posthoc_contrast_table->rowCount(); r++) {
			for (int c = 0; c < m_posthoc_contrast_table->columnCount(); c++) {
				if (c > 0) text += QStringLiteral("\t");
				if (auto *item = m_posthoc_contrast_table->item(r, c))
					text += item->text();
			}
			text += QStringLiteral("\n");
		}
	}

	return text;
}


void AnalysisView::onExportPostHoc()
{
	QString text = postHocText();
	if (text.isEmpty()) return;
	QApplication::clipboard()->setText(text);

	auto *main_win = qobject_cast<QMainWindow *>(window());
	if (main_win && main_win->statusBar()) {
		main_win->statusBar()->showMessage(tr("Post-hoc results copied to clipboard"), 2000);
	}
}


static QString latexEscape(const QString &s)
{
	QString out = s;
	out.replace(QStringLiteral("_"), QStringLiteral("\\_"));
	out.replace(QStringLiteral("&"), QStringLiteral("\\&"));
	out.replace(QStringLiteral("%"), QStringLiteral("\\%"));
	out.replace(QStringLiteral("#"), QStringLiteral("\\#"));
	out.replace(QStringLiteral("<"), QStringLiteral("$<$"));
	return out;
}


static QString tableToLatex(QTableWidget *table, const QString &caption)
{
	int ncols = table->columnCount();
	int nrows = table->rowCount();
	if (ncols == 0 || nrows == 0) return {};

	QString tex;
	tex += QStringLiteral("\\begin{table}[htbp]\n\\centering\n");
	tex += QStringLiteral("\\caption{") + latexEscape(caption) + QStringLiteral("}\n");

	// Column alignment: first column left, rest right.
	QString align = QStringLiteral("l");
	for (int c = 1; c < ncols; c++) {
		align += QStringLiteral("r");
	}
	tex += QStringLiteral("\\begin{tabular}{") + align + QStringLiteral("}\n");
	tex += QStringLiteral("\\hline\n");

	// Header row.
	for (int c = 0; c < ncols; c++) {
		if (c > 0) tex += QStringLiteral(" & ");
		auto *hdr = table->horizontalHeaderItem(c);
		tex += latexEscape(hdr ? hdr->text() : QString());
	}
	tex += QStringLiteral(" \\\\\n\\hline\n");

	// Data rows.
	for (int r = 0; r < nrows; r++) {
		for (int c = 0; c < ncols; c++) {
			if (c > 0) tex += QStringLiteral(" & ");
			auto *item = table->item(r, c);
			tex += latexEscape(item ? item->text() : QString());
		}
		tex += QStringLiteral(" \\\\\n");
	}

	tex += QStringLiteral("\\hline\n\\end{tabular}\n\\end{table}\n");
	return tex;
}


QString AnalysisView::postHocLatex() const
{
	if (m_posthoc_emm_table->rowCount() == 0) return {};

	QString text;
	text += tableToLatex(m_posthoc_emm_table, m_posthoc_trend_combo->currentIndex() > 0 ? tr("Slopes")
	                                                                                  : tr("Estimated Marginal Means"));

	if (m_posthoc_contrast_table->rowCount() > 0) {
		text += QStringLiteral("\n");
		text += tableToLatex(m_posthoc_contrast_table, tr("Pairwise Contrasts"));
	}
	return text;
}


void AnalysisView::onExportPostHocLatex()
{
	QString text = postHocLatex();
	if (text.isEmpty()) return;

	QApplication::clipboard()->setText(text);

	auto *main_win = qobject_cast<QMainWindow *>(window());
	if (main_win && main_win->statusBar()) {
		main_win->statusBar()->showMessage(tr("Post-hoc LaTeX tables copied to clipboard"), 2000);
	}
}

} // namespace phonometrica
