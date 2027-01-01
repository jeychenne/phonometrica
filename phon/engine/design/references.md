# First-Class References

This document specifies the references behind the `ref` parameters and the `for ref` loops
of the language ([design.md](design.md) §7 and §12), and their implementation. Comments in
the sources cite its sections by number, so the numbers must stay as they are.

## 1. Decision and rationale

A reference is a heap-allocated, reference-counted box that transparently stands for the
value it holds. The model is that of PHP 7 and later (`zend_reference`). It was preferred
to a pointer to the register of the caller, because a box:

- can alias a local variable, a module variable, a captured variable, an element of a
  container or a field in the same way;
- can be shared by several referrers, and survives the reallocation of the container that
  it was taken from: the box is stable, and only the slots that point at it move.

Two decisions about the language come with it:

- **No `ref` at the call site.** `trim(s)`, not `trim(ref s)`, which is a syntax error.
  The signature of the callee determines how an argument is passed.
- **`ref` is a property of the generic function**, the same for all its versions (§4). It
  is not a dimension of dispatch.

The costs are a well-predicted branch on the reads that may meet a reference, and the
interaction with copy-on-write (§7).

## 2. The reference model

- Ordinary values are stored inline (NaN-boxed `Value`). A **reference** is a `Value` with
  the tag REFERENCE that points at a box, which holds one `Value`.
- **Promotion** converts a slot so that it holds a reference: the value of the slot moves
  into a new box, and the slot receives a reference to it. Since the *source* slot is
  promoted, the argument and the variable of the caller share one box, and nothing has to
  be copied back.
- **Collapse.** A box is *spent* when it owns its value and the slot that holds it is its
  only owner: the call or the loop for which it was made is over. Reading such a slot
  moves the value back out and drops the box. A store collapses the slot first, and the
  copy of a container takes the plain value (`element_for_copy`). Without this, an element
  would remain a reference after a temporary borrow, and copies of the container would
  share it: this is a known trap of PHP.
- A box does not hold another reference, with one exception: the box of a captured
  variable that is itself a `ref` parameter (§6.3).
- A script cannot observe that a slot holds a reference.

## 3. The box cell — unified with the upvalue

The same cell serves references and captured variables: an upvalue *is* a reference to a
captured variable. `UpvalueCell` (`vm/function.hpp`) contains the address of the value
(`slot`), the value itself once the box owns it (`closed`), the link of the list of open
boxes, and the class and slot of a typed field (§7).

- **Open:** `slot` points at a live register. Nothing has moved, and the function that
  defines the variable keeps reading its register directly, without any dereference.
- **Closed:** `slot == &closed`. The box of an element, a field or a module variable is
  closed from the start. An open box closes when the frame returns or the scope of the
  variable ends.

An isolate has one open box at most per register (`find_or_make_open_upvalue`), so that
all the closures and references made for a variable share it.

`core/reference.hpp` reads through a reference from any layer, with a view of the first
members of the box (`RefBoxView`). A `static_assert` keeps the two layouts in agreement.

## 4. Signatures: `ref` is uniform per generic

- `GenericFunction::ref_mask` tells which parameters are `ref`. `add_method` refuses a
  version whose mask differs (`AddMethod::RefMaskConflict`). The caller therefore knows
  which arguments to promote before the version is selected.
- The mask is not part of the keys of dispatch. A reference given as an argument is
  dispatched on the type of its value.
- `ref` on a parameter whose declared type is a reference class is an error when the
  function is registered: it would have no effect.
- `init` is the exception, because all classes share this generic. Its mask is that of the
  class being constructed (`Class::init_ref_mask`), which joins those of the versions that
  an instance can use.
- The cost of uniformity: a native function that modifies a registered object, which needs
  no `ref`, cannot be a version of a function that modifies a value through `ref`. It
  needs another name.

## 5. `Value` encoding and `DEREF`

- The tag 110 makes `is_reference()` a test of the bits of the value, without reading
  memory (architecture §3.1).
- `deref(v)` is one branch, and one indirection for actual references only (`ZVAL_DEREF`
  in PHP).
- The compiler knows which local variables are references (`ref` parameters, variable of a
  `for ref` loop) and emits `DEREF` and `SETREF` for these only. Other locals cost
  nothing.
- Module variables, captured variables, elements and fields may hold a reference that the
  compiler does not know about: `GETMODULE`, `GETUPVAL`, `GETINDEX` and `GETFIELD` test
  it, and so do the C++ accessors of the containers (`List::get`, `Table::get`, …). C++
  code that reads the slots of a container directly must call `deref`.
- Code that retains or releases any `Value` must use `owns_cell()` and `cell_ptr()`, which
  cover the two tags that own a cell, and not `is_cell()`.

## 6. Call protocol: promotion driven by the callee

The source of a `ref` argument is promoted **when the argument is loaded**. Later would be
too late: the arguments are copied to the window of the callee, and the link with the
source would be lost.

| Source | Promotion |
|---|---|
| Local variable | `MAKEREF` (open box) |
| Local that already holds a reference | `MOVE`: the same reference is passed on |
| Captured variable | `PROMOTEUPVAL`: it is a box already |
| Module variable, global | `PROMOTEMODULE` |
| Element of a List, value of a Table | `PROMOTEINDEX` |
| Field, key of a Table after a period | `PROMOTEFIELD`; `PROMOTEFIELDRAW` through `this` |

For an element or a field, each container of the path is first detached if it is shared,
and put back in its home, as for a store (architecture §10.3).

The elements of an Array are raw `double`s, and the members of a Set and the characters of
a String are not storage slots: taking a reference to one is an error at run time, since
the compiler does not know the type of the container.

### 6.1 Direct calls (named function) — at compile time

The name of the function gives its mask when the call is compiled, including for a
function defined later in the file. For a `ref` position, the compiler emits the promotion
of the source. An argument that is not an lvalue, or that is a `const`, is a compile
error: the change would be lost.

### 6.2 Indirect calls (function held in a value) — at run time

1. The callee is evaluated first, in the first register of the window.
2. Each lvalue argument is then loaded according to the mask of the callee
   (`callable_ref_mask`). For a plain local variable, `MAYBEPROMOTE` does this in one
   instruction. For the other lvalues, the compiler emits `LOADNULL; MAYBEBOX; JMPF`:
   `MAYBEBOX` turns the null into a reference exactly when the callee marks the position
   `ref`, and the jump then selects the promotion or a plain load.
3. An argument that is not an lvalue is passed by value. If the position is `ref`,
   `MAYBEBOX` gives it a box of its own, and the change is discarded.
4. An argument that has the form of an lvalue but cannot be written (a `const`, `M.x`) is
   passed by value, and `NOREF` raises an error if the callee wants a reference.

The mask of a closure is in its `Proto`. A named function used as a value has that of its
generic: `invoke_value` recognizes its trampoline and dispatches at the call site, so that
references and options reach the version that is selected.

### 6.3 Callee side

The register of a `ref` parameter **always** holds a reference, and the code of the
function relies on it. Some callers have no variable to offer: C++ code, `spawn`,
`parallel_map`, a call with `xs...`, and the calls of `get_item` and `set_item` made by
brackets. `setup_callee_frame` gives a box to the plain values that they pass.

Reads go through `DEREF`, and writes through `SETREF`. A nested function that uses the
parameter captures the register, which holds a reference: `GETUPVAL`, `SETUPVAL` and
`PROMOTEUPVAL` follow it.

## 7. Copy-on-write × references

**A live reference is shared, a spent one is not.** When a container is copied while a
reference to one of its elements is live, both copies hold the same box. A box that is
spent is replaced with its value, so that a copy made after the call or the loop is
independent.

This relies on exact counts. The registers that held the variable of a `for ref` loop and
the containers of a path are cleared as soon as they are no longer needed
(`reg_clear_to`), those of an interrupted `try` body when the error lands, and a dead
candidate of the cycle collector releases its children at once.

**A store through a reference** modifies the value in the box. It does not detach the
container that holds the reference, whose slot does not change.

**A reference gives no more rights than the slot it stands for.** `PROMOTEFIELD` refuses a
private or a computed field. The box of a field with a declared type records the class and
the slot, so that `SETREF` checks the value like an assignment, wherever the reference was
passed on.

**Other threads** receive the values, never the boxes (`do_transfer`).

**Remaining case**, as in PHP: a container that is copied *and* modified while a reference
to one of its elements is live, that is, inside the function that received it, shares this
element with its copy for as long as the reference exists.

## 8. Cycle collector

A box can take part in a cycle, since it may hold a container that holds the box. It is a
potentially cyclic cell like the others: its `trace` hook visits the value that it owns.
An open box owns nothing and visits nothing.

## 9. Decisions on particular cases

- **An argument that is not an lvalue** is refused in a direct call, where it is most
  likely a mistake, and accepted in an indirect call, where the author cannot know the
  signature.
- **A reference can outlive the call** when a closure captures a `ref` parameter. The box
  model allows it without any special case: the variable and the closure share the box.
- **Native functions** receive a `ref` argument as a non-const C++ reference. The value is
  moved out of the box during the call, so that a unique value is modified in place
  (architecture §11.3).
- **`for ref`** makes references to the elements of a copy that belongs to the loop
  (`ITER_INITREF`, `ITER_NEXTREF`). The compiler writes this copy back when the loop ends.
  The variable of the caller keeps its content in the meantime: emptying it would avoid a
  copy, but the body could then read `null`, and an error would lose the collection.

## 10. Implementation map

| Subject | Place |
|---|---|
| Tag and accessors | `core/value.hpp` |
| `deref`, `is_spent_reference`, `element_for_copy` | `core/reference.hpp` |
| Box | `UpvalueCell`, `make_upvalue`, `make_reference_box` in `vm/function.*` |
| Open boxes | `Isolate::find_or_make_open_upvalue`, `close_upvalues` |
| Opcodes | "first-class references" in `vm/opcode.hpp`, `deref_collapse` in `vm/interpreter.cpp` |
| Uniform mask | `add_method` in `object/generic.cpp`, `compute_ref_mask` in `compile/lower.cpp` |
| Promotion of arguments | `emit_promote_arg`, `emit_maybe_promote_arg` in `compile/lower.cpp` |
| Loops by reference | `compile_for_each_ref` in `compile/lower.cpp` |
| Native parameters | `RefMarshal` in `runtime/native_traits.hpp` |
| Tests | `test_refs.phon`, `test_ref_lifetime.phon`, `test_cow_binding.phon` |
