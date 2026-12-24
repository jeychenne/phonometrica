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
 * Purpose: application theme (dark or light). Applies the style, palette, stylesheet and fonts, and gives every       *
 * widget access to the colour tokens. See README.md in this folder for the design rules.                              *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_THEME_HPP
#define PHONOMETRICA_THEME_HPP

#include <memory>
#include <QHash>
#include <QObject>
#include <QColor>
#include <QIcon>
#include <QString>
#include <phon/gui/theme/colormap.hpp>
#include <phon/gui/theme/theme_tokens.hpp>

class QApplication;
class QWidget;
class QLabel;
class QTemporaryDir;

namespace phonometrica {

enum class ThemeMode
{
	System,   // follow the operating system's light/dark setting
	Light,
	Dark
};

// Colour of secondary text (hints, status messages). Set with Theme::setTone(); the stylesheet does the colouring, so
// the text follows theme changes.
enum class TextTone
{
	Normal,
	Hint,       // muted explanatory text
	Success,
	Warning,
	Error,
	Emphasis    // must stand out whatever the accent (e.g. a missing file): ThemeRole::Emphasis
};

class Theme final : public QObject
{
	Q_OBJECT

public:

	static Theme &instance();

	// Colour of a token in the active theme.
	static QColor color(ThemeRole role);

	static bool isDark();

	// An icon from the bundled Lucide set, recoloured for the active theme and for each icon state.
	static QIcon icon(const QString &path);

	// The same icon drawn in a fixed colour whatever its state (except disabled), e.g. OnAccent for an icon on an
	// accent-coloured button.
	static QIcon icon(const QString &path, ThemeRole colour);

	// Give a label (or any text widget) a tone, optionally in italics. Can be called again at any time, e.g. when a
	// status message changes from a hint to an error.
	static void setTone(QWidget *widget, TextTone tone, bool italic = false);

	// Turn a label into a section heading: small capitals, semibold, secondary text colour.
	static void makeSectionLabel(QLabel *label);

	// Colour map for spectrograms, from the "appearance.spectrogram_colormap" setting ("auto" follows the theme).
	static Colormap spectrogramColormap();

	// Change the spectrogram colour map ("auto", "ice", "grey", "magma") and redraw. Does not write the settings.
	void setSpectrogramColormap(const QString &value);

	QString spectrogramColormapSetting() const { return m_colormap_setting; }

	// Accent colour: "auto" (the system accent on macOS, amber elsewhere), a preset ("amber", "blue", "teal",
	// "violet", "rose") or a colour as "#rrggbb". Re-applies the theme; does not write the settings.
	void setAccent(const QString &value);

	QString accentSetting() const { return m_accent_setting; }

	// The operating system's accent colour, as reported when the application started (invalid if unknown).
	QColor systemAccent() const { return m_system_accent; }

	// Install the style, fonts, palette and stylesheet. Call once, after the settings are read and
	// before the main window is created.
	void initialize(QApplication &app);

	// Switch theme mode and re-apply. Does not write the settings.
	void setMode(ThemeMode mode);

	ThemeMode mode() const { return m_mode; }

	const ThemeTokens &tokens() const;

	// The light table with the chosen accent, whatever the active mode: for figures, which are always light.
	ThemeTokens lightVariant() const;

	// Incremented each time the theme is applied; used by caches to know when to redraw.
	int generation() const { return m_generation; }

	// Read the mode stored in the settings ("system", "light" or "dark").
	static ThemeMode storedMode();

	static QString modeToString(ThemeMode mode);

	static ThemeMode modeFromString(const QString &value);

signals:

	// Emitted after the palette and stylesheet have been applied.
	void themeChanged();

private:

	Theme();

	~Theme() override;

	void apply();

	// The table `base` with the accent colour of the settings.
	ThemeTokens accented(const ThemeTokens &base) const;

	void loadFonts();

	QString writeAssets(const ThemeTokens &tokens);

	ThemeMode m_mode = ThemeMode::System;

	bool m_dark = false;

	bool m_initialized = false;

	bool m_applying = false;

	int m_generation = 0;

	QString m_colormap_setting = QStringLiteral("auto");

	QString m_accent_setting = QStringLiteral("auto");

	QColor m_system_accent;

	// The active tokens: the dark or light table with the chosen accent.
	ThemeTokens m_tokens;

	std::unique_ptr<QTemporaryDir> m_asset_dir;

	QHash<QString, QIcon> m_icons;
};

} // namespace phonometrica

#endif // PHONOMETRICA_THEME_HPP
