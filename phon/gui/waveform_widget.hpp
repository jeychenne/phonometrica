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
 * Purpose: Widget to display the waveform for a single channel (or channel average) of a sound file.                 *
 *          Observes TimeModel for viewport, selection, cursor and playback state.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_WAVEFORM_WIDGET_HPP
#define PHONOMETRICA_WAVEFORM_WIDGET_HPP

#include <vector>
#include <QWidget>
#include <QElapsedTimer>
#include <QImage>
#include <phon/application/sound.hpp>
#include <phon/gui/time_model.hpp>

class QTimer;

namespace phonometrica {

// Waveform amplitude scaling mode.
enum class Scaling
{
	Local,  // Fit to visible window peak (Praat default).
	Global, // Fit to file peak.
	Fixed   // Always -1 to +1.
};

class WaveformWidget : public QWidget
{
	Q_OBJECT

public:

	// channel: 1..nchannel for a specific channel, 0 for average of all channels.
	WaveformWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent = nullptr);

	// 0 = average of all channels, otherwise the 1-based channel number.
	int channel() const { return m_channel; }

	void setGlobalMagnitude(double value);
	double magnitude() const { return m_magnitude; }

	void setScaling(Scaling mode);

	void setMouseTracking(bool enabled);

	// When true, this widget draws the cursor time label.
	void setTopPlot(bool top);

	// Glottal-pulse overlay. The pulses are those of the voice report
	// (Sound::get_glottal_pulses) on this widget's channel, drawn as thin
	// vertical marks over the cached waveform. Computation is lazy on the
	// first paint after the toggle goes on; the result is cached for the
	// lifetime of the widget unless parameters or visibility change.
	void setShowGlottalPulses(bool show);
	// Takes the pitch tracker's options from the pitch settings, as the voice report does.
	void readPitchSettings();

protected:

	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void leaveEvent(QEvent *event) override;

signals:

	// Emitted when the mouse moves over the widget; text describes the Y value
	// (e.g. "Amplitude ≈ 0.42"). Empty string when the mouse leaves.
	void yValueDescription(const QString &text);

	// Emitted on Ctrl+Click to request anchor creation at the given time.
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

	void rebuildCache();
	double sampleToY(double sample) const;
	double yToAmplitude(int y) const;
	double timeToX(double t) const;
	double xToTime(double x) const;
	void drawWaveformToImage();

	// Glottal-pulse cache.
	void computeGlottalPulses();
	void drawGlottalPulses(class QPainter &p);

	TimeModel *m_model;
	Handle<Sound> m_sound;
	int m_channel; // 0 = average, 1..N = specific channel

	// Cached image of just the waveform (no selection/cursor overlays), in device pixels.
	QImage m_cache;
	bool m_cache_valid = false;

	double m_magnitude = 1.0;
	double m_global_magnitude = 1.0;
	Scaling m_scaling = Scaling::Local;

	// Dragging state for selection.
	bool m_dragging = false;
	double m_drag_start_time = -1;
	// The drag moves an edge of the existing selection (anchored at the other edge).
	bool m_dragging_edge = false;

	bool m_mouse_tracking_enabled = false;
	bool m_is_top = false;

	// Glottal pulses (voice-quality overlay).
	bool m_show_pulses = false;
	bool m_pulses_valid = false;
	std::vector<double> m_pulses;       // absolute times, seconds
	double m_pulses_start = -1;         // viewport the pulses were computed for
	double m_pulses_end = -1;
	QElapsedTimer m_since_pulses;       // time since they were last computed
	speech::VoicePitchOptions m_pulse_options;   // those of the voice report

	// Debounce for viewport-driven recompute of pulses. Mirrors the
	// pattern used by PitchWidget / IntensityWidget so rapid scroll or
	// zoom does not block the UI.
	QTimer *m_pulse_debounce_timer = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_WAVEFORM_WIDGET_HPP
