// Phonometrica engine — Proto: a compiled function prototype (the "Chunk" of §9.3).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A Proto is the immutable output of lowering (compile/lower.cpp): bytecode plus
// everything needed to execute and debug it. Both the module top level and every
// nested function compile to a Proto; nested Protos are owned by their parent in a
// unique_ptr-free tree (raw owning pointers, freed in the destructor), so a whole
// tree drops with its root.
//
// [INVARIANT] Compiled Protos are immutable and shareable across threads; all
// mutable execution state (registers, open upvalues, inline caches) lives in the
// Isolate (architecture §10.4). A Closure (vm/function.hpp) binds a Proto to its
// captured upvalues to become a callable Value.

#ifndef PHON_VM_PROTO_HPP
#define PHON_VM_PROTO_HPP

#include <phon/engine/core/small_vector.hpp>
#include <phon/engine/core/symbol.hpp>
#include <phon/engine/core/variant.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/vm/opcode.hpp>

#include <atomic>
#include <memory>
#include <string>

namespace phonometrica {

// How a closure captures one upvalue when it is created (CLOSURE opcode):
// from the enclosing frame's register `index` (in_stack) or from the enclosing
// closure's upvalue `index` (architecture §9.2, Lua upvalue analysis).
struct UpvalDesc
{
	bool in_stack = false; // true: capture parent register; false: parent upvalue
	uint8_t index = 0;
	Symbol name = NO_SYMBOL; // for the debugger
};

// A local variable, for the debugger: its register, and the instructions [start, end) where it has a value.
struct LocalVar
{
	Symbol name;
	int32_t reg = 0;
	int32_t start = 0;
	int32_t end = 0;
};

// How a compile-time type annotation names a class. A builtin (or `Object`) is a
// stable id known at compile time; a user class's id is only assigned when it
// registers at module load, so it is referenced indirectly through the module slot
// holding its class object (design §6/§11). Resolved to a Class* at load.
struct TypeRef
{
	enum Kind : uint8_t
	{
		Concrete,  // `value` is a stable class id
		ModuleSlot // `value` is a module slot holding the class object
	};
	Kind kind = Concrete;
	uint32_t value = 0;
};

// A generic-method registration emitted by DEFMETHOD (design §6: a named top-level
// function or a class `method` is a method on a generic). The closure supplying the
// code is produced at runtime by the preceding CLOSURE; the interpreter resolves the
// TypeRef signature to a Class* signature and calls add_method.
struct MethodDef
{
	Symbol name;                    // the generic this method joins
	SmallVector<TypeRef, 4> sig;    // per-parameter declared type (last = vararg elem if variadic)
	uint64_t ref_mask = 0;          // bit i set => parameter i is `ref`
	bool is_vararg = false;         // trailing variadic parameter (design §6)
	bool of_class = false;          // a `method` of a class
	bool default_init = false;      // the empty `init()` of a class that defines none
};

// One field of a class-def (name + declared type). `getter_proto`/`setter_proto`
// index the module's child protos for the field's `get`/`set` accessor bodies, or
// -1 when absent; the default initializer is emitted at construction, not here.
struct FieldDef
{
	Symbol name;
	TypeRef type;
	int32_t getter_proto = -1;
	int32_t setter_proto = -1;
	bool is_private = false; // `local field`: reachable only through `this`
};

// A user-class registration emitted by DEFCLASS. The interpreter calls
// add_user_class (resolving `base`), stores the class object in the class's module
// slot, then the following DEFMETHODs register its methods keyed on the new class.
struct ClassDef
{
	Symbol name;
	TypeRef base;               // the parent class (Object if none written)
	bool is_ref = false;
	SmallVector<FieldDef, 4> fields;
	// Child-proto index of the field-defaults thunk `@defaults(this)` (-1 if the class
	// needs none). Compiled in the *defining* module so its initializer expressions
	// resolve names in that module's scope — this is what makes constructing the class
	// from another module correct (design §11). Applied at construction via INITDEFAULTS.
	int32_t defaults_proto = -1;
};

// A typed parameter of a function that is called without dispatch (a `local`, nested or anonymous function): its
// calls check the argument, by the rule dispatch applies to the versions of a public function.
struct ParamCheck
{
	Symbol name;
	TypeRef type;
	int32_t index = 0; // position of the argument (the first of the trailing ones for a variadic parameter)
	// The class `type` stands for, for the calls made in a worker thread: its Isolate has no module slots. Set by the
	// spawner before the worker starts (freeze_reachable_constants), possibly while other workers read it.
	std::atomic<Class *> pinned{nullptr};

	ParamCheck(Symbol name, TypeRef type, int32_t index) : name(name), type(type), index(index) {}
	ParamCheck(ParamCheck &&o) noexcept
	    : name(o.name), type(o.type), index(o.index), pinned(o.pinned.load(std::memory_order_relaxed))
	{
	}
};

struct Proto final
{
	Proto() = default;
	Proto(const Proto &) = delete;
	Proto &operator=(const Proto &) = delete;

	Vector<Instruction> code;                  // the bytecode
	Vector<Variant> constants;                 // constant pool (KBx addressing); retains cells
	Vector<std::unique_ptr<Proto>> children;   // nested prototypes (owned)
	Vector<uint32_t> lines;                    // source line per instruction (parallel to code)
	Vector<uint32_t> statements;               // the line of the statement that starts at each instruction, or 0
	                                           // (parallel to code; only read by the debugger)
	Vector<LocalVar> local_vars;               // in the order of the ends of their scopes (for the debugger)
	Vector<UpvalDesc> upvals;                  // upvalue capture descriptors
	Vector<MethodDef> method_defs;             // DEFMETHOD targets (generic registrations)
	Vector<ClassDef> class_defs;               // DEFCLASS targets (class registrations)
	Vector<Symbol> option_names;               // keyword-only options, in slot order (design §6)
	Vector<Symbol> param_names;                // of `init` only: the fixed parameters, `this` first, which can be given by name
	Vector<ParamCheck> param_checks;           // typed parameters, if the function is not dispatched

	Symbol name = NO_SYMBOL; // function name (NO_SYMBOL for anonymous / module)
	// Source file this proto was compiled from ("" for a path-less <string> chunk).
	// Stamped over the whole tree after compilation (see stamp_source_path); feeds
	// the `file` component of error traces/frames.
	std::string source_path;
	int num_params = 0;      // fixed positional parameter count
	int num_regs = 0;        // frame register count (stack slots to reserve)
	int num_ic = 0;          // inline-cache slots this proto needs (CALLG sites)
	bool is_vararg = false;  // trailing variadic parameter
	// Which parameter positions are `ref` (bit i => param i). Carried on the callable
	// so an *indirect* call (through a variable/first-class function) can promote the
	// right argument slots at runtime (design/references.md §6.2).
	uint64_t ref_mask = 0;
	bool is_method = false; // defined by a class: parameter 0 is `this`

	// --- emission helpers (used by lowering) ---

	// Named emit_ins, not emit: this header reaches embedders, and Qt's keyword
	// macros (#define emit) would otherwise mangle the declaration in any TU that
	// includes Qt headers first.
	intptr_t emit_ins(Instruction ins, uint32_t line)
	{
		code.push_back(ins);
		lines.push_back(line);
		statements.push_back(0);
		return code.size() - 1;
	}

	// Add a constant, returning its index. Deduplicates by bit identity so repeated
	// literals share one slot (keeps the pool small; distinct NaN payloads/-0.0 stay
	// separate, which is correct for constants).
	int add_constant(Variant v)
	{
		uint64_t bits = v.value().bits();
		for (intptr_t i = 0; i < constants.size(); ++i)
			if (constants[i].value().bits() == bits)
				return static_cast<int>(i);
		constants.push_back(std::move(v));
		return static_cast<int>(constants.size() - 1);
	}

	// A statement of the source starts at the instruction `ip`, if there is one. The innermost statement is marked first
	// (`repeat` and the first statement of its body start at the same place), and keeps the mark.
	void mark_statement(intptr_t ip, uint32_t line)
	{
		if (ip < code.size() && statements[ip] == 0)
			statements[ip] = line;
	}

	uint32_t line_at(intptr_t ip) const noexcept
	{
		return (ip >= 0 && ip < lines.size()) ? lines[ip] : 0;
	}
};

} // namespace phonometrica

#endif // PHON_VM_PROTO_HPP
