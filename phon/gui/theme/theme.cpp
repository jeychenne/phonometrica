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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cstdlib>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QPalette>
#include <QScopedValueRollback>
#include <QStyleHints>
#include <QStyle>
#include <QTemporaryDir>
#include <QWidget>
#include <QLabel>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/theme_qss.hpp>
#include <phon/gui/theme/theme_style.hpp>
#include <phon/gui/theme/themed_icon.hpp>

namespace phonometrica {

namespace {

QPalette buildPalette(const ThemeTokens &t)
{
	QPalette p;
	auto set = [&p, &t](QPalette::ColorRole role, ThemeRole token) {
		p.setColor(QPalette::All, role, t[token]);
	};

	set(QPalette::Window, ThemeRole::Chrome);
	set(QPalette::WindowText, ThemeRole::Text);
	set(QPalette::Base, ThemeRole::Surface);
	set(QPalette::AlternateBase, ThemeRole::Raised);
	set(QPalette::ToolTipBase, ThemeRole::Raised2);
	set(QPalette::ToolTipText, ThemeRole::Text);
	set(QPalette::PlaceholderText, ThemeRole::Text3);
	set(QPalette::Text, ThemeRole::Text);
	set(QPalette::Button, ThemeRole::Raised);
	set(QPalette::ButtonText, ThemeRole::Text);
	set(QPalette::BrightText, ThemeRole::Text);
	set(QPalette::Light, ThemeRole::Raised2);
	set(QPalette::Midlight, ThemeRole::Border);
	set(QPalette::Mid, ThemeRole::BorderStrong);
	set(QPalette::Dark, ThemeRole::App);
	set(QPalette::Shadow, ThemeRole::App);
	set(QPalette::Highlight, ThemeRole::Accent);
	set(QPalette::HighlightedText, ThemeRole::OnAccent);
	set(QPalette::Link, ThemeRole::AccentInk);
	set(QPalette::LinkVisited, ThemeRole::AccentInk);
	set(QPalette::Accent, ThemeRole::Accent);

	const QColor &disabled = t[ThemeRole::Text3];
	p.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
	p.setColor(QPalette::Disabled, QPalette::Text, disabled);
	p.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
	p.setColor(QPalette::Disabled, QPalette::Base, t[ThemeRole::Chrome]);
	p.setColor(QPalette::Disabled, QPalette::Highlight, t[ThemeRole::Raised2]);
	p.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);

	return p;
}

// Small icons referenced by the stylesheet (combo-box arrows, close buttons, menu check marks). The stylesheet can
// only refer to files, so they are written once per theme into a temporary directory, coloured for that theme.
struct AssetIcon
{
	const char *name;
	const char *body;   // SVG content inside <svg>, using currentColor
	ThemeRole colour;
};

const AssetIcon ASSET_ICONS[] = {
	{"chevron-down", "<path d=\"M6 9l6 6 6-6\"/>", ThemeRole::Text2},
	{"chevron-up", "<path d=\"M18 15l-6-6-6 6\"/>", ThemeRole::Text2},
	{"chevron-down-disabled", "<path d=\"M6 9l6 6 6-6\"/>", ThemeRole::Text3},
	{"chevron-down-on-accent", "<path d=\"M6 9l6 6 6-6\"/>", ThemeRole::OnAccent},
	{"chevron-up-disabled", "<path d=\"M18 15l-6-6-6 6\"/>", ThemeRole::Text3},
	{"branch-closed", "<path d=\"M9 6l6 6-6 6\"/>", ThemeRole::Text3},
	{"branch-open", "<path d=\"M6 9l6 6 6-6\"/>", ThemeRole::Text3},
	{"close", "<path d=\"M18 6L6 18M6 6l12 12\"/>", ThemeRole::Text3},
	{"close-hover", "<path d=\"M18 6L6 18M6 6l12 12\"/>", ThemeRole::Text},
	{"float", "<path d=\"M8 3h13v13M3 8h13v13H3z\"/>", ThemeRole::Text3},
	{"check", "<path d=\"M20 6L9 17l-5-5\"/>", ThemeRole::Text},
	{"dot", "<circle cx=\"12\" cy=\"12\" r=\"4\" fill=\"currentColor\" stroke=\"none\"/>", ThemeRole::Text},
	{"check-on-accent", "<path d=\"M20 6L9 17l-5-5\" stroke-width=\"3.5\"/>", ThemeRole::OnAccent},
	{"check-disabled", "<path d=\"M20 6L9 17l-5-5\" stroke-width=\"3.5\"/>", ThemeRole::Text3},
	{"dash-on-accent", "<path d=\"M6 12h12\" stroke-width=\"3.5\"/>", ThemeRole::OnAccent},
	{"dot-on-accent", "<circle cx=\"12\" cy=\"12\" r=\"5\" fill=\"currentColor\" stroke=\"none\"/>", ThemeRole::OnAccent},
	{"dot-disabled", "<circle cx=\"12\" cy=\"12\" r=\"5\" fill=\"currentColor\" stroke=\"none\"/>", ThemeRole::Text3},
};

} // namespace

Theme::Theme() :
		m_tokens(lightTokens())
{

}

Theme::~Theme() = default;

Theme &Theme::instance()
{
	static Theme theme;
	return theme;
}

QColor Theme::color(ThemeRole role)
{
	return instance().tokens()[role];
}

bool Theme::isDark()
{
	return instance().m_dark;
}

QIcon Theme::icon(const QString &path)
{
	// Icons are shared by path: models that rebuild an icon for every data() call then reuse the same engine and its
	// pixmap cache instead of parsing and rendering the SVG again.
	auto &cache = instance().m_icons;
	auto it = cache.constFind(path);
	if (it != cache.constEnd())
		return it.value();

	QIcon icon(new ThemedIconEngine(path));
	cache.insert(path, icon);
	return icon;
}

QIcon Theme::icon(const QString &path, ThemeRole colour)
{
	auto &cache = instance().m_icons;
	QString key = path + QLatin1Char('#') + QString::number(static_cast<int>(colour));
	auto it = cache.constFind(key);
	if (it != cache.constEnd())
		return it.value();

	QIcon icon(new ThemedIconEngine(path, static_cast<int>(colour)));
	cache.insert(key, icon);
	return icon;
}

void Theme::setTone(QWidget *widget, TextTone tone, bool italic)
{
	if (!widget)
		return;

	const char *value = "";
	switch (tone)
	{
		case TextTone::Hint: value = "hint"; break;
		case TextTone::Success: value = "success"; break;
		case TextTone::Warning: value = "warning"; break;
		case TextTone::Error: value = "error"; break;
		case TextTone::Emphasis: value = "emphasis"; break;
		default: break;
	}

	QByteArray old_tone = widget->property("tone").toByteArray();
	bool old_italic = widget->property("italic").toBool();
	if (old_tone == value && old_italic == italic)
		return;

	widget->setProperty("tone", QByteArray(value));
	widget->setProperty("italic", italic);

	// Dynamic properties are only re-read by the stylesheet when the widget is re-polished. Before its first polish
	// (i.e. during construction) nothing more is needed.
	if (widget->testAttribute(Qt::WA_WState_Polished))
	{
		widget->style()->unpolish(widget);
		widget->style()->polish(widget);
		widget->update();
	}
}

void Theme::makeSectionLabel(QLabel *label)
{
	if (!label)
		return;
	label->setFont(SignalPainter::labelFont());
	label->setProperty("sectionLabel", true);
	// A trailing colon reads oddly in small capitals.
	QString text = label->text();
	if (text.endsWith(QLatin1Char(':')))
		label->setText(text.chopped(1));
}

const ThemeTokens &Theme::tokens() const
{
	return m_tokens;
}

ThemeTokens Theme::lightVariant() const
{
	return accented(lightTokens());
}

ThemeTokens Theme::accented(const ThemeTokens &base) const
{
	// The built-in amber, a preset, a custom colour, or the system's (macOS).
	QColor accent;
	if (m_accent_setting.startsWith(QLatin1Char('#')))
		accent = QColor(m_accent_setting);
	else if (m_accent_setting == QLatin1String("auto"))
	{
#if PHON_MACOS
		accent = m_system_accent;
#endif
	}
	else if (m_accent_setting != QLatin1String("amber"))
		accent = accentPreset(m_accent_setting);
	return accent.isValid() ? withAccent(base, accent) : base;
}

void Theme::setAccent(const QString &value)
{
	if (value == m_accent_setting)
		return;
	m_accent_setting = value;
	if (m_initialized)
		apply();
}

QString Theme::modeToString(ThemeMode mode)
{
	switch (mode)
	{
		case ThemeMode::Light: return QStringLiteral("light");
		case ThemeMode::Dark: return QStringLiteral("dark");
		default: return QStringLiteral("system");
	}
}

ThemeMode Theme::modeFromString(const QString &value)
{
	auto v = value.trimmed().toLower();
	if (v == QLatin1String("light")) return ThemeMode::Light;
	if (v == QLatin1String("dark")) return ThemeMode::Dark;
	return ThemeMode::System;
}

ThemeMode Theme::storedMode()
{
	// PHON_THEME overrides the settings, which is handy for screenshots and tests.
	if (const char *env = std::getenv("PHON_THEME"))
		return modeFromString(QString::fromLocal8Bit(env));

	try
	{
		auto value = Settings::get_string("appearance", "theme");
		return modeFromString(QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size())));
	}
	catch (...)
	{
		// The "appearance" table is created by Settings::post_initialize(), which runs after the main window
		// exists. Settings files written by earlier versions do not have it yet.
		return ThemeMode::System;
	}
}

Colormap Theme::spectrogramColormap()
{
	auto &theme = instance();
	return colormapFromSetting(theme.m_colormap_setting, theme.m_dark);
}

void Theme::setSpectrogramColormap(const QString &value)
{
	if (value == m_colormap_setting)
		return;
	m_colormap_setting = value;
	m_generation++;
	emit themeChanged();
}

void Theme::initialize(QApplication &app)
{
	if (m_initialized)
		return;
	m_initialized = true;

	// The platform's accent colour (macOS reports the one chosen in System Settings), read before the application
	// palette is replaced by the theme's.
	m_system_accent = QGuiApplication::palette().color(QPalette::Accent);
#if PHON_MACOS
	// That is the control accent (#007AFF for blue), too loud for the areas the theme paints with it.
	m_system_accent = softAccent(m_system_accent);
#endif

	loadFonts();
	app.setStyle(new PhonStyle);
	m_mode = storedMode();

	try
	{
		auto value = Settings::get_string("appearance", "accent");
		m_accent_setting = QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
	}
	catch (...)
	{
		// Older settings file: keep "auto".
	}

	try
	{
		auto value = Settings::get_string("appearance", "spectrogram_colormap");
		m_colormap_setting = QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
	}
	catch (...)
	{
		// Older settings file: keep "auto".
	}
	// PHON_ACCENT overrides the setting, like PHON_THEME (screenshots, tests).
	if (const char *env = std::getenv("PHON_ACCENT"))
		m_accent_setting = QString::fromLocal8Bit(env);

	connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
		if (!m_applying && m_mode == ThemeMode::System)
			apply();
	});

	apply();
}

void Theme::setMode(ThemeMode mode)
{
	if (mode == m_mode && m_initialized)
		return;
	m_mode = mode;
	if (m_initialized)
		apply();
}

void Theme::apply()
{
	QScopedValueRollback<bool> guard(m_applying, true);
	auto *hints = QGuiApplication::styleHints();

	// Tell Qt (and through it the platform: title bars, native dialogs) which scheme we use. In System mode,
	// clearing the override makes colorScheme() report the operating system's setting again.
	switch (m_mode)
	{
		case ThemeMode::System: hints->setColorScheme(Qt::ColorScheme::Unknown); break;
		case ThemeMode::Light: hints->setColorScheme(Qt::ColorScheme::Light); break;
		case ThemeMode::Dark: hints->setColorScheme(Qt::ColorScheme::Dark); break;
	}

	m_dark = (m_mode == ThemeMode::Dark) ||
			 (m_mode == ThemeMode::System && hints->colorScheme() == Qt::ColorScheme::Dark);

	m_tokens = accented(m_dark ? darkTokens() : lightTokens());

	const auto &t = tokens();
	m_generation++;

	QApplication::setPalette(buildPalette(t));
	auto asset_dir = writeAssets(t);
	qApp->setStyleSheet(generateStyleSheet(t, asset_dir));

	emit themeChanged();
}

void Theme::loadFonts()
{
	// Every font file bundled under :/fonts is registered. The directory may be empty, in which case the platform
	// fonts are used.
	QDir dir(QStringLiteral(":/fonts"));
	const auto files = dir.entryList({QStringLiteral("*.ttf"), QStringLiteral("*.otf")}, QDir::Files);
	for (const auto &file : files)
		QFontDatabase::addApplicationFont(dir.filePath(file));

	// Use Inter for the interface when it is available, keeping the platform's font size.
	if (QFontDatabase::hasFamily(QStringLiteral("Inter")))
	{
		QFont font = QApplication::font();
		font.setFamilies({QStringLiteral("Inter")});
		QApplication::setFont(font);
	}
}

QString Theme::writeAssets(const ThemeTokens &t)
{
	if (!m_asset_dir)
	{
		m_asset_dir = std::make_unique<QTemporaryDir>();
		if (!m_asset_dir->isValid())
			return {};
	}

	QDir dir(m_asset_dir->path());
	QString sub = QString::fromLatin1(t.name);
	dir.mkpath(sub);
	dir.cd(sub);

	for (const auto &icon : ASSET_ICONS)
	{
		QString path = dir.filePath(QString::fromLatin1(icon.name) + QStringLiteral(".svg"));
		if (QFile::exists(path))
			continue;

		QString svg = QStringLiteral(
				"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\" "
				"fill=\"none\" stroke=\"%1\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"
				"%2</svg>").arg(t[icon.colour].name(), QString::fromLatin1(icon.body));
		svg.replace(QStringLiteral("currentColor"), t[icon.colour].name());

		QFile file(path);
		if (file.open(QIODevice::WriteOnly))
			file.write(svg.toUtf8());
	}

	return QDir::fromNativeSeparators(dir.absolutePath());
}

} // namespace phonometrica
