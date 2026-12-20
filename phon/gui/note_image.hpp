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
 * Purpose: draws the images of a Markdown document that is displayed in the note editor (see note_markdown::display). An*
 * image has its own size, unless it is wider than the column or the table cell that contains it.                      *
 *                                                                                                                     *
 **********************************************************************************************************************/


#ifndef PHONOMETRICA_NOTE_IMAGE_HPP
#define PHONOMETRICA_NOTE_IMAGE_HPP

#include <QHash>
#include <QImage>
#include <QObject>
#include <QTextObjectInterface>

namespace phonometrica {

class NoteImageHandler final : public QObject, public QTextObjectInterface
{
	Q_OBJECT
	Q_INTERFACES(QTextObjectInterface)

public:

	explicit NoteImageHandler(QObject *parent) : QObject(parent) { }

	QSizeF intrinsicSize(QTextDocument *doc, int position, const QTextFormat &format) override;

	void drawObject(QPainter *painter, const QRectF &rect, QTextDocument *doc, int position,
	                const QTextFormat &format) override;

private:

	// The images reduced to the size they were last drawn at, by image: reducing them takes time, and the page is drawn
	// again for every step of scrolling.
	QHash<qint64, QImage> m_reduced;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NOTE_IMAGE_HPP
