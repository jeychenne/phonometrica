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
 * Purpose: a layout that places its widgets left to right and wraps them onto a new line when the width runs out,    *
 * like words in a paragraph. A label stays on the same line as the widget that follows it (a label and its combo    *
 * box wrap together). Hidden widgets take no room. The height depends on the width (heightForWidth), so a parent     *
 * can size itself to the wrapped lines.                                                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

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
