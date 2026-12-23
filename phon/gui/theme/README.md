# Phonometrica UI theme — design reference

How the interface looks, and the rules new UI code follows. Exact values live in the code: the colours in
`theme_tokens.cpp`, the stylesheet in `theme_qss.cpp`, metrics in `theme_style.cpp`. This page says what they are
for. The user-facing description of each view is in `docs/`.

## 1. Principles

1. **Neutral chrome, one accent.** Every surface is a neutral grey. The accent (amber by default) means "selected,
   active or primary action", nothing else.
2. **One colour per data series**, the same everywhere: waveform, pitch, formants, intensity.
3. **Tokens, not colours.** No widget, stylesheet or painter uses a colour literal: everything reads a token of the
   active theme. The `ui_colours` test enforces it (§8).
4. **Consistent type and spacing**: Inter for the interface, a monospaced font for numbers and code, an IPA font for
   transcriptions; sizes on a 4 px grid.
5. **Light and dark look the same on every platform**: Fusion with `PhonStyle` on Linux, Windows and macOS. Switching
   theme (or following the system) repaints everything without a restart.

## 2. The module

| File | Content |
|---|---|
| `theme.hpp/.cpp` | `Theme` singleton: mode (system, light, dark), accent, token lookup (`Theme::color(ThemeRole)`), themed icons (`Theme::icon`), text tones (`Theme::setTone`), the `themeChanged` signal. |
| `theme_tokens.hpp/.cpp` | `ThemeRole` and the two token tables; accent derivation (`withAccent`). |
| `theme_style.hpp/.cpp` | `PhonStyle`, a `QProxyStyle` over Fusion: metrics, focus ring, group boxes as sections. |
| `theme_qss.hpp/.cpp` | The application's only stylesheet, a template with `${Token}` placeholders. |
| `themed_icon.hpp/.cpp` | `ThemedIconEngine`: recolours the Lucide SVGs per theme and state. |
| `colormap.hpp/.cpp` | Spectrogram colour maps (Ice, Grey, Magma) as 256-entry tables. |
| `signal_painter.hpp/.cpp` | Shared drawing of the signal views: selection, cursor, playhead, mouse line, messages, fonts (`labelFont`, `monoFont`). |
| `plot_palette.hpp/.cpp` | Colours of plots and their series, on screen and in exports (exports stay light). |
| `segmented_control.hpp/.cpp` | `SegmentedControl` (Select / Anchor / Erase, Report / R-style text, Frequentist / Bayesian...). |
| `toolbar_kit.hpp/.cpp` | `ToolbarKit`: the pieces of every view's toolbar (§7). |
| `dock_title_bar.hpp/.cpp` | Title bar of the docks: small-capital name and a close button. |

**Applying.** `Theme::initialize()` runs right after `QApplication` is created: it loads the bundled fonts, sets
`PhonStyle`, resolves the mode (following `QStyleHints::colorScheme` live in system mode), sets the palette and the
stylesheet, then emits `themeChanged()`. Widgets that paint themselves read tokens in `paintEvent` and connect to
`themeChanged` to drop cached images and repaint.

**Settings.** `appearance.theme` (`system`, `light`, `dark`), `appearance.accent` (`auto`, a preset or `#rrggbb`;
`auto` is the macOS system accent, toned down by `softAccent()`, amber elsewhere), `appearance.spectrogram_colormap` (`auto`, `ice`, `grey`,
`magma`), and `code_font.name` / `code_font.size` (written only once the user changes the code font). For screenshots
and tests, the environment variables `PHON_THEME` and `PHON_ACCENT` override the settings.

## 3. Colour tokens

The roles, in `theme_tokens.hpp`:

| Group | Roles | Used for |
|---|---|---|
| Surfaces | `App` | window background behind the docks |
| | `Chrome` | docks, toolbars, tab strips, strips under toolbars, status bar, menus |
| | `Surface` | central views: tables, editors, reports, tier rows |
| | `Lane` | signal views, text fields, readouts |
| | `Raised`, `Raised2` | buttons, inputs, cards; hover, selected rows, active segments, tooltips |
| | `Border`, `BorderStrong` | separators and panel borders; input borders, ruler ticks |
| Text | `Text`, `Text2`, `Text3` | primary; secondary (section labels, idle icons); tertiary (ticks, placeholders, hints, disabled) |
| Accent | `Accent`, `OnAccent` | primary buttons, play button, slider fill; text and icons drawn on `Accent` |
| | `AccentInk` | accent-coloured **text** (links, highlighted words, current argument...) |
| | `AccentSoft`, `AccentLine`, `SelectionFill` | toggled buttons and selected intervals; selection edges and focus ring; time selections |
| Emphasis | `Emphasis` | text that must stand out whatever the accent: concordance targets, and missing files wherever they show (start page, project tree, sound view, missing-files dialog). A raspberry (`#A8327A` light, `#F070B8` dark), the same on every platform; it does not follow the accent. |
| Signal views | `Grid`, `Boundary`, `Playhead`, `Wave`, `Overview` | grid and zero lines, extended tier boundaries, cursor, waveform, overview envelope |
| | `Pitch` / `OnPitch`, `Formant` / `FormantAlt`, `Intensity` | the series colours (formants alternate red for F1, F3, F5 and orange for F2, F4) |
| Status | `Ok`, `Warning`, `Error` | success, warnings, errors |
| Tiers and overlays | `Anchor`, `Clip`, `ClipBorder`, `HudBackground` | boundaries and points, interval clips, readout chips over the signal |
| Script editor | `SyntaxKeyword`, `SyntaxType`, `SyntaxString`, `SyntaxNumber`, `SyntaxSpecialNumber`, `SyntaxComment` | syntax highlighting (`SyntaxSpecialNumber`: `nan` and `inf`) |

- **Contrast.** Every text token reaches 4.5:1 on `Chrome`, `Surface` and `Lane` in its theme (`Text3` is the floor).
  `Accent` is never used for text: use `AccentInk`.
- **Accent.** Another accent (a preset, a custom colour, the macOS accent) replaces the accent tokens, derived from one
  colour by `withAccent()`: its lightness is clamped per theme, `AccentInk` is darkened (light) or lightened (dark)
  until it reads at 4.6:1, and `OnAccent` is dark or white, whichever reads better.
- **Palette.** `QPalette` is filled from the tokens (`Window` = `Chrome`, `Base` = `Surface`, `Button` = `Raised`,
  `Highlight` = `Accent`, `PlaceholderText` = `Text3`, `Link` = `AccentInk`, disabled text = `Text3`...), so plain
  widgets follow the theme without a rule.
- **Tints.** When a colour must be blended (a selection in the script editor, the line of a failed run), blend a
  token into the surface in code; never write the result as a literal.

## 4. Typography

| Use | Font | Notes |
|---|---|---|
| Interface | Inter 400, 500, 600 (bundled) | 13 px body; 12–12.5 px in trees, tabs and docks. Inter is bundled **up to SemiBold**: use `QFont::DemiBold` for bold, or text falls back to another font. |
| Section labels | Inter 11 px / 600, small capitals, `Text2` | `Theme::makeSectionLabel`, dock titles, card headings |
| Numbers, readouts, ticks | JetBrains Mono (bundled), `SignalPainter::monoFont()` | tabular figures in tables (`ColumnDisplay::numberFont`) |
| Code | `codeFont()`: JetBrains Mono NL at the interface size, unless the user picked a font | console, Output, script editor, bytecode, inline code in notes |
| IPA | `ipaFont()`: installed SIL fonts first (Charis, Doulos, Gentium), then bundled Noto Sans | tiers, labels, concordance targets and contexts |

## 5. Icons

Lucide SVGs in `icons/` (stroke `currentColor`), listed in the resource list of `CMakeLists.txt`. Always load them
with `Theme::icon(":/icons/name.svg")`: `ThemedIconEngine` draws them in `Text2`, `Text` when hovered or checked,
`Text3` (faded) when disabled, `OnAccent` in highlighted rows; `Theme::icon(path, role)` forces a role (`OnAccent` on
primary buttons). To add an icon, copy the Lucide SVG unchanged into `icons/` and add it to the resource list.

## 6. Stylesheet and style

`theme_qss.cpp` is the only stylesheet. A widget that needs a variant gets an **object name** or a **dynamic
property** that the stylesheet styles; it never calls `setStyleSheet`. The variants in use, among others:

- Properties: `tone` (`hint`, `success`, `warning`, `error`, `emphasis`, set with `Theme::setTone`, which re-polishes), `primary`
  (accent buttons), `labelled` / `textToggle` (toolbar buttons with a label), `sectionLabel`, `disclosure`.
- Object names: `settingsCard` (a `Surface` card with a border and 10 px radius: preferences, start page, model
  builder panels), `countChip`, `filterBar`, `dataTable`, `resultControls`, `scriptStatus`, `callTip`, `noteEditor`,
  `playButton` / `playButtonSmall`, `toolsTabBar`, `paletteInput` / `paletteList`, `inspectorTable`, `queryList`...

`PhonStyle` does what the stylesheet cannot: metrics (16 px small icons, 10 px scroll bars, 1 px splitters), a 2 px
`AccentLine` focus ring shown only after keyboard navigation, no focus rectangle in item views, and **group boxes**
drawn as sections (a small-capital title above a `Surface` card). The stylesheet has no `QGroupBox` rule: the style
paints them through an event filter.

## 7. Building blocks

Reuse these rather than building a look again:

- **View toolbars** — `ToolbarKit::setupViewToolbar` (52 px, 18 px icons, not movable). Groups are separated by
  `addGap`, never by separator lines; `addSpacer` pushes the rest to the right. `addMenuButton` (icon, label, ▾ menu:
  Edit, View, Display, Transform...), `addTextToggle` (Filter), `addPrimary` (the view's main command: Analyze, Run).
  Order: **Save** first; the view's commands; then on the right the primary button and **Help** last. Exception: in the
  script editor, **Run** comes right after **Save**, since it is used all the time.
- **Strips** under a toolbar or a table, on `Chrome` with a border: `makeCountStrip` (the "148 of 2,164 matches"
  chip, `ToolbarKit::styleChip`), the script status strip.
- **Data tables** (`data_table_display.*`, dataset and concordance views): `setupDataTableView`, `ColumnDisplay`
  (rounded display values, raw EditRole), `paintTypeBadge` (**#** / **Aa**), `countText`, `FilterActions`; `FilterBar`;
  `UnitHeaderView` (units and type badges in headers).
- **Search** — `SearchBar` under the editor, shared by the annotation, script and note views: a change to it applies
  to all three.
- **Reports** — `ReportView` blocks (title, chips, banner, tiles, cards, tables with forest plots), built by
  `model_report.cpp`.
- **Dialogs** — group boxes become sections by themselves; query editors use `conc/query_editor_kit`
  (`QuerySection`, columns, footer with a primary button); the Preferences dialog and the start page use `settingsCard`
  sections. Hints go under options in the hint tone.
- **Panels** — `DockTitleBar`; inspector sections; `SegmentedControl` for exclusive choices.
- **Signal views** — `SignalPainter` for selections, cursors and messages; colour maps from `colormap.hpp`; plots
  through `PlotPalette`.

## 8. Spacing and shape

- 4 px grid; usual steps 4, 8, 12, 16, 24, 32.
- Heights: tab strips 38, view toolbar 52, buttons and fields 30, toolbar buttons 30 (play 34), tree rows 27, menu
  items 28, tier rows 42, status bar 26.
- Radii: controls 6, fields 7, segmented track 8, cards 10, panels 14, chips fully rounded.
- Borders are 1 px. Shadows only on floating things (menus, tooltips, readout chips).

## 9. Checks

- **`ui_colours`** (ctest, `tools/check_ui_colours.py`): fails on any `setStyleSheet` outside `phon/gui/theme/`, and on
  colour literals (`QColor("#...")`, `QColor(r, g, b)`, `Qt::red`...) outside it. Its baseline of exceptions is empty.
- **Headless screenshots.** With `QT_QPA_PLATFORM=offscreen`, `PHON_GUI_SMOKE=<seconds>` quits after a delay;
  `PHON_GUI_SIZE=<w>x<h>`, `PHON_GUI_INSPECTOR_WIDTH=<w>`, `PHON_GUI_OPEN=<file>`,
  `PHON_GUI_SELECT=<layer>,<start>,<end>`, `PHON_GUI_RUN_SCRIPT=1`,
  `PHON_GUI_INSPECTOR=<0|1|2>`, `PHON_GUI_PALETTE=<text>` set the scene, and `PHON_GUI_SCREENSHOT=<file.png>` saves
  the window (see `phon/phonometrica.cpp`). `PHON_GUI_STEPS=<file>` reaches any view or dialog: the file lists steps (menu
  action, tab, button, list item, picture...), described in `ui_steps.hpp`; `website/screenshots/capture.py` uses it. Combine with `PHON_THEME=light|dark`, and check HiDPI with
  `QT_SCALE_FACTOR=1.7`: timings and 1-pixel details at scale 1 can mislead.
