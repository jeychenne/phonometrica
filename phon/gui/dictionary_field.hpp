// Phonometrica — choice of a pronunciation dictionary, in the dialogs that align and phonetize transcriptions: the
// dictionaries of the installed plugins by name, the files chosen with Browse, and a button that downloads the
// dictionaries published for Phonometrica.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_DICTIONARY_FIELD_HPP
#define PHONOMETRICA_DICTIONARY_FIELD_HPP

#include <vector>
#include <QWidget>
#include <phon/application/plugin_resources.hpp>

class QComboBox;
class QLabel;

namespace phonometrica {

class DictionaryField final : public QWidget
{
	Q_OBJECT

public:

	// `path` is the dictionary to select (empty: none).
	DictionaryField(const QString &path, QWidget *parent = nullptr);

	// The file of the chosen dictionary, or an empty string.
	QString path() const;

	// The path to remember: the same or, if no dictionary is chosen because the previous one belongs to a disabled plugin,
	// that of the latter, so that it is selected again once the plugin is enabled.
	QString rememberedPath() const;

	// espeak-ng language of the chosen dictionary, or an empty string if it is unknown.
	QString language() const;

	// Remember the chosen file, if it does not belong to a plugin, so that it stays in the list.
	void saveSettings() const;

signals:

	// The user chose another dictionary.
	void changed();

private:

	// List the dictionaries again and select `path`.
	void fill(const QString &path);

	const InstalledDictionary *current() const;

	void updateHint();
	void browse();
	void download();
	void showDetails();

	std::vector<InstalledDictionary> m_installed;
	std::vector<InstalledDictionary> m_disabled;
	const InstalledDictionary *m_unavailable = nullptr;   // in m_disabled: the one that fill() did not select
	QComboBox *m_combo;   // item data: the path of the file
	QLabel *m_hint;       // where the dictionary comes from, or where to find one
};

} // namespace phonometrica

#endif // PHONOMETRICA_DICTIONARY_FIELD_HPP
