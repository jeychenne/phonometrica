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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <QList>
#include <QPainter>
#include <QMouseEvent>
#include <phon/gui/time_axis_widget.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

TimeAxisWidget::TimeAxisWidget(TimeModel *model, QWidget *parent) :
	QWidget(parent), m_model(model)
{
	setFixedHeight(26);
	setMouseTracking(true);

	connect(m_model, &TimeModel::viewportChanged, this, &TimeAxisWidget::onViewportChanged);
	connect(m_model, &TimeModel::selectionChanged, this, &TimeAxisWidget::onSelectionChanged);
	connect(m_model, &TimeModel::selectionCleared, this, &TimeAxisWidget::onSelectionCleared);
	connect(m_model, &TimeModel::cursorChanged, this, &TimeAxisWidget::onCursorChanged);
	connect(m_model, &TimeModel::cursorCleared, this, &TimeAxisWidget::onCursorCleared);
	connect(m_model, &TimeModel::playbackTimeChanged, this, qOverload<>(&QWidget::update));
	connect(m_model, &TimeModel::playbackCleared, this, qOverload<>(&QWidget::update));
}

void TimeAxisWidget::setPlayable(bool value)
{
	m_playable = value;
	updateHover();
}

void TimeAxisWidget::setPlayingSelection(bool value)
{
	if (value == m_playing_selection)
		return;
	m_playing_selection = value;
	updateHover();
	update();
}

void TimeAxisWidget::onViewportChanged(double, double)
{
	updateHover();
	update();
}

void TimeAxisWidget::onSelectionChanged(double, double)
{
	updateHover();
	update();
}

void TimeAxisWidget::onSelectionCleared()
{
	updateHover();
	update();
}

void TimeAxisWidget::onCursorChanged(double)
{
	update();
}

void TimeAxisWidget::onCursorCleared()
{
	update();
}

double TimeAxisWidget::timeToX(double t) const
{
	double dur = m_model->windowEnd() - m_model->windowStart();
	if (dur <= 0) return 0;
	return (t - m_model->windowStart()) * width() / dur;
}

QRectF TimeAxisWidget::selectionBand() const
{
	if (!m_model->hasSpanSelection() || m_model->windowDuration() <= 0)
		return {};
	double x1 = std::max(timeToX(m_model->selectionStart()), 0.0);
	double x2 = std::min(timeToX(m_model->selectionEnd()), double(width()));
	if (x2 <= x1)
		return {};
	return QRectF(x1, 0, x2 - x1, height() - 1);
}

bool TimeAxisWidget::bandContains(double x) const
{
	if (!m_playable || x < 0)
		return false;
	QRectF band = selectionBand();
	// A pixel of slack on each side, so that a very short selection can still be clicked.
	return !band.isEmpty() && x >= band.left() - 1 && x <= band.right() + 1;
}

void TimeAxisWidget::updateHover()
{
	bool over = bandContains(m_pointer_x);
	if (over)
	{
		setCursor(Qt::PointingHandCursor);
		setToolTip(m_playing_selection ? tr("Stop playing") : tr("Play selection (Space)"));
	}
	else if (m_over_band)
	{
		unsetCursor();
		setToolTip(QString());
	}
	if (over != m_over_band)
	{
		m_over_band = over;
		update();
	}
}

void TimeAxisWidget::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	const int w = width();
	const int h = height();

	painter.fillRect(rect(), Theme::color(ThemeRole::Chrome));
	painter.setPen(QPen(Theme::color(ThemeRole::Border), 1));
	painter.drawLine(QPointF(0, h - 0.5), QPointF(w, h - 0.5));

	const double t0 = m_model->windowStart();
	const double dur = m_model->windowDuration();
	if (dur <= 0 || w <= 0)
		return;

	const QFont font = SignalPainter::monoFont(10.5);
	painter.setFont(font);
	const QFontMetrics fm(font);
	const int label_y = 5 + fm.ascent();

	// ── Selection band and its boundary times ─────────────────────────
	// Rectangles taken by the selection labels, so that tick labels do not overlap them.
	QList<QRect> used;

	if (m_model->hasSelection())
	{
		double s1 = m_model->selectionStart();
		double s2 = m_model->selectionEnd();
		double x1 = timeToX(s1);
		double x2 = timeToX(s2);

		if (m_model->hasSpanSelection() && x2 > 0 && x1 < w)
		{
			// On the device pixel grid, like the selection in the plots below (SignalPainter::drawTimeOverlays).
			double cx1 = std::max(x1, 0.0), cx2 = std::min(x2, double(w));
			SignalPainter::fillCrispRect(painter, cx1, 0, cx2, h - 1, Theme::color(ThemeRole::AccentSoft));
			if (m_over_band)
			{
				// Slightly darker under the pointer: the band is a play button.
				QColor shade = Theme::color(ThemeRole::Accent);
				shade.setAlphaF(0.22);
				SignalPainter::fillCrispRect(painter, cx1, 0, cx2, h - 1, shade);
			}
			const QColor edge = Theme::color(ThemeRole::AccentLine);
			if (x1 >= 0) SignalPainter::drawCrispVerticalLine(painter, x1, 0, h - 1, 1, edge);
			if (x2 <= w) SignalPainter::drawCrispVerticalLine(painter, x2, 0, h - 1, 1, edge);
		}

		painter.setPen(Theme::color(ThemeRole::AccentInk));
		if (m_model->hasPointSelection())
		{
			if (x1 >= 0 && x1 <= w)
			{
				QString text = QString::number(s1, 'f', 4);
				int tw = fm.horizontalAdvance(text);
				int x = int(x1) + 4;
				if (x + tw > w) x = int(x1) - 4 - tw;
				painter.drawText(x, label_y, text);
				used.append(QRect(x - 4, 0, tw + 8, h));
			}
		}
		else
		{
			QString text1 = QString::number(s1, 'f', 4);
			QString text2 = QString::number(s2, 'f', 4);
			int tw1 = fm.horizontalAdvance(text1);
			int tw2 = fm.horizontalAdvance(text2);

			// Start time to the left of the selection, end time to its right; inside when there is no room.
			if (x1 >= 0 && x1 <= w)
			{
				int x = int(x1) - 4 - tw1;
				if (x < 0) x = int(x1) + 4;
				painter.drawText(x, label_y, text1);
				used.append(QRect(x - 4, 0, tw1 + 8, h));
			}
			if (x2 >= 0 && x2 <= w)
			{
				int x = int(x2) + 4;
				if (x + tw2 > w) x = int(x2) - 4 - tw2;
				for (const auto &r : used)
					if (r.intersects(QRect(x, 0, tw2, h))) x = r.right() + 4;
				painter.drawText(x, label_y, text2);
				used.append(QRect(x - 4, 0, tw2 + 8, h));
			}
		}
	}

	// A round accent button over the hovered selection band, like the Play button of the toolbar; only when the band
	// is wide enough to hold it, otherwise the darker band alone shows that it can be clicked. It is drawn after the
	// ticks, but tick labels keep clear of it.
	QRectF button;
	if (m_over_band)
	{
		QRectF band = selectionBand();
		const double d = 18;
		if (band.width() >= d + 4)
		{
			button = QRectF(band.center().x() - d / 2, (h - 1 - d) / 2.0, d, d);
			used.append(button.toAlignedRect());
		}
	}

	// ── Ticks ───────────────────────────────────────────────────────────────
	// Step of 1, 2 or 5 × 10^k seconds, about 90 px apart.
	double raw = dur * 90.0 / w;
	double mag = std::pow(10.0, std::floor(std::log10(raw)));
	double step = mag;
	for (double m : {1.0, 2.0, 5.0, 10.0})
	{
		if (m * mag >= raw) { step = m * mag; break; }
	}
	int decimals = std::max(0, int(-std::floor(std::log10(step) + 1e-9)));

	const QColor tick_colour = Theme::color(ThemeRole::BorderStrong);
	const QColor text_colour = Theme::color(ThemeRole::Text2);
	double first = std::ceil(t0 / step - 1e-9) * step;

	for (double t = first; t <= t0 + dur + 1e-9; t += step)
	{
		double x = timeToX(t);
		painter.setPen(QPen(tick_colour, 1));
		painter.drawLine(QPointF(x + 0.5, h - 7), QPointF(x + 0.5, h - 1));

		QString text = QString::number(t, 'f', decimals);
		int tw = fm.horizontalAdvance(text);
		QRect r(int(x) + 4, 0, tw, h);
		if (r.right() > w)
			continue;
		// Keep some clearance around the selection times so the two kinds of labels never run together.
		bool overlaps = false;
		for (const auto &u : used)
			overlaps = overlaps || u.adjusted(-8, 0, 8, 0).intersects(r);
		if (overlaps)
			continue;

		painter.setPen(text_colour);
		painter.drawText(r.left(), label_y, text);
	}

	// ── Play (or stop) button over the hovered selection band ──────────────
	if (!button.isEmpty())
	{
		QPointF c = button.center();
		painter.save();
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setPen(Qt::NoPen);
		painter.setBrush(Theme::color(ThemeRole::Accent));
		painter.drawEllipse(button);
		painter.setBrush(Theme::color(ThemeRole::OnAccent));
		if (m_playing_selection)
		{
			painter.drawRoundedRect(QRectF(c.x() - 3.5, c.y() - 3.5, 7, 7), 1, 1);
		}
		else
		{
			// The triangle's centroid sits a little right of the circle's centre, so that it looks centred.
			QPolygonF tri;
			tri << QPointF(c.x() - 3, c.y() - 4.5) << QPointF(c.x() + 5, c.y()) << QPointF(c.x() - 3, c.y() + 4.5);
			painter.drawPolygon(tri);
		}
		painter.restore();
	}

	// ── Playback position: a small triangle pointing down ───────────────────
	if (m_model->isPlaying())
	{
		double x = timeToX(m_model->playbackTime());
		if (x >= 0 && x <= w)
		{
			painter.setRenderHint(QPainter::Antialiasing);
			QPolygonF tri;
			tri << QPointF(x - 5, 0) << QPointF(x + 5, 0) << QPointF(x, 7);
			painter.setPen(Qt::NoPen);
			painter.setBrush(Theme::color(ThemeRole::Playhead));
			painter.drawPolygon(tri);
		}
	}
}

void TimeAxisWidget::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && bandContains(event->position().x()))
	{
		emit selectionBandClicked();
		return;
	}
	m_model->clearSelection();
}

void TimeAxisWidget::mouseMoveEvent(QMouseEvent *event)
{
	m_pointer_x = event->position().x();
	updateHover();
	QWidget::mouseMoveEvent(event);
}

void TimeAxisWidget::leaveEvent(QEvent *event)
{
	m_pointer_x = -1;
	updateHover();
	QWidget::leaveEvent(event);
}

} // namespace phonometrica
