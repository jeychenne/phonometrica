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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <phon/gui/theme/plot_palette.hpp>

namespace phonometrica {

namespace {

PlotPalette makeLight()
{
	// The colours plots have always had: exported figures stay the same.
	PlotPalette p;
	p.background = QColor(255, 255, 255);
	p.axis = QColor(60, 60, 60);
	p.grid = QColor(220, 220, 220);
	p.muted = QColor(110, 110, 110);
	p.point = QColor(0, 80, 180, 160);
	p.box_fill = QColor(180, 210, 240, 180);
	p.box_border = QColor(0, 80, 180);
	p.bar_fill = QColor(100, 160, 220, 200);
	p.bar_border = QColor(40, 80, 140);
	p.refline = QColor(200, 60, 60);
	p.regline = QColor(220, 80, 40);
	p.density = QColor(180, 50, 160);
	p.emphasis = QColor(20, 50, 110);
	p.mean_marker = QColor(220, 20, 20);
	p.heat_text_high = QColor(255, 255, 255);
	p.contour = QColor(20, 20, 20, 120);
	p.data_dot = QColor(255, 255, 255);
	// D3 Category10.
	p.groups = {
		QColor(31, 119, 180), QColor(255, 127, 14), QColor(44, 160, 44), QColor(214, 39, 40),
		QColor(148, 103, 189), QColor(140, 86, 75), QColor(227, 119, 194), QColor(127, 127, 127),
		QColor(188, 189, 34), QColor(23, 190, 207)
	};
	return p;
}

PlotPalette makeDark()
{
	// Same hues, lighter, on the dark theme's Surface.
	PlotPalette p;
	p.background = QColor("#101216");
	p.axis = QColor("#A9B1BC");
	p.grid = QColor("#262B33");
	p.muted = QColor("#858E9A");
	p.point = QColor(90, 176, 255, 170);
	p.box_fill = QColor(90, 176, 255, 55);
	p.box_border = QColor("#5AB0FF");
	p.bar_fill = QColor(90, 176, 255, 150);
	p.bar_border = QColor("#8DC8FF");
	p.refline = QColor("#F87171");
	p.regline = QColor("#FFA24C");
	p.density = QColor("#E07BD8");
	p.emphasis = QColor("#8DC8FF");
	p.mean_marker = QColor("#FF6B6B");
	p.heat_text_high = QColor("#101216");
	p.contour = QColor(20, 20, 20, 120);
	p.data_dot = QColor(255, 255, 255);
	p.groups = {
		QColor("#5AB0FF"), QColor("#FFA24C"), QColor("#5FD068"), QColor("#FF6B6B"),
		QColor("#C3A6FF"), QColor("#C99A82"), QColor("#F59BD0"), QColor("#A9B1BC"),
		QColor("#D4D65C"), QColor("#4FD8E6")
	};
	return p;
}

} // namespace

const PlotPalette &plotPalette(bool dark)
{
	static const PlotPalette light = makeLight();
	static const PlotPalette dark_palette = makeDark();
	return dark ? dark_palette : light;
}

} // namespace phonometrica
