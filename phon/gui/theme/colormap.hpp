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
 * Purpose: colour maps for spectrograms, as 256-entry lookup tables indexed by normalised level (0 = floor of the     *
 * dynamic range, 255 = maximum).                                                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_COLORMAP_HPP
#define PHONOMETRICA_COLORMAP_HPP

#include <array>
#include <QRgb>
#include <QString>
#include <QImage>
#include <phon/utils/matrix.hpp>

namespace phonometrica {

enum class Colormap
{
	Ice,    // dark background through blue to white; default in the dark theme
	Grey,   // white to black, the classic phonetics look; default in the light theme
	Magma,  // perceptually uniform, black through purple and orange to pale yellow
	Print   // neutral white to black, linear in level: greyscale figures (not offered for the views)
};

using ColormapTable = std::array<QRgb, 256>;

const ColormapTable &colormapTable(Colormap map);

// Setting value ("auto", "ice", "grey", "magma") to colour map; "auto" picks the theme's default.
Colormap colormapFromSetting(const QString &value, bool dark_theme);

// A spectrogram raster (rows = time, columns = frequency from low to high, in dB) as an image of the same resolution,
// time running left to right and frequency bottom to top. Levels below max(min_dB, max_dB - dynamic_range), and NaN,
// get the first colour of the table; max_dB gets the last.
QImage spectrogramImage(const Matrix<double> &raster, double min_dB, double max_dB, int dynamic_range,
                        const ColormapTable &colours);

} // namespace phonometrica

#endif // PHONOMETRICA_COLORMAP_HPP
