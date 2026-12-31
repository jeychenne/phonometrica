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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <numeric>
#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QImageWriter>
#include <QMenu>
#include <QMessageBox>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSvgGenerator>
#include <phon/gui/figure_export.hpp>
#include <phon/gui/file_dialog.hpp>
#include <phon/gui/theme/plot_palette.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// Qt does not draw beyond this size in an image.
constexpr double MAX_IMAGE_SIDE = 32000;

QString ftr(const char *text)
{
	return QCoreApplication::translate("FigureExport", text);
}

struct FormatInfo
{
	FigureFormat format;
	QStringList extensions;    // the first is the default
	QString label;             // in menus
	QString filter;            // in file dialogs
	QString icon;
};

const FormatInfo &formatInfo(FigureFormat format)
{
	static const FormatInfo formats[] = {
		{ FigureFormat::Pdf, {"pdf"}, ftr("PDF"), ftr("PDF document (*.pdf)"), ":/icons/file-text.svg" },
		{ FigureFormat::Svg, {"svg"}, ftr("SVG image"), ftr("SVG image (*.svg)"), ":/icons/layers.svg" },
		{ FigureFormat::Png, {"png"}, ftr("PNG image"), ftr("PNG image (*.png)"), ":/icons/layers.svg" },
		{ FigureFormat::Tiff, {"tif", "tiff"}, ftr("TIFF image"), ftr("TIFF image (*.tif *.tiff)"), ":/icons/layers.svg" }
	};
	return formats[int(format)];
}

// The extension of a path, if it is that of a figure.
bool formatFromExtension(const QString &path, FigureFormat &format)
{
	const QString extension = QFileInfo(path).suffix().toLower();
	for (auto f : { FigureFormat::Pdf, FigureFormat::Svg, FigureFormat::Png, FigureFormat::Tiff })
	{
		if (formatInfo(f).extensions.contains(extension))
		{
			format = f;
			return true;
		}
	}
	return false;
}

void paintScaled(QPainter &p, const Figure &figure, double scale)
{
	p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
	p.scale(scale, scale);
	figure.paint(p);
}

bool writePdf(const QString &path, const Figure &figure)
{
	QPdfWriter writer(path);
	writer.setCreator(QStringLiteral("Phonometrica"));
	writer.setTitle(figure.title);
	// High enough that coordinates are exact; images keep their own resolution.
	writer.setResolution(1200);
	writer.setPageSize(QPageSize(figure.size * figure.unit, QPageSize::Point, QString(), QPageSize::ExactMatch));
	writer.setPageMargins(QMarginsF(0, 0, 0, 0));
	QPainter p;
	if (!p.begin(&writer)) return false;
	paintScaled(p, figure, writer.resolution() / 72.0 * figure.unit);
	return p.end();
}

// Qt names one font for each text. The interface fonts come with Phonometrica and are rarely installed elsewhere, so
// add fonts of the same kind for the programs that do not find them.
QByteArray withFallbackFonts(const QByteArray &svg)
{
	static const QRegularExpression family(QStringLiteral("font-family=\"([^\",]+)\""));
	const QString source = QString::fromUtf8(svg);
	QString result;
	qsizetype position = 0;
	for (auto it = family.globalMatch(source); it.hasNext(); )
	{
		const auto match = it.next();
		const bool fixed = QFontDatabase::isFixedPitch(match.captured(1)) || match.captured(1).contains(QStringLiteral("Mono"));
		result += QStringView(source).mid(position, match.capturedStart() - position);
		result += QStringLiteral("font-family=\"'%1', %2\"")
		          .arg(match.captured(1), fixed ? QStringLiteral("Menlo, Consolas, monospace") : QStringLiteral("Arial, sans-serif"));
		position = match.capturedEnd();
	}
	result += QStringView(source).mid(position);
	return result.toUtf8();
}

} // namespace


// ── Formats ──────────────────────────────────────────────────────────

QList<FigureFormat> availableFigureFormats()
{
	QList<FigureFormat> formats{FigureFormat::Pdf, FigureFormat::Svg, FigureFormat::Png};
	if (QImageWriter::supportedImageFormats().contains("tiff"))
		formats.append(FigureFormat::Tiff);
	return formats;
}

bool figureFormatFromPath(const QString &path, FigureFormat &format, QString *error)
{
	if (!formatFromExtension(path, format))
	{
		if (error) *error = ftr("unsupported file type for \"%1\" (use .pdf, .svg, .png or .tiff)").arg(path);
		return false;
	}
	if (!availableFigureFormats().contains(format))
	{
		if (error) *error = ftr("this system cannot write TIFF files: the Qt Image Formats plugins are not installed");
		return false;
	}
	return true;
}


// ── Several figures ──────────────────────────────────────────────────

std::vector<QRectF> FigurePage::cells(int count) const
{
	const int rows = (count + columns - 1) / columns;
	// The limits of the columns or of the rows, in whole points: plots have a size in whole units.
	auto divide = [this](double length, int n, const std::vector<double> &proportions) {
		const double total = proportions.empty() ? n : std::accumulate(proportions.begin(), proportions.end(), 0.0);
		std::vector<std::pair<double, double>> parts;
		double before = 0;
		for (int i = 0; i < n; i++)
		{
			const double share = proportions.empty() ? 1 : proportions[size_t(i)];
			const double room = length - gap * (n - 1);
			parts.emplace_back(std::round(room * before / total + gap * i), std::round(room * (before + share) / total + gap * i));
			before += share;
		}
		return parts;
	};
	const auto across = divide(size.width(), columns, widths), down = divide(size.height(), rows, heights);
	std::vector<QRectF> out;
	for (int i = 0; i < count; i++)
	{
		const auto [left, right] = across[size_t(i % columns)];
		const auto [top, bottom] = down[size_t(i / columns)];
		out.emplace_back(left, top, right - left, bottom - top);
	}
	return out;
}

Figure figurePage(std::vector<Figure> figures, const FigurePage &page)
{
	Figure out;
	out.size = page.size;
	out.dpi = page.dpi;
	const auto cells = page.cells(int(figures.size()));
	out.paint = [figures = std::move(figures), cells](QPainter &p) {
		for (size_t i = 0; i < figures.size(); i++)
		{
			if (figures[i].isEmpty()) continue;
			p.save();
			p.translate(cells[i].topLeft());
			const QSizeF &size = figures[i].size;
			if (size != cells[i].size()) p.scale(cells[i].width() / size.width(), cells[i].height() / size.height());
			figures[i].paint(p);
			p.restore();
		}
	};
	return out;
}

QString figureLetter(int index)
{
	QString letters;
	for (int n = index + 1; n > 0; n = (n - 1) / 26) letters.prepend(QChar(u'a' + (n - 1) % 26));
	return QLatin1Char('(') + letters + QLatin1Char(')');
}


// ── Output ───────────────────────────────────────────────────────────

QImage figureImage(const Figure &figure)
{
	const double longest = std::max(figure.size.width(), figure.size.height());
	const double scale = std::min(figure.dpi / 72.0 * figure.unit, MAX_IMAGE_SIDE / longest);
	auto pixels = [scale](double length) { return std::max(1, int(std::ceil(length * scale - 1e-6))); };
	QImage image(pixels(figure.size.width()), pixels(figure.size.height()), QImage::Format_RGB32);
	if (image.isNull()) return image;

	const int dots_per_meter = int(std::round(scale / figure.unit * 72 / 0.0254));
	image.setDotsPerMeterX(dots_per_meter);
	image.setDotsPerMeterY(dots_per_meter);
	image.fill(figure.background.isValid() ? figure.background : plotPalette(false).background);
	QPainter p(&image);
	paintScaled(p, figure, scale);
	return image;
}

bool writeFigureSvg(QIODevice *device, const Figure &figure)
{
	QByteArray bytes;
	QBuffer buffer(&bytes);
	QSvgGenerator svg;
	svg.setOutputDevice(&buffer);
	// The size is given at 720 dpi, so that its rounding to whole units does not change the physical size noticeably.
	svg.setResolution(720);
	svg.setSize((figure.size * figure.unit * 10).toSize());
	svg.setViewBox(QRectF(QPointF(0, 0), figure.size));
	svg.setTitle(figure.title);
	svg.setDescription(QStringLiteral("Phonometrica"));
	QPainter p;
	if (!p.begin(&svg)) return false;
	paintScaled(p, figure, 1);
	if (!p.end()) return false;
	bytes = withFallbackFonts(bytes);
	return device->write(bytes) == bytes.size();
}

bool saveFigure(const QString &path, const Figure &figure, QString *error)
{
	FigureFormat format;
	if (!figureFormatFromPath(path, format, error)) return false;

	bool ok = false;
	QString reason;
	switch (format)
	{
	case FigureFormat::Pdf:
		ok = writePdf(path, figure);
		break;
	case FigureFormat::Svg:
	{
		QFile file(path);
		ok = file.open(QIODevice::WriteOnly) && writeFigureSvg(&file, figure) && file.flush();
		reason = file.errorString();
		break;
	}
	case FigureFormat::Png:
	case FigureFormat::Tiff:
	{
		QImageWriter writer(path, format == FigureFormat::Png ? "png" : "tiff");
		if (format == FigureFormat::Tiff) writer.setCompression(1);   // LZW
		ok = writer.write(figureImage(figure));
		reason = writer.errorString();
		break;
	}
	}
	if (!ok && error)
		*error = reason.isEmpty() ? ftr("could not write %1").arg(path) : ftr("could not write %1: %2").arg(path, reason);
	return ok;
}


// ── User interface ───────────────────────────────────────────────────

QString saveFigureAs(QWidget *parent, const QString &caption, const QString &base_name,
                     const QList<FigureFormat> &formats, const Figure &figure)
{
	if (figure.isEmpty())
	{
		QMessageBox::information(parent, caption, ftr("There is nothing to save."));
		return {};
	}
	const QString extension = QLatin1Char('.') + formatInfo(formats.first()).extensions.first();
	QStringList filters;
	for (auto format : formats) filters << formatInfo(format).filter;
	QString path = getSaveFileName(parent, caption, filters.join(QStringLiteral(";;")), base_name + extension);
	if (path.isEmpty()) return {};

	FigureFormat format;
	if (!formatFromExtension(path, format))
	{
		// The file dialog has not seen this name, so it did not ask whether to replace the file.
		path += extension;
		if (QFileInfo::exists(path) &&
		    QMessageBox::question(parent, caption, ftr("%1 already exists. Do you want to replace it?")
		                          .arg(QFileInfo(path).fileName())) != QMessageBox::Yes)
			return {};
	}
	QString error;
	if (!saveFigure(path, figure, &error))
	{
		error[0] = error[0].toUpper();
		QMessageBox::critical(parent, caption, error + QLatin1Char('.'));
		return {};
	}
	return path;
}

void addSaveFigureActions(QMenu *menu, QWidget *parent, const QString &caption, const QString &base_name,
                          std::function<Figure()> figure, const QString &label)
{
	for (auto format : availableFigureFormats())
	{
		const auto &info = formatInfo(format);
		menu->addAction(Theme::icon(info.icon), (label.isEmpty() ? ftr("As %1…") : label).arg(info.label), parent,
		                [=]() { saveFigureAs(parent, caption, base_name, {format}, figure()); });
	}
}

} // namespace phonometrica
