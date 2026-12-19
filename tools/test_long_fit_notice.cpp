/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Purpose: the notice that the analysis view shows before a Bayesian fit that is likely to take long (fix batch 30):  *
 * shown for a binary model with nine correlated effects per speaker (45 variance and correlation parameters) on       *
 * 2,000 rows, whose fit is cancelled from it (nothing is fitted); not shown for a random intercept, which is fitted.  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-110s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// 20 speakers × 100 rows, eight numeric predictors, a binary response.
static QString write_data(const QString &dir)
{
	const QString path = dir + QStringLiteral("/long_fit.tsv");
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QString();
	QTextStream out(&f);
	out << "sp\tx1\tx2\tx3\tx4\tx5\tx6\tx7\tx8\ty\n";
	std::mt19937 gen(30);
	std::normal_distribution<double> normal(0.0, 1.0);
	std::uniform_real_distribution<double> unif(0.0, 1.0);
	for (int s = 0; s < 20; s++)
	{
		const double b0 = 0.4 * normal(gen), b1 = 0.4 * normal(gen);
		for (int i = 0; i < 100; i++)
		{
			double x[8];
			for (double &v : x) v = normal(gen);
			const double eta = 0.2 + b0 + (0.5 + b1) * x[0] - 0.3 * x[1];
			const int y = unif(gen) < 1.0 / (1.0 + std::exp(-eta)) ? 1 : 0;
			out << "s" << s;
			for (double v : x) out << "\t" << QString::number(v, 'g', 10);
			out << "\t" << y << "\n";
		}
	}
	return path;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");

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

	QTemporaryDir tmp;
	const QString file = write_data(tmp.path());
	if (file.isEmpty())
	{
		std::fprintf(stderr, "cannot write the data\n");
		return 2;
	}
	auto *project = Project::get();
	String path = project->import_file(String(file.toUtf8().constData()));
	Handle<DataTable> data;
	for (auto &ds : project->get_datasets())
		if (ds->path() == path) { ds->open(); data = Handle<DataTable>(ds.get()); }
	if (!data)
	{
		std::fprintf(stderr, "cannot open the data\n");
		return 2;
	}

	auto analysis = Handle<Analysis>::make(nullptr, data);
	AnalysisView view(analysis);
	auto *formula = view.findChild<QLineEdit *>(QStringLiteral("fitFormula"));
	auto *family = view.findChild<QComboBox *>(QStringLiteral("fitFamily"));
	auto *estimation = view.findChild<QComboBox *>(QStringLiteral("fitEstimation"));
	auto *fit = view.findChild<QPushButton *>(QStringLiteral("fitButton"));
	check(formula && family && estimation && fit, "the fit controls are found");
	if (!(formula && family && estimation && fit)) return 1;
	family->setCurrentIndex(family->findData(QStringLiteral("binomial")));
	estimation->setCurrentIndex(estimation->findData(QStringLiteral("bayesian")));

	// Watch for the notice; answer it with Cancel.
	QString notice;
	int shown = 0;
	QTimer watch;
	watch.setInterval(20);
	QObject::connect(&watch, &QTimer::timeout, [&]() {
		auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
		if (!box) return;
		if (box->objectName() == QStringLiteral("longFitNotice"))
		{
			shown++;
			notice = box->text();
			box->button(QMessageBox::Cancel)->click();
		}
		else
		{
			std::printf("unexpected message box: %s\n", box->text().toUtf8().constData());
			box->reject();
		}
	});
	watch.start();

	formula->setText(QStringLiteral("y ~ x1 + x2 + (1 + x1 + x2 + x3 + x4 + x5 + x6 + x7 + x8 | sp)"));
	fit->click();
	check(shown == 1, "nine correlated effects, binary, 2,000 rows: the notice is shown before the fit");
	check(notice.contains(QStringLiteral("45 variance and correlation parameters")) &&
	      notice.contains(QStringLiteral("9 correlated effects per group")),
	      "the notice gives the number of parameters and of correlated effects");
	check(analysis->model_count() == 0, "Cancel: nothing is fitted");

	shown = 0;
	formula->setText(QStringLiteral("y ~ x1 + x2 + (1 | sp)"));
	fit->click();
	check(shown == 0, "a random intercept: no notice");
	check(analysis->model_count() == 1, "a random intercept: the model is fitted");
	watch.stop();

	std::printf("\n%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
	return g_failures ? 1 : 0;
}
