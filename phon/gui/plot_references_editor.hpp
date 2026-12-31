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
 * Purpose: the list of the lines and notes of a plot in the Customize dialog (see plot_references.hpp). Only the kinds*
 * that the axes of the plot can show are listed; the others are kept.                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_GUI_PLOT_REFERENCES_EDITOR_HPP
#define PHONOMETRICA_GUI_PLOT_REFERENCES_EDITOR_HPP

#include <QWidget>
#include <phon/gui/plot_references.hpp>

class QTableWidget;

namespace phonometrica {

class PlotReferencesEditor : public QWidget
{
public:

	// Whether each axis is numeric, and whether it is logarithmic.
	PlotReferencesEditor(bool numeric_x, bool numeric_y, bool log_x, bool log_y, QWidget *parent = nullptr);

	void setReferences(const PlotReferences &references);

	// The lines and notes. Those without a valid position are left out (see error()).
	PlotReferences references() const;

	// A message about the first line or note that is not valid; empty if there is none.
	QString error() const;

private:

	enum Kind { Horizontal, Vertical, Note };
	enum Column { KindColumn, XColumn, YColumn, TextColumn };

	int addRow(Kind kind, const QString &x, const QString &y, const QString &text);
	Kind kind(int row) const;
	QString text(int row, int column) const;

	QTableWidget *m_table;
	PlotReferences m_hidden;   // those that the axes cannot show
	bool m_numeric_x, m_numeric_y, m_log_x, m_log_y;
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_PLOT_REFERENCES_EDITOR_HPP
