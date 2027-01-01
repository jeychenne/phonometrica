# Phonometrica Engine

The scripting engine of Phonometrica: a compiler to bytecode, a register-based virtual
machine, a standard library and a C++ embedding API, in C++20. It does not depend on the
application, on Qt or on the user interface. Its only dependencies are PCRE2 (vendored in
`phon/third_party/pcre2`) and a thread library, so that it can be configured and tested on
its own.

This directory is self-contained: sources, `CMakeLists.txt`, tests, golden files, Unicode
data, example and benchmarks. Headers are included as `<phon/engine/...>` from the **root
of the repository**.

## Documentation

- [`design/design.md`](design/design.md): semantics and syntax of the language.
- [`design/architecture.md`](design/architecture.md): C++ architecture, from the
  representation of values to the embedding API.
- [`design/references.md`](design/references.md): model and implementation of `ref`.
- `docs/scripting/`, at the root of the repository: manual of the language for its users.

The first three describe the engine as it is. Comments in the sources cite their sections
by number: do not renumber them, and update the text when the behavior changes.

## Layout

```
base/         definitions, byte allocation, size-class heap, Unicode, file system
core/         Value, Variant, Cell, Handle, containers, cycle collector
object/       classes, instances, equality and hashing, generic functions and dispatch
types/        String, atom table, List, Table, Set, numeric array, File, Regex
compile/      scanner, parser, AST, lowering, disassembler
language/     token scan and name resolver for the script editor
vm/           opcodes, prototypes, functions, isolate, interpreter, debugger
concurrency/  channels, spawn, transfer, module snapshots, thread pool, parallel_map
lib/          standard library
runtime/      Runtime, typed registration of C++ functions and classes, bootstrap
test/         unit/ (C++), scripts/ (.phon acceptance tests), golden/ (AST, bytecode)
bench/        benchmarks and their reference timings (BASELINE.md)
examples/     repl.cpp, a complete host application, and demo.phon
tools/        unicode/, the generator of the Unicode tables and its data
```

The headers directly in `phon/` (`phon/runtime.hpp`, `phon/string.hpp`, `phon/list.hpp`,
…) belong to the application. Most of them forward to a header of the engine, and
`phon/runtime.hpp` is the one to include in order to embed it.

## Conventions

- Modern C++ with RAII. A raw pointer is only used for an object that is not owned and may
  be null; otherwise, use a reference, a `unique_ptr`, or a `Handle` for an object of the
  engine.
- 0-based indices everywhere in C++; the 1-based indices of scripts are converted at the
  boundary.
- The rules marked **[INVARIANT]** in the design documents are relied on by other parts of
  the engine.

## Building and testing

All commands run from the **root of the repository**. Building the application builds the
library `phon_engine`. The other targets are `EXCLUDE_FROM_ALL`: a plain build does not
show that a change has broken `phon_unit_tests`, `phon_repl` or `phon_bench`, which must
be named.

```sh
cmake --build <build-dir> --target phon_unit_tests phon_repl phon_bench
<build-dir>/phon/engine/phon_unit_tests
ctest --test-dir <build-dir> -R '^(unit|example_workers|example_file)$' --output-on-failure
```

The engine has three tests in CTest: the unit tests (`unit`), which also run the
acceptance scripts and compare the golden files, and two runs of the example host. CTest
builds the test programs first.

To work on the engine without the application, which requires neither Qt nor libsndfile:

```sh
cmake -S . -B build/engine -DWITH_APPLICATION=OFF -DWITH_GUI=OFF -DPHON_BUILD_DOCS=OFF
cmake --build build/engine --target phon_unit_tests
```

After an intended change of the AST or of the bytecode, write the golden files again and
review the difference:

```sh
PHON_UPDATE_GOLDEN=1 <build-dir>/phon/engine/phon_unit_tests
```

`phon_repl` is convenient to try something out: without argument, it is an interactive
console; with a file, it runs the script.

## Options

These CMake options are defined in the `CMakeLists.txt` of this directory:

- `-DPHON_SANITIZE=ON`: AddressSanitizer and UndefinedBehaviorSanitizer.
- `-DPHON_TSAN=ON`: ThreadSanitizer. It cannot be combined with `PHON_SANITIZE`.
- `-DPHON_WERROR=ON`: warnings are errors. The sources compile without warning with
  `-Wall -Wextra`.

The unit tests must pass in the three configurations (ordinary, AddressSanitizer,
ThreadSanitizer), in particular after a change of the reference counting or of the
threads.
