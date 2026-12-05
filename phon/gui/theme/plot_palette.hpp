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
 * Purpose: colours of statistical plots (PlotWidget). The light palette is the one exported figures use; the dark one *
 * is used on screen in the dark theme.                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_PLOT_PALETTE_HPP
#define PHONOMETRICA_PLOT_PALETTE_HPP

#include <array>
#include <QColor>

namespace phonometrica {

struct PlotPalette
{
	QColor background;
	QColor axis;          // axes, tick labels, titles
	QColor grid;
	QColor muted;         // captions and secondary text
	QColor point;         // scatter points
	QColor box_fill;
	QColor box_border;
	QColor bar_fill;
	QColor bar_border;
	QColor refline;       // reference lines
	QColor regline;       // regression lines
	QColor density;
	QColor emphasis;      // the focal curve when highlights coexist with background curves
	QColor mean_marker;   // mean diamond in box plots
	QColor heat_text_high;// cell labels on the darkest heat-map cells
	QColor contour;       // contour lines over surfaces
	QColor data_dot;      // observed data over surfaces (alpha set by the caller)
	std::array<QColor, 10> groups; // categorical palette
};

const PlotPalette &plotPalette(bool dark);

} // namespace phonometrica

#endif // PHONOMETRICA_PLOT_PALETTE_HPP
