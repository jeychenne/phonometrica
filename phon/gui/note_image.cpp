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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/


#include <algorithm>
#include <QPainter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>
#include <phon/gui/note_image.hpp>
#include <phon/gui/note_markdown.hpp>

namespace phonometrica {

static QImage imageOf(const QTextFormat &format)
{
	return qvariant_cast<QImage>(format.property(note_markdown::ImageProperty));
}

QSizeF NoteImageHandler::intrinsicSize(QTextDocument *doc, int position, const QTextFormat &format)
{
	QSizeF size = imageOf(format).deviceIndependentSize();
	if (size.isEmpty() || doc->textWidth() <= 0)
		return size;

	// The width that the image can take. No QTextCursor here: placing one needs the layout, which is being computed.
	qreal available = doc->textWidth() - 2 * doc->documentMargin();
	QTextBlock block = doc->findBlock(position);
	if (auto *table = qobject_cast<QTextTable *>(doc->frameAt(position)))
	{
		available = available / table->columns() - 2 * table->format().cellPadding() - 4;
	}
	else
	{
		available -= block.blockFormat().leftMargin();
		if (auto *list = block.textList())
			available -= list->format().indent() * doc->indentWidth();
	}
	available = std::max(available, 16.0);
	return size.width() > available ? size * (available / size.width()) : size;
}

void NoteImageHandler::drawObject(QPainter *painter, const QRectF &rect, QTextDocument *, int, const QTextFormat &format)
{
	QImage image = imageOf(format);
	if (image.isNull())
		return;
	QSize pixels = (rect.size() * painter->device()->devicePixelRatioF()).toSize();
	if (pixels.width() < image.width() && !pixels.isEmpty())
	{
		auto &reduced = m_reduced[image.cacheKey()];
		if (reduced.size() != pixels)
			reduced = image.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
		image = reduced;
	}
	painter->save();
	painter->setRenderHint(QPainter::SmoothPixmapTransform);
	painter->drawImage(rect, image);
	painter->restore();
}

} // namespace phonometrica
