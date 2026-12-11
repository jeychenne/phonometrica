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
 * Created: 19/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Dialog for the Speech > Find silences... action: sound, layer name, and the shared pause detection         *
 * settings (PauseDetectionWidget).                                                                                    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FIND_SILENCES_DIALOG_HPP
#define PHONOMETRICA_FIND_SILENCES_DIALOG_HPP

#include <QDialog>
#include <QComboBox>
#include <QLineEdit>
#include <phon/application/sound.hpp>
#include <phon/application/speech_detector.hpp>
#include <phon/gui/pause_detection_widget.hpp>

namespace phonometrica {

class FindSilencesDialog final : public QDialog
{
	Q_OBJECT

public:

	explicit FindSilencesDialog(QWidget *parent);

	// Select `sound` in the list of the project's sounds.
	void setSound(const Handle<Sound> &sound);

	// The sound selected by the user (valid after exec() returns Accepted).
	Handle<Sound> sound() const;

	// The configured detection options, including labels (valid after exec() returns Accepted).
	SpeechDetector::Options options() const;

	// The name to give the new annotation layer.
	QString layerName() const;

	// Text file whose lines should fill the speech intervals, or an empty string.
	QString fillTextFile() const;

private:

	// Populated from the current project; index maps into m_sounds.
	QComboBox *m_sound_combo;

	QLineEdit *m_layer_edit;
	QLineEdit *m_fill_edit;
	PauseDetectionWidget *m_detection;

	Array<Handle<Sound>> m_sounds;
};

} // namespace phonometrica

#endif // PHONOMETRICA_FIND_SILENCES_DIALOG_HPP
