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
 * Created: 12/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the Post-hoc tab and of post hoc results after a save and reload of an analysis. Runs offscreen on *
 * the files of test/data/posthoc (gen_reference_posthoc.R), given as the first argument.                             *
 *                                                                                                                     *
 *  - Audit A7-F4: with "within" and "slopes of" both set, the tab showed the marginal means under the headings of     *
 *    slopes. Its tables must now hold the slopes of x within each level of b (R's emtrends(~ a | b, var = "x")),     *
 *    headed "Slope", and the marginal means headed "EMM" when "slopes of" is cleared.                                *
 *  - Audit A7-F6, F7, F9, F11: conditional predictions (random slopes without a fixed counterpart, crossed groups),   *
 *    post hoc results of a GAM and of Bayesian fits (their posterior mixture) are the same after a save and reload;  *
 *    a Bayesian model without its saved posterior falls back to the normal approximation, with a note.             *
 *  - Audit A4-F4, F8, F12: a Gaussian GAM fitted by REML with a random term keeps Satterthwaite's degrees of freedom *
 *    after a save and reload; a GCV fit keeps GCV, and so does a GAM saved without a method (refit included).       *
 *  - Audit A7-F1, F3: marginal means, contrasts and trends of a model reloaded from its analysis file equal those    *
 *    before the save, for level labels with ':', '[', ']', '*', ',', spaces, a leading digit and IPA characters; the  *
 *    offset survives the save (predict(model) at the rows of the fit is still the fitted values).                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QTableWidget>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/statistics/mixed_model.hpp>
#include <phon/statistics/scaled_residuals.hpp>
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
	if (!condition) g_failures++;
}

static bool select(QComboBox *combo, const QString &text)
{
	int i = combo ? combo->findText(text) : -1;
	if (i < 0) return false;
	combo->setCurrentIndex(i);
	return true;
}

static int column_of(QTableWidget *t, const QString &header)
{
	for (int c = 0; c < t->columnCount(); c++)
		if (t->horizontalHeaderItem(c) && t->horizontalHeaderItem(c)->text() == header) return c;
	return -1;
}

static QString cell(QTableWidget *t, int r, int c)
{
	auto *item = t->item(r, c);
	return item ? item->text() : QString();
}

// Two results of the engine, value for value (bit for bit: a reload must not change anything).
static bool same(const Array<double> &a, const Array<double> &b)
{
	if (a.size() != b.size()) return false;
	for (intptr_t i = 0; i < a.size(); i++)
	{
		if (std::isnan(a[i]) && std::isnan(b[i])) continue;
		if (a[i] != b[i]) return false;
	}
	return true;
}

static bool same(const stats::EMMResult &a, const stats::EMMResult &b)
{
	if (a.levels.size() != b.levels.size()) return false;
	for (intptr_t i = 0; i < a.levels.size(); i++)
		if (a.levels[i] != b.levels[i]) return false;
	return same(a.emmean, b.emmean) && same(a.se, b.se) && same(a.lower_ci, b.lower_ci) && same(a.upper_ci, b.upper_ci) &&
	       same(a.dfs, b.dfs) && same(a.emmean_link, b.emmean_link);
}

static bool same(const stats::ContrastResult &a, const stats::ContrastResult &b)
{
	return a.label.size() == b.label.size() && same(a.estimate, b.estimate) && same(a.se, b.se) &&
	       same(a.p_value, b.p_value) && same(a.dfs, b.dfs);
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

	// ── A7-F4: "within" and "slopes of" in the Post-hoc tab ──────────────────────────────────────────────────────────
	{
		auto analysis = Handle<Analysis>::make(nullptr, open("posthoc/by_trend.csv"));
		analysis->fit("y ~ a * b * x");
		AnalysisView view(analysis);
		auto *factor = view.findChild<QComboBox *>(QStringLiteral("posthocFactor"));
		auto *by = view.findChild<QComboBox *>(QStringLiteral("posthocBy"));
		auto *trend = view.findChild<QComboBox *>(QStringLiteral("posthocTrend"));
		auto *means = view.findChild<QTableWidget *>(QStringLiteral("posthocMeans"));
		auto *contrasts = view.findChild<QTableWidget *>(QStringLiteral("posthocContrasts"));
		check(factor && by && trend && means && contrasts, "the Post-hoc controls and tables are there");
		if (factor && by && trend && means && contrasts)
		{
			check(select(factor, "a") && select(by, "b") && select(trend, "x"), "Compare a, within b, slopes of x");
			// R: emtrends(lm(y ~ a * b * x), ~ a | b, var = "x") (gen_reference_posthoc.R).
			const double r_slopes[6] = {0.016867061830989, 0.0450430883294311, -0.0299937800816549,
			                            0.0128022326784122, 0.0536409117848644, -0.0158214862861341};
			int col = column_of(means, QStringLiteral("Slope"));
			check(col >= 0, "the table of the tab is headed \"Slope\"");
			check(means->rowCount() == 6, "six slopes (three levels of a in each of two levels of b)");
			bool ok = col >= 0 && means->rowCount() == 6;
			for (int r = 0; ok && r < 6; r++)
				ok = cell(means, r, col) == QString::asprintf("%.4f", r_slopes[r]);
			check(ok, "the slopes are R's emtrends(~ a | b, var = \"x\"), not the marginal means");
			// The contrasts of the slopes, within each level of b, by the engine function the tab calls.
			auto expected = stats::emtrends_by(analysis->model(0), "a", "x", "b", "holm", 0.95);
			int ccol = column_of(contrasts, QStringLiteral("Estimate"));
			bool cok = ccol >= 0 && contrasts->rowCount() == 6;
			for (int r = 0; cok && r < 6; r++)
				cok = cell(contrasts, r, ccol) == QString::asprintf("%.4f", expected.contrasts[r / 3].estimate[r % 3]);
			check(cok, "the contrasts are those of the slopes, within each level of b");
			check(column_of(contrasts, QStringLiteral("t value")) >= 0, "the contrasts are headed t value");

			// Clearing "slopes of" gives the marginal means within b, headed EMM.
			trend->setCurrentIndex(0);
			int mcol = column_of(means, QStringLiteral("EMM"));
			auto emm = stats::emmeans_by(analysis->model(0), "a", "b", "holm", 0.95);
			check(mcol >= 0 && means->rowCount() == 6 && cell(means, 0, mcol) == QString::asprintf("%.4f", emm.emms[0].emmean[0]),
			      "without slopes: the marginal means within b, headed EMM");
			check(column_of(means, QStringLiteral("Slope")) < 0, "without slopes: no column headed Slope");
		}
	}

	// ── A7-F1, F3: post hoc results after a save and a reload ────────────────────────────────────────────────────────
	{
		QTemporaryDir tmp;
		check(tmp.isValid(), "a temporary folder");
		auto source = open("posthoc/labels.csv");
		auto analysis = Handle<Analysis>::make(nullptr, source);
		analysis->fit("f1 ~ w * sp + x");
		analysis->fit("f1 ~ v * x");
		analysis->fit("f1 ~ w + x + (1 | spk)");
		analysis->fit("yb ~ w + x", "binomial");
		struct Before
		{
			stats::EMMResult emm, trend;
			stats::ContrastResult con, tcon;
		};
		const char *factor[4] = {"w", "v", "w", "w"};
		std::vector<Before> before;
		for (int i = 0; i < 4; i++)
		{
			auto &m = analysis->model(i);
			Before b;
			b.emm = stats::emmeans(m, factor[i]);
			b.con = stats::pairwise_contrasts(b.emm, m, "holm");
			if (i < 2)
			{
				b.trend = stats::emtrends(m, factor[i], "x");
				b.tcon = stats::pairwise_contrasts(b.trend, m, "holm");
			}
			before.push_back(std::move(b));
		}

		auto offsets = Handle<Analysis>::make(nullptr, open("posthoc/offset.csv"));
		offsets->fit("n_pauses ~ style + offset(log_dur)", "poisson");
		auto off_emm = stats::emmeans(offsets->model(0), "style");

		String path(QDir(tmp.path()).filePath(QStringLiteral("labels.phon-analysis")).toUtf8().constData());
		String off_path(QDir(tmp.path()).filePath(QStringLiteral("offset.phon-analysis")).toUtf8().constData());
		analysis->write_recovery_copy(path);
		offsets->write_recovery_copy(off_path);

		auto reloaded = Handle<Analysis>::make(nullptr, path);
		bool loaded = true;
		try
		{
			reloaded->open();
		}
		catch (std::exception &e)
		{
			std::printf("  %s\n", e.what());
			loaded = false;
		}
		check(loaded && reloaded->model_count() == 4, "the analysis is reloaded with its four models");
		if (loaded && reloaded->model_count() == 4)
		{
			const char *what[4] = {"f1 ~ w * sp + x", "f1 ~ v * x", "f1 ~ w + x + (1 | spk)", "yb ~ w + x (binomial)"};
			for (int i = 0; i < 4; i++)
			{
				auto &m = reloaded->model(i);
				try
				{
					auto emm = stats::emmeans(m, factor[i]);
					check(same(emm, before[i].emm), std::string(what[i]) + ": marginal means after reload = before");
					check(same(stats::pairwise_contrasts(emm, m, "holm"), before[i].con),
					      std::string(what[i]) + ": contrasts after reload = before");
					if (i < 2)
					{
						auto t = stats::emtrends(m, factor[i], "x");
						check(same(t, before[i].trend), std::string(what[i]) + ": trends after reload = before");
						check(same(stats::pairwise_contrasts(t, m, "holm"), before[i].tcon),
						      std::string(what[i]) + ": contrasts of trends after reload = before");
					}
				}
				catch (std::exception &e)
				{
					check(false, std::string(what[i]) + ": post hoc after reload fails: " + e.what());
				}
			}
			// The level with a comma is one level after the reload.
			bool comma = false;
			for (auto &lev : before[0].emm.levels) comma = comma || lev == "a,b";
			check(comma && reloaded->model(0).coef_names == analysis->model(0).coef_names,
			      "a level with a comma survives the reload (coefficient names unchanged)");
		}

		auto off_reloaded = Handle<Analysis>::make(nullptr, off_path);
		try
		{
			off_reloaded->open();
			auto &m = off_reloaded->model(0);
			check(same(stats::emmeans(m, "style"), off_emm), "offset: marginal means after reload = before");
			stats::PredictOptions opts;
			auto p = stats::predict_at_training(m, opts);
			bool ok = p.ok && p.fit.size() == m.fitted.size();
			for (intptr_t i = 0; ok && i < p.fit.size(); i++)
				ok = std::abs(p.fit[i] - m.fitted[i]) <= 1e-12 * m.fitted[i];
			check(ok, "offset: predict(model) after reload = the fitted values" + (p.ok ? std::string() : " (" + std::string(p.error.data()) + ")"));
		}
		catch (std::exception &e)
		{
			check(false, std::string("offset: reload fails: ") + e.what());
		}
	}

	// ── A7-F6, F7, F9, F11: conditional prediction, smooths and Bayesian posteriors after a save and a reload ──────
	{
		QTemporaryDir tmp;
		auto same_pred = [](const stats::PredictResult &a, const stats::PredictResult &b) {
			return a.ok && b.ok && same(a.fit, b.fit) && same(a.se_fit, b.se_fit) && same(a.ci_lower, b.ci_lower) &&
			       same(a.ci_upper, b.ci_upper);
		};
		auto same_con = [](const stats::ContrastResult &a, const stats::ContrastResult &b) {
			return same(a, b) && same(a.lower, b.lower) && same(a.upper, b.upper) && a.posterior_note == b.posterior_note;
		};

		// Conditional prediction (F6, F11): a random slope without a fixed counterpart, a factor slope without one,
		// crossed groups. Before the save: at the rows of the fit, the fitted values, and the SE of each row equal
		// to that of the same row given as new data.
		auto cdata = open("conditional_predict/d.csv");
		auto cnew = open("conditional_predict/new.csv");
		auto cond = Handle<Analysis>::make(nullptr, cdata);
		stats::FitOptions reml;
		reml.method = stats::Method::REML;
		const char *cformula[3] = {"y ~ a + (1 + x | speaker)", "y ~ a + x + (1 + b | speaker)",
		                           "y ~ a + x + (1 | speaker) + (1 | item)"};
		for (auto f : cformula) cond->fit(f, "gaussian", nullptr, nullptr, 200, &reml);
		stats::PredictOptions all;
		all.re_form = "all";
		all.bare = true;
		std::vector<stats::PredictResult> cbefore, tbefore;
		for (int i = 0; i < 3; i++)
		{
			auto &m = cond->model(i);
			cbefore.push_back(stats::predict_at(m, *cnew, all));
			tbefore.push_back(stats::predict_at_training(m, all));
			auto pd = stats::predict_at(m, *cdata, all);
			bool ok = tbefore.back().ok && pd.ok && tbefore.back().fit.size() == m.fitted.size();
			for (intptr_t r = 0; ok && r < m.fitted.size(); r++)
				ok = std::abs(tbefore.back().fit[r] - m.fitted[r]) <= 1e-9 &&
				     std::abs(tbefore.back().se_fit[r] - pd.se_fit[r]) <= 1e-12 * pd.se_fit[r];
			check(ok, std::string(cformula[i]) + ": at the rows of the fit, the fitted values and the SEs of new data");
		}

		// Models with smooths (F7) and Bayesian fits (F9): a by-factor GAM, a Bayesian binomial mixed model (a
		// mixture), a Bayesian GAM (a rescaled mixture), a Bayesian linear model (a mixture over σ).
		auto sdata = open("posthoc_smooth/d.csv");
		auto smooth = Handle<Analysis>::make(nullptr, sdata);
		stats::PriorSpec prior;
		smooth->fit("y ~ a + s(x, by=a, bs=cr, k=8)", "gaussian", nullptr, nullptr, 200, &reml);
		smooth->fit("yb ~ a + x + (1 | speaker)", "binomial", nullptr, &prior);
		smooth->fit("y ~ a + s(x, bs=cr, k=8)", "gaussian", nullptr, &prior);
		smooth->fit("y ~ a + x", "gaussian", nullptr, &prior);
		// Difference smooths (audit A4-F1, fix batch 13): no block for the reference level of a.
		smooth->fit("y ~ a + s(x, bs=cr, k=8) + s(x, by=a, bs=cr, k=8)", "gaussian", nullptr, nullptr, 200, &reml);
		// A numeric by-variable (z·f(x), not centred), fix batch 13.
		smooth->fit("y ~ a + s(x, bs=cr, k=8) + s(x, by=z, bs=cr, k=8)", "gaussian", nullptr, nullptr, 200, &reml);
		// Random smooths s(x, g, bs=fs) (fix batch 13b): frequentist (REML), with a pair of random reference and
		// difference smooths, and Bayesian.
		smooth->fit("y ~ a + b + s(x, bs=cr, k=8) + s(x, speaker, bs=fs, xt=cr, k=5) + s(x, speaker, by=b, bs=fs, xt=cr, k=5)", "gaussian",
		            nullptr, nullptr, 200, &reml);
		smooth->fit("y ~ a + s(x, bs=cr, k=8) + s(x, speaker, bs=fs, xt=cr, k=5)", "gaussian", nullptr, &prior);
		// Thin plate random smooths s(x, g, bs=fs, m=1) (fix batch 13d): the same two models (x has 360 distinct values,
		// so the basis takes the subspace iteration).
		smooth->fit("y ~ a + b + s(x, bs=cr, k=8) + s(x, speaker, bs=fs, m=1, k=5) + s(x, speaker, by=b, bs=fs, m=1, k=5)",
		            "gaussian", nullptr, nullptr, 200, &reml);
		smooth->fit("y ~ a + s(x, bs=cr, k=8) + s(x, speaker, bs=fs, m=1, k=5)", "gaussian", nullptr, &prior);
		const int NS = 10;
		const char *sname[NS] = {"by-factor GAM", "Bayesian binomial mixed model", "Bayesian GAM", "Bayesian linear model",
		                         "difference smooths", "numeric by-variable", "random smooths", "Bayesian random smooth",
		                         "thin plate random smooths", "Bayesian thin plate random smooth"};
		std::vector<stats::EMMResult> semm, strend;
		std::vector<stats::ContrastResult> scon;
		for (int i = 0; i < NS; i++)
		{
			auto &m = smooth->model(i);
			semm.push_back(stats::emmeans(m, "a"));
			scon.push_back(stats::pairwise_contrasts(semm.back(), m, "none"));
			strend.push_back(stats::emtrends(m, "a", "x"));
		}
		check(smooth->model(1).posterior.kind == "mixture" && !smooth->model(1).posterior.rescaled,
		      "Bayesian binomial mixed model: a mixture");
		check(smooth->model(2).posterior.kind == "mixture" && smooth->model(2).posterior.rescaled,
		      "Bayesian GAM: a rescaled mixture");
		// σ integrated out (audit A5a-F7, fix batch 17): a mixture of normals over σ, not rescaled.
		check(smooth->model(3).posterior.kind == "mixture" && !smooth->model(3).posterior.rescaled,
		      "Bayesian linear model: a mixture over sigma");
		bool diff = smooth->model(4).smooth_terms.size() >= 2 && !smooth->model(4).smooth_terms[0].is_difference();
		for (intptr_t k = 1; diff && k < smooth->model(4).smooth_terms.size(); k++)
			diff = smooth->model(4).smooth_terms[k].is_difference();
		check(diff, "difference smooths: s(x) and one difference smooth per level of a but the reference level");
		stats::PredictOptions sopts;
		auto dbefore = stats::predict_at(smooth->model(4), *sdata, sopts);
		auto nbefore = stats::predict_at(smooth->model(5), *sdata, sopts);
		stats::PredictOptions snone;
		snone.re_smooths = "none";
		std::vector<stats::PredictResult> fbefore, fnone;
		stats::ScaledResidualOptions sropt;
		sropt.nsim = 100;
		sropt.seed = 11;
		sropt.redraw_random_effects = true;
		auto srbefore = stats::compute_scaled_residuals(smooth->model(6), sropt);
		auto srbefore_tp = stats::compute_scaled_residuals(smooth->model(8), sropt);
		stats::ScaledResidualOptions scopt = sropt;
		scopt.redraw_random_effects = false;
		auto scbefore = stats::compute_scaled_residuals(smooth->model(6), scopt);
		for (int i = 6; i < 10; i++)
		{
			auto &m = smooth->model(i);
			fbefore.push_back(stats::predict_at(m, *sdata, sopts));
			fnone.push_back(stats::predict_at(m, *sdata, snone));
		}
		{
			auto &m = smooth->model(6);
			bool ok = m.smooth_terms.size() == 3 && m.smooth_terms[1].is_factor_smooth() &&
			          m.smooth_terms[2].is_difference() && m.smooth_terms[1].factor == "speaker" &&
			          m.smooth_lambda_count() == 7 && fbefore[0].ok && fbefore[0].fit.size() == m.fitted.size();
			for (intptr_t r = 0; ok && r < fbefore[0].fit.size(); r++)
				ok = std::abs(fbefore[0].fit[r] - m.fitted[r]) <= 1e-9 * (1.0 + std::abs(m.fitted[r]));
			check(ok, "random smooths: three smoothing parameters each, and predict() of the data of the fit = the fitted values");
		}
		{
			auto &m = smooth->model(8);
			bool ok = m.smooth_terms.size() == 3 && m.smooth_terms[1].is_factor_smooth() &&
			          m.smooth_terms[1].basis_data.is_thin_plate() && m.smooth_terms[2].is_difference() &&
			          m.smooth_terms[1].n_penalties == 2 && m.smooth_lambda_count() == 5 && fbefore[2].ok &&
			          fbefore[2].fit.size() == m.fitted.size();
			for (intptr_t r = 0; ok && r < fbefore[2].fit.size(); r++)
				ok = std::abs(fbefore[2].fit[r] - m.fitted[r]) <= 1e-9 * (1.0 + std::abs(m.fitted[r]));
			check(ok, "thin plate random smooths: two smoothing parameters each, and predict() of the data of the fit = the "
			          "fitted values");
		}
		{
			auto &m = smooth->model(5);
			bool ok = m.smooth_terms.size() == 2 && m.smooth_terms[1].by_numeric && nbefore.ok &&
			          nbefore.fit.size() == m.fitted.size();
			for (intptr_t r = 0; ok && r < nbefore.fit.size(); r++)
				ok = std::abs(nbefore.fit[r] - m.fitted[r]) <= 1e-9 * (1.0 + std::abs(m.fitted[r]));
			check(ok, "numeric by-variable: predict() of the data of the fit = the fitted values");
		}
		{
			bool ok = dbefore.ok && dbefore.fit.size() == smooth->model(4).fitted.size();
			for (intptr_t r = 0; ok && r < dbefore.fit.size(); r++)
				ok = std::abs(dbefore.fit[r] - smooth->model(4).fitted[r]) <= 1e-9 * (1.0 + std::abs(smooth->model(4).fitted[r]));
			check(ok, "difference smooths: predict() of the data of the fit = the fitted values (every level, the reference included)");
		}

		String cpath(QDir(tmp.path()).filePath(QStringLiteral("conditional.phon-analysis")).toUtf8().constData());
		String spath(QDir(tmp.path()).filePath(QStringLiteral("smooth.phon-analysis")).toUtf8().constData());
		cond->write_recovery_copy(cpath);
		smooth->write_recovery_copy(spath);

		auto creload = Handle<Analysis>::make(nullptr, cpath);
		try
		{
			creload->open();
			check(creload->model_count() == 3, "conditional: the analysis is reloaded with its three models");
			for (int i = 0; i < 3 && i < creload->model_count(); i++)
			{
				auto &m = creload->model(i);
				check(same_pred(stats::predict_at(m, *cnew, all), cbefore[(size_t) i]),
				      std::string(cformula[i]) + ": conditional predictions of new data after reload = before");
				check(same_pred(stats::predict_at_training(m, all), tbefore[(size_t) i]),
				      std::string(cformula[i]) + ": conditional predictions at the rows of the fit after reload = before");
			}
		}
		catch (std::exception &e)
		{
			check(false, std::string("conditional: reload fails: ") + e.what());
		}

		auto sreload = Handle<Analysis>::make(nullptr, spath);
		try
		{
			sreload->open();
			check(sreload->model_count() == NS, "smooth and Bayesian: the analysis is reloaded with its ten models");
			if (sreload->model_count() == NS)
			{
				// The integration over the hyperparameters (fix batch 21): its number of points and the effective
				// sample size of its weights (NaN for the axis nodes of the binomial mixed model) are saved.
				for (int i : {1, 2})
				{
					auto &m = sreload->model(i), &m0 = smooth->model(i);
					const bool same_ess = (std::isnan(m.integration_ess) && std::isnan(m0.integration_ess)) ||
					                      m.integration_ess == m0.integration_ess;
					check(m0.integration_points > 0 && m.integration_points == m0.integration_points && same_ess,
					      std::string(sname[i]) + ": the number of points and the effective sample size of the "
					      "integration over the hyperparameters survive the reload");
				}
				for (int i = 6; i < 10; i++)
				{
					auto &m = sreload->model(i), &m0 = smooth->model(i);
					bool same_terms = m.smooth_terms.size() == m0.smooth_terms.size() &&
					                  same(m.smooth_log_lambda, m0.smooth_log_lambda);
					for (intptr_t k = 0; same_terms && k < m.smooth_terms.size(); k++)
						same_terms = m.smooth_terms[k].factor == m0.smooth_terms[k].factor &&
						             m.smooth_terms[k].n_penalties == m0.smooth_terms[k].n_penalties &&
						             m.smooth_terms[k].basis_data.penalty_diag == m0.smooth_terms[k].basis_data.penalty_diag &&
						             m.smooth_terms[k].basis_data.fs_base == m0.smooth_terms[k].basis_data.fs_base &&
						             m.smooth_terms[k].basis_data.shift == m0.smooth_terms[k].basis_data.shift &&
						             m.smooth_terms[k].basis_data.knots.size() == m0.smooth_terms[k].basis_data.knots.size();
					check(same_terms, std::string(sname[i]) + ": the grouping factor, the smoothing parameters, the "
					                  "penalties and the basis survive the reload");
					check(same_pred(stats::predict_at(m, *sdata, sopts), fbefore[(size_t) (i - 6)]),
					      std::string(sname[i]) + ": predictions with the random curves (and their SEs) after reload = before");
					check(same_pred(stats::predict_at(m, *sdata, snone), fnone[(size_t) (i - 6)]),
					      std::string(sname[i]) + ": population predictions (re_smooths = none) after reload = before");
				}
				// The scaled residuals redraw the random smooths from their three smoothing parameters, which
				// are saved with the model.
				try
				{
					auto srafter = stats::compute_scaled_residuals(sreload->model(6), sropt);
					check(srbefore.random_effects_redrawn && same(srafter.residuals, srbefore.residuals),
					      "random smooths: scaled residuals (the random smooths redrawn) after reload = before");
					auto scafter = stats::compute_scaled_residuals(sreload->model(6), scopt);
					check(scbefore.has_random_effects && !scbefore.random_effects_redrawn &&
					      scafter.coefficients == scbefore.coefficients && same(scafter.residuals, scbefore.residuals),
					      "random smooths: scaled residuals (the random smooths kept) after reload = before");
					auto srafter_tp = stats::compute_scaled_residuals(sreload->model(8), sropt);
					check(srbefore_tp.random_effects_redrawn && same(srafter_tp.residuals, srbefore_tp.residuals),
					      "thin plate random smooths: scaled residuals (the random smooths redrawn) after reload = before");
				}
				catch (std::exception &e)
				{
					check(false, std::string("random smooths: scaled residuals after reload fail: ") + e.what());
				}
				check(sreload->model(5).smooth_terms[1].by_numeric &&
				      sreload->model(5).smooth_terms[1].basis_data.by_mean == smooth->model(5).smooth_terms[1].basis_data.by_mean,
				      "numeric by-variable: the flag and the mean of z survive the reload");
				check(same_pred(stats::predict_at(sreload->model(5), *sdata, sopts), nbefore),
				      "numeric by-variable: predictions (and their SEs) after reload = before");
				auto &m = sreload->model(4);
				bool same_ref = m.smooth_terms.size() == smooth->model(4).smooth_terms.size();
				for (intptr_t k = 0; same_ref && k < m.smooth_terms.size(); k++)
					same_ref = m.smooth_terms[k].difference_from == smooth->model(4).smooth_terms[k].difference_from;
				check(same_ref, "difference smooths: the reference level of each difference smooth survives the reload");
				check(same_pred(stats::predict_at(m, *sdata, sopts), dbefore),
				      "difference smooths: predictions (and their SEs) after reload = before");
			}
			for (int i = 0; i < NS && i < sreload->model_count(); i++)
			{
				auto &m = sreload->model(i);
				auto emm = stats::emmeans(m, "a");
				check(same(emm, semm[(size_t) i]) && emm.posterior_note.empty(),
				      std::string(sname[i]) + ": marginal means after reload = before");
				check(same_con(stats::pairwise_contrasts(emm, m, "none"), scon[(size_t) i]),
				      std::string(sname[i]) + ": contrasts (pd, credible intervals) after reload = before");
				check(same(stats::emtrends(m, "a", "x"), strend[(size_t) i]),
				      std::string(sname[i]) + ": trends after reload = before");
			}
			// A Bayesian model saved without its posterior (an earlier version): the normal approximation, said.
			if (sreload->model_count() == NS)
			{
				auto m = sreload->model(1);
				m.posterior = stats::PosteriorForm();
				auto emm = stats::emmeans(m, "a");
				auto con = stats::pairwise_contrasts(emm, m, "none");
				bool normal = !emm.posterior_note.empty() && !con.posterior_note.empty();
				for (intptr_t k = 0; normal && k < con.label.size(); k++)
					normal = std::abs(con.p_value[k] - 0.5 * std::erfc(-std::abs(con.estimate[k] / con.se[k]) / std::sqrt(2.0))) < 1e-12;
				check(normal, "a Bayesian model without its saved posterior: the normal approximation, with a note");
			}
		}
		catch (std::exception &e)
		{
			check(false, std::string("smooth and Bayesian: reload fails: ") + e.what());
		}

		// A cubic random smooth saved before fix batch 13d, when a bare s(x, g, bs=fs) meant the cubic version (it now
		// means the thin plate version with m = 1): the formula is spelled with xt=cr on reload, from the saved basis, so
		// that the model predicts and refits as the cubic term it is.
		{
			QFile f(QString::fromUtf8(spath.data()));
			QByteArray text;
			if (f.open(QIODevice::ReadOnly)) { text = f.readAll(); f.close(); }
			const QByteArray now("bs=fs, k=5, xt=cr"), before("bs=fs, k=5");
			check(text.contains(now), "random smooths: the cubic term is saved with xt=cr");
			text.replace(now, before);
			String opath(QDir(tmp.path()).filePath(QStringLiteral("smooth_old.phon-analysis")).toUtf8().constData());
			QFile o(QString::fromUtf8(opath.data()));
			if (o.open(QIODevice::WriteOnly)) { o.write(text); o.close(); }
			auto oreload = Handle<Analysis>::make(nullptr, opath);
			try
			{
				oreload->open();
				auto &m = oreload->model(6);
				check(std::string(m.formula.data(), (size_t) m.formula.size()).find("xt=cr") != std::string::npos &&
				      m.smooth_terms[1].basis_data.fs_version() == "cr",
				      "a cubic random smooth saved with a bare bs=fs: its formula reads xt=cr after reload (" +
				      std::string(m.formula.data(), (size_t) m.formula.size()) + ")");
				check(same_pred(stats::predict_at(m, *sdata, sopts), fbefore[0]),
				      "a cubic random smooth saved with a bare bs=fs: predictions after reload = before");
				oreload->refit(6);
				auto &r = oreload->model(6);
				check(r.smooth_terms[1].basis_data.fs_version() == "cr" && r.smooth_lambda_count() == 7 &&
				      std::abs(r.loglik - smooth->model(6).loglik) < 1e-9 * std::abs(smooth->model(6).loglik),
				      "a cubic random smooth saved with a bare bs=fs: a refit is the cubic fit");
			}
			catch (std::exception &e)
			{
				check(false, std::string("a cubic random smooth saved with a bare bs=fs: reload fails: ") + e.what());
			}
		}
	}

	// ── A4-F4, F8, F12: GAMs with Satterthwaite's df and the smoothing criterion after a save and a reload ───────────
	// A Gaussian GAM fitted by REML (the default) with a random term keeps the information of Satterthwaite's df: the df
	// of its coefficients, marginal means, contrasts and predictions after reload are those before. A GCV fit keeps GCV
	// (n - EDF), and so does a GAM saved by an earlier version without a method (GCV was then the default), also when it
	// is refitted.
	{
		QTemporaryDir tmp;
		check(tmp.isValid(), "GAM: a temporary folder");
		auto gdata = open("gam_satterthwaite/re6.tsv");
		auto gan = Handle<Analysis>::make(nullptr, gdata);
		gan->fit("y ~ grp + vowel + x + s(speaker, bs=re)");
		stats::FitOptions gcv;
		gcv.method = stats::Method::GCV;
		gan->fit("y ~ grp + vowel + x + s(speaker, bs=re)", "gaussian", nullptr, nullptr, 200, &gcv);
		auto &g0 = gan->model(0);
		auto &g1 = gan->model(1);
		check(g0.has_gam_satterthwaite() && std::string(g0.fit_method_name()) == "REML",
		      "GAM: the default fit is REML, with Satterthwaite's information");
		check(std::abs(g0.coef_df[1] - 4.0) < 0.05, "GAM: df of the between-speaker term close to 4 (6 speakers)");
		check(!g1.has_gam_satterthwaite() && std::string(g1.fit_method_name()) == "GCV" && g1.coef_df[1] > 280,
		      "GAM: the GCV fit has n - EDF");
		auto pd = open("gam_satterthwaite/pred_re6.tsv");
		stats::PredictOptions popt;
		popt.re_smooths = "none";
		struct GBefore
		{
			stats::EMMResult emm;
			stats::ContrastResult con;
			stats::PredictResult pred;
			Array<double> coef_df, p;
		};
		std::vector<GBefore> gbefore;
		for (int i = 0; i < 2; i++)
		{
			auto &m = gan->model(i);
			GBefore b;
			b.emm = stats::emmeans(m, "grp");
			b.con = stats::pairwise_contrasts(b.emm, m, "none");
			b.pred = stats::predict_at(m, *pd, popt);
			b.coef_df = m.coef_df;
			b.p = m.p;
			gbefore.push_back(std::move(b));
		}
		String gpath(QDir(tmp.path()).filePath(QStringLiteral("gam.phon-analysis")).toUtf8().constData());
		gan->write_recovery_copy(gpath);
		auto greload = Handle<Analysis>::make(nullptr, gpath);
		try
		{
			greload->open();
			check(greload->model_count() == 2, "GAM: the analysis is reloaded with its two models");
			for (int i = 0; i < 2 && i < greload->model_count(); i++)
			{
				auto &m = greload->model(i);
				const std::string what = i == 0 ? "GAM (REML, Satterthwaite)" : "GAM (GCV)";
				check(std::string(m.fit_method_name()) == (i == 0 ? "REML" : "GCV"), what + ": the method survives the reload");
				check(m.has_gam_satterthwaite() == (i == 0), what + ": Satterthwaite's information survives the reload");
				check(same(m.coef_df, gbefore[(size_t) i].coef_df) && same(m.p, gbefore[(size_t) i].p),
				      what + ": df and p-values of the coefficients after reload = before");
				auto emm = stats::emmeans(m, "grp");
				check(same(emm, gbefore[(size_t) i].emm), what + ": marginal means (and their df) after reload = before");
				check(same(stats::pairwise_contrasts(emm, m, "none"), gbefore[(size_t) i].con),
				      what + ": contrasts (and their df) after reload = before");
				auto pr = stats::predict_at(m, *pd, popt);
				check(pr.ok && same(pr.ci_lower, gbefore[(size_t) i].pred.ci_lower) && same(pr.ci_upper, gbefore[(size_t) i].pred.ci_upper),
				      what + ": the interval of a population prediction after reload = before");
			}
		}
		catch (std::exception &e)
		{
			check(false, std::string("GAM: reload fails: ") + e.what());
		}

		// A GAM saved by an earlier version: no FitMethod node (it was fitted by GCV, the default then).
		QFile f(QString::fromUtf8(gpath.data()));
		QByteArray text;
		if (f.open(QIODevice::ReadOnly)) { text = f.readAll(); f.close(); }
		const QByteArray node("<FitMethod>GCV</FitMethod>");
		const bool had = text.contains(node);
		check(had, "GAM: the GCV fit is saved with its method");
		text.replace(node, QByteArray());
		String opath(QDir(tmp.path()).filePath(QStringLiteral("gam_old.phon-analysis")).toUtf8().constData());
		QFile o(QString::fromUtf8(opath.data()));
		if (o.open(QIODevice::WriteOnly)) { o.write(text); o.close(); }
		auto oreload = Handle<Analysis>::make(nullptr, opath);
		try
		{
			oreload->open();
			check(oreload->model_count() == 2 && std::string(oreload->model(1).fit_method_name()) == "GCV" &&
			      std::string(oreload->model(1).estimation_label()).find("by GCV") != std::string::npos,
			      "GAM saved without a method (an earlier version): reads as GCV");
			oreload->refit(1);
			check(std::string(oreload->model(1).fit_method_name()) == "GCV" &&
			      std::abs(oreload->model(1).loglik - g1.loglik) < 1e-9 * std::abs(g1.loglik),
			      "GAM saved without a method: a refit keeps GCV");
			oreload->refit(0);
			check(std::string(oreload->model(0).fit_method_name()) == "REML" && oreload->model(0).has_gam_satterthwaite(),
			      "GAM fitted by REML: a refit keeps REML");
		}
		catch (std::exception &e)
		{
			check(false, std::string("GAM saved without a method: reload fails: ") + e.what());
		}
	}

	std::printf("\n%s\n", g_failures == 0 ? "All tests passed." : (std::to_string(g_failures) + " test(s) FAILED.").c_str());
	return g_failures == 0 ? 0 : 1;
}
