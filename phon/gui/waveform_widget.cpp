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

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QTimer>
#include <cmath>
#include <algorithm>
#include <phon/gui/waveform_widget.hpp>
#include <phon/gui/selection_edges.hpp>
#include <phon/analysis/voice_quality.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/signal_painter.hpp>

namespace phonometrica {

WaveformWidget::WaveformWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent) :
	QWidget(parent), m_model(model), m_sound(sound), m_channel(channel)
{
	// Cached drawings use theme colours: redraw them when the theme changes.
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		m_cache_valid = false;
		update();
	});

	setMinimumHeight(60);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	// Enable mouse tracking for cursor updates (hover without clicking).
	QWidget::setMouseTracking(true);

	connect(m_model, &TimeModel::viewportChanged, this, &WaveformWidget::onViewportChanged);
	connect(m_model, &TimeModel::selectionChanged, this, &WaveformWidget::onSelectionChanged);
	connect(m_model, &TimeModel::selectionCleared, this, &WaveformWidget::onSelectionCleared);
	connect(m_model, &TimeModel::cursorChanged, this, &WaveformWidget::onCursorChanged);
	connect(m_model, &TimeModel::cursorCleared, this, &WaveformWidget::onCursorCleared);
	connect(m_model, &TimeModel::playbackTimeChanged, this, &WaveformWidget::onPlaybackChanged);
	connect(m_model, &TimeModel::playbackCleared, this, &WaveformWidget::onPlaybackCleared);

	// Debounce for pulse recompute on viewport changes. 120 ms matches
	// PitchWidget / IntensityWidget so the UX feels consistent across
	// overlays. Pulses are recomputed leading-edge (on the first viewport
	// change after stillness) and again trailing-edge (once changes stop).
	m_pulse_debounce_timer = new QTimer(this);
	m_pulse_debounce_timer->setSingleShot(true);
	m_pulse_debounce_timer->setInterval(120);
	connect(m_pulse_debounce_timer, &QTimer::timeout, this, [this]() {
		if (!m_show_pulses) return;
		// Already computed for this viewport (a single step): do not compute them a second time.
		if (m_pulses_valid && m_pulses_start == m_model->windowStart() && m_pulses_end == m_model->windowEnd())
			return;
		m_pulses_valid = false;
		update();
	});
}

void WaveformWidget::setGlobalMagnitude(double value)
{
	m_global_magnitude = value;
	// Only update the active magnitude if we're in global mode.
	if (m_scaling == Scaling::Global)
	{
		m_magnitude = value;
		m_cache_valid = false;
		update();
	}
}

void WaveformWidget::setScaling(Scaling mode)
{
	if (m_scaling == mode)
		return;
	m_scaling = mode;
	if (mode == Scaling::Fixed)
		m_magnitude = 1.0;
	else if (mode == Scaling::Global)
		m_magnitude = m_global_magnitude;
	// Local magnitude is recomputed on every draw.
	m_cache_valid = false;
	update();
}

void WaveformWidget::setMouseTracking(bool enabled)
{
	m_mouse_tracking_enabled = enabled;
}

void WaveformWidget::setTopPlot(bool top)
{
	if (m_is_top != top)
	{
		m_is_top = top;
		update();
	}
}

void WaveformWidget::setShowGlottalPulses(bool show)
{
	if (m_show_pulses == show)
		return;
	m_show_pulses = show;
	// Force a fresh compute when turning on, in case the cache is from
	// a different viewport (or never computed). Turning off clears the
	// flag; we don't bother invalidating the cache because it'll be
	// invalidated next time the user toggles on or scrolls.
	if (show)
		m_pulses_valid = false;
	update();
}

void WaveformWidget::setGlottalPulseParams(double f0_min, double f0_max)
{
	if (m_pulse_f0_min == f0_min && m_pulse_f0_max == f0_max)
		return;
	m_pulse_f0_min = f0_min;
	m_pulse_f0_max = f0_max;
	m_pulses_valid = false;
	if (m_show_pulses)
		update();
}


// ─────────────────────────────────────────────────
//  Coordinate mapping
// ─────────────────────────────────────────────────

double WaveformWidget::timeToX(double t) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	if (dur <= 0) return 0;
	return (t - start) / dur * width();
}

double WaveformWidget::xToTime(double x) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	return start + x / width() * dur;
}

double WaveformWidget::sampleToY(double sample) const
{
	double H = height() / 2.0;
	return H - sample * H / m_magnitude;
}

double WaveformWidget::yToAmplitude(int y) const
{
	double H = height() / 2.0;
	return (H - y) * m_magnitude / H;
}


// ─────────────────────────────────────────────────
//  Cache management
// ─────────────────────────────────────────────────

void WaveformWidget::rebuildCache()
{
	drawWaveformToImage();
	m_cache_valid = true;
}

void WaveformWidget::drawWaveformToImage()
{
	const double dpr = devicePixelRatioF();
	m_cache = QImage(size() * dpr, QImage::Format_RGB32);
	m_cache.setDevicePixelRatio(dpr);
	m_cache.fill(Theme::color(ThemeRole::Lane));
	if (m_cache.isNull())
		return;

	const int w = width();
	const int h = height();

	// Zero-crossing line.
	{
		QPainter p(&m_cache);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(QPen(Theme::color(ThemeRole::Grid), 1));
		p.drawLine(0, h / 2, w, h / 2);
	}

	const double sample_rate = double(m_sound->sample_rate());
	const double sample_count = m_model->windowDuration() * sample_rate; // samples across the widget
	if (w <= 0 || sample_count < 1)
		return;

	// The channel(s) to draw: one of them, or all of them averaged.
	std::vector<std::span<const float>> channels;
	if (m_channel == 0)
	{
		for (int c = 1; c <= m_sound->nchannel(); c++)
			channels.push_back(m_sound->channel_view(c));
	}
	else
	{
		channels.push_back(m_sound->channel_view(m_channel));
	}
	if (channels.empty() || channels[0].empty())
		return;

	// Sample k (0-based) is at time k / sample_rate, so the trace lines up exactly with the time axis.
	const double first_pos = m_model->windowStart() * sample_rate;
	TraceRaster raster;
	raster.reduce(channels, first_pos, sample_count / m_cache.width(), m_cache.width());

	// Local scaling fits the visible window.
	if (m_scaling == Scaling::Local)
		m_magnitude = (raster.peak() > 0) ? raster.peak() : 1.0;

	const QColor wave_color = Theme::color(ThemeRole::Wave);
	raster.draw(m_cache, m_magnitude, dpr, wave_color.rgba()); // a pen of one logical pixel

	// Draw dots for individual samples when very zoomed in.
	if (sample_count < w / 4.0)
	{
		QPainter p(&m_cache);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(QPen(wave_color, 1));
		p.setBrush(wave_color);

		const intptr_t total = intptr_t(channels[0].size());
		auto k0 = std::max<intptr_t>(intptr_t(std::ceil(first_pos)), 0);
		auto k1 = std::min<intptr_t>(intptr_t(std::floor(first_pos + sample_count)), total - 1);
		for (intptr_t k = k0; k <= k1; k++)
		{
			double sample = 0;
			for (auto &ch : channels)
				sample += ch[size_t(k)];
			sample /= double(channels.size());
			double x = (double(k) - first_pos) / sample_count * w;
			p.drawEllipse(QPointF(x, sampleToY(sample)), 1.5, 1.5);
		}
	}
}


// ─────────────────────────────────────────────────
//  Glottal-pulse overlay
// ─────────────────────────────────────────────────

// Above this viewport width, individual pulses blur into a solid stripe
// at typical screen sizes (~150 pulses/sec of voicing → sub-pixel spacing).
// Skipping computation entirely also avoids the multi-second REAPER latency
// at very wide views. Tighten if pulses end up needed on longer spans.
static constexpr double PULSE_MAX_WINDOW_S = 30.0;

void WaveformWidget::computeGlottalPulses()
{
	m_pulses.clear();
	m_pulses_valid = true; // mark valid even on bail-out so we don't retry per-paint

	double t0 = m_model->windowStart();
	double t1 = m_model->windowEnd();
	m_pulses_start = t0;
	m_pulses_end = t1;
	double dur = t1 - t0;
	if (dur <= 0.0 || dur > PULSE_MAX_WINDOW_S) return;

	auto first_sample = m_sound->time_to_frame(t0);
	auto last_sample  = m_sound->time_to_frame(t1);
	if (last_sample - first_sample < 2) return;
	int nchannel = m_sound->nchannel();
	double sr = static_cast<double>(m_sound->sample_rate());
	if (sr <= 0.0) return;

	// Materialise window samples as doubles. REAPER's int16 conversion
	// happens inside the kernel; we just need contiguous doubles.
	intptr_t n = last_sample - first_sample;
	std::vector<double> mono(static_cast<size_t>(n), 0.0);

	if (m_channel == 0)
	{
		std::vector<std::span<const float>> channels;
		channels.reserve(static_cast<size_t>(nchannel));
		for (int c = 1; c <= nchannel; ++c)
			channels.push_back(m_sound->channel_view(c, first_sample, last_sample));

		const double inv_nc = (nchannel > 0) ? 1.0 / nchannel : 1.0;
		for (intptr_t x = 0; x < n; ++x)
		{
			double s = 0.0;
			for (int c = 0; c < nchannel; ++c)
				s += channels[c][x];
			mono[x] = s * inv_nc;
		}
	}
	else
	{
		auto data = m_sound->channel_view(m_channel, first_sample, last_sample);
		for (intptr_t x = 0; x < n; ++x)
			mono[x] = data[x];
	}

	std::vector<double> local_pulses;
	try {
		local_pulses = speech::compute_glottal_pulses(
		    std::span<const double>(mono.data(), mono.size()),
		    sr, m_pulse_f0_min, m_pulse_f0_max);
	}
	catch (const std::exception &) {
		// Pitch tracker / pulse derivation failed on this window. Leave pulses empty.
		return;
	}

	// REAPER returns pulse times relative to the start of its input. Shift
	// to absolute file time so the draw routine can compare against the
	// time model directly.
	m_pulses.reserve(local_pulses.size());
	for (double t : local_pulses)
		m_pulses.push_back(t0 + t);
}

void WaveformWidget::drawGlottalPulses(QPainter &p)
{
	if (m_pulses.empty()) return;

	double t0 = m_model->windowStart();
	double t1 = m_model->windowEnd();
	int h = height();
	int w = width();

	QColor pulse_color = Theme::color(ThemeRole::Pitch);
	pulse_color.setAlphaF(0.55f);
	p.setPen(QPen(pulse_color, 1));
	p.setRenderHint(QPainter::Antialiasing, false); // crisp 1-px verticals

	// Pulses are sorted by construction (REAPER yields chronological times).
	// The viewport check costs nothing relative to compute time and keeps
	// the routine correct if a stale cache straddles a viewport edge.
	for (double t : m_pulses)
	{
		if (t < t0) continue;
		if (t > t1) break;
		double x = timeToX(t);
		if (x >= 0 && x <= w)
			p.drawLine(QPointF(x, 0), QPointF(x, h));
	}
}


// ─────────────────────────────────────────────────
//  Painting
// ─────────────────────────────────────────────────

void WaveformWidget::paintEvent(QPaintEvent *)
{
	// The cache is in device pixels: it also depends on the screen the widget is on.
	if (!m_cache_valid || m_cache.devicePixelRatio() != devicePixelRatioF())
		rebuildCache();

	QPainter p(this);

	// Draw the cached waveform.
	p.drawImage(0, 0, m_cache);

	// Glottal-pulse overlay (between the wave and the cursor/selection overlays
	// so pulses are visible but the selection / cursor / playback still draw
	// on top of them).
	if (m_show_pulses)
	{
		if (!m_pulses_valid)
		{
			computeGlottalPulses();
			m_since_pulses.start();
		}
		drawGlottalPulses(p);
	}

	int w = width();
	int h = height();

	SignalPainter::drawTimeOverlays(p, *m_model, w, h, m_is_top, [this](double t) { return timeToX(t); }, this);
}

void WaveformWidget::resizeEvent(QResizeEvent *)
{
	m_cache_valid = false;
}


// ─────────────────────────────────────────────────
//  Mouse interaction
// ─────────────────────────────────────────────────

void WaveformWidget::mousePressEvent(QMouseEvent *event)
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

void WaveformWidget::mouseMoveEvent(QMouseEvent *event)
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
		// Ctrl held: show a point selection so layers display a candidate anchor.
		m_model->setSelection(t, t);
	}
	else if (m_mouse_tracking_enabled)
	{
		m_model->setCursor(t, this, event->position().y(),
		                   QString::number(yToAmplitude(int(event->position().y())), 'f', 3));
	}

	double amp = yToAmplitude(int(event->position().y()));
	emit yValueDescription(tr("Amplitude \u2248 %1").arg(amp, 0, 'f', 3));
}

void WaveformWidget::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && m_dragging)
	{
		m_dragging = false;
		m_dragging_edge = false;
		// If the drag distance is tiny, treat it as a point selection (click).
		double t = xToTime(event->position().x());
		t = std::clamp(t, 0.0, m_model->duration());
		if (std::abs(t - m_drag_start_time) < 0.001)
			m_model->setSelection(m_drag_start_time, m_drag_start_time);
		else
			m_model->setSelection(m_drag_start_time, t);
	}
}

void WaveformWidget::wheelEvent(QWheelEvent *event)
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

void WaveformWidget::leaveEvent(QEvent *)
{
	if (m_mouse_tracking_enabled)
		m_model->clearCursor();
	emit yValueDescription({});
}


// ─────────────────────────────────────────────────
//  Model signal handlers
// ─────────────────────────────────────────────────

void WaveformWidget::onViewportChanged(double, double)
{
	m_cache_valid = false;

	// Pulse cache also follows the viewport. Use the same leading-edge
	// throttle pattern as PitchWidget: invalidate immediately on the
	// first change after stillness, coalesce rapid subsequent changes
	// (scrolling, zooming), and recompute once more 120 ms after the
	// last change so the final position is correct.
	if (m_show_pulses)
	{
		// As in PitchWidget: a change right after a computation waits for the view to settle.
		const bool just_computed = m_since_pulses.isValid()
		                           && m_since_pulses.elapsed() < m_pulse_debounce_timer->interval();
		if (!m_pulse_debounce_timer->isActive() && !just_computed)
			m_pulses_valid = false;
		m_pulse_debounce_timer->start();
	}
	update();
}

void WaveformWidget::onSelectionChanged(double, double)
{
	update(); // Repaint overlays only (cache still valid).
}

void WaveformWidget::onSelectionCleared()
{
	update();
}

void WaveformWidget::onCursorChanged(double)
{
	update();
}

void WaveformWidget::onCursorCleared()
{
	update();
}

void WaveformWidget::onPlaybackChanged(double)
{
	update();
}

void WaveformWidget::onPlaybackCleared()
{
	update();
}

} // namespace phonometrica
