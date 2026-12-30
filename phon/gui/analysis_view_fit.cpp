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
 * Purpose: Fitting models in the analysis view: fit and refit, export to R, and the options of the fit (priors,       *
 * estimation method, quadrature, AR(1) residuals). See analysis_view.hpp.                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QUrl>
#include <QVBoxLayout>
#include <phon/analysis/export_r.hpp>
#include <phon/analysis/fitting.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/file_dialog.hpp>

namespace phonometrica {

// =====================================================================
// Fit
// =====================================================================

// The question asked before a Bayesian fit that is likely to take long (fix
// batch 30; stats::FitNoticeScope): the fit runs in the interface's thread
// and cannot be stopped once started, so the notice comes first, with the
// choice to go on. If the user goes on, the status bar says that the fit may
// take a while (the progress bar follows the search of the mode only).
static stats::FitNoticeScope::Hook long_fit_question(QWidget *parent, QStatusBar *status)
{
	return [parent, status](const String &notice) -> bool {
		QApplication::restoreOverrideCursor();
		QMessageBox box(QMessageBox::Information, AnalysisView::tr("Fit model"),
		                QString::fromUtf8(notice.data(), (int) notice.size()), QMessageBox::NoButton, parent);
		box.setObjectName(QStringLiteral("longFitNotice"));   // for tools/test_long_fit_notice.cpp
		box.setInformativeText(AnalysisView::tr("The fit cannot be interrupted once it has started."));
		QPushButton *go = box.addButton(AnalysisView::tr("Fit"), QMessageBox::AcceptRole);
		box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(go);
		box.exec();
		QApplication::setOverrideCursor(Qt::WaitCursor);
		if (box.clickedButton() != go) return false;
		if (status) status->showMessage(AnalysisView::tr("Fitting model: this may take a while..."));
		QApplication::processEvents();
		return true;
	};
}

void AnalysisView::onFit()
{
	QString formula_text = m_formula_edit->text().trimmed();
	if (formula_text.isEmpty())
	{
		QMessageBox::warning(this, tr("Fit model"), tr("Please enter a formula."));
		return;
	}

	// ── Set up progress bar ──────────────────────────────────────
	auto *main_win = qobject_cast<QMainWindow *>(window());
	QStatusBar *status = main_win ? main_win->statusBar() : nullptr;
	QProgressBar *progress = main_win ? main_win->findChild<QProgressBar *>(QStringLiteral("taskProgress")) : nullptr;

	if (status) status->showMessage(tr("Fitting model..."));
	QApplication::setOverrideCursor(Qt::WaitCursor);
	QApplication::processEvents();

	// Build the progress callback — passed directly through the call chain.
	// The progress bar only becomes visible on the first callback invocation,
	// so fast models (< 1 frame) never flash it.
	bool progress_shown = false;
	stats::FittingCallback cb = [progress, status, &progress_shown](int current, int maximum) {
		if (progress) {
			if (!progress_shown) {
				progress->setMaximum(maximum);
				progress->setValue(0);
				progress->setVisible(true);
				progress_shown = true;
			}
			progress->setValue(current);
		}
		QApplication::processEvents();
	};

	try
	{
		String formula(formula_text.toUtf8().constData());
		String family(m_family_combo->currentData().toString().toUtf8().constData());
		bool bayesian = (m_estimation_combo->currentData().toString() == QStringLiteral("bayesian"));

		const stats::PriorSpec *priors_ptr = nullptr;
		stats::PriorSpec priors;
		if (bayesian) {
			priors = buildPriorSpec();
			priors_ptr = &priors;
		}

		int max_iter = m_max_iter_spin->value();

		// Build FitOptions from the GUI: `method` (ML/REML) and the AR(1)
		// residuals. The method shown is passed whenever the Method row is
		// enabled (a Gaussian LMM, or a GAM): ML must be stated, since the
		// engine's default for Gaussian LMMs is REML. Otherwise nullptr, and
		// Analysis::fit() uses the engine's defaults.
		stats::FitOptions fit_opts;
		const stats::FitOptions *opts_ptr = nullptr;
		if (m_method_combo && m_method_combo->isEnabled())
		{
			// The first item is ML, or GCV/UBRE for a GAM (updateMethodVisibility).
			const QString method = m_method_combo->currentData().toString();
			fit_opts.method = (method == QStringLiteral("REML")) ? stats::Method::REML
			                  : (method == QStringLiteral("GCV")) ? stats::Method::GCV : stats::Method::ML;
			opts_ptr = &fit_opts;
		}

		// Quadrature of the likelihood, when the row applies and has more
		// than the one node of the Laplace approximation.
		if (m_quadrature_spin && m_quadrature_spin->isEnabled() && m_quadrature_spin->value() > 1)
		{
			fit_opts.quadrature = m_quadrature_spin->value();
			opts_ptr = &fit_opts;
		}

		// AR(1) residuals, from the AR(1) panel, which is shown only for
		// frequentist Gaussian GAMs.
		if (arApplicable() && m_ar_mode_combo->currentData().toString() != QStringLiteral("none"))
		{
			auto &ar = fit_opts.ar;
			if (m_ar_mode_combo->currentData().toString() == QStringLiteral("auto"))
				ar.estimate = true;
			else
				ar.rho = m_ar_rho_spin->value();
			QString series = m_ar_series_combo->currentData().toString();
			if (!series.isEmpty())
			{
				String col(series.toUtf8().constData());
				if (m_ar_start_check->isChecked())
					ar.start = col;
				else
				{
					ar.series = col;
					QString time = m_ar_time_combo->currentData().toString();
					if (!time.isEmpty()) ar.time = String(time.toUtf8().constData());
				}
			}
			opts_ptr = &fit_opts;
		}

		stats::FitNoticeScope notice(long_fit_question(this, status));
		int index = m_analysis->fit(formula, family, cb, priors_ptr, max_iter, opts_ptr);
		auto &m = m_analysis->model(index);

		QApplication::restoreOverrideCursor();
		if (progress) progress->setVisible(false);
		if (status) status->showMessage(tr("Model fitted"), 2000);

		m_model_list->addItem(modelListText(index));

		// Select only the newly fitted model.
		m_model_list->clearSelection();
		m_model_list->setCurrentRow(m_model_list->count() - 1);

		m_delete_action->setEnabled(true);
		m_compare_button->setEnabled(m_analysis->model_count() >= 2);
		updateExportRButton();

		m_right_tabs->setCurrentWidget(m_summary_tab);
		emit titleChanged(label());
	}
	catch (stats::FitCancelled &)
	{
		QApplication::restoreOverrideCursor();
		if (progress) progress->setVisible(false);
		if (status) status->showMessage(tr("Fit canceled"), 2000);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		if (progress) progress->setVisible(false);
		if (status) status->clearMessage();

		QMessageBox::critical(this, tr("Fit model"), QString::fromUtf8(e.what()));
	}
}


void AnalysisView::onRefitModel(int row)
{
	// Triggered from the model list's right-click menu. The refit reproduces
	// the model from its OWN stored spec (formula, family, estimation mode,
	// priors when Bayesian) — the formula bar and the rest of the GUI are
	// deliberately not consulted, so right-clicking model B while model A is
	// displayed refits B unambiguously. The only GUI value used is max_iter,
	// which is a global fitter ceiling rather than part of any model's
	// identity.
	if (row < 0 || row >= m_analysis->model_count())
		return;

	// ── Set up progress bar (mirrors onFit) ─────────────────────
	auto *main_win = qobject_cast<QMainWindow *>(window());
	QStatusBar *status = main_win ? main_win->statusBar() : nullptr;
	QProgressBar *progress = main_win ? main_win->findChild<QProgressBar *>(QStringLiteral("taskProgress")) : nullptr;

	if (status) status->showMessage(tr("Refitting model..."));
	QApplication::setOverrideCursor(Qt::WaitCursor);
	QApplication::processEvents();

	bool progress_shown = false;
	stats::FittingCallback cb = [progress, status, &progress_shown](int current, int maximum) {
		if (progress) {
			if (!progress_shown) {
				progress->setMaximum(maximum);
				progress->setValue(0);
				progress->setVisible(true);
				progress_shown = true;
			}
			progress->setValue(current);
		}
		QApplication::processEvents();
	};

	try
	{
		int max_iter = m_max_iter_spin->value();
		stats::FitNoticeScope notice(long_fit_question(this, status));
		m_analysis->refit(row, cb, max_iter);

		QApplication::restoreOverrideCursor();
		if (progress) progress->setVisible(false);
		if (status) status->showMessage(tr("Model refitted"), 2000);

		// The list-item text encodes label + estimation mode + formula; in
		// the typical case nothing changes, but rebuild it defensively in
		// case Formula::to_string() canonicalised differently this time.
		if (auto *item = m_model_list->item(row)) {
			item->setText(modelListText(row));
		}
		updateExportRButton();

		// Refresh the displayed view only if the refit'd model is the one
		// currently shown. Otherwise leave the GUI untouched — right-click
		// is a contextual action and must not steal display state.
		if (m_current_model == row) {
			invalidateScaledResiduals();
			m_ppc.reset();
			m_ppc_model = -1;
			displayModel(row);
		}

		emit titleChanged(label());
	}
	catch (stats::FitCancelled &)
	{
		QApplication::restoreOverrideCursor();
		if (progress) progress->setVisible(false);
		if (status) status->showMessage(tr("Refit canceled"), 2000);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		if (progress) progress->setVisible(false);
		if (status) status->clearMessage();

		QMessageBox::critical(this, tr("Refit model"), QString::fromUtf8(e.what()));
	}
}


// =====================================================================
// Export to R
// =====================================================================

// Models that cannot be exported, as "label: reason" lines (empty if all can).
QStringList AnalysisView::exportRSkipped(int *n_exportable) const
{
	QStringList skipped;
	int ok = 0;
	for (int i = 0; i < m_analysis->model_count(); i++)
	{
		String blocker = stats::r_export_blocker(m_analysis->model(i));
		if (blocker.empty())
			ok++;
		else
			skipped << modelDisplayLabel(i) + QStringLiteral(": ") +
			               QString::fromUtf8(blocker.data(), (int)blocker.size());
	}
	if (n_exportable) *n_exportable = ok;
	return skipped;
}

void AnalysisView::updateExportRButton()
{
	if (!m_export_r_action) return;
	int n_ok = 0;
	QStringList skipped = exportRSkipped(&n_ok);
	if (m_analysis->model_count() == 0) {
		m_export_r_action->setEnabled(false);
		m_export_r_action->setToolTip(tr("Fit a model to export the analysis to R"));
	}
	else if (!m_analysis->has_source()) {
		m_export_r_action->setEnabled(false);
		m_export_r_action->setToolTip(tr("The source data of this analysis is not available"));
	}
	else if (n_ok == 0) {
		m_export_r_action->setEnabled(false);
		m_export_r_action->setToolTip(tr("None of the models can be exported to R:\n") + skipped.join('\n'));
	}
	else {
		m_export_r_action->setEnabled(true);
		m_export_r_action->setToolTip(tr("Write the data and the R scripts that refit the models and compare the "
		                                 "estimates with Phonometrica's: fit.R for the frequentist models, "
		                                 "fit_bayes.R (with Stan) for the Bayesian models"));
	}
}

void AnalysisView::onExportToR()
{
	// Exports every model of the analysis that R can fit equivalently, in one
	// folder with one script (see phon/analysis/export_r.hpp). The others
	// (Bayesian fits, GAMs, ...) are listed with the reason before and after.
	const QString title = tr("Export to R");
	auto to_q = [](const String &s) { return QString::fromUtf8(s.data(), (int)s.size()); };
	auto to_s = [](const QString &s) { QByteArray b = s.toUtf8(); return String(b.constData(), (intptr_t)b.size()); };

	auto *data = m_analysis->data();
	if (!data) {
		QMessageBox::critical(this, title, tr("The source data of this analysis is not available."));
		return;
	}
	int n_ok = 0;
	QStringList skipped = exportRSkipped(&n_ok);
	if (n_ok == 0) {
		QMessageBox::warning(this, title, tr("None of the models can be exported to R."),
		                     QMessageBox::Ok);
		return;
	}

	// Default location: beside the .phon-analysis file; for an unsaved
	// analysis, beside the source data.
	QString base_dir = lastDirectory();
	QString analysis_name;
	if (m_analysis->has_path()) {
		QFileInfo info(to_q(m_analysis->path()));
		base_dir = info.absolutePath();
		analysis_name = info.completeBaseName();
	}
	else if (data->has_path()) {
		QFileInfo info(to_q(data->path()));
		base_dir = info.absolutePath();
		analysis_name = info.completeBaseName();
	}
	const QString folder = to_q(stats::r_export_folder_name(to_s(analysis_name)));

	// ── Dialog: destination folder, comparison checkbox, skipped models ──
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Export analysis to R"));
	auto *layout = new QVBoxLayout(&dialog);
	auto *intro = new QLabel(n_ok == 1
		? tr("Phonometrica will write the data, an R script that fits the model, and a README to a new folder.")
		: tr("Phonometrica will write the data, the R code that fits the %1 models, and a README to a new "
		     "folder.").arg(n_ok));
	intro->setWordWrap(true);
	layout->addWidget(intro);

	if (!skipped.isEmpty()) {
		auto *warn = new QLabel(tr("<b>%n model(s) will not be exported:</b>", "", (int)skipped.size()) +
		                        QStringLiteral("<ul style='margin-top:2px'><li>") +
		                        skipped.replaceInStrings(QStringLiteral("&"), QStringLiteral("&amp;"))
		                               .replaceInStrings(QStringLiteral("<"), QStringLiteral("&lt;"))
		                               .join(QStringLiteral("</li><li>")) +
		                        QStringLiteral("</li></ul>"));
		warn->setWordWrap(true);
		warn->setTextFormat(Qt::RichText);
		layout->addWidget(warn);
	}

	auto *form = new QFormLayout;
	auto *dir_edit = new QLineEdit(QDir(base_dir).filePath(folder));
	dir_edit->setMinimumWidth(420);
	auto *browse = new QPushButton(tr("Browse…"));
	auto *dir_row = new QHBoxLayout;
	dir_row->addWidget(dir_edit, 1);
	dir_row->addWidget(browse);
	form->addRow(tr("Folder:"), dir_row);
	layout->addLayout(form);

	auto *compare = new QCheckBox(tr("Include comparison with Phonometrica's estimates"));
	compare->setChecked(true);
	compare->setToolTip(tr("After each model, the script prints Phonometrica's and R's estimates side by "
	                       "side, so that you can check that the two programs agree"));
	layout->addWidget(compare);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Export"));
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(browse, &QPushButton::clicked, &dialog, [&]() {
		QString start = QFileInfo(dir_edit->text()).absolutePath();
		QString parent = QFileDialog::getExistingDirectory(&dialog, tr("Choose where to create the folder"), start);
		if (!parent.isEmpty())
			dir_edit->setText(QDir(parent).filePath(folder));
	});

	if (dialog.exec() != QDialog::Accepted)
		return;

	QString dest = QDir::cleanPath(dir_edit->text().trimmed());
	if (dest.isEmpty())
		return;

	// ── Existing folder: overwrite or pick a new name ───────────────
	if (QFileInfo::exists(dest)) {
		QMessageBox box(QMessageBox::Question, title,
		                tr("The folder \"%1\" already exists.").arg(QDir::toNativeSeparators(dest)),
		                QMessageBox::NoButton, this);
		box.setInformativeText(tr("Overwriting replaces the exported files it contains; other files are left alone."));
		auto *overwrite = box.addButton(tr("Overwrite"), QMessageBox::AcceptRole);
		auto *rename = box.addButton(tr("Use a New Name"), QMessageBox::ActionRole);
		box.addButton(QMessageBox::Cancel);
		box.setDefaultButton(rename);
		box.exec();
		if (box.clickedButton() == rename) {
			QString candidate;
			int k = 2;
			do {
				candidate = dest + QStringLiteral("_%1").arg(k++);
			} while (QFileInfo::exists(candidate));
			dest = candidate;
		}
		else if (box.clickedButton() != overwrite) {
			return;
		}
	}

	stats::ExportROptions opts;
	if (m_analysis->has_path())
		opts.analysis_path = m_analysis->path();
	opts.reference_levels = m_analysis->reference_levels();
	opts.include_comparison = compare->isChecked();

	std::vector<stats::ExportRModel> models;
	for (int i = 0; i < m_analysis->model_count(); i++)
		models.push_back({&m_analysis->model(i), to_s(modelDisplayLabel(i))});

	stats::ExportRResult result;
	try
	{
		QApplication::setOverrideCursor(Qt::WaitCursor);
		data->open();
		result = stats::export_to_r(models, *data, to_s(dest), opts);
		QApplication::restoreOverrideCursor();
		setLastDirectory(dest);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(this, title, QString::fromUtf8(e.what()));
		return;
	}

	// The scripts written: fit.R (frequentist models), fit_bayes.R (Bayesian models), or both.
	bool has_fit = false, has_fit_bayes = false;
	for (auto &f : result.files) {
		const QString name = QFileInfo(to_q(f)).fileName();
		has_fit = has_fit || name == QLatin1String("fit.R");
		has_fit_bayes = has_fit_bayes || name == QLatin1String("fit_bayes.R");
	}
	QString info;
	if (has_fit && has_fit_bayes)
		info = tr("Open fit.R (frequentist models) or fit_bayes.R (Bayesian models, refitted with Stan) in R or "
		          "RStudio and run it with this folder as the working directory. The two scripts are independent. "
		          "README.txt explains the files.");
	else if (has_fit_bayes)
		info = tr("Open fit_bayes.R in R or RStudio and run it with this folder as the working directory. It refits "
		          "the Bayesian models with Stan and needs the R package rstan. README.txt explains the files.");
	else
		info = tr("Open fit.R in R or RStudio and run it with this folder as the working directory. "
		          "README.txt explains the files.");
	if (!result.skipped.empty()) {
		QStringList lines;
		for (auto &sk : result.skipped)
			lines << QStringLiteral("• ") + to_q(sk.label) + QStringLiteral(": ") + to_q(sk.reason);
		info += QStringLiteral("\n\n") + tr("Not exported:") + QStringLiteral("\n") + lines.join('\n');
	}
	QMessageBox done(QMessageBox::Information, title,
	                 tr("%n model(s) exported to:", "", (int)result.exported.size()) + QStringLiteral("\n") +
	                 QDir::toNativeSeparators(dest),
	                 QMessageBox::Ok, this);
	done.setInformativeText(info);
	auto *reveal = done.addButton(tr("Show Folder"), QMessageBox::ActionRole);
	done.exec();
	if (done.clickedButton() == reveal)
		QDesktopServices::openUrl(QUrl::fromLocalFile(dest));
}

// =====================================================================
// Prior panel helpers
// =====================================================================

stats::PriorSpec AnalysisView::buildPriorSpec() const
{
	stats::PriorSpec spec;

	// Fixed effects
	spec.fixed_auto = m_prior_fixed_auto->isChecked();
	spec.fixed_effects.mean = m_prior_fixed_mean->value();
	spec.fixed_effects.sd = m_prior_fixed_sd->value();

	// Variance components
	spec.variance_auto = m_prior_variance_auto->isChecked();
	auto var_type = m_prior_variance_type->currentData().toString();
	if (var_type == QStringLiteral("pc")) {
		spec.variance_components.type = stats::VariancePriorType::PC;
		spec.variance_components.param1 = m_prior_variance_scale->value();
		spec.variance_components.param2 = m_prior_variance_alpha->value();
	} else if (var_type == QStringLiteral("halfcauchy")) {
		spec.variance_components.type = stats::VariancePriorType::HalfCauchy;
		spec.variance_components.param1 = m_prior_variance_scale->value();
	} else {
		spec.variance_components.type = stats::VariancePriorType::HalfNormal;
		spec.variance_components.param1 = m_prior_variance_scale->value();
	}

	// Residual SD
	spec.residual_auto = m_prior_residual_auto->isChecked();
	auto res_type = m_prior_residual_type->currentData().toString();
	if (res_type == QStringLiteral("pc")) {
		spec.residual.type = stats::VariancePriorType::PC;
		spec.residual.param1 = m_prior_residual_scale->value();
		spec.residual.param2 = m_prior_residual_alpha->value();
	} else if (res_type == QStringLiteral("halfcauchy")) {
		spec.residual.type = stats::VariancePriorType::HalfCauchy;
		spec.residual.param1 = m_prior_residual_scale->value();
	} else {
		spec.residual.type = stats::VariancePriorType::HalfNormal;
		spec.residual.param1 = m_prior_residual_scale->value();
	}

	return spec;
}

void AnalysisView::resetPriorPanel()
{
	m_prior_fixed_auto->setChecked(true);
	m_prior_fixed_mean->setValue(0.0);
	m_prior_fixed_sd->setValue(10.0);
	m_prior_variance_auto->setChecked(true);
	m_prior_variance_type->setCurrentIndex(0); // PC
	m_prior_variance_scale->setValue(1.0);
	m_prior_variance_alpha->setValue(0.05);
	m_prior_residual_auto->setChecked(true);
	m_prior_residual_type->setCurrentIndex(0); // PC
	m_prior_residual_scale->setValue(1.0);
	m_prior_residual_alpha->setValue(0.05);
}

void AnalysisView::updatePriorDefaultsLabel()
{
	bool bayesian = (m_estimation_combo->currentIndex() == 1);
	if (!bayesian) {
		m_prior_defaults_label->clear();
		return;
	}

	// Build a one-line summary of the current prior settings.
	QString fixed_str;
	if (m_prior_fixed_auto->isChecked()) {
		fixed_str = QStringLiteral("Slopes: auto");
	} else {
		fixed_str = QStringLiteral("Slopes: N(%1, %2)")
			.arg(m_prior_fixed_mean->value(), 0, 'g', 4)
			.arg(m_prior_fixed_sd->value(), 0, 'g', 4);
	}

	QString var_str;
	if (m_prior_variance_auto->isChecked()) {
		var_str = QStringLiteral("Variance: auto");
	} else {
		bool is_pc = (m_prior_variance_type->currentData().toString() == QStringLiteral("pc"));
		if (is_pc) {
			var_str = QStringLiteral("Variance: PC(%1, %2)")
				.arg(m_prior_variance_scale->value(), 0, 'g', 4)
				.arg(m_prior_variance_alpha->value(), 0, 'g', 3);
		} else {
			var_str = QStringLiteral("Variance: %1(%2)")
				.arg(m_prior_variance_type->currentText())
				.arg(m_prior_variance_scale->value(), 0, 'g', 4);
		}
	}

	QString family_data = m_family_combo->currentData().toString();
	bool is_gaussian = (family_data == QStringLiteral("gaussian") || family_data == QStringLiteral("student"));

	QString summary = fixed_str + QStringLiteral("  |  ") + var_str;
	if (is_gaussian) {
		if (m_prior_residual_auto->isChecked()) {
			summary += QStringLiteral("  |  Residual: auto");
		} else {
			bool is_pc = (m_prior_residual_type->currentData().toString() == QStringLiteral("pc"));
			if (is_pc) {
				summary += QStringLiteral("  |  Residual: PC(%1, %2)")
					.arg(m_prior_residual_scale->value(), 0, 'g', 4)
					.arg(m_prior_residual_alpha->value(), 0, 'g', 3);
			} else {
				summary += QStringLiteral("  |  Residual: %1(%2)")
					.arg(m_prior_residual_type->currentText())
					.arg(m_prior_residual_scale->value(), 0, 'g', 4);
			}
		}
	}

	m_prior_defaults_label->setText(summary);
}

void AnalysisView::updatePriorResidualVisibility()
{
	QString family_data = m_family_combo->currentData().toString();
	bool is_gaussian = (family_data == QStringLiteral("gaussian") || family_data == QStringLiteral("student"));
	for (auto *w : m_prior_residual_widgets)
		w->setVisible(is_gaussian);
}

// Enable the ML/REML row where the choice means something:
//   - Gaussian linear mixed models (family == "gaussian" and a random-effects
//     term): ML vs REML for the variance components;
//   - GAMs (formula with an s(), te() or ti() term), any family: how the smoothing
//     parameters are selected, GCV/UBRE (the first item, mgcv's default
//     method = "GCV.Cp"), REML or ML (a third item, mgcv's method = "ML",
//     added for GAMs only). The items are relabelled accordingly.
//     Negative binomial, beta and Student t GAMs have no GCV/UBRE (REML is
//     used when it is asked), so that item is then disabled.
// For all other cases REML doesn't apply and the engine would coerce to ML
// anyway. The row is always *visible* so the user can see the option exists;
// it's *disabled* when not applicable, with a tooltip explaining why, so the
// absence isn't mistaken for "feature not implemented".
//
// The detection of "(|)" and "s(" / "te(" / "ti(" is heuristic — a substring search won't
// catch malformed formulas, but Formula::parse would catch those at fit
// time. The intent here is just to grey out the option in configurations
// where it can't possibly be honoured.
void AnalysisView::updateMethodVisibility()
{
	updateQuadratureVisibility();
	if (!m_method_combo || !m_method_label) return;
	static const QRegularExpression smooth_re(QStringLiteral(R"((^|[^A-Za-z0-9_.'])(s|te|ti)\s*\()"));
	const QString formula = m_formula_edit->text();
	QString family_data = m_family_combo->currentData().toString();
	bool is_gaussian = (family_data == QStringLiteral("gaussian"));
	bool has_re = formula.contains(QStringLiteral("(")) && formula.contains(QStringLiteral("|"));
	bool has_smooth = smooth_re.match(formula).hasMatch();
	bool no_gcv = has_smooth && (family_data == QStringLiteral("negbin")
	                             || family_data == QStringLiteral("beta")
	                             || family_data == QStringLiteral("student"));

	// The third item, ML selection of smoothing parameters, exists for GAMs only.
	if (has_smooth && m_method_combo->count() < 3)
		m_method_combo->addItem(tr("ML"), QStringLiteral("ML"));
	else if (!has_smooth && m_method_combo->count() > 2)
	{
		if (m_method_combo->currentIndex() == 2) m_method_combo->setCurrentIndex(1);
		m_method_combo->removeItem(2);
	}
	// The GCV/UBRE item is disabled for the families that have no such criterion.
	if (auto *items = qobject_cast<QStandardItemModel *>(m_method_combo->model()))
	{
		if (auto *item = items->item(0)) item->setEnabled(!no_gcv);
	}

	if (has_smooth)
	{
		m_method_combo->setItemText(0, tr("GCV / UBRE"));
		m_method_combo->setItemData(0, QStringLiteral("GCV"));
		m_method_combo->setItemText(1, tr("REML"));
		m_method_combo->setItemData(0, tr("Smoothing parameters selected by GCV (Gaussian) or UBRE\n"
		                                   "(Poisson, binomial), as mgcv's default method = \"GCV.Cp\".\n"
		                                   "Tests of smooth terms reject somewhat too often and bands\n"
		                                   "are somewhat too narrow in small samples."),
		                            Qt::ToolTipRole);
		m_method_combo->setItemData(1, tr("Smoothing parameters selected by REML (default), as mgcv's\n"
		                                   "method = \"REML\". With a random term, s(g, bs=re) or\n"
		                                   "s(x, g, bs=fs), Gaussian models test their parametric terms\n"
		                                   "with Satterthwaite's degrees of freedom."),
		                            Qt::ToolTipRole);
		m_method_combo->setItemData(2, tr("Smoothing parameters selected by maximum likelihood, as\n"
		                                   "mgcv's method = \"ML\": the score that model comparison\n"
		                                   "tests (itsadug's compareML). Models compared with each\n"
		                                   "other are refitted by ML anyway; report the REML fit."),
		                            Qt::ToolTipRole);
		if (no_gcv)
			m_method_combo->setItemData(0, tr("Negative binomial, beta and Student t GAMs have no GCV/UBRE\n"
			                                   "criterion: their smoothing parameters are selected by REML\n"
			                                   "or ML, which also estimate the family's extra parameter."),
			                            Qt::ToolTipRole);
	}
	else
	{
		m_method_combo->setItemText(0, tr("Maximum likelihood"));
		m_method_combo->setItemData(0, QStringLiteral("ML"));
		m_method_combo->setItemText(1, tr("Restricted maximum likelihood"));
		m_method_combo->setItemData(0, tr("Maximum likelihood: variance components are biased\n"
		                                   "downwards with few speakers or items. Models compared\n"
		                                   "with each other are refitted by ML anyway when their\n"
		                                   "fixed effects differ."),
		                            Qt::ToolTipRole);
		m_method_combo->setItemData(1, tr("Restricted maximum likelihood (default for Gaussian\n"
		                                   "mixed models, as lme4): unbiased variance components\n"
		                                   "in balanced designs; fixed effects are tested with\n"
		                                   "Satterthwaite's degrees of freedom on this fit."),
		                            Qt::ToolTipRole);
	}

	if (no_gcv && m_method_combo->currentIndex() == 0)
		m_method_combo->setCurrentIndex(1);

	bool applicable = has_smooth || (is_gaussian && has_re);
	// The default of the kind of model the row now applies to: REML for a
	// Gaussian LMM and for a GAM (audit A4-F4). A choice of the user's stands
	// while the row applies to the same kind of model.
	const int mode = has_smooth ? 2 : (applicable ? 1 : 0);
	if (mode != m_method_mode)
	{
		if (mode == 1 || mode == 2) m_method_combo->setCurrentIndex(1);
		m_method_mode = mode;
	}
	m_method_combo->setEnabled(applicable);
	m_method_label->setEnabled(applicable);
	if (applicable) {
		m_method_combo->setToolTip(QString());
		m_method_label->setToolTip(QString());
	} else {
		QString reason = !is_gaussian
			? tr("REML applies to Gaussian (continuous) outcomes only.")
			: tr("REML applies to mixed-effects models — add a random-effects term, e.g. (1 | speaker), to enable.");
		m_method_combo->setToolTip(reason);
		m_method_label->setToolTip(reason);
		// Snap the disabled combo back to ML so the greyed-out row
		// always reads "Maximum likelihood", consistent with what the
		// engine actually uses for non-Gaussian families and for
		// fixed-effects-only models. Leaving a previously-selected
		// REML visible in a greyed-out row would falsely suggest the
		// fit will use REML; in fact the engine would coerce to ML.
		m_method_combo->setCurrentIndex(0);
	}
}

// The number of quadrature nodes applies to frequentist binomial, Poisson and
// negative binomial models with a random term and no smooth (the heuristics
// of updateMethodVisibility; the engine checks that there is one term with a
// single effect per group). Elsewhere the row is greyed out and reads
// "None (Laplace)", and nothing is passed to the engine.
void AnalysisView::updateQuadratureVisibility()
{
	if (!m_quadrature_spin || !m_quadrature_label) return;
	static const QRegularExpression smooth_re(QStringLiteral(R"((^|[^A-Za-z0-9_.'])(s|te|ti)\s*\()"));
	const QString formula = m_formula_edit->text();
	const QString family = m_family_combo->currentData().toString();
	const bool counts_or_binary = family == QStringLiteral("binomial") || family == QStringLiteral("poisson")
	                              || family == QStringLiteral("negbin");
	const bool has_re = formula.contains(QStringLiteral("(")) && formula.contains(QStringLiteral("|"));
	const bool bayesian = m_estimation_combo->currentData().toString() == QStringLiteral("bayesian");
	const bool applicable = counts_or_binary && has_re && !bayesian && !smooth_re.match(formula).hasMatch();
	m_quadrature_spin->setEnabled(applicable);
	m_quadrature_label->setEnabled(applicable);
	const QString tip = applicable
		? tr("Number of nodes of the adaptive Gauss-Hermite quadrature of the likelihood, instead of the Laplace\n"
		     "approximation (as nAGQ in lme4). For binary responses or counts with few observations per speaker\n"
		     "and speakers who differ much: 25 nodes or more. A warning is displayed if the nodes are too few.")
		: tr("Quadrature of the likelihood applies to frequentist binomial, Poisson and negative binomial models\n"
		     "with one random term that has a single effect per group, such as (1 | speaker).");
	m_quadrature_spin->setToolTip(tip);
	m_quadrature_label->setToolTip(tip);
	if (!applicable) m_quadrature_spin->setValue(1);
}

// The AR(1) panel applies to frequentist Gaussian GAMs: a formula with an
// s() term (same heuristic as updateMethodVisibility), the Gaussian family
// and frequentist estimation. Elsewhere its header is hidden, as the Priors
// header is for frequentist fits, and nothing is passed to the engine.
bool AnalysisView::arApplicable() const
{
	if (!m_ar_mode_combo) return false;
	static const QRegularExpression smooth_re(QStringLiteral(R"((^|[^A-Za-z0-9_.'])(s|te|ti)\s*\()"));
	return smooth_re.match(m_formula_edit->text()).hasMatch()
	    && m_family_combo->currentData().toString() == QStringLiteral("gaussian")
	    && m_estimation_combo->currentData().toString() != QStringLiteral("bayesian");
}

// Show or hide the panel, enable its controls (ρ only for a fixed ρ, the
// series rows only when AR(1) is on, the time column only for a series id
// column) and write the one-line summary beside the header.
void AnalysisView::updateArVisibility()
{
	if (!m_ar_header) return;
	bool applicable = arApplicable();
	m_ar_header->setVisible(applicable);
	if (!applicable)
	{
		m_ar_toggle->setChecked(false);
		m_ar_panel->setVisible(false);
		return;
	}
	QString mode = m_ar_mode_combo->currentData().toString();
	bool on = (mode != QStringLiteral("none"));
	QString series = m_ar_series_combo->currentData().toString();
	bool has_series = !series.isEmpty();
	bool start_col = has_series && m_ar_start_check->isChecked();
	QString time = m_ar_time_combo->currentData().toString();
	m_ar_rho_spin->setEnabled(mode == QStringLiteral("fixed"));
	m_ar_series_combo->setEnabled(on);
	m_ar_start_check->setEnabled(on && has_series);
	m_ar_time_combo->setEnabled(on && has_series && !start_col);

	QString summary;
	if (!on)
		summary = tr("none (independent residuals)");
	else
	{
		summary = (mode == QStringLiteral("fixed"))
			? tr("rho = %1").arg(m_ar_rho_spin->value(), 0, 'f', 3)
			: tr("rho estimated (profile REML)");
		if (start_col)
			summary += tr(", series starts: %1").arg(series);
		else if (has_series)
		{
			summary += tr(", series: %1").arg(series);
			if (!time.isEmpty()) summary += tr(", sorted by %1").arg(time);
		}
		else
		{
			bool by_match = m_analysis->has_source() && m_analysis->source()->row_count() > 0
			                && m_analysis->source()->row_series(0) >= 0;
			summary += by_match ? tr(", one series per match") : tr(", one series (data order)");
		}
	}
	m_ar_summary_label->setText(summary);
}

// Fill the series and time combos with the source table's columns, keeping
// the current choices when the columns still exist.
void AnalysisView::refreshArColumns()
{
	if (!m_ar_series_combo) return;
	auto fill = [this](QComboBox *combo, const QString &none_label) {
		QString current = combo->currentData().toString();
		QSignalBlocker blocker(combo);
		combo->clear();
		combo->addItem(none_label, QString());
		auto names = m_analysis->column_names();
		for (intptr_t i = 0; i < names.size(); i++)
		{
			QString col = QString::fromUtf8(names[i].data(), (int) names[i].size());
			combo->addItem(col, col);
		}
		int idx = combo->findData(current);
		combo->setCurrentIndex(idx >= 0 ? idx : 0);
	};
	fill(m_ar_series_combo, tr("(none)"));
	fill(m_ar_time_combo, tr("(data order)"));
}

// Show the α spinbox (and its label) only when the prior type is "PC".
// Half-Cauchy and Half-Normal are single-parameter priors, so α is hidden
// to avoid suggesting it has any effect on those families.
void AnalysisView::updatePriorPcAlphaVisibility()
{
	bool var_is_pc = (m_prior_variance_type->currentData().toString() == QStringLiteral("pc"));
	m_prior_variance_alpha_label->setVisible(var_is_pc);
	m_prior_variance_alpha->setVisible(var_is_pc);

	bool res_is_pc = (m_prior_residual_type->currentData().toString() == QStringLiteral("pc"));
	m_prior_residual_alpha_label->setVisible(res_is_pc);
	m_prior_residual_alpha->setVisible(res_is_pc);
}

} // namespace phonometrica
