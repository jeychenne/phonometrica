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
 * Created: 12/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: ctest scaled_residuals_view (audit A8-F8, F9, F4). The scaled residuals of the Diagnostics tab, offscreen: *
 *   - they are computed in the background: the tab says so at once, the event loop is not blocked, and the result,   *
 *     when it arrives, is the one the synchronous computation gives (the one "Add to data" uses);                     *
 *   - a result that arrives after the user has moved to another model, refitted the model or removed it is           *
 *     discarded, without a crash; closing the view while they are computed does not crash and does not wait for    *
 *     the end of the computation;                                                                                     *
 *   - a flagged fit shows the fit's warning above the cards; an exact fit shows a message instead of the cards;       *
 *   - the dispersion card has no verdict for a Gaussian fit and one for a Poisson fit.                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/statistics/scaled_residuals.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;
using Clock = std::chrono::steady_clock;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	std::fflush(stdout);
	if (!condition) g_failures++;
}

static double seconds_since(Clock::time_point t0)
{
	return std::chrono::duration<double>(Clock::now() - t0).count();
}

// Process events until the view has the scaled residuals of its current model (or 120 s have passed).
static bool wait_for_residuals(AnalysisView &view)
{
	auto t0 = Clock::now();
	while (view.scaledResidualsPending() && seconds_since(t0) < 120)
		QApplication::processEvents(QEventLoop::AllEvents, 20);
	// Deliver anything still queued (a late result of an earlier request must be dropped).
	for (int k = 0; k < 20; k++) QApplication::processEvents(QEventLoop::AllEvents, 5);
	return !view.scaledResidualsPending();
}

static bool same_result(const stats::ScaledResidualResult *a, const stats::ScaledResidualResult &b)
{
	if (!a || a->residuals.size() != b.residuals.size()) return false;
	for (intptr_t i = 0; i < b.residuals.size(); i++)
		if (a->residuals[i] != b.residuals[i]) return false;
	return a->ks_pvalue == b.ks_pvalue && a->dispersion_ratio == b.dispersion_ratio && a->n_outliers == b.n_outliers &&
	       a->outlier_pvalue == b.outlier_pvalue;
}

static QListWidget *model_list(AnalysisView &view)
{
	for (auto *w : view.findChildren<QListWidget *>())
		if (w->property("modelList").toBool()) return w;
	return nullptr;
}

static QString text_of(AnalysisView &view, const char *name)
{
	auto *label = view.findChild<QLabel *>(QString::fromLatin1(name));
	return label ? label->text() : QString();
}

static bool hidden(AnalysisView &view, const char *name)
{
	auto *w = view.findChild<QWidget *>(QString::fromLatin1(name));
	return !w || w->isHidden();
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
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));

	auto *project = Project::get();
	auto open = [&](const String &path) -> Handle<DataTable> {
		String imported = project->import_file(path);
		for (auto &ds : project->get_datasets())
			if (ds->path() == imported) { ds->open(); return Handle<DataTable>(ds.get()); }
		std::fprintf(stderr, "cannot open %s\n", path.data());
		std::exit(2);
	};

	// A data set large enough for the residuals to take a noticeable time (300,000 observations), with a Poisson
	// count and a grouping factor.
	QTemporaryDir tmp;
	const std::string big_path = tmp.path().toStdString() + "/big.tsv";
	{
		std::ofstream out(big_path);
		out << "y\tc\tx\tg\n";
		std::mt19937_64 gen(12);
		std::normal_distribution<double> nd;   // test data only: the values need not be the same on every platform
		for (int i = 0; i < 300000; i++)
		{
			const double x = nd(gen);
			std::poisson_distribution<int> pd(std::exp(0.5 + 0.3 * x));
			out << 1 + 0.5 * x + nd(gen) << '\t' << pd(gen) << '\t' << x << "\tg" << (i % 50) << '\n';
		}
	}
	auto big = open(String(big_path.c_str()));
	auto small = open(filesystem::join(data_dir, "scaled_residuals/pois_mixed.tsv"));
	auto separated = open(filesystem::join(data_dir, "scaled_residuals/separated.tsv"));
	auto perfect = open(filesystem::join(data_dir, "scaled_residuals/perfect.tsv"));

	// ── Background computation, stale results, removal, refit ────────────────────────────────────────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, big);
		analysis->fit("y ~ x");           // model 0: Gaussian, 300,000 observations
		analysis->fit("c ~ x", "poisson"); // model 1: Poisson, 300,000 observations
		AnalysisView view(analysis);
		auto *models = model_list(view);
		auto *plot = view.findChild<QComboBox *>(QStringLiteral("diagnosticPlot"));
		check(models && plot, "the model list and the plot menu of the Diagnostics tab are found");
		if (!models || !plot) return 1;

		models->setCurrentRow(0);
		auto t0 = Clock::now();
		plot->setCurrentIndex(plot->findText(QStringLiteral("Scaled Residuals vs Predicted")));
		const double t_call = seconds_since(t0);
		check(plot->currentText() == QStringLiteral("Scaled Residuals vs Predicted"), "the plot is named \"Scaled Residuals vs Predicted\"");
		check(view.scaledResidualsPending(), "choosing the plot starts the computation in the background");
		char buf[160];
		std::snprintf(buf, sizeof buf, "the interface thread is not blocked: the choice returns in %.3f s", t_call);
		check(t_call < 0.5, buf);
		check(view.modelPlotWidget(ModelPlotSpec::Kind::ScaledResiduals)->message().startsWith(QStringLiteral("Computing")),
		      "the plot area says that the residuals are being computed");
		check(text_of(view, "diagnosticMessage").startsWith(QStringLiteral("Computing")) && hidden(view, "diagnosticCards"),
		      "the cards are replaced by the same note");
		// The event loop runs while they are computed.
		int ticks = 0;
		t0 = Clock::now();
		while (view.scaledResidualsPending() && seconds_since(t0) < 120)
		{
			QApplication::processEvents(QEventLoop::AllEvents, 20);
			ticks++;
		}
		const double t_compute = seconds_since(t0);
		std::snprintf(buf, sizeof buf, "the result arrives (%.2f s, %d turns of the event loop meanwhile)", t_compute, ticks);
		check(!view.scaledResidualsPending() && view.currentScaledResiduals(), buf);
		const auto direct0 = stats::compute_scaled_residuals(analysis->model(0));
		check(same_result(view.currentScaledResiduals(), direct0),
		      "it equals the synchronous computation (what Add to data and scripts use)");
		check(view.modelPlotWidget(ModelPlotSpec::Kind::ScaledResiduals)->hasData() && !hidden(view, "diagnosticCards"),
		      "the plot and the cards are drawn");
		check(text_of(view, "dispersionVerdict") == QString::fromUtf8(stats::dispersion_not_informative_note(String("gaussian"))),
		      "Gaussian fit: the dispersion card says why it has no verdict");

		// Move to another model while the residuals are computed: the first result is discarded.
		QMetaObject::invokeMethod(&view, "onRefitModel", Q_ARG(int, 0));   // forgets the residuals of model 0
		check(view.scaledResidualsPending(), "refitting the model shown starts a new computation");
		models->setCurrentRow(1);
		check(view.scaledResidualsPending(), "selecting another model while it runs starts the computation for that one");
		check(wait_for_residuals(view), "the computation of the second model ends");
		const auto direct1 = stats::compute_scaled_residuals(analysis->model(1));
		check(same_result(view.currentScaledResiduals(), direct1),
		      "the residuals shown are those of the model selected, not those of the model left");
		check(text_of(view, "dispersionVerdict").startsWith(QStringLiteral("✓")) ||
		      text_of(view, "dispersionVerdict").startsWith(QStringLiteral("!")),
		      "Poisson fit: the dispersion card has a verdict");

		// Refit the model shown while its residuals are computed.
		models->setCurrentRow(0);
		check(view.scaledResidualsPending(), "selecting the first model again computes its residuals");
		QMetaObject::invokeMethod(&view, "onRefitModel", Q_ARG(int, 0));
		check(wait_for_residuals(view), "refitting during the computation: no crash, a result arrives");
		check(same_result(view.currentScaledResiduals(), stats::compute_scaled_residuals(analysis->model(0))),
		      "the result is that of the refitted model");

		// Remove the model while its residuals are computed.
		QMetaObject::invokeMethod(&view, "onRefitModel", Q_ARG(int, 0));
		check(view.scaledResidualsPending(), "computing again");
		models->setCurrentRow(0);
		QMetaObject::invokeMethod(&view, "onDeleteModel");
		check(analysis->model_count() == 1, "the model is removed during the computation");
		check(wait_for_residuals(view), "no crash, the computation for the model now selected ends");
		check(same_result(view.currentScaledResiduals(), stats::compute_scaled_residuals(analysis->model(0))),
		      "the residuals shown are those of the remaining model");
	}

	// ── Closing the view while the residuals are computed ─────────────────────────────────────────────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, big);
		analysis->fit("c ~ x", "poisson");
		auto *view = new AnalysisView(analysis);
		model_list(*view)->setCurrentRow(0);
		view->findChild<QComboBox *>(QStringLiteral("diagnosticPlot"))->setCurrentIndex(
			view->findChild<QComboBox *>(QStringLiteral("diagnosticPlot"))->findText(QStringLiteral("Scaled Residuals Q-Q")));
		check(view->scaledResidualsPending(), "Q-Q plot of a Poisson model with 300,000 observations: computing");
		QApplication::processEvents(QEventLoop::AllEvents, 50);
		auto t0 = Clock::now();
		delete view;
		const double t_close = seconds_since(t0);
		char buf[160];
		std::snprintf(buf, sizeof buf, "closing the view during the computation: no crash, it takes %.3f s (cancelled)", t_close);
		check(t_close < 1.0, buf);
		for (int k = 0; k < 20; k++) QApplication::processEvents(QEventLoop::AllEvents, 5);
	}

	// ── Flagged and exact fits (A8-F9) ───────────────────────────────────────────────────────────────────────────────
	{
		auto a_sep = Handle<Analysis>::make(nullptr, separated);
		a_sep->fit("y ~ x", "binomial");
		AnalysisView view(a_sep);
		model_list(view)->setCurrentRow(0);
		auto *plot = view.findChild<QComboBox *>(QStringLiteral("diagnosticPlot"));
		plot->setCurrentIndex(plot->findText(QStringLiteral("Scaled Residuals vs Predicted")));
		wait_for_residuals(view);
		const QString msg = text_of(view, "diagnosticMessage");
		check(!hidden(view, "diagnosticMessage") && msg.startsWith(QStringLiteral("The fit carries a warning: ")) &&
		      msg.contains(QStringLiteral("separated")), "separated logistic fit: the fit's warning above the cards");
		check(!hidden(view, "diagnosticCards"), "separated logistic fit: the cards are shown");
	}
	{
		auto a_perf = Handle<Analysis>::make(nullptr, perfect);
		a_perf->fit("y ~ x");
		AnalysisView view(a_perf);
		model_list(view)->setCurrentRow(0);
		auto *plot = view.findChild<QComboBox *>(QStringLiteral("diagnosticPlot"));
		plot->setCurrentIndex(plot->findText(QStringLiteral("Scaled Residuals vs Predicted")));
		wait_for_residuals(view);
		check(!hidden(view, "diagnosticMessage") && hidden(view, "diagnosticCards") &&
		      text_of(view, "diagnosticMessage").contains(QStringLiteral("fits the data exactly")),
		      "exact fit: a message instead of the cards");
		check(!view.modelPlotWidget(ModelPlotSpec::Kind::ScaledResiduals)->hasData(), "exact fit: no plot");
	}
	{
		auto a_ok = Handle<Analysis>::make(nullptr, small);
		a_ok->fit("y ~ x + (1 | g)", "poisson");
		AnalysisView view(a_ok);
		model_list(view)->setCurrentRow(0);
		auto *plot = view.findChild<QComboBox *>(QStringLiteral("diagnosticPlot"));
		plot->setCurrentIndex(plot->findText(QStringLiteral("Scaled Residuals vs Predicted")));
		wait_for_residuals(view);
		check(hidden(view, "diagnosticMessage") && !hidden(view, "diagnosticCards"), "healthy fit: cards, no warning");
	}

	std::printf("\n%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
