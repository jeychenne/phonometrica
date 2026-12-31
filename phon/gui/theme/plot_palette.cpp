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
#include <QCoreApplication>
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
	p.expected = QColor(180, 50, 70);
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
	p.expected = QColor(180, 50, 70);
	p.groups = {
		QColor("#5AB0FF"), QColor("#FFA24C"), QColor("#5FD068"), QColor("#FF6B6B"),
		QColor("#C3A6FF"), QColor("#C99A82"), QColor("#F59BD0"), QColor("#A9B1BC"),
		QColor("#D4D65C"), QColor("#4FD8E6")
	};
	return p;
}

// ── Palettes that users can choose ───────────────────────────────────

struct NamedPalette
{
	const char *id;
	const char *name;
	std::vector<QColor> light;
	std::vector<QColor> dark;   // empty: the light colours, lighter if they are hard to see
};

const std::vector<NamedPalette> &namedPalettes()
{
	static const std::vector<NamedPalette> palettes = {
		{ "default", QT_TRANSLATE_NOOP("PlotPalette", "Default"), plotPalette(false).groups, plotPalette(true).groups },
		// Okabe & Ito (2008), told apart with the common colour-vision deficiencies. Yellow comes last.
		{ "colorblind", QT_TRANSLATE_NOOP("PlotPalette", "Color-blind safe"),
		  { "#0072B2", "#D55E00", "#009E73", "#CC79A7", "#E69F00", "#56B4E9", "#000000", "#F0E442" },
		  { "#3D9BD6", "#E8702A", "#1DB98B", "#D98DB7", "#F0AE1E", "#8ACDF2", "#F2F2F2", "#F0E442" } },
		// ColorBrewer's Dark2 and Set2: Copyright (c) 2002 Cynthia Brewer, Mark Harrower, and The Pennsylvania State
		// University, Apache License 2.0 (see docs/about/notices.rst).
		{ "deep", QT_TRANSLATE_NOOP("PlotPalette", "Deep"),
		  { "#1B9E77", "#D95F02", "#7570B3", "#E7298A", "#66A61E", "#E6AB02", "#A6761D", "#666666" }, {} },
		{ "soft", QT_TRANSLATE_NOOP("PlotPalette", "Soft"),
		  { "#66C2A5", "#FC8D62", "#8DA0CB", "#E78AC3", "#A6D854", "#FFD92F", "#E5C494", "#B3B3B3" }, {} },
		// For printing: the first four are far apart.
		{ "grayscale", QT_TRANSLATE_NOOP("PlotPalette", "Grayscale"),
		  { "#1F1F1F", "#8A8A8A", "#BDBDBD", "#565656", "#A3A3A3", "#3A3A3A", "#D0D0D0", "#707070" },
		  { "#F0F0F0", "#8E8E8E", "#5E5E5E", "#C2C2C2", "#757575", "#DADADA", "#4C4C4C", "#A8A8A8" } },
	};
	return palettes;
}

const NamedPalette &namedPalette(const QString &id)
{
	for (auto &p : namedPalettes())
		if (id == QLatin1String(p.id)) return p;
	return namedPalettes().front();
}

// WCAG 2 contrast of two opaque colours.
double contrast(const QColor &a, const QColor &b)
{
	auto luminance = [](const QColor &c) {
		auto linear = [](double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
		return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
	};
	const double la = luminance(a), lb = luminance(b);
	return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// The colour itself, or a lighter one that stands out from a dark background.
QColor legible(const QColor &color, const QColor &background)
{
	QColor c = color;
	for (double l = c.lightnessF(); contrast(c, background) < 3 && l < 1; l += 0.02)
		c = QColor::fromHslF(std::max(0.0f, color.hslHueF()), color.hslSaturationF(), float(std::min(1.0, l + 0.02)));
	return c;
}

QColor withAlpha(QColor c, int alpha)
{
	c.setAlpha(alpha);
	return c;
}

} // namespace

const PlotPalette &plotPalette(bool dark)
{
	static const PlotPalette light = makeLight();
	static const PlotPalette dark_palette = makeDark();
	return dark ? dark_palette : light;
}

const QStringList &plotPaletteIds()
{
	static const QStringList ids = []() {
		QStringList list;
		for (auto &p : namedPalettes()) list << QLatin1String(p.id);
		return list;
	}();
	return ids;
}

QString plotPaletteName(const QString &id)
{
	return QCoreApplication::translate("PlotPalette", namedPalette(id).name);
}

PlotColors PlotColors::restrictedTo(const std::vector<QString> &names) const
{
	PlotColors result = *this;
	result.custom.clear();
	for (auto &name : names)
		if (custom.contains(name)) result.custom[name] = custom[name];
	return result;
}

PlotPalette plotPalette(bool dark, const PlotColors &colors, const std::vector<QString> &names)
{
	PlotPalette p = plotPalette(dark);
	if (colors.isDefault()) return p;

	auto shown = [&](const QColor &c) { return dark ? legible(c, p.background) : c; };
	const auto &named = namedPalette(colors.palette);
	const bool built_in = (&named == &namedPalettes().front()) && colors.sequence.isEmpty();
	p.customized = true;
	p.gray = (colors.palette == QLatin1String("grayscale") && colors.sequence.isEmpty());

	// Groups.
	std::vector<QColor> base;
	if (!colors.sequence.isEmpty())
		for (auto &c : colors.sequence) base.push_back(shown(c));
	else if (dark && !named.dark.empty())
		base = named.dark;
	else
		for (auto &c : named.light) base.push_back(shown(c));
	p.groups.clear();
	for (size_t i = 0; i < std::max(base.size(), names.size()); i++)
	{
		const bool own = i < names.size() && (i == 0 || !names[i].isEmpty()) && colors.custom.contains(names[i]);
		p.groups.push_back(own ? shown(colors.custom[names[i]]) : base[i % base.size()]);
	}

	if (p.gray)
	{
		const QColor strong = named.dark.empty() || !dark ? named.light[0] : named.dark[0];
		p.refline = p.regline = p.emphasis = p.mean_marker = p.expected = p.density = strong;
	}
	else if (!built_in && base.size() > 1)
	{
		p.regline = base[1];
	}

	// Plots without groups have one main colour, from which the others are derived.
	const bool grouped = names.size() > 1 || (names.size() == 1 && !names[0].isEmpty());
	const bool own = !grouped && colors.custom.contains(QString());
	if (!grouped && (own || !built_in))
	{
		// Black bars and points would hide what is drawn over them.
		const QColor c = (p.gray && !own) ? base[1] : p.groups[0];
		p.groups[0] = c;
		p.point = withAlpha(c, 160);
		p.box_fill = withAlpha(c, 80);
		p.box_border = c;
		p.bar_fill = withAlpha(c, 170);
		p.bar_border = dark ? c.lighter(130) : c.darker(140);
		if (!p.gray)
		{
			p.density = dark ? c.lighter(150) : c.darker(170);
			p.emphasis = p.density;
		}
	}
	return p;
}

QColor textOver(const QColor &fill, const PlotPalette &palette)
{
	return contrast(fill, palette.heat_text_high) >= contrast(fill, palette.axis) ? palette.heat_text_high : palette.axis;
}

} // namespace phonometrica
