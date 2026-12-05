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
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <QApplication>
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <phon/gui/properties_card.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

namespace {

// Geometry, in pixels.
constexpr qreal MARGIN = 10;        // around the card, inside the project panel
constexpr qreal PADDING = 12;       // inside the card
constexpr qreal HEADER_GAP = 8;     // between the heading and the chips
constexpr qreal CHIP_GAP = 6;       // between chips, both ways
constexpr qreal CHIP_PAD_X = 8;     // inside a chip
constexpr qreal CHIP_PAD_Y = 3;
constexpr qreal NAME_GAP = 5;       // between a chip's category and its value
constexpr int MAX_ROWS = 3;         // the rest is summed up in a "+N more" chip

QFont chipFont()
{
	QFont font = QApplication::font();
	font.setPixelSize(12);
	return font;
}

QString fromString(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

} // namespace

PropertiesCard::PropertiesCard(QWidget *parent) :
		QWidget(parent)
{
	setObjectName(QStringLiteral("propertiesCard"));
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	setVisible(false);
	connect(&Theme::instance(), &Theme::themeChanged, this, qOverload<>(&QWidget::update));
}

void PropertiesCard::setDocument(const Handle<Document> &doc)
{
	m_doc = doc;
	refresh();
}

void PropertiesCard::refresh()
{
	m_properties.clear();
	QStringList tip;
	if (m_doc)
	{
		for (auto &prop : m_doc->properties())
		{
			QString category = fromString(prop.category());
			QString value = fromString(prop.value());
			m_properties.append({category, value});
			tip.append(QStringLiteral("%1: %2").arg(category, value));
		}
	}

	if (m_properties.isEmpty())
	{
		setVisible(false);
		return;
	}

	tip.append(QString());
	tip.append(tr("Click to edit the properties in the inspector."));
	setToolTip(tip.join(QLatin1Char('\n')));
	setVisible(true);
	layoutChips();
	update();
}

void PropertiesCard::layoutChips()
{
	m_chips.clear();
	const QFontMetricsF chip_fm(chipFont());
	const QFontMetricsF head_fm(SignalPainter::labelFont());
	const qreal chip_h = std::ceil(chip_fm.height()) + 2 * CHIP_PAD_Y;
	const qreal left = MARGIN + PADDING;
	const qreal right = width() - MARGIN - PADDING;
	const qreal top = MARGIN + PADDING + std::ceil(head_fm.height()) + HEADER_GAP;
	const qreal avail = std::max<qreal>(right - left, 40);

	auto chipWidth = [&](const QString &category, const QString &value) {
		qreal w = 2 * CHIP_PAD_X + chip_fm.horizontalAdvance(value);
		if (!category.isEmpty())
			w += chip_fm.horizontalAdvance(category) + NAME_GAP;
		return std::min(w, avail);  // a chip wider than the card is elided when painted
	};

	// Flow the chips into rows.
	QList<int> rows;
	qreal x = left;
	int row = 0;
	for (const auto &p : m_properties)
	{
		qreal w = chipWidth(p.first, p.second);
		if (x > left && x + w > right)
		{
			row++;
			x = left;
		}
		m_chips.append({p.first, p.second, QRectF(x, top + row * (chip_h + CHIP_GAP), w, chip_h), false});
		rows.append(row);
		x += w + CHIP_GAP;
	}

	// Too many rows: keep the first ones, and end the last one with "+N more" (dropping chips until it fits).
	if (row >= MAX_ROWS)
	{
		while (rows.last() >= MAX_ROWS)
		{
			m_chips.removeLast();
			rows.removeLast();
		}
		const qreal y = top + (MAX_ROWS - 1) * (chip_h + CHIP_GAP);
		while (true)
		{
			int hidden = int(m_properties.size() - m_chips.size());
			QString more = tr("+%1 more").arg(hidden);
			qreal mw = chipWidth(QString(), more);
			bool on_last_row = !m_chips.isEmpty() && rows.last() == MAX_ROWS - 1;
			qreal start = on_last_row ? m_chips.last().rect.right() + CHIP_GAP : left;
			if (start + mw <= right || !on_last_row)
			{
				m_chips.append({QString(), more, QRectF(start, y, mw, chip_h), true});
				break;
			}
			m_chips.removeLast();
			rows.removeLast();
		}
	}

	qreal bottom = m_chips.isEmpty() ? top : m_chips.last().rect.bottom();
	int h = int(std::ceil(bottom + PADDING + MARGIN));
	if (height() != h)
		setFixedHeight(h);
}

void PropertiesCard::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	layoutChips();
}

bool PropertiesCard::event(QEvent *event)
{
	// The chips' width depends on the fonts, which change with the theme and the screen.
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
		layoutChips();
	return QWidget::event(event);
}

void PropertiesCard::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);

	// The card: Raised with a 1 px border, radius 8 (cards, §8).
	QRectF card = QRectF(rect()).adjusted(MARGIN + 0.5, MARGIN + 0.5, -MARGIN - 0.5, -MARGIN - 0.5);
	p.setPen(QPen(Theme::color(ThemeRole::Border), 1));
	p.setBrush(Theme::color(ThemeRole::Raised));
	p.drawRoundedRect(card, 8, 8);

	// Heading.
	const QFont head_font = SignalPainter::labelFont();
	const QFontMetricsF head_fm(head_font);
	p.setFont(head_font);
	p.setPen(Theme::color(ThemeRole::Text2));
	p.drawText(QPointF(MARGIN + PADDING, MARGIN + PADDING + head_fm.ascent()), tr("Properties"));

	// Chips: fully rounded, Raised2; the category in Text3, the value in Text.
	const QFont font = chipFont();
	const QFontMetricsF fm(font);
	p.setFont(font);
	for (const auto &chip : m_chips)
	{
		p.setPen(Qt::NoPen);
		p.setBrush(Theme::color(ThemeRole::Raised2));
		p.drawRoundedRect(chip.rect, chip.rect.height() / 2, chip.rect.height() / 2);

		qreal x = chip.rect.left() + CHIP_PAD_X;
		const qreal base = chip.rect.top() + CHIP_PAD_Y + fm.ascent();
		qreal room = chip.rect.right() - CHIP_PAD_X - x;
		if (!chip.category.isEmpty())
		{
			// Only a chip wider than the card is shortened: the category first (down to 40% of the room), then the
			// value.
			const qreal avail = room - NAME_GAP;
			const qreal value_w = fm.horizontalAdvance(chip.value);
			QString category = chip.category;
			if (fm.horizontalAdvance(category) + value_w > avail)
				category = fm.elidedText(category, Qt::ElideRight, std::max(avail - value_w, avail * 0.4));
			p.setPen(Theme::color(ThemeRole::Text3));
			p.drawText(QPointF(x, base), category);
			x += fm.horizontalAdvance(category) + NAME_GAP;
			room = chip.rect.right() - CHIP_PAD_X - x;
		}
		p.setPen(Theme::color(chip.more ? ThemeRole::Text2 : ThemeRole::Text));
		p.drawText(QPointF(x, base), fm.elidedText(chip.value, Qt::ElideRight, room));
	}
}

void PropertiesCard::mouseReleaseEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
		emit activated();
	QWidget::mouseReleaseEvent(event);
}

} // namespace phonometrica
