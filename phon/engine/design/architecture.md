# Phonometrica Scripting Engine — Architecture

This document describes the C++ implementation of the engine: layers, data structures,
bytecode, memory management and embedding API. The semantics of the language are in
[design.md](design.md), and the model of references in [references.md](references.md).

Comments in the sources cite the sections by number, so the numbers must stay as they are.
The mark **[INVARIANT]** means "do not change without understanding the consequences":
other parts of the engine rely on the statement without checking it.

---

## 0. Scope and Dependencies

The engine is an embeddable library, without any dependency on the application, on Qt or
on the user interface. Its only dependencies at run time are **PCRE2** (`Regex`) and a
**thread library**. The test harness (`test/unit/test_framework.hpp`) and the benchmark
runner are part of the sources. The conversions between `String` and `QString` are inline
functions that only exist if the host defines `PHON_WITH_QT`.

Everything is in `phon/engine/`, with headers and sources side by side, and is included as
`<phon/engine/…>` from the root of the repository. The headers directly in `phon/`
(`phon/runtime.hpp`, `phon/string.hpp`, …) belong to the application; most of them forward
to a header of the engine.

```
phon/engine/
  CMakeLists.txt
  base/         definitions, assertions, bits, byte allocation, size-class heap,
                Unicode, file system, ScriptError
  core/         Value, Variant, Cell, Handle, references, containers, hashing,
                allocation of cells, cycle collector
  object/       classes and their registry, instances, equality and hashing of values,
                generic functions and dispatch
  types/        String, atom table, List, Table, Set, numeric array, File, Regex
  compile/      source, scanner, parser, AST, lowering, disassembler, AST printer
  language/     token scan and name resolver for the script editor
  vm/           opcodes, prototypes, functions, isolate, interpreter, debugger
  concurrency/  transfer, channels, spawn, module snapshots, thread pool, parallel_map
  lib/          standard library
  runtime/      Runtime, typed registration (native_traits.hpp), bootstrap
  test/         unit tests, acceptance scripts, golden files
  bench/        benchmarks
  examples/     example host application (phon_repl)
  tools/        generator of the Unicode tables and its data
  design/       these documents
```

**[INVARIANT]** C++20, namespace `phonometrica`. The engine does not use RTTI: class ids
(§6) and node tags (§9.1) replace it. Exceptions carry errors (§10.5), and are never
thrown on the path of an operation that succeeds.

**[INVARIANT]** Use of the standard library. Ownership: `std::unique_ptr` when the owner
is unique and the object is not a cell, `Handle<T>` for a cell, whose reference count *is*
the ownership. A raw pointer never owns. The data that the interpreter touches at each
instruction (registers, frames, constants, slots, caches) and the contents of script
values are in the containers of §4, not in `std::vector`, `std::string` or
`std::unordered_map`. These are used in the compiler, in the tests, for the data exchanged
with the host (error frames, paths, hooks) and for cold bookkeeping.

---

## 1. Layering

From bottom to top:

1. `base` — platform definitions, assertions, allocation, Unicode.
2. `core` — Value, Cell, Handle, containers, cycle collector.
3. `object` and `types` — classes, instances, dispatch; built-in types.
4. `vm` and `compile` — bytecode pipeline and interpreter. `language` uses the scanner and
   the parser only.
5. `concurrency` — threads, channels, parallel work.
6. `runtime` and `lib` — the embedding facade and the standard library, which is written
   against the same registration API as the application.

A header only includes headers of its own layer or of lower ones. When a lower layer has
to call a higher one, it declares a function that the higher layer defines. These *seams*
are:

| Declared in | Defined in | Purpose |
|---|---|---|
| `core/cell.hpp` (`cell_dispose`, `cc_*`) | `core/cell_memory.cpp`, `core/cycle_collector.cpp` | Finalizers (class registry), candidates of the collector |
| `object/class.hpp` (`bootstrap`) | `runtime/bootstrap.cpp` | Registration of the built-in classes on first use |
| `object/generic.hpp` (`generic_function_value`) | `vm/interpreter.cpp` | Functions as values |
| `object/value_ops.hpp` (`comparison_too_deep_hook`) | `vm/isolate.cpp` | Error raised by a comparison |
| `vm/interpreter.hpp` (`vm_spawn`, `vm_thread_*`) | `concurrency/spawn.cpp` | Threads |
| `types/string.hpp` (`replace` with a Regex) | `types/regex.cpp` | `string.cpp` does not depend on PCRE2 |

Two headers are exceptions: `base/file_system.hpp` uses `String` and `Array<T>`, and
`core/handle_cast.hpp` uses the class registry.

---

## 2. Base Layer

- `definitions.hpp`: `PHON_ASSERT` (debug builds), `PHON_CHECK` (always on, for
  invariants: it aborts the process), `PHON_UNREACHABLE`, `PHON_LIKELY`/`PHON_UNLIKELY`,
  inlining macros.
- `script_error.hpp`: `ScriptError`, thrown by the layers below the interpreter for a
  condition that a script has caused and can catch (an index out of range). `PHON_CHECK`
  must never be reachable from a script.
- `bits.hpp`: `bit_cast`, count-leading-zero wrappers, alignment helpers.
- `alloc.hpp`: `sys_alloc`/`sys_free` (malloc with an out-of-memory check),
  `sys_try_alloc` (returns null), `raw_alloc` (over-aligned types), `aligned_alloc64`, and
  the allocator of 64 KiB blocks used by the heap of §8.1.
- `unicode.hpp`: UTF-8 and UTF-16 codec, grapheme segmentation (UAX #29), case mappings,
  identifiers (UAX #31). Adapted from the Unicode layer of Calao. The tables are generated
  by `tools/unicode/generate_tables.py` from the data of the Unicode Consortium that are
  stored beside it.
- `file_system.hpp`: paths and folders, with the wide API on Windows and UTF-8 elsewhere.

---

## 3. Value Representation

### 3.1 NaN-boxing — encoding **[INVARIANT]**

Two types share the encoding:

- **`Value`** (`core/value.hpp`) — 8 bytes, trivially copyable, without ownership. The
  code that handles `Value`s counts references explicitly, so that moving a register is a
  plain copy of 64 bits.
- **`Variant`** (`core/variant.hpp`) — the same 8 bytes with ownership: the copy retains,
  the destructor releases. This is the type for application code.

A `Value` is a **double** unless `(bits & MASK_BOX) == MASK_BOX`:

```
MASK_BOX  = 0x7FFC'0000'0000'0000   // quiet-NaN space; bit 50 is set because the
                                    // NaNs produced by the hardware leave it clear
```

For boxed values, the tag is `{bit 63 (sign), bit 49, bit 48}`, and the payload is bits 47
to 0. The type is thus determined by the upper 16 bits:

```
tag 001  IMMEDIATE  0x7FFD  payload 0 = null, 1 = false, 2 = true, 3 = missing
tag 010  INTEGER    0x7FFE  48-bit two's complement
tag 011  SYMBOL     0x7FFF  32-bit index into the atom table (§5.1)
tag 100  CELL       0xFFFC  pointer to a heap cell
tag 101  unused     0xFFFD
tag 110  REFERENCE  0xFFFE  pointer to a reference box (references.md §5)
tag 111  unused     0xFFFF
```

*Missing* marks an option that the caller did not give, until the prologue of the function
evaluates the default value. A script never sees it.

`value.hpp` is the only file that knows the encoding. `Value::is_int_range` is the single
test of the range of integers: `make_int` asserts it, so that a number that comes from
outside is checked first and reported as an error. Integer arithmetic uses the overflow
builtins of the compiler, then this test.

### 3.2 Cell header **[INVARIANT — layout]**

`Cell` is the first member of every heap object:

```cpp
struct Cell {
    uint32_t hdr;      // bits 0..23:  class id (index into the class registry)
                       // bits 24..31: size class of the allocation
    uint32_t rc_bits;  // bits 0..25:  reference count, which saturates: the object
                       //              then leaks instead of misbehaving
                       // bits 26..28: color of the cycle collector (§8.2)
                       // bit 29: BUFFERED (candidate of the cycle collector)
                       // bit 30: FROZEN
                       // bit 31: SHARED_BUFFER (atomic count, §8.3)
};
static_assert(sizeof(Cell) == 8);
```

The size class tells `cell_free` how the memory was obtained. All cells currently have the
value `0xFE` (**FOREIGN**): they come from `sys_alloc`, so that a cell can be created on
any thread, with or without an isolate, and freed on any other. `0xFF` and the smaller
values are reserved for the heap of §8.1.

`retain` and `release` branch on SHARED_BUFFER. The ordinary path is a load and a store
without synchronization; the shared path is a compare-and-swap loop. The word is always
read through a relaxed `std::atomic_ref`, which is an ordinary load in machine code,
because the uniqueness test may read a shared cell while another thread changes its count.

When the count reaches zero, `release` calls the finalizer of the class. Classes whose
instances cannot take part in a cycle are marked *acyclic* in the registry, and skip the
bookkeeping of the collector.

### 3.3 Pointer policy

`make_cell` asserts that a pointer fits in 48 bits, which holds for user-space addresses
on the supported platforms. The block allocator of §8.1 also asks for low addresses (below
2^47) as a hint. If a platform with larger addresses had to be supported, the payload
could become an offset from a heap base: only `value.hpp` would change. **[INVARIANT]** No
code outside `value.hpp` may extract a pointer from the bits of a `Value`.

### 3.4 Handle<T>

`Handle<T>` is the owning smart pointer of C++ code. It works for two kinds of types,
which a trait distinguishes at compile time (`is_cell_headed_v<T>`):

- the types of the engine whose first member is a `Cell` (`StringCell`, `ListCell`, …);
  the handle points at the cell;
- ordinary C++ classes registered by the application (`Sound`, `File`), which know nothing
  of the engine. They are *boxed* as `{Cell header; T value}`, and the handle points at
  the value.

The trait looks for the member instead of requiring `T` to derive from `Cell`, because
inheritance would make the cells non-standard-layout, and the flexible array members and
the casts between a cell and its header rely on standard layout.

`Handle<T>::make(args…)` allocates and constructs a boxed object. `Handle<Derived>`
converts to `Handle<Base>`, and `handle_cast<Derived>(h)` is a checked downcast that
returns an empty handle on failure. It uses the class registry, not RTTI. Both require
single, non-virtual inheritance and the same alignment, so that the base subobject has the
address of the object.

---

## 4. Core Containers

All sizes are `intptr_t`. Containers move their elements with `memcpy` when
`is_trivially_relocatable_v<T>` is true: trivially copyable types, and the types of the
engine for which the trait is specialized (`Value`, `Handle`, `String`, …).

- **`Vector<T>`** — growable buffer, growth factor 1.5, initial capacity 8.
- **`SmallVector<T, N>`** — inline storage for N elements, then the heap. Used for the
  signatures of methods.
- **`FlatHashMap<K, V>`** — open addressing in the style of Abseil's Swiss tables: a byte
  of metadata per slot (empty, deleted, or 7 bits of the hash), probed by groups of 16
  with SSE2 or a portable fallback; load factor 7/8, power-of-two capacities. Erasing
  leaves a tombstone, which is reused by an insertion and removed when the table is
  rehashed. This single implementation backs `Table`, `Set`, the atom table, the
  namespaces and the memo tables of dispatch.
- **`FlatHashSet<K>`** — a wrapper over the map.
- **`Array<T>`** (`core/array.hpp`) — the container of the *application* for plain C++
  values: copy-on-write, 0-based, growable in one dimension, or a fixed column-major
  matrix. Nothing in the core of the engine requires it. C++ does not allow a class and a
  template with the same name, which is why the numeric array of scripts, called `Array`
  in the language, is the class **`NumArray`** in C++ (§5.3).
- **Functions** — native functions are plain function pointers with an optional
  environment cell (§11.3). `std::function` is only used for the hooks of the host.

---

## 5. Built-in Types (`types/`)

Each built-in type is a cell with a payload and a C++ wrapper of the size of a pointer
(`String`, `List`, …). The wrapper owns the cell and implements copy-on-write through the
uniqueness test.

### 5.0 Single-allocation policy and the slot-rewrite discipline **[INVARIANT]**

String and List store their payload **inline after the header**: one allocation per
object. Growing a unique object may therefore move **the cell itself**. This is safe
because every mutation has an *owning slot* (a register, a field, an element, a module
slot, a box) that receives the new address:

- A primitive that can grow an object never takes a bare `Cell*`. It works on the slot, or
  on the wrapper, which is a slot too.
- A cell only moves when its count is 1, hence when no other reference exists. When it is
  shared, the mutation works on a clone.
- The buffer of the cycle collector is the one place that holds an address without a
  reference; `cell_realloc` informs it (`cc_cell_moved`).

Table and Set keep a stable cell that wraps a hash table: only the buffer of the table
moves. The view of an array never moves (§5.3).

### 5.1 String

`Cell | byte_size | capacity | grapheme_length | hash | crumbs | flags | char data[]`. The
bytes are UTF-8 and always followed by a NUL. The number of graphemes, the hash and the
breadcrumbs are caches, computed on demand.

Breadcrumbs give random access to text of variable width: the array `crumbs` records the
byte offset of every 32nd grapheme, and an access scans 31 graphemes at most. It is built
on the first random access, and dropped by a mutation.

`make_frozen` computes all the caches first, because a lazy cache written by several
threads would be a data race.

A `String` can be constructed before `main`, in a static initializer: its constructor
makes sure that the class registry exists (`ensure_bootstrapped`). The other types require
an initialized runtime.

**Atom table** (`types/atom.*`): identifiers, field names and function names are interned
to a 32-bit `Symbol`. The table is global to the process, append-only, and protected by a
mutex.

### 5.2 List, Table, Set

`List` is `Cell | size | capacity | Value data[]`. `Table` and `Set` are a cell that wraps
a `FlatHashMap<Value, Value>` or a `FlatHashSet<Value>`. Their order is unspecified: one
hash table serves all uses, and an order of insertion would cost a second index. All three
are value classes.

There are three notions of equality, all in `object/value_ops.*`, and they must not be
confused:

| Function | Used by | Rule |
|---|---|---|
| `value_key_equals` with `value_hash` | Keys and members | Numbers and texts by value, other cells by identity; `nan` is a key equal to itself |
| `value_equals` | Internal | Structural, through the hooks of the classes |
| `value_equivalent` | `==`, `find`, `contains`, `remove` on lists | Structural and recursive, limited to 1000 levels; `nan` differs from itself |

A Float with an integral value hashes like the Integer, since `2` and `2.0` are the same
key. `value_compare` is the single definition of the order, shared by `<` and by the
functions that sort.

### 5.3 Array (numeric)

Two cells: the **view** and the **buffer**.

```cpp
struct ArrayBuffer {
    Cell     header;
    intptr_t count;
    double   data[];
};
struct ArrayCell {                       // the value of the script (class NumArray)
    Cell         header;
    ArrayBuffer *buf;                    // owned
    intptr_t     offset;                 // first element of the view in the buffer
    int32_t      rank;                   // 1..PHON_MAX_RANK (8)
    uint32_t     flags;                  // ARRAY_CONTIGUOUS
    intptr_t     dim[PHON_MAX_RANK];
    intptr_t     stride[PHON_MAX_RANK];  // in elements, column-major
};
```

- A slice is a new view of the same buffer. A mutation is made in place only if **both**
  the view and the buffer are unique and the view is contiguous; otherwise `detach` builds
  a new contiguous buffer.
- `contiguous()` returns an array that starts at the beginning of its buffer, and copies
  the others. `packed()` is for reading only: it also accepts values that follow one
  another anywhere in the buffer, such as the column of a matrix, and avoids a copy.
- The number of values is checked for overflow before the allocation. A size that the
  system refuses is an error of the script, not the end of the process (`cell_try_alloc`).
- **[INVARIANT]** All elementwise kernels are in `lib/array_kernels.*`, as free functions
  over contiguous spans of `double`, so that any work on SIMD or threads targets one file.
  The loops are scalar. The data are aligned like any allocation, not on 64 bytes.
- The positions of a slice are calculated from its bounds (`slice_range` in the
  interpreter), without going through them. The stride of an axis with one position at
  most keeps the stride of the array, since the step given by the script could overflow
  when multiplied.

### 5.4 Regex and Match — value types

`Regex` and `Match` are plain C++ classes (`types/regex.*`) registered as value classes by
`lib/regex.cpp` (§11.2). A `Regex` is immutable and holds no state of a match: each call
of `match` allocates its own PCRE2 match data, so that threads can match at the same time.
A `Match` keeps the subject and the byte offsets of the groups. Positions in graphemes are
calculated on demand.

PCRE2 is compiled with its JIT. Patterns are compiled without auto-possessification, which
missed matches in some versions of the library.

### 5.5 Reference classes

`File`, `Channel`, `Thread`, functions, class objects, the instances of `ref class`, and
the classes of the application registered as `ClassKind::Reference`. They skip
copy-on-write.

### 5.6 Instances of user classes

An instance is `Cell | Value fields[]`, with one slot per field: the fields of the base
class first, then those of the class, in the order of their declaration. The index of a
descriptor in `Class::fields` is the slot. A field is found by name at run time
(`GETFIELD`), since variables have no type.

- **Construction** is lowered to `NEW` (allocation and empty values of the typed fields),
  `INITDEFAULTS`, then a generic call of `init`. `INITDEFAULTS` runs, from the base class
  to the derived one, the function `@defaults(this)` that the compiler makes for each
  class that has default values. This function is compiled **in the module that declares
  the class**, so that the expressions find the names of that module wherever the instance
  is created.
- **`init`, `set_item` and setters return `this`.** They receive the instance by value, so
  a store to a field may detach it; the interpreter writes the result back to the variable
  of the caller.
- **Accessors** are closures held by the field descriptors. `GETFIELD` and `SETFIELD` call
  them, and refuse private fields. `GETFIELDRAW` and `SETFIELDRAW` access the slot; the
  compiler emits them for `this.f` when `f` is private, or is the field whose accessor is
  being compiled.
- **Hooks.** The interpreter calls `to_string`, `get_item`, `set_item`, `iterate` and
  `next` where an instance meets the corresponding construct. `ITER_INIT` refuses an
  iterator that is an instance of a value class.
- Names given to a construction are resolved at run time (`bind_init_arguments`): with an
  `init`, against the parameters of each version; without one (`Class::has_init` is
  false), against the fields, which are set as by an assignment from outside the class.
- The versions of `init` do not have to agree on their `ref` parameters.
  `Class::init_ref_mask` joins the masks of the versions that an instance can use, and a
  version that expects a value where another one has a `ref` receives a value.

---

## 6. Type System (`object/`)

`Class` (`object/class.hpp`) is a plain descriptor, not a cell. It contains the name, the
base class, the flags, the hooks (`finalize`, `clone`, `hash`, `equals`, `to_string`,
`trace`, `gc_free`) and the fields.

**Two id spaces.** The *stable id* is the index in the registry; it is in the header of
every cell and never changes. The *interval* `[interval_lo, interval_hi]` is the pre-order
number of the class and of its last descendant; it is computed again each time a class is
added. With one id for both, renumbering would invalidate the headers of the existing
instances.

Subtype test: `sub->interval_lo` is inside the interval of `sup`. `class_of(Value)` maps
numbers and immediates to their built-in classes without touching memory.

**Registry.** Global to the process and append-only. Built-in classes are registered
first, and their ids (`CID_*`) are compile-time constants **[INVARIANT]**. Adding a class
increments `type_epoch`, which the caches of dispatch compare. Classes are only added at
registration or when the top level of a module runs, hence on the thread of a session and
never in a worker.

**Class objects.** A class used as a value is a `ClassObjectCell`, created on demand,
whose class is a metaclass of its own. This is why `cast(x, Float)` can dispatch on
`Float`.

Flags of note: `CLASS_ACYCLIC` (§8.2); `CLASS_BUILTIN` (the compiler can find the class by
name); `CLASS_FOREIGN` (boxed C++ class); `CLASS_RETIRED` (a class whose file was
unloaded); `CLASS_SEALED` (a marker, without effect).

---

## 7. Generic Functions and Dispatch (`object/generic.*`)

```cpp
struct Method {
    SmallVector<Class *, 4> sig;   // declared types; the last one is that of the
    void *code;                    // variadic arguments if is_vararg
    bool is_vararg;
    Class *result;                 // for completion and help only
};
struct GenericFunction {
    Symbol name;
    Vector<Method> methods;
    uint64_t ref_mask;             // uniform (references.md §4)
    uint8_t min_arity, max_arity;
    bool has_vararg;
    FlatHashMap<uint64_t, int32_t> memo;
    uint32_t generic_epoch;        // changes with the methods
    …
};
```

Generics are global to the process, registered by name and never destroyed. A generic
without any method is treated as an unknown name by the compiler.

Order of resolution (design §6):

1. **Inline cache** of the call site, for one or two arguments (§10.4).
2. **Memo table**, for one or two arguments. The key contains the class ids themselves,
   not a hash, so that a collision cannot select the wrong method. The table is cleared
   when the methods or the classes change.
3. **Full resolution**: among the applicable methods, the most specific one, position by
   position. Calls with three arguments or more always take this path.

A call that found no method is tried again without its `null` arguments (`null_resolve`).

**Ambiguity** is detected by `add_method`, with the *meet rule* used by Julia: two
signatures that are incomparable and overlap require a method whose signature is their
position-wise intersection. Variadic methods are compared at a representative number of
arguments.

**Threads.** The memo is shared and mutable. It is therefore only used while no worker is
running (`dispatch_enter_thread`, `dispatch_exit_thread`); the other calls use the full
resolution, which only reads.

**Redefinition.** A method with the same signature replaces the code in place. The
registration journal (§10.1) keeps the previous code, in order to restore it.

---

## 8. Memory Management

### 8.1 Per-thread heap

Cells are allocated with `sys_alloc` and freed with `sys_free` (`core/cell_memory.cpp`).

`base/heap.hpp` is a size-class heap that could replace them: free lists in 64 KiB blocks,
with steps of 16 bytes up to 256, then powers of two up to 8 KiB, and individual
allocations beyond; the blocks return to a pool shared by the process. It is tested but
**not used**. Connecting it only concerns `cell_memory.cpp`, but has two consequences:
growth could no longer be a `realloc`, and a cell freed by a thread other than the one
that created it would have to go back to its owner.

`cell_dispose` runs the finalizer, which releases the children, whose finalizers run in
turn. Beyond 64 nested finalizers, the cells are put on a list and finalized one after the
other, so that a very deep value does not overflow the C++ stack.

### 8.2 Cycle collector

Synchronous collector of Bacon and Rajan (2001), one per thread
(`core/cycle_collector.*`). It only reclaims the cycles of objects that are otherwise
dead.

- **Colors** are in the cell header. GREEN is permanent and marks the acyclic classes.
  BLACK is the state of a live cell; PURPLE, GRAY and WHITE are working states.
- **Candidates.** A `release` that does not reach zero on a cell that is not GREEN puts it
  in a buffer (a plain `Vector<Cell*>`, since the header has no room for links).
- **Collection** runs at a safepoint (§9.4) when the buffer has 1024 candidates, on
  `collect_garbage()`, and when an isolate ends.
- **Hooks.** `trace(cell, visit)` enumerates the children that are cells. `gc_free(cell)`
  frees the auxiliary memory of a condemned cell *without* releasing its children, whose
  counts the collector has already adjusted.

Rules that the implementation must respect:

- The phases keep the cells to visit on a list instead of calling themselves, because a
  script can build a value of any depth.
- The memory of the condemned cells is freed once the whole pass is over. A condemned cell
  can be reached several times (garbage is a graph, not a tree), and the second visit
  reads its color.
- GREEN children of condemned cells are released in the ordinary way, so that their
  finalizers run.
- A candidate whose count reaches zero is finalized at once, and leaves the buffer if its
  slot is found within 1024 places from the end. Otherwise it is *parked*: its memory
  waits for the next collection. This also applies to a release made by the host outside
  of any run, and to one made during a collection.

### 8.3 Freeze and cross-thread sharing

`freeze(x)` makes a String, or the buffer of an Array, immutable: FROZEN forbids any
mutation in place, even by a single owner, and SHARED_BUFFER makes the count atomic. It
has no effect on other values.

`transfer_across_threads` (`concurrency/transfer.cpp`) prepares a value for another
thread:

- numbers, booleans, `null` and symbols are copied; frozen texts and buffers are shared;
- other texts and arrays, lists, tables, sets and instances of value classes are copied
  deeply. A map from the originals to the copies preserves the sharing inside the graph;
- a reference is replaced by its value;
- a Channel is shared: it is the only reference type that can be sent. The others are an
  error.

The walk is a single function that switches on the class, and not a hook of each class: a
hook would need the context of the recursion, and lower layers would then depend on
`concurrency`. The cycle collector of the sender is detached during the walk, because the
copies belong to the receiver.

**[INVARIANT]** No cell may be reachable from two threads unless it has SHARED_BUFFER.
This includes the constants of a function: the count of an ordinary cell is a load
followed by a store, and two threads that change it together lose an update.
AddressSanitizer finds the resulting use after free, ThreadSanitizer does not, as the
accesses are (relaxed) atomic.

---

## 9. Compiler (`compile/`)

`Source → Scanner → Parser → AST → Lowerer → Proto`

### 9.1 Front end

- The scanner works on the whole UTF-8 text, one token at a time, and removes the line
  ends that do not end a statement (design §12). The parser tells it where the body of an
  anonymous function starts and ends, because line ends count again inside it, even within
  brackets.
- An interpolated string is a sequence of tokens (`InterpStart`, `InterpMid`, `InterpEnd`)
  around ordinary expressions.
- The parser is a recursive-descent parser with one token of lookahead and a function per
  level of precedence. It produces a tree of `unique_ptr` nodes, tagged with a `NodeKind`.
- Errors are `SyntaxError` exceptions with a position. For the script editor, the parser
  can instead collect all the errors, and resumes after the statement that contains one.
- The parser detects the errors that do not depend on names: `this` outside of a method,
  `break` outside of a loop, an exit that would leave a `finally` block.
- `language/` serves the editor. The token scan never fails, whatever the state of the
  text; the name resolver links each name to its declaration, and its scopes must follow
  those of the lowerer.

### 9.2 Lowering (single pass over the AST)

`compile/lower.cpp` resolves names, allocates registers, analyzes the captured variables
(as in Lua: `UpvalDesc`) and emits the bytecode. There is no constant folding, and no
specialization by declared types. An error is a `SyntaxError` with a message that starts
with its category.

- **Registers** are allocated as a stack, 256 per function at most.
- **Borrowed registers.** An operand that is a local variable is read in its own register,
  without a copy. Two situations require a copy: an operand followed by another one that
  can run code (`expr_before`), and an index that a store reads again after the value
  (`expr_owned`). Without them, `x + f()` would see the `x` that `f` has modified.
- **A new variable** is declared after its first value has been lowered (design §11).
- **`finally`** is emitted once for the normal path and once for each `return`, `break` or
  `continue` that leaves the `try`. A copy is lowered with the scopes, the loops and the
  stack of `try`s as they were at the `try` (`emit_finally_copy`), not as they are at the
  exit.
- **Loops.** An exit closes the captured variables of the body (`CLOSE`). Each function
  has its own stack of loops (`loop_base`).
- **Limits are checked where operands are encoded** (`emit_ABx`, `emit_AsBx`, `set_jump`,
  `emit_extra`): the encoders keep the low bits of a value, so a jump that is too long or
  an index that is too large must be refused with an error.
- **Stores** follow a fixed order, described in §10.3.
- `debug` statements are not lowered at all outside of debug mode, and their names are not
  resolved. `Runtime::check` compiles a script that has some in both modes, so that their
  errors are found.

### 9.3 Bytecode format **[INVARIANT]**

Fixed 32-bit instructions: `op:8 A:8 B:8 C:8`, with the variants `ABx` (`op:8 A:8 Bx:16`),
`AsBx` (signed, with a bias) and `Ax` (24 bits, in the word `EXTRA_ARG` that follows an
instruction with more operands). `vm/opcode.hpp` is the reference for the opcodes and
their operands.

A `Proto` (`vm/proto.hpp`) is a compiled function. It contains the code, the constants,
the nested prototypes, the descriptors of the captured variables, the definitions of
methods and classes, and the tables of the debugger. The line of each instruction is
stored in a parallel vector.

Limits per function: 256 registers, 256 captured variables, 65,536 constants, jumps of
about 32,767 instructions. A session has 65,536 module slots at most. Constants are shared
when they have the same bits; each text literal is a constant of its own.

`Runtime::disassemble` and `disassemble_source` return a listing of the bytecode, which
the golden tests compare (§14).

### 9.4 Safepoints

`Isolate::safepoint` is called at the backward jumps of loops (`JMP` and `FORLOOP`) and,
every 256 calls, at function entry, since a recursive function may contain no loop. It:

- calls the *yield hook* of the host, at most once per interval, so that the interface
  remains alive during a run;
- writes the output posted by the threads;
- raises `[Interrupt]` if `request_interrupt` was called, possibly from another thread;
- runs the cycle collector if its buffer is full.

The requests are bits of one atomic word, read at each safepoint. All live values are in
counted registers at these points.

---

## 10. Interpreter (`vm/`)

### 10.1 Threading structure

- **`Runtime`** — a session of the host: one isolate, the persistent namespace of the
  console, the module loader, the compiled code. Several sessions can exist in a process.
- **Global to the process** — classes, generics, atoms, predefined constants, thread pool.
  `init_runtime` and `bootstrap` initialize them once (`std::call_once`).
- **`Isolate`** — the mutable state of one thread: register stack, frames, `try` handlers,
  module slots, inline caches, captured variables that are still open, cycle collector,
  hooks, and the registration journal. `current_isolate()` and `current_collector()` are
  thread-local.

The **registration journal** records the methods and the classes that the scripts of the
isolate register, with the file they come from. `retract_methods` and `retire_classes`
undo them for a file or a folder, and the destructor of the isolate removes all its
methods. Retired classes stay in the registry, since objects may still refer to them.

The module slots of a session are a **single vector**. Each module receives slots from one
allocator, so that `M.x`, a name imported with `for` and a `global` are all a plain
`GETMODULE`. Slots never move.

The compiled code of a session is kept until the session ends, because closures and frames
borrow its prototypes.

### 10.2 Frames and stack

One contiguous stack of 65,536 `Value`s per isolate, of fixed size: going beyond raises
`[Runtime error] stack overflow`. A frame contains the closure, its base register, and the
instruction and slot where the caller resumes. The window of a callee starts at its
arguments, in the window of the caller.

Native functions have the signature `Value (*)(Isolate &, NativeCell *self, Value *args,
int argc)`. The arguments are borrowed, and the result carries a reference that the caller
adopts.

`setup_callee_frame` places the arguments for every kind of call: it packs the variadic
ones, binds the options by name, marks the missing ones, and boxes the value given to a
`ref` parameter by a caller that has no variable to offer.

C++ code calls a script function with `vm_call`, which runs a nested loop above the
registers of the caller.

### 10.3 Dispatch loop

`run_loop<Debug>` is a `switch` over the opcodes. The version with `Debug = true` is used
when a debugger is attached (`vm/debugger.hpp`); the bytecode is the same, and the
ordinary version pays nothing. Every write to a register releases the previous value.

Families of opcodes:

- moves and constants: `MOVE LOADK LOADI LOADBOOL LOADNULL`
- variables: `GETUPVAL SETUPVAL GETMODULE SETMODULE CLOSURE CLOSE`
- arithmetic, comparison, text: `ADD SUB MUL DIV POW IDIV MOD NEG EQ NE LT LE NOT CONCAT`
- control: `JMP JMPF JMPT JMPSET FORPREP FORLOOP ITER_INIT ITER_NEXT ITER_INITREF
  ITER_NEXTREF`
- calls: `CALL` (a value), `CALLG` (a generic, with an inline cache), `CALLD` (arguments
  in a List), `RET`
- references: `MAKEREF DEREF SETREF MAYBEPROMOTE MAYBEBOX NOREF PROMOTEINDEX PROMOTEFIELD
  PROMOTEFIELDRAW PROMOTEUPVAL PROMOTEMODULE` (references.md §6)
- collections: `NEWLIST NEWARRAY NEWTABLE NEWSET LISTAPPEND LISTEXTEND GETINDEX SETINDEX
  GETIDXN SETIDXN GETSLICE SETSLICE GETVIEW SETVIEW INPLACE`
- classes and types: `DEFMETHOD DEFCLASS NEW INITDEFAULTS GETFIELD SETFIELD GETFIELDRAW
  SETFIELDRAW IS CHKRET CHKOPT`
- others: `PUSHTRY POPTRY THROW SPAWN EXTRA_ARG HALT`

**Calls.** `CALLG` with names first resolves the positional arguments; if this gives a
script function, the names fill its options. Otherwise they are packed in a Table, and the
call is resolved again with this additional argument. A named function held in a variable
is a native *trampoline*; `CALL` recognizes it and dispatches the generic directly
(`invoke_value`).

**Stores.** Values are copy-on-write, so a store into a container reached through a module
variable, a captured variable, a reference, a field or an element cannot simply modify the
register into which the container was loaded: the register and the *home* of the container
are two owners. The compiler emits, in this order:

1. the evaluation of the indices, then of the value;
2. the reads that load each container of the path in a register;
3. `INPLACE A B`;
4. the store, which detaches the container if it is shared;
5. B write-backs, which put each container back in its home.

This sequence is always correct. `INPLACE` is the shortcut that makes it cheap: if each
container has exactly two owners, its home and its register, nobody else can see it, and
mutating the original gives the same result as the sequence. The registers
then release their references, the store runs on the home, and the write-backs are
skipped. Otherwise `INPLACE` does nothing.

Consequences to preserve:

- No home is ever emptied while a store can still fail. Emptying the binding to make the
  register the only owner is simpler, but a store that raises an error then leaves the
  variable `null`.
- The reads come after the value, so that the changes made by the value are not
  overwritten by the write-backs.
- A store checks its operands before it modifies anything.
- A register that the compiler no longer uses can still hold the container. When a path
  fails only for that reason, the handler clears the dead registers and checks again.
- A level reached through an accessor, or a target with a setter, takes the ordinary
  sequence, since an accessor runs script code.

**Counted loops.** `FORPREP` makes the first test and sets the variable to the start as it
is written; `FORLOOP` adds the step. The bounds are not combined with the step before the
first pass, because this is not exact with Floats.

**Loops over collections.** `ITER_INIT` keeps the collection, a cursor and an auxiliary
value in three registers. A Set is copied to a List and the keys of a Table are listed; a
String is read one grapheme at a time. `ITER_INITREF` gives the loop a copy of its own,
which the compiler writes back at the normal end, on `break` and before a `return`, but
not when an error leaves the loop.

### 10.4 Inline caches

`Isolate::ics` is a vector of entries; each `Proto` receives a block of it at its first
execution. An entry holds the classes of the last arguments, the method, the two epochs,
and the generic itself, which spares a lookup by name at each call. It is monomorphic, and
only used for calls with one or two arguments, none of which is a reference.

**[INVARIANT]** A `Proto` is immutable once compiled and can be shared by several threads.
All mutable state is in the `Isolate`. The one exception is `ParamCheck::pinned`, an
atomic pointer that the spawner sets for the workers.

### 10.5 Errors

An error is a C++ exception, `RuntimeError`, that carries the script value, an instance of
`Error` or of a subclass. `Isolate::raise` and `THROW` throw it. The loop runs inside a
C++ `try`:

- A `RuntimeError` lands on the innermost handler that belongs to this run (`PUSHTRY`,
  `POPTRY`). Landing unwinds the frames, closes the captured variables and releases the
  registers of the interrupted body. Without a handler, the exception continues to the
  caller of the loop.
- Any other `std::exception` thrown by a native function, `ScriptError` included, becomes
  an `Error` at the current line. A `SyntaxError` passes through.
- `exit()` is an error that no handler catches (`exit_pending`).

The trace is captured when the error is first raised, and kept when it is thrown again.
Natives raise with line 0, which is replaced with the line of the call
(`native_call_line`).

At the boundary with the host, the script value is released, and the frames are copied to
`RuntimeError::frames` as plain C++ data that outlives the session. `RuntimeError` derives
from `std::exception`. A native function that catches `std::exception` and calls scripts
must let `RuntimeError` through.

---

## 11. Embedding API

`#include <phon/runtime.hpp>` gives access to the API below. `examples/repl.cpp` is a
complete host.

### 11.1 Runtime lifecycle

```cpp
Runtime rt;                                    // a session
rt.add_import_path(dir);
Variant v = rt.do_string("1 + 1");             // value of the trailing expression
rt.do_file("script.phon");                     // in the namespace of the session
rt.run_file("script.phon");                    // in a namespace of its own
```

- `run_scoped`, `run_part` and `release_scope` serve the script editor; `load_module` and
  `unload_directory` the plugins; `check` returns the diagnostics of a script without
  running it.
- `add_global` and `get_global` exchange values with the scripts; `call` and
  `get_function` call a script function. A call from C++ passes values: neither options
  nor references.
- `read_literal_file` and `from_json` read data. Data must not be read by executing a
  file.
- Hooks: output, error output, clearing of the console, yield, threads, redefinition of a
  function.
- A session is used by the thread that created it. `request_interrupt` can be called from
  any thread.
- `at_shutdown` registers the release of values that the host keeps in static objects.

### 11.2 Class registration for C++ types

```cpp
rt.add_class<Sound>("Sound", rt.get_class("Document"));      // ClassKind::Reference
rt.add_field<Sound>("duration", [](const Sound &s) { return s.duration(); });
```

- `T` is an ordinary class: it needs no base class, member or macro. `class_of<T>()` gives
  its descriptor. It must be registered after its base class.
- A `ClassKind::Value` class must be copyable, and is copied deeply when it is sent to a
  thread.
- Fields are read-only getters. A derived class finds the fields of its base class through
  the registry. Mutations go through functions.
- `add_index<T>` (`object/indexer.hpp`) gives a class brackets with a fixed number of
  indices. It takes the name of each dimension, for errors, and three callables: the size
  of a dimension, the read and the store. The interpreter resolves the slices and checks
  them against the size; any other index reaches the class as it is. A store modifies the
  object in place, hence the class should be a `ClassKind::Reference`. Derived classes
  inherit the brackets of their base.
- A type that holds script values (`Variant`, `Handle`) should define `void gc_trace(void
  (*visit)(Cell *)) const`, otherwise a cycle that goes through it is never reclaimed.
  Since the collector does not run the destructor of a condemned object, `void gc_free()`
  must then free its other resources. A type without `gc_trace` is acyclic and costs the
  collector nothing.
- `Name(…)` in a script calls the function registered under the name of the class, if
  there is one: `add_function("Regex", …)` is the constructor of `Regex`. Without it, the
  class cannot be constructed by scripts.

### 11.3 Function registration — typed front end

```cpp
rt.add_function("duration", [](const Interval &i) { return i.xmax - i.xmin; });
rt.add_function("normalize", [](NumArray &x) { /* modifies the variable of the caller */ });
rt.add_function("fail", [](Isolate &iso, const String &s) { iso.raise(s, 0); });
```

The signature of the C++ function gives that of the method:

| C++ parameter | Meaning |
|---|---|
| `double`, integer types, `bool` | `Real`, `Integer`, `Boolean`, converted |
| `const String &`, `const List &`, … (or by value) | Value, read-only |
| `String &`, `List &`, `Table &`, `NumArray &`, `double &`, … | `ref` parameter |
| `T &`, `const T &`, `Handle<T>` for a registered class | The shared object |
| `Variant`, `Value` | Any value |
| `Isolate &`, first | Not an argument; gives access to `raise` and to the interpreter |

- Each registration adds a method to the generic of this name: C++ and scripts use the
  same mechanism. A signature that is ambiguous, or that disagrees with the `ref`
  parameters of the other versions, throws `std::runtime_error` at registration.
- Since `ref` is uniform, a function that modifies a registered object cannot share its
  name with one that modifies a value. Use another name (`add_column`, not `append`).
- The environment of a lambda is moved into a cell (`NativeEnvCell`), which is not traced
  by the collector: a lambda that captures a script value can keep a cycle alive.
- For a `ref` parameter, the value is moved out of the box during the call, so that a
  unique value is modified in place, and is written back afterwards.

### 11.4 Values from C++

`v.to<T>()` converts with a check (`std::runtime_error` on failure), `v.is<T>()` tests,
and `Variant::make(x)` boxes. They use the same table of types as registration, and their
definitions are in `runtime/native_traits.hpp`.

`channel_receive` and `channel_try_receive` (with a timeout) let the host read a Channel
from any thread, without an isolate.

### 11.5 C++-side object model

- `String`, `List`, `Table`, `Set` and `NumArray` are ordinary stack objects of the size
  of a pointer, with value semantics. They hold the cell, so that crossing the boundary
  with a `Variant` is a change of count.
- They can be used without an isolate and on any thread, as cells are allocated with
  `sys_alloc`.
- **Thread contract.** Counts are not synchronized: an object belongs to one thread at a
  time. To hand it over, the two threads must synchronize (queue, mutex, signal), and the
  first one must not use it any more. To read a text or an array from several threads at
  once, freeze it, or read its data through plain pointers without copying the handle.
  Builds with `PHON_CELL_THREAD_GUARD` stop the program when a thread declared as a guest
  (`CellGuestScope`) copies or releases a handle that is not its own.
- Native C++ code uses 0-based indices. `phon/index_conversion.hpp` contains the only
  conversions for the functions of the application.

---

## 12. Standard Library (`lib/`)

One file per domain (`string`, `list`, `table`, `array`, `math`, `regex`, `json`, `file`,
`system`), each with a function `register_…_lib` called by `init_runtime`. The functions
are global: the library has no modules. `print`, `len`, `to_string`, `assert`, `cast`,
`freeze`, `collect_garbage`, `Channel`, `send`, `receive` and `wait` are registered in
`runtime/runtime.cpp`.

Conventions:

- Scalar functions take a `double`, and have a second version for integers when the result
  must remain an Integer (`abs`, `round`, `min`, `max`). Elementwise versions take an
  Array under the same name.
- Positions are 1-based and in graphemes; a search that fails returns 0.
- A function that modifies its argument takes it by reference and does not return it.
- Any output goes through `Isolate::write_output`.
- JSON follows RFC 8259 strictly, in both directions. Numbers are written with as many
  digits as needed to be read back exactly, and independently of the locale. Nesting is
  limited to 1000 levels.
- A `File` detects UTF-8, UTF-16 and UTF-32 from the byte order mark, and converts to
  UTF-8. Writing is always in UTF-8.

---

## 13. Concurrency (`concurrency/`)

- **`spawn f(…)`** (`SPAWN`, `vm_spawn`) transfers the arguments, then starts an OS thread
  with an isolate of its own. The target must be a function without captured variables.
  The handle is a value of class `Thread`; the isolate that started the thread also owns
  it, and joins it at the end of the session. The result is transferred by the worker
  before its isolate disappears.
- **Shared code.** Before a worker starts, `ModuleSnapshot` freezes the constants of every
  function that it may reach, and copies the module slots that these functions may read.
  The copy follows the rules of §8.3, except that functions without captured variables are
  rebuilt and classes are shared. In a worker, each slot holds a box: the interpreter
  finds on the path of references whether the variable could not be copied (an error when
  it is read, which names the variable) and refuses to modify it.
- **Function values are shared by all threads.** A worker receives a closure of its own,
  and the cells of native functions have an atomic count from their creation.
- **Channels** are a mutex, two condition variables and a queue. `Channel()` is unbounded,
  `Channel(n)` blocks `send` when n items are waiting. `send` transfers the value *before*
  it enters the queue.
- **Waiting.** `send`, `receive` and `wait` wake up every 20 ms to run the yield hook,
  honor an interrupt and display the output of the threads, so that a script that waits
  does not freeze the application.
- **Output of the workers.** A worker never calls the hooks of the host. It posts its text
  to the isolate that started it, which writes it at a safepoint, while it waits, or at
  the end of the run. An error that ended a thread is displayed once nothing can raise it
  with `wait` any more.
- **Thread pool** (`thread_pool.*`): one per process, with one thread less than the
  hardware offers. It executes the array kernels above 32,768 elements, in contiguous
  ranges that do not overlap. Callers are serialized, and the workers never use the pool
  themselves.
- **`parallel_map(list, f)`** starts threads of its own, each with an isolate, and returns
  the results in order.

---

## 14. Testing and Benchmarks

- **Unit tests** (`test/unit`, program `phon_unit_tests`), with a small harness in one
  header.
- **Acceptance scripts** (`test/scripts/*.phon`), which check themselves with `assert` and
  are run by the unit tests. A new script must be added to the list in `test_scripts.cpp`.
  `test/engine`, at the root of the repository, contains script-level tests that run
  through a host.
- **Golden files** (`test/golden`): dumps of the AST, without positions, and bytecode
  listings. Run the unit tests with the environment variable `PHON_UPDATE_GOLDEN=1` to
  write them again, then review the difference.
- **Benchmarks** (`bench`, program `phon_bench`): calls, loops, texts, tables, dispatch,
  arrays. They are not part of the tests. Reference timings are in `bench/BASELINE.md`.
- **Sanitizers**: the unit tests must pass with AddressSanitizer and with ThreadSanitizer.
  A change of the reference counting or of `concurrency` needs both, since each one misses
  some of the defects (§8.3).

---

## 15. Limits and Possible Work

Nothing below is needed for correctness.

- **Allocation.** The size-class heap is not connected (§8.1).
- **Dispatch loop.** Computed goto, and the elision of reference counts on borrowed
  registers, would speed up scalar code. Both are invasive in a loop that runs inside a
  C++ `try`.
- **Inline caches** are monomorphic, and calls with three arguments or more are resolved
  in full each time.
- **Stack** of fixed size: growing it would require moving the addresses held by open
  boxes and frames.
- **Cycle collector.** The threshold counts candidates, not bytes: a few large dead values
  can wait for a long time.
- **Kernels** are scalar; the compiler vectorizes them as far as it can.
- **Compiled code** is never freed during a session.
- **Line table** without compression, and constants limited to 65,536 per function,
  including the texts of a large literal table.
- **Indirect calls from C++** pass neither references nor options.
- **Errors in the middle of a loop by reference.** A `return` whose value raises an error
  caught inside the body has already put the collection back; a later error in the same
  loop keeps these changes.

---

## 16. Cross-cutting Conventions **[INVARIANT]**

1. Every representation detail (bits of a Value, layout of a Cell, encoding of an
   instruction) is accessed through inline functions of a single header.
2. `intptr_t` for all sizes and indices. 1-based indices exist only at the boundary with
   scripts, and are converted immediately.
3. Debug builds enable the assertions, including a check of each `release` on a cell whose
   count is already zero.
4. No allocation in the fast path of an opcode, except when the operation is an
   allocation.
5. Error messages start with their category in brackets: `[Index error] …`, `[Type error]
   …`. Parts of the application remove it or test it.
6. These documents describe the engine as it is: a change of behavior or of structure
   updates them, with its reason.
