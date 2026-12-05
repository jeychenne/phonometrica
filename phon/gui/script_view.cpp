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

#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <phon/gui/file_dialog.hpp>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QTimer>
#include <QKeyEvent>
#include <QShortcut>
#include <QApplication>
#include <QToolButton>
#include <QDialog>
#include <QPointer>
#include <phon/gui/script_view.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/gui/console.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/project.hpp>
#include <phon/application/macros.hpp>
#include <phon/file.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/error.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>

namespace phonometrica {

ScriptView::ScriptView(Runtime &rt, Console *console, const Handle<Script> &script, QWidget *parent) :
	View(parent), m_runtime(rt), m_console(console), m_script(script)
{
	setupUi();

	if (script->has_path())
	{
		if (!filesystem::is_file(script->path()))
		{
			QMessageBox::critical(this, tr("Invalid script"),
				tr("This file doesn't exist: %1").arg(
					QString::fromUtf8(script->path().data(), (int) script->path().size())));
			return;
		}

		auto content = File::read_all(script->path());
		m_editor->setText(QString::fromUtf8(content.data(), (int) content.size()));
	}

	connect(m_editor, &ScriptEditor::contentModified, this, &ScriptView::onModification);
}

void ScriptView::setupUi()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// ── Toolbar ────────────────────────────────────

	m_toolbar = new QToolBar(this);
	ToolbarKit::setupViewToolbar(m_toolbar);

	m_save_action = m_toolbar->addAction(Theme::icon(":/icons/save.svg"),
		tr("Save script (" CTRL_KEY "S)"));
	m_save_action->setEnabled(false);
	connect(m_save_action, &QAction::triggered, this, [this]() { save(); });

	ToolbarKit::addGap(m_toolbar);

	// Run: the small accent circle of the concordance view's Play button. While the script runs it becomes a Stop
	// button (see setRunning).
	m_run_action = m_toolbar->addAction(QString());
	if (auto *run_button = qobject_cast<QToolButton *>(m_toolbar->widgetForAction(m_run_action)))
	{
		run_button->setObjectName(QStringLiteral("playButtonSmall"));
		run_button->setFixedSize(30, 30);
		run_button->setIconSize(QSize(14, 14));
	}
	connect(m_run_action, &QAction::triggered, this, [this]() {
		if (m_running)
			stop();
		else
			execute();
	});
	setRunning(false);

	m_hint_action = m_toolbar->addAction(Theme::icon(":/icons/info.svg"),
		tr("Activate auto-completion and call tips"));
	m_hint_action->setCheckable(true);
	bool autohints = false;
	try { autohints = Settings::get_boolean("autohints"); } catch (...) { }
	m_hint_action->setChecked(autohints);
	connect(m_hint_action, &QAction::toggled, this, &ScriptView::onToggleHints);

	m_error_action = m_toolbar->addAction(Theme::icon(":/icons/circle-x.svg"),
		tr("Highlight syntax errors as you type"));
	m_error_action->setCheckable(true);
	bool error_checking = true;
	try { error_checking = Settings::get_boolean("error_checking"); } catch (...) { }
	m_error_action->setChecked(error_checking);
	connect(m_error_action, &QAction::toggled, this, &ScriptView::onToggleErrorChecking);

	auto *bytecode_action = m_toolbar->addAction(Theme::icon(":/icons/binary.svg"),
		tr("View bytecode"));
	connect(bytecode_action, &QAction::triggered, this, &ScriptView::onViewBytecode);

	ToolbarKit::addGap(m_toolbar);

	auto *indent_action = m_toolbar->addAction(Theme::icon(":/icons/arrow-right-to-line.svg"),
		tr("Indent line or selection"));
	connect(indent_action, &QAction::triggered, this, &ScriptView::onIndentSelection);

	auto *unindent_action = m_toolbar->addAction(Theme::icon(":/icons/arrow-left-to-line.svg"),
		tr("Unindent line or selection"));
	connect(unindent_action, &QAction::triggered, this, &ScriptView::onUnindentSelection);

	auto *comment_action = m_toolbar->addAction(Theme::icon(":/icons/toggle-left.svg"),
		tr("Comment line or selection"));
	connect(comment_action, &QAction::triggered, this, &ScriptView::onCommentSelection);

	auto *uncomment_action = m_toolbar->addAction(Theme::icon(":/icons/toggle-right.svg"),
		tr("Uncomment line or selection"));
	connect(uncomment_action, &QAction::triggered, this, &ScriptView::onUncommentSelection);

	// ── Right-aligned help button ─────────────────────
	auto *spacer = new QWidget(this);
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	m_toolbar->addWidget(spacer);

	auto *help_action = m_toolbar->addAction(Theme::icon(":/icons/circle-help.svg"),
		tr("Help"));
	connect(help_action, &QAction::triggered, this, [this]() {
		HelpBrowser::showPage(helpAnchor(), this);
	});

	layout->addWidget(m_toolbar);

	// ── Editor ─────────────────────────────────────

	m_editor = new ScriptEditor(this);
	m_editor->setRuntime(&m_runtime);
	m_editor->activateHints(autohints);
	m_editor->activateErrorChecking(error_checking);
	layout->addWidget(m_editor, 1);

	// ── Search bar ─────────────────────────────────

	m_searchbar = new SearchBar(this);
	layout->addWidget(m_searchbar);

	connect(m_searchbar, &SearchBar::findRequested, this, &ScriptView::onFind);
	connect(m_searchbar, &SearchBar::replaceRequested, this, &ScriptView::onReplace);
	connect(m_searchbar, &SearchBar::replaceAllRequested, this, &ScriptView::onReplaceAll);

	// Intercept keyboard shortcuts before QScintilla swallows them.
	m_editor->installEventFilter(this);

	// QShortcuts handle Ctrl+F / Ctrl+H when a non-QScintilla child (e.g. the
	// search bar) has focus.  The event filter above handles the QScintilla case.
	auto *findShortcut = new QShortcut(QKeySequence::Find, this);
	findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(findShortcut, &QShortcut::activated, this, &ScriptView::find);

	auto *replaceShortcut = new QShortcut(QKeySequence(tr("Ctrl+H")), this);
	replaceShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(replaceShortcut, &QShortcut::activated, this, &ScriptView::replace);

	// Defer focus: setFocus() during construction is ignored because the widget
	// is not yet visible. Posting to the next event-loop tick lets Qt process
	// the show event first, so Scintilla can accept the focus.
	QTimer::singleShot(0, m_editor, [this]() { m_editor->setFocus(); });
}


// ─────────────────────────────────────────────────
//  Save
// ─────────────────────────────────────────────────

bool ScriptView::save()
{
	bool firstSave = !m_script->has_path();

	if (firstSave)
	{
		auto path = getSaveFileName(this, tr("Save script as..."),
			tr("Phonometrica script (*.phon)"),
			defaultSaveName(m_script->label(), QStringLiteral(".phon")));

		if (path.isEmpty())
			return false;

		auto bytes = path.toUtf8();
		m_script->set_path(String(bytes.constData(), bytes.size()), false);
	}

	auto text = m_editor->text().toUtf8();
	m_script->set_content(String(text.constData(), text.size()), true);
	m_script->save();

	if (firstSave)
	{
		// Register the script with the project so it appears in the file manager.
		auto *project = Project::get();
		m_script->parent()->append(handle_cast<Element>(m_script), false);
		project->register_file(m_script->path(), handle_cast<Document>(m_script));
		project->modify();
		emit addedToProject();
	}

	m_save_action->setEnabled(false);
	m_script->discard_changes();
	emit titleChanged(label());
	return true;
}


// ─────────────────────────────────────────────────
//  Execute
// ─────────────────────────────────────────────────

// While a script runs: let the Stop button and the windows of the script's own dialogs receive input, stop the script
// on Escape, and ignore every other input to the application's windows (see ScriptView::execute).
class ScriptRunFilter final : public QObject
{
public:

	ScriptRunFilter(ScriptView *view, QToolButton *stop_button) : m_view(view), m_stop_button(stop_button) { }

	bool yielding = false;

protected:

	bool eventFilter(QObject *obj, QEvent *event) override
	{
		switch (event->type())
		{
			case QEvent::MouseButtonPress:
			case QEvent::MouseButtonRelease:
			case QEvent::MouseButtonDblClick:
			case QEvent::KeyPress:
			case QEvent::KeyRelease:
			case QEvent::ShortcutOverride:
			case QEvent::Shortcut:
			case QEvent::ContextMenu:
			case QEvent::Drop:
			case QEvent::DragEnter:
			case QEvent::DragMove:
			case QEvent::TouchBegin:
			case QEvent::TouchUpdate:
			case QEvent::TouchEnd:
			case QEvent::TabletPress:
			case QEvent::TabletRelease:
			case QEvent::Close:
				break;
			default:
				return false;
		}

		// Escape is a shortcut of the window: Qt turns the key press into a ShortcutOverride for the focus widget, then
		// a Shortcut for the action. Shortcuts of the window's actions (Ctrl+Q, Ctrl+K...) go to QAction objects.
		bool escape = false;
		if (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)
			escape = static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape;
		else if (event->type() == QEvent::Shortcut)
			escape = static_cast<QShortcutEvent *>(event)->key() == QKeySequence(Qt::Key_Escape);

		if (!obj->isWidgetType())
		{
			if (event->type() != QEvent::Shortcut)
				return false;
			if (escape)
				m_view->stop();
			return true;
		}

		auto *widget = static_cast<QWidget *>(obj);
		if (widget == m_stop_button)
			return false;

		// Only the user closes windows; other widgets get Close when code closes them.
		if (event->type() == QEvent::Close && !widget->isWindow())
			return false;

		// Dialogs and message boxes the script opened.
		auto *window = widget->window();
		if (qobject_cast<QDialog *>(window))
			return false;

		if (escape)
		{
			m_view->stop();
			// Claim the key so that no shortcut runs: the key press then arrives here and is dropped.
			if (event->type() == QEvent::ShortcutOverride)
				event->accept();
		}

		// A Close on a window (the main window's close button) is refused rather than dropped.
		if (event->type() == QEvent::Close)
			event->ignore();

		return true;
	}

private:

	ScriptView *m_view;
	QPointer<QToolButton> m_stop_button;
};

void ScriptView::execute()
{
	QString code;
	if (m_editor->hasSelectedText())
		code = m_editor->selectedText();
	else
		code = m_editor->text();

	// A second Run while a script is running (from code: the run blocks user input) stops it instead.
	if (m_running)
	{
		stop();
		return;
	}

	// The script runs on the GUI thread, but the interpreter yields to Qt every 50 ms or so (at loop iterations): the
	// window repaints, output appears as it is printed, and the Run button, now a Stop button, stays clickable. Any
	// other input to the main window and its docks is ignored until the run ends, so the user cannot close a document,
	// edit the project or start another script while this one uses them; dialogs opened by the script still work.
	// Native calls (a model fit, for instance) do not yield: the window waits until they return. RAII restores
	// everything, whatever way the run ends.
	struct RunGuard
	{
		ScriptView *view;
		Runtime &rt;
		ScriptRunFilter filter;

		RunGuard(ScriptView *v, Runtime &r, QToolButton *stop_button) : view(v), rt(r), filter(v, stop_button)
		{
			view->setRunning(true);
			QApplication::setOverrideCursor(Qt::BusyCursor);
			qApp->installEventFilter(&filter);
			rt.set_yield_hook([this]() {
				if (filter.yielding)
					return;
				filter.yielding = true;
				QApplication::processEvents(QEventLoop::AllEvents, 30);
				filter.yielding = false;
			}, 50);
			// Show the Stop button and the cursor before the run starts.
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		}

		~RunGuard()
		{
			rt.set_yield_hook(nullptr);
			qApp->removeEventFilter(&filter);
			QApplication::restoreOverrideCursor();
			view->setRunning(false);
			emit view->scriptFinished();
		}
	} run_guard(this, m_runtime, qobject_cast<QToolButton *>(m_toolbar->widgetForAction(m_run_action)));

	// Redirect `print` output and the scripting `clear()` target to the
	// OutputPanel while running a script. Console output (typed
	// interactively) is unaffected because it goes through Console::runCode.
	//
	// Both callbacks are saved and restored together. A lightweight scope
	// guard ensures restoration even if an unexpected exception escapes
	// the catch blocks below — otherwise the runtime would be left with
	// dangling lambdas capturing the OutputPanel pointer.
	auto oldPrint = m_runtime.output_hook();
	auto oldClear = m_runtime.clear_output_hook();

	struct Restore
	{
		Runtime &rt;
		decltype(oldPrint) &p;
		decltype(oldClear) &c;
		~Restore() { rt.set_output_hook(std::move(p)); rt.set_clear_output_hook(std::move(c)); }
	} restore{ m_runtime, oldPrint, oldClear };

	auto *output = OutputPanel::instance();
	if (output)
	{
		m_runtime.set_output_hook([output](std::string_view s) {
			auto qs = QString::fromUtf8(s.data(), (int) s.size());
			output->appendText(qs);
		});
		m_runtime.set_clear_output_hook([output] {
			output->clear();
		});
	}

	auto bytes = code.toUtf8();

	// If the script has a saved path, pass it through so get_script_path()
	// inside the chunk returns the file's location and import-relative
	// resolution works. For an unsaved buffer we pass an empty path, which
	// matches the legacy do_string(code) behaviour.
	String chunk_path = m_script->has_path() ? m_script->path() : String();

	try
	{
		// The two-argument do_string attributes the in-memory buffer to its
		// saved file: get_script_path() returns it, imports resolve relative
		// to it, and error frames carry it. Empty path (unsaved buffer)
		// behaves like plain do_string.
		m_runtime.do_string(String(bytes.constData(), bytes.size()), chunk_path);
	}
	catch (RuntimeError &e)
	{
		// Stopped by the user: not an error. Say where it stopped, next to the script's output.
		if (QString::fromUtf8(e.what()).startsWith(QStringLiteral("[Interrupt]")))
		{
			if (auto *panel = OutputPanel::instance())
				panel->appendText(tr("Script stopped at line %1.\n").arg(e.line));
			return;
		}

		// Pick the deepest frame whose file matches this editor's buffer for
		// the in-editor highlight. Without this, e.line_no() (== innermost
		// throw line) gets blindly applied here even when the throw actually
		// happened in an imported module — highlighting a random line in the
		// open file. Walking the trace innermost-out lets us land on the
		// deepest line that's actually visible to the user; if no frame is
		// in this buffer, we skip the highlight entirely.
		//
		// The buffer runs through do_string, which has no chunk path (A4
		// leftover: get_script_path for saved buffers), so frames belonging
		// to THIS buffer come back with file == "". Frames from imported
		// modules carry their real path. Hence: an empty-file frame is the
		// buffer; a frame matching the saved path is also the buffer (ready
		// for when the chunk path flows through).
		std::vector<TraceEntry> trace;
		trace.reserve(e.frames.size());
		for (const auto &fr : e.frames) {
			trace.push_back({fr.file, fr.line, fr.function});
		}
		std::string this_file(chunk_path.data(), size_t(chunk_path.size()));
		int highlight_line = 0;
		for (const auto &entry : trace)
		{
			if (entry.file.empty() || entry.file == this_file)
			{
				highlight_line = int(entry.line);
				break;
			}
		}

		if (highlight_line > 0) {
			m_editor->showError(highlight_line);
		}
		else if (trace.empty()) {
			// Pre-trace fallback: nothing better to go on than the recorded
			// line. Will be wrong for cross-file throws but matches the
			// historical behaviour.
			m_editor->showError(int(e.line));
		}
		// else: error is in some other file; the console trace below tells
		// the user where to look — better silence than misleading highlight.

		if (m_console)
		{
			m_console->appendNewLine();
			m_console->showError(QString("Error at line %1").arg(e.line));
			m_console->showError(e.what());
			m_console->showTrace(trace);
			m_console->addPrompt();
		}
	}
	catch (std::exception &e)
	{
		if (m_console)
		{
			m_console->appendNewLine();
			m_console->showError(e.what());
			m_console->addPrompt();
		}
	}

	// `restore` and `run_guard` destructors put the output callbacks, the yield hook, the event filter, the cursor
	// and the Run button back in place.
}


void ScriptView::stop()
{
	if (m_running)
		m_runtime.request_interrupt();
}

void ScriptView::setRunning(bool running)
{
	m_running = running;
	if (running)
	{
		m_run_action->setIcon(Theme::icon(QStringLiteral(":/icons/stop-filled.svg"), ThemeRole::OnAccent));
		m_run_action->setText(tr("Stop script"));
		m_run_action->setToolTip(tr("Stop script (Esc)"));
		m_run_action->setProperty("paletteIcon", QVariant::fromValue(Theme::icon(QStringLiteral(":/icons/square.svg"))));
	}
	else
	{
		m_run_action->setIcon(Theme::icon(QStringLiteral(":/icons/play-filled.svg"), ThemeRole::OnAccent));
		m_run_action->setText(tr("Run script"));
		m_run_action->setToolTip(tr("Run script or selection (" CTRL_KEY RETURN_KEY ")"));
		m_run_action->setProperty("paletteIcon", QVariant::fromValue(Theme::icon(QStringLiteral(":/icons/play.svg"))));
	}
}


// ─────────────────────────────────────────────────
//  Modification tracking
// ─────────────────────────────────────────────────

void ScriptView::onModification()
{
	if (!m_script->modified())
	{
		m_script->set_pending_modifications();
		m_save_action->setEnabled(true);
		emit titleChanged(label());
		emit modificationChanged(true);
	}
}

bool ScriptView::isModified() const
{
	return m_script->modified();
}

void ScriptView::discardChanges()
{
	if (m_script->has_path())
		m_script->reload();
	else
		m_script->discard_changes();
}

QString ScriptView::label() const
{
	auto lbl = m_script->label();
	auto qlbl = tabLabel(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	if (m_script->modified())
		qlbl += QStringLiteral(" *");
	return qlbl;
}

String ScriptView::path() const
{
	return m_script->path();
}


// ─────────────────────────────────────────────────
//  Toolbar actions
// ─────────────────────────────────────────────────

void ScriptView::onCommentSelection()
{
	m_editor->addStartCharacter(QStringLiteral("# "));
}

void ScriptView::onUncommentSelection()
{
	m_editor->removeStartCharacter(QStringLiteral("# "));
}

void ScriptView::onIndentSelection()
{
	m_editor->addStartCharacter(QStringLiteral("\t"));
}

void ScriptView::onUnindentSelection()
{
	m_editor->removeStartCharacter(QStringLiteral("\t"));
}

void ScriptView::onToggleHints(bool checked)
{
	m_editor->activateHints(checked);
}

void ScriptView::onToggleErrorChecking(bool checked)
{
	m_editor->activateErrorChecking(checked);
}

void ScriptView::onViewBytecode()
{
	try
	{
		// Runtime::disassemble compiles the buffer against the live session
		// (so names registered by the app resolve) and returns the listing
		// without running the chunk.
		auto code = m_editor->text().toUtf8();
		auto listing = m_runtime.disassemble(String(code.constData(), code.size()));
		auto text = QString::fromUtf8(listing.data(), (int) listing.size());

		// Show in a simple dialog.
		QDialog dlg(this);
		dlg.setWindowTitle(tr("Bytecode viewer"));
		dlg.resize(700, 400);
		auto *layout = new QVBoxLayout(&dlg);
		auto *view = new QPlainTextEdit(&dlg);
		view->setReadOnly(true);
		view->setPlainText(text);
		view->setFont(codeFont());
		layout->addWidget(view);
		dlg.exec();
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Syntax error"), e.what());
	}
}


// ─────────────────────────────────────────────────
//  Find / Replace
// ─────────────────────────────────────────────────

bool ScriptView::eventFilter(QObject *obj, QEvent *event)
{
	if (obj == m_editor)
	{
		if (event->type() == QEvent::ShortcutOverride)
		{
			// QScintilla accepts ShortcutOverride for many key combos,
			// preventing Qt from dispatching them as shortcuts. We claim
			// Ctrl+F and Ctrl+H here so QScintilla never sees them; they
			// will arrive as a normal KeyPress which we handle below.
			auto *ke = static_cast<QKeyEvent *>(event);
			if (ke->matches(QKeySequence::Find) ||
				(ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_H))
			{
				event->accept();
				return true;
			}
		}
		else if (event->type() == QEvent::KeyPress)
		{
			auto *ke = static_cast<QKeyEvent *>(event);
			if (ke->matches(QKeySequence::Find))
			{
				find();
				return true;
			}
			if (ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_H)
			{
				replace();
				return true;
			}
		}
	}
	return QWidget::eventFilter(obj, event);
}

void ScriptView::find()
{
	m_searchbar->setSearch();
}

void ScriptView::replace()
{
	m_searchbar->setSearchAndReplace();
}

void ScriptView::escape()
{
	m_searchbar->hide();
	m_editor->setFocus();
}

void ScriptView::undo()
{
	m_editor->undo();
}

void ScriptView::redo()
{
	m_editor->redo();
}

void ScriptView::onFind()
{
	auto needle = m_searchbar->searchText();
	if (needle.isEmpty())
		return;

	bool isRegex = m_searchbar->usesRegex();
	bool caseSensitive = m_searchbar->isCaseSensitive();

	// findFirst: expr, re, cs, wo, wrap, forward
	bool found = m_editor->findFirst(needle, isRegex, caseSensitive,
		false /*wholeWord*/, true /*wrap*/, true /*forward*/);

	if (!found)
		QMessageBox::information(this, tr("Find"), tr("Text not found!"));
}

void ScriptView::onReplace()
{
	auto needle = m_searchbar->searchText();
	auto replacement = m_searchbar->replacementText();
	if (needle.isEmpty())
		return;

	// If there is a current match (selection), replace it first.
	if (m_editor->hasSelectedText())
		m_editor->replace(replacement);

	// Then find the next occurrence.
	onFind();
}

void ScriptView::onReplaceAll()
{
	auto needle = m_searchbar->searchText();
	auto replacement = m_searchbar->replacementText();
	if (needle.isEmpty())
		return;

	bool isRegex = m_searchbar->usesRegex();
	bool caseSensitive = m_searchbar->isCaseSensitive();

	int count = 0;

	// Start from the beginning of the document.
	bool found = m_editor->findFirst(needle, isRegex, caseSensitive,
		false /*wholeWord*/, false /*wrap*/, true /*forward*/,
		0 /*line*/, 0 /*index*/);

	while (found)
	{
		m_editor->replace(replacement);
		count++;
		found = m_editor->findNext();
	}

	if (count == 0)
		QMessageBox::information(this, tr("Replace"), tr("Text not found!"));
	else
		onModification();
}

} // namespace phonometrica
