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
                                     const std::function<double(double)> &time_to_x)
{
	p.save();
	p.setRenderHint(QPainter::Antialiasing, false);

	// Span selection: translucent fill with a solid edge on each side.
	if (model.hasSpanSelection())
	{
		double x1 = time_to_x(model.selectionStart());
		double x2 = time_to_x(model.selectionEnd());

		if (x2 > 0 && x1 < w)
		{
			double cx1 = std::max(x1, 0.0);
			double cx2 = std::min(x2, double(w));
			p.fillRect(QRectF(cx1, 0, cx2 - cx1, h), Theme::color(ThemeRole::SelectionFill));

			p.setPen(QPen(Theme::color(ThemeRole::AccentLine), 1));
			if (x1 >= 0)
				p.drawLine(QPointF(x1, 0), QPointF(x1, h));
			if (x2 <= w)
				p.drawLine(QPointF(x2, 0), QPointF(x2, h));
		}
	}

	// Point selection (cursor).
	if (model.hasPointSelection())
	{
		double x = time_to_x(model.selectionStart());
		if (x >= 0 && x <= w)
		{
			p.setPen(QPen(Theme::color(ThemeRole::Accent), 1.5));
			p.drawLine(QPointF(x, 0), QPointF(x, h));
		}
	}

	// Mouse-tracking line.
	if (model.hasCursor())
	{
		double x = time_to_x(model.cursorTime());
		if (x >= 0 && x <= w)
		{
			p.setPen(QPen(Theme::color(ThemeRole::Text3), 1, Qt::DashLine));
			p.drawLine(QPointF(x, 0), QPointF(x, h));

			if (show_time_label)
				drawChip(p, x, 4, w, QString::number(model.cursorTime(), 'f', 4) + QStringLiteral(" s"));
		}
	}

	// Playback position.
	if (model.isPlaying())
	{
		double x = time_to_x(model.playbackTime());
		if (x >= 0 && x <= w)
		{
			p.setPen(QPen(Theme::color(ThemeRole::Playhead), 1.5));
			p.drawLine(QPointF(x, 0), QPointF(x, h));
		}
	}

	p.restore();
}

void SignalPainter::drawChip(QPainter &p, double x, double y, int w, const QString &text)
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

	p.setPen(Theme::color(ThemeRole::Text));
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
		// The pixel whose centre is nearest to the dot's centre.
		const int cx = int(std::floor(c.x())), cy = int(std::floor(c.y()));
		if (cx < -half || cy < -half || cx >= w + half || cy >= h + half)
			continue;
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


// ─────────────────────────────────────────────────
//  Trace rasterizer
// ─────────────────────────────────────────────────

// Range, in each sub-column, of the signal seen as straight lines joining its samples. `get(k)` is sample k.
template<class Get>
static void reduceTrace(Get get, intptr_t total, double first_pos, double per_bucket, std::vector<float> &lo,
                        std::vector<float> &hi, int pad)
{
	const intptr_t last = total - 1;
	auto at = [&](double pos) -> float {
		if (pos <= 0)
			return get(0);
		if (pos >= double(last))
			return get(last);
		auto k = intptr_t(pos);
		float a = get(k);
		return a + (get(k + 1) - a) * float(pos - double(k));
	};

	const intptr_t n = intptr_t(lo.size());
	double a = first_pos - pad * per_bucket;
	float fa = at(a);

	for (intptr_t j = 0; j < n; j++)
	{
		const double b = first_pos + double(j + 1 - pad) * per_bucket;
		const float fb = at(b);
		float mn = std::min(fa, fb), mx = std::max(fa, fb);

		// Samples strictly inside the sub-column: the extrema of a piecewise-linear signal are at its samples or at
		// the edges of the interval.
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
		peak = std::max(peak, std::max(std::abs(m_lo[j]), std::abs(m_hi[j])));
	m_peak = peak;
	m_width = width;
}

void TraceRaster::draw(QImage &image, double magnitude, double pen_width, QRgb colour) const
{
	if (m_width <= 0 || image.isNull() || !hasDirectFormat(image) || !(magnitude > 0))
		return;

	const int w = std::min(m_width, image.width());
	const int h = image.height();
	if (w <= 0 || h <= 0)
		return;

	// Vertical position (device pixels, downwards) of each sub-column's range.
	const size_t n = m_lo.size();
	const float centre = float(h) / 2.0f;
	const float scale = float(centre / magnitude);
	const float limit = float(h) + 64.0f; // keeps values sane with a fixed scale and a clipping signal
	std::vector<float> top(n), bottom(n);
	for (size_t j = 0; j < n; j++)
	{
		// A sound file may hold values that are not numbers: draw those on the zero line.
		const float hi = std::isfinite(m_hi[j]) ? m_hi[j] : 0.0f;
		const float lo = std::isfinite(m_lo[j]) ? m_lo[j] : 0.0f;
		top[j] = std::clamp(centre - hi * scale, -limit, limit);
		bottom[j] = std::clamp(centre - lo * scale, -limit, limit);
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
