// Phonometrica — draws the images of a Markdown document that is displayed in the note editor (see
// note_markdown::display).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// An image has its own size, unless it is wider than the column or the table cell that contains it.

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
