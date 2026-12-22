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
 * Created: 25/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Read-only output panel for displaying measurement results (pitch, intensity, formants, etc.).              *
 *          Results are appended as timestamped blocks. The user can select, copy, and clear the output.               *
 *          Accessible as a singleton via OutputPanel::instance().                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_OUTPUT_PANEL_HPP
#define PHONOMETRICA_OUTPUT_PANEL_HPP

#include <QWidget>
#include <QPlainTextEdit>
#include <phon/gui/trace_links.hpp>

namespace phonometrica {

class OutputPanel : public QWidget
{
	Q_OBJECT

public:

	explicit OutputPanel(QWidget *parent = nullptr);

	// Singleton accessor. Returns nullptr if no OutputPanel has been created yet.
	static OutputPanel *instance() { return s_instance; }

	// Append a result block to the output. The heading is displayed on a separator line,
	// and the body is indented below it.
	void appendResult(const QString &heading, const QString &body);

	// Append raw text (for scripting integration or freeform output).
	void appendText(const QString &text);

	// Append the error that ended a script, on a new line, and the functions that were being executed (see insertTrace).
	void appendError(const QString &message, const std::vector<TraceEntry> &trace = {}, const QString &buffer_key = {},
	                 const QString &buffer_label = {});

	// Clear all output.
	void clear();

	// The panel's buttons (copy, save, clear), for the Utilities panel's tab strip, which shows them while the Output
	// page is current. The panel has no toolbar of its own.
	QWidget *headerTools() const { return m_header_tools; }

signals:

	// A line of a trace was clicked (see TraceLinks::activated).
	void locationActivated(const QString &file, int line);

private:

	void onCopyAll();
	void onSaveToFile();

	QPlainTextEdit *m_text;
	QWidget *m_header_tools;

	static OutputPanel *s_instance;
};

// Bring `page` (the Console or Output panel) to the front of the Utilities panel it belongs to.
void showInToolsPanel(QWidget *page);

} // namespace phonometrica

#endif // PHONOMETRICA_OUTPUT_PANEL_HPP
