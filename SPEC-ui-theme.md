# Phonometrica UI theme — specification

Status: draft · Target: Qt 6.11+, Qt Widgets · Reference mockup: <https://claude.ai/artifact/UrGhmEb9pG1scZVyEahAA5>
(artboards *Workspace — dark*, *Workspace — light*, *Theme tokens & controls*).

## 1. Goal

Give Phonometrica a modern, professional look in the vein of current audio tools, with a **dark** and a **light**
theme that look the same on Linux, Windows and macOS, without changing toolkit and without touching the engine,
the analysis code or the scripting layer.

The look rests on five rules:

1. **Neutral chrome, one accent.** Every surface is a neutral grey. Amber is the single accent and means
   "selected / active / primary action" only.
2. **One colour per data series**, constant across the app: waveform, pitch, formants, intensity.
3. **Tokens, not colours.** No widget, stylesheet or painter uses a literal colour. Everything reads a named
   token from the active theme.
4. **Consistent type and spacing**: Inter for UI, a monospaced font for numbers, an IPA-capable font for
   transcriptions, all sizes on a 4 px grid.
5. **The signal views carry the design.** Waveform, spectrogram, pitch, intensity, tiers and the overview get
   the most polish.

### Non-goals

- No move to QML, Qt Quick, JUCE, a web front-end or a frameless custom window.
- No change to file formats, settings keys outside `appearance.*`, or the scripting API.
- The inspector panel (§10.1) and the command palette (§10.2) are new features. They have their own phases
  and are not required for the theme to ship.

## 2. Architecture

### 2.1 New module `phon/gui/theme/`

| File | Content |
|---|---|
| `theme.hpp/.cpp` | `Theme` singleton: active theme, token lookup, change signal, application of the theme. |
| `theme_tokens.hpp/.cpp` | `enum class Role` and the two token tables (dark, light). |
| `theme_style.hpp/.cpp` | `PhonStyle : QProxyStyle` on top of Fusion (metrics and primitives). |
| `theme_qss.cpp` | Generates the application stylesheet from the tokens. |
| `themed_icon.hpp/.cpp` | `QIconEngine` that recolours the Lucide SVGs per theme and state. |
| `colormap.hpp/.cpp` | Spectrogram colour maps as 256-entry lookup tables. |
| `segmented_control.hpp/.cpp` | Reusable segmented control (§7.4). |

```cpp
namespace phonometrica {

enum class Role {
    // surfaces
    App, Chrome, Surface, Lane, Raised, Raised2, Border, BorderStrong,
    // text
    Text, Text2, Text3,
    // accent
    Accent, OnAccent, AccentInk, AccentSoft, AccentLine, SelectionFill,
    // signal views
    Grid, Boundary, Playhead, Wave, Pitch, OnPitch, Formant, FormantAlt, Intensity, Ok, Warning, Error,
    // overlays and tiers
    HudBackground, Clip, ClipBorder,
    Count
};

enum class ThemeMode { System, Light, Dark };

class Theme final : public QObject {
    Q_OBJECT
public:
    static Theme &instance();
    static QColor color(Role r);              // shorthand for instance().get(r)
    static bool isDark();
    static QIcon icon(const QString &path);   // themed icon, see §5

    void initialize(QApplication &app);       // called once in main(), before MainWindow
    void setMode(ThemeMode mode);             // persists to Settings and re-applies
    ThemeMode mode() const;

signals:
    void themeChanged();                      // emitted after palette + QSS are applied

private:
    void apply();                             // palette, style, QSS, fonts, then emit
};

}
```

### 2.2 Applying the theme

`Theme::initialize()` runs in `phonometrica.cpp` right after `QApplication` is created. It replaces the
Windows-only `app.setStyleSheet(...)` block that sits there now.

1. Load the bundled fonts (§4.1).
2. `QApplication::setStyle(new PhonStyle)` (Fusion base) on **all** platforms, including macOS.
3. Resolve the mode: `System` follows `QGuiApplication::styleHints()->colorScheme()`; also connect
   `QStyleHints::colorSchemeChanged` so the app follows the OS live.
4. Build the `QPalette` from the tokens (§3.3) and call `QApplication::setPalette`.
5. Generate the stylesheet (§6) and call `qApp->setStyleSheet`.
6. Emit `themeChanged()`.

Custom-painted widgets read tokens in `paintEvent` and connect to `themeChanged` to drop cached images
(spectrogram raster, waveform cache) and `update()`. Switching theme must not require a restart.

### 2.3 Settings

| Key | Values | Default |
|---|---|---|
| `appearance.theme` | `"system"`, `"light"`, `"dark"` | `"system"` |
| `appearance.spectrogram_colormap` | `"auto"`, `"ice"`, `"grey"`, `"magma"` | `"auto"` (Ice in dark, Grey in light) |
| `appearance.accent` | `"auto"`, `"amber"`, `"blue"`, `"teal"`, `"violet"`, `"rose"`, or `"#rrggbb"` | `"auto"` (the system accent on macOS, amber elsewhere) |
| `appearance.ui_font_size` | number (pt) | platform default; the token sizes below are given for 13 px |

They use `Settings::get_string("appearance", …)` and `Settings::set_value("appearance", …)`. The existing
monospaced font setting (`font.name`, `font.size`) still wins over the bundled mono font.

## 3. Colour tokens

### 3.1 Token tables

Alpha values are written as `rgba()`. In code, store them as `QColor` with alpha.

| Role | Dark | Light | Used for |
|---|---|---|---|
| `App` | `#0B0D10` | `#E7EAEE` | window background behind docks |
| `Chrome` | `#14171B` | `#F7F8FA` | docks, toolbars, tab strips, status bar, menus |
| `Surface` | `#101216` | `#FFFFFF` | central views, tables, editors, tier rows |
| `Lane` | `#0C0E12` | `#FFFFFF` | background of signal views, text fields, readouts |
| `Raised` | `#1C2026` | `#EFF1F4` | buttons, inputs, segmented-control track, cards |
| `Raised2` | `#2A3039` | `#DDE2E8` | selected tree row, active segment, hover |
| `Border` | `#22262D` | `#E0E3E8` | separators, dock and panel borders |
| `BorderStrong` | `#323943` | `#C6CCD4` | input borders, ruler ticks |
| `Text` | `#E7EAEE` | `#14171C` | primary text |
| `Text2` | `#A9B1BC` | `#4B5462` | secondary text, section labels, idle icons |
| `Text3` | `#858E9A` | `#636D7A` | tertiary text, axis ticks, placeholders, disabled |
| `Accent` | `#FFB547` | `#F59E0B` | play button, primary buttons, slider fill, marks |
| `OnAccent` | `#1A1206` | `#1A1206` | text and icons on `Accent` |
| `AccentInk` | `#FFC066` | `#9A5A00` | accent-coloured **text** (passes 4.5:1) |
| `AccentSoft` | `rgba(255,181,71,.16)` | `rgba(245,158,11,.16)` | selected tier interval, overview viewport, toggled buttons |
| `AccentLine` | `rgba(255,181,71,.90)` | `#E08E0B` | selection edges, focus ring, selected interval border |
| `SelectionFill` | `rgba(255,181,71,.09)` | `rgba(245,158,11,.10)` | time selection across signal views |
| `Grid` | `rgba(255,255,255,.06)` | `rgba(20,23,28,.07)` | grid lines, zero line |
| `Boundary` | `rgba(255,255,255,.08)` | `rgba(20,23,28,.08)` | tier boundaries extended through signal views |
| `Playhead` | `#F4F6F8` | `#14171C` | playhead / cursor line |
| `Wave` | `#A9B4C2` | `#3B4350` | waveform fill |
| `Pitch` | `#5AB0FF` | `#1F6FD1` | pitch curve, point-tier markers |
| `OnPitch` | `#06192B` | `#FFFFFF` | text on pitch-coloured chips |
| `Formant` | `#FF8A5C` | `#E0532F` | formant dots: F1, F3, F5 |
| `FormantAlt` | `#FF5C8A` | `#D81B60` | formant dots: F2, F4 (alternating shades show a track that jumps to its neighbour) |
| `Intensity` | `#5FD38D` | `#1E8449` | intensity curve (green) |
| `Ok` | `#4ADE80` | `#16A34A` | status "ready", success |
| `Warning` | `#FACC15` | `#A16207` | warnings in output panel |
| `Error` | `#F87171` | `#DC2626` | errors in console and output panel |
| `Anchor` | `#5AB0FF` | `#1F6FD1` | tier boundaries (anchors) and point markers |
| `HudBackground` | `rgba(12,14,18,.80)` | `rgba(255,255,255,.88)` | readout chips drawn over signal views |
| `Clip` | `#1B1F25` | `#F2F4F7` | tier interval background |
| `ClipBorder` | `#2C323B` | `#D6DBE1` | tier interval border |

### 3.1b Accent colour

Amber is the built-in accent. Another accent (a preset, a custom colour, or the macOS system accent read at startup)
replaces the six accent tokens, derived from one base colour by `withAccent()` in `theme_tokens.cpp`: in dark, the
accent's lightness is clamped to 60–70 % and `AccentInk` is a little lighter; in light, the accent is clamped to
42–55 % and `AccentInk` is darkened until it reaches 4.6:1 on both `Surface` and `Chrome`. `OnAccent` is dark text or
white, whichever reads better. The choice is in Preferences → Appearance → Accent colour.

### 3.2 Contrast

All text tokens must reach 4.5:1 against `Chrome`, `Surface` and `Lane` in their theme; `Text3` is the
floor (≈5.4:1 dark, ≈4.9:1 light). `Accent` is never used for text on light backgrounds; use `AccentInk`.
Series colours are told apart by lane as well as hue, and pitch/formant use the blue/orange pair, intensity green.

### 3.3 QPalette mapping

| QPalette role | Token |
|---|---|
| `Window` | `Chrome` |
| `WindowText`, `Text`, `ButtonText`, `BrightText` | `Text` |
| `Base` | `Surface` |
| `AlternateBase` | `Raised` (tables with alternating rows, script editor margins) |
| `Button` | `Raised` |
| `Mid`, `Midlight`, `Dark`, `Shadow` | `BorderStrong`, `Border`, `App`, `App` |
| `Highlight` | `Accent` |
| `HighlightedText` | `OnAccent` |
| `PlaceholderText` | `Text3` |
| `ToolTipBase`, `ToolTipText` | `Raised2`, `Text` |
| `Link`, `LinkVisited` | `AccentInk` |
| `Accent` (Qt 6.6+) | `Accent` |
| `Disabled` group: `Text`, `WindowText`, `ButtonText` | `Text3` |

`script_editor.cpp` already reads `AlternateBase` and `PlaceholderText` for its margins, so it follows the
theme through the palette with no other change.

### 3.4 Spectrogram colour maps

`colormap.cpp` exposes `const std::array<QRgb,256> &colormap(Colormap)`. `SpectrogramWidget::rasterToImage`
(currently `qRgb(g, g, g)`) indexes the table with the normalised level instead.

| Name | Stops (level 0 → 1) |
|---|---|
| Ice (dark default) | `#0C0E12` 0 · `#152235` .38 · `#2E5384` .62 · `#8DB4E2` .82 · `#F2F6FB` 1 |
| Grey (light default) | `#FFFFFF` 0 · `#D9DDE3` .35 · `#6A7280` .70 · `#14171C` 1 (classic Praat look) |
| Magma | standard matplotlib *magma* |

The level-0 colour of Ice equals `Lane` in dark, so silence blends into the lane.

## 4. Typography

### 4.1 Bundled fonts

Add to `qt6_add_resources` under `fonts/` and register with `QFontDatabase::addApplicationFont` in
`Theme::initialize()`. All three are under the SIL Open Font License; ship the licence files next to them.

| Use | Family | Weights |
|---|---|---|
| UI | Inter | 400, 500, 600 |
| Numbers, readouts, axis ticks, console | JetBrains Mono | 400, 500 |
| IPA in tiers, labels, IPA panel | Noto Sans | 400, 600 |

`ipaFont()` in `font_helpers.cpp` keeps its current preference for installed SIL fonts (Charis, Doulos,
Gentium) and adds bundled Noto Sans as the last fallback before the system font. `defaultMonoFont()` falls
back to bundled JetBrains Mono when the user has not chosen a font.

### 4.2 Type scale

| Token | Spec | Used for |
|---|---|---|
| `body` | Inter 13 px / 400 | default application font |
| `body-small` | Inter 12–12.5 px / 400–500 | tree rows, tabs, buttons, dock content |
| `label` | Inter 11 px / 600, uppercase, +0.07 em tracking, `Text2` | section headers, lane names, dock titles |
| `readout` | Mono 15 px / 500 | toolbar time display |
| `value` | Mono 12.5 px | values in the inspector and info panel |
| `tick` | Mono 10–10.5 px, `Text3` | axis ticks, ruler labels |
| `ipa` | Noto Sans 13.5–14 px | tier labels, label field |

## 5. Icons

The 86 Lucide SVGs in `icons/` already use `stroke="currentColor"`. `ThemedIconEngine` loads the SVG once,
replaces `currentColor` with the right token for each mode and state, renders with `QSvgRenderer`, and caches
per size, mode and theme. It clears its cache on `themeChanged`.

| QIcon mode / state | Colour |
|---|---|
| Normal | `Text2` |
| Active (hover) or checked | `Text` |
| Disabled | `Text3` at 60 % opacity |
| Selected (in a highlighted row) | `OnAccent` |

Variations: stroke width 1.75 at 16 px. Icons on the primary play button use `OnAccent`.

**Migration.** Replace the 176 `QIcon(":/icons/…")` calls with `Theme::icon(":/icons/…")`. `phonometrica.svg`
(the app icon) is excluded.

**New Lucide icons needed** (add to `icons/` and to the resource list): `repeat` (loop), `mic` (record),
`panel-left`, `panel-bottom`, `panel-right`, `keyboard` (IPA keyboard), `folder`, `folder-open`,
`chevron-right`, `chevron-down`, `x`, `plus`, `mouse-pointer` (select tool), `sliders-horizontal`
(preferences), `ellipsis` (horizontal "more"). Existing icons cover play, play-selection, stop (square), zoom,
anchor, eraser, layers, search, filter, bookmark, waveform, spectrum, pitch.

## 6. Generated stylesheet

`theme_qss.cpp` holds one stylesheet template with `${Token}` placeholders, filled from the active table.
It is the **only** stylesheet in the application (§9). It covers:

| Selector | Rule summary |
|---|---|
| `QMainWindow`, `QMainWindow::separator` | `App` background; 1 px `Border` separator, `AccentLine` on hover |
| `QDockWidget`, `::title` | `Chrome`; title 32–38 px, `label` type, bottom `Border` |
| `QToolBar` | `Chrome`, no border except bottom `Border`; 8 px vertical padding; spacing 4 |
| `QToolButton` | 30×30, radius 6, transparent; hover `Raised`; checked `AccentSoft` + `AccentInk` icon |
| `QToolButton#playButton` | 34×34 round, `Accent` background, `OnAccent` icon |
| `QPushButton` | height 30, radius 7, `Raised` + 1 px `Border`; `:default` / `[primary="true"]` → `Accent` / `OnAccent`, weight 600 |
| `QLineEdit`, `QSpinBox`, `QDoubleSpinBox`, `QComboBox` | height 30, radius 6, `Lane` background, `BorderStrong` border, focus border `AccentLine` |
| `QTabWidget::pane`, `QTabBar::tab` | document tabs: height 32, radius 7 7 0 0; selected tab `Surface` with `Border` and no bottom border; idle `Text2` |
| `QTreeView`, `QListView` | `Chrome` (sidebar) or `Surface`; rows 27 px, radius 5; selected `Raised2` + `Text`; no focus rectangle |
| `QTableView`, `QHeaderView::section` | `Surface`; header `Chrome`, `label` type, `Border` grid |
| `QScrollBar` | 10 px, transparent track, handle `Raised2` radius 5, hover `BorderStrong`; no arrows |
| `QSlider` | 4 px groove `Raised2`, filled part `Accent`, 14 px round handle |
| `QCheckBox`, `QRadioButton` indicators | 16 px, `BorderStrong`; checked `Accent` with `OnAccent` mark |
| `QMenu`, `QMenuBar` | `Chrome`, items 28 px radius 5, selected `Raised2`; separators `Border` |
| `QToolTip` | `Raised2`, `Text`, radius 6, 1 px `BorderStrong` |
| `QStatusBar` | height 26, `Chrome`, top `Border`, `Text2` at 11.5 px |
| `QGroupBox` | no frame; title uses `label` type |

Widgets that need a variant set an object name or a dynamic property and the template styles that, instead of a
local `setStyleSheet`. Secondary text uses `Theme::setTone(widget, TextTone::Hint|Success|Warning|Error, italic)`,
which sets the `tone` and `italic` properties and re-polishes the widget. Other variants in use: `primary`,
`sectionLabel`, `startAction`, `startRecent`, `ipaKey`, `ipaShade`, `noMenuIndicator`, and the object names
`viewHeader`, `viewHeaderLabel`, `infoStrip`, `inlineLabelEditor`.

`PhonStyle` handles what QSS cannot do well: `PM_ToolBarIconSize` 16, `PM_SmallIconSize` 16,
`PM_ScrollBarExtent` 10, `PM_SplitterWidth` 1, no `PE_FrameFocusRect` in item views, and a 2 px
`AccentLine` focus ring for `PE_FrameFocusRect` on buttons and inputs (keyboard focus must stay visible), drawn only when focus came from the keyboard (`State_KeyboardFocusChange`, like CSS :focus-visible) and kept inside the widget.

## 7. Components

### 7.1 Main window (`main_window.cpp`)

- Keep the existing dock layout: project dock left, viewer `QTabWidget` centre, Tools dock bottom, Information
  dock right. The `QMenuBar` stays (native on macOS).
- Remove the per-platform dock title stylesheets (the `#if PHON_MACOS` block) in favour of the global QSS.
- Add three checkable tool buttons, *Project*, *Tools*, *Inspector*, using `panel-left/bottom/right`.
  They toggle the docks' `toggleViewAction()`. Put them at the right of the main toolbar, or in a slim header
  bar if one is added later (§10.2).

### 7.2 Project sidebar (`file_manager.cpp`)

- Header row 38 px: `label` "PROJECT", add (+) and more (…) icon buttons.
- Filter field: 28 px, filter icon, placeholder "Filter files".
- Tree: rows 27 px, 14 px indent per level, chevron icons, folder/file icons coloured `Text3`; the open
  document's icon uses `Accent`. Counts right-aligned in `tick` mono.
- Properties card at the bottom (`PropertiesCard`, `properties_card.cpp`): the properties of one file. Like the
  inspector, it shows the file picked in the project tree (one file; several: hidden), and the current view's file
  again once the user works in the viewer (a click or the keyboard focus there, or another tab). So the view's
  properties stay in sight while annotating, inspector open on another tab or hidden. A `Raised` card (1 px `Border`,
  radius 8, 10 px margin), a `label` heading "PROPERTIES" (not "metadata", which also covers the description), then
  one chip per property (`Raised2`, fully rounded): the category in `Text3`, the value in `Text`. At most three rows of
  chips; the rest is summed up in a "+N more" chip, and the tooltip lists every property. Read only: a click opens the
  inspector's File tab on that file to edit them. Hidden when there is no project file to show (start page, unsaved
  document) or the file has no properties.

### 7.3 Document tabs (viewer `QTabWidget`)

Tab strip 38 px on `Chrome`. Each tab shows the file-type icon (accent when selected), name, close button
(18 px). Selected tab merges into `Surface` below it.

### 7.4 View toolbar (`sound_view.cpp`, `annotation_view.cpp`)

Left to right, grouped with 14 px gaps and wrapping when narrow:

1. **Transport**: Play (34 px round accent, object name `playButton`), Play selection, Stop, Loop (checkable,
   checked = `AccentSoft`).
2. **Time readout**: new `TimeReadout` widget on `Lane` with `Border`, radius 7. Line 1: cursor time in
   `readout` mono plus unit in `Text3`. Line 2: `sel 4.660–4.820 · 160 ms`, duration in `AccentInk`.
   It replaces the time part of `m_status_label`.
3. **Zoom**: zoom out, zoom in, zoom to selection, show all.
4. **Edit tool**: `SegmentedControl` with Select / Anchor / Erase (icon + label). In annotation views it
   drives the existing add/remove-anchor actions, which become mutually exclusive modes.
5. Stretch.
6. **Display** button with a menu (named Display rather than Views, which was confusing next to the views themselves): the current wave/spectrogram/formant/pitch/intensity menus merge into one
   menu with checkable entries and a "Settings…" item for each.
7. More (…) for the remaining actions (save, bookmark, link anchors, zero crossing, layer management).

`SegmentedControl`: track `Raised` + 1 px `Border`, radius 8, 2 px padding; segments 26 px high, radius 6;
active segment `Raised2`, `Text`, light shadow; idle `Text2`. Built on `QButtonGroup` (exclusive) with
`QToolButton`s so actions and shortcuts keep working.

**Dataset and concordance views** follow the same pattern (mockup: "Toolbars" artboards), built with `ToolbarKit`
(`phon/gui/theme/toolbar_kit.*`):

- Dataset: Save · Export | **Filter** (text toggle) · Clear · Subset | **Edit ▾** (delete rows, delete columns) ·
  **Transform ▾** (metric column, normalize vowels) · **Combine ▾** (union, intersection, complement, merge) ···
  count chip · **Analyze** (primary) · Help.
- Concordance: Save · Export | small round Play · Stop · Open in annotation · Bookmark | Filter · Clear · Subset |
  Edit ▾ (delete rows, edit match text, rename) · Transform ▾ · Combine ▾ (+ import columns) · **Display ▾** (display
  settings, with Scales as a submenu) ··· Analyze · Help. Under the toolbar, a strip holds the count chip on the
  left and the active-target spin box on the right. The count chip (`Raised`, 1 px `Border`, fully rounded, mono
  text) is the same in the dataset toolbar.
- Save is the first button of every view's toolbar (annotation, dataset, concordance, script).
- Every view's toolbar (sound, annotation, dataset, concordance, script, note, spectrum, detached plots) is set up by
  `ToolbarKit::setupViewToolbar`: 52 px high, 18 px icons, not movable, spanning the view's full width. Groups are
  separated by gaps (`ToolbarKit::addGap`), never by separator lines.

### 7.5 Signal views

Applies to `WaveformWidget`, `SpectrogramWidget`, `PitchWidget`, `IntensityWidget`, `TimeAxisWidget`,
`YAxisWidget`, `WaveBar`, `SoundZoom`.

**Gutter (`YAxisWidget`).** Fixed 132 px. For each lane: name in `label` type with an 8 px rounded square
in the series colour (the spectrogram shows "Spectrogram" and a "Formants" line with a formant-colour dot),
the unit (`Hz`, `dB`) bottom-left in `tick`, and tick values right-aligned 8 px from the edge in `tick` mono.
Tier rows show the tier name (12 px / 600, `Text`) and `intervals · N` or `points · N` (`Text3`).
The selected tier's header gets `AccentSoft`.

**Lanes.** Background `Lane`, 1 px `Border` between lanes. Heights in the mockup: ruler 26, waveform 112,
spectrogram 236, pitch 88, intensity 60, tier 42. Lanes keep their current stretch factors; these are
the defaults for a 1000 px-high window.

| Widget | Drawing |
|---|---|
| Ruler (`TimeAxisWidget`) | `Chrome`; ticks 6 px `BorderStrong`; labels `tick` mono in `Text2`, 4 px right of the tick; selection band `AccentSoft` with `AccentLine` edges; playhead as a 10×7 px downward triangle in `Playhead`. |
| Waveform | min/max envelope as a filled path in `Wave` (anti-aliased), zero line `Grid`. Per-channel and average views keep their structure. |
| Spectrogram | raster through the colour map (§3.4); formant dots 3.5 px round, odd formants in `Formant` and even ones in `FormantAlt`. No settings overlay on the view: the analysis settings belong in the inspector (§10.1). |
| Pitch | grid lines `Grid` at labelled ticks; curve 2.25 px `Pitch`, round joins; only voiced frames, broken between segments. |
| Intensity | curve 1.75 px `Intensity`, `Grid` line at the labelled tick. |
| All signal lanes | time selection: `SelectionFill` with 1 px `AccentLine` edges; playhead 1.5 px `Playhead`; tier boundaries of the selected tier extended as 1 px `Boundary` lines. |
| Hover readout | chip (`HudBackground`, `BorderStrong`, radius 6, soft shadow) near the cursor in the spectrogram: time · frequency · level, then F1 F2 F3 with `Formant`-coloured labels. In the pitch lane, a compact `Pitch` chip with `OnPitch` text (`221 Hz`). |

Replace every hard-coded colour in these widgets (`Qt::darkGray`, `Qt::gray`, `QColor(...)` literals) with
tokens. Current counts: `plot_widget.cpp` 26, `spectrogram_widget.cpp` 8, `layer_widget.cpp` 7,
`pitch_widget.cpp` 6, `intensity_widget.cpp` 6, `phon_lexer.cpp` 6, `waveform_widget.cpp` 4,
`script_editor.cpp` 4, `info_panel.cpp` 4, `protocol_builder_dialog.cpp` 3, `console.cpp` 2,
`concordance_view.cpp` 2, `wave_bar.cpp`, `sound_view.cpp`, `concordance_model.cpp`, `analysis_view.cpp`
1 each.

**Overview (`WaveBar`).** Sits between the toolbar and the ruler, 44 px high, with its own `OVERVIEW` cell in the
gutter so that its time axis lines up with the plots (a spacer on the right matches the plots' vertical scroll bar
when it shows). Whole-file envelope in `Overview`, zero line in `Grid`, visible window as a box with `AccentSoft`
fill and a 1.5 px `AccentLine` border, radius 4. The `SoundZoom` trapezoid that used to connect a bottom overview to
the plots is removed.

### 7.6 Tiers (`LayerWidget`)

- Intervals are drawn as **clips**: rounded rects (radius 5) inset 6 px top and bottom and 1 px on each side,
  `Clip` fill, 1 px `ClipBorder`, label centred in the IPA font, `Text`. Empty intervals draw no clip.
- Boundaries (anchors) are 1.5 px lines in `Anchor` (blue), so they stand out from the clips and can be grabbed.
- Selected interval: `AccentSoft` fill, `AccentLine` border, `AccentInk` label at weight 600.
- Point tiers: 2 px `Anchor` vertical marker, inset 4 px, with a label chip (`Raised`, `ClipBorder`,
  radius 4) 6 px to its right.
- Boundary dragging, editing and hit-testing logic stays as is; only drawing changes.

### 7.7 Tools dock (bottom: Console, Output, IPA)

Tabs become a compact tab row (26 px pills, `Raised2` when active, icons `square-terminal`, list, IPA).
The Output panel's buttons (copy all, save, clear) sit at the right of that row while Output is the current tab; the
panel has no toolbar of its own. Console, Output, the script editor and the bytecode viewer share one code font
(`codeFont()`): the bundled JetBrains Mono NL at the interface's size, unless the user picks another one in
Preferences > Appearance (stored as `code_font`, only once changed). In Output, timestamps are `Text3` and the
message type uses the series colour (formants → `Formant`, pitch → `Pitch`, script → `Text2`,
errors → `Error`).

### 7.8 Information dock (`info_panel.cpp`)

Restyled with the same section pattern as the inspector (§10.1): `label` headers, key/value rows 26 px,
values in `value` mono. Its hard-coded `Qt::darkGray` becomes `Text3`.

### 7.9 Status bar

26 px, `Chrome`, `Text2` at 11.5 px: status dot (`Ok`) and "Ready" · file info (rate, bit depth,
channels, duration) · stretch · view range and cursor time in mono.

### 7.10 Dialogs

They inherit the palette and QSS. Group boxes everywhere (dialogs, script dialogs, the settings embedded in the
inspector) are drawn by `PhonStyle` as a section: a small-capital heading (trailing colon dropped; with its check box
if checkable) above a `Surface` card with a `Border` line and 10 px radius. The stylesheet has no `QGroupBox` rule,
and `PhonStyle` paints group boxes through an event filter, because the stylesheet engine otherwise draws them itself.
Exception: the query editors (text, formant, pitch, intensity, spectral moments,
voice quality, protocol) share `conc/query_editor_kit` — sections as cards (`QuerySection`: small-capital heading
above a `Surface` card) instead of group boxes, two frameless columns that open as wide as their content needs and can be
narrowed with the splitter down to 160 px (they then scroll horizontally), the query name header, a footer with a rule and a primary Search button, and the File properties
section with one filter per row. The dialog is sized from its content (no fixed minimum size). The Preferences dialog uses the same cards
(`settingsCard`): pages listed on the left (`prefsNav`: General, Measurement, Statistics, Appearance), each page a
scrolling column of sections with hints under the options, and a footer with a rule and a primary OK button. Each local `setStyleSheet` is removed
as in §9. Primary buttons get `primary=true`. Section titles that use `<b>…</b>` labels get the
`sectionLabel` property instead.

### 7.10b Start page (`start_view.cpp`)

Header (60 px logo, 26 px title, version as hint), then two columns of `settingsCard` cards, stacked below 720 px:
**Start** (rows with an `AccentSoft` icon tile, title, one-line description and native shortcut) and **Recent
projects** (up to 8: name, folder shortened to `~`, "Not found" in the warning tone; a cross on the right, shown on hover, removes an entry; empty state with a hint). A tip
about Ctrl+K below. The page sits in a frameless scroll area so that it never narrows the side panels.

### 7.10c Data tables (`data_table_display.cpp`, shared by the dataset and concordance views)

- `ColumnDisplay` (one per model): learns each column's kind (numeric / text; from the dataset's types, from the
  concordance's column roles, else by scanning) and shortens long decimals for display only (2–4 decimals by
  magnitude). EditRole keeps the stored text, used for editing, filtering, sorting and copying; the tooltip shows the
  full value. Concordance measurements, times and durations are left as the query formatted them.
- `UnitHeaderView::KindRole` → a **#** / **Aa** badge before the name (`paintTypeBadge`, also used by the analysis
  view's Columns panel); numeric cells use tabular figures and are right-aligned.
- `setupDataTableView()`: no grid, a line under each row, quiet row numbers (`QTableView#dataTable`).
- `countText()` ("1,409 rows · 18 columns", "148 of 2,164 matches") and `FilterActions` (Filter toggle; Clear and
  Subset shown only once there are filter rules).

- `FilterBar` (shared): `filterBar` panel (Chrome, a rule under it). Rules read as a sentence ("Where", then "and" /
  "or" in the hint tone), an × to remove each; bottom row: Add rule, "Show rows that match [all rules | any rule]"
  (a `SegmentedControl`, shown with two rules or more), "Add as a column" on the right; a hint without rules.
- Concordance view: the strip under the toolbar (match count, active target) has 8 px under it. The table is in the
  interface font; targets and contexts in `ipaFont()` (10% larger; targets bold when highlighted). `ConcordanceDelegate`
  cuts the left context on its left and, in long layout (`MatchRole`, `MatchLevelRole`), blanks the match-level cells
  repeated from the row above and draws a `BorderStrong` line above each match's first row. `fitColumns()` caps
  columns at 320 px (contexts 300 px). Toolbar: Save Export | Play Stop Match▾ (Open in annotation, Bookmark) | …
- Inspector, Selection tab, for a concordance: `MatchPanel` (`conc/match_panel.cpp`) above the column summary, fed by
  `ConcordanceView::currentMatch()` and refreshed on `currentMatchChanged()`: "Match n of N · point p of P", the
  active target (glyph box when ≤ 3 characters), file (elided), times and layer, the context with the target in
  `AccentInk`, other targets, the row's measurements and durations, and Play / Open / bookmark buttons.
- Inspector, Selection tab, for a view whose `View::dataTableView()` is not null (dataset, concordance):
  `ColumnSummary` (`column_summary.cpp`) summarizes the current column over the rows shown, reading only the table
  view's model (EditRole values; header roles for name, unit, `KindRole` and `ColumnOriginRole`): type badge, name,
  unit, formula of a computed column; Values / Missing cards; statistics and a histogram (numeric) or level bars
  (text, up to 8); a card for the selected rows when there are several. Refreshed 120 ms after a change.

### 7.11 Plots and analysis views (`plot_widget.cpp`, `analysis_view.cpp`)

The plot background follows `Surface`, axes `BorderStrong`, grid `Grid`, text `Text2`/`Text3`. Categorical
series colours need their own palette that works on both backgrounds. Proposal: an 8-colour palette
validated for both themes, kept in `theme_tokens.cpp` as `seriesColor(int i)`. This replaces the 26
hard-coded colours in `plot_widget.cpp`. Exported figures (PDF/SVG/PNG) keep a light background by default,
whatever the UI theme, with an option to export in the current theme.

**Analysis view layout** (mockup: "Analysis view" artboards).
- Commands sit with what they act on, each in one place only:
  - *Toolbar* (`ToolbarKit::setupViewToolbar`, like every view), for the whole analysis: Save · Export to R… ··· Help.
  - *Summary* and *Comparison* tab bars, for the result shown: Copy ▾ (as text, as an image of the report) · Save as ▾
    (as text, as a LaTeX table for the summary, as an image), then "Show random effects" (summary) and the Report |
    R-style text switch on the right.
  - *Models* "⋯" menu, for the selected model: Rename, Delete, Add to data….
- *Model builder*: a strip on `Chrome` (`QWidget#modelBuilder`, bottom `Border`) with captioned fields (small-capital
  captions): Formula (mono), Outcome, Estimation as a `SegmentedControl` (Frequentist | Bayesian, mirroring the hidden
  combo box the rest of the view uses), Fit (primary, play icon), fitting options and help. The Priors and AR(1)
  panels open under it when they apply.
- *Left panel*: "Columns" and "Models" sections with small-capital headings (no group boxes). Each column shows its
  type ("#" numeric in `Pitch`, "Aa" categorical in `AccentInk`), its number of levels and a check mark when it is in
  the formula. Each model is a card (`ModelCardDelegate`): name, the terms it adds to the previous model (`AccentInk`,
  mono), the formula, and family · method · AIC (or LOO-IC/WAIC). Under the cards: Compare… and the "⋯" menu.
- *Results tabs* (`QTabWidget#resultTabs`): pills like the Tools panel's tabs. Summary, Comparison, Post-hoc,
  Diagnostics, Effects, Explore (formerly EDA). Pages are opened by name (`AnalysisView::Page`), not by index. 

**Summary and comparison reports** (`report_view.cpp`, `model_report.cpp`). The Summary and Comparison tabs show a
painted report by default, and the R-style text one click away: a `Report | R-style text` switch in their toolbars,
shared by both tabs of a view; new views open on the choice set in Preferences (General > Statistics, "Show model
results as", `analysis.text_summary`). Copy, Save as text and LaTeX still use the text.
- *Summary*: title (model label, kind of model, formula, convergence chip), chips (outcome, estimation, observations,
  levels of each grouping factor, AR(1)), an amber banner for convergence, identifiability or prior warnings, tiles
  (R² / marginal and conditional R², typical error, σ and ν, θ, φ, AIC with BIC, log-likelihood; LOO-IC, WAIC and log
  marginal likelihood for Bayesian models), then cards:
  - Fixed effects: readable terms ("vowel i vs a", "vowel × context i, coronal", "Intercept at …"), estimate, 95%
    interval (Wald, t-based for linear models; credible for Bayesian ones), a forest plot on a common axis with a line at
    zero (intercept shown as the baseline, not plotted), SE (or posterior SD), t or z, and p as a chip (`AccentSoft` when
    p < .05, grey otherwise; APA style, "< .001", with extra digits when rounding would cross .05). Bayesian models show
    the posterior median, the credible interval and pd (probability of direction, highlighted from 97.5%). The caption
    gives the scale (log-odds, log) and the reference levels.
  - Smooth terms (GAMs): edf, Ref. df, F or χ², p chip.
  - Random effects: for Gaussian models with random intercepts only, the share of the variance of each grouping factor
    and of the residual as a segmented bar and a legend (share, SD); otherwise the standard deviations, and the
    correlations of random slopes. "Show random effects" adds a table of per-level values for each group.
  - Hyperparameters and priors (Bayesian).
- *Comparison*: title (number of models, observations), an amber banner with the comparison's warnings, then a verdict:
  green "M is the preferred model" when one model has the lowest AIC and BIC and the next is more than 2 AIC units
  away; neutral "No clear winner between A and B" (ΔAIC < 2) or "AIC prefers A, BIC prefers B" otherwise. Model cards
  highlight the terms each model adds; the information criteria table has ΔAIC bars, Akaike weights and BIC/ΔBIC; the
  likelihood-ratio tests are listed as steps ("M1 → M2 + context  χ²(2) = 84.4, p < .001  Improves the fit"), with
  "Not nested: use AIC" when the models are not nested. Bayesian comparisons rank by LOO-IC (else WAIC), give
  ΔLOO-IC ± SE, call a winner only beyond two standard errors, and show the Pareto k check per model.
- Models that predict different responses cannot be compared: the comparison engine warns about it, and the report then
  shows no verdict, no "Best" and no differences.

**Post-hoc tab.** A toolbar (Copy ▾: text, LaTeX, image; Save as ▾: the same as files), then the choices as a
`posthocControls` strip that reads as a sentence ("Compare [factor] within [by] slopes of [trend] … Adjustment, Level"),
then a `ReportView` built by `buildPostHocReport()`: heading (emmeans spec, "n of N pairs differ"), tiles (levels,
pairs, significant, adjustment), an *Estimated marginal means* card (forest axis of the intervals) and a *Pairwise
contrasts* card (unadjusted intervals around zero, p or pd chips). With a "within" factor, the groups read as blocks.
The former tables stay, hidden, as the source of the text and LaTeX exports.

**Diagnostics tab.** One toolbar: the Plot menu (and the posterior-densities predictor picker) on the left, Save as ▾
(PNG, PDF, SVG) and Detach on the right. Under the plot (`diagnosticTests`, a rule above), the scaled-residual tests
as three cards (Uniformity, Dispersion, Outliers): statistic and p in mono, and a verdict in the success or warning
tone; posterior predictive notes and "not available" messages as a single hint line instead.

**Effects tab.** Toolbar: "Show" Intervals and Legend (Colour bar for a surface) on the left, Save as ▾ and Detach on
the right. Strip (`resultControls`): "Effect of [predictor] and [second axis] by [factor] · per [random group]
[levels]", and the Model / Original scale switch at its right when a variable is transformed. The toolbar and strip
form one header widget, so that the plot stays at index 1 of the tab's layout for detach/reattach.

**Explore tab.** Toolbar: Refresh and Customize… on the left, Save as ▾ (plot as PNG, PDF, SVG; summary as CSV) and
Detach on the right. The choices (plot type and variables, then the current type's options) move above the plot, in
a `resultControls` scroll area whose height follows its visible rows (`fitEdaControls()`). Labels in the hint tone,
without colons (X / Y become F2 / F1 for a formant chart). The summary has a small-capital heading with compact Copy
and Save as CSV buttons.

**Model builder.** The Priors (Bayesian) and AR(1) residuals (Gaussian GAMs) panels open from disclosure headings
(`disclosure` property: small capitals, chevron right/down, as the inspector's sections) and are `settingsCard` cards,
with labels in the hint tone and without colons (fixed-effect prior written "Normal · mean · SD"). The fitting options
popup has a "Fitting options" heading and hint-toned labels (Default estimation, Maximum iterations, Method).

**Columns and Models panels.** Headings with a count beside them (hint tone). A "Filter columns" field when there are
more than 8 columns. Columns used in the formula: semibold name and an `AccentInk` check mark. Both lists
(`analysisList`) are transparent on the panel. Before the first fit, a hint replaces the model cards.

### 7.12 Script editor and syntax highlighting

`phon_lexer.cpp` gets one colour set per theme (keywords, strings, numbers, comments, functions) defined
next to the tokens. The QScintilla background is `Surface` and the selection the accent blended into it. The current
line is a translucent veil of `Text` (alpha 10 light, 14 dark), so that the mark of a failed run shows through it. The
text starts 6 px below the toolbar (viewport margin; the strip above the first line is painted like the gutter and the
page).

**Gutter.** Margin 0 is a plain `Chrome` margin (`SC_MARGIN_COLOUR`) whose numbers `ScriptEditor::paintEvent` draws
over Scintilla's paint: `Text3`, the current line's `Text2`, a failed run's line `Error` and bold with a 3 px `Error`
bar on its left. Scintilla's number margin cannot style one number. 10 px of padding on both sides of the numbers (at
least 3 digits wide), then margin 1, a 1 px `Border` line, then 8 px (`SCI_SETMARGINLEFT`) before the text. No margin
shows markers: the failed-run marker is `SC_MARK_BACKGROUND` (12 % `Error` over `Surface` light, 20 % dark), which
Scintilla only draws for markers no margin displays. It follows the line through edits, has the error message as
tooltip, and is cleared by the next run or an edit of the line. The horizontal scroll bar only shows when a line is
wider than the editor (scroll-width tracking).

**Toolbar.** Save; **Edit ▾** (Indent, Unindent, Comment out, Uncomment); **View ▾** (Auto-completion and call tips,
Highlight syntax errors: checkable; View bytecode...); spacer; **Run** as the primary button (`addPrimary`; action
text "Run script", icon text "Run"); Help.

**Status strip** (`scriptStatus`: `Chrome`, top `Border`) at the bottom, under the search bar: "Ln 12, Col 8" (mono
11.5, hint; tabs expanded; "· 3 lines, 42 selected" with a selection) on the left; on the right how the last run ended:
"Running…" (hint), "Finished in 0.42 s" (success), "Stopped at line 12" (warning), "Error at line 15" / "Error in
another file", "Syntax error at line 3" / "Syntax error in another file" (error). A `SyntaxError` names its source in
its message (`File "<name>" at line <n>`): when that is this script, its line is marked and the token underlined; the
console gets an "at <file>:<line>" link row. The tooltip holds the message and the time of the run; with a line, the label is a link to it.

**Call tips and completion list.** Scintilla's call tip (a bevelled box that cannot be styled) is replaced:
`ScriptEditor::callTip()` (virtual; QScintilla calls it when '(' is typed) finds the call the caret is in, asks the
`QsciAPIs` for its signatures and shows them in `QLabel#callTip` (a `Qt::ToolTip` window, code font, styled like
`QToolTip`), one per line, the current argument in `AccentInk`. It follows the caret (argument, position) and hides
outside the call, on Escape, on focus loss and when hints are turned off. The completion list (`QsciSciListBox`) gets
the same box, items with 2 px 8 px padding and an `AccentSoft` rounded selection.

**Console traces.** Each "at file:line in function" row is an anchor (`phon-line:<line>:<file>`, underlined); clicking
it emits `Console::locationActivated`, and the main window shows the line in the script view of that file (opening it
if needed). Frames of an unsaved script carry `ScriptView::runKey()` ("untitled:<id>") and its name instead of
`<inline>`; code typed in the console is not linked.

While a script runs, Run becomes a Stop button (filled square); Escape also stops the script. The script still runs on the GUI
thread, but the interpreter calls a yield hook (`Runtime::set_yield_hook`) about every 50 ms at loop iterations: the
window repaints, `print` output appears as it comes, and Stop calls `Runtime::request_interrupt()`, which ends the
run with an `[Interrupt]` error ("Script stopped at line N." in the Output panel). Variables set before the stop
keep their values. While the script runs, other input to the main window and its docks is ignored and the window
cannot be closed; dialogs opened by the script work as usual, and a script's progress dialog is closed when the run
ends. Long native calls (a model fit) do not yield: the window waits until they return.

### 7.12b Research notes

`NoteEditor` (`note_editor.cpp`, a `QTextEdit#noteEditor` on `Surface`, no frame) lays a note out as a page: a column
720 px wide, starting 20 px from the left of the view (plus a 28 px document margin, so the text starts 48 px in), the
free space of a wider view on its right; these are viewport margins (clicks in them are passed on to the text at the
nearest point). Text 14 px in the interface font; bold is SemiBold (Inter is bundled up to
SemiBold). Block spacing: paragraphs 6 px above, 4 below, line height 145 %; list items 0/4; headings +3/+2/+1
size steps (`FontSizeAdjustment`, as Qt reads `<h1>`–`<h3>`), 22/18/14 px above, 8/6/4 below, line height 115 %.

Notes follow the theme: on load and on paste, character formats keep only bold, italic, underline, strikethrough,
vertical alignment, capitals, links and inline code; families, sizes, spacing and colours are dropped. Inline code is
a fixed-pitch (or monospaced-family) format, shown in the code font. Links are underlined in `AccentInk` (recoloured
on a theme change, which does not mark the note modified). `saveHtml()` removes the font family and size Qt writes on
`<body>`.

Toolbar: Save; paragraph style combo; Bold, Italic, Underline, Strikethrough, Code (checkable, reflecting the cursor);
Bulleted, Numbered, Checklist (checkable); Link..., Clear formatting; spacer; Help. Find/replace uses the shared
`SearchBar` under the editor.

### 7.13 Column units

A column may have a unit: a free label (`Hz`, `ms`, `log(ms)`), separate from its name (formulas, filters and scripts
use the name alone). Values are never converted.

- *Storage* (`DataTable::get_unit/set_unit`): datasets keep units in the CSV header, `F1 [Hz]` (written so; `F1::Hz` is
  read too; a bracket counts only at the end, after a space; a unit whose name would clash with an earlier column's
  stays part of the name). Concordances derive the units of measurement columns from the query
  (`Concordance::default_unit`: F, B, Max freq, F0 and pitch range → Hz; F0(st) → st; E/F0(ERB) → ERB; z → Bark;
  Intensity → dB; COG, Spread → Hz; voice-quality units from their headers; Duration → ms or s; Time, Start, End → s);
  the user's units are kept by default header (`ColumnUnits` in the file), and added or imported columns carry their
  own. Default names that already end with their unit ("Duration (ms)", "Intensity(dB)") are not repeated.
- *Interface*: headers show the unit after the name in `Text3` (`UnitHeaderView`); "Set unit…" (and "Reset unit" for
  concordance measurements) in the header menu; the column import reads units from the file's header and shows them
  dimmed after each name (right-click to change); concordance CSV export writes `F1 [Hz]` headers (checkbox, on by
  default, remembered).
- *Transformations*: a column made by the Transform dialog records its origin (`ColumnOrigin`: source column, formula,
  source unit; in the concordance file, or in the project for datasets) and gets a derived unit
  (`FormulaEngine::transformed_unit`: log(ms), Bark, s for x/1000 on ms, ms² …). `FormulaEngine::inverse` undoes
  formulas where x appears once (log, exp, sqrt, powers, bark, erb, mel, st, linear); abs, round, floor and ceil cannot
  be undone.
- *Analysis*: fitting copies the units and origins of the response and numeric predictors into the model
  (`Model::response_unit`, `VariableInfo::unit`), saved with it. The summary shows the response's unit (chip, typical
  error, "Effects on F1, in Hz", forest axis, random-effect SDs; identity link only) and "per syll/s" for numeric
  predictors; the R-style text adds `Response: F1 (Hz)`; the Columns list shows units; Effects and Explore axes read
  "F1 (Hz)". The Effects tab has a "Scale of transformed variables: Model | Original" switch, on its own line, when the
  response or the focal predictor can be back-transformed (from its origin, or a unit of the form `log(ms)`): predictions,
  intervals and x values are mapped back, and a log response is captioned "geometric means".

## 8. Spacing and shape

- 4 px grid; common steps 4, 8, 12, 16, 24, 32.
- Fixed heights: header/tab strips 38, view toolbar 52, buttons and fields 30, toolbar buttons 30
  (play 34), tree rows 27, menu items 28, tier rows 42, status bar 26.
- Radii: controls 6, fields 7, segmented track 8, cards 10, panels 14, chips fully rounded.
- Borders are 1 px. Shadows only on floating elements (menus, tooltips, HUD chips).

## 9. Removing local stylesheets

There are 67 `setStyleSheet` calls across 28 files (largest: `conc/protocol_builder_dialog.cpp` 7,
`analysis_view.cpp` 7, `conc/voice_quality_query_editor.cpp` 6, `conc/pitch_query_editor.cpp` 6,
`conc/formant_query_editor.cpp` 6, `add_model_values_dialog.cpp` 4, `main_window.cpp` 3,
`ipa_panel.cpp` 3). For each one:

1. If it sets a colour or font that the theme already provides, delete it.
2. If it creates a real variant (section header, warning text, hint text), replace it with `Theme::setTone()` or a
   dynamic property that the global QSS styles (§6).
3. If it is truly local (one-off geometry), keep it but use no colour literals; read tokens through
   `Theme::color()` if a colour is unavoidable.

Target: zero colour literals outside `phon/gui/theme/`. `tools/check_ui_colours.py` (ctest `ui_colours`) enforces this (§12): it rejects any `setStyleSheet` outside the theme and any file whose colour literals exceed its baseline.

## 10. New features (separate phases)

### 10.1 Inspector panel

The right dock becomes the **Inspector** (it replaces the Information dock) with three tabs:

- **Selection** (sound and annotation views): the selected event's label in large type, its tier and position
  ("interval 7 of 12 · phones"), an editable label field and Start / End / Duration cards. For a plain time
  selection (no event), only the cards.
  - Label editing goes through the same undoable path as editing on the tier. Labels can be long (a chunk of an
    interview transcription), so the field is multi-line, grows with its content up to a limit and then scrolls;
    as when editing on the tier, Enter or leaving the field applies the change, Shift+Enter starts a new line and
    Escape reverts it. A button opens the IPA panel.
  - **Measurements**, updated live: mean pitch, F1–F3 and mean intensity over the selection (or at the cursor),
    each with its series colour, and a *Copy values* button. They are computed after a short pause following a
    selection change (debounce) and skipped for selections longer than a few seconds ("select a shorter span").
- **File**: the former Information panel, rebuilt in the Selection tab's style (same margins; heading with a kind glyph, name and type; Duration / Sample rate / Channels cards for a sound; a sound-file card with Bind... for an annotation; properties as a headerless list on a `Raised` card, with + and trash buttons by the heading; an editor card shown only to add or edit (double-click) a property; description saved as typed; project metadata Import/Export at the bottom). Single and multiple selections share one page. Other document types only
  show this tab. It shows the current tab's document; picking a file in the project tree shows that file instead
  and switches to this tab. If that switch hid the Selection tab of a sound or annotation view, the inspector goes
  back to Selection (and to the view's document) as soon as the user works in the view again: a selection, an
  event, or focus moving into it. A tab chosen by the user is never changed this way.
- **Signal** (sound and annotation views): the spectrogram, pitch, formant and intensity settings as collapsible
  sections, applied live to every open view. The existing settings dialogs are hosted in the panel (no window, no
  OK/Cancel/Apply; their Apply runs after each change), so validation and saving stay in one place. The page is built
  the first time it is shown. The view's Display menu no longer opens the dialogs in their own windows: its *Signal
  settings...* entry shows the inspector (if hidden) on this tab, and the command palette also offers *Spectrogram /
  Pitch / Formant / Intensity settings*, which open the matching section and scroll to it.

Decided not to do (for now): *Add to dataset* (to revisit: a per-session measurement table) and the F1×F2 vowel
chart (reference values depend on the language, and formants are also measured in consonants).

### 10.2 Command palette

`Ctrl+K` (`Cmd+K` on macOS), *Window › Command palette...* or the search button at the right of the menu bar opens a
palette over the window (`CommandPalette`, `phon/gui/command_palette.*`). It drops down from the search field,
aligned with its right edge and kept inside the window; without the field (native menu bar on macOS) it is centred
near the top:

- **What it searches**: the current view's commands first (toolbar buttons, the entries of its menus such as
  Display, Measure, Edit, and its shortcut-only commands), then every entry of the menu bar (by menu path), then the
  project's files (corpus, queries, data tables, analyses, scripts, notes). Disabled commands are left out; checkable
  ones show "on" or "off".
- **Matching**: case-insensitive; prefixes and whole substrings rank first, then subsequences ("spec set" finds
  "Spectrogram settings"), with word starts and consecutive letters scoring higher. At most 60 results.
- **Keys**: Up/Down, Page Up/Down, Enter runs the command or opens the file, Escape or a click outside closes it.
  Commands run once the palette has closed.
- Each row: icon, name, where it comes from (muted), shortcut on the right. An action can provide another icon for
  the list with the `paletteIcon` property (Play, whose own icon is drawn for the accent button); `noPalette` hides
  an action from it.

## 11. Phases

Each phase leaves the application shippable.

| Phase | Content | Done when |
|---|---|---|
| 1. Foundation | `phon/gui/theme/`, tokens, Fusion + `PhonStyle`, palette, generated QSS, bundled fonts, `appearance.theme` setting and Appearance page combo (System / Light / Dark), live switching. Remove the Windows separator stylesheet and the macOS dock stylesheet. Also `ThemedIconEngine` and the 176 icon call sites (moved here from phase 2: without them the Lucide icons render black in the dark theme). | App starts in both themes on Linux, Windows, macOS; switching in Preferences repaints everything without restart. |
| 2. Icons and stylesheets | New Lucide icons, removal of the 67 local stylesheets. | Grep finds no colour literal or `setStyleSheet` with colours outside `phon/gui/theme/`; icons readable in both themes, disabled state visible. |
| 3. Signal views | Painter migration of waveform, spectrogram (colour maps), pitch, intensity, axes, overview, tiers as clips, selection/playhead/boundary overlays, gutter labels, HUD readouts. | The sound/annotation view matches the mockup in both themes at 100 % and 200 % scaling. Done: shared overlays in `SignalPainter`, overview moved to the top, colour map choice in Preferences → Appearance. |
| 4. Chrome | View toolbar regrouping (transport, `TimeReadout`, zoom, `SegmentedControl`, Display menu), project tree, document tabs, tools dock, status bar, info panel, script editor colours, plot widget palette. | Main window matches the mockup apart from the inspector and palette. Done: toolbar (transport with round play button, `TimeReadout`, navigation, `SegmentedControl` Select/Anchor/Erase, Display and Measure menus, ⋯ menu; labels collapse to icons when narrow), panel toggles and a record button (File > Record sound...) in the menu bar, script editor and syntax colours, console, info panel, concordance and plot colours (`PlotPalette`; exports stay light). The colour check's baseline is now empty. Then: round Play button with filled glyphs, bracketed play-selection icon, document tabs with type icons (amber on the current tab) merging into their view, `DockTitleBar` (small-capital names, close button; the Tools dock's title bar holds its pill tabs), tree chevrons, sound details in the status bar, section headings in the info panel. Phase 4 is complete. |
| 5. Inspector | §10.1. | Settings changed in the panel update views live; dialogs no longer needed. Done: Selection / File / Signal tabs as described in §10.1. |
| 6. Command palette | §10.2. | All main-window and view actions reachable from Ctrl+K. Done (§10.2). |

## 12. Verification

- **Screenshots**: a scripted run (`--screenshot` style test mode, or the existing timed quit in
  `phonometrica.cpp`) that opens a sample project in each theme and saves the main window, a dataset view,
  a script view, a plot, and the Preferences dialog. Compare by eye against the mockup at each phase.
- **Contrast**: unit test that computes WCAG contrast for every text token against `Chrome`, `Surface`
  and `Lane` in both themes and fails under 4.5:1.
- **Lint**: CI grep for `QColor(`, `Qt::(black|white|gray|darkGray|lightGray|red|blue|…)` and
  `setStyleSheet` outside `phon/gui/theme/` (with an allow-list during the migration).
- **Platforms**: Linux (X11 and Wayland), Windows 11, macOS; HiDPI 1×/2×; OS-level dark-mode switching
  while the app runs in `System` mode.
- **Accessibility**: keyboard focus visible on every control; tooltips on icon-only buttons; no
  information conveyed by colour alone (selection also has edges, toggles also have the pressed state).

## 13. Open questions

1. ~~Overview position~~: decided, at the top above the ruler, without the zoom connector (§7.5).
2. Should exported plots follow the UI theme by default, or always be light?
3. Is a header bar with breadcrumb and command palette wanted in phase 4, or only with phase 6?
4. Accent colour: fixed amber, or user-selectable from a few validated options?
