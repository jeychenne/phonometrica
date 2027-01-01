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
~/Qt/6.11.0/macos/bin/qmake qscintilla.pro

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

### 4. Oldest supported version of macOS

The application is built for macOS 13.3 or later (`CMAKE_OSX_DEPLOYMENT_TARGET`, set at the top of
`CMakeLists.txt`). Homebrew's libsndfile and codecs only run on the version of macOS they were installed on: they are
fine for development, with a warning from the linker, but not for a release. Before the first release build, build these
libraries for macOS 13.3 (about a minute; the sources are downloaded and checked):

```bash
packaging/macos/build_audio_libs.sh ~/Temp/build/audio-libs
```

Then put this folder before Qt in the options of CMake, from an empty build folder. In an existing one, add
`-U 'SNDFILE*'`, since the path of libsndfile is kept in the cache, and delete `Phonometrica.app/Contents/Frameworks`,
since the libraries that are already there are not replaced:

```bash
-DCMAKE_PREFIX_PATH="$HOME/Temp/build/audio-libs;$HOME/Qt/6.x.x/macos"
```

`packaging/macos/deploy_mac.sh` refuses to make the disk image if a library needs a newer macOS than the application.

## Presets

`CMakePresets.json` holds the options of the usual configurations (CMake 3.21 or later). They are optional: a plain
`cmake -B build`, as above, does not read them.

| Preset | Content |
|---|---|
| `app` | the application and the test programs, without the speech models and the manual |
| `whisper` | the complete application: transcription, forced alignment, manual |
| `stats` | the scripting engine and `phon_stats`, the command-line host of the statistics; Qt is not needed |
| `asan` | as `stats`, Debug, with AddressSanitizer and UndefinedBehaviorSanitizer (GCC, Clang) |
| `tsan` | as `stats`, with ThreadSanitizer (GCC, Clang) |
| `perf` | same options as `stats`, in a folder of its own for timings |

```bash
cmake --preset stats
cmake --build build/stats --target phon_stats
./build/stats/test/stats_host/phon_stats -I test/statistics/lib test/statistics/frequentist/run_all.phon
```

Each preset builds in `build/<preset>`, which git ignores. To build elsewhere, or to add options of your own such as
`CMAKE_PREFIX_PATH`, write a `CMakeUserPresets.json` (also ignored by git) whose presets inherit these:

```json
{
  "version": 3,
  "configurePresets": [
    { "name": "local-app", "inherits": "app", "binaryDir": "$env{HOME}/builds/phonometrica/app" }
  ]
}
```

In the `stats`, `asan`, `tsan` and `perf` configurations, build the targets by name as above: the application itself
needs the parts that they leave out.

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
test/gui/run_smoke_events.sh build/phonometrica        # signals sent when a file is added or a project opened
test/gui/run_smoke_settings.sh build/phonometrica      # settings write/read round trip
test/gui/run_smoke_plugins.sh build/phonometrica       # plugin contract: modules, requires, ids
test/gui/run_smoke_plugin_reload.sh build/phonometrica # Plugins > Reload all plugins
test/gui/run_smoke_plugin_install.sh build/phonometrica # install/update (local server stands in for GitHub)
```

Statistics validation (slow; needs a Release build — Debug model fits take hours). The suites run with `phon_stats`, built
with the `stats` preset (see [Presets](#presets)), and not with the application, which lacks some of the functions they use:

```bash
./build/stats/test/stats_host/phon_stats -I test/statistics/lib test/statistics/frequentist/run_all.phon
./build/stats/test/stats_host/phon_stats -I test/statistics/lib test/statistics/bayesian/run_all.phon
```

On Windows, the tests are not isolated from your profile: they redirect `HOME` and the XDG variables, which Windows ignores.
The script tests read your real preferences, and `test/gui/run_smoke_*.sh` must not be run from Git Bash or MSYS, since these
tests would write to your real settings.

See `phon/engine/README.md` for the engine's own options (`PHON_SANITIZE`,
`PHON_TSAN`, `PHON_WERROR`) and for configuring it without the application layer.

## Continuous integration

Three workflows of GitHub Actions (`.github/workflows/`) run on every push to `main` and on every pull request that
touches the files they concern:

- **Scripting engine** (`engine.yml`): build of the engine's programs (`phon_unit_tests`, `phon_repl`, `phon_bench`),
  its unit tests, the two runs of the example host, and the script-level tests of `test/engine`.
- **Statistics** (`stats.yml`): build of the `stats` preset, unit tests (those of the engine included), frequentist and
  Bayesian suites, and the exported models, refitted in R. The estimates of the Bayesian models are compared with the
  stored results of Stan (`test/statistics/export_r/stan_store`), and a model without a valid entry is a failure. The
  timing guards are not run, and neither is Stan: after a change of an exported program or of its data, run
  `test/statistics/export_r/run_export_r.sh --sample --long` locally and commit the new entries.
- **Documentation** (`docs.yml`): Sphinx build with warnings as errors, `tools/check_docs.py`, and
  `tools/generate_api_manual.py --check`.

Three others, one for each system, only run for a release, when a version tag (`v1.0.0`) is pushed, or when they are
started by hand:

- **Linux** (`linux.yml`): build of the complete application on Ubuntu 26.04 (speech tools included) and all the `ctest`
  cases except the timing guards; Debian package, installed and run on a second machine that has no development files.
  The package is built in the `ubuntu:26.04` container, because GitHub's own Ubuntu 26.04 machines compile for processors
  with AVX2 (x86-64-v3); `packaging/linux/check_baseline.sh` checks that it runs on every x86-64 processor.
- **macOS** (`macos.yml`): complete application for Apple silicon and for Intel, checked with
  `packaging/macos/deploy_mac.sh`, main window included; build of the `stats` preset on Apple silicon, unit tests and
  script-level tests. The tests of the application and the statistics suites are not included.
  On the Intel machine, the icon service of macOS may never answer, which blocks the first window: the run then passes
  with the warning "Main window not checked", and the application must be opened on a real Mac.
- **Windows installer** (`windows.yml`): complete application, checked and put in an installer. The tests are not
  included.

The section "Making a release" below gives the steps.

To start one by hand, on any branch, open the Actions tab of the repository, select the workflow and press
"Run workflow". A newer push cancels the run in progress on the same branch. The page of a run shows the "Results" line
of each suite, and the full logs are kept there for 14 days, under "Artifacts".

## Packages

The files used to make the installers are in `packaging/`:

| System | Command | Result |
|---|---|---|
| Debian, Ubuntu, Mint | `packaging/linux/build_deb.sh`, from any folder (see `debian/README.md`) | `.deb` file next to the source tree |
| macOS | `packaging/macos/deploy_mac.sh`, from any folder, after setting `VERSION` and `OUTDIR` at its top, or with an application built by GitHub (see below). It signs the application with the "Developer ID Application" certificate of the computer and `packaging/macos/entitlements.plist` (needed to record sounds), and has the disk image notarized by Apple. The certificate and the notarization profile are installed once (see [Certificate for macOS](#certificate-for-macos)) | `package/Phonometrica-<version>.dmg` in the build folder |
| Windows | `packaging/windows/build_installer.ps1`, from a Visual Studio developer prompt (the options are at its top). It signs the installer with `-Sign` | `packaging\windows\setup_phonometrica.exe` |

### Making a release

GitHub builds and checks the packages of the three systems. The applications of macOS and Windows are then signed on your
own computers: the certificates and their passwords are not stored on GitHub.

1. Set the version number in `CMakeLists.txt`, `debian/changelog`, `packaging/windows/windows.rc` and
   `packaging/linux/org.phonometrica.Phonometrica.metainfo.xml`. The workflows stop if they differ.
2. In the Actions tab, start "Linux", "macOS" and "Windows installer" by hand on `main`, and fix any failure.
3. Push the tag:

   ```bash
   git tag v1.2.0
   git push origin v1.2.0
   ```

   The three workflows run again. "Linux" adds the `.deb` file to a draft release, which remains invisible to users until
   you publish it on GitHub.
4. Download the applications from the page of each run, under "Artifacts" (they are kept for 14 days), then sign them as
   described below. The `setup_phonometrica.exe` on the page of the run is not signed: it is only meant for tests.
5. Add the two disk images and `setup_phonometrica.exe` to the draft release, then publish it. A published release is
   never changed by the workflows.

The scripts below must be run from a source tree that is at the commit of the tag.

**macOS.** The certificate and the notarization profile are installed once (see below),
and Qt must be installed, in the version of the workflow. Run the script on each of the two files, also when
the browser has unpacked them (`Phonometrica.app`):

```bash
packaging/macos/deploy_mac.sh ~/Downloads/Phonometrica-1.2.0-unsigned.zip
packaging/macos/deploy_mac.sh ~/Downloads/Phonometrica-1.2.0-intel-unsigned.zip
```

The disk image is in the folder `package` of a new folder next to the file, whose name ends in `-signing`. Both can be
made on a Mac with an Apple processor.

**Windows.** Install Inno Setup 6 and the Windows SDK, make the certificate available (with a certificate in the cloud,
log in to its program), then run the script in PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build_installer.ps1 -Sign `
    -Application $HOME\Downloads\phonometrica-windows-unsigned.zip
```

It signs the application, the libraries that have no signature, the installer and the uninstaller. If the computer has
several certificates for signing code, choose one with `-Certificate <thumbprint>`.

### Certificate for macOS

To be done once on a computer:

1. The "Developer ID Application" certificate, from <https://developer.apple.com/account/resources/certificates>, or its
   `.p12` backup. `security find-identity -v -p codesigning` must list it. If it does not, install Apple's intermediate
   certificate, [DeveloperIDG2CA.cer](https://www.apple.com/certificateauthority/DeveloperIDG2CA.cer), in the "login"
   keychain.

   The certificate and its key must be in the "login" keychain, not in "System": otherwise macOS asks for the name and
   password of an administrator for every file that is signed, without an "Always Allow" button. To install the `.p12`
   backup in the right place, then let `codesign` use the key without asking (the first command asks for the password of
   the `.p12` file, the second one for that of the Mac session):

   ```bash
   security import <file>.p12 -k ~/Library/Keychains/login.keychain-db -T /usr/bin/codesign
   security set-key-partition-list -S apple-tool:,apple:,codesign: -s ~/Library/Keychains/login.keychain-db
   ```

2. The notarization profile: `xcrun notarytool store-credentials phonometrica`, with an app-specific password made on
   <https://account.apple.com>.

`SIGN_IDENTITY=none` makes a disk image without a signature, and `NOTARY_PROFILE=none` one that is not notarized: for
tests only, since macOS refuses to open them on the computers of users.

### Libraries of the macOS and Windows workflows

The versions of Qt, QScintilla, Boost and libsndfile are at the top of the jobs, with the checksums of the last three; on
macOS, libsndfile and its codecs come from `packaging/macos/build_audio_libs.sh`. These libraries
are kept in the cache of the repository, and installed again when a version changes.

### Checks of the Debian package

The workflow `linux.yml` makes the package with `packaging/linux/build_deb.sh`, checks it with `lintian`, then installs it
on a clean machine, without the recommended packages, and runs `packaging/linux/check_installed.sh`: files and plugins of
Qt, `packaging/check_package.phon`, main window without a screen. The package is only added to the draft release if the
tests of the application have passed.

## Build options on macOS

Add the following options to CLion (or your own build environment):

```bash
-DCMAKE_PREFIX_PATH=/Users/julien/Qt/6.11.3/macos -DSPHINX_BUILD=/Users/julien/.venvs/phon-docs/bin/sphinx-build
```

