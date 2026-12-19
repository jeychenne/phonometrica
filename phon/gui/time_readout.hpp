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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: time display in the toolbar of sound and annotation views: the current time in large digits (playback      *
 * position, cursor or start of the selection) and, below it, the span and duration of the selection or, without one,  *
 * of the visible window.                                                                                              *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_TIME_READOUT_HPP
#define PHONOMETRICA_TIME_READOUT_HPP

#include <QWidget>

namespace phonometrica {

class TimeModel;

class TimeReadout final : public QWidget
{
	Q_OBJECT

public:

	explicit TimeReadout(TimeModel *model, QWidget *parent = nullptr);

	QSize sizeHint() const override;

	QSize minimumSizeHint() const override;

protected:

	void paintEvent(QPaintEvent *event) override;

private:

	TimeModel *m_model;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TIME_READOUT_HPP
