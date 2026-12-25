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
 * Created: 17/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Dialog to configure a whisper.cpp transcription run: sound file, model file, language, translate flag and  *
 * layer label. Model path and language are remembered across sessions.                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TRANSCRIBE_DIALOG_HPP
#define PHONOMETRICA_TRANSCRIBE_DIALOG_HPP

#include <QDialog>
#include <QComboBox>
#include <QLineEdit>
#include <QCheckBox>
#include <QPushButton>
#include <QGroupBox>
#include <QToolButton>
#include <QSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <phon/application/sound.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/gui/pause_detection_widget.hpp>

namespace phonometrica { struct DownloadableModel; }

namespace phonometrica {

class TranscribeDialog final : public QDialog
{
	Q_OBJECT

public:

	explicit TranscribeDialog(QWidget *parent);

	// Select `sound` in the list of the project's sounds.
	void setSound(const Handle<Sound> &sound);

	// The sound selected by the user (valid after exec() returns Accepted).
	Handle<Sound> sound() const;

	// The configured transcriber options (valid after exec() returns Accepted).
	Transcriber::Options options() const;

	// The speaker embedding model offered by the speaker model's Download... button.
	static DownloadableModel speakerModel();

private slots:

	void onBrowseModel();

private:

	void onDownloadModel(const DownloadableModel &model);
	void onDownloadSpeakerModel();

	// Enable or lock the controls that depend on the number of speakers, and update the speaker model status and the
	// hint with the names of the layers.
	void updateSpeakers();

	// Names of the speakers' layers for the current layer name and number of speakers.
	QStringList speakerLayerNames() const;

	// Populated from the current project; index maps into m_sounds.
	QComboBox *m_sound_combo;

	QLineEdit *m_model_edit;
	QPushButton *m_browse_button;
	QComboBox *m_language_combo;
	QCheckBox *m_hesitations_check;
	QLineEdit *m_layer_edit;
	QFormLayout *m_form = nullptr;

	// Speakers.
	QSpinBox *m_speakers_spin;
	QLabel *m_speaker_hint;           // names of the layers, under the layer name
	QWidget *m_speaker_model_row;
	QLabel *m_speaker_model_status;
	QPushButton *m_speaker_download_button = nullptr;
	// The user's own choices for "Detect pauses" and "Split transcription at pauses", which several speakers force on.
	bool m_detect_pauses_before = false;
	bool m_split_before = true;

	// Pause detection.
	QGroupBox *m_pauses_group;
	QLabel *m_pauses_forced_hint;     // why the options are locked on, with several speakers
	QCheckBox *m_split_at_pauses_check;
	QCheckBox *m_pause_layer_check;
	QLineEdit *m_pause_layer_edit;
	PauseDetectionWidget *m_detection;

	void saveSettings() const;

	// A "?" button opening the given section of the documentation.
	QToolButton *makeHelpButton(const QString &tooltip, const QString &page);

	Array<Handle<Sound>> m_sounds;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TRANSCRIBE_DIALOG_HPP
