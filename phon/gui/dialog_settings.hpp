// Phonometrica — the choices that the dialogs remember (last model, layer names...), stored in the settings of the
// application (phon.settings).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A key is "category/name", e.g. "align/model_path". They are saved to the settings file when the object is destroyed,
// so that they survive a crash. Code without Qt reads them with Settings::value_or().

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
