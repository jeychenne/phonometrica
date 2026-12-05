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
 ***********************************************************************************************************************/

#include <algorithm>
#include <functional>
#include <vector>
#include <QApplication>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QToolTip>
#include <phon/gui/note_editor.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Space around the text, inside the page.
static constexpr int DOCUMENT_MARGIN = 28;

// Space left of the page: the text starts 48 px from the left edge of the view.
static constexpr int PAGE_LEFT = 20;

// Size of the text of a note, in pixels (headings are larger, see setCharacters).
static constexpr int TEXT_SIZE = 14;

// Spacing of a block: paragraphs are separated by a blank of about half a line, headings have more space above than
// below (they belong to what follows), list items are close together.
//
// Bold is semibold: the interface font (Inter) is bundled up to SemiBold, and a bold weight would fall back to another
// font.
static constexpr int BOLD = QFont::DemiBold;

int NoteEditor::boldWeight()
{
	return BOLD;
}
static void setSpacing(QTextBlockFormat &fmt, int heading, bool in_list)
{
	if (heading > 0)
	{
		static const int top[] = { 0, 22, 18, 14 };
		static const int bottom[] = { 0, 8, 6, 4 };
		fmt.setTopMargin(top[heading]);
		fmt.setBottomMargin(bottom[heading]);
		fmt.setLineHeight(115, QTextBlockFormat::ProportionalHeight);
	}
	else if (in_list)
	{
		fmt.setTopMargin(0);
		fmt.setBottomMargin(4);
		fmt.setLineHeight(145, QTextBlockFormat::ProportionalHeight);
	}
	else
	{
		// Most of the space above: a paragraph that follows a list is separated from it like from a paragraph.
		fmt.setTopMargin(6);
		fmt.setBottomMargin(4);
		fmt.setLineHeight(145, QTextBlockFormat::ProportionalHeight);
	}
}

static bool isMonospaceFamily(const QString &family)
{
	QString name = family.toLower();
	for (auto *key : { "mono", "courier", "consol", "menlo", "monaco", "code" })
	{
		if (name.contains(QLatin1String(key)))
			return true;
	}
	return QFontDatabase::isFixedPitch(family);
}

// Inline code: in the code font. It is recognised by its fixed pitch or by a monospaced family (code pasted from a web
// page, or a note saved with the code font's name).
static bool isCodeFormat(const QTextCharFormat &fmt)
{
	if (fmt.fontFixedPitch())
		return true;
	for (const auto &family : fmt.fontFamilies().toStringList())
	{
		if (isMonospaceFamily(family))
			return true;
	}
	return false;
}

static void setCodeFormat(QTextCharFormat &fmt, bool code)
{
	fmt.clearProperty(QTextFormat::FontFamilies);
	fmt.clearProperty(QTextFormat::FontFamily);
	fmt.clearProperty(QTextFormat::FontStyleHint);
	fmt.clearProperty(QTextFormat::FontFixedPitch);
	if (code)
	{
		fmt.setFontFamilies({ codeFont().family() });
		fmt.setFontFixedPitch(true);
	}
}

static void setLinkFormat(QTextCharFormat &fmt, const QString &url)
{
	if (url.isEmpty())
	{
		fmt.setAnchor(false);
		fmt.clearProperty(QTextFormat::AnchorHref);
		fmt.clearProperty(QTextFormat::AnchorName);
		fmt.clearForeground();
		fmt.setFontUnderline(false);
	}
	else
	{
		fmt.setAnchor(true);
		fmt.setAnchorHref(url);
		fmt.setForeground(Theme::color(ThemeRole::AccentInk));
		fmt.setFontUnderline(true);
	}
}

// Headings are bold and larger than the text: +3, +2 and +1 steps of 20 % (as Qt reads <h1> to <h3>).
static void setHeadingCharacters(QTextCharFormat &fmt, int heading)
{
	if (heading > 0)
	{
		fmt.setProperty(QTextFormat::FontSizeAdjustment, 4 - heading);
		fmt.setFontWeight(BOLD);
	}
	else
	{
		fmt.clearProperty(QTextFormat::FontSizeAdjustment);
	}
}

// What is kept of a character format: bold, italic, underline, strikethrough, super- and subscript, small capitals,
// links and inline code. The font, its size and the colours come from the theme.
static QTextCharFormat cleanFormat(QTextCharFormat fmt, int heading)
{
	bool code = isCodeFormat(fmt);
	for (int property : { QTextFormat::FontPointSize, QTextFormat::FontPixelSize, QTextFormat::FontSizeAdjustment,
	                      QTextFormat::FontLetterSpacing, QTextFormat::FontLetterSpacingType,
	                      QTextFormat::FontWordSpacing, QTextFormat::FontStretch, QTextFormat::TextUnderlineColor,
	                      QTextFormat::TextOutline })
	{
		fmt.clearProperty(property);
	}
	fmt.clearForeground();
	fmt.clearBackground();
	if (fmt.hasProperty(QTextFormat::FontWeight))
	{
		if (fmt.fontWeight() > QFont::Medium)
			fmt.setFontWeight(BOLD);
		else
			fmt.clearProperty(QTextFormat::FontWeight);
	}
	setCodeFormat(fmt, code);
	setHeadingCharacters(fmt, heading);
	if (fmt.isAnchor() && !fmt.anchorHref().isEmpty())
		setLinkFormat(fmt, fmt.anchorHref());
	return fmt;
}

// Apply `change` to the character formats of the selection of `cursor`, fragment by fragment.
static void changeCharacters(QTextCursor cursor, const std::function<void(QTextCharFormat &, const QTextBlock &)> &change)
{
	struct Range { int start, end; QTextCharFormat format; };
	std::vector<Range> ranges;

	int start = cursor.selectionStart(), end = cursor.selectionEnd();
	auto *doc = cursor.document();
	for (QTextBlock block = doc->findBlock(start); block.isValid() && block.position() <= end; block = block.next())
	{
		for (auto it = block.begin(); !it.atEnd(); ++it)
		{
			QTextFragment fragment = it.fragment();
			if (!fragment.isValid())
				continue;
			int from = std::max(start, fragment.position());
			int to = std::min(end, fragment.position() + fragment.length());
			if (from >= to)
				continue;
			QTextCharFormat fmt = fragment.charFormat();
			change(fmt, block);
			ranges.push_back({ from, to, fmt });
		}
	}

	QTextCursor edit(doc);
	edit.beginEditBlock();
	for (auto &range : ranges)
	{
		edit.setPosition(range.start);
		edit.setPosition(range.end, QTextCursor::KeepAnchor);
		edit.setCharFormat(range.format);
	}
	edit.endEditBlock();
}


NoteEditor::NoteEditor(QWidget *parent) :
	QTextEdit(parent)
{
	setObjectName(QStringLiteral("noteEditor"));
	setAcceptRichText(true);
	setTabChangesFocus(false);
	setFrameShape(QFrame::NoFrame);

	QFont font = QApplication::font();
	font.setPixelSize(TEXT_SIZE);
	setFont(font);
	document()->setDefaultFont(font);

	// The side margins are part of the page: the I-beam there too (clicks are passed on to the text, see event()).
	setCursor(Qt::IBeamCursor);
	// For the hand over checkboxes and links (see mouseMoveEvent).
	viewport()->setMouseTracking(true);
}

void NoteEditor::loadHtml(const QString &html)
{
	setHtml(html);
	document()->setDocumentMargin(DOCUMENT_MARGIN);
	normalize(document());
	document()->clearUndoRedoStacks();
	document()->setModified(false);
	moveCursor(QTextCursor::Start);
}

QString NoteEditor::saveHtml() const
{
	// Qt writes the document's font on <body>: drop the family and the size, which belong to the theme.
	QString html = toHtml();
	static const QRegularExpression body(QStringLiteral("<body style=\"([^\"]*)\""));
	auto match = body.match(html);
	if (match.hasMatch())
	{
		QString style = match.captured(1);
		static const QRegularExpression font(QStringLiteral("\\s*font-(family|size):[^;]*;"));
		style.remove(font);
		html.replace(match.capturedStart(1), match.capturedLength(1), style);
	}
	return html;
}

void NoteEditor::normalize(QTextDocument *doc) const
{
	QTextCursor edit(doc);
	edit.beginEditBlock();

	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
	{
		QTextBlockFormat bf = block.blockFormat();
		int heading = std::clamp(bf.headingLevel(), 0, 3);
		bf.setHeadingLevel(heading);
		bf.clearBackground();
		bf.clearProperty(QTextFormat::TextIndent);
		setSpacing(bf, heading, block.textList() != nullptr);
		QTextCursor cursor(block);
		cursor.setBlockFormat(bf);
		cursor.setBlockCharFormat(cleanFormat(block.charFormat(), heading));
	}

	QTextCursor all(doc);
	all.select(QTextCursor::Document);
	changeCharacters(all, [](QTextCharFormat &fmt, const QTextBlock &block) {
		fmt = cleanFormat(fmt, std::clamp(block.blockFormat().headingLevel(), 0, 3));
	});

	edit.endEditBlock();
}

void NoteEditor::recolorLinks()
{
	// Only the links whose colour is not the theme's.
	QColor colour = Theme::color(ThemeRole::AccentInk);
	bool stale = false;
	for (QTextBlock block = document()->begin(); block.isValid() && !stale; block = block.next())
	{
		for (auto it = block.begin(); !it.atEnd(); ++it)
		{
			auto fmt = it.fragment().charFormat();
			if (fmt.isAnchor() && fmt.foreground().color() != colour)
			{
				stale = true;
				break;
			}
		}
	}
	if (!stale)
		return;

	bool modified = document()->isModified();
	m_restyling = true;
	QTextCursor all(document());
	all.select(QTextCursor::Document);
	changeCharacters(all, [](QTextCharFormat &fmt, const QTextBlock &) {
		if (fmt.isAnchor() && !fmt.anchorHref().isEmpty())
			setLinkFormat(fmt, fmt.anchorHref());
	});
	document()->setModified(modified);
	m_restyling = false;
}


// ─────────────────────────────────────────────────
//  Page
// ─────────────────────────────────────────────────

void NoteEditor::updatePageMargins()
{
	// The column starts at the left, like the text of other views; in a wider view, the free space is on the right
	// (outside the viewport, so that lines wrap at the column's width).
	int right = std::max(0, contentsRect().width() - PAGE_LEFT - TextWidth - 2 * DOCUMENT_MARGIN);
	if (viewportMargins() != QMargins(PAGE_LEFT, 0, right, 0))
		setViewportMargins(PAGE_LEFT, 0, right, 0);
}

void NoteEditor::resizeEvent(QResizeEvent *e)
{
	updatePageMargins();
	QTextEdit::resizeEvent(e);
}

bool NoteEditor::event(QEvent *e)
{
	// The mouse in the side margins (outside the viewport): passed on to the text, at the nearest point, so that a
	// click there places the cursor and a drag selects, as in the page itself.
	switch (e->type())
	{
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseMove:
		{
			auto *me = static_cast<QMouseEvent *>(e);
			QRect area = viewport()->geometry();
			QPointF pos = me->position();
			pos.setX(std::clamp(pos.x(), qreal(area.left()), qreal(area.right())));
			pos.setY(std::clamp(pos.y(), qreal(area.top()), qreal(area.bottom())));
			QMouseEvent forwarded(me->type(), pos - area.topLeft(), me->globalPosition(), me->button(), me->buttons(),
			                      me->modifiers());
			QApplication::sendEvent(viewport(), &forwarded);
			return true;
		}
		default:
			break;
	}
	return QTextEdit::event(e);
}

bool NoteEditor::viewportEvent(QEvent *e)
{
	// The address of a link, and how to open it.
	if (e->type() == QEvent::ToolTip)
	{
		auto *he = static_cast<QHelpEvent *>(e);
		QString href = anchorAt(he->pos());
		if (!href.isEmpty())
		{
			QToolTip::showText(he->globalPos(), tr("%1\nCtrl+click to open the link").arg(href), viewport());
			return true;
		}
		QToolTip::hideText();
	}
	return QTextEdit::viewportEvent(e);
}


// ─────────────────────────────────────────────────
//  Keyboard and mouse
// ─────────────────────────────────────────────────

void NoteEditor::keyPressEvent(QKeyEvent *e)
{
	bool enter = (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & Qt::ShiftModifier);
	if (enter)
	{
		// Enter at the end of a heading: the next paragraph is normal text.
		QTextCursor cursor = textCursor();
		if (cursor.blockFormat().headingLevel() > 0 && cursor.atBlockEnd() && !cursor.hasSelection())
		{
			QTextBlockFormat bf;
			setSpacing(bf, 0, false);
			cursor.insertBlock(bf, QTextCharFormat());
			setTextCursor(cursor);
			ensureCursorVisible();
			return;
		}

		QTextEdit::keyPressEvent(e);

		// A new item of a checklist is not ticked (Qt copies the format of the item where Enter was pressed).
		cursor = textCursor();
		QTextBlockFormat bf = cursor.blockFormat();
		if (cursor.currentList() && bf.marker() == QTextBlockFormat::MarkerType::Checked)
		{
			bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
			cursor.joinPreviousEditBlock();
			cursor.setBlockFormat(bf);
			cursor.endEditBlock();
		}
		return;
	}

	QTextEdit::keyPressEvent(e);
}

QTextBlock NoteEditor::checkboxAt(const QPoint &pos) const
{
	QTextBlock block = cursorForPosition(pos).block();
	if (!block.isValid() || !block.textList() || block.blockFormat().marker() == QTextBlockFormat::MarkerType::NoMarker)
		return {};

	// The box is drawn left of the text of the item's first line.
	QRect first = cursorRect(QTextCursor(block));
	if (pos.y() < first.top() || pos.y() > first.bottom())
		return {};
	if (pos.x() < first.left() && pos.x() >= first.left() - 28)
		return block;
	return {};
}

void NoteEditor::mousePressEvent(QMouseEvent *e)
{
	QPoint pos = e->position().toPoint();
	if (e->button() == Qt::LeftButton)
	{
		// A click on the box of a checklist item ticks it or unticks it.
		QTextBlock box = checkboxAt(pos);
		if (box.isValid())
		{
			QTextBlockFormat bf = box.blockFormat();
			bool checked = bf.marker() == QTextBlockFormat::MarkerType::Checked;
			bf.setMarker(checked ? QTextBlockFormat::MarkerType::Unchecked : QTextBlockFormat::MarkerType::Checked);
			QTextCursor(box).setBlockFormat(bf);
			e->accept();
			return;
		}

		m_pressed_link = (e->modifiers() & Qt::ControlModifier) ? anchorAt(pos) : QString();
		if (!m_pressed_link.isEmpty())
		{
			e->accept();
			return;
		}
	}
	QTextEdit::mousePressEvent(e);
}

void NoteEditor::mouseReleaseEvent(QMouseEvent *e)
{
	QString link = std::exchange(m_pressed_link, QString());
	if (!link.isEmpty())
	{
		if (anchorAt(e->position().toPoint()) == link)
			emit linkActivated(link);
		e->accept();
		return;
	}
	QTextEdit::mouseReleaseEvent(e);
}

void NoteEditor::mouseMoveEvent(QMouseEvent *e)
{
	QPoint pos = e->position().toPoint();
	bool hand = checkboxAt(pos).isValid() || ((e->modifiers() & Qt::ControlModifier) && !anchorAt(pos).isEmpty());
	viewport()->setCursor(hand ? Qt::PointingHandCursor : Qt::IBeamCursor);
	QTextEdit::mouseMoveEvent(e);
}

void NoteEditor::insertFromMimeData(const QMimeData *source)
{
	// Rich text keeps its structure, but not its fonts, sizes and colours: black text pasted from a web page would be
	// unreadable in the dark theme, and every paste would bring another font.
	if (source->hasHtml())
	{
		QTextDocument pasted;
		pasted.setDefaultFont(document()->defaultFont());
		pasted.setHtml(source->html());
		normalize(&pasted);
		textCursor().insertFragment(QTextDocumentFragment(&pasted));
		ensureCursorVisible();
		return;
	}
	QTextEdit::insertFromMimeData(source);
}


// ─────────────────────────────────────────────────
//  Formatting
// ─────────────────────────────────────────────────

QList<QTextBlock> NoteEditor::selectedBlocks() const
{
	QTextCursor cursor = textCursor();
	QList<QTextBlock> blocks;
	QTextBlock last = document()->findBlock(cursor.selectionEnd());
	for (QTextBlock block = document()->findBlock(cursor.selectionStart()); block.isValid(); block = block.next())
	{
		blocks.append(block);
		if (block == last)
			break;
	}
	return blocks;
}

void NoteEditor::setHeading(int level)
{
	level = std::clamp(level, 0, 3);
	QTextCursor edit = textCursor();
	edit.beginEditBlock();
	for (const auto &block : selectedBlocks())
	{
		QTextBlockFormat bf = block.blockFormat();
		bf.setHeadingLevel(level);
		setSpacing(bf, level, block.textList() != nullptr);
		QTextCursor cursor(block);
		cursor.setBlockFormat(bf);

		QTextCharFormat cf = block.charFormat();
		setHeadingCharacters(cf, level);
		if (level == 0)
			cf.setFontWeight(QFont::Normal);
		cursor.setBlockCharFormat(cf);

		cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
		changeCharacters(cursor, [level](QTextCharFormat &fmt, const QTextBlock &) {
			setHeadingCharacters(fmt, level);
			if (level == 0)
				fmt.setFontWeight(QFont::Normal);
		});
	}
	edit.endEditBlock();

	// What is typed next takes the style too.
	QTextCharFormat next = currentCharFormat();
	setHeadingCharacters(next, level);
	if (level == 0)
		next.setFontWeight(QFont::Normal);
	setCurrentCharFormat(next);
}

static NoteEditor::ListKind listKind(const QTextBlock &block)
{
	auto *list = block.textList();
	if (!list)
		return NoteEditor::ListKind::None;
	if (block.blockFormat().marker() != QTextBlockFormat::MarkerType::NoMarker)
		return NoteEditor::ListKind::Checklist;
	switch (list->format().style())
	{
		case QTextListFormat::ListDecimal:
		case QTextListFormat::ListLowerAlpha:
		case QTextListFormat::ListUpperAlpha:
		case QTextListFormat::ListLowerRoman:
		case QTextListFormat::ListUpperRoman:
			return NoteEditor::ListKind::Numbered;
		default:
			return NoteEditor::ListKind::Bullet;
	}
}

NoteEditor::ListKind NoteEditor::currentListKind() const
{
	return listKind(textCursor().block());
}

void NoteEditor::toggleList(ListKind kind)
{
	QTextCursor cursor = textCursor();
	auto blocks = selectedBlocks();
	cursor.beginEditBlock();

	if (currentListKind() == kind)
	{
		// Out of the list: normal paragraphs again.
		for (const auto &block : blocks)
		{
			if (auto *list = block.textList())
				list->remove(block);
			QTextBlockFormat bf = block.blockFormat();
			bf.setIndent(0);
			bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
			setSpacing(bf, std::clamp(bf.headingLevel(), 0, 3), false);
			QTextCursor(block).setBlockFormat(bf);
		}
	}
	else
	{
		auto style = kind == ListKind::Numbered ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc;
		QTextList *list = blocks.first().textList();
		if (list)
		{
			// Another kind of list: the whole list changes.
			auto lf = list->format();
			lf.setStyle(style);
			list->setFormat(lf);
			blocks.clear();
			for (int i = 0; i < list->count(); i++)
				blocks.append(list->item(i));
		}
		else
		{
			QTextListFormat lf;
			lf.setStyle(style);
			lf.setIndent(1);
			cursor.createList(lf);
		}

		for (const auto &block : blocks)
		{
			QTextBlockFormat bf = block.blockFormat();
			if (kind != ListKind::Checklist)
				bf.setMarker(QTextBlockFormat::MarkerType::NoMarker);
			else if (bf.marker() == QTextBlockFormat::MarkerType::NoMarker)
				bf.setMarker(QTextBlockFormat::MarkerType::Unchecked);
			setSpacing(bf, std::clamp(bf.headingLevel(), 0, 3), true);
			QTextCursor(block).setBlockFormat(bf);
		}
	}

	cursor.endEditBlock();
}

bool NoteEditor::isCode() const
{
	return isCodeFormat(currentCharFormat());
}

void NoteEditor::toggleCode()
{
	bool code = !isCode();
	QTextCursor cursor = textCursor();
	if (cursor.hasSelection())
	{
		changeCharacters(cursor, [code](QTextCharFormat &fmt, const QTextBlock &) { setCodeFormat(fmt, code); });
	}
	QTextCharFormat next = currentCharFormat();
	setCodeFormat(next, code);
	setCurrentCharFormat(next);
}

void NoteEditor::clearFormatting()
{
	auto plain = [](QTextCharFormat &fmt, const QTextBlock &block) {
		QTextCharFormat clean;
		setHeadingCharacters(clean, std::clamp(block.blockFormat().headingLevel(), 0, 3));
		if (fmt.isAnchor() && !fmt.anchorHref().isEmpty())
			setLinkFormat(clean, fmt.anchorHref());
		fmt = clean;
	};

	QTextCursor cursor = textCursor();
	if (cursor.hasSelection())
		changeCharacters(cursor, plain);
	QTextCharFormat next = currentCharFormat();
	plain(next, cursor.block());
	setCurrentCharFormat(next);
}

QString NoteEditor::currentLink() const
{
	QTextCursor cursor = textCursor();
	QString href = cursor.charFormat().anchorHref();
	if (href.isEmpty() && !cursor.hasSelection() && !cursor.atBlockEnd())
	{
		// The character after the cursor (the cursor's format is the one before it).
		cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
		href = cursor.charFormat().anchorHref();
	}
	return href;
}

void NoteEditor::setLink(const QString &url)
{
	QTextCursor cursor = textCursor();
	if (!cursor.hasSelection())
	{
		QString href = currentLink();
		if (!href.isEmpty())
		{
			// The cursor is in a link: the whole link changes. Its extent is the run of characters with its address.
			int pos = cursor.position();
			QTextBlock block = cursor.block();
			int start = pos, end = pos;
			for (auto it = block.begin(); !it.atEnd(); ++it)
			{
				QTextFragment fragment = it.fragment();
				int from = fragment.position(), to = from + fragment.length();
				if (fragment.charFormat().anchorHref() == href && from <= pos && pos <= to)
				{
					start = from;
					end = to;
				}
			}
			cursor.setPosition(start);
			cursor.setPosition(end, QTextCursor::KeepAnchor);
		}
		else if (!url.isEmpty())
		{
			// No text to turn into a link: the address is the text.
			QTextCharFormat fmt = currentCharFormat();
			setLinkFormat(fmt, url);
			cursor.insertText(url, fmt);
			// What is typed next is not part of the link.
			setLinkFormat(fmt, QString());
			setTextCursor(cursor);
			setCurrentCharFormat(fmt);
			return;
		}
		else
		{
			return;
		}
	}

	changeCharacters(cursor, [&url](QTextCharFormat &fmt, const QTextBlock &) { setLinkFormat(fmt, url); });
}

} // namespace phonometrica
