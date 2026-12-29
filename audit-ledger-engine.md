# Audit ledger: scripting engine

Audit: `Phonometrica-scripting-engine-audit.md` (independent AI agent, 28 December 2026, audited commit `9bad75e`). The auditor read
the sources and ran isolated C++ probes, without a build of the engine: 16 correctness findings and 5 performance findings.
Branch: `engine-audit-fixes`, from `main` (`b86e476f`). `phon/engine` is the same at the audited commit and at `b86e476f` (the only
difference under `phon/engine` and `docs/scripting` is one page of the statistics API), so the line numbers of the audit apply.

The decisions of each fix are in `phon/engine/DEVIATIONS.md`, section "External audit of the engine (2026-12-28)". This file records
the checks: setup, results before and after, the verdict on each finding with its reproduction, the timings, and the points left to
the author.

## Setup

- Machine: AMD Ryzen 7 8745HS (16 threads), Linux 7.0 (Ubuntu), GCC 15.2.0, CMake 4.2.3. No other compiler or platform was available:
  see "Portability" at the end.
- Engine alone (`-DWITH_APPLICATION=OFF -DWITH_GUI=OFF -DPHON_BUILD_DOCS=OFF -DWITH_WHISPER=OFF`), in
  `~/Temp/phonometrica/build/engine-audit/`:

  | Folder | Flags | Use |
  |---|---|---|
  | `release` | `-O3 -DNDEBUG` | timings, unit suite |
  | `check` | `-O2`, assertions | unit suite, reproductions |
  | `asan` | `-O1 -g`, `PHON_SANITIZE=ON` (AddressSanitizer and UndefinedBehaviorSanitizer) | unit suite, reproductions |
  | `tsan` | `-O1 -g`, `PHON_TSAN=ON` | unit suite, worker demo |
  | `debug` | `-O0 -g`, assertions | unit suite (final state only) |
  | `base-release` | `-O3 -DNDEBUG`, sources at `b86e476f` | the "before" of the timings |

- Application: `Release`, `-O2` with assertions, interface and test programs, without the manual and the speech models, in
  `engine-audit/app`. Built once at `b86e476f` and once at the end of the branch.
- Suites: `phon_unit_tests` (which runs the scripts of `phon/engine/test/scripts`, the golden listings and the golden trees);
  `phon_repl --workers` and `phon_repl examples/demo.phon`; the 17 scripts of `test/engine` that the standalone host can run
  (`test_debug.phon` needs the debug mode, `test_gui_trace.phon` ends with an error on purpose); `ctest` in the application build
  (95 tests, among them the scripts run with `phonometrica -r`, the script editor and the API index).
- Reproductions were run in a process of their own, with a time limit, 4 GB of address space and a 64 MB stack, except where the
  default stack of 8 MB is the point.
- Three tools were written outside the repository: a program that prints the listing of a script without running it (to read the
  bytecode, and to compare the listings of two builds for every script of the repository); a program that runs a setup chunk once
  and times another chunk several times (linked with the engine before and after); and a generator of random programs with a model
  of its own (see "Random programs").

## Baseline (before any change)

| Suite | Result |
|---|---|
| Unit suite, `check` and `release` | 536 cases, 2 214 309 checks, 0 failed. Not stable: one script failed in 1 run out of about 140 (N03) |
| Unit suite, AddressSanitizer | stopped at its first error: a read before the start of an array in the name resolver of the script editor (N02) |
| Unit suite, ThreadSanitizer | all cases pass; 1 data race reported, in a thread that starts another thread (N10) |
| Worker demo and demo script | pass (also under ThreadSanitizer) |
| `test/engine` with the standalone host | 17 of 17 |
| `ctest`, application build | 95 of 95 |
| Build with `-DPHON_WERROR=ON` | fails: the tree is not free of warnings with GCC 15.2 (N15) |
| Benchmarks (`phon_bench --runs 7`, median, ms) | fib 333, loops 320, strings 214, maps 169, dispatch 749, arrays 420 |

## Results at the end

| Suite | Before | After |
|---|---|---|
| Unit suite, `check` and `release` | 536 cases, 2 214 309 checks, 0 failed (unstable, N03) | 545 cases, 2 214 379 checks, 0 failed |
| Unit suite, `debug` | not run | 545 cases, 0 failed |
| Unit suite, AddressSanitizer and UndefinedBehaviorSanitizer | stopped at its first error (N02) | 545 cases, 0 failed, no report of either sanitizer and no leak (one check is left out: the allocation that must fail) |
| Unit suite, ThreadSanitizer | all cases pass, 1 data race (N10) | 545 cases, 0 failed, no report in this run. N10 depends on timing and its cause is unchanged: it is not fixed |
| Worker demo and demo script (plain, AddressSanitizer, ThreadSanitizer) | pass | pass |
| `test/engine` with the standalone host | 17 of 17 | 17 of 17 |
| `ctest`, application build | 95 of 95 | 95 of 95 |
| Statistics suites with `phon_stats` (`run_all.phon`) | not run on the engine before | frequentist: 50 442 passed, 0 failed; Bayesian: 8 966 passed, 0 failed |
| Reproductions of the findings, under the sanitizers, default stack | crashes, reports and wrong results (see the tables below) | the expected result or an error of the script for each one; no report |

The unit suite takes 11 s instead of 5 s (`check` build), and about 20 minutes under AddressSanitizer: most of the added time is the
check of 208 208 slices and the boundary tests of the bytecode.

No existing test was weakened and no tolerance was changed. Two expected values changed, each for a stated reason:

- `test/golden/disasm/controlflow.dis`, one line: `FORPREP 0 8 ; -> 0014` is now `FORPREP 0 9 ; -> 0015`. `FORPREP` makes the
  first test of a counted loop itself and jumps past `FORLOOP` when the loop does not run (finding 8), instead of jumping to
  `FORLOOP`. The line was edited by hand; the other seven golden listings are unchanged.
- `test_name_resolver.cpp`, "scopes of the variables": in `var x = x` written in an inner block, the second `x` was expected to be
  the new variable, as the lowering resolved it. It is now the outer one (finding 10 and N01); the comment of the test says so.

Each fix has its own commit, with a test that fails on the engine before it and passes after it. The scripts
`test_control_flow.phon`, `test_evaluation.phon` and `test_text.phon`, and the unit file `test_lowering.cpp`, are new; the other
tests were added to existing files.

### Bytecode of the existing scripts

The listings of every script that compiles were compared before and after, to see the extent of the changes of the compiler:

- **Engine alone** (listing tool): 82 scripts of the repository compile without the application. With finding 21 as the only
  difference between the two compilers, the 82 listings are identical, and so are those of three generated scripts with 60 001,
  40 000 and 6 500 constants.
- **Application** (`phonometrica -l`, before and after): 267 scripts of `std`, `test`, `docs`, the engine, the plugins of
  `~/Devel/plugins` and the examples of the scripting skill; then the 117 scripts of `test/statistics` with their module path. No
  script that compiled stops compiling. One compiles that did not (`test_control_flow.phon`, which the compiler before could not
  lower). Of the 199 scripts that compile with both, 97 have the same listing and 102 differ. Most differences are the operand of
  `FORPREP` alone (finding 8). The others are operands copied next to a call (finding 9: 70 `MOVE` and 60 `LOADNULL` in all, most
  of them in the tests of this branch; 4 pairs in one script of the PFC plugin, 25 pairs in the statistics tests), 6 `LOADNULL`
  fewer in the tests of references (finding 2), and one `CLOSE` (finding 7). In the first set, 149
  scripts compile with neither build in text mode (119 need a module path, the others functions of the interface); the second
  set runs the statistics scripts again with their path, after which 35 still compile with neither. The tests of `ctest` and the
  statistics suites run most of these scripts.

### Random programs

The earlier audit of the engine found with random programs the errors that hand-written cases had missed, so the same was done for
the changes to control flow, references and copies. `fuzz_control.py` (kept outside the repository) generates programs that mix
loops by reference over local, captured and script variables and over the items of a list of lists, `try`/`catch`/`finally` with
exits and errors at every level, counted and `while` loops, closures that modify the variables around them, variables that hide
others, and copies of lists; each program is also run by a model written in Python, in which a list is copied whenever it is stored
and variables are cells in nested scopes. The outputs must be identical.

| Engine | Programs | Agree with the model | Differ | Left out (the model exceeds its budget of steps) |
|---|---|---|---|---|
| End of the branch, `release` | 60 000 | 59 977 | 1 | 22 |
| End of the branch, AddressSanitizer | 3 000 | 2 998, without a report | 0 | 2 |
| Before (`b86e476f`), `release` | 10 000 | 5 829 | 4 168: 337 do not compile, 59 end with a segmentation fault, 3 772 give another result | 3 |

The program that differs (seed 9987) reduces to N12: a copy of a list made in a `finally` block, after a `return` from a loop by
reference over this list, shares the item that the variable of the loop still refers to, and a later change of this item appears
in the copy. The reduced script gives the same result with the engine before the changes.

Two patterns are left out of the generation, because the engine has a known limit there that this work did not change (N11 and N12
below); both were first found as disagreements between the engine and the model, and behave in the same way before and after.

## Points for the author

These are choices of the language or of its library. Each one is implemented in the way that seemed the most consistent with the
manual and with the rest of the engine, and can be reversed without touching the other fixes.

1. **Exits written in a `finally` block** (finding 1). `return`, `break` and `continue` are allowed there, and replace the exit or
   the error that runs the block, as in Java, Python and JavaScript. They already worked when the block ran after a body that ended
   or after an error; only the path of an early exit crashed the compiler. The alternative is to refuse them (C#), which would
   break scripts that use the form that worked. The manual now advises against them.
2. **First value of a variable** (finding 10, N01, N04). In `var x = x + 1`, `if var x = x`, `while var x = next(x)` and
   `function f(x = x)`, the second `x` is the variable that the new name hides, or an undeclared name. A function stored in a
   variable can still call itself by this name. The script editor followed the previous order, in which the name existed in its own
   first value (and was read before it was written); the other rule would be to make such a use an error.
3. **`split` and separators that are a part of a character** (finding 13). The separator is found as it is written, as by
   `String::split`, `split(text, regex)`, `count` and `replace`. Visible change: a text with Windows line ends, split at `"\n"`,
   keeps the carriage return of each line (it was lost, with the line feed, because the two count as one character).
4. **Counted loop with `nan`** (finding 8). A bound or a step that is `nan` gives a loop that does not run, as before. Making it an
   error, as a step of zero is, would be more informative and would change the behavior of existing scripts.
5. **JSON** (findings 14 and 15, N07). A number too large for a Float and a control character inside a string are errors (they were
   read as infinity, and copied). Two keys of a Table with the same name in JSON are an error; keys that are not texts are still
   written as texts when their names differ (refusing every key that is not a text would be stricter).
6. **`slice(text, from, to)`** (finding 12) stays tolerant of positions beyond the ends, unlike the brackets, which refuse them.
7. **Loop by reference over a local list** (finding 2). The loop works on a copy, as for every other variable. The copy costs 6 %
   on a single loop over a new list, and repeated loops over the same local list take the time that a list of the script always
   took (0.28 s to 0.45 s for 5 loops over a million integers). Keeping the faster path when nothing can observe the list is
   possible, at the price of an analysis of the function.
8. **Limits of the bytecode** (finding 4). A function, or the top level of a script, cannot have more than 65 536 constants, and a
   text counts each time it is written; a block cannot jump over more than 32 767 instructions. Both are now errors with a message
   instead of wrong code. Scripts that are generated from data are the ones that can reach them: wide operands would lift both.

## Findings of the audit

Severity is my own, by the effect on a script that a user would write. "Before" is the engine at `b86e476f`.

| ID | Claim of the audit | Verdict | Severity | Reproduction, before and after | Action | Commit, tests |
|---|---|---|---|---|---|---|
| 1 | An exit written in a `finally` block that an early exit runs makes the lowering recurse | CONFIRMED | High | `try return 1 finally return 2 end` in a function. Before: `[Compile error] function needs too many registers` (the recursion ends when the registers run out); with `break` in both places inside a loop, the compiler overflows its stack (segmentation fault). After: 2; the loop is left once | Fixed with 6: both come from lowering the copy of the block in the state of the exit. An exit in the block replaces the one that runs it (point 1) | `dc07b7e4`, `test_control_flow.phon` |
| 2 | A local collection is null during a loop by reference, and stays null after a caught error | CONFIRMED, and wider: any read of the collection in the body gave null (`len(xs)` failed) | High | The example of the audit. Before: `null` (also `[null, null]` for reads in the body, and `null` after a value that the loop refuses). After: `[1]`, `[[1, 2], [1, 2]]`, the value kept | Fixed as proposed: the local keeps its value and the loop works on a copy. Cost measured (point 7) | `27f63c72`, `test_control_flow.phon` |
| 3 | `break` in a function nested in a loop binds to the loop of the caller | CONFIRMED | High | The example of the audit compiles. The listing shows the first instruction of `outer` rewritten by the patch of the inner jump (`LOADBOOL 0 1 0` became `LOADBOOL 0 4 128`), and the jump of the inner function left at 0. After: `'break' outside of a loop`, at the line of the keyword | Fixed in the parser and in the lowering | `8725b9bc`, `test_lowering.cpp` |
| 4 | Jump distances and constant indices wrap | CONFIRMED | High | A block of 32 768 assignments under `if`: before, the jump goes backwards and the interpreter leaves the code (`unknown opcode` with assertions, undefined otherwise); 65 537 different numbers in a function: before, the last one loads the first (`0` instead of `65535.5`). After: compile errors at the line of the block and of the constant; 32 767 instructions and 65 536 constants still compile and run | Fixed: every wide operand is checked where it is encoded. The audit of the other fields found one more (N06) | `bc902481`, `test_lowering.cpp` |
| 5 | Array sizes and composed strides overflow | CONFIRMED | High | `zeros(4000000000, 4000000000)`: before, segmentation fault (UBSan: overflow at `array.cpp:37`, then `memset` with a wrapped size); `zeros(2000000000, 1000000000)`: overflow at `array.cpp:21`; the two slices of one value: UBSan, overflow at `interpreter.cpp:3308`. After: `[Value error] an Array cannot have so many values`; the slices give `@[1]` without a report | Fixed. An allocation that the system refuses is also an error of the script instead of the end of the process | `168280dd`, `test_array.phon` |
| 6 | The `finally` block of an early exit reads a variable of the body | CONFIRMED | High | The example of the audit. Before: `outer`, `inner`. After: `outer`, `outer` | Fixed with 1 | `dc07b7e4`, `test_control_flow.phon` |
| 7 | `break` and `continue` leave captured variables of the body open | CONFIRMED | High | The example of the audit. Before: 99; with `continue`, three functions that should give 10, 20 and 30 give `[null, null, null]`. After: 7 and `[10, 20, 30]` | Fixed; the variable of the loop itself stays shared, as documented | `62f19bf5`, `test_control_flow.phon` |
| 8 | A Float loop can start at the wrong value or never advance | CONFIRMED | High (a wrong first value without notice; a loop without end) | `for i = 1.0 to 1.0 step 1e20`: before 0, after 1. `for i = 0.1 to 0.1 step 1.0`: before a value below 0.1, after 0.1. `for i = 1.0 to 2.0 step 1e-20`: before, no end; after, an error. An infinite step gave no value; it gives the start | Fixed as proposed. `nan` is left as it was (point 4) | `d5c2dd23`, `test_control_flow.phon` |
| 9 | A local left operand changes after it is evaluated | CONFIRMED | Medium | The example of the audit. Before: 11 for a local `x`, 3 for a variable of the script. After: 3 for both | Fixed, also for the list of `xs[f()]` and `xs[a:f()]` and for `x += f()`, which had the same cause | `c6bde75c`, `test_evaluation.phon` |
| 10 | A condition variable hides the input of its own first value | CONFIRMED; the same holds for every local declaration (N01) and for options (N04) | Medium | The example of the audit. Before: 0. After: 7 | Fixed as proposed (point 2) | `390bd524`, `test_evaluation.phon`, `test_lowering.cpp` |
| 11 | More than 32 axes in a read of a part of an Array shift a bit out of its mask | CONFIRMED as undefined behavior (UBSan: `shift exponent 32` at `lower.cpp:2402`); no wrong result was observed, since the access is refused when it runs | Low | `m[:, 1, ..., 1]` with 33 indices. After: `[Index error] an Array cannot have so many dimensions` at compile time, from the 9th axis, for reads and writes | Fixed with 4 | `bc902481`, `test_lowering.cpp` |
| 12 | `slice` calculates its length before it resolves negative positions | CONFIRMED | Medium | `slice("abcd", 2, -2)`: before "bcd", after "bc"; `slice("abcd", 3, 1)`: before "cd", after "" | Fixed. The function stays tolerant beyond the ends (point 6) | `34599e3e`, `test_text.phon` |
| 13 | `split` discards a combining mark | CONFIRMED, and wider: the carriage return of a Windows line end was lost in the same way, and the letter when the separator was the mark | High for transcriptions (a diacritic lost without notice) | `split("ãb", "a")` with a decomposed ã. Before: `["", "b"]`. After: `["", "̃b"]`, as with a Regex; the pieces joined with the separator give the text back | Fixed by the second option of the audit: the separator is found as it is written, as `String::split` does (point 3) | `25e6b0a2`, `test_text.phon` |
| 14 | `to_json` changes numbers and merges distinct keys | CONFIRMED, both parts | Medium | `to_json(1.0000000000000002)`: before `1`, after `1.0000000000000002`; the largest Float was written as a number that reads as infinity. A Table with the keys `1` and `"1"`: before `{"1":"number", "1":"text"}`, after an error | Fixed | `6c796fa9`, `test_json.phon` |
| 15 | `from_json` accepts malformed numbers | CONFIRMED | Low | `01`, `1.`, `-.5`, `00`, `-01`: before read as 1, 1, -0.5, 0, -1; after `Invalid number at position N`. `1e400`: before `inf`, after `Number too large for a Float` | Fixed | `6c796fa9`, `test_json.phon` |
| 16 | `linspace` loses a finite end when the span overflows | CONFIRMED; with two values the first end was lost too | Low | `linspace(-1e308, 1e308, 3)`: before `[nan, inf, 1e+308]`, after `[-1e+308, 0, 1e+308]` | Fixed as proposed | `701f4ad9`, `test_stdlib.phon` |
| 17 | `split` scans the start of the text again for each field | CONFIRMED, and costlier than estimated: 0.47 s for 10 000 fields of one letter, 46 s for 100 000 | High for long texts | See "Performance" | Removed by the fix of 13: one scan of the bytes. No fast path for ASCII is needed | `25e6b0a2` |
| 18 | Making a view of an Array goes through every selected position | CONFIRMED | Medium | See "Performance" | Implemented as proposed; same results and errors, checked on 208 208 slices against the rule written as a loop | `d47ab535`, `test_slices.phon` |
| 19 | A loop over a text builds the list of all its characters first | CONFIRMED | Medium | See "Performance" | Implemented as proposed | `fe053b04`, `test_text.phon` |
| 20 | Math functions copy a packed view before they read it | CONFIRMED | Low to medium | See "Performance" | Implemented with a separate accessor (`NumArray::packed`), so that `contiguous()` keeps its meaning for the code that reads from the start of a buffer | `ad02c7a7`, `test_array.phon` |
| 21 | Inserting constants is quadratic | CONFIRMED | Low | See "Performance" | Implemented as proposed, from 32 constants; identical bytecode | `cd6c4cfb`, `test_lowering.cpp` |

All 21 findings are confirmed on a build; none is a false positive, intentional behavior or already fixed. Where the fix departs from
the proposal of the audit, the column "Action" says so: `nan` in a counted loop (8), the tolerance of `slice` (12), the choice between
the two readings of `split` (13), and keys that are not texts in JSON (14).

## Additional findings

Found while reproducing and fixing the findings above. "Fixed" ones have a test that fails before the fix.

| ID | Finding | Evidence | Status |
|---|---|---|---|
| N01 | In a function, `var x = x + 1` read the new variable, i.e. a register that had not been written, instead of the `x` that it hides | `var label = "module"` at the top, then `var label = label & "!"` in a function: "null!" instead of "module!"; `var c = c` without an outer `c` compiled and gave a value left by an earlier statement (`true`) | Fixed with 10 (`390bd524`) |
| N02 | The name resolver of the script editor read before the start of the tokens for an option named after a word of the language (`describe(to = "b")`) | AddressSanitizer, `name_resolver.cpp:60`, on `test_options.phon`: the sanitizer suite stopped there | Fixed (`0d89ef9e`) |
| N03 | A List (Table, Set, Array, instance) was looked up in a Set or as a key of a Table by its address for the hash, and by its content for the comparison: a distinct list with the same content was found when the two addresses hashed alike | 11 to 18 of 2000 lookups of `{pair}` for a new `[1, 2]` succeeded; `test_stdlib.phon` ("lists in sets") failed in 1 run of the unit suite out of about 140 | Fixed: by identity, as the test and the comment of the engine intend (`fe80034f`) |
| N04 | The default value of an option that names the option (`function f(gain = gain)`) copied the mark of an option that was not given | `print(f())` printed `<object>` | Fixed with 10 (`390bd524`) |
| N05 | `x = y and x` stored `y` in `x` before it read `x` | 7 instead of 5 for `x = 5`, `y = 7` | Fixed with 9 (`c6bde75c`, `f4673050`) |
| N06 | The 257th variable that a function captures, through two levels of functions, was read as the first | A sum of 257 captured variables gave 143 514 instead of 144 641 | Fixed with 4: a compile error (`bc902481`) |
| N07 | `from_json` accepted a tabulation or a line end inside a string | RFC 8259, section 7 | Fixed (`6c796fa9`) |
| N08 | `from_json` and `to_json` call themselves once per level without a limit | 200 000 brackets: segmentation fault with the default stack | Fixed: 1000 levels (`6c796fa9`) |
| N09 | The cycle collector (`scan_black`, through `list_trace`) calls itself once per level of nesting | A list nested 200 000 deep (`x = [x]` in a loop): segmentation fault with the default stack, before any use of the list | Not fixed: needs a work list in `core/cycle_collector.cpp` |
| N10 | `vm_spawn` adds a reference to the function that it starts without an atomic operation, on the assumption that only one thread starts it; a thread that starts a thread, or two threads that start the same public function, change the count of the same cell from two threads | ThreadSanitizer, `spawn.cpp:265` against `thread_finalize`, in the unit suite, before and after | Not fixed: belongs to the design of the references shared by threads |
| N11 | In a loop by reference, a `return` stores the collection before its value is calculated; if the value or a `finally` block then raises an error that is caught inside the loop, the loop goes on, and a later error keeps the items stored by the `return` | `[10, 20, 3]` instead of `[1, 2, 3]` for the case in `DEVIATIONS.md` (entry 4) | Not fixed; documented |
| N12 | A copy of a list made while one of its items is passed by reference sees the item change: `append(rows[1], f())`, where `f` copies `rows` | `[[1, 2, 16], [3]]` in the copy instead of `[[1, 2], [3]]`, before and after | Not fixed: the corner that `DEVIATIONS.md` lists as a follow-up of "First-class references" |
| N13 | The List that a loop makes of a Set is not freed when the loop ends but at the next cycle collection, which starts after a number of candidates, whatever their size | 160 loops over a Set of 200 000 texts hold 271 MB, 640 loops 1 GB; the same held for texts before finding 19 | Not fixed |
| N14 | A failed allocation ends the process (`out_of_memory`), for everything but the buffer of an Array | Read in `base/alloc.cpp` | Not fixed (the Array case is, with 5) |
| N15 | The engine does not build without warnings with GCC 15.2, so `PHON_WERROR=ON` fails | One warning was a real slip: in `compile_for_each_ref`, `push_local` was outside its `if` (harmless, a nameless local), fixed with 2. Left: four `-Wimplicit-fallthrough` in `runtime/runtime.cpp` and `-Wmaybe-uninitialized` in `core/array.hpp` from the tests | Partly fixed |

## Performance

Timings of the chunk under test alone (a setup chunk builds the data first), median of several runs, engine at `b86e476f` and at
the end of the branch, both `-O3 -DNDEBUG`, same machine and same session. "Equivalence" means that a value calculated from the
result (sizes, sums, first and last items, the text joined back) is identical with both engines; the tests named in the table of
the findings compare the results in full.

The machine was in use by another program during the final runs (about 2 of its 16 threads), so the times are 15 to 20 % above
those of a quiet machine; before and after were measured one after the other. A chunk that takes less than 20 ms was run 31 times,
the others 3 to 21 times. Speedups above a thousand mean that the cost no longer depends on the size: they are measured, but their
exact value says little.

**Finding 17: `split`** (fields joined with the separator, then split; the time before grows with the square of the number of fields,
so the largest size was only run for the first kind of text)

| Benchmark | Input size | Before | After | Speedup | Memory impact | Equivalence verified |
|---|---|---|---|---|---|---|
| split: ASCII, one letter per field | 1000 fields | 5.7 ms | 46 µs | 124.7× | 14 → 14 MB | yes |
| split: ASCII, one letter per field | 10000 fields | 549.0 ms | 434 µs | 1265.1× | 14 → 14 MB | yes |
| split: ASCII, one letter per field | 100000 fields | 54.31 s | 5.5 ms | 9789.4× | 15 → 15 MB | yes |
| split: ASCII, 50 letters per field | 1000 fields | 138.3 ms | 45 µs | 3072.9× | 14 → 14 MB | yes |
| split: ASCII, 50 letters per field | 10000 fields | 13.84 s | 418 µs | 33112.6× | 14 → 14 MB | yes |
| split: French, Russian and Chinese words | 1000 fields | 47.4 ms | 46 µs | 1031.3× | 14 → 14 MB | yes |
| split: French, Russian and Chinese words | 10000 fields | 4.66 s | 512 µs | 9097.6× | 14 → 14 MB | yes |
| split: IPA with combining marks, at spaces | 1000 fields | 28.0 ms | 46 µs | 609.0× | 14 → 14 MB | yes |
| split: IPA with combining marks, at spaces | 10000 fields | 2.69 s | 420 µs | 6408.4× | 14 → 14 MB | yes |

**Finding 18: slices of Arrays and Lists** (the operation is repeated inside the chunk)

| Benchmark | Input size | Before | After | Speedup | Memory impact | Equivalence verified |
|---|---|---|---|---|---|---|
| view of a whole Array: a[:] | 1000 values, 20000 times | 5.5 ms | 684 µs | 8.1× | 14 → 14 MB | yes |
| view of a whole Array: a[:] | 100000 values, 1000 times | 24.3 ms | 36 µs | 674.0× | 14 → 14 MB | yes |
| view of a whole Array: a[:] | 10000000 values, 10 times | 25.2 ms | 3 µs | 8386.0× | 82 → 82 MB | yes |
| column of a matrix: m[:, 2] | 1000 values, 20000 times | 10.6 ms | 700 µs | 15.1× | 14 → 14 MB | yes |
| column of a matrix: m[:, 2] | 100000 values, 1000 times | 49.7 ms | 36 µs | 1380.5× | 14 → 14 MB | yes |
| column of a matrix: m[:, 2] | 10000000 values, 10 times | 49.4 ms | 2 µs | 24705.5× | 387 → 311 MB | yes |
| assignment to a whole Array: a[:] = 1 | 1000 values, 20000 times | 17.9 ms | 10.6 ms | 1.7× | 14 → 14 MB | yes |
| assignment to a whole Array: a[:] = 1 | 100000 values, 1000 times | 89.5 ms | 52.3 ms | 1.7× | 14 → 14 MB | yes |
| assignment to a whole Array: a[:] = 1 | 10000000 values, 10 times | 135.9 ms | 103.3 ms | 1.3× | 82 → 82 MB | yes |
| assignment to a column: m[:, 2] = 1 | 1000 values, 20000 times | 41.3 ms | 21.4 ms | 1.9× | 14 → 14 MB | yes |
| assignment to a column: m[:, 2] = 1 | 100000 values, 1000 times | 207.4 ms | 103.8 ms | 2.0× | 14 → 14 MB | yes |
| assignment to a column: m[:, 2] = 1 | 10000000 values, 10 times | 234.7 ms | 133.0 ms | 1.8× | 311 → 311 MB | yes |
| assignment to a whole List: xs[:] = 0 | 1000 values, 20000 times | 60.1 ms | 45.6 ms | 1.3× | 14 → 14 MB | yes |
| assignment to a whole List: xs[:] = 0 | 100000 values, 1000 times | 302.6 ms | 229.9 ms | 1.3× | 14 → 14 MB | yes |
| assignment to a whole List: xs[:] = 0 | 1000000 values, 50 times | 149.9 ms | 119.1 ms | 1.3× | 14 → 14 MB | yes |

A view with a step, and a reversed view, behave as the view of a whole Array (4 to 12 000 times faster according to the size).

**Finding 19: loops over a text**

| Benchmark | Input size | Before | After | Speedup | Memory impact | Equivalence verified |
|---|---|---|---|---|---|---|
| loop over every character, ASCII | 1000 characters, 200 times | 31.9 ms | 8.0 ms | 4.0× | 14 → 14 MB | yes |
| loop left at the first character, ASCII | 1000 characters, 100 times | 14.1 ms | 7 µs | 2012.1× | 14 → 14 MB | yes |
| loop over every character, ASCII | 100000 characters, 2 times | 34.0 ms | 8.2 ms | 4.1× | 15 → 14 MB | yes |
| loop left at the first character, ASCII | 100000 characters, 100 times | 1.43 s | 8 µs | 178931.5× | 90 → 14 MB | yes |
| loop over every character, ASCII | 1000000 characters, 1 times | 209.6 ms | 41.1 ms | 5.1× | 92 → 14 MB | yes |
| loop left at the first character, ASCII | 1000000 characters, 100 times | 15.42 s | 8 µs | 1927050.4× | 5427 → 14 MB | yes |
| loop over every character, IPA with combining marks | 1000 characters, 200 times | 41.1 ms | 8.5 ms | 4.9× | 14 → 14 MB | yes |
| loop left at the first character, IPA with combining marks | 1000 characters, 100 times | 18.0 ms | 8 µs | 2250.6× | 14 → 14 MB | yes |
| loop over every character, IPA with combining marks | 100000 characters, 2 times | 43.2 ms | 9.1 ms | 4.8× | 15 → 14 MB | yes |
| loop left at the first character, IPA with combining marks | 100000 characters, 100 times | 1.85 s | 8 µs | 231743.2× | 90 → 14 MB | yes |
| loop over every character, IPA with combining marks | 1000000 characters, 1 times | 258.3 ms | 45.8 ms | 5.6× | 92 → 14 MB | yes |
| loop left at the first character, IPA with combining marks | 1000000 characters, 100 times | 19.96 s | 8 µs | 2495190.9× | 5429 → 14 MB | yes |

The memory before is that of the lists of characters, which were only freed at the next cycle collection (N13).

**Finding 20: functions that read a view** (the row "no view" is a control: the same function on an Array of its own)

| Benchmark | Input size | Before | After | Speedup | Memory impact | Equivalence verified |
|---|---|---|---|---|---|---|
| sqrt of a column: sqrt(m[:, 2]) | 1000 rows, 2000 times | 7.4 ms | 4.2 ms | 1.8× | 14 → 14 MB | yes |
| sum of a column: sum(m[:, 2]) | 1000 rows, 2000 times | 4.5 ms | 1.5 ms | 3.1× | 14 → 14 MB | yes |
| two columns added: m[:, 2] + m[:, 3] | 1000 rows, 2000 times | 6.9 ms | 684 µs | 10.1× | 14 → 14 MB | yes |
| sqrt of a whole Array (no view) | 1000 rows, 2000 times | 4.2 ms | 4.5 ms | 0.9× | 14 → 14 MB | yes |
| sqrt of a column: sqrt(m[:, 2]) | 100000 rows, 20 times | 8.4 ms | 4.6 ms | 1.8× | 14 → 14 MB | yes |
| sum of a column: sum(m[:, 2]) | 100000 rows, 20 times | 5.2 ms | 1.4 ms | 3.7× | 14 → 14 MB | yes |
| two columns added: m[:, 2] + m[:, 3] | 100000 rows, 20 times | 12.2 ms | 1.3 ms | 9.7× | 14 → 14 MB | yes |
| sqrt of a whole Array (no view) | 100000 rows, 20 times | 4.3 ms | 4.3 ms | 1.0× | 14 → 14 MB | yes |
| sqrt of a column: sqrt(m[:, 2]) | 1000000 rows, 2 times | 22.5 ms | 7.0 ms | 3.2× | 59 → 51 MB | yes |
| sum of a column: sum(m[:, 2]) | 1000000 rows, 2 times | 5.6 ms | 1.5 ms | 3.8× | 44 → 37 MB | yes |
| two columns added: m[:, 2] + m[:, 3] | 1000000 rows, 2 times | 24.5 ms | 3.9 ms | 6.2× | 67 → 51 MB | yes |
| sqrt of a whole Array (no view) | 1000000 rows, 2 times | 5.9 ms | 5.9 ms | 1.0× | 59 → 59 MB | yes |
| mean of a moving window of 400 values | signal of 100000 values | 922 µs | 315 µs | 2.9× | 14 → 14 MB | yes |
| mean of a moving window of 400 values | signal of 1000000 values | 8.5 ms | 3.3 ms | 2.6× | 14 → 14 MB | yes |
| sqrt of every other value (strided, still copied) | 500000 values, 4 times | 18.7 ms | 17.4 ms | 1.1× | 25 → 25 MB | yes |

**Finding 21: constants** (the chunk is compiled at each run and defines a function without calling it, except the script that fills
a table, which also runs; the largest size of each kind is the median of five processes of three runs, since a session that
compiles the same large chunk many times keeps every version of it)

| Benchmark | Input size | Before | After | Speedup | Memory impact | Equivalence verified |
|---|---|---|---|---|---|---|
| compiling a function with different numbers | 100 constants | 40 µs | 39 µs | 1.0× | 14 → 14 MB | yes |
| compiling a function with different numbers | 1000 constants | 474 µs | 363 µs | 1.3× | 14 → 14 MB | yes |
| compiling a function with different numbers | 10000 constants | 16.2 ms | 3.6 ms | 4.5× | 15 → 15 MB | yes |
| compiling a function with different numbers | 60000 constants | 470.7 ms | 29.8 ms | 15.8× | 20 → 23 MB | yes |
| compiling a function with texts | 100 constants | 42 µs | 40 µs | 1.1× | 20 → 20 MB | yes |
| compiling a function with texts | 1000 constants | 583 µs | 423 µs | 1.4× | 20 → 20 MB | yes |
| compiling a function with texts | 10000 constants | 20.5 ms | 4.9 ms | 4.2× | 20 → 20 MB | yes |
| compiling a function with texts | 30000 constants | 127.8 ms | 19.8 ms | 6.5× | 20 → 20 MB | yes |
| script that fills a table, one line per entry | 500 entries | 588 µs | 481 µs | 1.2× | 20 → 20 MB | yes |
| script that fills a table, one line per entry | 5000 entries | 25.1 ms | 7.7 ms | 3.3× | 20 → 20 MB | yes |
| script that fills a table, one line per entry | 20000 entries | 227.2 ms | 30.6 ms | 7.4× | 20 → 20 MB | yes |
| compiling a small function (6 constants) | 7 lines | 5 µs | 5 µs | 1.0× | 20 → 20 MB | yes |

**Existing benchmarks** (`phon_bench --runs 9`, median in ms; the engine before was measured twice, before and after the engine at the
end, to show the noise)

| Benchmark | Before | Before, second time | After | Instructions executed, after against before (reduced size, callgrind) |
|---|---|---|---|---|
| fib | 371.6 | 379.2 | 370.2 | -0.00 % |
| loops | 354.2 | 360.9 | 345.7 | -0.94 % |
| strings | 227.5 | 228.1 | 234.9 | -0.18 % |
| maps | 285.7 | 282.7 | 327.5 (best 291.7) | -0.10 % |
| dispatch | 788.1 | 803.9 | 833.9 | -0.22 % |
| arrays | 519.0 | 517.4 | 533.1 | +0.00 % |

None of these benchmarks executes more instructions than before: the differences of a few percent in `strings`, `maps`, `dispatch`
and `arrays` are noise of the machine and of the placement of the code, to which this interpreter is known to be sensitive (10 to
20 % for the same instructions). No slowdown of the interpreter loop was measured.

New benchmarks of the suite, at the end of the branch (median of 9 runs, ms): split 41.3, slices 69.4, text_loop 119.1, views
138.1, constants 21.9. The engine before does not finish them in a reasonable time (`slices` alone makes 400 000 views of a million
values, each of which took about 2 ms).

**Measured costs of the corrections** (not optimizations)

| Change | Case | Before | After |
|---|---|---|---|
| Finding 2: loop by reference over a local list | one loop over a new list of a million integers, 5 times | 0.50 s, 77 MB | 0.53 s, 84 MB |
| | five loops over the same local list of a million integers | 0.28 s, 77 MB | 0.45 s, 147 MB |
| | five loops over the same list of the script (unchanged path, for reference) | 0.45 s | 0.45 s |
| Finding 9: operand copied next to a call | 200 000 items read and written with a call in the index or the value | 0.04 s | 0.04 s |
| Finding 4: checks of the operands | compiling a small function | 5 µs | 5 µs |
| Unit suite | `check` build | 5 s | 11 s |

## Remaining limits and risks

- **Not fixed** (see the additional findings): the recursion of the cycle collector on very deep nesting (N09), the reference count
  of a function that two threads start (N10), the two corners of loops and arguments by reference (N11, N12), the lists of ended
  loops that wait for the cycle collector (N13), and the end of the process when memory runs out for anything but an Array (N14).
- **Behavior that existing scripts may notice**: the carriage returns kept by `split` (point 3); `slice` with a position of 0 or
  before the start (`slice("abcd", 0, 2)` was "abc", is "ab"); a declaration such as `var total = total + x` in a function, which
  now reads the outer `total` instead of an unwritten register, or is refused if there is none; a Float loop whose step cannot
  change its variable, which is an error instead of a loop without end; JSON texts with raw control characters or numbers such as
  `01`, which are refused; `to_json` of a Table with the keys `1` and `"1"`, which is refused; scripts beyond the limits of point 8,
  which no longer compile (they ran wrong code before).
- **Cost**: an operand copied next to a call (two instructions per expression of the form `x + f()` or `xs[f()]`), and the copy of
  the list of a loop by reference (point 7). The interpreter loop itself is unchanged except for `FORPREP`/`FORLOOP`, the slices,
  and the loop over a text.
- **Portability.** Everything was built and run with GCC 15.2 on Linux x86-64 only. By inspection: the code added uses `std::lerp`,
  `std::to_chars` for doubles with a precision (already used by `phon/application/praat.cpp` and `phon/analysis/export_r.cpp`, and
  available from the deployment target of macOS 13.3) and the vendored `fast_float` instead of `std::from_chars` for doubles (which
  older versions of macOS lack); the overflow checks go through the wrappers of `base/bits.hpp`; the test that asks for more memory
  than the system has is left out under the sanitizers of GCC, Clang and MSVC. Clang, MSVC, macOS and Windows were not run.
