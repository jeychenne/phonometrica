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
 * Created: 17/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: ctest posterior_plots (fix batch 23, audit A6-F4). The plots of the posterior in the Diagnostics tab,      *
 * offscreen, on the data of test/statistics/bayesian/gen_reference_ppc.R (the replicates themselves are checked by    *
 * test_ppc.phon, the curves of the densities by test_posterior_density.phon):                                         *
 *   - the three presentations of the posterior predictive check are drawn, with their caption;                        *
 *   - the posterior densities are the curves of the engine (those of the coefficient table);                          *
 *   - an analysis saved and reloaded gives the same check, densities, medians and modes as before, for every kind of  *
 *     posterior;                                                                                                      *
 *   - a file without the parameters of the components (saved by an earlier version) opens; the check works for the    *
 *     models that do not need them and is refused with a message for the others. Without the posterior of the         *
 *     coefficients, the densities are normal curves, with a note.                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/posterior_predictive.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	std::fflush(stdout);
	if (!condition) g_failures++;
}

// The check of a model, or the message that refuses it.
static stats::PosteriorPredictiveResult run(const stats::Model &m, std::string &error)
{
	error.clear();
	try
	{
		stats::PosteriorPredictiveOptions opt;
		opt.keep_replicates = true;
		return stats::compute_posterior_predictive(m, opt);
	}
	catch (std::exception &e)
	{
		error = e.what();
		return {};
	}
}

static bool same(const stats::PosteriorPredictiveResult &a, const stats::PosteriorPredictiveResult &b)
{
	if (a.replicates.empty() || a.replicates != b.replicates || a.obs_density.y != b.obs_density.y
	    || a.rep_densities.size() != b.rep_densities.size() || a.discrete.size() != b.discrete.size())
		return false;
	for (size_t i = 0; i < a.rep_densities.size(); i++)
		if (a.rep_densities[i].y != b.rep_densities[i].y) return false;
	for (size_t i = 0; i < a.discrete.size(); i++)
		if (a.discrete[i].obs != b.discrete[i].obs || a.discrete[i].exp_lo != b.discrete[i].exp_lo
		    || a.discrete[i].exp_mean != b.discrete[i].exp_mean || a.discrete[i].exp_hi != b.discrete[i].exp_hi) return false;
	return true;
}

static bool same(const Array<double> &a, const Array<double> &b)
{
	if (a.size() != b.size()) return false;
	for (intptr_t i = 0; i < a.size(); i++)
		if (a[i] != b[i]) return false;
	return true;
}

// The widgets of the Diagnostics tab, and the posterior densities it draws for model i.
struct Diagnostics
{
	AnalysisView &view;
	QListWidget *models = nullptr;
	QComboBox *plot = nullptr;
	QLabel *note = nullptr;

	explicit Diagnostics(AnalysisView &v) : view(v)
	{
		for (auto *w : view.findChildren<QListWidget *>())
			if (w->property("modelList").toBool()) models = w;
		plot = view.findChild<QComboBox *>(QStringLiteral("diagnosticPlot"));
		note = view.findChild<QLabel *>(QStringLiteral("diagnosticMessage"));
	}

	bool found() const { return models && plot && note; }

	std::vector<PlotWidget::LineCurve> densities(int i)
	{
		models->setCurrentRow(i);
		plot->setCurrentIndex(plot->findText(QStringLiteral("Posterior Densities")));
		auto *w = view.modelPlotWidget(ModelPlotSpec::Kind::Posterior);
		return w ? w->lineCurves() : std::vector<PlotWidget::LineCurve>();
	}
};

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
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));

	auto *project = Project::get();
	Handle<DataTable> data;
	const String imported = project->import_file(filesystem::join(data_dir, "ppc/ppc.tsv"));
	for (auto &ds : project->get_datasets())
		if (ds->path() == imported) { ds->open(); data = Handle<DataTable>(ds.get()); }
	if (!data) { std::fprintf(stderr, "cannot open ppc.tsv\n"); return 2; }

	auto priors = stats::PriorSpec::default_spec();
	struct Case { const char *formula, *family; bool needs_components; };
	const std::vector<Case> cases = {
		{"gaussian ~ dur", "gaussian", true},
		{"binomial ~ dur + (1 | g)", "binomial", true},
		{"poisson ~ dur", "poisson", false},
		{"gaussian ~ durc + (1 + durc | g) + (1 | w)", "gaussian", true},
		{"poisson_s ~ s(x) + s(g, bs=re)", "poisson", true},
		{"gaussian_s ~ s(x) + s(x, g, bs=fs, k=4)", "gaussian", true},
		{"negbin ~ a", "negbin", true},
		{"beta_s ~ s(x)", "beta", true},
		{"student_s ~ s(x)", "student", true},
		{"binomial_s ~ s(x)", "binomial", false},
	};
	auto analysis = Handle<Analysis>::make(nullptr, data);
	for (auto &c : cases) analysis->fit(c.formula, c.family, nullptr, &priors);
	analysis->fit("gaussian ~ dur");   // a frequentist model
	check(analysis->model_count() == (int) cases.size() + 1, "the models are fitted");
	if (analysis->model_count() != (int) cases.size() + 1) return 1;

	// ── The plots ────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		AnalysisView view(analysis);
		Diagnostics tab(view);
		check(tab.found(), "the widgets of the Diagnostics tab are found");
		if (!tab.found()) return 1;
		auto *models = tab.models;
		auto *plot = tab.plot;
		auto *note = tab.note;
		for (int i : {0, 1, 2})
		{
			models->setCurrentRow(i);
			plot->setCurrentIndex(plot->findText(QStringLiteral("Posterior Predictive Check")));
			auto *widget = view.modelPlotWidget(ModelPlotSpec::Kind::PPC);
			check(widget && widget->hasData() && note->text().startsWith(QStringLiteral("200 posterior draws")),
			      std::string(cases[(size_t) i].formula) + ": the plot and its caption");
		}
		models->setCurrentRow((int) cases.size());
		check(plot->findText(QStringLiteral("Posterior Predictive Check")) < 0, "a frequentist model has no such plot");
		for (size_t i = 0; i < cases.size(); i++)
		{
			const auto curves = tab.densities((int) i);
			const auto &m = analysis->model((int) i);
			bool ok = (intptr_t) curves.size() == m.nfixed && note->text().isEmpty();
			for (intptr_t j = 0; ok && j < m.nfixed; j++)
			{
				const auto d = stats::coefficient_posterior_density(m, j);
				ok = curves[(size_t) j].x == d.x && curves[(size_t) j].y == d.y && !d.approximate && !d.x.empty();
			}
			check(ok, std::string(cases[i].formula) + ": the posterior densities are those of the engine");
		}
	}

	// ── Save and reload ──────────────────────────────────────────────────────────────────────────────────────────────
	QTemporaryDir tmp;
	const QString path = QDir(tmp.path()).filePath(QStringLiteral("ppc.phon-analysis"));
	analysis->write_recovery_copy(String(path.toUtf8().constData()));
	auto reload = [&](const QString &p) {
		auto out = Handle<Analysis>::make(nullptr, String(p.toUtf8().constData()));
		try { out->open(); }
		catch (std::exception &e) { check(false, std::string("reload fails: ") + e.what()); }
		return out;
	};
	auto reloaded = reload(path);
	check(reloaded->model_count() == analysis->model_count(), "the analysis is reloaded with its models");
	if (reloaded->model_count() != analysis->model_count()) return 1;
	std::string e1, e2;
	for (size_t i = 0; i < cases.size(); i++)
	{
		const auto a = run(analysis->model((int) i), e1), b = run(reloaded->model((int) i), e2);
		check(e1.empty() && e2.empty() && same(a, b), std::string(cases[i].formula) + ": the same replicates after a reload" + e1 + e2);
	}
	{
		AnalysisView before(analysis), after(reloaded);
		Diagnostics a(before), b(after);
		for (size_t i = 0; i < cases.size(); i++)
		{
			const auto c1 = a.densities((int) i), c2 = b.densities((int) i);
			bool ok = !c1.empty() && c1.size() == c2.size() && b.note->text().isEmpty();
			for (size_t j = 0; ok && j < c1.size(); j++) ok = c1[j].x == c2[j].x && c1[j].y == c2[j].y;
			const auto &m1 = analysis->model((int) i), &m2 = reloaded->model((int) i);
			check(ok && !m1.posterior_median.empty() && same(m1.posterior_median, m2.posterior_median) && same(m1.posterior_mode, m2.posterior_mode),
			      std::string(cases[i].formula) + ": the same densities, medians and modes after a reload");
		}
	}
	run(reloaded->model((int) cases.size()), e1);
	check(e1.find("only available for Bayesian models") != std::string::npos, "a frequentist model is refused");

	// ── A file of an earlier version ─────────────────────────────────────────────────────────────────────────────────
	QFile in(path);
	check(in.open(QIODevice::ReadOnly), "the file is read");
	QString xml = QString::fromUtf8(in.readAll());
	for (auto tag : {"HyperWeights", "Dispersion", "RandomChol", "LogLambda", "PosteriorMode", "PosteriorMedian"})
	{
		const qsizetype before = xml.size();
		xml.remove(QRegularExpression(QStringLiteral("<%1>[^<]*</%1>").arg(QLatin1String(tag))));
		check(xml.size() < before, std::string("<") + tag + "> was in the file");
	}
	const QString old_path = QDir(tmp.path()).filePath(QStringLiteral("old.phon-analysis"));
	QFile out(old_path);
	check(out.open(QIODevice::WriteOnly) && out.write(xml.toUtf8()) > 0, "a file without them is written");
	out.close();
	auto old = reload(old_path);
	check(old->model_count() == analysis->model_count(), "the file without them is reloaded");
	if (old->model_count() != analysis->model_count()) return 1;
	for (size_t i = 0; i < cases.size(); i++)
	{
		run(old->model((int) i), e1);
		check(cases[i].needs_components ? e1.find("need the model to be refitted") != std::string::npos : e1.empty(),
		      std::string(cases[i].formula) + (cases[i].needs_components ? ": refused, with a request to refit" : ": still available"));
		// The medians are computed again from the posterior.
		const auto &m1 = analysis->model((int) i), &m2 = old->model((int) i);
		bool ok = m1.posterior_median.size() == m2.posterior_median.size() && m2.posterior_mode.empty();
		for (intptr_t j = 0; ok && j < m1.nfixed; j++)
			ok = std::abs(m1.posterior_median[j] - m2.posterior_median[j]) < 1e-6 * m1.posterior_sd[j];
		check(ok, std::string(cases[i].formula) + ": its posterior medians");
	}

	// Without the posterior of the coefficients: normal curves, and a note.
	xml.replace(QRegularExpression(QStringLiteral("<Posterior>.*?</Posterior>"), QRegularExpression::DotMatchesEverythingOption), QString());
	const QString bare_path = QDir(tmp.path()).filePath(QStringLiteral("bare.phon-analysis"));
	QFile bare_file(bare_path);
	check(bare_file.open(QIODevice::WriteOnly) && bare_file.write(xml.toUtf8()) > 0, "a file without <Posterior> is written");
	bare_file.close();
	auto bare = reload(bare_path);
	{
		AnalysisView view(bare);
		Diagnostics tab(view);
		const auto curves = tab.densities(1);
		const auto &m = bare->model(1);
		bool ok = (intptr_t) curves.size() == m.nfixed && tab.note->text().startsWith(QStringLiteral("Normal curves"));
		for (intptr_t j = 0; ok && j < m.nfixed; j++)
		{
			const auto &c = curves[(size_t) j];
			const size_t mid = c.x.size() / 2;
			const double z = (c.x[mid] - m.posterior_mean[j]) / m.posterior_sd[j];
			ok = std::abs(c.y[mid] * m.posterior_sd[j] * std::sqrt(2 * M_PI) - std::exp(-0.5 * z * z)) < 1e-9;
		}
		check(ok, "its posterior densities are normal curves, with a note");
	}

	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
