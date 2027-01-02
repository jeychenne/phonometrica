// Phonometrica — test of the comparison of models (statistics/model_comparison.cpp) in the cases a script cannot make,
// in the Comparison tab, and after a save and reload of an analysis.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Runs offscreen on the files of test/data/model_comparison (gen_reference_model_comparison.R), given as the first
// argument.
//
//  - Audit A6-F9: a larger model with the lower log-likelihood gives no test (it was shown as 0 with p = 1); nor does
//    a log-likelihood that is not a number; a fit that did not converge gives a warning.
//  - Audit A6-F1: with three Bayesian models, every pair is in the order of the list, whatever the order of the rows,
//    and the Comparison tab names the right model.
//  - Audit A6-F3, F8: the tab shows no likelihood ratio test for GAMs, and no difference, test or Bayes factor for
//    models fitted to different rows.
//  - REML fits that must be fitted by ML to be compared: the view asks before (once per model), the user can decline, and
//    a model loaded from a saved analysis, which cannot be refitted, gives a message.
//  - The fields added for these comparisons survive a save and reload, and reloaded models compare as they did before
//    the save. A file without them opens: its LOO-IC, computed with a wrong Pareto k, is dropped.
//  - The warning about the priors of a Bayesian fit survives a save and reload, and the report shows it (2027-01-01).

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/statistics/model_comparison.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;
using stats::LrtStatus;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-110s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static bool same(const Array<double> &a, const Array<double> &b)
{
	if (a.size() != b.size()) return false;
	for (intptr_t i = 0; i < a.size(); i++)
		if (a[i] != b[i] && !(std::isnan(a[i]) && std::isnan(b[i]))) return false;
	return true;
}

static bool contains(const std::vector<String> &messages, const char *what)
{
	for (auto &m : messages)
		if (std::string(m.data(), (size_t) m.size()).find(what) != std::string::npos) return true;
	return false;
}

// The message boxes shown by the last comparison: the question asked before a refit by ML, and the others.
static int g_questions = 0;
static QStringList g_messages;

// The text of the Comparison tab for all the models of an analysis. The question asked before a refit by ML is answered
// by `accept`.
static QString comparison_tab(AnalysisView &view, bool accept = true)
{
	g_questions = 0;
	g_messages.clear();
	QTimer watch;
	watch.setInterval(10);
	QObject::connect(&watch, &QTimer::timeout, [&]() {
		auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if (!box) return;
		if (box->objectName() == QStringLiteral("comparisonRefit"))
		{
			g_questions++;
			if (!accept) { box->button(QMessageBox::Cancel)->click(); return; }
			for (auto *b : box->buttons())
				if (box->buttonRole(b) == QMessageBox::AcceptRole) { b->click(); return; }
		}
		g_messages << box->text();
		box->reject();
	});
	watch.start();
	for (auto *b : view.findChildren<QPushButton *>())
		if (b->text() == QStringLiteral("Compare…")) b->click();
	auto *text = view.findChild<QPlainTextEdit *>(QStringLiteral("comparisonText"));
	return text ? text->toPlainText() : QString();
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <test/data directory>\n", argv[0]);
		return 2;
	}
	const String data_dir(QDir(QString::fromLocal8Bit(argv[1])).absolutePath().toUtf8().constData());

	Runtime rt;
	{
		// Preferences come from an empty phon.settings, not from the user's profile (see test_annotation_view.cpp).
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));

	auto *project = Project::get();
	auto open = [&](const char *name) -> Handle<DataTable> {
		String path = project->import_file(filesystem::join(data_dir, name));
		for (auto &ds : project->get_datasets())
			if (ds->path() == path) { ds->open(); return Handle<DataTable>(ds.get()); }
		std::fprintf(stderr, "cannot open %s\n", name);
		std::exit(2);
	};
	auto data = open("model_comparison/nesting.tsv");

	// ── A6-F9: fits that failed ──────────────────────────────────────────────────────────────────────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, data);
		analysis->fit("y ~ z");
		analysis->fit("y ~ z + w");
		const stats::Model small = analysis->model(0), large = analysis->model(1);
		auto r = stats::anova_compare({&small, &large});
		check(r.pairs[0].status == LrtStatus::Tested && r.pairs[0].nested && r.warnings.empty(), "y ~ z in y ~ z + w: a test");

		stats::Model worse = large;
		worse.loglik = small.loglik - 3;
		r = stats::anova_compare({&small, &worse});
		check(r.pairs[0].status == LrtStatus::WorseFit && std::isnan(r.pairs[0].chisq) && std::isnan(r.pairs[0].p_value)
		      && contains(r.warnings, "did not reach its maximum"), "the larger model fits worse: no test, a warning");
		worse.loglik = small.loglik - 1e-6;
		r = stats::anova_compare({&small, &worse});
		check(r.pairs[0].status == LrtStatus::Tested && r.pairs[0].chisq == 0 && r.pairs[0].p_value == 1,
		      "worse by rounding only: chi-squared 0, p = 1");
		worse.loglik = std::nan("");
		r = stats::anova_compare({&worse, &small});
		check(r.pairs[0].status == LrtStatus::NoLogLik && contains(r.warnings, "no log-likelihood"), "no log-likelihood: no test, a warning");
		worse = large;
		worse.converged = false;
		r = stats::anova_compare({&small, &worse});
		check(r.pairs[0].status == LrtStatus::Tested && contains(r.warnings, "Model 2 did not converge"), "no convergence: a warning");

		// Without the design matrices (a file that lacks them), the terms of the formulas decide.
		stats::Model bare = large;
		bare.X = Array<double>();
		r = stats::anova_compare({&small, &bare});
		check(r.pairs[0].status == LrtStatus::Tested && r.pairs[0].nested && r.warnings.empty(), "without design matrix: nested by its terms");
		analysis->fit("y ~ 0 + a + z");
		bare = analysis->model(2);
		bare.X = Array<double>();
		r = stats::anova_compare({&small, &bare});
		check(r.pairs[0].status == LrtStatus::Tested && !r.pairs[0].nested && contains(r.warnings, "do not appear to be nested"),
		      "without design matrix: a test with a warning when the terms do not show the nesting");

		// The same rows, another response under the same name.
		stats::Model other = large;
		for (intptr_t i = 0; i < other.y.size(); i++) other.y[i] *= 1000;
		r = stats::anova_compare({&small, &other});
		check(!r.same_data && r.pairs[0].status == LrtStatus::NotComparable && contains(r.warnings, "not the same values of the response"),
		      "the response in other units: not comparable");
	}

	// ── A6-F1: three Bayesian models, the best one in the middle of the list ─────────────────────────────────────────
	auto priors = stats::PriorSpec::default_spec();
	{
		auto analysis = Handle<Analysis>::make(nullptr, data);
		analysis->fit("y ~ z", "gaussian", nullptr, &priors);
		analysis->fit("y ~ x + (1 | g)", "gaussian", nullptr, &priors);
		analysis->fit("y ~ a", "gaussian", nullptr, &priors);
		std::vector<const stats::Model *> models;
		for (int i = 0; i < 3; i++) models.push_back(&analysis->model(i));
		auto r = stats::bayesian_compare(models);
		bool ok = r.pairs.size() == 3 && r.rows[0].original_index == 1;
		const int first[3] = {0, 0, 1}, second[3] = {1, 2, 2};
		for (size_t k = 0; ok && k < 3; k++)
		{
			auto &p = r.pairs[k];
			auto &ma = *models[first[k]], &mb = *models[second[k]];
			ok = r.rows[p.index_a].original_index == first[k] && r.rows[p.index_b].original_index == second[k]
			     && p.log_bf == ma.log_marginal - mb.log_marginal && p.delta_waic == ma.waic - mb.waic && p.delta_loo == ma.loo_ic - mb.loo_ic;
		}
		check(ok, "three Bayesian models: the pairs are in the order of the list, not of the criteria");

		AnalysisView view(analysis);
		const QString text = comparison_tab(view);
		check(text.contains(QRegularExpression("Model 1 vs Model 2 +-[0-9.]+ .*favors Model 2"))
		      && text.contains(QRegularExpression("Model 2 vs Model 3 +[0-9.]+ .*favors Model 2")),
		      "the Comparison tab: both Bayes factors of model 2 favour it");
		// WAIC and LOO without draws: mixed models since fix batch 25 (audit A6-F5), Gaussian models without random
		// effects since 2027-01-01. Their flagged observations take the place of Pareto k (see the Poisson model below).
		check(text.contains(QStringLiteral("Model 1: LOO-IC without draws:")) && text.contains(QStringLiteral("Model 2: LOO-IC without draws:"))
		      && !text.contains(QStringLiteral("Pareto k:")), "the Comparison tab: the flagged observations of each model without draws");
	}

	// ── External audit of 2026-12-26, 01: a model of counts among models of a continuous response ────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, data);
		analysis->fit("cnt ~ z", "poisson", nullptr, &priors);
		analysis->fit("cnt ~ z", "gaussian", nullptr, &priors);
		analysis->fit("cnt ~ z", "student", nullptr, &priors);
		std::vector<const stats::Model *> models;
		for (int i = 0; i < 3; i++) models.push_back(&analysis->model(i));
		auto r = stats::bayesian_compare(models);
		auto none = [](const stats::WaicPair &p) { return std::isnan(p.log_bf) && std::isnan(p.delta_waic) && std::isnan(p.delta_loo) && !p.same_scale; };
		check(r.pairs.size() == 3 && none(r.pairs[0]) && none(r.pairs[1]) && !none(r.pairs[2]) && !std::isnan(r.pairs[2].log_bf) && !r.same_scale(),
		      "Poisson, Gaussian, Student: only the last two are compared");
		check(r.rows[0].original_index == 0 && r.rows[1].original_index == 1 && r.rows[2].original_index == 2, "the three models are not ranked");
		check(contains(r.warnings, "Models 1 and 2, 1 and 3 have families for different kinds of responses"), "the warning names the two pairs");
		AnalysisView view(analysis);
		const QString text = comparison_tab(view);
		check(text.contains(QStringLiteral("Model 2 vs Model 3")) && !text.contains(QStringLiteral("Model 1 vs")),
		      "the Comparison tab: no difference and no Bayes factor with the Poisson model");
		check(text.contains(QStringLiteral("Model 1: Pareto k:")) && text.contains(QStringLiteral("Model 2: LOO-IC without draws:")),
		      "the Comparison tab: Pareto k of the model with draws, the flagged observations of the model without");
		const QStringList labels = {"Model 1", "Model 2", "Model 3"};
		// Heading, warning, cards, criteria without differences: no verdict.
		check(buildBayesianComparisonReport(models, labels, r).size() == 4, "the report has no verdict");
		models.erase(models.begin());
		check(buildBayesianComparisonReport(models, labels.mid(1), stats::bayesian_compare(models)).size() > 4, "the Gaussian and Student models: a verdict");

		// 08: a model without LOO-IC nor WAIC, and pointwise values that are missing.
		stats::Model missing = *models[0];
		missing.waic = missing.loo_ic = std::nan("");
		std::vector<const stats::Model *> with_missing = {&missing, models[1]};
		check(buildBayesianComparisonReport(with_missing, labels.mid(1), stats::bayesian_compare(with_missing)).size() == 4,
		      "a model without LOO-IC and WAIC: no verdict");
		stats::Model no_se = *models[0];
		no_se.elpd_i = no_se.elpd_loo_i = Array<double>();
		no_se.se_waic = no_se.se_loo = std::nan("");
		r = stats::bayesian_compare({&no_se, models[1]});
		check(std::isfinite(r.pairs[0].delta_loo) && std::isnan(r.pairs[0].se_loo_diff) && std::isnan(r.pairs[0].se_diff),
		      "a model without the SE of its criteria: the SE of the difference is not 0");
		// The Monte Carlo error of LOO-IC: a note where it is not negligible beside the SE of the difference.
		stats::Model noisy = *models[0];
		noisy.mcse_loo = 0.0;
		r = stats::bayesian_compare({&noisy, models[1]});
		check(!contains(r.notes, "The Monte Carlo error of the \u0394LOO-IC"), "no Monte Carlo error: no note");
		noisy.mcse_loo = 10.0 * std::max(r.pairs[0].se_loo_diff, 1.0);
		r = stats::bayesian_compare({&noisy, models[1]});
		check(contains(r.notes, "The Monte Carlo error of the \u0394LOO-IC of 1 vs 2 (SE "), "a large Monte Carlo error: a note");
		check(std::string(stats::format_loo_diagnostics(noisy).data()).find("Monte Carlo SE of LOO-IC: ") == 0, "and a line in the summary");
		stats::Model mixed = *models[0];
		mixed.pareto_k = Array<double>();
		mixed.loo_flagged = Array<double>(mixed.nobs, 0.0);
		check(std::string(stats::format_loo_diagnostics(mixed).data()).find("(good)") != std::string::npos, "no observation flagged: good");
		mixed.loo_ic = std::nan("");
		check(std::string(stats::format_loo_diagnostics(mixed).data()).find("(good)") == std::string::npos, "no LOO-IC: not good");
	}

	// ── A6-F3, F8: GAMs and different rows in the Comparison tab ─────────────────────────────────────────────────────
	{
		auto gams = Handle<Analysis>::make(nullptr, data);
		gams->fit("y ~ x");
		gams->fit("y ~ s(x)");
		AnalysisView view(gams);
		QString text = comparison_tab(view);
		// Fix batch 28: tested on their ML scores (compareML), after a refit by ML of the REML fit, whose EDF is then the
		// number of parameters shown (7.11 with the uncertainty of the smoothing parameter, as in mgcv: audit N10a).
		check(text.contains(QStringLiteral("Pairwise chi-square tests")) && text.contains(QStringLiteral("Chisq"))
		      && text.contains(QStringLiteral("ML score")) && text.contains(QStringLiteral("tested on their ML scores"))
		      && text.contains(QStringLiteral("refitted by ML for this comparison")) && text.contains(QStringLiteral("7.11")),
		      "GAMs: the test of ML scores, the scores, a note on the refit, the EDF of the ML fit as number of parameters");

		// The refit by ML: asked once, kept with the model, and not repeated.
		check(g_questions == 1 && g_messages.isEmpty(), "the view asks before it refits the GAM by ML");
		const auto *kept = gams->model(1).ml_refit.get();
		check(kept && !gams->model(0).ml_refit, "the ML fit is kept with the GAM, and the linear model is not refitted");
		const QString again = comparison_tab(view);
		check(g_questions == 0 && again == text && gams->model(1).ml_refit.get() == kept, "compared again: no question and no refit");
		emit Theme::instance().themeChanged();
		check(gams->model(1).ml_refit.get() == kept && view.findChild<QPlainTextEdit *>(QStringLiteral("comparisonText"))->toPlainText() == text,
		      "the theme changes: the comparison is drawn again without a refit");
		gams->refit(1);
		check(!gams->model(1).ml_refit, "a GAM that is refitted loses its ML fit");
		emit Theme::instance().themeChanged();
		check(!gams->model(1).ml_refit && view.findChild<QPlainTextEdit *>(QStringLiteral("comparisonText"))->toPlainText().isEmpty(),
		      "the theme changes after that: the comparison is cleared rather than refitted");
		check(comparison_tab(view, false).isEmpty() && g_questions == 1 && !gams->model(1).ml_refit, "the user declines: no comparison, no refit");

		// Mixed models: refitted only if their fixed effects differ.
		auto mixed = Handle<Analysis>::make(nullptr, data);
		mixed->fit("y ~ z + (1 | g)");
		mixed->fit("y ~ 1 + (1 | g)");
		AnalysisView view_mixed(mixed);
		check(comparison_tab(view_mixed).contains(QStringLiteral("refitted by maximum likelihood")) && g_questions == 1
		      && mixed->model(0).ml_refit && mixed->model(1).ml_refit, "REML mixed models with different fixed effects: one question for both");
		auto same_fixed = Handle<Analysis>::make(nullptr, data);
		same_fixed->fit("y ~ z1 + (1 | g)");
		same_fixed->fit("y ~ z1 + (1 + z1 | g)");
		AnalysisView view_same(same_fixed);
		check(comparison_tab(view_same).contains(QStringLiteral("compared by their REML criteria")) && g_questions == 0,
		      "REML mixed models with the same fixed effects: no question");

		// Loaded from a saved analysis, a GAM cannot be refitted: a message, where the error ended the application. A mixed
		// model can be: its design is built again from the data table.
		for (auto &saved : {gams, mixed})
		{
			QTemporaryDir tmp;
			const QString path = QDir(tmp.path()).filePath(QStringLiteral("refit.phon-analysis"));
			saved->write_recovery_copy(String(path.toUtf8().constData()));
			auto loaded = Handle<Analysis>::make(nullptr, String(path.toUtf8().constData()));
			loaded->open();
			AnalysisView view_loaded(loaded);
			const QString loaded_text = comparison_tab(view_loaded);
			if (saved.get() == gams.get())
				check(loaded_text.isEmpty() && g_questions == 0 && g_messages.size() == 1
				      && g_messages.first().contains(QStringLiteral("cannot be refitted by ML")), "a REML GAM loaded from a saved analysis: a message asks for an ML fit");
			else
				check(g_questions == 1 && g_messages.isEmpty() && loaded_text == comparison_tab(view_mixed),
				      "REML mixed models loaded from a saved analysis: refitted, the same comparison as before the save");
		}

		auto rows = Handle<Analysis>::make(nullptr, data);
		rows->fit("y ~ z1");
		rows->fit("y ~ z1 + w1");
		AnalysisView view2(rows);
		text = comparison_tab(view2);
		check(text.contains(QStringLiteral("not fitted to the same observations")) && text.contains(QStringLiteral("AIC")) && !text.contains(QStringLiteral("Chisq")),
		      "different rows: the criteria and a warning, no test");

		auto bayes = Handle<Analysis>::make(nullptr, data);
		bayes->fit("y ~ z1", "gaussian", nullptr, &priors);
		bayes->fit("y ~ w1", "gaussian", nullptr, &priors);
		AnalysisView view3(bayes);
		text = comparison_tab(view3);
		check(text.contains(QStringLiteral("not fitted to the same observations")) && text.contains(QStringLiteral("WAIC"))
		      && !text.contains(QStringLiteral("log BF")) && !text.contains(QStringLiteral("Pairwise")), "different rows, Bayesian: no difference, no Bayes factor");
	}

	// ── Save and reload ──────────────────────────────────────────────────────────────────────────────────────────────
	{
		QTemporaryDir tmp;
		auto analysis = Handle<Analysis>::make(nullptr, data);
		const char *formulas[4] = {"y ~ x", "y ~ s(x) + s(g, bs=re)", "y ~ z1 + (1 | g)", "y ~ s(x)"};
		for (auto f : formulas) analysis->fit(f, "gaussian", nullptr, &priors);
		analysis->fit("y ~ x");
		analysis->fit("y ~ s(x)");
		analysis->fit("cnt ~ x", "poisson", nullptr, &priors);   // LOO from draws, with Pareto k
		const QString path = QDir(tmp.path()).filePath(QStringLiteral("comparison.phon-analysis"));
		analysis->write_recovery_copy(String(path.toUtf8().constData()));
		auto reload = [&](const QString &p) {
			auto out = Handle<Analysis>::make(nullptr, String(p.toUtf8().constData()));
			try
			{
				out->open();
			}
			catch (std::exception &e)
			{
				check(false, std::string("reload fails: ") + e.what());
			}
			return out;
		};
		auto reloaded = reload(path);
		check(reloaded->model_count() == 7, "the analysis is reloaded with its seven models");
		if (reloaded->model_count() != 7) return 1;
		for (int i = 0; i < 7; i++)
		{
			auto &a = analysis->model(i), &b = reloaded->model(i);
			const bool bayesian = i < 4 || i == 6;
			bool ok = same(a.p_waic_i, b.p_waic_i) && same(a.pareto_k, b.pareto_k) && a.source_row_count == b.source_row_count
			          && a.flat_directions() == b.flat_directions() && a.criterion_parameters() == b.criterion_parameters()
			          && (a.pareto_k_threshold == b.pareto_k_threshold || (std::isnan(a.pareto_k_threshold) && std::isnan(b.pareto_k_threshold)));
			check(ok && b.source_row_count == 240 && b.flat_directions() == (i == 1 || i == 3 || i == 5 ? 1 : 0) && b.p_waic_i.size() == (bayesian ? b.nobs : 0)
			      && b.pareto_k.empty() == (i != 6),
			      std::string(a.formula.data()) + (bayesian ? " (Bayesian)" : "") + ": the new fields after reload = before");
		}
		// The text of a comparison, or the error it raises.
		auto text = [](Analysis &an, int i, int j) -> std::string {
			try { return stats::format_comparison_text(an.model(i), an.model(j)).data(); }
			catch (std::exception &e) { return std::string("error: ") + e.what(); }
		};
		bool ok = true;
		const int pairs[3][2] = {{0, 1}, {1, 3}, {0, 2}};
		for (auto &p : pairs) ok = ok && text(*analysis, p[0], p[1]) == text(*reloaded, p[0], p[1]);
		check(ok, "the comparisons of the reloaded models are those of the models as fitted");
		// A GAM fitted by REML is refitted by ML for a comparison (fix batch 28); reloaded, it cannot be (its penalties are
		// not saved): an error that asks for an ML fit.
		check(text(*analysis, 4, 5).find("Chi-sq") != std::string::npos, "a REML GAM fitted in this session is refitted and tested");
		check(text(*reloaded, 4, 5).find("error: Model 2 selected its smoothing parameters by REML") == 0
		      && text(*reloaded, 4, 5).find("fit_method = \"ML\"") != std::string::npos, "a reloaded REML GAM: an error that asks for ML");
		check(text(*reloaded, 0, 1).find("have no Bayes factor") != std::string::npos, "reloaded: no Bayes factor between a line and a GAM");
		check(text(*reloaded, 1, 3).find("Log Bayes factor") != std::string::npos, "reloaded: a Bayes factor between GAMs with the same smooth");
		check(text(*reloaded, 0, 2).find("error: The models were not fitted to the same observations") == 0, "reloaded: different rows are an error");
		auto refitted = stats::bayesian_compare({&analysis->model(0), &reloaded->model(0)});
		check(refitted.comparable() && refitted.pairs[0].delta_loo == 0, "a model as fitted and the same one reloaded can be compared");

		// A file written before these fields.
		QFile in(path);
		check(in.open(QIODevice::ReadOnly), "the file is read");
		QString xml = QString::fromUtf8(in.readAll());
		for (auto tag : {"PWaicI", "ParetoKThreshold", "SourceRowCount", "FreeDim"})
		{
			const qsizetype before = xml.size();
			xml.remove(QRegularExpression(QStringLiteral("<%1( [^>]*)?>[^<]*</%1>").arg(QLatin1String(tag))));
			check(xml.size() < before, std::string("<") + tag + "> was in the file");
		}
		const QString old_path = QDir(tmp.path()).filePath(QStringLiteral("old.phon-analysis"));
		QFile out(old_path);
		check(out.open(QIODevice::WriteOnly) && out.write(xml.toUtf8()) > 0, "a file without them is written");
		out.close();
		auto old = reload(old_path);
		check(old->model_count() == 7, "the file without them is reloaded");
		if (old->model_count() == 7)
		{
			auto &m = old->model(6);
			check(std::isnan(m.loo_ic) && m.pareto_k.empty() && m.elpd_loo_i.empty() && m.waic == analysis->model(6).waic,
			      "its LOO-IC and Pareto k are dropped, its WAIC is kept");
			check(std::isfinite(old->model(0).loo_ic) && old->model(0).loo_ic == analysis->model(0).loo_ic, "a LOO-IC without draws is kept");
			check(text(*old, 0, 1).find("have no Bayes factor") != std::string::npos && text(*old, 1, 3).find("Log Bayes factor") != std::string::npos,
			      "its models are compared: Bayes factors as above");
			check(text(*old, 0, 2).find("error: The models were not fitted to the same observations") == 0, "its models with different rows are refused");
			check(text(*old, 4, 5).find("error: Model 2 selected its smoothing parameters by REML") == 0,
			      "its frequentist GAM fitted by REML cannot be refitted by ML for a comparison");
		}
	}

	// ── The warning about priors that do not suit the data, saved and reloaded ────────────────────────────────────────
	{
		auto contours = open("prior_defaults/polynomial.tsv");
		stats::PriorSpec narrow;   // as set_fixed(prior, 0, 1) and set_fixed(prior, "Intercept", 0, 1) in a script
		narrow.fixed_effects = stats::NormalPrior{0.0, 1.0};
		narrow.fixed_auto = false;
		narrow.coefficient_priors[String("Intercept")] = stats::NormalPrior{0.0, 1.0};
		auto analysis = Handle<Analysis>::make(nullptr, contours);
		analysis->fit("y3 ~ t + t2 + t3", "gaussian", nullptr, &priors);      // powers that are not centered
		analysis->fit("y3 ~ t", "gaussian", nullptr, &narrow);                // priors on the wrong scale
		analysis->fit("y3 ~ c + c2 + c3", "gaussian", nullptr, &priors);      // no warning
		check(contains({analysis->model(0).prior_warning}, "t, t2 and t3") && contains({analysis->model(1).prior_warning}, "exceeds")
		      && analysis->model(2).prior_warning.empty(), "the warnings about the priors");
		QTemporaryDir tmp;
		const QString path = QDir(tmp.path()).filePath(QStringLiteral("priors.phon-analysis"));
		analysis->write_recovery_copy(String(path.toUtf8().constData()));
		auto reloaded = Handle<Analysis>::make(nullptr, String(path.toUtf8().constData()));
		try { reloaded->open(); }
		catch (std::exception &e) { check(false, std::string("reload fails: ") + e.what()); }
		check(reloaded->model_count() == 3, "the analysis with warnings about the priors is reloaded");
		for (int i = 0; i < 3 && reloaded->model_count() == 3; i++)
		{
			const auto &before = analysis->model(i), &after = reloaded->model(i);
			const std::string what = "model " + std::to_string(i + 1);
			check(after.prior_warning == before.prior_warning, what + ": the same warning about the priors after a reload");
			auto blocks = buildModelReport(after, QStringLiteral("Model"), ModelReportOptions());
			int banners = 0;
			for (auto &block : blocks) banners += dynamic_cast<BannerBlock *>(block.get()) != nullptr;
			check(banners == (before.prior_warning.empty() ? 0 : 1), what + ": the banner in the report of the reloaded model");
			if (argc > 2)   // images of the report, to look at
			{
				ReportView report;
				report.resize(900, 700);
				report.setBlocks(std::move(blocks));
				saveFigure(QDir(QString::fromLocal8Bit(argv[2])).filePath(QStringLiteral("priors%1.png").arg(i + 1)), report.figure());
			}
		}
		AnalysisView view(reloaded);
		bool shown = false;
		for (auto *t : view.findChildren<QPlainTextEdit *>())
			shown = shown || t->toPlainText().contains(QStringLiteral("The default priors pull the coefficients of t, t2 and t3"));
		check(shown, "the text summary of the reloaded model shows the warning");
	}

	// ── Fix batch 28: GAMs fitted by ML, saved and reloaded ──────────────────────────────────────────────────────────
	{
		QTemporaryDir tmp;
		auto analysis = Handle<Analysis>::make(nullptr, data);
		stats::FitOptions ml;
		ml.method = stats::Method::ML;
		analysis->fit("y ~ x", "gaussian", nullptr, nullptr, 200, &ml);
		analysis->fit("y ~ s(x)", "gaussian", nullptr, nullptr, 200, &ml);
		analysis->fit("y ~ s(x) + s(g, bs=re)", "gaussian", nullptr, nullptr, 200, &ml);
		analysis->fit("y ~ s(x)", "gaussian", nullptr, nullptr, 200, nullptr);   // REML, the default
		check(analysis->model(1).smoothing_by_ml() && std::string(analysis->model(1).fit_method_name()) == "ML"
		      && std::string(analysis->model(1).estimation_label()).find("smoothing parameters by ML") != std::string::npos,
		      "an ML fit: fit_method ML and the estimation line");
		{
			// A GAM saved by a version up to 1.0.0, whose AIC does not have the correction of the EDF (audit N10a).
			auto raw = [](const stats::Model &m) {
				stats::Model old = m;
				double k = (double) m.nfixed + 1.0;
				for (intptr_t i = 0; i < m.smooth_terms.size(); i++) k += m.smooth_terms[i].edf;
				old.aic = -2.0 * m.loglik + 2.0 * k;
				old.bic = -2.0 * m.loglik + std::log((double) m.nobs) * k;
				return old;
			};
			const stats::Model &m1 = analysis->model(1), &m2 = analysis->model(2);
			const stats::Model o1 = raw(m1), o2 = raw(m2);
			auto warned = [](const stats::Model &a, const stats::Model &b, const char *what) {
				return std::string(stats::format_comparison_text(a, b).data()).find(what) != std::string::npos;
			};
			check(m1.aic > o1.aic && m2.aic > o2.aic, "the AIC of a GAM counts the uncertainty of the smoothing parameters");
			check(warned(o1, m2, "Model 1 was fitted by an earlier version") && warned(m1, o2, "Model 2 was fitted by an earlier version"),
			      "a GAM of an earlier version next to a new one: a warning");
			check(!warned(m1, m2, "earlier version") && !warned(o1, o2, "earlier version"), "two GAMs of the same version: none");
		}
		const QString path = QDir(tmp.path()).filePath(QStringLiteral("ml.phon-analysis"));
		analysis->write_recovery_copy(String(path.toUtf8().constData()));
		auto reloaded = Handle<Analysis>::make(nullptr, String(path.toUtf8().constData()));
		try { reloaded->open(); } catch (std::exception &e) { check(false, std::string("reload fails: ") + e.what()); }
		check(reloaded->model_count() == 4, "the analysis of ML fits is reloaded with its four models");
		if (reloaded->model_count() == 4)
		{
			for (int i = 1; i < 4; i++)
			{
				auto &a = analysis->model(i), &b = reloaded->model(i);
				check(a.method == b.method && a.smoothing_score == b.smoothing_score && same(a.beta, b.beta)
				      && same(a.smooth_log_lambda, b.smooth_log_lambda),
				      std::string(a.formula.data()) + " (" + a.fit_method_name() + "): method, score, coefficients and smoothing parameters after reload");
			}
			check(reloaded->model(1).smoothing_by_ml() && !reloaded->model(3).smoothing_by_ml() && !reloaded->model(3).smoothing_by_gcv(),
			      "reloaded: ML and REML fits keep their criterion");
			auto text = [](Analysis &an, int i, int j) -> std::string {
				try { return stats::format_comparison_text(an.model(i), an.model(j)).data(); }
				catch (std::exception &e) { return std::string("error: ") + e.what(); }
			};
			const std::string before = text(*analysis, 1, 2), after = text(*reloaded, 1, 2);
			check(before == after && after.find("Chi-sq") != std::string::npos && after.find("ML score") != std::string::npos,
			      "reloaded ML fits are tested on their ML scores as before the save");
			check(text(*analysis, 0, 1) == text(*reloaded, 0, 1) && text(*reloaded, 0, 1).find("Chi-sq") != std::string::npos,
			      "a linear model and a reloaded ML GAM: the same test");
			// The REML fit of y ~ s(x) refitted by ML in this session gives the test of the ML fit.
			const std::string refit = text(*analysis, 0, 3), direct = text(*analysis, 0, 1);
			auto stat = [](const std::string &t) { auto k = t.find("2 vs 1"); return k == std::string::npos ? std::string() : t.substr(k, 60); };
			check(!stat(direct).empty() && stat(refit) == stat(direct), "the REML fit refitted by ML: the same statistic as the ML fit");
			// A GAM saved by an earlier version without FitMethod was fitted by GCV.
			QFile in(path);
			check(in.open(QIODevice::ReadOnly), "the file is read");
			QString xml = QString::fromUtf8(in.readAll());
			check(xml.contains(QStringLiteral("<FitMethod>ML</FitMethod>")) && xml.contains(QStringLiteral("<SmoothingScore>")),
			      "the file has FitMethod ML and the smoothing score");
			xml.remove(QRegularExpression(QStringLiteral("<FitMethod>[^<]*</FitMethod>")));
			const QString old_path = QDir(tmp.path()).filePath(QStringLiteral("old.phon-analysis"));
			QFile out(old_path);
			check(out.open(QIODevice::WriteOnly) && out.write(xml.toUtf8()) > 0, "a file without FitMethod is written");
			out.close();
			auto old = Handle<Analysis>::make(nullptr, String(old_path.toUtf8().constData()));
			try { old->open(); } catch (std::exception &e) { check(false, std::string("reload fails: ") + e.what()); }
			check(old->model_count() == 4 && old->model(1).smoothing_by_gcv() && old->model(3).smoothing_by_gcv()
			      && !old->model(0).smoothing_by_gcv(), "a GAM without FitMethod reads as GCV (as before)");
		}
	}

	// ── Mixed models fitted by quadrature of the likelihood: comparison, save, reload and refit ─────────────────────
	{
		QTemporaryDir tmp;
		auto binary = open("quadrature/bin_regular.tsv");
		auto analysis = Handle<Analysis>::make(nullptr, binary);
		stats::FitOptions nodes;
		nodes.quadrature = 25;
		analysis->fit("y ~ 1 + (1 | sp)", "binomial", nullptr, nullptr, 200, nullptr);   // the Laplace approximation
		analysis->fit("y ~ x + (1 | sp)", "binomial", nullptr, nullptr, 200, &nodes);
		analysis->fit("y ~ 1 + (1 | sp)", "binomial", nullptr, nullptr, 200, &nodes);
		const stats::Model &q = analysis->model(1);
		check(q.quadrature == 25 && analysis->model(0).quadrature == 0 && std::isfinite(q.quadrature_error)
		      && std::isfinite(q.quadrature_shift), "a fit by quadrature: its nodes and the check of the rule");
		// A fit by the Laplace approximation is checked against quadrature too (here 0.3 standard error: no warning).
		check(std::isfinite(analysis->model(0).quadrature_error) && analysis->model(0).quadrature_shift > 0.05
		      && analysis->model(0).quadrature_shift < 0.5 && analysis->model(0).fit_warning.empty(),
		      "a fit by the Laplace approximation: the check against quadrature");
		check(std::string(q.estimation_label()) == "Frequentist (maximum likelihood, adaptive quadrature)", "a fit by quadrature: the estimation line");
		auto text = [](Analysis &an, int i, int j) -> std::string {
			try { return stats::format_comparison_text(an.model(i), an.model(j)).data(); }
			catch (std::exception &e) { return std::string("error: ") + e.what(); }
		};
		check(text(*analysis, 0, 1).find("different approximations of the likelihood") != std::string::npos
		      && text(*analysis, 0, 1).find("Chi-sq") == std::string::npos, "the Laplace approximation against quadrature: no test");
		check(text(*analysis, 2, 1).find("Chi-sq") != std::string::npos
		      && text(*analysis, 2, 1).find("different approximations") == std::string::npos, "two fits by quadrature: a test");
		{
			// Their criteria are not ranked either: the Laplace value of a log-likelihood is not that of the rule.
			auto mixed = stats::anova_compare({&analysis->model(0), &analysis->model(1)});
			auto rules = stats::anova_compare({&analysis->model(2), &analysis->model(1)});
			check(mixed.pairs.size() == 1 && !mixed.pairs[0].same_scale && mixed.pairs[0].status == stats::LrtStatus::DifferentQuadrature,
			      "the Laplace approximation against quadrature: criteria on different scales");
			check(rules.pairs.size() == 1 && rules.pairs[0].same_scale && rules.pairs[0].status == stats::LrtStatus::Tested,
			      "two fits by quadrature: criteria on the same scale");
		}
		const QString path = QDir(tmp.path()).filePath(QStringLiteral("quadrature.phon-analysis"));
		analysis->write_recovery_copy(String(path.toUtf8().constData()));
		QFile in(path);
		check(in.open(QIODevice::ReadOnly) && QString::fromUtf8(in.readAll()).contains(QStringLiteral("<Quadrature>25</Quadrature>")),
		      "the file has the number of nodes");
		auto reloaded = Handle<Analysis>::make(nullptr, String(path.toUtf8().constData()));
		try { reloaded->open(); } catch (std::exception &e) { check(false, std::string("reload fails: ") + e.what()); }
		check(reloaded->model_count() == 3, "the analysis of fits by quadrature is reloaded with its three models");
		if (reloaded->model_count() == 3)
		{
			const stats::Model &r = reloaded->model(1);
			check(r.quadrature == 25 && reloaded->model(0).quadrature == 0 && r.quadrature_error == q.quadrature_error
			      && r.quadrature_shift == q.quadrature_shift && r.loglik == q.loglik && same(r.beta, q.beta)
			      && reloaded->model(0).quadrature_error == analysis->model(0).quadrature_error
			      && reloaded->model(0).quadrature_shift == analysis->model(0).quadrature_shift,
			      "reloaded: the nodes, the check of the rule, the log-likelihood and the coefficients");
			check(text(*reloaded, 0, 1) == text(*analysis, 0, 1) && text(*reloaded, 2, 1) == text(*analysis, 2, 1),
			      "reloaded: the comparisons are those of the models as fitted");
		}
		// A refit keeps the number of nodes (the Laplace fit of this model has another log-likelihood).
		const double loglik = q.loglik, laplace = [&] {
			auto other = Handle<Analysis>::make(nullptr, binary);
			other->fit("y ~ x + (1 | sp)", "binomial", nullptr, nullptr, 200, nullptr);
			return other->model(0).loglik;
		}();
		try { analysis->refit(1); } catch (std::exception &e) { check(false, std::string("refit fails: ") + e.what()); }
		check(analysis->model(1).quadrature == 25 && std::abs(analysis->model(1).loglik - loglik) < 1e-8
		      && std::abs(laplace - loglik) > 1e-3, "a refit keeps the quadrature and its number of nodes");

		// The row "Quadrature nodes" of the fitting options: enabled for frequentist binomial, Poisson and negative
		// binomial models with a random term and no smooth; elsewhere greyed out and back to "None (Laplace)".
		AnalysisView view(analysis);
		auto *formula = view.findChild<QLineEdit *>(QStringLiteral("fitFormula"));
		auto *family = view.findChild<QComboBox *>(QStringLiteral("fitFamily"));
		auto *estimation = view.findChild<QComboBox *>(QStringLiteral("fitEstimation"));
		auto *spin = view.findChild<QSpinBox *>(QStringLiteral("fitQuadrature"));
		check(formula && family && estimation && spin, "the view has the row of the quadrature nodes");
		if (formula && family && estimation && spin)
		{
			auto choose = [](QComboBox *box, const char *value) { box->setCurrentIndex(box->findData(QString::fromLatin1(value))); };
			choose(estimation, "frequentist");
			choose(family, "binomial");
			formula->setText(QStringLiteral("y ~ x + (1 | sp)"));
			check(spin->isEnabled() && spin->minimum() == 1 && spin->maximum() == 101, "binomial mixed model: the row is enabled, 1 to 101 nodes");
			spin->setValue(25);
			choose(family, "gaussian");
			check(!spin->isEnabled() && spin->value() == 1, "Gaussian mixed model: greyed out, back to the Laplace approximation");
			for (const char *name : {"poisson", "negbin"})
			{
				choose(family, name);
				check(spin->isEnabled(), std::string(name) + " mixed model: the row is enabled");
			}
			spin->setValue(25);
			choose(estimation, "bayesian");
			check(!spin->isEnabled() && spin->value() == 1, "Bayesian estimation: greyed out");
			choose(estimation, "frequentist");
			check(spin->isEnabled(), "frequentist estimation again: enabled");
			formula->setText(QStringLiteral("y ~ x"));
			check(!spin->isEnabled(), "no random term: greyed out");
			formula->setText(QStringLiteral("y ~ s(x) + (1 | sp)"));
			check(!spin->isEnabled(), "a smooth term: greyed out");

			// The Fit button passes the number of nodes to the fit; back on "None (Laplace)", it passes nothing.
			auto *fit = view.findChild<QPushButton *>(QStringLiteral("fitButton"));
			check(fit != nullptr, "the Fit button is found");
			if (fit)
			{
				QTimer watch;   // a message box would wait for an answer: close it, and the checks below fail
				watch.setInterval(50);
				QObject::connect(&watch, &QTimer::timeout, [&]() {
					if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->reject();
				});
				watch.start();
				choose(family, "binomial");
				formula->setText(QStringLiteral("y ~ x + (1 | sp)"));
				spin->setValue(25);
				const int before = analysis->model_count();
				fit->click();
				check(analysis->model_count() == before + 1 && analysis->model(before).quadrature == 25
				      && std::abs(analysis->model(before).loglik - loglik) < 1e-8,
				      "Fit with 25 nodes: the model is fitted by quadrature");
				spin->setValue(1);
				fit->click();
				check(analysis->model_count() == before + 2 && analysis->model(before + 1).quadrature == 0
				      && std::abs(analysis->model(before + 1).loglik - laplace) < 1e-8,
				      "Fit with \"None (Laplace)\": the Laplace approximation");
				watch.stop();
			}
		}
	}

	std::printf("\n%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
