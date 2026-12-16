# Remaining work before v1.0


## Must fix before release

- [ ] **Sign and notarize the installers.**
  `deploy_mac.sh` only runs `macdeployqt -dmg`; nothing signs or notarizes the app, so Gatekeeper
  stops first-time macOS users. The Windows installer (`setup.iss`) is unsigned too, which triggers
  SmartScreen warnings. Once this is done, mention it (or the workaround, if it is not done) in
  `docs/intro/install.rst`.

- [ ] **Check click-to-source for plot points.**
  Unconfirmed lead from 2026-11-24: clicking a boxplot outlier seemed to select the row *above* the
  right one in a concordance. Path: `AnalysisView` `pointClicked` → `MainWindow::revealSourceRow` →
  `ConcordanceView::selectSourceRow`. Reproduce by hand, especially on a long-format concordance.

- [ ] **Try the plugin installer and updater by hand.**
  The smoke tests (`test/gui/run_smoke_plugin_*.sh`) run offscreen and answer every question with yes, so nobody
  has seen these yet: Tools > Plugins > Install plugin from GitHub (address prompt, confirmation), Install plugin from ZIP,
  Check for plugin updates (the updates dialog with release notes, Update / Skip these versions / Later), the
  "Plugin updates available" button in the status bar, and the preference. Installing
  https://github.com/jeychenne/PFC in a normal profile covers most of it. Also check that an action's `shortcut`
  key works (no test covers it).

- [ ] **Install a plugin on Windows and macOS.**
  Installing moves folders (`Plugins/.staging` → `Plugins/<id>`, the previous version to `Plugins/.backup`);
  Windows refuses to move a folder that something keeps open. Only tested on Linux.

## Should fix (polish for new users and contributors)

- [ ] **Set up CI.**
  There is no `.github/` folder. A Linux/macOS/Windows build running `ctest` and
  `test/engine/run_all.phon` would catch platform breakage.
  - The GUI smoke tests (`test/gui/run_smoke_*.sh`) can't run on macOS: they call GNU `timeout`, and
    the app bundle has no `offscreen` platform plugin.
  - `phon_stats` (stats_host) doesn't build in the macOS release build folder: it can't find the Boost
    headers. Likely cause: on macOS, Boost only reaches the include path through the application
    layer's include directories, and those are set up after `add_subdirectory(stats_host)` in
    `CMakeLists.txt`.

- [ ] **Clean up the repository root.**
  Move the internal notes out of the root, for instance into `dev/`: `MIGRATION_NOTES.md`,
  `MIGRATION_ROADMAP.md`, `REPORT-quadratic-cow-stores.md`. Also find a place for
  `validate_tests.phon-project` and `phonometrica.cpp`.

- [ ] **Add contributor and citation files.**
  `CONTRIBUTING.md`, GitHub issue templates, and a `CITATION.cff` (gives GitHub's "Cite this
  repository" button). Optionally link the repository to Zenodo for a DOI per release.

- [ ] **Refresh screenshots and add an example project.**
  `docs/img/main_window.png` dates from April 2026 and the UI has changed since. The documentation
  has few screenshots overall. For promotion: current screenshots, maybe a short demo video, and a
  small example project that can be opened from the start view, so people can try the app without
  their own corpus.

## Can wait until after 1.0

- [ ] French translation of the interface (there are no Qt translation files yet).
- [ ] Linux packages beyond `.deb`: AppImage or Flatpak (`dist/linux` already has the AppStream
  metainfo file).
- [ ] Whisper and alignment model paths are stored in `QSettings` rather than in the
  application's own settings. (Models are downloaded from the dialogs with `ModelDownloadDialog`,
  `phon/gui/model_download.*`.)
- [ ] Publish the converted forced-alignment model as release `alignment-v1` of
  github.com/jeychenne/models, asset `wav2vec2-xlsr-53-espeak-cv-ft-f16.gguf` (the URL in
  `ALIGN_MODEL_URL`, `phon/gui/align_dialog.cpp`).
- [ ] Expose the query thread settings in Preferences (currently only in the `query` settings
  category).
- [ ] Split `phon/gui/analysis_view.cpp` (about 10,000 lines).
