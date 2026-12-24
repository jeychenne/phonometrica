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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QTextBlock>
#include <QScrollBar>
#include <QTabWidget>
#include <QApplication>
#include <QMimeData>
#include <QMouseEvent>
#include <phon/application/settings.hpp>
#include <phon/gui/completion_popup.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/console.hpp>
#include <phon/runtime.hpp>
#include <phon/engine/vm/interpreter.hpp> // stringify()
#include <phon/file.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/script_workspace.hpp>

namespace phonometrica {

Console::~Console()
{
	// The runtime outlives the window, and a thread of a script may still be running.
	m_runtime.set_thread_hook(nullptr);
	m_runtime.set_output_hook(nullptr);
	m_runtime.set_error_output_hook(nullptr);
	m_runtime.set_clear_output_hook(nullptr);
}

Console::Console(Runtime &rt, QWidget *parent) :
	QPlainTextEdit(parent), m_runtime(rt), m_prompt(QString::fromUtf8("\u00BB "))
{
	setObjectName(QStringLiteral("console"));
	setFrameShape(QFrame::NoFrame);

	// Keyboard moves (Ctrl+Home, Page Up...) must not leave the input; mouse clicks are handled on release, so that
	// dragging can still select earlier output.
	connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
		if (!m_mouse_down)
			keepCursorInInput();
	});
	setUndoRedoEnabled(false);
	setFont(consoleFont());
	connect(new TraceLinks(this), &TraceLinks::activated, this, &Console::locationActivated);

	// Redirect runtime output to the console (new-engine output hooks, roadmap E3).
	{
		rt.set_output_hook([this](std::string_view s) {
			auto qs = QString::fromUtf8(s.data(), (int) s.size());
			// When called outside the REPL flow (e.g. from a query dispatched
			// from a dialog), the cursor is sitting on the current prompt line
			// with no follow-up addPrompt(). Add a leading newline so output
			// doesn't get glued to the prompt, and a fresh prompt afterwards.
			if (!m_in_runcode)
			{
				auto cursor = textCursor();
				cursor.movePosition(QTextCursor::End);
				if (!cursor.atBlockStart()) {
					cursor.insertText("\n");
					setTextCursor(cursor);
				}
			}
			appendOutput(qs);
			m_text_written = true;
			if (!m_in_runcode) {
				auto cursor = textCursor();
				cursor.movePosition(QTextCursor::End);
				if (!cursor.atBlockStart()) {
					cursor.insertText("\n");
					setTextCursor(cursor);
				}
				addPrompt();
			}
		});

		// Route runtime errors/warnings through showError so they render in red
		// and the console tab is auto-raised. Trailing newlines are stripped
		// because showError appends one itself; callers shouldn't have to know
		// about that detail. Same prompt-handling logic as `print` above so
		// warnings emitted from non-REPL contexts (e.g. queries fired from a
		// dialog) land on a fresh line and leave a usable prompt behind.
		rt.set_error_output_hook([this](std::string_view s) {
			QString qs = QString::fromUtf8(s.data(), (int) s.size());
			while (qs.endsWith('\n')) qs.chop(1);
			if (!m_in_runcode)
			{
				auto cursor = textCursor();
				cursor.movePosition(QTextCursor::End);
				if (!cursor.atBlockStart()) {
					cursor.insertText("\n");
					setTextCursor(cursor);
				}
			}
			showError(qs);
			m_text_written = true;
			if (!m_in_runcode) {
				addPrompt();
			}
		});

		// Install the default clear-output behaviour. When the scripting
		// `clear()` global is invoked from the REPL (i.e. while this
		// callback is active on the runtime), it empties the console.
		// We deliberately do NOT add a prompt here: this callback is
		// only ever fired from inside Console::runCode(), which always
		// appends a prompt when execution returns. Adding one here
		// would leave two prompts stacked. ScriptView::execute() swaps
		// this out while a script is running so that `clear()` targets
		// the OutputPanel instead.
		rt.set_clear_output_hook([this] {
			clear();
		});

		// Called on the thread of a script (`spawn`), possibly once the script has ended: its output and its errors
		// are written on the thread of the window.
		rt.set_thread_hook([this, &rt] {
			QMetaObject::invokeMethod(this, [&rt] { rt.service_threads(); }, Qt::QueuedConnection);
		});
	}

	// Register the `clear_console` scripting global. It dispatches through the
	// runtime's clear-output hook so the currently active output surface is
	// the one that gets cleared. Renamed from the old engine's zero-argument
	// `clear`: the engine's container-clearing `clear(ref x)` builtins take a
	// ref parameter, and per-generic ref-mask uniformity (G6a) forbids mixing
	// a non-ref overload under the same name.
	rt.add_function("clear_console", [&rt]() {
		rt.clear_output();
	});

	addPrompt();
}

void Console::keyPressEvent(QKeyEvent *e)
{
	if (m_popup && m_popup->handleKey(e))
	{
		e->accept();
		return;
	}
	int key = e->key();
	int start = inputStart();
	int cursorPos = textCursor().position();

	// Copying (e.g. earlier output selected with the mouse) and select-all do not edit anything.
	if (e->matches(QKeySequence::Copy) || e->matches(QKeySequence::SelectAll))
	{
		QPlainTextEdit::keyPressEvent(e);
		return;
	}

	// Typing or deleting over a selection that reaches before the prompt would edit the prompt or earlier output:
	// drop the selection and go to the end of the input instead.
	bool edits = !e->text().isEmpty() || key == Qt::Key_Backspace || key == Qt::Key_Delete;
	if (edits && textCursor().hasSelection() && textCursor().selectionStart() < start)
	{
		goToEnd();
		cursorPos = textCursor().position();
		if (key == Qt::Key_Backspace || key == Qt::Key_Delete)
			return;
	}

	// --- Completion ---

	const auto modifiers = e->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
	if ((key == Qt::Key_Tab && modifiers == Qt::NoModifier)
	    || (key == Qt::Key_Space && (modifiers == Qt::ControlModifier || modifiers == Qt::MetaModifier)))
	{
		if (cursorPos < start)
			goToEnd();
		complete(true);
		return;
	}
	const bool was_visible = m_popup && m_popup->isVisible();
	const bool typed = !e->text().isEmpty() && e->text().at(0).isPrint();
	if (!typed && key != Qt::Key_Backspace && key != Qt::Key_Delete && key != Qt::Key_Shift)
		hidePopup();

	// --- History navigation ---

	if (key == Qt::Key_Up)
	{
		if (m_history_pos > 0)
		{
			--m_history_pos;
			if (m_history_pos < m_history.size())
				replaceCurrentLine(m_history[m_history_pos]);
		}
		return;
	}

	if (key == Qt::Key_Down)
	{
		if (!m_history.empty())
		{
			if (m_history_pos < m_history.size())
				++m_history_pos;

			if (m_history_pos < m_history.size())
				replaceCurrentLine(m_history[m_history_pos]);
			else
				replaceCurrentLine(QString());
		}
		return;
	}

	// --- Prevent editing before the prompt ---

	if (key == Qt::Key_Backspace || key == Qt::Key_Left)
	{
		if (cursorPos <= start)
			return;
	}

	if (key == Qt::Key_Home)
	{
		// Home goes to the start of user input, not the start of the line.
		auto cursor = textCursor();
		cursor.setPosition(start, e->modifiers() & Qt::ShiftModifier
			? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
		setTextCursor(cursor);
		return;
	}

	// --- Execute on Enter ---

	if (key == Qt::Key_Return || key == Qt::Key_Enter)
	{
		// Move cursor to end first so we always execute from the last line.
		goToEnd();

		auto line = currentLine().trimmed();

		if (line.isEmpty())
		{
			addPrompt();
			return;
		}

		// Add to history.
		m_history.push_back(line);
		while (m_history.size() > HISTORY_LIMIT)
			m_history.pop_front();
		m_history_pos = m_history.size();

		auto bytes = line.toUtf8();
		auto code = String(bytes.constData(), bytes.size());
		runCode(line);

		return;
	}

	// --- Block input before the prompt ---

	if (cursorPos < start && !e->text().isEmpty())
	{
		goToEnd();
	}

	QPlainTextEdit::keyPressEvent(e);

	if ((typed && Settings::get_boolean("autohints")) || (was_visible && (typed || key == Qt::Key_Backspace || key == Qt::Key_Delete)))
		complete(false);
}

bool Console::event(QEvent *e)
{
	// Escape closes the list of names before anything else in the window.
	if (e->type() == QEvent::ShortcutOverride && m_popup && m_popup->isVisible()
	    && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape)
	{
		e->accept();
		return true;
	}
	return QPlainTextEdit::event(e);
}

void Console::focusOutEvent(QFocusEvent *e)
{
	hidePopup();
	QPlainTextEdit::focusOutEvent(e);
}

void Console::hideEvent(QHideEvent *e)
{
	hidePopup();
	QPlainTextEdit::hideEvent(e);
}

void Console::hidePopup()
{
	m_popup_on_demand = false;
	if (m_popup)
		m_popup->hide();
}

Completion Console::completion(bool on_demand) const
{
	const int start = inputStart();
	const QString line = currentLine();
	const int column = textCursor().position() - start;
	if (column < 0 || column > line.size() || !document()->lastBlock().text().startsWith(m_prompt))
		return {};
	const std::string text = line.toStdString();
	const TokenScan scan = scan_script(text);
	ScriptCompleter::Sources sources;
	sources.runtime = &m_runtime;
	sources.console = true;
	sources.plugins = ScriptWorkspace::instance().plugins();
	Completion result = ScriptCompleter(scan, text, sources).complete((long) line.left(column).toUtf8().size(), on_demand);
	// Bytes of the line to positions in the document.
	result.start = start + QString::fromUtf8(text.data(), (qsizetype) result.start).size();
	result.end = start + QString::fromUtf8(text.data(), (qsizetype) result.end).size();
	return result;
}

void Console::complete(bool on_demand)
{
	const bool wanted = on_demand || (m_popup_on_demand && m_popup && m_popup->isVisible());
	const Completion found = completion(wanted);
	const bool single = found.items.size() == 1;
	if (found.items.isEmpty() || (single && found.items[0].name == found.prefix && found.items[0].insert.isEmpty()))
	{
		hidePopup();
		return;
	}
	if (single && on_demand)
	{
		hidePopup();
		acceptCompletion(found, found.items[0]);
		return;
	}
	if (!m_popup)
	{
		m_popup = new CompletionPopup(this);
		connect(m_popup, &CompletionPopup::accepted, this, [this](const CompletionItem &item) {
			m_popup_on_demand = false;
			acceptCompletion(m_popup->completion(), item);
		});
	}
	QTextCursor cursor = textCursor();
	cursor.setPosition((int) found.start);
	const QRect line = cursorRect(cursor);
	m_popup->showItems(found, QRect(viewport()->mapToGlobal(line.topLeft()), line.size()));
	m_popup_on_demand = wanted;
}

void Console::acceptCompletion(const Completion &completion, const CompletionItem &item)
{
	QTextCursor cursor = textCursor();
	cursor.setPosition((int) completion.start);
	cursor.setPosition((int) completion.end, QTextCursor::KeepAnchor);
	cursor.insertText(item.insert.isEmpty() ? item.name : item.insert, QTextCharFormat());
	setTextCursor(cursor);
}

void Console::mousePressEvent(QMouseEvent *e)
{
	m_mouse_down = true;
	hidePopup();
	QPlainTextEdit::mousePressEvent(e);
}

void Console::mouseReleaseEvent(QMouseEvent *e)
{
	QPlainTextEdit::mouseReleaseEvent(e);
	m_mouse_down = false;
	keepCursorInInput();
}

void Console::insertFromMimeData(const QMimeData *source)
{
	auto cursor = textCursor();
	if (cursor.selectionStart() < inputStart())
	{
		cursor.movePosition(QTextCursor::End);
		setTextCursor(cursor);
	}
	QPlainTextEdit::insertFromMimeData(source);
}

void Console::keepCursorInInput()
{
	// Only while waiting for input, i.e. when the last line is a prompt (not while a script is writing output).
	if (!document()->lastBlock().text().startsWith(m_prompt))
		return;

	auto cursor = textCursor();
	if (cursor.hasSelection() || cursor.position() >= inputStart())
		return;

	// Back to the end of the input, without scrolling away from what the user is reading.
	auto *sb = verticalScrollBar();
	int scroll = sb->value();
	cursor.movePosition(QTextCursor::End);
	setTextCursor(cursor);
	sb->setValue(scroll);
}

void Console::contextMenuEvent(QContextMenuEvent *e)
{
	auto *menu = createStandardContextMenu();
	menu->addSeparator();
	auto *clear_action = menu->addAction(tr("Clear"));
	connect(clear_action, &QAction::triggered, this, &Console::reset);
	menu->exec(e->globalPos());
	delete menu;
}


// ---------------------------------------------------------
//  Execution
// ---------------------------------------------------------

void Console::runCode(const QString &code)
{
	execute([this, &code]() -> Variant {
		// The console is a REPL, so design §11's interactive leniency applies: a bare
		// `y = 10` at the prompt auto-declares a session global instead of erroring.
		// The flag lives on the Runtime, which is shared with the editor and the CLI,
		// so it is enabled only around this compile — a script must keep erroring on an
		// assignment to an undeclared name. Imports are unaffected either way: the
		// module loader compiles each imported module with its own CompileEnv.
		struct InteractiveGuard
		{
			Runtime &rt;
			explicit InteractiveGuard(Runtime &r) : rt(r) { rt.set_interactive(true); }
			~InteractiveGuard() { rt.set_interactive(false); }
		} lenient{m_runtime};

		return m_runtime.do_string(code);
	}, true, String());
}

void Console::runFile(const QString &path, const std::vector<ModuleRef> &context)
{
	auto bytes = path.toUtf8();
	String file(bytes.constData(), bytes.size());
	execute([this, &file, &context]() -> Variant {
		return m_runtime.run_file(file, context);
	}, false, file);
}

bool Console::runTask(const std::function<void()> &job, const String &file)
{
	return execute([&job]() -> Variant { job(); return Variant(); }, false, file);
}

bool Console::execute(const std::function<Variant()> &job, bool show_result, const String &file)
{
	bool ok = false;
	m_text_written = false;
	m_in_runcode = true;
	struct RunCodeGuard { Console *c; ~RunCodeGuard() { c->m_in_runcode = false; } } _guard{this};
	appendPlainText(QString()); // newline after the input

	// Show a busy cursor while the script runs. Script execution is synchronous
	// on the main thread (the GUI blocks until `do_string` returns), so this is
	// the main visual cue that something is happening — especially useful for
	// long operations such as fitting a model. RAII ensures the cursor is
	// restored even if an exception escapes the try blocks below.
	struct WaitCursorGuard
	{
		WaitCursorGuard()
		{
			QApplication::setOverrideCursor(Qt::WaitCursor);
			// Repaint pending events once so the cursor actually shows before
			// we enter the (blocking) runtime call.
			QApplication::processEvents();
		}
		~WaitCursorGuard() { QApplication::restoreOverrideCursor(); }
	} wait_guard;

	try
	{
		auto result = job();
		ok = true;

		if (show_result && !result.is_null())
		{
			auto s = stringify(result.value());
			appendOutput(s);
		}
	}
	catch (RuntimeError &e)
	{
		// The code called exit(): it stops there, and this is not an error.
		if (m_runtime.exit_requested())
		{
			addPrompt();
			emit codeExecuted();
			return true;
		}
		showError(e.what());
		// The engine copies the error's structured backtrace (the script-side
		// `e.frames` field) onto the exception at the do_string boundary. A
		// single-frame trace is just the inline chunk itself and adds nothing
		// beyond the message, unless it names a file: then it says where the error is.
		if (e.frames.size() > 1 || (!file.empty() && !e.frames.empty()))
		{
			std::vector<TraceEntry> trace;
			trace.reserve(e.frames.size());
			for (const auto &fr : e.frames) {
				trace.push_back({fr.file, fr.line, fr.function});
			}
			showTrace(trace);
		}
	}
	catch (SyntaxError &e)
	{
		// A file's compile error: say which file and line, since the console did not show the code.
		if (!file.empty()) {
			showError(QString("%1, line %2: %3").arg(QString::fromUtf8(file.data(), (int) file.size()))
			          .arg((qlonglong) e.line).arg(QString::fromUtf8(e.what())));
		}
		else {
			showError(e.what());
		}
	}
	catch (std::exception &e)
	{
		showError(e.what());
	}

	addPrompt();
	emit codeExecuted();
	return ok;
}


// ---------------------------------------------------------
//  Output
// ---------------------------------------------------------

void Console::showError(const QString &msg)
{
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);

	QTextCharFormat errorFmt;
	errorFmt.setForeground(Theme::color(ThemeRole::Error));
	cursor.insertText(msg, errorFmt);

	// Reset to default format.
	cursor.insertText("\n", QTextCharFormat());

	setTextCursor(cursor);
	goToEnd();

	// Auto-switch to the Console tab so the user doesn't miss the error.
	showInToolsPanel(this);
}

void Console::showTrace(const std::vector<TraceEntry> &trace, const QString &buffer_key, const QString &buffer_label)
{
	if (trace.empty()) return;

	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);

	insertTrace(cursor, trace, buffer_key, buffer_label);

	setTextCursor(cursor);
	goToEnd();
}


void Console::addPrompt()
{
	// If the last line isn't empty, add a newline first.
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);
	QString lastLine = cursor.block().text();

	if (!lastLine.isEmpty() && document()->characterCount() > 1)
		cursor.insertText("\n");

	insertPrompt(cursor);
	setTextCursor(cursor);
	goToEnd();
}

void Console::reset()
{
	hidePopup();
	clear();

	// runCode() appends a prompt when execution returns: adding one here too would leave two prompts stacked.
	if (!m_in_runcode)
		addPrompt();
}

void Console::insertPrompt(QTextCursor &cursor)
{
	// The prompt in the accent colour; what the user types after it in the normal text colour.
	QTextCharFormat prompt_fmt;
	prompt_fmt.setForeground(Theme::color(ThemeRole::AccentInk));
	prompt_fmt.setFontWeight(QFont::DemiBold);
	cursor.insertText(m_prompt, prompt_fmt);
	cursor.setCharFormat(QTextCharFormat());
	setCurrentCharFormat(QTextCharFormat());
}

void Console::appendOutput(const QString &text)
{
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);
	cursor.insertText(text, QTextCharFormat());
	setTextCursor(cursor);
	goToEnd();
}

void Console::appendNewLine()
{
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);
	cursor.insertText("\n", QTextCharFormat());
	setTextCursor(cursor);
}

void Console::scrollToEnd()
{
	goToEnd();
}


// ---------------------------------------------------------
//  Line manipulation helpers
// ---------------------------------------------------------

QString Console::currentLine() const
{
	// Get the text of the last block and strip the prompt prefix.
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);
	QString line = cursor.block().text();

	if (line.startsWith(m_prompt))
		return line.mid(m_prompt.size());

	return line;
}

void Console::replaceCurrentLine(const QString &text)
{
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);
	cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::MoveAnchor);
	cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
	cursor.removeSelectedText();
	insertPrompt(cursor);
	cursor.insertText(text, QTextCharFormat());
	setTextCursor(cursor);
	goToEnd();
}

void Console::goToEnd()
{
	auto cursor = textCursor();
	cursor.movePosition(QTextCursor::End);
	setTextCursor(cursor);
	auto *sb = verticalScrollBar();
	sb->setValue(sb->maximum());
}

int Console::inputStart() const
{
	// The position right after the prompt on the last block.
	auto block = document()->lastBlock();
	return block.position() + m_prompt.size();
}

} // namespace phonometrica
