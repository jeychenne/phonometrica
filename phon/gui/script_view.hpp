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
#include <vector>
#include <QToolBar>
#include <QAction>
#include <QElapsedTimer>
#include <QPointer>
#include <QLabel>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/gui/view.hpp>
#include <phon/application/script.hpp>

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
	// plugin does (see Runtime::run_file). No value for another script, which runs in the session of the console.
	using ContextProvider = std::function<std::optional<std::vector<ModuleRef>>(const String &path)>;
	void setContextProvider(ContextProvider provider);

	// True while this view's script runs.
	bool isRunning() const { return m_running; }

	// Ask the running script to stop (at its next loop iteration).
	void stop();

	// What the frames of this view's code are attributed to in error traces: the script's path, or for a script
	// that was never saved, a key unique to this view (see Console::locationActivated).
	QString runKey() const;

	// Move the caret to a line (1-based) and focus the editor.
	void goToLine(int line);

	ScriptEditor *editor() const { return m_editor; }

	// The names of the session or of a plugin may have changed: look for the errors of the script again.
	void checkAgain();

	// Crash recovery: the text in the editor, and replacing it with recovered text (the script is then modified).
	QString text() const;
	void restoreText(const QString &text);

signals:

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

	// How this script is named in the rows of an error trace.
	QString traceName() const;

	// The status strip under the editor: the caret's line and column (and the size of the selection), and how the
	// last run ended.
	void updateCursorStatus();

	// The number of errors and hints, in the status strip.
	void updateProblemStatus();

	// The errors of `text`, a version of this script, with the names that it sees when it is run.
	std::vector<ScriptDiagnostic> check(const String &text) const;

	enum class RunStatus { Running, Finished, Stopped, Failed, SyntaxFailed };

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
	bool m_running = false;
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
	bool m_run_finished = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_VIEW_HPP
