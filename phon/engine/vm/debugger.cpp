// Phonometrica engine — debugger: pauses of a running script (breakpoints, steps, errors).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/vm/debugger.hpp>
#include <phon/engine/core/reference.hpp>
#include <phon/engine/types/atom.hpp>

#include <algorithm>
#include <filesystem>
#include <unordered_set>

namespace phonometrica {

namespace {

std::string canonical(const std::string &file)
{
	if (file.empty())
		return file;
	std::error_code ec;
	auto path = std::filesystem::weakly_canonical(std::filesystem::path(file), ec);
	return ec || path.empty() ? file : path.string();
}

} // namespace

void Debugger::set_breakpoints(const std::string &file, std::set<int> lines)
{
	const std::string key = canonical(file);
	if (lines.empty())
		m_breakpoints.erase(key);
	else
		m_breakpoints[key] = std::move(lines);
	m_code.clear(); // it refers to the sets
}

void Debugger::clear_breakpoints()
{
	m_breakpoints.clear();
	m_code.clear();
}

void Debugger::start_code(const Isolate &iso, const Proto *main)
{
	if (iso.frames.empty()) // not a script that another one runs
	{
		m_action = Action::Continue; // the last run may have ended during a step
		m_pause_requested = false;
		m_error_seen = false;
		m_positions.clear();
	}
	// The nested functions too: a script that has no file is only recognized by its code.
	std::function<void(const Proto *)> add = [&](const Proto *p) {
		m_unnamed[p] = true;
		for (intptr_t i = 0; i < p->children.size(); ++i)
			add(p->children[i].get());
	};
	if (main->source_path.empty())
		add(main);
	if (m_pause_at_start)
	{
		m_pause_at_start = false;
		m_start = main;
	}
}

const Debugger::Code &Debugger::code_of(const Proto *proto)
{
	auto it = m_code.find(proto);
	if (it == m_code.end())
	{
		Code code;
		code.visible = !proto->source_path.empty() || m_unnamed.count(proto) > 0;
		if (code.visible)
			if (auto b = m_breakpoints.find(canonical(proto->source_path)); b != m_breakpoints.end())
				code.breakpoints = &b->second;
		it = m_code.emplace(proto, code).first;
	}
	return it->second;
}

void Debugger::at_statement(Isolate &iso, const Proto *proto, const Instruction *ip, int line)
{
	if (m_isolate)
		return;
	m_error_seen = false;
	const intptr_t depth = iso.frames.size();
	m_positions.resize(static_cast<size_t>(depth));
	Position &current = m_positions.back();
	// The rest of a line on which the previous statement was: the line counts once.
	const bool same_line = current.proto == proto && current.line == line && ip > current.ip;
	current = {proto, ip, line};

	const Code &code = code_of(proto);
	if (!code.visible)
		return;
	if (m_pause_requested)
		return pause(iso, Reason::Request, String());
	if (m_start == proto)
	{
		m_start = nullptr;
		return pause(iso, code.breakpoints && code.breakpoints->count(line) ? Reason::Breakpoint : Reason::Step, String());
	}
	if (same_line)
		return;
	if (code.breakpoints && code.breakpoints->count(line))
		return pause(iso, Reason::Breakpoint, String());
	if (m_action == Action::StepInto || (m_action == Action::StepOver && depth <= m_depth) ||
	    (m_action == Action::StepOut && depth < m_depth))
		pause(iso, Reason::Step, String());
}

void Debugger::at_error(Isolate &iso, const RuntimeError &error)
{
	// A `try` of any function will catch it, or it has been shown when it left an inner loop of the interpreter.
	if (m_isolate || m_error_seen || !pause_on_errors || !iso.handlers.empty())
		return;
	m_error_seen = true;
	if (error.message.starts_with("[Interrupt]") || iso.frames.empty())
		return;
	pause(iso, Reason::Error, error.message);
}

Debugger::Position Debugger::position(const Isolate &iso, intptr_t frame) const
{
	const Proto *proto = iso.frames[frame].cl->proto;
	if (static_cast<size_t>(frame) < m_positions.size() && m_positions[static_cast<size_t>(frame)].proto == proto)
		return m_positions[static_cast<size_t>(frame)];
	// It has not started a statement yet (the value of a parameter is being computed): the place of its call.
	if (frame + 1 < iso.frames.size() && iso.frames[frame + 1].ret_ip)
	{
		const Instruction *ip = iso.frames[frame + 1].ret_ip - 1;
		return {proto, ip, static_cast<int>(proto->line_at(ip - proto->code.data()))};
	}
	return {proto, proto->code.data(), 0};
}

void Debugger::pause(Isolate &iso, Reason reason, const String &message)
{
	m_pause_requested = false;
	m_action = Action::Continue;
	if (!on_pause)
		return;
	Pause p;
	p.reason = reason;
	p.message = message;
	for (intptr_t i = iso.frames.size() - 1; i >= 0; --i)
	{
		const Proto *proto = iso.frames[i].cl->proto;
		Frame frame;
		frame.function = proto->name == NO_SYMBOL ? std::string("<module>") : std::string(symbol_name(proto->name));
		frame.file = proto->source_path;
		frame.line = position(iso, i).line;
		frame.visible = code_of(proto).visible;
		p.frames.push_back(std::move(frame));
	}
	m_isolate = &iso;
	const Action action = on_pause(p);
	m_isolate = nullptr;
	m_action = action;
	m_depth = iso.frames.size();
}

std::vector<std::pair<String, Variant>> Debugger::variables(size_t index) const
{
	std::vector<std::pair<String, Variant>> result;
	if (!m_isolate || static_cast<intptr_t>(index) >= m_isolate->frames.size())
		return result;
	const intptr_t n = m_isolate->frames.size() - 1 - static_cast<intptr_t>(index);
	const CallFrame &frame = m_isolate->frames[n];
	const Proto *proto = frame.cl->proto;
	const auto ip = static_cast<int32_t>(position(*m_isolate, n).ip - proto->code.data());

	std::vector<const LocalVar *> locals;
	for (intptr_t i = 0; i < proto->local_vars.size(); ++i)
		if (const LocalVar &v = proto->local_vars[i]; v.start <= ip && ip < v.end)
			locals.push_back(&v);
	// The order of their registers is that of their declarations.
	std::sort(locals.begin(), locals.end(), [](const LocalVar *a, const LocalVar *b) { return a->reg < b->reg; });

	std::unordered_set<uint32_t> names;
	auto add = [&](Symbol name, Value value) {
		value = deref(value);
		// A nested function, under its own name, is not a variable.
		if (is_closure(value) && reinterpret_cast<const ClosureCell *>(value.as_cell())->proto->name == name)
			return;
		if (names.insert(name.id).second)
			result.emplace_back(String(symbol_name(name)), Variant(value));
	};
	for (auto it = locals.rbegin(); it != locals.rend(); ++it)
		add((*it)->name, frame.base[(*it)->reg]);
	std::reverse(result.begin(), result.end());
	for (intptr_t i = 0; i < proto->upvals.size(); ++i)
		if (proto->upvals[i].name != NO_SYMBOL)
			add(proto->upvals[i].name, *frame.cl->upvals[i]->slot);
	return result;
}

} // namespace phonometrica
