// Phonometrica — dialog for the Speech > Find silences... action: sound, layer name, and the shared pause detection
// settings (PauseDetectionWidget).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
