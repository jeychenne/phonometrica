// Phonometrica engine — the module values a worker thread works on (§13).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <phon/engine/concurrency/module_snapshot.hpp>

#include <phon/engine/concurrency/parallel.hpp> // freeze_reachable_constants, freeze_code
#include <phon/engine/concurrency/transfer.hpp>
#include <phon/engine/core/cycle_collector.hpp>
#include <phon/engine/core/reference.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/vm/function.hpp>
#include <phon/engine/vm/interpreter.hpp>
#include <phon/engine/vm/opcode.hpp>
#include <phon/engine/vm/proto.hpp>

#include <algorithm>
#include <unordered_set>

namespace phonometrica {

namespace {

// Walks the code that a function may run, collecting the module slots it names. A call by
// name appears in the code as a symbol in the constant pool, so every public function that
// bears the name of a symbol is followed. This includes too much (a field may have the name
// of a function), which only costs a copy; if something were ever missed, reading the slot
// would raise an error.
class Reach
{
public:
	explicit Reach(Isolate &iso) : m_iso(iso) {}

	std::vector<uint32_t> slots;

	void value(Value v)
	{
		v = deref(v);
		if (is_closure(v))
			m_pending.push_back(reinterpret_cast<ClosureCell *>(v.as_cell())->proto);
		else if (GenericFunction *g = named_function(v))
			generic(g);
	}

	void name(Symbol s)
	{
		if (GenericFunction *g = find_generic(s))
			generic(g);
	}

	void run()
	{
		while (!m_pending.empty())
		{
			Proto *p = m_pending.back();
			m_pending.pop_back();
			if (m_protos.insert(p).second)
				code(p);
		}
	}

private:
	void generic(GenericFunction *g)
	{
		if (!m_generics.insert(g).second)
			return;
		for (intptr_t i = 0; i < g->methods.size(); ++i)
			if (Proto *p = script_code(g->methods[i]))
				m_pending.push_back(p);
	}

	void code(Proto *p)
	{
		freeze_code(m_iso, p);
		for (intptr_t i = 0; i < p->children.size(); ++i)
			m_pending.push_back(p->children[i].get());
		for (intptr_t i = 0; i < p->constants.size(); ++i)
		{
			Value k = p->constants[i].value();
			if (k.is_symbol())
				name(k.as_symbol());
			else
				value(k);
		}
		for (intptr_t i = 0; i < p->code.size(); ++i)
		{
			const Instruction ins = p->code[i];
			switch (op_of(ins))
			{
			case Opcode::GETMODULE:
			case Opcode::SETMODULE:
			case Opcode::PROMOTEMODULE:
				slot(op_bx(ins));
				break;
			default:
				break;
			}
		}
	}

	void slot(uint32_t i)
	{
		if (static_cast<intptr_t>(i) >= m_iso.module_slots.size() || !m_seen.insert(i).second)
			return;
		slots.push_back(i);
		value(m_iso.module_slots[i].value());
	}

	Isolate &m_iso;
	std::vector<Proto *> m_pending;
	std::unordered_set<Proto *> m_protos;
	std::unordered_set<GenericFunction *> m_generics;
	std::unordered_set<uint32_t> m_seen;
};

// Suspend the cycle collector of the spawner while it builds what a worker will own: a cell
// it recorded as a candidate would be visited after the worker has released it.
struct CollectorPause
{
	CycleCollector *prev;
	CollectorPause() : prev(current_collector()) { set_current_collector(nullptr); }
	~CollectorPause() { set_current_collector(prev); }
};

// A variant that holds `v` (+1, adopted) in a box.
Variant boxed(Value v)
{
	Value ref = Value::make_reference(reinterpret_cast<Cell *>(make_reference_box(v)));
	if (v.owns_cell())
		release(v.cell_ptr()); // the box has its own
	return Variant::adopt(ref);
}

bool is_shareable(Value v)
{
	return class_denoted_by(v) || is_native(v);
}

} // namespace

ModuleSnapshot::ModuleSnapshot(Isolate &iso, Value callee) : m_iso(iso)
{
	freeze_reachable_constants(iso, callee);

	if (iso.thread_module)
	{
		// The spawner is itself a worker: whatever `callee` can reach was reachable from
		// the function this worker runs.
		m_info = std::make_shared<ThreadModuleInfo>(*iso.thread_module);
		for (intptr_t i = 0; i < iso.module_slots.size(); ++i)
			if (!deref(iso.module_slots[i].value()).is_missing())
				m_slots.push_back(static_cast<uint32_t>(i));
		return;
	}

	m_info = std::make_shared<ThreadModuleInfo>();
	m_info->names = iso.slot_names;

	Reach reach(iso);
	reach.value(callee);
	// The code that the language runs without naming it: the methods of the classes, their
	// accessors and the default values of their fields.
	for (const char *hook : {"init", "to_string", "get_item", "set_item", "iterate", "next"})
		reach.name(intern(hook));
	iso.for_each_class([&reach](const Class *c) {
		if (c->defaults)
			reach.value(Value::make_cell(c->defaults));
		for (int32_t i = 0; i < c->field_count; ++i)
		{
			if (c->fields[i].getter)
				reach.value(Value::make_cell(c->fields[i].getter));
			if (c->fields[i].setter)
				reach.value(Value::make_cell(c->fields[i].setter));
		}
	});
	reach.run();
	m_slots = std::move(reach.slots);

	for (uint32_t i : m_slots)
	{
		Value v = deref(iso.module_slots[i].value());
		if (is_shareable(v))
			mark_frozen_shared(v.as_cell());
	}
}

Vector<Variant> ModuleSnapshot::copy()
{
	CollectorPause pause;
	const intptr_t n = m_iso.module_slots.size();
	Vector<Variant> out;
	out.reserve(n);
	{
		Variant unavailable = boxed(Value::make_missing());
		for (intptr_t i = 0; i < n; ++i)
			out.push_back(unavailable);
	}
	for (uint32_t i : m_slots)
	{
		if (m_info->reasons.count(i))
			continue; // the previous copy failed
		Value v = deref(m_iso.module_slots[i].value());
		Value copy;
		if (is_closure(v))
		{
			auto *cl = reinterpret_cast<ClosureCell *>(v.as_cell());
			if (cl->nupvals != 0)
			{
				m_info->reasons[i] = "a function that uses the variables of another function cannot be copied";
				continue;
			}
			copy = Value::make_cell(reinterpret_cast<Cell *>(make_closure(cl->proto)));
		}
		else if (is_shareable(v))
		{
			copy = v;
			retain(v.as_cell());
		}
		else if (const Class *c = try_transfer_across_threads(m_iso, v, copy))
		{
			m_info->reasons[i] = std::string("a value of type '") + c->name + "' cannot be copied";
			continue;
		}
		out[i] = boxed(copy);
	}
	return out;
}

void install_module_snapshot(Isolate &iso, Vector<Variant> &&slots, std::shared_ptr<const ThreadModuleInfo> info)
{
	iso.module_slots = std::move(slots);
	iso.thread_module = std::move(info);
}

} // namespace phonometrica
