// Phonometrica — the transcription that runs in the background, in the status bar: its progress and a Cancel button,
// then a button that shows the result, or the error, when it has ended.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
