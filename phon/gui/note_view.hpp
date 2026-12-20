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
 * Created: 06/04/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: View for research notes. Provides a rich-text editor (QTextEdit) with a minimal formatting toolbar         *
 * (bold, italic, underline, bullet list, heading levels) and serialises to HTML.                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_NOTE_VIEW_HPP
#define PHONOMETRICA_NOTE_VIEW_HPP

#include <QToolBar>
#include <QComboBox>
#include <QLabel>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QAction>
#include <phon/gui/view.hpp>
#include <phon/application/note.hpp>

namespace phonometrica {

class NoteEditor;
class SearchBar;

class NoteView : public View
{
	Q_OBJECT

public:

	explicit NoteView(const Handle<Note> &note, QWidget *parent = nullptr);

	// ── View interface ─────────────────────────────────

	QString label() const override;
	String path() const override;
	Document *document() const override;
	bool isModified() const override;
	bool save() override;
	void discardChanges() override;
	void find() override;
	void replace() override;
	bool supportsFind() const override { return true; }
	void escape() override;
	void undo() override;
	void redo() override;

	QString helpAnchor() const override { return QStringLiteral("notes"); }

	Handle<Note> note() const { return m_note; }

	// Crash recovery: the note in Markdown, and replacing it with a recovered version (Markdown, or the HTML of a
	// copy made by Phonometrica 0.9; the note is then modified).
	QString content() const;
	void restoreContent(const QString &text);

private slots:

	void onModification();
	void onBold();
	void onItalic();
	void onStrikethrough();
	void onLink();
	void onHeadingChanged(int index);
	void onFind();
	void onReplace();
	void onReplaceAll();
	void onCurrentCharFormatChanged(const QTextCharFormat &format);
	void onCursorPositionChanged();

private:

	void setupUi();
	void updateFormatActions();

	// A note with Markdown that the editor cannot keep (tables, images...) is read-only, with a bar that says why and
	// offers to edit it anyway. `text` is the note that was loaded in the editor.
	void updateReadOnlyBar(const QString &text);
	void editAnyway();

	// Find the next match of the search bar's text after the cursor (wrapping around) and select it. `quiet` leaves
	// out the "not found" message.
	bool findNext(bool quiet = false);

	// The next match of the search bar's text from `from`, or a null cursor.
	QTextCursor search(const QTextCursor &from) const;

	// The replacement of a match (with \1... for the groups of a regular expression).
	// The replacement of a match ($1, ${n}, $0, $$ with a regular expression); false, after a message, if it cannot
	// be made (a group the pattern does not have).
	bool replacementFor(const QString &match, QString &result);

	Handle<Note> m_note;

	NoteEditor *m_editor = nullptr;
	SearchBar *m_searchbar = nullptr;
	QWidget *m_read_only_bar = nullptr;
	QLabel *m_read_only_text = nullptr;
	QToolBar *m_toolbar = nullptr;
	QComboBox *m_heading_combo = nullptr;

	QAction *m_save_action = nullptr;
	QAction *m_bold_action = nullptr;
	QAction *m_italic_action = nullptr;
	QAction *m_strike_action = nullptr;
	QAction *m_code_action = nullptr;
	QAction *m_bullet_action = nullptr;
	QAction *m_numbered_action = nullptr;
	QAction *m_checklist_action = nullptr;

	bool m_updating_heading = false;

	// The note in Markdown while it is shown read-only.
	QString m_text;

	// True while editAnyway() replaces the document: this is not an edit of the note.
	bool m_loading = false;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NOTE_VIEW_HPP
