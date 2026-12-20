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

#include <vector>
#include <QColor>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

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
	QColor expected;      // intervals of the predictions, over the bars of the data
	std::vector<QColor> groups; // categorical palette
	bool gray = false;          // only shades of gray
	bool customized = false;    // not the built-in colours
};

// The colours chosen by the user for a plot: a palette, and the colours of some groups, by name, so that a group keeps
// its colour from one plot to the next. The name is empty in a plot without groups. Scripts can also give the colours
// of the groups in order: they replace the palette.
struct PlotColors
{
	QString palette;                // an element of plotPaletteIds(); empty: the default
	QList<QColor> sequence;
	QMap<QString, QColor> custom;

	bool isDefault() const { return palette.isEmpty() && sequence.isEmpty() && custom.isEmpty(); }

	// The same colours for a plot with these groups, without those of other groups.
	PlotColors restrictedTo(const std::vector<QString> &names) const;

	bool operator==(const PlotColors &) const = default;
};

// The palettes users can choose, as named in scripts ("default" first), and their names in the interface.
const QStringList &plotPaletteIds();
QString plotPaletteName(const QString &id);

const PlotPalette &plotPalette(bool dark);

// The same with the colours chosen by the user, for a plot with these groups (one, without a name, if it has none). On a
// dark background, colours that would be hard to see are lighter.
PlotPalette plotPalette(bool dark, const PlotColors &colors, const std::vector<QString> &names);

// The colour of a text over an area filled with `fill`.
QColor textOver(const QColor &fill, const PlotPalette &palette);

} // namespace phonometrica

#endif // PHONOMETRICA_PLOT_PALETTE_HPP
