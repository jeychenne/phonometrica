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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QToolButton>
#include <phon/gui/theme/segmented_control.hpp>

namespace phonometrica {

SegmentedControl::SegmentedControl(QWidget *parent) :
		QWidget(parent), m_group(new QButtonGroup(this)), m_layout(new QHBoxLayout(this))
{
	// The track (background, border, radius) comes from the stylesheet: QWidget#segmented.
	setObjectName(QStringLiteral("segmented"));
	setAttribute(Qt::WA_StyledBackground, true);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	m_layout->setContentsMargins(2, 2, 2, 2);
	m_layout->setSpacing(2);
	m_group->setExclusive(true);

	connect(m_group, &QButtonGroup::idClicked, this, &SegmentedControl::currentIndexChanged);
}

int SegmentedControl::addSegment(const QIcon &icon, const QString &text, const QString &tooltip)
{
	auto *button = new QToolButton(this);
	button->setProperty("segment", true);
	button->setCheckable(true);
	button->setIcon(icon);
	button->setText(text);
	button->setToolTip(tooltip.isEmpty() ? text : tooltip);
	button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	button->setIconSize(QSize(14, 14));
	button->setFocusPolicy(Qt::TabFocus);

	int index = m_group->buttons().size();
	m_group->addButton(button, index);
	m_layout->addWidget(button);
	if (index == 0)
		button->setChecked(true);

	return index;
}

int SegmentedControl::currentIndex() const
{
	return m_group->checkedId();
}

void SegmentedControl::setCurrentIndex(int index)
{
	if (auto *button = m_group->button(index))
		button->setChecked(true);
}

void SegmentedControl::setSegmentEnabled(int index, bool enabled)
{
	if (auto *button = m_group->button(index))
		button->setEnabled(enabled);
}

void SegmentedControl::setSegmentText(int index, const QString &text)
{
	auto *button = m_group->button(index);
	if (!button || button->text() == text)
		return;
	// The tooltip repeats the text unless it was set to something else.
	if (button->toolTip() == button->text())
		button->setToolTip(text);
	button->setText(text);
}

void SegmentedControl::setSegmentVisible(int index, bool visible)
{
	if (auto *button = m_group->button(index))
		button->setVisible(visible);
}

void SegmentedControl::setSegmentToolTip(int index, const QString &tooltip)
{
	if (auto *button = m_group->button(index))
		button->setToolTip(tooltip);
}

} // namespace phonometrica
