# Deviations

Per architecture §16.6, any deviation from the design/architecture documents is
recorded here with rationale, for the project owner's review.

## M0 — Foundations

1. **Size-class heap lives in `base/`, not `memory/`.**
   The architecture (§8.1) discusses the per-thread heap under `memory/`, but the
   directory-layout note (§0) lists "allocator, arenas" under `base/`. The heap
   (`base/heap.hpp`) and the 64 KiB block allocator (`base/alloc.hpp`) depend only
   on layer 1 primitives and are consumed by every layer above, so they are placed
   in `base/`. `memory/` remains reserved for refcount ops, the cycle collector,
   and freeze/transfer (M1+).

2. **Custom minimal test harness instead of doctest/Catch2.**
   §0/§14 permit "doctest or Catch2 (single-header, no gtest dep)". Rather than
   vendor a large third-party header, `test/unit/test_framework.hpp` provides a
   ~150-line harness (`TEST_CASE`/`CHECK`/`REQUIRE`, an intrusive registry, and a
   runner). Zero third-party dependencies; swappable for doctest later if desired.

3. **Erase always writes a tombstone (`kDeleted`) in `FlatHashMap`.**
   Abseil reclaims a deleted slot straight to `kEmpty` when its probe group still
   contains an empty slot, sparing a rehash. That optimization is deferred (an M8
   tuning knob). Correctness does not depend on it: tombstones are reused on
   insert and cleared on rehash, so capacity stays bounded under churn (covered by
   `test_flat_hash_map`'s 50k-cycle churn test).

4. **`raw_alloc`/`aligned_alloc64` use `std::aligned_alloc` + `std::free`.**
   Correct on POSIX/glibc (the current target). Windows lacks a `free`-compatible
   `aligned_alloc`; a `_aligned_malloc`/`_aligned_free` path is a TODO for the
   Windows port. The block allocator already has an mmap/`aligned_alloc` split
   behind `PHON_HAVE_MMAP`.

5. **Low-address `mmap` hint is best-effort, not asserted.**
   `BlockAllocator` maps blocks with a low-address hint (§3.3) but does not yet
   assert the result fits in 48 bits — there are no `Cell` pointers to box in M0.
   The 48-bit assertion belongs in `value.hpp` (M1), where `make_cell` is defined.

## M1 — Values and core types

1. **String indexing is by grapheme cluster, reversing design §8.**
   Design §8 specified codepoint indexing; the project owner reversed this to
   grapheme clusters (UAX #29 "user-perceived characters") on 2026-07-04. For the
   phonetics/IPA audience a "character" is the grapheme, and this keeps behavioral
   parity with Phonometrica's String. Breadcrumbs index grapheme boundaries; a
   codepoint/byte-level API (`next_codepoint`, byte iterators, `utf8_length`)
   remains underneath. Positions in `s[i]`/`at`/`find`/`index_to_iter`/`advance`/
   `distance`/`mid`/`left`/`right`/`length` are graphemes.

2. **All M1 cells use the FOREIGN allocation path (`sys_alloc`).**
   `cell_alloc`/`cell_realloc`/`cell_free` (memory/cell_memory.cpp) allocate every
   cell via `sys_alloc` with size-class byte `SC_FOREIGN` (§11.5). Single-allocation
   growth is therefore a `sys_realloc`. The Isolate-arena path (real size classes,
   arena free lists, copy-on-grow) arrives in M4 and only that file changes.

3. **retain/release are non-atomic; the SHARED_BUFFER atomic regime is stubbed.**
   The `FLAG_SHARED_BUFFER` bit is reserved but unused in M1 (single-threaded).
   Atomic refcounting for frozen/shared buffers is wired in M7 (§8.3).

4. **Class registry is the M1 seed, not the full §6 type system.**
   `object/class.hpp` provides a flat id→Class table with finalize/clone/hash/
   equals hooks — exactly what retain/release, CoW, and hashing need. Subtype
   intervals, renumbering, epochs, metaclasses, and generic dispatch are M2.

5. **Atom table uses a single mutex, not 16 shards.**
   §5.1 specifies 16 sharded `{mutex, FlatHashMap}` interning tables; M1 uses one
   mutex + one map + one append-only name vector (single-threaded is the only
   client so far). Sharding is a concurrency optimization deferred to M7.

6. **String API is a dependency-free subset (per owner sign-off).**
   Implemented: construction, byte/codepoint/grapheme access + breadcrumbs, CoW,
   comparison/hash, append/prepend/insert/concat, clear/reserve/chop/shrink,
   replace/remove/trim, to_upper/to_lower/reverse/repeat/left/right/mid, find/
   rfind/contains/starts_with/ends_with/count, convert/to_int/to_float/to_bool/
   format, and UTF-16/UTF-32 conversion. Deferred to the milestone that supplies
   the dependency: `split`/`join` (Array<String>, M6), `replace(Regex,…)` (M5),
   positional `arg`, Qt/wxWidgets conversions, and `wstring`/`wchar_t` (Windows).
   *Update (Phonometrica-cutover pass):* `split`/`join`, `replace(Regex,…)`,
   `arg`, and the Qt conversions are now done — see "Embedding gaps for the
   Phonometrica cutover" (items 36–39); wxWidgets and `wstring` remain deferred.

7. **The script dictionary is named `Table` (design docs' "Map").** Renamed for
   source compatibility with Phonometrica, whose dictionary type is `Table`
   (`CID_TABLE`, `types/table.*`). The design docs still call it "Map"; the engine
   type is `Table`. It and **`Set` are unordered, reusing the one hash table
   (FlatHashMap).**
   The script `Map`/`Set` are a stable cell wrapping `FlatHashMap<Value,Value>` /
   `FlatHashSet<Value>` (keyed by `value_hash`/`value_equals`), with copy-on-write
   in the wrapper. This follows architecture §4 ("this single implementation backs
   … the script Map type") and drops the **insertion-ordered iteration** that
   §5.2 called for — a decision the owner made on 2026-07-04 after confirming that
   neither Phonometrica (`Table` wraps one unordered `Hashmap`; `Set` is a sorted
   `std::set`) nor calao (one cell-headed open-addressing table) provides ordered
   iteration. One hash algorithm serves both internal use (atom table, future
   dispatch memo/compiler scopes) and the script types; the cell stays put on
   growth (only the table's buffer moves), so no slot rewriting is needed (§5.0).
   `keys()`/`values()`/`to_list()` iterate in unspecified order.

## Source layout and includes

**Sources live under `phon/`, included as `<phon/subdir/file.hpp>`.** Architecture
§0 sketches an `include/phon/` (public headers) + `src/` (implementation) split.
Instead the engine follows Phonometrica's own convention: everything under a
top-level `phon/` directory with `.hpp`/`.cpp` together, included via
`#include <phon/engine/base/…>` etc. (the repo root is the include path). This makes the
eventual drop-in replacement of Phonometrica's `phon/engine/runtime/` mechanical and
keeps include style identical across the two codebases. The architecture's layer
names (`base`, `core`, `object`, `dispatch`, `memory`, `types`, `runtime`) are
preserved as `phon/<layer>/`. A public-facade split (`phon/string.hpp` →
`<phon/engine/types/string.hpp>`, as Phonometrica does) can be added at the embedding
milestone (M8).

## M2 — Type system + dispatch

1. **Two id spaces: a stable id in cells, a separate interval id for subtyping.**
   §6 uses one `id` for both the cell-header class tag and the subtype interval,
   but renumbering the interval would invalidate every existing instance's header.
   The engine splits them: `Class::id` is the stable registration index (in Cell
   headers, hard-coded in opcodes, never changes); `Class::interval_lo/hi` is the
   pre-order interval, renumbered on each class addition. `is_a` uses the interval;
   `class_of` returns the stable id. Builtins register first and sealed, so their
   intervals equal their stable ids (0..10) and never shift.

2. **Class descriptors are plain structs; class-objects are separate cells.**
   §6 shows `struct Class { Cell header; … }`. To avoid migrating every static
   builtin registration to cell allocation, `Class` stays a plain descriptor and a
   `ClassObjectCell { Cell; Class* desc; }` wraps it when a class is used as a
   Value (`class_object(C)`). Each class has a lazily-created **leaf metaclass**
   under the root metaclass `Class` (CID_CLASS); the class-object's dispatch class
   is that metaclass, which is what makes `cast(x, Float)` resolve to a
   Float-specific method. Full cell-headed `Class` can come later if needed.

3. **Ambiguity is detected at definition (Julia-style meet rule), returned not thrown.**
   `add_method` compares the new signature pairwise against existing ones (same
   arity + ref-mask). Two incomparable signatures conflict only if they *overlap*
   (comparable at every position); the overlap needs a method equal to the
   pointwise meet, else `add_method` returns `AddMethod::Ambiguous`. This follows
   §7 (definition-time detection) rather than calao's resolution-time tie-break,
   and returns a status (the script-level error surface is M5).

4. **Memo tables cover arity 1–2 with exact keys; arity 0 and ≥3 resolve fully.**
   Arity-1/2 keys pack `(class_id<<1 | ref_bit)` per position into a uint64
   losslessly. §7's "hash of the id tuple" for arity ≥3 is deferred (a hashed key
   risks collision→misdispatch); those arities re-resolve each call. Memo
   self-invalidates on `generic_epoch` (method-set change) or `type_epoch` change.

5. **Inline caches and Callable binding are deferred to later milestones.**
   The per-call-site inline cache (§7.1) needs the VM (M4) — M2 has no call sites.
   A `Method`'s `code` is an opaque `void*` in M2; binding it to a Routine /
   NativeFunction (and actually invoking) lands with the VM (M4) and the typed
   embedding API (M8). M2 resolves methods but does not call them.

## M3 — Front end

### Step 1 — Scanner

1. **Front end lives in `phon/engine/compile/`.** Architecture §0 lists the pipeline under
   `compile/`; the tree places it at `phon/engine/compile/` per the `phon/<layer>/`
   convention already adopted (see "Source layout and includes"). Files:
   `token.*`, `source.*`, `diagnostic.hpp`, `scanner.*`.

2. **Grammar follows design/design.md, not old Phonometrica.** The scanner targets
   the *new* language, so its lexeme set diverges from Phonometrica's
   `token.hpp`: added `var/const/local/global`, `is`, `cast`, `div/mod`,
   `method/field`, `spawn`, `import`, `finally`, `open`; dropped `foreach`,
   `let`, `downto`, `print` (now an ordinary function), `assert`,
   `pass`, `super`, `inherits`, `nan`, and the `%`/`~`/`|`/`@` operators
   (bitwise ops are library functions per design §12). `debug` and `option` were
   also dropped here, and were later restored on purpose — see entry 30.
   `->` is the lambda arrow.
   `break`/`continue` are kept as keywords though design §12 does not list them
   (every loop construct needs an exit; the reference AST has `LoopExitStatement`).

3. **Two string families, single-line and triple-quoted.** `"…"` / `"""…"""`
   process escapes and interpolate with `{expr}`; `'…'` / `'''…'''` are raw (no
   escapes, no interpolation) for regexes/Windows paths. The single-line forms may
   not span a physical line; the triple-quoted forms may (owner requested the
   Phonometrica-style multi-line strings on 2026-07-05, so design §12's "two string
   literal forms" is read as two *families*). A literal `{`/`}` in a double-quoted
   string is written `\{` / `\}`. Unknown escape sequences are a **hard error**
   (design principle "start strict"), unlike Phonometrica which passed them
   through verbatim.

   The `...` token (`Lexeme::Ellipsis`) lexes the variadic-parameter suffix
   (`values as Object...`, design §6/§12) and the call-site splat (`f(xs...)`).
   `..` remains unspent (design §15 defers a Range type) and is a scan error.

4. **Interpolation lexes to `InterpStart`/`InterpMid`/`InterpEnd` markers**
   (PEP-701 style) rather than desugaring into a synthetic `( "…" & (expr) & … )`
   token stream in the scanner (Phonometrica's approach). The embedded
   expressions are ordinary token runs delimited by the markers; the parser
   (step 3) assembles a dedicated `StringInterpolation` AST node, which keeps
   golden AST dumps clean and readable. Nesting (a string literal inside `{…}`) is
   supported via a per-interpolation brace-depth stack in the scanner.

5. **Newline/continuation handled in the scanner.** Insignificant newlines
   (line continuations, blank lines, leading newlines, and any newline inside
   brackets or an interpolation expression) are suppressed, so every `Newline`
   token the parser sees is a real statement separator (architecture §9.1). A line
   continues iff it ends with an operator, a comma, a colon/dot/arrow, or an
   opening bracket (design §12). `;` is also a separator.
   *2026-12-20*: the body of an anonymous function is a block of statements even
   inside brackets (`add_columns(c, names, function(m) …several lines… end)`). Only
   the parser knows where it starts and ends, so it tells the scanner
   (`enter_block`/`leave_block`): brackets and interpolations count anew inside.

6. **`Source` scans the whole UTF-8 buffer in one pass** (via `unicode::decode`),
   tracking line starts for diagnostics, rather than Phonometrica's line-by-line
   `SourceCode`/`Array<String>` model (Array is an M6 type). Errors throw
   `SyntaxError` (compiler-layer exceptions are permitted, architecture §0)
   carrying a formatted `[Syntax error] …` message plus (line, column, length).

### Step 2 — AST

1. **`unique_ptr` tree, not an arena.** Architecture §9.1 calls for a bump-allocated
   AST freed wholesale. Step 2 uses `AutoAst = std::unique_ptr<Ast>` and
   `AstList = std::vector<AutoAst>` (Phonometrica's model), which is simplest and
   correct; the AST is transient (built → lowered → discarded). The arena is a
   compiler-throughput optimization deferred to a later pass — it can be dropped in
   behind the `AutoAst`/`AstList` aliases without touching node definitions.

2. **RTTI-free node tagging.** Every node carries a `NodeKind` set at construction;
   `is<T>()`/`as<T>()` compare `kind` against `T::KIND` instead of `dynamic_cast`
   (Phonometrica's AST used `dynamic_cast`). Cheaper, and keeps the door open to
   using the AST from lower layers. The visitor still drives traversal.

3. **Grammar-faithful node set for the new language.** Distinct nodes for the
   design-doc constructs that Phonometrica lacked or spelled differently:
   `IsExpression`, `CastExpression`, `SliceExpression`, `SplatExpression`,
   `RefExpression`, `NamedArgument`, `ConditionalExpression` (the `if…then…else…end`
   *expression* of §13), `ForNumeric` vs `ForEach`, `TryStatement` with multiple
   `CatchClause`s + `finally`, `SpawnStatement`, `ImportStatement`,
   `FieldDeclaration`. `[…]` is a `ListLiteral` and `{…}` a `TableLiteral`/
   `SetLiteral` (reversed from Phonometrica, where `[]`=array, `{}`=list); there is
   no array-literal node (arrays come from library functions until M6).

4. **No multiple declaration / multiple assignment.** The new design has no
   `x, y = a, b` or multi-`var` form (the only multi-binding construct is
   `for k, v in`), so `Declaration` and `Assignment` are single-target — unlike
   Phonometrica's `Declaration`/`MultiAssignment`.

5. **Lambdas and anonymous functions share `FunctionDefinition`** (`name ==
   NO_SYMBOL`). The thin-arrow `x -> e` is parsed to an anonymous definition whose
   body is `return e`, so there is one closure node rather than a separate lambda
   node.

### Step 3 — Parser

1. **Precedence-climbing recursive descent** (`parser.{hpp,cpp}`), single-token
   lookahead (`peek()`) over the Scanner. The ladder, lowest→highest:
   `or < and < not < comparison/is < & < additive < multiplicative < unary(± ) <
   ^ (right-assoc) < postfix(call/index/field) < primary`. `&` binds below
   arithmetic and above comparison (design §12: `"t: " & n + 1` → `"t: " & (n+1)`);
   `^` is right-associative and binds tighter than unary `-` (`-2^2` = `-(2^2)`).
   `cast`, the `if…then…else…end` expression, and anonymous `function…end` are
   primaries; `cast x as T` parses its operand greedily up to `as`.

2. **`this`, `break`/`continue` validity checked at parse time.** The parser
   tracks method-nesting and loop-nesting depth and rejects `this` outside a
   method and loop control outside a loop, with the position on the offending
   keyword. (Closures lexically inside a method still see `this` — a stricter
   check needs scope resolution, deferred to M4.)

3. **Parameter-order and call-argument rules enforced in the parser** (design §6):
   required params cannot follow options; only options may follow the variadic;
   at most one variadic; a variadic is neither `ref` nor defaulted; a positional
   argument cannot follow a keyword argument. The **closed method-name set**
   (`init`/`to_string`/…) and full name-resolution are semantic checks deferred to
   lowering (M4); the parser accepts any `method` name.

4. **Interpolation → `StringInterpolation`.** The parser consumes the scanner's
   `InterpStart`/`Mid`/`End` markers, parsing an ordinary expression between each,
   and drops empty literal chunks so `"{x}"` yields a single-part node.

5. **Numeric literals parsed to values at parse time** (`from_chars` after
   stripping `_`); an out-of-range integer or malformed float is a syntax error.
   The 47-bit inline-integer range check (design §4) is left to lowering/runtime.

6. **Operator overloading** parses (`function +(a, b) …`): a function name may be
   an identifier or an overloadable operator token, interned to a Symbol by its
   spelling.

### Step 4 — AST dumper + golden corpus

1. **Structural (position-free) AST dumps.** `ast_printer.{hpp,cpp}` renders a node
   tree showing kinds/attributes but not source positions, so goldens are stable
   under reformatting; positions are locked separately by the parser's
   error-position tests. `test/golden/ast/*.phon` (one per construct family) pair
   with checked-in `*.ast`; `test_golden_ast.cpp` compares them and regenerates
   with `PHON_UPDATE_GOLDEN=1`.

2. **Reserved words are never usable as identifiers** (owner decision, 2026-07-05).
   An earlier attempt to allow keywords as names in "unambiguous" positions was
   reverted. Consequently the `print` newline option is named **`end_line`**, not
   `end` (design §12 updated: `print(values as Object..., sep as String = " ",
   end_line as String = "\n")`).

3. **`...` marks both a variadic parameter and a call-site splat** (per design
   §6/§12). `name as T...` in a definition packs the remaining positional
   arguments; `f(xs...)` at a call site splats a List into positional arguments,
   parsed to a `SplatExpression`. No deviation.

## M4 — Core VM

### Scope

M4 delivers the register bytecode pipeline (opcodes, `Proto`/chunk, disassembler,
lowering, interpreter) for: literals, arithmetic/comparison/logic, `&`/concat and
interpolation, module/local variables, assignment and compound assignment, `if`/
`elsif`/`else`, the `if…then…else` expression, `while`, `repeat`, numeric `for`
(with `step`, `break`, `continue`), functions, recursion, closures/upvalues,
anonymous functions/lambdas, direct and generic (builtin) calls with per-call-site
inline caches, list/table/set literals, integer/key/grapheme indexing, `is`, and a
small builtin library (`print`, `len`, `assert`). Deferred **within** M4 to the
milestones that own them, each rejected at compile time with a `[…]` message:
classes/fields/`this`/constructors, `cast`, `try`/`throw`/`finally`, `for … in`
(iteration protocol), `ref`/splat arguments, named call options, script-defined
default/variadic parameters, `spawn`, and `import`.

1. **Script functions are module/local bindings, not open generics (yet).** Design
   §6 makes every named function a method on a generic. In M4 a top-level
   `function f` is a **module binding** holding a Closure (`GET_MODULE` + `CALL`);
   a nested named function is a **register local**. This gives calls, recursion,
   mutual recursion (via two-pass hoisting), and closures without the registration
   journal (§11) or class-based dispatch, and avoids cross-run pollution of the
   process-global generic tables in the unit tests. Registering *script* functions
   as generic methods (so user code can overload builtins and dispatch on
   annotated types) lands in M5 with classes and the journal. Consequently `CALL_G`
   is exercised only by the **builtin** generic library (`print`, `len`, `assert`)
   and is where inline caches live.

2. **Operator/`&`/comparison/index slow paths are handled in C++, not by
   dispatching to operator generics.** The specialized opcodes (`ADD`, `LT`,
   `CONCAT`, `GET_INDEX`, …) inline the builtin numeric/string/list/table cases and
   raise a `[Type error]` otherwise. Operator overloading via `function +(a as
   Fraction, …)` (design §12) needs user classes and is an M5 concern; until then
   no operator falls back to `CALL_G`.

3. **`to_string` is a C++ function, not yet the generic.** `&`, `print`, and
   interpolation stringify through `stringify` (builtin coverage: numbers,
   bool, null, symbol, String, List, Table, Set, functions, class objects). The
   `to_string` generic with user `method to_string()` overloads arrives in M5.

4. **Switch-dispatch interpreter loop, not computed-goto.** Architecture §10.3
   specifies computed-goto threading (switch fallback for MSVC). M4 uses a portable
   `switch` for correctness-first; each opcode body is still a self-contained unit,
   so the computed-goto conversion (and the copy-and-patch JIT door it keeps open)
   is a mechanical M8 performance change.

5. **Manual register refcounting is naïve (no elision).** Every register write
   releases the previous occupant and retains the new value; call frames release
   their registers on return (nulling as they go, so the overlapping caller/callee
   register windows never double-release). Design §3.1's refcount elision on
   borrowed locals is an M8 optimization. Verified leak-clean under ASan/UBSan.

6. **Fixed 64K-slot register stack, no growth.** Architecture §10.2 calls for a
   geometrically grown stack with base fixup. M4 pre-allocates 64K `Value`s and
   raises `[Runtime error] stack overflow` past it; growth + base fixup is deferred
   (rare in practice; fib/loop benchmarks fit easily).

7. **Inline caches are isolate-local, keyed by Proto pointer.** Per architecture
   §10.4 chunks stay immutable and shareable; the IC table lives in the `Isolate`
   (`ics` vector + a Proto→ic-base map assigned on first execution). Monomorphic in
   M4 (one cached arg-class tuple + resolved Callable, guarded by type/generic
   epochs); polymorphic (2–4 way) ICs are an M8 tuning knob.

8. **Line table is one entry per instruction, not run-length encoded.**
   Architecture §9.3 specifies an RLE debug line table; M4 stores a parallel
   `Vector<uint32_t>` of source lines (simplest; used for error positions). RLE
   compaction is deferred with the M5 backtrace work.

9. **Proto tree owned by `unique_ptr`, borrowed by closures.** A `Proto` owns its
   nested prototypes as `Vector<unique_ptr<Proto>> children`, and `CompiledModule`
   owns the module Proto as a `unique_ptr` (singular ownership of non-Cell objects
   uses `unique_ptr` per architecture §0). A `ClosureCell` holds a non-owning
   `Proto*` borrow; for M4 (a module runs to completion under one `do_string`) the
   tree outlives every closure. Refcounted or interned Protos (needed once closures
   can be stored across module reloads) are a later concern. The Isolate register
   stack is a `unique_ptr<Value[]>` and `do_string` owns the module closure via a
   `Handle<ClosureCell>` (RAII) — no owned pointer is held raw.

10. **Numeric `for` loop variable is one shared register across iterations.** A
    closure created inside the loop that captures the loop variable sees its final
    value (Lua ≤5.3 / JS `var` semantics), because M4 does not emit a per-iteration
    `CLOSE`. Per-iteration fresh bindings can be added compatibly if wanted.

11. **`div`/`mod` require Integer operands; `^` and `/` yield Float.** `div`/`mod`
    raise `[Type error]` on non-integers in M4 (float floor-div/`fmod` can be added
    later). `^` always produces a Float (`2 ^ 10 == 1024.0`); `/` always produces a
    Float per design §4. Integer `+ - *` overflow raises `[Math error] integer
    overflow` (design §4) via `__builtin_*_overflow`.

12. **Files placed under `phon/engine/vm/` and `phon/engine/compile/`.** New: `phon/engine/vm/`
    (`opcode`, `proto`, `function`, `isolate`, `interpreter`) and
    `phon/engine/compile/{lower,disassembler}`, plus the `phon/engine/runtime/runtime.*` façade
    (`Runtime`, `do_string`, `init_runtime`, builtins) standing in for the full
    `Runtime` (M8). The per-thread heap/arena allocation path (architecture §8.1) is
    still the M1 FOREIGN `sys_alloc` path; the Isolate-arena switch is orthogonal
    and unchanged by M4.

13. **`Runtime` is a persistent session; only the REPL/console surface is
    implemented.** Mirroring Phonometrica's old API, `Runtime` is a long-lived
    object owning one Isolate (§10.1) and a persistent `ModuleNamespace`; `do_string`
    compiles each chunk against that namespace (new bindings append slots, existing
    indices never move — design §11) and runs it on the session's Isolate, so
    module-level state persists across calls. This is the **REPL/console surface**
    (design §11). The other two surfaces are deferred: the editor's "run script"
    (fresh module instance per run) and the **registration journal** (retract a
    prior run's methods/classes/globals on reload). Consequently the compiled-chunk
    history grows unbounded within a session — every chunk's Proto tree is retained
    so closures stored in module slots keep a valid Proto; unloading it is the
    journal's job (M5+). The interactive leniencies (auto-declare on bare
    assignment, redeclaration-rebinds, bare-expression-prints) are not gated by mode
    yet: bare expressions always yield their value (used as the chunk result), and
    redeclaring a top-level `var` rebinds its slot rather than erroring. The free
    `do_string(src)` runs one-shot in a throwaway session; `Isolate` globals
    (`global var`) and `add_global` (embedder injection) arrive in M5/M8.

## M5 — Objects and errors

### Step 1 — Named functions become generic methods (function→generic migration)

This completes M4 deviation #1: a top-level `function` is now a method on a generic
(design §6), not a module binding. It reverses that deviation's interim model and
required a minimal registration journal (design §11), so the mechanism choices are
recorded here.

1. **A new `DEFMETHOD A Bx` opcode registers a closure as a generic method at load
   time.** Registration is a *runtime* effect (the closure only exists once `CLOSURE`
   runs), so pass 2a of the top level emits `CLOSURE` + `DEFMETHOD` instead of
   `CLOSURE` + `SETMODULE`. `Bx` indexes a per-`Proto` `method_defs` table
   (`{Symbol name, class-id signature, ref_mask}`); the interpreter rebuilds the
   `Class*` signature from stable ids and calls `add_method`. Signatures come from
   parameter annotations resolved to builtin classes (or `Object` when unannotated);
   `ref_mask` is 0 until `ref` parameters land (iteration/ref step). An ambiguous
   definition raises `[Type error] ambiguous definition of '…'` at load.

2. **The registration journal lives on the `Isolate` and retracts on teardown.**
   Because the generic registry is process-global, script methods would otherwise
   leak across independent runs (the exact pollution M4 #1 avoided). `DEFMETHOD`
   records each `{generic, sig, ref_mask, closure}` in an `Isolate` journal and takes
   the closure's +1; `~Isolate` (and an exposed `retract_journal()` for the editor
   reload surface) removes the methods and releases the closures, restoring the
   global generics to their builtin-only baseline. Since every `do_string` runs on a
   fresh `Runtime`/`Isolate` destroyed on return, unit-test isolation is preserved.
   Full per-run journaling of classes and globals (and the editor "fresh module per
   run" surface) is still deferred.

3. **`local function` stays a module-private binding, not a generic method.** A
   private method on a shared generic is not a coherent concept (design §11), so only
   non-`local` top-level functions migrate; `local function` keeps the M4
   `CLOSURE` + `SETMODULE` module-slot form. Nested named functions remain register
   locals and anonymous functions remain register closures — unchanged.

4. **An emptied non-builtin generic resolves as undefined.** Rather than erase
   generics from the global registry on retraction (which would dangle journal
   pointers), name resolution treats a generic with zero methods as not-a-name, so a
   retracted function reads as undeclared again on a later compile. Builtin generics
   always retain their natively-registered methods, so they are never emptied.

5. **`remove_method` uses swap-and-pop.** Method order does not affect resolution
   (most-specific is found by pairwise comparison), so retraction erases via
   `erase_unordered` and recomputes the generic's `min/max_arity`.

6. **A bare named-function reference is still not a first-class value.** `var g = f`
   where `f` is a generic errors `"…cannot be used as a value yet (M8)"` — the
   pre-existing policy for builtin generics, now covering script functions too.
   Functions-as-values are an M8 concern.

### Step 2 — User-defined classes and fields (checkpoint 1b)

Implements `class`/`ref class`, `field`s, instances, `this`, constructors, class
`method`s (as generic methods), and `cast`. Instance layout follows architecture
§5.6 (`Cell | Value[]`, `object/instance.*`); a `class` is a value type with
copy-on-write, a `ref class` has identity.

1. **A class is a module binding holding its class object; registration is a
   runtime `DEFCLASS`.** Pass 1 reserves a module slot for each top-level class and
   records it (with its method names) so forward references resolve; a class pass
   emits `DEFCLASS` (calls `add_user_class`, builds the field layout) then
   `SETMODULE`. User classes are therefore **module-scoped**, resolved through the
   namespace, never through `class_by_name` — which is now restricted to builtins.
   This keeps a stale user class in the process-global registry from being matched
   by name in a later run (test isolation), at the cost of the registry
   accumulating dead descriptors (class retraction/dead-marking, design §11, is
   deferred; user classes are not journaled yet).

2. **A type annotation is a `TypeRef`, resolved at load.** A builtin/`Object` is a
   `Concrete` stable id; a user class is a `ModuleSlot` reference resolved from the
   class object at `DEFCLASS`/`DEFMETHOD` time (a class's own id is only assigned at
   load). `MethodDef` signatures use `TypeRef`, so `function speak(d as Dog)` and
   `method init(this as Fraction)` both dispatch on user classes. Cross-module
   (imported) class types and forward references to a class declared **after** its
   use are deferred (declaration order is required for base/field/param class refs).

3. **Construction avoids `ref` via a return-`this` constructor.** `Foo(args)` lowers
   to `NEW` (a fresh, uniquely-owned instance placed directly in `init`'s `this`
   slot) then `CALLG init(this, args…)`; `init` mutates the unique instance in place
   and **implicitly returns `this`**, which is the construction result. So `this` is
   an ordinary by-value first parameter (register 0), not a second-class reference —
   general `ref` parameters and `this`-writeback for *mutating* methods on an
   existing shared instance (e.g. a user `set_item`) are deferred to the ref/
   iteration stage. Top-level `obj.field = v` still gets full value semantics:
   `SETFIELD` detaches a shared value-class instance (CoW) and the object is written
   back to its binding, mirroring index assignment.

4. **Field defaults are applied at construction, for the whole layout, before
   `init`.** `Foo(args)` lowers to `NEW` + `emit_full_defaults(Foo)` (walking the
   base→derived chain, emitting `this.<field> = <default>` for every field with an
   initializer) + `CALLG init`. Decoupling defaults from `init` makes **inherited
   defaults** and **constructor inheritance** both work: a subclass with no `init`
   dispatches an applicable base `init` (`this as Base` matches a subclass instance,
   design §6), yet the subclass's own fields are still defaulted. A synthesized
   `init()` is emitted only when the class writes none, so defining any `init`
   removes the implicit no-arg constructor. An uninitialized field is `null` (owner
   decision; superseded for the basic types, see "Initial values of typed fields"). Defaults are arbitrary runtime expressions
   evaluated at the construction site's scope; they may not reference `this` or
   other fields. Defaults for an **imported** base are still deferred with imports.

5. **`&`/`print`/interpolation dispatch a user `to_string` (M4 #3 follow-up done).**
   The interpreter loop was refactored into a re-entrant `run(iso)` (unwinds to the
   frame depth it started at) plus a `vm_call` seam that places a nested frame above
   the caller's registers and runs a closure to completion — the general C++→script
   callback path. `stringify_dispatch` uses it: for a user-class instance with a
   **script** `to_string` method it invokes that method; a builtin `to_string`
   native forwards back to `stringify` (so it is deliberately skipped to avoid
   recursion). A builtin `to_string(Object)` generic makes explicit `to_string(x)`
   work for every value.

6. **`cast x as T` lowers to the `cast(x, T)` generic (design §7).** The builtin
   `cast` is a checked, identity-preserving downcast (`value_is_a` → `x`, else a
   `[Type error]`); type-specific conversions (e.g. Integer→Float, `String(x)`) are
   library overloads added later. Construction of a **builtin** class as a
   conversion (`Float(x)`) is not handled here.

7. **`this` in a nested closure resolves as an upvalue.** `this` is a hidden
   `const` local at register 0 named by the reserved `this` keyword, so a closure
   lexically inside a method captures it as an upvalue automatically — closing the
   M3-parser gap that deferred this to scope resolution.

### Step 3 — Field accessors `get`/`set` (checkpoint 1c)

Implements the design's "Field accessors": a `field` may carry `get` and/or `set`
blocks that intercept reads and writes.

1. **`get`/`set` are contextual keywords.** They are lexed as ordinary identifiers;
   the parser recognizes them only at the head of an accessor block inside a field
   body (`parse_field` uses one-token lookahead over the newline), so `get`/`set`
   remain usable as names elsewhere. An accessor body is parsed with the method-depth
   bumped so `this` is valid inside it. `FieldDeclaration` gains `getter`/`setter`
   bodies + the setter's parameter.

2. **Accessors are closures stored in the field descriptor.** `compile_accessor`
   compiles each `get`/`set` body to a module child proto (getter: `(this)`; setter:
   `(this, v)`); `FieldDef` records their indices, and `DEFCLASS` builds the closures
   (`make_closure`, kept alive for the Isolate's lifetime via `keep_alive`) into the
   `FieldInfo`. Inheritance is automatic — `add_user_class` copies base `FieldInfo`s,
   accessor cells included.

3. **`GETFIELD`/`SETFIELD` route; `GETFIELDRAW`/`SETFIELDRAW` reach the slot.** A read
   with a getter invokes it via the re-entrant `vm_call`; a write with a setter
   invokes it. A write to a getter-only field is a `[Name error] … is read-only`. The
   **recursion-safety rule** — inside a field's own accessor, `this.<that field>` is
   the raw slot — is implemented by the lowerer emitting the RAW opcodes when the
   accessed field matches the accessor being compiled (`m_accessor_field`).

4. **A setter returns `this`.** Because a value-class receiver passed to the setter
   is refcount-bumped (so its `this.<backing> = …` write copy-on-write **detaches**),
   the setter implicitly returns the (possibly detached) instance, and `SETFIELD`
   writes that back to `R[A]` for the caller's binding write-back — mirroring the
   return-`this` constructor. One clone per setter call on a value class is accepted
   (optimizable once `this` can be a true reference).

5. **Uncaught errors now release the live register stack** (`Isolate::unwind_on_error`,
   called from `do_string`'s catch): a minimal stand-in for arch §10.5 handler-stack
   unwinding, so an aborted run (e.g. a read-only write) leaks no cells. Full
   `try`/`catch`/`finally` unwinding arrives with M5 errors (Stage 2).

### Step 4 — Private fields (`local field`)

A `local field` (owner request) is private: reachable only through `this`, and
**protected-style** — a subclass's methods reach an inherited private field through
`this`, but no external `obj.field` can (design "Private fields").

1. **Enforcement is a runtime check bypassed by the raw opcodes.** `FieldInfo` gains
   `is_private`; `GETFIELD`/`SETFIELD` raise `[Name error] … is private` on a private
   field. `this.<private field>` compiles to `GETFIELDRAW`/`SETFIELDRAW` (which skip
   both the accessor and the privacy check), so in-class access just works — reusing
   the raw path already built for the accessor recursion rule. The lowerer chooses
   the raw path when the object is literally `this` and the field name is in the
   class's private set (its own `local field`s plus, protected-style, those of its
   in-module base chain, gathered into `m_local_fields` per class).

2. **Field defaults now use `SETFIELDRAW`.** Construction runs outside the class, so
   a private field's default would otherwise trip the privacy check; the raw store
   also correctly bypasses any setter during default initialization.

3. **A `local field` may not declare accessors** (parse error) — private storage
   behind public accessors is incoherent (matches the design). `local` applies only
   to `field` in a class body (not `method`).

## M5 — Errors (Stage 2)

Implements the `Error` hierarchy, `throw`, and `try`/`catch`/`finally` (design §12,
architecture §10.5).

1. **`Error` is a builtin value class with a `message` field (`CID_ERROR`).** It goes
   through the ordinary instance machinery (`make_instance`, field layout, instance
   hooks), so user error types are plain subclasses (`class IOError is Error`) that
   inherit the `message` field and a native `init(this as Error, message)` — giving
   `IOError("…")` construction by constructor inheritance. `Error` and its subtree are
   the only builtin classes `NEW` will construct. Builtin errors raised by opcodes and
   natives (`iso.raise`) now create an `Error` instance via `make_error`, so every
   `[Type error]`/`[Math error]`/… is a catchable `Error` (category-specific builtin
   subclasses — `TypeError`, `ValueError`, … — are a later refinement; for now all
   builtin errors are the base `Error`).

2. **`is_instance` keys on the instance finalizer, not `CLASS_BUILTIN`.** Because
   `Error` is a builtin *and* field-bearing, "does this cell have fields?" is decided
   by `class->finalize == instance_finalize` (set by `add_user_class` and Error's
   registration), which the field opcodes and stringify use.

3. **A per-`Isolate` handler stack drives unwinding.** `PUSHTRY A sBx` records
   `{frame_depth, base, catch-dispatch ip, err_reg A}`; `POPTRY` drops it on normal
   completion; `THROW A` (and every `iso.raise`) throws the C++ `RuntimeError` carrying
   the `Error` value. The interpreter loop runs inside a retry `try`/`catch`: a caught
   `RuntimeError` whose innermost handler belongs to this run unwinds the frames above
   the try (releasing their registers, closing upvalues), binds the error into
   `err_reg`, and resumes at the catch dispatch; otherwise it propagates (to an outer
   run or `do_string`). This unifies opcode raises, native raises, and re-entrant
   `vm_call` errors on one mechanism.

4. **`try` lowering uses a single shared `finally` and a `pending` register.** The body
   is bracketed by `PUSHTRY`/`POPTRY`; the catch dispatch tests each clause with `IS`
   (same interval check as `is`), binds the catch variable, and on no match sets
   `pending = error`. All paths fall into one `finally` block, after which a non-null
   `pending` is re-`THROW`n. Catch clauses are tried in order; a bare `catch` / `catch
   e` (no type) matches anything. `throw` of a non-`Error` is a `[Type error]`.
   When there is a `finally`, a second handler covers the clauses and stores the error that one of them raises in
   `pending` (2026-12-22): the `finally` was skipped in this case.
   Re-raising a caught error is just `throw e` — the design doc's `rethrow(e)` function
   was dropped (owner decision): control flow dressed as a function is a wart, and it
   was redundant with `throw e` (backtraces are captured once at first raise and
   preserved across re-throw, so `throw e` re-raises with the original origin). A bare
   `rethrow` keyword could be added compatibly if a reset-vs-preserve distinction is
   ever needed.

5. **`return`/`break`/`continue` inside a `try` run the enclosing `finally`s
   (finally-inlining).** The lowerer keeps a stack of enclosing `try`s (finally body
   + whether the handler is still live); an early exit emits, innermost-first, a
   `POPTRY` for each still-active handler and a copy of each `finally` block, then the
   `RET`/`JMP`. `return` unwinds to the function's try-depth; `break`/`continue` to the
   enclosing loop's. A `return` value is evaluated before the `finally`s run (Java
   order). `RET` also defensively discards any handlers left by the returning frame.
   Written in a `finally` block, they cannot leave it (2026-12-29): see "External audit of
   the engine", entry 2.

6. **Errors carry a backtrace, captured once at first raise** (`Error` gains a
   `trace` field at slot 1). `iso.raise` and the `THROW` opcode call
   `capture_error_trace`, which fills `trace` only if empty — so re-raising with
   `throw e` **preserves the original origin** (this is why no separate `rethrow` is
   needed). `Isolate::backtrace` walks the frame vector, using each caller frame's
   `ret_ip` against its line table to render `  at <fn> (line N)` per frame
   (`<module>` for the top level). `e.trace` is a plain (public) `String` field.

7. **`RuntimeError` carries the thrown `Error` value** alongside `message`/`line`.
   An uncaught error reaching `do_string` releases the live register stack
   (`unwind_on_error`, which also clears the handler stack) and the error value, then
   re-throws with `message`/`line` for the embedder.

## M5 — Iteration (Stage 3a: for … in over builtin collections)

Implements `for [k,] v in coll` for List, Table, and Set via the fast path
(architecture §10.3 / design §12): iteration state lives in hidden loop registers,
so there is no iterator object and no per-step dispatch.

1. **Two opcodes, `ITER_INIT A` and `ITER_NEXT A B C`.** `ITER_INIT` normalizes the
   collection in R[A] to an index-walkable form — a List stays put, a Set is
   materialized to a List (one allocation at loop entry), a Table keeps its cell and
   stashes its key List in R[A+2] — and zeroes the cursor R[A+1]. `ITER_NEXT` writes
   the value to R[A+3] and, when `C == 2`, the key/index to R[A+4], advancing the
   cursor; R[B] receives whether the sequence is exhausted. The lowerer follows it
   with `JMPT R[B] -> exit`. The loop variables are ordinary locals pinned to A+3/A+4
   so the opcode writes them directly. `break`→loop exit, `continue`→the `ITER_NEXT`.

2. **Pair form.** `for i, v in list` binds the 1-based index and the element;
   `for k, v in table` binds key and value (unspecified order — Table/Set are
   unordered, DEVIATIONS M1 #7). Single-var `for x in …` binds the element/member.

3. **Deferred to Stage 3b (with `ref`):** `for ref x in …` (by-reference iteration,
   rejected today), String (grapheme) iteration, and user-class iteration via the
   `iterate`/`next` generic protocol (`method iterate()` delegating to a builtin
   iterator). Mutating the collection mid-iteration is unspecified (a Set/Table
   iterates a snapshot; a List walks live by index).

## M5 — References (`ref` parameters, design §7)

> **Superseded** by "First-class references" (below). The second-class,
> register-pointer implementation described in this section was fully reversed:
> ref-ness is now uniform per generic (not a dispatch dimension), call-site `ref` is
> gone, and a reference is a heap box rather than a tagged register pointer. This
> section is kept for history.

Second-class references: `ref` at both the parameter and the call site, implemented
as a tagged pointer to a caller register slot (the REF value already in `value.hpp`).

1. **Three opcodes.** `MAKEREF A B` (R[A] = reference to register B, at the call
   site), `DEREF A B` (read through a reference; identity if R[B] is not a ref), and
   `SETREF A B` (`*R[A] = R[B]`, write through). A `ref` parameter's register holds a
   REF; the lowerer flags such locals (`Local::is_ref`) and routes every use: reads
   emit `DEREF` (and `expr_any` no longer borrows a ref local's register), plain and
   compound assignment emit `SETREF`, and `x[i] = v` / `x.field = v` deref to a temp,
   mutate (with copy-on-write detach for a value type), then `SETREF` the possibly
   detached object back through the ref (write-back mode `wb == 3`, alongside the
   existing module/upvalue write-backs).

2. **Dispatch keys on ref-ness.** A method's `ref_mask` is built from its parameters'
   `by_ref` flags (the implicit `this` is never `ref`), so `f(ref x)` and `f(x)` are
   distinct methods and a `ref` argument selects the `ref` overload. `CALLG` sends any
   call carrying a `ref` argument down the full-resolve path (the inline cache reads
   argument classes directly and would misread a REF).

3. **Value-class mutation through `ref` works now.** Mutating an element or field of a
   value-type variable passed by `ref` detaches an alias correctly (CoW), so a helper
   can mutate a caller's `List`/instance. This covers much of the Stage-1 "value-class
   method mutation" gap for the *explicit-`ref`* case; making a method's implicit
   `this` a reference (so a mutating `method` needs no `ref class`) is still a
   follow-up.

4. **Scope: `ref` names a local variable.** `ref` of a module or upvalue variable is
   rejected (a clear `[Compile error]`); it needs the load-temp + post-call write-back
   dance and is deferred. Second-class discipline (no storing/returning/capturing a
   ref) is by construction — `ref` is only accepted as a call argument — but is not
   yet fully enforced against pathological cases (e.g. capturing a ref local in a
   nested closure); documented as a follow-up. `for ref x in …` (by-reference
   iteration) and the user `iterate`/`next` protocol remain in Stage 3b.

## First-class references (design/references.md)

Replaces the M5 second-class references above. A reference is now a heap-allocated,
refcounted **box** that transparently stands in for its value (PHP 7+ `zend_reference`
/ Phonometrica `Alias`). The box **is** the `UpvalueCell` (an upvalue is a reference to
a captured variable), so it is cycle-collected by the existing Bacon–Rajan machinery
with no collector changes.

1. **Uniform ref-ness; not a dispatch dimension.** `ref_mask` moved from `Method` to
   `GenericFunction`; `add_method` rejects an overload whose mask disagrees
   (`AddMethod::RefMaskConflict`). Ref-ness is removed from the dispatch/memo keys and
   the `CALLG` inline-cache path; a reference argument dispatches on its referent's
   type. `ref` on a reference-class parameter is rejected at DEFMETHOD.

2. **No call-site `ref`.** The parser rejects `ref` at a call site; promotion is driven
   by the callee's signature. A compile-time `name → ref_mask` map (`compile/lower.cpp`)
   supplies the mask for a named generic; no forward-declaration rule is imposed (the
   existing two-pass hoisting already exposes it). Non-lvalue → a `ref` position is a
   compile error for a direct call.

3. **The box and `DEREF`.** `Value` tag `110` (`SIG_REFERENCE`, `core/value.hpp`) points
   at a box Cell; tag `101` (register-pointer ref) is retired. `deref` (single-branch,
   `core/reference.hpp`) reads through a reference from any layer. `MAKEREF` now promotes
   a local to an **open** box via `find_or_make_open_upvalue` (the caller's register stays
   the source of truth while its frame lives, so the defining function needs no deref of
   its own locals); `DEREF`/`SETREF` go through the box. All `retain_value`/`release_value`
   helpers were unified onto `Value::owns_cell()`/`cell_ptr()` (CELL *or* REFERENCE).

4. **Argument promotion (§6).** Direct calls promote lvalue args at compile-time-known
   `ref` positions (`MAKEREF` for a plain local, `MOVE` to forward an existing reference).
   Indirect calls (a callable held in a variable) consult the callee's `ref_mask` at
   runtime: `Proto::ref_mask` + `callable_ref_mask()`; opcodes `MAYBEPROMOTE` (lvalue) and
   `MAYBEBOX` (non-lvalue → a closed box with no write-back, `make_reference_box`).

5. **Container-element and field references (§7, CoW × ref).** `f(xs[i])` / `f(o.field)`
   promote the slot to a **closed** box stored in place (opcodes `PROMOTEINDEX` /
   `PROMOTEFIELD`), detaching a shared value-semantic container first so aliases keep the
   plain value. Reads deref (`GETINDEX`/`GETFIELD`); writes to a reference slot go through
   the box without detaching; clone shares the box, and trace/finalize account for it via
   `owns_cell`. `value_hash`/`value_equals` deref. **Scope:** List elements and instance
   fields; Table/Set/String element references raise a clear runtime error.

6. **Auto-collapse (§2).** Reading a stored reference (`deref_collapse` at
   `GETINDEX`/`GETFIELD`) whose closed box has no other referrer moves the value back out
   and drops the box, so a temporary borrow does not leave an element permanently boxed.

7. **By-reference iteration (§12).** `for ref v in xs` (and `for i, ref v in xs`) binds
   the value variable to each List element's storage — the loop-body analogue of a `ref`
   parameter. Opcodes `ITER_INITREF` (makes the List uniquely owned) / `ITER_NEXTREF`
   (boxes the current element, binds the value slot to it, index by value); the collection
   is written back to its binding after the loop, so a copy taken before the loop detaches.
   The `List` C++ accessors (`get`/`pop`) deref so by-value readers never see a box. Scope:
   List and Table collections bound to a variable (Table iterates a snapshot of its keys).

8. **References to any variable kind.** Beyond a local, a `ref` argument may now name an
   **upvalue** (an upvalue *is* a box, so `PROMOTEUPVAL` just references it) or a **module
   (global) variable** (`PROMOTEMODULE` boxes the slot in place; `GETMODULE` derefs and
   auto-collapses, `SETMODULE` writes through). Table **value** references (`f(t[k])`,
   `PROMOTEINDEX` Table branch) join List elements; a Table **key** is never referenceable
   (owner invariant), so only its value is boxed. `Table::get`/`List::get`/`pop` deref.

Follow-ups: Set and String element references (a set member / grapheme substring is not a
mutable slot — kept as a clear error); element/field references through an *indirect* call
(they currently box-without-write-back); the subtle CoW-×-reference corner where a reference
element is written through a still-shared container.

## M5 — Cycle collector (architecture §8.2)

The backup Bacon–Rajan synchronous collector (Bacon & Rajan 2001; Jones/Hosking/Moss,
_The GC Handbook_ p. 66 ff.), ported from Phonometrica's Recycler and adapted to the
new Cell header. Reference counting reclaims everything except cycles of otherwise-dead
objects; this reclaims those. Files: `phon/engine/core/cycle_collector.{hpp,cpp}`.

1. **The GC color lives in the Cell header, narrowing the refcount to 26 bits.**
   §3.2 sketched `rc_bits` as a 29-bit refcount + BUFFERED/FROZEN/SHARED_BUFFER and
   mentioned only the BUFFERED bit for the collector; but Bacon–Rajan needs a per-object
   color. `rc_bits` is now refcount (bits 0–25, 26 bits ≈ 67M, still saturating), a
   3-bit **color** field (bits 26–28), then BUFFERED/FROZEN/SHARED_BUFFER (bits 29–31).
   Colors: GREEN (acyclic), BLACK (assumed live), GRAY/WHITE/PURPLE (the collector's
   working states). The color is fixed at allocation from the class: acyclic classes are
   born GREEN, potentially-cyclic ones BLACK. `set_refcount`/`set_gc_color`/`set_buffered`
   edit their subfields without disturbing the others.

2. **`release` gained two collector seams (declared in cell.hpp, defined in
   cycle_collector.cpp).** A decremented-but-still-live non-GREEN cell that is not yet
   buffered calls `cc_possible_root` (Bacon–Rajan PossibleRoot: paint PURPLE, push onto
   the candidate buffer). GREEN cells and already-buffered ones skip this via a cheap
   inline color/flag test, preserving the acyclic fast path. When the *last* reference to
   a **buffered** cell drops, `release` cannot free it synchronously (its slot in the
   candidate vector would dangle), so `cc_collect_deferred` parks it (refcount 0, BLACK)
   for the next MarkRoots to dispose — the vector analogue of Phonometrica's O(1)
   intrusive-list removal in `~Collectable`.

3. **The candidate set is a `Vector<Cell*>` (architecture §8.2), not the intrusive
   doubly-linked list Phonometrica used** — the 8-byte Cell has no room for prev/next
   pointers. `collect()` therefore snapshots the roots (`std::move`) and processes the
   snapshot, so fresh candidates buffered by finalizers during the pass accumulate
   cleanly for the next one. Deferred (parked) frees run last, after CollectWhite, so a
   finalizer's releases cannot disturb the trial-deletion phases.

4. **Per-class `trace` and `gc_free` hooks (class.hpp).** `trace(self, visit)` enumerates
   a cell's contained *cell* children (immediates skipped); wired for List, Table, Set,
   user instances (incl. Error subclasses), Closure (its upvalues), and Upvalue (its
   closed value — an *open* upvalue points at a live stack slot and enumerates nothing).
   `gc_free(self)` frees a white cell's *auxiliary* buffer (Table/Set's hash storage)
   **without** releasing its entries; it is null for inline-payload types (List,
   instances, closures). CollectWhite frees via `gc_free`+`cell_free`, bypassing the
   finalizer, because the child edges were already balanced by trial deletion.

5. **Acyclic (GREEN) children stay out of the cycle machinery; CollectWhite releases
   them normally.** The `trace` hooks enumerate *all* cell children, including acyclic
   ones (a List's String elements). The collector's MarkGray/ScanBlack skip GREEN
   children (never trial-adjusting their refcount or recoloring them), and CollectWhite
   releases a GREEN child through the ordinary `release` path — so an acyclic object whose
   only referrer was a garbage cycle is reclaimed **through its finalizer** (correct for a
   future `File` etc.), not silently `cell_free`d. This is stricter than a naïve port,
   which would have flipped Strings' color to BLACK and skipped their finalizer.

6. **Collection triggers: loop back-edges, a `collect_garbage()` builtin, and Isolate
   teardown.** The interpreter services the collector at loop back-edges (a backward
   `JMP`), threshold-gated (`collect_if_needed`, default 1024 candidates) — the §9.4
   safepoint where all live values sit in counted registers. `collect_garbage()` forces a
   pass (for scripts/tests). The Isolate destructor releases its roots (journal, kept
   cells, register stack, then module slots) and runs `collect_until_stable()` so a run's
   cyclic garbage is reclaimed before teardown (verified leak-clean under ASan). Byte-based
   thresholds (§8.2/§9.4) are deferred; the safepoint at function calls was added later (see "Debugger").

7. **The current collector is a process-global, save/restored around a run** (mirroring
   the process-global current Isolate). `do_string` and the Isolate destructor set/restore
   it so releases feed the running Isolate's collector even when several Runtimes coexist;
   the real `thread_local` wiring lands with concurrency (M7).

8. **Deferred / limitations.** MarkGray/Scan/CollectWhite recurse over the object graph
   (as in Phonometrica), so a pathologically deep graph can overflow the C++ stack — an
   explicit work-stack is a later hardening. Byte-count collection thresholds,
   incremental/concurrent collection, and the freeze/transfer
   interplay (§8.3) are all future work.

## M6 — Variadic/default/named parameters, splat & named args, slices (design §6/§9)

Signature segments (design §6) are, in order: fixed positional parameters, one optional
trailing vararg (`name as T...`), then keyword-only options (`name as T = default`). The
parser already produced every M6 node; lowering, the Proto/dispatch structures, the calling
convention, and the List/String runtime were extended to execute them.

1. **Owner decisions (recorded 2026-07-07).**
   - **List slice assignment** (`a[i:j] = rhs`): an equal-length List rhs replaces the
     selected positions element-wise; any other rhs is a **scalar broadcast** filling every
     selected position (`a[i:j] = 0`). A length-mismatched List rhs is an `[Index error]`.
   - **String slices** are read-only substrings (grapheme-based, inclusive, negatives,
     `step`); assigning to a String slice is a `[Type error]` (a grapheme is not a mutable
     slot).
   - **Multi-dimensional indexing** (`m[:, 3]`) stays deferred — it belongs to `Array`,
     which does not exist yet; `a[i, j]` errors with "arrives with Array".

2. **Calling convention.** `CALL`/`CALLG` gained operand `C` = the number of keyword
   arguments; keyword args are staged after the positional args as `(Symbol, value)` pairs.
   Frame setup is centralised in `setup_callee_frame` (`vm/interpreter.cpp`), shared by the
   inline `invoke` path and the re-entrant `vm_call`: it validates arity, packs a trailing
   vararg into a List, binds keyword options by name (snapshotting the pairs first, since the
   option slots overlap the staged-pair region), and nulls the remaining locals. `vm_call`'s
   old `argc == num_params` assertion is gone (a user variadic reached re-entrantly no longer
   trips it).

3. **The missing sentinel.** An unsupplied option is marked with a new immediate,
   `Value::make_missing()` (`IMM_MISSING`, `core/value.hpp`) — never user-observable, and an
   immediate so refcount ops treat it like null. The callee's prologue tests each option slot
   with the new `JMPSET` opcode ("jump if the slot is *not* missing") and evaluates the
   default otherwise. Option defaults are emitted in declaration order, so a later default may
   reference an earlier parameter or option (`function span(lo, hi = lo)`).

4. **Options are keyword-only and do not dispatch.** A method's dispatch signature is its
   fixed params plus (if present) the vararg element type; options are excluded. So an option
   can never be filled positionally — `box(3, 2)` where `h` is an option is a
   dispatch error, not `h = 2`. An unknown keyword at a call is an `[Argument error]`. Natives have no
   keyword options: since 1.0, keyword arguments to a native are collected into one trailing
   options `Table` (name → value), restoring the old engine's sugar — `CALLG` resolves the
   positional arguments first, keeps the keyword binding when that reaches a script function,
   and otherwise packs the Table (`pack_keyword_table`, `vm/interpreter.cpp`) and dispatches
   again with it; a native reached directly (`CALL`) gets the Table too. When no method takes
   the Table, the error is "does not accept keyword options".

5. **Variadic dispatch (design §6).** `Method`/`Proto` gained `is_vararg`; the vararg element
   type is the last signature entry. Applicability: `argc ≥ fixed` and every trailing argument
   subtypes the element type. Specificity is **type-primary** — pointwise subtyping decides
   first, and only when the effective types are identical does the design's kind tiebreak
   apply (a fixed method beats a variadic; among variadics more fixed params win, then the
   element type). This matches the design for every case it names and makes a principled
   choice for the type-differing case. Definition-time ambiguity detection was generalised to
   compare methods at a representative arity (the larger fixed count, +1 when both are
   variadic so element types are compared). The arity-8 dispatch cap was lifted (a variadic
   call can pass any number of arguments).

   *Known limitation:* two zero-fixed variadics with **incomparable** element types
   (`f(xs as Int...)` vs `f(ys as String...)`) collide only at `argc == 0` (the empty call),
   which the definition-time check does not flag; such an empty call resolves deterministically
   rather than raising an ambiguity error. Non-empty calls are unambiguous. There is also no
   memo for `argc ≥ 3`, so a variadic call with three or more arguments runs full resolution
   each time (a future tuning knob).

6. **Splat (`f(xs...)`, dynamic arity).** A call containing a splat builds one positional
   List — `NEWLIST` then `LISTAPPEND` for singles and the new `LISTEXTEND` for splats — and
   hands it to the new `CALLD` opcode, which unpacks it into the callee window (bounds-checked
   per element against the stack) and resolves through the generic **memo, never the inline
   cache** (design §6). Splat forwarding into a vararg (`print(vals...)`) composes; it pays a
   double copy (spread out, then re-packed into the callee's vararg List) — a move-through
   optimisation is deferred. Splat combined with keyword options, and ref-promotion of splat
   arguments, are **not** supported in M6 (splat args are values); both are documented compile
   limitations.

7. **Cycle-collector fix (general, surfaced by splat).** Reallocating a cell that is a live
   cycle-collection candidate (`cell_realloc` moving a buffered FOREIGN cell during CoW
   growth) left a dangling raw pointer in the collector's candidate buffer. `cell_realloc` now
   notifies the collector (`cc_cell_moved` → `CycleCollector::cell_moved`) to repoint the slot.
   This was a latent bug for any buffered List/Table/Set that grew past its capacity; splat's
   small combined List (initial capacity 1) was the first to hit it reliably. `LISTAPPEND`/
   `LISTEXTEND` additionally adopt the target's reference (`List::adopt`) instead of
   retain-then-release, so they no longer buffer the transient at all.

## M-Array — the numeric tower + the Array type (design §9, architecture §5.3)

The `Number → Real → {Integer, Float}` class hierarchy and the numeric `Array` type.

1. **Numeric class tower re-parents Integer/Float.** The builtin hierarchy is now
   `Object → Number → Real → {Integer, Float}` (owner decision). `Real` is the common
   base of Integer/Float (Phonometrica's old `Number` role); `Number` is the abstract top,
   leaving room for `Complex` as a future sibling of `Real`. Complex is **not** built now.
   This intentionally **reverses the architecture note "[INVARIANT] builtin classes are
   never re-parented"** — mechanically safe because subtyping is interval-based
   (recomputed by `renumber_types()`), the stable ids CID_INTEGER=3/CID_FLOAT=4 are
   unchanged, and the specialized arithmetic opcodes key on the NaN-box tag, not the class
   id. `Number`/`Real` are abstract (`CLASS_ACYCLIC`, no instances); `class_of` still
   returns the leaf (Integer/Float) for a value. New ids CID_NUMBER/CID_REAL (and
   CID_ARRAY/CID_ARRAYBUFFER) were appended before CID_BUILTIN_COUNT.

2. **Array = the architecture's view/buffer split (§5.3), not Calao's layout.** A
   value-semantic **view** (`ArrayCell`: buf ptr, offset, rank, flags, dim[8], stride[8])
   over a separately refcounted **buffer** (`ArrayBuffer`: inline `double data[]`), stored
   **column-major**, so slicing is a **zero-copy view** sharing the buffer. Element type is
   `double` only. Both cells are `CLASS_ACYCLIC` (a view holds only doubles + one buffer
   pointer that can never point back) → born GREEN → the cycle collector never touches
   them. `phon/engine/types/array.*`, registered in `bootstrap.cpp`.

3. **Copy-on-write checks BOTH view and buffer refcounts.** `Array::detach()` mutates in
   place only when the view is unique, its buffer is unique, and it is contiguous;
   otherwise it builds a fresh contiguous buffer (compacting a strided/shared view) before
   dropping the old one, cloning the view cell too when the view itself is shared. All rc
   reads go through `is_unique()`/`is_shared()` so the M7 atomic-shared-buffer swap is a
   one-line change. The view cell never grows/moves (fixed shape), so no
   `reset_reallocated`/`cc_cell_moved` interaction. Hand-rolled like `List` (no clone hook).

4. **`@[…]` literals (Calao syntax); integers promote to Float.** `@[1,2,3]` (1-D),
   `@[1,2;3,4]` (2-D, `;` = row separator, equal-length rows). New `@` scanner token,
   `ArrayLiteral` AST node, `NEWARRAY` opcode (`B` = element count, `C` = nrow with 0
   meaning 1-D). The literal is written row-major but stored column-major (the handler
   transposes); each element is coerced to `double` (a non-number element is a Type error).

5. **Indexing** (1-based, negatives from the end, bounds-checked). A single scalar index
   uses GETINDEX/SETINDEX (an `is_array` arm); multi-dimensional scalar indexing (`m[i,j]`)
   uses new `GETIDXN`/`SETIDXN` (rank in an EXTRA_ARG for the write). A scalar `a[i]` reads
   a **Float**. Writes are copy-on-write.

6. **Slicing = zero-copy views.** A single slice (`a[i:j]`) reuses GETSLICE (a 1-D view);
   multi-axis slicing (`m[:,j]`, `m[1:2,2:3]`) uses new `GETVIEW` (a 3-register slice-part
   block per axis + a scalar-axis bitmask in EXTRA_ARG; scalar axes collapse and drop from
   the result rank). Inclusive bounds, negatives, `step`. **1-D slice assignment** works
   (same-length Array element-wise, or scalar broadcast, mirroring the M6 List rule).

7. **No references to Array elements.** A raw `double` cannot be boxed into a reference
   Value, so `f(ref a[i])` and `for ref x in a` raise a clear runtime error in
   PROMOTEINDEX / ITER_INITREF (compile-time rejection is impossible — the lowerer does not
   know the container type).

8. **Elementwise arithmetic** extends the existing `ADD/SUB/MUL/DIV/POW` opcodes with an
   `is_array` arm (after the int/number arms, before list): array⊕array (shape-checked),
   array⊕scalar and scalar⊕array (broadcast). Kernels are free functions over contiguous
   `double` spans in the single file `phon/engine/lib/array_kernels.*` (architecture invariant);
   strided operands are gathered contiguous first via `Array::contiguous()`. `div`/`mod`
   and unary `-` on an Array raise (they were never numbers) — floored/negation variants
   are follow-ups.

9. **Also fixed (pre-existing, surfaced by Array).** `builtin_to_string` returned a
   *borrowed* pointer into a temporary `String` (`stringify(...).to_value()`); for a
   *freshly built* string (Array/List/Table) this was a use-after-free. Now it retains the
   cell so the native's result carries the required `+1`. `len()` gained an Array case.

**Deferred (documented, not blocking):** SIMD/vectorized kernels, the thread pool, and
64-byte AVX buffer alignment (scalar loops over normally-aligned buffers now — all M7);
boolean masks + logical indexing; multi-dimensional slice assignment (`m[:,j] = …`, done on 2026-12-23, see the end);
`Array` as a structural Table/Set key (identity hashing for now, parity with List — it has
an `equals` hook but no `hash` hook); floored `div`/`mod` and unary `-` on arrays;
compound assignment to a multi-dimensional index (done on 2026-12-23, see the end); freeze/transfer (M7).

## M7 — Concurrency (architecture §8.3, §9.4, §13)

Landed incrementally; each stage is green under the normal, ASan, and TSan builds
(the M7 acceptance bar). A `PHON_TSAN` CMake option builds with ThreadSanitizer.

### Stage 1 — thread-local plumbing + cooperative interruption

1. **`current_isolate` / `current_collector` are now `thread_local`** (was a
   process-global stand-in in M4/M5, DEVIATIONS "M4/M5 single-threaded"). Each script
   thread installs its own on entry.
2. **Safepoint interrupt.** `Isolate` gains an atomic poll word and
   `request_interrupt()` / `clear_interrupt()`; `Isolate::safepoint(line)` honours a
   pending interrupt (raising `[Interrupt]`) then services the collector. Wired at both
   the `JMP` **and** `FORLOOP` back-edges — architecture §9.4 says "loop back-edges", and
   the counted loop has its own back-edge opcode, so it needs the check too. Exposed to
   embedders as `Runtime::request_interrupt()`.
3. **`bootstrap()` / `init_runtime()` are `std::call_once`** (were non-atomic bool
   guards). Multiple Runtimes, even on different threads, share one process-global
   registry initialised exactly once. (The atom table's own single-mutex interning from
   M1 note #5 is already thread-safe; 16-way sharding stays deferred as a perf item.)

### Stage 2 — atomic shared-buffer refcounts + `freeze()`

Supersedes M1 note #3 ("SHARED_BUFFER atomic regime is stubbed").

4. **Atomic refcounting keyed off `FLAG_SHARED_BUFFER`.** `retain`/`release` branch on
   the flag: a shared-buffer (frozen) cell increments/decrements with a CAS loop
   (`acq_rel` on the decrement so the final release synchronizes-with peers before
   disposal); confined cells keep the lock-free fast path. **Deviation from the "reads
   stay non-atomic" implication of §3:** every rc/flag read accessor
   (`refcount`/`is_frozen`/`is_shared_buffer`/`is_buffered`/`gc_color`) now goes through
   a *relaxed* `std::atomic_ref` load — a plain `mov` on a confined cell, but required so
   a CoW uniqueness check or transfer test on a *shared* cell never races a concurrent
   atomic RMW (TSan-clean). The collector's write-side setters stay non-atomic: they run
   only on confined candidate cells (shared buffers are GREEN/acyclic and never
   buffered).
5. **`freeze(x)` builtin** (String/Array; a no-op returning `x` for values that transfer
   by copy anyway). Strings **eagerly materialize every lazy cache** (grapheme length,
   hash, breadcrumb index) at freeze time, so a frozen string shared across threads is
   strictly read-only — otherwise lazy construction on first random access would race
   (§5.1). Arrays give the view a private, contiguous buffer, then freeze *the buffer*
   (the view stays confined and CoW). Both `String`/`Array` mutation gates treat a frozen
   cell as always-copy, so a frozen buffer is never written in place even by a sole local
   owner.

Zero-copy sharing across threads (transfer walk, channels, spawn) and the thread pool
land in Stages 3–6.

### Stage 3 — the transfer walk (`concurrency/transfer.*`)

6. **Central switch, not a per-class `transfer` hook.** §8.3 describes a "per-class
   `transfer` hook". Instead the walk is one function in `concurrency/` that switches on
   the class id (String/List/Table/Set/Array), deep-copies value-class instances
   generically via the instance field array, and rejects reference types. Rationale:
   a hook whose signature carried the recursion context (seen-map + recurse callback)
   would force `types/`/`object/` (lower layers) to depend on `concurrency/`, breaking
   the strict layering; the concrete type set is fixed in M7 anyway. Application types
   (M8/M9) and Channel's send-by-sharing opt-in can be added as a class flag or a hook
   with a low-layer signature later.
7. **Frozen leaves are shared, not copied.** A frozen String or frozen Array buffer is
   handed to the receiver by an atomic retain (zero-copy); only an Array's small view is
   copied so a frozen slice transfers as a slice. Everything else (unfrozen String,
   List, Table, Set, unfrozen Array, value-class instance) is deep-copied. The seen-map
   is keyed on the *source* cell so an in-graph DAG copies each node once; reference
   types are rejected before recursion, so the walked subgraph is always acyclic and the
   walk terminates without cycle detection.
8. **Partial-copy cleanup on rejection.** If a nested reference type is found mid-walk,
   the raise unwinds through RAII (`List`/`Set`/`Table` locals, a `Handle<Cell>` for the
   in-progress instance), releasing everything copied so far; the seen-map holds only
   borrowed pointers and is discarded. No two-pass validate-then-copy needed.

### Stage 4 — Channel (`concurrency/channel.*`)

9. **Channel is a non-builtin ref class + a `Channel` builtin generic.** §13 makes
   Channel a reference class. It is registered *without* `CLASS_BUILTIN`, so the
   compiler's name resolver does not see it and `Channel(...)` resolves to the `Channel`
   builtin native (construction), not the class-object constructor path (which only
   handles field-based user classes / the Error subtree — a channel's payload is a
   mutex+condvars+queue, not Value fields). Consequence: `x is Channel` is not yet
   available. Adding it needs either name-resolver visibility plus a native-constructor
   hook in the call-lowering, or exposing the class object separately — deferred.
10. **Channel cells are born SHARED_BUFFER.** A channel is shared across threads, so its
    refcount must be atomic; `builtin_channel` sets `FLAG_SHARED_BUFFER` at creation (only
    that bit — `FROZEN` governs copy-on-write, which a ref class never does). The class is
    `CLASS_ACYCLIC` (a channel never joins a reference cycle: payloads are transferred
    copies, and channels are not yet sendable through channels).
11. **The queue is a Vector with a head cursor, not a ring.** `send`/`receive` use a
    `Vector<Value>` FIFO with a consumed-prefix compaction once the head passes a small
    threshold, keeping the backing storage bounded (~2×capacity) without ring-index
    bookkeeping. `Channel()` is unbounded; `Channel(n)` blocks the sender when the live
    count reaches n; rendezvous (`Channel(0)` as a synchronous handoff) is not supported
    (0 means unbounded here — architecture §13 defers rendezvous).
12. **The transfer walk detaches the sender's cycle collector.** Building a copy briefly
    drops a wrapper's reference (rc 2→1), which would enroll the copy as a cycle candidate
    on the *sender's* collector — but the copy is handed to another thread, so the sender
    must not track it (found by TSan: the sender's teardown collect raced the receiver's
    release/free). `transfer_across_threads` nulls `current_collector()` for the walk
    (RAII-restored). Safe because the transferable subgraph is all value types, which are
    acyclic — refcounting alone reclaims them; the receiver buffers them on its own
    collector when it first releases them.

### Stage 5 — spawn + thread handles (`concurrency/spawn.*`)

13. **`spawn` is a statement, async, joined at Isolate teardown.** The parser makes
    `spawn f(args…)` a statement (no handle surfaced to scripts). The SPAWN opcode hands
    the created thread handle to the spawning Isolate (`adopt_thread`), which owns it and
    joins every worker when the Isolate is torn down (structured concurrency). Workers
    coordinate through channels — the design sample's pattern — so the acceptance
    producer/consumer needs no `wait`. `wait(handle)` (join-only, re-raises the worker's
    error) is implemented and registered but not yet reachable from scripts; surfacing the
    handle needs an expression form of `spawn` (deferred). Consequently `is Thread` is also
    deferred (the Thread class is non-`CLASS_BUILTIN`, like Channel).
14. **Only a named-function target; no captured state.** `spawn` requires the callee to
    resolve to a generic (a top-level function); the SPAWN opcode resolves the method on
    the current thread (arg classes are unchanged by transfer) and hands the concrete
    callable to the worker. `vm_spawn` rejects a closure with upvalues (`nupvals != 0`) —
    a capturing closure would share mutable upvalue boxes across threads. Arguments are
    transferred (§8.3); a non-sendable argument raises at the spawn site before any thread
    starts.
15. **The vm→concurrency seam.** vm sits below concurrency, so the SPAWN opcode calls
    `vm_spawn` (declared in `vm/interpreter.hpp`, defined in `concurrency/spawn.cpp`) —
    the same declaration-seam inversion as the `cc_*` collector hooks. The worker runs its
    target through `run_callable` (exposed from the interpreter), which builds a root frame
    on the fresh Isolate like `execute` does. The callee closure is kept alive by a +1
    taken and released on the spawner (stored in the handle), never refcounted across
    threads; the worker only reads it. An uncaught, never-waited worker error is printed to
    stderr at finalize rather than silently swallowed.

### Stage 6 — thread pool + pooled kernels (`concurrency/thread_pool.*`)

16. **Process-global pool, not Runtime-owned.** §13 says the Runtime owns the pool. It is
    instead a lazily-created process singleton (`global_thread_pool()`), sized
    `hardware_concurrency() - 1`, joined at process exit. The elementwise kernels
    (`lib/array_kernels.cpp`) live below the Runtime and can be called from the C++
    embedding without one, so a singleton is the reachable, robust choice.
17. **Static partition + caller serialization, no std::function.** `parallel_for` splits
    [0, n) into `worker_count()+1` contiguous ranges (workers + caller), each participant
    writing a disjoint output slice — so kernels need no data locking. Type erasure is a
    plain `void(*)(void*, intptr_t, intptr_t)` + `void*` (no `std::function`, keeping to
    the STL policy). A single job slot is guarded by a caller mutex, so concurrent callers
    (e.g. a pooled kernel triggered from a spawned script thread) serialize rather than
    corrupt the slot; workers only ever run the numeric callback and never re-enter the
    pool, so this cannot deadlock. Work-stealing / dynamic load balancing is an M8 concern.
18. **Threshold + kernels-only.** Kernels fan out only above `PHON_PARALLEL_THRESHOLD`
    (32768 elements, the §13 start value); below it they run inline. Parallel and serial
    paths compute bit-identically (same arithmetic, disjoint indices), so results never
    depend on element count. `parallel_map` with a script lambda (per-worker scratch
    Isolate) is deferred to M8, as §13 sequences ("implement kernels-only first,
    script-lambda parallel_map last"). `request_interrupt` — the other M7 §15 item —
    landed in Stage 1 (the safepoint poll word).

## Modules & imports (design §11, Calao-style)

The `import` system, staged. Syntax and semantics follow Calao (~/Devel/calao): functions
are global generics (callable bare after import), module state is per-module, types are
reached qualified (`M.x`) or brought bare via `for`.

### Stage 1 — loader, resolution, cache; `import M` (functions)

1. **Shared slot vector, per-module namespaces, session-global slot numbering.** Rather
   than per-module slot vectors + a new cross-module opcode, or Calao's module-as-instance
   lowering, the engine keeps its single `iso.module_slots` vector and hands every module's
   bindings a *process-unique* slot from one session allocator (`ModuleLoader::alloc_slot`).
   `GET_MODULE`/`SET_MODULE` are unchanged, and a future `M.x` is just a `GET_MODULE` of
   x's (globally-unique) slot. Least invasive; reuses the hot path verbatim.
2. **Compile-time loading, run-before-main execution.** `import M` during compilation
   resolves + compiles M once (recursively, via `ModuleManager`, cached by canonical path),
   so M's public function names are known generics when the importer is lowered. M's
   top-level is *run* by `do_string` before the main chunk, in dependency (post) order —
   no IMPORT opcode; the import statement emits nothing.
3. **Resolution matches Calao.** `import M` → `M.phon` or `M/initialize.phon`, searched in
   the importing file's directory, then `Runtime::add_import_path` dirs, then
   `$PHON_MODULE_PATH` (colon-separated). Canonical path is the cache key.
4. **Functions are the export surface (Stage 1).** A module's non-`local` top-level
   functions / class methods are recorded on the `LoadedModule` and injected into the
   importer's known-generics set, so `f()` from an imported module compiles and dispatches
   (it is already in the global table once M's top-level runs). `local` functions stay
   module-private (not recorded). Qualified `M.x`, `import as`, `for`, and full privacy
   enforcement land in later stages. A cyclic import is caught (in-progress cache marker)
   and reported; an unresolved module raises `[Import error] module 'M' not found` at the
   import node.

### Stage 2 — qualified access `M.x` (vars/consts/classes) + exported set

5. **`M.x` is compile-time slot resolution, not field access.** A module namespace now
   carries an `exported` set (non-`local` top-level var/const/class names). `import M`
   binds the module name as an alias; a `FieldAccess` whose object is an import alias is
   intercepted in lowering and emitted as a plain `GET_MODULE` of x's session-global slot
   (checked against `exported`) — so `M.x` costs exactly one array load, and a `local`
   member or a non-member is a compile error (`[Name error] … has no public member …`).
   The bare module name `M` on its own is not a value (only `M.x` is meaningful).
6. **Class *values* via `M.C`, construction deferred.** `M.C` loads the class object (it
   lives in a module slot). Constructing through a qualified name (`M.C(...)`) or `x is
   M.C` is not yet wired — the call-lowering treats only a bare `Variable` class name as
   construction. Deferred to a later stage.

### Stage 3 — `import M as A` + chained `import M1, M2`

7. **One statement, a list of clauses.** `ImportStatement` now holds a `std::vector<
   ImportClause>`; each clause is `{module, alias, for_all, names}`. The parser reads
   `M [as N] [for (X [as Z], … | *)]`, chained with commas. Because a `for` name-list
   greedily consumes its own commas, the top-level clause separator and the name separator
   share one token with no ambiguity: a non-`*` `for` clause is necessarily last on the
   line (matching Calao). `import M as A` binds the alias (not `M`) as the qualified-access
   name; functions stay flat-global regardless of the alias.

### Stage 4 — selective import `import M for X, Y` / `for *`

8. **`for` binds bare names to M's slots; functions need no binding.** A `for X` (or
   `for X as Z`) selector makes the name resolve to M's session-global slot for a public
   var/const/class — the same `GET_MODULE` as `M.X`, so reads/`is`/type annotations all
   work bare. Public *functions* are already flat-global after `import M` (design §11: no
   per-module function namespace), so naming one in `for` is an accepted no-op. `for *`
   brings every `exported` name in. Selecting a `local` or non-existent member is a
   compile error (`[Name error] module 'M' has no public member 'X'`).
9. **`for *` and the line-continuation rule.** A line ending in `*` normally continues
   (design §12), which would glue the next statement onto `import M for *`. The scanner now
   tracks the second-to-last token and treats a `*` immediately after `for` as the wildcard
   selector, not a trailing operator, so the newline still terminates the statement.

### Stage 5 — imported classes in `is`/annotations and construction

10. **`x is M.C` / `x is C` and `as M.C` / `as C` now resolve.** The `is` guard accepts a
    qualified `M.C` (import alias + exported class) as well as a bare name; `type_ref`
    resolves both a bare imported class (via `for`) and a qualified `M.C` to a
    `TypeRef::ModuleSlot`, since the imported class object lives in the shared slot vector
    that imported modules populate before `main` runs. `LoadedModule` records its public
    class names (`classes`) to drive these checks.
11. **Cross-module *construction* now works** (`M.C(...)` and bare `C()` via `for`) — the
    field-default obstacle is fixed by relocating default application off the construction
    site into a **per-class defaults thunk compiled in the class's defining module**, so
    every initializer resolves in the scope it was written in. Concretely: `compile_class`
    emits a `@defaults(this)` child proto (own-field `SETFIELDRAW`s + `RET this`) for any
    class that declares a field default and records its index in `ClassDef.defaults_proto`;
    `DEFCLASS` makes a nothing-capturing closure from it (like the accessor closures) and
    stores it on `Class::defaults`. Construction lowers to `NEW; INITDEFAULTS this; init(…)`
    where the new `INITDEFAULTS` opcode walks the instance's class chain **base→derived** in
    C++ and `vm_call`s each ancestor's thunk (`apply_default_chain`), threading the returned
    (possibly copy-on-write-detached, for value classes) instance back — the exact contract a
    routed field setter already uses. Because the chain walk uses the runtime `Class::base`
    pointer and each thunk is home-compiled, this also fixes the latent case the old inline
    `emit_full_defaults` never handled: defaults of a base defined in *another* module. The
    construction lowering no longer needs a `ClassDeclaration` (so an imported class, for
    which the importer has none, constructs fine); `construct()` lost its `cls` parameter and
    `emit_full_defaults`/`cross_module_ctor_msg` were removed. Value semantics are preserved
    (a default-carrying value class is uniquely owned after construction; aliasing then
    mutating still detaches). Tests: `test_modules.cpp` (bare/qualified construction,
    defaults naming the defining module's private const/function, base→derived chaining
    within a module and **across** modules via `modules/shapes.phon` subclassing
    `geometry.Widget`); `test_classes.phon` (local default-carrying value-class aliasing).

## M8 — Embedding + stdlib + performance (architecture §11, §12)

Landed incrementally; each stage stays green under the normal, ASan, and TSan builds
(the concurrency acceptance bar carries forward). M8 leads with the typed registration
API (§11.3), the primary surface for exposing C++ to scripts.

### Stage 1 — typed registration front end (`rt.add_function`, `runtime/native_traits.hpp`)

1. **Native callback ABI gains `self`.** `NativeFn` is now
   `Value(*)(Isolate&, NativeCell*, Value*, int)` (was without the `NativeCell*`). The
   thunk generated for a typed registration recovers its captured C++ callable through
   `self->env`; hand-written natives ignore the parameter (declared unnamed). All three
   VM call sites (`invoke`, `vm_call`, `run_callable`) and every builtin native were
   updated mechanically. This is the design's intent ("recovers the environment through
   the NativeFunction object", §11.3) made concrete in the ABI.
2. **Captured callables live in a `NativeEnvCell`.** A capturing lambda is moved into a
   cell (`native_env_class()`, registered in `register_function_classes`) that stores the
   callable inline after a fixed prefix `{Cell, void(*destroy)(void*), uint32_t
   payload_off}`; its finalizer runs the erased destructor, so a lambda that captures
   Handles/Variants releases them when the owning `NativeCell` dies. `NativeCell` gained a
   `Cell *env` field (null for hand-written/non-capturing natives) released on finalize —
   so `native_class()` now has a finalizer where it previously had none. The env prefix is
   duplicated as `NativeEnvHeader` in `vm/function.cpp` (which finalizes it without seeing
   the template) and `detail::NativeEnvCell` in `native_traits.hpp`; the two layouts must
   stay in sync (noted in both files).
3. **Env cells are marked acyclic (a known, bounded leak).** The collector never traces
   into a C++ callable, so a script cell captured *by value into a C++ lambda* is an
   uncollectable root: a reference cycle routed through such a capture leaks rather than
   being reclaimed. This matches natives already being GC-leaves and is acceptable —
   embedders capturing live script objects into long-lived callbacks is rare and the leak
   is bounded by the callback's lifetime. Revisit if a real embedding hits it.
4. **Type mapping (`ArgTraits`/`RetTraits`).** A C++ `double` (any floating type)
   dispatches on `Real` and unboxes via `to_double()`, so an integer argument satisfies it
   and coerces; any integer type dispatches on `Integer`; `bool` on `Boolean`; the
   `String`/`List`/`Table`/`Array` wrappers on their classes (owning unbox via
   `from_value`, `+1` box via `to_value`); `Variant`/`Value` are untyped pass-throughs on
   `Object`; `Handle<T>` dispatches on `T::phon_class` (usable once stage 2's `add_class<T>`
   sets that static). Registration goes through the ordinary `add_method`, so a C++ overload
   and a script method of the same name coexist and dispatch by argument type.
5. **Optional leading `Isolate&`.** If the callable's first parameter is `Isolate&`, the
   thunk passes the running isolate through and it is *not* part of the dispatch signature
   — the hook for callables that raise or call back into the VM. Detected by
   `strip_isolate` over the deduced argument tuple.
6. **`ref` parameters use the natural `T&` spelling (not `phon::Ref<T>`).** A **non-const
   lvalue-reference** parameter is a `ref` that writes back to the caller's slot; a by-value
   or `const T&` parameter is read-only. This departs from the design doc's `phon::Ref<Array>`
   sketch (§11.3) — the plain-reference spelling is more idiomatic C++ and the owner preferred
   it. Mechanics (`native_traits.hpp`): `is_ref_param<A>` drives the ref-mask installed via
   `add_method`, so a direct call promotes the argument (references.md §6) and the native
   receives a first-class reference box. Per argument the thunk builds a `Binder`: a
   by-reference binder **moves the referent out of the box slot** (transferring the slot's
   reference, nulling the slot) so a CoW value type mutates in place when uniquely held and
   copies when shared, then writes the possibly-changed value back on destruction (after the
   call). Binders are stack locals threaded through a recursion — never moved — so lifetimes
   and write-back ordering are exact. Supported ref types: numeric scalars and the
   String/List/Table/Array wrappers (`RefMarshal`); an unsupported `T&` is a compile error.
   Two accepted limitations, both matching existing reference behaviour: (a) the box slot is
   null for the duration of the call (shared with `for ref`), and (b) an **indirect** call
   (native reached through a first-class function value, not by name) does not promote —
   `callable_ref_mask` still returns 0 for natives — so the ref parameter silently degrades
   to by-value there; direct calls by name (the design's motivating `trim(str)` /
   `normalize(x)` cases) work.
7. **Registration is process-global; `add_function` is a `Runtime` method for ergonomics
   and to guarantee initialization.** It forwards to the free `phon::register_function`,
   which stdlib modules (stage 4) will call directly. An ambiguous signature against an
   existing overload throws `std::runtime_error` (an embedding bug, surfaced eagerly) rather
   than the script-level `AddMethod::Ambiguous` path.

### Stage 2 — class registration for C++ types (`add_class<T>`, `Handle<T>::make`)

8. **`rt.add_class<T>("Name", base, ClassKind)`** registers a C++ type as a phon class:
   records `sizeof(T)`, wires `~T()` as the finalizer, binds the static `T::phon_class`
   (which the stage-1 `Handle<T>` ArgTraits/RetTraits already keyed on — so typed
   registration of functions over `T` now works), and for a `ClassKind::Value` class wires a
   CoW clone hook. `T` must be cell-headed (first member `Cell header`) with a
   `static Class *phon_class` slot — the design's `T::phon_class` convention (§11.2), no macro
   required. `ClassKind` replaces the design's unspecified third argument with an explicit
   `{Reference, Value}` enum.
9. **Foreign classes are marked `CLASS_BUILTIN`.** This is what makes them nameable by the
   compiler's global resolver (`class_by_name` is builtin-only), so a registered class works
   in `is`/`as`/type annotations and dispatch. A deliberate consequence: `CLASS_BUILTIN`
   classes are **not script-constructible** (`Name(...)` in a script is rejected, as for any
   builtin except Error), which matches the design — instances come from C++ (`Handle<T>::make`)
   or a registered factory function (`make_point(...)`), never a script constructor. `find_class`
   (new, public) backs `rt.get_class("Object")`; it returns the first non-metaclass of that
   name (an embedder owns its namespace, so first-match is unambiguous in practice — the unit
   test uses a unique class name only because the *shared test process* already has another
   `Point` from `test_instance`).
10. **`Handle<T>::make(args…)` (design §11.5, replaces `rt.create<T>`).** cell_alloc'ing then
    placement-constructing `T` over the same bytes would clobber the header cell_alloc just
    stamped (T's leading `Cell header` is default-constructed by T's ctor), so `make` saves
    `hdr`/`rc_bits` and restores them after construction. Allocation is Isolate-independent
    (the FOREIGN cell path is still the only allocator — the M4 arena path was never needed),
    so `make` works on any thread with or without an Isolate, matching §11.5's foreign-allocation
    contract. The finalizer runs via the existing `cell_dispose` seam.
11. **Cycle-collector trace hook for foreign classes — now implemented (was a bounded leak).**
    A registered C++ type that captures script cells (a `Handle`/`Variant`/`Value` member) opts
    into cycle collection by defining `void gc_trace(void (*visit)(Cell *)) const`, calling `visit`
    once per cell it owns. `add_class<T>` detects it (a `has_gc_trace_v<T>` trait, selected with
    `if constexpr` so `foreign_trace<T>` is only instantiated for types that have it) and wires
    `Class::trace`; such a class stays potentially-cyclic. A type WITHOUT `gc_trace` holds no
    traceable cells and is marked `CLASS_ACYCLIC` — its cells are born GREEN and never buffered, so
    a leaf foreign object costs the collector nothing. Because the cyclic-free path bypasses the
    destructor (the collector balances the cell edges itself), a type that also owns non-cell
    resources or needs a death side effect provides the optional `void gc_free()` (detected the
    same way) — the exact counterpart of the engine's own `List`/`Table` gc_free hooks: free the
    non-cell resources, do NOT release the cells `gc_trace` enumerates. `register_foreign_class`
    gained `TraceHook`/`GcFreeHook`/`acyclic` parameters. Tests in `test_embed.cpp`: a
    `Variant`-holding node in a node↔list cycle is reclaimed after `collect_garbage` (verified both
    by a construction/destruction counter driven from `gc_free`, and under ASan, which would report
    the whole cycle as leaked if `trace` were absent); a trace-less class is confirmed acyclic.
    **Value-class registration is implemented but lightly exercised** — the tests cover reference
    classes (the primary case); the CoW clone path for a foreign value class only fires if
    something invokes the clone hook, which no script opcode does for a foreign type today.

### Stage 3 — values from C++ (`Variant::to<T>()` / `make()`, channel receive)

12. **`Variant::to<T>()` / `Variant::make()` reuse the registration type mapping.** `to<T>()`
    derefs, checks `value_is_a(v, ArgTraits<T>::dispatch_class())` (throwing
    `std::runtime_error` with a `<actual> to <expected>` message on mismatch), then returns
    `ArgTraits<T>::unbox` — an *owning* C++ value (a widening Integer→double is allowed, as in
    parameter passing). `make(x)` is `Variant::adopt(RetTraits<T>::box(x))` — box mints the +1,
    the new `Variant::adopt` takes it without a second retain. So the two conversion directions
    share one type table with function registration; no parallel mapping.
13. **The conversion helpers live in `native_traits.hpp`, not core.** The container wrappers
    (List/Table/Set) include `core/variant.hpp`, so Variant cannot include them back to
    implement `to<List>()` inline. `Variant::to`/`make` are thin members that forward to
    `detail::variant_to`/`variant_from`, *declared* in `core/variant.hpp` and *defined* in
    `runtime/native_traits.hpp` where every type is complete. Consequence: `v.to<T>()` requires
    the embedding header (runtime.hpp) at the use site — an embedder already has it.
14. **Typed container views were already present.** §11.4's "typed views for
    String/List/Table/Array (`ArrayView::dim(i)`, `data()`, iteration)" are the existing
    stack-value wrappers from the M-Array / M5 work — `Array` already exposes `dim(k)`, `size()`,
    `data()`. Stage 3 adds no new view type; the acceptance is a C++ test reading a
    script-produced Array's `data()`/`dim()`/`size()`.
15. **C++-side channel receive (`channel_receive`, `channel_try_receive`).** Free functions in
    `concurrency/channel.*` for a GUI/host thread to pull results a worker script pushed
    (design §11.4). No Isolate needed — queued values were already transferred into a
    standalone graph, so a pop is just a locked dequeue wrapped in `Variant::adopt`. The timed
    form uses `condition_variable::wait_for` (a non-positive timeout polls); it is the
    event-loop-polling variant the design calls for. `is_channel(Value)` is now public (moved
    out of the file-local anonymous namespace).

### Stage 4 (partial) — stdlib port: math + string (`lib/math.cpp`, `lib/string.cpp`)

Leading the stdlib port with two modules to lock the pattern; the rest (list, array,
system, file, regex, json) follow the same shape. `lib/lib.hpp` declares one
`register_<module>_lib()` per unit; `init_runtime()` calls them in the `call_once` block.
Everything routes through `register_function` (the typed API) — no hand-written natives.

16. **Scalar math takes `double`, integer-preserving functions carry a second overload.**
    `sin`/`cos`/`sqrt`/`log`/… take `double` (dispatch on Real), so an Integer or Float
    argument coerces — replacing the old engine's `Number`-typed callbacks. `abs`/`round`/
    `min`/`max` additionally register an `int64_t` overload (dispatch on Integer, more
    specific), so integer inputs stay integers and floats fall to the double method. This is
    the old engine's Integer/Number overload split expressed directly as two C++ registrations.
17. **String mutators are `ref` (`String &`); queries are `const String &`.** The old engine's
    REF-marked in-place functions (`trim`, `append`, `prepend`, `replace`, `remove`, `reverse`)
    become `String &` first-parameter registrations — the stage-1b ref support carries them
    with correct copy-on-write (an aliased string is not clobbered; verified in
    `test_stdlib.phon`). Non-mutating functions (`find`, `count`, `contains`, `to_upper`,
    `left`, `slice`, `char`, `split`, …) take `const String &`. `split` returns a `List`,
    exercising a container return. Grapheme, 1-based positions throughout; `find` returns 0
    when absent (old-engine semantics).
18. **Math constants are bare-name globals (`PI`, `E`) via compile-time inlining.** A small
    process-global name→Value table (`register_constant`/`find_constant` in `dispatch/generic.*`,
    the existing global-name-registry TU) holds builtin value constants. The compiler's
    Variable-read path checks it *last* — after locals, upvalues, module slots, imports,
    classes, and generics — so any binding of the same name shadows it (a `var PI` is a normal
    module/local var). A hit inlines as a `LOADK` (compile-time substitution, zero runtime
    lookup), so constants must be registered before the referencing chunk compiles — which
    init_runtime guarantees. Confined to the `NameKind::None` branch of the Variable case, so no
    new `NameKind` and no other resolver switch is touched. `register_math_lib` registers `PI`
    and `E`; cell-valued constants (none yet) would be retained by the table and released at
    `generic_registry_shutdown`. Note: because module-level `var`s hoist chunk-wide, a `var PI`
    anywhere in a chunk shadows the constant for the *whole* chunk (standard hoisting, not
    constant-specific). **Superseded (2026-12-23)**: the constants can no longer be shadowed, see "Predefined names `nan`
    and `inf`".

### Stage 4 (cont.) — stdlib port: list + array (`lib/list.cpp`, `lib/array.cpp`)

19. **List module fully ported.** Queries (`contains`, `find`, `find_back`, `first`, `last`,
    `left`, `right`, `join`, `is_empty`) take `const List &`; mutators (`append`, `prepend`,
    `insert`, `remove`/`remove_first`/`remove_last`/`remove_at`, `clear`, `pop`, `shift`,
    `reverse`) take `List &` (ref/write-back). `pop`/`shift` return the removed element *and*
    mutate — a ref parameter with a value return. Elements are untyped, so element parameters are
    `Variant` (dispatch class Object), matching the old engine's `CLS(Object)` element signatures.
    The set operations (`unite`/`intersect`/`subtract`) are order-preserving and deduplicated,
    by value equality. `sample`/`shuffle` use a thread-local `mt19937_64` (never races). The
    ordering functions are covered by item 19a.
19a. **`value_compare` — a shared three-way ordering primitive.** `sort`, `is_sorted`,
    `sorted_find`, `sorted_insert` need `<` over arbitrary values, which previously lived only
    in the interpreter's `compare_ordered`. Lifted into `object/value_ops` as
    `bool value_compare(Value, Value, int &out)` (numbers numerically, Strings lexicographically;
    returns false for an unorderable pair so the caller chooses how to raise). The interpreter's
    `compare_ordered` (backing `<`/`<=`) now *delegates* to it, so operator ordering and the
    sorted list functions can never diverge. `value_ops.cpp` gained a `types/string.hpp` include
    (a `.cpp`→types include, no header cycle). `sort` is `std::stable_sort` (deterministic); a
    comparator that hits an unorderable pair raises through the native boundary (the partial
    result vector is local and discarded, the source list untouched).

### Stage 7 — example host app + a dispatch-memo concurrency fix

21. **Example host app (`examples/repl.cpp`, target `phon_repl`) — the M8 acceptance
    deliverable.** One program embedding the engine in three modes: an interactive REPL
    (persistent session, results stringified, SyntaxError/RuntimeError rendered with line),
    a script-file runner, and a `--workers` demo. The demo is the GUI stand-in: a script
    spawns 3 worker threads that `send` results to a shared `Channel` and hands the channel
    back to the host, which polls it with `channel_try_receive(0.05s)` like an event loop and
    checks the summed result (270). It also registers host C++ extensions — `hypot`/`host_name`
    functions and a reference class `Counter` with `make_counter`/`bump`/`count` — exercising
    `add_function`, `add_class<T>`, `Handle<T>`, and `Variant::to<T>` together. Two CTest cases
    (`example_workers`, `example_file`) run it under all three build configs; both return
    nonzero on failure.
22. **Dispatch memo is now bypassed while workers are live (a real concurrency fix the demo
    exposed).** `resolve`'s per-generic memo cache (and its epoch fields) is shared mutable
    state; multiple worker isolates first-dispatching a *cold* generic concurrently raced on it
    (TSan-caught by the demo — existing tests never hit concurrent cold dispatch because the
    main thread warmed the memos first). Fix: an atomic live-worker counter
    (`dispatch_enter_thread`/`dispatch_exit_thread` in `dispatch/generic.*`, bracketing each
    worker in `spawn.cpp`). A worker increments **before it dispatches**, so it always observes
    a non-zero count and takes the memo-free `full_resolve` path — meaning the memo is touched
    *only* by the main thread, and only when no worker is live, making that access exclusive by
    construction (correct even under relaxed ordering; `full_resolve` is read-only over the
    stable method set). Single-threaded dispatch is unchanged (counter 0 → same memo path). The
    per-call-site inline cache is per-isolate and was already race-free. TSan-clean across the
    unit suite and the worker demo.

### Stage 4 (cont.) — stdlib port: system + file (`os/`, `lib/system.cpp`, `lib/file.cpp`)

23. **A vendored, Unicode-correct path layer (`phon/engine/base/file_system.*`).** Per the requirement
    that paths behave like Phonometrica's on every platform, this is `phon/utils/file_system.*`
    ported to the new `String`: on Windows the wide Win32 API (GetFullPathNameW, FindFirstFileW,
    SHGetFolderPathW, CreateDirectoryW, DeleteFileW, _wrename, PathFileExistsW/PathIsDirectoryW)
    driven from a UTF-16 conversion of the UTF-8 String (`to_wide` = `to_utf16` widened to
    `wchar_t`, valid since Windows `wchar_t` is 16-bit); on POSIX the UTF-8 bytes go straight to
    the C library (realpath/stat/opendir/mkdir/…). Platform macros `PHON_WINDOWS`/`PHON_POSIX`
    are introduced here (the engine had none). `list_directory` returns a `List` (the new Array
    is numeric-only, unlike the old `Array<String>`). Failures throw `FileSystemError`, re-raised
    as a script `[System error]` in lib/system.cpp. **Only the POSIX path is exercised here
    (Linux); the Windows branches are ported faithfully from the field-tested original but not
    compiled/run in this environment.**
24. **The `File` type (`phon/engine/types/file.*`) opens Unicode paths via `os_open_file`** (`_wfopen`
    with a UTF-16 path on Windows, `fopen` on POSIX — the old `utils::open_file`). `File` is a
    cell-headed reference class registered through the embedding `add_class<File>` path, so its
    finalizer (`~File`) closes the handle when the value dies (RAII file handles via the cell
    lifecycle). **Multi-encoding reads are now ported** (see item 26 below); `eof`/`at_end`
    *peeks* a byte rather than
    trusting `feof` (which only latches after a read past end), so a file whose final newline was
    just consumed reports end correctly. The opener is named `open_file`, **not** `open` — `open`
    is a reserved class/function modifier keyword in the grammar.
25. **Latent journal interaction surfaced (fixed at the fixture).** A user script defining a
    function whose name+signature collide with a builtin (here `test_errors.phon`'s example
    `function read_file(path as String)`, written before `read_file` became a builtin) *replaces*
    the builtin method; when that one-shot chunk's Runtime is torn down, the registration journal
    (design §11) retracts the method via `remove_method`, leaving the builtin generic empty for
    the rest of the process. The immediate fix was renaming the test fixture (`read_file` →
    `read_notes`). The underlying behaviour — redefining-then-unloading a builtin does not restore
    it — is pre-existing and noted for a later journal pass; it only bites on a name+sig collision
    with a builtin.
25a. **Multi-encoding reads ported (`File`).** Reading now transcodes UTF-16/UTF-32 (little- and
    big-endian) to UTF-8, matching the old engine. On open for a read at byte 0, `detect_encoding`
    sniffs the BOM (checking the 4-byte UTF-32 marks before the 2-byte UTF-16 ones, since a
    UTF-32LE BOM starts with the UTF-16LE BOM) and positions the cursor past it; absent a BOM the
    encoding defaults to UTF-8 and the bytes are put back. `read`/`read_line`/`read_lines` keep the
    fast UTF-8 byte path and, for UTF-16/32, decode a codepoint at a time (`next_codepoint`, using
    the engine's `unicode::utf16_decode` for surrogate pairs and `std::endian`/manual byte-swap for
    byte order); line reads still strip a trailing `\r`. A BOM-less UTF-16/32 file is handled by a
    new three-arg `open_file(path, mode, encoding)` (names via `encoding_from_name`); `encoding(f)`
    reports the detected/forced encoding. **Writing stays UTF-8, no BOM** — the old engine never
    supported UTF-16/32 output either. Tested host-endianness-independently in
    `test/unit/test_file_encoding.cpp` (byte-exact fixtures incl. an astral codepoint = a UTF-16
    surrogate pair; BOM auto-detect; forced encoding; encoded line reads).

### Embedding transparency — plain application classes, transparent `Handle<T>`

26. **Application classes are now plain C++ classes; the engine boxes them.** Previously a
    registered C++ type had to *embed* the engine (`struct File { Cell header; …; static Class
    *phon_class; }`). Now `File`/`Sound`/`Annotation`/`Regex` are ordinary classes with **nothing
    on them** — usable as standalone stack objects with natural constructors — and the engine
    wraps them: `Handle<T>` points at `{ Cell header; T value }`, with the value at a computed
    offset after the header (`box_value_offset`/`box_value`/`box_total_size` in `core/cell.hpp`,
    same technique as NativeEnvCell). This matches Phonometrica's `Handle<T>` (smart pointer) →
    `TObject<T>` (storage) model, keeping the pervasive `Handle<T>` name.
27. **Cell-headed vs. boxed is a compile-time trait, not a per-type annotation.** `is_cell_headed_v
    <T>` (core/cell.hpp) detects a standard-layout type whose first member is a `Cell header`
    (the engine's own StringCell/ListCell/… — no boxing) vs. a plain class (boxed). We chose
    member-detection over the originally-floated `: Cell` inheritance because deriving would make
    the cell types non-standard-layout, which under `-Werror` breaks `offsetof` (`-Winvalid-
    offsetof`, used for flexible-array sizing + the Upvalue/RefBox coupling assert) and turns the
    ~113 first-member `reinterpret_cast<Cell*>` casts technically-UB — a large, risky churn for
    zero behaviour change. Member-detection keeps standard-layout intact, so nothing else moved.
28. **`T::phon_class` static replaced by a `class_of<T>()` template variable** (`core/handle.hpp`),
    so the class→`Class*` map lives outside the class — an app class needs no static member.
    `add_class<T>` sets it; `Handle<T>::make` and the `Handle<T>` ArgTraits read it. `Handle<T>::
    make` no longer needs the header save/restore hack (the boxed value is constructed *after* the
    header, so nothing clobbers it) and `static_assert`s `T` is not cell-headed.
29. **Native parameters may be `T&` / `const T&` for a registered class**, not only `Handle<T>` —
    the natural spelling. A third binder kind (`BindKind::ClassRef` in native_traits.hpp) holds a
    `Handle<T>` (keeping the cell alive) and hands the callable a reference *into the shared
    object* (identity, no copy, no write-back). Detection is by exclusion: a class type that is not
    an engine wrapper (String/List/Table/Set/Array/Variant/Value), `Handle`, or `Isolate` is a
    registered application class. Such a reference is **excluded from the write-back ref-mask**
    (`is_writeback_ref_v`), so the call site does not promote it to a reference box — a registered
    object is already a shared cell. Passing a registered class *by value* is a compile error (it
    would copy a shared object). `File`, the test `EmbedPoint`, and the example `Counter` were all
    converted to plain classes; `Counter&`/`const Counter&` are used in the example REPL.
20. **Array: constructors, reductions, and elementwise math overloads.** `zeros`/`ones`
    (1-D and 2-D, non-negative size checked via a leading `Isolate &`), `sum`/`mean`/`min`/`max`
    reductions (over `contiguous()` for correctness on strided/sliced views), `nrow`/`ncol`
    shape, in-place `clear` (`Array &`, CoW-correct via `detach()`). The elementwise functions
    (`sqrt`, `abs`, `sin`, `cos`, `exp`, `log`, `floor`, `ceil`) are registered as **overloads
    of the scalar math generics** on an `Array` argument — so `sqrt(9.0)` takes the Real method
    and `sqrt(@[…])` this one, the type-based dispatch replacing the old `math_array_func<f>`
    template overloads. They allocate a fresh contiguous result (no in-place surprise); a
    dedicated unary-apply kernel and the pooled/threaded threshold (§13) are a stage-5/6 tuning
    item, not needed for correctness here.

### Stage 4 (cont.) — stdlib port: json (`lib/json.cpp`)

30. **`to_json` / `from_json` as two flat-global functions** (not the old engine's `json.stringify`
    /`json.parse` module — the new stdlib is flat, like the builtins). `to_json(value[, indent])`
    serializes; a positive `indent` pretty-prints (that many spaces per level), else compact.
    `from_json(str)` is a self-contained recursive-descent parser (`struct Parser`) over the UTF-8
    bytes: object → `Table` (string keys), array → `List`, number → `Integer` when it has no
    fraction/exponent and fits the 48-bit NaN-boxed range (else `Float`), with full string-escape
    handling including `\uXXXX` and surrogate-pair decoding. Serialization dispatches on the
    argument as `const Variant &` (so the single generic method matches any value via `Object`);
    string escaping mirrors the old engine's `Variant::to_json`, and a non-finite Float or an
    unserializable type (function/user object/Set/Array) raises `[JSON error]`. This replaces the
    old engine's `dump_json` (= `to_json()`) and the `load_json` **hack** (which just `do_string`'d
    the text as source); `from_json` is a real parser, so it rejects malformed input with a
    positioned error instead of running it. Acceptance: `test/scripts/test_json.phon` (scalars,
    escaping, containers, round-trips, pretty output, error paths). Stdlib port now complete.

## M8 — Performance pass (architecture §14) + benchmark harness

31. **Fixed an O(n²) copy-on-write blow-up on in-place stores to a module/upvalue-held container.**
    `t[k] = v` where `t` is a module- or upvalue-scoped `List`/`Table`/`Array` compiled to
    `GETMODULE`(retaining copy) → `SETINDEX` → `SETMODULE`. During `SETINDEX` the slot still held a
    second reference, so the CoW `detach()` saw refcount ≥ 2 and **cloned the entire container on
    every write** — a loop of n inserts to a module table was O(n²) (n = 20 000 already cost ~35 s;
    it hit the 2-minute test cap at 40 000). A *local* `var t` was unaffected (its register *is* the
    storage, refcount 1). Fix (`emit_index_unshare` in `compile/lower.cpp`): after evaluating the
    index and value subexpressions, the compiler nulls the binding's slot (a `LOADNULL` + `SETMODULE`
    /`SETUPVAL` pair) so the loaded temp is the unique owner and the store mutates in place. Applied
    to the four builtin in-place stores that never re-enter script — `SETINDEX`, `SETIDXN`,
    `SETSLICE`, and compound `t[i] op= x` — but **not** `SETFIELD` (a user `set` accessor could run
    and would then observe the transiently-nulled binding). **Reentrancy-safe** because the
    subexpressions are evaluated *before* the null-out and a builtin indexed store calls no script.
    **Value semantics preserved**: a genuine second owner (`a = t; t[k] = v`) keeps refcount ≥ 2, so
    the clone still fires and the alias is unaffected — pinned by `test/scripts/test_cow_binding.phon`
    (aliasing on table/list/slice, upvalue mutation, reentrant reads, compound assignment). One
    minor semantic edge: if the store itself *raises* (e.g. an out-of-range Array index), the binding
    is left null rather than at its prior value — acceptable (an erroring indexed store aborts the
    statement regardless). The golden disassembly corpus (`arrays.dis`, `slices.dis`) was regenerated
    to show the inserted null-out; reads (`GETVIEW`/`GETSLICE`) correctly get none. **maps benchmark:
    O(n²) → O(n)** (>2 min → 157 ms at n = 400 000, Release).
32. **CALLG caches the resolved `GenericFunction` in its inline-cache slot.** A call site's callee
    symbol is a compile-time constant and generics are never deleted, so the by-name registry lookup
    (`find_generic`, a hash probe) that ran on *every* generic call is now done once and cached in a
    new `ICEntry::generic` field (`vm/isolate.hpp`), read on the hot path and only recomputed when the
    slot is cold. Shaves the lookup from ~5M calls/run on the `fib`/`dispatch` benchmarks; the arg-key
    monomorphic method cache and its epoch guards are unchanged.
33. **Benchmark harness (`bench/`, target `phon_bench`).** The §14 microbench set was missing; added
    `bench/scripts/{fib,loops,strings,maps,dispatch,arrays}.phon` and a C++ runner (`bench/bench.cpp`)
    that times each on a fresh `Runtime` and reports best + median over N runs (`--runs`, default 5).
    Recorded baselines in `bench/BASELINE.md` (Release, `-O3 -DNDEBUG`). Not wired into CTest (timing,
    not correctness). The heavier interpreter rewrites floated for the pass — computed-goto dispatch,
    refcount elision on borrowed locals — were **not** done: high-risk/invasive for the switch-based
    loop wrapped in the raise-handling `try`, with the two landed fixes (the O(n²) bug + the IC-generic
    cache) capturing the outsized wins. Left as a future item.
34. **`spawn` relaxed-refcount UAF — confirmed fixed and now guarded.** `vm_spawn` freezes the
    constants reachable from the callee (`freeze_reachable_constants`, spawn.cpp) before fanning out,
    exactly as `parallel_map` does: many workers running the same function each LOADK-retain its shared
    `String`/`Array`/cell constants, and a non-frozen cell's refcount is a thread-confined *relaxed*
    load/store — so concurrent retain/release across workers loses updates and frees a live constant
    (heap-use-after-free). The freeze routes those constants onto the atomic `SHARED_BUFFER` refcount
    path. The call was already present but had **no regression test** and had been mis-recorded as
    unfixed; this pass verified it by A/B under ASan (freeze removed → UAF within 1–2 runs, 5/5 & 6/6;
    freeze present → 8/8 clean) and added a deterministic guard, `test_concurrency.cpp`
    "concurrency: spawn freezes shared constants (relaxed-refcount UAF guard)" (16 workers × 50 000-iter
    churn of three shared string constants; each returns its loop count → total 800 000). ASan catches
    the regression; TSan does not (the racing accesses are relaxed-*atomic*, so no reported race).

## Embedding gaps for the Phonometrica cutover (design §11; MIGRATION_NOTES step 2)

Closes the C++ embedding-surface gaps that blocked Phonometrica's adoption of the
engine's String/File/Hashmap at VM cutover (Phonometrica's phase-1 audit trail:
`~/Devel/phonometrica/MIGRATION_NOTES.md`).

35. **The numeric array's C++ name is `NumArray`; a generic CoW `Array<T>` joins the
    core containers.** Phonometrica needs a generic, growable, copy-on-write
    `Array<T>` (element types: String, structs, handles, double, complex) as its
    workhorse application container, with the goal that its `phon/base/array.hpp`
    is replaced by an engine header at cutover with near-zero call-site churn —
    which fixes the template's name as `phonometrica::Array<T>`. C++ forbids a
    class and a class template with one name in one namespace (and a nested
    namespace + `using` alias hits the same wall), so the numeric script array
    (types/array.hpp, design §9/§5.3) keeps the **script-visible name "Array"**
    but its C++ class is renamed **`NumArray`** (registration string, `CID_ARRAY`,
    `ArrayCell`/`ArrayBuffer`, opcodes, error messages, and golden dumps are all
    unchanged). The generic template is **adopted wholesale from Phonometrica's
    phon/base/array.hpp** into `core/array.hpp` (0-based, `npos == -1`, buffer
    sharing with detach-on-first-mutation, 1-D growable / 2-D fixed column-major
    matrix), re-based onto engine primitives: `raw_alloc`/`raw_free`,
    `relocate_range` (memcpy for trivially relocatable T), an intrusive relaxed
    atomic refcount replacing `Countable`/`IntrusivePtr` (handles may be handed
    across threads; concurrent mutation of one buffer is unsupported, as before),
    and value-initialization where the old buffer relied on calloc zero-fill.
    Architecture §4 lists only Vector/FlatHashMap/SmallVector as core containers,
    so `Array<T>` is an addition, not a replacement: `Vector<T>` remains the
    engine-internal buffer (List's storage); `Array<T>` is the *application-facing*
    container (embedding surface, §11) and nothing in the engine core is required
    to use it. Bounds-checked paths (`at`, `insert` positions) throw
    `std::runtime_error` exactly like the old `error()` (which *was* a formatted
    `std::runtime_error`); unchecked `operator[]` asserts, engine-style. The public
    facade `phon/array.hpp` now exports both `Array<T>` and `NumArray`.
    Covered by `test/unit/test_generic_array.cpp` (CoW aliasing, growth schedule,
    matrix layout, npos queries, move-only and struct elements, span interop).

36. **`String::split(Substring)` / `String::join(Array<String>, Substring)`** (M1 #6
    deferral closed). Byte-wise scan with old Phonometrica's exact edge cases: an
    empty separator throws (`std::runtime_error`, "[Runtime error] Cannot split
    string with empty delimiter"); a separator whose byte length is >= the
    string's yields the whole string as the single element (so `"ab".split("ab")`
    is `["ab"]`, not `["", ""]`); leading/trailing/adjacent separators yield empty
    chunks; `join` inserts the separator between consecutive elements only.
    `split` returns the new generic `Array<String>` (types/string.hpp now includes
    core/array.hpp — a downward include).

37. **`String::replace(const Regex &, String after, intptr_t ntimes = -1)`** (M1 #6 /
    M5 deferral closed), defined in types/regex.cpp so the String TU stays
    PCRE2-free (string.hpp forward-declares `Regex`). Old Phonometrica semantics,
    pinned by tests: only the **first** match is replaced; `%%` in `after` is
    rewritten to the whole match and `%1`..`%9` to the capture groups **before**
    splicing; `ntimes` bounds those placeholder substitutions inside `after`
    (matching the old implementation, where it was forwarded to the inner
    replaces). One deliberate refinement: a capture group that did not participate
    in the match substitutes the **empty string** — the old code read an undefined
    PCRE2 ovector entry there (garbage), and Phonometrica's ported phon/base/regex
    throws; neither is right for a replacement template, and empty is Perl's
    behavior. `Match` gains the byte-level accessors this needs —
    `group_byte_start/group_byte_end` (0-based byte offsets, the layer under the
    1-based grapheme positions) and `subject()`.

38. **`String::arg(Substring...)` ×9 (Qt-style positional `%1`..`%9`)** (M1 #6
    deferral closed). Sequential `replace("%N", argN)` chains exactly like old
    Phonometrica, including the documented Qt caveat that a placeholder occurring
    in an earlier argument's *text* is rewritten by later substitutions (pinned by
    test).

39. **Qt conversions behind `PHON_WITH_QT`** (M1 #6 deferral closed): `String(const
    QString &)`, `explicit String(const QByteArray &)`, and `operator QString()`,
    mirroring old Phonometrica's string.hpp verbatim. Header-only and strictly
    macro-gated — no CMake option, no dependency added; an embedder defines
    `PHON_WITH_QT` and provides the Qt include path. Verified against system Qt6
    (compile + UTF-8 round-trip under ASan); not part of the default build or CI.

40. **String construction self-bootstraps (static-initializer Strings are safe).**
    Minting any cell needs the class registry (`cell_alloc` reads the class's
    acyclic flag), so a file-scope `String` in an embedder ran before
    `bootstrap()` and hit an unregistered registry. Rather than a documented
    "don't do that" pattern, `string_create` — the single choke point every String
    constructor funnels through — now calls `ensure_bootstrapped()` first.
    `bootstrap()` was already idempotent and thread-safe (`std::call_once`), but
    its fast path measured ~4% on the 2M-allocation strings bench, so the guard is
    an inline acquire load of `g_bootstrapped` (published with release order at
    the end of the once-body) + a predicted branch — the strings bench is then
    unchanged (A/B: 203.8 ms without any check, 206.2 with the inline guard,
    211.8 with call_once; best-of-5, Release). The declaration
    lives in object/class.hpp next to the registry API — a declaration-only seam
    like cell.hpp's cycle-collector seams, so the types layer never includes the
    runtime; the definition stays in runtime/bootstrap.cpp (upward link-time
    dependency only, all one library). Destruction order is safe by construction:
    the registry singleton (a function-local static) completes construction
    *inside* the first String's initializer, so it is destroyed after every static
    String. Pinned by a file-scope String in test_string.cpp (constructed
    pre-main, before the harness's bootstrap, ASan-clean). Other cell types keep
    the bootstrap-first requirement — the constraint was only ever about Strings
    (Phonometrica has static-initializer Strings; nothing else).

## Post-port hardening (Phonometrica script-port findings, 2026-07-18)

The Phonometrica shipped-script port (repo `../phonometrica`, MIGRATION_NOTES.md
step 3) ran real workloads over the engine and surfaced three script-reachable
crashes plus a set of embedding/stdlib gaps. All are fixed here; each stayed green
under the normal, ASan, and TSan builds (394 unit cases each).

1. **Recoverable script errors from the types layer: `ScriptError` /
   `PHON_SCRIPT_CHECK` (`base/script_error.hpp`).** `PHON_CHECK` aborts the process,
   which is right for invariants but wrong for script-caused conditions: an
   out-of-range List *write* (`lst[0] = x` — reads were opcode-checked and fine),
   `insert` past the end, `pop` from an empty List, and String index/insert
   positions all killed the interpreter. Those four sites now throw `ScriptError`;
   the interpreter's retry loop converts an in-flight `ScriptError` into a thrown
   script Error at the current line (sharing the handler-landing path with
   RuntimeError via a factored `land_on_handler`), so scripts can `catch` them.
   `PHON_CHECK` remains for genuine invariants.

2. **Script-level `insert` past the end appends (lib/list.cpp).** Restores the old
   engine's contract (pinned by Phonometrica's `test_base_migration.phon` L22); the
   C++ `List::insert` itself stays strict (a `ScriptError` on a bad position).

3. **Argument-staging register leak in ref promotion (compile/lower.cpp,
   `emit_promote_arg`) — the cause of a memory-corrupting bug.** The
   container/index temporaries allocated for `PROMOTEINDEX`/`PROMOTEFIELD` were
   never freed, so the NEXT argument staged past them and the callee read the
   leaked container temp as its argument: `append(t["k"], v)` appended the
   *container* into itself (a self-referential list → infinite recursion in
   stringify, segfaults). Single-argument promotions never showed it. The
   temporaries are now freed after emission. This was references.md §7's suspected
   "CoW × ref corner"; the promotion machinery itself was correct.

4. **`split` with a leading/trailing/doubled separator (lib/string.cpp).** The
   grapheme-cursor loop ran `mid(start)` one past the end when the subject ended
   with the separator (aborting via the String index check — hit by any
   `split(e.trace, "\n")`, since traces end with a newline). Rewritten with an
   explicit `start <= n` guard and a final empty field, so split/join round-trip.

5. **The in-place-mutation "unshare" fast path is disabled (compile/lower.cpp,
   `emit_index_unshare`), correctness over speed.** It nulled a module/upvalue
   binding around an indexed/field store so the store could mutate in place; with
   store failures now catchable (bad index, throwing field setter), the write-back
   that restores the binding can be skipped, leaving the variable null after
   `catch` — including a *pre-existing* corruption for Array out-of-range writes.
   Until an exception-safe variant exists (sketch: a pending-write-back journal on
   the Isolate that the error-landing path replays), stores to module/upvalue-held
   containers pay a copy-on-write clone. Golden disasm corpus regenerated
   (`arrays.dis`, `slices.dis`). *Superseded by item 37 (2026-12-06): these
   stores are made in place again, by a route that empties no binding.*

6. **`Runtime::do_file` + `get_script_path()` (E1).** `do_file(path)` runs a script
   file with its identity attached: `import` resolves in the script's own directory
   (before `add_import_path` dirs and `$PHON_MODULE_PATH`), and the new
   `get_script_path()` builtin (lib/system.cpp) reports the file whose code is
   currently executing — maintained as a stack on the Isolate, pushed around each
   module top-level and the main chunk, matching the old engine's dynamic
   `current_path` semantics (a path-less context raises). `examples/repl.cpp`
   `run_file` now uses it.

7. **Isolate globals are real (E2): `global var` + `Runtime::add_global`.** The
   parser accepted `global` but the lowerer made a plain module binding, so a
   global declared in module A was invisible to module B. The ModuleLoader now
   carries a session-wide name→slot map (`find_global`/`declare_global`, default
   implementations keep other loaders working); `global var` declares there in
   pass 1 (no shadowing module slot), reads/writes resolve through the ordinary
   GET/SET_MODULE opcodes on the shared slot vector, and the embedder injects
   values with `Runtime::add_global(name, value)` (design §11's GUI channel,
   demonstrated by repl.cpp's `host_version`).

8. **The REPL's interactive leniency #1 (design §11) is implemented.**
   `Runtime::set_interactive(true)` makes bare assignment to an unresolved name
   auto-declare a session binding — previously `x = 5` errored even
   interactively. Reads of unknown names still error. It is set by the example
   REPL and, in Phonometrica, by `Console::runCode`.
   The flag is consumed at compile time (`CompileEnv::interactive`, read only by
   the assignment arm in `lower.cpp`), and `State::run` copies it for `do_string`
   and `do_file` alike — so "file runs are never lenient" is a property of how
   callers scope the flag, not a check inside `do_file`. Both callers therefore
   enable it only around their own compile. Imported modules are lenient under no
   circumstances: the loader compiles each one with its own `CompileEnv`.

9. **Stdlib additions.** `lib/table.cpp` (new): `contains`/`is_empty`/`keys`/
   `values` and in-place `remove`/`clear` for Table — `contains` is the only way to
   distinguish a stored null from a missing key. `to_int`/`to_float` string
   parsing (raise `[Value error]` on unparseable input). List `find(xs, v, from)`.
   `ndim(Array)`. Regex `pattern(re)` accessor and `groups(m)` (the captures as a
   List, replacing the old engine's iteration over the regex object).

10. **Strings iterate (`for c in s`), by grapheme.** The ITER_INIT String arm
    materializes a List of one-grapheme Strings at loop entry (the Set precedent);
    pair form binds 1-based grapheme positions. Closes the M5 Stage 3b deferral
    for the builtin-collection path.

11. **Error traces carry the file, and a structured form.** Protos record their
    `source_path` (stamped over the compiled tree by the Runtime for file-backed
    chunks/modules); trace lines render `  at <fn> (line N) in <file>` when known
    (unchanged for path-less chunks, so existing exact-match tests still pass
    under do_string). `Error` gains a third builtin field **`frames`** (slot 2): a
    List of `{function, line, file}` Tables, innermost first, captured at first
    raise alongside the rendered `trace` — the structured surface the GUI's
    clickable trace / editor highlight needs, with no string parsing.

12. **Natives raise with the script call line.** The interpreter stamps
    `Isolate::native_call_line` before each native invocation; `raise(msg, 0)`
    (the native convention) substitutes it, so `assert` failures and stdlib
    errors report the call site instead of "(line 0)".

13. **Named functions are first-class values (closing M4 #1's remaining stub /
    M5 #6).** A generic name in value position loads a singleton native
    trampoline cell (`generic_function_value`, one per name for the process) that
    resolves the generic BY NAME on each call — so the value tracks overloads
    added or journal-retracted after it was taken, `f == g` is per-function
    identity, and calls through variables/list elements/table values dispatch like
    direct calls. The native "Function" class now derives from the closure
    "Function" class so `x is Function` covers both callable kinds. Limitations
    (documented): keyword options and `ref` promotion do not flow through an
    indirect call.

## Step-4b embedding support (Phonometrica headless statistics, 2026-07-19)

Phonometrica's step-4a native inventory (its MIGRATION_NOTES.md) identified
foreign-class field access as gap G1, blocking the statistics port (scripts read
`model.loglik`, `sound.duration`, …). Owner selected the engine-side design.

14. **Read-only fields on registered C++ classes: `rt.add_field<T>(name, getter)`
    (design §11.2 extension).** The getter is an ordinary typed callable taking
    the object (`const T&`, `T&`, or `Handle<T>`, optionally after a leading
    `Isolate&`) and returning any boxable type; the same `Thunk` machinery as
    `add_function` generates a NativeCell which is installed as a `FieldInfo`
    on the (foreign) Class — reusing the user-class accessor descriptor, with
    no instance slot and no `instance_size` impact (`add_foreign_field` /
    `find_foreign_field` in object/class.*). `GETFIELD` on a non-instance cell
    whose class is `CLASS_FOREIGN` resolves the field by **base-chain lookup**
    (a foreign subclass inherits by lookup, not layout copy — the boxed payload
    upcasts under single non-virtual inheritance) and routes through the getter
    via `vm_call`, exactly like an accessor'd user field. `SETFIELD` on a known
    foreign field raises "[Name error] … is read-only"; an unknown name raises
    the usual has-no-field error — both catchable. Duplicate field registration
    throws eagerly (releasing the not-yet-adopted env cell — the ASan-caught
    leak on the error path is fixed). GETFIELDRAW routes identically (no script
    accessor bodies can exist on a foreign class). Field setters are deliberately
    NOT provided — every Phonometrica field surface is read-only (mutation goes
    through natives); revisit only if a real embedding needs `obj.field = x`.
    Tests: test_embed.cpp "read-only fields on a registered class" (getter
    routing, computed fields, Handle-parameter getter, catchable name/read-only
    errors, duplicate-registration throw) and "a foreign subclass inherits its
    base's fields by chain lookup". 396 cases green under normal/ASan/TSan.

15. **`String::is_letter(char32_t)` (old-String API parity, M1 #6 family).** Used by
    Phonometrica's formula tokenizer for non-ASCII identifier characters (ASCII is
    classified inline at the call sites). Implemented as ID_Start minus '_' over the
    engine's Unicode ID-property tables — ID_Start ≈ the letter categories plus Nl,
    the right notion for identifier-shaped names; the old utf8proc Lu..Lo test and
    this differ only on exotic corners no formula name hits.

16. **Embedding findings from the Phonometrica statistics port (recorded, not yet
    changed):**
    - *Per-generic ref-mask uniformity blocks a real old-engine overload set.* The
      old app registered `append(ref DataTable, List, String)` alongside the stdlib
      `append(ref List, item)` / `append(ref String, suffix)`. Under the new engine
      a registered-class reference is identity (mask 0) while the stdlib methods
      mark parameter 1 as write-back (mask 1) — `add_method` rejects the mix
      (AddMethod::RefMaskConflict). The 4b host names the table natives
      `add_column` instead; the cutover either keeps such renames or the engine
      moves to per-method (or per-first-arg-class) ref-masks. (§4 uniformity was
      chosen for call-site promotion simplicity — revisit with a design note.)
    - *A registered class name shadows a same-named factory generic at compile
      time* (`class_by_name` resolves before generics), so the old `add_constructor`
      pattern cannot be emulated by naming a factory after the class: `Prior()`
      parsed as forbidden construction. Idiom: class "PriorSpec" + factory generic
      "Prior" (the example REPL's make_point already did this; now recorded as THE
      pattern for old constructor-styled natives).
    - *`RuntimeError` is not a `std::exception`*: an embedder's catch-all does not
      catch it; a missed catch turns an ordinary uncaught script error into
      std::terminate. phon_repl and the 4b host both catch it explicitly — worth a
      doc note (or deriving from std::exception) before more embedders appear.

## Step-5 cutover support — polymorphic handle casts (Phonometrica roadmap E4/G5, 2026-07-20)

Phonometrica's step-4a inventory (its MIGRATION_ROADMAP.md, item E4) identified the
last blocker for registering the app's VFS class hierarchy (A2): the app holds its
documents in `Array<Handle<Element>>` containers, passes subclass handles to
`Document`-typed natives, and downcasts them with the old engine's unchecked
`recast<T>`. The boxed-payload layout already permits this under single non-virtual
inheritance (a base subobject sits at payload offset 0 and `box_value_offset` is
alignment-only, so it is identical for base and derived — core/cell.hpp), and typed
dispatch already accepts a derived cell for a base-typed parameter (proven by the
test/stats_host Dataset→DataTable path and test_embed's field-chain case). E4 adds the
two *explicit C++ handle primitives* that were still missing.

17. **`Handle<Derived>` → `Handle<Base>` upcast (implicit converting constructor) and
    `handle_cast<Derived>(Handle<Base>)` checked cast (core/handle_cast.hpp).**
    - The converting constructor on `Handle<T>` (core/handle.hpp) is enabled only when
      `U` strictly derives from `T` (`std::is_base_of_v<T, U> && !is_same`); it
      `static_cast`s the payload to the base subobject (offset 0) and retains the same
      box. Implicit, so a `Handle<Derived>` flows into a `Handle<Base>` slot or an
      `Array<Handle<Base>>` element with no ceremony. A `static_assert` pins the
      box-offset equality (equal alignment) the layout argument depends on.
    - `handle_cast<D>(Handle<B>)` is one call for both directions. Upcast (or `D == B`)
      delegates to the retaining ctor with no runtime check. Downcast (B a strict base
      of D) checks the cell's **dynamic** class through the engine class registry
      (`is_a` on `get_class(cell->class_id())`) — not C++ RTTI, so it works for the
      non-polymorphic plain classes `add_class` registers — and returns an **empty
      Handle** when the object is not actually a `D`. This is the safe replacement for
      the old unchecked `recast<T>` (which produced a mistyped handle on a wrong cast,
      the misleading `if (auto q = recast<...>())` sites A2 fixes). Null in → null out
      both ways.
    - Mirrors the old poly-box seam's `operator Handle<Base>`
      (phon/runtime/typed_object.hpp) so A2's swap is `recast<T>` →
      `handle_cast<T>` plus implicit upcasts at the container/parameter sites.
    - Test: test_embed.cpp "polymorphic handle upcast, checked downcast, and
      base-handle containers" — same-cell/shared-refcount upcast, dynamic class
      preserved through a base handle, successful and null-returning downcasts,
      null-in/null-out, and an `Array<Handle<EmbedPoint>>` holding an `EmbedPoint3`
      whose element still reports its derived class and downcasts selectively. 397
      cases green under normal/ASan/TSan (leak-balanced: `g_points_alive` returns to
      its baseline).

## Step-5 cutover support — Runtime::call + output hooks (Phonometrica roadmap E1/E3, 2026-07-20)

The GUI cutover (roadmap A4) needs two Runtime seams the old engine had and the new one
lacked: a way for C++ to call a script function value (Project::emit_signal invokes the
signal system's `emit`), and redirectable print/error/clear-output sinks the GUI console
swaps in.

18. **`Runtime::call` + function/global accessors (roadmap E1, gap G2).**
    - `Runtime::call(const Variant &fn, const Variant *args, int nargs)` calls a
      script-callable value and returns its result. It works whether or not a script is
      already running on the session: the new `call_from_host` (interpreter.hpp) routes
      to `vm_call`, which now bases its frame at the stack root when `iso.frames` is
      empty (the idle host-boundary case) and above the caller's registers otherwise.
      This one change lets `vm_call` also drive a *native that re-enters the VM* — a
      named-function value's dispatch trampoline — from an idle session, which the old
      `run_callable` native path could not (it pushed no frame, so the trampoline's inner
      `vm_call` hit an empty frame stack). `run()`'s stop_depth is the frame count at
      entry, so termination is correct in both modes. When Runtime::call owns the run it
      manages the isolate/collector context and unwinds on an uncaught error like
      State::run; re-entrant, it leaves that to the outer run. Indirect-call limits from
      item 13 (no keyword/ref flow) are documented on the API.
    - `Runtime::get_function(name)` returns the first-class value of a named generic (null
      if undefined) — how C++ reaches a script-defined top-level function such as `emit`.
      `Runtime::get_global(name)` is the inverse of add_global (also resolves `global
      var`), null for a non-global.
    - Hardening surfaced by the ASan gate: `generic_function_value`'s per-name singleton
      map is now a deliberately never-destroyed heap root (a value-typed static ran its
      destructor before LSan's exit check, orphaning the process-lifetime cells and
      reporting each as a leak). A legitimate function value — script `var f = g` or the
      new get_function — is now clean under ASan. The non-callable guard in Runtime::call
      throws a message-only RuntimeError (null error value) so a catcher releases nothing.

19. **Output redirection hooks (roadmap E3, gap G4).** The Isolate carries three
    settable sinks — `output_hook`, `error_output_hook`, `clear_output_hook` — plus
    `write_output`/`write_error_output`/`clear_output` that route to them or fall back to
    stdout/stderr (clear: no-op) when unset. The `print` builtin now writes through
    `iso.write_output`. Runtime exposes `set_output_hook`/`set_error_output_hook`/
    `set_clear_output_hook` and the host-side emitters `print`/`print_error`/
    `clear_output`, so the GUI console (phon/gui/console.cpp) and the statistics printers
    reach the same sink. Mirrors the old Runtime's print/show_error/clear_output seams.

    Tests (test_embed.cpp): "Runtime::call invokes a script function from C++" (named-fn
    fetch + call, a boxed foreign-class argument the script reads a field off, null
    get_function, non-callable throw, uncaught-error propagation + session still usable,
    a re-entrant native→script call, add_global/get_global round-trip) and "output hooks
    redirect print, error output, and clear". 399 cases green under normal/ASan/TSan.

## Step-5 cutover support — Table dot-sugar + RuntimeError std::exception (Phonometrica roadmap E2/E5, 2026-07-20)

The GUI cutover (roadmap A4) injects a `phon` namespace whose members are read and
called with dot syntax (`phon.get_version()`, `phon.settings = {...}`,
`phon.project.save()`). The owner chose the smallest-delta option: a Table injected via
add_global, with dot-access sugar on Tables (verified necessary — dot-access on a Table
previously raised "value has no fields"). The RuntimeError std::exception change (G6c)
and the G6a ratification below were decided in the same pass.

20. **Table dot-sugar: `t.name` reads/writes the string key "name" (roadmap E2, gap G3).**
    GETFIELD on a Table looks up the field name as a string key; a **missing key raises
    `[Key error]`** (`t["name"]` returned null until 2026-12-23, see "Missing keys of a
    Table"). SETFIELD on a Table mirrors SETINDEX exactly: a reference
    value is written through its box (no detach), otherwise the CoW table detaches if
    shared and the possibly-new table is written back to R[A]. A function-valued key is
    callable as `t.f(...)`; nested reads chain (`a.b.c`). This reproduces the old app's
    `phon.*` syntax with no new object kind.
    - **CoW caveat for A4 (important).** Table is a value (CoW) type. A top-level field
      write on a *global* table persists (the compiler stores back to the global slot —
      verified: `phon.settings = {...}` works). But (a) a **nested** write
      `a.b.c = x` does NOT persist — the inner table detaches and writes back to a temp,
      not the outer container; this is the SAME pre-existing limitation as nested INDEX
      writes `a["b"]["c"] = x` (references.md §7), not new to dot-sugar.
      **(a) NO LONGER HOLDS as of item 35 (2026-07-26): nested writes persist.** The rest
      of this caveat stands. And (b) any field
      write to `phon` detaches it (its refcount is ≥2 via the global slot + the transient
      GETGLOBAL register), so C++ must **re-fetch `phon` via get_global rather than cache a
      Handle** across script runs — the injected namespace does not stay pointer-stable
      through script mutation the way the old reference-typed Module did. The app already
      re-reads settings after a script run (settings.cpp), so this fits, but A4 must not
      hold a long-lived C++ Handle to the phon table expecting to see script writes.
      (If pointer-stable shared mutation is later required, that argues for a dedicated
      reference-typed namespace object — roadmap E2 option (b).)
    - Implementation note: the key Variant is built with `Variant(kname.to_value())`, not
      `Variant::make` — `Variant::make<String>` pulls `detail::variant_from<String>`
      (native_traits.hpp), which interpreter.cpp does not include (it linked only by
      incidental instantiation under -O2, and the TSan build caught the undefined
      reference).

21. **`RuntimeError` derives from `std::exception` (roadmap E5/G6c).** An embedder's
    `catch (std::exception &)` now catches an uncaught script error instead of letting it
    reach std::terminate (the "missed catch → fake segfault" the 4b host hit). `what()`
    returns the message bytes (built in the constructor so what() stays noexcept and the
    pointer stays valid for the exception's lifetime). The three aggregate-init sites use
    the added `(String, int, Value)` constructor unchanged. Safe: the interpreter's
    run-loop catches RuntimeError/ScriptError explicitly (no bare `catch(std::exception)`
    around natives); the only std::exception catchers (regex, embedder bindings) are not
    re-entrant VM paths. A native that BOTH catches std::exception to convert C++ errors
    AND re-enters the VM would now also catch a propagating RuntimeError — such a native
    should catch RuntimeError explicitly first; none exists today.

**Owner decisions recorded (no engine change):**
- **G6a — ratify the rename policy.** Per-generic ref-mask uniformity stays; native
  overload sets that would mix ref-shapes under one name (the old `append(ref List, …)` +
  `append(ref DataTable, …)`) are renamed at A3 (4b already used `add_column`). No move to
  per-method ref-masks.
- **S6** (structural equality for value-class instances) and **L5** (field compound
  assignment `o.f += 1`, which also blocks `t.a += 1` on a dot-sugared Table) are
  **deferred** — no shipped script needs S6, and L5 is an ergonomic wart, not a blocker.

Tests (test_embed.cpp): "Table dot-sugar reads and writes string keys" (dot read/write,
member call, nested read, missing-key [Key error] vs null index, injected-namespace
global with a callable member + assignable field) and "an uncaught script error is
catchable as std::exception". 401 cases green under normal/ASan/TSan; the ported
test/engine suite (phon_repl) and the frequentist statistics suite (552/552, phon_stats
rebuilt against this engine) re-verified.

## Step-5 cutover support — String/File wide + rich-File parity (Phonometrica roadmap A1 stage 1, 2026-07-20)

Closing the base-type API gaps the app relies on, so the A1 base-type swap (the app
linking this engine instead of the old one) needs no String/File rewrites. Found by
surveying the app's direct usage against this engine's String/File.

22. **`String::to_wide`/`from_wide` + the `std::wstring` ctor (old Phonometrica parity).**
    `std::wstring` is UTF-16 where wchar_t is 2 bytes (Windows) and UTF-32 where it is 4
    (POSIX); the conversions branch on `sizeof(wchar_t)` at compile time (surrogate pairs
    on the 2-byte branch, one unit per code point on the 4-byte one), reusing the same
    `unicode::` decode/encode as to_utf16/to_utf32. The app uses `path.to_wide()` /
    `String::to_wide(mode)` and `String(some_wstring)` in its wide OS-path code (~23 sites,
    almost all under PHON_WINDOWS — the Windows build needs them, Linux compiles but does
    not exercise them). Test: test_string.cpp "to_wide / from_wide round-trip".

23. **`File` rich surface: `Mode` enum, path-opening ctor, `format()` (old parity).** The
    engine File was a thin FILE* wrapper (the script surface opens via `open_file`); the
    app's direct C++ I/O instead does `File(path, File::Write, Encoding::Utf8)` and
    `file.format(...)`. Added: `enum Mode { Read, Write, Plus, Append, +Plus variants }`
    (bit flags, `mode & Read` works); `explicit File(const String&, Mode = Read, Encoding
    = Undefined)` which opens via os_open_file (throwing std::runtime_error on failure —
    it is a standalone object with no Isolate), sets writable, and on a byte-0 read
    BOM-sniffs the encoding (UTF-8 default), a non-Undefined `enc` forcing it for a
    BOM-less file — writing stays UTF-8, no BOM; and `void format(const char*, ...)`
    (vsnprintf → write). `Encoding` gained an `Undefined` sentinel (ctor "auto-detect"
    only; never stored — encoding_name handles it). The app's `File::path()`/`File::size()`
    turned out to be Document::path()/container .size() false positives — not File gaps.
    Test: test_file_encoding.cpp "the path-opening ctor writes with format() and reads
    back" (write via format, read-back with auto-detect, open-failure throw).

403 cases green under normal/ASan/TSan.

## Step-5 cutover support — filesystem app parity (Phonometrica roadmap A1 stage 2, 2026-07-21)

At the A1 flip the app stops compiling its own phon/utils/file_system.cpp and includes
this engine's base/file_system.hpp instead (both define `phonometrica::filesystem::*`,
so two implementations cannot coexist in one binary — the engine's, being needed
internally, wins). Three app-parity changes so the app's call sites compile unchanged:

24. **`filesystem::list_directory` now returns `Array<String>`, not `List`.** Every app
    call site consumes the entry names as plain strings (plugin scan, project import,
    protocol discovery); only the stdlib `system` module wants a script List, so the
    conversion moved into lib/system.cpp's two `list_directory` bindings (an
    `entry_list` lambda boxing each name). remove_directory's recursive walk simplified
    to range-for over the container. Also added, ported verbatim from the app's
    phon/utils/file_system.cpp: **`void append(String &s1, std::string_view s2)`**
    (in-place join, used pervasively by the app's Settings paths) and
    **`String application_directory()`** (AppData/Roaming ~ Library/Application Support
    ~ ~/.config; branches on the compiler's platform macros since the engine has no
    PHON_MACOS define). base/file_system.hpp now includes core/array.hpp instead of
    types/list.hpp.

25. **A1 stage-2 parity batch (the flip itself).** Added while compiling the whole
    application against this engine; all are old-Phonometrica parity or embedder
    hygiene, none change script semantics. (a) **Qt-keyword safety**: `Proto::emit` →
    `emit_ins` (vm/proto.hpp reaches app TUs through the embedding umbrella, and Qt's
    `#define emit` mangled the declaration); grepped headers clean of
    emit/signals/slots/foreach. (b) **Handle**: `Handle(std::nullptr_t)` + `==`/`!=`
    nullptr (app compares/reset handles with nullptr pervasively). (c) **String**:
    iterator-based `mid(from,to)`/`mid(from,count)`/`rmid(to,count)`,
    `find(needle,it)`/`find(char32_t,it)`, `ifind` (+ *to out-iterator), static
    `iequals`, `icontains`, byte-range `replace(from,to,after)`,
    `replace_first/replace_last/remove_first/remove_last`, `trim_new_line`, static
    `to_float(Substring,bool*)`, `starts_with(char)`/`ends_with(char)`, and
    `operator+(const String&)`/`operator+(const char*)`/`operator+(const char*, String)`
    — the latter because under PHON_WITH_QT the implicit `operator QString()` made Qt's
    free operator+ a rival candidate and `str + "lit"` ambiguous. (d) **Match/Regex**:
    `operator bool`, `count()` (groups sans 0), `capture(n)`,
    `capture_start_iter/capture_end_iter` (byte iterators into subject()), and
    `Regex::match(subject, const_iterator)` — thin wrappers over group data (the
    query-matching engine walks subjects by iterator). (e) **File**: `write(char)`,
    static `read_all(path, enc)`. (f) **Runtime**: variadic `printf` through the output
    sink (the data_table model printers), hook getters
    `output_hook/error_output_hook/clear_output_hook` (the script view swaps sinks
    around a run and restores them), `remove_import_path` (plugin unload path).
    (g) **Variant::is<T>** (non-throwing type test via the same ArgTraits mapping as
    to<T>; plugin/protocol description walkers). (h) **add_class** now guards the CoW
    clone hook with `if constexpr (std::is_copy_constructible_v<T>)` so ABSTRACT and
    non-copyable classes register (the VFS hierarchy: Element/Document are abstract
    bases; PHON_CHECK enforces copyability for Value kind). (i) lib/system.cpp converts
    the now-Array<String> fs::list_directory to a List in its two bindings (item 24).
    Suite: 403 cases green ×3 builds; the full Phonometrica app + phon_stats compile and
    link against the engine, the ported test/engine suite passes through the app binary.

## A4 embedding support — structured backtraces at the host boundary (Phonometrica roadmap A4 chunk 2, 2026-07-22)

26. **`RuntimeError::frames` — the structured backtrace crosses the embedding
    boundary as plain host data.** The do_string/call boundary releases the
    in-flight error value and nulls `e.error` before rethrowing (the isolate's
    cells must not outlive the run), which meant the host could never render the
    script-side `e.frames` trace. `RuntimeError` now carries
    `std::vector<ErrorFrame>` (`{function, file, line}`, innermost first — no
    engine cells, so it stays valid after unwind and even after the Runtime is
    gone). Populated by the new `extract_error_frames(Value)` (vm/isolate.cpp),
    which reads the Error instance's `frames` field (slot 2) via the same
    {function, line, file} Tables `Isolate::backtrace_frames` builds; called in
    the `State::run` and `Runtime::call` (owns_run) catch blocks right before
    the value is released. Non-Error values and host-raised errors yield an
    empty vector. Consumers: the Phonometrica GUI console trace, the script
    editor's error-line highlight, and the CLI runner's stderr trace. Test:
    test_embed.cpp "a caught RuntimeError carries the structured backtrace"
    (3-frame shape, innermost-first order, lines, empty file for do_string
    chunks, `e.error` nulled). Suite: 404 cases green ×3 builds.

27. **`Runtime::do_string(code, path)` + `Runtime::disassemble(code)` (Phonometrica
    roadmap A4 closure, 2026-07-22).** (a) The two-argument do_string runs an
    in-memory chunk attributed to a source file — the saved-editor-buffer case:
    get_script_path() reports `path`, error frames carry it, and `import`
    resolves relative to its directory. Implemented by threading the path into
    the existing `State::run(source, dir, path)`; an empty path degrades to
    plain do_string. (b) `disassemble` compiles a chunk against the SESSION's
    namespace (env.loader = the session's module loader, session shell) and
    returns the listing without executing — unlike the free
    `disassemble_source`, names registered on the runtime (add_global values,
    app natives) resolve. Side effect, documented in the header: imports
    referenced by the chunk are compiled and registered; their top-levels run
    on the next do_string/do_file. Consumers: the Phonometrica script editor's
    bytecode viewer and the CLI `-l`/`-a` switches. Tests: test_embed.cpp
    "do_string with an associated source path" (get_script_path, frame file,
    empty-path degradation) and "Runtime::disassemble compiles against the
    session without running" (session global resolves, chunk not executed,
    session usable after). Suite: 406 cases green ×3 builds.

28. **Cycle-collector fix: a host-side last release of a buffered candidate no
    longer frees the cell out from under its collector (2026-07-22).** Found by
    the Phonometrica A5 gates (first GUI smoke that loaded a plugin with coding
    protocols): `Runtime::add_global` overwriting a global released the last
    reference to a Table that had been buffered as a cycle candidate during an
    earlier run. `cc_collect_deferred`'s no-collector fallback ("a buffered
    flag with no owning collector is stale") disposed the cell immediately,
    leaving the owning collector's candidate slot dangling — heap-use-after-
    free in the Isolate's final collect_until_stable. The premise was wrong:
    ~CycleCollector clears BUFFERED on all leftovers, so a set flag always
    means a live owning collector. Fix: park unconditionally (rc 0, BLACK —
    parking touches only the cell, needing no collector context); the owning
    collector's next pass disposes it. Regression test: test_embed.cpp
    "host-side release of a buffered cycle candidate parks it" (verified to
    produce the UAF under ASan with the old fallback). Suite: 407 cases ×3
    builds (normal/ASan/TSan).

29. **List comprehensions — a language addition, absent from the design docs
    (2026-07-25).** `[ Y for V in C ]`. The feature was carried as migration gap
    L2 (missing, never removed), but it is spelled with `for`, **not** the old
    engine's `foreach`: entry 2 above governs — the grammar follows
    design/design.md rather than old Phonometrica, `foreach` is on its list of
    dropped lexemes, and design §12 makes `for … in` the one iteration form. The
    keyword set is therefore unchanged at 44; the comprehension reuses the loop
    statement's spelling instead of reintroducing a keyword that would exist only
    inside brackets. (Ported old scripts replace `foreach` with `for`, exactly as
    they already do for the loop statement.) Three shapes, selected by the
    optional `if`/`else` tail:
      - `[Y for V in C]` — yield on every iteration (map).
      - `[Y for V in C if F]` — yield only when `F` holds; `Y` is not
        evaluated on a rejected iteration (filter).
      - `[Y for V in C if F else E]` — yield `Y` or `E`, so the result
        length equals the iteration count (conditional).
    The two-variable form `for k, v in C` binds (key, value) over a Table and
    (index, value) over a List, exactly as `for k, v in` does. Unlike `for`, no
    `ref` is accepted: the variable only feeds the yield expression, so there is
    nothing to write back through (a dedicated parse error, not a generic one).
    Lowering (`Lowerer::compile_list_comprehension`) reuses `compile_for_each`'s
    register layout and ITER_INIT/ITER_NEXT protocol verbatim; the body appends
    to a hidden accumulator List (NEWLIST + LISTAPPEND) that is allocated outside
    the loop's block, so `exit_block` cannot reclaim its register before the
    value is moved to the destination. It is emitted inline rather than as a
    synthesized closure, so reads of enclosing locals from the yield/filter/else
    expressions stay plain register reads instead of becoming per-iteration
    upvalue accesses.
    The parser needs only one token of lookahead — `for` is a keyword and cannot
    continue an expression, so `[a, b]` and `[Y for v in C]` are told apart after
    the first element with no backtracking. The collection takes a full
    `parse_expression`: the old engine had to stop below the conditional there,
    because its conditional was the postfix `e if c else e2` and would have
    swallowed the comprehension's own `if`; this language's conditional is the
    prefix `if c then a else b end`, so the ambiguity does not exist.
    The loop variable is one reused slot, so closures created in the yield
    expression observe its final value — identical to `for`, and pinned as such
    by the test rather than asserted as a fixed value. Tests:
    `test/engine/test_list_comprehension.phon` (16 case groups, including
    filter-before-yield evaluation counts, conditional-mode length preservation,
    non-leaking loop variables, nesting, Table/Set/String sources, and agreement
    with the explicit loops the comprehensions replace). Suite: 407 cases green.

30. **`debug` statement + `option debug` directive — restored on purpose
    (2026-07-25).** *The directive and the preference were removed on 2026-12-22,
    see "Debug statements" at the end of this file.* Both words were dropped by entry 2 as part of following
    design/design.md; the design docs describe no conditional-compilation
    mechanism at all. Restored at the owner's request, since the feature is
    genuinely useful and has no equivalent: the keyword set goes 44 -> 46.
    Unlike the comprehension spelling (entry 29), there is no existing construct
    to reuse here — `debug` marks code for *compile-time* inclusion, which no
    runtime `if` can express.
      - `debug <statement>` (one line) or `debug` ... `end` (block).
      - `option debug [= true|false]` at the very top of a file, before any
        statement; a bare `option debug` means `= true`. Options are the only
        thing allowed to precede statements, and one appearing later is a parse
        error naming the rule.
    **Compile-time, not runtime.** With debug off the body is never lowered: it
    emits no code, allocates no constants, and — the part worth knowing — is
    never name-resolved, so a switched-off body may refer to names that do not
    exist. That is the old engine's behaviour too (its `visit_debug_statement`
    simply skipped the block).
    **A `debug` block opens no scope** (`parse_block(scope=false)`), so including
    it behaves exactly as if the two marker lines were deleted, and a binding
    made in one debug block is usable from a later one (the timing idiom). This
    also keeps the two forms consistent, since the one-line form cannot introduce
    a scope.
    **Scope of the switch.** `CompileEnv::debug` carries a session default, set by
    `Runtime::set_debug` and mirrored onto the module loader so imported modules
    honour it too. A file's directive **narrows** it (`m_debug = m_debug && value`)
    and can never widen it, so an embedder that disables debug session-wide gets a
    hard guarantee no debug code compiles, whatever the individual files say.
    Otherwise the setting is per file: a script switching debug off does not
    affect the modules it imports.
    In Phonometrica that host switch is the `script_debug` preference (Preferences
    > General, "Run debug statements in scripts", default on), applied to the
    Runtime at startup in `phon/phonometrica.cpp` after `Settings::read()` — before any
    bundled script compiles — and again from `MainWindow::onEditPreferences` when
    the dialog is accepted. Because `debug` is compile-time, a mid-session change
    only affects code compiled afterwards; already-compiled chunks and cached
    modules keep what they were built with, which the checkbox's tooltip and the
    tutorial both say. `Settings::post_initialize` supplies the key for configs
    written before it existed. This wiring is not observable from the engine
    tests, so it has its own driver: `test/gui/run_smoke_script_debug.sh` runs the
    real app offscreen twice, preference on and off, and checks whether a startup
    script's `debug` line executed.
    **Directives are applied before any lowering** — a dedicated pass in
    `compile_module` ahead of pass 0, not when the statement walk reaches them.
    This is load-bearing and was a real bug first time round: pass 2a compiles
    class methods and top-level function *bodies* before pass 2b walks the
    statements, so applying the option at its statement position left every
    `debug` inside a function compiled with the previous setting. The parser
    guarantees directives are a prefix of the statement list, so the pass stops
    at the first non-directive. Regression pinned by test_debug_off.phon case 3
    ("inside a function"), which is what caught it.
    Tests: `test/engine/test_debug.phon` (8 groups, debug on) and
    `test/engine/test_debug_off.phon` (6 groups, `option debug = false`, incl. the
    never-name-resolved property), plus three `test_embed.cpp` cases for
    `Runtime::set_debug` and the narrowing rule. Suite: 410 cases green.

31. **`ClassName(args)` on a builtin class calls the factory generic of the same
    name (2026-07-25).** design §6 says constructing an instance is calling the
    class — `Interval(1, 2, "x")` — but only user classes, imported classes and the
    `Error` subtree went through `Lowerer::construct()`; every class registered by
    `add_class<T>` resolved to `NameKind::ClassObject`, whose arm in `compile_call`
    was an unimplemented stub. That is why the regex factory was spelled `regex`
    and the file opener `open_file`: lowercase workarounds for a missing compiler
    path, not naming decisions.
    The `ClassObject` arm now falls through to an ordinary generic call whenever a
    generic of that name exists with at least one method (`is_generic_name`, shared
    with `resolve`). `NEW` is deliberately **not** used: it allocates a plain
    instance via `make_instance` and would never run a foreign class's C++
    constructor, so the VM guard rejecting `CLASS_BUILTIN` in `NEW` stays exactly
    as it was. When no such generic exists the arm errors, distinguishing
    `CLASS_FOREIGN` ("no constructor is registered for class 'Annotation'" — a
    factory *could* be added) from a core type ("class 'List' cannot be constructed
    from a script" — its values come from literals and conversions).
    Consequences:
    - `regex(pattern[, flags])` is **renamed** to `Regex(...)`, with no deprecated
      alias; nothing outside the docs and tests called it. This supersedes the
      spelling recorded in migration note S2.
    - `open_file(path[, mode[, encoding]])` gains `File(...)` as the primary
      spelling; `open_file` stays registered as an alias, since `std/` uses it and
      it reads well at a call site. Supersedes migration note S4.
    - `Channel` gets `CLASS_BUILTIN` back. It had been hidden from the name
      resolver precisely to route `Channel(...)` to its generic, and the cost was a
      real bug: `Channel() is Channel` was **false**, and `: Channel` annotations
      did not resolve. Redirecting at the call site instead of hiding the class
      fixes both.
    The fall-through cannot silently turn a conversion into a construction: the
    only capitalized generic in the tree before this change was `Channel`, and no
    generic is named `Float`, `List`, `String`, `Table`, `Set`, `Array`, `Integer`
    or `Boolean`. The app's document classes (`Annotation`, `Sound`, `Dataset`,
    `Concordance`, the `*Query` types) stay non-constructible by policy — they come
    from the project, and they only gain the improved error.

32. **Declarations in `if` / `elsif` / `while` conditions — a language addition,
    absent from the design docs (2026-07-25).** `if var m = match(re, s) then`,
    and the same in `elsif` and `while`. Like entry 29 (list comprehensions) this
    is an addition rather than a restoration: the old engine had no equivalent,
    and design/design.md describes only expression conditions. Entry 2 still
    governs — **the keyword set is unchanged at 46**. `var` is already a keyword
    and cannot begin an expression, so one token of lookahead decides between the
    two condition forms with no backtracking, exactly as for the comprehension.
    **No new AST node.** `IfStatement::conds[i]` and `WhileStatement::cond` may
    hold a `Declaration`, which is already an `Ast`; the lowerer tests
    `->as<Declaration>()`, matching the idiom it uses everywhere else. This costs
    no NodeKind, no visitor method and no `test_ast.cpp` change. The one visible
    consequence is in the AST dump, where a `Declaration` and a `Variable` both
    render as `Var <name>`: the enclosing arm is labelled `Case binding` /
    `While binding` so the two are still told apart.
    **`var` only.** `const`, `local`, `global`, `ref` and `open` are parse errors
    anchored at the offending keyword. A condition binding is scoped to the branch
    it guards, so it is never a module or isolate binding and never a write
    target, and `const` buys nothing for a name that lives for one branch. An
    initializer is required, since the whole point is to bind the tested value.
    **Scoping: the guarded body, and nothing else** — not `else`, and not a later
    `elsif` condition. In `else` the variable is known null, so exposing it would
    only invite `if var m = … then … else print(group(m, 0)) end`, a guaranteed
    null dereference; carrying it across the chain would leak an earlier arm's
    name into a later condition. This matches `for` and `catch`, which already
    bind statement-scoped names. Note that the binding is a plain local even at
    module top level, where an ordinary `var` takes a module slot instead.
    For `while` the name is declared once, outside the loop, and the initializer
    is re-evaluated at the loop top on every pass — `continue` already targets the
    top, so it re-runs too. One shared register, so closures made in the body all
    observe the final value, exactly as they do for a `for` variable (entry 29 /
    `test_list_comprehension.phon` case 16). `exit_block` runs after every jump
    target so `break` lands on the `CLOSE` rather than skipping it.
    An `if` binding does **not** share a slot that way, and the asymmetry is
    intended rather than an oversight: its block opens and closes once per branch,
    so a closure made inside keeps that branch's value. There is simply no shared
    slot to observe, because the binding never outlives the branch. Pinned by
    `test_condition_decl.phon` case 10 (T10d/T10e against T10b).
    **No truthiness change was needed.** `match` returns `null` on failure and
    `null` is the only falsy non-boolean, so the motivating idiom works with the
    language as it already was. The corollary is that a source signalling
    exhaustion with `""` or `0` does *not* compose, since both are truthy. That
    caught `read_line`, which returned `""` at end of file and so would have looped
    forever; entry 33 below changes it to return `null`.
    Tests: `test/engine/test_condition_decl.phon` (11 groups), two `test_parser.cpp`
    cases (AST shape, and the rejections with their anchor columns), two
    `test_vm.cpp` cases (scope, and `while` re-initialisation), and the
    `controlflow` golden AST corpus. Suite: 417 cases green.

33. **`read_line` returns `null` at end of file, not `""` (2026-07-25).** The old
    engine and this one both returned an empty string when the cursor had reached
    the end, which made the natural read loop unwritable: `""` is truthy (entry 2's
    truthiness rule — `null` is the only falsy non-boolean), so
    `while var line = read_line(f) do` spun forever, and even a plain loop needed a
    sentinel test that could not tell exhaustion from a blank line. It now returns
    `null`, and the loop terminates on its own.
    The check is a **peek before reading**, not a test of the result, which is what
    keeps a genuine blank line distinct from the end: `"a\n\nb\n"` reads `"a"`,
    `""`, `"b"`, `null`. A last line with no terminator is still returned before the
    `null`, and an empty file reads `null` immediately.
    Only the **script** binding changed. `File::read_line()` still returns a `String`
    and still gives `""` at the end: its C++ callers (`praat.cpp`,
    `annotation_data.cpp`, `utils/text.cpp`) drive their own `at_end()` loops and
    would gain nothing from an optional. The header says so at the declaration, and
    the script binding is exactly that method plus the `at_end()` guard.
    `read_lines` is unaffected — it already looped on `at_end()`.
    This is a **behaviour break** for any script that compared `read_line(f)` to
    `""` to detect the end. Such a comparison now silently never fires; the loop
    ends anyway if it was written as a `while`, and a `repeat … until line == ""`
    would not. Nothing in `std/` or `test/` did this except
    `test_condition_decl.phon` case 3, written two commits ago against the old
    behaviour and simplified here.
    Tests: four new assertions in `test_fileio.phon` (exhaustion, the blank-line
    distinction, an unterminated last line, an empty file), plus case 3 of
    `test_condition_decl.phon`, which now needs no sentinel.

34. **By-reference iteration writes back through a `ref` parameter, and before a
    `return` (2026-07-26).** Two holes in the same lowering, both fixed in
    `compile_for_each_ref` / `compile_return`. Neither is a design change:
    design §12 already says a by-ref loop's writes "propagate back into the
    collection", and neither hole was a deliberate limit.
    A by-ref loop does not mutate the collection in place. It loads the
    collection into a loop register, makes it uniquely owned (`ITER_INITREF`, so
    boxing an element cannot disturb an alias), and puts it back afterwards. The
    write-back was emitted for a plain local, a module binding and an upvalue —
    but the `Local && is_ref` case fell through to the generic expression path,
    which dereferences into the loop register and never writes back. So
    `function f(ref xs) for ref x in xs do x *= 2 end end` silently discarded
    every write, while `xs[1] = 2` through the same parameter propagated. It now
    takes the shape already used for an index or field mutation through a ref
    (`load_object_for_write`): `DEREF` to the loop register, mutate, `SETREF`
    back. This also covers a *nested* by-ref loop, whose value variable is itself
    a reference, and a ref bound to a List or Table slot.
    Unlike a plain local, the parameter's slot is **not** emptied for the
    duration of the loop. Emptying it is what lets a uniquely-owned local skip a
    clone, and it is invisible for a local — nobody else can read that register.
    A `ref` parameter aliases another frame's storage, which must stay readable,
    so the ref case pays the clone instead, exactly as the module and upvalue
    cases already do. Reading the collection inside the loop therefore shows the
    pre-loop values (a consequence of the copy, shared with module/upvalue, not
    something new here).
    **`return` now runs the pending write-backs first.** It jumps past the loop's
    own write-back, so mutations made before it were lost — for the ref, module
    and upvalue cases alike, and a `return xs` out of a loop over a local `xs`
    returned **null**, the emptied slot. `FuncState` now carries the enclosing
    by-ref loops (`ref_writebacks`), and `compile_return` emits them innermost
    first, before evaluating the returned expression (so it sees the mutation)
    and before the finally unwind (so a `finally` sees it too). The stack is
    per-function, so a closure declared in the loop returns without touching the
    enclosing loop's write-back. `break` and `continue` need nothing: they land
    on the loop's own write-back.
    **Unchanged: the collection must be named by a bare variable.** Iterating
    `for ref x in t["k"]` or `for ref x in this.items` still mutates a copy that is
    dropped, because the write-back would have to store into a container the loop
    read from — the same one-level-deep limit that makes `t["a"]["b"] = 9` and
    `this.items[1] = 9` no-ops (references.md §7, item 20's CoW caveat). That limit
    is pre-existing and general; lifting it for loops alone would leave the odd
    situation where iterating a field writes back but assigning to one does not.
    **Still lost when an exception unwinds out of the loop**, and deliberately so
    for now: the write-back is lowered code, and unwinding does not run it.
    `throw`ing out of `for ref x in xs` discards the mutations. This is the same
    exception-safety property the whole copy-and-write-back idiom has — an index
    or field mutation through a `ref` loses its write-back the same way, which is
    also why the `emit_index_unshare` in-place-store fast path stays disabled.
    Closing it means a runtime journal of pending write-backs applied by the
    unwinder, which is the same machinery that fast path needs; it is a VM change,
    not a lowering change, and is left for that work.
    Tests: `test_refs.phon` grows two groups — write-back through a ref parameter
    (readable inside the loop, alias untouched, nested loops, Table by ref, ref to
    a Table slot) and early exit (`return` from ref/module/local/nested loops, the
    returned collection carrying the mutation, a `finally` observing it, and
    `break` still working). Suite: 417 cases green, ASan clean.

35. **A write to a target inside another container now reaches it (2026-07-26).**
    `a[i][j] = v`, `a.b.c = v`, `t["k"].f = v`, `boxes[1].rows = […]` and every
    deeper combination silently did nothing: the store mutated a detached copy of
    the inner container and the copy was dropped. So did a `ref` argument naming a
    nested element (`f(ref a[i][j])`) and by-reference iteration over a nested
    collection (`for ref x in t["k"]`, `for ref x in this.rows`). No error, no
    warning — the script simply had no effect. This was recorded as a limitation
    (item 20's CoW caveat, "the SAME pre-existing limitation as nested INDEX
    writes"), never as a decision; nothing in design.md restricts assignment to
    one level deep.
    **Why it happened.** Values are copy-on-write, so a store cannot reach into a
    container from a register that merely shares it: `SETINDEX` detaches, mutates
    the detached copy and leaves it in the object register. That is why the
    compiler already emitted a *write-back* — `SETMODULE`/`SETUPVAL`/`SETREF` —
    after a store whose object came from a module binding, an upvalue or a `ref`.
    `load_object_for_write` knew those three cases plus "a local register IS the
    storage"; anything else, including an index or field expression, fell through
    to "evaluate into a temporary", and the write-back was simply omitted.
    **The fix is one level of recursion.** `load_object_for_write` now handles an
    `IndexExpression` or `FieldAccess` object by loading *its* container the same
    way (recursively, so the chain bottoms out in a binding), reading this level
    out of it with `GETINDEX`/`GETFIELD`, and appending a step that stores the
    mutated copy back into the slot it came from. `WbStep`/`WbChain` replace the
    old `wb`/`wbidx` pair; `emit_writeback` replays the chain outermost first, so
    each level is put back into a container that is itself put back, down to the
    binding. `src` is a register read at run time, not a value captured at compile
    time, because an indexed or field store replaces its object register with the
    detached container.
    **Value semantics are unchanged**, which is the point of routing every level
    through the ordinary stores: each `SETINDEX`/`SETFIELD` detaches if its target
    is shared, so `var alias = rows; rows[1][1] = 9` leaves `alias` alone, at every
    depth. The index and key expressions are evaluated once, into registers the
    chain reuses.
    **Cost.** A nested store copies each intermediate container once (the read
    shares it, the store detaches it). `a[i][j] = v` in a loop over a list of lists
    is therefore O(row length) per element rather than O(1) — the same price the
    module/upvalue write-back has always paid, and for the same reason: the
    exception-safe alternative to `emit_index_unshare`, which stays disabled. If
    nested stores ever show up in a profile, the fix is the pending-write-back
    journal that would also re-enable that fast path, not a special case here.
    *Superseded by item 37 (2026-12-06): a nested store no longer copies any level
    when the path is the only owner.*
    **Two forms became compile errors** instead of silent no-ops, because no
    write-back can exist for them: a multi-dimensional index as the *object* of an
    assignment (`m[1,2][1] = v` — a NumArray element is a number, not a container)
    and a slice as the object (`a[1:2][1] = v` — a slice is a fresh list). A
    non-lvalue object (`f()[1][2] = v`) still mutates a temporary silently; it has
    no home to be written back to, exactly like `f()[1] = v` before it.
    **Exception safety is preserved**: a failing store aborts before its
    write-back, so the container keeps the value it had. Mutations already made in
    the same statement are lost, which is the same trade item 34 records for a
    throw out of a by-ref loop.
    **An index the write-back re-reads must be its own register.** `expr_any`
    borrows a local's register rather than copying it, which is right for an
    operand consumed immediately, but a store and its write-back read the index at
    two different times — with the assigned value's side effects, or a whole loop
    body, in between. `m[i][1] = f()` where `f` assigns `2` to `i` read row 1 and
    wrote the result back into row 2. New `expr_owned` copies a borrowed register
    into a private one (one `MOVE`, only when the operand is a bare local) and is
    used for every index a write-back revisits. It also fixes the same hazard one
    level up, which predates this item: `m[i] = f()` stored into the *new* `i`,
    contradicting the left-to-right evaluation the emitted code otherwise follows.
    The by-ref loop (item 34) now shares this machinery: its write-back *is* a
    `WbChain`, which is what extends it to a collection reached through an index or
    a field. The loop's register block is reserved up front so the collection's
    temporaries land above it, and the loop's own names are still declared after
    the collection is compiled, so `for ref xs in xs` keeps resolving the outer one.
    Tests: `test_nested_write.phon` (new, 9 groups: every base binding, three
    levels of list and of table, dot sugar, fields mixed with elements, value
    semantics at depth, compound assignment, slice stores, single evaluation of the
    index expression, references to nested elements, by-ref iteration over nested
    collections, and a failed store leaving the container intact). Suite: 417 cases
    green, ASan clean.

36. **`Runtime::from_json` — the JSON parser reachable from C++ (2026-07-26).**
    An embedder that stores data as JSON had no way to read it back except by
    running the text through `do_string`, which is wrong twice over: it executes
    whatever the file contains, and it reads the file's string literals as
    *script* literals, where `{` opens an interpolation and JSON's `\uXXXX` is not
    an escape at all. Phonometrica's own settings file was doing exactly this, so
    a preference holding a brace — `last_directory` is whatever directory the user
    last opened a file from — either changed silently ("…/corpus {2024}" read back
    as "…/corpus 2024") or made the file unparsable, on which every preference was
    reset without a word.
    `lib/json.cpp` gains `json_parse(Isolate &, const String &)` (the body the
    `from_json` builtin already used, lifted out of the anonymous namespace and
    declared in `lib/lib.hpp`), and `Runtime::from_json` wraps it with the
    host-boundary bookkeeping: it takes the isolate/collector context when no
    script is running — the same `owns_run` rule as `Runtime::call` — and on
    failure releases the `Error` value `raise` built before letting the
    `RuntimeError` out, so the embedder receives a plain `std::exception` carrying
    the message. There are no frames to unwind: a parse never re-enters the VM.
    Going through the script generic (`get_function("from_json")` + `call`) would
    have worked without any engine change, but a generic can be extended from
    script, and a data-reading path should not be overridable by the data's own
    session.
    Tests: `test_embed.cpp` — values (including a brace-laden pattern and a lone
    `{`), a `to_json`/`from_json` round trip, a malformed document raising a
    catchable error and leaving the session usable, and a valid *script* being
    rejected because nothing is executed. Suite: 418 cases green.

37. **Stores through a binding are made in place again: `Opcode::INPLACE` (2026-12-06).**
    Items 5 and 35 left every element or field store whose object is not a plain local
    paying a full copy of the container: the read that loads the object (`GETMODULE`,
    `GETUPVAL`, `DEREF`, `GETINDEX`, `GETFIELD`) shares it with the slot it came from, so
    the store detaches. A loop filling a module-level `Table`, a captured `List`, a field
    or a nested container one element at a time was O(n²) — 4.6 s for 20 000 keys, and
    `bench/scripts/maps.phon` no longer finished. That is how scripts are normally
    written, so it could not ship.
    **Not the journal.** Both items proposed re-enabling `emit_index_unshare` (empty the
    binding so the register is the only owner) behind a journal of pending write-backs
    that the unwinder replays. That keeps the hazard and adds machinery to contain it: the
    binding really is empty for a while, so every path out of the store — a raise, a
    setter running script, a nested frame — has to be shown to restore it, and the journal
    needs a frame discipline of its own. The approach taken empties nothing, so there is
    nothing to restore.
    **What it does.** The lowering is unchanged except for one instruction: `INPLACE A B`
    is emitted immediately before a store whose object came through a write-back chain
    (`emit_inplace`, at the four store sites and the field store), where B is the number
    of write-back instructions that follow the store and A the first dead register. At
    run time the handler reads the chain *from those write-back instructions* — they
    already name, for every level, the register holding it and the slot it goes back to —
    and checks each level: its home (module slot, upvalue slot, referent, list or table
    element, field slot) must still hold the very cell its register holds, and that cell
    must have exactly those two owners. When every level passes, the copy the ordinary
    sequence would make cannot be told apart from mutating the original: no one else can
    see the original, and the write-backs would install the copy in the homes it replaced.
    So the registers release their references, the store runs on the innermost home —
    now the sole owner — and `ip` skips the write-backs. When any level fails, INPLACE
    does nothing and the ordinary store and write-backs run as before.
    The stores themselves were factored out of the dispatch switch into `store_index`,
    `store_indices`, `store_slice` and `store_field`, which take the slot to mutate, so
    the ordinary opcodes and INPLACE share one implementation.
    **Value semantics are preserved by construction**: a real second owner — an alias
    taken before the loop, or by the assigned value's own expression after the path was
    read — makes the count three, and the ordinary copy-on-write sequence runs. A level
    that is a `ref class` instance has identity: it is meant to be shared, so neither it
    nor the levels outside it need a single owner, only homes that still hold what was
    read. This also removes a copy item 35 did not mention: `objs[i].n = v` on a list of
    ref objects copied the *list* on every store, to write the same pointer back.
    Storing a path's root into itself (`o.items[1] = o`, `o` a local) is excluded
    explicitly, since the root register and the value register are then the same and the
    count does not show it; it stores a copy, as before.
    **Accessors still run.** A field with a getter or setter is not a slot: a level
    reached through one fails the check, and a store whose own target has a setter is not
    attempted, because the setter is script and could reach the path mid-store. Nothing
    else runs script during a store (hashing and equality are native and `noexcept`).
    **Leftover temporaries.** A register the compiler has freed keeps its value until it
    is reused, and a stale copy of the container counts as an owner. `t[k] = t[k] + 1`
    leaves one from its own right-hand side; a read in an earlier statement, or in a
    caller, can leave one too, and whether it survives until the store depends on how
    many registers the statements in between happen to use. So when a level fails only
    because of an owner too many, the handler clears the registers known to be dead —
    the current frame's from A up, and everything above the frame's window that an outer
    frame still spans — and checks once more. This runs only on that failure, never on
    the fast path. (Frames overlap: a callee's window starts inside its caller's. The
    first version cleared "each suspended frame's registers above its callee's window",
    which are live registers of deeper frames.)
    **Exception safety**, the reason item 5 exists, now holds without qualification, and
    one older hole is closed with it. No home is emptied before the store's operands are
    validated, so a caught error finds every binding as it was. The ordinary `SETINDEX`
    on a List took the list out of its register *before* the bounds check, so a failed
    `xs[99] = 1` on a plain local left `xs` null after `catch` (a module binding was
    protected only by the write-back being skipped). `store_index` now checks first.
    **When the path is read** was left alone by this item and changed by the next one.
    **Not changed either:** by-reference loops (item 34) keep their own write-back, still
    lost on unwind; `ref` arguments naming an element are untouched.
    Golden disassembly (`arrays.dis`, `slices.dis`) regenerated: one `INPLACE` before each
    store through a module binding, nothing else moved.
    Tests: `test_inplace_store.phon` (fills through every kind of path, aliases of every
    level, failed stores on each binding kind including the plain local, accessors on the
    path, self-stores, leftover temporaries); `test_vm.cpp` exposes a container's address
    to the script and checks it is unchanged across a store through each kind of path,
    and changed exactly once when an alias exists. `test_cow_binding.phon` and
    `test_nested_write.phon` pass unchanged. Suite: 419 cases green, ASan + UBSan clean.

38. **A store reads its container after the assigned value (2026-12-06).**
    `t[k] = f()` read `t` first, evaluated `f()`, stored into what it had read and wrote
    that back. For a module binding or an upvalue the read is a copy of the binding, so
    anything `f` stored into `t` in the meantime was overwritten by the write-back, with
    no error. A memo table filled by a recursive function —
    `memo[n] = fib(n - 1) + fib(n - 2)` — ended up holding one entry, and the function
    quietly ran in exponential time (`fib(20)`: 21 891 calls instead of 39). A plain
    local did not lose anything, because its register is the storage and is read at the
    store; so the same statement meant two different things depending on where the
    variable was declared. Nested targets lost the inner stores for a local too
    (`xs[i][j] = f()` read `xs[i]` early). Nothing in design.md asks for this: it was a
    consequence of how the write-back idiom was lowered, not a decision.
    **The order now**, for every assignment to an element or a field, is: evaluate what
    the target evaluates, left to right (a root that is an expression, then each index
    on the path, then the final index or slice bounds); evaluate the value; read the
    path; store; write back. Nothing can run between the read and the write-back, so
    there is no snapshot left to go stale. `load_object_for_write` is split accordingly
    into `prepare_path`, which evaluates the keys into registers of their own and
    reserves one register per level, and `read_path`, which emits the reads and builds
    the write-back chain (`WritePath` in `compile/lower.cpp`). The by-reference loop and
    `ref` arguments still call the two back to back.
    **Compound assignment** has to read the element before the value (`t[k] += f()` adds
    to what `t[k]` held when the statement started), so it reads the path, fetches the
    element, clears the path's registers, evaluates the value, and reads the path again
    for the store. The stores `f` made to other elements are kept; a store it made to
    the same element is replaced, exactly as for a local. When the value is a literal or
    a variable — it cannot run code — the single read serves both and nothing extra is
    emitted, which covers `counts[k] += 1`.
    **What a script can observe besides the fix:**
    - A path that does not exist (`t["missing"][1] = f()`, an out-of-range row) used to
      raise before `f()` was called; it now raises after. The container is unchanged
      either way.
    - A getter on the path (`obj.prop[i] = f()`) now runs after `f()`, not before.
    - A value that rebinds the variable (`t[k] = g()` with `g` assigning `t`) now stores
      into the new container instead of resurrecting the old one over it.
    Index expressions are unaffected: they are still evaluated once, before the value, in
    source order.
    **It also removes a copy.** The caller no longer holds the container in a register
    while the value is evaluated, so a callee storing into the same container finds a
    single owner and item 37's in-place path applies to it. A recursive fill is linear.
    Golden disassembly (`arrays.dis`, `slices.dis`) regenerated: each store through a
    module binding now reads `GETMODULE` after its operands, immediately before
    `INPLACE`; nothing else moved.
    Tests: `test_inplace_store.phon`, section "the container is read after the assigned
    value" (memoized recursion at module scope, a captured table stored into by a closure
    and by its value, stores at every depth made while the value is evaluated, rebinding
    through a module variable and through a closure, compound assignment, evaluation
    order of the target, a missing path). `test_vm.cpp` checks a recursive fill makes no
    copy. `test_cow_binding.phon` and `test_nested_write.phon` pass unchanged. Suite: 419
    cases green, ASan + UBSan clean.

39. **The cycle collector frees a pass's garbage at the end of the pass (2026-12-06).**
    `collect_white` freed each condemned cell as soon as it had walked its children.
    That is how Bacon & Rajan write CollectWhite, and it is only sound if garbage is a
    tree. It is a graph: a condemned cell can be reached a second time in the same pass,
    and the second visit decides what to do by reading the cell's color — from memory
    that had just been freed. Two ways to get there, both ordinary:
    - *a cell with two condemned parents* (two closures of a cycle capturing the same
      variable; two nodes of a cycle pointing at a third);
    - *a candidate root that is also a child of another root's subgraph* — the collector
      walks it once as a root and once as a child, in whichever order the buffer has
      them.
    The smallest script is a local function that calls itself and also captures a
    container: the closure and the box holding it form the cycle, and the container was
    buffered as a candidate when the frame's register let go of it.
    While the freed header still reads BLACK the second visit returns and nothing shows.
    Once the allocator has written its own bookkeeping over it, the color is whatever
    those bits spell, and the collector acts on it. Observed: a Release build of the unit
    tests segfaulted at Isolate teardown, and ASan reports the read itself
    (heap-use-after-free in `collect_white`). Which wrong branch the Release build took
    was not traced. It was found because a test for item 38 happened to use a recursive
    closure; it is unrelated to stores, and the engine at `cb33cce`, before items 37 and
    38, fails the same way on a script that stores nothing.
    **The fix** is the usual one: `collect_white` paints the cell BLACK, walks its
    children and *records* it; `CycleCollector::collect` frees everything recorded once
    the last root has been walked, in the order recorded (children first, as before),
    still bypassing finalizers and using the shallow `gc_free` hook. A second visit now
    finds a BLACK cell with a live header and stops. The list is reached through a
    thread-local pointer because `Class::trace` takes a plain function pointer; it is
    saved and restored around the phase, so a nested `collect` would be harmless,
    though nothing triggers one today. The cost is one pointer per freed cell for the
    duration of the pass.
    Not changed: a GREEN child's finalizer still runs during the walk, as before.
    Tests: `test_cycle_collector.cpp` gains three cases — a node shared by two garbage
    parents, and a garbage candidate reachable from another candidate, in each buffer
    order; `test_gc.phon` gains the recursive local function and two mutually recursive
    closures sharing a table. The node counts are right with or without the fix, so it
    is the ASan build that guards this: with the old `collect_white` it fails on the
    first of the three. `test_inplace_store.phon` gets back the recursive-closure memo
    case that item 38's first draft had to drop. Suite: 422 cases green, ASan + UBSan
    clean.

## Value equality and indirect `ref` arguments (2026-12-20)

1. **`==` compares values by content** (design §5, §7: value types have value semantics). `value_equivalent`
   (`object/value_ops`) is the equality of `==`/`!=`: numbers by value, the elements of a List, the values of a Table
   and the members of a Set compared recursively with the same rule, Arrays by shape and values (their existing hook),
   instances of a value `class` field by field (new `instance_equals_hook`, same class only). A `ref class` instance has
   no hook and equals only itself. A collection that contains itself is compared to a bounded depth (1000), beyond
   which only identity counts. `contains`, `find`, `find_back` and `remove` on lists use the same equality.
2. **2 and 2.0 are the same key.** `value_hash` hashes a Float with an integral value in the 48-bit Integer range like
   that Integer, and `value_equals` compares numbers by value, so `{2: x}[2.0]` finds `x` and `{2, 2.0}` has one
   member (as in Lua 5.3+ and Python). NaN keeps its bit identity as a key; `value_equivalent` makes it unequal to
   itself for `==`.
3. **Set equality** is same size plus, both ways, a member that compares equal: hashing finds it first, then a linear
   search, since members hashed by identity (a List, a Table) can be equal without being the same member.
4. **Indirect calls promote every lvalue** (references.md §6.2). `emit_maybe_promote_arg` promoted only a local
   variable: a module or captured variable, `c[i]` or `o.field` passed to a `ref` parameter of a `local function` or of
   a function held in a variable lost the write-back. These lvalues now get `LOADNULL; MAYBEBOX; JMPF` (MAYBEBOX turns
   the null into a reference exactly when the callee marks the position `ref`) followed by the direct-call promotion
   or a plain load. No new opcode.
   Tests: `test_value_semantics.phon` (copies and equality of every value type), indirect-call cases in `test_refs.phon`.

## `const` everywhere, `open_file` and `open` removed (2026-12-21)

1. **A `const` is never rebound.** The lowerer checked const-ness for function locals only: a top-level `const` (a
   module binding), one captured by a closure (an upvalue), one imported with `import M for X` and a `global const`
   could be reassigned with `=` or a compound operator. Module bindings now record their const-ness
   (`ModuleNamespace::constants`, also read by importers), the loader records it for globals
   (`set_global_const`/`is_global_const`), and upvalue resolution carries it from the captured local. Passing a const to
   a `ref` parameter is an error too (`this` excepted). Element writes (`L[1] = x` on a const list) are unchanged:
   `const` makes the binding immutable (design §5), not the value.
2. **`open_file` is gone; `File(path[, mode[, encoding]])` is the only spelling.** The A4 section above kept it as an
   alias of the factory; one name per operation is clearer. Naming rule now stated in the scripting docs: a function named after a
   type makes a value and has no side effect, a `create_` function also adds its result to the project, the disk or
   the screen (`Query` vs `create_query`).
3. **`open` is no longer a keyword.** `open class` / `open function` were parsed and recorded, but sealing was never
   enforced (classes and generics of other modules could be extended without them) and no call was devirtualized.
   Rather than document a modifier with no effect, it is removed: the scanner, parser, AST, `ClassDef`,
   `add_user_class` and `GenericFunction::sealed` lose it, and modifiers are now `local`/`global` then `ref`.
   `CLASS_SEALED` stays on builtin classes as a marker, not enforced yet. `open` is an ordinary identifier again.
4. **A builtin class other than `Object` and `Error` (or a subclass of `Error`) cannot be a base class.** `class X is
   Integer` used to be accepted, and gave instances that were `Integer`s with no number in them, so every function on
   integers failed on them. The lowerer now refuses a `Concrete` base (a builtin or registered C++ class) outside
   these two trees, with a Type error at the `is` clause. Test in `test_vm.cpp`.
5. **Accessors follow one rule.** A property that takes no argument and does no work is a read-only field, one that
   takes an argument (or computes, or searches the project) is a `get_` function, and the core value types, which
   have no fields (on a Table the period reads a key), keep bare-noun functions (`len`, `keys`, `values`, `first`).
   Hence `m.group_count`, `m.groups`, `re.pattern` and `f.encoding` are fields now (`register_field`), and `group`,
   `group_start`, `group_end` are `get_group`, `get_group_start`, `get_group_end`. In the application,
   `get_layer_count(annot)` is gone (`annot.nlayer`), and `nrow(t)`/`ncol(t)` also accept a dataset or a concordance.
   Rule stated in the reference introduction of the scripting docs.

## Class methods, typed fields and the language fixes of the docs audit (2026-12-21)

1. **The method set is enforced, and its hooks work.** A class may only define `init`, `to_string`, `get_item`,
   `set_item`, `iterate` and `next` (design §5.6); any other name is a compile error that points to an ordinary
   function, and each hook's arity is checked. `x[i]` / `x[i, j]` on an instance call `get_item`, `x[i] = v` calls
   `set_item`, which, like `init`, returns `this` implicitly (a `return` with a value is refused) so the VM writes
   the possibly detached instance back to the target, keeping value semantics and the write-back chain of nested
   stores. `for` on an instance calls `iterate()`, whose result is walked instead (a collection, or an iterator);
   an iterator is an instance with `next()`, called once per element until it returns null (lazy, so `break` stops
   it). `next` advances its object's state, which a value class would lose, so ITER_INIT requires a `ref class`.
   `local field`s stay, reachable from these methods and from field accessors. Tests in `test_class.cpp`; the tests
   that used other method names (`sum`, `deposit`, `put`, `get`) were rewritten.
2. **`init`**: a bare `return` now yields the instance (it yielded null), and `return value` is a compile error.
3. **Typed fields are checked** on every store, the default included: a value must be of the declared type or
   null. `FieldInfo::type` was advisory.
4. **`obj.field op= v`** is lowered like an indexed compound assignment (it was a compile error).
5. **`global` inside a function** is a compile error (it silently declared a local); **`M.x = v`** on an imported
   module gives a clear error instead of *undeclared name 'M'*.
6. **Sets** get `Set()`, `Set(list)`, `contains`, `insert`, `remove`, `is_empty` and `clear` (`ArgTraits<Set>`).
   `unite`, `intersect` and `subtract` on two sets, which return a set, and `is_subset` were added on 2026-12-23.
7. **`PHON_MODULE_PATH`** is split on `;` on Windows, where `:` would cut `C:\…`.
8. **Typed options are checked.** An option's type was ignored (options do not dispatch), so
   `f(x, unit = 3)` with `unit as String = "ms"` ran. The option prologue now emits `CHKOPT` after
   the default: the value, given or defaulted, must be of the declared type (or a subtype) or null,
   as for a typed field; error *option 'unit' expects String, not Integer*. Test in `test_class.cpp`.
   The type is resolved by `type_ref`, like that of any parameter (2026-12-22, F4 of the external audit). It was
   evaluated as an expression, so a parameter named like the type (`f(String, u as String = "ms")`) or a variable used
   as a type switched the check off. A name that is not a type is now a compile error.

## References after the external audit (2026-12-21)

1. **A copy made after a reference is independent.** The box of an element, a table value or a field outlived the call
   or the `for ref` loop it was made for, and stores went through it before the container was detached: after
   `for ref x in a`, `b = a; b[1] = 5` changed `a` too. Stores now collapse a spent box first, and `list_clone`,
   `table_clone` and `instance_clone` copy its plain value. For the refcount of a box to tell whether it is spent, the
   compiler clears the registers of a by-reference loop and of a reference path (`reg_clear_to`), `land_on_handler`
   those of the interrupted `try` body (closing captured variables first), and the cycle collector finalizes a buffered
   cell when its refcount reaches zero; only its memory waits for the next pass.
2. **A named function used as a value is dispatched at the call site** (`invoke_value`), like a direct call. Its
   trampoline hid the `ref` mask, so `var f = increment; f(n)` crashed, `var push = append` lost the change, and options
   were packed into a table. The trampoline still serves calls from C++.
3. **A `ref` parameter always holds a reference.** `setup_callee_frame` boxes a plain value, for `spawn`, native
   callbacks (`parallel_map`), splat calls and `get_item`/`set_item`, which all crashed. The change is discarded.
4. **A `const` (or `M.x`) can be passed by value in an indirect call.** The check added with `const` everywhere was made
   at compile time, before the callee was known: `show(LIMIT)` was refused when `show` was a `local function`. The new
   opcode `NOREF` checks at runtime, and also covers a local `const`, which such a call could rebind.
5. **Values sent to another thread contain no reference** (`do_transfer`): a list sent after a `for ref` loop shared its
   boxes with the receiver.

Tests: `test_ref_lifetime.phon`, `test_cycle_collector.cpp`.

## Types, private fields and integer range after the external audit (2026-12-22)

1. **A reference does not bypass the type or the privacy of a field** (F3). See `design/references.md` §7. In an
   accessor and for a private field, `this.f` can be passed by reference (`PROMOTEFIELDRAW`), as it can be assigned.
2. **The types of the parameters are checked in every function** (F5). A `local`, nested or anonymous function is not
   dispatched, and its annotations were ignored. Its proto now lists its typed parameters (`param_checks`), which
   `check_arguments` verifies when it is called, whoever the caller is, with the rule of dispatch: the declared type or
   a subtype, and `null` only for a parameter without type (an option or a field accepts it). An unknown type name in
   such a function is now a compile error. The check comes before the arguments are staged: a refused call used to leak
   them. For a worker thread, `freeze_reachable_constants` resolves the classes beforehand.
   Not covered, as before: the types of variables and of results.
3. **No integer wraps around** (F7). `Value::is_int_range` is the single test. Checked: `div`, the results of natives
   and the numbers they write back (`box_result`, `Binder::check`, hence `abs`), `to_int`, and literals, including those
   of `read_literal_file`. `-140737488355328` is accepted as a literal. A counted `for` that starts at the smallest
   Integer did not run at all: `FORPREP` keeps the value before the first one as a Float when it is out of range.
4. **An object can be sent to another thread.** `transfer_instance` held the copy in a `Handle<Cell>`, which releases
   the address before the cell: `parallel_map` or `spawn` with an instance of a class corrupted the heap.

Tests: `test_type_contracts.phon`, `test_embed.cpp`, `test_modules.cpp`.

## Module names in threads (2026-12-22)

A function run by `spawn` or `parallel_map` crashed if it named anything declared at module level (variable, constant,
class, local function): the Isolate of a worker had no module slots. `concurrency/module_snapshot.*` gives it a copy.

1. **Only the slots that the callee may reach are copied**, on the spawner, before any worker starts. The walk follows
   the module opcodes, the local functions found in the slots, every public function that bears the name of a symbol of
   the constant pool, and the code run implicitly (`init`, `to_string`, `get_item`..., accessors, default values). It
   may include too much. A slot that it missed would raise an error, not crash. `parallel_map` makes one copy per
   worker.
2. **The rules are those of the arguments** (`transfer_across_threads`), except that a function without captured
   variables is rebuilt around the same code, and that classes and native functions are shared (frozen).
3. **A value that cannot be copied is an error when it is read**, not when the thread starts. The error names the
   variable (`Isolate::slot_names`) and the type.
4. **A worker cannot modify a module variable.** The change would only affect its copy, and be lost silently.
5. **Every slot of a worker holds a box.** The three module opcodes already distinguish a box from a plain value, so
   the checks above are on that path and cost nothing in the main thread.

`spawn` still requires a public function as its target (item 14 of M7).

Tests: `test_thread_names.phon`, `test_modules.cpp`.

## Names after `is` and `catch` (2026-12-22)

`x is T` was `false`, and `catch e as T` missed the error, if `T` was not a type, for instance because a parameter had
the name of the type. Both now raise *'is' and 'catch' expect a type, not a value of type Integer*, as `cast` already
did. Unlike the type of a parameter or an option, `T` is still an ordinary name, looked up among the variables first: a
type is a value, and `x is t` with `var t = Integer` is documented.

Tests: `test_type_contracts.phon`, `test_errors.phon`.

## Six smaller fixes (2026-12-22)

1. **`to_int("")` and `to_float("")` are errors.** They gave 0. The check is in `lib/string.cpp`: the C++ functions
   `String::to_int` and `String::to_float` still accept the empty string, which the application relies on.
2. **`round` rounds ties away from zero** in both forms, like the `round` of column formulas. `round(-1.5)` gave -1.
3. **`init` may have `ref` parameters.** The mask of a generic function is uniform, and the native `init` of `Error` had
   fixed that of `init` to 0 for all classes. The mask of the methods of a class is now left out of the generic.
   `Class::init_ref_mask` joins those of all the versions of `init` that an instance can use, and a construction
   promotes its arguments accordingly at runtime. A version that expects a value where another one has a `ref` gets a
   value. The versions defined in one class must still agree on the positions they share.
4. **A nested function can use a `ref` parameter of the function that contains it**, or the variable of a `for ref`
   loop. The captured variable holds a reference, which `GETUPVAL`, `SETUPVAL`, `PROMOTEUPVAL` and the in-place
   operations now follow. The cycle collector follows it as well.
5. **An uncaught error releases all the registers.** `Isolate::unwind_on_error` stopped at the end of the innermost
   frame, but a caller may have more registers than its callee.
6. **The unit tests no longer depend on the link order**: `test_embed.cpp` registers `embed_inc` and `embed_bump`.

Tests: `test_stdlib.phon`, `test_classes.phon`, `test_refs.phon`, `test_class.cpp` (leak, with ASan).

## Typing contract (2026-12-22)

Types stay optional, and exist only where they are always enforced. This supersedes the earlier rule that a typed
parameter refuses `null`.

1. **`null` fits every declared type** of a script function: parameters, options, fields and results. With several
   versions, the other arguments select the version, then a version whose parameter is a `Null`, or else has no type, is
   preferred, and the call is ambiguous otherwise (`null_resolve` in `object/generic.cpp`, tried only if an argument is
   null). `this` is never null. A native function still refuses `null` for a typed parameter, since its C++ code expects
   a value; the error names the argument.
2. **The type of a result is checked** by `CHKRET`, emitted before each return, after the `finally` blocks. It used to
   be parsed and ignored. `init` and `set_item` cannot declare one. The parameter of a setter is checked too, as is the
   result of a getter against the type of the field.
3. **Variables and constants have no type.** The annotation was parsed and ignored. Enforcing it would require a check
   on every write, references and closures included, for little benefit in a script.
4. **The type of a parameter is checked at the call only**; afterwards the parameter is an ordinary variable.

Decisions made at the same time:

5. An option given twice in a call is a syntax error.
6. A construction accepts options and `...`. A class that defines no `init` no longer gets an empty one if its base
   accepts a construction without arguments: the synthesized one hid the `init` of the base.
7. `print` accepts any number of values.
8. `append(t.xs, 1)` works like `append(t["xs"], 1)`: `PROMOTEFIELD` follows the key of a table. A missing key is an
   error, as when it is read.
9. The class of a script takes precedence over a builtin class of the same name in annotations and as a base class, as
   it already did in expressions. `class Error is Error` is based on the builtin class; any other loop among base
   classes is an error (it used to hang the compiler).
10. A missing value is always displayed as `nan`: `0 / 0` gave `-nan` on Linux.

Tests: `test_type_contracts.phon`, `test_classes.phon`, `test_refs.phon`, `test_functions.phon`, `test_stdlib.phon`, `test_parser.cpp`.

## Threads and arrays (2026-12-22)

This supersedes items 13 and 15 of M7, stage 5, for the handle and the errors of a thread.

1. **`spawn` is an expression**, whose value is a `Thread` (now a builtin class name, like `Channel`). As a statement, it
   still gives nothing. `wait(t)` returns a copy of the result, made on the worker before its heap is destroyed, or
   raises the error; it can be called again. A result that cannot be sent is an error of `wait` only.
2. **Workers never call the output hooks**, which belong to the thread of the session. `print` in a worker used to
   write to stdout, and an uncaught error to stderr when the handle was destroyed. A worker now posts its text to the
   isolate that started it (`Isolate::post_output`), which writes it at a safepoint, while it waits for a thread, or at
   the end of the run (`service_threads`). The bit `POLL_THREADS` of the poll word makes this free for a script
   without threads. `Runtime::set_thread_hook` tells an idle host that something was posted.
3. **An uncaught error is displayed once nobody can wait for it**: the script does not hold the handle, or the run is
   over, or the script is blocked while no other thread is running.
4. **`receive`, `send` and `wait` no longer block the session**: every 20 ms, they run the yield hook, honor an
   interrupt and display the messages of the threads (`Isolate::idle`).
5. **`Array(list)`** makes an array from a list of numbers or of rows (`null` gives NaN), and a `for` loop goes through an
   array in one dimension.

Tests: `test_spawn.phon`, `test_array.phon`, `test_concurrency.cpp`, `tools/test_console_threads.cpp`.

## Debugger (2026-12-22)

1. **The bytecode is the same with and without the debugger.** The instruction at which each statement starts
   (`Proto::statements`, parallel to `code`), the local variables (`Proto::local_vars`: name, register, range of
   instructions) and the names of the captured variables (`UpvalDesc::name`) are recorded beside it.
2. **Two versions of the interpreter loop** come from one template, `run_loop<bool Debug>`. The version that calls
   `Debugger::at_statement` is used if the isolate has a `Debugger` (`Runtime::set_debugger`), which cannot change while a
   script is running. `setup_callee_frame` is forced inline: since it is called from two loops, the compiler stopped
   inlining it, and calls were 11 % slower.
3. **`Debugger`** decides when to pause (breakpoint, step, request, error that nothing catches) and calls `on_pause`, which
   returns when the script must go on. The threads of a script have no debugger.
4. **Interrupts are also honored at function entry**, every 256 calls (`Isolate::count_call`), so that a function that
   calls itself without a loop can be stopped. This is the safepoint for calls of
   architecture §9.4: it also services the collector and the yield hook.

Tests: `test_debugger.cpp`, which also steps through all the acceptance scripts and compares their output.

## Debug statements (2026-12-22)

This supersedes the parts of entry 30 of "Deviations" on the switch: `debug` is still compile-time inclusion, but it
depends on the way in which the script is started, and on nothing else.

1. **Debug mode** (`Runtime::set_debug`, `CompileEnv::debug`) is off by default. The script editor turns it on for the time
   of a run with the debugger (`ScriptDebugger::begin` and `end`). The preference `script_debug` is gone.
2. **`option debug` is gone**, with the tree node of directives. The word `option` stays reserved, and a statement that
   starts with it is an error whose message explains the change.
3. **Modules** remember whether they have `debug` statements and the mode in which they were compiled
   (`LoadedModule::has_debug`, `debug`). A module that has some is compiled again, as a new instance, at its next import in
   the other mode, in the same way as a module that was edited. The others keep their state.
4. **`Runtime::check` compiles a script that has `debug` statements twice**, in each mode: a run ignores these statements,
   so that their errors would go unnoticed, and a name that only they declare is unknown to the rest of the script when it
   is run. The errors of the `debug` statements of an imported module are only found in this module.

Tests: `test_embed.cpp`, `test_check.cpp`, `test_debug.phon`, `test_debug_off.phon`, `tools/test_script_editor.cpp`.

## Results of the methods (2026-12-23)

This completes "Typing contract" for the methods that the language calls.

1. **`to_string` always returns a `String`**, declared or not: another declared type is a compile error, as is `return` alone, and
   the result is checked at run time. Unlike the result of a function, it cannot be `null` (operand C of `CHKRET`), including
   at the end of a method without `return`. A result of another type used to be converted silently.
2. **`iterate`** cannot declare a builtin type that a loop cannot go through, and a wrong result is reported as that of
   `iterate`.
3. `init` and `set_item` have no result, and `get_item` and `next` can return anything: nothing changes for them. An ordinary
   function `to_string(x as T)` follows the rules of functions.

Tests: `test_class.cpp`.

## Named arguments of a construction (2026-12-23)

`Vowel(label = "i", f1 = 280)` used to accept options of `init` only. `CALLG` now handles the names of a construction itself:

1. **Without `init`** (`Class::has_init` is false: no script declares one for the class or for its bases), the names are those of
   the fields, which are set as by an assignment from outside of the class: types, accessors and private fields follow the
   same rules. Fields that are left out keep their default values. This includes the classes based on `Error`, and `Error`
   itself (`message = "..."`), whose native `init` is then not called.
2. **With `init`**, declared or inherited, the names are those of its parameters or options (`Proto::param_names`).
   `bind_init_arguments` puts the arguments in order for each version that has all the names, and keeps the version that
   dispatch selects for them. Variadic and `ref` parameters have no name.
3. Names that no parameter has are no longer gathered in a `Table` for a parameter without type; a last parameter
   declared `as Table` still receives them.
4. Ordinary functions are unchanged: only their options have names.

Tests: `test_classes.phon`, `tools/test_script_names.cpp`, `tools/test_script_completion.cpp`.

## Initial values of typed fields (2026-12-23)

This supersedes the rule that a field without a default value is always `null`.

1. **A field declared with a basic type starts with the empty value of this type**: `false` (`Boolean`), `0` (`Integer`), `0.0`
   (`Float`, `Real`, `Number`), `""` (`String`), `[]` (`List`), `{}` (`Table`), an empty `Set` or `Array`. The other fields still
   start with `null`: those without a type, and those whose type is `Object`, `Function`, a class of a script or a class of the
   application. `NEW` gives these values (`init_typed_fields`), before the default values and `init`.
2. `null` is still accepted when it is given explicitly. The fields of `Error` itself still start with `null`.
3. A field declared again in a derived class without a default value keeps that of the base class, as before.
4. The signatures in the script editor show these values (`initial_value` in `class_init.cpp`, to be kept in step with the
   function of the same name in `interpreter.cpp`).

Tests: `test_classes.phon`, `tools/test_script_completion.cpp`.

## Array helpers and small additions (2026-12-23)

1. **Elementwise `log2`, `log10`, `tan`, `asin`, `acos`, `atan`, `round(array [, ndigits])`**, which existed for numbers only.
2. **`linspace(first, last, n)`** (n >= 2, both ends exact), **`diff(array)`** (successive rows in two dimensions) and
   **`transpose(array)`** (one dimension counts as a column, and gives one row).
3. **`is_nan(x)`**: `x != x` still works.
4. **`get(table, key, default)`**: the default replaces a missing key only, not a stored `null` or `false`, contrary to
   `table[key] or default`.
5. **`find_back(string, substring [, pos])`**, as on lists. `pos` is the last position at which the occurrence can start
   (`String::rfind` with a position).

Tests: `test_stdlib.phon`.

## Assignment to a part of an array with several dimensions (2026-12-23)

1. **`m[:, j] = v`, `m[i, a:b] = v`, `m[a:b, c:d] = v`**: new opcode `SETVIEW`, which takes the same 3-register block per axis as
   `GETVIEW` (rank and scalar-axis bitmask in EXTRA_ARG) and can follow `INPLACE`. `v` is a number, which replaces every
   element, or an Array that has exactly the shape of the selected part, in which the scalar axes are dropped: a column takes
   an Array with one dimension. As for the other stores, everything is checked before the target is modified.
2. **An array or a list assigned to a slice of itself** (`x[n:1 step -1] = x`) read elements that had just been overwritten,
   when `x` was a local variable. The value is now held during the store, so that the target detaches from it.
3. **Compound assignment** accepts several indices and slices: `m[i, j] += x`, `m[:, j] *= v`, `a[2:3] -= 1`, and `x[i, j] += v` on
   an object with `get_item` and `set_item`. The indices are evaluated once, then the element is read, then the value is
   evaluated. The read needs the array in the register before its indices: it is emptied before the store, which would
   otherwise copy the array.

Tests: `test_array.phon`, `golden/disasm/arrays.phon`.

## Predefined names `nan` and `inf` (2026-12-23)

1. **`nan` and `inf` are predefined constants of type Float**, like `PI` and `E` (`register_constant` in `lib/math.cpp`). `-inf` is
   the ordinary unary minus. `nan` was a reserved word of the old engine and was dropped from the scanner, so that a script had to
   write `0 / 0`.
2. **The predefined constants (`PI`, `E`, `nan`, `inf`) cannot be redefined** (`check_not_predefined` in `lower.cpp`): a variable, a
   parameter, a loop variable, a function, a class or a module with such a name is an error, and so is an assignment, also in the
   console. This replaces the shadowing described for `PI` and `E` above ("Math constants are bare-name globals"). They are not
   reserved words of the scanner: a field and a named argument of a call can have these names.
3. A predefined constant that is passed to a `ref` parameter is refused, as a value is; the message called it an undeclared variable.
4. The script editor gives them a colour of their own (`SyntaxSpecialNumber`), except after a dot (`phon_lexer.cpp`).

Tests: `test/engine/test_special_values.phon`, `tools/test_script_editor.cpp`, `tools/test_script_completion.cpp`.

## Missing keys of a Table (2026-12-23)

1. **`t[key]` raises `[Key error] the table has no key "x"`** when the key is missing, as `t.x` already did: `GETINDEX` returned null,
   so that a misspelled key went unnoticed. This also applies to the read of `t[key] += v` and to the tables on the way to a nested
   store (`t["a"]["b"] = v`). A stored null or false is an ordinary value.
2. A script that expects a missing key uses `contains(t, key)` or `get(t, key, default)`. `t[key] or default` no longer works.
3. In C++, `Table::get` still returns null for a missing key.

Tests: `test_embed.cpp`.

## Modules of the plugins (2026-12-23)

1. **`Runtime::add_import_path(dir, last = true)`**: folders that are searched after the others and after `$PHON_MODULE_PATH`, each of
   them once. `PluginManager` adds the folder `Scripts` of each plugin, before any plugin is loaded, and removes it when the plugin
   is unloaded or fails to load. They come last so that installing a plugin does not change the meaning of an existing `import`.
   `phonometrica -r` adds them without loading the plugins (`PluginManager::add_import_paths`).
2. **`unload_directory` also forgets the modules outside the folder that import, directly or not, one of its modules**: they would
   have kept calling functions that were retracted.

Tests: `test_modules.cpp`, `tools/test_plugin_builder.cpp`.

## External audit of the engine (2026-12-28)

Report: `Phonometrica-scripting-engine-audit.md` (21 findings, read from the sources without a build). Each finding was
checked on a build; the record of the checks, with the cases that reproduce them, is `dev/audit-ledger-engine.md` (a working file, kept outside the repository).
The entries below are the decisions that the fixes took. Tests: `test/scripts/test_control_flow.phon`,
`test/unit/test_lowering.cpp`, and the files named in each entry.

1. **A function has its own loops (finding 3).** `break` and `continue` in a function defined inside a loop were
   accepted: the parser counted the loops of the enclosing function, and the lowering added the jump to the loop of
   that function, whose patch then rewrote an instruction of the *enclosing* function at the same index. The parser
   sets its count of loops to zero for the body of a function, a method or an accessor (`parse_function_body`), and
   `FuncState::loop_base` gives each function a base in `m_loops`, as `finally_base` does for the `try`s.
2. **A finally block is lowered in the scope of its `try` (findings 1 and 6).** M5 Errors, entry 5, copies the block at
   each `return`, `break` and `continue` that leaves the `try`. The copy was lowered in the state of the lowerer at
   the exit, which was wrong in three ways: the variables of the body were visible in it (a name that one of them hides
   was read from the inner variable, on this path only); the `try` itself was still on the stack, so that an exit
   written in the block asked for the same copy again, without end (a compile error "too many registers" for `return`,
   a stack overflow of the compiler for `break`); and a `break` in the block bound to a loop that the body had started.
   `emit_finally_copy` lowers the copy with the locals, the loops and the write-backs of by-ref loops cut back to
   those of the `try` (`FinallyCtx::locals`, `loops`, `writebacks`), and with the stack of `try`s cut below this one;
   `Cut<T>` puts everything back, also after an error. The registers stay allocated, so the value that a `return` has
   calculated survives the block.
   **An exit cannot leave a finally block** (decision of the author, 2026-12-29). The fix first allowed it, with the
   rule of Java, Python and JavaScript: the exit replaced the one that ran the block, and an error on its way was lost
   without notice. `return`, `break` and `continue` that would leave the block are now a compile error, as in C#
   (`'return' cannot leave a 'finally' block`, at the keyword). A `break` or `continue` whose loop starts in the block,
   the `return` of a function defined in it and `throw` are allowed, and so are the exits of the body and of the catch
   clauses, which run the block. The check is in the parser, which every script goes through and which already refuses
   a `break` without a loop: `Parser::m_finally_loops` is the number of loops around the innermost finally block of the
   function (-1 if there is none), so that `break` and `continue` need a deeper loop, and `return` is refused as soon as
   there is a block. The editor gets the error from the same parser, and the name resolver has nothing to add.
   `emit_finally_copy` still cuts the stacks: a script that is only checked is lowered after the error, and the exit
   would ask for the same copy again.
3. **`break` and `continue` close the captured variables of the body (finding 7).** The jump skipped the `CLOSE` that
   ends each block it leaves, so the register of a variable that a function had captured was reused while the function
   still read it: after `break`, by the next variable declared after the loop; after `continue`, by the same variable of
   the next pass, which all the functions then shared (M4, entry 10, shares the *counter* of a loop on purpose, not the
   variables of its body). The exit now emits `CLOSE` from the first register of the body (`LoopCtx::body_reg`) when a
   variable at or above it is captured, after the finally blocks, which may still use or capture it. The variable of the
   loop itself (counter, item, `while var`) is below this register and stays shared. A function created later in the
   body cannot have run in the pass that exits, so the captures known when the exit is lowered are the ones that count.
   (The variables that are out of scope in a finally block copied at an exit were counted too, for an exit written in
   this block; such an exit is now refused, see entry 2, and `FuncState::hidden` is gone.)
4. **A loop by reference over a local variable keeps the variable (finding 2).** "First-class references", entry 7,
   moved a local list into the register of the loop and emptied the local, to spare the copy that a shared list needs.
   The variable was therefore `null` in the body (`len(xs)` failed), and stayed `null` after an error caught in the
   same function: the handler drops the registers of the loop, and the write-back never ran, although the manual says
   that an interrupted loop leaves the list as it was. The same happened when `ITER_INITREF` refused the value. The
   local now keeps its value, like a module or captured variable, and `ITER_INITREF` gives the loop a copy of its own,
   put back by `break`, `return` and the normal end, dropped by an error. Cost, measured on 5 loops over 1 000 000
   integers: 0.50 s -> 0.53 s when each loop has a new list; 0.28 s -> 0.45 s when the same local list is gone through
   five times, which is the time that a list of the script always took (the emptied local was the only path that kept
   the boxes of the items from one loop to the next). Moving the local is still possible when nothing can see it (no
   `try` around the loop in the function, no function that captures it, no use of its name in the body); it was left
   out because the last two conditions are only known at the end of the function.
   Not fixed: a `return` whose value raises an error that a `try` *inside* the body catches has already put the list
   back, so a later error in the same loop keeps the items modified before that `return`.
5. **Operands are checked before they are encoded (findings 4 and 11, N06).** `encode_ABx`, `encode_AsBx` and
   `encode_Ax` keep the low bits of their operand. A jump over more than 32 767 instructions therefore went the other
   way (the VM then read outside the code), and the 65 537th constant of a function was read as the first. Every wide
   operand now goes through one of four places in the lowerer, which refuse a value that does not fit with a compile
   error at the line of the instruction: `emit_ABx` (index of a constant, a module slot, a prototype, a method or a
   class: 65 536), `emit_AsBx`/`emit_jump_back` and `set_jump` (jumps, the only place where the distance of an emitted
   jump is written: -32 768 to 32 767), `emit_extra` (24 bits). `emit_ABC` checks its three 8-bit fields as an internal
   error. Two fields had no limit at all: the index of an upvalue (8 bits in `UpvalDesc` and `GETUPVAL`; the 257th
   variable captured through two levels of functions was read as the first, now refused, `kMaxUpvalues`), and the
   number of axes of a *read* of a part of an Array (the mask of 33 axes shifted a bit out of 32; `emit_axis_parts`
   now has the limit of 8 axes for reads and writes). A chunk that is only checked (`CompileEnv::errors`) keeps its
   slot numbers unchecked: they are not real ones. A text is a constant of its own each time it is written, so the
   limit of 65 536 constants also counts the texts of a large literal table; wide constant indices would lift it.
6. **Sizes and strides of an Array (finding 5).** `NumArray::make` multiplied the dimensions, and `buffer_alloc` the
   number of values by 8, without a check: `zeros(4000000000, 4000000000)` reached `memset` with a wrapped size.
   `checked_count` refuses a negative dimension and a number of values whose buffer has no size (`[Value error] an
   Array cannot have so many values`), before anything is allocated; an array with an empty dimension is valid whatever
   the others. The buffer is obtained with `cell_try_alloc`, which returns null instead of ending the process: a size
   that the system refuses is `[Runtime error] not enough memory for an Array of N values`, which a script can catch.
   (A size that the system grants without having the memory is not detected.) The stride of a slice with at most one
   position keeps that of the axis (`slice_stride`): its step is never applied and can be any Integer, so the product
   of two such steps overflowed. With two positions or more, both are in the buffer and the product cannot overflow.
7. **`FORPREP` makes the first test of a counted loop (finding 8).** It stored the start minus the step, and `FORLOOP`
   added the step back before the first test. In Floats the two operations do not cancel: `for i = 1.0 to 1.0 step
   1e20` gave 0, `for i = 0.1 to 0.1 step 1.0` a value below 0.1, and an infinite step no value at all. `FORPREP` now
   compares the start with the limit, sets the variable to the start as it is written and falls into the body, or jumps
   past `FORLOOP`; `FORLOOP` adds the step and tests the next values, as before. In the bytecode, the jump of `FORPREP`
   therefore goes one instruction further (the one line that changed in `test/golden/disasm/controlflow.dis`). The
   values after the first are still obtained by adding the step repeatedly: loops whose values were right are unchanged,
   and so are loops on Integers, whose limits need no Float any more.
   A Float loop that has reached its limit stops there. If more values are due but adding the step leaves the variable
   unchanged (`for i = 1.0 to 2.0 step 1e-20`, a step of 1 beyond 2^53, an infinite start), the loop raises `[Value
   error] the step of the 'for' loop (S) is too small to change its variable (X)` instead of running without end.
   **A bound or a step that is `nan` is an error** (decision of the author, 2026-12-29), like a step of zero: `[Value
   error] 'for' start must not be nan`, `'for' end ...` or `'for' step ...`, for the first of them in this order. No
   comparison with `nan` is true, so the loop did not run, and a missing value went unnoticed. The test is in the Float
   branch of `FORPREP`, the only place where a counted loop starts (constant bounds are not checked at compile time);
   loops on Integers do not pay for it. Infinite bounds and steps are unchanged.
8. **An operand keeps the value that it had when it was evaluated (finding 9, N05).** `expr_any` lends the register of a
   local variable to the instruction that uses it, without a copy. The instruction then reads the variable when it
   runs, after the operands that follow it: in `x + change()`, where `change` assigns `x` (a function that has
   captured it, or a `ref` parameter), the sum used the new `x` for a local variable and the old one for a variable of
   the script or a captured one, which are read into a register when they are reached. `expr_before` copies the
   variable into a register of its own when the operands that follow can run code (`can_run_code`: a call, an index or
   a field, which may call `get_item` or an accessor, a text built from values; never a number, a name or an operator),
   and `drop_copy` empties the copy after the instruction, so that a list does not keep a second owner that would make
   its next store copy it. It is used for the left operand of a binary operator, for the list of `xs[f()]` and
   `xs[a:f()]`, and for the variable of `x += f()`. The cost is two instructions next to a call; an expression without
   a call is lowered as before.
   The same aliasing, the other way round: `x = y and x` stored `y` in the register of `x` before the second operand
   read it, so `x` became `y`. When the register of the result is that of a variable that the second operand may read,
   `compile_logical` builds the result in a register of its own.
9. **A variable exists once its first value is calculated (finding 10, N01, N04).** The lowering declared the name of a
   local variable, of a condition variable (`if var`, `while var`) and of an option before it lowered the first value,
   so a use of the same name in that value was the new variable, read from a register that had not been written: the
   value that an earlier statement had left there for `var x = x + 1` and `if var x = x`, the value of the pass before for
   `while var`, and the mark of an option that was not given for `function f(gain = gain)`, which then reached the
   script as a value. The first value is now lowered in the scope around the declaration, as the bounds of `for x = 1
   to x` and the collection of `for x in x` already were, and the name is declared after it: the same name is the
   variable that the new one hides (a parameter, a variable of an outer block, of the function around or of the
   script), or an undeclared name. For an option, the names of this option and of the next ones are out of scope in its
   default value; those of the parameters and of the options before it are not (`high = low`).
   Two exceptions. A value that is a function is lowered with the name in scope, since its body runs later and calls
   the function through the variable (`var fact = function(n) ... fact(n - 1) ... end`). A variable of the script
   exists from the start of the script, so `var y = y` at the top level reads `null`, as before.
   This is a rule of the language that was not written down: the script editor followed the old order
   (`name_resolver.cpp`, and the test that expected the inner `x` of `var x = x` to be the new variable), and now
   follows this one. The other possible rule, in which the name is in scope in its own first value, would make a use of
   it an error, since it has no value yet; it is left to the author to confirm.
10. **`linspace` over a span that overflows (finding 16).** The step was `(last - first) / (n - 1)`: for two finite ends
    whose difference is not finite (`linspace(-1e308, 1e308, 3)`), it was infinite, the values between the ends were
    `nan` and infinite, and the first end was `nan` too (`first + 0 * inf`; only the last one was set). Both ends are now
    stored as they are given. For such a span, the values between them are `std::lerp(first, last, i / (n - 1))`, which
    does not form the difference; every other span is calculated as before, value for value.
11. **`slice(text, from, to)` resolves its positions first (finding 12).** The binding called `mid(from, to - from + 1)`:
    the number of characters was calculated from the positions as they were given, and a negative number means "to the
    end" for `mid`. `slice("abcd", 2, -2)` gave "bcd" instead of "bc", and a range that ends before it starts
    (`slice("abcd", 3, 1)`) gave the rest of the text. Each position is now counted from the end if it is negative, as
    in `text[from:to]`, the part of the range that is outside the text is left out, and a range that ends before it
    starts is empty. For two positions inside the text, in this order, the result is that of the brackets. The
    function stays more tolerant than the brackets, which refuse a position outside the text: scripts rely on
    `slice(s, i, len(s) + 1)` and the like. Two results change besides the ones above: a first position of 0 or
    before the start no longer adds to the number of characters (`slice("abcd", 0, 2)` was "abc", is "ab").
12. **`split(text, separator)` works on the text as it is written (findings 13 and 17).** `String::split`, which the
    application uses, is byte-wise ("old Phonometrica semantics"), and so are `split(text, regex)`, `count`, `replace`
    and `contains`. The binding for scripts was written apart, with `find` and `mid`, which count characters: `find`
    gives the position of the character that *contains* the occurrence, and the whole character was then left out.
    A separator that is a part of a character therefore removed the rest of it: the tilde of a decomposed "ã" split
    at "a", the letter when the separator was the tilde, and the carriage return of a Windows line end split at "\n"
    (one character for the Unicode rules). The binding now scans the bytes once, from the end of the last occurrence,
    and each piece is the exact text between two occurrences, so that `join(split(s, sep), sep)` is `s`. Texts in which
    the separator is made of whole characters give the same pieces as before. **Visible change:** the lines of a text
    with Windows line ends, split at "\n", keep their carriage return, as with a Regex and as in the old engine; the
    loss of the carriage return was an accident of the character positions, and it also changed the text.
    The other reading of the manual ("a character is a symbol that a reader would count as such") is that a separator
    only matches whole characters. It was not chosen: it would make `split` differ from every function above, and
    `split(text, "\n")` would no longer divide a text with Windows line ends at all.
    The single scan also removes a cost that grew with the square of the number of pieces: each `find` converted a
    byte offset to a character position from the start of the text (see the performance table of
    `dev/audit-ledger-engine.md`).
13. **JSON follows RFC 8259 where it did not (findings 14 and 15, N07, N08).**
    *Numbers written.* A Float was written with 15 significant digits (`String::convert`), which do not always give the
    same Float back: `1.0000000000000002` became `1`, and the largest Float a number that reads as infinity.
    `write_float` writes 15 digits when they are enough, so the usual numbers are written as before, and 16 or 17
    otherwise, with `std::to_chars` and `fast_float`, which do not depend on the locale of the process (as
    `format_number` does for Praat files). The display of numbers elsewhere is unchanged.
    *Keys written.* A key that is not a text is written as its text: the keys `1` and `"1"` of a Table gave an object
    with the name `"1"` twice, of which one value was lost on reading. Two keys with the same name are now an error
    (`[JSON error] Two keys of a Table have the same name in JSON`); keys that are not texts are still accepted when
    their names differ.
    *Numbers read.* The parser took the digits without counting them and left the rest to `strtod`, which reads more
    than JSON: `01`, `1.` and `-.5` were accepted. It now follows the grammar of section 6 and reports the first
    character that it does not allow. The conversion uses `std::from_chars` and `fast_float`. A number too large for a
    Float (`1e400`) was read as infinity, which `to_json` cannot write: it is refused with `Number too large for a
    Float`, a message of its own. A number too small is 0, and an integer beyond the range of Integer a Float, as before.
    *Texts read.* A control character inside a string (a tabulation, a line end) was copied; section 7 requires an
    escape, and the text is now refused at this character. **Visible change:** a file with such strings, which other
    readers of JSON refuse too, is no longer read.
    *Depth.* The parser and the writer call themselves for each array or object inside another one, without a limit:
    200 000 brackets overflowed the stack of the process. Both stop at 1000 levels, with an error.
    Left as they are: a byte order mark at the start of the text is an error (`read_file` removes it), and an object
    with the same name twice keeps the last value.
14. **The positions of a slice are calculated, not counted (finding 18).** To make a view of an Array, or to check an
    assignment to a slice, the interpreter went through every selected position only to count them and to find the
    first one: `a[:]` of an Array of ten million values took 2 ms without copying a value. `slice_range` gives both
    from the first and the last position: the positions go one way by equal steps, so they are all inside the
    collection if these two are, and the last one is the first plus as many steps as fit before the stop. The errors
    are the same: a position outside the collection is refused if it is reached, and a stop that the step passes over is
    not. Used for the view of an Array (`GETSLICE`, `GETVIEW`), and for the check that comes before the writes of
    `SETSLICE` and `SETVIEW`; reading a slice of a List or of a text still goes through its items, which it copies.
    `test_slices.phon` compares the slices of Arrays and Lists, read and written, with the rule written as a loop, for
    the lengths 0 to 10 and every start, stop and step around them (208 208 cases), and passes on the engine before
    the change as well.
15. **A loop over a text finds its characters one at a time (finding 19).** "M5 Iteration" left the texts for later, and
    `ITER_INIT` made a List of one-character texts of the whole text before the first pass: a loop that stops at its
    first character took a time, and a memory, proportional to the length of the text. The loop now keeps the text in
    `R[A]` and the place of the next character among its bytes in `R[A+2]`, and `ITER_NEXT` finds one character per
    pass, from its own start, as `String::at` does. The text in `R[A]` is the snapshot: replacing or modifying the
    variable during the loop gives the variable a copy, and the loop goes on with the text it started with, as before.
    Same characters, positions and results as before (`test_text.phon`, whose loops also pass on the engine before
    the change).
    Noticed while measuring, and not changed: a List that a loop makes of a Set (as it did of a text) is not freed when
    the loop ends, but at the next cycle collection, which starts after a number of candidates, whatever their size;
    looping many times over a large Set therefore holds one List per loop for a while.
16. **Functions that read an Array read a packed view where it is (finding 20).** `contiguous()` returns the array
    itself only if it starts at the beginning of its buffer, and gathers the others into a new buffer. A column of a
    matrix, or a range of an Array with one dimension, has its values one after the other, but not at the beginning:
    `sqrt(m[:, 2])` copied the column before it read it. `NumArray::packed()` also accepts an array that is packed
    anywhere in its buffer, to be read at `values()`; the functions of `lib/array.cpp` (`sqrt` and the other functions
    of each value, `sum`, `mean`, `min`, `max`, `diff`, `transpose`) and the operators between Arrays use it. A view
    with a step, or reversed, is still gathered. Nothing is written through the result, so the rules of copy on write
    are untouched; `contiguous()` keeps its meaning for the code that reads from `data()` or writes.
17. **The lowerer finds the constants of a large function in a table (finding 21).** `Proto::add_constant` reads the
    whole pool to find a constant with the same bits, for each constant: a time that grows with the square of their
    number (0.41 s to compile a function with 60 000 different numbers, 0.2 s for a script of 20 000 lines that fill a
    table; a text is never found, since each text is a cell of its own, and costs the same). `Lowerer::add_constant`
    keeps, for a pool of more than 32 constants, a table from the bits of each constant to its first index
    (`FuncState::constant_index`), which lives as long as the function is lowered. The pool, its order and the bytecode
    are the same, constant for constant: the listings of every script of the repository and of three generated ones
    (60 001 numbers; 40 000 texts and numbers; 6 500 constants with repetitions) are identical with and without the
    table. The script editor checks a script while it is typed, which is where a large script paid this cost most often.
18. **A thread runs a function value of its own (N10).** The function that `spawn` starts is the cell that the table of
    functions shares between all the threads: the closure of a script function, or the cell of a built-in one.
    `vm_spawn` added a reference to it and `thread_finalize` removed it with the operations of a cell that belongs to
    one thread, on the assumption that the thread that starts a function is always the same ("M7 Concurrency", entry
    14). The assumption fails when a thread starts a thread: two threads that start the same function change the same
    word together (the count, the flags and the color of the cycle collector), references are lost, and the count
    reaches zero while the table still names the function. With assertions the process stops on `release on a cell with
    refcount 0`, or the script on `[Type error] spawn target is not callable` when the function was freed first; without
    them, the unit suite with the tests below ends with a segmentation fault. A function that starts itself in two
    threads, five levels deep, 60 times, failed in 10 runs of 10; so did 8 threads that each start `abs` 600 times.

    For a script function, `vm_spawn` now gives the thread a closure of its own (`make_closure` on the prototype), as
    `ModuleSnapshot::copy` does for the local functions of the module: a function that can be started captures nothing,
    so its closure is its prototype alone, and the shared closure is no longer touched. The handle releases this closure
    once the thread is joined. A built-in function has no closure to copy, and its cell is also the value of the
    function (`var f = abs`), which `freeze_constant` and the module snapshot already moved to the atomic count when a
    thread could reach it: `make_native` now sets `FLAG_SHARED_BUFFER` on every such cell from the start, as
    `builtin_channel` does for a Channel (the class is acyclic, as the atomic path requires).

    Cost: a call does not count the function, so the instruction counts of the six benchmarks of `bench/` are the same
    (about 1 500 instructions more, at startup). A built-in function used as a value pays the atomic count where it did
    not before a thread was started: 172 to 180 ms for two million passes of `abs` to a script function. Tests: the last
    section of `test/scripts/test_spawn.phon`, which stopped on the assertion in 5 runs of 5 without the change, and two
    cases of `test/unit/test_concurrency.cpp` (the count of the shared closure does not change while a thread runs the
    function; the cell of a built-in function is in the atomic regime).
19. **The depth of a value is not a limit of the collector nor of its release (N09).** The four phases of the cycle
    collector (`mark_gray`, `scan`, `scan_black`, `collect_white`) called themselves through `Class::trace`, once per
    level of the value, and so did the finalizers: the finalizer of a List releases its items, whose finalizers run
    inside it. The depth is set by the script. A list nested 200 000 deep (`x = [x]` in a loop), or a chain of instances
    as long, overflowed the 8 MB stack of the thread: in a collection while the list was built, which the script did not
    ask for (about 131 000 levels), or when the value was released, at the latest at the end of the script (about
    131 000 levels of three calls).

    The phases now keep the cells still to visit on a list (`t_work`, owned by `CycleCollector::collect`; tracing takes
    a plain function pointer, so the list is reached through a thread-local pointer, saved and restored because a
    collection can start inside another one). The order of the visits differs from the recursive form, and the result
    does not depend on it: MarkGray subtracts one reference per edge, each cell is traced once per phase, and a cell
    ends black if and only if a cell with an external reference reaches it. The cells that CollectWhite condemns are
    freed in the order in which they are met, no longer children first: nothing is read through a condemned cell
    (`gc_free` frees the buffer of the cell itself, and no finalizer runs).

    For the release, `cell_dispose` counts the finalizers under way on the thread. Beyond 64 levels a cell is listed
    instead, and the call that started the chain ends the listed cells one after the other before it returns, so the
    caller of `release` sees no difference, and the order is the same as before for every value that is not nested
    that deep. The parking of a dead candidate (the body of the former `park`) moved into `cell_dispose`, which reads
    the BUFFERED bit when the turn of the cell comes. A cell of an acyclic class (a text, a file, an Array) ends as it
    always did: its finalizer goes as deep as the classes go, not as the data.

    Cost, in instructions counted on the benchmarks of `bench/scripts`: none on `fib`, `loops`, `dispatch` and `arrays`
    (about 1 000 more, at startup); +0.18 % on `strings` and +0.15 % on `maps` (the test of the class, once per cell
    that ends); +0.6 % on a script that makes and drops 400 000 small lists of lists and tables. Tests: the last section
    of `test/scripts/test_gc.phon` (lists and tables nested, a chain and a ring of 200 000 instances), which ended with
    a segmentation fault before, and four cases of `test/unit/test_cycle_collector.cpp` (a garbage ring, a live chain
    and a parked chain of 300 000 nodes; finalizers beyond the limit). Not changed: the conversion of such a value to a
    text still calls itself once per level (`print` of the list above overflows the stack), and `==` compares by
    identity beyond 1000 levels, as it did; `to_json` refuses beyond 1000 levels.
20. **A dead candidate leaves the buffer of the collector (N13).** A cell that was shared for a moment is a candidate
    of the cycle collector, with a slot in its buffer. When its last reference went away, it was finalized and parked,
    and its memory waited for the next collection, which starts after 1024 candidates, whatever their size ("Cycle
    collector", the candidate set is a plain vector). The List that a loop makes of a Set is such a cell, and the items
    of a List are in the cell: 160 loops over a Set of 200 000 texts held 271 MB, 640 loops 1 GB.

    `CycleCollector::collect_deferred` now looks for the slot from the end of the buffer, gives it up
    (`erase_unordered`) and lets the cell end like any other one, memory included. A candidate that dies is most often
    a recent one (the list of a loop, an argument, a result), so the search is short; it stops after `SEARCH_LIMIT`
    slots (1024, the size of the buffer when a collection starts), for a buffer that grew while the collector was
    paused. The cell is parked as before when the slot is not found, when no collector is current on the thread (host
    code that drops a reference outside of a run), and during a collection, since the pass under way keeps cells on
    lists of its own (`roots`, `kept`) that a cell buffered again may still be on.

    Effect: the 640 loops peak at 28 MB instead of 1 028 MB, for the same number of instructions (+0.01 %). The buffer
    no longer fills with dead cells, so collections are rarer: a script that makes and drops 400 000 small lists of
    lists and tables runs 8 % fewer instructions than before the two changes (entry 19 alone: +0.6 %); the other
    benchmarks do not change. Tests in `test/unit/test_cycle_collector.cpp`: a buffered node released to zero is freed
    and leaves the buffer; the two cases in which it is still parked (beyond the reach of the search, outside of any
    run); 200 loops over a Set leave no candidate behind (one per loop before).
21. **Values nested more than 1000 levels deep: an error for `==` and for the conversion to a text (N16, N17).** Both
    operations call themselves once per level. `value_equivalent` bounded its depth and compared by identity beyond
    it, so two lists with the same content, nested 5000 deep, were different without notice; `to_string_value` had no
    bound, and `print` of a list nested 200 000 deep overflowed the stack. Such values are not expected in a script;
    the author asked for an error instead of a wrong result or the end of the process (`to_json` already refuses them).

    Comparison. Beyond `MAX_COMPARISON_DEPTH` (1000 levels), `value_equivalent` still answers by identity, and calls
    `comparison_too_deep_hook` when the two values are not the same one. The layer of the objects cannot raise an error
    of the script, and its functions are `noexcept`: the hook, set by `vm/isolate.cpp`, marks the isolate that runs on
    the thread (`Isolate::comparison_too_deep`). The interpreter raises `[Value error] Cannot compare values that are
    nested more than 1000 levels deep` where it reads the mark: after `==` and `!=`, and after a built-in function,
    for those that compare (`find`, `contains`, `remove`...). A comparison made by the host outside of a run marks
    nothing and stays a comparison by identity. The bound moved by one level (1000 lists inside one another are
    compared, not 1001), to say the same as the message.

    Text. `to_string_value` counts its levels; beyond `MAX_TEXT_DEPTH` (1000) it writes `...` in place of the value
    and records the fact. The conversions that a script asks for (`print`, `to_string`, `&`, a value in braces, `join`,
    `write_lines`) then raise `[Value error] Cannot convert to text a value that is nested more than 1000 levels deep`,
    with the line of the operator or of the call (`stringify(Isolate &, Value)`, the new `stringify_builtin`). The
    plain `stringify(Value)`, with which the host shows a value (the console, the inspector of variables, a data
    table), returns the text with its `...`: these callers do not expect an error, and they no longer overflow the
    stack either.

    Cost, in instructions counted on the benchmarks of `bench/scripts`: none on `loops`, `dispatch` and `arrays`,
    +0.07 % on `fib`; `strings` runs 1.6 % fewer instructions and `maps` 0.2 % fewer, because `&` now takes a text
    operand as it is and `==` compares two numbers without a call. A first version read the two marks after every
    conversion and went through a function for each operand of `&`: +2.8 % on `strings`. Tests: the last sections of
    `test/scripts/test_evaluation.phon` and `test/scripts/test_text.phon`, which fail without the change, and two cases
    of `test/unit/test_embed.cpp` for the host (a text with `...`, a comparison by identity, and a following run that
    is not affected).
