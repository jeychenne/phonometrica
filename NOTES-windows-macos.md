# modern-ui on Windows and macOS: what to check

Hand-off for the Windows and macOS sessions. Written 2026-12-08.

The `modern-ui` branch (the future 1.0.0) has only been built and tested on **Linux**: Debian 13, GCC 14, Qt 6.8.2, X11, a 4K display at a fractional scale of 1.7. It is 56 commits ahead of `main`, counted from the merge base `3af132c` ("Improved intensity tracking", 0.9.12). `main` is the last state known to work on all three platforms.

Everything below is either code that has never been compiled on your platform, or behaviour that can only be checked there. It is ordered by risk.

---

## 1. Build first

- **Qt 6.8 or later is required.** The theme calls `QStyleHints::setColorScheme()` (`phon/gui/theme/theme.cpp`), which appeared in Qt 6.8. CMake doesn't check the version, so an older Qt fails at compile time.
- **New vendored library: espeak-ng 1.52** (`phon/third_party/espeak-ng`, about 1,800 files). It is used for text-to-phone conversion in forced alignment, through the option `WITH_ESPEAK`, which is on by default and requires `WITH_WHISPER`.
  - Its `CMakeLists.txt` is our own and has MSVC branches (the `compat/` headers and `getopt.c`), but it has never been built with MSVC, MinGW or Apple clang.
  - At build time it compiles a program, `espeak-ng-compiler`, and runs it to compile the language data (target `espeak-ng-data`). The first build is therefore noticeably longer.
  - If it blocks you, configure with `-DWITH_ESPEAK=OFF`. Forced alignment then falls back to its own pronunciations.
- **whisper.cpp is unchanged** from `main` (v1.9.6, CPU only). The new wav2vec2 aligner (`phon/application/wav2vec2.cpp`) also uses only the CPU ggml backend, so there is no Metal or BLAS.
- **ggml's processor flags changed** (2026-12-19, only tested on Linux x86): `/arch:AVX2` with MSVC (there was no flag before), AVX2/FMA/F16C/BMI2 with MinGW and on Intel Macs, `-mcpu=apple-m1` on Apple silicon (was `-mcpu=native`). CMake prints them on the line "ggml CPU kernels". Check that it is right, that transcription works, and that the binary also runs on an older computer than the one that built it. `phon/application/speech_cpu.hpp` has an MSVC branch that has never been compiled.
- **Bundled fonts** (Inter, JetBrains Mono NL, Noto Sans) are compiled in as Qt resources from `fonts/`. There is nothing to deploy.
- **The app icons were regenerated** with `tools/make_app_icon.py`: `icons/phonometrica.ico`, `icons/phonometrica.icns`, and `windows.rc`, which also carries version 1.0.0.0. Check that the icon looks right in the Windows taskbar and Explorer, and in the macOS Dock and Finder.

## 2. Tests

Run `ctest` in the build directory. The branch adds many test targets. The GUI ones run with `QT_QPA_PLATFORM=offscreen`.

| test | what it covers | platform notes |
|---|---|---|
| `atomic_save` | safe saving (see section 3) | **has `_WIN32` branches that have never been compiled** |
| `textgrid` | TextGrid reading and writing, encodings | **has `_WIN32` branches**; files saved by Praat in `test/data/textgrid` |
| `relink`, `legacy_project` | missing files, projects from before 0.9 | paths |
| `query` | queries, including parallel scan, measurement and sound loading | threads |
| `script_mode` | `phonometrica -r test/sound/test_script_mode.phon` | see section 7 |
| `model_download` | downloads, against an HTTP server inside the test on `127.0.0.1` | may trigger a firewall prompt |
| `annotation_view`, `inspector_settings`, `protocol_query` | GUI, offscreen | |
| `elan`, `harmonics`, `time_stretch`, `alignment`, `phonetizer`, `g2p`, `eda_*` | | `g2p` and `phonetizer` need the espeak-ng data built |
| `ui_colours` | no colour literals or `setStyleSheet()` outside the theme | needs Python 3, otherwise skipped |
| `build_test_binaries` | builds the test programs excluded from a plain build | first test, others depend on it |

## 3. Highest risk: atomic saves (`phon/utils/atomic_file.cpp`)

Every save now writes a temporary file next to the target and then replaces the target with it. This covers projects, annotations, scripts, notes, queries, concordances, datasets, settings, and the TextGrid, ELAN, CSV and R exports. A failed save shows an error, and the document stays marked as modified.

- **Windows** (never compiled):
  - The temporary file is `~<name>.<random>.tmp`, created with `CreateFileW(CREATE_NEW)` and flushed with `_commit`.
  - It replaces the target with `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`. On `ERROR_ACCESS_DENIED`, a sharing violation or a lock violation, it retries 20 times at 50 ms intervals, because antivirus software, indexers and sync clients briefly hold files.
  - A read-only target is refused up front.
- **macOS:** files are flushed with `fcntl(F_FULLFSYNC)`, falling back to `fsync`.
- **Check by hand:**
  - Saving in a OneDrive, iCloud or Dropbox folder, and on a network drive.
  - Saving while the file is open in another program: an annotation in Praat, a CSV in Excel.
  - Saving a read-only file, and saving to a full or read-only volume. You should get an error, not silence.
  - On Windows, that no `~*.tmp` files are left behind.
- **Known side effect, worth deciding on:**
  - The replaced file is a new file, so whatever belonged to the old one is lost: Finder tags, extended attributes and creation date on macOS, custom ACLs and the hidden attribute on Windows.
  - On Linux, symbolic links are followed (the file they point to is replaced). On Windows, shortcuts and symlinks are not handled specially.

## 4. Theme and display

- **Fusion style everywhere.** The new theme (`phon/gui/theme/`) uses Fusion plus `PhonStyle` on all three platforms, so the native look is intentionally gone. Light, dark or system mode goes through `setColorScheme()`.
- **Things to check:**
  - The Windows title bar follows dark mode.
  - Switching the OS theme while the app runs updates it (`colorSchemeChanged`).
  - On macOS, the "Automatic (system accent)" accent picks up the system accent colour (Preferences > Appearance).
- **SVG assets.** Icons used in the stylesheet (checkbox ticks, radio dots, combo box chevrons, dock close and float buttons) are written as SVG files to a `QTemporaryDir` and referenced with `url("...")` in the generated stylesheet. If they are missing, the temporary path is the first suspect, for example a Windows user name with non-ASCII characters or spaces.
- **High-DPI.** Selection edges, cursors and the playhead are now drawn snapped to the device-pixel grid (`SignalPainter::drawCrispVerticalLine` and `fillCrispRect`), so both edges of a selection have the same width at fractional scales. Check at 125% and 150% on Windows and on a Retina display (DPR 2). Both edges of a selection should look identical, and the waveform and spectrogram should look sharp.
- **Rendering speed.** The sound and annotation views were made much faster (cached layers, faster pitch, intensity and formant drawing), but only measured on Linux. Scroll and zoom on a long file, and report anything sluggish.

## 5. Fonts

- **Concordance alignment.** The targets and their left and right contexts use a monospace font that covers IPA (`ipaMonoFont()` in `phon/gui/font_helpers.cpp`), so that contexts of N characters line up.
- **Noto Sans Mono is now bundled** (`fonts/NotoSansMono-Regular/Bold.ttf`, OFL), so the same font is used on every platform. On Windows, it replaces Consolas, which is narrower than the other fonts of the chain and would have broken the alignment.
- **What to check:** in a concordance, the targets and contexts should be in Noto Sans Mono, and the columns should line up with IPA characters and diacritics. If they don't, check that the font was registered at startup (`Theme::initialize()`).

## 6. Keyboard, mouse and audio

- **Space plays and pauses, Escape stops.** In sound and annotation views, Space plays the selection if there is one, otherwise the window; Space again pauses and resumes. Esc stops.
  - On Linux, Esc used to produce "Ambiguous shortcut overload", caused by a window-wide Escape `QShortcut` in the file manager, now restricted to its search field. Check that Esc stops playback and that no such warning appears.
- **Time strip.** Hovering the time strip (the axis) over the selection darkens it and shows a play button; clicking it plays the selection.
- **Playback.** Check playback speed (time-stretched playback), pause and resume (no glitch, resumes at the right place), and stop. The backends differ by platform: WASAPI or DirectSound on Windows, CoreAudio on macOS. The ALSA path is the only one tested.
- **Zoom with the wheel.** Ctrl+wheel zooms; on macOS Qt maps Ctrl to Cmd, so it's Cmd+wheel. The extra right-Ctrl tracking, for keyboard layouts where right Ctrl is a level-5 shift, is Linux-only and does nothing elsewhere.
- **New shortcuts with Ctrl** (Cmd on macOS): Ctrl+K (command palette), Ctrl+E, Ctrl+[ and Ctrl+], Ctrl+\, Ctrl+0, Ctrl+Shift+E/X/7/8/9, and Ctrl+Shift+A. Check that none of them collides with a system shortcut on macOS.
- **F5 to F9** (measurements in sound views) are unchanged from `main`. On macOS they need Fn unless the function keys are set as standard.

## 7. Scripts run from the command line (text mode)

- **What changed:** text mode now initializes the settings, read-only. It reads the user's preferences or the defaults, never writes them, and registers the sound formats. Before this, `get_intensity`, `get_formants`, `get_pitch` and similar functions crashed in text mode.
- **On Windows and macOS:**
  - `Settings::initialize` is now given `argv[0]` in text mode, and derives the resources directory from it. That directory is wrong if `argv[0]` has no path, but nothing in text mode is known to need it.
  - The `script_mode` test redirects `HOME`, which isolates the profile on macOS but not on Windows: there the settings directory comes from `SHGetFolderPathW(CSIDL_PROFILE)`. The test then reads your real preferences, read-only.
  - The Windows executable is a `WIN32` (GUI-subsystem) program. Under ctest its output goes through pipes and should be captured, but from a console, script output may not be visible. This hasn't changed.

## 8. Forced alignment and model downloads

- **Model location:** models are downloaded to `QStandardPaths::GenericDataLocation`/Phonometrica/Models. That is `%LOCALAPPDATA%\Phonometrica\Models` on Windows and `~/Library/Application Support/Phonometrica/Models` on macOS.
- **HTTPS:** downloads need Qt's TLS plugin in the deployed app. `windeployqt` and `macdeployqt` normally include it; check one real download from the packaged app, not only the build tree.
- **espeak-ng data:** a post-build step copies it next to the binary on Windows, and into `Phonometrica.app/Contents/Resources/espeak-ng-data` on macOS. **The Windows installer must ship the `espeak-ng-data` folder next to `phonometrica.exe`**, like the VAD model. The macOS bundle gets it from the build. The lookup order is in `espeak_data_directory()` in `phon/application/forced_aligner.cpp`.

- **TIFF export:** it needs Qt's `qtiff` plugin, which belongs to the separate "Qt Image Formats" module of the Qt installer. Install the module before running `windeployqt` or `macdeployqt`. Without it, the **Save as** menus don't offer TIFF; the `figure_export` test is then reported as skipped.

## 9. Other changes worth a quick look

- **Threads in queries.** Acoustic queries now load sound files in parallel through the query pool (`Query::load_sounds_in_parallel`, `Sound::open_quietly`), and the search and measurements were already parallel. Run a first acoustic query on a real corpus of FLAC files. It should be several times faster than with the `parallel` setting of the `query` category turned off, and give the same results. That setting is not in the Preferences dialog: change it in the settings file, or with `Settings::set_value` in a test. On Windows, paths reach libsndfile as wide strings.
- **Crash recovery.** A copy of unsaved changes is kept in `<settings dir>/Recovery`, updated every minute, with a `QLockFile`. Kill the app with unsaved changes, for example from Task Manager or Force Quit, then restart: it should offer to restore them.
- **Projects from before 0.9** now open with a warning instead of being refused.
- **ELAN import and export, and figure export** (PNG, PDF, SVG) are new: try one of each.
- **Praat TextGrids:**
  - Reading was rewritten: short format, scientific notation, UTF-16 with or without a byte order mark, Latin-1.
  - Writing uses Praat's long format, with full precision and a dot as decimal separator whatever the locale. On Windows and macOS, check a file saved in a French or German locale, and that Praat opens what Phonometrica writes.
- **Open in Praat.** On macOS a path ending in `.app` is completed with `/Contents/MacOS/Praat` (`preferences_dialog.cpp`), as before.

---

If something fails, the Linux session that wrote these notes knows the code well: report the failure, its output, and the platform details.
