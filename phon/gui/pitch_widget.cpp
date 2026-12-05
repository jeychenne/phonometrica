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
 * Created: 24/03/2026                                                                                                 *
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
#include <phon/gui/pitch_widget.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/signal_painter.hpp>

namespace phonometrica {

PitchWidget::PitchWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent) :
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
		Settings::reset_pitch_tracking();
		readSettings();
	}

	connect(m_model, &TimeModel::viewportChanged, this, &PitchWidget::onViewportChanged);
	connect(m_model, &TimeModel::selectionChanged, this, &PitchWidget::onSelectionChanged);
	connect(m_model, &TimeModel::selectionCleared, this, &PitchWidget::onSelectionCleared);
	connect(m_model, &TimeModel::cursorChanged, this, &PitchWidget::onCursorChanged);
	connect(m_model, &TimeModel::cursorCleared, this, &PitchWidget::onCursorCleared);
	connect(m_model, &TimeModel::playbackTimeChanged, this, &PitchWidget::onPlaybackChanged);
	connect(m_model, &TimeModel::playbackCleared, this, &PitchWidget::onPlaybackCleared);

	// Debounce timer: coalesces rapid viewport changes so the expensive
	// pitch tracking computation runs only once after a quiet period.
	m_debounce_timer = new QTimer(this);
	m_debounce_timer->setSingleShot(true);
	m_debounce_timer->setInterval(120); // ms
	connect(m_debounce_timer, &QTimer::timeout, this, &PitchWidget::onDebounceFired);
}

void PitchWidget::readSettings()
{
	String category("pitch_tracking");
	auto method = Settings::get_string(category, "method");
	m_min_pitch = Settings::get_number(category, "minimum_pitch");
	m_max_pitch = Settings::get_number(category, "maximum_pitch");
	m_time_step = Settings::get_number(category, "time_step");
	m_voicing_threshold = Settings::get_number(category, "voicing_threshold");

	if (method == "harvest") {
		m_algorithm = speech::PitchTracker::Harvest;
	}
	else if (method == "rapt") {
		m_algorithm = speech::PitchTracker::Rapt;
	}
	else if (method == "reaper") {
		m_algorithm = speech::PitchTracker::Reaper;
	}
	else if (method == "swipe") {
		m_algorithm = speech::PitchTracker::Swipe;
	}
	else if (method == "praat") {
		m_algorithm = speech::PitchTracker::Praat;
	}
	else {
		// Unknown method — fall back to Praat (the default).
		m_algorithm = speech::PitchTracker::Praat;
	}

	// Praat-specific parameters (read always, used only by Praat).
	try {
		m_octave_jump_cost = Settings::get_number(category, "octave_jump_cost");
	} catch (...) {
		m_octave_jump_cost = 0.35;
	}
	try {
		m_voicing_cost = Settings::get_number(category, "voicing_cost");
	} catch (...) {
		m_voicing_cost = 0.14;
	}
	try {
		m_silence_threshold = Settings::get_number(category, "silence_threshold");
	} catch (...) {
		m_silence_threshold = 0.03;
	}
	try {
		m_octave_cost = Settings::get_number(category, "octave_cost");
	} catch (...) {
		m_octave_cost = 0.01;
	}
	try {
		m_use_gaussian = Settings::get_boolean(category, "use_gaussian");
	} catch (...) {
		m_use_gaussian = false;
	}

	m_cache_valid = false;
}

void PitchWidget::setMouseTracking(bool enabled)
{
	m_mouse_tracking_enabled = enabled;
}

void PitchWidget::setTopPlot(bool top)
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

double PitchWidget::timeToX(double t) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	if (dur <= 0) return 0;
	return (t - start) / dur * width();
}

double PitchWidget::xToTime(double x) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	return start + x / width() * dur;
}

double PitchWidget::pitchToY(double hz) const
{
	auto h = double(height());
	return h - ((hz - m_min_pitch) * h / (m_max_pitch - m_min_pitch));
}

double PitchWidget::yToPitch(int y) const
{
	auto h = double(height());
	return (m_max_pitch - m_min_pitch) * (h - y) / h + m_min_pitch;
}


// ─────────────────────────────────────────────────
//  Pitch computation
// ─────────────────────────────────────────────────

std::vector<double> PitchWidget::computePitch()
{
	auto window_duration = m_model->windowDuration();

	// At least 2 measurements per window.
	if (window_duration <= 2 * m_time_step)
	{
		return {}; // too zoomed in
	}

	// At most 2 measurements per pixel.
	if (window_duration / m_time_step > width() * 2)
	{
		return {}; // too zoomed out
	}

	auto first_sample = m_sound->time_to_frame(m_model->windowStart());
	auto last_sample = m_sound->time_to_frame(m_model->windowEnd());
	auto input = m_sound->get_channel(m_channel, first_sample, last_sample);
	auto sample_rate = m_sound->sample_rate();

	return speech::get_pitch(m_algorithm, input, sample_rate, m_min_pitch, m_max_pitch,
	                         m_time_step, m_voicing_threshold, m_octave_jump_cost, m_voicing_cost,
	                         m_silence_threshold, m_octave_cost, m_use_gaussian);
}


// ─────────────────────────────────────────────────
//  Cache building
// ─────────────────────────────────────────────────

void PitchWidget::rebuildCache()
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
		auto pitch = computePitch();

		if (pitch.empty())
		{
			// Show a message instead.
			auto window_duration = m_model->windowDuration();
			QString msg;
			if (window_duration <= 2 * m_time_step)
				msg = tr("Zoom out to see pitch");
			else
				msg = tr("Zoom in to see pitch");

			SignalPainter::drawMessage(painter, w, h, msg);
		}
		else
		{
			painter.setPen(QPen(Theme::color(ThemeRole::Pitch), 2.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			QPainterPath path;

			double t = m_model->windowStart();
			bool previous = false;

			for (auto f : pitch)
			{
				if (std::isfinite(f) && f > 0)
				{
					double x = timeToX(t);
					double y = pitchToY(f);

					if (previous) {
						path.lineTo(x, y);
					}
					else {
						path.moveTo(x, y);
					}
					previous = true;
				}
				else
				{
					previous = false;
				}
				t += m_time_step;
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

void PitchWidget::paintEvent(QPaintEvent *)
{
	if (!m_cache_valid)
		rebuildCache();

	QPainter p(this);

	// Draw the cached pitch curve.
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

void PitchWidget::resizeEvent(QResizeEvent *)
{
	m_cache_valid = false;
}

void PitchWidget::showEvent(QShowEvent *)
{
	m_cache_valid = false;
}


// ─────────────────────────────────────────────────
//  Mouse interaction
// ─────────────────────────────────────────────────

void PitchWidget::mousePressEvent(QMouseEvent *event)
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

void PitchWidget::mouseMoveEvent(QMouseEvent *event)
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

	double hz = yToPitch(int(event->position().y()));
	emit yValueDescription(tr("Pitch \u2248 %1 Hz").arg(hz, 0, 'f', 1));
}

void PitchWidget::mouseReleaseEvent(QMouseEvent *event)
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

void PitchWidget::wheelEvent(QWheelEvent *event)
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

void PitchWidget::leaveEvent(QEvent *)
{
	if (m_mouse_tracking_enabled)
		m_model->clearCursor();
	emit yValueDescription({});
}


// ─────────────────────────────────────────────────
//  Model signal handlers
// ─────────────────────────────────────────────────

void PitchWidget::onViewportChanged(double, double)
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

bool PitchWidget::cacheMatchesViewport() const
{
	return m_cache_start == m_model->windowStart() && m_cache_end == m_model->windowEnd();
}

void PitchWidget::onDebounceFired()
{
	// The view has settled. If the curve was already computed for this viewport (a single step: the leading edge
	// did the work), computing it again would only freeze the interface a second time.
	if (m_cache_valid && cacheMatchesViewport())
		return;
	m_cache_valid = false;
	update();
}

void PitchWidget::onSelectionChanged(double, double)
{
	update(); // Repaint overlays only.
}

void PitchWidget::onSelectionCleared()
{
	update();
}

void PitchWidget::onCursorChanged(double)
{
	update();
}

void PitchWidget::onCursorCleared()
{
	update();
}

void PitchWidget::onPlaybackChanged(double)
{
	update();
}

void PitchWidget::onPlaybackCleared()
{
	update();
}

} // namespace phonometrica
