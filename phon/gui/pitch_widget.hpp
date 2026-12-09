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
 * Purpose: Widget to display a pitch track for a single channel (or channel average) of a sound file.                 *
 *          Observes TimeModel for viewport, selection, cursor and playback state.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PITCH_WIDGET_HPP
#define PHONOMETRICA_PITCH_WIDGET_HPP

#include <vector>
#include <QWidget>
#include <QImage>
#include <phon/application/sound.hpp>
#include <phon/gui/pitch_contour.hpp>
#include <phon/gui/time_model.hpp>

namespace phonometrica {

class PitchWidget : public QWidget
{
	Q_OBJECT

public:

	// channel: 1..nchannel for a specific channel, 0 for average of all channels.
	PitchWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent = nullptr);

	// 0 = average of all channels, otherwise the 1-based channel number.
	int channel() const { return m_channel; }

	void setMouseTracking(bool enabled);

	// When true, this widget draws the cursor time label.
	void setTopPlot(bool top);

	double minPitch() const { return m_contour->minPitch(); }
	double maxPitch() const { return m_contour->maxPitch(); }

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

private:

	// Draw the contour into m_cache.
	void rebuildCache();

	// Map between time/pitch and pixel coordinates.
	double timeToX(double t) const;
	double xToTime(double x) const;
	double pitchToY(double hz) const;
	double yToPitch(int y) const;

	TimeModel *m_model;
	Handle<Sound> m_sound;
	int m_channel; // 0 = average, 1..N = specific channel

	// The pitch over the visible window, computed off the GUI thread.
	PitchContour *m_contour = nullptr;

	// The contour drawn for the current viewport, in device pixels (no overlays).
	QImage m_cache;
	bool m_cache_valid = false;

	// Dragging state for selection.
	bool m_dragging = false;
	double m_drag_start_time = -1;
	// The drag moves an edge of the existing selection (anchored at the other edge).
	bool m_dragging_edge = false;

	bool m_mouse_tracking_enabled = false;
	bool m_is_top = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PITCH_WIDGET_HPP
