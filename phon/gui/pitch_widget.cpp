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
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <phon/gui/pitch_widget.hpp>
#include <phon/gui/background_task.hpp>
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

	// The pitch is computed on a worker thread: see requestContour().
	m_task = new BackgroundTask(this);
}

PitchWidget::~PitchWidget()
{
	// The worker reads the sound, which this widget keeps alive: do not let go of it while it is still at work.
	m_task->wait();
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

	// What was computed (or is being computed) with the previous settings is void.
	m_settings_generation++;
	m_contour = Contour();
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

PitchWidget::Range PitchWidget::viewRange() const
{
	auto window_duration = m_model->windowDuration();
	auto time_step = m_time_step;

	// At least 2 measurements per window.
	if (window_duration <= 2 * time_step)
		return Range::TooShort;

	// At most 2 measurements per pixel.
	if (window_duration / time_step > width() * 2)
		return Range::TooLong;

	return Range::Ok;
}

void PitchWidget::requestContour()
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
		intptr_t first_sample, last_sample;
		double sample_rate;
		speech::PitchTracker algorithm;
		double min_pitch, max_pitch, time_step, voicing_threshold;
		double octave_jump_cost, voicing_cost, silence_threshold, octave_cost;
		bool use_gaussian;
		Contour result;
	};
	auto job = std::make_shared<Job>();
	job->sound = m_sound.get();
	job->channel = m_channel;
	job->first_sample = m_sound->time_to_frame(start);
	job->last_sample = m_sound->time_to_frame(end);
	job->sample_rate = m_sound->sample_rate();
	job->algorithm = m_algorithm;
	job->min_pitch = m_min_pitch;
	job->max_pitch = m_max_pitch;
	job->time_step = m_time_step;
	job->voicing_threshold = m_voicing_threshold;
	job->octave_jump_cost = m_octave_jump_cost;
	job->voicing_cost = m_voicing_cost;
	job->silence_threshold = m_silence_threshold;
	job->octave_cost = m_octave_cost;
	job->use_gaussian = m_use_gaussian;
	job->result.first_time = start;
	job->result.time_step = m_time_step;
	job->result.start = start;
	job->result.end = end;
	job->result.generation = m_settings_generation;

	m_task->run([job]() {
		try
		{
			// The trackers from third-party libraries were not written with threads in mind: run one at a time.
			// The default tracker is our own and needs no such care (queries already run it in parallel).
			static std::mutex third_party_trackers;
			std::unique_lock<std::mutex> lock(third_party_trackers, std::defer_lock);
			if (job->algorithm != speech::PitchTracker::Praat)
				lock.lock();

			auto input = job->sound->get_channel(job->channel, job->first_sample, job->last_sample);
			job->result.values = speech::get_pitch(job->algorithm, input, job->sample_rate, job->min_pitch,
			                                       job->max_pitch, job->time_step, job->voicing_threshold,
			                                       job->octave_jump_cost, job->voicing_cost, job->silence_threshold,
			                                       job->octave_cost, job->use_gaussian);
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

void PitchWidget::rebuildCache()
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

	// Pitch only exists where speech is voiced: the other frames break the line.
	std::vector<float> samples(m_contour.values.size());
	for (size_t i = 0; i < samples.size(); i++)
	{
		double f = m_contour.values[i];
		samples[i] = (std::isfinite(f) && f > 0) ? float(f) : std::numeric_limits<float>::quiet_NaN();
	}

	// Value k of the contour is at time first_time + k * time_step.
	std::span<const float> channel(samples);
	const double first_pos = (m_model->windowStart() - m_contour.first_time) / m_contour.time_step;
	const double per_pixel = m_model->windowDuration() / m_contour.time_step / m_cache.width();
	TraceRaster raster;
	raster.reduce(std::span<const std::span<const float>>(&channel, 1), first_pos, per_pixel, m_cache.width());

	// Same scale as pitchToY(), in device pixels.
	const double height_px = m_cache.height();
	const double per_unit = -height_px / (m_max_pitch - m_min_pitch);
	const double y_at_zero = height_px - m_min_pitch * per_unit;
	raster.draw(m_cache, y_at_zero, per_unit, 2.25 * dpr, Theme::color(ThemeRole::Pitch).rgba());
}


// ─────────────────────────────────────────────────
//  Painting
// ─────────────────────────────────────────────────

void PitchWidget::paintEvent(QPaintEvent *)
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
		SignalPainter::drawMessage(p, w, h, range == Range::TooShort ? tr("Zoom out to see pitch") : tr("Zoom in to see pitch"));
	}
	else
	{
		if (!m_cache_valid || m_cache.devicePixelRatio() != devicePixelRatioF())
			rebuildCache();
		p.drawImage(0, 0, m_cache);
	}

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
