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
 * Purpose: debugger of the script editor: breakpoints, steps, and the state of a script during a pause.               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_DEBUGGER_HPP
#define PHONOMETRICA_SCRIPT_DEBUGGER_HPP

#include <map>
#include <optional>
#include <set>
#include <QList>
#include <QObject>
#include <QString>
#include <phon/engine/vm/debugger.hpp>
#include <phon/runtime.hpp>

class QEventLoop;

namespace phonometrica {

// The debugger of the script editor. There is one for the application, since only one script runs at a time. A script is
// identified by the key of its view (ScriptView::runKey): the path of its file, or a text of its own if it has none.
class ScriptDebugger final : public QObject
{
	Q_OBJECT

public:

	using Action = Debugger::Action;
	using Reason = Debugger::Reason;

	static ScriptDebugger &instance();

	// --- Breakpoints ---

	// The lines, from 1, where a script pauses when it is debugged, or when a script that is debugged imports it. They are
	// kept until the application is closed.
	std::set<int> breakpoints(const QString &script) const;
	void setBreakpoints(const QString &script, std::set<int> lines);
	void removeAllBreakpoints();
	bool hasBreakpoints() const { return !m_breakpoints.empty(); }

	bool pauseOnErrors() const { return m_debugger.pause_on_errors; }
	void setPauseOnErrors(bool value) { m_debugger.pause_on_errors = value; }

	// --- Run ---

	// The next run of `script` is debugged, until end() is called. If there are no breakpoints, it pauses at its first
	// statement.
	void begin(Runtime &rt, const QString &script, const ScriptScope &scope);
	void end();

	bool isActive() const { return m_runtime != nullptr; }
	bool isPaused() const { return m_paused; }

	// The number of pauses since begin().
	int pauseCount() const { return m_pause_count; }

	// --- During a pause ---

	struct Frame
	{
		QString function;    // empty at the top level of a script
		QString script;
		int line = 0;
		bool visible = true; // false for a function of the application: there is nothing to show
	};

	Reason reason() const { return m_reason; }

	// The error, if it is the reason of the pause.
	const QString &message() const { return m_message; }

	// The functions that are being executed, the innermost first.
	const QList<Frame> &frames() const { return m_frames; }

	// The one that the user looks at.
	int frame() const { return m_frame; }
	void selectFrame(int index);

	using Variables = std::vector<std::pair<String, Variant>>;

	// The variables of the selected function, and those of its script.
	Variables localVariables() const;
	Variables scriptVariables() const;

	// The value of a name in the selected function, on one line, if it is a variable that is known in `script`.
	QString describe(const QString &name, const QString &script) const;

	void resume(Action action);

	// Stop the script, during a pause or not.
	void stop();

	// Pause at the next statement.
	void requestPause() { m_debugger.request_pause(); }

	// While a script is debugged, the window ignores the mouse and the keyboard, apart from the widgets and the actions
	// that are allowed here, and only during a pause, unless `always` is true. The widgets inside an allowed one are
	// allowed too.
	static void allowInput(QObject *object, bool always = false);
	bool acceptsInput(const QObject *object) const;

	static bool isSameScript(const QString &a, const QString &b);

signals:

	void breakpointsChanged();

	void started();
	void paused();
	void frameSelected();
	void resumed();
	void ended();

	// A message for the user, about the run.
	void notified(const QString &message);

private:

	ScriptDebugger();

	Action pause(const Debugger::Pause &pause);

	// Give the breakpoints to the engine.
	void updateEngine();

	Debugger m_debugger;
	std::map<QString, std::set<int>> m_breakpoints;
	Runtime *m_runtime = nullptr;       // during a run
	const ScriptScope *m_scope = nullptr;
	QString m_script;
	QList<Frame> m_frames;
	QString m_message;
	Reason m_reason = Reason::Step;
	int m_frame = 0;
	int m_pause_count = 0;
	bool m_paused = false;
	bool m_dialog_notified = false;
	bool m_resumed = false;             // the user has chosen m_action
	Action m_action = Action::Continue;
	QEventLoop *m_loop = nullptr;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_DEBUGGER_HPP
