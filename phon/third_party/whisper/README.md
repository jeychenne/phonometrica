# Vendored whisper.cpp

**Upstream:** <https://github.com/ggml-org/whisper.cpp>
**Version:** v1.9.6 (bundles ggml 1.0.0)
**License:** MIT (see `LICENSE`)

This directory contains a pruned, CPU-only subset of whisper.cpp used by Phonometrica's
speech-to-text feature (`phon/application/transcriber.{hpp,cpp}`).

## What's included

- `include/whisper.h`, `src/whisper.cpp`, `src/whisper-arch.h`, `src/whisper-logging.h` —
  the whisper inference library itself.
- `src/aneforge/` — Apple Neural Engine glue. Upstream compiles it unconditionally; it is
  a no-op except on Apple Silicon, where it only `dlopen()`s an optional runtime.
- `ggml/include/*.h` — seven public ggml headers (core, allocator, backend, cpp wrappers,
  CPU backend, optimizer, gguf). The backend headers not copied here (`ggml-cuda.h`,
  `ggml-metal.h`, `ggml-vulkan.h`, ...) correspond to backends we don't enable, and their
  `#include` sites in `ggml-backend-reg.cpp` are all guarded by `#ifdef GGML_USE_*`.
- `ggml/src/` — core sources: `ggml.c`, `ggml.cpp`, `ggml-alloc.c`, `ggml-backend.cpp`,
  `ggml-backend-meta.cpp`, `ggml-backend-dl.cpp`, `ggml-backend-reg.cpp`, `ggml-opt.cpp`,
  `ggml-threading.cpp`, `ggml-quants.c`, `gguf.cpp`, the internal headers they need, and
  `ggml-version.h.in` (configured into `ggml-version.h` by our `CMakeLists.txt`).
- `ggml/src/ggml-cpu/` — CPU backend: generic kernels, `repack`, `tiled`, `amx`, and the
  SIMD kernels for `arch/x86` and `arch/arm` only. Other architectures fall back to the
  generic implementations via `arch-fallback.h`. The `amx/` sources are internally guarded
  on Intel AMX macros, so they are effectively empty on non-Sapphire-Rapids CPUs.
- `ggml/src/ggml-cpu/llamafile/` — llamafile's tiled matrix products (`sgemm.cpp`, `sgemm.h`,
  MIT, Mozilla Foundation), enabled with `GGML_USE_LLAMAFILE` (upstream's `GGML_LLAMAFILE=ON`).
  Added 2026-12-13 for the speaker embedding model, whose f32 convolutions ran several times
  slower with the built-in dot products.

## What's NOT included

- GPU and accelerator backends (CUDA, Metal, Vulkan, OpenCL, SYCL, CANN, HIP, WebGPU, ...).
- BLAS integration (`ggml-blas`), RPC, OpenMP (ggml uses its own thread pool instead).
- `ggml-cpu/kleidiai` (downloads KleidiAI at configure time), `ggml-cpu/spacemit`.
- `ggml-cpu/arch/{powerpc,riscv,s390,loongarch,wasm}` and the `cpu-feats.cpp` files
  (only used for upstream's dynamically loaded multi-variant CPU backends).
- Parakeet (`include/parakeet.h`, `src/parakeet.cpp`), CoreML, OpenVINO and Vitis AI
  encoder glue.
- Examples, tests, sample WAVs, language bindings, model-download/convert scripts.
- Upstream's build system.

Full source tarball: ~10 MB compressed; vendored here: ~4.4 MB.

## How it's built

See `CMakeLists.txt` in this directory. Four static libraries are produced:

1. `ggml-base` — tensor ops, allocator, backend abstraction, optimizer, quantization.
2. `ggml-cpu`  — CPU backend (generic + x86/ARM SIMD kernels, weight repacking).
3. `ggml`      — backend registry; statically registers the CPU backend via `GGML_USE_CPU`.
4. `whisper`   — the inference entry point.

The top-level `phon-app` target links `whisper` when `WITH_WHISPER=ON` (the default).
Turn it off with `cmake -DWITH_WHISPER=OFF` to skip the compile entirely.

## Updating the vendored copy

To bump to a newer whisper.cpp tag:

1. Clone upstream: `git clone --depth 1 --branch vX.Y.Z https://github.com/ggml-org/whisper.cpp.git`
2. Copy the file set listed above into this directory.
3. Re-read `ggml/src/ggml-cpu/CMakeLists.txt` in the new upstream to check whether the
   CPU source list has changed (new files, removed files). Update our `CMakeLists.txt`
   accordingly.
4. Re-scan `#include "..."` directives across the vendored tree to confirm no new
   internal header is referenced that isn't already present or guarded.
5. Update `PHON_WHISPER_VERSION` / `PHON_GGML_VERSION` in `CMakeLists.txt` (from the
   upstream top-level and `ggml/CMakeLists.txt`) and this README.
6. Check `../PATCHES.md` for local patches to reapply.
