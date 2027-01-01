// Phonometrica engine — debugger: pauses of a running script (breakpoints, steps, errors).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A debugger is attached to a session with Runtime::set_debugger before a run. The interpreter then uses a second version
// of its loop, which calls at_statement() each time a statement of the source starts (Proto::statements). The code of the
// scripts is the same with and without a debugger, and a normal run costs nothing more. The threads that a script starts
// have their own Isolate, which has no debugger: they never pause.

#ifndef PHON_VM_DEBUGGER_HPP
#define PHON_VM_DEBUGGER_HPP

#include <phon/engine/vm/isolate.hpp>

#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace phonometrica {

class Debugger final
{
public:
	enum class Action
	{
		Continue, // to the next breakpoint
		StepOver, // to the next statement of the same function, or of its caller at the end of the function
		StepInto, // to the next statement, in whatever function it is
		StepOut   // to the next statement of the caller
	};

	enum class Reason { Breakpoint, Step, Request, Error };

	struct Frame
	{
		std::string function; // "<module>" for the top level of a file
		std::string file;     // empty for a script that has no file
		int line = 0;         // that of the statement that it executes
		bool visible = true;  // false for a function of the application, whose text the user does not have
	};

	struct Pause
	{
		Reason reason = Reason::Step;
		String message;            // for Reason::Error: the error, which no `try` of the script catches
		std::vector<Frame> frames; // the innermost first
	};

	// Called when the script pauses, on its thread: the script waits until the function returns. It must not run any
	// script, nor throw.
	std::function<Action(const Pause &)> on_pause;

	// Whether the script pauses when an error is about to end it.
	bool pause_on_errors = true;

	// The lines (from 1) where the code of a file pauses. The path is empty for a script that has no file. A line on which
	// no statement starts has no effect (see Runtime::check). They can change during a run.
	void set_breakpoints(const std::string &file, std::set<int> lines);
	void clear_breakpoints();

	// Pause at the first statement of the next script that is run.
	void pause_at_start() { m_pause_at_start = true; }

	// Pause at the next statement.
	void request_pause() { m_pause_requested = true; }

	bool is_paused() const { return m_isolate != nullptr; }

	// During a pause, the variables that the frame `index` of Pause::frames can use, apart from those of its module (see
	// Runtime::module_variables): its parameters and local variables, then those that it captures from the functions that
	// contain it. A name that is declared twice designates the innermost variable.
	std::vector<std::pair<String, Variant>> variables(size_t index) const;

	// --- called by the engine ---

	// A script, or a part of it, is about to run. The code that has no file is only known this way: the debugger never
	// pauses in other functions that have none, which the user cannot see.
	void start_code(const Isolate &iso, const Proto *main);

	// `ip` is the instruction of `iso`'s innermost frame where the statement at `line` starts.
	void at_statement(Isolate &iso, const Proto *proto, const Instruction *ip, int line);

	// An error leaves the interpreter's loop. The frames are still there.
	void at_error(Isolate &iso, const RuntimeError &error);

private:
	// The statement that a frame executes.
	struct Position
	{
		const Proto *proto = nullptr;
		const Instruction *ip = nullptr;
		int line = 0;
	};

	// What is known about a function: whether the user can see it, and the breakpoints of its file.
	struct Code
	{
		bool visible = false;
		const std::set<int> *breakpoints = nullptr;
	};

	const Code &code_of(const Proto *proto);
	Position position(const Isolate &iso, intptr_t frame) const;
	void pause(Isolate &iso, Reason reason, const String &message);

	std::map<std::string, std::set<int>> m_breakpoints; // by canonical path
	std::unordered_map<const Proto *, Code> m_code;     // computed when they are needed
	std::unordered_map<const Proto *, bool> m_unnamed;  // the functions without a file that the user can see
	std::vector<Position> m_positions;                  // by depth of the frame
	const Proto *m_start = nullptr;                     // see pause_at_start()
	Action m_action = Action::Continue;
	intptr_t m_depth = 0;                               // the number of frames at the last pause
	bool m_pause_at_start = false;
	bool m_pause_requested = false;
	bool m_error_seen = false;                          // the current error has already been shown
	Isolate *m_isolate = nullptr;                       // during a pause
};

} // namespace phonometrica

#endif // PHON_VM_DEBUGGER_HPP
