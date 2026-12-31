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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: every figure of the interface can be saved as PDF, SVG, PNG and TIFF (phon/gui/figure_export.hpp). The first *
 * argument is the test/data directory; the figures are kept in the second one, if it is given.                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/spectrum.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/explore_plot.hpp>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/report_view.hpp>
#include <phon/gui/signal_figure_dialog.hpp>
#include <phon/gui/spectrum_view.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%s %s\n", condition ? "ok  " : "FAIL", what.c_str());
	if (!condition) g_failures++;
}

static QByteArray contents(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Save a figure in the four formats and check the size of each file.
static void checkFormats(const Figure &figure, const QString &base, const std::string &what)
{
	const double width = figure.size.width() * figure.unit, height = figure.size.height() * figure.unit;   // in points
	for (auto extension : { "pdf", "svg", "png", "tiff" })
	{
		const QString path = base + '.' + extension;
		const std::string name = what + ", " + extension;
		QString error;
		if (!saveFigure(path, figure, &error))
		{
			check(false, name + ": " + error.toStdString());
			continue;
		}
		if (path.endsWith("pdf"))
		{
			auto m = QRegularExpression("/MediaBox \\[0 0 ([0-9.]+) ([0-9.]+)\\]").match(QString::fromLatin1(contents(path)));
			check(m.hasMatch() && std::abs(m.captured(1).toDouble() - width) < 1 && std::abs(m.captured(2).toDouble() - height) < 1,
			      name + ": size of the page");
		}
		else if (path.endsWith("svg"))
		{
			auto m = QRegularExpression("width=\"([0-9.]+)mm\" height=\"([0-9.]+)mm\"").match(QString::fromUtf8(contents(path)));
			check(m.hasMatch() && std::abs(m.captured(1).toDouble() - width / 72 * 25.4) < 0.5
			      && std::abs(m.captured(2).toDouble() - height / 72 * 25.4) < 0.5, name + ": size of the image");
		}
		else
		{
			QImageReader reader(path);
			const QByteArray format = reader.format();
			const QImage image = reader.read();
			check(format == extension && std::abs(image.width() - width * figure.dpi / 72) <= 1
			      && std::abs(image.height() - height * figure.dpi / 72) <= 1, name + ": size in pixels");
			check(std::abs(image.dotsPerMeterX() * 0.0254 - figure.dpi) < 1, name + ": resolution");
			check(image.pixelColor(0, 0) == figure.background, name + ": background");
			bool drawn = false;
			for (int y = 0; y < image.height() && !drawn; y += 2)
				for (int x = 0; x < image.width() && !drawn; x += 2)
					drawn = image.pixelColor(x, y) != figure.background;
			check(drawn, name + ": something is drawn");
		}
	}
}

// Choose an action of a Save as menu and give this name in the file dialog.
static void choose(QAction *action, const QString &path)
{
	QTimer::singleShot(0, [path]() {
		auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
		check(dialog, "the action opens a file dialog");
		if (!dialog) return;
		dialog->selectFile(path);
		QMetaObject::invokeMethod(dialog, "accept");
	});
	action->trigger();
}

static int formatCount(const QMenu *menu)
{
	int count = 0;
	for (auto *action : menu->actions())
		if (action->text().contains(QRegularExpression("PDF|SVG|PNG|TIFF"))) count++;
	return count;
}

int main(int argc, char **argv)
{
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
	QApplication app(argc, argv);
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	std::setlocale(LC_NUMERIC, "C");
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: %s <test/data directory> [output directory]\n", argv[0]);
		return 2;
	}
	const String data_dir(QDir(QString::fromLocal8Bit(argv[1])).absolutePath().toUtf8().constData());
	QTemporaryDir temp;
	const QDir dir(argc > 2 ? QString::fromLocal8Bit(argv[2]) : temp.path());

	Runtime rt;
	{
		// Preferences come from an empty phon.settings, not from the user's profile (see test_annotation_view.cpp).
		Table phon_namespace;
		Table settings;
		settings.set(Variant::make(String("figure")), Variant::make(Table()));
		phon_namespace.set(Variant::make(String("settings")), Variant::make(settings));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));
	Theme::instance().initialize(app);

	if (!availableFigureFormats().contains(FigureFormat::Tiff))
	{
		std::printf("SKIPPED: the Qt Image Formats plugins are not installed\n");
		return 77;
	}

	// ── Any drawing ──────────────────────────────────────────────────────────────────────────────────────────────────
	Figure box;
	box.size = QSizeF(200.5, 100.25);
	box.unit = 0.75;
	box.dpi = 600;
	box.background = QColor(250, 240, 230);
	box.title = "Box";
	box.paint = [](QPainter &p) { p.fillRect(QRectF(50, 25, 100, 50), Qt::black); };
	checkFormats(box, dir.filePath("box"), "a drawing");
	{
		const QImage image = figureImage(box);
		auto at = [&](double x, double y) { return image.pixelColor(int(x * 6.25), int(y * 6.25)); };   // 600 / 72 × 0.75
		check(at(51, 26) == Qt::black && at(149, 74) == Qt::black && at(49, 26) == box.background && at(151, 74) == box.background,
		      "a drawing: in its place");
		Figure tall = box;
		tall.size.setHeight(20000);
		check(figureImage(tall).height() == 32000, "a very tall drawing has a lower resolution");
	}
	{
		FigureFormat format;
		QString error;
		check(figureFormatFromPath("a.TIF", format) && format == FigureFormat::Tiff, "extensions: case is ignored");
		check(!saveFigure(dir.filePath("box.gif"), box, &error) && error.contains(".tiff"), "an unknown extension is an error");
		check(!saveFigure("/nonexistent/box.svg", box, &error) && error.contains("/nonexistent/box.svg"), "a file that cannot be written is an error");
		check(!saveFigure("/nonexistent/box.tiff", box) && !saveFigure("/nonexistent/box.pdf", box), "the same for TIFF and PDF");
	}

	// ── Text in SVG files ───────────────────────────────────────────────────────────────────────────────────────────
	{
		Figure text = box;
		text.paint = [](QPainter &p) {
			QFont font(QStringLiteral("Inter"));
			font.setPixelSize(12);
			p.setFont(font);
			p.drawText(QPointF(10, 20), QStringLiteral("ɔ̃ < a"));
		};
		saveFigure(dir.filePath("text.svg"), text);
		const QString svg = QString::fromUtf8(contents(dir.filePath("text.svg")));
		check(svg.contains("font-family=\"'Inter', Arial, sans-serif\"") && svg.contains(QStringLiteral("ɔ̃ &lt; a")),
		      "SVG: text stays text, with fallback fonts");
	}

	// ── The Save as menu ─────────────────────────────────────────────────────────────────────────────────────────────
	{
		QWidget window;
		QMenu menu;
		addSaveFigureActions(&menu, &window, "Save box", "box", [&]() { return box; });
		check(menu.actions().size() == 4 && menu.actions()[3]->text() == QStringLiteral("As TIFF image…"), "the menu has the four formats");
		QTemporaryDir out;
		choose(menu.actions()[3], out.filePath("a.tif"));
		check(QImageReader(out.filePath("a.tif")).format() == "tiff", "a TIFF file is saved");
		choose(menu.actions()[2], out.filePath("b"));
		check(QImageReader(out.filePath("b.png")).format() == "png", "a name without an extension gets that of the format");
		choose(menu.actions()[2], out.filePath("c.pdf"));
		check(contents(out.filePath("c.pdf")).startsWith("%PDF"), "another extension gives its format");
	}

	// ── Several figures on a page ────────────────────────────────────────────────────────────────────────────────────
	{
		FigurePage page;
		page.size = QSizeF(412, 212);
		page.columns = 2;
		auto cells = page.cells(3);
		check(cells.size() == 3 && cells[0] == QRectF(0, 0, 200, 100) && cells[1] == QRectF(212, 0, 200, 100) && cells[2] == QRectF(0, 112, 200, 100),
		      "a page of two columns");
		page.widths = { 3, 1 };
		page.heights = { 1, 3 };
		cells = page.cells(4);
		check(cells[3] == QRectF(312, 62, 100, 150), "a page with columns and rows of different sizes");
		check(figureLetter(0) == "(a)" && figureLetter(25) == "(z)" && figureLetter(26) == "(aa)", "the letters of figures");
		std::vector<Figure> figures(4);
		const Qt::GlobalColor colors[] = { Qt::red, Qt::green, Qt::blue, Qt::black };
		for (size_t i = 0; i < 4; i++)
		{
			figures[i].size = QSizeF(10, 10);
			figures[i].paint = [color = colors[i]](QPainter &p) { p.fillRect(0, 0, 10, 10, color); };
		}
		page.dpi = 72;
		const QImage image = figureImage(figurePage(std::move(figures), page));
		check(image.pixelColor(150, 25) == Qt::red && image.pixelColor(330, 25) == Qt::green && image.pixelColor(150, 190) == Qt::blue
		      && image.pixelColor(330, 190) == Qt::black && image.pixelColor(306, 25) == Qt::white, "each figure is drawn in its place");
	}

	// ── Plots, spectra and tables ────────────────────────────────────────────────────────────────────────────────────
	{
		auto sound = Handle<Sound>::make(nullptr, filesystem::join(data_dir, "vowel_f500_1500_2500.wav"));
		sound->open();
		{
			SignalFigureSpec spec;
			spec.t2 = sound->duration();
			spec.panels.resize(1);
			SignalFigureDialog dialog(spec, sound, Handle<Annotation>(), nullptr, "vowel");
			QPushButton *button = nullptr;
			for (auto *b : dialog.findChildren<QPushButton *>())
				if (b->text().startsWith("Save")) button = b;
			dialog.show();
			// The figure is computed in the background.
			QElapsedTimer clock;
			clock.start();
			while (button && !button->isEnabled() && clock.elapsed() < 30000) QApplication::processEvents(QEventLoop::AllEvents, 50);
			check(button && button->isEnabled(), "the dialog of signal figures can save");
			QAction save;
			QObject::connect(&save, &QAction::triggered, button, &QPushButton::click);
			QTemporaryDir out;
			choose(&save, out.filePath("vowel.tiff"));
			check(QImageReader(out.filePath("vowel.tiff")).format() == "tiff", "the dialog of signal figures saves a TIFF file");
			check(Settings::get_string("figure", "format") == "tiff", "and remembers the format");
			choose(&save, out.filePath("again"));
			check(QImageReader(out.filePath("again.tif")).format() == "tiff", "which is the default the next time");
		}
		SpectrumView view(Handle<Spectrum>::make(nullptr, sound, 1, 0.4, 0.45, speech::WindowType::Gaussian, 2, 50.0, 0.0, 70.0, 18),
		                  SpectrumDisplayMode::Both);
		view.show();
		checkFormats(view.figure(), dir.filePath("spectrum"), "a spectrum");
		int menus = 0;
		for (auto *menu : view.findChildren<QMenu *>()) menus += formatCount(menu) == 4;
		check(menus == 1, "the spectrum window offers the four formats");
	}
	{
		String path = Project::get()->import_file(filesystem::join(data_dir, "gaussian_f1.csv"));
		Handle<DataTable> vowels;
		for (auto &ds : Project::get()->get_datasets())
			if (ds->path() == path) { ds->open(); vowels = Handle<DataTable>(ds.get()); }

		PlotWidget plot;
		plot.resize(640, 400);
		check(plot.figure().isEmpty(), "an empty plot is not a figure");
		ExploreSpec spec;
		spec.type = ExplorePlotType::BoxPlot;
		spec.x = "vowel";
		spec.y = "f1";
		spec.group = "gender";
		ExplorePlotter(spec, vowels.get()).render(&plot);
		checkFormats(plot.figure(), dir.filePath("plot"), "a plot");

		auto analysis = Handle<Analysis>::make(nullptr, vowels);
		analysis->fit("f1 ~ vowel", "gaussian");
		analysis->fit("f1 ~ vowel * gender", "gaussian");
		AnalysisView view(analysis);
		view.resize(1200, 800);
		view.show();
		QApplication::processEvents();
		int menus = 0;
		for (auto *menu : view.findChildren<QMenu *>()) menus += formatCount(menu) == 4;
		check(menus == 6, "summary, comparison, post-hoc, diagnostics, effects, explore: four formats each (" + std::to_string(menus) + ")");
		for (auto slot : { "onDetachEdaPlot", "onDetachDiagPlot", "onDetachEffectsPlot" }) QMetaObject::invokeMethod(&view, slot);
		menus = 0;
		for (auto *menu : view.findChildren<QMenu *>()) menus += formatCount(menu) == 4;
		check(menus >= 7, "and the windows of detached plots (" + std::to_string(menus - 6) + ")");

		// Saved figures are the same in the dark theme.
		ReportView *shown = nullptr;
		for (auto *report : view.findChildren<ReportView *>())
			if (!report->figure().isEmpty()) shown = report;
		if (shown)
		{
			Theme::instance().setMode(ThemeMode::Light);
			const QImage light = figureImage(shown->figure()), light_plot = figureImage(plot.figure());
			Theme::instance().setMode(ThemeMode::Dark);
			const QImage dark = figureImage(shown->figure()), dark_plot = figureImage(plot.figure());
			light.save(dir.filePath("theme_light.png"));
			dark.save(dir.filePath("theme_dark.png"));
			check(Theme::isDark(), "the dark theme is on");
			check(dark == light, "the dark theme does not change a saved table");
			check(dark_plot == light_plot, "the dark theme does not change a saved plot");

			// The same with an accent colour other than the default, which is the system's on macOS.
			const QString accent = Theme::instance().accentSetting();
			Theme::instance().setAccent(accent == "violet" ? "teal" : "violet");
			const QImage dark_accent = figureImage(shown->figure());
			Theme::instance().setMode(ThemeMode::Light);
			check(figureImage(shown->figure()) == dark_accent, "nor with another accent colour");
			Theme::instance().setAccent(accent);
			Theme::instance().setMode(ThemeMode::Dark);
		}

		int reports = 0;
		for (auto *report : view.findChildren<ReportView *>())
		{
			auto figure = report->figure();
			if (figure.isEmpty()) continue;
			reports++;
			checkFormats(figure, dir.filePath(QStringLiteral("report%1").arg(reports)), "report " + std::to_string(reports));
		}
		check(reports >= 1, "reports with a content: " + std::to_string(reports));
	}

	std::printf(g_failures ? "%d FAILURES\n" : "All tests passed.\n", g_failures);
	return g_failures != 0;
}
