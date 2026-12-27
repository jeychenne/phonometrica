/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: choice of a pronunciation dictionary, in the dialogs that align and phonetize transcriptions: the          *
 * dictionaries of the installed plugins by name, the files chosen with Browse, and a button that downloads the        *
 * dictionaries published for Phonometrica.                                                                            *
 *                                                                                                                     *
 **********************************************************************************************************************/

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
