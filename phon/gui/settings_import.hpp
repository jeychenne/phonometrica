/***********************************************************************************************************************
 *                                                                                                                    *
 * Copyright (C) 2026 Julien Eychenne                                                                                 *
 *                                                                                                                    *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public  *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any     *
 * later version.                                                                                                     *
 *                                                                                                                    *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more       *
 * details.                                                                                                           *
 *                                                                                                                    *
 * You should have received a copy of the GNU General Public License along with this program. If not, see             *
 * <http://www.gnu.org/licenses/>.                                                                                    *
 *                                                                                                                    *
 * Created: 25/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: before version 1.0, the choices of the dialogs and the layout of the main window were stored apart from    *
 * the other settings, with QSettings (a file in ~/.config/Phonometrica on Linux, the registry on Windows, a property  *
 * list on macOS). They are copied once to the settings of the application. The old values are left in place, so that  *
 * an earlier version can still be used.                                                                               *
 *                                                                                                                     *
 **********************************************************************************************************************/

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
