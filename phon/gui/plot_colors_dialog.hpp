// Phonometrica — lets the user choose the colors of a plot: a palette, then the color of each group.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Every change is shown in the plot at once (colorsChanged); canceling restores the colors that the plot had.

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
