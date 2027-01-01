// Phonometrica — the one place where figures are written to files.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A Figure describes a drawing (its size and a function that paints it); any Figure can be saved as PDF, SVG, PNG or
// TIFF. To make something exportable, write a function that returns a Figure and give it to addSaveFigureActions(),
// which fills a Save as menu.

#ifndef PHONOMETRICA_FIGURE_EXPORT_HPP
#define PHONOMETRICA_FIGURE_EXPORT_HPP

#include <functional>
#include <vector>
#include <QColor>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QSizeF>
#include <QString>

class QIODevice;
class QMenu;
class QPainter;
class QWidget;

namespace phonometrica {

enum class FigureFormat
{
	Pdf,
	Svg,
	Png,
	Tiff
};

// A drawing that can be written to a file. Fonts must be set in pixels, i.e. in units of the drawing: a size in points
// depends on the resolution of the device.
struct Figure
{
	QSizeF size;                              // of the drawing, in its own units
	std::function<void(QPainter &)> paint;    // draws it from (0, 0) to `size`; empty if there is nothing to save
	double unit = 1;                          // length of a unit, in points
	int dpi = 300;                            // resolution of PNG and TIFF files
	QColor background;                        // white by default
	QString title;

	bool isEmpty() const { return !paint || size.isEmpty(); }
};

// A page that contains several figures in rows and columns, from left to right and from top to bottom.
struct FigurePage
{
	QSizeF size;                            // in points
	int columns = 1;
	std::vector<double> widths, heights;    // proportions of the columns and of the rows; empty: all the same
	double gap = 12;                        // between the figures, in points
	int dpi = 300;

	// The place of each of `count` figures.
	std::vector<QRectF> cells(int count) const;
};

// The figures in their places on the page. Each should have the size of its place: it is scaled to it otherwise.
Figure figurePage(std::vector<Figure> figures, const FigurePage &page);

// (a), (b)... for the figure of a page whose position is `index` (from 0).
QString figureLetter(int index);

// Formats that this system can write. TIFF needs a Qt plugin (Qt Image Formats).
QList<FigureFormat> availableFigureFormats();

// The format that the extension of `path` stands for. False, with a message, if it is unknown or not available.
bool figureFormatFromPath(const QString &path, FigureFormat &format, QString *error = nullptr);

// Write a figure in the format given by the extension of `path`.
bool saveFigure(const QString &path, const Figure &figure, QString *error = nullptr);

// The figure as an image at its resolution, and as SVG: for the clipboard.
QImage figureImage(const Figure &figure);
bool writeFigureSvg(QIODevice *device, const Figure &figure);

// Ask for a file and save the figure, in one of `formats` (the first is the default). Errors are shown to the user.
// Returns the path of the file, or an empty string if nothing was saved.
QString saveFigureAs(QWidget *parent, const QString &caption, const QString &base_name,
                     const QList<FigureFormat> &formats, const Figure &figure);

// Add one action per format to a menu. `figure` is called when the user chooses one. `label` is the text of an action,
// where %1 is the format; it is "As %1…" by default.
void addSaveFigureActions(QMenu *menu, QWidget *parent, const QString &caption, const QString &base_name,
                          std::function<Figure()> figure, const QString &label = QString());

} // namespace phonometrica

#endif // PHONOMETRICA_FIGURE_EXPORT_HPP
