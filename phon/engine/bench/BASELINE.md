# Benchmark baseline

Recorded results for the microbenchmark suite (architecture §14). Run with:

```
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target phon_bench
./build-release/phon_bench            # whole suite
./build-release/phon_bench --runs 9 fib dispatch   # subset, more repeats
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
