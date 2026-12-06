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

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <QColor>
#include <phon/gui/theme/colormap.hpp>

namespace phonometrica {

namespace {

using Stop = std::pair<double, const char *>;

ColormapTable buildTable(std::initializer_list<Stop> stops, double gamma)
{
	ColormapTable table{};
	const Stop *s = stops.begin();
	const int n = int(stops.size());

	for (int i = 0; i < 256; i++)
	{
		double v = std::pow(i / 255.0, gamma);
		int k = 0;
		while (k < n - 2 && v > s[k + 1].first)
			k++;

		QColor a(s[k].second), b(s[k + 1].second);
		double span = s[k + 1].first - s[k].first;
		double t = span > 0 ? (v - s[k].first) / span : 0.0;
		t = std::clamp(t, 0.0, 1.0);

		auto mix = [t](int x, int y) { return int(std::lround(x + (y - x) * t)); };
		table[i] = qRgb(mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue()));
	}

	return table;
}

} // namespace

const ColormapTable &colormapTable(Colormap map)
{
	// The level-0 colour of Ice equals the dark theme's Lane token, so silence blends into the lane.
	static const ColormapTable ice = buildTable({
		{0.00, "#0C0E12"}, {0.38, "#152235"}, {0.62, "#2E5384"}, {0.82, "#8DB4E2"}, {1.00, "#F2F6FB"}
	}, 1.1);

	static const ColormapTable grey = buildTable({
		{0.00, "#FFFFFF"}, {0.35, "#D9DDE3"}, {0.70, "#6A7280"}, {1.00, "#14171C"}
	}, 0.9);

	// Sampled from matplotlib's magma.
	static const ColormapTable magma = buildTable({
		{0.000, "#000004"}, {0.125, "#1C1044"}, {0.250, "#4F127B"}, {0.375, "#812581"}, {0.500, "#B5367A"},
		{0.625, "#E55064"}, {0.750, "#FB8761"}, {0.875, "#FEC287"}, {1.000, "#FCFDBF"}
	}, 1.0);

	static const ColormapTable print = buildTable({{0.00, "#FFFFFF"}, {1.00, "#000000"}}, 1.0);

	switch (map)
	{
		case Colormap::Grey: return grey;
		case Colormap::Print: return print;
		case Colormap::Magma: return magma;
		default: return ice;
	}
}

Colormap colormapFromSetting(const QString &value, bool dark_theme)
{
	auto v = value.trimmed().toLower();
	if (v == QLatin1String("ice")) return Colormap::Ice;
	if (v == QLatin1String("grey") || v == QLatin1String("gray")) return Colormap::Grey;
	if (v == QLatin1String("magma")) return Colormap::Magma;
	return dark_theme ? Colormap::Ice : Colormap::Grey;
}

QImage spectrogramImage(const Matrix<double> &raster, double min_dB, double max_dB, int dynamic_range,
                        const ColormapTable &colours)
{
	const int rw = int(raster.rows());  // time
	const int rh = int(raster.cols());  // frequency
	if (rw <= 0 || rh <= 0)
		return QImage();

	QImage image(rw, rh, QImage::Format_RGB32);
	image.fill(colours[0]);
	if (!(min_dB < max_dB))
		return image;

	min_dB = (std::max)(min_dB, max_dB - dynamic_range);
	const double inv_range = 255.0 / (max_dB - min_dB);

	for (int img_y = 0; img_y < rh; img_y++)
	{
		const int freq_j = rh - 1 - img_y; // top = high frequency
		auto *scanline = reinterpret_cast<QRgb *>(image.scanLine(img_y));

		for (int img_x = 0; img_x < rw; img_x++)
		{
			double value = raster(img_x, freq_j);
			if (std::isnan(value) || value < min_dB) value = min_dB;
			int level = int((value - min_dB) * inv_range + 0.5);
			scanline[img_x] = colours[std::clamp(level, 0, 255)];
		}
	}

	return image;
}

} // namespace phonometrica
