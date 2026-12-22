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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <utility>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/trace_links.hpp>

namespace phonometrica {

static const QString location_scheme = QStringLiteral("phon-line:");

void insertTrace(QTextCursor &cursor, const std::vector<TraceEntry> &trace, const QString &buffer_key,
                 const QString &buffer_label)
{
	// Muted red so the trace reads as subordinate to the error message above
	// without disappearing into the default text colour.
	QTextCharFormat traceFmt;
	QColor trace_colour = Theme::color(ThemeRole::Error);
	trace_colour.setAlphaF(0.7f);
	traceFmt.setForeground(trace_colour);

	for (const auto &entry : trace)
	{
		// Display the basename rather than the full path: traces shown inline
		// in a fixed-width console get unreadable fast with absolute paths.
		// "<inline>" is the marker for chunks evaluated via do_string with no
		// associated file (typed in the console, or an unsaved editor buffer).
		QString path = QString::fromStdString(entry.file);
		QString file = entry.file.empty()
			? (buffer_label.isEmpty() ? QStringLiteral("<inline>") : buffer_label)
			: QFileInfo(path).fileName();
		QString target = entry.file.empty() ? buffer_key : path;

		// The runtime names the top-level code "<module>"; an entry without a routine is a bare place in the
		// source (the line of a syntax error).
		QString function = QString::fromStdString(entry.routine);

		// A place in the source with no routine (a syntax error) has no " in ...".
		QString row = QStringLiteral("  at %1:%2").arg(file).arg(qlonglong(entry.line));
		if (!entry.routine.empty())
			row += QStringLiteral(" in %1").arg(function);

		// The row links to its line, underlined so that it reads as a link.
		QTextCharFormat row_fmt = traceFmt;
		if (!target.isEmpty() && entry.line > 0)
		{
			row_fmt.setAnchor(true);
			row_fmt.setAnchorHref(location_scheme + QString::number(entry.line) + QLatin1Char(':') + target);
			row_fmt.setFontUnderline(true);
		}
		cursor.insertText(QStringLiteral("  "), traceFmt);
		cursor.insertText(row.mid(2), row_fmt);
		// Newline in default format so a subsequent addPrompt() / appendOutput
		// inherits a clean cursor state. Mirrors the pattern in showError().
		cursor.insertText("\n", QTextCharFormat());
	}
}

TraceLinks::TraceLinks(QPlainTextEdit *editor) :
	QObject(editor), m_editor(editor)
{
	// For the hand cursor over the links.
	editor->viewport()->setMouseTracking(true);
	editor->viewport()->installEventFilter(this);
}

bool TraceLinks::eventFilter(QObject *obj, QEvent *event)
{
	if (obj != m_editor->viewport())
		return false;

	if (event->type() == QEvent::MouseMove)
	{
		auto pos = static_cast<QMouseEvent *>(event)->position().toPoint();
		m_editor->viewport()->setCursor(m_editor->anchorAt(pos).isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
	}
	else if (event->type() == QEvent::MouseButtonPress)
	{
		auto *e = static_cast<QMouseEvent *>(event);
		m_pressed_link = e->button() == Qt::LeftButton ? m_editor->anchorAt(e->position().toPoint()) : QString();
	}
	else if (event->type() == QEvent::MouseButtonRelease)
	{
		auto *e = static_cast<QMouseEvent *>(event);
		QString link = std::exchange(m_pressed_link, QString());
		if (e->button() == Qt::LeftButton && link.startsWith(location_scheme)
		    && m_editor->anchorAt(e->position().toPoint()) == link && !m_editor->textCursor().hasSelection())
		{
			// "phon-line:<line>:<file>" (see insertTrace).
			auto rest = link.mid(location_scheme.size());
			int colon = rest.indexOf(QLatin1Char(':'));
			bool ok = false;
			int line = rest.left(colon).toInt(&ok);
			// Once the widget has handled the event: the click may open a document.
			if (ok && colon > 0)
				QMetaObject::invokeMethod(this, [this, file = rest.mid(colon + 1), line]() { emit activated(file, line); },
				                          Qt::QueuedConnection);
		}
	}
	return false;
}

} // namespace phonometrica
