// Phonometrica — read-only card at the bottom of the project panel showing the properties of one file, as "category
// value" chips: the file picked in the project tree, else the file of the current view.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Clicking it opens the inspector's File tab to edit them.

#ifndef PHONOMETRICA_PROPERTIES_CARD_HPP
#define PHONOMETRICA_PROPERTIES_CARD_HPP

#include <QWidget>
#include <QList>
#include <QPair>
#include <QRectF>
#include <phon/application/project.hpp>

namespace phonometrica {

class PropertiesCard final : public QWidget
{
	Q_OBJECT

public:

	explicit PropertiesCard(QWidget *parent = nullptr);

	// The file whose properties are shown (null: none). The card hides itself when there is no file or the file has no
	// properties.
	void setDocument(const Handle<Document> &doc);

	// Read the document's properties again (after they were edited).
	void refresh();

	Handle<Document> document() const { return m_doc; }

signals:

	// The user clicked the card: edit the properties.
	void activated();

protected:

	void paintEvent(QPaintEvent *event) override;

	void resizeEvent(QResizeEvent *event) override;

	void mouseReleaseEvent(QMouseEvent *event) override;

	bool event(QEvent *event) override;

private:

	struct Chip
	{
		QString category;
		QString value;
		QRectF rect;
		bool more = false;  // the "+N more" chip
	};

	// Place the chips for the current width, and set the card's height accordingly.
	void layoutChips();

	Handle<Document> m_doc;

	// (category, value) of each property, in the document's order.
	QList<QPair<QString, QString>> m_properties;

	QList<Chip> m_chips;
};

} // namespace phonometrica

#endif // PHONOMETRICA_PROPERTIES_CARD_HPP
