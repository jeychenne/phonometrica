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
#include <QMouseEvent>
#include <QWheelEvent>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <phon/gui/intensity_widget.hpp>
#include <phon/gui/selection_edges.hpp>
#include <phon/application/signal_analysis.hpp>
#include <phon/gui/background_task.hpp>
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

	// The intensity is computed on a worker thread: see requestContour().
	m_task = new BackgroundTask(this);
}

IntensityWidget::~IntensityWidget()
{
	// The worker reads the sound, which this widget keeps alive: do not let go of it while it is still at work.
	m_task->wait();
}

void IntensityWidget::readSettings()
{
	auto params = IntensityParams::from_settings();
	m_min_dB = params.min_dB;
	m_max_dB = params.max_dB;
	m_time_step = params.time_step;
	m_min_pitch = params.min_pitch;

	// What was computed (or is being computed) with the previous settings is void.
	m_settings_generation++;
	m_contour = Contour();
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

IntensityWidget::Range IntensityWidget::viewRange() const
{
	auto window_duration = m_model->windowDuration();
	auto time_step = effectiveTimeStep();

	// At least 2 measurements per window.
	if (window_duration <= 2 * time_step)
		return Range::TooShort;

	// At most 2 measurements per pixel.
	if (window_duration / time_step > width() * 2)
		return Range::TooLong;

	return Range::Ok;
}

void IntensityWidget::requestContour()
{
	if (width() <= 0 || viewRange() != Range::Ok)
		return;

	const double start = m_model->windowStart();
	const double end = m_model->windowEnd();

	// Nothing to do if we have the contour of this view, or have already asked for it.
	if (m_contour.valid && m_contour.generation == m_settings_generation && m_contour.start == start
	    && m_contour.end == end)
	{
		return;
	}
	if (m_task->busy() && m_requested_generation == m_settings_generation && m_requested_start == start
	    && m_requested_end == end)
	{
		return;
	}
	m_requested_start = start;
	m_requested_end = end;
	m_requested_generation = m_settings_generation;

	// Everything the worker needs, by value: it must not read the widget, which keeps changing on the GUI thread.
	// The sound itself is only read, and its samples do not change while a view shows it.
	struct Job
	{
		Sound *sound;
		int channel;
		double from, to, min_pitch, time_step;
		Contour result;
	};
	auto job = std::make_shared<Job>();
	job->sound = m_sound.get();
	job->channel = m_channel;
	job->from = start;
	job->to = end;
	job->min_pitch = m_min_pitch;
	job->time_step = effectiveTimeStep();
	job->result.start = start;
	job->result.end = end;
	job->result.generation = m_settings_generation;

	m_task->run([job]() {
		try
		{
			auto contour = job->sound->get_intensity_contour(job->channel, job->from, job->to, job->min_pitch,
			                                                 job->time_step);
			job->result.first_time = contour.first_time;
			job->result.time_step = contour.time_step;
			job->result.values.assign(contour.values.begin(), contour.values.end());
		}
		catch (std::exception &e)
		{
			job->result.error = QString::fromUtf8(e.what());
		}
		catch (...)
		{
			job->result.error = QStringLiteral("?");
		}
	}, [this, job]() {
		// Back on the GUI thread. A result computed with settings that have changed since is of no use.
		if (job->result.generation == m_settings_generation)
		{
			m_contour = std::move(job->result);
			m_contour.valid = true;
			m_cache_valid = false;
		}
		// Repainting shows the result, and asks for the next one if the view has moved in the meantime.
		update();
	});
}


// ─────────────────────────────────────────────────
//  Cache building
// ─────────────────────────────────────────────────

void IntensityWidget::rebuildCache()
{
	// The contour we have, drawn for the current viewport. It may have been computed for another one, while that of
	// this view is on its way: it is then drawn where it now belongs, and the rest of the view stays empty until the
	// new contour arrives. Drawing needs no analysis and is cheap, so that scrolling, zooming, resizing or changing
	// the theme never waits for anything.
	const double dpr = devicePixelRatioF();
	m_cache = QImage(size() * dpr, QImage::Format_RGB32);
	m_cache.setDevicePixelRatio(dpr);
	m_cache_valid = true;
	if (m_cache.isNull())
		return;
	m_cache.fill(Theme::color(ThemeRole::Lane));

	if (!m_contour.valid)
		return;

	if (!m_contour.error.isEmpty())
	{
		// A failure is only reported on the view it is about.
		if (m_contour.start == m_model->windowStart() && m_contour.end == m_model->windowEnd())
		{
			QPainter painter(&m_cache);
			SignalPainter::drawMessage(painter, width(), height(), m_contour.error);
		}
		return;
	}

	if (m_contour.values.empty() || !(m_contour.time_step > 0) || !(m_model->windowDuration() > 0))
		return;

	// Each value is drawn at the centre of its frame. Frames lie on a grid anchored at time 0, so
	// they stay put when the view scrolls.
	std::vector<float> samples(m_contour.values.size());
	for (size_t i = 0; i < samples.size(); i++)
	{
		double v = m_contour.values[i];
		samples[i] = std::isfinite(v) ? float(v) : std::numeric_limits<float>::quiet_NaN();
	}

	// Value k of the contour is at time first_time + k * time_step.
	std::span<const float> channel(samples);
	const double first_pos = (m_model->windowStart() - m_contour.first_time) / m_contour.time_step;
	const double per_pixel = m_model->windowDuration() / m_contour.time_step / m_cache.width();
	TraceRaster raster;
	raster.reduce(std::span<const std::span<const float>>(&channel, 1), first_pos, per_pixel, m_cache.width());

	// Same scale as intensityToY(), in device pixels.
	const double height_px = m_cache.height();
	const double per_unit = -height_px / (m_max_dB - m_min_dB);
	const double y_at_zero = height_px - m_min_dB * per_unit;
	raster.draw(m_cache, y_at_zero, per_unit, 1.75 * dpr, Theme::color(ThemeRole::Intensity).rgba());
}


// ─────────────────────────────────────────────────
//  Painting
// ─────────────────────────────────────────────────

void IntensityWidget::paintEvent(QPaintEvent *)
{
	// Make sure the contour of this view is on its way. This only hands work to another thread.
	requestContour();

	QPainter p(this);
	int w = width();
	int h = height();

	const Range range = viewRange();
	if (range != Range::Ok)
	{
		p.fillRect(rect(), Theme::color(ThemeRole::Lane));
		SignalPainter::drawMessage(p, w, h, range == Range::TooShort ? tr("Zoom out to see intensity") : tr("Zoom in to see intensity"));
	}
	else
	{
		if (!m_cache_valid || m_cache.devicePixelRatio() != devicePixelRatioF())
			rebuildCache();
		p.drawImage(0, 0, m_cache);
	}

	SignalPainter::drawTimeOverlays(p, *m_model, w, h, m_is_top, [this](double t) { return timeToX(t); }, this);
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

void IntensityWidget::mouseMoveEvent(QMouseEvent *event)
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
		                   tr("%1 dB").arg(yToIntensity(int(event->position().y())), 0, 'f', 1));
	}

	double dB = yToIntensity(int(event->position().y()));
	emit yValueDescription(tr("Intensity \u2248 %1 dB").arg(dB, 0, 'f', 1));
}

void IntensityWidget::mouseReleaseEvent(QMouseEvent *event)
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

void IntensityWidget::wheelEvent(QWheelEvent *event)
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

	// paintEvent() asks for the contour of the new view and, until it is ready, shows the previous one where it
	// now belongs.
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
