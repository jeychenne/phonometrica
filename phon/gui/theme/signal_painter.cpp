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
#include <QApplication>
#include <QFontMetricsF>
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

} // namespace phonometrica
