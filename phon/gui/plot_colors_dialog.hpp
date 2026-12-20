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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: lets the user choose the colors of a plot: a palette, then the color of each group. Every change is shown in *
 *          the plot at once (colorsChanged); canceling restores the colors that the plot had.                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PLOT_COLORS_DIALOG_HPP
#define PHONOMETRICA_PLOT_COLORS_DIALOG_HPP

#include <vector>
#include <QDialog>
#include <phon/gui/theme/plot_palette.hpp>

class QComboBox;
class QPushButton;

namespace phonometrica {

class PlotWidget;

class PlotColorsDialog final : public QDialog
{
	Q_OBJECT

public:

	// The dialog only reads the plot (its groups and their colors): whoever opens it applies colorsChanged().
	explicit PlotColorsDialog(const PlotWidget *plot, QWidget *parent = nullptr);

	const PlotColors &colors() const { return m_colors; }

	void reject() override;

signals:

	void colorsChanged(const PlotColors &colors);

private:

	void setColors(const PlotColors &colors);
	void chooseColor(int index);
	void updateButtons();

	const PlotWidget *m_plot;
	std::vector<QString> m_names;   // the groups
	PlotColors m_initial, m_colors;
	QComboBox *m_palette_combo = nullptr;
	std::vector<QPushButton *> m_buttons;   // one per group
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLOT_COLORS_DIALOG_HPP
