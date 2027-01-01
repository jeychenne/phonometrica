// Phonometrica engine — the module values a worker thread works on (§13).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A worker runs on an Isolate of its own, which has no access to the module slots of the
// spawner: the values are thread-confined. The functions it runs do name module-level
// variables, constants, classes and local functions, so `spawn` and `parallel_map` give
// each worker its own copy of the slots that the callee may reach, by the rules that
// apply to the arguments (transfer.hpp), with three additions: a function without
// captured variables is rebuilt around the same code, and a class or a named public
// function is shared.
//
// In a worker, every slot holds a box (a first-class reference), so that the VM finds out
// on the path it already has for references, at no cost for ordinary code:
//   * reading a slot that could not be copied is an error, which names the variable;
//   * modifying a variable is an error: the change would be made to the copy, and lost.

#ifndef PHON_CONCURRENCY_MODULE_SNAPSHOT_HPP
#define PHON_CONCURRENCY_MODULE_SNAPSHOT_HPP

#include <phon/engine/core/value.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/vm/isolate.hpp>

#include <memory>
#include <vector>

namespace phonometrica {

class ModuleSnapshot
{
public:
	// Find the slots that `callee` may reach, and freeze every constant it may load (the
	// workers and the spawner retain them concurrently, which the refcount of a frozen
	// cell only supports). Runs on the spawner, before any worker starts.
	ModuleSnapshot(Isolate &iso, Value callee);

	// The slots for one worker. All the copies are made before the first worker starts.
	Vector<Variant> copy();

	// The names of the slots, and the reasons why some could not be copied, for the
	// errors. Shared by the workers, and complete once a copy has been made.
	const std::shared_ptr<ThreadModuleInfo> &info() const noexcept { return m_info; }

private:
	Isolate &m_iso;
	std::vector<uint32_t> m_slots; // reachable
	std::shared_ptr<ThreadModuleInfo> m_info;
};

// Set up the Isolate of a worker with a copy of the slots. Runs on the worker.
void install_module_snapshot(Isolate &iso, Vector<Variant> &&slots, std::shared_ptr<const ThreadModuleInfo> info);

} // namespace phonometrica

#endif // PHON_CONCURRENCY_MODULE_SNAPSHOT_HPP
