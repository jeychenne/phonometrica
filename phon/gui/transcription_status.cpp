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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QToolButton>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/transcription_status.hpp>

namespace phonometrica {

// Longer texts (file names) are cut in the middle.
static constexpr int MAX_TEXT_WIDTH = 280;

TranscriptionStatus::TranscriptionStatus(QWidget *parent) :
	QWidget(parent)
{
	// As wide as its contents: the status bar would otherwise spread them over the space left by the messages.
	setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);

	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 8, 0);
	layout->setSpacing(6);

	m_label = new QLabel(this);
	layout->addWidget(m_label);

	m_bar = new QProgressBar(this);
	m_bar->setObjectName(QStringLiteral("transcriptionProgress"));
	m_bar->setRange(0, 100);
	m_bar->setFixedWidth(120);
	m_bar->setMaximumHeight(16);
	m_bar->setTextVisible(false);
	layout->addWidget(m_bar);

	m_button = new QToolButton(this);
	m_button->setObjectName(QStringLiteral("transcriptionButton"));
	m_button->setAutoRaise(true);
	m_button->setFocusPolicy(Qt::NoFocus);
	layout->addWidget(m_button);
	connect(m_button, &QToolButton::clicked, this, [this]() {
		if (m_state == State::Running)
			emit cancelRequested();
		else
			emit detailsRequested();
	});

	m_close_button = new QToolButton(this);
	m_close_button->setAutoRaise(true);
	m_close_button->setFocusPolicy(Qt::NoFocus);
	m_close_button->setIcon(Theme::icon(QStringLiteral(":/icons/x.svg")));
	m_close_button->setToolTip(tr("Dismiss"));
	layout->addWidget(m_close_button);
	connect(m_close_button, &QToolButton::clicked, this, &TranscriptionStatus::dismiss);

	setState(State::Idle);
}

void TranscriptionStatus::setText(const QString &text)
{
	m_label->setText(m_label->fontMetrics().elidedText(text, Qt::ElideMiddle, MAX_TEXT_WIDTH));
}

void TranscriptionStatus::setState(State state)
{
	m_state = state;
	const bool active = state == State::Running || state == State::Cancelling;
	m_bar->setVisible(active);
	m_button->setEnabled(state != State::Cancelling);
	m_close_button->setVisible(!active);
	setVisible(state != State::Idle);
}

void TranscriptionStatus::setCancelButton()
{
	// Not the plain cross of the Dismiss button, which only hides the message.
	m_button->setIcon(Theme::icon(QStringLiteral(":/icons/circle-x.svg")));
	m_button->setText(tr("Cancel transcription")); // not displayed, but read by screen readers
	m_button->setToolTip(tr("Cancel transcription"));
	m_button->setToolButtonStyle(Qt::ToolButtonIconOnly);
}

void TranscriptionStatus::setTextButton(const QString &text)
{
	m_button->setIcon(QIcon());
	m_button->setText(text);
	m_button->setToolTip(QString()); // that of the whole widget
	m_button->setToolButtonStyle(Qt::ToolButtonTextOnly);
}

void TranscriptionStatus::showRunning(const QString &sound)
{
	setText(tr("Transcribing %1").arg(sound));
	setToolTip(tr("Transcribing %1. You can keep working in the meantime.").arg(sound));
	Theme::setTone(m_label, TextTone::Hint);
	m_bar->setValue(0);
	setCancelButton();
	setState(State::Running);
}

void TranscriptionStatus::setProgress(int percent)
{
	m_bar->setValue(percent);
}

void TranscriptionStatus::showCancelling()
{
	setText(tr("Canceling transcription..."));
	setState(State::Cancelling);
}

void TranscriptionStatus::showDone(const QString &sound, const QString &details, bool little_speech)
{
	setText(little_speech ? tr("%1 transcribed, little speech found").arg(sound) : tr("%1 transcribed").arg(sound));
	setToolTip(details);
	Theme::setTone(m_label, little_speech ? TextTone::Warning : TextTone::Success);
	setTextButton(tr("Show"));
	setState(State::Done);
}

void TranscriptionStatus::showFailed(const QString &sound)
{
	setText(tr("%1 could not be transcribed").arg(sound));
	setToolTip(QString());
	Theme::setTone(m_label, TextTone::Error);
	setTextButton(tr("Details..."));
	setState(State::Failed);
}

void TranscriptionStatus::dismiss()
{
	setState(State::Idle);
}

} // namespace phonometrica
