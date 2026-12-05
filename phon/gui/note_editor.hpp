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
 * Purpose: the rich-text editor of research notes. The text is laid out as a page: a column of a readable width,      *
 * starting at the left, with spacing between paragraphs and headings. Notes follow the theme: the font, the text      *
 * colour and the background are never stored in a note nor taken from pasted text, only its structure (headings,      *
 * lists, bold, links, inline code...). It also handles checklists (click the box to tick it) and links (Ctrl+click to *
 * open them).                                                                                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_NOTE_EDITOR_HPP
#define PHONOMETRICA_NOTE_EDITOR_HPP

#include <QTextBlock>
#include <QTextEdit>

namespace phonometrica {

class NoteEditor : public QTextEdit
{
	Q_OBJECT

public:

	enum class ListKind { None, Bullet, Numbered, Checklist };

	// Width of the column of text, in pixels. The column starts at the left of the view.
	static constexpr int TextWidth = 720;

	explicit NoteEditor(QWidget *parent = nullptr);

	// The weight of bold text (semibold, see note_editor.cpp).
	static int boldWeight();

	// Load a note. Fonts, sizes and colours stored in it (older notes pin the font they were written in) are dropped,
	// and the spacing of the blocks is set. The document is then unmodified, with no undo history.
	void loadHtml(const QString &html);

	// The note as HTML, without the font of the page (so that the note follows the theme when it is reopened).
	QString saveHtml() const;

	// Block style of the current block (or the selected blocks): 0 for normal text, 1 to 3 for a heading.
	void setHeading(int level);

	ListKind currentListKind() const;

	// Put the current block (or the selected blocks) in a list of this kind, or take them out of it if they already
	// are in one.
	void toggleList(ListKind kind);

	bool isCode() const;

	// Show the selection (or what is typed next) in the code font, or back in the text font.
	void toggleCode();

	// Remove the character formats of the selection (or of what is typed next). Links are kept.
	void clearFormatting();

	// The address of the link at the cursor, or an empty string.
	QString currentLink() const;

	// Turn the selection into a link to `url` (an empty `url` removes the link). Without a selection, the address is
	// inserted as the text of the link.
	void setLink(const QString &url);

	// Give the links the accent colour of the current theme (after a change of theme). The note is not marked
	// as modified.
	void recolorLinks();

	// True while recolorLinks() changes the document: those changes are not edits of the note.
	bool isRestyling() const { return m_restyling; }

signals:

	// A link was Ctrl+clicked.
	void linkActivated(const QString &url);

protected:

	void resizeEvent(QResizeEvent *e) override;
	bool event(QEvent *e) override;
	bool viewportEvent(QEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void insertFromMimeData(const QMimeData *source) override;

private:

	// Fonts, colours and spacing of a whole document (a loaded note, or pasted text before it is inserted).
	void normalize(QTextDocument *doc) const;


	// The side margins that place the column of text.
	void updatePageMargins();

	// The checklist item whose box is at `pos` (viewport coordinates), or an invalid block.
	QTextBlock checkboxAt(const QPoint &pos) const;

	// The blocks of the selection, or the current block.
	QList<QTextBlock> selectedBlocks() const;

	QString m_pressed_link;
	bool m_restyling = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NOTE_EDITOR_HPP
