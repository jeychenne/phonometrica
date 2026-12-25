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
 * Purpose: View for scripts. This is a tab widget that contains a toolbar, the script editor and a find/replace bar.  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_VIEW_HPP
#define PHONOMETRICA_SCRIPT_VIEW_HPP

#include <functional>
#include <optional>
#include <set>
#include <vector>
#include <QToolBar>
#include <QAction>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QHash>
#include <QPointer>
#include <QLabel>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/gui/view.hpp>
#include <phon/application/script.hpp>

class QMenu;
class QToolButton;

namespace phonometrica {

class ScriptEditor;
class ScriptOutline;
class SearchBar;

class ScriptView : public View
{
	Q_OBJECT

public:

	ScriptView(Runtime &rt, const Handle<Script> &script, QWidget *parent = nullptr);

	~ScriptView() override;

	// ── View interface ─────────────────────────────────

	QString label() const override;
	String path() const override;
	bool isModified() const override;
	bool save() override;
	void discardChanges() override;
	void refreshMetadata() override;
	void execute() override;
	void find() override;
	void replace() override;
	bool supportsFind() const override { return true; }
	void escape() override;
	void undo() override;
	void redo() override;

	// The outline of the script.
	QWidget *inspectorPage() override;
	QString inspectorPageTitle() const override;

	QString helpAnchor() const override { return QStringLiteral("scripting/index"); }

	// ── Script-specific ────────────────────────────────

	Handle<Script> script() const { return m_script; }

	// The modules that the script in the file `path` runs with, if it is a plugin's: Run then does what the command of the
	// plugin does (see Runtime::run_file). No value for another script.
	using ContextProvider = std::function<std::optional<std::vector<ModuleRef>>(const String &path)>;
	void setContextProvider(ContextProvider provider);

	// True while this view's script runs.
	bool isRunning() const { return m_running; }

	// Ask the running script to stop (at its next loop iteration).
	void stop();

	// What the frames of this view's code are attributed to in error traces: the script's path, or for a script
	// that was never saved, a key unique to this view (see Console::locationActivated).
	QString runKey() const;

	// A run of the whole script starts afresh: it sees neither the console nor the earlier runs. The selection, a section
	// or a function runs with the variables that the script has at this point (see Runtime::run_scoped). execute() runs
	// the selection if there is one.
	void runScript();
	void runSelection();
	void runSection();
	// Ask for the arguments of the function at the caret, and call it.
	void runFunction();
	// Run the selection or the script in the session of the console, where its variables remain.
	void runInConsole();

	// Run the whole script with the debugger (see ScriptDebugger): it pauses at the breakpoints, or at its first statement
	// if there are none, and at the error that would end it.
	void debug();

	// The first and the last line (0-based) of the section at `line`, i.e. those between two comments that start with
	// `##`, or {-1, -1} if the script has no sections.
	std::pair<int, int> sectionAt(int line) const;

	// The variables of the script after its last run. The last run may have used those of the console instead.
	const ScriptScope &scope() const { return m_scope; }
	bool ranInConsole() const { return m_ran_in_console; }

	// The name of the file, or that of a script that was never saved, without the mark of the modified scripts.
	QString name() const;

	// Move the caret to a line (1-based) and focus the editor.
	void goToLine(int line);

	ScriptEditor *editor() const { return m_editor; }

	// The names of the session or of a plugin may have changed: look for the errors of the script again.
	void checkAgain();

	// Crash recovery: the text in the editor, and replacing it with recovered text (the script is then modified).
	QString text() const;
	void restoreText(const QString &text);

signals:

	// The metadata of the script was read again from its text (see Script::merge_metadata).
	void metadataChanged();

	// A run ended (normally, with an error or stopped).
	void scriptFinished();

	// The number of errors or hints was clicked in the status strip: show their list.
	void problemsRequested();

	// Search all the scripts for a text (which may be empty).
	void scriptSearchRequested(const QString &text);

	// The script that was run has errors that prevent it from starting (see ScriptEditor::showStartErrors).
	void startFailed();

protected:

	bool eventFilter(QObject *obj, QEvent *event) override;
	void showEvent(QShowEvent *event) override;

private slots:

	void onModification();
	void onGoToLine();
	void onIndentSelection();
	void onUnindentSelection();
	void onViewBytecode();
	void onToggleHints(bool checked);
	void onToggleErrorChecking(bool checked);
	void onFind(bool forward);
	void onReplace();
	void onReplaceAll();

private:

	bool replacementFor(const QString &matched, QString &result);

	void startSearch();

	// The search bar has changed: give its text to the editor.
	void updateSearch();

	// Show the number of matches.
	void showMatches();

	void setupUi();

	void setRunning(bool running);

	// Debugger.
	void setupDebugger();
	void continueOrDebug();
	void updateDebugger();

	// Read the file of the script again if another program has modified it (see m_disk_text). If the script has changes that
	// were not saved, the user is asked first, once the view is visible.
	void watchFile();
	void checkFile();

	// Replace the text of the editor. Only the part that differs is, so that the caret, the folds and the view stay in place.
	void replaceText(const QString &text);

	// The script in its file is the one in the editor.
	void setUnmodified();

	// The status strip under the editor: the caret's line and column (and the size of the selection), and how the
	// last run ended.
	void updateCursorStatus();

	// The number of errors and hints, in the status strip.
	void updateProblemStatus();

	// Script: a new run. Part: a part of the script, with its variables. Console: in the session of the console.
	enum class RunMode { Script, Part, Console };

	// Run `chunks`, one after the other. If `call` is not empty, the last one is this call, and its result is displayed.
	void run(RunMode mode, const QStringList &chunks, const QString &call = QString(), bool debug = false);

	// The selection, or the lines in [first, last], preceded by blank lines and spaces that stand for the text before it,
	// so that an error is reported at its line and column in the script.
	QString selectedCode() const;
	QString codeOfLines(int first, int last) const;

	// The modules of the plugin of the script, if there is one.
	std::vector<ModuleRef> context() const;

	// Tell the user why a command does nothing, next to the caret.
	void showNearCaret(const QString &message);

	// The errors of `text`, a version of this script, with the names that it sees when it is run.
	std::vector<ScriptDiagnostic> check(const String &text, std::set<int> *statement_lines = nullptr) const;

	enum class RunStatus { Running, Paused, Finished, Stopped, Failed, SyntaxFailed };

	// `line` (1-based) makes the status a link to that line of the script; for a failed run, -1 says the error is in
	// another file and 0 that its place is unknown. `details` goes in the tooltip.
	void setRunStatus(RunStatus status, int line = 0, const QString &details = QString());

	// Remove the message of a successful run, after a while or when the script is edited. Errors and the line where a
	// script was stopped stay until the next run: they link to the line to fix.
	void clearFinishedStatus();

	Runtime &m_runtime;
	Handle<Script> m_script;
	ContextProvider m_context_provider;

	ScriptEditor *m_editor = nullptr;
	// Created when the inspector first asks for it, and then a child of the inspector.
	QPointer<ScriptOutline> m_outline;
	SearchBar *m_searchbar = nullptr;
	QToolBar *m_toolbar = nullptr;

	QAction *m_save_action = nullptr;
	QAction *m_run_action = nullptr;
	QToolButton *m_run_button = nullptr;
	QMenu *m_run_menu = nullptr;
	QAction *m_debug_action = nullptr;    // Debug, then Continue
	QAction *m_continue_action = nullptr; // Pause while the script runs
	QList<QAction *> m_step_actions;
	QAction *m_stop_action = nullptr;     // in the scripts other than the one that runs
	QString m_breakpoint_key;             // the name under which the debugger has the breakpoints of the script
	bool m_running = false;
	ScriptScope m_scope;
	bool m_ran_in_console = false;
	QHash<QString, QStringList> m_arguments; // of the functions that were run alone, by name
	QAction *m_hint_action = nullptr;
	QAction *m_error_action = nullptr;
	QAction *m_script_hint_action = nullptr;
	QList<QAction *> m_shortcut_actions; // the actions of the menus that have a shortcut

	QLabel *m_position_label = nullptr;
	QLabel *m_problem_label = nullptr;
	QLabel *m_hint_label = nullptr;
	QLabel *m_run_label = nullptr;
	int m_run_status_line = 0;
	QElapsedTimer m_run_timer;
	QTimer *m_run_status_timer = nullptr;

	// The file of the script as it was last read, written, or left aside by the user.
	String m_disk_text;
	QFileSystemWatcher m_watcher;
	QTimer *m_watch_timer = nullptr; // programs often write a file in several steps
	bool m_asking = false;
	bool m_run_finished = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_VIEW_HPP
