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
 * Created: 05/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: pick monospace/IPA fonts.                                                                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FONT_HELPERS_HPP
#define PHONOMETRICA_FONT_HELPERS_HPP

#include <QFont>
#include <QFontDatabase>
#include <QStringList>
#include <phon/application/settings.hpp>

namespace phonometrica {

// Return a monospace QFont that exists on the current platform.
// Tries the user's saved preference first, then platform defaults.
QFont defaultMonoFont(int pointSize = -1);

// Try a specific family first (e.g. from a combo box selection),
// fall back to the platform default.
QFont monoFont(const QString &preferredFamily, int pointSize = -1);

// Return a proportional font suitable for phonetic transcriptions (IPA symbols and
// combining diacritics such as the nasal tilde). Prefers SIL fonts (Charis, Doulos,
// Gentium) when installed, then good Unicode fonts available on the platform. Installed
// candidates are chained as fallback families so that missing glyphs are taken from the
// next IPA-capable font rather than an arbitrary system font. If pointSize <= 0, the
// application font's size is used.
QFont ipaFont(qreal pointSize = -1);

// A monospaced font for phonetic transcriptions, so that texts of the same length line up (the contexts of a
// concordance). Monospaced fonts that cover the IPA come first (the code font, JetBrains Mono, has almost none of it),
// all installed candidates being chained as fallback families; then the fonts of ipaFont(), so that a symbol missing
// from all of them is still drawn. If pointSize <= 0, the application font's size is used.
QFont ipaMonoFont(qreal pointSize = -1);

// The code font: the monospaced font of the console, the output panel, the script editor and the bytecode viewer. By
// default it is the bundled JetBrains Mono NL at the interface's size; the font chosen in the preferences (Appearance),
// stored under "code_font", overrides it.
QFont codeFont();

// The code font without the user's preference.
QFont defaultCodeFont();

// The same as codeFont() (the console and output panels).
inline QFont consoleFont() { return codeFont(); }

} // namespace phonometrica

#endif // PHONOMETRICA_FONT_HELPERS_HPP