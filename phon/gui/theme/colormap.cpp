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

	switch (map)
	{
		case Colormap::Grey: return grey;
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

} // namespace phonometrica
