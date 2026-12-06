/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
