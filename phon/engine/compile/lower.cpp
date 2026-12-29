// Phonometrica engine — lowering: AST -> bytecode implementation.
// Copyright (C) 2019-2026 Julien Eychenne. GPLv3 (see LICENSE).
//
// A recursive code generator (not the void-returning AstVisitor: codegen threads
// destination registers and returns register indices, which the visitor cannot).
// Register model: stack-discipline allocation over a 256-slot frame (Lua-style).
// Named locals occupy low registers for their scope; expression temporaries pile
// above a `free_reg` watermark and are reclaimed at statement boundaries.
//
// M4 scope: expressions, control flow, functions, closures/upvalues, direct and
// generic (builtin) calls, list/table/set literals, indexing, concat/interpolation.
// Deferred to later milestones with a clear `[…]` error: classes/fields/`this`,
// `cast`, `try/throw`, `for … in`, `ref`/splat arguments, named call options,
// script-defined variadics, and `spawn` (recorded in DEVIATIONS).

#include <phon/engine/compile/lower.hpp>

#include <phon/engine/compile/diagnostic.hpp>
#include <phon/engine/core/flat_hash_map.hpp>
#include <phon/engine/core/flat_hash_set.hpp>
#include <phon/engine/core/vector.hpp>
#include <phon/engine/object/generic.hpp>
#include <phon/engine/object/class.hpp>
#include <phon/engine/types/array.hpp>
#include <phon/engine/types/atom.hpp>
#include <phon/engine/types/string.hpp>
#include <phon/engine/vm/opcode.hpp>

#include <algorithm>
#include <string> // SyntaxError messages (the M3 compiler diagnostic type)
#include <vector>

namespace phonometrica {

namespace {

// A named local binding: its register and const-ness. `captured` is set when an
// inner closure takes it as an upvalue (drives CLOSE emission on scope exit).
struct Local
{
	Symbol name;
	int reg;
	bool is_const;
	bool captured;
	bool is_ref = false; // a `ref` parameter: its register holds a reference (§7)
	int start = 0;       // the instruction from which it has a value (for the debugger)
};

struct BlockInfo
{
	int locals_count; // locals stack size at block entry
	int free_reg;     // watermark at block entry
	bool has_capture; // any local declared in this block was captured
};

// One level of "put the mutated container back where it was read from". A store like
// `a.b[i] = v` cannot reach into `a` directly: values are copy-on-write, so the store
// mutates a detached copy of `a.b` and that copy has to be stored into `a`, which may
// itself have detached and need storing into its binding. `load_object_for_write`
// builds one step per level, innermost (the binding) first, and `emit_writeback`
// replays them in reverse.
//
// `src` is the register holding the value that step puts back. It is read at emission
// time rather than captured earlier because an indexed or field store may replace its
// object register with the detached container (the interpreter writes the new cell
// back into R[A]).
struct WbStep
{
	enum Kind
	{
		Local,   // a local whose register was emptied for the mutation: MOVE reg <- src
		Module,  // a module-level binding: SETMODULE src -> slot
		Upvalue, // captured by this closure: SETUPVAL src -> index
		Ref,     // through a `ref`: SETREF box, src
		Index,   // a container element: SETINDEX cont, key, src
		Field,   // an object field: SETFIELD cont, key, src
		FieldRaw // ditto, bypassing accessor routing (`this.f` on a private/own field)
	};
	Kind kind;
	int src;  // register holding the mutated value
	int a;    // local/module slot | upvalue index | ref register | container register
	int key;  // Index: the index register; Field: the key-constant register
};

// Innermost first; empty when the target mutates a register in place (a plain local)
// or a temporary nothing can be written back to (`f()[i] = v`).
using WbChain = Vector<WbStep>;

// The path to the object of a store (`a.b[i]` in `a.b[i][j] = v`), with everything
// evaluated that the source evaluates — the root when it is an expression, and every
// index along the way — but nothing read yet. Reading is a separate step so it can
// happen after the assigned value has been computed: a container read any earlier is a
// snapshot, and whatever the value's own evaluation stored into the real one would be
// overwritten when the snapshot is written back.
struct WritePath
{
	struct Level
	{
		WbStep::Kind kind; // how this level is read, and put back
		int a;             // Module: slot | Upvalue: index | Ref: the ref's register
		int key;           // Index/Field: the register holding the index or field name
		uint32_t line;
	};
	int root = -1;        // the register that IS the storage (a local, `this`, a
	                      // temporary), when the path does not start at a binding
	Vector<Level> levels; // outermost (the binding) first
	int first_reg = -1;   // levels[i] is read into register first_reg + i
};

// A by-ref loop's write-back, not yet emitted. The loop iterates a register of its
// own, so the collection's home is stale until the chain runs; a `return` inside the
// body must run it or the mutations are lost. Break and continue need nothing — they
// land on the loop's own write-back. Innermost loop last.
using PendingWb = WbChain;

// Per-function compilation state. `proto` is the (non-owning) Proto being built —
// owned by its parent's `children` (or by CompiledModule for the module). `prev`
// is the enclosing function's state, or null at the module top level.
struct FuncState
{
	FuncState(Proto &proto, FuncState *prev, bool is_module)
	    : proto(proto), prev(prev), is_module(is_module)
	{
	}
	~FuncState() { end_locals(0); }

	// The scope of the locals from `first` ends here: note where they were, for the debugger.
	void end_locals(intptr_t first)
	{
		const auto end = static_cast<int32_t>(proto.code.size());
		for (intptr_t i = first; i < locals.size(); ++i)
			if (locals[i].name != NO_SYMBOL && locals[i].start < end)
				proto.local_vars.push_back({locals[i].name, locals[i].reg, locals[i].start, end});
		locals.resize(first);
	}

	Proto &proto;
	FuncState *prev;
	Vector<Local> locals;
	Vector<BlockInfo> blocks;
	Vector<PendingWb> ref_writebacks; // enclosing by-ref loops, for `return`
	// Where each constant of the function is in its pool, once the pool is large: see Lowerer::add_constant. It lives as
	// long as the function is lowered, and the prototype keeps the pool alone.
	FlatHashMap<uint64_t, int> constant_index;
	intptr_t constants_indexed = 0; // the first constants of the pool, which are in the index
	// The variables that are out of scope while a finally block is lowered at an early exit (emit_finally_copy), but
	// which still live in their registers: `break` and `continue` close those that a function has captured.
	Vector<const Vector<Local> *> hidden;
	int free_reg = 0;
	int max_reg = 0;
	int finally_base = 0; // m_finally_stack size at function entry (return unwinds to here)
	int loop_base = 0;    // m_loops size at function entry: the loops below it belong to the enclosing functions
	bool is_module;
	// Body of a class's `init` or `set_item`: the call's result is always `this` (the
	// constructor's new instance; the instance `x[i] = v` writes back), so `return`
	// takes no value. `method_name` names the method in the diagnostic.
	bool returns_this = false;
	// The declared type of the result, checked by every `return` that gives a value (Object: none).
	TypeRef result_type{TypeRef::Concrete, CID_OBJECT};
	Symbol method_name = NO_SYMBOL;
};

// Break/continue patch targets for the innermost enclosing loop. `finally_base` is
// the enclosing-`try` depth at loop entry, so break/continue run the finally blocks
// of the `try`s they exit (design §12).
struct LoopCtx
{
	Vector<intptr_t> breaks;
	Vector<intptr_t> continues;
	int finally_base = 0;
	// The first register of the body: the variables of the body live from here, above those of the loop itself (its
	// counter or item, shared by the passes). `break` and `continue` close the captured variables from this register.
	int body_reg = 0;
};

// The number of edits (a letter added, removed, replaced, or two neighbours exchanged) that separate two names, without
// regard to case. `limit + 1` stands for any larger number.
int edit_distance(std::string_view a, std::string_view b, int limit)
{
	const int n = static_cast<int>(a.size()), m = static_cast<int>(b.size());
	if (std::abs(n - m) > limit)
		return limit + 1;
	auto same = [](char x, char y) {
		auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
		return lower(x) == lower(y);
	};
	std::vector<int> before(m + 1), row(m + 1), next(m + 1);
	for (int j = 0; j <= m; ++j)
		row[j] = j;
	for (int i = 1; i <= n; ++i)
	{
		next[0] = i;
		int best = i;
		for (int j = 1; j <= m; ++j)
		{
			next[j] = std::min({row[j] + 1, next[j - 1] + 1, row[j - 1] + (same(a[i - 1], b[j - 1]) ? 0 : 1)});
			if (i > 1 && j > 1 && same(a[i - 1], b[j - 2]) && same(a[i - 2], b[j - 1]))
				next[j] = std::min(next[j], before[j - 2] + 1);
			best = std::min(best, next[j]);
		}
		if (best > limit)
			return limit + 1;
		std::swap(before, row);
		std::swap(row, next);
	}
	return std::min(row[m], limit + 1);
}

// Keeps the name closest to an unknown one. The candidates are given in order of preference: the first of those that
// are equally close is kept.
class NameSuggester
{
public:
	explicit NameSuggester(std::string_view name) : m_name(name)
	{
		const auto n = name.size();
		m_best = 1 + (n <= 2 ? 0 : n <= 4 ? 1 : n <= 8 ? 2 : 3);
	}
	void add(Symbol candidate) { add(symbol_name(candidate)); }
	void add(std::string_view candidate)
	{
		if (candidate.empty() || candidate == m_name || (candidate[0] == '_' && m_name[0] != '_'))
			return;
		auto c = static_cast<unsigned char>(candidate[0]);
		if (!(c == '_' || c >= 0x80 || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')))
			return; // an operator
		int d = edit_distance(m_name, candidate, m_best - 1);
		if (d < m_best)
		{
			m_best = d;
			m_result = candidate;
		}
	}
	const std::string &result() const { return m_result; }

private:
	std::string_view m_name;
	std::string m_result;
	int m_best; // only a smaller distance is accepted
};

class Lowerer
{
public:
	explicit Lowerer(ModuleNamespace &ns, CompileEnv *env = nullptr)
	    : m_ns(ns), m_env(env), m_debug(env && env->debug), m_errors(env ? env->errors : nullptr)
	{
	}
	void compile_module(Ast *module_ast, CompiledModule &out);

private:
	// --- error ---
	SyntaxError make_error(Ast *node, const std::string &msg) const
	{
		// The length of the node, if it is on a single line.
		int length = node && node->end_line == node->line && node->end_column > node->column
		                 ? node->end_column - node->column : 1;
		return SyntaxError(msg, node ? node->line : 0, node ? node->column : 0, length, m_env ? m_env->path : std::string());
	}
	[[noreturn]] void error(Ast *node, const std::string &msg) { throw make_error(node, msg); }

	// --- check of a chunk that is not run (CompileEnv::errors) ---

	// Which names can stand for an unknown one.
	enum class Wanted { Nothing, Name, Type };

	// An error after which the lowering can go on, with code that is not usable: added to the list when the chunk is
	// only checked, thrown otherwise. `unknown`: the name that is not declared, for which a known name is suggested.
	void soft_error(Ast *node, const std::string &msg, Wanted wanted = Wanted::Nothing, Symbol unknown = NO_SYMBOL,
	                bool undeclared = false)
	{
		if (!m_errors)
			error(node, msg);
		if (wanted != Wanted::Nothing && m_env->names_lost)
			return;
		CompileDiagnostic d{make_error(node, msg), std::string(), undeclared, std::string(), 0};
		if (wanted != Wanted::Nothing)
			d.suggestion = suggest(unknown, wanted);
		m_errors->push_back(std::move(d));
	}

	// The known name closest to `name`, or an empty string.
	std::string suggest(Symbol name, Wanted wanted);

	// Run `f`, which lowers a part of the chunk. When the chunk is only checked, an error is added to the list, the state
	// of the lowerer is put back as it was before, and the result is false.
	template<class F>
	bool guarded(F &&f)
	{
		if (!m_errors)
		{
			f();
			return true;
		}
		FuncState *state = fs;
		const int free_reg = fs->free_reg;
		const intptr_t locals = fs->locals.size(), blocks = fs->blocks.size(), writebacks = fs->ref_writebacks.size();
		const intptr_t loops = m_loops.size(), finallys = m_finally_stack.size();
		const Symbol accessor = m_accessor_field;
		try
		{
			f();
			return true;
		}
		catch (const SyntaxError &e)
		{
			m_errors->push_back(CompileDiagnostic{e, std::string(), false, std::move(m_module_file), m_module_line});
			m_module_file.clear();
			m_module_line = 0;
			fs = state;
			fs->free_reg = free_reg;
			while (fs->locals.size() > locals) fs->locals.pop_back();
			while (fs->blocks.size() > blocks) fs->blocks.pop_back();
			while (fs->ref_writebacks.size() > writebacks) fs->ref_writebacks.pop_back();
			while (m_loops.size() > loops) m_loops.pop_back();
			while (m_finally_stack.size() > finallys) m_finally_stack.pop_back();
			m_accessor_field = accessor;
			return false;
		}
	}

	// A function whose header has a syntax error is not lowered: its parameters are unknown. Returns the index of an
	// empty prototype.
	int skip_function(FunctionDefinition *f)
	{
		auto child = std::make_unique<Proto>();
		child->name = f->name;
		int idx = static_cast<int>(fs->proto.children.size());
		fs->proto.children.push_back(std::move(child));
		return idx;
	}

	// --- emission ---
	Proto &P() { return fs->proto; }
	intptr_t emit(Instruction ins, uint32_t line) { return P().emit_ins(ins, line); }
	static uint32_t ln(Ast *n) { return static_cast<uint32_t>(n ? n->line : 0); }

	// --- limits of the encoding ---
	// An instruction has 8 bits for a register or a count, 16 for an index or a jump, 24 for an extra operand, and the
	// encoders keep the low bits of whatever they are given. Every operand that can outgrow its field is checked here,
	// before it is encoded: a script that is too large for the encoding is refused, at the line of the instruction.

	[[noreturn]] void limit_error(uint32_t line, const std::string &msg)
	{
		throw SyntaxError(msg, static_cast<intptr_t>(line), 0, 1, m_env ? m_env->path : std::string());
	}

	[[noreturn]] void jump_error(uint32_t line)
	{
		limit_error(line, "[Compile error] this block is too long: a condition, a loop or a 'try' cannot jump over more than " +
		                      std::to_string(kMaxSBx) + " instructions (move a part of it into a function)");
	}

	intptr_t emit_ABC(Opcode op, int a, int b, int c, uint32_t line)
	{
		// The allocator keeps the registers below kMaxRegisters, and each count is a number of registers or is checked
		// where it is made: a value that does not fit is an error of the lowerer, not of the script.
		// (When a chunk is only checked, the code that follows an error is not usable and may have any operand.)
		if (PHON_UNLIKELY(((a | b | c) & ~0xFF) != 0) && !m_errors)
			limit_error(line, std::string("[Internal error] an operand of ") + opcode_name(op) + " does not fit in 8 bits");
		return emit(encode_ABC(op, a, b, c), line);
	}
	intptr_t emit_ABx(Opcode op, int a, uint32_t bx, uint32_t line)
	{
		if (PHON_UNLIKELY(bx > kMaxBx))
		{
			const std::string limit = std::to_string(kMaxBx + 1);
			switch (op)
			{
			case Opcode::LOADK:
				limit_error(line, "[Compile error] too many constants (numbers, texts and names) in one function or at the "
				                  "top level of a script: the limit is " + limit + " (move a part of the code into a function)");
			case Opcode::GETMODULE:
			case Opcode::SETMODULE:
			case Opcode::PROMOTEMODULE:
				// A chunk that is only checked gets slots that only have to differ from one another, and none (-1)
				// for a name that is not declared: its code never runs.
				if (m_errors)
					break;
				limit_error(line, "[Compile error] too many variables, functions and classes are defined in this session: "
				                  "the limit is " + limit);
			default:
				limit_error(line, "[Compile error] too many functions or classes are defined in one function or at the top "
				                  "level of a script: the limit is " + limit);
			}
		}
		return emit(encode_ABx(op, a, bx), line);
	}
	intptr_t emit_AsBx(Opcode op, int a, int sbx, uint32_t line)
	{
		if (PHON_UNLIKELY(sbx < kMinSBx || sbx > kMaxSBx))
			jump_error(line);
		return emit(encode_AsBx(op, a, sbx), line);
	}
	// The operand of the instruction before, when it needs more bits.
	intptr_t emit_extra(uint32_t ax, uint32_t line)
	{
		if (PHON_UNLIKELY(ax > kMaxAx))
			limit_error(line, "[Compile error] too many calls in one function or at the top level of a script: the limit is " +
			                      std::to_string(kMaxAx + 1));
		return emit(encode_Ax(Opcode::EXTRA_ARG, ax), line);
	}

	// Emit a jump with a placeholder offset; returns its ip for later patching.
	intptr_t emit_jump(Opcode op, int a, uint32_t line) { return emit_AsBx(op, a, 0, line); }

	// Make the jump at `ip` go to the instruction at `target` (its opcode and register are kept). The only place where
	// the distance of a jump that is already emitted is written.
	void set_jump(intptr_t ip, intptr_t target)
	{
		const Instruction ins = P().code[ip];
		const intptr_t off = target - (ip + 1);
		if (PHON_UNLIKELY(off < kMinSBx || off > kMaxSBx))
			jump_error(P().line_at(ip));
		P().code[ip] = encode_AsBx(op_of(ins), op_a(ins), static_cast<int>(off));
	}

	// Patch a previously emitted jump to target the current end of code.
	void patch_jump(intptr_t ip) { set_jump(ip, P().code.size()); }

	// A jump back to `target` from the end of the code.
	intptr_t emit_jump_back(Opcode op, int a, intptr_t target, uint32_t line)
	{
		const intptr_t off = target - (P().code.size() + 1);
		if (PHON_UNLIKELY(off < kMinSBx))
			jump_error(line);
		return emit_AsBx(op, a, static_cast<int>(off), line);
	}

	// --- registers ---
	int reg_alloc(Ast *node)
	{
		int r = fs->free_reg++;
		if (fs->free_reg > kMaxRegisters)
			error(node, "[Compile error] function needs too many registers (limit 256)");
		if (fs->free_reg > fs->max_reg)
			fs->max_reg = fs->free_reg;
		return r;
	}
	void reg_free_to(int n) { fs->free_reg = n; }
	// The same after taking a reference through `chain`: the registers that hold the containers of the path are cleared
	// too. A register keeps its value until it is reused, and an old copy of a container shares the references to its
	// elements, which would look shared once the call is over.
	void reg_clear_to(int n, const WbChain &chain, uint32_t line)
	{
		if (!chain.empty() && fs->free_reg > n)
			emit_ABC(Opcode::LOADNULL, n, fs->free_reg - n - 1, 0, line);
		reg_free_to(n);
	}

	// --- scopes and names ---
	void enter_block()
	{
		fs->blocks.push_back({static_cast<int>(fs->locals.size()), fs->free_reg, false});
	}
	void exit_block(uint32_t line)
	{
		BlockInfo b = fs->blocks.back();
		fs->blocks.pop_back();
		bool captured = false;
		for (intptr_t i = b.locals_count; i < fs->locals.size(); ++i)
			captured = captured || fs->locals[i].captured;
		if (captured)
			emit_ABC(Opcode::CLOSE, b.free_reg, 0, 0, line);
		fs->end_locals(b.locals_count);
		fs->free_reg = b.free_reg;
	}

	// Whether a function has captured a variable that lives in register `reg` or above.
	bool captures_from(int reg) const
	{
		for (intptr_t i = 0; i < fs->locals.size(); ++i)
			if (fs->locals[i].captured && fs->locals[i].reg >= reg)
				return true;
		for (intptr_t k = 0; k < fs->hidden.size(); ++k)
			for (intptr_t i = 0; i < fs->hidden[k]->size(); ++i)
				if ((*fs->hidden[k])[i].captured && (*fs->hidden[k])[i].reg >= reg)
					return true;
		return false;
	}

	// The body of the innermost loop starts: its variables get the registers from the first free one.
	void begin_loop_body() { m_loops.back().body_reg = fs->free_reg; }

	// Every write to a name (assignment, compound assignment, `ref` argument) goes
	// through here: a `const` binding, local, captured or module-level, is never rebound.
	void check_not_const(bool is_const, Symbol name, Ast *node)
	{
		if (is_const)
			soft_error(node, "[Name error] cannot assign to const '" + std::string(symbol_name(name)) + "'");
	}

	// Record whether a module-level binding is `const` (a REPL chunk may redeclare it).
	void mark_module_const(Declaration *d, bool is_global)
	{
		if (is_global)
			m_env->loader->set_global_const(d->name, d->is_const);
		else if (d->is_const)
			m_ns.constants.insert(d->name.id);
		else
			m_ns.constants.erase(d->name.id);
	}

	static bool is_predefined(Symbol name)
	{
		Value v;
		return find_constant(name, v);
	}

	// Every declaration of a name goes through here, whatever it declares (fields excepted, which are always written
	// after a dot): the predefined constants (PI, nan...) have the same value everywhere.
	void check_not_predefined(Symbol name, Ast *node)
	{
		if (is_predefined(name))
			soft_error(node, "[Name error] '" + std::string(symbol_name(name)) +
			                     "' is a predefined constant and cannot be redefined");
	}

	int declare_local(Symbol name, bool is_const, Ast *node)
	{
		check_not_predefined(name, node);
		int r = reg_alloc(node);
		push_local({name, r, is_const, false});
		return r;
	}
	void push_local(Local local)
	{
		local.start = static_cast<int>(P().code.size());
		fs->locals.push_back(local);
	}

	// Declare a function parameter; a `ref` parameter's register holds a reference (§7).
	void declare_param(Parameter *p)
	{
		declare_local(p->name, false, p);
		fs->locals.back().is_ref = p->by_ref;
	}

	int module_define(Symbol name)
	{
		auto it = m_ns.name_to_slot.find(name.id);
		if (it != m_ns.name_to_slot.end())
			return it->second; // already bound (persists across REPL chunks)
		// With a loader, slots come from the session-global allocator so no two modules
		// share an index in the isolate's single slot vector; standalone, they are local.
		int slot = (m_env && m_env->loader) ? m_env->loader->alloc_slot(name) : m_ns.num_slots;
		m_ns.name_to_slot.insert(name.id, slot);
		if (slot + 1 > m_ns.num_slots)
			m_ns.num_slots = slot + 1;
		return slot;
	}
	int module_lookup(Symbol name) const
	{
		auto it = m_ns.name_to_slot.find(name.id);
		return it == m_ns.name_to_slot.end() ? -1 : it->second;
	}

	// The slot of a class declared by an earlier chunk of the session (the console, or a script run before this one in
	// the same namespace), or -1. The classes of this chunk and those it imports are looked up first.
	int session_class_slot(Symbol name) const { return m_ns.classes.contains(name.id) ? module_lookup(name) : -1; }

	// Only builtin classes are looked up by name globally; user classes are
	// module-scoped bindings (resolved via the namespace), so a stale user class
	// from a prior run in the process-global registry can never be matched here.
	static Class *class_by_name(Symbol name)
	{
		std::string_view want = symbol_name(name);
		intptr_t n = class_count();
		for (intptr_t i = 0; i < n; ++i)
		{
			if (!has_class(static_cast<uint32_t>(i)))
				continue;
			Class *c = get_class(static_cast<uint32_t>(i));
			if (c && c->name && want == c->name && (c->flags & CLASS_BUILTIN) &&
			    !(c->flags & CLASS_META))
				return c;
		}
		return nullptr;
	}

	enum class NameKind
	{
		None,
		Local,
		Upvalue,
		Module,
		ClassObject,
		Generic
	};
	struct NameRef
	{
		NameKind kind = NameKind::None;
		int index = 0;      // reg / upval idx / module slot
		bool is_const = false;
		bool is_ref = false; // a `ref` local: `index` holds a reference, not the value
		Class *cls = nullptr;
	};

	static int find_local(FuncState &f, Symbol name)
	{
		for (int i = static_cast<int>(f.locals.size()) - 1; i >= 0; --i)
			if (f.locals[i].name == name)
				return i;
		return -1;
	}

	int add_upvalue(FuncState &f, bool in_stack, int index, Symbol name)
	{
		for (intptr_t i = 0; i < f.proto.upvals.size(); ++i)
			if (f.proto.upvals[i].in_stack == in_stack && f.proto.upvals[i].index == index)
				return static_cast<int>(i);
		// The index of an upvalue has 8 bits, in UpvalDesc and in GETUPVAL: the 257th one was read as the first. A
		// function can reach that many through several levels of functions, each with its own registers.
		if (f.proto.upvals.size() >= kMaxUpvalues)
			limit_error(m_stmt_line, "[Compile error] a function uses too many variables of the functions around it: the "
			                         "limit is " + std::to_string(kMaxUpvalues));
		f.proto.upvals.push_back(UpvalDesc{in_stack, static_cast<uint8_t>(index), name});
		return static_cast<int>(f.proto.upvals.size() - 1);
	}

	// `is_const` is set when the captured local was declared `const`.
	int resolve_upvalue(FuncState &f, Symbol name, bool &is_const)
	{
		if (!f.prev)
			return -1;
		int li = find_local(*f.prev, name);
		if (li >= 0)
		{
			f.prev->locals[li].captured = true;
			is_const = f.prev->locals[li].is_const;
			return add_upvalue(f, true, f.prev->locals[li].reg, name);
		}
		int u = resolve_upvalue(*f.prev, name, is_const);
		if (u >= 0)
			return add_upvalue(f, false, u, name);
		return -1;
	}

	NameRef resolve(Symbol name)
	{
		NameRef r;
		int li = find_local(*fs, name);
		if (li >= 0)
		{
			r.kind = NameKind::Local;
			r.index = fs->locals[li].reg;
			r.is_const = fs->locals[li].is_const;
			r.is_ref = fs->locals[li].is_ref;
			return r;
		}
		int u = resolve_upvalue(*fs, name, r.is_const);
		if (u >= 0)
		{
			r.kind = NameKind::Upvalue;
			r.index = u;
			return r;
		}
		int slot = module_lookup(name);
		if (slot >= 0)
		{
			r.kind = NameKind::Module;
			r.index = slot;
			r.is_const = m_ns.constants.contains(name.id);
			return r;
		}
		// A name pulled in bare by `import M for X` reads M's slot in the shared vector.
		if (auto it = m_imported_names.find(name.id); it != m_imported_names.end())
		{
			r.kind = NameKind::Module;
			r.index = it->second;
			r.is_const = m_imported_consts.contains(name.id);
			return r;
		}
		// An isolate global (design §11 search order: … → module namespace → isolate
		// globals): a `global var` declared by any module of the session, or a value
		// the embedder injected with Runtime::add_global. Same shared slot vector, so
		// the ordinary module opcodes serve it.
		if (m_env && m_env->loader)
		{
			int gslot = m_env->loader->find_global(name);
			if (gslot >= 0)
			{
				r.kind = NameKind::Module;
				r.index = gslot;
				r.is_const = m_env->loader->is_global_const(name);
				return r;
			}
		}
		if (Class *c = class_by_name(name))
		{
			r.kind = NameKind::ClassObject;
			r.cls = c;
			return r;
		}
		if (is_generic_name(name))
		{
			r.kind = NameKind::Generic;
			return r;
		}
		return r;
	}

	// A top-level `function` defined anywhere in this module (pass 1), or an
	// already-registered generic with at least one method (builtins, or a function
	// from an earlier REPL chunk). A generic emptied by journal retraction is treated
	// as undefined, so a name resolves to `None` again. Also consulted by
	// `compile_call` for `ClassName(args)`, which resolves to the class object first
	// but calls the factory generic of the same name when there is one.
	bool is_generic_name(Symbol name) const
	{
		if (m_module_generics.contains(name.id))
			return true;
		GenericFunction *g = find_generic(name);
		return g && g->methods.size() > 0;
	}

	// --- constants ---
	// The index of a constant in the pool of the function, added at the end of the pool if no constant has the same
	// bits. Proto::add_constant looks for them in the whole pool, which takes a time that grows with the square of
	// the number of constants (0.4 s for 60 000 numbers). Beyond a few constants, a table from the bits of each
	// constant to its first index answers at once. The result is the same: same bits, same index, same order.
	int add_constant(Variant v)
	{
		Proto &p = P();
		if (p.constants.size() < kIndexedConstants)
			return p.add_constant(std::move(v)); // most functions: a short pool, which a scan reads faster
		auto &index = fs->constant_index;
		for (intptr_t &i = fs->constants_indexed; i < p.constants.size(); ++i)
			if (index.find(p.constants[i].value().bits()) == index.end()) // the first one keeps the index
				index.insert(p.constants[i].value().bits(), static_cast<int>(i));
		const uint64_t bits = v.value().bits();
		if (auto it = index.find(bits); it != index.end())
			return it->second;
		p.constants.push_back(std::move(v));
		return static_cast<int>(p.constants.size() - 1); // indexed by the next call
	}
	static constexpr intptr_t kIndexedConstants = 32;

	int k_int(int64_t v) { return add_constant(Variant(Value::make_int(v))); }
	int k_double(double v) { return add_constant(Variant(Value::make(v))); }
	int k_symbol(Symbol s) { return add_constant(Variant(Value::make_symbol(s))); }
	int k_string(const String &s) { return add_constant(Variant(s.to_value())); }
	int k_class(Class *c) { return add_constant(Variant(class_object(c))); }

	// --- expression compilation ---
	void expr_to(Ast *node, int dest);
	int expr_any(Ast *node);
	// expr_any into a register nothing else can overwrite (see the definition): for an
	// index or key that a store and its later write-back must agree on.
	int expr_owned(Ast *node);

	void compile_binary(BinaryExpression *b, int dest);
	void compile_logical(BinaryExpression *b, int dest); // and/or
	void compile_concat_parts(AstList &parts, int dest, uint32_t line);
	void compile_call(CallExpression *c, int dest);
	// Promote an lvalue argument to a reference at a `ref` parameter position,
	// driven by the callee's uniform ref-mask (design/references.md §6).
	void emit_promote_arg(Ast *arg, int r);
	// Load argument `arg` into register `r` for an *indirect* call whose callee sits
	// in register `callee`: the callee's ref-mask is consulted at runtime (§6.2).
	void emit_maybe_promote_arg(Ast *arg, int r, int callee);
	// Why `arg` cannot be passed by reference although it has the form of an lvalue (a `const`, a variable of
	// another module, an element of a slice), or an empty string. An indirect call may still pass its value.
	std::string unwritable_reason(Ast *arg);
	// The same for the object of a write (one level of the path; see prepare_path_levels).
	std::string unwritable_object(Ast *obj);
	void compile_conditional(ConditionalExpression *c, int dest);
	// `dispatched`: the function is a version of a generic, which has checked the types of its arguments.
	int compile_function(FunctionDefinition *f, bool dispatched = false);
	// Record the typed parameters of a function that is called without dispatch (local, nested or anonymous), so
	// that its calls check them.
	void add_param_checks(FunctionDefinition *f, Proto &child);
	static bool is_object(const TypeRef &t) { return t.kind == TypeRef::Concrete && t.value == CID_OBJECT; }
	// Load the class that `t` stands for into register `r`.
	void emit_class(const TypeRef &t, int r, Ast *node);
	// Load the keyword options of a call, as (Symbol, value) pairs, after its arguments. Returns their number.
	int emit_options(CallExpression *c);
	// Add the arguments of a call to the List in `listreg`, with the items of those written `xs...`.
	void emit_splat_arguments(CallExpression *c, int listreg);

	// --- statement compilation ---
	void compile_stmt(Ast *node);
	void lower_stmt(Ast *node); // compile_stmt() without the recovery after an error
	void lower_statement(Ast *node); // lower_stmt() without the mark for the debugger
	void compile_block(StatementList *sl);
	void compile_declaration(Declaration *d);
	void compile_assignment(Assignment *a);
	void assign_plain(Ast *target, Ast *value);
	// An assignment to a name that is not a variable (`known`: it is a function or a class): an error.
	void undeclared_target(Variable *v, bool known);
	// Load an index target's object into a register for in-place mutation, collecting
	// into `chain` what it takes to propagate the mutation back (see WbStep).
	int load_index_object(IndexExpression *ix, WbChain &chain);
	// Replay a chain, outermost step first. Emitted after the store that mutated the
	// object, and before the caller frees its temporaries — every register the chain
	// names must still be live.
	void emit_writeback(const WbChain &chain, uint32_t line);
	// Emitted immediately before a store whose object was loaded through `chain`: lets
	// the VM run that store and its write-backs in place when the path is the aggregate's
	// only owner (Opcode::INPLACE), instead of copying every level of it. Must be
	// followed by exactly the store and then emit_writeback(chain), with every operand
	// of both already evaluated — the registers from free_reg up are declared dead.
	void emit_inplace(const WbChain &chain, uint32_t line);
	// Emit a slice's start/stop/step into the three consecutive registers base,
	// base+1, base+2 (an absent part becomes null → the runtime default).
	void emit_slice_parts(SliceExpression *sl, int base);
	// The indices of a multi-dimensional access with a slice: a block of 3 registers per axis from the first free one, as
	// GETVIEW and SETVIEW take it. Returns the mask of the axes that have an index instead of a slice.
	uint32_t emit_axis_parts(IndexExpression *ix, Ast *node);
	// Record the keyword-only options (params with a default) on the proto and emit the
	// prologue that fills each unsupplied slot (the missing sentinel) with its default.
	void emit_option_prologue(AstList &params);
	void compile_if(IfStatement *s);
	void compile_while(WhileStatement *s);
	int declare_condition_local(Declaration *d);
	void publish_condition_local(Declaration *d, int reg);
	void compile_repeat(RepeatStatement *s);
	void compile_for_numeric(ForNumeric *s);
	void compile_for_each(ForEach *s);
	void compile_for_each_ref(ForEach *s); // `for ref v in …` (design §12)
	// `spawn f(args…)` (design §13). `dest` receives the handle of the thread; -1 discards it.
	void compile_spawn(SpawnExpression *s, int dest);
	void compile_import(ImportStatement *s); // `import M` (design §11)
	void import_clause(ImportStatement *s, const ImportClause &clause); // one of its modules
	// Bind one `for X [as Z]` selector: make the (possibly renamed) name resolve to M's
	// public binding. `modname` is M's display name, for diagnostics.
	void bind_imported_name(Ast *s, LoadedModule *m, Symbol modname, Symbol name, Symbol rename);

	void compile_return(ReturnStatement *s);
	void compile_try(TryStatement *s);
	void compile_throw(ThrowStatement *s);
	void compile_named_function(FunctionDefinition *f); // nested (local) named fn

	// A top-level `function` / class `method` (design §6) is a method on a generic.
	// Resolve a declared type annotation to a TypeRef (Object if unannotated), and
	// register a method's signature as a Proto MethodDef. `self` is the enclosing
	// class for a method's implicit `this` param (null for a free function).
	TypeRef type_ref(Ast *type_node);
	int add_method_def(FunctionDefinition *f, TypeRef self, bool have_self);

	// --- classes (design §5.6/§6) ---
	static Symbol this_symbol(); // the reserved `this` local name (a keyword, never a user id)
	void compile_cast(CastExpression *c, int dest);
	void compile_list_comprehension(ListComprehension *c, int dest);
	int compile_method(FunctionDefinition *m, bool is_init, ClassDeclaration *cls);
	// A class defines only the methods the language calls on its own (design §5.6):
	// init, to_string, get_item, set_item, iterate and next, each with its arity.
	void check_method_signature(FunctionDefinition *m);
	// The type of the result of a method: the one that is declared, which must suit the operation that calls the method.
	TypeRef method_result(FunctionDefinition *m);
	// Check the result in register `t`. `to_string` must give a text, never null.
	void emit_result_check(int t, Ast *node);
	// Compile the `@defaults(this)` thunk that applies this class's OWN field-default
	// initializers to the instance (raw, in place) and returns it. Compiled as a child
	// proto in the defining module so those initializers resolve here; base defaults are
	// chained at runtime (INITDEFAULTS walks the class hierarchy). Returns the child-proto
	// index, or -1 when the class declares no field default (no thunk needed).
	int compile_defaults_thunk(ClassDeclaration *cls);
	int compile_accessor(FieldDeclaration *fd, bool is_setter); // -> module child-proto index
	void compile_class(ClassDeclaration *c);
	// Lower `ClassName(args)` construction. `class_slot` is the module slot holding the
	// class object (any module's — local or imported), or ignored when `builtin` names a
	// constructible builtin (the Error subtree). Needs no ClassDeclaration.
	void construct(int class_slot, Class *builtin, CallExpression *call, int dest);
	// `this.field` reaches the raw slot (bypassing accessor routing and the runtime
	// privacy check) when it names the field whose own accessor is being compiled
	// (recursion safety) or a private field of the class hierarchy (which has no
	// accessor and is accessible only through `this`). Any other object expression
	// goes through the checked/routed GETFIELD/SETFIELD.
	bool this_raw_field(Ast *obj, Symbol field) const noexcept
	{
		if (!obj->is<ThisExpression>())
			return false;
		return (m_accessor_field != NO_SYMBOL && field == m_accessor_field) ||
		       m_local_fields.contains(field.id);
	}
	// Load an object expression so a field or element of it can be mutated, appending
	// to `chain` whatever it takes to put the result back (nothing, when the object is
	// a local whose register IS the storage). Nested lvalues recurse: each level reads
	// its container out of the one below and adds a step.
	int load_object_for_write(Ast *obj, WbChain &chain);
	// The two halves of load_object_for_write. prepare_path evaluates what the object
	// expression evaluates and reserves a register per level; read_path emits the reads
	// into those registers and fills `chain`, returning the object's register. A store
	// prepares the path, evaluates its value, and only then reads. read_path may be
	// emitted more than once for the same path (it reuses the registers).
	WritePath prepare_path(Ast *obj);
	void prepare_path_levels(Ast *obj, WritePath &path);
	int read_path(const WritePath &path, WbChain &chain);
	// True when evaluating `node` cannot run any code, so nothing can change between
	// two reads of a container that straddle it.
	static bool is_inert(Ast *node) noexcept;
	// Whether evaluating `node` can run code of the script, which may assign a variable of this function: through a
	// function that has captured it, or through a `ref` parameter that it is given to. Numbers, names, operators and
	// literals of lists cannot; a call can, and so can everything that may call a method or an accessor (an index, a
	// field, a text built from values).
	static bool can_run_code(Ast *node) noexcept;
	// expr_any(node) for an operand that is used after `later` has been evaluated. A local variable lends its own
	// register (expr_any), so the instruction would read the value that the variable has *then*: if `later` can run
	// code, the operand gets a register of its own, and keeps the value it had when it was evaluated. A variable of the
	// script or a captured one is always read into a register at that point, so `x + change()` gave another result
	// for a local `x` than for these.
	// `copied` tells that the register is such a copy, which drop_copy() empties once the instruction has used it: a
	// register keeps its value until it is reused, and a list with a second owner is copied by its next store.
	int expr_before(Ast *node, Ast *later, bool &copied)
	{
		copied = false;
		const int before = fs->free_reg;
		const int r = expr_any(node);
		if (r >= before || !can_run_code(later))
			return r; // a register of its own already, or nothing can change the variable
		const int t = reg_alloc(node);
		emit_ABC(Opcode::MOVE, t, r, 0, ln(node));
		copied = true;
		return t;
	}
	void drop_copy(int reg, bool copied, uint32_t line)
	{
		if (copied)
			emit_ABC(Opcode::LOADNULL, reg, 0, 0, line);
	}
	// Whether `reg` is the register of a variable that is in scope.
	bool is_local_register(int reg) const
	{
		for (intptr_t i = 0; i < fs->locals.size(); ++i)
			if (fs->locals[i].reg == reg && fs->locals[i].name != NO_SYMBOL)
				return true;
		return false;
	}

	static Opcode arith_opcode(Lexeme op, bool &swap_operands, bool &is_compare);

	// One enclosing `try` per entry: its finally body (nullable) and whether its
	// handler is still on the VM handler stack (true in the try body, false once its
	// catch clauses run). `return`/`break`/`continue` walk this to run the finallys —
	// and POPTRY the still-active handlers — of the `try`s they exit.
	struct FinallyCtx
	{
		Ast *finally_body;
		bool handler_active;
		// The scope of the `try` statement, to which its finally block belongs wherever a copy of it is emitted: the
		// numbers of locals, of loops and of write-backs of by-ref loops when the `try` starts.
		intptr_t locals = 0;
		intptr_t loops = 0;
		intptr_t writebacks = 0;
	};
	Vector<FinallyCtx> m_finally_stack;
	void emit_finally_unwind(int down_to);
	// The copy of the finally block of m_finally_stack[index] that an early exit runs.
	void emit_finally_copy(intptr_t index);

	// Takes the items of a stack of the lowerer from `from` out of it, and puts them back at the end of the scope,
	// whatever happened to the stack meanwhile (an error included).
	template<class T>
	struct Cut
	{
		Cut(Vector<T> &stack, intptr_t from) : stack(stack), from(from)
		{
			for (intptr_t i = from; i < stack.size(); ++i)
				tail.push_back(std::move(stack[i]));
			while (stack.size() > from)
				stack.pop_back();
		}
		~Cut()
		{
			while (stack.size() > from)
				stack.pop_back();
			for (intptr_t i = 0; i < tail.size(); ++i)
				stack.push_back(std::move(tail[i]));
		}
		Cut(const Cut &) = delete;
		Cut &operator=(const Cut &) = delete;

		Vector<T> &stack;
		intptr_t from;
		Vector<T> tail;
	};

	FuncState *fs = nullptr;
	uint32_t m_stmt_line = 0; // the line of the statement being lowered, for an error that has no node
	Vector<LoopCtx> m_loops;
	ModuleNamespace &m_ns; // persistent module namespace (owned by the caller)
	CompileEnv *m_env;     // import loader + slot allocator (null: imports forbidden)
	bool m_debug;          // whether `debug` statements are lowered in this chunk
	std::vector<CompileDiagnostic> *m_errors; // see CompileEnv::errors
	std::string m_module_file;                // see CompileDiagnostic: set just before the error is raised
	intptr_t m_module_line = 0;
	// Import alias -> the module it names, so `M.x` resolves to a GET_MODULE of x's
	// session-global slot in M's namespace (design §11). Keyed by the bound name (the
	// `as` alias if given, else the module name).
	FlatHashMap<uint32_t, LoadedModule *> m_import_aliases;

	// `import M for X`: a public var/const/class name brought bare into this module's
	// scope -> its session-global slot in the shared module-slot vector, so a bare read
	// (or `is`/type test) compiles to the same GET_MODULE as `M.X` (design §11). Names
	// live in the *importer's* scope but the slot belongs to M.
	FlatHashMap<uint32_t, int> m_imported_names;
	// The subset of `m_imported_names` whose bindings are `const` in their module.
	FlatHashSet<uint32_t> m_imported_consts;

	// The subset of `m_imported_names` whose names denote a class, so `x is X`, an `as X`
	// annotation, and construction detection can treat a bare imported class name like a
	// local one. Maps the bare (possibly renamed) name -> M's session-global class slot.
	FlatHashMap<uint32_t, int> m_imported_classes;

	// Names declared as generic methods by this module's top-level `function`s
	// (non-`local`). Populated in pass 1 so a call to a function defined later —
	// or one that only exists once DEFMETHOD runs — resolves to a generic call.
	FlatHashSet<uint32_t> m_module_generics;

	// Uniform `ref` mask of each generic named in this module (bit i => argument
	// position i is `ref`). Populated in pass 1 so a call can promote the right
	// argument slots (design/references.md §6) without a runtime mask lookup. For a
	// generic not defined in this module (a builtin, or an earlier REPL chunk) the
	// mask comes from the registered GenericFunction instead (see generic_ref_mask).
	FlatHashMap<uint32_t, uint64_t> m_generic_ref_mask;

	// The compile-time `ref` mask of a call target named `name`: this module's
	// definition if it has one, else the registered generic's uniform mask, else 0.
	uint64_t generic_ref_mask(Symbol name) const
	{
		auto it = m_generic_ref_mask.find(name.id);
		if (it != m_generic_ref_mask.end())
			return it->second;
		if (GenericFunction *g = find_generic(name))
			return g->ref_mask;
		return 0;
	}

	// The uniform `ref` mask of a function/method definition, computed from its
	// parameters' `by_ref` flags. `have_self` shifts the explicit params past the
	// implicit `this` at position 0 (which is never `ref`).
	static uint64_t compute_ref_mask(FunctionDefinition *f, bool have_self)
	{
		uint64_t mask = 0;
		int pos = have_self ? 1 : 0;
		for (auto &p : f->params)
		{
			if (p->as<Parameter>()->by_ref)
				mask |= (uint64_t(1) << pos);
			++pos;
		}
		return mask;
	}

	// Names of top-level classes declared in this module → their AST (for
	// construction lowering and `this`/base type resolution). Classes are module
	// bindings holding a class object; the module slot is module_lookup(name).
	FlatHashMap<uint32_t, ClassDeclaration *> m_module_classes;

	// The field whose accessor body is currently being compiled (NO_SYMBOL if none),
	// so `this.<that field>` compiles to a raw slot access rather than re-entering
	// the accessor (design "Field accessors" recursion-safety rule).
	Symbol m_accessor_field = NO_SYMBOL;

	// Private field names reachable via `this` while compiling the current class's
	// methods/accessors: the class's own `local field`s plus, protected-style, those
	// of its in-module base chain.
	FlatHashSet<uint32_t> m_local_fields;
};

// --- suggestions --------------------------------------------------------------

std::string Lowerer::suggest(Symbol name, Wanted wanted)
{
	NameSuggester s(symbol_name(name));
	if (wanted == Wanted::Name)
	{
		for (FuncState *f = fs; f; f = f->prev)
			for (intptr_t i = f->locals.size() - 1; i >= 0; --i)
				if (f->locals[i].name != NO_SYMBOL && f->locals[i].name != this_symbol())
					s.add(f->locals[i].name);
		for (auto &e : m_ns.name_to_slot)
			s.add(Symbol(e.first));
		for (auto &e : m_imported_names)
			s.add(Symbol(e.first));
		for (auto &e : m_import_aliases)
			s.add(Symbol(e.first));
		for (auto id : m_module_generics)
			s.add(Symbol(id));
	}
	else
	{
		for (auto &e : m_module_classes)
			s.add(Symbol(e.first));
		for (auto &e : m_imported_classes)
			s.add(Symbol(e.first));
	}
	for (intptr_t i = 0; i < class_count(); ++i)
	{
		if (!has_class(static_cast<uint32_t>(i)))
			continue;
		Class *c = get_class(static_cast<uint32_t>(i));
		if (c && c->name && (c->flags & CLASS_BUILTIN) && !(c->flags & CLASS_META))
			s.add(std::string_view(c->name));
	}
	if (wanted == Wanted::Name)
	{
		for_each_generic([](GenericFunction *g, void *ctx) {
			if (g->methods.size() > 0)
				static_cast<NameSuggester *>(ctx)->add(g->name);
		}, &s);
	}
	return s.result();
}

// --- operator mapping ---------------------------------------------------------

Opcode Lowerer::arith_opcode(Lexeme op, bool &swap_operands, bool &is_compare)
{
	swap_operands = false;
	is_compare = false;
	switch (op)
	{
	case Lexeme::Plus: return Opcode::ADD;
	case Lexeme::Minus: return Opcode::SUB;
	case Lexeme::Star: return Opcode::MUL;
	case Lexeme::Slash: return Opcode::DIV;
	case Lexeme::Caret: return Opcode::POW;
	case Lexeme::Div: return Opcode::IDIV;
	case Lexeme::Mod: return Opcode::MOD;
	case Lexeme::Eq: is_compare = true; return Opcode::EQ;
	case Lexeme::NotEq: is_compare = true; return Opcode::NE;
	case Lexeme::Less: is_compare = true; return Opcode::LT;
	case Lexeme::LessEq: is_compare = true; return Opcode::LE;
	case Lexeme::Greater: is_compare = true; swap_operands = true; return Opcode::LT;
	case Lexeme::GreaterEq: is_compare = true; swap_operands = true; return Opcode::LE;
	default: return Opcode::HALT; // unreachable for valid ASTs
	}
}

// --- expressions --------------------------------------------------------------

int Lowerer::expr_owned(Ast *node)
{
	// expr_any, but the register is this expression's own. An index or key that a store
	// reads now and its write-back re-reads later must not be borrowed from a local: the
	// code in between — the assigned value's own side effects, or a whole loop body —
	// may assign to that local, and the write-back would then store into a different
	// slot than the one it read from.
	int before = fs->free_reg;
	int r = expr_any(node);
	if (r >= before)
		return r; // freshly allocated: nothing else can write it
	int t = reg_alloc(node);
	emit_ABC(Opcode::MOVE, t, r, 0, ln(node));
	return t;
}

int Lowerer::expr_any(Ast *node)
{
	if (auto *v = node->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		// A `ref` local must be dereferenced (via expr_to), so it can't be borrowed.
		if (nr.kind == NameKind::Local && !nr.is_ref)
			return nr.index; // borrow the local's register
	}
	int d = reg_alloc(node);
	expr_to(node, d);
	return d;
}

void Lowerer::expr_to(Ast *node, int dest)
{
	switch (node->kind)
	{
	case NodeKind::NullLiteral:
		emit_ABC(Opcode::LOADNULL, dest, 0, 0, ln(node));
		break;
	case NodeKind::BoolLiteral:
		emit_ABC(Opcode::LOADBOOL, dest, node->as<BoolLiteral>()->value ? 1 : 0, 0, ln(node));
		break;
	case NodeKind::IntegerLiteral:
	{
		int64_t v = node->as<IntegerLiteral>()->value;
		if (!Value::is_int_range(v))
			error(node, "[Value error] integer literal out of range (from -140737488355328 to 140737488355327)");
		if (v >= -32768 && v <= 32767)
			emit_AsBx(Opcode::LOADI, dest, static_cast<int>(v), ln(node));
		else
			emit_ABx(Opcode::LOADK, dest, static_cast<uint32_t>(k_int(v)), ln(node));
		break;
	}
	case NodeKind::FloatLiteral:
		emit_ABx(Opcode::LOADK, dest, static_cast<uint32_t>(k_double(node->as<FloatLiteral>()->value)),
		         ln(node));
		break;
	case NodeKind::StringLiteral:
		emit_ABx(Opcode::LOADK, dest, static_cast<uint32_t>(k_string(node->as<StringLiteral>()->value)),
		         ln(node));
		break;
	case NodeKind::StringInterpolation:
		compile_concat_parts(node->as<StringInterpolation>()->parts, dest, ln(node));
		break;
	case NodeKind::ConcatExpression:
		compile_concat_parts(node->as<ConcatExpression>()->parts, dest, ln(node));
		break;
	case NodeKind::Variable:
	{
		auto *v = node->as<Variable>();
		NameRef nr = resolve(v->name);
		switch (nr.kind)
		{
		case NameKind::Local:
			if (nr.is_ref)
				emit_ABC(Opcode::DEREF, dest, nr.index, 0, ln(node)); // read through the ref
			else if (nr.index != dest)
				emit_ABC(Opcode::MOVE, dest, nr.index, 0, ln(node));
			break;
		case NameKind::Upvalue:
			emit_ABC(Opcode::GETUPVAL, dest, nr.index, 0, ln(node));
			break;
		case NameKind::Module:
			emit_ABx(Opcode::GETMODULE, dest, static_cast<uint32_t>(nr.index), ln(node));
			break;
		case NameKind::ClassObject:
			emit_ABx(Opcode::LOADK, dest, static_cast<uint32_t>(k_class(nr.cls)), ln(node));
			break;
		case NameKind::Generic:
		{
			// A named function is a first-class value (design §6): load its singleton
			// Function cell. The cell resolves the generic by name per call, so
			// overloads added after the value was taken are still seen.
			Cell *fc = generic_function_value(v->name);
			emit_ABx(Opcode::LOADK, dest,
			         static_cast<uint32_t>(add_constant(Variant(Value::make_cell(fc)))),
			         ln(node));
			break;
		}
		case NameKind::None:
		{
			// A bare builtin constant (PI, E, …) inlines as a compile-time constant load.
			// No other binding can have its name (check_not_predefined).
			Value cv;
			if (find_constant(v->name, cv))
			{
				emit_ABx(Opcode::LOADK, dest,
				         static_cast<uint32_t>(add_constant(Variant(cv))), ln(node));
				break;
			}
			soft_error(node, "[Name error] undeclared name '" + std::string(symbol_name(v->name)) + "'",
			           Wanted::Name, v->name);
		}
		}
		break;
	}
	case NodeKind::UnaryExpression:
	{
		auto *u = node->as<UnaryExpression>();
		if (u->op == Lexeme::Plus)
		{
			expr_to(u->operand.get(), dest);
		}
		else if (auto *lit = u->operand->as<IntegerLiteral>();
		         lit && u->op == Lexeme::Minus && lit->value == -Value::INT_MIN_VALUE)
		{
			// The smallest Integer: its magnitude alone is out of range.
			emit_ABx(Opcode::LOADK, dest, static_cast<uint32_t>(k_int(Value::INT_MIN_VALUE)), ln(node));
		}
		else
		{
			int save = fs->free_reg;
			int r = expr_any(u->operand.get());
			emit_ABC(u->op == Lexeme::Minus ? Opcode::NEG : Opcode::NOT, dest, r, 0, ln(node));
			reg_free_to(save);
		}
		break;
	}
	case NodeKind::BinaryExpression:
	{
		auto *b = node->as<BinaryExpression>();
		if (b->op == Lexeme::And || b->op == Lexeme::Or)
			compile_logical(b, dest);
		else
			compile_binary(b, dest);
		break;
	}
	case NodeKind::IsExpression:
	{
		// `x is T`: load T's class object (a builtin loads a constant; a user or imported
		// class loads its module binding) and test membership. `T` is either a bare name
		// or a qualified `M.T` on an import alias — expr_to loads the class object for
		// both (design §11).
		auto *e = node->as<IsExpression>();
		bool ok = e->type->is<Variable>();
		if (auto *fa = e->type->as<FieldAccess>())
			if (auto *mv = fa->object->as<Variable>())
				ok = m_import_aliases.find(mv->name.id) != m_import_aliases.end();
		if (!ok)
			error(e->type.get(), "[Type error] expected a class name after 'is'");
		int save = fs->free_reg;
		int b = expr_any(e->expr.get());
		int cr = reg_alloc(e->type.get());
		expr_to(e->type.get(), cr);
		emit_ABC(Opcode::IS, dest, b, cr, ln(node));
		reg_free_to(save);
		break;
	}
	case NodeKind::IndexExpression:
	{
		auto *e = node->as<IndexExpression>();
		bool has_slice = false;
		for (auto &ix : e->indices)
			if (ix->is<SliceExpression>())
				has_slice = true;
		if (e->indices.size() == 1 && has_slice)
		{
			int save = fs->free_reg;
			bool copied;
			int b = expr_before(e->object.get(), e->indices[0].get(), copied);
			int c = reg_alloc(node); // slice base: start, stop, step (3 consecutive regs)
			reg_alloc(node);
			reg_alloc(node);
			emit_slice_parts(e->indices[0]->as<SliceExpression>(), c);
			emit_ABC(Opcode::GETSLICE, dest, b, c, ln(node));
			drop_copy(b, copied, ln(node));
			reg_free_to(save);
			break;
		}
		if (e->indices.size() > 1 && has_slice)
		{
			// Multi-dimensional slicing (NumArray): object then a 3-register slice-part block
			// per axis; scalar axes (marked in the mask) collapse. GETVIEW builds a view.
			int save = fs->free_reg;
			int objbase = reg_alloc(node);
			expr_to(e->object.get(), objbase);
			int rank = static_cast<int>(e->indices.size());
			uint32_t scalar_mask = emit_axis_parts(e, node);
			emit_ABC(Opcode::GETVIEW, dest, objbase, rank, ln(node));
			emit_extra(scalar_mask, ln(node));
			reg_free_to(save);
			break;
		}
		if (e->indices.size() > 1)
		{
			// Multi-dimensional scalar indexing (NumArray only): object then one register per
			// index, staged contiguously; GETIDXN reads the element.
			int save = fs->free_reg;
			int objbase = reg_alloc(node);
			expr_to(e->object.get(), objbase);
			for (auto &ix : e->indices)
			{
				int r = reg_alloc(node);
				expr_to(ix.get(), r);
			}
			emit_ABC(Opcode::GETIDXN, dest, objbase, static_cast<int>(e->indices.size()), ln(node));
			reg_free_to(save);
			break;
		}
		int save = fs->free_reg;
		bool copied;
		int b = expr_before(e->object.get(), e->indices[0].get(), copied);
		int c = expr_any(e->indices[0].get());
		emit_ABC(Opcode::GETINDEX, dest, b, c, ln(node));
		drop_copy(b, copied, ln(node));
		reg_free_to(save);
		break;
	}
	case NodeKind::ListLiteral:
	{
		auto *e = node->as<ListLiteral>();
		int save = fs->free_reg;
		int base = reg_alloc(node);
		for (auto &it : e->items)
		{
			int r = reg_alloc(node);
			expr_to(it.get(), r);
		}
		emit_ABC(Opcode::NEWLIST, base, static_cast<int>(e->items.size()), 0, ln(node));
		reg_free_to(save);
		if (dest != base)
			emit_ABC(Opcode::MOVE, dest, base, 0, ln(node));
		break;
	}
	case NodeKind::ListComprehension:
		compile_list_comprehension(node->as<ListComprehension>(), dest);
		break;
	case NodeKind::ArrayLiteral:
	{
		// Stage every element (row-major source order) then NEWARRAY. C carries nrow
		// (0 => a 1-D array); the runtime stores column-major and promotes ints to Float.
		auto *e = node->as<ArrayLiteral>();
		int save = fs->free_reg;
		int base = reg_alloc(node);
		for (auto &el : e->elems)
		{
			int r = reg_alloc(node);
			expr_to(el.get(), r);
		}
		int nrow_code = (e->rank == 1) ? 0 : e->nrow;
		emit_ABC(Opcode::NEWARRAY, base, static_cast<int>(e->elems.size()), nrow_code, ln(node));
		reg_free_to(save);
		if (dest != base)
			emit_ABC(Opcode::MOVE, dest, base, 0, ln(node));
		break;
	}
	case NodeKind::TableLiteral:
	{
		auto *e = node->as<TableLiteral>();
		int save = fs->free_reg;
		int base = reg_alloc(node);
		for (intptr_t i = 0; i < static_cast<intptr_t>(e->keys.size()); ++i)
		{
			int kr = reg_alloc(node);
			expr_to(e->keys[i].get(), kr);
			int vr = reg_alloc(node);
			expr_to(e->values[i].get(), vr);
		}
		emit_ABC(Opcode::NEWTABLE, base, static_cast<int>(e->keys.size()), 0, ln(node));
		reg_free_to(save);
		if (dest != base)
			emit_ABC(Opcode::MOVE, dest, base, 0, ln(node));
		break;
	}
	case NodeKind::SetLiteral:
	{
		auto *e = node->as<SetLiteral>();
		int save = fs->free_reg;
		int base = reg_alloc(node);
		for (auto &it : e->items)
		{
			int r = reg_alloc(node);
			expr_to(it.get(), r);
		}
		emit_ABC(Opcode::NEWSET, base, static_cast<int>(e->items.size()), 0, ln(node));
		reg_free_to(save);
		if (dest != base)
			emit_ABC(Opcode::MOVE, dest, base, 0, ln(node));
		break;
	}
	case NodeKind::CallExpression:
		compile_call(node->as<CallExpression>(), dest);
		break;
	case NodeKind::SpawnExpression:
		compile_spawn(node->as<SpawnExpression>(), dest);
		break;
	case NodeKind::ConditionalExpression:
		compile_conditional(node->as<ConditionalExpression>(), dest);
		break;
	case NodeKind::FunctionDefinition:
	{
		auto *f = node->as<FunctionDefinition>();
		int idx = compile_function(f);
		emit_ABx(Opcode::CLOSURE, dest, static_cast<uint32_t>(idx), ln(node));
		break;
	}
	case NodeKind::ThisExpression:
	{
		// `this` is a hidden local at register 0 of a method; a closure nested in a
		// method reaches it as an upvalue (via the reserved `this` symbol).
		NameRef nr = resolve(this_symbol());
		if (nr.kind == NameKind::Local)
		{
			if (nr.index != dest)
				emit_ABC(Opcode::MOVE, dest, nr.index, 0, ln(node));
		}
		else if (nr.kind == NameKind::Upvalue)
			emit_ABC(Opcode::GETUPVAL, dest, nr.index, 0, ln(node));
		else
			soft_error(node, "[Name error] 'this' is only valid inside a method");
		break;
	}
	case NodeKind::CastExpression:
		compile_cast(node->as<CastExpression>(), dest);
		break;
	case NodeKind::FieldAccess:
	{
		auto *fa = node->as<FieldAccess>();
		// `M.x` where M is an imported module: resolve x to its session-global slot in
		// M's namespace and load it directly (design §11) — not a field access at all.
		if (auto *mv = fa->object->as<Variable>())
		{
			if (auto it = m_import_aliases.find(mv->name.id); it != m_import_aliases.end())
			{
				LoadedModule *m = it->second;
				if (!m->ns.exported.contains(fa->name.id))
				{
					soft_error(fa, "[Name error] module '" + std::string(symbol_name(mv->name)) +
					                   "' has no public member '" + std::string(symbol_name(fa->name)) +
					                   "'");
					break;
				}
				int slot = m->ns.name_to_slot.find(fa->name.id)->second;
				emit_ABx(Opcode::GETMODULE, dest, static_cast<uint32_t>(slot), ln(fa));
				break;
			}
		}
		int save = fs->free_reg;
		int o = expr_any(fa->object.get());
		int s = reg_alloc(fa);
		emit_ABx(Opcode::LOADK, s, static_cast<uint32_t>(k_symbol(fa->name)), ln(fa));
		Opcode get = this_raw_field(fa->object.get(), fa->name) ? Opcode::GETFIELDRAW
		                                                        : Opcode::GETFIELD;
		emit_ABC(get, dest, o, s, ln(fa));
		reg_free_to(save);
		break;
	}
	case NodeKind::SliceExpression:
		error(node, "[Index error] a slice is only valid inside '[ ]'");
	case NodeKind::RefExpression:
		error(node, "[Compile error] 'ref' is only valid as a call argument (design §7)");
	case NodeKind::SplatExpression:
		error(node, "[Compile error] '...' is only valid as a call argument");
	default:
		error(node, "[Compile error] unsupported expression");
	}
}

void Lowerer::compile_binary(BinaryExpression *b, int dest)
{
	bool swap = false, is_compare = false;
	Opcode op = arith_opcode(b->op, swap, is_compare);
	int save = fs->free_reg;
	bool copied;
	const int left = expr_before(b->lhs.get(), b->rhs.get(), copied);
	int l = left;
	int r = expr_any(b->rhs.get());
	if (swap)
		std::swap(l, r);
	emit_ABC(op, dest, l, r, ln(b));
	drop_copy(left, copied, ln(b));
	reg_free_to(save);
}

void Lowerer::compile_logical(BinaryExpression *b, int dest)
{
	// `a and b`: if a is falsy, result is a; else result is b.
	// `a or b` : if a is truthy, result is a; else result is b.
	// The first operand is stored in the register of the result before the second one is evaluated. If this register
	// is that of a variable (`x = y and x`), the second operand must not read it by then: it read the first operand
	// instead of the variable. The result is then built in a register of its own. A literal, or another variable,
	// cannot read the register, and the usual `x = x or "default"` needs nothing more.
	Ast *rhs = b->rhs.get();
	bool apart = false;
	// (If the first operand is the variable itself, as in `x = x or f()`, storing it changes nothing.)
	bool same_variable = false;
	if (auto *v = b->lhs->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		same_variable = nr.kind == NameKind::Local && !nr.is_ref && nr.index == dest;
	}
	if (is_local_register(dest) && !same_variable)
	{
		if (auto *v = rhs->as<Variable>())
		{
			NameRef nr = resolve(v->name);
			apart = nr.kind == NameKind::Local && nr.index == dest;
		}
		else
			apart = !is_inert(rhs);
	}
	const int save = fs->free_reg;
	const int result = apart ? reg_alloc(b) : dest;
	expr_to(b->lhs.get(), result);
	Opcode test = (b->op == Lexeme::And) ? Opcode::JMPF : Opcode::JMPT;
	intptr_t j = emit_jump(test, result, ln(b));
	expr_to(rhs, result);
	patch_jump(j);
	if (apart)
	{
		emit_ABC(Opcode::MOVE, dest, result, 0, ln(b));
		drop_copy(result, true, ln(b)); // the variable is the only owner of its value again
		reg_free_to(save);
	}
}

void Lowerer::compile_concat_parts(AstList &parts, int dest, uint32_t line)
{
	if (parts.empty())
	{
		emit_ABx(Opcode::LOADK, dest, static_cast<uint32_t>(k_string(String())), line);
		return;
	}
	int save = fs->free_reg;
	int base = reg_alloc(nullptr);
	for (auto &p : parts)
	{
		int r = (&p == &parts[0]) ? base : reg_alloc(nullptr);
		expr_to(p.get(), r);
	}
	int last = base + static_cast<int>(parts.size()) - 1;
	emit_ABC(Opcode::CONCAT, dest, base, last, line);
	reg_free_to(save);
}

void Lowerer::compile_conditional(ConditionalExpression *c, int dest)
{
	Vector<intptr_t> end_jumps;
	for (intptr_t i = 0; i < static_cast<intptr_t>(c->conds.size()); ++i)
	{
		int save = fs->free_reg;
		int cr = expr_any(c->conds[i].get());
		intptr_t jf = emit_jump(Opcode::JMPF, cr, ln(c));
		reg_free_to(save);
		expr_to(c->values[i].get(), dest);
		end_jumps.push_back(emit_jump(Opcode::JMP, 0, ln(c)));
		patch_jump(jf);
	}
	expr_to(c->else_value.get(), dest);
	for (intptr_t j : end_jumps)
		patch_jump(j);
}

void Lowerer::emit_promote_arg(Ast *arg, int r)
{
	// The callee's signature marks this position `ref`, so the argument must be an
	// lvalue whose storage the callee can write through (design/references.md §6). A
	// non-lvalue (literal or computed expression) is a compile error — the mutation
	// would have nowhere to go. In this stage the reference is still the second-class
	// register pointer (MAKEREF); Stage 4 replaces it with a boxed reference, and
	// container-element / field sources arrive with the CoW×ref stage.
	if (auto *v = arg->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		if (std::string why = unwritable_reason(arg); !why.empty())
			error(arg, why);
		switch (nr.kind)
		{
		case NameKind::Local:
			// A plain local promotes to a fresh box; a `ref` local forwards its box.
			emit_ABC(nr.is_ref ? Opcode::MOVE : Opcode::MAKEREF, r, nr.index, 0, ln(arg));
			break;
		case NameKind::Upvalue:
			emit_ABC(Opcode::PROMOTEUPVAL, r, nr.index, 0, ln(arg));
			break;
		case NameKind::Module:
			emit_ABx(Opcode::PROMOTEMODULE, r, static_cast<uint32_t>(nr.index), ln(arg));
			break;
		case NameKind::None:
			if (is_predefined(v->name)) // a value, like a literal
				error(arg, "[Compile error] a 'ref' parameter requires a variable, and '" +
				           std::string(symbol_name(v->name)) + "' is a predefined constant");
			soft_error(arg, "[Name error] reference to undeclared variable '" +
			                    std::string(symbol_name(v->name)) + "'", Wanted::Name, v->name);
			break;
		default:
			error(arg, "[Compile error] this variable cannot be passed by reference");
		}
		return;
	}
	// A list element `c[i]`: load the container for in-place mutation, promote the
	// element to a boxed reference, then write the (detached) container back (§7).
	// The container/index temporaries are freed afterwards: they must not stay
	// allocated, or the NEXT argument's staging slot lands past them and the callee
	// reads the leaked temp as its argument.
	if (auto *ix = arg->as<IndexExpression>())
	{
		if (ix->indices.size() != 1 || ix->indices[0]->is<SliceExpression>())
			error(arg, "[Index error] only a single-element reference is supported");
		int save = fs->free_reg;
		WbChain chain;
		int cont = load_index_object(ix, chain);
		int idxr = expr_any(ix->indices[0].get());
		emit_ABC(Opcode::PROMOTEINDEX, r, cont, idxr, ln(arg));
		emit_writeback(chain, ln(arg));
		reg_clear_to(save, chain, ln(arg));
		return;
	}
	// An object field `o.field`: as above, for a field slot.
	if (auto *fa = arg->as<FieldAccess>())
	{
		int save = fs->free_reg;
		WbChain chain;
		int obj = load_object_for_write(fa->object.get(), chain);
		int sreg = reg_alloc(fa);
		emit_ABx(Opcode::LOADK, sreg, static_cast<uint32_t>(k_symbol(fa->name)), ln(arg));
		emit_ABC(this_raw_field(fa->object.get(), fa->name) ? Opcode::PROMOTEFIELDRAW : Opcode::PROMOTEFIELD,
		         r, obj, sreg, ln(arg));
		emit_writeback(chain, ln(arg));
		reg_clear_to(save, chain, ln(arg));
		return;
	}
	error(arg, "[Compile error] a 'ref' parameter requires an lvalue: a variable, a list "
	           "element, or an object field");
}

std::string Lowerer::unwritable_object(Ast *obj)
{
	if (auto *v = obj->as<Variable>())
	{
		// `M.x = v` (or `M.x[i] = v`, a `ref` argument `M.x`): a module's bindings are
		// read-only to its importers; only the module's own code assigns them.
		if (m_import_aliases.find(v->name.id) != m_import_aliases.end())
			return "[Name error] the variables of module '" + std::string(symbol_name(v->name)) +
			       "' cannot be assigned through the module's name";
	}
	else if (auto *ix = obj->as<IndexExpression>())
	{
		if (ix->indices.size() != 1)
			return "[Index error] a multi-dimensional index cannot be the object of an "
			       "assignment (its elements are numbers, not containers)";
		if (ix->indices[0]->is<SliceExpression>())
			return "[Index error] a slice cannot be the object of an assignment";
	}
	return std::string();
}

std::string Lowerer::unwritable_reason(Ast *arg)
{
	if (auto *v = arg->as<Variable>())
	{
		// The callee could rebind a `const` through the reference. `this`, a const
		// local of every method, is left out: a method may still pass it by reference.
		if (v->name != this_symbol() && resolve(v->name).is_const)
			return "[Name error] cannot pass const '" + std::string(symbol_name(v->name)) + "' by reference";
		return std::string();
	}
	// `c[i]` or `o.field`: every level of the path to the container must be writable.
	for (Ast *obj = arg;;)
	{
		if (auto *ix = obj->as<IndexExpression>())
			obj = ix->object.get();
		else if (auto *fa = obj->as<FieldAccess>())
			obj = fa->object.get();
		else
			return std::string();
		if (std::string why = unwritable_object(obj); !why.empty())
			return why;
	}
}

void Lowerer::emit_maybe_promote_arg(Ast *arg, int r, int callee)
{
	// A constant, or a variable of another module, can be passed by value but not by reference. Which of the two this
	// call does is only known at runtime, so the error is raised there, if the callee marks the position `ref`.
	if (std::string why = unwritable_reason(arg); !why.empty())
	{
		emit_ABx(Opcode::LOADK, r, static_cast<uint32_t>(k_string(String(why))), ln(arg));
		emit_ABC(Opcode::NOREF, r, 0, callee, ln(arg));
		expr_to(arg, r);
		return;
	}
	// The callee is only known at runtime, so we cannot decide promotion now. A local
	// variable is a promotable lvalue: MAYBEPROMOTE forwards/boxes it iff the callee
	// marks the position `ref`. Any other argument is computed, then MAYBEBOX gives it
	// a (write-back-less) box only if the callee expects a reference there.
	bool lvalue = false;
	if (auto *v = arg->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		if (nr.kind == NameKind::Local)
		{
			emit_ABC(Opcode::MAYBEPROMOTE, r, nr.index, callee, ln(arg));
			return;
		}
		lvalue = nr.kind == NameKind::Upvalue || nr.kind == NameKind::Module;
	}
	else if (auto *ix = arg->as<IndexExpression>())
	{
		lvalue = ix->indices.size() == 1 && !ix->indices[0]->is<SliceExpression>();
	}
	else if (arg->is<FieldAccess>())
	{
		lvalue = true;
	}

	if (lvalue)
	{
		// The other lvalues (a captured or module variable, `c[i]`, `o.field`) are promoted as for a direct call, but
		// only if the callee marks the position `ref` (§6.2): MAYBEBOX turns a null into a reference exactly in that
		// case, and a reference is true for JMPF.
		emit_ABC(Opcode::LOADNULL, r, 0, 0, ln(arg));
		emit_ABC(Opcode::MAYBEBOX, r, 0, callee, ln(arg));
		intptr_t plain = emit_jump(Opcode::JMPF, r, ln(arg));
		emit_promote_arg(arg, r);
		intptr_t done = emit_jump(Opcode::JMP, 0, ln(arg));
		patch_jump(plain);
		expr_to(arg, r);
		patch_jump(done);
		return;
	}

	expr_to(arg, r);
	emit_ABC(Opcode::MAYBEBOX, r, 0, callee, ln(arg));
}

void Lowerer::compile_call(CallExpression *c, int dest)
{
	// `ClassName(args)` is construction, not a call (design §6): a user class, or the
	// builtin Error hierarchy (`throw Error("…")`).
	if (auto *v = c->callee->as<Variable>())
	{
		auto it = m_module_classes.find(v->name.id);
		if (it != m_module_classes.end())
		{
			construct(module_lookup(v->name), nullptr, c, dest);
			return;
		}
		// A class imported bare via `for`: construct it against its own module's slot. We
		// have no ClassDeclaration for it (it lives in another module), but construction
		// no longer needs one — field defaults run through the class's own `@defaults`
		// thunk, compiled in the defining module (design §11).
		if (auto imp = m_imported_classes.find(v->name.id); imp != m_imported_classes.end())
		{
			construct(imp->second, nullptr, c, dest);
			return;
		}
		// A class of an earlier chunk, unless a local variable of the same name hides it.
		if (int slot = session_class_slot(v->name); slot >= 0)
		{
			NameRef nr = resolve(v->name);
			if (nr.kind == NameKind::Module && nr.index == slot)
			{
				construct(slot, nullptr, c, dest);
				return;
			}
		}
		if (Class *bc = class_by_name(v->name); bc && is_a(bc, error_class()) && resolve(v->name).kind == NameKind::ClassObject)
		{
			construct(-1, bc, c, dest);
			return;
		}
	}
	// Qualified construction `M.C(args)`: same, against C's slot in M's namespace.
	if (auto *fa = c->callee->as<FieldAccess>())
		if (auto *mv = fa->object->as<Variable>())
			if (auto ai = m_import_aliases.find(mv->name.id); ai != m_import_aliases.end())
				if (ai->second->classes.contains(fa->name.id))
				{
					int slot = ai->second->ns.name_to_slot.find(fa->name.id)->second;
					construct(slot, nullptr, c, dest);
					return;
				}

	bool has_splat = false;
	for (auto &a : c->args)
		if (a->is<SplatExpression>())
			has_splat = true;

	int save = fs->free_reg;
	int base = reg_alloc(c);
	bool generic = false;
	// The callee's uniform ref-mask drives which argument slots are promoted to
	// references (design/references.md §6). Known at compile time for a named
	// generic; 0 otherwise (an indirect call promotes at runtime — Stage 5).
	uint64_t ref_mask = 0;

	if (auto *v = c->callee->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		switch (nr.kind)
		{
		case NameKind::Local:
			emit_ABC(nr.is_ref ? Opcode::DEREF : Opcode::MOVE, base, nr.index, 0, ln(c));
			break;
		case NameKind::Upvalue:
			emit_ABC(Opcode::GETUPVAL, base, nr.index, 0, ln(c));
			break;
		case NameKind::Module:
			emit_ABx(Opcode::GETMODULE, base, static_cast<uint32_t>(nr.index), ln(c));
			break;
		case NameKind::Generic:
			generic = true;
			ref_mask = generic_ref_mask(v->name);
			emit_ABx(Opcode::LOADK, base, static_cast<uint32_t>(k_symbol(v->name)), ln(c));
			break;
		case NameKind::ClassObject:
		{
			// `X(args)` on a builtin class calls the factory generic of the same name
			// when one is registered (`Regex("a")`, `File(path, "r")`). The class keeps
			// CLASS_BUILTIN, so `is X` and `: X` annotations still see it; only the call
			// is redirected. NEW + `:init` is deliberately not used here — it allocates a
			// plain instance and would never run the C++ constructor.
			if (is_generic_name(v->name))
			{
				generic = true;
				ref_mask = generic_ref_mask(v->name);
				emit_ABx(Opcode::LOADK, base, static_cast<uint32_t>(k_symbol(v->name)),
				         ln(c));
				break;
			}
			std::string cn(symbol_name(v->name));
			// A registered C++ class could get a factory; a core type never will, since
			// its values come from literals and conversions, not construction.
			if (nr.cls->flags & CLASS_FOREIGN)
				error(v, "[Compile error] no constructor is registered for class '" + cn + "'");
			error(v, "[Compile error] class '" + cn + "' cannot be constructed from a script");
		}
		case NameKind::None:
			soft_error(v, "[Name error] call to undeclared function '" +
			                  std::string(symbol_name(v->name)) + "'", Wanted::Name, v->name);
		}
	}
	else
	{
		expr_to(c->callee.get(), base);
	}

	if (has_splat)
	{
		// A splat makes the positional arity dynamic. Build one List of all positional
		// arguments (singles appended, splats' elements spread in), then CALLD unpacks
		// it into the callee window at runtime — resolving through the generic memo, not
		// the inline cache (design §6). Ref promotion and keyword options are not
		// supported on a splat call in M6 (see DEVIATIONS).
		if (!c->options.empty())
			error(c, "[Compile error] a call cannot use both '...' and keyword options");
		int listreg = reg_alloc(c); // == base + 1; CALLD reads the positional List here
		emit_ABC(Opcode::NEWLIST, listreg, 0, 0, ln(c));
		emit_splat_arguments(c, listreg);
		emit_ABC(Opcode::CALLD, base, listreg, 0, ln(c));
		reg_free_to(save);
		if (dest != base)
			emit_ABC(Opcode::MOVE, dest, base, 0, ln(c));
		return;
	}

	int nargs = static_cast<int>(c->args.size());
	for (int i = 0; i < nargs; ++i)
	{
		Ast *a = c->args[i].get();
		int r = reg_alloc(a);
		if (generic)
		{
			// Direct call: the callee's uniform ref-mask is known now (§6.1).
			if ((ref_mask >> i) & 1u)
				emit_promote_arg(a, r);
			else
				expr_to(a, r);
		}
		else
		{
			// Indirect call through a value: promote per the callee's runtime mask.
			emit_maybe_promote_arg(a, r, base);
		}
	}

	int nnamed = emit_options(c);

	if (generic)
	{
		emit_ABC(Opcode::CALLG, base, nargs, nnamed, ln(c));
		int ic = P().num_ic++;
		emit_extra(static_cast<uint32_t>(ic), ln(c));
	}
	else
	{
		emit_ABC(Opcode::CALL, base, nargs, nnamed, ln(c));
	}

	reg_free_to(save);
	if (dest != base)
		emit_ABC(Opcode::MOVE, dest, base, 0, ln(c));
}

int Lowerer::compile_function(FunctionDefinition *f, bool dispatched)
{
	if (f->incomplete)
		return skip_function(f);
	int num_fixed = 0;
	bool is_vararg = false;
	for (auto &p : f->params)
	{
		auto *param = p->as<Parameter>();
		if (param->default_value)
			continue; // keyword-only option: a trailing slot, not a fixed positional
		if (param->variadic)
			is_vararg = true; // its slot holds the packed List (design §6)
		else
			++num_fixed; // fixed positional (parser guarantees these precede the vararg)
	}

	auto child = std::make_unique<Proto>();
	child->name = f->name;
	child->num_params = num_fixed; // fixed positional count; vararg/option slots are locals
	child->is_vararg = is_vararg;
	child->ref_mask = compute_ref_mask(f, false); // for indirect-call promotion (§6.2)
	if (!dispatched)
		add_param_checks(f, *child);

	FuncState cfs(*child, fs, false);
	FuncState *saved = fs;
	fs = &cfs;
	cfs.finally_base = static_cast<int>(m_finally_stack.size());
	cfs.loop_base = static_cast<int>(m_loops.size());
	cfs.result_type = type_ref(f->return_type.get());

	for (auto &p : f->params)
		declare_param(p->as<Parameter>());
	emit_option_prologue(f->params); // bind keyword-option defaults before the body

	auto *body = f->body->as<StatementList>();
	compile_block(body);

	// Guarantee a trailing return.
	emit_ABC(Opcode::RET, 0, 0, 0, ln(f));
	child->num_regs = cfs.max_reg > child->num_params ? cfs.max_reg : child->num_params;

	fs = saved;
	int idx = static_cast<int>(fs->proto.children.size());
	fs->proto.children.push_back(std::move(child));
	return idx;
}

// --- statements ---------------------------------------------------------------

void Lowerer::compile_block(StatementList *sl)
{
	bool own = sl->scope;
	if (own)
		enter_block();
	for (auto &s : sl->statements)
		compile_stmt(s.get());
	if (own)
		exit_block(static_cast<uint32_t>(sl->line));
}

void Lowerer::compile_stmt(Ast *node)
{
	if (guarded([&] { lower_stmt(node); }))
		return;
	// The name of a declaration that has an error is declared all the same: its uses are not errors.
	if (auto *d = node->as<Declaration>())
	{
		if (!fs->is_module)
			declare_local(d->name, d->is_const, d);
		else if (module_lookup(d->name) < 0)
			module_define(d->name);
	}
	else if (auto *f = node->as<FunctionDefinition>(); f && !f->is_anonymous())
	{
		declare_local(f->name, false, f);
	}
}

void Lowerer::lower_stmt(Ast *node)
{
	const intptr_t start = P().code.size();
	m_stmt_line = ln(node);
	lower_statement(node);
	switch (node->kind)
	{
	case NodeKind::StatementList:
	case NodeKind::DebugStatement:
	case NodeKind::RepeatStatement:
	case NodeKind::TryStatement:
	case NodeKind::FunctionDefinition:
		break; // nothing to see before the statements that they contain
	default:
		P().mark_statement(start, ln(node));
	}
}

void Lowerer::lower_statement(Ast *node)
{
	switch (node->kind)
	{
	case NodeKind::StatementList:
		compile_block(node->as<StatementList>());
		break;
	case NodeKind::Declaration:
		compile_declaration(node->as<Declaration>());
		break;
	case NodeKind::Assignment:
		compile_assignment(node->as<Assignment>());
		break;
	case NodeKind::ExpressionStatement:
	{
		int save = fs->free_reg;
		int t = reg_alloc(node);
		expr_to(node->as<ExpressionStatement>()->expr.get(), t);
		reg_free_to(save);
		break;
	}
	case NodeKind::IfStatement:
		compile_if(node->as<IfStatement>());
		break;
	case NodeKind::WhileStatement:
		compile_while(node->as<WhileStatement>());
		break;
	case NodeKind::RepeatStatement:
		compile_repeat(node->as<RepeatStatement>());
		break;
	case NodeKind::ForNumeric:
		compile_for_numeric(node->as<ForNumeric>());
		break;
	case NodeKind::ReturnStatement:
		compile_return(node->as<ReturnStatement>());
		break;
	case NodeKind::LoopControl:
	{
		// A loop of an enclosing function is not a loop of this one: the jump would be patched into the code of the
		// other function (the parser refuses it too).
		if (static_cast<int>(m_loops.size()) <= fs->loop_base)
			error(node, "[Compile error] 'break'/'continue' outside a loop");
		auto *lc = node->as<LoopControl>();
		// Run the finally of every `try` between here and the loop before jumping.
		emit_finally_unwind(m_loops.back().finally_base);
		// The jump skips the CLOSE at the end of the blocks that it leaves. A variable of the body that a function has
		// captured is closed here, after the finally blocks, which may still use it or capture it: its register would
		// otherwise be shared with the next variable that takes it (the next pass after `continue`, or the code after
		// the loop). A function that is created later in the body cannot have run in this pass, so the captures known
		// at this point are all that count. The variable of the loop itself is below `body_reg` and stays open: the
		// passes share it.
		if (captures_from(m_loops.back().body_reg))
			emit_ABC(Opcode::CLOSE, m_loops.back().body_reg, 0, 0, ln(node));
		intptr_t j = emit_jump(Opcode::JMP, 0, ln(node));
		if (lc->kind_tok == Lexeme::Break)
			m_loops.back().breaks.push_back(j);
		else
			m_loops.back().continues.push_back(j);
		break;
	}
	case NodeKind::FunctionDefinition:
		compile_named_function(node->as<FunctionDefinition>());
		break;
	case NodeKind::TryStatement:
		compile_try(node->as<TryStatement>());
		break;
	case NodeKind::ThrowStatement:
		compile_throw(node->as<ThrowStatement>());
		break;
	case NodeKind::ForEach:
		compile_for_each(node->as<ForEach>());
		break;
	case NodeKind::ClassDeclaration:
		error(node, "[Compile error] classes may only be declared at the top level of a module");
	case NodeKind::SpawnExpression:
		compile_spawn(node->as<SpawnExpression>(), -1);
		break;
	case NodeKind::ImportStatement:
		// Top-level imports are consumed in pass 0; reaching here means a nested one.
		error(node, "[Compile error] 'import' is only allowed at the top level of a module");
	case NodeKind::DebugStatement:
		// Compile-time inclusion: outside debug mode the body is never lowered, so it emits
		// no code and its names are never resolved.
		if (m_env)
			m_env->has_debug = true;
		if (m_debug)
			compile_stmt(node->as<DebugStatement>()->body.get());
		break;
	default:
		error(node, "[Compile error] unsupported statement");
	}
}

void Lowerer::compile_declaration(Declaration *d)
{
	if (fs->is_module)
	{
		check_not_predefined(d->name, d);
		// A `global var/const` binds in the isolate-global namespace when the session
		// provides one (pass 1 declared it there); otherwise it degrades to a module
		// binding, which is also where plain declarations go.
		int slot = -1;
		if (d->modifier == DeclModifier::Global && m_env && m_env->loader)
			slot = m_env->loader->find_global(d->name);
		bool is_global = slot >= 0;
		if (slot < 0)
			slot = module_lookup(d->name);
		if (slot < 0)
			slot = module_define(d->name);
		mark_module_const(d, is_global);
		if (d->init)
		{
			int save = fs->free_reg;
			int t = reg_alloc(d);
			expr_to(d->init.get(), t);
			emit_ABx(Opcode::SETMODULE, t, static_cast<uint32_t>(slot), ln(d));
			reg_free_to(save);
		}
		return;
	}
	// A global lives in the session-wide namespace, which is declared from the module's
	// top level (pass 1); inside a function the name would silently become a local.
	if (d->modifier == DeclModifier::Global)
		error(d, "[Compile error] 'global' is only allowed at the top level of a module");
	// The variable exists once its first value is calculated: in `var x = x + 1`, the second `x` is the variable that
	// the new one hides (a parameter, a variable of an outer block or of the script), or an undeclared name. The name
	// was declared first, so the value was read from the register of the new variable, which holds whatever was left
	// there. A function is the exception: its body runs later, and calls the function through the variable.
	check_not_predefined(d->name, d);
	const int L = reg_alloc(d);
	const bool in_scope = d->init && d->init->is<FunctionDefinition>();
	if (in_scope)
		push_local({d->name, L, d->is_const, false});
	if (d->init)
		expr_to(d->init.get(), L);
	else
		emit_ABC(Opcode::LOADNULL, L, 0, 0, ln(d));
	if (!in_scope)
		push_local({d->name, L, d->is_const, false});
	fs->locals.back().start = static_cast<int>(P().code.size()); // until then, the register has an older value
}

void Lowerer::undeclared_target(Variable *v, bool known)
{
	if (is_predefined(v->name))
	{
		soft_error(v, "[Name error] cannot assign to '" + std::string(symbol_name(v->name)) +
		                  "', which is a predefined constant");
		return;
	}
	soft_error(v, "[Name error] cannot assign to '" + std::string(symbol_name(v->name)) +
	                  "' (assignment never declares — use 'var')",
	           known ? Wanted::Nothing : Wanted::Name, v->name, true);
	// The chunk is only checked. The error is that of the first assignment, not of the uses that follow it.
	if (fs->is_module)
		module_define(v->name);
	else
		declare_local(v->name, false, v);
}

void Lowerer::assign_plain(Ast *target, Ast *value)
{
	if (auto *v = target->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		switch (nr.kind)
		{
		case NameKind::Local:
			check_not_const(nr.is_const, v->name, target);
			if (nr.is_ref)
			{
				// Write through the reference so the caller's variable is updated (§7).
				int save = fs->free_reg;
				int t = reg_alloc(target);
				expr_to(value, t);
				emit_ABC(Opcode::SETREF, nr.index, t, 0, ln(target));
				reg_free_to(save);
			}
			else
				expr_to(value, nr.index);
			break;
		case NameKind::Upvalue:
		{
			check_not_const(nr.is_const, v->name, target);
			int t = expr_any(value);
			emit_ABC(Opcode::SETUPVAL, t, nr.index, 0, ln(target));
			break;
		}
		case NameKind::Module:
		{
			check_not_const(nr.is_const, v->name, target);
			if (nr.index == module_lookup(v->name))
				m_ns.classes.erase(v->name.id); // the name no longer stands for a class in later chunks
			int save = fs->free_reg;
			int t = reg_alloc(target);
			expr_to(value, t);
			emit_ABx(Opcode::SETMODULE, t, static_cast<uint32_t>(nr.index), ln(target));
			reg_free_to(save);
			break;
		}
		case NameKind::ClassObject:
		case NameKind::Generic:
		case NameKind::None:
			// Interactive leniency (design §11, REPL only): bare assignment to an
			// unresolved name auto-declares a session binding. Reads of unknown
			// names still error, and file runs are never lenient.
			if (nr.kind == NameKind::None && m_env && m_env->interactive && !is_predefined(v->name))
			{
				int slot = module_define(v->name);
				int save = fs->free_reg;
				int t = reg_alloc(target);
				expr_to(value, t);
				emit_ABx(Opcode::SETMODULE, t, static_cast<uint32_t>(slot), ln(target));
				reg_free_to(save);
				break;
			}
			undeclared_target(v, nr.kind != NameKind::None);
			expr_any(value);
		}
		return;
	}
	if (auto *ix = target->as<IndexExpression>())
	{
		bool has_slice = false;
		for (auto &ixx : ix->indices)
			if (ixx->is<SliceExpression>())
				has_slice = true;
		// Everything the target evaluates comes first, left to right, then the value;
		// the container itself is read last (see WritePath), so the store lands on
		// whatever the value's own evaluation left there.
		int save = fs->free_reg;
		WbChain chain;
		WritePath path = prepare_path(ix->object.get());
		if (ix->indices.size() > 1 && has_slice)
		{
			// Part of a multi-dimensional Array (`m[:, j] = v`): a 3-register block per axis, as for GETVIEW.
			int rank = static_cast<int>(ix->indices.size());
			int pbase = fs->free_reg;
			uint32_t scalar_mask = emit_axis_parts(ix, target);
			int val = expr_any(value);
			int o = read_path(path, chain);
			emit_inplace(chain, ln(target));
			emit_ABC(Opcode::SETVIEW, o, pbase, val, ln(target));
			emit_extra(static_cast<uint32_t>(rank) | (scalar_mask << 8), ln(target));
			emit_writeback(chain, ln(target));
			reg_free_to(save);
			return;
		}
		if (ix->indices.size() == 1 && ix->indices[0]->is<SliceExpression>())
		{
			int c = reg_alloc(target); // slice base: start, stop, step
			reg_alloc(target);
			reg_alloc(target);
			emit_slice_parts(ix->indices[0]->as<SliceExpression>(), c);
			int val = expr_any(value);
			int o = read_path(path, chain);
			emit_inplace(chain, ln(target));
			emit_ABC(Opcode::SETSLICE, o, c, val, ln(target));
			emit_writeback(chain, ln(target));
			reg_free_to(save);
			return;
		}
		if (ix->indices.size() > 1)
		{
			// Multi-dimensional scalar assignment (NumArray): indices in a contiguous block,
			// value in its own register; the object stays at `o` for in-place / write-back.
			int rank = static_cast<int>(ix->indices.size());
			int ibase = reg_alloc(target);
			for (int k = 1; k < rank; ++k)
				reg_alloc(target);
			for (int k = 0; k < rank; ++k)
				expr_to(ix->indices[k].get(), ibase + k);
			int val = expr_any(value);
			int o = read_path(path, chain);
			emit_inplace(chain, ln(target));
			emit_ABC(Opcode::SETIDXN, o, ibase, val, ln(target));
			emit_extra(static_cast<uint32_t>(rank), ln(target));
			emit_writeback(chain, ln(target));
			reg_free_to(save);
			return;
		}
		int i = expr_owned(ix->indices[0].get());
		int val = expr_any(value);
		int o = read_path(path, chain);
		emit_inplace(chain, ln(target));
		emit_ABC(Opcode::SETINDEX, o, i, val, ln(target));
		emit_writeback(chain, ln(target));
		reg_free_to(save);
		return;
	}
	if (auto *fa = target->as<FieldAccess>())
	{
		// obj.field = value: evaluate the value, read obj (with write-back for a value
		// class that detaches under SETFIELD), set the field, then propagate the object
		// back.
		int save = fs->free_reg;
		WbChain chain;
		WritePath path = prepare_path(fa->object.get());
		int s = reg_alloc(fa);
		emit_ABx(Opcode::LOADK, s, static_cast<uint32_t>(k_symbol(fa->name)), ln(target));
		int val = expr_any(value);
		int o = read_path(path, chain);
		Opcode set = this_raw_field(fa->object.get(), fa->name) ? Opcode::SETFIELDRAW
		                                                        : Opcode::SETFIELD;
		emit_inplace(chain, ln(target));
		emit_ABC(set, o, s, val, ln(target));
		emit_writeback(chain, ln(target));
		reg_free_to(save);
		return;
	}
	error(target, "[Compile error] invalid assignment target");
}

int Lowerer::load_object_for_write(Ast *obj, WbChain &chain)
{
	WritePath path = prepare_path(obj);
	return read_path(path, chain);
}

WritePath Lowerer::prepare_path(Ast *obj)
{
	WritePath path;
	prepare_path_levels(obj, path);
	// One register per level, in a block of their own: everything they are read from
	// (the root, the keys) is already in place below them.
	path.first_reg = fs->free_reg;
	for (intptr_t i = 0; i < path.levels.size(); ++i)
		reg_alloc(obj);
	return path;
}

void Lowerer::prepare_path_levels(Ast *obj, WritePath &path)
{
	// `this.f = v` mutates the receiver's own register directly (no write-back);
	// nested-closure `this` is an upvalue and is written back like any upvalue.
	if (obj->is<ThisExpression>())
	{
		NameRef nr = resolve(this_symbol());
		if (nr.kind == NameKind::Local)
		{
			path.root = nr.index;
			return;
		}
		if (nr.kind == NameKind::Upvalue)
		{
			path.levels.push_back({WbStep::Upvalue, nr.index, 0, ln(obj)});
			return;
		}
		error(obj, "[Name error] 'this' is only valid inside a method");
	}
	if (std::string why = unwritable_object(obj); !why.empty())
		error(obj, why);
	if (auto *ov = obj->as<Variable>())
	{
		NameRef nr = resolve(ov->name);
		if (nr.kind == NameKind::Local)
		{
			if (nr.is_ref)
				// Dereferenced to a temporary; a detaching mutation writes the copy
				// back through the ref.
				path.levels.push_back({WbStep::Ref, nr.index, 0, ln(obj)});
			else
				path.root = nr.index; // the local register IS the storage
			return;
		}
		if (nr.kind == NameKind::Module)
		{
			path.levels.push_back({WbStep::Module, nr.index, 0, ln(obj)});
			return;
		}
		if (nr.kind == NameKind::Upvalue)
		{
			path.levels.push_back({WbStep::Upvalue, nr.index, 0, ln(obj)});
			return;
		}
	}
	// A nested lvalue (`a[i][j] = v`, `a.b.c = v`, `a.b[i] = v`, …). Prepare the
	// container this one lives in — recursively, so the path reaches all the way down to
	// a binding — then evaluate this level's key. Reading this level shares the value
	// with the slot it came from, so the store that follows detaches a copy unless the
	// VM finds the path to be its only owner (Opcode::INPLACE); the write-back step
	// read_path adds for the level puts that copy back.
	if (auto *ix = obj->as<IndexExpression>())
	{
		prepare_path_levels(ix->object.get(), path);
		int key = expr_owned(ix->indices[0].get());
		path.levels.push_back({WbStep::Index, 0, key, ln(obj)});
		return;
	}
	if (auto *fa = obj->as<FieldAccess>())
	{
		bool raw = this_raw_field(fa->object.get(), fa->name);
		prepare_path_levels(fa->object.get(), path);
		int key = reg_alloc(obj);
		emit_ABx(Opcode::LOADK, key, static_cast<uint32_t>(k_symbol(fa->name)), ln(obj));
		path.levels.push_back({raw ? WbStep::FieldRaw : WbStep::Field, 0, key, ln(obj)});
		return;
	}
	// A general expression object (e.g. f()[i] = v): mutation targets a temporary.
	path.root = expr_any(obj);
}

int Lowerer::read_path(const WritePath &path, WbChain &chain)
{
	// Every register a step names — the container, the index or key — stays allocated
	// until the caller frees its temporaries, which it does only after emit_writeback.
	int cur = path.root;
	for (intptr_t i = 0; i < path.levels.size(); ++i)
	{
		const WritePath::Level &lv = path.levels[i];
		int o = path.first_reg + static_cast<int>(i);
		switch (lv.kind)
		{
		case WbStep::Module:
			emit_ABx(Opcode::GETMODULE, o, static_cast<uint32_t>(lv.a), lv.line);
			chain.push_back(WbStep{WbStep::Module, o, lv.a, 0});
			break;
		case WbStep::Upvalue:
			emit_ABC(Opcode::GETUPVAL, o, lv.a, 0, lv.line);
			chain.push_back(WbStep{WbStep::Upvalue, o, lv.a, 0});
			break;
		case WbStep::Ref:
			emit_ABC(Opcode::DEREF, o, lv.a, 0, lv.line);
			chain.push_back(WbStep{WbStep::Ref, o, lv.a, 0});
			break;
		case WbStep::Index:
			emit_ABC(Opcode::GETINDEX, o, cur, lv.key, lv.line);
			chain.push_back(WbStep{WbStep::Index, o, cur, lv.key});
			break;
		case WbStep::Field:
		case WbStep::FieldRaw:
			emit_ABC(lv.kind == WbStep::FieldRaw ? Opcode::GETFIELDRAW : Opcode::GETFIELD, o,
			         cur, lv.key, lv.line);
			chain.push_back(WbStep{lv.kind, o, cur, lv.key});
			break;
		case WbStep::Local:
			break; // never part of a path
		}
		cur = o;
	}
	return cur;
}

bool Lowerer::is_inert(Ast *node) noexcept
{
	switch (node->kind)
	{
	case NodeKind::NullLiteral:
	case NodeKind::BoolLiteral:
	case NodeKind::IntegerLiteral:
	case NodeKind::FloatLiteral:
	case NodeKind::StringLiteral:
	case NodeKind::Variable:
		return true;
	default:
		return false;
	}
}

bool Lowerer::can_run_code(Ast *node) noexcept
{
	if (!node)
		return false;
	switch (node->kind)
	{
	case NodeKind::NullLiteral:
	case NodeKind::BoolLiteral:
	case NodeKind::IntegerLiteral:
	case NodeKind::FloatLiteral:
	case NodeKind::StringLiteral:
	case NodeKind::Variable:
	case NodeKind::ThisExpression:
	case NodeKind::FunctionDefinition: // makes a function, does not call it
		return false;
	case NodeKind::UnaryExpression:
		return can_run_code(node->as<UnaryExpression>()->operand.get());
	case NodeKind::BinaryExpression:
	{
		// The operators are those of the engine for numbers, lists and arrays: no method stands behind them.
		auto *b = node->as<BinaryExpression>();
		return can_run_code(b->lhs.get()) || can_run_code(b->rhs.get());
	}
	case NodeKind::IsExpression:
		return can_run_code(node->as<IsExpression>()->expr.get());
	case NodeKind::ConditionalExpression:
	{
		auto *c = node->as<ConditionalExpression>();
		for (auto &e : c->conds)
			if (can_run_code(e.get()))
				return true;
		for (auto &e : c->values)
			if (can_run_code(e.get()))
				return true;
		return can_run_code(c->else_value.get());
	}
	case NodeKind::SliceExpression:
	{
		auto *sl = node->as<SliceExpression>();
		return can_run_code(sl->start.get()) || can_run_code(sl->stop.get()) || can_run_code(sl->step.get());
	}
	case NodeKind::ListLiteral:
		for (auto &e : node->as<ListLiteral>()->items)
			if (can_run_code(e.get()))
				return true;
		return false;
	case NodeKind::SetLiteral:
		for (auto &e : node->as<SetLiteral>()->items)
			if (can_run_code(e.get()))
				return true;
		return false;
	case NodeKind::ArrayLiteral:
		for (auto &e : node->as<ArrayLiteral>()->elems)
			if (can_run_code(e.get()))
				return true;
		return false;
	case NodeKind::TableLiteral:
	{
		auto *t = node->as<TableLiteral>();
		for (auto &e : t->keys)
			if (can_run_code(e.get()))
				return true;
		for (auto &e : t->values)
			if (can_run_code(e.get()))
				return true;
		return false;
	}
	default:
		// A call, a construction, `cast`, `spawn`; an index or a field (get_item, an accessor); a text built from
		// values (to_string); a list built from a loop (iterate, next).
		return true;
	}
}

int Lowerer::load_index_object(IndexExpression *ix, WbChain &chain)
{
	return load_object_for_write(ix->object.get(), chain);
}

void Lowerer::emit_writeback(const WbChain &chain, uint32_t line)
{
	// Outermost first: the copy this level mutated goes back into its container, which
	// may itself have detached under that store, so the container goes back into its own
	// container, and so on down to the binding.
	for (intptr_t i = static_cast<intptr_t>(chain.size()) - 1; i >= 0; --i)
	{
		const WbStep &w = chain[i];
		switch (w.kind)
		{
		case WbStep::Local:
			emit_ABC(Opcode::MOVE, w.a, w.src, 0, line);
			break;
		case WbStep::Module:
			emit_ABx(Opcode::SETMODULE, w.src, static_cast<uint32_t>(w.a), line);
			break;
		case WbStep::Upvalue:
			emit_ABC(Opcode::SETUPVAL, w.src, w.a, 0, line);
			break;
		case WbStep::Ref:
			emit_ABC(Opcode::SETREF, w.a, w.src, 0, line); // *ref = the mutated object
			break;
		case WbStep::Index:
			emit_ABC(Opcode::SETINDEX, w.a, w.key, w.src, line);
			break;
		case WbStep::Field:
			emit_ABC(Opcode::SETFIELD, w.a, w.key, w.src, line);
			break;
		case WbStep::FieldRaw:
			emit_ABC(Opcode::SETFIELDRAW, w.a, w.key, w.src, line);
			break;
		}
	}
}

void Lowerer::emit_inplace(const WbChain &chain, uint32_t line)
{
	// Nothing to write back means the object register is the storage itself (a plain
	// local) or a temporary: the store already mutates it in place.
	if (chain.empty() || chain.size() > 255 || fs->free_reg > 255)
		return;
	// Only the forms load_object_for_write produces are understood by the VM. (A by-ref
	// loop's chain may start with a Local step; it is never passed here.)
	for (const WbStep &w : chain)
		if (w.kind == WbStep::Local)
			return;
	emit_ABC(Opcode::INPLACE, fs->free_reg, static_cast<int>(chain.size()), 0, line);
}

void Lowerer::emit_class(const TypeRef &t, int r, Ast *node)
{
	if (t.kind == TypeRef::Concrete)
		emit_ABx(Opcode::LOADK, r, static_cast<uint32_t>(k_class(get_class(t.value))), ln(node));
	else
		emit_ABx(Opcode::GETMODULE, r, t.value, ln(node));
}

void Lowerer::emit_splat_arguments(CallExpression *c, int listreg)
{
	for (auto &arg : c->args)
	{
		int save = fs->free_reg;
		int tmp = reg_alloc(arg.get());
		auto *sp = arg->as<SplatExpression>();
		expr_to(sp ? sp->expr.get() : arg.get(), tmp);
		emit_ABC(sp ? Opcode::LISTEXTEND : Opcode::LISTAPPEND, listreg, tmp, 0, ln(arg.get()));
		reg_free_to(save);
	}
}

int Lowerer::emit_options(CallExpression *c)
{
	// They do not dispatch: the callee matches them into its option slots by name (design §6).
	for (auto &opt : c->options)
	{
		auto *na = opt->as<NamedArgument>();
		int symreg = reg_alloc(na);
		emit_ABx(Opcode::LOADK, symreg, static_cast<uint32_t>(k_symbol(na->name)), ln(na));
		int valreg = reg_alloc(na);
		expr_to(na->value.get(), valreg);
	}
	return static_cast<int>(c->options.size());
}

void Lowerer::emit_option_prologue(AstList &params)
{
	// Options are declared (and therefore registered) after the fixed params and any
	// vararg, in source order, so their names line up with the slots setup_callee_frame
	// fills. For each: if the slot is still the missing sentinel (not supplied by the
	// caller), evaluate the default into it; otherwise JMPSET skips the default.
	for (auto &p : params)
	{
		auto *param = p->as<Parameter>();
		if (!param->default_value)
			continue;
		fs->proto.option_names.push_back(param->name);
		NameRef nr = resolve(param->name); // the option's own register (a Local)
		intptr_t j = emit_jump(Opcode::JMPSET, nr.index, ln(param));
		{
			// The default value can use the parameters and the options before this one (`hi = lo`), which have their
			// value by now. This option and the next ones may not have one yet: their register holds the mark of an
			// option that was not given, which a default such as `x = x` copied into the variable of the script. Their
			// names are out of scope here, so that `x` is the variable around the function, or an undeclared name.
			struct Unnamed
			{
				Unnamed(Vector<Local> &locals, intptr_t first) : locals(locals), from(first < 0 ? locals.size() : first)
				{
					for (intptr_t i = from; i < locals.size(); ++i)
					{
						names.push_back(locals[i].name);
						locals[i].name = NO_SYMBOL;
					}
				}
				~Unnamed()
				{
					for (intptr_t i = 0; i < names.size() && from + i < locals.size(); ++i)
						locals[from + i].name = names[i];
				}
				Vector<Local> &locals;
				intptr_t from;
				Vector<Symbol> names;
			} unnamed(fs->locals, find_local(*fs, param->name));
			expr_to(param->default_value.get(), nr.index);
		}
		patch_jump(j);
		// A typed option is checked like a typed field, whether the caller gave it or the
		// default supplied it: a value of the declared type (or of a subtype), or null.
		// Options do not dispatch, so nothing else would check them.
		// The type is resolved as that of any parameter, not as an expression: a parameter
		// or a variable of the same name does not hide it.
		TypeRef t = type_ref(param->type.get());
		if (!is_object(t))
		{
			int save = fs->free_reg;
			int treg = reg_alloc(param);
			emit_class(t, treg, param);
			int k = static_cast<int>(fs->proto.option_names.size()) - 1;
			if (k > 255)
				error(param, "[Compile error] too many options");
			emit_ABC(Opcode::CHKOPT, nr.index, treg, k, ln(param));
			reg_free_to(save);
		}
	}
}

void Lowerer::emit_slice_parts(SliceExpression *sl, int base)
{
	auto part = [&](Ast *p, int r) {
		if (p)
			expr_to(p, r);
		else
			emit_ABC(Opcode::LOADNULL, r, 0, 0, ln(sl)); // absent part → runtime default
	};
	part(sl->start.get(), base);
	part(sl->stop.get(), base + 1);
	part(sl->step.get(), base + 2);
}

uint32_t Lowerer::emit_axis_parts(IndexExpression *ix, Ast *node)
{
	// One bit of the mask per axis, next to the number of axes in the extra operand of SETVIEW. The reads had no limit:
	// a 33rd index shifted a bit out of the mask (undefined), and the mask of more than 24 axes lost its high bits.
	static_assert(PHON_MAX_RANK <= 16, "the mask of the axes and their number share the 24 bits of EXTRA_ARG");
	if (ix->indices.size() > PHON_MAX_RANK)
		error(node, "[Index error] an Array cannot have so many dimensions");
	uint32_t scalar_mask = 0;
	for (size_t k = 0; k < static_cast<size_t>(ix->indices.size()); ++k)
	{
		int r = reg_alloc(node); // start, stop, step
		reg_alloc(node);
		reg_alloc(node);
		if (auto *sl = ix->indices[k]->as<SliceExpression>())
			emit_slice_parts(sl, r);
		else
		{
			expr_to(ix->indices[k].get(), r); // scalar axis: the index is in the first register
			scalar_mask |= (1u << k);
		}
	}
	return scalar_mask;
}

void Lowerer::compile_assignment(Assignment *a)
{
	if (a->op == Lexeme::Assign)
	{
		assign_plain(a->target.get(), a->value.get());
		return;
	}

	// Compound assignment: rewrite target op= value into target = target <op> value,
	// evaluating any index/object subexpression exactly once.
	bool is_concat = (a->op == Lexeme::ConcatEq);
	Lexeme binop;
	switch (a->op)
	{
	case Lexeme::PlusEq: binop = Lexeme::Plus; break;
	case Lexeme::MinusEq: binop = Lexeme::Minus; break;
	case Lexeme::StarEq: binop = Lexeme::Star; break;
	case Lexeme::SlashEq: binop = Lexeme::Slash; break;
	case Lexeme::ConcatEq: binop = Lexeme::Concat; break;
	default: error(a, "[Compile error] unsupported compound assignment");
	}

	auto emit_combine = [&](int dest, int cur, Ast *value) {
		if (is_concat)
		{
			int save = fs->free_reg;
			int b0 = reg_alloc(a);
			emit_ABC(Opcode::MOVE, b0, cur, 0, ln(a));
			int b1 = reg_alloc(a);
			expr_to(value, b1);
			emit_ABC(Opcode::CONCAT, dest, b0, b1, ln(a));
			reg_free_to(save);
		}
		else
		{
			bool sw = false, cmp = false;
			Opcode op = arith_opcode(binop, sw, cmp);
			int save = fs->free_reg;
			// `x += change()`: the variable is read before its new value is calculated, as in `x = x + change()`.
			const bool copied = is_local_register(cur) && can_run_code(value);
			if (copied)
			{
				int before = reg_alloc(a);
				emit_ABC(Opcode::MOVE, before, cur, 0, ln(a));
				cur = before;
			}
			int vr = expr_any(value);
			emit_ABC(op, dest, cur, vr, ln(a));
			drop_copy(cur, copied, ln(a));
			reg_free_to(save);
		}
	};

	if (auto *v = a->target->as<Variable>())
	{
		NameRef nr = resolve(v->name);
		switch (nr.kind)
		{
		case NameKind::Local:
			check_not_const(nr.is_const, v->name, a->target.get());
			if (nr.is_ref)
			{
				int save = fs->free_reg;
				int cur = reg_alloc(a);
				emit_ABC(Opcode::DEREF, cur, nr.index, 0, ln(a));
				int res = reg_alloc(a);
				emit_combine(res, cur, a->value.get());
				emit_ABC(Opcode::SETREF, nr.index, res, 0, ln(a));
				reg_free_to(save);
			}
			else
				emit_combine(nr.index, nr.index, a->value.get());
			break;
		case NameKind::Upvalue:
		{
			check_not_const(nr.is_const, v->name, a->target.get());
			int save = fs->free_reg;
			int t = reg_alloc(a);
			emit_ABC(Opcode::GETUPVAL, t, nr.index, 0, ln(a));
			emit_combine(t, t, a->value.get());
			emit_ABC(Opcode::SETUPVAL, t, nr.index, 0, ln(a));
			reg_free_to(save);
			break;
		}
		case NameKind::Module:
		{
			check_not_const(nr.is_const, v->name, a->target.get());
			int save = fs->free_reg;
			int t = reg_alloc(a);
			emit_ABx(Opcode::GETMODULE, t, static_cast<uint32_t>(nr.index), ln(a));
			emit_combine(t, t, a->value.get());
			emit_ABx(Opcode::SETMODULE, t, static_cast<uint32_t>(nr.index), ln(a));
			reg_free_to(save);
			break;
		}
		default:
			undeclared_target(v, nr.kind != NameKind::None);
			if (m_errors)
				m_errors->back().undeclared = false; // `var x += 1` is not a declaration
			expr_any(a->value.get());
		}
		return;
	}
	if (auto *ix = a->target->as<IndexExpression>())
	{
		const int rank = static_cast<int>(ix->indices.size());
		bool has_slice = false;
		for (auto &ixx : ix->indices)
			if (ixx->is<SliceExpression>())
				has_slice = true;
		// The element is read before the value is evaluated (left to right), and the
		// container is read again for the store, so that whatever the value's own
		// evaluation stored into it is kept (see WritePath). The path is not held in
		// registers meanwhile: a copy there would look like a second owner to those
		// stores. When the value cannot run code, one read serves both.
		int save = fs->free_reg;
		WbChain chain;
		WritePath path = prepare_path(ix->object.get());
		// The indices are evaluated once, into the block that both the read and the store take. With several of them,
		// the read also needs the object in the register before the block, which is emptied after it: a second owner
		// would make the store copy the array.
		int objbase = rank > 1 ? reg_alloc(a) : -1;
		int i = fs->free_reg;
		uint32_t scalar_mask = 0;
		if (rank == 1 && !has_slice)
			i = expr_owned(ix->indices[0].get());
		else if (has_slice)
			scalar_mask = emit_axis_parts(ix, a);
		else
			for (auto &ixx : ix->indices)
			{
				int r = reg_alloc(a);
				expr_to(ixx.get(), r);
			}
		int t = reg_alloc(a);
		int o = read_path(path, chain);
		if (rank == 1)
			emit_ABC(has_slice ? Opcode::GETSLICE : Opcode::GETINDEX, t, o, i, ln(a));
		else
		{
			emit_ABC(Opcode::MOVE, objbase, o, 0, ln(a));
			emit_ABC(has_slice ? Opcode::GETVIEW : Opcode::GETIDXN, t, objbase, rank, ln(a));
			if (has_slice)
				emit_extra(scalar_mask, ln(a));
			emit_ABC(Opcode::LOADNULL, objbase, 0, 0, ln(a));
		}
		if (is_inert(a->value.get()) || path.levels.empty())
			emit_combine(t, t, a->value.get());
		else
		{
			emit_ABC(Opcode::LOADNULL, path.first_reg,
			         static_cast<int>(path.levels.size()) - 1, 0, ln(a));
			emit_combine(t, t, a->value.get());
			chain.clear();
			o = read_path(path, chain);
		}
		emit_inplace(chain, ln(a));
		if (rank == 1)
			emit_ABC(has_slice ? Opcode::SETSLICE : Opcode::SETINDEX, o, i, t, ln(a));
		else
		{
			emit_ABC(has_slice ? Opcode::SETVIEW : Opcode::SETIDXN, o, i, t, ln(a));
			emit_extra(static_cast<uint32_t>(rank) | (scalar_mask << 8), ln(a));
		}
		emit_writeback(chain, ln(a));
		reg_free_to(save);
		return;
	}
	if (auto *fa = a->target->as<FieldAccess>())
	{
		// obj.field op= value: the same read-combine-store sequence as an indexed
		// target, with the field name as a constant key.
		int save = fs->free_reg;
		WbChain chain;
		bool raw = this_raw_field(fa->object.get(), fa->name);
		WritePath path = prepare_path(fa->object.get());
		int k = reg_alloc(a);
		emit_ABx(Opcode::LOADK, k, static_cast<uint32_t>(k_symbol(fa->name)), ln(a));
		int t = reg_alloc(a);
		int o = read_path(path, chain);
		emit_ABC(raw ? Opcode::GETFIELDRAW : Opcode::GETFIELD, t, o, k, ln(a));
		if (is_inert(a->value.get()) || path.levels.empty())
			emit_combine(t, t, a->value.get());
		else
		{
			emit_ABC(Opcode::LOADNULL, path.first_reg,
			         static_cast<int>(path.levels.size()) - 1, 0, ln(a));
			emit_combine(t, t, a->value.get());
			chain.clear();
			o = read_path(path, chain);
		}
		emit_inplace(chain, ln(a));
		emit_ABC(raw ? Opcode::SETFIELDRAW : Opcode::SETFIELD, o, k, t, ln(a));
		emit_writeback(chain, ln(a));
		reg_free_to(save);
		return;
	}
	error(a->target.get(), "[Compile error] invalid compound-assignment target");
}

// A condition binding (`if var m = …`, `while var line = …`) reserves the register its
// initializer will be tested in. Always a plain local, even at module top level, where
// an ordinary `var` would take a module slot instead: the name is scoped to the branch
// it guards and must not outlive it. Emits no code — the caller decides where the
// initializer runs, which is what lets `while` re-evaluate it every iteration.
// The name is not declared here: the caller lowers the initializer first, in the scope around the condition, and then
// calls publish_condition_local. In `if var x = x then`, the second `x` is the outer variable; declared first, the
// name made the initializer read its own register (what was left there for `if`, the value of the pass before for
// `while`).
int Lowerer::declare_condition_local(Declaration *d)
{
	check_not_predefined(d->name, d);
	return reg_alloc(d);
}

void Lowerer::publish_condition_local(Declaration *d, int reg)
{
	push_local({d->name, reg, /*is_const*/ false, false});
}

void Lowerer::compile_if(IfStatement *s)
{
	Vector<intptr_t> end_jumps;
	for (intptr_t i = 0; i < static_cast<intptr_t>(s->conds.size()); ++i)
	{
		// `if var m = e then`: the name is visible in the body it guards and nowhere
		// else — not in `else` (where it is known null, so every use is a null deref),
		// and not in a later `elsif` condition. The block opened here closes before the
		// next branch is compiled.
		auto *decl = s->conds[i]->as<Declaration>();
		int save = fs->free_reg;
		const intptr_t start = P().code.size();
		intptr_t jf;
		if (decl)
		{
			enter_block();
			int L = declare_condition_local(decl);
			expr_to(decl->init.get(), L);
			publish_condition_local(decl, L);
			jf = emit_jump(Opcode::JMPF, L, ln(s));
			// Deliberately no reg_free_to here: L holds the binding the body reads.
			// exit_block below reclaims it, after the body has been compiled.
		}
		else
		{
			int cr = expr_any(s->conds[i].get());
			jf = emit_jump(Opcode::JMPF, cr, ln(s));
			reg_free_to(save);
		}
		P().mark_statement(start, ln(i == 0 ? static_cast<Ast *>(s) : s->conds[i].get()));
		compile_stmt(s->bodies[i].get());
		// Closing before the branch's exit jump keeps any CLOSE on the taken path only;
		// the false path never created a closure over the binding, so it can skip it.
		if (decl)
			exit_block(static_cast<uint32_t>(s->line));
		if (i + 1 < static_cast<intptr_t>(s->conds.size()) || s->else_body)
			end_jumps.push_back(emit_jump(Opcode::JMP, 0, ln(s)));
		patch_jump(jf);
	}
	if (s->else_body)
		compile_stmt(s->else_body.get());
	for (intptr_t j : end_jumps)
		patch_jump(j);
}

void Lowerer::compile_while(WhileStatement *s)
{
	// `while var task = next_task() do`: one register for the whole loop, declared
	// before the loop top and re-initialised on every pass — including after `continue`,
	// which targets the top. Closures therefore capture the shared slot, exactly as they
	// do for a `for` variable, and a single CLOSE at the end covers the loop.
	auto *decl = s->cond->as<Declaration>();
	int cond_reg = -1;
	if (decl)
	{
		enter_block();
		cond_reg = declare_condition_local(decl);
	}
	m_loops.emplace_back();
	m_loops.back().finally_base = static_cast<int>(m_finally_stack.size());
	intptr_t top = P().code.size();
	intptr_t exit;
	if (decl)
	{
		// At the head of the loop, so that each pass calculates the value again; the name exists from here on.
		expr_to(decl->init.get(), cond_reg);
		publish_condition_local(decl, cond_reg);
		exit = emit_jump(Opcode::JMPF, cond_reg, ln(s));
	}
	else
	{
		int save = fs->free_reg;
		int cr = expr_any(s->cond.get());
		exit = emit_jump(Opcode::JMPF, cr, ln(s));
		reg_free_to(save);
	}
	begin_loop_body();
	compile_stmt(s->body.get());
	emit_jump_back(Opcode::JMP, 0, top, ln(s));
	patch_jump(exit);
	// break -> here; continue -> loop top.
	LoopCtx &lc = m_loops.back();
	for (intptr_t b : lc.breaks)
		patch_jump(b);
	for (intptr_t c : lc.continues)
		set_jump(c, top);
	m_loops.pop_back();
	// After every jump target, so `break` lands on the CLOSE rather than skipping it.
	if (decl)
		exit_block(static_cast<uint32_t>(s->line));
}

void Lowerer::compile_repeat(RepeatStatement *s)
{
	m_loops.emplace_back();
	m_loops.back().finally_base = static_cast<int>(m_finally_stack.size());
	intptr_t top = P().code.size();
	begin_loop_body();
	compile_stmt(s->body.get());
	intptr_t cont_target = P().code.size();
	int save = fs->free_reg;
	int cr = expr_any(s->cond.get());
	P().mark_statement(cont_target, ln(s->cond.get()));
	// repeat … until c: loop back while c is false.
	emit_jump_back(Opcode::JMPF, cr, top, ln(s));
	reg_free_to(save);
	LoopCtx &lc = m_loops.back();
	for (intptr_t b : lc.breaks)
		patch_jump(b);
	for (intptr_t c : lc.continues)
		set_jump(c, cont_target);
	m_loops.pop_back();
}

void Lowerer::compile_for_numeric(ForNumeric *s)
{
	enter_block();
	int base = reg_alloc(s); // index
	expr_to(s->start.get(), base);
	int limit = reg_alloc(s);
	expr_to(s->stop.get(), limit);
	int step = reg_alloc(s);
	if (s->step)
		expr_to(s->step.get(), step);
	else
		emit_AsBx(Opcode::LOADI, step, 1, ln(s));
	// The loop variable is a fresh local at base+3, visible in the body.
	int var = reg_alloc(s);
	check_not_predefined(s->var, s);
	push_local({s->var, var, false, false});

	m_loops.emplace_back();
	m_loops.back().finally_base = static_cast<int>(m_finally_stack.size());
	intptr_t prep = emit_jump(Opcode::FORPREP, base, ln(s));
	intptr_t body = P().code.size();
	begin_loop_body();
	compile_stmt(s->body.get());
	intptr_t cont_target = P().code.size();
	emit_jump_back(Opcode::FORLOOP, base, body, ln(s));
	// FORPREP makes the first test itself, with the start as it is written, and jumps past FORLOOP if the loop does not
	// run. FORLOOP only adds the step and tests the next values.
	patch_jump(prep);

	LoopCtx &lc = m_loops.back();
	for (intptr_t b : lc.breaks)
		patch_jump(b);
	for (intptr_t c : lc.continues)
		set_jump(c, cont_target);
	m_loops.pop_back();
	exit_block(static_cast<uint32_t>(s->line));
}

void Lowerer::compile_for_each(ForEach *s)
{
	// `for [k,] v in coll` over a builtin collection. Hidden state occupies a
	// contiguous register block; the loop variables sit at fixed offsets so ITER_NEXT
	// writes them directly (design §12, fast path — no iterator object, no dispatch).
	//   base+0 source   base+1 cursor   base+2 aux(table keys)
	//   base+3 value var   base+4 key var (pair form)
	if (s->value_by_ref)
	{
		compile_for_each_ref(s);
		return;
	}

	enter_block();
	int base = reg_alloc(s);
	expr_to(s->collection.get(), base); // source
	reg_alloc(s);                       // base+1 cursor
	reg_alloc(s);                       // base+2 aux
	int valreg = reg_alloc(s);          // base+3 value
	check_not_predefined(s->value, s);
	push_local({s->value, valreg, false, false});
	bool pair = (s->key != NO_SYMBOL);
	if (pair)
	{
		int keyreg = reg_alloc(s); // base+4 key
		check_not_predefined(s->key, s);
		push_local({s->key, keyreg, false, false});
	}
	int done = reg_alloc(s); // ITER_NEXT's exhausted flag

	emit_ABC(Opcode::ITER_INIT, base, 0, 0, ln(s));

	m_loops.emplace_back();
	m_loops.back().finally_base = static_cast<int>(m_finally_stack.size());
	intptr_t top = P().code.size();
	emit_ABC(Opcode::ITER_NEXT, base, done, pair ? 2 : 1, ln(s));
	intptr_t exit = emit_jump(Opcode::JMPT, done, ln(s)); // exhausted -> leave
	begin_loop_body();
	compile_stmt(s->body.get());
	emit_jump_back(Opcode::JMP, 0, top, ln(s));
	patch_jump(exit);

	// break -> here; continue -> the ITER_NEXT at `top`.
	LoopCtx &lc = m_loops.back();
	for (intptr_t b : lc.breaks)
		patch_jump(b);
	for (intptr_t c : lc.continues)
		set_jump(c, top);
	m_loops.pop_back();
	exit_block(static_cast<uint32_t>(s->line));
}

void Lowerer::compile_list_comprehension(ListComprehension *c, int dest)
{
	// `[ Y for K?, V in C if F else E ]`. This reuses compile_for_each's register
	// layout and iteration protocol exactly; the only difference is that the body is an
	// expression appended to a hidden accumulator List rather than a statement, and the
	// accumulator is the value the whole expression produces.
	//
	// Lowered inline rather than as a synthesized closure: a closure would turn every
	// read of an enclosing local from Y/F/E into an upvalue access, paying that cost on
	// each iteration. Inline keeps them plain register reads.
	int save = fs->free_reg;

	// The accumulator is allocated *outside* the loop's block, so that exit_block does
	// not reclaim its register before the value is moved to `dest`.
	int acc = reg_alloc(c);
	emit_ABC(Opcode::NEWLIST, acc, 0, 0, ln(c));

	enter_block();
	int base = reg_alloc(c);
	expr_to(c->collection.get(), base); // base+0 source
	reg_alloc(c);                       // base+1 cursor
	reg_alloc(c);                       // base+2 aux (table keys)
	int valreg = reg_alloc(c);          // base+3 value
	check_not_predefined(c->value, c);
	push_local({c->value, valreg, false, false});
	bool pair = (c->key != NO_SYMBOL);
	if (pair)
	{
		int keyreg = reg_alloc(c); // base+4 key
		check_not_predefined(c->key, c);
		push_local({c->key, keyreg, false, false});
	}
	int done = reg_alloc(c); // ITER_NEXT's exhausted flag

	emit_ABC(Opcode::ITER_INIT, base, 0, 0, ln(c));

	// `break`/`continue` cannot appear here — they are statements, and every part of a
	// comprehension is an expression — but pushing a loop context keeps this structurally
	// identical to compile_for_each, and stops a stray jump from ever being patched to an
	// enclosing loop.
	m_loops.emplace_back();
	m_loops.back().finally_base = static_cast<int>(m_finally_stack.size());
	intptr_t top = P().code.size();
	emit_ABC(Opcode::ITER_NEXT, base, done, pair ? 2 : 1, ln(c));
	intptr_t exit = emit_jump(Opcode::JMPT, done, ln(c)); // exhausted -> leave

	// Stage a value in a scratch register and append it to the accumulator.
	auto append = [&](Ast *e) {
		int body_save = fs->free_reg;
		int r = reg_alloc(c);
		expr_to(e, r);
		emit_ABC(Opcode::LISTAPPEND, acc, r, 0, ln(c));
		reg_free_to(body_save);
	};

	if (!c->filter)
	{
		// Plain map: yield on every iteration.
		append(c->yield_expr.get());
	}
	else if (!c->else_expr)
	{
		// Filter: the yield expression is not even evaluated when the filter is false.
		int body_save = fs->free_reg;
		int cr = expr_any(c->filter.get());
		intptr_t skip = emit_jump(Opcode::JMPF, cr, ln(c));
		reg_free_to(body_save);
		append(c->yield_expr.get());
		patch_jump(skip);
	}
	else
	{
		// Conditional: exactly one of the two branches appends, so the result length
		// equals the number of iterations.
		int body_save = fs->free_reg;
		int cr = expr_any(c->filter.get());
		intptr_t to_else = emit_jump(Opcode::JMPF, cr, ln(c));
		reg_free_to(body_save);
		append(c->yield_expr.get());
		intptr_t past = emit_jump(Opcode::JMP, 0, ln(c));
		patch_jump(to_else);
		append(c->else_expr.get());
		patch_jump(past);
	}

	emit_jump_back(Opcode::JMP, 0, top, ln(c));
	patch_jump(exit);

	LoopCtx &lc = m_loops.back();
	for (intptr_t b : lc.breaks)
		patch_jump(b);
	for (intptr_t k : lc.continues)
		set_jump(k, top);
	m_loops.pop_back();
	exit_block(static_cast<uint32_t>(c->line));

	// The accumulator is the expression's value. Its register survives exit_block (which
	// only lowers the watermark), exactly as in compile_cast.
	if (dest != acc)
		emit_ABC(Opcode::MOVE, dest, acc, 0, ln(c));
	reg_free_to(save);
}

void Lowerer::compile_for_each_ref(ForEach *s)
{
	// By-reference iteration (design §12): the value variable aliases each List element,
	// so writes propagate back into the collection. The collection is loaded into the
	// loop's source register and, if it names something that can be assigned to, written
	// back after the loop — and before any `return` out of the loop, which would
	// otherwise drop the mutations on the floor. A collection with nowhere to go back to
	// (`for ref x in f()`) still iterates, mutating a copy that is discarded.
	// The loop always works on a copy that only it owns, whatever the collection is read from: an error that
	// interrupts it leaves the collection as it was (the copy is dropped with the registers of the loop), and the
	// body reads the collection as it was when the loop started.
	enter_block();
	// The iteration protocol reads its state from consecutive registers, so the whole
	// block is reserved before anything is compiled into it; the collection's own
	// temporaries then land above `done` and stay live for the loop's duration.
	int base = reg_alloc(s);
	reg_alloc(s);              // base+1 cursor
	reg_alloc(s);              // base+2 aux
	int valreg = reg_alloc(s); // base+3 value — bound by reference
	bool pair = (s->key != NO_SYMBOL);
	int keyreg = pair ? reg_alloc(s) : 0; // base+4 key/index — always by value
	int done = reg_alloc(s);

	WbChain chain;
	if (auto *cv = s->collection->as<Variable>())
	{
		NameRef nr = resolve(cv->name);
		if (nr.kind == NameKind::Local && !nr.is_ref)
		{
			// The local keeps its value while the loop runs, as a module or captured variable does: the collection has
			// two owners, so ITER_INITREF gives the loop a copy of its own, which is put back at the end. The local
			// was emptied instead, to spare the copy: a read of the collection in the body gave null, and so did
			// the variable after an error (the handler drops the registers of the loop, and nothing was put back),
			// although an interrupted loop must leave the collection as it was.
			emit_ABC(Opcode::MOVE, base, nr.index, 0, ln(s));
			chain.push_back(WbStep{WbStep::Local, base, nr.index, 0});
		}
		else if (nr.kind == NameKind::Local && nr.is_ref)
		{
			// A `ref` parameter, or an enclosing by-ref loop's value variable: deref to
			// `base`, mutate that, and write it back through the reference — the same
			// shape as an index or field mutation through a ref (§7).
			emit_ABC(Opcode::DEREF, base, nr.index, 0, ln(s));
			chain.push_back(WbStep{WbStep::Ref, base, nr.index, 0});
		}
		else if (nr.kind == NameKind::Module)
		{
			emit_ABx(Opcode::GETMODULE, base, static_cast<uint32_t>(nr.index), ln(s));
			chain.push_back(WbStep{WbStep::Module, base, nr.index, 0});
		}
		else if (nr.kind == NameKind::Upvalue)
		{
			emit_ABC(Opcode::GETUPVAL, base, nr.index, 0, ln(s));
			chain.push_back(WbStep{WbStep::Upvalue, base, nr.index, 0});
		}
		else
			expr_to(s->collection.get(), base);
	}
	else if (s->collection->is<IndexExpression>() || s->collection->is<FieldAccess>())
	{
		// `for ref x in t["k"]` / `for ref x in this.rows`: the collection lives inside
		// another one, so it is loaded the same way a nested assignment target is and put
		// back through the same chain. The loop mutates `base`, so the step that stores
		// this level takes its value from there rather than from the register it was read
		// into.
		int o = load_object_for_write(s->collection.get(), chain);
		emit_ABC(Opcode::MOVE, base, o, 0, ln(s));
		if (!chain.empty())
			chain.back().src = base;
	}
	else
		expr_to(s->collection.get(), base);

	// The loop's own names are declared only now: `for ref x in x` must resolve its
	// collection in the enclosing scope.
	check_not_predefined(s->value, s);
	push_local({s->value, valreg, false, false, /*is_ref=*/true});
	if (pair)
	{
		check_not_predefined(s->key, s);
		push_local({s->key, keyreg, false, false});
	}

	emit_ABC(Opcode::ITER_INITREF, base, 0, 0, ln(s));

	m_loops.emplace_back();
	m_loops.back().finally_base = static_cast<int>(m_finally_stack.size());
	// A `return` in the body jumps straight past the write-back below, so it emits its
	// own copy of it first (compile_return). Nested loops write back innermost first.
	fs->ref_writebacks.push_back(chain);
	intptr_t top = P().code.size();
	emit_ABC(Opcode::ITER_NEXTREF, base, done, pair ? 2 : 1, ln(s));
	intptr_t exit = emit_jump(Opcode::JMPT, done, ln(s));
	begin_loop_body();
	compile_stmt(s->body.get());
	emit_jump_back(Opcode::JMP, 0, top, ln(s));
	patch_jump(exit);

	LoopCtx &lc = m_loops.back();
	for (intptr_t b : lc.breaks)
		patch_jump(b);
	for (intptr_t c : lc.continues)
		set_jump(c, top);
	m_loops.pop_back();
	fs->ref_writebacks.pop_back();

	// Write the mutated collection back where it came from (the loop registers, incl.
	// `base`, are still live until exit_block below). Break and continue land here;
	// return does not, which is why it emits this itself.
	emit_writeback(chain, ln(s));
	exit_block(static_cast<uint32_t>(s->line));
	// The loop variable still refers to the last element visited, and a register keeps its value until it is reused.
	// Clear it with the collection, once the variables captured by a closure are closed: a reference that nothing can
	// use must not make the element look shared.
	emit_ABC(Opcode::LOADNULL, base, valreg - base, 0, ln(s));
}

void Lowerer::compile_return(ReturnStatement *s)
{
	// Any enclosing by-ref loop puts its collection back first, so the mutations reach
	// the caller (and the returned expression sees them) instead of dying with the
	// frame; then the return value is evaluated, then the finally blocks of every
	// enclosing `try` run (design §12), then the frame returns.
	for (intptr_t i = static_cast<intptr_t>(fs->ref_writebacks.size()) - 1; i >= 0; --i)
		emit_writeback(fs->ref_writebacks[i], ln(s));

	// `init` builds the instance and `set_item` modifies it: the result is always `this`
	// (reg 0), so an early bare `return` must yield it too, and a value would be lost.
	if (fs->returns_this)
	{
		if (s->expr)
		{
			if (fs->method_name == intern("init"))
				error(s, "[Compile error] 'init' cannot return a value: the constructor always returns the new instance");
			error(s, "[Compile error] '" + std::string(symbol_name(fs->method_name)) +
			             "' cannot return a value: the modified instance is its result");
		}
		emit_finally_unwind(fs->finally_base);
		emit_ABC(Opcode::RET, 0, 1, 0, ln(s));
		return;
	}

	if (s->expr)
	{
		int save = fs->free_reg;
		int t = reg_alloc(s);
		expr_to(s->expr.get(), t); // keep `t` live across the finallys (regs above it)
		emit_finally_unwind(fs->finally_base);
		if (!is_object(fs->result_type))
		{
			// After the `finally` blocks: the error is that of the function, not of its `try`.
			emit_result_check(t, s);
		}
		emit_ABC(Opcode::RET, t, 1, 0, ln(s));
		reg_free_to(save);
	}
	else
	{
		if (fs->method_name == intern("to_string"))
			error(s, "[Compile error] 'to_string' must return a String");
		emit_finally_unwind(fs->finally_base);
		emit_ABC(Opcode::RET, 0, 0, 0, ln(s));
	}
}

void Lowerer::compile_throw(ThrowStatement *s)
{
	int save = fs->free_reg;
	int r = expr_any(s->expr.get());
	emit_ABC(Opcode::THROW, r, 0, 0, ln(s));
	reg_free_to(save);
}

void Lowerer::emit_finally_unwind(int down_to)
{
	// Leaving one or more `try`s early (return/break/continue): POPTRY each still-live
	// handler and run its finally, innermost first, down to `down_to`.
	for (intptr_t i = static_cast<intptr_t>(m_finally_stack.size()) - 1; i >= down_to; --i)
	{
		if (m_finally_stack[i].handler_active)
			emit(encode_ABC(Opcode::POPTRY, 0, 0, 0), 0);
		if (m_finally_stack[i].finally_body)
			emit_finally_copy(i);
	}
}

void Lowerer::emit_finally_copy(intptr_t index)
{
	// The block is written after the `try`, and belongs to the scope of the `try` statement: the copy is lowered in that
	// scope, not in the scope of the exit that runs it.
	// - The variables of the body or of a catch clause do not exist in it: a name that one of them hides is that of the
	//   outer variable, as in the copy that follows the `try` (their registers stay as they are, the block works above).
	// - Its own `try` and those inside it are behind it. A `return`, `break` or `continue` of the block replaces the
	//   exit that runs it, and only runs the finally blocks around this one: the same block again would never end.
	// - The loops that started inside the `try` are not around the block: its `break` leaves the loop around the `try`.
	// - A by-ref loop that started inside the `try` has been written back by the `return` that leaves it.
	// The registers in use stay allocated, so that the value a `return` is about to give survives the block.
	const FinallyCtx ctx = m_finally_stack[index];
	Cut<FinallyCtx> finallys(m_finally_stack, index);
	Cut<LoopCtx> loops(m_loops, ctx.loops);
	Cut<Local> locals(fs->locals, ctx.locals);
	Cut<PendingWb> writebacks(fs->ref_writebacks, ctx.writebacks);
	struct Hidden
	{
		Hidden(FuncState &f, const Vector<Local> &tail) : f(f) { f.hidden.push_back(&tail); }
		~Hidden() { f.hidden.pop_back(); }
		FuncState &f; // not `fs`, which an error may leave on a function nested in the block
	} hidden(*fs, locals.tail);
	compile_block(ctx.finally_body->as<StatementList>());
}

void Lowerer::compile_try(TryStatement *s)
{
	// Layout (design §12 / architecture §10.5):
	//     PUSHTRY err, -> LAND
	//     <body> ; POPTRY ; pending = null ; JMP -> FINALLY
	//   LAND:                      ; err holds the thrown value
	//     for each `catch e as T`: if err is-a T -> bind e, run handler, pending=null, -> FINALLY
	//     pending = err            ; no clause matched
	//   FINALLY:                   ; if there is a finally, a second handler covers LAND, so
	//                              ; that an error raised by a clause runs it too
	//     <finally> ; if pending -> THROW pending
	int save = fs->free_reg;
	int err_reg = reg_alloc(s);     // receives the thrown error at LAND
	int pending_reg = reg_alloc(s); // the error to re-raise after finally (null if handled)

	intptr_t jpush = emit_jump(Opcode::PUSHTRY, err_reg, ln(s)); // -> LAND (patched)

	// The handler is active during the body; `return`/`break`/`continue` in the body
	// run this finally and POPTRY the handler on the way out.
	m_finally_stack.push_back(FinallyCtx{s->finally_body.get(), true, fs->locals.size(), m_loops.size(),
	                                     fs->ref_writebacks.size()});
	compile_block(s->body->as<StatementList>());

	emit(encode_ABC(Opcode::POPTRY, 0, 0, 0), ln(s));
	emit_ABC(Opcode::LOADNULL, pending_reg, 0, 0, ln(s));
	intptr_t jnormal = emit_jump(Opcode::JMP, 0, ln(s)); // -> FINALLY

	// LAND: the catch-dispatch block. The handler of the body is no longer on the stack
	// here. If there is a finally, another one stores the error of a clause in `pending`;
	// otherwise, an early exit from a clause has nothing to POPTRY.
	patch_jump(jpush);
	const bool guarded = s->finally_body && s->catches.size() > 0;
	intptr_t jguard = guarded ? emit_jump(Opcode::PUSHTRY, pending_reg, ln(s)) : -1; // -> FINALLY
	m_finally_stack.back().handler_active = guarded;
	Vector<intptr_t> to_finally;
	for (auto &cl : s->catches)
	{
		auto *cc = cl->as<CatchClause>();
		intptr_t jnext = -1;
		if (cc->type)
		{
			// if not (err is-a T) -> next clause
			int csave = fs->free_reg;
			int treg = reg_alloc(cc);
			expr_to(cc->type.get(), treg); // the exception class object
			int cond = reg_alloc(cc);
			emit_ABC(Opcode::IS, cond, err_reg, treg, ln(cc));
			jnext = emit_jump(Opcode::JMPF, cond, ln(cc));
			reg_free_to(csave);
		}
		// matched: bind the catch variable (if any) and run the handler in a scope.
		enter_block();
		if (cc->name != NO_SYMBOL)
		{
			int ereg = declare_local(cc->name, false, cc);
			emit_ABC(Opcode::MOVE, ereg, err_reg, 0, ln(cc));
		}
		compile_block(cc->body->as<StatementList>());
		exit_block(static_cast<uint32_t>(cc->line));
		if (guarded)
			emit(encode_ABC(Opcode::POPTRY, 0, 0, 0), ln(cc));
		emit_ABC(Opcode::LOADNULL, pending_reg, 0, 0, ln(cc)); // handled: nothing pending
		to_finally.push_back(emit_jump(Opcode::JMP, 0, ln(cc)));
		if (jnext >= 0)
			patch_jump(jnext);
	}
	// No clause matched: carry the error through finally, then re-raise.
	if (guarded)
		emit(encode_ABC(Opcode::POPTRY, 0, 0, 0), ln(s));
	emit_ABC(Opcode::MOVE, pending_reg, err_reg, 0, ln(s));

	// The try is exited via one of the paths below; its context leaves the stack so
	// the shared finally is emitted directly, not through the unwind machinery.
	m_finally_stack.pop_back();

	// FINALLY: reached from normal completion, a handled catch, or the unmatched path.
	patch_jump(jnormal);
	if (guarded)
		patch_jump(jguard);
	for (intptr_t j : to_finally)
		patch_jump(j);
	if (s->finally_body)
		compile_block(s->finally_body->as<StatementList>());
	intptr_t jend = emit_jump(Opcode::JMPF, pending_reg, ln(s)); // pending null -> done
	emit_ABC(Opcode::THROW, pending_reg, 0, 0, ln(s));
	patch_jump(jend);

	reg_free_to(save);
}

void Lowerer::compile_named_function(FunctionDefinition *f)
{
	// Nested named function: a local binding holding a closure. Declaring the local
	// before compiling the body lets the function recurse (it captures itself).
	int L = declare_local(f->name, false, f);
	int idx = compile_function(f);
	emit_ABx(Opcode::CLOSURE, L, static_cast<uint32_t>(idx), ln(f));
}

Symbol Lowerer::this_symbol() { return intern("this"); }

TypeRef Lowerer::type_ref(Ast *type_node)
{
	const TypeRef any{TypeRef::Concrete, CID_OBJECT}; // after an error, when the chunk is only checked
	TypeRef t;
	if (!type_node)
	{
		t.kind = TypeRef::Concrete;
		t.value = CID_OBJECT; // unannotated is Object (design §12)
		return t;
	}
	if (auto *v = type_node->as<Variable>())
	{
		// A class of the script takes precedence over a builtin class of the same name, as in an expression: a builtin
		// class added in a later version must not change the meaning of a script.
		if (m_module_classes.find(v->name.id) != m_module_classes.end())
		{
			t.kind = TypeRef::ModuleSlot;
			t.value = static_cast<uint32_t>(module_lookup(v->name));
			return t;
		}
		// A class brought in bare by `import M for C`: its class object lives in M's slot
		// in the shared vector, so ModuleSlot resolves it identically (design §11).
		if (auto it = m_imported_classes.find(v->name.id); it != m_imported_classes.end())
		{
			t.kind = TypeRef::ModuleSlot;
			t.value = static_cast<uint32_t>(it->second);
			return t;
		}
		if (int slot = session_class_slot(v->name); slot >= 0)
		{
			t.kind = TypeRef::ModuleSlot;
			t.value = static_cast<uint32_t>(slot);
			return t;
		}
		if (Class *c = class_by_name(v->name))
		{
			t.kind = TypeRef::Concrete;
			t.value = c->id;
			return t;
		}
		soft_error(type_node, "[Type error] unknown type '" + std::string(symbol_name(v->name)) + "'", Wanted::Type, v->name);
		return any;
	}
	// Qualified `M.C` (design §11): resolve C to its session-global slot in M's namespace.
	if (auto *fa = type_node->as<FieldAccess>())
		if (auto *mv = fa->object->as<Variable>())
			if (auto ai = m_import_aliases.find(mv->name.id); ai != m_import_aliases.end())
			{
				LoadedModule *m = ai->second;
				if (!m->classes.contains(fa->name.id))
				{
					soft_error(type_node, "[Type error] module '" + std::string(symbol_name(mv->name)) +
					                          "' has no public class '" +
					                          std::string(symbol_name(fa->name)) + "'");
					return any;
				}
				t.kind = TypeRef::ModuleSlot;
				t.value = static_cast<uint32_t>(m->ns.name_to_slot.find(fa->name.id)->second);
				return t;
			}
	soft_error(type_node, "[Type error] unsupported type annotation");
	return any;
}

void Lowerer::add_param_checks(FunctionDefinition *f, Proto &child)
{
	int pos = 0;
	for (auto &p : f->params)
	{
		auto *param = p->as<Parameter>();
		if (param->default_value)
			continue; // an option: checked by the prologue (CHKOPT)
		TypeRef t = type_ref(param->type.get());
		if (!is_object(t))
			child.param_checks.push_back(ParamCheck(param->name, t, pos));
		++pos;
	}
}

int Lowerer::add_method_def(FunctionDefinition *f, TypeRef self, bool have_self)
{
	MethodDef md;
	md.name = f->name;
	md.ref_mask = 0;
	// The implicit `this` (when present) is never `ref`; explicit `ref` parameters set
	// their bit so dispatch requires a reference argument at that position (§6/§7).
	int pos = 0;
	if (have_self)
	{
		md.sig.push_back(self);
		md.of_class = true;
		pos = 1;
	}
	for (auto &p : f->params)
	{
		auto *param = p->as<Parameter>();
		if (param->default_value)
			continue; // keyword-only option: not a dispatch position (design §6)
		md.sig.push_back(type_ref(param->type.get()));
		if (param->variadic)
			md.is_vararg = true; // this type is the vararg element type (the last sig entry)
		else if (param->by_ref)
			md.ref_mask |= (uint64_t(1) << pos);
		++pos;
	}
	int idx = static_cast<int>(fs->proto.method_defs.size());
	fs->proto.method_defs.push_back(std::move(md));
	return idx;
}

// --- classes (design §5.6/§6) -------------------------------------------------

void Lowerer::compile_cast(CastExpression *c, int dest)
{
	// `cast x as T` lowers to the generic call cast(x, T) (design §7).
	int save = fs->free_reg;
	int base = reg_alloc(c);
	emit_ABx(Opcode::LOADK, base, static_cast<uint32_t>(k_symbol(intern("cast"))), ln(c));
	int xr = reg_alloc(c);
	expr_to(c->expr.get(), xr);
	int tr = reg_alloc(c);
	expr_to(c->type.get(), tr); // the class object (Variable naming a class)
	emit_ABC(Opcode::CALLG, base, 2, 0, ln(c));
	emit_extra(static_cast<uint32_t>(P().num_ic++), ln(c));
	reg_free_to(save);
	if (dest != base)
		emit_ABC(Opcode::MOVE, dest, base, 0, ln(c));
}

int Lowerer::compile_defaults_thunk(ClassDeclaration *cls)
{
	// Only classes that declare at least one field default need a thunk; inherited
	// defaults are reached by the runtime chain walk (INITDEFAULTS), not by recursing
	// here — so each class's thunk carries only its own initializers.
	bool has_own = false;
	for (auto &f : cls->fields)
		if (f->as<FieldDeclaration>()->default_value)
		{
			has_own = true;
			break;
		}
	if (!has_own)
		return -1;

	auto child = std::make_unique<Proto>();
	child->name = cls->name; // for diagnostics/backtraces
	child->num_params = 1;   // `this`

	FuncState cfs(*child, fs, false);
	FuncState *saved = fs;
	fs = &cfs;
	cfs.finally_base = static_cast<int>(m_finally_stack.size());
	cfs.loop_base = static_cast<int>(m_loops.size());

	declare_local(this_symbol(), true, cls); // reg 0 = this

	for (auto &f : cls->fields)
	{
		auto *fd = f->as<FieldDeclaration>();
		if (!fd->default_value)
			continue; // no initializer -> the field stays null (design: default is null)
		int save = fs->free_reg;
		int sreg = reg_alloc(fd);
		emit_ABx(Opcode::LOADK, sreg, static_cast<uint32_t>(k_symbol(fd->name)), ln(fd));
		int vreg = reg_alloc(fd);
		expr_to(fd->default_value.get(), vreg);
		// Raw: a default sets the slot directly, bypassing any setter and the privacy
		// check (defaults are the class's own, applied before user code runs). A value
		// class whose instance is shared (the caller still holds it) copy-on-writes here;
		// SETFIELDRAW leaves the detached copy in reg 0, which the RET below returns.
		emit_ABC(Opcode::SETFIELDRAW, 0, sreg, vreg, ln(fd));
		reg_free_to(save);
	}

	emit_ABC(Opcode::RET, 0, 1, 0, ln(cls)); // return `this` (the possibly-detached instance)
	child->num_regs = cfs.max_reg > child->num_params ? cfs.max_reg : child->num_params;

	fs = saved;
	int idx = static_cast<int>(fs->proto.children.size());
	fs->proto.children.push_back(std::move(child));
	return idx;
}

void Lowerer::check_method_signature(FunctionDefinition *m)
{
	std::string name(symbol_name(m->name));
	int fixed = 0;
	bool extra = false; // a variadic parameter or a keyword option
	for (auto &p : m->params)
	{
		auto *param = p->as<Parameter>();
		if (param->default_value || param->variadic)
			extra = true;
		else
			++fixed;
	}
	auto fail = [&](const std::string &why) {
		error(m, "[Compile error] method '" + name + "' " + why);
	};
	if (name == "init")
		return; // any parameters: the constructor's
	if (name == "to_string" || name == "iterate" || name == "next")
	{
		if (fixed != 0 || extra)
			fail("takes no parameter");
		return;
	}
	if (name == "get_item")
	{
		if (fixed < 1 || extra)
			fail("takes the index (or indices) of the item, as in 'method get_item(i)'");
		return;
	}
	if (name == "set_item")
	{
		if (fixed < 2 || extra)
			fail("takes the index (or indices) of the item and its new value, as in 'method set_item(i, value)'");
		return;
	}
	error(m, "[Compile error] '" + name +
	             "' cannot be a method: a class can only define init, to_string, get_item, set_item, iterate "
	             "and next; write an ordinary function that takes the instance as its first parameter instead");
}

TypeRef Lowerer::method_result(FunctionDefinition *m)
{
	const TypeRef declared = type_ref(m->return_type.get());
	const bool concrete = declared.kind == TypeRef::Concrete;
	// After an error in the type, which was reported.
	const auto *v = m->return_type ? m->return_type->as<Variable>() : nullptr;
	const bool unknown = m->return_type && is_object(declared) && !(v && v->name == intern("Object"));

	if (m->name == intern("to_string"))
	{
		if (m->return_type && !unknown && !(concrete && declared.value == CID_STRING))
			soft_error(m->return_type.get(), "[Compile error] 'to_string' always returns a String: it cannot declare another type");
		return TypeRef{TypeRef::Concrete, CID_STRING};
	}
	if (m->name == intern("iterate") && concrete && !is_object(declared))
	{
		// An instance must have `next`, which a loop checks. The types that a loop goes through are those of ITER_INIT.
		const Class *c = get_class(declared.value);
		const bool walked = declared.value == CID_LIST || declared.value == CID_TABLE || declared.value == CID_SET ||
		                    declared.value == CID_STRING || declared.value == CID_ARRAY;
		if (!walked && (c->flags & CLASS_BUILTIN) && !is_a(c, get_class(CID_ERROR)))
			soft_error(m->return_type.get(), "[Compile error] 'iterate' must return a value that a loop can go through (a List, a Table, a Set, "
			         "a String, an Array or an object with a method 'next'), not " + std::string(c->name));
	}
	return declared;
}

void Lowerer::emit_result_check(int t, Ast *node)
{
	int treg = reg_alloc(node);
	emit_class(fs->result_type, treg, node);
	emit_ABC(Opcode::CHKRET, t, treg, fs->method_name == intern("to_string") ? 1 : 0, ln(node));
}

int Lowerer::compile_method(FunctionDefinition *m, bool is_init, ClassDeclaration *cls)
{
	if (m->incomplete)
		return skip_function(m);
	int num_fixed = 0;
	bool is_vararg = false;
	for (auto &p : m->params)
	{
		auto *param = p->as<Parameter>();
		if (param->default_value)
			continue; // keyword-only option: a trailing slot, not a fixed positional
		if (param->variadic)
			is_vararg = true;
		else
			++num_fixed;
	}

	auto child = std::make_unique<Proto>();
	child->name = m->name;
	child->num_params = 1 + num_fixed; // implicit `this` + fixed explicit (vararg/option slots are locals)
	child->is_vararg = is_vararg;
	child->ref_mask = compute_ref_mask(m, true);
	child->is_method = true;
	if (is_init)
	{
		child->param_names.push_back(this_symbol());
		for (auto &p : m->params)
			if (auto *param = p->as<Parameter>(); !param->default_value && !param->variadic)
				child->param_names.push_back(param->name);
	}

	FuncState cfs(*child, fs, false);
	FuncState *saved = fs;
	fs = &cfs;
	cfs.finally_base = static_cast<int>(m_finally_stack.size());
	cfs.loop_base = static_cast<int>(m_loops.size());
	cfs.returns_this = is_init || m->name == intern("set_item");
	cfs.method_name = m->name;
	cfs.result_type = method_result(m);
	if (cfs.returns_this && m->return_type)
		soft_error(m->return_type.get(), "[Compile error] '" + std::string(symbol_name(m->name)) + "' does not return a value: it cannot declare "
		         "the type of its result");

	(void) cls;
	declare_local(this_symbol(), true, m); // reg 0 = this (const)
	for (auto &p : m->params)
		declare_param(p->as<Parameter>());
	emit_option_prologue(m->params); // bind keyword-option defaults before the body

	// Field defaults are applied at construction (emit_full_defaults), not here, so
	// an inherited `init` still sees a fully-defaulted instance.
	compile_block(m->body->as<StatementList>());

	// A constructor (and `set_item`) implicitly returns the (mutated) instance; other
	// methods fall off the end returning null, which is an error for `to_string`.
	if (cfs.returns_this)
		emit_ABC(Opcode::RET, 0, 1, 0, ln(m));
	else if (m->name == intern("to_string"))
	{
		int t = reg_alloc(m);
		emit_ABC(Opcode::LOADNULL, t, 0, 0, ln(m));
		emit_result_check(t, m);
		emit_ABC(Opcode::RET, t, 1, 0, ln(m));
	}
	else
		emit_ABC(Opcode::RET, 0, 0, 0, ln(m));
	child->num_regs = cfs.max_reg > child->num_params ? cfs.max_reg : child->num_params;

	fs = saved;
	int idx = static_cast<int>(fs->proto.children.size());
	fs->proto.children.push_back(std::move(child));
	return idx;
}

int Lowerer::compile_accessor(FieldDeclaration *fd, bool is_setter)
{
	// A get/set body compiles like a method: reg 0 is `this`, and a setter also
	// binds its value parameter at reg 1. Inside, `this.<this field>` reaches the
	// raw slot (m_accessor_field), so an accessor never re-enters itself.
	auto child = std::make_unique<Proto>();
	child->name = fd->name;
	child->num_params = is_setter ? 2 : 1;
	if (TypeRef t = type_ref(is_setter ? fd->setter_param_type.get() : nullptr); !is_object(t))
		child->param_checks.push_back(ParamCheck(fd->setter_param, t, 1));

	FuncState cfs(*child, fs, false);
	FuncState *saved = fs;
	fs = &cfs;
	cfs.finally_base = static_cast<int>(m_finally_stack.size());
	cfs.loop_base = static_cast<int>(m_loops.size());

	if (!is_setter)
		cfs.result_type = type_ref(fd->type.get());
	declare_local(this_symbol(), true, fd);
	if (is_setter)
		declare_local(fd->setter_param, false, fd);

	Symbol prev = m_accessor_field;
	m_accessor_field = fd->name;
	compile_block((is_setter ? fd->setter : fd->getter)->as<StatementList>());
	m_accessor_field = prev;

	// A setter returns the (possibly detached) instance so `obj.field = v` can write
	// it back to its binding; a getter falling off the end yields null.
	emit_ABC(Opcode::RET, 0, is_setter ? 1 : 0, 0, ln(fd));
	child->num_regs = cfs.max_reg > child->num_params ? cfs.max_reg : child->num_params;

	fs = saved;
	int idx = static_cast<int>(fs->proto.children.size());
	fs->proto.children.push_back(std::move(child));
	return idx;
}

void Lowerer::compile_class(ClassDeclaration *c)
{
	int slot = module_lookup(c->name); // reserved in pass 1
	TypeRef self{TypeRef::ModuleSlot, static_cast<uint32_t>(slot)};

	// Private fields reachable via `this` in this class's methods/accessors: its own
	// `local field`s and (protected-style) those of its in-module base chain.
	m_local_fields = FlatHashSet<uint32_t>();
	FlatHashSet<uint32_t> visited;
	for (ClassDeclaration *k = c; k;)
	{
		visited.insert(k->name.id);
		for (auto &f : k->fields)
		{
			auto *fd = f->as<FieldDeclaration>();
			if (fd->is_private)
				m_local_fields.insert(fd->name.id);
		}
		ClassDeclaration *next = nullptr;
		if (k->parent)
			if (auto *pv = k->parent->as<Variable>())
			{
				auto it = m_module_classes.find(pv->name.id);
				if (it != m_module_classes.end())
					next = it->second;
			}
		// `class Error is Error`: the base is the builtin class (see below).
		if (next == c && k != c)
			soft_error(c->parent.get(), "[Type error] class '" + std::string(symbol_name(c->name)) + "' cannot be based on itself");
		if (next && visited.contains(next->name.id))
			next = nullptr; // a loop among the base classes, reported when they are compiled
		k = next;
	}

	// Build and record the ClassDef consumed by DEFCLASS.
	ClassDef cd;
	cd.name = c->name;
	cd.is_ref = c->is_ref;
	cd.base = c->parent ? type_ref(c->parent.get()) : TypeRef{TypeRef::Concrete, CID_OBJECT};
	if (auto *pv = c->parent ? c->parent->as<Variable>() : nullptr; pv && pv->name == c->name)
	{
		// `class Error is Error`: the name can only refer to the builtin class here.
		Class *builtin = class_by_name(c->name);
		if (!builtin)
			soft_error(c->parent.get(), "[Type error] class '" + std::string(symbol_name(c->name)) + "' cannot be based on itself");
		cd.base = TypeRef{TypeRef::Concrete, builtin ? builtin->id : CID_OBJECT};
	}
	// A builtin class other than Object and Error cannot be a base: its instances are not built from fields (a
	// number, a list, a sound held in C++), so a subclass would yield an object that `is` the base but has none of
	// its content, and every function on the base would fail on it.
	if (cd.base.kind == TypeRef::Concrete && cd.base.value != CID_OBJECT)
	{
		Class *base = get_class(cd.base.value);
		if (!is_a(base, get_class(CID_ERROR)))
			soft_error(c->parent.get(), "[Type error] class '" + std::string(symbol_name(c->name)) +
			                           "' cannot be based on the builtin class '" + base->name +
			                           "' (only Object, Error and user classes can be base classes)");
	}
	for (auto &f : c->fields)
	{
		auto *fd = f->as<FieldDeclaration>();
		FieldDef def{fd->name, type_ref(fd->type.get()), -1, -1, fd->is_private};
		if (fd->getter)
			def.getter_proto = compile_accessor(fd, /*is_setter*/ false);
		if (fd->setter)
			def.setter_proto = compile_accessor(fd, /*is_setter*/ true);
		cd.fields.push_back(def);
	}
	// The field-defaults thunk, compiled here in the defining module (child proto of the
	// module main), so its initializers resolve in this scope — the key to constructing
	// the class from another module (design §11).
	cd.defaults_proto = compile_defaults_thunk(c);
	int cdidx = static_cast<int>(fs->proto.class_defs.size());
	fs->proto.class_defs.push_back(std::move(cd));

	// Register the class and bind its class object.
	int t = reg_alloc(c);
	emit_ABx(Opcode::DEFCLASS, t, static_cast<uint32_t>(cdidx), ln(c));
	emit_ABx(Opcode::SETMODULE, t, static_cast<uint32_t>(slot), ln(c));
	reg_free_to(t);

	// Register the methods (keyed on this class via `self`), and note whether the
	// user supplied a constructor.
	Symbol init_name = intern("init");
	bool has_init = false;
	for (auto &m : c->methods)
	{
		auto *md = m->as<FunctionDefinition>();
		if (md->name == NO_SYMBOL)
			continue; // its header has a syntax error
		bool is_init = (md->name == init_name);
		has_init = has_init || is_init;
		guarded([&] { check_method_signature(md); }); // the body is checked even so
		guarded([&] {
			int idx = compile_method(md, is_init, c);
			int r = reg_alloc(m.get());
			emit_ABx(Opcode::CLOSURE, r, static_cast<uint32_t>(idx), ln(md));
			emit_ABx(Opcode::DEFMETHOD, r, static_cast<uint32_t>(add_method_def(md, self, true)), ln(md));
			reg_free_to(r);
		});
	}

	// Synthesize a default constructor `init()` if none was written, so that the class is
	// constructible with no arguments. DEFMETHOD leaves it out if the base class already
	// accepts a construction without arguments, which is then inherited.
	if (!has_init)
	{
		auto child = std::make_unique<Proto>();
		child->name = init_name;
		child->num_params = 1; // this
		child->is_method = true;
		FuncState cfs(*child, fs, false);
		FuncState *saved = fs;
		fs = &cfs;
	cfs.finally_base = static_cast<int>(m_finally_stack.size());
	cfs.loop_base = static_cast<int>(m_loops.size());
		declare_local(this_symbol(), true, c);
		emit_ABC(Opcode::RET, 0, 1, 0, ln(c)); // empty body: defaults ran at construction; return this
		child->num_regs = cfs.max_reg > 1 ? cfs.max_reg : 1;
		fs = saved;
		int idx = static_cast<int>(fs->proto.children.size());
		fs->proto.children.push_back(std::move(child));

		MethodDef md;
		md.name = init_name;
		md.default_init = true;
		md.sig.push_back(self);
		int mdidx = static_cast<int>(fs->proto.method_defs.size());
		fs->proto.method_defs.push_back(std::move(md));

		int r = reg_alloc(c);
		emit_ABx(Opcode::CLOSURE, r, static_cast<uint32_t>(idx), ln(c));
		emit_ABx(Opcode::DEFMETHOD, r, static_cast<uint32_t>(mdidx), ln(c));
		reg_free_to(r);
	}
}

void Lowerer::compile_spawn(SpawnExpression *s, int dest)
{
	// `spawn f(args…)` (design §13): the parser guarantees the operand is a call. Only a
	// named-function (generic) target is supported; a bound closure/local would need its
	// captured state shared across threads. Emit the callee symbol + evaluated args, then
	// SPAWN — which resolves the method, transfers the args, and launches the worker.
	auto *call = s->call->as<CallExpression>();
	auto *v = call->callee->as<Variable>();
	if (!v)
		error(call->callee.get(), "[Compile error] 'spawn' target must be a named function");
	NameRef nr = resolve(v->name);
	if (nr.kind != NameKind::Generic)
		error(call->callee.get(), "[Compile error] 'spawn' target must be a named function");
	if (!call->options.empty())
		error(call, "[Compile error] 'spawn' does not take keyword options");
	for (auto &a : call->args)
		if (a->is<SplatExpression>() || a->is<RefExpression>())
			error(a.get(), "[Compile error] 'spawn' arguments cannot use splat or ref");

	int save = fs->free_reg;
	int base = reg_alloc(call);
	emit_ABx(Opcode::LOADK, base, static_cast<uint32_t>(k_symbol(v->name)), ln(call));
	int nargs = static_cast<int>(call->args.size());
	for (auto &a : call->args)
	{
		int r = reg_alloc(a.get());
		expr_to(a.get(), r);
	}
	emit_ABC(Opcode::SPAWN, base, nargs, dest < 0 ? 0 : 1, ln(call));
	reg_free_to(save);
	if (dest >= 0 && dest != base)
	{
		// Leave no copy in the temporary: a handle that the script no longer holds lets the thread report its error.
		emit_ABC(Opcode::MOVE, dest, base, 0, ln(call));
		emit_ABC(Opcode::LOADNULL, base, 0, 0, ln(call));
	}
}

void Lowerer::compile_import(ImportStatement *s)
{
	// `import M` (design §11): resolve + compile M (once, cached), then make its public
	// functions callable bare — they live in the shared dispatch table, so nothing needs
	// to be emitted here. `M.x` reaches M's public vars/consts/classes via the bound
	// name; `for X` pulls selected names in bare. M's top-level runs before this
	// module's, by the loader.
	if (!m_env || !m_env->loader)
		error(s, "[Compile error] 'import' requires a module loader (unavailable here)");
	for (const auto &clause : s->clauses)
	{
		// Without its module, the names that an import brings are unknown.
		if (!guarded([&] { import_clause(s, clause); }))
			m_env->names_lost = true;
	}
}

void Lowerer::import_clause(ImportStatement *s, const ImportClause &clause)
{
	LoadedModule *m = nullptr;
	try
	{
		m = m_env->loader->load(clause.module, m_env->dir, &m_env->search_dirs);
	}
	catch (const SyntaxError &e)
	{
		// An import cycle is found by the loader, which does not know the place: it is this statement.
		if (e.line == 0)
			error(s, e.what());
		if (m_errors)
		{
			// The error is in another file: say where, on this statement. The reason is the last line of the message.
			std::string why = e.what();
			if (auto nl = why.rfind('\n'); nl != std::string::npos)
				why.erase(0, nl + 1);
			m_module_file = e.file;
			m_module_line = e.line;
			error(s, "[Import error] module '" + std::string(symbol_name(clause.module)) +
			             "' does not compile. Line " + std::to_string(e.line) + ": " + why);
		}
		throw;
	}
	catch (const std::runtime_error &e)
	{
		if (m_errors) // a file that cannot be read
			error(s, std::string("[Import error] ") + e.what());
		throw;
	}
	if (!m)
		error(s, "[Import error] module '" + std::string(symbol_name(clause.module)) +
		             "' not found");
	m_env->imports.push_back(m);
	// Public functions/methods are flat-global once any importer loads M (design §11:
	// there is no per-module function namespace), so they become callable bare here.
	for (intptr_t i = 0; i < m->functions.size(); ++i)
		m_module_generics.insert(m->functions[i]);
	// Bind the module under its name (or the `as` alias) so `M.x` / `A.x` reaches
	// M's public vars/consts/classes.
	Symbol bound = clause.alias != NO_SYMBOL ? clause.alias : clause.module;
	check_not_predefined(bound, s);
	m_import_aliases.insert(bound.id, m);

	if (clause.for_all)
	{
		// `for *`: bring every public var/const/class into scope bare. Functions are
		// already flat-global, so they need no binding here.
		for (auto id : m->ns.exported)
			bind_imported_name(s, m, clause.module, Symbol(id), NO_SYMBOL);
	}
	else
	{
		for (const auto &nm : clause.names)
			bind_imported_name(s, m, clause.module, nm.first, nm.second);
	}
}

void Lowerer::bind_imported_name(Ast *s, LoadedModule *m, Symbol modname, Symbol name, Symbol rename)
{
	// `import M for name [as rename]` (design §11): make `name` (or `rename`) refer to
	// M's public binding. A public function is already flat-global, so naming it is a
	// no-op; a public var/const/class binds bare to M's session-global slot.
	Symbol local = rename != NO_SYMBOL ? rename : name;
	check_not_predefined(local, s);
	auto slot_it = m->ns.name_to_slot.find(name.id);
	bool is_slot = slot_it != m->ns.name_to_slot.end() && m->ns.exported.contains(name.id);
	bool is_func = false;
	for (intptr_t i = 0; i < m->functions.size(); ++i)
		if (m->functions[i] == name.id)
			is_func = true;
	if (!is_slot && !is_func)
	{
		soft_error(s, "[Name error] module '" + std::string(symbol_name(modname)) +
		                  "' has no public member '" + std::string(symbol_name(name)) + "'");
		m_imported_names.insert(local.id, 0); // the chunk is only checked: the uses of the name are not errors
	}
	if (is_slot)
	{
		m_imported_names.insert(local.id, slot_it->second);
		if (m->ns.constants.contains(name.id))
			m_imported_consts.insert(local.id);
		if (m->classes.contains(name.id))
			m_imported_classes.insert(local.id, slot_it->second);
	}
	// A bare function name resolves through the global generic table already; `for` only
	// governs whether the *type/var* names are visible, so nothing else to do for it.
}

void Lowerer::construct(int class_slot, Class *builtin, CallExpression *call, int dest)
{
	bool has_splat = false;
	for (auto &a : call->args)
		has_splat = has_splat || a->is<SplatExpression>();
	if (has_splat && !call->options.empty())
		error(call, "[Compile error] a call cannot use both '...' and keyword options");

	// NEW a fresh instance directly into the init call's `this` slot, apply the full
	// (base→derived) field defaults via INITDEFAULTS, then dispatch init(this, args...).
	// init returns the (in-place mutated) instance. The class object comes from the
	// class's module binding (user class) or a constant (builtin Error subtree). No
	// ClassDeclaration is needed, so this serves imported classes too (design §11).
	int save = fs->free_reg;
	int base = reg_alloc(call); // holds :init, then the result
	emit_ABx(Opcode::LOADK, base, static_cast<uint32_t>(k_symbol(intern("init"))), ln(call));
	int thisreg = reg_alloc(call); // base + 1
	if (builtin)
		emit_ABx(Opcode::LOADK, thisreg, static_cast<uint32_t>(k_class(builtin)), ln(call));
	else
		emit_ABx(Opcode::GETMODULE, thisreg, static_cast<uint32_t>(class_slot), ln(call));
	emit_ABC(Opcode::NEW, thisreg, thisreg, 0, ln(call)); // this = fresh instance (rc 1)
	// Apply the field-default chain (base→derived) through each class's thunk. A builtin
	// Error subtree carries no defaults, so this is only emitted for user classes — and it
	// needs no ClassDeclaration, which is what lets an imported class (cls == null) be
	// constructed here.
	if (!builtin)
		emit_ABC(Opcode::INITDEFAULTS, thisreg, 0, 0, ln(call));
	int nargs = static_cast<int>(call->args.size());
	if (has_splat)
	{
		// The number of arguments is only known at runtime: they are gathered in a List, the instance first.
		int instance = reg_alloc(call);
		emit_ABC(Opcode::MOVE, instance, thisreg, 0, ln(call));
		emit_ABC(Opcode::NEWLIST, thisreg, 0, 0, ln(call));
		emit_ABC(Opcode::LISTAPPEND, thisreg, instance, 0, ln(call));
		emit_ABC(Opcode::LOADNULL, instance, 0, 0, ln(call));
		emit_splat_arguments(call, thisreg);
		emit_ABC(Opcode::CALLD, base, thisreg, 0, ln(call));
		reg_free_to(save);
		if (dest != base)
			emit_ABC(Opcode::MOVE, dest, base, 0, ln(call));
		return;
	}
	for (auto &a : call->args)
	{
		int r = reg_alloc(a.get());
		if (builtin)
			expr_to(a.get(), r);
		else // `init` may have `ref` parameters: known at runtime, from the class of the instance
			emit_maybe_promote_arg(a.get(), r, base);
	}
	int nnamed = emit_options(call);
	emit_ABC(Opcode::CALLG, base, nargs + 1, nnamed, ln(call));
	emit_extra(static_cast<uint32_t>(P().num_ic++), ln(call));
	reg_free_to(save);
	if (dest != base)
		emit_ABC(Opcode::MOVE, dest, base, 0, ln(call));
}

// --- module entry -------------------------------------------------------------

void Lowerer::compile_module(Ast *module_ast, CompiledModule &out)
{
	auto *list = module_ast->as<StatementList>();
	// `out` owns the module Proto from the outset, so a compile error thrown
	// mid-lowering still frees the partially-built tree (CompiledModule's destructor).
	out.main = std::make_unique<Proto>();
	Proto &main = *out.main;
	main.name = NO_SYMBOL;

	FuncState mfs(main, nullptr, true);
	fs = &mfs;
	mfs.finally_base = static_cast<int>(m_finally_stack.size());
	mfs.loop_base = static_cast<int>(m_loops.size());

	// Pass 0: resolve imports first (design §11), so an imported module's public function
	// names are known generics before any code — including forward references — is lowered.
	// Imports are top-level only; a nested one is caught in compile_stmt.
	// The embedder's implicit imports come first, with `for *` semantics: every public
	// var/const/class of the context module is visible bare (assignments write through to
	// the module's slot), and its public functions are callable bare. The chunk's own
	// top-level declarations still shadow them (module_lookup is consulted first).
	if (m_env)
	{
		for (intptr_t i = 0; i < m_env->context.size(); ++i)
		{
			LoadedModule *m = m_env->context[i];
			for (intptr_t j = 0; j < m->functions.size(); ++j)
				m_module_generics.insert(m->functions[j]);
			for (auto id : m->ns.exported)
				bind_imported_name(module_ast, m, NO_SYMBOL, Symbol(id), NO_SYMBOL);
		}
	}
	for (auto &s : list->statements)
		if (auto *imp = s->as<ImportStatement>())
			guarded([&] { compile_import(imp); });

	// Pass 1: reserve module slots for top-level bindings, and collect the names of
	// top-level `function`s so forward and mutually-recursive references resolve
	// (design §11, two-pass top level). A non-`local` `function` becomes a method on
	// a generic (design §6); a `local function` stays a module-private binding, since
	// a private method on a shared generic is not a coherent concept (design §11).
	for (auto &s : list->statements)
	{
		if (auto *d = s->as<Declaration>())
		{
			check_not_predefined(d->name, d); // before the name exists for the whole session
			// `global` declares in the isolate-global namespace, not the module's —
			// the name must resolve session-wide, from modules compiled later, and
			// a module slot here would shadow the global within this module.
			if (d->modifier == DeclModifier::Global && m_env && m_env->loader &&
			    m_env->loader->declare_global(d->name, m_env->path) >= 0)
			{
				mark_module_const(d, true);
				continue;
			}
			module_define(d->name);
			m_ns.classes.erase(d->name.id); // it may replace a class of an earlier chunk
			mark_module_const(d, false);
			if (d->modifier == DeclModifier::None) // public var/const: visible as M.name
				m_ns.exported.insert(d->name.id);
		}
		else if (auto *f = s->as<FunctionDefinition>(); f && !f->is_anonymous())
		{
			check_not_predefined(f->name, f);
			// A function that replaces a class of an earlier chunk: the class's binding would hide a generic.
			if (m_ns.classes.erase(f->name.id))
			{
				m_ns.name_to_slot.erase(f->name.id);
				m_ns.exported.erase(f->name.id);
			}
			if (f->modifier == DeclModifier::Local)
				module_define(f->name);
			else
			{
				m_module_generics.insert(f->name.id);
				m_generic_ref_mask.insert(f->name.id, compute_ref_mask(f, false));
				if (m_env)
					m_env->public_functions.push_back(f->name.id); // exported to importers
			}
		}
		else if (auto *cl = s->as<ClassDeclaration>())
		{
			check_not_predefined(cl->name, cl);
			module_define(cl->name); // the class object lives in a module binding
			m_ns.classes.insert(cl->name.id);
			if (cl->modifier == DeclModifier::None) // public class: visible as M.Name
			{
				m_ns.exported.insert(cl->name.id);
				if (m_env)
					m_env->public_classes.push_back(cl->name.id); // exported to importers
			}
			m_module_classes.insert(cl->name.id, cl);
			// A `method` is a generic method (design §6), so its name must resolve to
			// a generic call even though it only registers at load.
			for (auto &m : cl->methods)
			{
				auto *mf = m->as<FunctionDefinition>();
				if (mf->name == NO_SYMBOL)
					continue; // its header has a syntax error
				check_not_predefined(mf->name, mf);
				m_module_generics.insert(mf->name.id);
				if (m_env)
					m_env->public_functions.push_back(mf->name.id);
			}
		}
	}

	// Pass 2a-classes: register user classes (DEFCLASS + their methods) before
	// functions, so a class's `this`/base type references resolve at load. Classes
	// are emitted in declaration order (a base must precede its use).
	for (auto &s : list->statements)
		if (auto *cl = s->as<ClassDeclaration>())
			guarded([&] { compile_class(cl); });

	// Pass 2a-functions: register/hoist top-level functions. Generic methods (the
	// default) are compiled to a closure and installed via DEFMETHOD; `local`
	// functions keep the module-slot binding.
	for (auto &s : list->statements)
	{
		auto *f = s->as<FunctionDefinition>();
		if (!f || f->is_anonymous())
			continue;
		guarded([&] {
			int idx = compile_function(f, f->modifier != DeclModifier::Local);
			int t = reg_alloc(f);
			emit_ABx(Opcode::CLOSURE, t, static_cast<uint32_t>(idx), ln(f));
			if (f->modifier == DeclModifier::Local)
				emit_ABx(Opcode::SETMODULE, t, static_cast<uint32_t>(module_lookup(f->name)), ln(f));
			else
				emit_ABx(Opcode::DEFMETHOD, t,
				         static_cast<uint32_t>(add_method_def(f, TypeRef{}, false)), ln(f));
			reg_free_to(t);
		});
	}

	// Pass 2b: execute statements top to bottom. The value of a trailing expression
	// statement becomes the module result (so do_string returns it, REPL-style).
	intptr_t count = static_cast<intptr_t>(list->statements.size());
	for (intptr_t i = 0; i < count; ++i)
	{
		Ast *s = list->statements[i].get();
		if (auto *f = s->as<FunctionDefinition>(); f && !f->is_anonymous())
			continue; // already hoisted
		if (s->is<ClassDeclaration>())
			continue; // already registered
		if (s->is<ImportStatement>())
			continue; // already resolved in pass 0
		if (i == count - 1 && s->is<ExpressionStatement>())
		{
			guarded([&] {
				int r = reg_alloc(s);
				const intptr_t start = P().code.size();
				expr_to(s->as<ExpressionStatement>()->expr.get(), r);
				emit_ABC(Opcode::HALT, r, 1, 0, ln(s));
				P().mark_statement(start, ln(s));
			});
			main.num_regs = mfs.max_reg;
			out.num_slots = m_ns.num_slots;
			return;
		}
		compile_stmt(s);
	}
	emit_ABC(Opcode::HALT, 0, 0, 0, 0);
	main.num_regs = mfs.max_reg;
	out.num_slots = m_ns.num_slots;
}

} // namespace

void compile_module(Ast *module_ast, ModuleNamespace &ns, CompiledModule &out, CompileEnv *env)
{
	// A chunk that does not compile never runs: forget the names it declared, so that later chunks of the session do
	// not find a class that was never registered. The slots it reserved stay unused.
	ModuleNamespace before = ns;
	try
	{
		Lowerer lw(ns, env);
		lw.compile_module(module_ast, out);
	}
	catch (...)
	{
		before.num_slots = ns.num_slots;
		ns = std::move(before);
		throw;
	}
}

void compile_module(Ast *module_ast, CompiledModule &out)
{
	ModuleNamespace throwaway;
	compile_module(module_ast, throwaway, out, nullptr);
}

} // namespace phonometrica
