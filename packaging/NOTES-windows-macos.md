# Windows and macOS: points to check before 1.0

Written 2026-12-08 for the `modern-ui` branch, rewritten 2026-12-22 (at `8f94598a`) now that this work is on `main`.

| Platform | State |
|---|---|
| Linux | Development platform: built and tested daily |
| macOS | Builds and runs; the few adjustments needed were committed. Points left to check: section 9 |
| Windows | **Nothing after 0.9.12 (`3af132c`, 4 December) has been built**: about 260 commits, with the new interface, the aligner, the tagger, speaker separation, the plugin system and most of the statistical engine |

The Windows points come from reading the code on Linux, not from a build. **Certain** marks an error that follows from
the rules of the compiler or from the code itself; the others are risks. Sections are in the order of a first session on
Windows.

---

## 1. Before the first build

- **Line endings.** The repository has no `.gitattributes`. With `core.autocrlf=true`, the default of Git for Windows,
  the text files are checked out with CRLF, including the espeak-ng sources and the reference files of the tests. Check
  the setting, and use a fresh clone if it is `true`:

  ```bash
  git clone -c core.autocrlf=false https://github.com/jeychenne/phonometrica.git
  ```

- **Qt 6.8 or later**, because of `QStyleHints::setColorScheme()`. CMake doesn't check the version: an older Qt fails at
  compile time. QScintilla must be built against the same Qt. Install the **Qt Image Formats** module as well (TIFF
  export).
- **Sphinx and Furo.** The manual now uses the Furo theme: `pip install -r docs/requirements.txt`. Without it, the build
  of the manual fails, and so does the build of the application. `-DPHON_BUILD_DOCS=OFF` skips the manual.
- **A short first build.** `-DPHON_BUILD_TESTS=OFF` leaves out about 50 test programs. Build the application alone first,
  then turn the tests on.
- **Build type.** Use Release or RelWithDebInfo. In Debug, model fits are very slow and the timing tests fail.
- **Location.** Keep the clone and the build in a short path without accents or other non-ASCII characters (see
  espeak-ng in sections 2 and 5).

## 2. Compilation

### Errors already fixed

Two errors that MSVC was bound to give were corrected on 22 December, after the commit above. Make sure that the Windows
checkout has these changes:

- `phon/analysis/posthoc_text.cpp`: `__attribute__((format(...)))` is now only seen by GCC and Clang;
- `phon/gui/theme/theme_qss.cpp`: the stylesheet, one literal of 28,715 bytes, is cut into three. Before version 14.51,
  MSVC refuses a literal of more than about 16,380 bytes (error C2026, "string too big").

### Risks

- **Source encoding.** Targets linked to Qt get `/utf-8` from Qt; the others don't: `phon_engine`, `phon_stats`,
  `test_alignment`, `test_g2p`, `test_markdown`, the `test_eda_*` programs. MSVC then reads their sources in the code page of the system. On a
  Western European system, ordinary strings usually come out unchanged, with C4819 warnings at most. If IPA symbols are
  wrong in `test_alignment` or `test_g2p`, or if there are syntax errors near accented characters, this is the first
  suspect. Remedy: `add_compile_options(/utf-8)` next to `/bigobj`, inside `if(MSVC)`.
- **espeak-ng 1.52** (`phon/third_party/espeak-ng`), never built with MSVC here. The sources are upstream's, but the
  `CMakeLists.txt` is ours.
  - First suspects: the headers in `src/include/compat`. `unistd.h`, `getopt.h` and `endian.h` use
    `__has_include_next`, which is a GCC and Clang extension.
  - The build compiles `espeak-ng-compiler`, then runs it to make the language data. If this step fails, read the logs
    in `<build>/espeak` and `<build>/espeak/dictsource`. The program opens files with narrow paths: avoid non-ASCII
    characters in the build path.
  - To go on without it: `-DWITH_ESPEAK=OFF`. Forced alignment then uses its own pronunciations.
- **ggml.** Compiled with `/arch:AVX2` since 19 December (no flag before). CMake must print `ggml CPU kernels: x86,
  flags: /arch:AVX2`; if it prints `generic`, the architecture was not recognized and transcription will be very slow.
  The MSVC branch of `phon/application/speech_cpu.hpp`, which refuses processors without AVX2, has never been compiled.
- **Other code never compiled on Windows:** `phon/utils/atomic_file.cpp`, cmark-gfm (Markdown notes), and the `_WIN32`
  branches of the tests.
- **Macros of `windows.h`.** `sound.hpp` includes it, so it reaches most of the interface. A strange syntax error on a
  variable named `near`, `far` or `small` comes from there. `plot_widget.cpp:670` has a `near`, harmless as long as that
  file doesn't include `sound.hpp`.
- **Memory.** `mixed_model.cpp` has more than 16,000 lines and uses Eigen heavily. If the compiler runs out of memory
  (C1060), build with fewer parallel jobs.

## 3. First run

- **Missing DLLs.** Qt, QScintilla and libsndfile must be on the `PATH` or next to the executable.
- **Folders next to `phonometrica.exe`**, copied by the build: `docs`, `models` (Silero) and `espeak-ng-data`.
- **Theme.** Fusion with our own style, on every platform. Check:
  - light, dark and system modes, and a change of the Windows theme while the application runs;
  - the title bar in dark mode;
  - the icons drawn by the stylesheet (check boxes, radio buttons, arrows of combo boxes, dock buttons). They are SVG
    files in a temporary folder: if they are missing, suspect its path, for instance a user name with an accent.
- **High-DPI.** At 125 % and 150 %: both edges of a selection have the same width; the waveform and the spectrogram are
  sharp; dialogs are not cut off. Scroll and zoom in a long file: drawing speed was only measured on Linux.
- **Fonts.** Inter, JetBrains Mono NL, Noto Sans and Noto Sans Mono are compiled in. In a concordance, the columns must
  line up with IPA characters and diacritics.
- **Icon** in the taskbar and Explorer. In the properties of the file, check the accents of "Léa Courdès-Murphy":
  `packaging/windows/windows.rc` is in UTF-8, declared with `#pragma code_page(65001)` since 23 December.
- **Files from Explorer.** Drop files on the icon of the application, and on its window. Try names with accents and IPA
  characters. The installer registers no file type, so a double-click on a project doesn't open it.
- **Help.** Open a page from the Help menu, and one that points to a section. Windows drops the `#section` part of the
  address, so the application goes through a redirection page in the temporary folder.

## 4. Saving files

Every save writes a temporary file next to the target, then replaces the target with it (`atomic_file.cpp`). On Windows,
the temporary file is `~<name>.<random>.tmp` and the replacement uses `MoveFileExW`, tried 20 times at 50 ms intervals
when an antivirus or a sync client holds the file. This code can lose data if it is wrong, so check it early:

- save in an ordinary folder, a OneDrive folder and a network drive;
- save while the file is open in Praat or Excel;
- save a read-only file: there must be an error, not silence, and the document must stay marked as modified;
- check that no `~*.tmp` file is left.

**Known side effect:** the target is a new file, so custom permissions and the hidden attribute are lost.

**Crash recovery.** End the application from the Task Manager with unsaved changes, then restart it: it must offer to
restore them. Copies are made every minute in the `Recovery` folder of the settings.

## 5. Speech tools

- **Models** are in `%LOCALAPPDATA%\Phonometrica\Models`. Download one: this tests HTTPS, the checksum and the final
  renaming, which an antivirus can block while it scans the file.
- **In order:** find silences (Silero), transcription, transcription with several speakers, forced alignment,
  phonemization, part-of-speech tagging. Try a sound whose path has accents.
- **Transcription in the background.** The window must stay usable. Cancel one, and close the application during another.
- **Speed.** Compare with Linux on the same sound. A large difference points to the ggml flags (section 2).
- **espeak-ng and non-ASCII folders.** espeak-ng opens its data with narrow paths. If the application is in a folder such
  as `C:\Users\Léa\Apps`, the data are found but probably can't be read. The default folder, `Program Files`, is safe.

## 6. Other features to try

- **Audio.** Playback uses DirectSound. Check play, pause and resume, stop, slower playback (new time stretcher), and
  recording. Space plays and pauses, Esc stops.
- **Keyboard.** Ctrl+K, Ctrl+E, Ctrl+[ and Ctrl+], Ctrl+\\ and the other new shortcuts. On a Canadian or French
  keyboard, brackets and the backslash need AltGr, so some of them may be out of reach.
- **Plugins.** Install https://github.com/jeychenne/PFC from GitHub and from a ZIP file, then update and remove it. The
  installer renames folders (`Plugins\.staging`, `Plugins\.backup`), which Windows refuses if a file inside is open: a
  plugin with a page or a script open in the application, a folder open in a terminal, an antivirus scan. The renaming is
  not tried again, unlike in atomic saves. If an update fails, check that the previous version still works.
- **Open in Praat.** Default path: `C:\Program Files\Praat.exe`. Try with Praat closed, then already running.
- **Acoustic queries.** Sounds are loaded on several threads. Run one on a real corpus; the results must be the same with
  `parallel` turned off in the `query` settings.
- **Statistics.** Many fits now run on several threads. Fit a Bayesian mixed model and compare with Linux. Results based
  on random draws may differ slightly: some code uses `std::normal_distribution`, whose algorithm depends on the
  compiler, so the same seed doesn't give the same draws.
- **Export:** a figure in PDF, SVG, PNG and TIFF, a model to R, an annotation to ELAN and to TextGrid. With Windows in
  French, numbers must keep a decimal point.
- **`run_process()`** in scripts. Its tests use `/bin/sh` and are skipped on Windows. Try `Rscript.exe` with a path that
  contains spaces.

## 7. Scripts from the command line

- **No visible output.** `phonometrica.exe` is a program without a console: redirect its output to see it
  (`phonometrica.exe -r script.phon > out.txt 2>&1`). The output is in UTF-8, which an older console displays badly.
- **Non-ASCII paths.** `-r` takes the path in the code page of the system and reads it as UTF-8: a script in a folder with
  accents is probably not found. Files opened in the interface are not affected.
- **Application found through the `PATH`.** Its folder is derived from `argv[0]`. With a bare `phonometrica`, the current
  folder is taken instead, and scripts don't find the espeak-ng data or the Silero model. Give the full path. Linux has a
  fix (`Settings::initialize`); Windows needs the same with `GetModuleFileNameW`.

## 8. Tests

Run `ctest --output-on-failure` from a developer prompt: the first test, `build_test_binaries`, calls the compiler. The
DLLs of Qt, QScintilla and libsndfile must be on the `PATH`.

**Your profile is not isolated on Windows.** The tests redirect `HOME` and the XDG variables, which Windows ignores:

- `script_mode` and the other script tests read your real preferences, and may fail if you changed the defaults of the
  analyses. They don't write them.
- **`model_download` fails (certain)** on "models folder is under the data folder", and stops there rather than write to
  your models folder. Before 24 December, it left small fake models in it (`a.gguf`, `b.gguf`...): delete them.
- **Don't run `test/gui/run_smoke_*.sh`** from Git Bash or MSYS: they would use, and write to, your real settings.

Tests to look at first:

| Test | Subject |
|---|---|
| `atomic_save` | safe saving; has `_WIN32` branches never compiled |
| `textgrid`, `elan` | file formats, encodings, paths |
| `relink`, `legacy_project`, `file_metadata` | paths, old projects |
| `g2p`, `phonetizer`, `alignment` | espeak-ng data, source encoding |
| `plugin_builder` | ZIP archives, folders; partly skipped on Windows |
| `query`, `console_threads`, `transcription_background` | threads |
| `sampling_streams`, `family_numerics` | same numbers as with GCC |
| `unit` | scripting engine; its reference files are sensitive to line endings |

`stats_lm_timing` and `stats_mixed_timing` have limits of 20 and 30 s, meant for a Release build. `figure_export` is
skipped without the TIFF plugin.

## 9. macOS

- **Older systems.** TextGrid numbers are now read with fast_float, since older versions of macOS don't have
  `std::from_chars` for floating-point numbers (same change as `d74dc3e9`). `praat.cpp`, `export_r.cpp` and
  `export_stan.cpp` still write numbers with `std::to_chars`, which needs macOS 13.3. `CMakeLists.txt` sets this
  version as the deployment target, on Apple silicon and on Intel, and `packaging/macos/build_audio_libs.sh` builds the
  audio libraries for it, since Homebrew's only run on the version of macOS they were installed on. Open the released
  application and a TextGrid on macOS 13.
- **Qt 6.11.2 or later**: earlier 6.11 versions crash with a busy cursor (see `packaging/macos/deploy_mac.sh`).
- **ggml** targets `-mcpu=apple-m1` on Apple silicon, and AVX2 on Intel Macs. Test the Intel build on a real Intel Mac.
- **Files dropped on the Dock icon** (20 December), with the application closed and already running. The accepted types
  are in `cmake/Info.plist.in`.
- **Saving** in iCloud Drive. Finder tags and extended attributes of the replaced file are lost.
- **Scripts from the command line** with a bare `phonometrica`: same limit as on Windows (section 7).
- **Tests and your models folder.** macOS ignores `HOME` when it gives `~/Library/Application Support`: only
  `CFFIXED_USER_HOME` moves it. `model_download`, `plugin_builder` and `transcribe_dialog` set it, and stop if the models
  folder is still the user's. Before 24 December, they left fake models in `~/Library/Application
  Support/Phonometrica/Models` (`a.gguf`, `b.gguf`... of 16 MB, and `tag-one.gguf`): delete them. `transcribe_dialog`
  also deleted the speaker model (`speaker-resnet34-f32.gguf`): download it again if it is missing.
- **Packaged application:** one HTTPS download, TIFF export, forced alignment with espeak-ng.
- **Plugins:** install, update and remove one, as in section 6.
- **Microphone** (24 December, written on Linux and never run on a Mac). `cmake/Info.plist.in` has the question that
  macOS asks (`NSMicrophoneUsageDescription`), and the signed application gets the audio-input entitlement from
  `packaging/macos/entitlements.plist`. On the signed and notarized application, record a sound: macOS must ask once,
  and the level bar must move. Then turn Phonometrica off in System Settings > Privacy & Security > Microphone and
  record again: after two seconds the window must say that there is no signal. `tccutil reset Microphone
  org.phonometrica-ling.phonometrica` brings the question back.

## 10. Installers

**Windows.** `packaging/windows/build_installer.ps1` gathers the files listed below, checks them and compiles `setup.iss`.
The GitHub workflow `windows.yml` runs it (see "Packages" in `BUILD.md`).

To do it by hand instead, open `packaging/windows/setup.iss` in Inno Setup and compile it. The paths of the source tree
and of the folder to pack are set at its top (`SourceRoot`, `BuildDir`), so the script doesn't depend on the current
folder. The installer, `setup_phonometrica.exe`, is written to `packaging\windows`. It packs everything in
`C:\Devel\phon-deploy` without checking that it is complete. Before running Inno Setup, this folder must contain:

- `phonometrica.exe`, and the files added by `windeployqt`: Qt DLLs, and the `platforms`, `tls` and `imageformats` plugins,
  with `qsvg` and `qtiff`;
- the DLLs of QScintilla and libsndfile, and the Visual C++ runtime;
- the folders `docs`, `models` and **`espeak-ng-data`** (new since 0.9.12).

Then install it on a computer, or in a virtual machine, without Qt or Visual Studio, and check the help, one download,
one transcription, one alignment and a TIFF export. Also install over 0.9.12: the installer doesn't delete old files, so
pages of the former manual stay in `docs`. An `[InstallDelete]` entry for `{app}\docs` would remove them.

**macOS** (`packaging/macos/deploy_mac.sh`). Set the Qt version and the build folder at the top of the script (`VERSION`,
`OUTDIR`), then run it from any folder. It works on a copy of the application, in `<OUTDIR>/package`: it checks the
libraries, signs everything, runs `packaging/check_package.phon` with the signed application, makes the disk image, has
it notarized by Apple and attaches the approval. When it ends with "Ready to be published", upload
`Phonometrica-<version>.dmg` (`Phonometrica-<version>-intel.dmg` on an Intel Mac). Apple only checks the file, and
publishes nothing. It usually answers in a few minutes; the first submission (25 December 2026) took about half an hour.
If the script is interrupted while it waits, `deploy_mac.sh finish` does the last steps.

To be done once on a computer:

1. The "Developer ID Application" certificate, from <https://developer.apple.com/account/resources/certificates>, or its
   `.p12` backup. `security find-identity -v -p codesigning` must list it. If it does not, install Apple's intermediate
   certificate, [DeveloperIDG2CA.cer](https://www.apple.com/certificateauthority/DeveloperIDG2CA.cer), in the "login"
   keychain. The certificate of December 2026 expires on 24 January 2028.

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

The script also signs an application built by GitHub, given on its command line (see "Making a release" in `BUILD.md`).

**Signature on Windows.** `build_installer.ps1 -Sign` signs the application, the libraries that have no signature, the
installer and the uninstaller, with the certificate for signing code of the Windows user, and dates the signatures. Written
on 28 December 2026 on Linux and never run: check the first installer in its properties (tab "Digital Signatures"), and
install it on another computer. Windows may still show its warning on the first downloads of a signed installer.

---

To report a failure to a Linux session, give the full error, the compiler version (`cl`), the Qt version and the commit.
