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
 * Purpose: the lines and notes that the user adds to a plot, such as chance level or the boundary between two         *
 * categories, with their positions in the units of the axes.                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_PLOT_REFERENCES_HPP
#define PHONOMETRICA_GUI_PLOT_REFERENCES_HPP

#include <algorithm>
#include <vector>
#include <QString>

namespace phonometrica {

struct ReferenceLine
{
	double value = 0;
	QString label;   // may be empty

	bool operator==(const ReferenceLine &) const = default;
};

struct PlotNote
{
	double x = 0, y = 0;   // its center
	QString text;

	bool operator==(const PlotNote &) const = default;
};

struct PlotReferences
{
	std::vector<ReferenceLine> horizontal, vertical;   // at a value of Y, or of X
	std::vector<PlotNote> notes;

	bool isEmpty() const { return horizontal.empty() && vertical.empty() && notes.empty(); }
	bool operator==(const PlotReferences &) const = default;

	// Extend the limits of the X axis (`across`) or of the Y axis so that it shows the lines and the notes, not on the frame.
	void cover(bool across, double &lo, double &hi) const
	{
		double from = lo, to = hi;
		for (auto &line : across ? vertical : horizontal) { from = std::min(from, line.value); to = std::max(to, line.value); }
		for (auto &note : notes)
		{
			const double v = across ? note.x : note.y;
			from = std::min(from, v);
			to = std::max(to, v);
		}
		const double margin = 0.04 * (to - from);
		if (from < lo) lo = from - margin;
		if (to > hi) hi = to + margin;
	}

	// Those that can be drawn if only some of the axes are numeric.
	PlotReferences restrictedTo(bool numeric_x, bool numeric_y) const
	{
		PlotReferences out;
		if (numeric_y) out.horizontal = horizontal;
		if (numeric_x) out.vertical = vertical;
		if (numeric_x && numeric_y) out.notes = notes;
		return out;
	}
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_PLOT_REFERENCES_HPP
