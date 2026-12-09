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
#include <QMouseEvent>
#include <QWheelEvent>
#include <phon/gui/pitch_widget.hpp>
#include <phon/gui/selection_edges.hpp>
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

	// The pitch is computed on a worker thread (see PitchContour). When a contour arrives, repainting shows it, and
	// asks for the next one if the view has moved in the meantime.
	m_contour = new PitchContour(m_model, m_sound, m_channel, this);
	connect(m_contour, &PitchContour::changed, this, [this]() {
		m_cache_valid = false;
		update();
	});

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
}

void PitchWidget::readSettings()
{
	m_contour->readSettings();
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
	return h - ((hz - minPitch()) * h / (maxPitch() - minPitch()));
}

double PitchWidget::yToPitch(int y) const
{
	auto h = double(height());
	return (maxPitch() - minPitch()) * (h - y) / h + minPitch();
}


// ─────────────────────────────────────────────────
//  Cache building
// ─────────────────────────────────────────────────

void PitchWidget::rebuildCache()
{
	// The contour we have, drawn for the current viewport (see PitchContour::draw).
	const double dpr = devicePixelRatioF();
	m_cache = QImage(size() * dpr, QImage::Format_RGB32);
	m_cache.setDevicePixelRatio(dpr);
	m_cache_valid = true;
	if (m_cache.isNull())
		return;
	m_cache.fill(Theme::color(ThemeRole::Lane));

	const QString error = m_contour->error();
	if (!error.isEmpty())
	{
		QPainter painter(&m_cache);
		SignalPainter::drawMessage(painter, width(), height(), error);
		return;
	}

	m_contour->draw(m_cache, 2.25 * dpr, Theme::color(ThemeRole::Pitch).rgba());
}


// ─────────────────────────────────────────────────
//  Painting
// ─────────────────────────────────────────────────

void PitchWidget::paintEvent(QPaintEvent *)
{
	// Make sure the contour of this view is on its way. This only hands work to another thread.
	m_contour->request(width());

	QPainter p(this);
	int w = width();
	int h = height();

	const auto range = m_contour->viewRange(w);
	if (range != PitchContour::Range::Ok)
	{
		p.fillRect(rect(), Theme::color(ThemeRole::Lane));
		SignalPainter::drawMessage(p, w, h, range == PitchContour::Range::TooShort ? tr("Zoom out to see pitch")
		                                                                           : tr("Zoom in to see pitch"));
	}
	else
	{
		if (!m_cache_valid || m_cache.devicePixelRatio() != devicePixelRatioF())
			rebuildCache();
		p.drawImage(0, 0, m_cache);
	}

	SignalPainter::drawTimeOverlays(p, *m_model, w, h, m_is_top, [this](double t) { return timeToX(t); }, this);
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
		// Near an edge of the selection, that edge follows the mouse and the other one stays; elsewhere, a new
		// selection starts.
		double anchor = selection_edges::anchor(*m_model, event->position().x(), [this](double t) { return timeToX(t); });
		m_dragging_edge = anchor >= 0;
		if (m_dragging_edge)
		{
			m_drag_start_time = anchor;
		}
		else
		{
			m_drag_start_time = xToTime(event->position().x());
			m_model->setSelection(m_drag_start_time, m_drag_start_time);
		}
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
	// The resize cursor over an edge of the selection.
	selection_edges::updateCursor(this, *m_model, event->position().x(), [this](double t) { return timeToX(t); },
	                              m_dragging && m_dragging_edge);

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
		m_model->setCursor(t, this, event->position().y(),
		                   tr("%1 Hz").arg(yToPitch(int(event->position().y())), 0, 'f', 1));
	}

	double hz = yToPitch(int(event->position().y()));
	emit yValueDescription(tr("Pitch \u2248 %1 Hz").arg(hz, 0, 'f', 1));
}

void PitchWidget::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && m_dragging)
	{
		m_dragging = false;
		m_dragging_edge = false;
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

	// Plain wheel: pan horizontally (left/right in time). Ctrl+wheel zooms: the view handles it before this widget
	// (SoundView::eventFilter).
	if (delta > 0)
		m_model->moveBackward();
	else
		m_model->moveForward();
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

	// paintEvent() asks for the contour of the new view and, until it is ready, shows the previous one where it
	// now belongs.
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
