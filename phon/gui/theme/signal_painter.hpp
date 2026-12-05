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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: drawing shared by the signal views (waveform, spectrogram, pitch, intensity): background, time selection,  *
 * cursor, mouse-tracking line with its time label, playhead and messages, all in theme colours. See SPEC-ui-theme.md, *
 * section 7.5.                                                                                                        *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_SIGNAL_PAINTER_HPP
#define PHONOMETRICA_SIGNAL_PAINTER_HPP

#include <functional>
#include <QFont>
#include <QString>

class QPainter;

namespace phonometrica {

class TimeModel;

struct SignalPainter
{
	// Draws, on top of a signal view, the overlays that depend on the time model: span selection, point selection,
	// mouse-tracking line (with the time in a small label when `show_time_label` is true, i.e. on the top-most view)
	// and the playback position.
	static void drawTimeOverlays(QPainter &p, const TimeModel &model, int w, int h, bool show_time_label,
	                             const std::function<double(double)> &time_to_x);

	// A small rounded label ("HUD chip") at (x, y) with the given text; flips to the left of x near the right edge.
	static void drawChip(QPainter &p, double x, double y, int w, const QString &text);

	// A centred message (e.g. "Zoom in to see pitch").
	static void drawMessage(QPainter &p, int w, int h, const QString &text);

	// Font for numbers drawn in views: time labels, axis ticks.
	static QFont monoFont(qreal pixel_size = 10.5);

	// Font for lane names in the Y axis: small, semibold, upper case.
	static QFont labelFont();
};

} // namespace phonometrica

#endif // PHONOMETRICA_SIGNAL_PAINTER_HPP
