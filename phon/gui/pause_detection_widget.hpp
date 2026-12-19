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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Pause detection settings shared by the "Find silences" and "Transcribe" dialogs: detection method (Silero  *
 * or intensity threshold), the parameters of each method, and the labels for speech and silence intervals. Settings   *
 * are stored once (QSettings group "pause_detection"), so a choice made in one dialog carries over to the other.      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_PAUSE_DETECTION_WIDGET_HPP
#define PHONOMETRICA_PAUSE_DETECTION_WIDGET_HPP

#include <QWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QStackedWidget>
#include <QLabel>
#include <phon/application/speech_detector.hpp>

namespace phonometrica {

class PauseDetectionWidget final : public QWidget
{
	Q_OBJECT

public:

	explicit PauseDetectionWidget(QWidget *parent);

	// The configured options, including the path of the bundled VAD model for Silero.
	SpeechDetector::Options options() const;

	// Persist the current settings.
	void save() const;

	// Check that the settings can be used (e.g. the Silero model can be found). Shows a
	// message box and returns false otherwise.
	bool validate(QWidget *parent) const;

	// Path to the Silero VAD model shipped with Phonometrica, or an empty string if it
	// cannot be found. Searched in the same places as the bundled documentation.
	static QString findVadModel();

	// The warning of warnIfLittleSpeech(), or an empty string if there is nothing to warn about.
	static QString littleSpeechWarning(SpeechDetector::Method method, double speech_duration, double duration);

	// If `regions` cover little of a sound of `duration` seconds, warn the user (Silero only:
	// it can miss most of the speech in heavily processed recordings).
	static void warnIfLittleSpeech(QWidget *parent, const QString &title, SpeechDetector::Method method,
	                               double speech_duration, double duration);

private:

	SpeechDetector::Method method() const;

	QComboBox *m_method_combo;
	QStackedWidget *m_stack;

	// Silero
	QDoubleSpinBox *m_vad_threshold_spin;
	QSpinBox *m_vad_min_speech_spin;
	QSpinBox *m_vad_min_silence_spin;
	QSpinBox *m_vad_padding_spin;

	// Intensity
	QDoubleSpinBox *m_silence_threshold_spin;
	QDoubleSpinBox *m_min_silence_spin;
	QDoubleSpinBox *m_min_speech_spin;
	QDoubleSpinBox *m_padding_spin;

	// Labels
	QLineEdit *m_speech_label_edit;
	QLineEdit *m_silence_label_edit;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PAUSE_DETECTION_WIDGET_HPP
