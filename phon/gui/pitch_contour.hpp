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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: The pitch contour of one channel (or of the average of the channels) over the visible window of a sound,   *
 *          computed on a worker thread. Shared by the two places where a view shows pitch: the pitch track            *
 *          (PitchWidget) and the pitch overlay of the spectrogram (SpectrogramWidget).                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PITCH_CONTOUR_HPP
#define PHONOMETRICA_PITCH_CONTOUR_HPP

#include <vector>
#include <QImage>
#include <QObject>
#include <QString>
#include <phon/application/sound.hpp>
#include <phon/application/signal_analysis.hpp>
#include <phon/gui/time_model.hpp>

namespace phonometrica {

class PitchContour final : public QObject
{
	Q_OBJECT

public:

	// channel: 1..nchannel for a specific channel, 0 for average of all channels.
	PitchContour(TimeModel *model, const Handle<Sound> &sound, int channel, QObject *parent = nullptr);

	~PitchContour() override;

	// Read the pitch settings; what was computed with the previous ones is dropped. Throws if a setting is missing.
	void readSettings();

	double minPitch() const { return m_params.min_pitch; }
	double maxPitch() const { return m_params.max_pitch; }

	// Whether the visible window is of a size at which the pitch can be shown, in a plot `width` logical pixels wide.
	enum class Range { Ok, TooShort, TooLong };
	Range viewRange(int width) const;

	// Ask for the contour of the current view, unless we have it or it is already on its way. This only hands work
	// to another thread: changed() is emitted when the contour has arrived.
	void request(int width);

	// Why the pitch of the current view could not be computed (empty if it could, or if it is not known yet).
	QString error() const;

	// Draw the contour we have into `image` (RGB32 or premultiplied ARGB32, in device pixels), which shows the current
	// window: the minimum pitch is at the bottom row and the maximum pitch at the top row. The contour may have been
	// computed for another window, while that of this view is on its way: it is then drawn where it now belongs, and
	// the rest stays empty until the new contour arrives. Drawing needs no analysis and is cheap, so that scrolling,
	// zooming, resizing or changing the theme never waits for anything.
	// `pen_width` is in device pixels. With a `halo_width` (the pen's width plus the border on both sides), the line
	// is first drawn in the `halo` colour, so that it stands out on a picture (a spectrogram).
	void draw(QImage &image, double pen_width, QRgb colour, double halo_width = 0, QRgb halo = 0) const;

signals:

	// A contour has arrived (or failed): draw again, and call request() again in case the view has moved since.
	void changed();

private:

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

	TimeModel *m_model;
	Handle<Sound> m_sound;
	int m_channel; // 0 = average, 1..N = specific channel

	PitchParams m_params;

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
};

} // namespace phonometrica

#endif // PHONOMETRICA_PITCH_CONTOUR_HPP
