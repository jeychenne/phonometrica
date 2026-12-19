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
 * Created: 19/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: the transcription that runs in the background, in the status bar: its progress and a Cancel button, then a *
 * button that shows the result, or the error, when it has ended.                                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TRANSCRIPTION_STATUS_HPP
#define PHONOMETRICA_TRANSCRIPTION_STATUS_HPP

#include <QWidget>

class QLabel;
class QProgressBar;
class QToolButton;

namespace phonometrica {

class TranscriptionStatus final : public QWidget
{
	Q_OBJECT

public:

	enum class State
	{
		Idle,        // hidden
		Running,
		Cancelling,  // cancelled, but not stopped yet
		Done,
		Failed
	};

	explicit TranscriptionStatus(QWidget *parent = nullptr);

	State state() const { return m_state; }

	void showRunning(const QString &sound);
	void setProgress(int percent);
	void showCancelling();
	// `details` is shown as a tooltip. With `little_speech`, the text says that little speech was found.
	void showDone(const QString &sound, const QString &details, bool little_speech);
	void showFailed(const QString &sound);

	// Hide it: there is nothing more to tell.
	void dismiss();

signals:

	void cancelRequested();

	// The button of a transcription that has ended: show its annotation, or its error.
	void detailsRequested();

private:

	void setText(const QString &text);
	void setState(State state);
	// An icon button that cancels, or a text button that shows the result.
	void setCancelButton();
	void setTextButton(const QString &text);

	State m_state = State::Idle;
	QLabel *m_label;
	QProgressBar *m_bar;
	QToolButton *m_button;
	QToolButton *m_close_button;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TRANSCRIPTION_STATUS_HPP
