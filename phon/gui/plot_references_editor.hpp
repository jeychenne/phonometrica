// Phonometrica — the list of the lines and notes of a plot in the Customize dialog (see plot_references.hpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Only the kinds that the axes of the plot can show are listed; the others are kept.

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
