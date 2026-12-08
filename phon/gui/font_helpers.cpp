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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QApplication>
#include <QFontDatabase>
#include <QStringList>
#include <phon/application/settings.hpp>
#include <phon/gui/font_helpers.hpp>

namespace phonometrica {

// Return a monospace QFont that exists on the current platform.
// Tries the user's saved preference first, then the bundled JetBrains Mono NL, then platform defaults.
QFont defaultMonoFont(int pointSize)
{
#if defined(Q_OS_MACOS)
    const int platformSize = 13;
    const QStringList candidates = { "JetBrains Mono NL", "Menlo", "Monaco", "Courier New" };
#elif defined(Q_OS_WIN)
    const int platformSize = 10;
    const QStringList candidates = { "JetBrains Mono NL", "Consolas", "Courier New" };
#else
    const int platformSize = 12;
    const QStringList candidates = { "JetBrains Mono NL", "Monospace", "DejaVu Sans Mono",
                                     "Liberation Mono", "Courier New" };
#endif

    if (pointSize <= 0)
        pointSize = platformSize;

    // Try the user's saved preference.
    try {
        auto name = Settings::get_string("font", "name");
        auto savedFamily = QString::fromUtf8(name.data(), (int) name.size());
        if (QFontDatabase::hasFamily(savedFamily))
        {
            auto size = (int) Settings::get_number("font", "size");
            if (size > 0 && pointSize == platformSize)
                pointSize = size;
            return QFont(savedFamily, pointSize);
        }
    } catch (...) {
        // No saved preference or bad value — fall through.
    }

    // Try platform defaults.
    for (const auto &family : candidates)
    {
        if (QFontDatabase::hasFamily(family))
            return QFont(family, pointSize);
    }

    // Ultimate fallback: let Qt pick any monospace font.
    QFont f;
    f.setStyleHint(QFont::Monospace);
    f.setFamily(QStringLiteral("monospace"));
    f.setPointSize(pointSize);
    return f;
}

// Try a specific family first (e.g. from a combo box selection),
// fall back to the platform default.
QFont monoFont(const QString &preferredFamily, int pointSize)
{
    if (!preferredFamily.isEmpty() && QFontDatabase::hasFamily(preferredFamily))
    {
        if (pointSize <= 0)
            pointSize = defaultMonoFont().pointSize();
        return QFont(preferredFamily, pointSize);
    }
    return defaultMonoFont(pointSize);
}

QFont ipaFont(qreal pointSize)
{
	static const QStringList families = [] {
		const QStringList candidates = {
			// SIL fonts, designed for phonetic transcription. Recent versions of Charis
			// and Gentium dropped the "SIL"/"Plus" suffix from the family name.
			QStringLiteral("Charis SIL"), QStringLiteral("Charis"),
			QStringLiteral("Doulos SIL"),
			QStringLiteral("Gentium Plus"), QStringLiteral("Gentium Book Plus"), QStringLiteral("Gentium"),
			QStringLiteral("Andika"),
			// Good general-purpose Unicode fonts with IPA coverage.
			QStringLiteral("Noto Sans"), QStringLiteral("Noto Serif"),
#if defined(Q_OS_MACOS)
			QStringLiteral("Lucida Grande"), QStringLiteral("Arial Unicode MS"),
#elif defined(Q_OS_WIN)
			QStringLiteral("Segoe UI"), QStringLiteral("Cambria"), QStringLiteral("Arial Unicode MS"),
#else
			QStringLiteral("DejaVu Sans"), QStringLiteral("FreeSerif"),
#endif
		};
		QStringList result;
		for (const auto &family : candidates)
		{
			if (QFontDatabase::hasFamily(family))
				result.append(family);
		}
		return result;
	}();

	QFont font = QApplication::font();
	if (!families.isEmpty())
		font.setFamilies(families);
	if (pointSize > 0)
		font.setPointSizeF(pointSize);

	return font;
}

QFont ipaMonoFont(qreal pointSize)
{
	static const QStringList families = [] {
		// Noto Sans Mono is bundled (fonts/), so it is always there; the others only stand in for it if it could not be
		// registered. All but the last one have the whole of IPA Extensions; most of them have the spacing modifiers
		// and the combining diacritics too.
		const QStringList candidates = {
			QStringLiteral("Noto Sans Mono"),
#if defined(Q_OS_MACOS)
			QStringLiteral("Menlo"),
#elif defined(Q_OS_WIN)
			QStringLiteral("Consolas"), QStringLiteral("Courier New"),
#endif
			QStringLiteral("DejaVu Sans Mono"), QStringLiteral("Liberation Mono"), QStringLiteral("Cousine"),
			QStringLiteral("FreeMono"),
			QStringLiteral("JetBrains Mono NL"),
		};
		QStringList result;
		for (const auto &family : candidates)
		{
			if (QFontDatabase::hasFamily(family))
				result.append(family);
		}
		return result;
	}();

	QFont font = QApplication::font();
	QStringList chain = families;
	chain << ipaFont().families();
	font.setFamilies(chain);
	font.setStyleHint(QFont::Monospace);
	if (pointSize > 0)
		font.setPointSizeF(pointSize);
	return font;
}

QFont defaultCodeFont()
{
	static const QString family = QStringLiteral("JetBrains Mono NL");
	QFont font = QFontDatabase::hasFamily(family) ? QFont(family) : defaultMonoFont();
	font.setStyleHint(QFont::Monospace);
	QFont ui = QApplication::font();
	if (ui.pointSizeF() > 0)
		font.setPointSizeF(ui.pointSizeF());
	else
		font.setPixelSize(ui.pixelSize());
	return font;
}

QFont codeFont()
{
	QFont font = defaultCodeFont();
	try
	{
		auto name = Settings::get_string("code_font", "name");
		auto family = QString::fromUtf8(name.data(), (int) name.size());
		if (QFontDatabase::hasFamily(family))
			font.setFamily(family);
		auto size = Settings::get_number("code_font", "size");
		if (size > 0)
			font.setPointSizeF(size);
	}
	catch (...)
	{
		// No preference: the default.
	}
	return font;
}

} // namespace phonometrica
