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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <vector>
#include <QLabel>
#include <QWidget>
#include <phon/gui/flow_layout.hpp>

namespace phonometrica {

FlowLayout::FlowLayout(int horizontal_spacing, int vertical_spacing, QWidget *parent) :
	QLayout(parent), m_hspacing(horizontal_spacing), m_vspacing(vertical_spacing)
{
	setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout()
{
	while (QLayoutItem *item = takeAt(0))
		delete item;
}

void FlowLayout::addItem(QLayoutItem *item)
{
	m_items.append(item);
}

int FlowLayout::count() const
{
	return int(m_items.size());
}

QLayoutItem *FlowLayout::itemAt(int index) const
{
	return (index >= 0 && index < m_items.size()) ? m_items.at(index) : nullptr;
}

QLayoutItem *FlowLayout::takeAt(int index)
{
	return (index >= 0 && index < m_items.size()) ? m_items.takeAt(index) : nullptr;
}

int FlowLayout::heightForWidth(int width) const
{
	return layoutItems(QRect(0, 0, width, 0), false);
}

void FlowLayout::setGeometry(const QRect &rect)
{
	QLayout::setGeometry(rect);
	layoutItems(rect, true);
}

QSize FlowLayout::sizeHint() const
{
	// Everything on one line.
	int width = 0, height = 0, n = 0;
	for (QLayoutItem *item : m_items)
	{
		if (item->isEmpty()) continue;
		QSize s = item->sizeHint();
		width += s.width();
		height = std::max(height, s.height());
		n++;
	}
	if (n > 1) width += (n - 1) * m_hspacing;
	QMargins m = contentsMargins();
	return QSize(width + m.left() + m.right(), height + m.top() + m.bottom());
}

QSize FlowLayout::minimumSize() const
{
	// The widest unit: an item, or a label with the item it is glued to.
	QSize size;
	for (int i = 0; i < m_items.size(); i++)
	{
		QLayoutItem *item = m_items[i];
		if (item->isEmpty()) continue;
		int w = item->minimumSize().width();
		if (qobject_cast<QLabel *>(item->widget()))
		{
			for (int j = i + 1; j < m_items.size(); j++)
			{
				if (m_items[j]->isEmpty()) continue;
				w += m_hspacing + m_items[j]->minimumSize().width();
				break;
			}
		}
		size = size.expandedTo(QSize(w, item->minimumSize().height()));
	}
	QMargins m = contentsMargins();
	return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int FlowLayout::layoutItems(const QRect &rect, bool apply) const
{
	QMargins m = contentsMargins();
	QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());

	// Visible items with their sizes, then split into lines. A label starts a new line together with the item after
	// it, so that the two are never apart.
	struct Entry { QLayoutItem *item; QSize size; bool glued; };
	std::vector<Entry> entries;
	for (QLayoutItem *item : m_items)
		if (!item->isEmpty()) entries.push_back({ item, item->sizeHint(), false });
	for (size_t i = 0; i + 1 < entries.size(); i++)
		entries[i].glued = qobject_cast<QLabel *>(entries[i].item->widget()) != nullptr;

	std::vector<std::vector<size_t>> lines(1);
	int x = 0;
	for (size_t i = 0; i < entries.size(); i++)
	{
		// The width this item needs on the current line: itself, plus the item it is glued to.
		int need = entries[i].size.width();
		if (entries[i].glued) need += m_hspacing + entries[i + 1].size.width();
		bool glued_to_previous = (i > 0 && entries[i - 1].glued);
		int start = lines.back().empty() ? 0 : x + m_hspacing;
		if (!lines.back().empty() && !glued_to_previous && start + need > area.width())
		{
			lines.emplace_back();
			start = 0;
		}
		lines.back().push_back(i);
		x = start + entries[i].size.width();
	}

	int y = area.y();
	bool first = true;
	for (auto &line : lines)
	{
		if (line.empty()) continue;
		if (!first) y += m_vspacing;
		first = false;
		int line_h = 0;
		for (size_t i : line) line_h = std::max(line_h, entries[i].size.height());
		if (apply)
		{
			int lx = area.x();
			for (size_t k = 0; k < line.size(); k++)
			{
				const Entry &e = entries[line[k]];
				if (k > 0) lx += m_hspacing;
				// Vertically centred on the line.
				e.item->setGeometry(QRect(QPoint(lx, y + (line_h - e.size.height()) / 2), e.size));
				lx += e.size.width();
			}
		}
		y += line_h;
	}
	return y - rect.y() + m.bottom();
}

} // namespace phonometrica
