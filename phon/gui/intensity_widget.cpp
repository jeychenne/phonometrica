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
 * Created: 23/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cmath>
#include <algorithm>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <phon/gui/intensity_widget.hpp>
#include <phon/application/settings.hpp>

namespace phonometrica {

// Overlay colours — same as WaveformWidget / SpectrogramWidget.
static const QColor SELECTION_COLOR(209, 116, 23, 50);
static const QColor POINT_SEL_COLOR(199, 179, 0);
static const QColor PLAYBACK_COLOR(255, 0, 0);
static const QColor INTENSITY_COLOR(0, 180, 0); // green curve

IntensityWidget::IntensityWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent) :
	QWidget(parent), m_model(model), m_sound(sound), m_channel(channel)
{
	setMinimumHeight(40);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	// Enable mouse tracking for cursor updates.
	QWidget::setMouseTracking(true);

	try {
		readSettings();
	}
	catch (std::exception &) {
		Settings::reset_intensity();
		readSettings();
	}

	connect(m_model, &TimeModel::viewportChanged, this, &IntensityWidget::onViewportChanged);
	connect(m_model, &TimeModel::selectionChanged, this, &IntensityWidget::onSelectionChanged);
	connect(m_model, &TimeModel::selectionCleared, this, &IntensityWidget::onSelectionCleared);
	connect(m_model, &TimeModel::cursorChanged, this, &IntensityWidget::onCursorChanged);
	connect(m_model, &TimeModel::cursorCleared, this, &IntensityWidget::onCursorCleared);
	connect(m_model, &TimeModel::playbackTimeChanged, this, &IntensityWidget::onPlaybackChanged);
	connect(m_model, &TimeModel::playbackCleared, this, &IntensityWidget::onPlaybackCleared);

	// Debounce timer: coalesces rapid viewport changes so the expensive
	// intensity computation runs only once after a quiet period.
	m_debounce_timer = new QTimer(this);
	m_debounce_timer->setSingleShot(true);
	m_debounce_timer->setInterval(120); // ms
	connect(m_debounce_timer, &QTimer::timeout, this, &IntensityWidget::onDebounceFired);
}

void IntensityWidget::readSettings()
{
	String category("intensity");
	m_min_dB = Settings::get_number(category, "minimum_intensity");
	m_max_dB = Settings::get_number(category, "maximum_intensity");
	m_time_step = Settings::get_number(category, "time_step");
	m_min_pitch = Sound::default_intensity_min_pitch();

	m_cache_valid = false;
}

void IntensityWidget::setMouseTracking(bool enabled)
{
	m_mouse_tracking_enabled = enabled;
}

void IntensityWidget::setTopPlot(bool top)
{
	if (m_is_top != top)
	{
		m_is_top = top;
		update();
	}
}


// ─────────────────────────────────────────────────
//  Coordinate mapping
// ─────────────────────────────────────────────────

double IntensityWidget::timeToX(double t) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	if (dur <= 0) return 0;
	return (t - start) / dur * width();
}

double IntensityWidget::xToTime(double x) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	return start + x / width() * dur;
}

double IntensityWidget::intensityToY(double dB) const
{
	auto h = double(height());
	return h - ((dB - m_min_dB) * h / (m_max_dB - m_min_dB));
}

double IntensityWidget::yToIntensity(int y) const
{
	auto h = double(height());
	return (m_max_dB - m_min_dB) * (h - y) / h + m_min_dB;
}


// ─────────────────────────────────────────────────
//  Intensity computation
// ─────────────────────────────────────────────────

double IntensityWidget::effectiveTimeStep() const
{
	return (m_time_step > 0) ? m_time_step : speech::default_intensity_time_step(m_min_pitch);
}

Sound::IntensityContour IntensityWidget::computeIntensity()
{
	auto window_duration = m_model->windowDuration();
	auto time_step = effectiveTimeStep();

	// At least 2 measurements per window.
	if (window_duration <= 2 * time_step)
	{
		return {}; // too zoomed in
	}

	// At most 2 measurements per pixel.
	if (window_duration / time_step > width() * 2)
	{
		return {}; // too zoomed out
	}

	return m_sound->get_intensity_contour(m_channel, m_model->windowStart(), m_model->windowEnd(),
	                                      m_min_pitch, time_step);
}


// ─────────────────────────────────────────────────
//  Cache building
// ─────────────────────────────────────────────────

void IntensityWidget::rebuildCache()
{
	int w = width();
	int h = height();

	m_cache = QPixmap(size() * devicePixelRatioF());
	m_cache.setDevicePixelRatio(devicePixelRatioF());
	m_cache.fill(Qt::white);

	if (w <= 0 || h <= 0) {
		m_cache_valid = true;
		return;
	}

	QPainter painter(&m_cache);
	painter.setRenderHint(QPainter::Antialiasing);

	try
	{
		auto contour = computeIntensity();

		if (contour.values.empty())
		{
			// Show a message instead.
			auto window_duration = m_model->windowDuration();
			QString msg;
			if (window_duration <= 2 * effectiveTimeStep())
				msg = tr("Zoom out to see intensity");
			else
				msg = tr("Zoom in to see intensity");

			painter.setPen(Qt::black);
			QFontMetrics fm = painter.fontMetrics();
			int tx = (w - fm.horizontalAdvance(msg)) / 2;
			int ty = (h + fm.ascent()) / 2;
			painter.drawText(tx, ty, msg);
		}
		else
		{
			painter.setPen(QPen(INTENSITY_COLOR, 2));
			QPainterPath path;

			// Each value is drawn at the centre of its frame. Frames lie on a grid anchored at time 0, so
			// they stay put when the view scrolls.
			for (size_t k = 0; k < contour.values.size(); k++)
			{
				double t = contour.first_time + double(k) * contour.time_step;
				QPointF pt(timeToX(t), intensityToY(contour.values[k]));
				if (k == 0) path.moveTo(pt); else path.lineTo(pt);
			}

			painter.drawPath(path);
		}
	}
	catch (std::exception &e)
	{
		QString msg = QString::fromUtf8(e.what());
		painter.setPen(Qt::black);
		QFontMetrics fm = painter.fontMetrics();
		int tx = (w - fm.horizontalAdvance(msg)) / 2;
		int ty = (h + fm.ascent()) / 2;
		painter.drawText(tx, ty, msg);
	}

	m_cache_valid = true;
}


// ─────────────────────────────────────────────────
//  Painting
// ─────────────────────────────────────────────────

void IntensityWidget::paintEvent(QPaintEvent *)
{
	if (!m_cache_valid)
		rebuildCache();

	QPainter p(this);

	// Draw the cached intensity curve.
	if (!m_cache.isNull())
		p.drawPixmap(0, 0, m_cache);

	int w = width();
	int h = height();

	// Draw span selection overlay.
	if (m_model->hasSpanSelection())
	{
		double x1 = timeToX(m_model->selectionStart());
		double x2 = timeToX(m_model->selectionEnd());

		if (x2 > 0 && x1 < w)
		{
			x1 = std::max(x1, 0.0);
			x2 = std::min(x2, (double)w);
			p.fillRect(QRectF(x1, 0, x2 - x1, h), SELECTION_COLOR);
		}
	}

	// Draw point selection (cursor line).
	if (m_model->hasPointSelection())
	{
		double x = timeToX(m_model->selectionStart());
		if (x >= 0 && x <= w)
		{
			p.setPen(QPen(POINT_SEL_COLOR, 1));
			p.drawLine(QPointF(x, 0), QPointF(x, h));
		}
	}

	// Draw mouse tracking cursor.
	if (m_model->hasCursor())
	{
		double x = timeToX(m_model->cursorTime());
		if (x >= 0 && x <= w)
		{
			p.setPen(QPen(Qt::gray, 1, Qt::DashLine));
			p.drawLine(QPointF(x, 0), QPointF(x, h));

			// Draw the cursor time label on the top-most visible plot.
			if (m_is_top)
			{
				QString time = QString::number(m_model->cursorTime(), 'f', 4);
				QFont font = p.font();
				font.setPointSizeF(font.pointSizeF() * 0.9);
				p.setFont(font);
				QFontMetrics fm(font);
				int tw = fm.horizontalAdvance(time);
				int th = fm.height();
				int pad = 2;

				int lx = int(x) + 4;
				if (lx + tw + pad > w)
					lx = int(x) - tw - 4;
				int ly = pad;

				p.fillRect(lx - pad, ly, tw + 2 * pad, th + pad, QColor(255, 255, 255, 180));
				p.setPen(Qt::darkGray);
				p.drawText(lx, ly + fm.ascent(), time);
			}
		}
	}

	// Draw playback tick.
	if (m_model->isPlaying())
	{
		double x = timeToX(m_model->playbackTime());
		if (x >= 0 && x <= w)
		{
			p.setPen(QPen(PLAYBACK_COLOR, 1));
			p.drawLine(QPointF(x, 0), QPointF(x, h));
		}
	}
}

void IntensityWidget::resizeEvent(QResizeEvent *)
{
	m_cache_valid = false;
}

void IntensityWidget::showEvent(QShowEvent *)
{
	m_cache_valid = false;
}


// ─────────────────────────────────────────────────
//  Mouse interaction
// ─────────────────────────────────────────────────

void IntensityWidget::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton)
	{
		if (event->modifiers() & Qt::ControlModifier)
		{
			double t = xToTime(event->position().x());
			t = std::clamp(t, 0.0, m_model->duration());
			m_model->setSelection(t, t);
			emit anchorRequested(t);
			return;
		}
		m_dragging = true;
		m_drag_start_time = xToTime(event->position().x());
		m_model->setSelection(m_drag_start_time, m_drag_start_time);
	}
	else if (event->button() == Qt::MiddleButton)
	{
		m_model->zoomToSelection();
	}
	else if (event->button() == Qt::RightButton)
	{
		m_model->clearSelection();
	}
}

void IntensityWidget::mouseMoveEvent(QMouseEvent *event)
{
	double t = xToTime(event->position().x());
	t = std::clamp(t, 0.0, m_model->duration());

	if (m_dragging)
	{
		m_model->setSelection(m_drag_start_time, t);
	}
	else if (event->modifiers() & Qt::ControlModifier)
	{
		m_model->setSelection(t, t);
	}
	else if (m_mouse_tracking_enabled)
	{
		m_model->setCursor(t);
	}

	double dB = yToIntensity(int(event->position().y()));
	emit yValueDescription(tr("Intensity \u2248 %1 dB").arg(dB, 0, 'f', 1));
}

void IntensityWidget::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && m_dragging)
	{
		m_dragging = false;
		double t = xToTime(event->position().x());
		t = std::clamp(t, 0.0, m_model->duration());
		if (std::abs(t - m_drag_start_time) < 0.001)
			m_model->setSelection(m_drag_start_time, m_drag_start_time);
		else
			m_model->setSelection(m_drag_start_time, t);
	}
}

void IntensityWidget::wheelEvent(QWheelEvent *event)
{
	int delta = event->angleDelta().y();
	if (delta == 0)
	{
		event->ignore();
		return;
	}

	if (event->modifiers() & Qt::ControlModifier)
	{
		// Ctrl+wheel: zoom toward the cursor's time position.
		double t = xToTime(event->position().x());
		if (delta > 0)
			m_model->zoomIn(t);
		else
			m_model->zoomOut(t);
	}
	else
	{
		// Plain wheel: pan horizontally (left/right in time).
		if (delta > 0)
			m_model->moveBackward();
		else
			m_model->moveForward();
	}
	event->accept();
}

void IntensityWidget::leaveEvent(QEvent *)
{
	if (m_mouse_tracking_enabled)
		m_model->clearCursor();
	emit yValueDescription({});
}


// ─────────────────────────────────────────────────
//  Model signal handlers
// ─────────────────────────────────────────────────

void IntensityWidget::onViewportChanged(double, double)
{
	if (isHidden())
		return;

	// Leading-edge throttle: recompute immediately on the first change
	// (e.g. single button click), coalesce subsequent rapid changes.
	if (!m_debounce_timer->isActive())
		m_cache_valid = false;

	m_debounce_timer->start();
	update();
}

void IntensityWidget::onDebounceFired()
{
	m_cache_valid = false;
	update();
}

void IntensityWidget::onSelectionChanged(double, double)
{
	update(); // Repaint overlays only.
}

void IntensityWidget::onSelectionCleared()
{
	update();
}

void IntensityWidget::onCursorChanged(double)
{
	update();
}

void IntensityWidget::onCursorCleared()
{
	update();
}

void IntensityWidget::onPlaybackChanged(double)
{
	update();
}

void IntensityWidget::onPlaybackCleared()
{
	update();
}

} // namespace phonometrica
