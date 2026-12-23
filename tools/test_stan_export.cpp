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
 * opens, and the export asks for a refit. An analysis saved without the quantiles of the coefficients of the smooths  *
 * (Model::smooth_coef_median) is exported with those of the stored mixture.                                           *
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
#include <phon/analysis/emmeans.hpp>
#include <phon/analysis/export_r.hpp>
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
	struct Case { const char *formula, *family; bool bayesian; };
	const std::vector<Case> cases = {
		{"gaussian ~ dur * a", "gaussian", true},
		{"binomial ~ dur", "binomial", true},
		{"poisson ~ dur + (1 | g)", "poisson", true},
		{"gaussian ~ dur + (1 + dur | g) + (1 | w)", "gaussian", true},
		{"negbin ~ a", "negbin", true},
		{"student_s ~ x", "student", true},
		{"gaussian_s ~ a + s(x) + s(g, bs=re) + s(g, by=durc, bs=re)", "gaussian", true},
		{"poisson_s ~ a + s(x, by=a, k=6)", "poisson", true},
		{"gaussian_s ~ te(x, dur, k=4)", "gaussian", true},
		{"student_s ~ s(x) + ti(x, dur, k=4)", "student", true},
		{"beta_s ~ s(x)", "beta", true},
		{"gaussian ~ dur + (1 | g)", "gaussian", false},
		{"gaussian_s ~ s(x) + s(g, bs=re)", "gaussian", false},
	};
	auto analysis = Handle<Analysis>::make(nullptr, data);
	for (auto &c : cases) analysis->fit(c.formula, c.family, nullptr, c.bayesian ? &priors : nullptr);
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
		check(files.size() >= 4 && files == files_of(after) && files.contains(QStringLiteral("stan/m1/data.json")) == cases[i].bayesian
		      && differ.empty(), name + ": the same exported files" + (differ.empty() ? "" : ", except" + differ));
	}

	// ── The quantiles of the coefficients of the smooths ─────────────────────────────────────────────────────────────
	// Those of non-Gaussian GAMs come from the weighted draws of the fit and are saved (the files compared above hold
	// them). Without them, as an earlier version saved the analysis, only they change in the export: they are then those
	// of the stored mixture.
	{
		QString text = QString::fromUtf8(read_all(path));
		for (auto tag : {"SmoothCoefMedian", "SmoothCoefLower", "SmoothCoefUpper"})
		{
			const qsizetype size = text.size();
			text.remove(QRegularExpression(QStringLiteral("<%1>[^<]*</%1>").arg(QLatin1String(tag))));
			check(text.size() < size, std::string("<") + tag + "> is saved");
		}
		const QString earlier_path = QDir(tmp.path()).filePath(QStringLiteral("earlier.phon-analysis"));
		{
			QFile o(earlier_path);
			check(o.open(QIODevice::WriteOnly) && o.write(text.toUtf8()) > 0, "the file without these quantiles is written");
		}
		auto earlier = reload(earlier_path);
		check(earlier->model_count() == analysis->model_count(), "a file without these quantiles opens");
		for (int i = 0; i < earlier->model_count(); i++)
		{
			const auto &m = analysis->model(i), &e = earlier->model(i);
			const bool drawn = m.is_bayesian() && m.has_smooth_terms() && !m.is_gaussian();
			bool ok = m.smooth_coef_median.size() == (drawn ? m.beta.size() - m.nfixed : 0) && e.smooth_coef_median.empty();
			for (intptr_t j = m.nfixed; ok && drawn && j < m.beta.size(); j++)
			{
				const auto a = stats::smooth_coef_summary(m, j), b = stats::smooth_coef_summary(e, j);
				ok = a.lower < a.median && a.median < a.upper && b.lower < b.median && b.median < b.upper
				     && std::abs(a.lower - b.lower) < 0.5 * m.se[j] && std::abs(a.upper - b.upper) < 0.5 * m.se[j];
			}
			check(ok, std::string(cases[(size_t) i].formula) + ": the quantiles of the coefficients of the smooths, saved or not");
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
