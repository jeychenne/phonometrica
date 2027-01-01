// Phonometrica — the speed of playback in sound and annotation views (slower for transcription, faster to skim),
// without changing the pitch.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// One speed is shared by all the views, for the session: when you transcribe several recordings in a row, each one
// plays at the speed you chose. It is not saved, so that Phonometrica always starts at normal speed.

#ifndef PHONOMETRICA_PLAYBACK_SPEED_HPP
#define PHONOMETRICA_PLAYBACK_SPEED_HPP

#include <vector>
#include <QObject>
#include <QString>

namespace phonometrica {

class PlaybackSpeed final : public QObject
{
	Q_OBJECT

public:

	static PlaybackSpeed &instance();

	// The speeds offered: 50% to 150%.
	static const std::vector<double> &steps();

	// "0.75×".
	static QString label(double speed);

	// "75%".
	static QString percent(double speed);

	double value() const { return m_speed; }

	bool isNormal() const;

	void set(double speed);

	// The next speed down or up in steps().
	void slower();
	void faster();

signals:

	void changed(double speed);

private:

	PlaybackSpeed() = default;

	double m_speed = 1.0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PLAYBACK_SPEED_HPP
