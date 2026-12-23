/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: named colour tokens for the dark and light themes. Every colour used by the user interface is looked up    *
 * here through a ThemeRole; no widget, stylesheet or painter should use a colour literal. See README.md in this       *
 * folder, section 3.                                                                                                  *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_THEME_TOKENS_HPP
#define PHONOMETRICA_THEME_TOKENS_HPP

#include <array>
#include <cstddef>
#include <QColor>
#include <QString>

namespace phonometrica {

enum class ThemeRole : int
{
	// Surfaces
	App,            // window background behind docks
	Chrome,         // docks, toolbars, tab strips, status bar, menus
	Surface,        // central views, tables, editors, tier rows
	Lane,           // background of signal views, text fields, readouts
	Raised,         // buttons, inputs, segmented-control track, cards
	Raised2,        // selected tree row, active segment, hover
	Border,         // separators, dock and panel borders
	BorderStrong,   // input borders, ruler ticks

	// Text
	Text,           // primary text
	Text2,          // secondary text, section labels, idle icons
	Text3,          // tertiary text, axis ticks, placeholders, disabled

	// Accent
	Accent,         // play button, primary buttons, slider fill, marks
	OnAccent,       // text and icons drawn on Accent
	AccentInk,      // accent-coloured text (readable on every surface)
	AccentSoft,     // selected tier interval, overview viewport, toggled buttons
	AccentLine,     // selection edges, focus ring, selected interval border
	SelectionFill,  // time selection across signal views

	// Emphasis: text that must stand out whatever the accent (concordance targets, missing files). A raspberry
	// that is the same on every platform, distinct from the accent presets, body text and Error under the common
	// colour-vision deficiencies, and readable (WCAG 4.5:1) on every surface.
	Emphasis,

	// Signal views
	Grid,           // grid lines, zero line
	Boundary,       // tier boundaries extended through signal views
	Playhead,       // playhead / cursor line
	Wave,           // waveform fill
	Overview,       // whole-file envelope in the overview bar
	Pitch,          // pitch curve, point-tier markers
	OnPitch,        // text on pitch-coloured chips
	Formant,        // formant dots: F1, F3, F5 (red)
	FormantAlt,     // formant dots: F2, F4 (orange; alternating colours make a track that jumps to its neighbour stand out)
	Intensity,      // intensity curve

	// Status
	Ok,
	Warning,
	Error,

	// Overlays and tiers
	Anchor,         // tier boundaries (anchors) and point markers
	HudBackground,  // readout chips drawn over signal views
	Clip,           // tier interval background
	ClipBorder,     // tier interval border

	// Syntax highlighting in the script editor
	SyntaxKeyword,
	SyntaxType,
	SyntaxString,
	SyntaxNumber,
	SyntaxSpecialNumber, // nan and inf
	SyntaxComment,

	Count
};

constexpr int THEME_ROLE_COUNT = static_cast<int>(ThemeRole::Count);

struct ThemeTokens
{
	const char *name;   // "dark" or "light"
	bool dark;
	std::array<QColor, THEME_ROLE_COUNT> colors;

	const QColor &operator[](ThemeRole role) const { return colors[static_cast<std::size_t>(role)]; }
};

const ThemeTokens &darkTokens();

const ThemeTokens &lightTokens();

// The same tokens with another accent colour: the accent shades (Accent, OnAccent, AccentInk, AccentSoft,
// AccentLine, SelectionFill) are derived from `accent`, keeping text readable (WCAG 4.5:1) on the theme's surfaces.
ThemeTokens withAccent(const ThemeTokens &base, const QColor &accent);

// A system accent toned down for the areas the theme paints with it, the way macOS's translucent sidebar softens the
// selected row: macOS's blue (#007AFF) becomes the "blue" preset, sampled from that row; other hues lose saturation
// likewise. Greys (graphite) are kept.
QColor softAccent(const QColor &accent);

// Base colours of the accent presets offered in the preferences ("amber" is the built-in palette).
QColor accentPreset(const QString &name);

// Name of a role as used in the stylesheet template (e.g. "BorderStrong").
const char *themeRoleName(ThemeRole role);

// CSS form of a colour: "#rrggbb", or "rgba(r, g, b, a)" when it is translucent.
QString cssColor(const QColor &color);

} // namespace phonometrica

#endif // PHONOMETRICA_THEME_TOKENS_HPP
