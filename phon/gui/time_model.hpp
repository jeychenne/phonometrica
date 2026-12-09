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
 * Purpose: Shared model for time-aligned state in sound and annotation views. Holds viewport, selection, cursor and   *
 *          playback position. All time-aligned widgets observe this single source of truth rather than signaling       *
 *          each other directly.                                                                                        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TIME_MODEL_HPP
#define PHONOMETRICA_TIME_MODEL_HPP

#include <QObject>
#include <QString>

namespace phonometrica {

class TimeModel : public QObject
{
	Q_OBJECT

public:

	explicit TimeModel(double duration, QObject *parent = nullptr);

	// ── Read-only properties ─────────────────────

	double duration() const { return m_duration; }

	// ── Viewport ─────────────────────────────────

	double windowStart() const { return m_win_start; }
	double windowEnd() const { return m_win_end; }
	double windowDuration() const { return m_win_end - m_win_start; }

	void setViewport(double start, double end);

	void zoomIn(double center = -1);
	void zoomOut(double center = -1);

	// Scale the window's duration by `factor` (< 1 zooms in), keeping time `t` at the same place on screen. The window
	// keeps its new duration near the start and end of the file (it is shifted rather than cut).
	void zoomAround(double t, double factor);
	void zoomToSelection();
	void viewAll();

	void moveForward(double fraction = 0.25);
	void moveBackward(double fraction = 0.25);

	// ── Selection ────────────────────────────────

	double selectionStart() const { return m_sel_start; }
	double selectionEnd() const { return m_sel_end; }
	bool hasSelection() const { return m_sel_start >= 0; }
	bool hasSpanSelection() const { return hasSelection() && m_sel_start != m_sel_end; }
	bool hasPointSelection() const { return hasSelection() && m_sel_start == m_sel_end; }

	void setSelection(double t1, double t2);
	void clearSelection();

	// ── Mouse tracking cursor ────────────────────

	double cursorTime() const { return m_cursor; }
	bool hasCursor() const { return m_cursor >= 0; }

	// When the pointer is over a plot: that plot (only ever compared, never used), the height of the pointer in it
	// (logical pixels from its top) and the value there on the plot's scale, as shown next to its axis ("2315 Hz").
	// Null when the cursor does not come from a plot (e.g. an anchor being dragged in a layer).
	const QObject *cursorLane() const { return m_cursor_lane; }
	double cursorY() const { return m_cursor_y; }
	const QString &cursorValue() const { return m_cursor_value; }

	void setCursor(double time);
	void setCursor(double time, const QObject *lane, double y, const QString &value);
	void clearCursor();

	// ── Playback ─────────────────────────────────

	double playbackTime() const { return m_playback; }
	bool isPlaying() const { return m_playback >= 0; }

	void setPlaybackTime(double time);
	void clearPlayback();

signals:

	void viewportChanged(double start, double end);
	void selectionChanged(double t1, double t2);
	void selectionCleared();
	void cursorChanged(double time);
	void cursorCleared();
	void playbackTimeChanged(double time);
	void playbackCleared();

private:

	double m_duration;

	double m_win_start = 0;
	double m_win_end = 0;

	double m_sel_start = -1;
	double m_sel_end = -1;

	double m_cursor = -1;
	const QObject *m_cursor_lane = nullptr;
	double m_cursor_y = 0;
	QString m_cursor_value;

	double m_playback = -1;

	// Minimum window duration to prevent zooming past the sample level.
	static constexpr double MIN_WINDOW = 0.001; // 1 ms
};

} // namespace phonometrica

#endif // PHONOMETRICA_TIME_MODEL_HPP
