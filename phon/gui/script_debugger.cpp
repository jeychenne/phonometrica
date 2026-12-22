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

#include <QApplication>
#include <QCursor>
#include <QEventLoop>
#include <QFileInfo>
#include <QPointer>
#include <QProgressDialog>
#include <QWidget>
#include <phon/gui/script_debugger.hpp>
#include <phon/gui/value_inspector.hpp>

namespace phonometrica {

static const char *const ALLOWED = "debuggerInput";

static bool has_file(const QString &script)
{
	return !script.startsWith(QLatin1String("untitled:"));
}

// The key of the breakpoints of a script.
static QString place_of(const QString &script)
{
	if (!has_file(script))
		return script;
	const QString path = QFileInfo(script).canonicalFilePath();
	return path.isEmpty() ? script : path;
}

ScriptDebugger &ScriptDebugger::instance()
{
	// It is not destroyed: views may use it until the application ends.
	static auto *debugger = new ScriptDebugger;
	return *debugger;
}

ScriptDebugger::ScriptDebugger()
{
	m_debugger.on_pause = [this](const Debugger::Pause &p) { return pause(p); };
}

bool ScriptDebugger::isSameScript(const QString &a, const QString &b)
{
	return a == b || (has_file(a) && has_file(b) && place_of(a) == place_of(b));
}

std::set<int> ScriptDebugger::breakpoints(const QString &script) const
{
	auto it = m_breakpoints.find(place_of(script));
	return it == m_breakpoints.end() ? std::set<int>() : it->second;
}

void ScriptDebugger::setBreakpoints(const QString &script, std::set<int> lines)
{
	const QString key = place_of(script);
	auto it = m_breakpoints.find(key);
	if (it == m_breakpoints.end() ? lines.empty() : it->second == lines)
		return;
	if (lines.empty())
		m_breakpoints.erase(it);
	else
		m_breakpoints[key] = std::move(lines);
	updateEngine();
	emit breakpointsChanged();
}

void ScriptDebugger::removeAllBreakpoints()
{
	if (m_breakpoints.empty())
		return;
	m_breakpoints.clear();
	updateEngine();
	emit breakpointsChanged();
}

void ScriptDebugger::updateEngine()
{
	if (!isActive())
		return;
	m_debugger.clear_breakpoints();
	for (const auto &[script, lines] : m_breakpoints)
	{
		// A script that has no file runs without a name. The others that have none do not run.
		if (has_file(script))
			m_debugger.set_breakpoints(script.toStdString(), lines);
		else if (script == m_script)
			m_debugger.set_breakpoints(std::string(), lines);
	}
}

void ScriptDebugger::begin(Runtime &rt, const QString &script, const ScriptScope &scope)
{
	m_runtime = &rt;
	m_script = script;
	m_scope = &scope;
	m_pause_count = 0;
	m_dialog_notified = false;
	updateEngine();
	if (!hasBreakpoints())
		m_debugger.pause_at_start();
	rt.set_debugger(&m_debugger);
	rt.set_debug(true); // the `debug` statements are executed
	emit started();
}

void ScriptDebugger::end()
{
	m_runtime->set_debugger(nullptr);
	m_runtime->set_debug(false);
	m_runtime = nullptr;
	m_scope = nullptr;
	m_script.clear();
	emit ended();
}

ScriptDebugger::Action ScriptDebugger::pause(const Debugger::Pause &pause)
{
	// The user cannot reach the window behind a dialog of the script. That of the progress is hidden during the pause;
	// another one waits for an answer.
	QPointer<QWidget> dialog = QApplication::activeModalWidget();
	if (dialog && !qobject_cast<QProgressDialog *>(dialog))
	{
		if (!m_dialog_notified)
			emit notified(tr("The script cannot pause at line %1 while a dialog is open.").arg(pause.frames[0].line));
		m_dialog_notified = true;
		return Action::Continue;
	}
	if (dialog)
		dialog->hide();

	m_reason = pause.reason;
	m_message = QString::fromUtf8(pause.message.data(), int(pause.message.size()));
	m_frames.clear();
	m_frame = 0;
	for (const auto &f : pause.frames)
	{
		Frame frame;
		if (f.function != "<module>")
			frame.function = QString::fromStdString(f.function);
		frame.visible = f.visible;
		frame.line = f.line;
		if (f.visible)
			frame.script = f.file.empty() ? m_script : QString::fromStdString(f.file);
		m_frames << frame;
	}
	while (m_frame + 1 < m_frames.size() && !m_frames[m_frame].visible)
		m_frame++;

	// The pointer says that the application is busy during a run.
	std::optional<QCursor> cursor;
	if (QApplication::overrideCursor())
	{
		cursor = *QApplication::overrideCursor();
		QApplication::restoreOverrideCursor();
	}
	m_resumed = false;
	m_paused = true;
	m_pause_count++;
	emit paused();
	if (!m_resumed)
	{
		QEventLoop loop;
		m_loop = &loop;
		loop.exec();
		m_loop = nullptr;
	}
	m_paused = false;
	const Action action = m_resumed ? m_action : Action::Continue;
	if (cursor)
		QApplication::setOverrideCursor(*cursor);
	emit resumed();
	if (dialog)
		dialog->show();
	return action;
}

void ScriptDebugger::resume(Action action)
{
	if (!m_paused)
		return;
	m_action = action;
	m_resumed = true;
	if (m_loop)
		m_loop->quit();
}

void ScriptDebugger::stop()
{
	if (!isActive())
		return;
	m_runtime->request_interrupt();
	resume(Action::Continue);
}

void ScriptDebugger::selectFrame(int index)
{
	if (!m_paused || index < 0 || index >= m_frames.size() || !m_frames[index].visible)
		return;
	m_frame = index;
	emit frameSelected();
}

ScriptDebugger::Variables ScriptDebugger::localVariables() const
{
	return m_paused ? m_debugger.variables(size_t(m_frame)) : Variables();
}

ScriptDebugger::Variables ScriptDebugger::scriptVariables() const
{
	if (!m_paused)
		return {};
	const QString &script = m_frames[m_frame].script;
	if (isSameScript(script, m_script))
		return m_runtime->scope_variables(*m_scope);
	const QByteArray path = script.toUtf8();
	return m_runtime->module_variables(String(path.constData(), path.size()));
}

QString ScriptDebugger::describe(const QString &name, const QString &script) const
{
	if (!m_paused || !isSameScript(m_frames[m_frame].script, script))
		return QString();
	const QByteArray bytes = name.toUtf8();
	const std::string_view wanted(bytes.constData(), size_t(bytes.size()));
	for (const auto &variables : { localVariables(), scriptVariables() })
		for (const auto &[n, value] : variables)
			if (std::string_view(n.data(), size_t(n.size())) == wanted)
				return QStringLiteral("%1 = %2").arg(name, value_summary(value));
	return QString();
}

void ScriptDebugger::allowInput(QObject *object, bool always)
{
	object->setProperty(ALLOWED, always ? 2 : 1);
}

bool ScriptDebugger::acceptsInput(const QObject *object) const
{
	if (!isActive())
		return false;
	for (; object; object = object->parent())
		if (object->property(ALLOWED).toInt() >= (m_paused ? 1 : 2))
			return true;
	return false;
}

} // namespace phonometrica
