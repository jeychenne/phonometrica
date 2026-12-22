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
 * Purpose: segmented control: a row of mutually exclusive buttons in a rounded track, used for modes such as the      *
 * annotation edit tool (Select / Anchor / Erase).                                                                     *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_SEGMENTED_CONTROL_HPP
#define PHONOMETRICA_SEGMENTED_CONTROL_HPP

#include <QIcon>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QHBoxLayout;

namespace phonometrica {

class SegmentedControl final : public QWidget
{
	Q_OBJECT

public:

	explicit SegmentedControl(QWidget *parent = nullptr);

	// Append a segment and return its index. The first segment starts selected.
	int addSegment(const QIcon &icon, const QString &text, const QString &tooltip = QString());

	int currentIndex() const;

	// Select a segment without emitting currentIndexChanged().
	void setCurrentIndex(int index);

	void setSegmentEnabled(int index, bool enabled);

	void setSegmentText(int index, const QString &text);

	void setSegmentVisible(int index, bool visible);

	// The tooltip of a segment (for instance, why it is disabled).
	void setSegmentToolTip(int index, const QString &tooltip);

signals:

	// Emitted when the user picks a segment.
	void currentIndexChanged(int index);

private:

	QButtonGroup *m_group;

	QHBoxLayout *m_layout;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SEGMENTED_CONTROL_HPP
