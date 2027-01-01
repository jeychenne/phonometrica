// Phonometrica — implementation of playback_speed.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <cmath>
#include <QLocale>
#include <phon/gui/playback_speed.hpp>

namespace phonometrica {

PlaybackSpeed &PlaybackSpeed::instance()
{
	static PlaybackSpeed speed;
	return speed;
}

const std::vector<double> &PlaybackSpeed::steps()
{
	static const std::vector<double> values { 0.5, 0.6, 0.7, 0.75, 0.8, 0.9, 1.0, 1.25, 1.5 };
	return values;
}

QString PlaybackSpeed::label(double speed)
{
	// 1×, 0.5×, 0.75×: as few decimals as needed.
	return QLocale().toString(speed, 'g', 3) + QChar(0x00D7);
}

QString PlaybackSpeed::percent(double speed)
{
	return QLocale().toString(int(std::lround(speed * 100))) + QLatin1Char('%');
}

bool PlaybackSpeed::isNormal() const
{
	return std::fabs(m_speed - 1.0) < 1e-6;
}

void PlaybackSpeed::set(double speed)
{
	if (std::fabs(speed - m_speed) < 1e-6)
		return;
	m_speed = speed;
	emit changed(m_speed);
}

void PlaybackSpeed::slower()
{
	auto &values = steps();
	for (auto it = values.rbegin(); it != values.rend(); ++it)
	{
		if (*it < m_speed - 1e-6)
		{
			set(*it);
			return;
		}
	}
}

void PlaybackSpeed::faster()
{
	for (double value : steps())
	{
		if (value > m_speed + 1e-6)
		{
			set(value);
			return;
		}
	}
}

} // namespace phonometrica
