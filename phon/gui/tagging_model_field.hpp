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
 * Purpose: choice of a part-of-speech tagging model, in the dialog that tags transcriptions: the models of the        *
 * installed plugins by name, the files chosen with Browse, and a button that downloads the models published for       *
 * Phonometrica. The file of a model is not in the plugin: it is downloaded separately, into the folder of the models. *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_TAGGING_MODEL_FIELD_HPP
#define PHONOMETRICA_TAGGING_MODEL_FIELD_HPP

#include <vector>
#include <QWidget>
#include <phon/application/plugin_resources.hpp>

class QComboBox;
class QLabel;

namespace phonometrica {

class TaggingModelField final : public QWidget
{
	Q_OBJECT

public:

	// Selects the model used last, or else the first one that is installed.
	explicit TaggingModelField(QWidget *parent = nullptr);

	// The file of the chosen model, or an empty string. It may not exist: see ensureFile().
	QString path() const;

	// Download the file of the chosen model if it comes from a plugin and is not there yet. Returns false if the model
	// cannot be used (the user has seen the reason, or has cancelled the download).
	bool ensureFile();

	// Remember the chosen model.
	void saveSettings() const;

private:

	// List the models again and select the one at `path`.
	void fill(const QString &path);

	const InstalledModel *current() const;

	void updateHint();
	void browse();
	void download();
	bool downloadFile(const InstalledModel &model);

	std::vector<InstalledModel> m_installed;
	std::vector<InstalledModel> m_disabled;           // of the plugins that are disabled
	const InstalledModel *m_unavailable = nullptr;    // in m_disabled: the one that fill() did not select
	QComboBox *m_combo;   // item data: the path of the file
	QLabel *m_hint;       // where the model comes from, and whether its file is there
};

} // namespace phonometrica

#endif // PHONOMETRICA_TAGGING_MODEL_FIELD_HPP
