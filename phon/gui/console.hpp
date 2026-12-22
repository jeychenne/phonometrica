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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: interactive scripting console (REPL). The console redirects Runtime::print to display output inline.       *
 * The user types code after a "» " prompt. Enter executes, Up/Down navigate history.                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_CONSOLE_HPP
#define PHONOMETRICA_CONSOLE_HPP

#include <deque>
#include <functional>
#include <vector>
#include <QPlainTextEdit>
#include <phon/error.hpp>
#include <phon/runtime.hpp>

namespace phonometrica {

class Runtime;

// One frame of a call-stack trace displayed under an error message. Populated from
// RuntimeError::frames — the engine copies the script-side Error value's `frames`
// field onto the exception at the do_string boundary (innermost frame first).
struct TraceEntry
{
	std::string file;    // empty for in-memory chunks
	intptr_t    line = 0;
	std::string routine; // "<chunk>" for top-level code
};

class Console : public QPlainTextEdit
{
	Q_OBJECT

public:

	explicit Console(Runtime &rt, QWidget *parent = nullptr);
	~Console() override;

	// Append an error message (displayed in red).
	void showError(const QString &msg);

	// Append a call-stack trace under an error message. Each entry is rendered
	// on its own indented line in muted red as "  at <file>:<line> in <func>".
	// Entries are displayed innermost-first (the throw site is the topmost
	// line of the trace block); empty traces produce no output. Intended to be
	// called between `showError(e.what())` and `addPrompt()`.
	//
	// Each row is a link to its line (see locationActivated). Frames of an in-memory chunk (empty file) are only linked
	// when `buffer_key` is given: a script view passes the key of its unsaved text, and `buffer_label` (its name) is
	// shown instead of "<inline>". Code typed in the console has no key, and its rows are plain text.
	void showTrace(const std::vector<TraceEntry> &trace, const QString &buffer_key = {},
	               const QString &buffer_label = {});

	// Display a new prompt at the current position.
	void addPrompt();

	// Empty the console and show a fresh prompt. The history of commands is kept.
	void reset();

	// Append a newline (used before script output so it doesn't land on the prompt line).
	void appendNewLine();

	// Scroll to the end of the console.
	void scrollToEnd();

	// Run a script file in the console, as if its text had been typed at the prompt (REPL leniencies, variables
	// stay in the console).
	void runScript(const QString &path);

	// Run a script file as a module of its own (Runtime::run_file): its top-level variables do not reach the
	// console, and errors name the file and line. Each module in `context` is imported implicitly (a plugin's
	// module, for the plugin's scripts). Output and errors go to the console.
	void runFile(const QString &path, const std::vector<ModuleRef> &context = {});

	// Run a code string in the console.
	void runCode(const QString &code);

	// Run a script that the application runs for the user, such as the script attached to a query: output and errors
	// go to the console as for runFile(), and `file` names the script in errors. Returns false if it failed or was
	// stopped.
	bool runTask(const std::function<void()> &job, const String &file);

signals:

	// Emitted after code is executed (so the UI can refresh if needed).
	void codeExecuted();

	// A line of a trace was clicked: `file` is a script's path, or the key of an unsaved script view (see showTrace);
	// `line` is 1-based.
	void locationActivated(const QString &file, int line);

protected:

	void keyPressEvent(QKeyEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;

	// Pasted or dropped text always goes into the input, after the prompt.
	void insertFromMimeData(const QMimeData *source) override;

private:

	// Run `job` with the console's busy cursor, error reporting and trailing prompt. `show_result` prints a
	// non-null result; `file` (empty for typed code) names the file in compile errors.
	// Returns false if the job failed.
	bool execute(const std::function<Variant()> &job, bool show_result, const String &file);

	// Extract the text after the prompt on the current (last) line.
	QString currentLine() const;

	// Replace the text after the prompt on the last line.
	void replaceCurrentLine(const QString &text);

	// Move the cursor to the end of the document.
	void goToEnd();

	// Returns the character position where user input starts on the last line.
	int inputStart() const;

	// Keep the cursor after the prompt (it may not sit in earlier output). A selection is left alone, so earlier
	// output can still be selected and copied. The view does not scroll.
	void keepCursorInInput();

	bool m_mouse_down = false;

	// The trace link under the mouse when the button was pressed: a click (press and release on the same link, with
	// no text selected) activates it.
	QString m_pressed_link;

	// Append text at the end (used by the print callback).
	void appendOutput(const QString &text);

	Runtime &m_runtime;

	std::deque<QString> m_history;
	size_t m_history_pos = 0;

	void insertPrompt(QTextCursor &cursor);

	QString m_prompt;

	// Track whether the runtime printed something during execution.
	bool m_text_written = false;

	// True while runCode() is executing; the runtime print/show_error callbacks
	// use this to decide whether they need to add a fresh prompt after writing.
	// When invoked from the REPL flow, runCode itself appends the trailing prompt
	// and we must not duplicate it; outside the REPL (e.g. queries dispatched
	// from a dialog), there's no caller to add the prompt, so the callbacks do it.
	bool m_in_runcode = false;

	static constexpr size_t HISTORY_LIMIT = 50;
};

} // namespace phonometrica

#endif // PHONOMETRICA_CONSOLE_HPP
