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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: ctest stan_export. The export of a reloaded analysis: every kind of Bayesian model that is exported to     *
 * Stan, and two frequentist ones, are fitted, saved, reloaded and exported; the files must be the same, byte for byte, *
 * as those of the models before the save. In particular, the penalties of a Bayesian GAM and their reference standard *
 * deviations (Model::smooth_penalties) survive to the last bit. An analysis saved without them (an earlier version)   *
 * opens, and the export asks for a refit. The draws that give its shape to the posterior of a non-Gaussian GAM        *
 * (PosteriorForm::draws) are saved too: the predictions and linear functions are the same after a reload. An analysis *
 * saved without them opens, and its intervals are those of the rescaled mixture.                                      *
 *                                                                                                                     *
 * Usage: test_stan_export <test/data directory>                                                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/statistics/emmeans.hpp>
#include <phon/statistics/export_r.hpp>
#include <phon/statistics/predict.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	std::fflush(stdout);
	if (!condition) g_failures++;
}

static QByteArray read_all(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// The relative paths of the files of a folder, sorted.
static QStringList files_of(const QString &dir)
{
	QStringList out;
	for (QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
		out << QDir(dir).relativeFilePath(it.next());
	out.sort();
	return out;
}

static bool same_penalties(const stats::Model &a, const stats::Model &b)
{
	bool ok = a.smooth_penalties.size() == b.smooth_penalties.size();
	for (size_t i = 0; ok && i < a.smooth_penalties.size(); i++)
	{
		const auto &p = a.smooth_penalties[i], &q = b.smooth_penalties[i];
		ok = p.valid() && q.valid() && p.col_start == q.col_start && p.col_count == q.col_count && p.ref_sd == q.ref_sd
		     && p.diagonal() == q.diagonal() && p.S.size() == q.S.size()
		     && std::memcmp(p.S.data(), q.S.data(), (size_t) p.S.size() * sizeof(double)) == 0;
	}
	return ok;
}

int main(int argc, char **argv)
{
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
	// An LKJ prior set by the user is on the effects of the columns as written: with the slope of dur (mean 121, SD 21),
	// the term is exported in the coordinates of the centered effects, with T_1 in data.json.
	auto user_priors = stats::PriorSpec::default_spec();
	user_priors.lkj_eta = 2.0;
	user_priors.lkj_auto = false;
	struct Case { const char *formula, *family; bool bayesian; bool user_lkj = false; };
	const std::vector<Case> cases = {
		{"gaussian ~ dur * a", "gaussian", true},
		{"binomial ~ dur", "binomial", true},
		{"poisson ~ dur * a", "poisson", true},
		{"poisson ~ dur + (1 | g)", "poisson", true},
		{"gaussian ~ dur + (1 + dur | g) + (1 | w)", "gaussian", true},
		{"negbin ~ a", "negbin", true},
		{"student_s ~ x", "student", true},
		{"gaussian_s ~ a + s(x) + s(g, bs=re) + s(g, by=durc, bs=re)", "gaussian", true},
		{"poisson_s ~ a + s(x, by=a, k=6)", "poisson", true},
		{"gaussian_s ~ te(x, dur, k=4)", "gaussian", true},
		{"student_s ~ s(x) + ti(x, dur, k=4)", "student", true},
		{"beta_s ~ s(x)", "beta", true},
		{"gaussian ~ dur + (1 + dur | g)", "gaussian", true, true},
		{"gaussian_s ~ a + s(x, g, bs=fs, k=5)", "gaussian", true},
		{"poisson_s ~ s(x, g, bs=fs, xt=cr, k=5)", "poisson", true},
		{"gaussian ~ dur + (1 | g)", "gaussian", false},
		{"gaussian_s ~ s(x) + s(g, bs=re)", "gaussian", false},
	};
	auto analysis = Handle<Analysis>::make(nullptr, data);
	for (auto &c : cases)
		analysis->fit(c.formula, c.family, nullptr, c.bayesian ? (c.user_lkj ? &user_priors : &priors) : nullptr);
	check(analysis->model_count() == (int) cases.size(), "the models are fitted");
	if (analysis->model_count() != (int) cases.size()) return 1;

	QTemporaryDir tmp;
	const QString path = QDir(tmp.path()).filePath(QStringLiteral("models.phon-analysis"));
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

	for (size_t i = 0; i < cases.size(); i++)
	{
		const std::string name = std::string(cases[i].formula) + " (" + cases[i].family + ")";
		const auto &m1 = analysis->model((int) i), &m2 = reloaded->model((int) i);
		const bool gam = cases[i].bayesian && m1.has_smooth_terms();
		check(gam == !m1.smooth_penalties.empty() && same_penalties(m1, m2), name + ": the penalties, to the last bit");
		check(m2.fit_warning == m1.fit_warning, name + ": the warnings of the fit");
		const QString before = QDir(tmp.path()).filePath(QStringLiteral("before%1").arg(i));
		const QString after = QDir(tmp.path()).filePath(QStringLiteral("after%1").arg(i));
		try
		{
			stats::export_to_r(m1, *data, String(before.toUtf8().constData()));
			stats::export_to_r(m2, *data, String(after.toUtf8().constData()));
		}
		catch (std::exception &e)
		{
			check(false, name + ": " + e.what());
			continue;
		}
		const QStringList files = files_of(before);
		std::string differ;
		for (auto &f : files)
			if (read_all(QDir(before).filePath(f)) != read_all(QDir(after).filePath(f))) differ += " " + f.toStdString();
		// The warnings of a fit are saved with the analysis: the note that fit_bayes.R prints about them is the same
		// after a reload (here, the warning about priors set by the user with a predictor far from zero).
		if (cases[i].user_lkj)
		{
			check(!m1.fit_warning.empty() && m2.fit_warning == m1.fit_warning
			      && read_all(QDir(after).filePath(QStringLiteral("fit_bayes.R"))).contains("Phonometrica warned about this fit:"),
			      name + ": the warning of the fit is reloaded and mentioned in the script");
		}
		check(files.size() >= 4 && files == files_of(after) && files.contains(QStringLiteral("stan/m1/data.json")) == cases[i].bayesian
		      && differ.empty(), name + ": the same exported files" + (differ.empty() ? "" : ", except" + differ));
		if (cases[i].user_lkj)
		{
			const QByteArray program = read_all(QDir(after).filePath(QStringLiteral("stan/m1/model.stan")));
			check(program.contains("Lc_1 ~ lkj_corr_cholesky(lkj_eta);") && read_all(QDir(after).filePath(QStringLiteral("stan/m1/data.json"))).contains("\"T_1\""),
			      name + ": the reloaded term with a prior set by the user is exported in the centered coordinates");
		}
		if (std::string(cases[i].formula).find("bs=fs") != std::string::npos)
		{
			check(read_all(QDir(after).filePath(QStringLiteral("stan/m1/data.json"))).contains("\"S_diag_"),
			      name + ": the reloaded random smooth is exported with its diagonal penalties");
		}
	}

	// ── The draws of the posterior of a non-Gaussian model ───────────────────────────────────────────────────────────
	// They are saved in single precision, as the model holds them: predictions, linear functions and coefficients are
	// the same after a reload, to the last bit. Without them, as an earlier version saved the analysis, or if they
	// cannot be read, the intervals are those of the rescaled mixture, or of a normal distribution (binomial and Poisson
	// models without smooths or random effects): the means and the SDs do not change, and the bounds little. The other
	// models have no draws, and nothing changes.
	{
		auto same_numbers = [](const Array<double> &a, const Array<double> &b) {
			return a.size() == b.size() && std::memcmp(a.data(), b.data(), (size_t) a.size() * sizeof(double)) == 0;
		};
		// A linear function of all the coefficients: the mean of the rows of the design matrix, with a few signs changed.
		auto linear_function = [](const stats::Model &m) {
			std::vector<double> l((size_t) m.beta.size(), 0.0);
			for (intptr_t j = 0; j < m.beta.size(); j++)
			{
				for (intptr_t i = 0; i < m.X.nrow(); i++) l[(size_t) j] += m.X.data()[i + j * m.X.nrow()] / (double) m.X.nrow();
				if (j % 3 == 1) l[(size_t) j] = -l[(size_t) j];
			}
			return l;
		};
		QString text = QString::fromUtf8(read_all(path));
		const QRegularExpression draws(QStringLiteral("<Draws [^>]*>.*?</Draws>"), QRegularExpression::DotMatchesEverythingOption);
		const QRegularExpression values(QStringLiteral("(<Draws [^>]*>.*?<Values>)[^<]{8}"), QRegularExpression::DotMatchesEverythingOption);
		check(text.contains(draws) && text.contains(values), "the draws are saved");
		QString cut = text;
		cut.replace(values, QStringLiteral("\\1"));
		text.remove(draws);
		const std::pair<const char *, QString> files[] = {{"without draws", text}, {"with a draw too short", cut}};
		std::vector<Handle<Analysis>> others;
		for (auto &[label, content] : files)
		{
			const QString p = QDir(tmp.path()).filePath(QStringLiteral("draws%1.phon-analysis").arg(others.size()));
			{
				QFile o(p);
				check(o.open(QIODevice::WriteOnly) && o.write(content.toUtf8()) > 0, std::string("the file ") + label + " is written");
			}
			others.push_back(reload(p));
			check(others.back()->model_count() == analysis->model_count(), std::string("the file ") + label + " opens");
			if (others.back()->model_count() != analysis->model_count()) return 1;
		}
		for (int i = 0; i < analysis->model_count(); i++)
		{
			const std::string name = std::string(cases[(size_t) i].formula) + " (" + cases[(size_t) i].family + ")";
			const auto &m = analysis->model(i), &r = reloaded->model(i);
			const bool drawn = m.is_bayesian() && (m.has_smooth_terms() ? !m.is_gaussian()
			                   : !m.has_random_effects() && (m.family == "binomial" || m.family == "poisson"));
			check(m.posterior.draws.empty() == !drawn && m.posterior.draws.z == r.posterior.draws.z
			      && m.posterior.draws.weight == r.posterior.draws.weight && m.posterior.draws.base_weight == r.posterior.draws.base_weight,
			      name + ": the draws, to the last bit");
			stats::PredictOptions opts;
			const auto p1 = stats::predict_at_training(m, opts), p2 = stats::predict_at_training(r, opts);
			check(p1.ok && p2.ok && same_numbers(p1.fit, p2.fit) && same_numbers(p1.ci_lower, p2.ci_lower) && same_numbers(p1.ci_upper, p2.ci_upper),
			      name + ": the same predictions after a reload");
			if (!m.is_bayesian()) continue;
			const auto l = linear_function(m);
			const auto a = stats::posthoc_linear_posterior(m, l.data(), (intptr_t) l.size());
			const auto b = stats::posthoc_linear_posterior(r, l.data(), (intptr_t) l.size());
			check(a.lower == b.lower && a.upper == b.upper && a.pd == b.pd, name + ": the same linear function after a reload");
			for (auto &other : others)
			{
				const auto &e = other->model(i);
				const auto c = stats::posthoc_linear_posterior(e, l.data(), (intptr_t) l.size());
				bool ok = e.posterior.draws.empty() && c.mean == a.mean && c.sd == a.sd && c.approximate == a.approximate;
				// (A function of several levels of a random smooth is a normal approximation, with or without draws.)
				if (drawn && !a.approximate) ok = ok && c.lower != a.lower && std::abs(c.lower - a.lower) < 0.3 * a.sd && std::abs(c.upper - a.upper) < 0.3 * a.sd;
				else ok = ok && c.lower == a.lower && c.upper == a.upper;
				check(ok, name + ": the linear function without the draws");
			}
		}
	}

	// ── A file without the penalties, as an earlier version saved it ─────────────────────────────────────────────────
	QString text = QString::fromUtf8(read_all(path));
	const QRegularExpression node(QStringLiteral("<SmoothPenalties>.*?</SmoothPenalties>"),
	                              QRegularExpression::DotMatchesEverythingOption);
	check(text.contains(node) && text.contains(QRegularExpression(QStringLiteral("<S nrow=\"\\d+\" ncol=\"\\d+\" encoding=\"base64-float64-le\""))),
	      "the penalties are saved in base64");
	text.remove(node);
	const QString old_path = QDir(tmp.path()).filePath(QStringLiteral("old.phon-analysis"));
	{
		QFile o(old_path);
		check(o.open(QIODevice::WriteOnly) && o.write(text.toUtf8()) > 0, "the file without the penalties is written");
	}
	auto old_form = reload(old_path);
	check(old_form->model_count() == analysis->model_count(), "a file without the penalties opens");
	for (int i = 0; i < old_form->model_count(); i++)
	{
		const auto &m = old_form->model(i);
		const std::string reason(stats::r_export_blocker(m).data());
		const bool gam = m.is_bayesian() && m.has_smooth_terms();
		check(gam ? reason.find("did not record the penalties of its smooth terms. Refit it") != std::string::npos : reason.empty(),
		      std::string(cases[(size_t) i].formula) + (gam ? ": the export asks for a refit" : ": exported all the same"));
	}

	std::printf("%d failure(s)\n", g_failures);
	return g_failures ? 1 : 0;
}
