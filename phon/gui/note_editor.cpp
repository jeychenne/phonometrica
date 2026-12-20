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
#include <QPainter>
#include <QTextDocument>
#include <QAbstractTextDocumentLayout>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocumentFragment>
#include <QTextList>
#include <QTextTable>
#include <QToolTip>
#include <phon/gui/note_editor.hpp>
#include <phon/gui/note_image.hpp>
#include <phon/gui/note_markdown.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

// Space around the text, inside the page.
static constexpr int DOCUMENT_MARGIN = 28;

// Space left of the page: the text starts 48 px from the left edge of the view.
static constexpr int PAGE_LEFT = 20;

// Size of the text of a note, in pixels (headings are larger, see setCharacters).
static constexpr int TEXT_SIZE = 14;

// Indentation of a block quote, per level.
static constexpr int QUOTE_INDENT = 24;

// Space above and below a code block (its lines have none between them).
static constexpr int CODE_MARGIN = 6;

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
		// Headings 4 to 6 (from Markdown written elsewhere) look like heading 3.
		static const int top[] = { 0, 22, 18, 14 };
		static const int bottom[] = { 0, 8, 6, 4 };
		fmt.setTopMargin(top[std::min(heading, 3)]);
		fmt.setBottomMargin(bottom[std::min(heading, 3)]);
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

// Headings are bold and larger than the text: +3, +2 and +1 steps of 20 % (as Qt reads <h1> to <h3>); headings 4 to 6
// look like heading 3.
static void setHeadingCharacters(QTextCharFormat &fmt, int heading)
{
	if (heading > 0)
	{
		fmt.setProperty(QTextFormat::FontSizeAdjustment, std::max(1, 4 - heading));
		fmt.setFontWeight(BOLD);
	}
	else
	{
		fmt.clearProperty(QTextFormat::FontSizeAdjustment);
	}
}

// What is kept of a character format is what Markdown can say: bold, italic, strikethrough, links and inline code.
// Underline (except on links, which the editor underlines), super- and subscript and small capitals go, so that the
// page shows what is saved. The font, its size and the colours come from the theme.
static QTextCharFormat cleanFormat(QTextCharFormat fmt, int heading)
{
	bool code = isCodeFormat(fmt);
	for (int property : { QTextFormat::FontPointSize, QTextFormat::FontPixelSize, QTextFormat::FontSizeAdjustment,
	                      QTextFormat::FontLetterSpacing, QTextFormat::FontLetterSpacingType,
	                      QTextFormat::FontWordSpacing, QTextFormat::FontStretch, QTextFormat::TextUnderlineColor,
	                      QTextFormat::TextOutline, QTextFormat::FontUnderline, QTextFormat::TextUnderlineStyle,
	                      QTextFormat::TextVerticalAlignment, QTextFormat::FontCapitalization })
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


// The block format of a line of a code block: no space between the lines of the block, space around it, the background
// of cards. It depends on whether the lines before and after belong to a code block.
static void setCodeLineFormat(QTextBlockFormat &bf, const QTextBlock &block)
{
	bool code_before = block.previous().isValid() && note_markdown::isCodeBlock(block.previous().blockFormat());
	bool code_after = block.next().isValid() && note_markdown::isCodeBlock(block.next().blockFormat());
	bf.setTopMargin(code_before ? 0 : CODE_MARGIN);
	bf.setBottomMargin(code_after ? 0 : CODE_MARGIN);
	// With extra line height, the background would leave a gap between the lines.
	bf.setLineHeight(100, QTextBlockFormat::SingleHeight);
	bf.setNonBreakableLines(true);
	bf.setBackground(Theme::color(ThemeRole::Raised));
}

// Restyle the lines of code around `block` (after Enter in a code block, the spacing of the lines depends on their
// neighbours).
static void updateCodeLines(const QTextBlock &block)
{
	for (QTextBlock b : { block.previous(), block, block.next() })
	{
		if (!b.isValid() || !note_markdown::isCodeBlock(b.blockFormat()))
			continue;
		QTextBlockFormat bf = b.blockFormat();
		setCodeLineFormat(bf, b);
		QTextCursor cursor(b);
		cursor.joinPreviousEditBlock();
		cursor.setBlockFormat(bf);
		cursor.endEditBlock();
	}
}

static void clearCodeBlock(QTextBlockFormat &bf)
{
	bf.clearProperty(QTextFormat::BlockCodeFence);
	bf.clearProperty(QTextFormat::BlockCodeLanguage);
	bf.setNonBreakableLines(false);
	bf.clearBackground();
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
	document()->documentLayout()->registerHandler(note_markdown::ImageObject, new NoteImageHandler(this));

	// For the hand over checkboxes and links (see mouseMoveEvent).
	viewport()->setMouseTracking(true);
}

void NoteEditor::load(const QString &text)
{
	m_unsupported.clear();
	if (note_markdown::isLegacyHtml(text))
	{
		// A note written by Phonometrica 0.9: it is saved in Markdown next time.
		setHtml(text);
	}
	else
	{
		QByteArray bytes = text.toUtf8();
		auto tree = markdown::parse(std::string_view(bytes.constData(), size_t(bytes.size())));
		m_unsupported = note_markdown::unsupportedFeatures(tree);
		note_markdown::toDocument(tree, document());
	}
	finishLoading();
}

void NoteEditor::display(const QString &text, const QString &folder)
{
	QByteArray bytes = text.toUtf8();
	auto tree = markdown::parse(std::string_view(bytes.constData(), size_t(bytes.size())));
	m_unsupported = note_markdown::unsupportedFeatures(tree);
	note_markdown::display(tree, document(), folder);
	finishLoading();
}

void NoteEditor::finishLoading()
{
	document()->setDocumentMargin(DOCUMENT_MARGIN);
	normalize(document());
	styleTables();
	document()->clearUndoRedoStacks();
	document()->setModified(false);
	moveCursor(QTextCursor::Start);
}

QString NoteEditor::saveMarkdown() const
{
	auto text = markdown::write(note_markdown::fromDocument(document()));
	return QString::fromUtf8(text.data(), int(text.size()));
}

void NoteEditor::normalize(QTextDocument *doc) const
{
	QTextCursor edit(doc);
	edit.beginEditBlock();

	auto clean = [](const QTextCharFormat &fmt, const QTextBlock &block) {
		bool code = note_markdown::isCodeBlock(block.blockFormat());
		QTextCharFormat result = cleanFormat(fmt, code ? 0 : std::clamp(block.blockFormat().headingLevel(), 0, 6));
		if (code)
			setCodeFormat(result, true);
		return result;
	};

	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
	{
		QTextBlockFormat bf = block.blockFormat();
		bool code = note_markdown::isCodeBlock(bf);
		int heading = code ? 0 : std::clamp(bf.headingLevel(), 0, 6);
		bf.setHeadingLevel(heading);
		bf.clearBackground();
		bf.clearProperty(QTextFormat::TextIndent);
		setSpacing(bf, heading, block.textList() != nullptr);
		// Indentation is only kept for block quotes (pasted text may bring other margins).
		int quote = note_markdown::quoteLevel(bf);
		bf.setLeftMargin(quote > 0 ? quote * QUOTE_INDENT : 0);
		bf.setRightMargin(0);
		if (code)
			setCodeLineFormat(bf, block);
		QTextCursor cursor(block);
		if (cursor.currentTable())
		{
			// The cells of a table have their own padding.
			bf.setTopMargin(0);
			bf.setBottomMargin(0);
			bf.setLineHeight(125, QTextBlockFormat::ProportionalHeight);
		}
		// A proportional line height would add a blank as large as half the image.
		for (auto it = block.begin(); !it.atEnd(); ++it)
		{
			if (it.fragment().charFormat().objectType() == note_markdown::ImageObject)
				bf.setLineHeight(100, QTextBlockFormat::SingleHeight);
		}
		cursor.setBlockFormat(bf);
	}

	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
		QTextCursor(block).setBlockCharFormat(clean(block.charFormat(), block));

	QTextCursor all(doc);
	all.select(QTextCursor::Document);
	changeCharacters(all, [&clean](QTextCharFormat &fmt, const QTextBlock &block) { fmt = clean(fmt, block); });

	edit.endEditBlock();
}

void NoteEditor::styleTables()
{
	for (auto *frame : document()->rootFrame()->childFrames())
	{
		auto *table = qobject_cast<QTextTable *>(frame);
		if (!table)
			continue;
		QTextTableFormat tf = table->format();
		tf.setBorderCollapse(true);
		tf.setBorder(1);
		tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
		tf.setBorderBrush(Theme::color(ThemeRole::BorderStrong));
		tf.setCellSpacing(0);
		tf.setCellPadding(6);
		tf.setTopMargin(8);
		tf.setBottomMargin(8);
		tf.setLeftMargin(tf.intProperty(QTextFormat::BlockQuoteLevel) * QUOTE_INDENT);
		table->setFormat(tf);
		for (int c = 0; c < table->columns(); c++)
		{
			auto cell = table->cellAt(0, c);
			QTextCharFormat cf = cell.format();
			cf.setBackground(Theme::color(ThemeRole::Raised));
			cell.setFormat(cf);
		}
	}
}

QTextCursor NoteEditor::findText(const QString &text, bool regex, bool case_sensitive, const QTextCursor &from) const
{
	if (regex)
	{
		QRegularExpression re(text, case_sensitive ? QRegularExpression::NoPatternOption
		                                           : QRegularExpression::CaseInsensitiveOption);
		if (!re.isValid())
			return {};
		QTextCursor found = document()->find(re, from);
		// An empty match (e.g. "x*") would never move on.
		return (found.isNull() || found.selectedText().isEmpty()) ? QTextCursor() : found;
	}
	QTextDocument::FindFlags flags;
	if (case_sensitive)
		flags |= QTextDocument::FindCaseSensitively;
	return document()->find(text, from, flags);
}

bool NoteEditor::scrollToHeading(const QString &anchor)
{
	QHash<QString, int> seen;
	for (QTextBlock block = document()->begin(); block.isValid(); block = block.next())
	{
		if (block.blockFormat().headingLevel() <= 0)
			continue;
		// Lower case, without punctuation, with a hyphen for each space; a number for a heading that is repeated.
		QString slug;
		for (QChar c : block.text().toLower())
		{
			if (c.isLetterOrNumber() || c.isMark() || c == QLatin1Char('-') || c == QLatin1Char('_'))
				slug += c;
			else if (c.isSpace())
				slug += QLatin1Char('-');
		}
		int count = seen[slug]++;
		if (count > 0)
			slug += QStringLiteral("-%1").arg(count);
		if (slug.compare(anchor, Qt::CaseInsensitive) == 0)
		{
			setTextCursor(QTextCursor(block));
			auto top = document()->documentLayout()->blockBoundingRect(block).top();
			verticalScrollBar()->setValue(int(top) - DOCUMENT_MARGIN / 2);
			return true;
		}
	}
	return false;
}

void NoteEditor::recolorLinks()
{
	bool modified = document()->isModified();
	m_restyling = true;
	styleTables();

	// The background of code blocks.
	QColor code_background = Theme::color(ThemeRole::Raised);
	for (QTextBlock block = document()->begin(); block.isValid(); block = block.next())
	{
		QTextBlockFormat bf = block.blockFormat();
		if (note_markdown::isCodeBlock(bf) && bf.background().color() != code_background)
		{
			bf.setBackground(code_background);
			QTextCursor(block).setBlockFormat(bf);
		}
	}

	document()->setModified(modified);
	m_restyling = false;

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

void NoteEditor::paintEvent(QPaintEvent *e)
{
	QTextEdit::paintEvent(e);

	// Block quotes: a bar left of the text, one per level.
	QPainter painter(viewport());
	painter.setPen(QPen(Theme::color(ThemeRole::BorderStrong), 2));
	auto *layout = document()->documentLayout();
	QPointF offset(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
	for (QTextBlock block = document()->begin(); block.isValid(); block = block.next())
	{
		int level = note_markdown::quoteLevel(block.blockFormat());
		if (level <= 0)
			continue;
		QRectF r = layout->blockBoundingRect(block).translated(offset);
		if (r.top() > e->rect().bottom())
			break;
		if (r.bottom() < e->rect().top())
			continue;
		for (int k = 0; k < level; k++)
		{
			qreal x = r.left() + k * QUOTE_INDENT + 7;
			painter.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
		}
	}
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
			QToolTip::showText(he->globalPos(), isReadOnly() ? href : tr("%1\nCtrl+click to open the link").arg(href),
			                   viewport());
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
	if (isReadOnly())
	{
		QTextEdit::keyPressEvent(e);
		return;
	}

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

		// Enter on an empty line of a code block ends the block: the line becomes normal text.
		if (note_markdown::isCodeBlock(cursor.blockFormat()) && cursor.block().text().isEmpty() && !cursor.hasSelection())
		{
			QTextBlockFormat bf = cursor.blockFormat();
			clearCodeBlock(bf);
			setSpacing(bf, 0, false);
			cursor.beginEditBlock();
			cursor.setBlockFormat(bf);
			QTextCharFormat cf;
			cursor.setBlockCharFormat(cf);
			cursor.endEditBlock();
			setTextCursor(cursor);
			setCurrentCharFormat(cf);
			updateCodeLines(cursor.block());
			return;
		}

		QTextEdit::keyPressEvent(e);

		// A new line of a code block: the spacing of the lines depends on their neighbours.
		if (note_markdown::isCodeBlock(textCursor().blockFormat()))
			updateCodeLines(textCursor().block());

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
		QTextBlock box = isReadOnly() ? QTextBlock() : checkboxAt(pos);
		if (box.isValid())
		{
			QTextBlockFormat bf = box.blockFormat();
			bool checked = bf.marker() == QTextBlockFormat::MarkerType::Checked;
			bf.setMarker(checked ? QTextBlockFormat::MarkerType::Unchecked : QTextBlockFormat::MarkerType::Checked);
			QTextCursor(box).setBlockFormat(bf);
			e->accept();
			return;
		}

		m_pressed_link = (isReadOnly() || (e->modifiers() & Qt::ControlModifier)) ? anchorAt(pos) : QString();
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
	bool hand = (!isReadOnly() && checkboxAt(pos).isValid()) || ((isReadOnly() || (e->modifiers() & Qt::ControlModifier)) && !anchorAt(pos).isEmpty());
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
	level = std::clamp(level, 0, 6);
	QTextCursor edit = textCursor();
	edit.beginEditBlock();
	for (const auto &block : selectedBlocks())
	{
		QTextBlockFormat bf = block.blockFormat();
		bool was_code = note_markdown::isCodeBlock(bf);
		if (was_code)
			clearCodeBlock(bf);
		bf.setHeadingLevel(level);
		setSpacing(bf, level, block.textList() != nullptr);
		QTextCursor cursor(block);
		cursor.setBlockFormat(bf);

		QTextCharFormat cf = block.charFormat();
		setHeadingCharacters(cf, level);
		if (level == 0)
			cf.setFontWeight(QFont::Normal);
		if (was_code)
			setCodeFormat(cf, false);
		cursor.setBlockCharFormat(cf);

		cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
		changeCharacters(cursor, [level, was_code](QTextCharFormat &fmt, const QTextBlock &) {
			setHeadingCharacters(fmt, level);
			if (level == 0)
				fmt.setFontWeight(QFont::Normal);
			if (was_code)
				setCodeFormat(fmt, false);
		});
		if (was_code)
			updateCodeLines(block);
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
