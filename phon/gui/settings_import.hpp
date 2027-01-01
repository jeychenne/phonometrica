// Phonometrica — import of the settings that earlier versions stored with QSettings.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Before version 1.0, the choices of the dialogs and the layout of the main window were stored apart from the other
// settings, with QSettings (a file in ~/.config/Phonometrica on Linux, the registry on Windows, a property list on
// macOS). They are copied once to the settings of the application. The old values are left in place, so that an earlier
// version can still be used.

#ifndef PHONOMETRICA_SETTINGS_IMPORT_HPP
#define PHONOMETRICA_SETTINGS_IMPORT_HPP

class QSettings;

namespace phonometrica {

// Import the values of an earlier version, unless it was already done. Call it after Settings::read().
void import_old_settings();

// The same from the given source (for the tests).
void import_old_settings(QSettings &source);

} // namespace phonometrica

#endif // PHONOMETRICA_SETTINGS_IMPORT_HPP
