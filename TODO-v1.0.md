# Remaining work before v1.0

Status as of 0.9.12 (2026-12-02). Already done: the stale "experimental" GAM notices were removed,
and README/docs were aligned (build requirements, https links, contact address).

## Must fix before release

- [ ] **Sign and notarize the installers.**
  `deploy_mac.sh` only runs `macdeployqt -dmg`; nothing signs or notarizes the app, so Gatekeeper
  stops first-time macOS users. The Windows installer (`setup.iss`) is unsigned too, which triggers
  SmartScreen warnings. Once this is done, mention it (or the workaround, if it is not done) in
  `docs/intro/install.rst`.

- [x] **Restore script-editor intelligence.**
  Done on 2026-12-02: `index_script` (`phon/gui/script_index.cpp`) is rebuilt on the engine's parser and
  covered by the `script_index` ctest. Still to do: try completions, call tips, go-to-definition and the
  error underline by hand in the script editor.

- [ ] **Decide and document what 1.0 keeps stable.**
  The scripting language changed incompatibly in 0.9.6 and 0.9.8. Write down what is frozen from 1.0
  on: the project file format, the scripting API, the plugin format.

- [ ] **Read the project file's version.**
  Projects store a `ProgramVersion` node, but it is never read (`phon/application/project.cpp:370`).
  Read it and warn when a project was saved by a newer version of Phonometrica.

- [ ] **Check click-to-source for plot points.**
  Unconfirmed lead from 2026-11-24: clicking a boxplot outlier seemed to select the row *above* the
  right one in a concordance. Path: `AnalysisView` `pointClicked` → `MainWindow::revealSourceRow` →
  `ConcordanceView::selectSourceRow`. Reproduce by hand, especially on a long-format concordance.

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

- [ ] **Fix slow container fills in scripts.**
  `REPORT-quadratic-cow-stores.md` is still open: filling a `Table`, `List` or `NumArray` one element
  at a time is O(n²) when the container is not a plain local variable. That is how corpus scripts are
  usually written. Either fix it or document a workaround.

## Can wait until after 1.0

- [ ] French translation of the interface (there are no Qt translation files yet).
- [ ] Linux packages beyond `.deb`: AppImage or Flatpak (`dist/linux` already has the AppStream
  metainfo file).
- [ ] Download Whisper models from inside the transcription dialog instead of linking to Hugging
  Face. The model path is also stored in `QSettings` rather than in the application's own settings.
- [ ] Expose the query thread settings in Preferences (currently only in the `query` settings
  category).
- [ ] Split `phon/gui/analysis_view.cpp` (about 10,000 lines).
