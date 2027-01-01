// Phonometrica — implementation of segmented_control.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
