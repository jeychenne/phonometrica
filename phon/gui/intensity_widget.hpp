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
 * Purpose: Widget to display an intensity track for a single channel (or channel average) of a sound file.            *
 *          Observes TimeModel for viewport, selection, cursor and playback state.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_INTENSITY_WIDGET_HPP
#define PHONOMETRICA_INTENSITY_WIDGET_HPP

#include <vector>
#include <QWidget>
#include <QPixmap>
#include <QElapsedTimer>
#include <QTimer>
#include <phon/application/sound.hpp>
#include <phon/gui/time_model.hpp>

namespace phonometrica {

class IntensityWidget : public QWidget
{
	Q_OBJECT

public:

	// channel: 1..nchannel for a specific channel, 0 for average of all channels.
	IntensityWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent = nullptr);

	// 0 = average of all channels, otherwise the 1-based channel number.
	int channel() const { return m_channel; }

	void setMouseTracking(bool enabled);

	// When true, this widget draws the cursor time label.
	void setTopPlot(bool top);

	double minIntensity() const { return m_min_dB; }
	double maxIntensity() const { return m_max_dB; }

	void readSettings();

protected:

	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void leaveEvent(QEvent *event) override;

signals:

	void yValueDescription(const QString &text);

	void anchorRequested(double time);

private slots:

	void onViewportChanged(double start, double end);
	void onSelectionChanged(double t1, double t2);
	void onSelectionCleared();
	void onCursorChanged(double time);
	void onCursorCleared();
	void onPlaybackChanged(double time);
	void onPlaybackCleared();

	// Called when the debounce timer fires after a viewport change.
	void onDebounceFired();

private:

	void rebuildCache();

	// Compute intensity values for the current viewport.
	// Contour of the visible window; empty values when the view is too short or too long to draw it.
	Sound::IntensityContour computeIntensity();
	// Time step actually used: the setting, or 0.8 / minimum pitch when it is 0 (automatic).
	double effectiveTimeStep() const;

	// Map between time/intensity and pixel coordinates.
	double timeToX(double t) const;
	double xToTime(double x) const;
	double intensityToY(double dB) const;
	double yToIntensity(int y) const;

	TimeModel *m_model;
	Handle<Sound> m_sound;
	int m_channel; // 0 = average, 1..N = specific channel

	// Cached pixmap of the intensity curve (no overlays).
	QPixmap m_cache;
	bool m_cache_valid = false;

	// Viewport the cache was drawn for, and whether it holds a curve (rather than a message).
	double m_cache_start = -1;
	double m_cache_end = -1;
	bool m_cache_has_curve = false;
	bool cacheMatchesViewport() const;
	// Time since the cache was last rebuilt (see onViewportChanged).
	QElapsedTimer m_since_compute;

	// Debounce timer: coalesces rapid viewport changes.
	QTimer *m_debounce_timer = nullptr;

	// Intensity settings.
	double m_min_dB = 50;
	double m_max_dB = 100;
	double m_min_pitch = 75;   // Hz; sets the analysis window (6.4 / min pitch)
	double m_time_step = 0;    // s; 0 = automatic (0.8 / min pitch)

	// Dragging state for selection.
	bool m_dragging = false;
	double m_drag_start_time = -1;

	bool m_mouse_tracking_enabled = false;
	bool m_is_top = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_INTENSITY_WIDGET_HPP
