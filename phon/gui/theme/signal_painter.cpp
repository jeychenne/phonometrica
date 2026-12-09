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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <QApplication>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <phon/gui/time_model.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

void SignalPainter::drawTimeOverlays(QPainter &p, const TimeModel &model, int w, int h, bool show_time_label,
                                     const std::function<double(double)> &time_to_x, const QObject *lane)
{
	// The lines are drawn with drawCrispVerticalLine(), so that each has the same width wherever it falls.

	// Span selection: translucent fill with a solid edge on each side.
	if (model.hasSpanSelection())
	{
		double x1 = time_to_x(model.selectionStart());
		double x2 = time_to_x(model.selectionEnd());

		if (x2 > 0 && x1 < w)
		{
			fillCrispRect(p, std::max(x1, 0.0), 0, std::min(x2, double(w)), h, Theme::color(ThemeRole::SelectionFill));

			const QColor edge = Theme::color(ThemeRole::AccentLine);
			if (x1 >= 0)
				drawCrispVerticalLine(p, x1, 0, h, 1, edge);
			if (x2 <= w)
				drawCrispVerticalLine(p, x2, 0, h, 1, edge);
		}
	}

	// Point selection (cursor).
	if (model.hasPointSelection())
	{
		double x = time_to_x(model.selectionStart());
		if (x >= 0 && x <= w)
			drawCrispVerticalLine(p, x, 0, h, 1.5, Theme::color(ThemeRole::Accent));
	}

	// Mouse-tracking line.
	if (model.hasCursor())
	{
		double x = time_to_x(model.cursorTime());
		if (x >= 0 && x <= w)
		{
			drawCrispVerticalLine(p, x, 0, h, 1, Theme::color(ThemeRole::Text3), true);

			// The other arm of the crosshair, in the view under the pointer.
			if (lane && model.cursorLane() == lane && model.cursorY() >= 0 && model.cursorY() <= h)
				drawCrispHorizontalLine(p, model.cursorY(), 0, w, 1, Theme::color(ThemeRole::Text3), true);

			if (show_time_label)
				drawChip(p, x, 4, w, QString::number(model.cursorTime(), 'f', 4) + QStringLiteral(" s"));
		}
	}

	// Playback position.
	if (model.isPlaying())
	{
		double x = time_to_x(model.playbackTime());
		if (x >= 0 && x <= w)
			drawCrispVerticalLine(p, x, 0, h, 1.5, Theme::color(ThemeRole::Playhead));
	}
}

// Device pixel ratio of what `p` paints on.
static double paintRatio(const QPainter &p)
{
	return p.device() ? p.device()->devicePixelRatioF() : 1.0;
}

void SignalPainter::drawCrispVerticalLine(QPainter &p, double x, double y1, double y2, double width,
                                          const QColor &colour, bool dashed)
{
	if (!std::isfinite(x) || !std::isfinite(y1) || !std::isfinite(y2))
		return;
	const double dpr = paintRatio(p);
	const int dw = std::max(1, int(std::lround(width * dpr)));
	const int left = int(std::lround(x * dpr - dw / 2.0));
	const int top = int(std::lround(y1 * dpr)), bottom = int(std::lround(y2 * dpr));
	if (bottom <= top)
		return;

	// In device pixels: with whole numbers there, every column is either covered or not.
	p.save();
	p.setRenderHint(QPainter::Antialiasing, false);
	p.scale(1 / dpr, 1 / dpr);
	if (dashed)
	{
		const int dash = std::max(1, int(std::lround(4 * width * dpr)));
		const int gap = std::max(1, int(std::lround(2 * width * dpr)));
		for (int y = top; y < bottom; y += dash + gap)
			p.fillRect(QRect(left, y, dw, std::min(dash, bottom - y)), colour);
	}
	else
	{
		p.fillRect(QRect(left, top, dw, bottom - top), colour);
	}
	p.restore();
}

void SignalPainter::drawCrispHorizontalLine(QPainter &p, double y, double x1, double x2, double width,
                                            const QColor &colour, bool dashed)
{
	if (!std::isfinite(y) || !std::isfinite(x1) || !std::isfinite(x2))
		return;
	const double dpr = paintRatio(p);
	const int dw = std::max(1, int(std::lround(width * dpr)));
	const int top = int(std::lround(y * dpr - dw / 2.0));
	const int left = int(std::lround(x1 * dpr)), right = int(std::lround(x2 * dpr));
	if (right <= left)
		return;

	// In device pixels: with whole numbers there, every row is either covered or not.
	p.save();
	p.setRenderHint(QPainter::Antialiasing, false);
	p.scale(1 / dpr, 1 / dpr);
	if (dashed)
	{
		const int dash = std::max(1, int(std::lround(4 * width * dpr)));
		const int gap = std::max(1, int(std::lround(2 * width * dpr)));
		for (int x = left; x < right; x += dash + gap)
			p.fillRect(QRect(x, top, std::min(dash, right - x), dw), colour);
	}
	else
	{
		p.fillRect(QRect(left, top, right - left, dw), colour);
	}
	p.restore();
}

void SignalPainter::fillCrispRect(QPainter &p, double x1, double y1, double x2, double y2, const QColor &colour)
{
	if (!std::isfinite(x1) || !std::isfinite(x2) || !std::isfinite(y1) || !std::isfinite(y2))
		return;
	const double dpr = paintRatio(p);
	const int left = int(std::lround(x1 * dpr)), right = int(std::lround(x2 * dpr));
	const int top = int(std::lround(y1 * dpr)), bottom = int(std::lround(y2 * dpr));
	if (right <= left || bottom <= top)
		return;
	p.save();
	p.setRenderHint(QPainter::Antialiasing, false);
	p.scale(1 / dpr, 1 / dpr);
	p.fillRect(QRect(left, top, right - left, bottom - top), colour);
	p.restore();
}

double SignalPainter::chipHeight()
{
	return QFontMetricsF(monoFont()).height() + 4;
}

void SignalPainter::drawChip(QPainter &p, double x, double y, int w, const QString &text, const QColor &text_colour)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);
	QFont font = monoFont();
	p.setFont(font);
	QFontMetricsF fm(font);

	const double pad_x = 6, pad_y = 2;
	double tw = fm.horizontalAdvance(text);
	double cw = tw + 2 * pad_x;
	double ch = fm.height() + 2 * pad_y;

	// To the right of x, or to the left near the edge.
	double cx = x + 6;
	if (cx + cw > w)
		cx = x - 6 - cw;

	QRectF chip(cx, y, cw, ch);
	p.setPen(QPen(Theme::color(ThemeRole::Border), 1));
	p.setBrush(Theme::color(ThemeRole::HudBackground));
	p.drawRoundedRect(chip.adjusted(0.5, 0.5, -0.5, -0.5), 5, 5);

	p.setPen(text_colour.isValid() ? text_colour : Theme::color(ThemeRole::Text));
	p.drawText(QPointF(cx + pad_x, y + pad_y + fm.ascent()), text);
	p.restore();
}

void SignalPainter::drawMessage(QPainter &p, int w, int h, const QString &text)
{
	p.save();
	p.setPen(Theme::color(ThemeRole::Text3));
	p.drawText(QRect(0, 0, w, h), Qt::AlignCenter | Qt::TextWordWrap, text);
	p.restore();
}

QFont SignalPainter::monoFont(qreal pixel_size)
{
	QFont font(QStringLiteral("JetBrains Mono NL"));
	font.setStyleHint(QFont::Monospace);
	font.setPixelSize(int(pixel_size + 0.5));
	return font;
}

QFont SignalPainter::labelFont()
{
	QFont font = QApplication::font();
	font.setPixelSize(11);
	font.setWeight(QFont::DemiBold);
	font.setCapitalization(QFont::AllUppercase);
	font.setLetterSpacing(QFont::PercentageSpacing, 103);
	return font;
}

// ─────────────────────────────────────────────────
//  Direct pixel access
// ─────────────────────────────────────────────────

// Blend `fg` over `bg` with a coverage of `a` / 256. Both pixels are opaque (or premultiplied).
static inline QRgb mixPixel(QRgb bg, QRgb fg, unsigned a)
{
	const unsigned ia = 256 - a;
	unsigned rb = (((bg & 0x00ff00ffu) * ia + (fg & 0x00ff00ffu) * a) >> 8) & 0x00ff00ffu;
	unsigned ag = ((((bg >> 8) & 0x00ff00ffu) * ia + ((fg >> 8) & 0x00ff00ffu) * a)) & 0xff00ff00u;
	return rb | ag;
}

static inline bool hasDirectFormat(const QImage &image)
{
	return image.format() == QImage::Format_RGB32 || image.format() == QImage::Format_ARGB32_Premultiplied;
}

// Coverage unit (0..256) of a colour's own opacity, and the colour as an opaque pixel.
static inline unsigned splitAlpha(QRgb &colour)
{
	unsigned alpha = qAlpha(colour);
	colour |= 0xff000000u;
	return alpha + (alpha >> 7); // 255 -> 256
}

void SignalPainter::stampDots(QImage &image, std::span<const QPointF> centres, double radius, QRgb colour)
{
	if (centres.empty() || radius <= 0 || image.isNull() || !hasDirectFormat(image))
		return;

	const unsigned opacity = splitAlpha(colour);

	// Coverage mask of one dot centred on a pixel centre, by 4x4 supersampling.
	const int half = int(std::ceil(radius + 0.5));
	const int side = 2 * half + 1;
	std::vector<unsigned> mask(size_t(side) * side);
	constexpr int SS = 4;
	for (int my = 0; my < side; my++)
	{
		for (int mx = 0; mx < side; mx++)
		{
			int inside = 0;
			for (int sy = 0; sy < SS; sy++)
			{
				for (int sx = 0; sx < SS; sx++)
				{
					double dx = (mx - half) + (sx + 0.5) / SS - 0.5;
					double dy = (my - half) + (sy + 0.5) / SS - 0.5;
					if (dx * dx + dy * dy <= radius * radius)
						inside++;
				}
			}
			mask[size_t(my) * side + mx] = unsigned(inside * 256 / (SS * SS)) * opacity / 256;
		}
	}

	const int w = image.width(), h = image.height();
	const auto bpl = image.bytesPerLine();
	uchar *bits = image.bits();

	for (const QPointF &c : centres)
	{
		// Dots that cannot touch the image (this also rejects positions that are not numbers, or too large for the
		// conversions below).
		if (!(c.x() >= -half - 1 && c.x() < w + half + 1 && c.y() >= -half - 1 && c.y() < h + half + 1))
			continue;

		// The pixel whose centre is nearest to the dot's centre.
		const int cx = int(std::floor(c.x())), cy = int(std::floor(c.y()));
		const int y0 = std::max(0, cy - half), y1 = std::min(h - 1, cy + half);
		const int x0 = std::max(0, cx - half), x1 = std::min(w - 1, cx + half);
		for (int y = y0; y <= y1; y++)
		{
			auto *line = reinterpret_cast<QRgb *>(bits + y * bpl);
			const unsigned *mrow = mask.data() + size_t(y - cy + half) * side + (x0 - cx + half);
			for (int x = x0; x <= x1; x++)
			{
				unsigned a = *mrow++;
				if (a)
					line[x] = (a >= 256) ? colour : mixPixel(line[x], colour, a);
			}
		}
	}
}


void SignalPainter::drawRoundedBox(QImage &image, const QRectF &box, double radius, QRgb fill, QRgb border,
                                   double border_width)
{
	if (image.isNull() || !hasDirectFormat(image) || !(box.width() > 0) || !(box.height() > 0) || !(radius >= 0))
		return;

	// Sizes far beyond anything a screen shows are capped, so that all the pixel arithmetic below stays in range.
	border_width = (border_width > 0) ? std::min(border_width, 256.0) : 0.0;
	// The corner radius is limited by the box as given, before any of what follows.
	radius = std::min({radius, 4096.0, box.width() / 2, box.height() / 2});

	// Nothing to do for a box that does not come within reach of the image.
	const double touch = border_width / 2 + 1;
	if (box.right() < -touch || box.left() > image.width() + touch || box.bottom() < -touch
	    || box.top() > image.height() + touch)
	{
		return;
	}

	// A side that lies well outside the image might as well lie just outside it: zoomed in on a long interval, its
	// ends are millions of pixels away, where single-precision arithmetic on pixel coordinates would fall apart.
	// The margin keeps the corners of such a side out of the image, and leaves the box large enough for its radius.
	const double margin = 2 * radius + border_width + 8;
	const QRectF rect(QPointF(std::max(box.left(), -margin), std::max(box.top(), -margin)),
	                  QPointF(std::min(box.right(), image.width() + margin), std::min(box.bottom(), image.height() + margin)));
	if (!(rect.width() > 0) || !(rect.height() > 0))
		return;

	const unsigned fill_opacity = splitAlpha(fill);
	unsigned border_opacity = splitAlpha(border);
	if (!(border_width > 0))
		border_opacity = 0;

	const float half_w = float(rect.width() / 2), half_h = float(rect.height() / 2);
	const float cx = float(rect.center().x()), cy = float(rect.center().y());
	const float r = std::min({float(radius), half_w, half_h});
	const float hb = float(border_width / 2);

	const int w = image.width(), h = image.height();
	const double reach = hb + 1.0;
	const int x0 = int(std::clamp(std::floor(rect.left() - reach), 0.0, double(w)));
	const int x1 = int(std::clamp(std::ceil(rect.right() + reach), 0.0, double(w)));
	const int y0 = int(std::clamp(std::floor(rect.top() - reach), 0.0, double(h)));
	const int y1 = int(std::clamp(std::ceil(rect.bottom() + reach), 0.0, double(h)));
	if (x0 >= x1 || y0 >= y1)
		return;

	// Coverage (0..256) of the fill and of the border, from the signed distance to the outline (negative inside).
	auto fill_cover = [](float sd) { return unsigned(std::clamp(0.5f - sd, 0.0f, 1.0f) * 256.0f + 0.5f); };
	auto border_cover = [hb](float sd) {
		return unsigned(std::clamp(0.5f - (std::abs(sd) - hb), 0.0f, 1.0f) * 256.0f + 0.5f);
	};
	// Blend the fill, then the border, with coverages that already include the colours' own opacity.
	auto blend = [&](QRgb &px, unsigned fa, unsigned ba) {
		if (fa >= 256)
			px = fill;
		else if (fa)
			px = mixPixel(px, fill, fa);
		if (ba >= 256)
			px = border;
		else if (ba)
			px = mixPixel(px, border, ba);
	};
	auto blend_span = [&](QRgb *from, QRgb *to, unsigned fa, unsigned ba) {
		if (fa >= 256 && ba == 0)
			std::fill(from, to, fill);
		else if (fa || ba)
			for (QRgb *px = from; px < to; px++)
				blend(*px, fa, ba);
	};

	// Most of a box is plain fill, and only a few pixels need arithmetic:
	//   - on rows away from the corners ("straight" rows), a few columns at each side, whose coverage only depends
	//     on the column: it is computed once, below;
	//   - on rows that cross the corners, the pixels the arcs pass through;
	//   - on rows along the top and bottom edges, every pixel, but with one coverage for the whole row between the
	//     corners.
	const float away = hb + 1.0f; // beyond this distance from the outline, a pixel is all fill or untouched
	const float straight_limit = half_h - std::max(r, away);

	constexpr int MAX_EDGE = 48;
	const int left_end = std::clamp(int(std::ceil(rect.left() + away + 0.5)), x0, x1);     // side columns: [x0, left_end)
	const int right_start = std::clamp(int(std::floor(rect.right() - away - 0.5)), left_end, x1); // and [right_start, x1)
	const bool use_tables = (left_end - x0 <= MAX_EDGE) && (x1 - right_start <= MAX_EDGE);
	unsigned left_fill[MAX_EDGE], left_border[MAX_EDGE], right_fill[MAX_EDGE], right_border[MAX_EDGE];
	if (use_tables)
	{
		for (int x = x0; x < left_end; x++)
		{
			const float sd = std::abs(float(x) + 0.5f - cx) - half_w;
			left_fill[x - x0] = fill_cover(sd) * fill_opacity / 256;
			left_border[x - x0] = border_cover(sd) * border_opacity / 256;
		}
		for (int x = right_start; x < x1; x++)
		{
			const float sd = std::abs(float(x) + 0.5f - cx) - half_w;
			right_fill[x - right_start] = fill_cover(sd) * fill_opacity / 256;
			right_border[x - right_start] = border_cover(sd) * border_opacity / 256;
		}
	}

	// On the other rows: between mid0 and mid1 coverage only depends on the row.
	const double side = std::max(double(r), double(away)) + 1.0;
	const int mid0 = std::clamp(int(std::ceil(rect.left() + side)), x0, x1);
	const int mid1 = std::clamp(int(std::floor(rect.right() - side)), mid0, x1);
	const float corner_left = float(rect.left()) + r, corner_right = float(rect.right()) - r; // centres of the arcs
	const float inner = r - away, outer = r + away;

	const auto bpl = image.bytesPerLine();
	uchar *bits = image.bits();

	for (int y = y0; y < y1; y++)
	{
		auto *line = reinterpret_cast<QRgb *>(bits + qsizetype(y) * bpl);
		const float py = float(y) + 0.5f;
		const float ady = std::abs(py - cy);

		if (use_tables && ady <= straight_limit)
		{
			for (int x = x0; x < left_end; x++)
				blend(line[x], left_fill[x - x0], left_border[x - x0]);
			blend_span(line + left_end, line + right_start, fill_opacity, 0);
			for (int x = right_start; x < x1; x++)
				blend(line[x], right_fill[x - right_start], right_border[x - right_start]);
			continue;
		}

		const float qy = ady - (half_h - r);

		// Columns to look at, and those in between where coverage only depends on the row.
		int lo = x0, hi = x1, m0 = mid0, m1 = mid1;
		if (qy > 0)
		{
			// The row crosses the corners. Outside the outer arc there is nothing to draw...
			const float reach_out = std::sqrt(std::max(outer * outer - qy * qy, 0.0f));
			lo = std::clamp(int(std::floor(corner_left - reach_out)) - 1, x0, x1);
			hi = std::clamp(int(std::ceil(corner_right + reach_out)) + 1, lo, x1);
			// ... and inside the inner arc, plain fill, as between the corners on such a row.
			if (inner > qy)
			{
				const float reach_in = std::sqrt(inner * inner - qy * qy);
				const int a0 = int(std::ceil(corner_left - reach_in)) + 1;
				const int a1 = int(std::floor(corner_right + reach_in)) - 1;
				if (a1 > a0)
				{
					// Both spans are centred on the box, so one contains the other (unless there is none between
					// the corners, in a box no wider than its corners).
					const bool has_middle = m1 > m0;
					m0 = has_middle ? std::min(m0, a0) : a0;
					m1 = has_middle ? std::max(m1, a1) : a1;
				}
			}
		}
		m0 = std::clamp(m0, lo, hi);
		m1 = std::clamp(m1, m0, hi);

		// Near a side: distance to the rounded outline.
		auto near_side = [&](int x) {
			const float qx = std::abs(float(x) + 0.5f - cx) - (half_w - r);
			const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
			const float sd = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
			blend(line[x], fill_cover(sd) * fill_opacity / 256, border_cover(sd) * border_opacity / 256);
		};

		for (int x = lo; x < m0; x++)
			near_side(x);

		if (m1 > m0)
		{
			// In between: distance to the top or bottom edge.
			const float sd = ady - half_h;
			blend_span(line + m0, line + m1, fill_cover(sd) * fill_opacity / 256, border_cover(sd) * border_opacity / 256);
		}

		for (int x = m1; x < hi; x++)
			near_side(x);
	}
}

void SignalPainter::drawVerticalLine(QImage &image, double x, double y1, double y2, double width, QRgb colour)
{
	if (image.isNull() || !hasDirectFormat(image) || !(width > 0) || !std::isfinite(x) || !std::isfinite(y1)
	    || !std::isfinite(y2))
	{
		return;
	}
	if (y2 < y1)
		std::swap(y1, y2);

	const unsigned opacity = splitAlpha(colour);
	const int w = image.width(), h = image.height();
	const double left = x - width / 2, right = x + width / 2;
	const int xa = int(std::clamp(std::floor(left), 0.0, double(w)));
	const int xb = int(std::clamp(std::ceil(right), 0.0, double(w)));
	const int ya = int(std::clamp(std::floor(y1), 0.0, double(h)));
	const int yb = int(std::clamp(std::ceil(y2), 0.0, double(h)));
	if (xa >= xb || ya >= yb)
		return;

	// How much of each column the line covers.
	constexpr int MAX_COLUMNS = 64;
	const int ncol = std::min(xb - xa, MAX_COLUMNS);
	unsigned column[MAX_COLUMNS];
	for (int i = 0; i < ncol; i++)
	{
		double cover = std::min(right, double(xa + i + 1)) - std::max(left, double(xa + i));
		column[i] = unsigned(std::clamp(cover, 0.0, 1.0) * 256.0 + 0.5) * opacity / 256;
	}

	const auto bpl = image.bytesPerLine();
	uchar *bits = image.bits();

	for (int y = ya; y < yb; y++)
	{
		auto *line = reinterpret_cast<QRgb *>(bits + qsizetype(y) * bpl) + xa;
		const double cover = std::min(y2, double(y + 1)) - std::max(y1, double(y));
		const unsigned row = unsigned(std::clamp(cover, 0.0, 1.0) * 256.0 + 0.5);
		for (int i = 0; i < ncol; i++)
		{
			const unsigned a = column[i] * row / 256;
			if (a >= 256)
				line[i] = colour;
			else if (a)
				line[i] = mixPixel(line[i], colour, a);
		}
	}
}


// ─────────────────────────────────────────────────
//  Trace rasterizer
// ─────────────────────────────────────────────────

// Range, in each sub-column, of the signal seen as straight lines joining its samples. `get(k)` is sample k. A sample
// that is not a number breaks the line: sub-columns in which there is no line are left empty (lo > hi).
template<class Get>
static void reduceTrace(Get get, intptr_t total, double first_pos, double per_bucket, std::vector<float> &lo,
                        std::vector<float> &hi, int pad)
{
	const intptr_t last = total - 1;
	const float nan = std::numeric_limits<float>::quiet_NaN();

	// Value of the line at a position, or NaN where there is no line (outside the signal, or next to a break).
	auto at = [&](double pos) -> float {
		if (pos < 0 || pos > double(last))
			return nan;
		auto k = intptr_t(pos);
		float a = get(k);
		float frac = float(pos - double(k));
		if (frac == 0 || k == last)
			return a;
		return a + (get(k + 1) - a) * frac;
	};

	const intptr_t n = intptr_t(lo.size());
	double a = first_pos - pad * per_bucket;
	float fa = at(a);

	for (intptr_t j = 0; j < n; j++)
	{
		const double b = first_pos + double(j + 1 - pad) * per_bucket;
		const float fb = at(b);
		float mn = std::numeric_limits<float>::infinity(), mx = -std::numeric_limits<float>::infinity();
		if (fa == fa) { mn = fa; mx = fa; }
		if (fb == fb) { mn = std::min(mn, fb); mx = std::max(mx, fb); }

		// Samples strictly inside the sub-column: the extrema of a piecewise-linear signal are at its samples or at
		// the edges of the interval. (Comparisons with NaN are false, so such samples are skipped.)
		intptr_t k0 = std::max<intptr_t>(intptr_t(std::floor(a)) + 1, 0);
		intptr_t k1 = std::min<intptr_t>(intptr_t(std::ceil(b)) - 1, last);
		for (intptr_t k = k0; k <= k1; k++)
		{
			const float s = get(k);
			mn = std::min(mn, s);
			mx = std::max(mx, s);
		}

		lo[j] = mn;
		hi[j] = mx;
		a = b;
		fa = fb;
	}
}

void TraceRaster::reduce(std::span<const std::span<const float>> channels, double first_pos, double samples_per_pixel,
                         int width)
{
	m_width = 0;
	m_peak = 0;
	m_lo.clear();
	m_hi.clear();
	if (channels.empty() || channels[0].empty() || width <= 0 || !(samples_per_pixel > 0))
		return;

	const intptr_t total = intptr_t(channels[0].size());
	const size_t n = size_t(width) * SUB + 2 * PAD;
	m_lo.resize(n);
	m_hi.resize(n);
	const double per_bucket = samples_per_pixel / SUB;

	if (channels.size() == 1)
	{
		const float *data = channels[0].data();
		reduceTrace([data](intptr_t k) { return data[k]; }, total, first_pos, per_bucket, m_lo, m_hi, PAD);
	}
	else
	{
		const float scale = 1.0f / float(channels.size());
		reduceTrace([&channels, scale](intptr_t k) {
			float s = 0;
			for (auto &ch : channels)
				s += ch[size_t(k)];
			return s * scale;
		}, total, first_pos, per_bucket, m_lo, m_hi, PAD);
	}

	float peak = 0;
	for (size_t j = PAD; j < n - PAD; j++)
	{
		if (m_lo[j] <= m_hi[j] && std::isfinite(m_lo[j]) && std::isfinite(m_hi[j]))
			peak = std::max(peak, std::max(std::abs(m_lo[j]), std::abs(m_hi[j])));
	}
	m_peak = peak;
	m_width = width;
}

void TraceRaster::draw(QImage &image, double magnitude, double pen_width, QRgb colour) const
{
	if (!(magnitude > 0) || image.isNull())
		return;
	const double centre = image.height() / 2.0;
	draw(image, centre, -centre / magnitude, pen_width, colour);
}

void TraceRaster::draw(QImage &image, double y_at_zero, double pixels_per_unit, double pen_width, QRgb colour) const
{
	if (m_width <= 0 || image.isNull() || !hasDirectFormat(image) || !std::isfinite(y_at_zero)
	    || !std::isfinite(pixels_per_unit))
	{
		return;
	}

	const int w = std::min(m_width, image.width());
	const int h = image.height();
	if (w <= 0 || h <= 0)
		return;

	// Vertical position (device pixels, downwards) of each sub-column's range. Empty sub-columns are put where they
	// cannot win any of the comparisons below.
	const size_t n = m_lo.size();
	const float origin = float(y_at_zero);
	const float scale = float(pixels_per_unit);
	const float limit = float(h) + 64.0f; // keeps values sane when the signal leaves the image
	const float nowhere = 4 * limit;
	std::vector<float> top(n), bottom(n);
	for (size_t j = 0; j < n; j++)
	{
		if (!(m_lo[j] <= m_hi[j]))
		{
			top[j] = nowhere;
			bottom[j] = -nowhere;
			continue;
		}
		const float y1 = std::clamp(origin + m_lo[j] * scale, -limit, limit);
		const float y2 = std::clamp(origin + m_hi[j] * scale, -limit, limit);
		top[j] = std::min(y1, y2);
		bottom[j] = std::max(y1, y2);
	}

	// A round pen: at a horizontal distance of d sub-columns it reaches reach[|d|] pixels up and down. The pen spans
	// 2 * R + 1 sub-columns, the count nearest to its width.
	pen_width = std::clamp(pen_width, 1.0, double(2 * PAD) / SUB);
	const double radius = pen_width / 2;
	const int R = std::clamp(int(std::lround((pen_width * SUB - 1) / 2)), 0, PAD);
	float reach[PAD + 1];
	for (int d = 0; d <= R; d++)
	{
		double dx = double(d) / (R + 0.5); // 0 at the centre, 1 just past the last sub-column
		reach[d] = float(radius * std::sqrt(std::max(0.0, 1.0 - dx * dx)));
	}

	const unsigned opacity = splitAlpha(colour);
	const auto bpl = image.bytesPerLine();
	uchar *bits = image.bits();
	const float fh = float(h);

	for (int x = 0; x < w; x++)
	{
		// The span inked in each sub-column of this pixel column.
		float t[SUB], b[SUB];
		float span_top = fh, span_bottom = 0, core_top = 0, core_bottom = fh;
		const size_t base = size_t(PAD) + size_t(x) * SUB;
		for (int k = 0; k < SUB; k++)
		{
			const size_t j = base + size_t(k);
			float tt = top[j] - reach[0], bb = bottom[j] + reach[0];
			for (int d = 1; d <= R; d++)
			{
				tt = std::min(tt, std::min(top[j - d], top[j + d]) - reach[d]);
				bb = std::max(bb, std::max(bottom[j - d], bottom[j + d]) + reach[d]);
			}
			tt = std::clamp(tt, 0.0f, fh);
			bb = std::clamp(bb, 0.0f, fh);
			t[k] = tt;
			b[k] = bb;
			span_top = std::min(span_top, tt);
			span_bottom = std::max(span_bottom, bb);
			core_top = std::max(core_top, tt);
			core_bottom = std::min(core_bottom, bb);
		}
		if (span_bottom <= span_top)
			continue;

		const int y0 = int(std::floor(span_top));
		const int y1 = std::min(h, int(std::ceil(span_bottom))); // exclusive
		// Rows fully inked in every sub-column.
		int c0 = int(std::ceil(core_top)), c1 = int(std::floor(core_bottom));
		if (c1 <= c0)
			c0 = c1 = y1;

		auto *px = reinterpret_cast<QRgb *>(bits + qsizetype(y0) * bpl) + x;
		for (int y = y0; y < y1; y++, px = reinterpret_cast<QRgb *>(reinterpret_cast<uchar *>(px) + bpl))
		{
			unsigned a;
			if (y >= c0 && y < c1)
			{
				a = 256;
			}
			else
			{
				float cover = 0;
				const float fy = float(y);
				for (int k = 0; k < SUB; k++)
					cover += std::clamp(std::min(b[k], fy + 1) - std::max(t[k], fy), 0.0f, 1.0f);
				a = unsigned(cover * (256.0f / SUB) + 0.5f);
			}
			a = a * opacity / 256;
			if (a >= 256)
				*px = colour;
			else if (a)
				*px = mixPixel(*px, colour, a);
		}
	}
}

} // namespace phonometrica
