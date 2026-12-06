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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: adjusting a time selection from the signal plots (waveform, spectrogram, pitch, intensity): a press near   *
 * either edge of the selection grabs that edge, as the edges of the visible window in the wave bar, instead of        *
 * starting a new selection.                                                                                           *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SELECTION_EDGES_HPP
#define PHONOMETRICA_SELECTION_EDGES_HPP

#include <cmath>
#include <QWidget>
#include <phon/gui/time_model.hpp>

namespace phonometrica::selection_edges {

// How close to an edge, in pixels, the mouse grabs it (the same as in the wave bar).
inline constexpr double Reach = 5;

// The edge of the span selection under `x`, as the time of the other edge: a drag anchored there moves the grabbed edge.
// The nearer edge if both are within reach (a very short selection). A negative value if no edge is under `x`.
template<typename TimeToX>
double anchor(const TimeModel &model, double x, TimeToX timeToX)
{
	if (!model.hasSpanSelection())
		return -1;
	double start = std::min(model.selectionStart(), model.selectionEnd());
	double end = std::max(model.selectionStart(), model.selectionEnd());
	double to_start = std::fabs(x - timeToX(start)), to_end = std::fabs(x - timeToX(end));
	// (Not a number when the widget has no width yet.)
	if (!std::isfinite(to_start) || !std::isfinite(to_end) || std::min(to_start, to_end) > Reach)
		return -1;
	return to_start <= to_end ? end : start;
}

// The horizontal resize cursor over an edge, the usual cursor elsewhere (and while dragging an edge, `dragging_edge`).
template<typename TimeToX>
void updateCursor(QWidget *widget, const TimeModel &model, double x, TimeToX timeToX, bool dragging_edge)
{
	if (dragging_edge || anchor(model, x, timeToX) >= 0)
		widget->setCursor(Qt::SizeHorCursor);
	else
		widget->unsetCursor();
}

} // namespace phonometrica::selection_edges

#endif // PHONOMETRICA_SELECTION_EDGES_HPP
