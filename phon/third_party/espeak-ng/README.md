# Vendored espeak-ng

**Upstream:** <https://github.com/espeak-ng/espeak-ng>
**Version:** 1.52.0 (tag `1.52.0`, commit 4870adf)
**License:** GPL-3.0-or-later (see `COPYING`); `src/compat/getopt.c` is BSD-2-Clause (`COPYING.BSD2`), the Unicode
data compiled into `src/ucd-tools` is under the Unicode licence (`COPYING.UCD`).

Phonometrica uses espeak-ng only to convert text to phones (grapheme-to-phoneme conversion) for forced alignment:
see `phon/application/g2p.{hpp,cpp}`. The acoustic model of the aligner (facebook/wav2vec2-xlsr-53-espeak-cv-ft) was
trained on espeak phonemizations, so espeak-ng's phones are symbols of its inventory. It is enabled by the CMake
option `WITH_ESPEAK` (on by default, requires `WITH_WHISPER`).

## Why vendored

Like whisper.cpp, and for the same reasons: Windows and macOS have no system package, Linux distributions ship
different versions (Debian 13 has 1.51, without development headers unless `libespeak-ng-dev` is installed), and
the pronunciations, which feed the alignment, should not depend on the machine. The library is small (2 MB of C) and
builds with CMake alone.

## What's included

- `src/libespeak-ng/` — the library sources needed for text-to-phoneme conversion, with their headers. Speech
  synthesis code that the translator calls (`wavegen.c`, `synthesize.c`...) is compiled but never produces audio.
- `src/include/` — public headers (`espeak-ng/espeak_ng.h`, `speak_lib.h`) and the `compat/` headers upstream adds
  for MSVC.
- `src/ucd-tools/src/` — Unicode character database used by the library.
- `src/espeak-ng.c` and `src/compat/getopt.c` — upstream's command-line program, built as `espeak-ng-compiler` and
  run at build time to compile the language data (getopt only on MSVC).
- `phsource/` — phoneme definitions (with the sound samples they reference: the phoneme compiler needs them), minus
  `phsource/mbrola`.
- `dictsource/` — pronunciation rules and word lists of every language, plus `extra/cmn_listx` and `extra/yue_listx`
  (Mandarin and Cantonese words; without them, Chinese characters are mostly unknown).
- `espeak-ng-data/lang/` — language definitions (voices).
- `CMakeLists.txt` — ours. It replaces upstream's build: no audio output (pcaudiolib), no Klatt, speechPlayer, MBROLA
  or sonic, no asynchronous mode; `config.h` is written directly.

## What's NOT included

- Docs, tests, Android/Windows/emscripten projects, vim files, `speechPlayer`, Klatt and MBROLA sources.
- `espeak-ng-data/voices/` (voice variants and MBROLA voices: synthesis only).
- `dictsource/extra/ru_listx` (23 MB): the large Russian word list. Russian then relies on rules and the smaller
  `ru_list`, which gets word stress wrong more often. To use it, copy it from upstream into `dictsource/extra/`: the
  build picks up any `extra/<lang>_listx` it finds.

## Build

`CMakeLists.txt` builds the static library `espeak-ng` and the custom target `espeak-ng-data`, which compiles
intonations, phonemes and one dictionary per language into `${CMAKE_BINARY_DIR}/espeak/espeak-ng-data` (8 MB, a few
seconds). The top-level `CMakeLists.txt` copies that folder next to the executable (as for the Silero VAD model):

| Platform | Location |
|---|---|
| Build tree, Windows | `<binary dir>/espeak-ng-data` |
| macOS | `Phonometrica.app/Contents/Resources/espeak-ng-data` |
| Linux (`make install`) | `<prefix>/share/phonometrica/espeak-ng-data` |

`ForcedAligner` looks in the same places (and in the directory named by the environment variable `PHON_ESPEAK_DATA`).
Packaging: the Windows installer must ship the `espeak-ng-data` folder next to `phonometrica.exe`, and the macOS
bundle already gets it in `Contents/Resources` from the post-build step (check that the deployment script keeps it).
Cross-compiling would need a host build of `espeak-ng-compiler` (the data files are the same on every little-endian
platform).

Compile definitions: `N_PATH_HOME=1024` (upstream's 160-byte data path buffer is too short for deep build or
installation directories), `LIBESPEAK_NG_EXPORT=1` (static library).

## Local patches

- `src/include/compat/{endian,getopt,unistd}.h`: `__has_include_next` is defined as 0 where the compiler doesn't have it
  (Visual C++). Same lines as in upstream's development version after 1.52.0: drop the patch when upgrading.

## Upgrading

1. Clone the new tag and copy the same files (see above); keep `CMakeLists.txt` and this README.
2. Compare upstream's `src/libespeak-ng/CMakeLists.txt` (source list) and `cmake/data.cmake` (dictionary list) with
   ours.
3. Build, run `ctest -R g2p` and `test_g2p <build>/espeak --stats <lang> <word list>` to check that the phones still
   map onto the model's inventory.
