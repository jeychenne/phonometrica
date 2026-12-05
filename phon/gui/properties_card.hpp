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
 * Purpose: Read-only card at the bottom of the project panel showing the properties of one file, as "category value" *
 *          chips: the file picked in the project tree, else the file of the current view. Clicking it opens the       *
 *          inspector's File tab to edit them.                                                                         *
 *                                                                                                                     *
 **********************************************************************************************************************/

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
