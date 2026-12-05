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
#include <phon/analysis/signal_processing.hpp>
#include <phon/gui/time_model.hpp>

namespace phonometrica {

class PitchWidget : public QWidget
{
	Q_OBJECT

public:

	// channel: 1..nchannel for a specific channel, 0 for average of all channels.
	PitchWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent = nullptr);

	~PitchWidget() override;

	// 0 = average of all channels, otherwise the 1-based channel number.
	int channel() const { return m_channel; }

	void setMouseTracking(bool enabled);

	// When true, this widget draws the cursor time label.
	void setTopPlot(bool top);

	double minPitch() const { return m_min_pitch; }
	double maxPitch() const { return m_max_pitch; }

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

	// Whether the visible window is of a size at which the pitch can be shown.
	enum class Range { Ok, TooShort, TooLong };
	Range viewRange() const;

	// The pitch over a viewport, as computed on a worker thread (or the reason why it could not be).
	struct Contour
	{
		bool valid = false;
		double start = -1, end = -1;  // viewport it was computed for
		quint64 generation = 0;        // settings it was computed with (see m_settings_generation)
		double first_time = 0;         // time of values[0]
		double time_step = 0;
		std::vector<double> values;
		QString error;
	};

	// Ask for the contour of the current view, unless we have it or it is already on its way.
	void requestContour();

	// Draw m_contour into m_cache.
	void rebuildCache();

	// Map between time/pitch and pixel coordinates.
	double timeToX(double t) const;
	double xToTime(double x) const;
	double pitchToY(double hz) const;
	double yToPitch(int y) const;

	TimeModel *m_model;
	Handle<Sound> m_sound;
	int m_channel; // 0 = average, 1..N = specific channel

	// The last contour that was computed; it may be for a previous viewport while the next one is on its way.
	Contour m_contour;

	// Runs the computation off the GUI thread.
	class BackgroundTask *m_task = nullptr;

	// Bumped whenever the settings change: results from an earlier generation are discarded.
	quint64 m_settings_generation = 0;

	// The latest request handed to m_task.
	double m_requested_start = -1;
	double m_requested_end = -1;
	quint64 m_requested_generation = 0;

	// m_contour drawn for the current viewport, in device pixels (no overlays).
	QImage m_cache;
	bool m_cache_valid = false;

	// Pitch settings.
	double m_min_pitch = 70;
	double m_max_pitch = 500;
	double m_time_step = 0.01;
	double m_voicing_threshold = 0.9;
	speech::PitchTracker m_algorithm = speech::PitchTracker::Praat;
	double m_octave_jump_cost = 0.35;
	double m_voicing_cost = 0.14;
	double m_silence_threshold = 0.03;
	double m_octave_cost = 0.01;
	bool m_use_gaussian = false;

	// Dragging state for selection.
	bool m_dragging = false;
	double m_drag_start_time = -1;

	bool m_mouse_tracking_enabled = false;
	bool m_is_top = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PITCH_WIDGET_HPP
