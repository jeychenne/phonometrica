# Windows session: crash of the packaged application

Written 2026-12-23 on Linux, at `777e4a45`, for a session on the Windows computer. Temporary: delete this file once the
crash is fixed. The general checklist for Windows is `packaging/NOTES-windows-macos.md`.

## Goal

1. Find and fix the crash below.
2. Get the installer built on the Windows computer, then on GitHub.

## State

The GitHub workflow `windows.yml` (Visual Studio 2022, Qt 6.11.3, QScintilla 2.14.1) compiles and links everything. Its
step "Package" then runs the packaged application on a small script, and the application stops with
**0xC0000005 (access violation)**:

```
phonometrica.exe -r packaging/check_package.phon
```

[Run of 24 December, 00:52 UTC](https://github.com/jeychenne/phonometrica/actions/runs/51477122656)

**Established**

- All DLLs were found: a missing one gives 0xC0000135.
- The script passes on Linux, also with an empty user profile.
- On Linux, valgrind reports nothing in the script engine, the reading of the sound and espeak-ng. It was too slow to
  finish on Silero, so that part is not covered.

**Unknown**

- The part of the script that crashes. Neither the main window nor Inno Setup has been reached on GitHub.
- Whether the crash also happens on the Windows computer.

**Compile errors met on GitHub, all fixed**

| File | Cause | Commit |
|---|---|---|
| espeak-ng, `src/include/compat/*.h` | `__has_include_next` unknown to Visual C++ | `a7856a49` |
| `phon/application/speaker_clustering.cpp` | variable named `near`, a macro of `windows.h` | `83e6eeeb` |
| `phon/gui/script_editor.cpp` | `unsigned long` has 32 bits on Windows: ambiguous `SendScintilla` calls | `777e4a45` |

## 1. State of the Windows checkout

The last two errors should also have stopped the build made on this computer on 22 December, but it succeeded. It
probably has uncommitted fixes or older code. **Before pulling**, from the source folder:

```powershell
git status
```

```powershell
git log -1 --oneline
```

```powershell
git diff --output=../windows-local-changes.patch
```

Read the patch: it may contain fixes that GitHub needs too. Then pull. If Git refuses because of local changes, set them
aside with `git stash` rather than discarding them.

Also check the line endings. The answer should be `false` or empty (see section 1 of the checklist otherwise):

```powershell
git config core.autocrlf
```

## 2. Build

Use a new build folder and the options of the workflow, so that the program is the same as on GitHub: a release, with its
debug information in `phonometrica.pdb`. Don't use a Debug build, which could hide the crash.

Open the "x64 Native Tools Command Prompt for VS 2022" from the Start menu and type `powershell` in it. The "Developer
PowerShell" compiles for 32 bits by default: `cl` must report x64. Then, with the folders of this computer:

```powershell
cmake --preset whisper -B C:/build/phon-crash -G Ninja `
  -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl `
  -DCMAKE_POLICY_DEFAULT_CMP0141=NEW -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded `
  "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/INCREMENTAL:NO /DEBUG /OPT:REF /OPT:ICF" `
  -DPHON_BUILD_TESTS=OFF -DPHON_BUILD_DOCS=OFF `
  "-DBOOST_ROOT=<Boost>" "-DCMAKE_PREFIX_PATH=<Qt>/msvc2022_64;<QScintilla>;<libsndfile>"
```

```powershell
cmake --build C:/build/phon-crash
```

In CLion, the same options go in a CMake profile of type Release.

## 3. Reproduction

Run from the source folder: the script opens `test/data/voiced_stretch.wav`. The DLLs of Qt, QScintilla and libsndfile must
be on the `PATH`. Give the full path of the application, which finds its data folders from it. The pipe is needed:
without it, PowerShell shows no output and doesn't wait for the end.

```powershell
& C:\build\phon-crash\phonometrica.exe -r packaging/check_package.phon 2>&1 | Out-Host; $LASTEXITCODE
```

- Success: "The packaged application works." and 0.
- Crash: -1073741819, which is 0xC0000005.

Messages starting with `whisper_vad` mean that the sound was read and that Silero started. Without them, the crash is
earlier.

To isolate the part at fault, run these scripts one by one, in this order. Save them as UTF-8 outside the source folder:

```
# 1-start.phon: engine and settings only
print("started")
```

```
# 2-sound.phon: libsndfile
var snd = load("test/data/voiced_stretch.wav")
print(snd.duration)
```

```
# 3-silero.phon: Silero (ggml)
var snd = load("test/data/voiced_stretch.wav")
print(find_silences(snd, detector = "silero").nlayer)
```

```
# 4-espeak.phon: espeak-ng
print(phonetize("bonjour", language = "fr"))
print(phonetize("ship", language = "en-us"))
```

A message printed just before a crash can be lost, since the output is buffered: trust the exit code.

## 4. Diagnosis

**The local build crashes.** Run it in the debugger of Visual Studio or CLion with the arguments
`-r packaging/check_package.phon` and the source folder as working directory. Note the complete call stack, the address
accessed, and the values of the pointers in the first frame of our code. If the stack makes no sense, memory was probably
damaged earlier: build in another folder with AddressSanitizer, by setting these variables before the `cmake --preset`
command of section 2:

```powershell
$env:CFLAGS = "/fsanitize=address"; $env:CXXFLAGS = "/fsanitize=address"
```

**The local build works.** Try GitHub's own copy on this computer. If the last run used the version of `windows.yml` with
the step "Find the place of a crash", its page has the call stack, and the artifact `application-not-working` (kept for
3 days) has the application and its `.pdb` file.

| Local build | GitHub's copy, on this computer | Likely meaning |
|---|---|---|
| Crashes | Any result | Fault in the code: debug it here |
| Works | Crashes | Difference in the build or in the packaged DLLs: compare versions, starting with `msvcp140.dll`, `sndfile.dll` and the Qt DLLs |
| Works | Works | Specific to GitHub's computer: empty user profile, processor, or system |

**Empty profile.** GitHub's computer has no settings file. To imitate it, close Phonometrica, rename
`%APPDATA%\Phonometrica` to `Phonometrica-saved`, run the script, then delete any new `Phonometrica` folder and restore the
original name. This folder holds the user's settings, plugins and scripts: rename it, never delete it.

### Suspects

None is confirmed. They only suggest where to look first if the debugger is not conclusive.

- **Silero and ggml:** compiled with `/arch:AVX2` since 19 December, and the only part valgrind didn't check. See also
  the Visual C++ branch of `phon/application/speech_cpu.hpp`.
- **espeak-ng:** first use of its 1.52.0 sources with Visual C++. Look at the Windows branches of
  `espeak_ng_InitializePath` (`speech.c`) and `GetVoices` (`voices.c`), and at functions such as `isspace` called on
  characters above 255. The build already runs espeak-ng to compile its dictionaries, without a crash.
- **32-bit `long`:** a pointer, a size or a position stored in a `long` or `unsigned long` is truncated on Windows only.
- **Visual C++ runtime:** programs compiled with a recent Visual Studio 2022 crash with 0xC0000005 in `std::mutex` if an
  older `msvcp140.dll` is loaded. The package takes the DLL of the compiler, so this is unlikely, but quick to check in
  the list of modules of the debugger.

## 5. After the fix

1. Run the check script again, then the four small scripts.
2. Open the application, load a sound, and close it.
3. Make the installer from the same prompt. The script packages the application, checks it and runs Inno Setup. It
   needs the manual: first configure again with `-DPHON_BUILD_DOCS=ON` (and `pip install -r docs/requirements.txt`), then
   build. Without `-CheckWindow`, it doesn't open the window or touch the user's settings.

   ```powershell
   powershell -ExecutionPolicy Bypass -File packaging\windows\build_installer.ps1 -BuildDir C:\build\phon-crash -QtDir <Qt>\msvc2022_64 -LibraryDirs "<folder of sndfile.dll>,<folder of qscintilla2_qt6.dll>"
   ```

4. Install the result and start the installed application.
5. Commit and push the fix, then start "Windows installer" again on the Actions page of GitHub.

## Report for the Linux session

If the crash is not solved, bring back:

- the commit, and the patch of local changes of section 1;
- the results of the four small scripts;
- the call stack, with the address accessed;
- the versions given by `cl`, and of the `msvcp140.dll` that was loaded.

## Instructions for Claude Code

- Read this file and `packaging/NOTES-windows-macos.md` first. The memory of the Linux sessions is not available here.
- Don't commit or push unless asked. Suggest a commit message, and say which new files need `git add`.
- Look at local changes before touching them, and never discard them.
- Find the cause before changing code: a call stack or a small script that fails, then passes with the fix.
- Fix the code for every platform. Avoid `#if PHON_WINDOWS` when a portable form exists, since the fix is checked again on
  Linux.
- In titles and table headers, use noun phrases, never a question word.
