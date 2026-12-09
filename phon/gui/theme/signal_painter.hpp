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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: drawing shared by the signal views (waveform, spectrogram, pitch, intensity): background, time selection,  *
 * cursor, mouse-tracking line with its time label, playhead and messages, all in theme colours.                       *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_PAINTER_HPP
#define PHONOMETRICA_SIGNAL_PAINTER_HPP

#include <functional>
#include <span>
#include <vector>
#include <QFont>
#include <QPointF>
#include <QRectF>
#include <QRgb>
#include <QString>

class QImage;
class QPainter;

namespace phonometrica {

class TimeModel;

struct SignalPainter
{
	// Draws, on top of a signal view, the overlays that depend on the time model: span selection, point selection,
	// mouse-tracking line (with the time in a small label when `show_time_label` is true, i.e. on the top-most view)
	// and the playback position. `lane` is the view itself: when the mouse is tracked over it, a second line is
	// drawn across it at the height of the pointer (the Y axis shows the value there, see YAxisWidget).
	static void drawTimeOverlays(QPainter &p, const TimeModel &model, int w, int h, bool show_time_label,
	                             const std::function<double(double)> &time_to_x, const QObject *lane = nullptr);

	// A vertical line from y1 to y2 (logical pixels) that has the same width wherever it is: `width` logical pixels
	// rounded to whole device pixels (at least one), on the device pixel grid around x. Without antialiasing, QPainter
	// draws a 1-px line at a fractional x one or two device pixels wide at a scale such as 1.7, depending on where it
	// falls, so that the two edges of a selection could differ. `dashed`: dashes of 4 and gaps of 2 widths, like
	// Qt::DashLine.
	static void drawCrispVerticalLine(QPainter &p, double x, double y1, double y2, double width, const QColor &colour,
	                                  bool dashed = false);

	// Same, for a horizontal line from x1 to x2 around y.
	static void drawCrispHorizontalLine(QPainter &p, double y, double x1, double x2, double width,
	                                    const QColor &colour, bool dashed = false);

	// The rectangle from x1 to x2 and y1 to y2 (logical pixels) with its sides on the device pixel grid, where
	// drawCrispVerticalLine() would centre lines at x1 and x2. Not antialiased.
	static void fillCrispRect(QPainter &p, double x1, double y1, double x2, double y2, const QColor &colour);

	// A small rounded label ("HUD chip") at (x, y) with the given text; flips to the left of x near the right edge.
	// The text is in the theme's text colour unless `text_colour` is given (e.g. the colour of a series).
	static void drawChip(QPainter &p, double x, double y, int w, const QString &text,
	                     const QColor &text_colour = QColor());

	// Height of a chip.
	static double chipHeight();

	// A centred message (e.g. "Zoom in to see pitch").
	static void drawMessage(QPainter &p, int w, int h, const QString &text);

	// Font for numbers drawn in views: time labels, axis ticks.
	static QFont monoFont(qreal pixel_size = 10.5);

	// Font for lane names in the Y axis: small, semibold, upper case.
	static QFont labelFont();

	// Stamps antialiased filled dots of the given radius (in device pixels) into an RGB32 or premultiplied ARGB32
	// image, at positions given in device pixels. Much cheaper than one QPainter::drawEllipse() per dot when there
	// are thousands of them (formant tracks).
	static void stampDots(QImage &image, std::span<const QPointF> centres, double radius, QRgb colour);

	// A filled rounded rectangle with a border straddling its outline, as QPainter::drawRoundedRect() draws it with
	// a brush and a pen, but straight into an RGB32 or premultiplied ARGB32 image. Everything is in device pixels.
	// Antialiased, at any sub-pixel position. On a HiDPI screen QPainter builds and rasterizes a path for each of
	// these, which is what made annotation layers slow to draw; this costs little more than filling the rectangle.
	// The corner radius is limited to half the smaller side. A border width of 0 draws no border.
	static void drawRoundedBox(QImage &image, const QRectF &rect, double radius, QRgb fill, QRgb border,
	                           double border_width);

	// A vertical line of the given width centred on x, from y1 to y2 (device pixels), with exact coverage on its
	// sides and at its ends (i.e. what QPainter draws for an antialiased line with flat caps).
	static void drawVerticalLine(QImage &image, double x, double y1, double y2, double width, QRgb colour);
};


// Draws the trace of a sampled signal (waveform) straight into an image.
//
// QPainter's antialiased stroker is unusable for this: on a HiDPI screen a pen is wider than one device pixel, the
// fast thin-line path no longer applies, and stroking a dense trace takes seconds. Here the signal is first reduced
// to its range in each sub-column of the image (SUB sub-columns per device pixel); the trace is then that range
// thickened by a round pen, with exact coverage vertically and SUB samples horizontally. The cost is linear in the
// number of samples plus the number of pixels inked, whatever the zoom: the same code draws a whole file as a solid
// band and a few samples as a smooth line.
class TraceRaster
{
public:

	// Sub-columns per device pixel (horizontal antialiasing levels).
	static constexpr int SUB = 4;

	// Reduce the signal for an image `width` device pixels wide. `channels` are whole channels of equal size, averaged
	// when there are several. `first_pos` is the (fractional, 0-based) sample position at the left edge of the image
	// and `samples_per_pixel` the number of samples spanned by one device pixel; samples are joined by straight lines.
	// A sample that is not a number (NaN) breaks the line, which is how a contour with gaps is drawn (e.g. pitch,
	// which only exists where speech is voiced); a sample between two breaks is drawn as a dot.
	void reduce(std::span<const std::span<const float>> channels, double first_pos, double samples_per_pixel, int width);

	// Largest absolute value of the signal across the image (after reduce()).
	double peak() const { return m_peak; }

	// Draw the trace into `image` (RGB32 or premultiplied ARGB32, at least as wide as the reduced width): the value
	// `magnitude` maps to the top row, -magnitude to the bottom row. `pen_width` is in device pixels.
	void draw(QImage &image, double magnitude, double pen_width, QRgb colour) const;

	// Same, with any linear scale: the value v is drawn at row y_at_zero + v * pixels_per_unit (device pixels,
	// downwards, so pixels_per_unit is negative for an axis that grows upwards).
	void draw(QImage &image, double y_at_zero, double pixels_per_unit, double pen_width, QRgb colour) const;

private:

	// Sub-columns kept on each side of the image, so that the pen can reach across its edges.
	static constexpr int PAD = 16;

	std::vector<float> m_lo, m_hi; // range of the signal in each sub-column, padding included
	int m_width = 0;
	double m_peak = 0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_PAINTER_HPP
