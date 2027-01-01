/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 24/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the contrasts of the factors of an analysis (treatment or sum). Runs offscreen on                  *
 * test/data/sum_contrasts.csv; test/data is given as the first argument.                                              *
 *                                                                                                                     *
 *  - The models fitted by an analysis have the contrasts of its factors, and those fitted earlier keep theirs.        *
 *  - A save and reload keeps the contrasts of the analysis and of each model: same names, coefficients, marginal means*
 *    and predictions (fixed effects and random slopes). Without sum contrasts, the file says nothing of them, and a   *
 *    file without them opens with treatment contrasts.                                                                *
 *  - The summary states the contrasts, and the script copied from the Effects tab fits the same model.                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/model_report.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/helpers.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-110s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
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
	auto data = open("sum_contrasts.csv");
	const String slopes("y ~ vowel * context + (1 + vowel | speaker)");
	auto analysis = Handle<Analysis>::make(nullptr, data);
	analysis->fit(slopes);                                   // 0: treatment contrasts
	analysis->set_sum_contrasts("vowel", true);
	check(analysis->sum_contrasts("vowel") && !analysis->sum_contrasts("context"), "sum contrasts are set for one factor");
	analysis->fit(slopes);                                   // 1: vowel
	analysis->set_sum_contrasts("context", true);
	analysis->fit(slopes);                                   // 2: both
	stats::PriorSpec priors;
	analysis->fit("y ~ vowel * context", "gaussian", nullptr, &priors);   // 3: both, Bayesian
	analysis->set_reference_level("vowel", "u");
	analysis->fit("y ~ vowel + (1 + context | speaker)");    // 4: a factor of a random slope alone, another reference level
	analysis->clear_reference_level("vowel");
	analysis->fit("y ~ vowel + s(x)");                       // 5: a model with a smooth term, which has no factor "context"
	analysis->set_sum_contrasts("context", false);

	auto name = [](const stats::Model &m, int i) { return std::string(m.coef_names[i].data(), (size_t) m.coef_names[i].size()); };
	check(name(analysis->model(0), 1) == "vowel[i]" && name(analysis->model(0), 3) == "context[labial]", "treatment contrasts: vowel[i], context[labial]");
	check(name(analysis->model(1), 1) == "vowel[i-mean]" && name(analysis->model(1), 3) == "context[labial]", "vowel only: vowel[i-mean], context[labial]");
	check(name(analysis->model(2), 1) == "vowel[i-mean]" && name(analysis->model(2), 3) == "context[labial-mean]", "both: vowel[i-mean], context[labial-mean]");
	check(name(analysis->model(4), 1) == "vowel[a-mean]", "reference level u: vowel[a-mean]");

	// The marginal means of vowel and the predictions with the random effects.
	auto results = [](const stats::Model &m) {
		std::vector<double> out;
		auto means = stats::emmeans(m, "vowel");
		for (intptr_t i = 0; i < means.emmean_link.size(); i++) { out.push_back(means.emmean_link[i]); out.push_back(means.se_link[i]); }
		auto p = stats::predict_at_training(m, stats::PredictOptions());
		check(p.ok, "predictions of " + std::string(m.formula.data()));
		for (intptr_t i = 0; i < p.fit.size(); i++) { out.push_back(p.fit[i]); out.push_back(p.se_fit[i]); }
		return out;
	};
	auto close = [](const std::vector<double> &a, const std::vector<double> &b, double tol) {
		if (a.size() != b.size() || a.empty()) return false;
		for (size_t i = 0; i < a.size(); i++) if (std::abs(a[i] - b[i]) > tol * std::max(1.0, std::abs(b[i]))) return false;
		return true;
	};
	check(close(results(analysis->model(1)), results(analysis->model(0)), 1e-4) && close(results(analysis->model(2)), results(analysis->model(0)), 1e-4),
	      "the marginal means and predictions do not depend on the contrasts");

	// ── Save and reload ──────────────────────────────────────────────────────────────────────────────────────────────
	QTemporaryDir tmp;
	auto file = [&](const char *n) { return QDir(tmp.path()).filePath(QString::fromLatin1(n)); };
	auto save = [&](Analysis &an, const QString &p) {
		an.write_recovery_copy(String(p.toUtf8().constData()));
		QFile in(p);
		return in.open(QIODevice::ReadOnly) ? QString::fromUtf8(in.readAll()) : QString();
	};
	auto reload = [&](const QString &p) {
		auto out = Handle<Analysis>::make(nullptr, String(p.toUtf8().constData()));
		try { out->open(); } catch (std::exception &e) { check(false, std::string("reload fails: ") + e.what()); }
		return out;
	};
	const QString xml = save(*analysis, file("sum.phon-analysis"));
	auto reloaded = reload(file("sum.phon-analysis"));
	check(reloaded->model_count() == 6, "the analysis is reloaded with its six models");
	if (reloaded->model_count() != 6) return 1;
	check(reloaded->sum_contrasts("vowel") && !reloaded->sum_contrasts("context"), "the contrasts of the analysis are reloaded");
	for (int i = 0; i < 6; i++)
	{
		auto &a = analysis->model(i), &b = reloaded->model(i);
		bool ok = a.coef_names.size() == b.coef_names.size() && a.variable_info.size() == b.variable_info.size();
		for (intptr_t k = 0; ok && k < a.coef_names.size(); k++) ok = a.coef_names[k] == b.coef_names[k];
		for (intptr_t k = 0; ok && k < a.variable_info.size(); k++) ok = a.variable_info[k].sum_contrasts == b.variable_info[k].sum_contrasts;
		ok = ok && a.random_variable_info.size() == b.random_variable_info.size();
		for (intptr_t k = 0; ok && k < a.random_variable_info.size(); k++) ok = a.random_variable_info[k].sum_contrasts == b.random_variable_info[k].sum_contrasts;
		check(ok && stats::sum_contrast_note(a) == stats::sum_contrast_note(b), "model " + std::to_string(i + 1) + ": same coefficients and contrasts after reload");
		check(close(results(b), results(a), 1e-12), "model " + std::to_string(i + 1) + ": same marginal means and predictions after reload");
	}

	// A file written before the contrasts.
	auto plain = Handle<Analysis>::make(nullptr, data);
	plain->fit(slopes);
	check(!save(*plain, file("plain.phon-analysis")).contains(QStringLiteral("Contrasts")), "without sum contrasts, the file does not mention them");
	auto old = reload(file("plain.phon-analysis"));
	check(!old->sum_contrasts("vowel") && old->model_count() == 1 && !old->model(0).variable_info[0].sum_contrasts
	      && close(results(old->model(0)), results(plain->model(0)), 1e-12), "a file without them opens with treatment contrasts");
	check(xml.contains(QStringLiteral("<Contrasts>")), "with sum contrasts, the file has them");

	// The version of the application is written in the file, and read back; a file without it (written before version
	// 1.0) still opens.
	const QString version = QString::fromStdString(utils::get_version());
	check(xml.contains(QStringLiteral("class=\"Analysis\" version=\"%1\"").arg(version)), "the file states the version that wrote it");
	check(QString::fromUtf8(reloaded->file_version().data()) == version, "the version is read back");
	{
		QString stripped = xml;
		stripped.remove(QStringLiteral(" version=\"%1\"").arg(version));
		QFile out(file("unversioned.phon-analysis"));
		check(stripped != xml && out.open(QIODevice::WriteOnly) && out.write(stripped.toUtf8()) > 0, "a file without version is written");
		out.close();
		auto unversioned = reload(file("unversioned.phon-analysis"));
		check(unversioned->model_count() == 6 && unversioned->file_version().empty(), "a file without version opens, with an empty version");
	}

	// ── Summary and copied script ────────────────────────────────────────────────────────────────────────────────────
	AnalysisView view(analysis);
	auto summary = [&]() {
		for (auto *t : view.findChildren<QPlainTextEdit *>())
			if (t->toPlainText().contains(QStringLiteral("Fixed effects"))) return t->toPlainText();
		return QString();
	};
	ModelPlotSpec spec;
	spec.term = "vowel";
	spec.by = "context";
	for (int i = 0; i < 4; i++)
	{
		const std::string what = "model " + std::to_string(i + 1);
		check(view.setModelPlotSpec(i, spec).isEmpty(), what + ": effects of vowel");
		const QString text = summary(), script = view.plotScript(AnalysisView::Page::Effects);
		check(text.contains(QStringLiteral("Sum contrasts: vowel[l-mean]")) == (i > 0), what + ": the summary states the contrasts of vowel");
		check(text.contains(QStringLiteral("context[l-mean]")) == (i > 1), what + ": the summary states the contrasts of context");
		check(script.contains(QStringLiteral("contrasts = {")) == (i > 0) && script.contains(QStringLiteral("\"vowel\": \"sum\"")) == (i > 0)
		      && script.contains(QStringLiteral("\"context\": \"sum\"")) == (i > 1), what + ": the contrasts in the copied script");
		if (i == 3) check(script.contains(QStringLiteral("prior = Prior()")), what + ": the prior is an option too");
		if (argc > 2)   // images of the report, to look at
		{
			ReportView report;
			report.resize(900, 700);
			report.setBlocks(buildModelReport(analysis->model(i), QStringLiteral("Model %1").arg(i + 1), ModelReportOptions()));
			saveFigure(QDir(QString::fromLocal8Bit(argv[2])).filePath(QStringLiteral("report%1.png").arg(i + 1)), report.figure());
			std::printf("%s\n", script.toUtf8().constData());
		}
	}

	std::printf("\n%s\n", g_failures == 0 ? "All tests passed." : (std::to_string(g_failures) + " test(s) FAILED.").c_str());
	return g_failures == 0 ? 0 : 1;
}
