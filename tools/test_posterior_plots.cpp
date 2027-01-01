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
 *   - the covariances of the components (fix batch 23b) are the same to the last bit after a reload; in an old or     *
 *     unknown layout, or damaged, they are not read, and what needs them says so;                                     *
 *   - the log marginal likelihood and its Monte Carlo error (fix batch 24) are the same after a reload;               *
 *   - a file without the parameters of the components (saved by an earlier version) opens; the check works for the    *
 *     models that do not need them and is refused with a message for the others. Without the posterior of the         *
 *     coefficients, the densities are normal curves, with a note;                                                     *
 *   - the large arrays of a model (fix batch 27: design matrix, vcov, arrays of one value per row...) are saved in    *
 *     base64, come back to the last bit, are read from a file of the version before (test/data/ppc/old-form.phon-     *
 *     analysis, decimal text), and are left empty, with the analysis still opening, when their node cannot be read.   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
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
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/posterior_predictive.hpp>
#include <phon/statistics/predict.hpp>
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

// The same bits (a NaN included), and the same dimensions.
static bool bits(const double *a, const double *b, intptr_t n)
{
	return n == 0 || std::memcmp(a, b, (size_t) n * sizeof(double)) == 0;
}
static bool bits(const Array<double> &a, const Array<double> &b)
{
	return a.size() == b.size() && a.ndim() == b.ndim() && (a.ndim() != 2 || (a.nrow() == b.nrow() && a.ncol() == b.ncol()))
	       && bits(a.data(), b.data(), a.size());
}
static bool bits(const std::vector<double> &a, const std::vector<double> &b)
{
	return a.size() == b.size() && bits(a.data(), b.data(), (intptr_t) a.size());
}

// The large arrays of a model, saved in the compact form since fix batch 27, are the same to the last bit.
static bool same_arrays(const stats::Model &a, const stats::Model &b)
{
	bool ok = bits(a.X, b.X) && bits(a.vcov, b.vcov) && bits(a.fitted, b.fitted) && bits(a.residuals, b.residuals) && bits(a.y, b.y)
	          && bits(a.offset, b.offset) && bits(a.elpd_i, b.elpd_i) && bits(a.p_waic_i, b.p_waic_i) && bits(a.elpd_loo_i, b.elpd_loo_i)
	          && bits(a.pareto_k, b.pareto_k) && bits(a.loo_flagged, b.loo_flagged) && bits(a.posterior.mean, b.posterior.mean)
	          && a.random_effects.size() == b.random_effects.size() && a.smooth_terms.size() == b.smooth_terms.size();
	for (intptr_t g = 0; ok && g < a.random_effects.size(); g++) ok = bits(a.random_effects[g].Z_design, b.random_effects[g].Z_design);
	for (intptr_t s = 0; ok && s < a.smooth_terms.size(); s++) ok = bits(a.smooth_terms[s].basis_data.Z_absorb, b.smooth_terms[s].basis_data.Z_absorb);
	return ok;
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
		{"poisson_s ~ a + s(x) + s(g, bs=re) + s(x, g, bs=fs, k=4) + s(w, bs=re)", "poisson", true},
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
		const auto &p1 = analysis->model((int) i).posterior, &p2 = reloaded->model((int) i).posterior;
		check(p1.kind == p2.kind && p1.cov.values() == p2.cov.values() && p1.cov.entries() == p2.cov.entries()
		      && p1.cov.levels().factor == p2.cov.levels().factor && p1.cov.levels().level == p2.cov.levels().level,
		      std::string(cases[i].formula) + ": the same covariances, to the last bit");
		stats::PredictOptions opts;
		const auto q1 = stats::predict_at(analysis->model((int) i), *data, opts), q2 = stats::predict_at(reloaded->model((int) i), *data, opts);
		check(q1.ok && q2.ok && same(q1.fit, q2.fit) && same(q1.ci_lower, q2.ci_lower) && same(q1.ci_upper, q2.ci_upper),
		      std::string(cases[i].formula) + ": the same predictions and intervals");
		const auto &m1 = analysis->model((int) i), &m2 = reloaded->model((int) i);
		check(std::isfinite(m1.log_marginal) && m1.log_marginal == m2.log_marginal && m1.log_marginal_se >= 0
		      && m1.log_marginal_se == m2.log_marginal_se,
		      std::string(cases[i].formula) + ": the same log marginal likelihood and Monte Carlo error");
		check(m1.mcse_loo == m2.mcse_loo || (std::isnan(m1.mcse_loo) && std::isnan(m2.mcse_loo)),
		      std::string(cases[i].formula) + ": the same Monte Carlo error of LOO-IC");
		// Fix batches 25 and 25b: WAIC and LOO without draws (flagged observations, no Pareto k) but for Gaussian,
		// binomial and Poisson models without random effects or smooths, and GAMs whose coefficients are far from
		// normal, and binomial, Poisson and negative binomial models with several random terms, or with one and
		// observations that are sensitive to the coefficients (draws): one or the other, never both.
		const std::string fo = cases[i].formula, fa = cases[i].family;
		const bool draws = fo.find('|') == std::string::npos && fo.find("s(") == std::string::npos
		                   && (fa == "gaussian" || fa == "binomial" || fa == "poisson");
		const bool either = fo.find("s(") != std::string::npos || (fo.find('|') != std::string::npos && fa != "gaussian");
		const bool flags = m1.pareto_k.empty() && m1.loo_flagged.size() == m1.nobs;
		const bool k = m1.loo_flagged.empty() && m1.pareto_k.size() == m1.nobs;
		check(m1.loo_ic == m2.loo_ic && same(m1.elpd_loo_i, m2.elpd_loo_i) && same(m1.loo_flagged, m2.loo_flagged)
		      && same(m1.pareto_k, m2.pareto_k) && (draws ? k : either ? (flags || k) : flags),
		      std::string(cases[i].formula) + ": LOO-IC, its flags or its Pareto k after a reload");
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

	// ── Covariances that cannot be read ──────────────────────────────────────────────────────────────────────────────
	// Those of batch 23 (whole matrices as decimal text, no layout attribute), an unknown layout, and damaged text: the
	// analysis opens, the posterior of the coefficients counts as not saved, and what needs it says so.
	{
		QFile f(path);
		check(f.open(QIODevice::ReadOnly), "the file is read");
		const QString whole = QString::fromUtf8(f.readAll());
		const QRegularExpression node(QStringLiteral("<Covariances layout=\"([^\"]*)\" encoding=\"([^\"]*)\">([^<]*)</Covariances>"));
		check(whole.contains(node), "the covariances are saved with their layout and encoding");
		const std::pair<const char *, std::function<QString(const QRegularExpressionMatch &)>> cases_bad[] = {
			{"whole matrices as text", [](auto &) { return QStringLiteral("<Covariances>0.25 0.01 0.01 0.5</Covariances>"); }},
			{"another layout", [](auto &m) { return m.captured(0).replace(m.captured(1), QStringLiteral("levels-2")); }},
			{"another encoding", [](auto &m) { return m.captured(0).replace(m.captured(2), QStringLiteral("text")); }},
			{"text cut short", [](auto &m) { return m.captured(0).replace(m.captured(3), m.captured(3).left(m.captured(3).size() - 33)); }},
			{"a whole number of doubles too few", [](auto &m) { return m.captured(0).replace(m.captured(3), m.captured(3).left(32)); }},
			{"a character that is not base64", [](auto &m) { return m.captured(0).replace(m.captured(3), QStringLiteral("*") + m.captured(3).mid(1)); }},
			{"no covariances", [](auto &) { return QString(); }},
		};
		for (auto &[name, change] : cases_bad)
		{
			QString text;
			qsizetype last = 0;
			for (auto it = node.globalMatch(whole); it.hasNext();)
			{
				const auto m = it.next();
				text += whole.mid(last, m.capturedStart() - last) + change(m);
				last = m.capturedEnd();
			}
			text += whole.mid(last);
			const QString bad_path = QDir(tmp.path()).filePath(QStringLiteral("bad.phon-analysis"));
			QFile o(bad_path);
			check(o.open(QIODevice::WriteOnly) && o.write(text.toUtf8()) > 0, std::string(name) + ": the file is written");
			o.close();
			auto bad = reload(bad_path);
			bool ok = bad->model_count() == analysis->model_count();
			for (size_t i = 0; ok && i < cases.size(); i++)
			{
				const auto &m = bad->model((int) i);
				if (!analysis->model((int) i).posterior.is_mixture()) continue;
				run(m, e1);
				const std::vector<double> l((size_t) m.nfixed, 1.0);
				const auto r = stats::posthoc_linear_posterior(m, l.data(), m.nfixed);
				ok = !m.posterior.recorded() && m.posterior.cov.empty() && r.approximate && std::isfinite(r.sd)
				     && e1.find("need the model to be refitted") != std::string::npos
				     && std::string(stats::posterior_approximation_note(m).data()).find("was not saved with this model") != std::string::npos;
			}
			check(ok, std::string(name) + ": the file opens, the posterior counts as not saved");
		}
		// The note of a model that has its posterior gives the other reason: two levels of a random smooth.
		const auto &gam = analysis->model((int) cases.size() - 1);
		const auto &sm = gam.smooth_terms[1];
		std::vector<double> l((size_t) gam.beta.size(), 0.0);
		l[(size_t) sm.col_start] = 1;
		check(!stats::posthoc_linear_posterior(gam, l.data(), gam.beta.size()).approximate, "one speaker: the posterior itself");
		l[(size_t) sm.col_start + 1] = -1;
		check(stats::posthoc_linear_posterior(gam, l.data(), gam.beta.size()).approximate
		      && std::string(stats::posterior_approximation_note(gam).data()).find("two levels of the grouping factor") != std::string::npos,
		      "two speakers: a normal approximation, with its note");
	}

	// ── The large arrays of a model (fix batch 27) ───────────────────────────────────────────────────────────────────
	// The design matrix, vcov, the arrays of one value per row...: base64, with a mask of the zeros (and ones) when it
	// is shorter. They come back to the last bit; a file saved before (decimal text) is read; a node that cannot be
	// read leaves its array empty, as a design matrix or vcov of the wrong size always did.
	{
		QFile f(path);
		check(f.open(QIODevice::ReadOnly), "the file is read");
		const QString whole = QString::fromUtf8(f.readAll());
		check(whole.contains(QRegularExpression(QStringLiteral("<X nrow=\"\\d+\" ncol=\"\\d+\" encoding=\"base64-float64-le\" layout=\"zero-mask\">")))
		      && whole.contains(QRegularExpression(QStringLiteral("<X nrow=\"\\d+\" ncol=\"\\d+\" encoding=\"base64-float64-le\" layout=\"zero-one-mask\">")))
		      && whole.contains(QRegularExpression(QStringLiteral("<Vcov nrow=\"\\d+\" ncol=\"\\d+\" encoding=\"base64-float64-le\">")))
		      && whole.contains(QRegularExpression(QStringLiteral("<Fitted size=\"216\" encoding=\"base64-float64-le\">"))),
		      "the large arrays are saved in base64, with a mask where it is shorter");
		bool ok = true;
		for (int i = 0; i < analysis->model_count(); i++) ok = ok && same_arrays(analysis->model(i), reloaded->model(i));
		check(ok, "the large arrays of every model are the same to the last bit after a reload");

		// A file saved by the version before (4 models: linear, crossed random effects, GAM, Bayesian), saved again.
		auto old_form = reload(QString::fromUtf8(filesystem::join(data_dir, "ppc/old-form.phon-analysis").data()));
		ok = old_form->model_count() == 4;
		for (int i = 0; ok && i < 4; i++)
		{
			const auto &m = old_form->model(i);
			ok = m.X.ndim() == 2 && m.X.nrow() == 216 && m.vcov.ndim() == 2 && m.fitted.size() == 216 && m.y.size() == 216;
		}
		ok = ok && old_form->model(0).X.data()[216] == 88.8 && old_form->model(1).random_effects.size() == 2
		     && !old_form->model(1).random_effects[0].Z_design.empty() && !old_form->model(2).smooth_terms[0].basis_data.Z_absorb.empty()
		     && old_form->model(3).posterior.is_mixture();
		const QString again = QDir(tmp.path()).filePath(QStringLiteral("again.phon-analysis"));
		old_form->write_recovery_copy(String(again.toUtf8().constData()));
		auto again_form = reload(again);
		for (int i = 0; ok && i < 4; i++)
		{
			const auto &m1 = old_form->model(i), &m2 = again_form->model(i);
			stats::PredictOptions opts;
			const auto q1 = stats::predict_at_training(m1, opts), q2 = stats::predict_at_training(m2, opts);
			ok = same_arrays(m1, m2) && q1.ok && q2.ok && same(q1.fit, q2.fit) && same(q1.ci_lower, q2.ci_lower);
		}
		check(ok, "a file of the version before (decimal text) is read, and saved again to the last bit");

		// Nodes that cannot be read: another encoding or layout, a character that is not base64, a value too few.
		const QRegularExpression node(QStringLiteral("<(X|Vcov|Fitted) ([^>]*)>([^<]*)</\\1>"));
		const std::pair<const char *, std::function<QString(const QRegularExpressionMatch &)>> damages[] = {
			{"another encoding", [](auto &m) { return m.captured(0).replace(QStringLiteral("base64-float64-le"), QStringLiteral("base64-float32-le")); }},
			{"another layout", [](auto &m) {
				return QStringLiteral("<%1 %2 layout=\"lower\">%3</%1>").arg(m.captured(1), QString(m.captured(2)).remove(QRegularExpression(QStringLiteral(" layout=\"[^\"]*\""))), m.captured(3));
			}},
			{"a character that is not base64", [](auto &m) { return m.captured(0).replace(m.captured(3), QStringLiteral("*") + m.captured(3).mid(1)); }},
			{"a value too few", [](auto &m) { return m.captured(0).replace(m.captured(3), m.captured(3).mid(12)); }},
		};
		for (auto &[name, change] : damages)
		{
			QString text;
			qsizetype last = 0;
			for (auto it = node.globalMatch(whole); it.hasNext();)
			{
				const auto m = it.next();
				text += whole.mid(last, m.capturedStart() - last) + change(m);
				last = m.capturedEnd();
			}
			text += whole.mid(last);
			const QString bad_path = QDir(tmp.path()).filePath(QStringLiteral("bad-array.phon-analysis"));
			QFile o(bad_path);
			check(o.open(QIODevice::WriteOnly) && o.write(text.toUtf8()) > 0, std::string(name) + ": the file is written");
			o.close();
			auto bad = reload(bad_path);
			ok = bad->model_count() == analysis->model_count();
			for (int i = 0; ok && i < bad->model_count(); i++)
			{
				const auto &m = bad->model(i);
				ok = m.X.empty() && m.vcov.empty() && m.fitted.empty() && bits(m.residuals, analysis->model(i).residuals);
				if (ok && m.is_bayesian()) ok = !run(m, e1).replicates.size() && !e1.empty();
			}
			AnalysisView view(bad);
			Diagnostics tab(view);
			ok = ok && tab.found();
			for (int i = 0; ok && i < bad->model_count(); i++) tab.models->setCurrentRow(i);
			check(ok, std::string(name) + ": the file opens, the array is not read, what needs it says so");
		}
	}

	// ── A file of an earlier version ─────────────────────────────────────────────────────────────────────────────────
	QFile in(path);
	check(in.open(QIODevice::ReadOnly), "the file is read");
	QString xml = QString::fromUtf8(in.readAll());
	for (auto tag : {"HyperWeights", "Dispersion", "RandomChol", "LogLambda", "PosteriorMode", "PosteriorMedian", "LogMarginalSE"})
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
		// The medians are computed again from the posterior. Binomial and
		// Poisson models without random effects take theirs from weighted
		// draws of the fit (fix batch 26, audit A5b-F11), which the file does
		// not keep: the stored posterior (that of the post hoc functions)
		// gives them within a hundredth of an SD. The file keeps the draws
		// of a non-Gaussian GAM, which give the same medians.
		const auto &m1 = analysis->model((int) i), &m2 = old->model((int) i);
		check(m2.log_marginal == m1.log_marginal && std::isnan(m2.log_marginal_se),
		      std::string(cases[i].formula) + ": the log marginal likelihood, without its Monte Carlo error");
		const std::string fo = cases[i].formula, fa = cases[i].family;
		const bool drawn = (fa == "binomial" || fa == "poisson") && fo.find('|') == std::string::npos && fo.find("s(") == std::string::npos;
		const double tol = drawn ? 0.03 : 1e-6;
		bool ok = m1.posterior_median.size() == m2.posterior_median.size() && m2.posterior_mode.empty();
		for (intptr_t j = 0; ok && j < m1.nfixed; j++)
			ok = std::abs(m1.posterior_median[j] - m2.posterior_median[j]) < tol * m1.posterior_sd[j];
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
