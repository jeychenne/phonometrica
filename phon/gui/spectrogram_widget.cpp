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
#include <cstring>
#include <limits>
#include <algorithm>
#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>
#include <memory>
#include <phon/gui/spectrogram_widget.hpp>
#include <phon/gui/selection_edges.hpp>
#include <phon/gui/background_task.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/signal_painter.hpp>

namespace phonometrica {

SpectrogramWidget::SpectrogramWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent) :
	QWidget(parent), m_model(model), m_sound(sound), m_channel(channel)
{
	// Cached drawings use theme colours: redraw them when the theme changes.
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		m_cache_valid = false;
		update();
	});

	setMinimumHeight(60);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	// Enable mouse tracking for cursor updates.
	QWidget::setMouseTracking(true);

	try {
		readSettings();
	}
	catch (std::exception &) {
		Settings::reset_spectrogram();
		Settings::reset_formants();
		readSettings();
	}

	connect(m_model, &TimeModel::viewportChanged, this, &SpectrogramWidget::onViewportChanged);
	connect(m_model, &TimeModel::selectionChanged, this, &SpectrogramWidget::onSelectionChanged);
	connect(m_model, &TimeModel::selectionCleared, this, &SpectrogramWidget::onSelectionCleared);
	connect(m_model, &TimeModel::cursorChanged, this, &SpectrogramWidget::onCursorChanged);
	connect(m_model, &TimeModel::cursorCleared, this, &SpectrogramWidget::onCursorCleared);
	connect(m_model, &TimeModel::playbackTimeChanged, this, &SpectrogramWidget::onPlaybackChanged);
	connect(m_model, &TimeModel::playbackCleared, this, &SpectrogramWidget::onPlaybackCleared);

	// Formant tracks are estimated on a worker thread: see updateFormants().
	m_formant_task = new BackgroundTask(this);

	// So is the pitch contour of the pitch overlay (see PitchContour). When a contour arrives, repainting shows it,
	// and asks for the next one if the view has moved in the meantime.
	m_pitch = new PitchContour(m_model, m_sound, m_channel, this);
	connect(m_pitch, &PitchContour::changed, this, [this]() {
		if (m_show_pitch)
		{
			m_display_dirty = true;
			update();
		}
	});
	try {
		readPitchSettings();
	}
	catch (std::exception &) {
		Settings::reset_pitch_tracking();
		readPitchSettings();
	}

	// Debounce timer: coalesces rapid viewport changes (zoom, scroll, arrow keys)
	// so the expensive spectrogram FFT computation runs only once after a quiet period.
	m_debounce_timer = new QTimer(this);
	m_debounce_timer->setSingleShot(true);
	m_debounce_timer->setInterval(120); // ms
	connect(m_debounce_timer, &QTimer::timeout, this, &SpectrogramWidget::onDebounceFired);
}

SpectrogramWidget::~SpectrogramWidget()
{
	// The worker reads the sound, which this widget keeps alive: do not let go of it while it is still at work.
	m_formant_task->wait();
}

void SpectrogramWidget::readSettings()
{
	m_params = SpectrogramParams::from_settings(double(m_sound->sample_rate()) / 2);
	m_max_freq = m_params.max_freq;
	m_dynamic_range = m_params.dynamic_range;

	m_cache_valid = false;
	m_cache_start = -1; // settings changed — no incremental pan possible
	readFormantSettings();
}

void SpectrogramWidget::readFormantSettings()
{
	auto params = FormantTrackingParams::from_settings();
	m_nformant = params.nformant;
	m_formant_window_length = params.window_length;
	m_lpc_order = params.lpc_order;
	m_formant_max_freq = params.max_freq;
	m_formant_time_step = params.time_step;

	clearFormants(); // frames estimated with other settings cannot be kept
	m_formants_valid = false;
}

void SpectrogramWidget::setShowFormants(bool show)
{
	m_show_formants = show;
	m_formants_valid = false;
	m_display_dirty = true;
	if (!m_show_formants && !m_show_pitch)
		m_display = QImage();
	update();
}

void SpectrogramWidget::readPitchSettings()
{
	m_pitch->readSettings();
	m_display_dirty = true;
}

void SpectrogramWidget::setShowPitch(bool show)
{
	if (m_show_pitch == show)
		return;
	m_show_pitch = show;
	m_display_dirty = true;
	if (!m_show_formants && !m_show_pitch)
		m_display = QImage();
	update();
}

double SpectrogramWidget::minPitch() const
{
	return m_pitch->minPitch();
}

double SpectrogramWidget::maxPitch() const
{
	return m_pitch->maxPitch();
}

PitchContour::Range SpectrogramWidget::pitchRange() const
{
	return m_pitch->viewRange(width());
}

void SpectrogramWidget::setMouseTracking(bool enabled)
{
	m_mouse_tracking_enabled = enabled;
}

void SpectrogramWidget::setTopPlot(bool top)
{
	if (m_is_top != top)
	{
		m_is_top = top;
		update();
	}
}


// ─────────────────────────────────────────────────
//  Coordinate mapping (in logical pixels)
// ─────────────────────────────────────────────────

double SpectrogramWidget::timeToX(double t) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	if (dur <= 0) return 0;
	return (t - start) / dur * width();
}

double SpectrogramWidget::xToTime(double x) const
{
	auto start = m_model->windowStart();
	auto dur = m_model->windowDuration();
	return start + x / width() * dur;
}

double SpectrogramWidget::yPosToHertz(int y) const
{
	auto h = height();
	return (m_max_freq * (h - y)) / h;
}

double SpectrogramWidget::hertzToY(double hz) const
{
	auto h = double(height());
	return h - (hz * h / m_max_freq);
}

double SpectrogramWidget::yPosToPitch(int y) const
{
	// The scale of PitchContour::draw(): the minimum pitch at the bottom, the maximum at the top.
	auto h = double(height());
	return (maxPitch() - minPitch()) * (h - y) / h + minPitch();
}


// ─────────────────────────────────────────────────
//  Spectrogram computation (in logical pixels)
// ─────────────────────────────────────────────────

Matrix<double> SpectrogramWidget::computeSpectrogram(int w, int h, double window_start, double window_duration,
                                                    double &out_min_dB, double &out_max_dB)
{
	return m_kernel.compute(*m_sound, m_channel, m_params, w, h, window_start, window_duration, out_min_dB, out_max_dB);
}


// ─────────────────────────────────────────────────
//  Cache management
// ─────────────────────────────────────────────────

QImage SpectrogramWidget::rasterToImage(const Matrix<double> &raster,
                                        double min_dB, double max_dB, int dynamic_range,
                                        int target_w, int target_h)
{
	if (raster.rows() <= 0 || raster.cols() <= 0 || min_dB >= max_dB)
	{
		QImage img(target_w, target_h, QImage::Format_RGB32);
		img.fill(Theme::color(ThemeRole::Lane));
		return img;
	}

	// Built at raster resolution; Qt scales it to the target (physical) resolution. FastTransformation =
	// nearest-neighbour, which is appropriate for spectrograms.
	QImage small = spectrogramImage(raster, min_dB, max_dB, dynamic_range,
	                                colormapTable(Theme::spectrogramColormap()));
	if (small.width() == target_w && small.height() == target_h)
		return small;

	return small.scaled(target_w, target_h, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

bool SpectrogramWidget::tryIncrementalPan()
{
	if (m_cache.isNull() || m_cache_start < 0)
		return false;

	double new_start = m_model->windowStart();
	double new_end = m_model->windowEnd();
	double new_dur = new_end - new_start;
	double old_dur = m_cache_end - m_cache_start;
	int lw = width();
	int lh = height();

	// Must be same zoom level and same widget size.
	if (std::abs(new_dur - old_dur) > 1e-9 || lw != m_cache_lw || lh != m_cache_lh)
		return false;

	double shift_time = new_start - m_cache_start;
	if (std::abs(shift_time) < 1e-9)
		return true; // no actual shift

	int shift_px = int(round(shift_time / new_dur * lw));
	if (shift_px == 0)
		return true; // sub-pixel shift — existing cache is close enough
	if (std::abs(shift_px) >= lw)
		return false; // full shift — fall back to full recompute

	const double dpr = devicePixelRatioF();
	int pw = m_cache.width();
	int ph = m_cache.height();
	int phys_shift = int(round(shift_px * dpr));

	if (std::abs(phys_shift) >= pw)
		return false;

	// Shift the existing image: copy the reusable portion.
	QImage shifted(pw, ph, QImage::Format_RGB32);
	shifted.setDevicePixelRatio(dpr);
	shifted.fill(colormapTable(Theme::spectrogramColormap())[0]);

	if (phys_shift > 0)
	{
		// Window moved right → keep the right part of the old image on the left.
		int copy_width = pw - phys_shift;
		for (int y = 0; y < ph; y++)
		{
			auto *src = reinterpret_cast<const QRgb *>(m_cache.constScanLine(y));
			auto *dst = reinterpret_cast<QRgb *>(shifted.scanLine(y));
			memcpy(dst, src + phys_shift, copy_width * sizeof(QRgb));
		}
	}
	else
	{
		int abs_shift = -phys_shift;
		int copy_width = pw - abs_shift;
		for (int y = 0; y < ph; y++)
		{
			auto *src = reinterpret_cast<const QRgb *>(m_cache.constScanLine(y));
			auto *dst = reinterpret_cast<QRgb *>(shifted.scanLine(y));
			memcpy(dst + abs_shift, src, copy_width * sizeof(QRgb));
		}
	}

	m_cache = std::move(shifted);

	// Compute just the exposed strip.
	int strip_lw = std::abs(shift_px);
	int strip_phys_x;
	int strip_phys_w;
	double strip_start;

	if (shift_px > 0)
	{
		// New content on the right.
		strip_phys_x = pw - phys_shift;
		strip_phys_w = phys_shift;
		strip_start = new_start + double(lw - strip_lw) / lw * new_dur;
	}
	else
	{
		// New content on the left.
		strip_phys_x = 0;
		strip_phys_w = -phys_shift;
		strip_start = new_start;
	}

	// Cap strip columns to avoid excessive FFTs on very wide displays.
	int strip_cols = std::min(strip_lw, MAX_SPECTROGRAM_COLUMNS);
	double strip_dur = double(strip_lw) / lw * new_dur;
	double strip_min, strip_max;
	auto strip_raster = computeSpectrogram(strip_cols, lh, strip_start, strip_dur,
	                                       strip_min, strip_max);

	if (strip_raster.rows() == 0 || strip_raster.cols() == 0)
		return false;

	// Build a scaled strip image at physical pixel resolution.
	auto strip_img = rasterToImage(strip_raster, m_cache_min_dB, m_cache_max_dB,
	                               m_dynamic_range, strip_phys_w, ph);

	// Blit strip_img directly into m_cache using raw pixel copies.
	// We cannot use QPainter here because m_cache has its devicePixelRatio set,
	// which causes QPainter to interpret positions as logical coordinates
	// (multiplied by DPR), misplacing the strip on HiDPI displays.
	for (int y = 0; y < ph; y++)
	{
		auto *src = reinterpret_cast<const QRgb *>(strip_img.constScanLine(y));
		auto *dst = reinterpret_cast<QRgb *>(m_cache.scanLine(y));
		memcpy(dst + strip_phys_x, src, strip_phys_w * sizeof(QRgb));
	}

	// Update cached viewport. The strip was normalized with the levels of the previous image: the cache is usable
	// but no longer what a full computation would give.
	m_cache_start = new_start;
	m_cache_end = new_end;
	m_cache_valid = true;
	m_cache_clean = false;
	m_display_dirty = true;

	return true;
}

void SpectrogramWidget::rebuildCache()
{
	const double dpr = devicePixelRatioF();
	const int lw = width();              // logical pixel width
	const int lh = height();             // logical pixel height
	const int pw = int(lw * dpr);        // physical pixel width
	const int ph = int(lh * dpr);        // physical pixel height

	// A full rebuild is normalized as a whole, and the composed image must follow.
	m_cache_clean = true;
	m_display_dirty = true;

	if (pw <= 0 || ph <= 0) {
		m_cache = QImage();
		m_cache_valid = true;
		return;
	}

	double win_start = m_model->windowStart();
	double win_dur = m_model->windowDuration();

	// Cap the number of FFT columns — spectrograms don't benefit from
	// more than ~1200 columns regardless of display width.
	int raster_w = std::min(lw, MAX_SPECTROGRAM_COLUMNS);
	double min_dB, max_dB;

	auto raster = computeSpectrogram(raster_w, lh, win_start, win_dur, min_dB, max_dB);

	if (raster.rows() == 0 || raster.cols() == 0) {
		m_cache = QImage(pw, ph, QImage::Format_RGB32);
		m_cache.setDevicePixelRatio(dpr);
		m_cache.fill(Theme::color(ThemeRole::Lane));
		m_cache_valid = true;
		return;
	}

	// Build the image at raster resolution and let Qt scale to physical size.
	m_cache = rasterToImage(raster, min_dB, max_dB, m_dynamic_range, pw, ph);
	m_cache.setDevicePixelRatio(dpr);

	// Store the viewport and normalization for incremental pan.
	min_dB = (std::max)(min_dB, max_dB - m_dynamic_range);
	m_cache_start = win_start;
	m_cache_end = win_start + win_dur;
	m_cache_lw = lw;
	m_cache_lh = lh;
	m_cache_min_dB = min_dB;
	m_cache_max_dB = max_dB;
	m_cache_valid = true;
}


// ─────────────────────────────────────────────────
//  Formant estimation
// ─────────────────────────────────────────────────

void SpectrogramWidget::clearFormants()
{
	m_formant_freqs.clear();
	m_formant_first = 0;
	m_formant_count = 0;
	m_formant_step = 0;
	m_formant_generation++; // an analysis in progress was for frames we no longer want
	m_display_dirty = true;
}

namespace {

// What a formant analysis needs, copied for the worker thread (which must not read the widget).
struct FormantParams
{
	Sound *sound = nullptr;
	int channel = 0;
	int nformant = 0;
	double max_freq = 0;
	double window_length = 0;
	int lpc_order = 0;
	double step = 0;
};

// Formant frequencies of frames k0 to k1 of the time grid (frame k is at k * step): nformant values per frame, NaN
// where there is none. Runs on a worker thread.
std::vector<float> computeFormantFrames(const FormantParams &p, intptr_t k0, intptr_t k1)
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	std::vector<float> result(size_t(k1 - k0 + 1) * size_t(p.nformant), nan);

	std::vector<double> times;
	times.reserve(size_t(k1 - k0 + 1));
	for (intptr_t k = k0; k <= k1; k++)
		times.push_back(double(k) * p.step);

	auto store = [&](size_t i, const std::vector<std::pair<double, double>> &frame) {
		for (size_t j = 0; j < frame.size() && j < size_t(p.nformant); j++)
		{
			double f = frame[j].first;
			if (std::isfinite(f))
				result[i * size_t(p.nformant) + j] = float(f);
		}
	};

	// What one frame reads from the sound (analysis window plus the resampler's margins).
	const double frame_span = 2 * p.window_length + 0.02;

	if (p.step <= 2 * frame_span)
	{
		// Frames overlap or nearly so: one call for the whole run, so that the signal between the first and the last
		// frame is resampled once rather than once per frame.
		auto frames = p.sound->get_formant_frames(p.channel, times, p.max_freq, p.window_length, p.lpc_order);
		for (size_t i = 0; i < frames.size(); i++)
			store(i, frames[i]);
	}
	else
	{
		// Zoomed out, frames are far apart: resampling everything between them would cost more than it saves.
		std::vector<double> one(1);
		for (size_t i = 0; i < times.size(); i++)
		{
			one[0] = times[i];
			auto frames = p.sound->get_formant_frames(p.channel, one, p.max_freq, p.window_length, p.lpc_order);
			if (!frames.empty())
				store(i, frames[0]);
		}
	}

	return result;
}

} // anonymous namespace

void SpectrogramWidget::updateFormants()
{
	const double window_duration = m_model->windowDuration();
	const int w = width();
	if (w <= 0 || m_nformant <= 0 || !(m_formant_time_step > 0))
	{
		clearFormants();
		m_formants_valid = true;
		return;
	}

	// Frames lie on a grid anchored at time 0, so that they stay put (and can be kept) when the view scrolls. The
	// step is the configured one, doubled until there is at most one frame per pixel: estimating formants is
	// expensive, and doubling (rather than following the window's duration) keeps the grid stable while zooming.
	double step = m_formant_time_step;
	while (step < window_duration / w)
		step *= 2;

	// Frames in the window whose analysis window lies inside the file.
	const double half_window = m_formant_window_length; // the Gaussian window spans twice the nominal length
	auto k0 = intptr_t(std::ceil(std::max(m_model->windowStart(), half_window) / step));
	auto k1 = intptr_t(std::floor(std::min(m_model->windowEnd(), m_sound->duration() - half_window) / step));

	// At least 2 measurements per window.
	if (window_duration <= 2 * step || k1 < k0)
	{
		clearFormants();
		m_formants_valid = true;
		return;
	}

	// Frames are estimated on a worker thread, one analysis at a time. While one is in progress the cache is left
	// alone: it is updated when the analysis returns, and we come back here to see what the view needs by then.
	if (m_formant_task->busy())
		return;

	if (step != m_formant_step)
	{
		clearFormants();
		m_formant_step = step;
	}

	// Only keep the frames still in view.
	const size_t nf = size_t(m_nformant);
	if (m_formant_count > 0)
	{
		const intptr_t c0 = m_formant_first, c1 = m_formant_first + m_formant_count - 1;
		const intptr_t keep0 = std::max(k0, c0), keep1 = std::min(k1, c1);
		if (keep1 < keep0)
		{
			m_formant_freqs.clear();
			m_formant_count = 0;
		}
		else if (keep0 != c0 || keep1 != c1)
		{
			m_formant_freqs.erase(m_formant_freqs.begin() + (keep1 - c0 + 1) * intptr_t(nf), m_formant_freqs.end());
			m_formant_freqs.erase(m_formant_freqs.begin(), m_formant_freqs.begin() + (keep0 - c0) * intptr_t(nf));
			m_formant_first = keep0;
			m_formant_count = keep1 - keep0 + 1;
		}
	}

	// What is missing: the frames that scrolled in on either side, or all of them.
	struct Job
	{
		FormantParams params;
		quint64 generation = 0;
		intptr_t left0 = 0, left1 = -1;   // frames to estimate before the cached ones (none if left1 < left0)
		intptr_t right0 = 0, right1 = -1; // and after them
		std::vector<float> left, right;
	};
	auto job = std::make_shared<Job>();

	if (m_formant_count == 0)
	{
		m_formant_first = k0;
		job->right0 = k0;
		job->right1 = k1;
	}
	else
	{
		const intptr_t c0 = m_formant_first, c1 = m_formant_first + m_formant_count - 1;
		if (k0 < c0)
		{
			job->left0 = k0;
			job->left1 = c0 - 1;
		}
		if (k1 > c1)
		{
			job->right0 = c1 + 1;
			job->right1 = k1;
		}
	}

	if (job->left1 < job->left0 && job->right1 < job->right0)
	{
		// The cache covers the view.
		m_formants_valid = true;
		return;
	}

	job->generation = m_formant_generation;
	job->params.sound = m_sound.get(); // only read, and kept alive by this widget (see the destructor)
	job->params.channel = m_channel;
	job->params.nformant = m_nformant;
	job->params.max_freq = m_formant_max_freq;
	job->params.window_length = m_formant_window_length;
	job->params.lpc_order = m_lpc_order;
	job->params.step = step;

	m_formant_task->run([job]() {
		// A run that cannot be analysed stays empty (no formants) rather than being asked for again and again.
		const float nan = std::numeric_limits<float>::quiet_NaN();
		auto estimate = [&](intptr_t k0, intptr_t k1, std::vector<float> &out) {
			if (k1 < k0)
				return;
			try
			{
				out = computeFormantFrames(job->params, k0, k1);
			}
			catch (...)
			{
				out.assign(size_t(k1 - k0 + 1) * size_t(job->params.nformant), nan);
			}
		};
		estimate(job->left0, job->left1, job->left);
		estimate(job->right0, job->right1, job->right);
	}, [this, job]() {
		// Back on the GUI thread. The cache is as we left it, unless it was cleared in the meantime (other settings,
		// another step): the frames are then of no use.
		if (job->generation == m_formant_generation)
		{
			if (!job->left.empty())
			{
				m_formant_freqs.insert(m_formant_freqs.begin(), job->left.begin(), job->left.end());
				m_formant_first = job->left0;
				m_formant_count += job->left1 - job->left0 + 1;
			}
			if (!job->right.empty())
			{
				m_formant_freqs.insert(m_formant_freqs.end(), job->right.begin(), job->right.end());
				m_formant_count += job->right1 - job->right0 + 1;
			}
			m_display_dirty = true;
		}
		// Show them, and see whether the view has moved on in the meantime.
		m_formants_valid = false;
		update();
	});
}

void SpectrogramWidget::composeDisplay()
{
	// The spectrogram with the overlays on top, composed once per change rather than on every paint: a paint (e.g.
	// while the selection is dragged) is then a single blit, however many dots there are.
	m_display = m_cache.copy();
	m_display.setDevicePixelRatio(m_cache.devicePixelRatio());
	m_display_dirty = false;
	if (m_display.isNull())
		return;

	const double dpr = m_display.devicePixelRatio();

	if (m_show_pitch && m_pitch->viewRange(width()) == PitchContour::Range::Ok)
	{
		// The same line as in the pitch track, with a border in the colour of the plots' background so that it
		// stands out on dark and light parts of the spectrogram alike.
		QColor halo = Theme::color(ThemeRole::Lane);
		halo.setAlpha(200);
		m_pitch->draw(m_display, 2.25 * dpr, Theme::color(ThemeRole::Pitch).rgba(), 4.75 * dpr, halo.rgba());
	}

	if (!m_show_formants || m_formant_count == 0)
		return;

	// Odd and even formants in two shades (F1, F3... and F2, F4...), so that a track which jumps to a neighbouring
	// formant is easy to spot.
	std::vector<QPointF> centres[2];
	centres[0].reserve(m_formant_freqs.size() / 2 + 1);
	centres[1].reserve(m_formant_freqs.size() / 2 + 1);

	for (intptr_t i = 0; i < m_formant_count; i++)
	{
		double x = timeToX(double(m_formant_first + i) * m_formant_step) * dpr;

		for (int j = 0; j < m_nformant; j++)
		{
			double f = m_formant_freqs[size_t(i) * size_t(m_nformant) + size_t(j)];
			if (std::isnan(f)) continue;
			if (f > m_max_freq) continue; // outside visible range

			centres[j % 2].emplace_back(x, hertzToY(f) * dpr);
		}
	}

	SignalPainter::stampDots(m_display, centres[0], 1.75 * dpr, Theme::color(ThemeRole::Formant).rgba());
	SignalPainter::stampDots(m_display, centres[1], 1.75 * dpr, Theme::color(ThemeRole::FormantAlt).rgba());
}


// ─────────────────────────────────────────────────
//  Painting
// ─────────────────────────────────────────────────

void SpectrogramWidget::paintEvent(QPaintEvent *)
{
	if (!m_cache_valid)
		rebuildCache();

	QPainter p(this);

	// Draw the cached spectrogram image, with the formant tracks and the pitch contour if they are shown.
	// Because the image has its devicePixelRatio set, Qt handles the
	// physical-to-logical mapping automatically.
	if ((m_show_formants || m_show_pitch) && !m_cache.isNull())
	{
		if (m_show_formants && !m_formants_valid)
			updateFormants();
		// Make sure the pitch contour of this view is on its way. This only hands work to another thread.
		if (m_show_pitch)
			m_pitch->request(width());
		if (m_display_dirty)
			composeDisplay();
		p.drawImage(0, 0, m_display);
	}
	else if (!m_cache.isNull())
	{
		p.drawImage(0, 0, m_cache);
	}

	int w = width();
	int h = height();

	SignalPainter::drawTimeOverlays(p, *m_model, w, h, m_is_top, [this](double t) { return timeToX(t); }, this);

	// The Y axis, on the left, gives the frequency under the tracked pointer. The pitch contour has another scale:
	// its value there is given at the other end of the line, in the colour of the contour.
	if (m_show_pitch && m_model->hasCursor() && m_model->cursorLane() == this
	    && pitchRange() == PitchContour::Range::Ok)
	{
		const double ch = SignalPainter::chipHeight();
		const double y = std::clamp(m_model->cursorY() - ch / 2, 2.0, std::max(2.0, h - ch - 2));
		SignalPainter::drawChip(p, w, y, w, tr("%1 Hz").arg(yPosToPitch(int(m_model->cursorY())), 0, 'f', 1),
		                        Theme::color(ThemeRole::Pitch));
	}
}

void SpectrogramWidget::resizeEvent(QResizeEvent *)
{
	m_cache_valid = false;
	m_cache_start = -1; // dimensions changed — no incremental pan possible
	m_formants_valid = false;
}

void SpectrogramWidget::showEvent(QShowEvent *)
{
	// The viewport may have changed while we were hidden (onViewportChanged
	// is skipped for hidden widgets). Force a full rebuild on the next paint.
	m_cache_valid = false;
	m_cache_start = -1;
	m_formants_valid = false;
}


// ─────────────────────────────────────────────────
//  Mouse interaction
// ─────────────────────────────────────────────────

void SpectrogramWidget::mousePressEvent(QMouseEvent *event)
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

void SpectrogramWidget::mouseMoveEvent(QMouseEvent *event)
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
		                   tr("%1 Hz").arg(int(yPosToHertz(int(event->position().y())))));
	}

	double hz = yPosToHertz(int(event->position().y()));
	QString text = tr("Frequency \u2248 %1 Hz").arg(int(hz));
	// The pitch contour has its own scale.
	if (m_show_pitch && pitchRange() == PitchContour::Range::Ok)
		text += QStringLiteral(" \u00b7 ") + tr("Pitch \u2248 %1 Hz").arg(yPosToPitch(int(event->position().y())), 0, 'f', 1);
	emit yValueDescription(text);
}

void SpectrogramWidget::mouseReleaseEvent(QMouseEvent *event)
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

void SpectrogramWidget::wheelEvent(QWheelEvent *event)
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

void SpectrogramWidget::leaveEvent(QEvent *)
{
	if (m_mouse_tracking_enabled)
		m_model->clearCursor();
	emit yValueDescription({});
}


// ─────────────────────────────────────────────────
//  Model signal handlers
// ─────────────────────────────────────────────────

void SpectrogramWidget::onViewportChanged(double, double)
{
	// Skip all work when the widget is hidden — no point computing FFTs
	// that will never be painted. showEvent() invalidates the cache when
	// the widget becomes visible again.
	if (isHidden())
		return;

	m_formants_valid = false;

	// Try the cheap incremental pan first (shift image + compute only the new strip).
	if (tryIncrementalPan())
	{
		// Success — cache is updated. Start the debounce timer for a clean
		// full recompute (to fix normalization seams).
		m_debounce_timer->start();
		update();
		return;
	}

	// Incremental pan failed (zoom change, large shift, first paint, etc.).
	// Always invalidate so paintEvent does a full rebuild — showing a stale
	// spectrogram from a different viewport is worse than a brief lag.
	m_cache_valid = false;
	m_debounce_timer->start();
	update();
}

void SpectrogramWidget::onDebounceFired()
{
	// Once the view has settled, replace an image patched by incremental pans with a clean one (this fixes the
	// normalization seams between strips). An image that already comes from a full computation of the current
	// viewport is left alone: computing it again would only freeze the interface a second time. Formants follow
	// the viewport on their own (see updateFormants), so they need nothing here.
	if (m_cache_valid && m_cache_clean)
		return;
	m_cache_valid = false;
	update();
}

void SpectrogramWidget::onSelectionChanged(double, double)
{
	update(); // Repaint overlays only.
}

void SpectrogramWidget::onSelectionCleared()
{
	update();
}

void SpectrogramWidget::onCursorChanged(double)
{
	update();
}

void SpectrogramWidget::onCursorCleared()
{
	update();
}

void SpectrogramWidget::onPlaybackChanged(double)
{
	update();
}

void SpectrogramWidget::onPlaybackCleared()
{
	update();
}

} // namespace phonometrica
