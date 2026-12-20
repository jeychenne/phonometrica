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
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: research notes in Markdown. Conversion between a Markdown tree (phon/utils/markdown.hpp) and the           *
 * QTextDocument of the note editor, and the parts of Markdown that the editor cannot keep.                            *
 *                                                                                                                     *
 * In the document, the structure is carried by formats that Qt already defines: heading levels, lists (bullets and    *
 * numbers, nested by the list's indent), task items (the block's marker), code blocks (BlockCodeFence and             *
 * BlockCodeLanguage, one block per line), block quotes (BlockQuoteLevel), thematic breaks (an empty block with        *
 * BlockTrailingHorizontalRulerWidth). Characters: bold (weight above Medium), italic, strikethrough, inline code       *
 * (fixed pitch), links (anchor and address, the title in LinkTitleProperty). Fonts, sizes, spacing and colours are     *
 * the editor's business (NoteEditor::normalize), not this file's.                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_NOTE_MARKDOWN_HPP
#define PHONOMETRICA_NOTE_MARKDOWN_HPP

#include <QStringList>
#include <QTextFormat>
#include <phon/utils/markdown.hpp>

class QTextDocument;
class QTextBlockFormat;

namespace phonometrica::note_markdown {

// The title of a link ([text](url "title")), on the characters of the link.
constexpr int LinkTitleProperty = QTextFormat::UserProperty + 1;

// Whether the text of a note is HTML written by Phonometrica 0.9 (notes were stored as Qt rich text until 1.0).
bool isLegacyHtml(const QString &text);

// What the editor cannot keep in a document, in words for the user ("tables", "images"...). Empty if it can keep
// everything. Such a note is opened read-only (see NoteView).
QStringList unsupportedFeatures(const markdown::Node &document);

// An image of a displayed document (see display): a character with this object type, and its QImage in this property. It
// is drawn by NoteImageHandler.
constexpr int ImageObject = QTextFormat::UserObject + 1;
constexpr int ImageProperty = QTextFormat::UserProperty + 2;

// Replace the content of `doc` with a Markdown document that can be edited, and saved with fromDocument. What the editor
// cannot keep is simplified: tables become lines of text, images their description.
void toDocument(const markdown::Node &document, QTextDocument *doc);

// Replace the content of `doc` with a Markdown document to read: tables and images are shown as such, HTML comments are
// left out. The paths of the images are relative to `folder`; images on the web are not downloaded, and a link is shown
// instead. Such a document must not be saved.
void display(const markdown::Node &document, QTextDocument *doc, const QString &folder);

// The Markdown tree of a document.
markdown::Node fromDocument(const QTextDocument *doc);

bool isCodeBlock(const QTextBlockFormat &fmt);

bool isRule(const QTextBlockFormat &fmt);

int quoteLevel(const QTextBlockFormat &fmt);

} // namespace phonometrica::note_markdown

#endif // PHONOMETRICA_NOTE_MARKDOWN_HPP
