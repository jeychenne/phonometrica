# Building Phonometrica

## macOS

### 1. Install Qt

Download and install Qt 6.11 or later from the [official Qt installer](https://www.qt.io/download).

### 2. Install QScintilla

QScintilla must be built from source against your Qt installation.

Download the source from:  
https://www.riverbankcomputing.com/software/qscintilla/download

Then build and install:

```bash
cd QScintilla-2.x.x/src
~/Qt/6.5.0/macos/bin/qmake qscintilla.pro

# Remove a deprecated macOS dependency that no longer ships with modern Xcode
sed -i '' 's/-framework AGL//g' Makefile

make -j$(sysctl -n hw.logicalcpu)
make install
```

> **Note:** `make install` places the library and headers directly into your Qt tree,
> where CMake will find them automatically.

### 3. Configure and Build

Pass the path to your Qt installation via `CMAKE_PREFIX_PATH`:

```bash
cmake -B build -DCMAKE_PREFIX_PATH=~/Qt/6.x.x/macos
cmake --build build -j$(sysctl -n hw.logicalcpu)
```

Replace `6.x.x` with your actual Qt version (e.g. `6.11.0`).

## Processor requirements of the speech models

Transcription, alignment, speaker separation, part of speech tagging and Silero pause detection run on ggml, whose
kernels are compiled for a baseline that most computers support, on every platform, so that a build can be distributed:

- Intel/AMD (Linux, Windows, Intel Macs): AVX2, i.e. most processors since 2013. On older ones, these features report an
  error and the rest of the application works.
- Apple silicon: M1 and later.

For a build that only runs on your own computer, `-DPHON_GGML_NATIVE=ON` targets its processor instead, which can be
faster (not available with MSVC). **Never use it for a release**: the application could crash on other computers.

## Documentation

The manual (`docs/`) is built with the application, which opens it from the Help menu. It needs Sphinx and the Furo
theme:

```bash
pip install -r docs/requirements.txt
```

On Debian and Ubuntu, install the packages `python3-sphinx` and `furo` instead. To build the application without the
manual, configure it with `-DPHON_BUILD_DOCS=OFF`.

To look at the manual without building the application, run `docs/mkdoc.sh`. The website (`website/`) holds the same
manual and a few pages of its own:

```bash
python3 website/build.py
```

The result, `website/_site`, is uploaded as it is to the root of the server, with the hidden file `.htaccess`. The
version and the installers offered for download are in `website/release.toml`. `website/screenshots/capture.py` makes the
screenshots.

## Tests

The test programs are built with the application unless the build is configured with `-DPHON_BUILD_TESTS=OFF`, as the
`.deb` package is (`debian/rules`).

Two suites, neither built by a plain `cmake --build`:

```bash
# C++ unit suite for the scripting engine (phon/engine/test/unit)
cmake --build build --target phon_unit_tests
./build/phon/engine/phon_unit_tests

# ctest also runs the two phon_repl acceptance cases, so build phon_repl as well --
# otherwise ctest reports them as "Not Run" and fails
cmake --build build --target phon_repl
ctest --test-dir build --output-on-failure

# Script-level suite, through the application binary
./build/phonometrica -r test/engine/run_all.phon
```

The engine's targets are `EXCLUDE_FROM_ALL`, so if you change anything on its
include surface, build `phon_unit_tests`, `phon_repl` and `phon_bench` **by name** —
a plain application build will not reveal breakage in the latter two.

Offscreen GUI smokes, for behaviour that only exists once the window is up. Each
builds a throwaway profile, runs the app under `QT_QPA_PLATFORM=offscreen`, and
gates on a probe's result file:

```bash
test/gui/run_smoke_formants.sh build/phonometrica      # formant natives, 2-D shapes
test/gui/run_smoke_script_debug.sh build/phonometrica  # the debug preference
test/gui/run_smoke_settings.sh build/phonometrica      # settings write/read round trip
test/gui/run_smoke_plugins.sh build/phonometrica       # plugin contract: modules, requires, ids
test/gui/run_smoke_plugin_reload.sh build/phonometrica # Plugins > Reload all plugins
test/gui/run_smoke_plugin_install.sh build/phonometrica # install/update (local server stands in for GitHub)
```

Statistics validation (slow; needs a Release build — Debug model fits take hours):

```bash
PHON_MODULE_PATH=$PWD/test/statistics/lib \
    ./build-rel/phonometrica -r test/statistics/frequentist/run_all.phon
```

See `phon/engine/README.md` for the engine's own options (`PHON_SANITIZE`,
`PHON_TSAN`, `PHON_WERROR`) and for configuring it without the application layer.

## Build options on macOS

Add the following options to CLion (or your own build environment):

```bash
-DCMAKE_PREFIX_PATH=/Users/julien/Qt/6.11.3/macos -DSPHINX_BUILD=/Users/julien/.venvs/phon-docs/bin/sphinx-build
```

