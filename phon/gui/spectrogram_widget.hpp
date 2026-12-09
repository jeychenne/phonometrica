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
 * Purpose: Widget to display a spectrogram for a single channel (or channel average) of a sound file.                 *
 *          Observes TimeModel for viewport, selection, cursor and playback state.                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SPECTROGRAM_WIDGET_HPP
#define PHONOMETRICA_SPECTROGRAM_WIDGET_HPP

#include <vector>
#include <complex>
#include <QWidget>
#include <QImage>
#include <QTimer>
#include <phon/application/sound.hpp>
#include <phon/application/signal_analysis.hpp>
#include <phon/gui/time_model.hpp>
#include <phon/gui/pitch_contour.hpp>
#include <phon/analysis/signal_processing.hpp>
#include <phon/utils/matrix.hpp>

namespace phonometrica {

class SpectrogramWidget : public QWidget
{
	Q_OBJECT

public:

	// channel: 1..nchannel for a specific channel, 0 for average of all channels.
	SpectrogramWidget(TimeModel *model, const Handle<Sound> &sound, int channel, QWidget *parent = nullptr);

	~SpectrogramWidget() override;

	// 0 = average of all channels, otherwise the 1-based channel number.
	int channel() const { return m_channel; }

	void setMouseTracking(bool enabled);

	// When true, this widget draws the cursor time label.
	void setTopPlot(bool top);

	double maxFrequency() const { return m_max_freq; }

	void readSettings();

	// Formant overlay.
	void setShowFormants(bool show);
	bool showFormants() const { return m_show_formants; }
	void readFormantSettings();

	// Pitch overlay: the pitch contour drawn over the spectrogram, on its own scale (the pitch range of the pitch
	// settings spans the height of the plot), as an alternative to the separate pitch track.
	void setShowPitch(bool show);
	bool showPitch() const { return m_show_pitch; }
	void readPitchSettings();
	double minPitch() const;
	double maxPitch() const;
	// Whether the visible window is of a size at which the pitch can be shown.
	PitchContour::Range pitchRange() const;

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

	// Maximum number of FFT columns to compute, regardless of widget width.
	// Spectrograms are inherently blurry — extra columns beyond this are wasted.
	static constexpr int MAX_SPECTROGRAM_COLUMNS = 1200;

	void rebuildCache();

	// Compute the spectrogram raster: a (w x h) matrix of dB values.
	// w and h are in logical pixels (w is capped by MAX_SPECTROGRAM_COLUMNS).
	// The time range is given explicitly so the method can be called for a partial
	// strip during incremental pan. out_min_dB/out_max_dB are set to the raster's
	// dB extremes, avoiding a separate scan pass.
	Matrix<double> computeSpectrogram(int w, int h, double start_time, double duration,
	                                  double &out_min_dB, double &out_max_dB);

	// Attempt to reuse most of the cached image when the viewport has panned
	// without changing zoom. Returns true if the cache was updated incrementally.
	bool tryIncrementalPan();

	// Build a QImage from a raster, scale it to (target_w × target_h), and return it.
	static QImage rasterToImage(const Matrix<double> &raster,
	                            double min_dB, double max_dB, int dynamic_range,
	                            int target_w, int target_h);

	// Formant tracks for the current viewport: bring the cached frames up to date (estimating, on a worker thread,
	// only those that are not cached yet).
	void updateFormants();
	void clearFormants();
	// Draw the overlays that are shown (formant tracks, pitch contour) over the spectrogram, into m_display.
	void composeDisplay();
	double hertzToY(double hz) const;
	// The pitch drawn at a vertical position, on the scale of the pitch overlay.
	double yPosToPitch(int y) const;

	// Map between time/frequency and pixel coordinates.
	double timeToX(double t) const;
	double xToTime(double x) const;
	double yPosToHertz(int y) const;

	TimeModel *m_model;
	Handle<Sound> m_sound;
	int m_channel; // 0 = average, 1..N = specific channel

	// Cached image of the spectrogram (no overlays).
	QImage m_cache;
	bool m_cache_valid = false;
	// True when the image comes from one full computation of its viewport, false once incremental pans have
	// patched strips into it.
	bool m_cache_clean = false;

	// Viewport and dimensions that the current cache represents.
	// Used to detect pan operations for incremental updates.
	double m_cache_start = -1;
	double m_cache_end = -1;
	int m_cache_lw = 0;
	int m_cache_lh = 0;
	double m_cache_min_dB = 0;
	double m_cache_max_dB = 0;

	// Debounce timer: after an incremental pan or a leading-edge recompute,
	// the timer fires to do a clean full recompute (fixing normalization seams)
	// and to rebuild the formant overlay.
	QTimer *m_debounce_timer = nullptr;

	// Spectrogram settings.
	SpectrogramParams m_params;
	double m_max_freq;                // Highest frequency to display (Hz), = m_params.max_freq.
	int m_dynamic_range;              // Dynamic range in dB, = m_params.dynamic_range.

	// Computes the rasters; keeps the analysis window and audio buffer between calls.
	SpectrogramKernel m_kernel;

	// Formant overlay.
	bool m_show_formants = false;
	int m_nformant = 4;
	double m_formant_max_freq = 5500;
	double m_formant_window_length = 0.025;
	double m_formant_time_step = 0.01;
	int m_lpc_order = 10;

	// Cached formant tracks, on a time grid anchored at 0: frame i is at time (m_formant_first + i) * m_formant_step
	// and holds m_nformant frequencies (NaN where there is none), stored one frame after the other.
	std::vector<float> m_formant_freqs;
	intptr_t m_formant_first = 0;
	intptr_t m_formant_count = 0;
	double m_formant_step = 0;
	bool m_formants_valid = false; // the tracks cover the current viewport: nothing to estimate

	// Estimates missing frames off the GUI thread. Bumping the generation voids the analysis in progress.
	class BackgroundTask *m_formant_task = nullptr;
	quint64 m_formant_generation = 0;

	// Pitch overlay: the contour of the visible window, computed off the GUI thread.
	bool m_show_pitch = false;
	PitchContour *m_pitch = nullptr;

	// The spectrogram with the overlays (formant tracks, pitch contour) drawn on it; only used while one is shown.
	QImage m_display;
	bool m_display_dirty = true;

	// Dragging state for selection.
	bool m_dragging = false;
	double m_drag_start_time = -1;
	// The drag moves an edge of the existing selection (anchored at the other edge).
	bool m_dragging_edge = false;

	bool m_mouse_tracking_enabled = false;
	bool m_is_top = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SPECTROGRAM_WIDGET_HPP
