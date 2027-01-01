// Phonometrica — generates the application stylesheet from the colour tokens.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// This is the only stylesheet the application should use; widgets that need a variant set an object name or a dynamic
// property that it styles.

#ifndef PHONOMETRICA_THEME_QSS_HPP
#define PHONOMETRICA_THEME_QSS_HPP

#include <QString>
#include <phon/gui/theme/theme_tokens.hpp>

namespace phonometrica {

// `asset_dir` is the directory holding the theme's small stylesheet icons (arrows, check marks, close buttons).
QString generateStyleSheet(const ThemeTokens &tokens, const QString &asset_dir);

} // namespace phonometrica

#endif // PHONOMETRICA_THEME_QSS_HPP
