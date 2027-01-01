// Phonometrica — segmented control: a row of mutually exclusive buttons in a rounded track, used for modes such as the
// annotation edit tool (Select / Anchor / Erase).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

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
