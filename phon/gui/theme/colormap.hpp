// Phonometrica — colour maps for spectrograms, as 256-entry lookup tables indexed by normalised level (0 = floor of the
// dynamic range, 255 = maximum).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
