// Phonometrica — a layout that places its widgets left to right and wraps them onto a new line when the width runs out,
// like words in a paragraph.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// A label stays on the same line as the widget that follows it (a label and its combo box wrap together). Hidden
// widgets take no room. The height depends on the width (heightForWidth), so a parent can size itself to the wrapped
// lines.

#ifndef PHONOMETRICA_GUI_FLOW_LAYOUT_HPP
#define PHONOMETRICA_GUI_FLOW_LAYOUT_HPP

#include <QLayout>
#include <QList>

namespace phonometrica {

class FlowLayout final : public QLayout
{
public:

	explicit FlowLayout(int horizontal_spacing = 6, int vertical_spacing = 4, QWidget *parent = nullptr);

	~FlowLayout() override;

	void addItem(QLayoutItem *item) override;

	int count() const override;

	QLayoutItem *itemAt(int index) const override;

	QLayoutItem *takeAt(int index) override;

	Qt::Orientations expandingDirections() const override { return {}; }

	bool hasHeightForWidth() const override { return true; }

	int heightForWidth(int width) const override;

	void setGeometry(const QRect &rect) override;

	QSize sizeHint() const override;

	QSize minimumSize() const override;

private:

	// Lay the items out in `rect` (only measure if `apply` is false); returns the height used.
	int layoutItems(const QRect &rect, bool apply) const;

	QList<QLayoutItem *> m_items;
	int m_hspacing;
	int m_vspacing;
};

} // namespace phonometrica

#endif // PHONOMETRICA_GUI_FLOW_LAYOUT_HPP
