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
 * Purpose: a numeric axis of a plot: its limits, the conversion of values to pixels, its ticks and their labels. An   *
 * axis can be linear, logarithmic or in semitones. The computations have no widget dependency, so that they can be    *
 * tested on their own.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_PLOT_AXIS_HPP
#define PHONOMETRICA_GUI_PLOT_AXIS_HPP

#include <functional>
#include <vector>
#include <QString>

namespace phonometrica {

// The scale of a numeric axis. The values of a plot are converted when they are read, and everything is computed and
// drawn on this scale: decimal logarithms, or semitones relative to 100 Hz (as hertz_to_semitones()). Only the ticks of
// a logarithmic axis and the summary know the original unit.
enum class AxisScale { Linear, Log, Semitones };

double toAxisScale(AxisScale scale, double value);     // NaN for a value that the scale cannot represent (0 or less)
double fromAxisScale(AxisScale scale, double value);

// The spacing of the ticks of a linear axis that covers a range: 1, 2 or 5 times a power of 10.
double niceTick(double range);

// The label of a tick. The ticks are found by adding the spacing again and again: the one at 0 may come out as 5.6e-17.
QString tickNumber(double value, double spacing);

struct Axis
{
	enum class Format { Number, Long, Count };   // of the labels: 4 digits, 6 digits, or a whole number

	struct Tick
	{
		double value = 0;    // on the scale of the axis
		QString label;
		int rank = 0;        // of its label, if there is no room for all of them: 0 comes first
	};

	double lo = 0, hi = 1;   // the limits, on the scale of the axis
	bool reversed = false;
	AxisScale scale = AxisScale::Linear;
	Format format = Format::Number;
	bool inclusive = false;  // ticks at the very end of the axis, whatever the rounding errors
	std::vector<double> fixed_ticks;   // instead of computed ones

	// The axis across or up a frame, in pixels.
	static Axis across(double lo, double hi, int left, int width, bool reversed = false, AxisScale scale = AxisScale::Linear);
	static Axis up(double lo, double hi, int top, int height, bool reversed = false, AxisScale scale = AxisScale::Linear);

	// The position of a value of the plot, which is on the scale of the axis.
	double operator()(double value) const;

	double range() const { return hi > lo ? hi - lo : 1; }

	// The spacing of the ticks, 0 if they are not evenly spaced (logarithmic axis).
	double spacing() const;

	std::vector<Tick> ticks() const;

	// The number of pixels of the widest label, given the width of a text.
	int labelWidth(const std::function<int(const QString &)> &width) const;

private:

	std::vector<Tick> linearTicks() const;
	std::vector<Tick> logTicks() const;
	QString label(double value, double spacing) const;

	double m_start = 0;     // the pixel of `lo`, or of `hi` if the axis is reversed
	double m_length = 1;
	bool m_vertical = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_PLOT_AXIS_HPP
