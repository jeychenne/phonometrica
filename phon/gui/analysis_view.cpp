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
 * Purpose: see header. The methods of AnalysisView are divided between several files: this one holds what concerns    *
 * the view as a whole (opening, saving, tab title), the list of columns, the texts of the list of models, and the     *
 * helpers shared by several files (declared in analysis_view_internal.hpp). The others are analysis_view_setup.cpp    *
 * (widgets), analysis_view_fit.cpp (fitting, priors, export to R), analysis_view_models.cpp (selection and            *
 * comparison of models, add to data), analysis_view_formula.cpp (formula building), analysis_view_summary.cpp,        *
 * analysis_view_explore.cpp, analysis_view_effects.cpp, analysis_view_diagnostics.cpp and analysis_view_posthoc.cpp   *
 * (one per tab), and analysis_view_plots.cpp (functions common to the plots of several tabs).                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <algorithm>
#include <array>
#include <unordered_set>
#include <QMainWindow>
#include <QMessageBox>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStatusBar>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/analysis_view_internal.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/transform_dialog.hpp>
#include <phon/application/project.hpp>

namespace phonometrica {

bool saveTextFile(QWidget *parent, const QString &title, const QString &path, const QByteArray &data)
{
	QSaveFile file(path);
	if (file.open(QIODevice::WriteOnly | QIODevice::Text) && file.write(data) == data.size() && file.commit())
	{
		MainWindow::addExportedFile(parent, QString(), String(path.toUtf8().constData()));
		return true;
	}
	QMessageBox::critical(parent, title, QObject::tr("Could not save \"%1\": %2").arg(path, file.errorString()));
	return false;
}

AnalysisView::AnalysisView(Handle<Analysis> analysis, QWidget *parent) :
	View(parent),
	m_analysis(std::move(analysis))
{
	m_analysis->open();
	m_level_orders = fromAnalysis(m_analysis->level_orders());
	m_check_icon = Theme::icon(QStringLiteral(":/icons/check.svg"), ThemeRole::AccentInk);
	m_residuals_task = new BackgroundTask(this);
	setupUi();
	populateColumns();
	populateModelList();
	updateFitEnabled();
}

AnalysisView::~AnalysisView()
{
	// The computation reads only its own copy of the model's data (stats::prepare_scaled_residuals), so it does not
	// need the view; it is cancelled so that closing the tab does not wait for it.
	if (m_residuals_cancel) m_residuals_cancel->store(true);
	m_residuals_task->wait();
}

QString AnalysisView::baseLabel() const
{
	if (m_analysis->has_path())
	{
		return tabLabel(QString::fromUtf8(m_analysis->label().data(),
		                                   (int)m_analysis->label().size()));
	}
	if (m_analysis->has_source())
	{
		auto src = QString::fromUtf8(m_analysis->data()->label().data(),
		                              (int)m_analysis->data()->label().size());
		return QStringLiteral("Analysis — ") + tabLabel(src);
	}
	return QStringLiteral("Analysis");
}

QString AnalysisView::label() const
{
	QString base = baseLabel();
	if (isModified()) {
		base += QStringLiteral(" *");
	}
	return base;
}

String AnalysisView::path() const
{
	return m_analysis->path();
}

bool AnalysisView::isModified() const
{
	return m_analysis->modified();
}

void AnalysisView::setActiveTab(Page page)
{
	if (!m_right_tabs) return;
	switch (page)
	{
		case Page::Summary: m_right_tabs->setCurrentWidget(m_summary_tab); break;
		case Page::Comparison: m_right_tabs->setCurrentWidget(m_comparison_tab); break;
		case Page::Exploration: m_right_tabs->setCurrentWidget(m_eda_tab); break;
		case Page::Effects: m_right_tabs->setCurrentWidget(m_effects_tab); break;
		case Page::Diagnostics: m_right_tabs->setCurrentWidget(m_diag_tab); break;
	}
}

bool AnalysisView::save()
{
	bool firstSave = !m_analysis->has_path();

	if (firstSave)
	{
		// Use baseLabel() rather than m_analysis->label() so the suggested
		// filename matches what the user sees in the tab header.
		// m_analysis->label() falls through to Document::label(), which
		// returns "Untitled" for any document without a path — that would
		// produce "untitled.phon-analysis" instead of e.g.
		// "Analysis — schwa coding.phon-analysis".
		auto path = getSaveFileName(this, tr("Save analysis as..."),
			tr("Phonometrica analysis (*.phon-analysis)"),
			baseLabel() + QStringLiteral(".phon-analysis"));

		if (path.isEmpty())
			return false;

		auto bytes = path.toUtf8();
		m_analysis->set_path(String(bytes.constData(), bytes.size()), false);
	}

	try
	{
		m_analysis->save();
	}
	catch (std::exception &e)
	{
		if (firstSave)
			m_analysis->set_path(String(), false);
		return reportSaveError(e);
	}

	if (firstSave)
	{
		auto *project = Project::get();
		auto *analyses_dir = project->analyses().get();
		analyses_dir->append(handle_cast<Element>(m_analysis), false);
		project->register_file(m_analysis->path(), handle_cast<Document>(m_analysis));
		project->modify();
		emit addedToProject();
	}

	emit titleChanged(label());
	return true;
}

void AnalysisView::discardChanges()
{
	if (m_analysis->has_path())
		m_analysis->reload();
	else
		m_analysis->discard_changes();
}

QString sumContrastsMark()
{
	return AnalysisView::tr(", sum");
}

void AnalysisView::populateColumns()
{
	m_column_list->clear();
	m_eda_x_combo->clear();
	m_eda_y_combo->clear();
	m_eda_group_combo->clear();
	m_eda_pool_combo->clear();
	m_eda_style_combo->clear();
	m_eda_label_combo->clear();
	m_eda_path_combo->clear();
	m_eda_color_combo->clear();
	m_eda_value_combo->clear();
	const std::array<QComboBox *, 4> others = { m_eda_facet_rows_combo, m_eda_more_y[0].combo, m_eda_more_y[1].combo,
	                                            m_eda_more_y[2].combo };
	for (auto *combo : others)
	{
		combo->clear();
		combo->addItem(tr("(None)"));
	}
	m_eda_facet_combo->clear();
	m_eda_series_combo->clear();
	m_eda_z_combo->clear();
	m_eda_z_combo->addItem(tr("(None)"));
	m_eda_x_combo->addItem(tr("(None)"));
	m_eda_y_combo->addItem(tr("(None)"));
	m_eda_group_combo->addItem(tr("(None)"));
	m_eda_pool_combo->addItem(tr("(None)"));
	m_eda_style_combo->addItem(tr("(None)"));
	m_eda_label_combo->addItem(tr("(None)"));
	m_eda_path_combo->addItem(tr("(None)"));
	m_eda_color_combo->addItem(tr("(None)"));
	m_eda_value_combo->addItem(tr("(None)"));
	m_eda_facet_combo->addItem(tr("(None)"));
	// A concordance in long layout knows which match each row belongs to: one track per match.
	bool by_match = m_analysis->has_source() && m_analysis->data()->row_count() > 0
	                && m_analysis->data()->row_series(0) >= 0;
	m_eda_series_combo->addItem(by_match ? tr("(each match)") : tr("(None)"));

	if (!m_analysis->has_source()) return;

	auto names = m_analysis->column_names();
	const DataTable *data = m_analysis->data();
	for (intptr_t i = 0; i < names.size(); i++) {
		auto qname = QString::fromUtf8(names[i].data(), (int)names[i].size());
		m_column_list->addItem(qname);
		if (data && i < data->column_count())
		{
			// Type and number of levels, for the Columns list: numeric if every non-empty cell is a number.
			bool numeric = true;
			std::unordered_set<std::string> levels;
			const intptr_t nrow = data->row_count();
			for (intptr_t r = 0; r < nrow; r++)
			{
				String cell = data->get_cell(r, i);
				std::string_view view(cell.data(), (size_t) cell.size());
				if (DataTable::is_missing_value_token(view)) continue;
				if (numeric && std::isnan(DataTable::parse_numeric_cell(view)))
					numeric = false;
				if (levels.size() < 1000)
					levels.insert(std::string(cell.data(), (size_t) cell.size()));
				else if (!numeric)
					break;
			}
			String unit = data->get_unit(i);
			QString detail = (numeric && !unit.empty()) ? QString::fromUtf8(unit.data(), (int) unit.size())
			                 : numeric ? tr("numeric")
			                         : levels.size() >= 1000 ? tr("1000+ levels")
			                         : levels.size() == 1 ? tr("1 level") : tr("%n levels", nullptr, int(levels.size()));
			if (m_analysis->sum_contrasts(names[i]))
				detail += sumContrastsMark();
			auto *item = m_column_list->item(m_column_list->count() - 1);
			item->setData(ColumnNumericRole, numeric);
			item->setData(ColumnDetailRole, detail);
		}
		m_eda_x_combo->addItem(qname);
		m_eda_y_combo->addItem(qname);
		m_eda_group_combo->addItem(qname);
		m_eda_pool_combo->addItem(qname);
		m_eda_style_combo->addItem(qname);
		m_eda_label_combo->addItem(qname);
		m_eda_path_combo->addItem(qname);
		m_eda_color_combo->addItem(qname);
		m_eda_value_combo->addItem(qname);
		m_eda_facet_combo->addItem(qname);
		for (auto *combo : others) combo->addItem(qname);
		m_eda_series_combo->addItem(qname);
		m_eda_z_combo->addItem(qname);
	}

	// The count beside the heading, and the filter when there are many columns.
	m_column_count->setText(m_column_list->count() > 0 ? QString::number(m_column_list->count()) : QString());
	m_column_filter->setVisible(m_column_list->count() > 8);
	if (!m_column_filter->text().isEmpty())
		emit m_column_filter->textChanged(m_column_filter->text());

	updateColumnMarkers();
}

void AnalysisView::showEvent(QShowEvent *event)
{
	View::showEvent(event);
	refreshColumns();
}

void AnalysisView::refreshColumns()
{
	const auto names = m_analysis->column_names();
	bool same = (names.size() == m_column_list->count());
	for (intptr_t i = 0; same && i < names.size(); i++)
		same = (m_column_list->item((int) i)->text() == QString::fromUtf8(names[i].data(), (int) names[i].size()));
	if (same) return;

	const std::array<QComboBox *, 16> combos = { m_eda_x_combo, m_eda_y_combo, m_eda_z_combo, m_eda_group_combo,
	    m_eda_pool_combo, m_eda_style_combo, m_eda_label_combo, m_eda_path_combo, m_eda_facet_combo,
	    m_eda_series_combo, m_eda_color_combo, m_eda_value_combo, m_eda_facet_rows_combo, m_eda_more_y[0].combo,
	    m_eda_more_y[1].combo, m_eda_more_y[2].combo };
	std::array<QString, 16> selected;   // empty: the first entry, "(None)"
	bool lost = false;
	{
		std::vector<QSignalBlocker> blockers;
		for (size_t k = 0; k < combos.size(); k++)
		{
			blockers.emplace_back(combos[k]);
			if (combos[k]->currentIndex() > 0) selected[k] = combos[k]->currentText();
		}
		populateColumns();
		refreshEdaVirtualColumns();
		for (size_t k = 0; k < combos.size(); k++)
		{
			const int index = selected[k].isEmpty() ? 0 : combos[k]->findText(selected[k]);
			if (index < 0) lost = true;
			combos[k]->setCurrentIndex(std::max(index, 0));
		}
	}
	refreshArColumns();
	if (lost) onEdaChanged();   // a column of the plot is gone
}

void AnalysisView::showStatusMessage(const QString &message)
{
	if (auto *mw = qobject_cast<QMainWindow *>(window()))
		if (auto *bar = mw->statusBar()) bar->showMessage(message, 6000);
}

void AnalysisView::transformColumn(const QString &name)
{
	if (!m_analysis->has_source()) return;
	auto *data = m_analysis->data();
	const intptr_t col = data->find_column(String(name.toUtf8().constData()));
	if (col < 0) return;

	auto result = addFormulaColumn(*data, { int(col) }, this);
	if (!result) return;
	emit sourceColumnsAdded(m_analysis->source(), 1);
	Document::file_modified();
	refreshColumns();

	// Show the new variable, even if the filter of the list would hide it.
	m_column_filter->clear();
	if (auto *item = m_column_list->item((int) result->column))
	{
		m_column_list->setCurrentItem(item);
		m_column_list->scrollToItem(item);
		const auto source = data->label();
		showStatusMessage(tr("Column %1 added to %2")
		                      .arg(item->text(), QString::fromUtf8(source.data(), (int) source.size())));
	}
	reportMissingResults(*result, this);
}

QString AnalysisView::modelDisplayLabel(int index) const
{
	auto &m = m_analysis->model(index);
	if (!m.label.empty())
		return QString::fromUtf8(m.label.data(), (int)m.label.size());
	return QStringLiteral("Model %1").arg(index + 1);
}

ModelCardInfo AnalysisView::modelCardInfo(int index) const
{
	ModelCardInfo info;
	if (index < 0 || index >= m_analysis->model_count())
		return info;
	auto &m = m_analysis->model(index);
	info.name = modelDisplayLabel(index);
	info.formula = QString::fromUtf8(m.formula.data(), (int) m.formula.size());
	if (index > 0)
	{
		auto &previous = m_analysis->model(index - 1);
		info.added = formulaDifference(info.formula, QString::fromUtf8(previous.formula.data(), (int) previous.formula.size()));
	}
	QString family;
	if (m.is_gaussian()) family = tr("Gaussian");
	else if (m.is_student()) family = tr("Student t");
	else if (m.is_negbin()) family = tr("Negative binomial");
	else if (m.is_beta()) family = tr("Beta");
	else if (m.family == "binomial") family = tr("Binomial");
	else if (m.family == "poisson") family = tr("Poisson");
	else family = QString::fromUtf8(m.family.data(), (int) m.family.size());
	QStringList meta{family};
	if (m.is_bayesian())
	{
		meta << tr("Bayesian");
		if (!std::isnan(m.loo_ic)) meta << QStringLiteral("LOO-IC %1").arg(m.loo_ic, 0, 'f', 1);
		else if (!std::isnan(m.waic)) meta << QStringLiteral("WAIC %1").arg(m.waic, 0, 'f', 1);
	}
	else
	{
		meta << QString::fromLatin1(m.fit_method_name());   // GAMs: REML, GCV or UBRE
		meta << QStringLiteral("AIC %1").arg(m.aic, 0, 'f', 1);
	}
	info.meta = meta.join(QStringLiteral(" · "));
	return info;
}

QString AnalysisView::modelListText(int index) const
{
	auto &m = m_analysis->model(index);
	QString lbl = modelDisplayLabel(index);
	if (m.is_bayesian())
		lbl += QStringLiteral(" (B)");
	lbl += QStringLiteral(": ");
	lbl += QString::fromUtf8(m.formula.data(), (int)m.formula.size());
	return lbl;
}

void AnalysisView::populateModelList()
{
	m_model_list->clear();
	for (int i = 0; i < m_analysis->model_count(); i++)
		m_model_list->addItem(modelListText(i));
	m_delete_action->setEnabled(m_analysis->model_count() > 0);
	m_compare_button->setEnabled(m_analysis->model_count() >= 2);
	updateExportRButton();
	updateAddToDataButton();

	if (m_analysis->model_count() > 0) {
		m_model_list->setCurrentRow(0);
	}
}

void AnalysisView::updateFitEnabled()
{
	bool enabled = m_analysis->has_source();
	m_fit_button->setEnabled(enabled);
	m_formula_edit->setEnabled(enabled);
	m_family_combo->setEnabled(enabled);
	m_estimation_combo->setEnabled(enabled);

	if (!enabled)
	{
		m_formula_edit->setPlaceholderText(tr("Source data unavailable — cannot fit new models"));
		m_column_list->setToolTip(tr("Source data is not available"));
	}
}

} // namespace phonometrica
