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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/gui/theme/figure_palette.hpp>

namespace phonometrica {

namespace {

FigurePalette makeGrey()
{
	FigurePalette p;
	p.background = QColor(255, 255, 255);
	p.ink = QColor(0, 0, 0);
	p.zero_line = QColor(170, 170, 170);
	p.boundary = QColor(60, 60, 60);
	p.wave = QColor(0, 0, 0);
	p.pitch = QColor(0, 0, 0);
	p.intensity = QColor(0, 0, 0);
	p.formant = QColor(0, 0, 0);
	p.halo = QColor(255, 255, 255);
	p.pulse = QColor(140, 140, 140);
	p.message = QColor(120, 120, 120);
	p.spectrogram = Colormap::Print;
	return p;
}

FigurePalette makeColour()
{
	FigurePalette p = makeGrey();
	p.wave = QColor(59, 67, 80);
	p.pitch = QColor(31, 111, 209);
	p.intensity = QColor(30, 132, 73);
	p.boundary = QColor(200, 40, 40);
	p.formant = QColor(220, 30, 30);
	p.pulse = QColor(31, 111, 209);
	p.spectrogram = Colormap::Magma;
	return p;
}

} // namespace

const FigurePalette &figurePalette(bool colour)
{
	static const FigurePalette grey = makeGrey();
	static const FigurePalette coloured = makeColour();
	return colour ? coloured : grey;
}

} // namespace phonometrica
