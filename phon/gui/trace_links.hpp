// Phonometrica — the list of the functions that were being executed when an error occurred, as links to the lines of
// the scripts, in a text widget (the console and the Output panel).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_TRACE_LINKS_HPP
#define PHONOMETRICA_TRACE_LINKS_HPP

#include <cstdint>
#include <string>
#include <vector>
#include <QObject>
#include <QString>

class QPlainTextEdit;
class QTextCursor;

namespace phonometrica {

// One frame of a call-stack trace displayed under an error message. Populated from RuntimeError::frames: the engine
// copies the script-side Error value's `frames` field onto the exception at the do_string boundary (innermost first).
struct TraceEntry
{
	std::string file;    // empty for in-memory chunks
	intptr_t    line = 0;
	std::string routine; // "<chunk>" for top-level code
};

// Insert each entry on its own indented line, as "  at <file>:<line> in <function>", in muted red.
//
// Each row is a link to its line (see TraceLinks). Frames of an in-memory chunk (empty file) are only linked when
// `buffer_key` is given: a script view passes the key of its unsaved text, and `buffer_label` (its name) is shown instead
// of "<inline>". Code typed in the console has no key, and its rows are plain text.
void insertTrace(QTextCursor &cursor, const std::vector<TraceEntry> &trace, const QString &buffer_key = {},
                 const QString &buffer_label = {});

// Makes the links of the traces of a text widget work. It belongs to the widget.
class TraceLinks final : public QObject
{
	Q_OBJECT

public:

	explicit TraceLinks(QPlainTextEdit *editor);

signals:

	// A row was clicked: `file` is a script's path, or the key of an unsaved script view; `line` is 1-based.
	void activated(const QString &file, int line);

protected:

	bool eventFilter(QObject *obj, QEvent *event) override;

private:

	QPlainTextEdit *m_editor;

	// The link under the mouse when the button was pressed: a click (press and release on the same link, with no text
	// selected) activates it.
	QString m_pressed_link;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TRACE_LINKS_HPP
