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
 * Purpose: the choices that the dialogs remember (last model, layer names...), stored in the settings of the          *
 * application (phon.settings). A key is "category/name", e.g. "align/model_path". They are saved to the settings file *
 * when the object is destroyed, so that they survive a crash. Code without Qt reads them with Settings::value_or().   *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_DIALOG_SETTINGS_HPP
#define PHONOMETRICA_DIALOG_SETTINGS_HPP

#include <QString>
#include <QVariant>

namespace phonometrica {

class DialogSettings final
{
public:

	DialogSettings() = default;
	DialogSettings(const DialogSettings &) = delete;
	DialogSettings &operator=(const DialogSettings &) = delete;
	~DialogSettings();

	// The value of a key, or `fallback` if it was never set. Values are booleans, numbers, strings or lists of strings.
	QVariant value(const QString &key, const QVariant &fallback = QVariant()) const;

	bool contains(const QString &key) const;

	void setValue(const QString &key, const QVariant &value);

	void remove(const QString &key);

private:

	bool m_modified = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_DIALOG_SETTINGS_HPP
