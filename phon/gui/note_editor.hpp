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
 * starting at the left, with spacing between paragraphs and headings. Notes are stored in Markdown (notes written by  *
 * Phonometrica 0.9, in HTML, are still read), so only what Markdown can say is kept: headings, lists and checklists,  *
 * bold, italic, strikethrough, links, inline code, code blocks, block quotes and thematic breaks. Notes follow the    *
 * theme: fonts and colours are never stored nor taken from pasted text. It also handles checklists (click the box to  *
 * tick it) and links (Ctrl+click to open them).                                                                       *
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

	// Load a note: Markdown, or the HTML of a note written by Phonometrica 0.9. Fonts, sizes and colours of older notes
	// are dropped, and the spacing of the blocks is set. The document is then unmodified, with no undo history.
	void load(const QString &text);

	// Show a Markdown document to read, with its tables and images (whose paths are relative to `folder`). The editor
	// should be read-only: the document cannot be saved.
	void display(const QString &text, const QString &folder);

	// The note in Markdown.
	QString saveMarkdown() const;

	// What the loaded note holds that the editor cannot keep ("tables", "images"...): empty for most notes. Saving such
	// a note simplifies those parts (see NoteView, which opens it read-only).
	const QStringList &unsupportedFeatures() const { return m_unsupported; }

	// Block style of the current block (or the selected blocks): 0 for normal text, 1 to 6 for a heading (the toolbar
	// offers 1 to 3; 4 to 6 come from Markdown written elsewhere and look like 3).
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

	// The next match of `text`, or of the regular expression `text`, after the cursor `from`; a null cursor if there is
	// none.
	QTextCursor findText(const QString &text, bool regex, bool case_sensitive, const QTextCursor &from) const;

	// Show the heading with this anchor, formed as on GitHub: the heading "Count empty labels" has the anchor
	// "count-empty-labels". Returns false if there is none.
	bool scrollToHeading(const QString &anchor);

	// The address of the link at the cursor, or an empty string.
	QString currentLink() const;

	// Turn the selection into a link to `url` (an empty `url` removes the link). Without a selection, the address is
	// inserted as the text of the link.
	void setLink(const QString &url);

	// Give the links and the code blocks the colours of the current theme (after a change of theme). The note is not
	// marked as modified.
	void recolorLinks();

	// True while recolorLinks() changes the document: those changes are not edits of the note.
	bool isRestyling() const { return m_restyling; }

signals:

	// A link was Ctrl+clicked, or simply clicked if the editor is read-only.
	void linkActivated(const QString &url);

protected:

	void resizeEvent(QResizeEvent *e) override;
	bool event(QEvent *e) override;
	bool viewportEvent(QEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void insertFromMimeData(const QMimeData *source) override;

private:

	// Fonts, colours and spacing of a whole document (a loaded note, or pasted text before it is inserted).
	void normalize(QTextDocument *doc) const;

	// Borders, colours and spacing of the tables of a displayed document.
	void styleTables();

	// What is common to load() and display(), once the document is filled.
	void finishLoading();

	// The side margins that place the column of text.
	void updatePageMargins();

	// The checklist item whose box is at `pos` (viewport coordinates), or an invalid block.
	QTextBlock checkboxAt(const QPoint &pos) const;

	// The blocks of the selection, or the current block.
	QList<QTextBlock> selectedBlocks() const;

	QString m_pressed_link;
	QStringList m_unsupported;
	bool m_restyling = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NOTE_EDITOR_HPP
