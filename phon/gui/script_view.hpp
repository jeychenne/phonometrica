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

#include <QToolBar>
#include <QAction>
#include <QElapsedTimer>
#include <QLabel>
#include <phon/runtime.hpp>
#include <phon/gui/view.hpp>
#include <phon/application/script.hpp>

namespace phonometrica {

class ScriptEditor;
class SearchBar;
class Console;

class ScriptView : public View
{
	Q_OBJECT

public:

	ScriptView(Runtime &rt, Console *console, const Handle<Script> &script, QWidget *parent = nullptr);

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

	QString helpAnchor() const override { return QStringLiteral("scripting/index"); }

	// ── Script-specific ────────────────────────────────

	Handle<Script> script() const { return m_script; }

	// True while this view's script runs.
	bool isRunning() const { return m_running; }

	// Ask the running script to stop (at its next loop iteration).
	void stop();

	// What the frames of this view's code are attributed to in error traces: the script's path, or for a script
	// that was never saved, a key unique to this view (see Console::locationActivated).
	QString runKey() const;

	// Move the caret to a line (1-based) and focus the editor.
	void goToLine(int line);

	// Crash recovery: the text in the editor, and replacing it with recovered text (the script is then modified).
	QString text() const;
	void restoreText(const QString &text);

signals:

	// A run ended (normally, with an error or stopped).
	void scriptFinished();

protected:

	bool eventFilter(QObject *obj, QEvent *event) override;

private slots:

	void onModification();
	void onCommentSelection();
	void onUncommentSelection();
	void onIndentSelection();
	void onUnindentSelection();
	void onViewBytecode();
	void onToggleHints(bool checked);
	void onToggleErrorChecking(bool checked);
	void onFind();
	void onReplace();
	void onReplaceAll();

private:

	bool replacementForSelection(QString &result);

	void setupUi();

	void setRunning(bool running);

	// How this script is named in the rows of an error trace.
	QString traceName() const;

	// The status strip under the editor: the caret's line and column (and the size of the selection), and how the
	// last run ended.
	void updateCursorStatus();

	enum class RunStatus { Running, Finished, Stopped, Failed, SyntaxFailed };

	// `line` (1-based) makes the status a link to that line of the script; for a failed run, -1 says the error is in
	// another file and 0 that its place is unknown. `details` goes in the tooltip.
	void setRunStatus(RunStatus status, int line = 0, const QString &details = QString());

	Runtime &m_runtime;
	Console *m_console;
	Handle<Script> m_script;

	ScriptEditor *m_editor = nullptr;
	SearchBar *m_searchbar = nullptr;
	QToolBar *m_toolbar = nullptr;

	QAction *m_save_action = nullptr;
	QAction *m_run_action = nullptr;
	bool m_running = false;
	QAction *m_hint_action = nullptr;
	QAction *m_error_action = nullptr;

	QLabel *m_position_label = nullptr;
	QLabel *m_run_label = nullptr;
	int m_run_status_line = 0;
	QElapsedTimer m_run_timer;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_VIEW_HPP
