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
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/signal_painter.hpp>

namespace phonometrica {

IntensityWidget::IntensityWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent) :
	QWidget(parent), m_model(model), m_sound(sound), m_channel(channel)
{
	// Cached drawings use theme colours: redraw them when the theme changes.
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		m_cache_valid = false;
		update();
	});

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

	// What the cache is about to show: the debounce timer and paintEvent() compare it with the model.
	m_cache_start = m_model->windowStart();
	m_cache_end = m_model->windowEnd();
	m_cache_has_curve = false;

	m_cache = QPixmap(size() * devicePixelRatioF());
	m_cache.setDevicePixelRatio(devicePixelRatioF());
	m_cache.fill(Theme::color(ThemeRole::Lane));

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

			SignalPainter::drawMessage(painter, w, h, msg);
		}
		else
		{
			painter.setPen(QPen(Theme::color(ThemeRole::Intensity), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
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
			m_cache_has_curve = true;
		}
	}
	catch (std::exception &e)
	{
		QString msg = QString::fromUtf8(e.what());
		SignalPainter::drawMessage(painter, w, h, msg);
	}

	m_cache_valid = true;
	m_since_compute.start();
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
	{
		if (m_cache_has_curve && !cacheMatchesViewport())
		{
			// The view is moving and the curve is only recomputed once it settles (see onViewportChanged): until
			// then, show the curve we have where it now belongs instead of leaving it behind.
			double x1 = timeToX(m_cache_start);
			double x2 = timeToX(m_cache_end);
			p.fillRect(rect(), Theme::color(ThemeRole::Lane));
			p.setRenderHint(QPainter::SmoothPixmapTransform, true);
			p.drawPixmap(QRectF(x1, 0, x2 - x1, height()), m_cache, QRectF(m_cache.rect()));
			p.setRenderHint(QPainter::SmoothPixmapTransform, false);
		}
		else
		{
			p.drawPixmap(0, 0, m_cache);
		}
	}

	int w = width();
	int h = height();

	SignalPainter::drawTimeOverlays(p, *m_model, w, h, m_is_top, [this](double t) { return timeToX(t); });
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
	// A change that comes right after a computation is not a first change, even if the timer has already fired:
	// when computing takes about as long as the timer, each step of a drag would otherwise look like a first one
	// and be computed in full. Such a change waits for the view to settle; the curve we have follows it meanwhile.
	const bool just_computed = m_since_compute.isValid() && m_since_compute.elapsed() < m_debounce_timer->interval();
	if (!m_debounce_timer->isActive() && !just_computed)
		m_cache_valid = false;

	m_debounce_timer->start();
	update();
}

bool IntensityWidget::cacheMatchesViewport() const
{
	return m_cache_start == m_model->windowStart() && m_cache_end == m_model->windowEnd();
}

void IntensityWidget::onDebounceFired()
{
	// The view has settled. If the curve was already computed for this viewport (a single step: the leading edge
	// did the work), computing it again would only freeze the interface a second time.
	if (m_cache_valid && cacheMatchesViewport())
		return;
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
