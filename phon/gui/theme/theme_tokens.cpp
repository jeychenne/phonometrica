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

#include <algorithm>
#include <cmath>
#include <QString>
#include <phon/gui/theme/theme_tokens.hpp>

namespace phonometrica {

namespace {

QColor rgba(int r, int g, int b, double a)
{
	QColor c(r, g, b);
	c.setAlphaF(static_cast<float>(a));
	return c;
}

ThemeTokens makeDark()
{
	ThemeTokens t{"dark", true, {}};
	auto set = [&t](ThemeRole r, const QColor &c) { t.colors[static_cast<std::size_t>(r)] = c; };

	set(ThemeRole::App, QColor("#0B0D10"));
	set(ThemeRole::Chrome, QColor("#14171B"));
	set(ThemeRole::Surface, QColor("#101216"));
	set(ThemeRole::Lane, QColor("#0C0E12"));
	set(ThemeRole::Raised, QColor("#1C2026"));
	set(ThemeRole::Raised2, QColor("#2A3039"));
	set(ThemeRole::Border, QColor("#22262D"));
	set(ThemeRole::BorderStrong, QColor("#323943"));

	set(ThemeRole::Text, QColor("#E7EAEE"));
	set(ThemeRole::Text2, QColor("#A9B1BC"));
	set(ThemeRole::Text3, QColor("#858E9A"));

	set(ThemeRole::Accent, QColor("#FFB547"));
	set(ThemeRole::OnAccent, QColor("#1A1206"));
	set(ThemeRole::AccentInk, QColor("#FFC066"));
	set(ThemeRole::AccentSoft, rgba(255, 181, 71, 0.16));
	set(ThemeRole::AccentLine, rgba(255, 181, 71, 0.90));
	set(ThemeRole::SelectionFill, rgba(255, 181, 71, 0.09));

	set(ThemeRole::Emphasis, QColor("#F070B8"));

	set(ThemeRole::Grid, rgba(255, 255, 255, 0.06));
	set(ThemeRole::Boundary, rgba(255, 255, 255, 0.08));
	set(ThemeRole::Playhead, QColor("#F4F6F8"));
	set(ThemeRole::Wave, QColor("#A9B4C2"));
	set(ThemeRole::Overview, QColor("#5B6676"));
	set(ThemeRole::Pitch, QColor("#5AB0FF"));
	set(ThemeRole::OnPitch, QColor("#06192B"));
	set(ThemeRole::Formant, QColor("#FF5252"));    // red: F1, F3, F5
	set(ThemeRole::FormantAlt, QColor("#FFA040")); // orange: F2, F4
	set(ThemeRole::Intensity, QColor("#5FD38D"));

	set(ThemeRole::Ok, QColor("#4ADE80"));
	set(ThemeRole::Warning, QColor("#FACC15"));
	set(ThemeRole::Error, QColor("#F87171"));

	set(ThemeRole::Anchor, QColor("#5AB0FF"));
	set(ThemeRole::HudBackground, rgba(12, 14, 18, 0.80));
	set(ThemeRole::Clip, QColor("#1B1F25"));
	set(ThemeRole::ClipBorder, QColor("#2C323B"));

	set(ThemeRole::SyntaxKeyword, QColor("#FF8FB8"));
	set(ThemeRole::SyntaxType, QColor("#C3A6FF"));
	set(ThemeRole::SyntaxString, QColor("#9FD68E"));
	set(ThemeRole::SyntaxNumber, QColor("#7CC4FF"));
	set(ThemeRole::SyntaxSpecialNumber, QColor("#FFB45C"));
	set(ThemeRole::SyntaxComment, QColor("#858E9A"));

	return t;
}

ThemeTokens makeLight()
{
	ThemeTokens t{"light", false, {}};
	auto set = [&t](ThemeRole r, const QColor &c) { t.colors[static_cast<std::size_t>(r)] = c; };

	set(ThemeRole::App, QColor("#E7EAEE"));
	set(ThemeRole::Chrome, QColor("#F7F8FA"));
	set(ThemeRole::Surface, QColor("#FFFFFF"));
	set(ThemeRole::Lane, QColor("#FFFFFF"));
	set(ThemeRole::Raised, QColor("#EFF1F4"));
	set(ThemeRole::Raised2, QColor("#DDE2E8"));
	set(ThemeRole::Border, QColor("#E0E3E8"));
	set(ThemeRole::BorderStrong, QColor("#C6CCD4"));

	set(ThemeRole::Text, QColor("#14171C"));
	set(ThemeRole::Text2, QColor("#4B5462"));
	set(ThemeRole::Text3, QColor("#636D7A"));

	set(ThemeRole::Accent, QColor("#F59E0B"));
	set(ThemeRole::OnAccent, QColor("#1A1206"));
	set(ThemeRole::AccentInk, QColor("#9A5A00"));
	set(ThemeRole::AccentSoft, rgba(245, 158, 11, 0.16));
	set(ThemeRole::AccentLine, QColor("#E08E0B"));
	set(ThemeRole::SelectionFill, rgba(245, 158, 11, 0.10));

	set(ThemeRole::Emphasis, QColor("#A8327A"));

	set(ThemeRole::Grid, rgba(20, 23, 28, 0.07));
	set(ThemeRole::Boundary, rgba(20, 23, 28, 0.08));
	set(ThemeRole::Playhead, QColor("#14171C"));
	set(ThemeRole::Wave, QColor("#3B4350"));
	set(ThemeRole::Overview, QColor("#A3ABB7"));
	set(ThemeRole::Pitch, QColor("#1F6FD1"));
	set(ThemeRole::OnPitch, QColor("#FFFFFF"));
	set(ThemeRole::Formant, QColor("#D32F2F"));    // red: F1, F3, F5
	set(ThemeRole::FormantAlt, QColor("#EF7A00")); // orange: F2, F4
	set(ThemeRole::Intensity, QColor("#1E8449"));

	set(ThemeRole::Ok, QColor("#15803D"));  // dark enough for success text on white
	set(ThemeRole::Warning, QColor("#A16207"));
	set(ThemeRole::Error, QColor("#DC2626"));

	set(ThemeRole::Anchor, QColor("#1F6FD1"));
	set(ThemeRole::HudBackground, rgba(255, 255, 255, 0.88));
	set(ThemeRole::Clip, QColor("#F2F4F7"));
	set(ThemeRole::ClipBorder, QColor("#D6DBE1"));

	set(ThemeRole::SyntaxKeyword, QColor("#A3175C"));
	set(ThemeRole::SyntaxType, QColor("#5A2D9E"));
	set(ThemeRole::SyntaxString, QColor("#2D7A32"));
	set(ThemeRole::SyntaxNumber, QColor("#1D5FA6"));
	set(ThemeRole::SyntaxSpecialNumber, QColor("#944600"));
	set(ThemeRole::SyntaxComment, QColor("#636D7A"));

	return t;
}

} // namespace

const ThemeTokens &darkTokens()
{
	static const ThemeTokens tokens = makeDark();
	return tokens;
}

const ThemeTokens &lightTokens()
{
	static const ThemeTokens tokens = makeLight();
	return tokens;
}

namespace {

double luminance(const QColor &c)
{
	auto channel = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
	return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}

double contrast(const QColor &a, const QColor &b)
{
	double la = luminance(a), lb = luminance(b);
	return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// `c` with its HSL lightness set to `l` (hue and saturation kept; greys stay grey).
QColor withLightness(const QColor &c, double l)
{
	QColor hsl = c.toHsl();
	double h = std::max(0.0, double(hsl.hslHueF()));
	return QColor::fromHslF(float(h), hsl.hslSaturationF(), float(std::clamp(l, 0.0, 1.0)));
}

QColor withAlpha(QColor c, double a)
{
	c.setAlphaF(float(a));
	return c;
}

} // namespace

ThemeTokens withAccent(const ThemeTokens &base, const QColor &accent)
{
	ThemeTokens t = base;
	auto set = [&t](ThemeRole r, const QColor &c) { t.colors[static_cast<std::size_t>(r)] = c; };
	const QColor dark_text("#1A1206"), white("#FFFFFF");
	const double l = accent.toHsl().lightnessF();

	if (base.dark)
	{
		// Bright enough to stand out on the dark surfaces.
		QColor a = withLightness(accent, std::clamp(l, 0.60, 0.70));
		QColor ink = withLightness(a, std::min(0.85, a.toHsl().lightnessF() + 0.08));
		set(ThemeRole::Accent, a);
		set(ThemeRole::AccentInk, ink);
		set(ThemeRole::OnAccent, contrast(dark_text, a) >= contrast(white, a) ? dark_text : white);
		set(ThemeRole::AccentSoft, withAlpha(a, 0.16));
		set(ThemeRole::AccentLine, withAlpha(a, 0.90));
		set(ThemeRole::SelectionFill, withAlpha(a, 0.09));
	}
	else
	{
		QColor a = withLightness(accent, std::clamp(l, 0.42, 0.55));
		// Accent text must stay readable on white and on the chrome grey: darken until it is.
		QColor ink = withLightness(a, 0.40);
		for (double li = 0.40; li > 0.1 && (contrast(ink, white) < 4.6 || contrast(ink, base[ThemeRole::Chrome]) < 4.6);
		     li -= 0.02)
			ink = withLightness(a, li);
		set(ThemeRole::Accent, a);
		set(ThemeRole::AccentInk, ink);
		set(ThemeRole::OnAccent, contrast(white, a) >= 4.5 ? white : dark_text);
		set(ThemeRole::AccentSoft, withAlpha(a, 0.16));
		set(ThemeRole::AccentLine, withLightness(a, std::max(0.0, a.toHsl().lightnessF() - 0.04)));
		set(ThemeRole::SelectionFill, withAlpha(a, 0.10));
	}
	return t;
}

QColor softAccent(const QColor &accent)
{
	if (!accent.isValid())
		return accent;

	QColor hsl = accent.toHsl();
	const int hue = hsl.hslHue();
	if (hue < 0 || hsl.hslSaturationF() < 0.05f)
		return accent;
	if (hue >= 205 && hue <= 215 && hsl.hslSaturationF() > 0.9f)
		return accentPreset(QStringLiteral("blue"));

	// #007AFF -> #347AE1 is a saturation of 1.0 -> 0.74 and a lightness of 0.50 -> 0.54.
	return QColor::fromHslF(hsl.hslHueF(), std::min(hsl.hslSaturationF(), 0.74f),
	                        std::max(hsl.lightnessF(), 0.54f));
}

QColor accentPreset(const QString &name)
{
	// Blue is the selected row of System Settings' sidebar as drawn on screen, softer than macOS's control accent.
	if (name == QLatin1String("blue")) return QColor("#347AE1");
	if (name == QLatin1String("teal")) return QColor("#14B8A6");
	if (name == QLatin1String("violet")) return QColor("#8B5CF6");
	if (name == QLatin1String("rose")) return QColor("#F43F5E");
	if (name == QLatin1String("amber")) return QColor("#F59E0B");
	return {};
}

const char *themeRoleName(ThemeRole role)
{
	static const char *names[THEME_ROLE_COUNT] = {
		"App", "Chrome", "Surface", "Lane", "Raised", "Raised2", "Border", "BorderStrong",
		"Text", "Text2", "Text3",
		"Accent", "OnAccent", "AccentInk", "AccentSoft", "AccentLine", "SelectionFill",
		"Emphasis",
		"Grid", "Boundary", "Playhead", "Wave", "Overview", "Pitch", "OnPitch", "Formant", "FormantAlt",
		"Intensity",
		"Ok", "Warning", "Error",
		"Anchor", "HudBackground", "Clip", "ClipBorder",
		"SyntaxKeyword", "SyntaxType", "SyntaxString", "SyntaxNumber", "SyntaxSpecialNumber", "SyntaxComment"
	};
	static_assert(sizeof(names) / sizeof(names[0]) == THEME_ROLE_COUNT, "every ThemeRole needs a name");
	return names[static_cast<int>(role)];
}

QString cssColor(const QColor &color)
{
	if (color.alpha() == 255)
		return color.name(QColor::HexRgb);

	return QStringLiteral("rgba(%1, %2, %3, %4)")
			.arg(color.red()).arg(color.green()).arg(color.blue())
			.arg(QString::number(color.alphaF(), 'f', 3));
}

} // namespace phonometrica
