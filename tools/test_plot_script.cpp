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
 * Created: 10/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of plot() in scripts against the analysis view (phon/gui/plot_script.cpp). Runs offscreen on CSV      *
 * files of test/data, given as the first argument.                                                                    *
 *                                                                                                                     *
 * A plot set in the Explore, Effects or Diagnostics tab is copied as a script (Copy as script), and the script is     *
 * run: the plot it draws must be the tab's, i.e. have the same summary table, and copy as the same script. Each       *
 * plot is also set in a tab from a spec (what view() does in scripts), and read back from the tab unchanged.          *
 * The charts pooled with Pool by, in one panel or faceted, are compared with those of a table of the means, and so    *
 * are the boxplots, means and trajectories.                                                                           *
 * In a faceted plot, a group has the colour of the legend, and a style its shape, in every panel.                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontComboBox>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QTransform>
#include <QXmlStreamReader>
#include <phon/runtime.hpp>
#include <phon/analysis/speech_utils.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/plot_script.hpp>
#include <phon/gui/theme/plot_palette.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/xlsx.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static std::string str(const QString &s)
{
	return s.toStdString();
}

static bool same(const ExploreSummary &a, const ExploreSummary &b)
{
	return a.headers == b.headers && a.rows == b.rows && a.key_count == b.key_count;
}

// The plot drawn by the last view() of a script.
static ScriptPlot g_viewed;
static bool g_was_viewed = false;

// Run a script copied from a tab; false (with the error printed) if it fails.
static bool run(Runtime &rt, const QString &script)
{
	g_was_viewed = false;
	try
	{
		rt.do_string(String(script.toUtf8().constData()));
	}
	catch (std::exception &e)
	{
		std::printf("  script failed: %s\n%s\n", e.what(), script.toUtf8().constData());
		return false;
	}
	return g_was_viewed;
}

// Set an Explore plot in the tab, copy it as a script and run the script.
static void roundTrip(Runtime &rt, AnalysisView &view, const ExploreSpec &spec, const std::string &what)
{
	view.setExploreSpec(spec);
	ExploreSpec shown = view.exploreSpec();
	check(exploreSpecToScript(shown, "data") == exploreSpecToScript(spec, "data"),
	      what + ": the tab shows the spec it was given");

	QString script = view.plotScript(AnalysisView::Page::Exploration);
	bool ran = run(rt, script);
	check(ran, what + ": the copied script runs");
	if (!ran) return;
	check(exploreSpecToScript(g_viewed.spec, "data") == exploreSpecToScript(shown, "data"),
	      what + ": the script draws the tab's plot");
	ExplorePlotter tab(shown, view.analysis()->data());
	check(same(tab.summary(), g_viewed.summary), what + ": same summary as the tab");
	check(!g_viewed.summary.isEmpty(), what + ": the summary is not empty");
}

// ── Pool by ──────────────────────────────────────────────────────────────────────────────────────────────────────────

struct Token
{
	std::string task, speaker, vowel, word;
	double f[3] = { 0, 0, 0 };
	bool has_f1 = true;
};

// Formants of 9 speakers, 3 vowels and 2 tasks: 5 tokens per cell in a shuffled order, some without a speaker or F1.
static std::vector<Token> simulateTokens()
{
	const char *vowels[] = { "i", "a", "u" };
	const double centre[3][3] = { { 300, 2300, 3000 }, { 750, 1400, 2500 }, { 330, 900, 2300 } };
	std::mt19937 gen(17);
	auto noise = [&gen](double range) { return range * (double(gen() % 10001) / 5000.0 - 1.0); };
	std::vector<Token> tokens;
	for (int t = 0; t < 2; t++)
		for (int s = 0; s < 9; s++)
		{
			double shift = noise(0.1);
			for (int v = 0; v < 3; v++)
				for (int k = 0; k < 5; k++)
				{
					Token tok;
					tok.task = t ? "talk" : "read";
					tok.speaker = "s" + std::to_string(s + 1);
					tok.vowel = vowels[v];
					tok.word = k < 2 ? "w1" : "w2";
					for (int a = 0; a < 3; a++)
						tok.f[a] = centre[v][a] * (1.0 + shift + noise(0.1) + (t ? 0.05 : 0.0));
					tokens.push_back(tok);
				}
		}
	for (size_t i = tokens.size() - 1; i > 0; i--) std::swap(tokens[i], tokens[gen() % (i + 1)]);
	tokens[5].speaker.clear();
	tokens[40].speaker.clear();
	tokens[60].has_f1 = false;
	return tokens;
}

// The means of the tokens per speaker, and per task and vowel if asked, in the order in which the cells first appear.
static std::vector<Token> poolTokens(const std::vector<Token> &tokens, bool by_task, bool by_vowel)
{
	struct Cell { double sum[3] = { 0, 0, 0 }; int n = 0, w2 = 0; size_t pos = 0; };
	std::map<std::string, Cell> cells;
	std::vector<Token> means;
	for (auto &tok : tokens)
	{
		if (tok.speaker.empty() || !tok.has_f1) continue;
		auto &c = cells[tok.speaker + "/" + (by_task ? tok.task : "") + "/" + (by_vowel ? tok.vowel : "")];
		if (c.n == 0) { c.pos = means.size(); means.push_back(tok); }
		for (int a = 0; a < 3; a++) c.sum[a] += tok.f[a];
		c.n++;
		if (tok.word == "w2") c.w2++;
		for (int a = 0; a < 3; a++) means[c.pos].f[a] = c.sum[a] / c.n;
		means[c.pos].word = 2 * c.w2 > c.n ? "w2" : "w1";   // the most frequent label
	}
	return means;
}

static void writeTokens(const QString &path, const std::vector<Token> &tokens)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) { std::fprintf(stderr, "cannot write the simulated tokens\n"); std::exit(2); }
	file.write("task\tspeaker\tvowel\tword\tF1\tF2\tF3\n");
	for (auto &tok : tokens)
	{
		auto num = [](double v) { return QByteArray::number(v, 'g', 17); };
		file.write(QByteArray::fromStdString(tok.task + "\t" + tok.speaker + "\t" + tok.vowel + "\t" + tok.word) + "\t"
		           + (tok.has_f1 ? num(tok.f[0]) : QByteArray()) + "\t" + num(tok.f[1]) + "\t" + num(tok.f[2]) + "\n");
	}
}

struct Drawing
{
	QImage image;
	QString title;
	int clicks = 0;           // positions of a grid over the plot where a click opens a row
	ExploreSummary summary;
};

static Drawing draw(const ExploreSpec &spec, const DataTable *data)
{
	Drawing d;
	PlotWidget plot;
	plot.resize(900, 500);
	ExplorePlotter plotter(spec, data);
	plotter.render(&plot);
	d.title = plot.title();
	d.summary = plotter.summary();
	d.image = plot.grab().toImage();
	QObject::connect(&plot, &PlotWidget::pointClicked, [&d](intptr_t) { d.clicks++; });
	for (int x = 0; x < plot.width(); x += 4)
		for (int y = 0; y < plot.height(); y += 4)
			for (auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
			{
				QMouseEvent e(type, QPointF(x, y), plot.mapToGlobal(QPointF(x, y)), Qt::LeftButton,
				              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(&plot, &e);
			}
	return d;
}

// A chart pooled by speaker is the chart of the table of the speakers' means: same points, axes, fits and ellipses,
// and same summary (but for the rows left out, which the table of means does not have).
static void checkPooled(ExploreSpec spec, const DataTable *tokens, const DataTable *means, const std::string &what)
{
	auto raw = draw(spec, tokens);
	spec.pool = "speaker";
	auto pooled = draw(spec, tokens);
	check(pooled.title == raw.title + " [pooled by speaker]", what + ": the title says so");
	check(raw.clicks > 0 && pooled.clicks == 0, what + ": pooled points are not clickable");

	spec.custom.title = "Means";
	pooled = draw(spec, tokens);
	spec.pool.clear();
	raw = draw(spec, tokens);
	auto expected = draw(spec, means);
	check(pooled.image != raw.image, what + ": not the chart of the tokens");
	check(pooled.image == expected.image, what + ": the chart of the means");

	auto summary = pooled.summary;
	if (!summary.headers.isEmpty() && summary.headers.last() == "Missing")
	{
		summary.headers.removeLast();
		if (!summary.rows.empty()) summary.rows[0].removeLast();
	}
	check(same(summary, expected.summary) && !summary.isEmpty(), what + ": the summary of the means");
}

// The summary of a plot pooled by speaker without its number of tokens: the number of speakers takes its place, as in
// the summary of a table of the speakers' means. Without the rows left out either.
static ExploreSummary unitSummary(ExploreSummary summary)
{
	const auto units = summary.headers.indexOf("N(speaker)");
	if (units < 1) return {};
	summary.headers.removeAt(units);
	for (auto &row : summary.rows) row.removeAt(units - 1);
	if (summary.headers.last() == "Missing")
	{
		summary.headers.removeLast();
		if (!summary.rows.empty()) summary.rows[0].removeLast();
	}
	return summary;
}

// The text shown when the mouse is over a plot, at each position of a grid.
static std::set<std::string> hoverTexts(const ExploreSpec &spec, const DataTable *data, bool &clickable)
{
	PlotWidget plot;
	plot.resize(900, 500);
	ExplorePlotter(spec, data).render(&plot);
	plot.show();
	plot.grab();
	std::set<std::string> texts;
	clickable = false;
	for (int x = 0; x < plot.width(); x += 5)
		for (int y = 0; y < plot.height(); y += 5)
		{
			QMouseEvent e(QEvent::MouseMove, QPointF(x, y), plot.mapToGlobal(QPointF(x, y)), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(&plot, &e);
			if (plot.cursor().shape() == Qt::PointingHandCursor) clickable = true;
			if (QToolTip::isVisible()) texts.insert(str(QToolTip::text()));
		}
	QToolTip::hideText();
	return texts;
}

// ── Facets ───────────────────────────────────────────────────────────────────────────────────────────────────────────

struct Row { std::string panel, vowel, gender, word; double x = 0, y = 0; int binary = 0, time = 0; };

static void writeRows(const QString &path, const std::vector<Row> &rows)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) { std::fprintf(stderr, "cannot write the facet table\n"); std::exit(2); }
	file.write("panel\tvowel\tgender\tword\tx\ty\tbinary\ttime\ttrack\n");
	for (auto &r : rows)
		file.write(QByteArray::fromStdString(r.panel + "\t" + r.vowel + "\t" + r.gender + "\t" + r.word) + "\t"
		           + QByteArray::number(r.x, 'g', 17) + "\t" + QByteArray::number(r.y, 'g', 17) + "\t"
		           + QByteArray::number(r.binary) + "\t" + QByteArray::number(r.time) + "\t"
		           + QByteArray::fromStdString(r.panel + r.vowel + r.gender) + "\n");
}

// The tokens of one panel: six points per vowel and gender, far enough from one another not to overlap.
static std::vector<Row> panelRows(const std::string &panel, const std::vector<std::string> &vowels,
                                  const std::vector<std::string> &genders)
{
	const std::map<std::string, std::pair<double, double>> centre = {
		{ "i", { 2200, 300 } }, { "a", { 1450, 700 } }, { "u", { 700, 350 } } };
	std::vector<Row> rows;
	for (auto &v : vowels)
		for (auto &g : genders)
			for (int k = 0; k < 6; k++)
			{
				Row r;
				r.panel = panel;
				r.vowel = v;
				r.gender = g;
				r.word = k % 2 ? "w2" : "w1";
				r.x = centre.at(v).first + 90 * std::cos(k * M_PI / 3);
				r.y = centre.at(v).second + (g == "m" ? 150 : 0) + 35 * std::sin(k * M_PI / 3 + 0.3);
				r.binary = k < (g == "m" ? 4 : 3);
				r.time = k;
				rows.push_back(r);
			}
	return rows;
}

// Hue of a pixel drawn in a group's colour, or -1 (background, text, axes).
static int hueOf(QRgb pixel)
{
	QColor c(pixel);
	return c.hsvSaturation() > 45 ? c.hsvHue() : -1;
}

static bool sameHue(int a, int b)
{
	int d = std::abs(a - b);
	return std::min(d, 360 - d) <= 12;
}

// The hue at the point of each row that a click opens.
static std::map<intptr_t, int> rowHues(const ExploreSpec &spec, const DataTable *data)
{
	PlotWidget plot;
	plot.resize(900, 500);
	ExplorePlotter(spec, data).render(&plot);
	QImage image = plot.grab().toImage();
	struct Sum { double x = 0, y = 0; int n = 0; };
	std::map<intptr_t, Sum> sums;
	int cx = 0, cy = 0;
	QObject::connect(&plot, &PlotWidget::pointClicked, [&](intptr_t row) {
		auto &s = sums[row];
		s.x += cx; s.y += cy; s.n++;
	});
	for (cx = 0; cx < plot.width(); cx += 2)
		for (cy = 0; cy < plot.height(); cy += 2)
			for (auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
			{
				QMouseEvent e(type, QPointF(cx, cy), plot.mapToGlobal(QPointF(cx, cy)), Qt::LeftButton,
				              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(&plot, &e);
			}
	std::map<intptr_t, int> hues;
	for (auto &[row, s] : sums)
		hues[row] = hueOf(image.pixel(int(std::lround(s.x / s.n)), int(std::lround(s.y / s.n))));
	return hues;
}

// A faceted plot of two panels side by side: the hues of its legend from top to bottom, and of each panel.
struct FacetHues
{
	std::vector<int> legend;
	std::set<int> panel[2];   // indices into the legend
	int leftmost = -1;        // that of the first group from the left in the second panel
};

static FacetHues facetHues(const QImage &image)
{
	FacetHues out;
	auto coloured = [&](int x) {
		for (int y = 0; y < image.height(); y++)
			if (hueOf(image.pixel(x, y)) >= 0) return true;
		return false;
	};
	// The legend's swatches are the rightmost coloured pixels.
	int right = image.width() - 1;
	while (right > 0 && !coloured(right)) right--;
	int left = right;
	while (left > 0 && coloured(left - 1)) left--;
	for (int y = 1; y < image.height(); y++)
	{
		int hue = hueOf(image.pixel((left + right) / 2, y));
		if (hue >= 0 && hueOf(image.pixel((left + right) / 2, y - 1)) < 0) out.legend.push_back(hue);
	}
	// The panels start at the same distance from the left edge whatever the plot, and end just before the legend.
	// Where two groups overlap, their colours blend: hues that the legend does not have are left out.
	const int middle = (65 + left - 14) / 2;
	std::map<std::pair<int, int>, int> counts;
	for (int x = 0; x < left - 1; x++)
		for (int y = 0; y < image.height(); y++)
		{
			int hue = hueOf(image.pixel(x, y));
			if (hue < 0) continue;
			int index = -1;
			for (size_t i = 0; i < out.legend.size(); i++)
				if (sameHue(hue, out.legend[i])) index = int(i);
			if (index >= 0 && ++counts[{ x < middle ? 0 : 1, index }] == 12) out.panel[x < middle ? 0 : 1].insert(index);
			if (index >= 0 && x >= middle && out.leftmost < 0) out.leftmost = index;
		}
	return out;
}

// The texts of a plot of the given size, with the rectangle that each takes, read from its SVG export.
struct PlotText { QString text; QRectF rect; };

static std::vector<PlotText> svgTexts(const QString &path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return {};
	QXmlStreamReader xml(&file);
	std::vector<QTransform> transforms(1);
	std::vector<PlotText> texts;
	while (!xml.atEnd())
	{
		xml.readNext();
		if (xml.isEndElement() && xml.name() == QLatin1String("g")) transforms.pop_back();
		if (!xml.isStartElement()) continue;
		const auto attributes = xml.attributes();
		if (xml.name() == QLatin1String("g"))
		{
			QTransform t = transforms.back();
			auto m = attributes.value("transform").toString();
			if (m.startsWith("matrix("))
			{
				auto v = m.mid(7).chopped(1).split(',');
				t = QTransform(v[0].toDouble(), v[1].toDouble(), v[2].toDouble(), v[3].toDouble(), v[4].toDouble(), v[5].toDouble());
			}
			transforms.push_back(t);
		}
		else if (xml.name() == QLatin1String("text"))
		{
			const double x = attributes.value("x").toDouble(), y = attributes.value("y").toDouble();
			QFont font;
			font.setPixelSize(attributes.value("font-size").toInt());
			font.setBold(attributes.value("font-weight").toInt() > 500);
			const QString family = attributes.value("font-family").toString().section('\'', 1, 1);
			if (!family.isEmpty()) font.setFamily(family);
			const QString text = xml.readElementText().trimmed();
			// The height of the digits and capitals, about three quarters of the size of the font.
			const double h = font.pixelSize() * 0.73;
			if (!text.isEmpty())
				texts.push_back({ text, transforms.back().mapRect(QRectF(x, y - h, QFontMetricsF(font).horizontalAdvance(text), h)) });
		}
	}
	return texts;
}

static std::vector<PlotText> plotTexts(const ExploreSpec &spec, const DataTable *data, QSize size)
{
	PlotWidget plot;
	plot.resize(size);
	ExplorePlotter(spec, data).render(&plot);
	QTemporaryDir dir;
	saveFigure(dir.filePath("plot.svg"), plot.figure());
	return svgTexts(dir.filePath("plot.svg"));
}

// The horizontal and vertical lines of the user in a plot: the centers of the rows and of the columns of the image that
// have at least `least` pixels of their color.
struct DrawnLines { std::vector<double> rows, columns; };

static DrawnLines drawnLines(const QImage &image, int least = 100)
{
	const QColor color = plotPalette(false).refline;
	auto find = [&](int n, int length, auto pixel) {
		std::vector<double> centers;
		int start = -1;
		for (int i = 0; i <= n; i++)
		{
			int count = 0;
			for (int k = 0; i < n && k < length; k++)
			{
				const QColor c(pixel(i, k));
				count += std::abs(c.red() - color.red()) + std::abs(c.green() - color.green()) + std::abs(c.blue() - color.blue()) < 120;
			}
			if (count >= least && start < 0) start = i;
			if (count < least && start >= 0)
			{
				centers.push_back((start + i - 1) / 2.0);
				start = -1;
			}
		}
		return centers;
	};
	DrawnLines lines;
	lines.rows = find(image.height(), image.width(), [&](int y, int x) { return image.pixel(x, y); });
	lines.columns = find(image.width(), image.height(), [&](int x, int y) { return image.pixel(x, y); });
	return lines;
}

// The places where a click opens each row: the centres of its points, one for each panel that shows it.
struct Place { double x = 0, y = 0; int hue = -1; };

static std::map<intptr_t, std::vector<Place>> rowPlaces(const ExploreSpec &spec, const DataTable *data)
{
	PlotWidget plot;
	plot.resize(900, 600);
	ExplorePlotter(spec, data).render(&plot);
	const QImage image = plot.grab().toImage();
	struct Blob { double x, y; int n; };
	std::map<intptr_t, std::vector<Blob>> blobs;
	int cx = 0, cy = 0;
	QObject::connect(&plot, &PlotWidget::pointClicked, [&](intptr_t row) {
		auto &all = blobs[row];
		for (auto &b : all)
			if (std::hypot(b.x / b.n - cx, b.y / b.n - cy) < 14)
			{
				b.x += cx; b.y += cy; b.n++;
				return;
			}
		all.push_back({ double(cx), double(cy), 1 });
	});
	for (cx = 0; cx < plot.width(); cx += 2)
		for (cy = 0; cy < plot.height(); cy += 2)
			for (auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
			{
				QMouseEvent e(type, QPointF(cx, cy), plot.mapToGlobal(QPointF(cx, cy)), Qt::LeftButton,
				              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(&plot, &e);
			}
	std::map<intptr_t, std::vector<Place>> places;
	for (auto &[row, all] : blobs)
		for (auto &b : all)
		{
			const double x = b.x / b.n, y = b.y / b.n;
			places[row].push_back({ x, y, hueOf(image.pixel(int(std::lround(x)), int(std::lround(y)))) });
		}
	return places;
}

// Whether no text of the plot touches another one, or runs out of the plot.
static bool textsApart(const std::vector<PlotText> &texts, QSize size, const std::string &what)
{
	bool ok = texts.size() > 8;
	for (size_t i = 0; i < texts.size(); i++)
	{
		const auto &a = texts[i];
		if (!QRectF(QPointF(0, 0), size).adjusted(-1, -1, 1, 1).contains(a.rect))
		{
			std::printf("  %s: \"%s\" runs out of the plot\n", what.c_str(), qPrintable(a.text));
			ok = false;
		}
		for (size_t k = i + 1; k < texts.size(); k++)
			if (a.rect.intersects(texts[k].rect))
			{
				std::printf("  %s: \"%s\" and \"%s\" overlap\n", what.c_str(), qPrintable(a.text), qPrintable(texts[k].text));
				ok = false;
			}
	}
	return ok;
}

// Whether the two panels of a faceted plot have the same drawing, down to the pixels.
static bool samePanels(const QImage &image)
{
	const int top = 70, bottom = image.height() - 70, width = 330;
	for (int x0 = 70; x0 < 90; x0 += 19)
		for (int shift = width + 10; x0 + shift + width < image.width(); shift++)
		{
			bool same = true;
			for (int y = top; y < bottom && same; y++)
				for (int x = x0; x < x0 + width && same; x++)
				{
					QRgb a = image.pixel(x, y), b = image.pixel(x + shift, y);
					same = std::abs(qRed(a) - qRed(b)) <= 6 && std::abs(qGreen(a) - qGreen(b)) <= 6
					       && std::abs(qBlue(a) - qBlue(b)) <= 6;
				}
			if (same) return true;
		}
	return false;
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
	// Absolute, as the paths of the files of a project are.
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
	Project::initialize(rt);   // fit(), get_dataset()...
	Settings::initialize(&rt, String(argv[0]));
	registerPlotFunctions(rt, [](const ScriptPlot &plot) { g_viewed = plot; g_was_viewed = true; });

	auto *project = Project::get();
	auto open_path = [&](const String &file) -> Handle<DataTable> {
		String path = project->import_file(file);
		for (auto &ds : project->get_datasets())
			if (ds->path() == path) { ds->open(); return Handle<DataTable>(ds.get()); }
		std::fprintf(stderr, "cannot open %s\n", file.data());
		std::exit(2);
	};
	auto open = [&](const char *name) { return open_path(filesystem::join(data_dir, name)); };
	auto vowels = open("gaussian_f1.csv");
	auto gam = open("gam_test.csv");
	auto tracks = open("gam_ar.csv");

	// ── Explore ──────────────────────────────────────────────────────────────────────────────────────────────────────

	{
		AnalysisView view(Handle<Analysis>::make(nullptr, vowels));

		ExploreSpec h;
		h.type = ExplorePlotType::Histogram;
		h.x = "f1";
		h.group = "gender";
		h.hist_show = "both";
		h.bins = 15;
		h.bandwidth = 1.5;
		roundTrip(rt, view, h, "histogram with density curves");

		ExploreSpec m;
		m.type = ExplorePlotType::Means;
		m.x = "vowel";
		m.y = "f1";
		m.group = "gender";
		m.error_bar = eda::ErrorBar::SE;
		m.custom.title = "F1 \"means\"";
		m.custom.y_min = 100;
		m.custom.y_max = 600;
		roundTrip(rt, view, m, "means plot with title and Y range");

		// The button that saves the summary: a click uses the default format, and the menu of its arrow has both, starting
		// with the default one.
		{
			view.setExploreSpec(m);
			auto *button = view.findChild<QToolButton *>("save_eda_summary");
			check(button && button->menu() && button->popupMode() == QToolButton::MenuButtonPopup, "summary: the button has an arrow");
			if (!button || !button->menu()) return 1;
			auto first_format = [&] {
				emit button->menu()->aboutToShow();
				check(button->menu()->actions().size() == 2, "summary: the menu has two formats");
				return button->menu()->actions()[0]->text();
			};
			QTemporaryDir dir;
			// Answer the file dialog, then the question about the project.
			auto answer = [&dir](const char *name, const char *filter) {
				const QString file = dir.filePath(name);
				QTimer::singleShot(0, [file, filter]() {
					auto *files = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
					check(files && files->nameFilters().value(0).contains(filter), std::string("summary: the dialog starts with ") + filter);
					if (!files) std::exit(1);
					QTimer::singleShot(0, []() {
						if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->button(QMessageBox::No)->click();
					});
					files->selectFile(file);
					static_cast<QDialog *>(files)->accept();
				});
			};
			check(first_format().startsWith("Excel"), "summary: XLSX comes first by default");
			answer("click", "*.xlsx");
			button->click();
			check(utils::XlsxReader(String(dir.filePath("click.xlsx").toUtf8().constData())).sheets()[0].name == "Summary", "summary: a click saves in XLSX");
			answer("menu", "*.csv");
			button->menu()->actions()[1]->trigger();
			check(QFileInfo(dir.filePath("menu.csv")).size() > 0, "summary: the menu saves in CSV");
			Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("csv"));
			check(first_format().startsWith("CSV"), "summary: CSV comes first if it is the default format");
			answer("click2", "*.csv");
			button->click();
			check(QFileInfo(dir.filePath("click2.csv")).size() > 0, "summary: a click saves in CSV");
			Settings::set_value(TABLE_FORMAT_SETTING[0], TABLE_FORMAT_SETTING[1], String("xlsx"));
		}

		ExploreSpec b;
		b.type = ExplorePlotType::BarChart;
		b.x = "vowel";
		b.group = "gender";
		b.bar_layout = PlotWidget::BarLayout::Fill;
		roundTrip(rt, view, b, "100 % bars");

		ExploreSpec box;
		box.type = ExplorePlotType::BoxPlot;
		box.y = "f1";   // a single variable, set through Y
		box.points = true;
		roundTrip(rt, view, box, "boxplot of a single variable set through Y");

		ExploreSpec hm;
		hm.type = ExplorePlotType::Heatmap;
		hm.x = "gender";
		hm.y = "vowel";
		hm.facet = "speaker";
		hm.custom.facet_ncols = 5;
		roundTrip(rt, view, hm, "faceted heatmap");

		ExploreSpec a;
		a.x = "vowel";
		a.y = "f1";
		roundTrip(rt, view, a, "auto");
	}
	{
		AnalysisView view(Handle<Analysis>::make(nullptr, gam));

		ExploreSpec s;
		s.type = ExplorePlotType::Scatter;
		s.x = "duration";
		s.y = "y_gauss";
		s.group = "vowel";
		s.loess = true;
		s.span = 0.5;
		s.ellipses = true;
		s.ellipse_level = 90;
		s.custom.x_min = 50;
		s.custom.x_max = 250;
		roundTrip(rt, view, s, "scatter with LOESS and ellipses");

		ExploreSpec f;
		f.type = ExplorePlotType::FormantChart;
		f.formant_pair = FormantPair::F1F2F3;
		f.x = "duration";
		f.y = "y_gauss";
		f.z = "age";
		f.group = "vowel";
		f.means = true;
		f.ellipses = true;
		f.yaw = 0.8;
		f.pitch = 0.2;
		roundTrip(rt, view, f, "3D formant chart with its view");

		ExploreSpec f2;
		f2.type = ExplorePlotType::FormantChart;
		f2.x = "duration";
		f2.y = "y_gauss";
		f2.formant_scale = FormantScale::Bark;
		f2.label = "vowel";
		roundTrip(rt, view, f2, "formant chart in Bark with labels");
	}
	{
		AnalysisView view(Handle<Analysis>::make(nullptr, tracks));

		ExploreSpec t;
		t.type = ExplorePlotType::Trajectory;
		t.x = "time";
		t.y = "y";
		t.series = "series";
		t.group = "vowel";
		t.align = eda::TimeAlignment::Normalized;
		t.centre = "median";
		t.tracks = false;
		roundTrip(rt, view, t, "trajectories");
	}

	// ── Pool by, in one panel and faceted ────────────────────────────────────────────────────────────────────────────

	{
		QTemporaryDir dir;
		const auto all = simulateTokens();
		auto table = [&](const QString &name, const std::vector<Token> &rows) {
			QString path = dir.filePath(name);
			writeTokens(path, rows);
			return open_path(String(path.toUtf8().constData()));
		};
		auto tokens = table("tokens.csv", all);

		for (bool faceted : { false, true })
		{
			const std::string panels = faceted ? "faceted " : "";
			const QString suffix = faceted ? "_by_task.csv" : ".csv";
			auto by_speaker = table("speakers" + suffix, poolTokens(all, faceted, false));
			auto by_vowel = table("vowels" + suffix, poolTokens(all, faceted, true));

			ExploreSpec s;
			s.type = ExplorePlotType::Scatter;
			s.x = "F2";
			s.y = "F1";
			if (faceted) s.facet = "task";
			checkPooled(s, tokens.get(), by_speaker.get(), panels + "scatter");
			s.regression = true;
			s.loess = true;
			s.span = 1;
			checkPooled(s, tokens.get(), by_speaker.get(), panels + "scatter with fits");
			s.loess = false;
			s.label = "word";
			checkPooled(s, tokens.get(), by_speaker.get(), panels + "scatter with labels");
			s.label.clear();
			s.group = "vowel";
			checkPooled(s, tokens.get(), by_vowel.get(), panels + "grouped scatter with fits");

			// The regression line of an ungrouped scatter is drawn.
			s.group.clear();
			auto with_line = draw(s, tokens.get());
			s.regression = false;
			check(with_line.image != draw(s, tokens.get()).image, panels + "scatter: the regression line is drawn");

			ExploreSpec f;
			f.type = ExplorePlotType::FormantChart;
			f.x = "F2";
			f.y = "F1";
			if (faceted) f.facet = "task";
			f.group = "vowel";
			f.means = true;
			f.ellipses = true;
			checkPooled(f, tokens.get(), by_vowel.get(), panels + "formant chart with ellipses");
			f.formant_scale = FormantScale::Hz;
			f.label = "vowel";
			checkPooled(f, tokens.get(), by_vowel.get(), panels + "formant chart with labels");

			if (!faceted)
			{
				f.formant_pair = FormantPair::F1F2F3;
				f.z = "F3";
				checkPooled(f, tokens.get(), by_vowel.get(), "3D formant chart");
				f.label = "word";
				checkPooled(f, tokens.get(), by_vowel.get(), "3D formant chart with labels that vary");
			}

			// The boxes, means and mean bars of the speakers' means.
			ExploreSpec box;
			box.type = ExplorePlotType::BoxPlot;
			box.x = "vowel";
			box.y = "F1";
			box.points = true;
			if (faceted) box.facet = "task";
			ExploreSpec m = box;
			m.type = ExplorePlotType::Means;
			ExploreSpec bars = box;
			bars.type = ExplorePlotType::BarChart;
			for (auto [spec, what] : { std::make_pair(box, "boxplot"), std::make_pair(m, "means"), std::make_pair(bars, "bars of means") })
			{
				const std::string name = panels + what;
				spec.custom.title = "Means";
				auto expected = draw(spec, by_vowel.get());
				auto raw = draw(spec, tokens.get());
				spec.pool = "speaker";
				auto pooled = draw(spec, tokens.get());
				check(same(unitSummary(pooled.summary), expected.summary) && !expected.summary.isEmpty(), name + ": the summary of the means");
				check(pooled.image != raw.image, name + ": not the plot of the tokens");
				check(pooled.clicks == 0, name + ": the means are not clickable");
				if (spec.type == ExplorePlotType::BoxPlot) check(pooled.image == expected.image, name + ": the plot of the means");
			}
			box.x.clear();   // a single variable
			box.custom.title = "Means";
			auto expected = draw(box, by_speaker.get());
			box.pool = "speaker";
			auto pooled = draw(box, tokens.get());
			check(pooled.image == expected.image, panels + "boxplot of a single variable: the plot of the means");
		}

		AnalysisView view(Handle<Analysis>::make(nullptr, tokens));
		ExploreSpec f;
		f.type = ExplorePlotType::FormantChart;
		f.x = "F2";
		f.y = "F1";
		f.group = "vowel";
		f.facet = "task";
		f.pool = "speaker";
		roundTrip(rt, view, f, "faceted formant chart pooled by speaker");

		// The lines of the speakers: hovering one shows its name, which is not a link to the data.
		ExploreSpec m;
		m.type = ExplorePlotType::Means;
		m.x = "vowel";
		m.y = "F1";
		m.group = "task";
		m.pool = "speaker";
		bool clickable = false;
		auto texts = hoverTexts(m, tokens.get(), clickable);
		check(texts.count("speaker: s1\ntask: read") && texts.count("speaker: s9\ntask: talk"), "means: the names of the speakers");
		check(!clickable, "means: the lines of the speakers are not links");
		auto with_lines = draw(m, tokens.get());
		m.tracks = false;
		check(with_lines.image != draw(m, tokens.get()).image && hoverTexts(m, tokens.get(), clickable).empty(), "means: Tracks hides the lines");
		m.tracks = true;
		roundTrip(rt, view, m, "means pooled by speaker");
		m.tracks = false;
		roundTrip(rt, view, m, "means pooled by speaker, without lines");
		ExploreSpec b = m;
		b.type = ExplorePlotType::BoxPlot;
		roundTrip(rt, view, b, "boxplot pooled by speaker");
		b.type = ExplorePlotType::BarChart;
		roundTrip(rt, view, b, "bars of means pooled by speaker");
		b.y.clear();   // counts: Pool by, hidden, does not apply
		view.setExploreSpec(b);
		check(!view.plotScript(AnalysisView::Page::Exploration).contains("pool"), "bars of counts: no pool in the script");
	}
	{
		auto schwa = open("binomial_schwa.csv");
		AnalysisView view(Handle<Analysis>::make(nullptr, schwa));
		ExploreSpec p;
		p.type = ExplorePlotType::Proportion;
		p.x = "position";
		p.y = "realized";
		p.group = "style";
		p.pool = "speaker";
		roundTrip(rt, view, p, "proportions pooled by speaker");
		auto headers = draw(p, schwa.get()).summary.headers;
		check(headers.contains("n") && headers.contains("N(speaker)"), "proportions pooled by speaker: tokens and speakers in the summary");
		p.pool.clear();
		p.group = "position";
		p.style = "style";
		roundTrip(rt, view, p, "proportions with Style");

		// More styles than line types: the plot is drawn, with a remark.
		p.style = "word";
		PlotWidget plot;
		ExplorePlotter plotter(p, schwa.get());
		plotter.render(&plot);
		check(plot.hasData() && plotter.hint().isEmpty() && plotter.note().contains("Facet"), "more styles than line types: a remark");
		// Choices left from another plot do not go into the script, in which they would be errors.
		p.style.clear();
		p.bins = 7;
		p.logistic = true;
		view.setExploreSpec(p);
		const QString script = view.plotScript(AnalysisView::Page::Exploration);
		check(run(rt, script) && !script.contains("bins") && !script.contains("logistic"), "proportions by category: neither bins nor curves");
	}
	{
		// Proportions against a number.
		AnalysisView view(Handle<Analysis>::make(nullptr, gam));
		ExploreSpec p;
		p.type = ExplorePlotType::Proportion;
		p.x = "duration";
		p.y = "y_bin";
		roundTrip(rt, view, p, "rates");
		auto summary = draw(p, gam.get()).summary;
		check(summary.rows.size() == 10 && summary.headers == QStringList({ "duration", "From", "To", "n", "k", "p̂", "CI₂․₅", "CI₉₇․₅" }),
		      "rates: ten bins with their limits");
		intptr_t n = 0;
		for (auto &row : summary.rows) n += row[3].toLongLong();
		check(n == gam->row_count(), "rates: every row is in a bin");
		p.bins = 6;
		p.logistic = true;
		p.group = "vowel";
		roundTrip(rt, view, p, "rates with bins and logistic curves");
		check(g_viewed.spec.bins == 6 && g_viewed.spec.logistic, "rates with bins and logistic curves: the script has them");
		summary = draw(p, gam.get()).summary;
		check(summary.headers.mid(summary.headers.size() - 3) == QStringList({ "Intercept", "Slope", "50% point" }), "rates: the curve is in the summary");
		check(summary.rows.size() > 6 && std::abs(summary.rows[0][11].toDouble() + summary.rows[0][9].toDouble() / summary.rows[0][10].toDouble())
		      < 1e-3 * std::abs(summary.rows[0][11].toDouble()), "rates: 50% point = -intercept / slope");
		ExploreSpec faceted = p;
		faceted.facet = "vowel";
		faceted.style = "vowel";
		roundTrip(rt, view, faceted, "faceted rates with Style");
		for (auto size : { QSize(900, 500), QSize(454, 340) })
		{
			const std::string name = "faceted rates, " + std::to_string(size.width()) + " pixels";
			check(textsApart(plotTexts(faceted, gam.get(), size), size, name), name + ": no label touches another one");
		}

		// The bins of a histogram do not apply to proportions, nor does the curve stay from one plot to the next.
		QComboBox *types = nullptr;
		for (auto *combo : view.findChildren<QComboBox *>())
			if (combo->findText("Formant chart") >= 0) types = combo;
		types->setCurrentIndex(types->findText("Histogram"));
		types->setCurrentIndex(types->findText("Proportion"));
		check(view.exploreSpec().bins == 0 && !view.exploreSpec().logistic, "rates: automatic bins and no curve by default");
	}
	{
		// Small data: one point per step, pooled by speaker, and a group without a curve.
		run(rt, "var data = create_dataset([\"y\", \"x\", \"g\", \"s\"], [[0, 0, 0, 1, 1, 1, 0, 1, 0, 0, 1, 1], [1, 1, 2, 2, 3, 3, 1, 2, 2, 3, 3, 3], "
		        "[\"a\", \"a\", \"a\", \"b\", \"a\", \"a\", \"b\", \"b\", \"b\", \"b\", \"b\", \"b\"], "
		        "[\"s1\", \"s2\", \"s1\", \"s2\", \"s1\", \"s2\", \"s1\", \"s2\", \"s1\", \"s2\", \"s1\", \"s2\"]])\n"
		        "view(plot(\"y ~ x\", data, \"proportion\", group = \"g\", logistic = true))");
		const Handle<DataTable> small = g_viewed.data;
		ExploreSpec p = g_viewed.spec;
		auto drawn = draw(p, small.get());
		check(drawn.summary.rows.size() == 6 && drawn.summary.rows[0][1] == "1.0000" && drawn.summary.rows[0][2] == "2", "rates of a continuum: one row per step");
		check(drawn.summary.rows[0][7] == "—" && drawn.summary.rows[5][7] != "—", "separated group: no curve in the summary, the other one has its own");
		PlotWidget plot;
		ExplorePlotter plotter(p, small.get());
		plotter.render(&plot);
		check(plotter.note().contains("for a:") && plotter.note().contains("infinite"), "separated group: the reason is given (" + str(plotter.note()) + ")");
		p.pool = "s";
		bool clickable = false;
		auto texts = hoverTexts(p, small.get(), clickable);
		// The lines of the two speakers of /a/ are the same: that of the second one is over the other.
		check(texts.count("s: s1\ng: b") && texts.count("s: s2\ng: a") && !clickable, "rates by speaker: the names of the speakers");
		auto pooled = draw(p, small.get()).summary;
		check(pooled.headers.contains("N(s)") && pooled.rows.size() == 6, "rates by speaker: speakers in the summary");
	}
	{
		// Trajectories: 95 % intervals over the speakers' mean tracks.
		AnalysisView view(Handle<Analysis>::make(nullptr, tracks));
		ExploreSpec t;
		t.type = ExplorePlotType::Trajectory;
		t.x = "time";
		t.y = "y";
		t.series = "series";
		t.group = "vowel";
		t.pool = "speaker";
		roundTrip(rt, view, t, "trajectories pooled by speaker");
		std::set<QString> speakers;
		for (intptr_t r = 0; r < tracks->row_count(); r++)
			speakers.insert(QString::fromUtf8(tracks->get_cell(r, tracks->find_column("speaker")).data()));
		auto summary = draw(t, tracks.get()).summary;
		const auto units = summary.headers.indexOf("N(speaker)");
		check(units > 0 && summary.rows[0][units].toInt() == int(speakers.size()) && summary.rows[0][units - 1].toInt() > int(speakers.size()),
		      "trajectories pooled by speaker: tracks and speakers in the summary");
		bool clickable = false;
		auto texts = hoverTexts(t, tracks.get(), clickable);
		check(!texts.empty() && !clickable && texts.begin()->starts_with("speaker: "), "trajectories pooled by speaker: a line per speaker");
		t.pool.clear();
		hoverTexts(t, tracks.get(), clickable);
		check(clickable, "trajectories: the tracks are links to the data");
		t.style = "start";
		roundTrip(rt, view, t, "trajectories with Style");
	}
	{
		// Options that need another one.
		auto error = [&](const char *script) {
			try { rt.do_string(String((std::string("var data = create_dataset([\"y\", \"x\", \"s\"], [[1, 2, 3, 4], [\"a\", \"b\", \"a\", \"b\"], "
			                           "[\"k\", \"k\", \"l\", \"l\"]])\n") + script).c_str())); }
			catch (std::exception &e) { return std::string(e.what()); }
			return std::string();
		};
		check(error("plot(\"y ~ x\", data, \"means\", tracks = true)").find("needs \"pool\"") != std::string::npos, "tracks needs pool in a plot of means");
		check(error("plot(\"~ x\", data, \"bar\", pool = \"s\")").find("bars of means") != std::string::npos, "no pool in bars of counts");
		check(error("plot(\"~ y\", data, \"histogram\", pool = \"s\")").find("does not apply") != std::string::npos, "no pool in a histogram");
		check(error("plot(\"y ~ x\", data, \"means\", style = \"s\")").find("needs \"group\"") != std::string::npos, "style needs group");
		check(error("plot(\"y ~ x\", data, \"proportion\", bins = 5)").find("not numeric") != std::string::npos, "bins need a numeric x in proportions");
		check(error("plot(\"y ~ x\", data, \"means\", logistic = true)").find("does not apply") != std::string::npos, "no logistic curve in means");
		check(error("plot(\"y ~ x\", data, \"means\", pool = \"s\", tracks = false)").empty(), "means pooled in a script");
	}

	// ── Colours and shapes of the groups in the panels of a faceted plot ─────────────────────────────────────────────

	{
		QTemporaryDir dir;
		auto table = [&](const QString &name, const std::vector<Row> &rows) {
			QString path = dir.filePath(name);
			writeRows(path, rows);
			return open_path(String(path.toUtf8().constData()));
		};
		const std::string image_dir = argc > 2 ? argv[2] : "";
		auto keep = [&](const QImage &image, const char *name) {
			if (!image_dir.empty()) image.save(QString::fromStdString(image_dir + "/" + name + ".png"));
		};

		// The second panel has no /i/, and its vowels come in another order. The first rows of the two panels alternate:
		// the order of the vowels in the table is i, u, a.
		auto rows = panelRows("p1", { "i", "a", "u" }, { "f", "m" });
		auto second = panelRows("p2", { "u", "a" }, { "m", "f" });
		rows.insert(rows.begin() + 1, second.begin(), second.end());
		auto uneven = table("uneven.csv", rows);

		ExploreSpec s;
		s.type = ExplorePlotType::Scatter;
		s.x = "x";
		s.y = "y";
		s.group = "vowel";

		ExploreSpec f = s;
		f.type = ExplorePlotType::FormantChart;
		f.means = true;
		f.ellipses = true;

		ExploreSpec box;
		box.type = ExplorePlotType::BoxPlot;
		box.x = "word";
		box.y = "y";
		box.group = "vowel";
		box.points = true;

		// Every token has the colour that its group has without Facet.
		for (auto &[spec, what] : { std::make_pair(s, "scatter"), std::make_pair(f, "formant chart"), std::make_pair(box, "boxplot") })
		{
			ExploreSpec faceted = spec;
			faceted.facet = "panel";
			auto single = rowHues(spec, uneven.get()), panels = rowHues(faceted, uneven.get());
			size_t compared = 0;
			bool same_colours = true;
			for (auto &[row, hue] : panels)
			{
				auto it = single.find(row);
				if (it == single.end() || hue < 0 || it->second < 0) continue;
				compared++;
				if (!sameHue(hue, it->second)) same_colours = false;
			}
			check(compared >= 12 && same_colours, std::string("faceted ") + what + ": the groups have the same colours as without Facet");
		}

		// Every kind of plot with a Group: the second panel has the colours of /u/ and /a/ in the legend, not that of /i/.
		ExploreSpec h;
		h.type = ExplorePlotType::Histogram;
		h.x = "x";
		h.group = "vowel";
		h.hist_show = "both";
		ExploreSpec d = h;
		d.hist_show = "density";
		ExploreSpec bars;
		bars.type = ExplorePlotType::BarChart;
		bars.x = "word";
		bars.group = "vowel";
		ExploreSpec stacked = bars;
		stacked.bar_layout = PlotWidget::BarLayout::Stack;
		ExploreSpec mean_bars = bars;
		mean_bars.y = "y";
		ExploreSpec means = mean_bars;
		means.type = ExplorePlotType::Means;
		ExploreSpec prop = mean_bars;
		prop.type = ExplorePlotType::Proportion;
		prop.y = "binary";
		ExploreSpec tracks_spec;
		tracks_spec.type = ExplorePlotType::Trajectory;
		tracks_spec.x = "time";
		tracks_spec.y = "y";
		tracks_spec.series = "track";
		tracks_spec.group = "vowel";
		ExploreSpec path_spec = f;
		path_spec.means = path_spec.ellipses = false;
		path_spec.label.clear();
		path_spec.group = "vowel";
		path_spec.path = "time";
		path_spec.series = "track";
		path_spec.tracks = false;
		path_spec.align = eda::TimeAlignment::Normalized;
		ExploreSpec violins = box;
		violins.points = false;
		violins.violins = true;
		const std::vector<std::pair<ExploreSpec, const char *>> kinds = {
			{ s, "scatter" }, { f, "formant" }, { box, "boxplot" }, { violins, "violins" }, { h, "histogram" }, { d, "density" },
			{ bars, "bars" }, { stacked, "stacked_bars" }, { mean_bars, "mean_bars" }, { means, "means" },
			{ prop, "proportion" }, { tracks_spec, "trajectory" }, { path_spec, "paths" } };
		for (auto [spec, what] : kinds)
		{
			spec.facet = "panel";
			auto drawing = draw(spec, uneven.get());
			keep(drawing.image, what);
			auto hues = facetHues(drawing.image);
			// The legend has the vowels in the order of the table.
			bool ok = hues.legend.size() == 3 && hues.panel[0] == std::set<int>{ 0, 1, 2 } && hues.panel[1] == std::set<int>{ 1, 2 };
			check(ok, std::string("faceted ") + what + ": a group missing from a panel leaves the colours of the others alone");
			if (spec.type == ExplorePlotType::Histogram)
				check(hues.leftmost == 1, std::string("faceted ") + what + ": /u/, the lowest values, is the second vowel of the legend");
		}

		// ── Labels ──
		// In two panels side by side and in six panels, some with long names, at the size of a small pane and larger.
		ExploreSpec heat;
		heat.type = ExplorePlotType::Heatmap;
		heat.x = "word";
		heat.y = "vowel";
		auto with_labels = kinds;
		with_labels.push_back({ heat, "heatmap" });
		ExploreSpec pooled_means = means;
		pooled_means.style = "gender";
		pooled_means.pool = "time";
		with_labels.push_back({ pooled_means, "pooled_means" });
		std::vector<Row> many_rows;
		for (auto panel : { "p1", "p2", "p3", "p4", "a panel with a very long name indeed", "p6" })
			for (auto r : panelRows(panel, { "i", "a", "u" }, { "f", "m" }))
			{
				r.word = (r.word == "w1") ? "unstressed syllable" : "stressed";
				r.y *= 10;
				many_rows.push_back(r);
			}
		auto many = table("many.csv", many_rows);
		for (auto [spec, what] : with_labels)
		{
			spec.facet = "panel";
			for (auto size : { QSize(900, 500), QSize(480, 170) })
			{
				const std::string name = std::string("faceted ") + what + ", " + std::to_string(size.width()) + " pixels";
				check(textsApart(plotTexts(spec, uneven.get(), size), size, name), name + ": no label touches another one");
			}
			for (auto size : { QSize(900, 500), QSize(520, 330) })
			{
				const std::string name = std::string("six panels, ") + what + ", " + std::to_string(size.width()) + " pixels";
				check(textsApart(plotTexts(spec, many.get(), size), size, name), name + ": no label touches another one");
				if (!image_dir.empty() && size.width() == 520)
				{
					PlotWidget plot;
					plot.resize(size);
					ExplorePlotter(spec, many.get()).render(&plot);
					plot.grab().save(QString::fromStdString(image_dir + "/small_" + what + ".png"));
				}
			}
		}

		// ── Order of the categories ──
		// X = vowel: i, u, a in the table. The second panel has /u/ and /a/, in another order, and an empty place for /i/.
		{
			ExploreSpec by_vowel = box;
			by_vowel.x = "vowel";
			by_vowel.group = "gender";
			by_vowel.facet = "panel";
			auto order = [&](const DataTable *data) {
				std::vector<std::pair<double, QString>> names;
				for (auto &t : plotTexts(by_vowel, data, QSize(900, 500)))
					if (t.text == "i" || t.text == "a" || t.text == "u") names.emplace_back(t.rect.center().x(), t.text);
				std::sort(names.begin(), names.end());
				QString result;
				for (auto &item : names) result += item.second;
				return result;
			};
			check(order(uneven.get()) == "iuaiua", "faceted boxplot: every panel has the categories in the same order");
			keep(draw(by_vowel, uneven.get()).image, "box_order");
			auto summary = draw(by_vowel, uneven.get()).summary;
			QString levels;
			for (auto &row : summary.rows) levels += row[0] + row[1] + row[2] + " ";
			check(levels == "p1if p1im p1uf p1um p1af p1am p2uf p2um p2af p2am ", "and so does the summary table");
		}

		// ── Style ──
		// The same tokens in the two panels, in the reverse order: the two panels must look the same.
		auto first = panelRows("p1", { "i", "a", "u" }, { "f", "m" });
		auto reversed = panelRows("p2", { "i", "a", "u" }, { "f", "m" });
		std::reverse(reversed.begin(), reversed.end());
		auto same_rows = first;
		same_rows.insert(same_rows.end(), reversed.begin(), reversed.end());
		auto mirrored = table("mirrored.csv", same_rows);
		// The same table with the genders swapped in the second panel.
		for (auto &r : same_rows)
			if (r.panel == "p2") r.gender = (r.gender == "f") ? "m" : "f";
		auto swapped = table("swapped.csv", same_rows);

		for (auto [spec, what] : { std::make_pair(s, "scatter"), std::make_pair(f, "formant"), std::make_pair(means, "means"),
		                           std::make_pair(prop, "proportion"), std::make_pair(tracks_spec, "trajectory"),
		                           std::make_pair(path_spec, "paths") })
		{
			spec.facet = "panel";
			const std::string name = std::string("faceted ") + what;
			spec.regression = (spec.type == ExplorePlotType::Scatter);
			auto plain = draw(spec, mirrored.get());
			check(samePanels(plain.image), name + ": the same tokens look the same in the two panels");
			spec.style = "gender";
			auto styled = draw(spec, mirrored.get());
			keep(styled.image, (std::string("style_") + what).c_str());
			check(styled.image != plain.image, name + " with Style: not the chart without Style");
			check(samePanels(styled.image), name + " with Style: a level has the same shape in the two panels");
			check(!samePanels(draw(spec, swapped.get()).image), name + " with Style: the two levels have different shapes");
			check(styled.title.contains("gender"), name + " with Style: the title names it");
			check(facetHues(styled.image).legend.size() == 3, name + " with Style: the legend has the groups");
		}

		// Without a value for Style, a row is not drawn, in facets as in one panel.
		auto partial_rows = first;
		partial_rows.insert(partial_rows.end(), reversed.begin(), reversed.end());
		partial_rows.front().gender = "";
		auto partial = table("partial.csv", partial_rows);
		ExploreSpec st = s;
		st.style = "gender";
		st.facet = "panel";
		auto summary = draw(st, partial.get()).summary;
		check(!summary.isEmpty() && summary.headers.last() == "Missing" && summary.rows[0].last() == "1",
		      "faceted scatter with Style: the summary counts the row without a Style value");
		auto hues = rowHues(st, partial.get());
		check(hues.size() == partial_rows.size() - 1 && !hues.count(0), "faceted scatter with Style: that row is not drawn");

		AnalysisView view(Handle<Analysis>::make(nullptr, mirrored));
		f.facet = "panel";
		f.style = "gender";
		roundTrip(rt, view, f, "faceted formant chart with Style");
	}

	// ── Paths of a formant chart ─────────────────────────────────────────────────────────────────────────────────────

	{
		// Three tokens of a diphthong by two speakers, at the onset, the midpoint and the offset; the third one lasts longer,
		// and its onset has no F1. Two tokens of another vowel, one in each decade.
		QTemporaryDir dir;
		QFile file(dir.filePath("paths.tsv"));
		bool written = file.open(QIODevice::WriteOnly);
		file.write("token\tspeaker\tgender\tvowel\tdecade\tyear\tTime\tF1\tF2\tF3\n"
		           "1\ts1\tf\tai\tthen\t1950\t10\t800\t1400\t2500\n1\ts1\tf\tai\tthen\t1950\t10.1\t600\t1800\t2500\n1\ts1\tf\tai\tthen\t1950\t10.2\t400\t2200\t2500\n"
		           "2\ts1\tf\tai\tthen\t1950\t20\t840\t1500\t2500\n2\ts1\tf\tai\tthen\t1950\t20.1\t640\t1900\t2500\n2\ts1\tf\tai\tthen\t1950\t20.2\t440\t2300\t2500\n"
		           "3\ts2\tf\tai\tnow\t2010\t30\t\t1300\t2500\n3\ts2\tf\tai\tnow\t2010\t30.3\t560\t1700\t2500\n3\ts2\tf\tai\tnow\t2010\t30.6\t360\t2100\t2500\n"
		           "4\ts1\tm\tu\tthen\t1950\t40\t300\t800\t2500\n4\ts1\tm\tu\tthen\t1950\t40.2\t310\t820\t2500\n"
		           "5\ts2\tm\tu\tnow\t2010\t50\t320\t1100\t2500\n5\ts2\tm\tu\tnow\t2010\t50.1\t330\t1120\t2500\n");
		file.close();
		auto data = open_path(String(file.fileName().toUtf8().constData()));
		check(written, "paths: table written");
		auto lines = [](const ExploreSummary &summary) {
			QStringList text{ summary.headers.join(QLatin1Char(' ')) };
			for (auto &row : summary.rows) text << row.join(QLatin1Char(' '));
			return str(text.join(QLatin1Char('\n')));
		};
		auto expect = [&](const ExploreSpec &spec, const std::string &expected, const std::string &what) {
			const std::string got = lines(draw(spec, data.get()).summary);
			check(got == expected, what);
			if (got != expected) std::printf("expected:\n%s\ngot:\n%s\n", expected.c_str(), got.c_str());
		};

		ExploreSpec p;
		p.type = ExplorePlotType::FormantChart;
		p.x = "F2";
		p.y = "F1";
		p.group = "vowel";
		p.path = "Time";
		p.series = "token";
		p.align = eda::TimeAlignment::Normalized;
		p.tracks = false;
		p.ellipse_level = 95;
		const std::string ai = "ai 0.0000 2 1450.0000 820.0000 0.0000\nai 0.5000 3 1800.0000 600.0000 413.4005\n"
		                       "ai 1.0000 3 2200.0000 400.0000 860.6141\n";
		const std::string u = "u 0.0000 2 950.0000 310.0000 0.0000\nu 1.0000 2 970.0000 320.0000 22.3607";
		expect(p, "vowel Normalized time Tracks Mean(F2) Mean(F1) Path length\n" + ai + u, "paths: mean position at each time point");

		// The onset without F1 counts in the alignment, with the other grouping variables too.
		ExploreSpec styled = p;
		styled.style = "gender";
		auto styled_summary = draw(styled, data.get()).summary;
		check(styled_summary.rows.size() == 5 && styled_summary.rows[0][1] == "f" && styled_summary.rows[0][3] == "2"
		      && styled_summary.rows[1][3] == "3" && styled_summary.rows[1][4] == "1800.0000", "paths with Style: same positions");

		ExploreSpec pooled = p;
		pooled.pool = "speaker";
		expect(pooled, "vowel Normalized time Tracks N(speaker) Mean(F2) Mean(F1) Path length\n"
		               "ai 0.0000 2 1 1450.0000 820.0000 0.0000\nai 0.5000 3 2 1775.0000 590.0000 398.1520\n"
		               "ai 1.0000 3 2 2175.0000 390.0000 845.3656\n"
		               "u 0.0000 2 2 950.0000 310.0000 0.0000\nu 1.0000 2 2 970.0000 320.0000 22.3607", "paths pooled by speaker");

		// Levels of a categorical variable, in the order of the data, then in another one.
		ExploreSpec levels = p;
		levels.path = "decade";
		levels.series.clear();
		levels.group.clear();
		levels.facet = "vowel";
		const std::string header = "vowel decade N Mean(F2) Mean(F1) Path length\n";
		expect(levels, header + "ai then 6 1850.0000 620.0000 0.0000\nai now 2 1900.0000 460.0000 167.6305\n"
		                        "u then 2 810.0000 305.0000 0.0000\nu now 2 1110.0000 325.0000 300.6659", "paths over the levels of a variable");
		levels.order = { { "decade", { "now", "then" } } };
		expect(levels, header + "ai now 2 1900.0000 460.0000 0.0000\nai then 6 1850.0000 620.0000 167.6305\n"
		                        "u now 2 1110.0000 325.0000 0.0000\nu then 2 810.0000 305.0000 300.6659", "paths over levels in a chosen order");
		{
			PlotWidget plot;
			ExplorePlotter plotter(levels, data.get());
			plotter.render(&plot);
			check(plotter.levelVariables() == QStringList({ "decade", "vowel" }), "paths: the order of the levels can be chosen");
			check(plotter.controls().path_combo && plotter.controls().centre_combo && !plotter.controls().series_combo
			      && !plotter.controls().bins_spin && !plotter.controls().tracks_check && !plotter.controls().label_combo,
			      "paths over levels: the choices about time are hidden");
			ExplorePlotter over_time(p, data.get());
			over_time.render(&plot);
			check(over_time.controls().series_combo && over_time.controls().bins_spin && over_time.controls().align_combo
			      && over_time.controls().tracks_check && !over_time.controls().mean_check && over_time.drawnRowCount() == 12,
			      "paths over time: their choices are shown");
			ExploreSpec still = p;
			still.path = "decade";
			still.group = "token";
			ExplorePlotter single(still, data.get());
			single.render(&plot);
			check(plot.hasData() && !single.note().isEmpty(), "paths: a remark if nothing moves");
			ExploreSpec none = p;
			none.centre.clear();
			ExplorePlotter empty(none, data.get());
			empty.render(&plot);
			check(!plot.hasData() && !empty.hint().isEmpty(), "paths: a hint if neither the path nor the tracks are drawn");
			ExploreSpec three = p;
			three.formant_pair = FormantPair::F1F2F3;
			three.z = "F3";
			ExplorePlotter chart3d(three, data.get());
			chart3d.render(&plot);
			check(plot.hasData() && !chart3d.controls().path_combo, "paths: not in the 3D chart");
		}
		// A number that is constant within the tokens is not a time to align.
		ExploreSpec years = levels;
		years.order.clear();
		years.path = "year";
		years.series = "token";
		expect(years, "vowel year Tracks Mean(F2) Mean(F1) Path length\nai 1950.0000 2 1850.0000 620.0000 0.0000\n"
		              "ai 2010.0000 1 1900.0000 460.0000 167.6305\nu 1950.0000 1 810.0000 305.0000 0.0000\n"
		              "u 2010.0000 1 1110.0000 325.0000 300.6659", "paths over the years of birth");

		// The formants are converted before they are averaged.
		ExploreSpec bark = levels;
		bark.order.clear();
		bark.formant_scale = FormantScale::Bark;
		auto bark_summary = draw(bark, data.get()).summary;
		const double b = (speech::hertz_to_bark(800) + speech::hertz_to_bark(820)) / 2;
		check(bark_summary.rows.size() == 4 && bark_summary.rows[2][3] == QString::number(b, 'f', 4), "paths in Bark: mean of the values in Bark");

		// Tracks: one line per token, which opens it, or per speaker.
		bool clickable = false;
		auto texts = hoverTexts(p, data.get(), clickable);
		check(texts.empty() && !clickable, "paths: nothing to click without tracks");
		ExploreSpec with_tracks = p;
		with_tracks.tracks = true;
		texts = hoverTexts(with_tracks, data.get(), clickable);
		check(texts.size() == 5 && clickable && texts.count("token: 3\nvowel: ai\nClick to open in the data"), "paths: a link to each token");
		check(draw(with_tracks, data.get()).image != draw(p, data.get()).image, "paths: the tracks are drawn");
		with_tracks.pool = "speaker";
		texts = hoverTexts(with_tracks, data.get(), clickable);
		check(texts.size() == 4 && !clickable && texts.count("speaker: s2\nvowel: ai"), "paths: a line for each speaker");
		ExploreSpec ellipses = pooled;
		ellipses.pool.clear();
		ellipses.ellipses = true;
		check(draw(ellipses, data.get()).image != draw(p, data.get()).image, "paths: with ellipses");

		// The names of the groups are apart, inside the plot and next to their path.
		for (auto size : { QSize(454, 340), QSize(227, 170), QSize(900, 500) })
		{
			const std::string name = "paths, " + std::to_string(size.width()) + " pixels";
			auto drawn = plotTexts(styled, data.get(), size);
			check(textsApart(drawn, size, name), name + ": no label touches another one");
		}

		AnalysisView view(Handle<Analysis>::make(nullptr, data));
		roundTrip(rt, view, p, "paths over time");
		check(!view.plotScript(AnalysisView::Page::Exploration).contains("align"), "paths over time: the defaults are left out");
		ExploreSpec all = with_tracks;
		all.bins = 2;
		all.align = eda::TimeAlignment::FromOnset;
		all.centre = "median";
		all.style = "gender";
		all.facet = "decade";
		all.ellipses = true;
		roundTrip(rt, view, all, "paths with every option");
		check(g_viewed.spec.bins == 2 && g_viewed.spec.tracks && g_viewed.spec.align == eda::TimeAlignment::FromOnset
		      && g_viewed.spec.series == "token", "paths with every option: the script has them");
		roundTrip(rt, view, levels, "paths over levels");
		// Choices left from another path do not go into the script, in which they would be errors.
		ExploreSpec left = levels;
		left.series = "token";
		left.bins = 4;
		left.tracks = true;
		view.setExploreSpec(left);
		check(run(rt, view.plotScript(AnalysisView::Page::Exploration)) && g_viewed.spec.series.isEmpty() && g_viewed.spec.bins == 0,
		      "paths over levels: the copied script has no option about time");
		ExploreSpec points = left;
		points.path.clear();
		view.setExploreSpec(points);
		check(run(rt, view.plotScript(AnalysisView::Page::Exploration)) && g_viewed.spec.series.isEmpty(),
		      "formant chart without paths: the copied script has none of their options");

		// Defaults of the tab: the tracks of a formant chart are off and aligned, those of a trajectory on and as they are.
		QComboBox *types = nullptr;
		for (auto *combo : view.findChildren<QComboBox *>())
			if (combo->findText("Formant chart") >= 0) types = combo;
		check(types != nullptr, "paths: the list of the plot types");
		if (types)
		{
			auto choose = [&](const char *type) { types->setCurrentIndex(types->findText(type)); };
			choose("Trajectory");
			auto spec = view.exploreSpec();
			check(spec.tracks && spec.align == eda::TimeAlignment::AsIs, "trajectory: tracks as they are by default");
			choose("Formant chart");
			spec = view.exploreSpec();
			check(spec.path.isEmpty() && spec.x == "F2" && spec.y == "F1", "formant chart: no path by default");
			spec.path = "Time";
			spec.series = "token";
			view.setExploreSpec(spec);
			spec = view.exploreSpec();
			check(!spec.tracks && spec.align == eda::TimeAlignment::Normalized, "paths: aligned, without tracks by default");
		}
	}

	// ── Color as a quantity: the color scale and the heatmaps of values ──────────────────────────────────────────────

	{
		QTemporaryDir dir;
		// Tokens far from one another, with a duration (two are missing, one is far above the others), a time along six
		// tokens, two contexts of which one combination does not exist, and a 0/1 variable.
		const QString path = dir.filePath("tokens.csv");
		{
			QFile file(path);
			if (!file.open(QIODevice::WriteOnly)) return 2;
			file.write("x\ty\tduration\tleft\tright\tpanel\tspeaker\tliaison\ttoken\ttime\tword\n");
			for (int i = 0; i < 36; i++)
			{
				const int l = i % 3, r = (i / 3) % 4;
				if (l == 2 && r == 3) continue;
				const QByteArray duration = (i == 7 || i == 20) ? QByteArray() : QByteArray::number(i == 30 ? 500 : 40 + 4 * i);
				file.write(QByteArray::number(i % 9) + "\t" + QByteArray::number(i / 9 + 0.03 * (i % 9)) + "\t" + duration + "\t"
				           + QByteArray(l == 0 ? "nasal" : l == 1 ? "fricative" : "stop") + "\t" + QByteArray(1, "iaue"[r]) + "\t"
				           + (i % 2 ? "p2" : "p1") + "\ts" + QByteArray::number(i % 5) + "\t" + (i % 4 == 0 ? "1" : "0") + "\tt"
				           + QByteArray::number(i / 6) + "\t" + QByteArray::number(i % 6) + "\tw" + QByteArray::number(i % 2) + "\n");
			}
		}
		auto data = open_path(String(path.toUtf8().constData()));
		const intptr_t rows = data->row_count();
		AnalysisView view(Handle<Analysis>::make(nullptr, data));

		ExploreSpec scatter;
		scatter.type = ExplorePlotType::Scatter;
		scatter.x = "x";
		scatter.y = "y";
		scatter.color = "duration";
		roundTrip(rt, view, scatter, "scatter with a color scale");
		ExploreSpec limited = scatter;
		limited.custom.color_min = 60;
		limited.custom.color_max = 150;
		limited.custom.colors.palette = "grayscale";
		limited.facet = "panel";
		limited.regression = true;
		roundTrip(rt, view, limited, "faceted scatter with a limited color scale in gray");
		check(exploreSpecToScript(limited, "data").contains("color = \"duration\"")
		      && exploreSpecToScript(limited, "data").contains("colorlim = [60, 150]"), "color scale: options of the script");
		ExploreSpec chart = scatter;
		chart.type = ExplorePlotType::FormantChart;
		chart.ellipse_level = 95;
		chart.align = eda::TimeAlignment::Normalized;
		chart.tracks = false;
		chart.pool = "speaker";
		chart.label = "word";
		roundTrip(rt, view, chart, "formant chart with a color scale, pooled");
		ExploreSpec tracks;
		tracks.type = ExplorePlotType::Trajectory;
		tracks.x = "time";
		tracks.y = "y";
		tracks.series = "token";
		tracks.color = "duration";
		roundTrip(rt, view, tracks, "trajectories with a color scale");
		ExploreSpec speaker_tracks = tracks;
		speaker_tracks.pool = "speaker";
		speaker_tracks.facet = "panel";
		roundTrip(rt, view, speaker_tracks, "trajectories of speakers with a color scale");
		ExploreSpec heat;
		heat.type = ExplorePlotType::Heatmap;
		heat.x = "right";
		heat.y = "left";
		std::vector<std::pair<ExploreSpec, std::string>> heatmaps = { { heat, "counts" } };
		heat.cells = eda::CellValue::RowPercent;
		heatmaps.push_back({ heat, "row percentages" });
		heat.cells = eda::CellValue::ColumnPercent;
		heatmaps.push_back({ heat, "column percentages" });
		heat.cells = eda::CellValue::Mean;
		heat.value = "duration";
		heatmaps.push_back({ heat, "means" });
		heat.value = "liaison";
		heatmaps.push_back({ heat, "proportions" });
		heat.value = "duration";
		heat.pool = "speaker";
		heat.custom.color_min = 0;
		heat.custom.color_max = 200;
		heatmaps.push_back({ heat, "means of speakers" });
		for (auto [spec, what] : heatmaps)
		{
			roundTrip(rt, view, spec, "heatmap of " + what);
			spec.facet = "panel";
			roundTrip(rt, view, spec, "faceted heatmap of " + what);
			spec.facet.clear();
			spec.type = ExplorePlotType::Auto;
			roundTrip(rt, view, spec, "auto heatmap of " + what);
		}

		// ── The colors of the points ──
		{
			const auto hues = rowHues(scatter, data.get());
			const intptr_t duration = data->find_column("duration");
			bool only_values = true;
			intptr_t shown = 0, lowest = 0, highest = 0;
			for (intptr_t r = 0; r < rows; r++)
			{
				const double d = data->get_number(r, duration);
				if (std::isfinite(d) != (hues.count(r) > 0)) only_values = false;
				if (!std::isfinite(d)) continue;
				shown++;
				if (d < data->get_number(lowest, duration)) lowest = r;
				if (d > data->get_number(highest, duration)) highest = r;
			}
			check(only_values && shown == rows - 2, "color scale: the points without a value are left out");
			// The ends of viridis are violet and yellow. The value of 500 leaves all the others in violet and blue.
			auto hue = [](const std::map<intptr_t, int> &all, intptr_t r) { auto it = all.find(r); return it == all.end() ? -1 : it->second; };
			check(sameHue(hue(hues, lowest), 288) && sameHue(hue(hues, highest), 54), "color scale: violet for the lowest value, yellow for the highest");
			ExploreSpec narrow = scatter;
			narrow.custom.color_min = 60;
			narrow.custom.color_max = 150;
			const auto limited_hues = rowHues(narrow, data.get());
			bool ends = true;
			for (intptr_t r = 0; r < rows; r++)
			{
				const double d = data->get_number(r, duration);
				if (d <= 60 && !sameHue(hue(limited_hues, r), 288)) ends = false;
				if (d >= 150 && !sameHue(hue(limited_hues, r), 54)) ends = false;
			}
			check(ends && limited_hues.size() == hues.size(), "color scale: the values beyond the limits have the color of the nearest one");
			narrow.facet = "panel";
			const auto faceted_hues = rowHues(narrow, data.get());
			bool same_colors = faceted_hues.size() == limited_hues.size();
			for (auto &[r, h] : limited_hues) same_colors = same_colors && sameHue(hue(faceted_hues, r), h);
			check(same_colors, "color scale: the panels share it");

			ExplorePlotter plotter(scatter, data.get());
			PlotWidget plot;
			plotter.render(&plot);
			check(plotter.drawnRowCount() == rows - 2, "color scale: the rows without a value are not counted");
			const auto summary = plotter.summary();
			check(summary.headers.contains("Mean(duration)") && summary.headers.contains("Missing")
			      && summary.rows[0][int(summary.headers.indexOf("Missing"))] == "2", "color scale: its variable is in the summary");
			check(plot.colorNames().empty(), "color scale: no color to choose");
			scatter.color.clear();
			ExplorePlotter(scatter, data.get()).render(&plot);
			check(!plot.colorScale(), "color scale: it goes away with its variable");
			scatter.color = "duration";
		}

		// ── The tracks: the mean of their rows, and for a speaker, that of its tracks ──
		{
			auto scale = [&](const ExploreSpec &spec) {
				PlotWidget plot;
				ExplorePlotter(spec, data.get()).render(&plot);
				return plot.colorScale();
			};
			std::map<std::string, std::pair<double, int>> tokens;
			std::map<std::string, std::map<std::string, std::pair<double, int>>> speakers;
			for (intptr_t r = 0; r < rows; r++)
			{
				const double d = data->get_number(r, data->find_column("duration"));
				if (!std::isfinite(d)) continue;
				const std::string token = data->get_cell(r, data->find_column("token")).data();
				auto &t = tokens[token];
				auto &s = speakers[data->get_cell(r, data->find_column("speaker")).data()][token];
				t.first += d; t.second++;
				s.first += d; s.second++;
			}
			auto range = [](const std::vector<double> &v) { return std::minmax_element(v.begin(), v.end()); };
			std::vector<double> by_token, by_speaker;
			for (auto &[name, t] : tokens) by_token.push_back(t.first / t.second);
			for (auto &[name, all] : speakers)
			{
				double sum = 0;
				for (auto &[token, t] : all) sum += t.first / t.second;
				by_speaker.push_back(sum / double(all.size()));
			}
			auto close = [](double a, double b) { return std::abs(a - b) < 1e-9; };
			auto s1 = scale(tracks);
			auto [lo1, hi1] = range(by_token);
			check(s1 && close(s1->lo, *lo1) && close(s1->hi, *hi1), "color scale of tracks: the mean of each one");
			ExploreSpec pooled = tracks;
			pooled.pool = "speaker";
			auto s2 = scale(pooled);
			auto [lo2, hi2] = range(by_speaker);
			check(s2 && close(s2->lo, *lo2) && close(s2->hi, *hi2), "color scale of pooled tracks: the mean of the tracks of each speaker");
			pooled.tracks = false;
			PlotWidget plot;
			ExplorePlotter plotter(pooled, data.get());
			plotter.render(&plot);
			check(!plot.colorScale() && plot.hasData() && plotter.note().contains("Tracks"), "color scale of tracks: a note if they are not drawn");
		}

		// ── The values of the cells ──
		{
			auto summary = [&](const ExploreSpec &spec) { return ExplorePlotter(spec, data.get()).summary(); };
			auto counts = summary(heatmaps[0].first), columns = summary(heatmaps[2].first);
			check(same(counts, summary(heatmaps[1].first)), "heatmap: the summary has the counts and the percentages of the rows");
			// i, a, u, e by nasal, fricative, stop: 3 tokens each, but none of stop + e.
			check(counts.rows.size() == 4 && counts.rows[0].size() == 6 && counts.rows[0][1] == "3 (25.0%)", "heatmap: percentages of a row");
			check(columns.headers[0].contains("column") && columns.rows[0][1] == "3 (33.3%)", "heatmap: percentages of a column");
			auto means = summary(heatmaps[3].first);
			check(means.rows.size() == 11 && means.headers.last() == "Missing" && means.rows[0].last() == "2"
			      && means.key_count == 2, "heatmap: a row for each cell with observations in the summary of the means");
			auto proportions = summary(heatmaps[4].first);
			check(proportions.headers.contains("Percent"), "heatmap: the mean of a 0/1 variable is a percentage");
			double sum = 0;
			for (auto &row : proportions.rows) sum += row[int(proportions.headers.indexOf("Percent"))].toDouble() * 3 / 100;
			check(std::abs(sum - 9) < 0.01, "heatmap: the percentages give the number of 1");
			auto texts = plotTexts(heatmaps[4].first, data.get(), QSize(900, 500));
			int percents = 0;
			for (auto &t : texts) percents += t.text.endsWith('%') && t.rect.right() < 780;
			check(percents == 11, "heatmap: the cells without observations are blank");
			check(summary(heatmaps[5].first).headers.contains("N(speaker)"), "heatmap: the speakers in the summary of pooled means");
		}

		// ── Leftovers of another choice ──
		{
			ExploreSpec left = scatter;
			left.means = left.ellipses = true;
			left.cells = eda::CellValue::Mean;
			left.value = "duration";
			ExplorePlotter::cleanOptions(left, data.get());
			check(!left.means && !left.ellipses && left.value.isEmpty() && left.cells == eda::CellValue::Count && !left.color.isEmpty(),
			      "color scale: no means and no ellipses, and nothing of a heatmap");
			left.group = "left";
			left.custom.color_min = left.custom.color_max = 3;
			ExplorePlotter::cleanOptions(left, data.get());
			check(left.color.isEmpty() && !left.custom.color_min, "color scale: a group takes its place");
			ExploreSpec heat_left = heatmaps[5].first;
			heat_left.cells = eda::CellValue::Count;
			ExplorePlotter::cleanOptions(heat_left, data.get());
			check(heat_left.value.isEmpty() && heat_left.pool.isEmpty(), "heatmap of counts: no variable and no pooling");

			// In the tab, choosing one of Group and Color by resets the other.
			view.setExploreSpec(scatter);
			QComboBox *group = nullptr, *color = nullptr;
			for (auto *combo : view.findChildren<QComboBox *>())
			{
				if (combo->toolTip().startsWith("Color points by")) group = combo;
				if (combo->toolTip().startsWith("Show a numeric variable")) color = combo;
			}
			check(group && color, "the tab has Group and Color by");
			if (!group || !color) return 1;
			group->setCurrentText("left");
			check(view.exploreSpec().group == "left" && color->currentIndex() == 0, "Group replaces Color by");
			color->setCurrentText("duration");
			check(view.exploreSpec().color == "duration" && group->currentIndex() == 0, "Color by replaces Group");
			color->setCurrentText("left");
			ExplorePlotter plotter(view.exploreSpec(), data.get());
			PlotWidget plot;
			plotter.render(&plot);
			check(plotter.hint().contains("Group") && plotter.controls().color_combo, "Color by with a variable that is not numeric: a hint");
		}

		// ── Labels: no text touches another one, in small plots too ──
		{
			std::vector<std::pair<ExploreSpec, std::string>> all = heatmaps;
			all.push_back({ scatter, "scatter" });
			all.push_back({ tracks, "trajectories" });
			for (auto [spec, what] : all)
				for (bool faceted : { false, true })
					for (auto size : { QSize(900, 500), QSize(420, 260) })
					{
						spec.facet = faceted ? "panel" : "";
						const std::string name = "color scale, " + what + (faceted ? " in panels, " : ", ") + std::to_string(size.width()) + " pixels";
						check(textsApart(plotTexts(spec, data.get(), size), size, name), name + ": no label touches another one");
					}
		}
	}

	// ── Effects and Diagnostics ──────────────────────────────────────────────────────────────────────────────────────

	{
		auto analysis = Handle<Analysis>::make(nullptr, vowels);
		analysis->fit("f1 ~ vowel + gender + (1|speaker)");
		AnalysisView view(analysis);

		auto modelTrip = [&](const ModelPlotSpec &spec, AnalysisView::Page page, const std::string &what) {
			QString error = view.setModelPlotSpec(0, spec);
			check(error.isEmpty(), what + ": the tab draws it" + (error.isEmpty() ? "" : " (" + str(error) + ")"));
			auto shown = (page == AnalysisView::Page::Effects) ? view.effectsSpec() : view.diagnosticsSpec();
			QString script = view.plotScript(page);
			bool ran = run(rt, script);
			check(ran, what + ": the copied script runs");
			if (!ran) return;
			check(modelPlotSpecToScript(g_viewed.model_spec, "m", "data") == modelPlotSpecToScript(shown, "m", "data"),
			      what + ": the script draws the tab's plot");
			check(same(view.modelPlotSummary(spec.kind), g_viewed.summary), what + ": same summary as the tab");
		};

		ModelPlotSpec e;
		e.term = "vowel";
		e.by = "gender";
		modelTrip(e, AnalysisView::Page::Effects, "effects by a factor");

		ModelPlotSpec r;
		r.term = "vowel";
		r.re_form = "speaker";
		r.levels = QStringList{ "spk01", "spk03" };
		modelTrip(r, AnalysisView::Page::Effects, "effects per speaker, two levels");

		// The data behind the predictions.
		for (auto &[points, pool] : { std::pair<const char *, const char *>("observations", ""), { "partial", "" }, { "means", "speaker" } })
		{
			ModelPlotSpec d = e;
			d.points = points;
			d.pool = pool;
			modelTrip(d, AnalysisView::Page::Effects, std::string("effects with ") + points);
			check(g_viewed.model_spec.points == points && g_viewed.model_spec.pool == pool, std::string("effects with ") + points + ": in the script");
			d.by.clear();
			d.re_form = "speaker";
			modelTrip(d, AnalysisView::Page::Effects, std::string("effects per speaker with ") + points);
		}
		check(view.setModelPlotSpec(0, e).isEmpty() && view.effectsSpec().points.isEmpty(), "effects: no data unless asked for");

		ModelPlotSpec q;
		q.kind = ModelPlotSpec::Kind::ScaledQQ;
		modelTrip(q, AnalysisView::Page::Diagnostics, "scaled residuals Q-Q");
		check(g_viewed.summary.rows.size() == 3, "scaled residuals Q-Q: three tests in the summary");

		ModelPlotSpec vif;
		vif.kind = ModelPlotSpec::Kind::Collinearity;
		modelTrip(vif, AnalysisView::Page::Diagnostics, "collinearity");
		check(g_viewed.summary.rows.size() >= 2, "collinearity: one row per term in the summary");
		check(!view.findChild<QWidget *>(QStringLiteral("collinearityReport"))->isHidden(), "collinearity: the report is shown");
		view.setModelPlotSpec(0, q);
		check(view.findChild<QWidget *>(QStringLiteral("collinearityReport"))->isHidden(), "collinearity: the report is hidden with another plot");

		ModelPlotSpec bad;
		bad.term = "duration";
		check(!view.setModelPlotSpec(0, bad).isEmpty(), "an unknown predictor is refused");
		ModelPlotSpec ppc;
		ppc.kind = ModelPlotSpec::Kind::PPC;
		check(!view.setModelPlotSpec(0, ppc).isEmpty(), "a posterior predictive check of a frequentist model is refused");
	}
	// Sum contrasts and reference levels: the copied script fits the same model, Bayesian or not.
	for (bool bayesian : { false, true })
	{
		auto analysis = Handle<Analysis>::make(nullptr, vowels);
		analysis->set_sum_contrasts("vowel", true);
		analysis->set_reference_level("vowel", "u");
		stats::PriorSpec priors;
		analysis->fit("f1 ~ vowel * gender", "gaussian", nullptr, bayesian ? &priors : nullptr);
		AnalysisView view(analysis);
		ModelPlotSpec e;
		e.term = "vowel";
		const std::string what = bayesian ? "sum contrasts, Bayesian" : "sum contrasts";
		check(view.setModelPlotSpec(0, e).isEmpty(), what + ": the tab draws the effects");
		QString script = view.plotScript(AnalysisView::Page::Effects);
		check(script.contains(QStringLiteral("contrasts = { \"vowel\": \"sum\" }")), what + ": the script has the contrasts");
		bool ran = run(rt, script);
		check(ran && same(view.modelPlotSummary(e.kind), g_viewed.summary), what + ": the copied script draws the tab's plot");
	}
	{
		auto analysis = Handle<Analysis>::make(nullptr, gam);
		analysis->fit("y_gauss ~ vowel + s(duration, by=vowel)");
		AnalysisView view(analysis);
		ModelPlotSpec e;
		e.term = "duration";
		e.by = "vowel";
		check(view.setModelPlotSpec(0, e).isEmpty(), "GAM: effects of a by-factor smooth");
		bool ran = run(rt, view.plotScript(AnalysisView::Page::Effects));
		check(ran && same(view.modelPlotSummary(e.kind), g_viewed.summary), "GAM: the copied script draws the tab's plot");
		ModelPlotSpec acf;
		acf.kind = ModelPlotSpec::Kind::ACF;
		check(view.setModelPlotSpec(0, acf).isEmpty(), "GAM: residual ACF");
	}

	// ── Units (external audit, N9) ───────────────────────────────────────────────────────────────────────────────────
	// The correlation, the regression line and the ellipse of energies in Pa²·s (SD of 1e-9) are those of the same
	// values in a unit 1e9 times smaller. A sum of squares below 1e-15 was taken for that of a constant.
	{
		const size_t n = 40;
		std::vector<QString> labels(n, QStringLiteral("a"));
		std::vector<double> f0(n), nano(n), small(n), constant(n, 0.1);
		for (size_t i = 0; i < n; i++)
		{
			f0[i] = 150 + 30 * std::sin(1.7 * double(i));
			nano[i] = 5 + std::sin(1.7 * double(i)) + std::cos(2.9 * double(i));
			small[i] = nano[i] * 1e-9;
		}
		const auto g1 = PlotWidget::buildGroups(labels, f0, nano, 2.28)[0], g2 = PlotWidget::buildGroups(labels, f0, small, 2.28)[0];
		auto close = [](double a, double b, double tol) { return std::abs(a - b) <= tol * std::abs(b); };
		check(g2.reg_valid && close(g2.reg_slope, g1.reg_slope * 1e-9, 1e-9) && close(g2.reg_r2, g1.reg_r2, 1e-9) && g1.reg_r2 > 0.1,
		      "units: same regression line and R2");
		// The product of the semi-axes, the area of the ellipse up to a constant, follows the unit exactly.
		check(g2.ellipse_valid && close(g2.ellipse_a * g2.ellipse_b, g1.ellipse_a * g1.ellipse_b * 1e-9, 1e-9), "units: same ellipse");
		check(!PlotWidget::buildGroups(labels, constant, nano, 2.28)[0].reg_valid, "units: no line if x is constant");

		QTemporaryDir dir;
		QFile file(dir.filePath("units.tsv"));
		bool written = file.open(QIODevice::WriteOnly);
		file.write("f0\tnano\tsmall\tconstant\n");
		for (size_t i = 0; i < n; i++)
			file.write(QStringLiteral("%1\t%2\t%3\t0.1\n").arg(f0[i], 0, 'g', 17).arg(nano[i], 0, 'g', 17).arg(small[i], 0, 'g', 17).toUtf8());
		file.close();
		auto units = open_path(String(file.fileName().toUtf8().constData()));
		auto correlation = [&](const char *y) {
			ExploreSpec spec;
			spec.type = ExplorePlotType::Scatter;
			spec.x = "f0";
			spec.y = y;
			PlotWidget plot;
			ExplorePlotter plotter(spec, units.get());
			plotter.render(&plot);
			const auto summary = plotter.summary();
			const auto column = summary.headers.indexOf(QStringLiteral("r"));
			return column < 0 || summary.rows.empty() ? QString() : summary.rows[0][column];
		};
		const QString r = correlation("nano");
		check(written && r.startsWith("0.") && r != QLatin1String("0.0000"), "units: correlation shown, " + str(r));
		check(correlation("small") == r, "units: same correlation, got " + str(correlation("small")));
		check(correlation("constant") == QStringLiteral("—"), "units: no correlation with a constant, got " + str(correlation("constant")));
	}

	// ── Scales of the axes, tables of panels and several measurements ────────────────────────────────────────────────

	{
		QTemporaryDir dir;
		const QString path = dir.filePath("scales.csv");
		{
			// Sixty rows whose reference values were computed by R (see below), and two others without a logarithm. The second
			// measurement is in the same unit as x, and is missing for a whole group (g0) and a few rows. The third is a rank.
			QFile file(path);
			if (!file.open(QIODevice::WriteOnly)) return 2;
			file.write("x\ty\tg\tgender\tstyle\tspeaker\tz\trank\ttime\ttrack\n");
			for (int i = 0; i < 62; i++)
			{
				const int k = (i * 37) % 60;
				const double x = i < 60 ? std::round(std::exp(3 + k / 20.0) * 1000) / 1000 : i == 60 ? 0 : -5;
				const bool missing = i % 3 == 0 || i % 11 == 0;
				file.write(QByteArray::number(x) + "\t" + QByteArray::number((i * 7) % 10 < 2 + k / 9.0 ? 1 : 0) + "\tg"
				           + QByteArray::number(i % 3) + "\t" + (i % 2 ? "m" : "f") + "\t" + (i % 5 < 2 ? "read" : "free") + "\ts"
				           + QByteArray::number(i % 4) + "\t" + (missing ? QByteArray() : QByteArray::number(900 + 5 * k)) + "\t"
				           + QByteArray::number(k) + "\t" + QByteArray::number(i / 12) + "\tt" + QByteArray::number(i % 12) + "\n");
			}
		}
		auto data = open_path(String(path.toUtf8().constData()));
		data->set_unit(data->find_column("x"), "Hz");
		data->set_unit(data->find_column("z"), "Hz");
		AnalysisView view(Handle<Analysis>::make(nullptr, data));
		auto summary = [&](const ExploreSpec &spec) { return ExplorePlotter(spec, data.get()).summary(); };
		auto value = [](const ExploreSummary &table, int row, const char *header, bool last = false) {
			const auto column = last ? table.headers.lastIndexOf(header) : table.headers.indexOf(header);
			return column < 0 || row >= int(table.rows.size()) ? std::nan("") : table.rows[size_t(row)][column].toDouble();
		};
		auto near = [](double a, double b) { return std::abs(a - b) <= 6e-5 * std::max(1.0, std::abs(b) / 100); };

		ExploreSpec means;
		means.type = ExplorePlotType::Means;
		means.x = "g";
		means.y = "x";
		means.y_scale = AxisScale::Log;
		ExploreSpec box = means;
		box.type = ExplorePlotType::BoxPlot;
		ExploreSpec proportion;
		proportion.type = ExplorePlotType::Proportion;
		proportion.x = "x";
		proportion.y = "y";
		proportion.logistic = true;
		proportion.x_scale = AxisScale::Log;
		ExploreSpec scatter;
		scatter.type = ExplorePlotType::Scatter;
		scatter.x = "x";
		scatter.y = "rank";
		scatter.x_scale = AxisScale::Log;
		scatter.regression = true;
		ExploreSpec histogram;
		histogram.type = ExplorePlotType::Histogram;
		histogram.x = "x";
		histogram.x_scale = AxisScale::Log;

		// ── The statistics on a logarithmic scale, against t.test(log10(x)), quantile() and glm(y ~ log10(x)) in R ──
		{
			const double mean[] = { 83.512710716, 87.794480424, 92.295730870 }, sd[] = { 2.428832518, 2.428835257, 2.428839821 };
			const double se[] = { 1.219487958, 1.219488266, 1.219488778 }, lo[] = { 55.129108083, 57.955595072, 60.926942966 };
			const double hi[] = { 126.509807498, 132.996146160, 139.815023079 };
			const auto table = summary(means), boxes = summary(box);
			bool ok = table.rows.size() == 3 && boxes.rows.size() == 3;
			for (int k = 0; k < 3; k++)
				ok = ok && near(value(table, k, "Geometric mean"), mean[k]) && near(value(table, k, "Geometric SD"), sd[k])
				     && near(value(table, k, "Geometric SE"), se[k]) && near(value(table, k, "95% CI lower"), lo[k])
				     && near(value(table, k, "95% CI upper"), hi[k]) && near(value(boxes, k, "Geometric mean"), mean[k]);
			check(ok, "log scale: geometric means, their deviations and intervals as in R");
			check(near(value(boxes, 0, "Q1"), 40.95594399) && near(value(boxes, 0, "Median"), 83.51249683)
			      && near(value(boxes, 0, "Q3"), 170.28952415) && near(value(boxes, 0, "Max"), 347.234), "log scale: quartiles as in R");
			ExploreSpec semitones = means;
			semitones.y_scale = AxisScale::Semitones;
			const auto st = summary(semitones);
			check(near(value(st, 0, "Geometric mean"), mean[0]) && near(value(st, 0, "SD (semitones)"), 15.36315613)
			      && near(value(st, 0, "95% CI lower"), lo[0]), "semitones: the same means, and deviations in semitones");
			const auto fit = summary(proportion);
			check(std::abs(value(fit, 0, "50% point") - 53.7139) < 0.001 && std::abs(value(fit, 0, "Slope (per factor of 10)") - 1.74064) < 1e-4
			      && std::abs(value(fit, 0, "Intercept") + 3.01146) < 1e-4, "log scale: the logistic curve of R");
		}

		// ── Zero and negative values, and the labels of the axis ──
		for (auto [spec, name] : { std::pair(means, "means"), std::pair(box, "boxplot"), std::pair(scatter, "scatter"), std::pair(histogram, "histogram"),
		                           std::pair(proportion, "proportion") })
		{
			PlotWidget plot;
			ExplorePlotter plotter(spec, data.get());
			plotter.render(&plot);
			const bool on_x = spec.x_scale == AxisScale::Log;
			check(plotter.drawnRowCount() == 60 && plotter.note().contains("2 rows") && plotter.note().contains("zero or negative"),
			      std::string("log scale: the rows without a logarithm are left out, with a note: ") + name);
			check((on_x ? plot.xLabel() : plot.yLabel()).endsWith(QStringLiteral("(Hz, log scale)")), std::string("log scale: said by the axis: ") + name);
			auto linear = spec;
			linear.x_scale = linear.y_scale = AxisScale::Linear;
			ExplorePlotter other(linear, data.get());
			other.render(&plot);
			check(other.drawnRowCount() == 62 && other.note().isEmpty(), std::string("linear scale: every row is drawn: ") + name);
		}
		{
			// rank is a straight line in log x: the points are evenly spaced along the axis, in the order of the ranks.
			auto places = rowPlaces(scatter, data.get());
			std::map<int, double> at;
			for (auto &[row, all] : places) at[int(data->get_number(row, data->find_column("rank")))] = all[0].x;
			const double step = (at[59] - at[0]) / 59;
			bool even = at.size() == 60;
			for (auto &[rank, x] : at) even = even && std::abs(x - at[0] - rank * step) < 2.5;
			check(even, "log scale: equal ratios are equal distances");
			// The limits are those of the original unit.
			ExploreSpec limited = scatter;
			limited.custom.x_min = 10;
			limited.custom.x_max = 1000;
			auto texts = plotTexts(limited, data.get(), QSize(900, 500));
			std::map<QString, double> ticks;
			for (auto &t : texts)
				if (t.rect.top() > 440) ticks[t.text] = t.rect.center().x();   // under the X axis
			check(ticks.count("10") && ticks.count("100") && ticks.count("1000")
			      && std::abs(ticks["100"] - (ticks["10"] + ticks["1000"]) / 2) < 2, "log scale: limits in the original unit");
			limited.custom.x_min = -10;
			ExplorePlotter plotter(limited, data.get());
			PlotWidget plot;
			plotter.render(&plot);
			check(plotter.note().contains("greater than zero") && plot.hasData(), "log scale: a note if a limit is negative");
		}

		// ── A table of panels: the columns, then the rows ──
		ExploreSpec table = scatter;
		table.x_scale = AxisScale::Linear;
		table.regression = false;
		table.facet = "g";
		table.facet_rows = "gender";
		{
			const intptr_t g = data->find_column("g"), gender = data->find_column("gender");
			// The bounds of the points of each panel.
			auto bounds = [&](const ExploreSpec &spec, intptr_t &shown) {
				std::map<std::pair<std::string, std::string>, QRectF> rects;
				shown = 0;
				for (auto &[row, all] : rowPlaces(spec, data.get()))
				{
					shown += all.size() == 1;
					auto &r = rects[{ data->get_cell(row, g).data(), data->get_cell(row, gender).data() }];
					const QPointF p(all[0].x, all[0].y);
					if (r.isNull()) r = QRectF(p, QSizeF(0.01, 0.01));
					r.setLeft(std::min(r.left(), p.x())); r.setRight(std::max(r.right(), p.x()));
					r.setTop(std::min(r.top(), p.y())); r.setBottom(std::max(r.bottom(), p.y()));
				}
				return rects;
			};
			intptr_t shown = 0;
			auto rects = bounds(table, shown);
			bool placed = rects.size() == 6 && shown == 62;
			for (std::string s : { "f", "m" })
				placed = placed && rects[{ "g0", s }].right() < rects[{ "g1", s }].left() && rects[{ "g1", s }].right() < rects[{ "g2", s }].left();
			for (std::string c : { "g0", "g1", "g2" }) placed = placed && rects[{ c, "f" }].bottom() < rects[{ c, "m" }].top();
			check(placed, "table of panels: every point is in the column and the row of its levels");
			const auto keys = summary(table);
			check(keys.key_count == 2 && keys.headers[0] == "g" && keys.headers[1] == "gender" && keys.rows.size() == 6
			      && keys.rows[1] .mid(0, 2) == QStringList({ "g0", "m" }), "table of panels: its summary has two keys");

			// A combination without data leaves an empty panel.
			ExploreSpec sparse = table;
			sparse.type = ExplorePlotType::Means;
			sparse.x = "gender";
			sparse.y = "rank";
			sparse.facet = "track";
			PlotWidget plot;
			ExplorePlotter(sparse, data.get()).render(&plot);
			check(plot.hasData() && summary(sparse).rows.size() == 12, "table of panels: some panels may be empty");
		}

		// ── Free axes ──
		{
			// Panels whose values of x are in different ranges.
			auto spans = [&](bool free_x, bool free_y, bool rows) {
				ExploreSpec spec = scatter;
				spec.x_scale = AxisScale::Linear;
				spec.regression = false;
				spec.x = "rank";
				spec.y = "time";
				spec.facet = "time";
				if (rows) spec.facet_rows = "gender";
				spec.free_x = free_x;
				spec.free_y = free_y;
				return spec;
			};
			auto count_ticks = [&](const ExploreSpec &spec, const QString &label) {
				int n = 0;
				for (auto &t : plotTexts(spec, data.get(), QSize(900, 600))) n += t.text == label && t.rect.height() < 9 && t.rect.width() > 0;
				return n;
			};
			ExplorePlotter plotter(spans(false, true, false), data.get());
			PlotWidget plot;
			plotter.render(&plot);
			check(plot.title().contains("(free Y axis)"), "free axes: said by the title");
			// With a shared axis, the ticks 0 to 5 are in each of the six panels. With a free one, a panel has the ticks around its value.
			check(count_ticks(spans(false, false, false), "3") > count_ticks(spans(false, true, false), "3"), "free Y axis: the panels have their own limits");

			ExploreSpec shared = means;
			shared.y_scale = AxisScale::Linear;
			shared.y = "rank";
			shared.x = "track";
			shared.facet = "speaker";
			int before = 0, after = 0;
			for (auto &t : plotTexts(shared, data.get(), QSize(1600, 900))) before += t.text.startsWith('t') && t.text.size() <= 3;
			shared.free_x = true;
			for (auto &t : plotTexts(shared, data.get(), QSize(1600, 900))) after += t.text.startsWith('t') && t.text.size() <= 3;
			// The rows of a speaker belong to three of the twelve tracks. "track" itself is the label of the axis.
			check(before == 48 && after == 12, "free X axis: a panel has the categories of its rows (" + std::to_string(before) + ", " + std::to_string(after) + ")");
		}

		// ── Several measurements ──
		ExploreSpec several = scatter;
		several.x = "rank";
		several.x_scale = AxisScale::Linear;
		several.regression = false;
		several.y = "x";
		several.more_y = { "z", "y" };
		several.group = "g";
		{
			const auto places = rowPlaces(several, data.get());
			const intptr_t z = data->find_column("z");
			bool ok = places.size() == 62, colors = true, column = true;
			for (auto &[row, all] : places)
			{
				// The last two rows have the same rank as the first two, and may hide them in the last panel.
				if (row > 1 && row < 60) ok = ok && all.size() == (std::isfinite(data->get_number(row, z)) ? 3u : 2u);
				for (auto &p : all)
				{
					column = column && std::abs(p.x - all[0].x) < 3;
					// Points of two groups may overlap in the last panel, whose values are 0 and 1.
					if (&p != &all.back()) colors = colors && sameHue(p.hue, all[0].hue);
				}
			}
			check(ok, "measurements: a row is in the panels of the values that it has, and a click opens it");
			check(column, "measurements: the X axis is shared");
			check(colors, "measurements: a group has the same color in every panel, one of them without the first group");
			ExplorePlotter plotter(several, data.get());
			PlotWidget plot;
			plotter.render(&plot);
			check(plot.title().contains("x, z, y ~ rank") && plotter.drawnRowCount() == 62, "measurements: named in the title");
			check(plotter.controls().more_y && !plotter.controls().facet_rows_combo && plotter.controls().facet_combo && !plotter.controls().axes_combo,
			      "measurements: Facet gives the columns only");

			const auto all = summary(several);
			check(all.headers[0] == "Measurement" && all.key_count == 2 && all.rows.size() == 3 + 2 + 3 && all.rows[3][0] == "z"
			      && all.headers.contains("Mean(Y)"), "measurements: the summary begins with their names");
			ExploreSpec alone = several;
			alone.y = "z";
			alone.more_y.clear();
			const auto one = summary(alone);
			check(all.rows[3][int(all.headers.indexOf("Mean(Y)"))] == one.rows[0][int(one.headers.indexOf("Mean(z)"))],
			      "measurements: the same statistics as alone");

			ExploreSpec bad = several;
			bad.more_y = { "gender" };
			ExplorePlotter bad_plotter(bad, data.get());
			bad_plotter.render(&plot);
			check(bad_plotter.hint().contains("gender") && !plot.hasData(), "measurements: a hint names the one that is not numeric");

			// Colors of the levels when a measurement lacks the first one.
			ExploreSpec boxes = several;
			boxes.type = ExplorePlotType::BoxPlot;
			boxes.x = "style";
			boxes.more_y = { "z" };
			check(summary(boxes).rows.size() == 6 + 4, "measurements: boxplots of each one");
			// Without X, a boxplot shows a single variable.
			boxes.x.clear();
			ExplorePlotter single(boxes, data.get());
			single.render(&plot);
			ExplorePlotter::cleanOptions(boxes, data.get());
			check(plot.hasData() && plot.title() == "x | g" && boxes.more_y.isEmpty() && !single.controls().more_y,
			      "measurements: they need an X axis (" + str(plot.title()) + (single.controls().more_y ? ", button)" : ")"));
			ExploreSpec limited = several;
			limited.custom.y_ranges["z"] = { 0, 5000 };
			auto texts = plotTexts(limited, data.get(), QSize(900, 600));
			check(std::any_of(texts.begin(), texts.end(), [](auto &t) { return t.text == "4000"; }), "measurements: the limits of one of them");
		}

		// ── Several measurements in the same panel ──
		ExploreSpec same_panel;
		same_panel.type = ExplorePlotType::Trajectory;
		same_panel.x = "time";
		same_panel.y = "x";
		same_panel.more_y = { "z" };
		same_panel.series = "track";
		same_panel.group = "g";
		same_panel.same_panel = true;
		{
			check(ExplorePlotter::canSharePanel(same_panel, data.get()), "same panel: for variables of the same unit");
			auto other = same_panel;
			other.more_y = { "rank" };
			check(!ExplorePlotter::canSharePanel(other, data.get()), "same panel: not for variables of different units");
			PlotWidget plot;
			ExplorePlotter plotter(same_panel, data.get());
			plotter.render(&plot);
			check(plot.yLabel() == "x, z (Hz)" && plotter.controls().same_panel_check && plotter.controls().axes_combo == false,
			      "same panel: the axis has all the names");
			int entries = 0;
			for (auto &t : plotTexts(same_panel, data.get(), QSize(900, 500))) entries += t.text == "g1";
			check(entries == 1, "same panel: a group is once in the legend");
			auto separate = same_panel;
			separate.same_panel = false;
			check(same(summary(same_panel), summary(separate)), "same panel: the summary does not change");
			bool clickable = false;
			auto texts = hoverTexts(same_panel, data.get(), clickable);
			check(clickable && std::any_of(texts.begin(), texts.end(), [](auto &t) { return t.rfind("z\n", 0) == 0; }),
			      "same panel: the tracks say what they measure");
		}

		// ── The tab and its scripts, and the labels in small plots ──
		{
			std::vector<std::pair<ExploreSpec, std::string>> specs = { { means, "means on a log scale" }, { box, "boxplot on a log scale" },
			    { proportion, "proportion on a log scale" }, { scatter, "scatter on a log scale" }, { histogram, "histogram on a log scale" },
			    { table, "table of panels" }, { several, "several measurements" }, { same_panel, "measurements in the same panel" } };
			auto add = [&](ExploreSpec spec, const std::string &what) { specs.push_back({ spec, what }); };
			auto s = scatter;
			s.y = "x";
			s.x = "z";
			s.x_scale = AxisScale::Semitones;
			s.y_scale = AxisScale::Log;
			s.custom.x_min = 30;
			s.custom.x_max = 60;
			add(s, "scatter with two scales");
			s = table;
			s.free_x = s.free_y = true;
			add(s, "table of panels with free axes");
			s = means;
			s.facet = "gender";
			s.facet_rows = "style";
			s.free_x = true;
			add(s, "table of means with a free X axis");
			s = several;
			s.type = ExplorePlotType::Means;
			s.x = "style";
			s.facet = "gender";
			s.pool = "speaker";
			s.custom.y_ranges["z"] = { 0, 2000 };
			add(s, "means of several measurements with panels");
			s = same_panel;
			s.facet = "gender";
			s.facet_rows = "style";
			s.free_y = true;
			s.y_scale = AxisScale::Semitones;
			s.tracks = false;
			add(s, "measurements in the same panels, in semitones");
			for (auto [type, x, y] : { std::tuple(ExplorePlotType::BarChart, "g", ""), std::tuple(ExplorePlotType::Heatmap, "g", "speaker"),
			                           std::tuple(ExplorePlotType::Histogram, "rank", ""), std::tuple(ExplorePlotType::BoxPlot, "g", "rank"),
			                           std::tuple(ExplorePlotType::Proportion, "g", "y"), std::tuple(ExplorePlotType::Proportion, "rank", "y"),
			                           std::tuple(ExplorePlotType::Trajectory, "time", "rank") })
			{
				ExploreSpec spec;
				spec.type = type;
				spec.x = x;
				spec.y = y;
				spec.facet = "style";
				spec.facet_rows = "gender";
				if (type == ExplorePlotType::Trajectory) spec.series = "track";
				add(spec, "table of panels, " + str(ExplorePlotter(spec, data.get()).summary().headers.join(' ')));
				if (type == ExplorePlotType::Heatmap) continue;
				spec.free_x = spec.free_y = true;
				add(spec, "table with free axes, " + str(ExplorePlotter(spec, data.get()).summary().headers.join(' ')));
			}
			ExploreSpec chart;
			chart.type = ExplorePlotType::FormantChart;
			chart.x = "z";
			chart.y = "x";
			chart.ellipse_level = 95;
			chart.align = eda::TimeAlignment::Normalized;
			chart.tracks = false;
			chart.group = "g";
			chart.means = true;
			chart.facet = "style";
			chart.facet_rows = "gender";
			add(chart, "table of formant charts");
			chart.means = false;
			chart.path = "time";
			chart.series = "track";
			add(chart, "table of formant paths");
			for (auto &[spec, what] : specs)
			{
				roundTrip(rt, view, spec, what);
				for (auto size : { QSize(900, 600), QSize(454, 340) })
					check(textsApart(plotTexts(spec, data.get(), size), size, what), what + ": the labels are apart at " + std::to_string(size.width()));
			}
			check(exploreSpecToScript(several, "data").contains("x + z + y ~ rank"), "measurements: the formula of the script");
			check(exploreSpecToScript(table, "data").contains("facet = [\"g\", \"gender\"]"), "table of panels: the option of the script");
		}

		// ── The choices of the tab ──
		{
			ExploreSpec start = scatter;
			start.x_scale = AxisScale::Linear;
			start.custom.x_min = 100;
			start.custom.x_max = 400;
			view.setExploreSpec(start);
			auto combo = [&](const char *tooltip, int index = 0) -> QComboBox * {
				for (auto *c : view.findChildren<QComboBox *>())
					if (c->toolTip().startsWith(tooltip) && index-- == 0) return c;
				return nullptr;
			};
			auto button = [&](const char *tooltip, int index = 0) -> QToolButton * {
				for (auto *b : view.findChildren<QToolButton *>())
					if (b->toolTip().startsWith(tooltip) && index-- == 0) return b;
				return nullptr;
			};
			auto *x_scale = combo("The scale of the axis"), *facet = combo("Split the plot"), *rows = combo("Lay the panels out");
			auto *axes = combo("The axes that have"), *second = combo("Another measurement");
			auto *add = button("Add a measurement"), *remove = button("Remove this measurement");
			check(x_scale && facet && rows && axes && second && add && remove, "the tab has the scales, the rows of panels and the measurements");
			if (!x_scale || !facet || !rows || !axes || !second || !add || !remove) return 1;
			x_scale->setCurrentText("Semitones");
			auto shown = view.exploreSpec();
			check(shown.x_scale == AxisScale::Semitones && std::abs(*shown.custom.x_min) < 1e-9 && std::abs(*shown.custom.x_max - 24) < 1e-9,
			      "tab: the limits follow the scale");
			x_scale->setCurrentText("Logarithmic");
			shown = view.exploreSpec();
			check(std::abs(*shown.custom.x_min - 100) < 1e-6 && std::abs(*shown.custom.x_max - 400) < 1e-6, "tab: the limits are back in Hz");

			check(rows->isHidden() && axes->isHidden(), "tab: no rows of panels without Facet");
			facet->setCurrentText("g");
			check(!rows->isHidden() && !axes->isHidden(), "tab: rows of panels with Facet");
			rows->setCurrentText("gender");
			axes->setCurrentText("X only");
			shown = view.exploreSpec();
			check(shown.facet_rows == "gender" && shown.free_y && !shown.free_x, "tab: the choices of the panels");
			check(second->parentWidget()->isHidden(), "tab: a single measurement at first");
			add->click();
			check(!second->parentWidget()->isHidden() && view.exploreSpec().more_y.isEmpty(), "tab: a second menu, still empty");
			second->setCurrentText("z");
			shown = view.exploreSpec();
			check(shown.more_y == QStringList("z") && shown.facet_rows.isEmpty() && !shown.free_y && rows->isHidden(),
			      "tab: a second measurement takes the place of the rows of panels");
			add->click();
			add->click();
			check(add->isHidden(), "tab: four measurements at most");
			combo("Another measurement", 2)->setCurrentText("y");
			remove->click();
			shown = view.exploreSpec();
			check(shown.more_y == QStringList("y") && !add->isHidden(), "tab: a measurement is removed");
			combo("Choose a plot type")->setCurrentText("Means");
			check(view.exploreSpec().more_y.isEmpty() && x_scale->currentText() == "Linear" && facet->currentIndex() == 0,
			      "tab: another type of plot starts afresh");
		}
	}

	// ── Density contours and ridgelines ──────────────────────────────────────────────────────────────────────────────

	{
		QTemporaryDir dir;
		const QString path = dir.filePath("densities.csv");
		{
			// Two groups of 60 points, the first one (a) at the bottom left, one of 8 points (few), and one of 25 points with
			// the same x (flat). "level" has 24 levels, more than a palette has colors, each of five values.
			QFile file(path);
			if (!file.open(QIODevice::WriteOnly)) return 2;
			std::mt19937 rng(7);
			auto normal = [&rng]() {   // the same on every platform
				const double u = (rng() + 0.5) / 4294967296.0, v = (rng() + 0.5) / 4294967296.0;
				return std::sqrt(-2 * std::log(u)) * std::cos(6.283185307179586 * v);
			};
			file.write("x\ty\tg\tsex\tstyle\tlevel\tpos\tsame\n");
			struct Part { const char *name; int n; double x, y, sx, sy; };
			int row = 0;
			for (auto &part : { Part{ "a", 60, 400, 300, 30, 25 }, Part{ "b", 60, 700, 520, 40, 45 }, Part{ "few", 8, 560, 420, 20, 20 },
			                    Part{ "flat", 25, 500, 500, 0, 30 } })
				for (int i = 0; i < part.n; i++, row++)
				{
					const double x = part.x + part.sx * normal(), y = part.y + part.sy * normal();
					file.write(QByteArray::number(x, 'f', 3) + "\t" + QByteArray::number(y, 'f', 3) + "\t" + part.name + "\t"
					           + (i % 2 ? "m" : "f") + "\t" + (i % 4 < 2 ? "read" : "free") + "\tl" + QByteArray::number(10 + row % 24) + "\t"
					           + QByteArray::number(i % 10) + "\t5\n");
				}
		}
		auto data = open_path(String(path.toUtf8().constData()));
		AnalysisView view(Handle<Analysis>::make(nullptr, data));
		const intptr_t x_col = data->find_column("x"), y_col = data->find_column("y"), g_col = data->find_column("g");
		auto column = [&](const char *group, intptr_t col) {
			std::vector<double> values;
			for (intptr_t r = 0; r < data->row_count(); r++)
				if (!group || std::string(data->get_cell(r, g_col).data()) == group) values.push_back(data->get_number(r, col));
			return values;
		};
		auto note = [&](const ExploreSpec &spec) {
			PlotWidget plot;
			ExplorePlotter plotter(spec, data.get());
			plotter.render(&plot);
			return plotter.note();
		};
		auto image = [&](const ExploreSpec &spec) {
			PlotWidget plot;
			plot.resize(900, 600);
			ExplorePlotter(spec, data.get()).render(&plot);
			return plot.grab().toImage();
		};

		ExploreSpec scatter;
		scatter.type = ExplorePlotType::Scatter;
		scatter.x = "x";
		scatter.y = "y";
		scatter.group = "g";
		scatter.contours = true;
		ExploreSpec alone = scatter;
		alone.show_points = false;

		// ── The outline drawn is that of density_2d() ──
		{
			// The places of the points give the scale of the axes, which is the same without the points.
			const auto places = rowPlaces(scatter, data.get());
			auto scale = [&](intptr_t col, bool across) {
				double n = 0, sv = 0, sp = 0, svv = 0, svp = 0;
				for (auto &[row, all] : places)
				{
					const double v = data->get_number(row, col), p = across ? all[0].x : all[0].y;
					n++; sv += v; sp += p; svv += v * v; svp += v * p;
				}
				const double slope = (n * svp - sv * sp) / (n * svv - sv * sv);
				return std::pair((sp - slope * sv) / n, slope);
			};
			const auto [x0, x1] = scale(x_col, true);
			const auto [y0, y1] = scale(y_col, false);
			for (double smoothing : { 1.0, 2.0 })
			{
				auto spec = alone;
				spec.bandwidth = smoothing;
				double left = 1e9, right = -1e9, bottom = 1e9, top = -1e9;
				eda::Density2DOptions options;
				options.adjust = smoothing;
				const auto density = eda::density_2d(column("a", x_col), column("a", y_col), options);
				eda::extend_range(density.regions, left, right, bottom, top);
				// The blue pixels of the frame, away from the legend.
				const QImage drawn = image(spec);
				const int blue = rowHues(scatter, data.get()).at(0);
				int l = 1000, r = -1, t = 1000, b = -1;
				for (int x = 60; x < 600; x++)
					for (int y = 20; y < 560; y++)
						if (sameHue(hueOf(drawn.pixel(x, y)), blue)) { l = std::min(l, x); r = std::max(r, x); t = std::min(t, y); b = std::max(b, y); }
				if (smoothing == 1.0)
				{
					auto close = [](double pixel, double place) { return std::abs(pixel - place) <= 4; };
					const bool ok = close(l, x0 + x1 * left) && close(r, x0 + x1 * right) && close(b, y0 + y1 * bottom) && close(t, y0 + y1 * top);
					if (!ok) std::printf("  expected: %.1f %.1f %.1f %.1f, drawn: %d %d %d %d\n", x0 + x1 * left, x0 + x1 * right,
					                     y0 + y1 * bottom, y0 + y1 * top, l, r, b, t);
					check(ok, "contours: the outline of a group is that of its 95% region, on the axes of the points");
				}
				// The axes make room for a larger region.
				else check(l > 65 && b < 545 && r > l, "contours: the axes cover the regions with more smoothing");
			}
		}

		// ── The points, and the groups without contours ──
		{
			check(draw(scatter, data.get()).clicks > 0 && draw(alone, data.get()).clicks == 0, "contours: nothing to click without the points");
			const QString text = note(scatter);
			check(text.contains("few") && text.contains("flat") && text.contains("at least 20 points") && !text.contains("a, "),
			      "contours: a note names the groups that have none (" + str(text) + ")");
			auto one = scatter;
			one.group.clear();
			auto bare = one;
			bare.contours = false;
			check(note(one).isEmpty() && image(one) != image(bare),
			      "contours: without groups");
			auto levels = one;
			levels.contour_levels = { 0.25, 0.5, 0.75 };
			check(image(levels) != image(one), "contours: other levels give other lines");
			auto constant = one;
			constant.x = "same";
			check(note(constant).contains("There are no contours"), "contours: a note if there are none at all");
			auto panels = scatter;
			panels.facet = "sex";
			panels.show_points = false;
			check(note(panels).contains("in some panels") && image(panels) != image(alone), "contours: in panels");
			auto plain = scatter;
			plain.contours = false;
			plain.show_points = false;
			check(!ExplorePlotter::canHidePoints(plain, data.get()) && draw(plain, data.get()).clicks > 0,
			      "points: they are drawn if there is nothing else");
			plain.ellipses = true;
			check(ExplorePlotter::canHidePoints(plain, data.get()) && draw(plain, data.get()).clicks == 0, "points: hidden under ellipses");
			auto colored = one;
			colored.color = "pos";
			colored.show_points = false;
			check(!ExplorePlotter::canHidePoints(colored, data.get()) && draw(colored, data.get()).clicks > 0,
			      "points: they are drawn if their color shows a variable");
			auto pooled = scatter;
			pooled.pool = "level";
			check(note(pooled).contains("few"), "contours: of the means of the speakers");
			auto same_summary = scatter;
			same_summary.contours = false;
			check(same(ExplorePlotter(scatter, data.get()).summary(), ExplorePlotter(same_summary, data.get()).summary()),
			      "contours: the summary does not change");
		}

		// ── Ridgelines ──
		ExploreSpec ridges;
		ridges.type = ExplorePlotType::Histogram;
		ridges.x = "x";
		ridges.group = "g";
		ridges.hist_show = "ridges";
		{
			auto names = [&](const ExploreSpec &spec, const QStringList &wanted, QSize size = QSize(900, 600)) {
				std::map<double, QString> rows;   // from the top
				for (auto &t : plotTexts(spec, data.get(), size))
					if (wanted.contains(t.text)) rows[t.rect.center().y() + t.rect.center().x() * 1e-4] = t.text;
				QStringList out;
				for (auto &[y, name] : rows) out << name;
				return out;
			};
			const QStringList groups = { "a", "b", "few", "flat" };
			check(names(ridges, groups) == groups, "ridgelines: a row for each level, from the top (" + str(names(ridges, groups).join(' ')) + ")");
			auto ordered = ridges;
			ordered.order["g"] = { "flat", "b", "a", "few" };
			check(names(ordered, groups) == QStringList({ "flat", "b", "a", "few" }), "ridgelines: the rows follow the chosen order");

			// The colors of the groups, from the top to the bottom; the third row is narrow, and the fourth one is a tick.
			const QImage drawn = image(ridges);
			std::vector<int> seen;
			for (int y = 0; y < drawn.height(); y++)
				for (int x = 80; x < drawn.width(); x++)
				{
					const int hue = hueOf(drawn.pixel(x, y));
					if (hue >= 0 && std::none_of(seen.begin(), seen.end(), [&](int h) { return sameHue(h, hue); })) seen.push_back(hue);
				}
			check(seen.size() >= 4, "ridgelines: a color for each row (" + std::to_string(seen.size()) + ")");

			auto many = ridges;
			many.group = "level";
			many.x = "y";
			std::set<int> hues;
			const QImage rows = image(many);
			for (int y = 0; y < rows.height(); y++)
				for (int x = 80; x < rows.width(); x++)
					if (int hue = hueOf(rows.pixel(x, y)); hue >= 0) hues.insert(hue);
			check(!hues.empty() && sameHue(*hues.begin(), *hues.rbegin()), "ridgelines: one color for more rows than there are colors");
			many.custom.colors.custom["l15"] = QColor(220, 40, 40);
			const QImage chosen = image(many);
			int red = 0;
			for (int y = 0; y < chosen.height(); y++)
				for (int x = 80; x < chosen.width(); x++)
					if (int hue = hueOf(chosen.pixel(x, y)); hue >= 0) red += sameHue(hue, 0);
			check(red > 50, "ridgelines: except for a level whose color was chosen (" + std::to_string(red) + " pixels)");
			QStringList levels;
			for (int i = 0; i < 24; i++) levels << QStringLiteral("l%1").arg(10 + i);
			check(names(many, levels).size() == 24, "ridgelines: the names of 24 rows");
			check(names(many, levels, QSize(454, 200)).size() < 24, "ridgelines: some of the names if there is no room for all");

			PlotWidget plot;
			auto none = ridges;
			none.group.clear();
			ExplorePlotter plotter(none, data.get());
			plotter.render(&plot);
			check(!plot.hasData() && plotter.hint().contains("Group"), "ridgelines: a hint without a group");
			ExplorePlotter drawer(ridges, data.get());
			drawer.render(&plot);
			check(drawer.drawnRowCount() == 153 && plot.yLabel() == "g" && plot.xLabel() == "x" && !drawer.controls().bins_spin,
			      "ridgelines: the names of the axes, and no bins");

			// Panels: the same rows in each of them, or with a free Y axis, those that have data.
			auto panels = ridges;
			panels.facet = "pos";
			// The group of 8 points is not in the panels of the positions 8 and 9.
			const auto shared = names(panels, { "few" }, QSize(1600, 1200)).size();
			panels.free_y = true;
			const auto own = names(panels, { "few" }, QSize(1600, 1200)).size();
			check(shared == 10 && own == 8, "ridgelines: a free Y axis has the rows with data (" + std::to_string(shared) + ", " + std::to_string(own) + ")");
		}

		// ── The tab, its scripts, and the labels in small plots ──
		{
			std::vector<std::pair<ExploreSpec, std::string>> specs = { { scatter, "contours" }, { alone, "contours without points" }, { ridges, "ridgelines" } };
			auto add = [&](ExploreSpec spec, const std::string &what) { specs.push_back({ spec, what }); };
			auto s = scatter;
			s.contour_levels = { 0.25, 0.5, 0.9 };
			s.bandwidth = 1.5;
			s.facet = "sex";
			s.facet_rows = "style";
			add(s, "contours in a table of panels");
			s = alone;
			s.group.clear();
			s.x_scale = s.y_scale = AxisScale::Log;
			s.regression = true;
			add(s, "contours on log axes, without groups");
			s = scatter;
			s.style = "sex";
			add(s, "contours with line types");
			s = scatter;
			s.contours = false;
			s.show_points = false;
			s.means = s.ellipses = true;
			s.type = ExplorePlotType::FormantChart;
			s.ellipse_level = 95;
			add(s, "formant chart with ellipses only");
			s.contours = true;
			s.ellipses = false;
			s.formant_scale = FormantScale::Bark;
			add(s, "formant chart with contours and means");
			s = ridges;
			s.bandwidth = 0.5;
			s.x_scale = AxisScale::Log;
			add(s, "ridgelines on a log axis");
			s.facet = "sex";
			s.facet_rows = "style";
			s.free_x = s.free_y = true;
			add(s, "ridgelines in a table of panels");
			s = ridges;
			s.group = "level";
			s.x = "y";
			add(s, "ridgelines with many rows");
			for (auto &[spec, what] : specs)
			{
				roundTrip(rt, view, spec, what);
				for (auto size : { QSize(900, 600), QSize(454, 340) })
					check(textsApart(plotTexts(spec, data.get(), size), size, what), what + ": the labels are apart at " + std::to_string(size.width()));
			}
			check(exploreSpecToScript(alone, "data").contains("contours = true, points = false"), "contours: the options of the script");

			auto box = [&](const char *text, bool points_of_scatter = false) -> QCheckBox * {
				for (auto *c : view.findChildren<QCheckBox *>())
					if (c->text() == text && (!points_of_scatter || c->toolTip().startsWith("Draw the points."))) return c;
				return nullptr;
			};
			auto *contours = box("Contours"), *points = box("Points", true);
			check(contours && points, "tab: the check boxes of the contours and of the points");
			if (!contours || !points) return 1;
			auto start = scatter;
			start.contours = false;
			view.setExploreSpec(start);
			check(!contours->isHidden() && points->isHidden(), "tab: the points cannot be hidden if there is nothing else");
			contours->setChecked(true);
			check(!points->isHidden() && points->isChecked() && contours->toolTip().contains("50% and 95%"), "tab: they can with contours");
			points->setChecked(false);
			check(view.exploreSpec().contours && !view.exploreSpec().show_points, "tab: contours without points");
			contours->setChecked(false);
			check(points->isHidden() && ExplorePlotter::canHidePoints(view.exploreSpec(), data.get()) == false, "tab: the points are back");
			contours->setChecked(true);
			for (auto *c : view.findChildren<QComboBox *>())
				if (c->toolTip().startsWith("Choose a plot type")) c->setCurrentText("Histogram");
			check(contours->isHidden() && !view.exploreSpec().contours && view.exploreSpec().show_points, "tab: another type of plot starts afresh");
		}

		// ── Speed: contours of 50,000 points in three groups ──
		{
			const QString big = dir.filePath("big.csv");
			{
				QFile file(big);
				if (!file.open(QIODevice::WriteOnly)) return 2;
				std::mt19937 rng(3);
				std::normal_distribution<double> z;
				QByteArray text = "x\ty\tg\n";
				for (int i = 0; i < 50000; i++)
					text += QByteArray::number(500 + 200 * (i % 3) + 50 * z(rng)) + "\t" + QByteArray::number(400 + 30 * z(rng)) + "\tg" + QByteArray::number(i % 3) + "\n";
				file.write(text);
			}
			auto tokens = open_path(String(big.toUtf8().constData()));
			for (bool contours : { false, true })
			{
				auto spec = alone;
				spec.contours = contours;
				spec.show_points = !contours;
				PlotWidget plot;
				plot.resize(900, 600);
				QElapsedTimer timer;
				timer.start();
				ExplorePlotter(spec, tokens.get()).render(&plot);
				const auto computed = timer.elapsed();
				plot.grab();
				std::printf("  50,000 points, %s: %lld ms, drawn in %lld ms\n", contours ? "contours" : "points", (long long) computed,
				            (long long) (timer.elapsed() - computed));
			}
		}
	}

	// ── Finishing of figures: text, lines and notes, pages ───────────────────────────────────────────────────────────

	{
		QTemporaryDir dir;
		const QString path = dir.filePath("points.csv");
		{
			// 16 points far from each other, two groups and two panels.
			QFile file(path);
			if (!file.open(QIODevice::WriteOnly)) return 2;
			file.write("x\ty\tg\tsex\ttime\n");
			for (int i = 0; i < 16; i++)
				file.write(QByteArray::number(400 + 130 * i) + "\t" + QByteArray::number(250 + 40 * ((i * 7) % 16)) + "\t" + (i % 2 ? "b" : "a") + "\t"
				           + (i % 4 < 2 ? "f" : "m") + "\t" + QByteArray::number(i % 4) + "\n");
		}
		auto data = open_path(String(path.toUtf8().constData()));
		AnalysisView view(Handle<Analysis>::make(nullptr, data));
		auto image = [&](const ExploreSpec &spec) {
			PlotWidget plot;
			plot.resize(900, 600);
			ExplorePlotter(spec, data.get()).render(&plot);
			return plot.grab().toImage();
		};
		ExploreSpec scatter;
		scatter.type = ExplorePlotType::Scatter;
		scatter.x = "x";
		scatter.y = "y";
		scatter.group = "g";
		ExploreSpec box = scatter;
		box.type = ExplorePlotType::BoxPlot;
		box.x = "g";
		box.group = "sex";
		ExploreSpec histogram = scatter;
		histogram.type = ExplorePlotType::Histogram;
		histogram.y.clear();
		ExploreSpec panels = scatter;
		panels.facet = "sex";
		ExploreSpec means = box;
		means.type = ExplorePlotType::Means;
		ExploreSpec ridges = histogram;
		ridges.hist_show = "ridges";
		ExploreSpec chart = scatter;
		chart.type = ExplorePlotType::FormantChart;
		ExploreSpec colored = scatter;
		colored.group.clear();
		colored.color = "time";
		const std::vector<std::pair<ExploreSpec, std::string>> all = {
			{ scatter, "scatter plot" }, { box, "boxplot" }, { histogram, "histogram" }, { panels, "panels" }, { means, "means" },
			{ ridges, "ridgelines" }, { chart, "formant chart" }, { colored, "color scale" } };

		// ── The size of the text is that of the whole drawing ──
		for (auto &[spec, what] : all)
		{
			auto twice = spec;
			twice.custom.font_size = 22;
			const auto small = plotTexts(spec, data.get(), QSize(500, 350)), large = plotTexts(twice, data.get(), QSize(1000, 700));
			bool same = small.size() == large.size() && small.size() > 8;
			for (size_t i = 0; same && i < small.size(); i++)
				same = small[i].text == large[i].text && std::abs(2 * small[i].rect.x() - large[i].rect.x()) < 0.5
				       && std::abs(2 * small[i].rect.bottom() - large[i].rect.bottom()) < 0.5
				       && std::abs(2 * small[i].rect.width() - large[i].rect.width()) < 0.5;
			check(same, "text size: twice the text in twice the size is the same drawing, " + what);
			for (auto [size, width] : { std::pair(7.0, 227), std::pair(9.0, 340), std::pair(14.0, 454), std::pair(18.0, 700) })
				for (const char *family : { "", "Noto Serif", "Noto Sans", "Inter" })
				{
					if (*family && !QFontDatabase::hasFamily(family)) continue;
					auto s = spec;
					s.custom.font = family;
					s.custom.font_size = size;
					const QSize plot_size(width, int(width * 0.75));
					const auto name = what + " at " + std::to_string(int(size)) + " pt, " + (*family ? family : "default font");
					check(textsApart(plotTexts(s, data.get(), plot_size), plot_size, name), "text size: the labels are apart, " + name);
				}
		}

		// ── Legends: in the frame if there is room, or else on its right, always whole ──
		{
			const QString many_path = dir.filePath("legends.csv");
			{
				QFile file(many_path);
				if (!file.open(QIODevice::WriteOnly)) return 2;
				file.write("x\ty\tspeaker\tvowel\tage\tsex\tname\n");
				for (int i = 0; i < 624; i++)
					file.write(QByteArray::number(400 + (i * 37) % 1900) + "\t" + QByteArray::number(250 + (i * 53) % 640) + "\tspk_" + QByteArray::number(10 + i % 26)
					           + "\tv" + QByteArray::number(i % 8) + "\tage" + QByteArray::number((i / 8) % 3) + "\t" + (i % 52 < 26 ? "f" : "m") + "\tgroup with a long name "
					           + QByteArray::number(i % 3) + "\n");
			}
			auto many = open_path(String(many_path.toUtf8().constData()));
			auto spec = [](ExplorePlotType type, const char *x, const char *y, const char *group, const char *style = "", const char *facet = "") {
				ExploreSpec s;
				s.type = type;
				s.x = x; s.y = y; s.group = group; s.style = style; s.facet = facet;
				return s;
			};
			struct Case { ExploreSpec spec; std::string what; int labels; const char *start; };
			std::vector<Case> cases;
			for (auto [group, labels, start] : { std::tuple("vowel", 8, "v"), std::tuple("speaker", 26, "spk_"), std::tuple("name", 3, "group with") })
			{
				const std::string by = std::string(" by ") + group;
				cases.push_back({ spec(ExplorePlotType::Scatter, "x", "y", group), "scatter plot" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::FormantChart, "x", "y", group), "formant chart" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::BoxPlot, "sex", "y", group), "boxplot" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::Means, "sex", "y", group), "means" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::Histogram, "x", "", group), "histogram" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::BarChart, "sex", "", group), "bar chart" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::Scatter, "x", "y", group, "", "sex"), "panels" + by, labels, start });
				cases.push_back({ spec(ExplorePlotType::Scatter, "x", "y", group, "age"), "scatter plot with styles" + by, labels, start });
			}
			for (auto &c : cases)
			{
				for (auto [width, height, font_size] : { std::tuple(900, 600, 0.0), std::tuple(605, 378, 18.0), std::tuple(454, 340, 9.0), std::tuple(302, 227, 9.0),
				                                         std::tuple(302, 227, 12.0), std::tuple(700, 260, 14.0) })
				{
					auto s = c.spec;
					s.custom.font_size = font_size;
					s.custom.title = "Title";
					const QSize size(width, height);
					const std::string name = c.what + ", " + std::to_string(width) + " x " + std::to_string(height) + " at " + std::to_string(int(font_size)) + " pt";
					const auto texts = plotTexts(s, many.get(), size);
					check(textsApart(texts, size, name), "legends: no text touches another one, or is out of the plot, " + name);
					// The names are shortened in the middle: their first and last characters are there. The lowest one is over the
					// labels of the X axis.
					std::set<QString> found;
					for (auto &t : texts)
						if (t.text.startsWith(QString(c.start).left(1)) && (t.text.contains(QChar(0x2026)) || t.text.startsWith(c.start))) found.insert(t.text);
					check(int(found.size()) == c.labels, "legends: a different text for each group, " + name + ": " + std::to_string(found.size()));
				}
			}
		}

		// ── The points are where they are drawn ──
		for (double size : { 0.0, 7.0, 20.0 })
		{
			auto s = scatter;
			s.custom.font_size = size;
			const auto places = rowPlaces(s, data.get());
			std::set<int> hues[2];
			for (auto &[row, all_places] : places)
				if (all_places.size() == 1 && all_places[0].hue >= 0) hues[row % 2].insert(all_places[0].hue / 12);
			// The legend may cover a point.
			check(places.size() == 16 && hues[0].size() == 1 && hues[1].size() == 1 && hues[0] != hues[1],
			      "text size: a click opens the row of the point under the mouse, at " + std::to_string(int(size)));
			bool clickable = false;
			const auto texts = hoverTexts(s, data.get(), clickable);
			check(clickable, "text size: the points can be clicked, at " + std::to_string(int(size)));
		}

		// ── Lines at the points through which they go ──
		for (auto [what, x_scale, y_scale, formant, size] : { std::tuple("linear axes", AxisScale::Linear, AxisScale::Linear, false, 0.0),
		                                                std::tuple("logarithmic axes", AxisScale::Log, AxisScale::Log, false, 0.0),
		                                                std::tuple("axes in semitones", AxisScale::Semitones, AxisScale::Semitones, false, 0.0),
		                                                std::tuple("reversed axes", AxisScale::Linear, AxisScale::Linear, true, 0.0),
		                                                std::tuple("large text", AxisScale::Linear, AxisScale::Linear, false, 18.0) })
		{
			auto s = scatter;
			if (formant) s = chart;
			s.x_scale = x_scale;
			s.y_scale = y_scale;
			s.custom.font_size = size;
			const intptr_t row = 5;
			auto value = [&](const char *name, AxisScale scale) {
				const double v = data->get_number(row, data->find_column(name));
				return scale == AxisScale::Semitones ? 12 * std::log2(v / 100) : v;
			};
			auto places = rowPlaces(s, data.get());
			s.custom.references.vertical = { { value("x", x_scale), "" } };
			s.custom.references.horizontal = { { value("y", y_scale), "" } };
			const auto lines = drawnLines(image(s));
			const bool found = places[row].size() == 1 && lines.rows.size() == 1 && lines.columns.size() == 1;
			check(found && std::abs(lines.columns[0] - places[row][0].x) < 2.5 && std::abs(lines.rows[0] - places[row][0].y) < 2.5,
			      std::string("lines: they go through the point with the same values, ") + what);
		}
		{
			// The axes make room for them, unless their limits are given.
			auto s = scatter;
			s.custom.references.horizontal = { { 20, "low" }, { 500, "" } };
			s.custom.references.vertical = { { 4000, "far" } };
			s.custom.references.notes = { { 3000, 1500, "a note" } };
			auto texts = plotTexts(s, data.get(), QSize(900, 600));
			auto count = [&](const char *text) { return std::count_if(texts.begin(), texts.end(), [&](const PlotText &t) { return t.text == text; }); };
			auto lines = drawnLines(image(s));
			check(lines.rows.size() == 2 && lines.columns.size() == 1 && count("low") == 1 && count("far") == 1 && count("a note") == 1,
			      "lines: the axes show those beyond the data, with their labels");
			s.custom.x_min = 300; s.custom.x_max = 2500;
			s.custom.y_min = 200; s.custom.y_max = 900;
			texts = plotTexts(s, data.get(), QSize(900, 600));
			lines = drawnLines(image(s));
			check(lines.rows.size() == 1 && lines.columns.empty() && count("low") == 0 && count("a note") == 0, "lines: the limits given are kept");

			// In every panel, also if each has its own axes.
			for (bool free : { false, true })
			{
				auto p = panels;
				p.free_x = p.free_y = free;
				p.custom.references.horizontal = { { 20, "low" } };
				p.custom.references.vertical = { { 4000, "far" } };
				p.custom.references.notes = { { 1000, 1200, "here" } };
				texts = plotTexts(p, data.get(), QSize(900, 600));
				lines = drawnLines(image(p));
				check(count("low") == 2 && count("far") == 2 && count("here") == 2 && lines.columns.size() == 2,
				      std::string("lines: in both panels") + (free ? " with free axes" : ""));
			}
			// Labels of lines that are close to each other do not overlap.
			s = histogram;
			s.custom.references.vertical = { { 1000, "first" }, { 1010, "second" }, { 1020, "third" } };
			s.custom.references.horizontal = { { 1, "one" }, { 1.02, "two" } };
			texts = plotTexts(s, data.get(), QSize(700, 500));
			check(count("first") == 1 && count("second") == 1 && count("third") == 1 && count("one") == 1 && count("two") == 1
			      && textsApart(texts, QSize(700, 500), "close lines"), "lines: the labels of close lines are apart");
			for (auto spec : { box, means })
			{
				spec.custom.references.horizontal = { { 400, "level" } };
				spec.custom.references.vertical = { { 1, "ignored" } };
				texts = plotTexts(spec, data.get(), QSize(700, 500));
				lines = drawnLines(image(spec));
				check(count("level") == 1 && count("ignored") == 0 && lines.rows.size() == 1 && lines.columns.empty(), "lines: only on numeric axes");
			}
		}

		// ── The tab and its scripts ──
		{
			auto s = scatter;
			s.custom.font_size = 9;
			if (QFontDatabase::hasFamily("Noto Serif")) s.custom.font = "Noto Serif";
			s.custom.references.horizontal = { { 300, "" }, { 400, "chance \"level\"" }, { 450, "" } };
			s.custom.references.vertical = { { 1000.5, "" } };
			s.custom.references.notes = { { 1000, 500, "one\ntwo" }, { 1500, 300, "merger" } };
			roundTrip(rt, view, s, "lines, notes and text");
			check(g_viewed.spec.custom.references == PlotReferences({ { { 300, "" }, { 450, "" }, { 400, "chance \"level\"" } }, { { 1000.5, "" } },
			                                                        s.custom.references.notes }), "lines: the script has the same ones");
			for (auto [spec, what] : { std::pair(panels, "panels"), std::pair(box, "boxplot"), std::pair(ridges, "ridgelines") })
			{
				spec.custom.references = s.custom.references;
				// Those that the axes cannot show are left out of the script.
				view.setExploreSpec(spec);
				check(run(rt, view.plotScript(AnalysisView::Page::Exploration)), std::string("lines: the copied script runs, ") + what);
			}
			// The scale of the axis changes, but not the place of the lines.
			view.setExploreSpec(s);
			for (auto *c : view.findChildren<QComboBox *>())
				if (c->findData(int(AxisScale::Semitones)) >= 0 && c->currentText() == "Linear" && c->findText("Semitones") >= 0 && !c->isHidden())
					c->setCurrentIndex(c->findData(int(AxisScale::Semitones)));
			{
				const auto spec = view.exploreSpec();
				const auto &lines = spec.custom.references;
				check(spec.x_scale == AxisScale::Semitones && spec.y_scale == AxisScale::Semitones
				      && std::abs(lines.horizontal.at(0).value - 12 * std::log2(3.0)) < 1e-9 && std::abs(lines.vertical.at(0).value - 12 * std::log2(10.005)) < 1e-9
				      && std::abs(lines.notes.at(1).x - 12 * std::log2(15.0)) < 1e-9 && std::abs(lines.notes.at(1).y - 12 * std::log2(3.0)) < 1e-9,
				      "the tab: the lines and notes stay at their place on an axis in semitones");
			}
			for (auto *c : view.findChildren<QComboBox *>())
				if (c->findText("Boxplot") >= 0 && c->toolTip().startsWith("Choose a plot type")) c->setCurrentText("Boxplot");
			const auto after = view.exploreSpec().custom;
			check(after.references.isEmpty() && after.font_size == 9 && after.font == s.custom.font,
			      "the tab: another type of plot starts without lines, but with the same text");
			check(view.diagnosticsSpec().custom.font_size == 9 && view.effectsSpec().custom.font_size == 9, "the tab: the text is that of the other tabs too");
		}

		// ── The dialog ──
		{
			view.setExploreSpec(scatter);
			QAction *customize = nullptr;
			for (auto *a : view.findChildren<QAction *>()) if (a->text().startsWith("Customize")) customize = a;
			check(customize != nullptr, "dialog: the action");
			if (!customize) return 1;
			auto inDialog = [&](auto edit) {
				bool done = false;
				QTimer::singleShot(0, [&]() {
					auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
					if (!dialog) return;
					edit(dialog);
					done = true;
					if (dialog->isVisible()) dialog->reject();
				});
				customize->trigger();
				return done;
			};
			auto ok = [](QDialog *dialog) { dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click(); };
			auto add = [](QDialog *dialog, int kind, const QStringList &cells) {
				for (auto *button : dialog->findChildren<QPushButton *>())
					if (button->menu()) button->menu()->actions()[kind]->trigger();
				auto *table = dialog->findChild<QTableWidget *>();
				for (int i = 0; i < 3; i++) table->item(table->rowCount() - 1, i + 1)->setText(cells[i]);
			};
			bool refused = false;
			check(inDialog([&](QDialog *dialog) {
				add(dialog, 0, { "", "300,5", "level" });
				add(dialog, 1, { "abc", "", "" });
				QTimer::singleShot(0, [&]() {
					if (auto *message = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
					{
						refused = message->text().contains("Row 2");
						message->accept();
					}
				});
				ok(dialog);
				refused = refused && dialog->isVisible();
				auto *table = dialog->findChild<QTableWidget *>();
				table->item(1, 1)->setText("900");
				add(dialog, 2, { "1000", "500", "here" });
				for (auto *spin : dialog->findChildren<QDoubleSpinBox *>()) spin->setValue(14);
				if (argc > 2) dialog->grab().save(QString::fromLocal8Bit(argv[2]) + "/customize.png");
				ok(dialog);
			}), "dialog: opened");
			const auto custom = view.exploreSpec().custom;
			check(refused, "dialog: a line without a number is refused");
			check(custom.references == PlotReferences({ { { 300.5, "level" } }, { { 900, "" } }, { { 1000, 500, "here" } } }) && custom.font_size == 14
			      && custom.font.isEmpty(), "dialog: lines, notes and text size");
			inDialog([&](QDialog *dialog) {
				check(dialog->findChild<QTableWidget *>()->rowCount() == 3, "dialog: it shows the lines and notes");
				dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Reset)->click();
				ok(dialog);
			});
			check(view.exploreSpec().custom.isEmpty(), "dialog: Reset");
			view.setExploreSpec(box);
			inDialog([&](QDialog *dialog) {
				int kinds = 0;
				for (auto *button : dialog->findChildren<QPushButton *>()) if (button->menu()) kinds = int(button->menu()->actions().size());
				check(kinds == 1, "dialog: only horizontal lines in a boxplot");
			});
		}

		// ── Several plots on a page ──
		{
			const QString file = dir.filePath("page.svg");
			const QString plots = QStringLiteral("var data = get_dataset(\"%1\")\nvar a = plot(\"y ~ x\", data, \"scatter\", title = \"First\", font_size = 8)\n"
			                                     "var b = plot(\"~ x\", data, \"histogram\", title = \"Second\", font_size = 8)\n").arg(QString::fromUtf8(data->path().data()));
			auto page = [&](const QString &call) {
				QFile::remove(file);
				run(rt, plots + QStringLiteral("export_figure(%1)\nview(a)").arg(QString(call).replace("FILE", QLatin1Char('"') + file + QLatin1Char('"'))));
				return svgTexts(file);
			};
			auto where = [](const std::vector<PlotText> &texts, const char *text) {
				for (auto &t : texts) if (t.text == text) return t.rect.topLeft();
				return QPointF(-1, -1);
			};
			auto texts = page("[a, b, a], FILE, columns = 2, letters = true, width = 16, height = 12");
			const QPointF a = where(texts, "(a)"), b = where(texts, "(b)"), c = where(texts, "(c)");
			// 454 x 340 points, with 12 points between the plots.
			check(a.x() > 0 && std::abs(b.x() - a.x() - 233) < 1.5 && std::abs(b.y() - a.y()) < 0.5 && std::abs(c.x() - a.x()) < 0.5
			      && std::abs(c.y() - a.y() - 176) < 1.5, "page: the letters are at the places of the plots");
			check(std::abs(where(texts, "First").y() - a.y()) < 3 && where(texts, "First").x() > a.x() + 10, "page: a letter is on the line of the title");
			check(textsApart(texts, QSize(454, 340), "page"), "page: the labels are apart");
			texts = page("[a, b], FILE, widths = [2, 1], width = 18, height = 6, font_size = 7, letters = true");
			check(std::abs(where(texts, "(b)").x() - where(texts, "(a)").x() - (510 - 12) * 2 / 3.0 - 12) < 1.5, "page: widths");
			texts = page("[a, b], FILE, columns = 1, heights = [1, 3], width = 8, height = 16, letters = true");
			check(std::abs(where(texts, "(b)").y() - where(texts, "(a)").y() - (454 - 12) / 4.0 - 12) < 1.5, "page: heights");
			check(where(page("[a], FILE"), "(a)").x() < 0, "page: no letters by default");
			QFile svg(file);
			check(svg.open(QIODevice::ReadOnly) && !svg.readAll().contains("<image"), "page: the plots are not images");
		}
	}

	std::printf("\n%s\n", g_failures == 0 ? "All tests passed." : (std::to_string(g_failures) + " test(s) FAILED.").c_str());
	return g_failures == 0 ? 0 : 1;
}
