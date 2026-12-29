# Benchmark baseline

Recorded results for the microbenchmark suite (architecture §14). Run with:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target phon_bench
./build/phon/engine/phon_bench            # whole suite
./build/phon/engine/phon_bench --runs 9 fib dispatch   # subset, more repeats
```

Each benchmark runs on a fresh `Runtime` (no module-state carryover); the harness
reports best and median wall-clock over N runs.

## M8 perf pass (2026-07-10)

Machine: AMD Ryzen 7 8745HS (16 threads), Linux, GCC, `-O3 -DNDEBUG`.

| benchmark | work                                        | best (ms) | median (ms) |
|-----------|---------------------------------------------|----------:|------------:|
| fib       | `fib(32)` recursive — ~7M calls, CALLG      |     341   |     345     |
| loops     | 20M-iteration Float accumulator (ADD/MUL)   |     314   |     317     |
| strings   | 2M CONCAT (`&`) with Integer stringify      |     199   |     202     |
| maps      | 400k Table insert + 400k lookup, string keys|     157   |     163     |
| dispatch  | 5M mono + 15M poly generic calls (IC)       |     777   |     784     |
| arrays    | 40× (sqrt+sin+sum+mean) over a 1e6 Array    |     402   |     409     |

Notes:

- **maps** was **O(n²)** before this pass: an indexed store to a module/upvalue-held
  container (`t[k] = v` at module scope) cloned the whole container on every write
  because the binding's slot kept a second reference alive during `SETINDEX`. The fix
  recorded here (`emit_index_unshare`, which emptied the binding around the store) was
  later withdrawn because it was not exception-safe, and `maps` stopped finishing. It
  was fixed again, differently, on 2026-12-06 — see the next section.
- **fib**/**dispatch** benefit from the CALLG inline cache now caching the resolved
  `GenericFunction` per call site, skipping the by-name registry lookup on every call.

## In-place stores (2026-12-06)

Same machine, GCC 14.2, `-O3 -DNDEBUG`, 7 runs. Recorded when `Opcode::INPLACE` replaced
the withdrawn `emit_index_unshare` (DEVIATIONS item 37): a store through a module binding,
an upvalue, a `ref`, a field or another container is made in place when that path is the
container's only owner. The other benchmarks do not exercise it and are within noise of
the previous engine measured the same day.

| benchmark | best (ms) | median (ms) |
|-----------|----------:|------------:|
| fib       |     333   |     336     |
| loops     |     351   |     377     |
| strings   |     203   |     210     |
| maps      |     147   |     150     |
| dispatch  |     724   |     734     |
| arrays    |     399   |     406     |

Filling a container one element at a time, wall-clock for the whole script (before → after;
"before" is the engine at commit `cb33cce`):

| container, reached through          | n = 20 000 before | n = 20 000 after | n = 400 000 after |
|-------------------------------------|------------------:|-----------------:|------------------:|
| `Table`, module binding             |           4642 ms |             8 ms |            124 ms |
| `Table`, upvalue                    |           4524 ms |             9 ms |            158 ms |
| `Table`, field (`h.items[k] = v`)   |           4636 ms |            13 ms |            132 ms |
| `Table`, nested (`o["in"][k] = v`)  |           4658 ms |             9 ms |            155 ms |
| `List`, module binding              |            545 ms |             4 ms |             33 ms |
| `NumArray`, module binding          |           1135 ms |             4 ms |             30 ms |
| `Table`, plain local (control)      |              8 ms |             7 ms |            138 ms |

## Audit of December 2026 (2026-12-28)

Same machine, GCC 15.2, `-O3 -DNDEBUG`, 9 runs. The machine was in use by another program during these runs (about 2 of its 16
threads): the times are 15 to 20 % above those of a quiet machine, and the engine before the audit (`b86e476f`) was measured in the
same conditions for comparison.

| benchmark | before, median (ms) | after, median (ms) |
|-----------|--------------------:|-------------------:|
| fib       |     372             |     370            |
| loops     |     354             |     346            |
| strings   |     228             |     235            |
| maps      |     286             |     328            |
| dispatch  |     788             |     834            |
| arrays    |     519             |     533            |

The six benchmarks execute as many instructions as before, or a little fewer (callgrind on reduced sizes: between -0.9 % and
0.0 %): the differences above are noise, to which `maps` and `dispatch` are the most sensitive.

Five benchmarks were added for the operations that the audit made faster (`dev/audit-ledger-engine.md`, a working file kept outside the
repository, has the timings before and after for several sizes). The engine before the audit does not finish `split`, `slices` and `text_loop`
in a reasonable time: one split of 20 000 fields took about 2 s, one view of a million values 2 ms, and one loop left at the first
character of 700 000 the time of a complete loop.

| benchmark | work                                                                 | best (ms) | median (ms) |
|-----------|----------------------------------------------------------------------|----------:|------------:|
| split     | 20× split of 20 000 ASCII fields and of 20 000 IPA words             |      39   |      41     |
| slices    | 400 000 views of an Array of 1e6 and of a matrix; 60 slice assignments |    67   |      69     |
| text_loop | 3 loops over 700 000 characters; 200 000 loops left at once          |     116   |     119     |
| views     | sqrt, sum and sum of two columns of 1e6 rows, 10×; 50 000 window means |   129   |     138     |
| constants | compiling and running a script of 20 000 lines that fill a table     |      20   |      22     |
