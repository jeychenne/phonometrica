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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <QCoreApplication>
#include <QDir>
#include <QFont>
#include <QImage>
#include <QImageReader>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTextTable>
#include <QUrl>
#include <phon/gui/note_markdown.hpp>

namespace phonometrica::note_markdown {

using markdown::Node;
using markdown::NodeType;

static QString toQString(const String &s)
{
	return QString::fromUtf8(s.data(), int(s.size()));
}

static String toString(const QString &s)
{
	QByteArray bytes = s.toUtf8();
	return String(bytes.constData(), intptr_t(bytes.size()));
}

bool isLegacyHtml(const QString &text)
{
	QStringView head = QStringView(text).left(1024).trimmed();
	return head.startsWith(u"<!DOCTYPE HTML", Qt::CaseInsensitive) || head.startsWith(u"<html", Qt::CaseInsensitive) ||
	       head.contains(u"name=\"qrichtext\"");
}

bool isCodeBlock(const QTextBlockFormat &fmt)
{
	return fmt.hasProperty(QTextFormat::BlockCodeFence);
}

bool isRule(const QTextBlockFormat &fmt)
{
	return fmt.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth);
}

int quoteLevel(const QTextBlockFormat &fmt)
{
	return fmt.intProperty(QTextFormat::BlockQuoteLevel);
}


// ─────────────────────────────────────────────────
//  What the editor cannot keep
// ─────────────────────────────────────────────────

static void collectUnsupported(const Node &node, QStringList &out)
{
	auto add = [&out](const char *what) {
		QString s = QCoreApplication::translate("NoteMarkdown", what);
		if (!out.contains(s))
			out.append(s);
	};

	switch (node.type)
	{
		case NodeType::Table:
			add("tables");
			return;
		case NodeType::Image:
			add("images");
			return;
		case NodeType::HtmlBlock:
		case NodeType::HtmlInline:
			add("HTML");
			return;
		case NodeType::Unknown:
			add("footnotes or other extensions");
			return;
		case NodeType::Item:
		{
			// An item is a line of text (a paragraph), possibly followed by nested lists.
			for (size_t i = 0; i < node.children.size(); i++)
			{
				auto t = node.children[i].type;
				if (!(t == NodeType::List || (i == 0 && t == NodeType::Paragraph)))
				{
					add("list items with several paragraphs or other blocks");
					break;
				}
			}
			break;
		}
		default:
			break;
	}
	for (auto &c : node.children)
		collectUnsupported(c, out);
}

QStringList unsupportedFeatures(const Node &document)
{
	QStringList out;
	collectUnsupported(document, out);
	return out;
}


// ─────────────────────────────────────────────────
//  Markdown → document
// ─────────────────────────────────────────────────

namespace {

class DocumentBuilder
{
public:

	// `folder` is null for a document to edit, and the folder of the images for a document to read.
	DocumentBuilder(QTextDocument *doc, const QString *folder) : m_cursor(doc), m_folder(folder) { }

	void blocks(const std::vector<Node> &nodes, int quote)
	{
		for (auto &n : nodes)
			block(n, quote);
	}

private:

	QTextBlockFormat baseFormat(int quote) const
	{
		QTextBlockFormat bf;
		if (quote > 0)
			bf.setProperty(QTextFormat::BlockQuoteLevel, quote);
		return bf;
	}

	// Start a block (the first block of the document already exists).
	void newBlock(const QTextBlockFormat &bf)
	{
		if (m_first)
		{
			m_cursor.setBlockFormat(bf);
			m_cursor.setBlockCharFormat(QTextCharFormat());
			m_first = false;
		}
		else
		{
			m_cursor.insertBlock(bf, QTextCharFormat());
		}
	}

	void block(const Node &n, int quote)
	{
		switch (n.type)
		{
			case NodeType::Paragraph:
				newBlock(baseFormat(quote));
				inlines(n.children, QTextCharFormat());
				break;
			case NodeType::Heading:
			{
				QTextBlockFormat bf = baseFormat(quote);
				bf.setHeadingLevel(std::clamp(n.level, 1, 6));
				newBlock(bf);
				inlines(n.children, QTextCharFormat());
				break;
			}
			case NodeType::ThematicBreak:
			{
				QTextBlockFormat bf = baseFormat(quote);
				bf.setProperty(QTextFormat::BlockTrailingHorizontalRulerWidth,
				               QTextLength(QTextLength::PercentageLength, 100));
				newBlock(bf);
				break;
			}
			case NodeType::CodeBlock:
			{
				QTextBlockFormat bf = baseFormat(quote);
				bf.setProperty(QTextFormat::BlockCodeFence, QString(QLatin1Char('`')));
				if (!n.info.empty())
					bf.setProperty(QTextFormat::BlockCodeLanguage, toQString(n.info));
				bf.setNonBreakableLines(true);
				QTextCharFormat code;
				code.setFontFixedPitch(true);
				QString text = toQString(n.text);
				if (text.endsWith(QLatin1Char('\n')))
					text.chop(1);
				for (const QString &line : text.split(QLatin1Char('\n')))
				{
					newBlock(bf);
					m_cursor.insertText(line, code);
				}
				break;
			}
			case NodeType::BlockQuote:
				blocks(n.children, quote + 1);
				break;
			case NodeType::List:
				list(n, quote, 1);
				break;
			case NodeType::Table:
				if (m_folder)
				{
					table(n, quote);
					break;
				}
				// The editor has no tables: one line per row.
				for (auto &row : n.children)
				{
					newBlock(baseFormat(quote));
					bool first = true;
					for (auto &cell : row.children)
					{
						if (!first)
							m_cursor.insertText(QStringLiteral(" | "));
						first = false;
						inlines(cell.children, QTextCharFormat());
					}
				}
				break;
			case NodeType::HtmlBlock:
			{
				QString text = toQString(n.text).trimmed();
				if (m_folder && isComment(text))
					break;
				for (const QString &line : text.split(QLatin1Char('\n')))
				{
					newBlock(baseFormat(quote));
					m_cursor.insertText(line);
				}
				break;
			}
			default:
				newBlock(baseFormat(quote));
				m_cursor.insertText(toQString(n.text));
				break;
		}
	}

	static bool isComment(const QString &html)
	{
		return html.startsWith(QLatin1String("<!--")) && html.endsWith(QLatin1String("-->"));
	}

	void table(const Node &n, int quote)
	{
		int rows = int(n.children.size()), columns = int(n.alignments.size());
		for (auto &row : n.children)
			columns = std::max(columns, int(row.children.size()));
		if (rows == 0 || columns == 0)
			return;

		// The structure only: borders, colours and spacing are NoteEditor's.
		QTextTableFormat tf;
		tf.setHeaderRowCount(1);
		if (quote > 0)
			tf.setProperty(QTextFormat::BlockQuoteLevel, quote);
		// The block that follows the table exists already: the next block of the document goes there.
		QTextTable *table = m_cursor.insertTable(rows, columns, tf);
		for (int r = 0; r < rows; r++)
		{
			auto &cells = n.children[size_t(r)].children;
			for (int c = 0; c < columns; c++)
			{
				m_cursor = table->cellAt(r, c).firstCursorPosition();
				QTextBlockFormat bf;
				auto alignment = c < int(n.alignments.size()) ? n.alignments[size_t(c)] : markdown::Alignment::None;
				if (alignment == markdown::Alignment::Center)
					bf.setAlignment(Qt::AlignHCenter);
				else if (alignment == markdown::Alignment::Right)
					bf.setAlignment(Qt::AlignRight);
				m_cursor.setBlockFormat(bf);
				QTextCharFormat fmt;
				if (r == 0)
					fmt.setFontWeight(QFont::DemiBold);
				if (c < int(cells.size()))
					inlines(cells[size_t(c)].children, fmt);
			}
		}
		m_cursor.setPosition(table->lastPosition() + 1);
		m_first = true;
	}

	// An image, or its description if it cannot be shown.
	void image(const Node &n, const QTextCharFormat &fmt)
	{
		QString address = toQString(n.url);
		QUrl url(address);
		bool remote = url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https");
		if (!remote)
		{
			QString path = url.isLocalFile() ? url.toLocalFile() : QUrl::fromPercentEncoding(address.toUtf8());
			if (QDir::isRelativePath(path))
				path = QDir(*m_folder).filePath(path);
			QImageReader reader(path);
			reader.setAutoTransform(true); // the orientation of a photograph
			// A vector image is drawn at twice its size, so that it is sharp on every screen.
			bool vector = reader.format().startsWith("svg");
			if (vector && reader.size().isValid())
				reader.setScaledSize(reader.size() * 2);
			QImage picture = reader.read();
			if (vector)
				picture.setDevicePixelRatio(2);
			if (!picture.isNull())
			{
				QTextCharFormat f = fmt;
				f.setObjectType(ImageObject);
				f.setProperty(ImageProperty, picture);
				f.setVerticalAlignment(QTextCharFormat::AlignBottom);
				if (!n.title.empty())
					f.setToolTip(toQString(n.title));
				m_cursor.insertText(QString(QChar::ObjectReplacementCharacter), f);
				return;
			}
		}
		QTextCharFormat f = fmt;
		f.setFontItalic(true);
		if (remote && !f.isAnchor())
		{
			f.setAnchor(true);
			f.setAnchorHref(address);
		}
		insertText(QStringLiteral("["), f);
		if (n.children.empty())
			insertText(address, f);
		else
			inlines(n.children, f);
		insertText(QStringLiteral("]"), f);
	}

	void list(const Node &n, int quote, int depth)
	{
		QTextListFormat lf;
		lf.setStyle(n.list_type == markdown::ListType::Ordered ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc);
		lf.setIndent(depth);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
		if (n.list_type == markdown::ListType::Ordered)
			lf.setStart(n.start);
#endif
		QTextList *text_list = nullptr;

		for (auto &item : n.children)
		{
			QTextBlockFormat bf = baseFormat(quote);
			if (item.task != markdown::TaskState::None)
			{
				bf.setMarker(item.task == markdown::TaskState::Checked ? QTextBlockFormat::MarkerType::Checked
				                                                       : QTextBlockFormat::MarkerType::Unchecked);
			}
			newBlock(bf);
			if (text_list)
				text_list->add(m_cursor.block());
			else
				text_list = m_cursor.createList(lf);

			size_t next = 0;
			if (!item.children.empty() && item.children.front().type == NodeType::Paragraph)
			{
				inlines(item.children.front().children, QTextCharFormat());
				next = 1;
			}
			for (size_t i = next; i < item.children.size(); i++)
			{
				const Node &child = item.children[i];
				if (child.type == NodeType::List)
					list(child, quote, depth + 1);
				else
					block(child, quote); // not editable (the note is read-only)
			}
		}
	}

	void insertText(const QString &text, const QTextCharFormat &fmt)
	{
		if (!text.isEmpty())
			m_cursor.insertText(text, fmt);
	}

	void inlines(const std::vector<Node> &nodes, const QTextCharFormat &fmt)
	{
		for (auto &n : nodes)
		{
			switch (n.type)
			{
				case NodeType::HtmlInline:
				{
					QString html = toQString(n.text);
					if (m_folder && isComment(html))
						break;
					// The only way to break a line in the cell of a table.
					static const QRegularExpression line_break(QStringLiteral("^<br\\s*/?>$"),
					                                           QRegularExpression::CaseInsensitiveOption);
					if (m_folder && line_break.match(html).hasMatch())
						html = QString(QChar::LineSeparator);
					insertText(html, fmt);
					break;
				}
				case NodeType::Text:
				case NodeType::Unknown:
					insertText(toQString(n.text), fmt);
					break;
				case NodeType::SoftBreak:
					insertText(QStringLiteral(" "), fmt);
					break;
				case NodeType::LineBreak:
					insertText(QString(QChar::LineSeparator), fmt);
					break;
				case NodeType::Code:
				{
					QTextCharFormat code = fmt;
					code.setFontFixedPitch(true);
					insertText(toQString(n.text), code);
					break;
				}
				case NodeType::Emphasis:
				{
					QTextCharFormat f = fmt;
					f.setFontItalic(true);
					inlines(n.children, f);
					break;
				}
				case NodeType::Strong:
				{
					QTextCharFormat f = fmt;
					f.setFontWeight(QFont::DemiBold);
					inlines(n.children, f);
					break;
				}
				case NodeType::Strikethrough:
				{
					QTextCharFormat f = fmt;
					f.setFontStrikeOut(true);
					inlines(n.children, f);
					break;
				}
				case NodeType::Link:
				{
					QTextCharFormat f = fmt;
					f.setAnchor(true);
					f.setAnchorHref(toQString(n.url));
					if (!n.title.empty())
						f.setProperty(LinkTitleProperty, toQString(n.title));
					inlines(n.children, f);
					break;
				}
				case NodeType::Image:
					if (m_folder)
						image(n, fmt);
					else // the editor has no images: the alternative text
						inlines(n.children, fmt);
					break;
				default:
					break;
			}
		}
	}

	QTextCursor m_cursor;
	const QString *m_folder;
	bool m_first = true; // the current block is empty and is the next one to fill
};

} // namespace

void toDocument(const Node &document, QTextDocument *doc)
{
	doc->clear();
	DocumentBuilder builder(doc, nullptr);
	builder.blocks(document.children, 0);
}

void display(const Node &document, QTextDocument *doc, const QString &folder)
{
	doc->clear();
	DocumentBuilder builder(doc, &folder);
	builder.blocks(document.children, 0);
}


// ─────────────────────────────────────────────────
//  Document → Markdown
// ─────────────────────────────────────────────────

namespace {

// The marks of a run of characters. Inline code is a leaf: it holds text only.
struct Marks
{
	QString href, title; // a link if href is not empty
	bool strike = false;
	bool strong = false;
	bool emphasis = false;
	bool code = false;
};

enum class Mark { Link, Strike, Strong, Emphasis };

struct Run
{
	QString text;
	Marks marks;
};

static bool has(const Marks &m, Mark k)
{
	switch (k)
	{
		case Mark::Link:     return !m.href.isEmpty();
		case Mark::Strike:   return m.strike;
		case Mark::Strong:   return m.strong;
		case Mark::Emphasis: return m.emphasis;
	}
	return false;
}

// Whether a run continues an open mark (a link continues only if it has the same address and title).
static bool continues(const Marks &open, const Marks &run, Mark k)
{
	if (!has(run, k))
		return false;
	return k != Mark::Link || (open.href == run.href && open.title == run.title);
}

static NodeType nodeType(Mark k)
{
	switch (k)
	{
		case Mark::Link:     return NodeType::Link;
		case Mark::Strike:   return NodeType::Strikethrough;
		case Mark::Strong:   return NodeType::Strong;
		case Mark::Emphasis: return NodeType::Emphasis;
	}
	return NodeType::Emphasis;
}

class InlineBuilder
{
public:

	std::vector<Node> build(const std::vector<Run> &runs)
	{
		m_stack.clear();
		m_stack.push_back(Frame{ Node(NodeType::Paragraph), Mark::Link, Marks() });

		for (size_t i = 0; i < runs.size(); i++)
		{
			const Run &run = runs[i];

			// Keep the open marks that this run continues, from the outside in; close the others.
			size_t keep = 1;
			while (keep < m_stack.size() && continues(m_stack[keep].marks, run.marks, m_stack[keep].mark))
				keep++;
			while (m_stack.size() > keep)
				close();

			// Open the missing marks, the one that lasts longest outside.
			std::vector<std::pair<size_t, Mark>> missing;
			for (Mark k : { Mark::Link, Mark::Strike, Mark::Strong, Mark::Emphasis })
			{
				if (!has(run.marks, k))
					continue;
				bool open = false;
				for (size_t f = 1; f < m_stack.size(); f++)
					open = open || m_stack[f].mark == k;
				if (open)
					continue;
				size_t extent = 1;
				while (i + extent < runs.size() && continues(run.marks, runs[i + extent].marks, k))
					extent++;
				missing.emplace_back(extent, k);
			}
			std::stable_sort(missing.begin(), missing.end(), [](auto &a, auto &b) { return a.first > b.first; });
			for (auto &m : missing)
			{
				Node n(nodeType(m.second));
				if (m.second == Mark::Link)
				{
					n.url = toString(run.marks.href);
					n.title = toString(run.marks.title);
				}
				m_stack.push_back(Frame{ std::move(n), m.second, run.marks });
			}

			addText(run.text, run.marks.code);
		}

		while (m_stack.size() > 1)
			close();
		return std::move(m_stack.front().node.children);
	}

private:

	struct Frame
	{
		Node node;
		Mark mark;
		Marks marks;
	};

	void close()
	{
		Node n = std::move(m_stack.back().node);
		m_stack.pop_back();
		m_stack.back().node.children.push_back(std::move(n));
	}

	void addText(const QString &text, bool code)
	{
		auto &children = m_stack.back().node.children;
		const QList<QStringView> parts = QStringView(text).split(QChar::LineSeparator);
		for (qsizetype i = 0; i < parts.size(); i++)
		{
			if (i > 0)
				children.push_back(Node(NodeType::LineBreak));
			QString part = parts[i].toString();
			part.remove(QChar::ObjectReplacementCharacter); // images and other objects
			if (part.isEmpty())
				continue;
			if (code)
			{
				Node c(NodeType::Code);
				c.text = toString(part);
				children.push_back(std::move(c));
			}
			else
			{
				children.push_back(Node::make_text(toString(part)));
			}
		}
	}

	std::vector<Frame> m_stack;
};

static std::vector<Node> blockInlines(const QTextBlock &block, bool heading)
{
	std::vector<Run> runs;
	for (auto it = block.begin(); !it.atEnd(); ++it)
	{
		QTextFragment fragment = it.fragment();
		if (!fragment.isValid())
			continue;
		QTextCharFormat fmt = fragment.charFormat();
		Run run;
		run.text = fragment.text();
		// Headings are bold by their style: bold in them is not a mark.
		run.marks.strong = !heading && fmt.hasProperty(QTextFormat::FontWeight) && fmt.fontWeight() > QFont::Medium;
		run.marks.emphasis = fmt.fontItalic();
		run.marks.strike = fmt.fontStrikeOut();
		run.marks.code = fmt.fontFixedPitch();
		if (fmt.isAnchor() && !fmt.anchorHref().isEmpty())
		{
			run.marks.href = fmt.anchorHref();
			run.marks.title = fmt.stringProperty(LinkTitleProperty);
		}
		runs.push_back(std::move(run));
	}
	return InlineBuilder().build(runs);
}

struct Entry
{
	enum Kind { Paragraph, Heading, Code, Rule, Item } kind;
	QTextBlock block;
	int quote = 0;
};

class TreeBuilder
{
public:

	explicit TreeBuilder(std::vector<Entry> entries) : m_entries(std::move(entries)) { }

	std::vector<Node> build()
	{
		std::vector<Node> out;
		level(out, 0, m_entries.size(), 0);
		return out;
	}

private:

	// The entries [from, to) at quote level `quote` or deeper.
	void level(std::vector<Node> &out, size_t from, size_t to, int quote)
	{
		size_t i = from;
		while (i < to)
		{
			const Entry &e = m_entries[i];
			if (e.quote > quote)
			{
				size_t end = i;
				while (end < to && m_entries[end].quote > quote)
					end++;
				Node q(NodeType::BlockQuote);
				level(q.children, i, end, quote + 1);
				out.push_back(std::move(q));
				i = end;
				continue;
			}

			switch (e.kind)
			{
				case Entry::Paragraph:
				{
					Node p(NodeType::Paragraph);
					p.children = blockInlines(e.block, false);
					out.push_back(std::move(p));
					i++;
					break;
				}
				case Entry::Heading:
				{
					Node h(NodeType::Heading);
					h.level = std::clamp(e.block.blockFormat().headingLevel(), 1, 6);
					h.children = blockInlines(e.block, true);
					out.push_back(std::move(h));
					i++;
					break;
				}
				case Entry::Rule:
					out.push_back(Node(NodeType::ThematicBreak));
					i++;
					break;
				case Entry::Code:
				{
					// Adjacent lines of code with the same language make one block.
					QString language = e.block.blockFormat().stringProperty(QTextFormat::BlockCodeLanguage);
					QString text;
					size_t end = i;
					while (end < to && m_entries[end].kind == Entry::Code && m_entries[end].quote == quote &&
					       m_entries[end].block.blockFormat().stringProperty(QTextFormat::BlockCodeLanguage) == language)
					{
						QString line = m_entries[end].block.text();
						line.replace(QChar::LineSeparator, QLatin1Char('\n'));
						text += line + QLatin1Char('\n');
						end++;
					}
					Node c(NodeType::CodeBlock);
					c.text = toString(text);
					c.info = toString(language);
					out.push_back(std::move(c));
					i = end;
					break;
				}
				case Entry::Item:
				{
					size_t end = i;
					while (end < to && m_entries[end].kind == Entry::Item && m_entries[end].quote == quote)
						end++;
					lists(out, i, end);
					i = end;
					break;
				}
			}
		}
	}

	// Consecutive list items: lists nested by their indent.
	void lists(std::vector<Node> &out, size_t from, size_t to)
	{
		struct Open
		{
			QTextList *list;
			int indent;
			Node *node;
		};
		// Pointers stay valid: a vector only grows at the top of the stack, after the levels above it were closed.
		std::vector<Open> stack;

		for (size_t i = from; i < to; i++)
		{
			const QTextBlock &block = m_entries[i].block;
			QTextList *list = block.textList();
			int indent = list->format().indent();

			while (!stack.empty() &&
			       (stack.back().indent > indent || (stack.back().indent == indent && stack.back().list != list)))
			{
				stack.pop_back();
			}

			if (stack.empty() || stack.back().list != list)
			{
				Node l(NodeType::List);
				auto style = list->format().style();
				bool ordered = style == QTextListFormat::ListDecimal || style == QTextListFormat::ListLowerAlpha ||
				               style == QTextListFormat::ListUpperAlpha || style == QTextListFormat::ListLowerRoman ||
				               style == QTextListFormat::ListUpperRoman;
				l.list_type = ordered ? markdown::ListType::Ordered : markdown::ListType::Bullet;
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
				l.start = ordered ? std::max(0, list->format().start()) : 1;
#endif
				l.tight = true;

				Node *parent_items = nullptr;
				if (!stack.empty() && !stack.back().node->children.empty())
					parent_items = &stack.back().node->children.back();
				std::vector<Node> &target = parent_items ? parent_items->children : out;
				target.push_back(std::move(l));
				stack.push_back(Open{ list, indent, &target.back() });
			}

			Node item(NodeType::Item);
			auto marker = block.blockFormat().marker();
			if (marker == QTextBlockFormat::MarkerType::Checked)
				item.task = markdown::TaskState::Checked;
			else if (marker == QTextBlockFormat::MarkerType::Unchecked)
				item.task = markdown::TaskState::Unchecked;
			auto content = blockInlines(block, false);
			if (!content.empty())
			{
				Node p(NodeType::Paragraph);
				p.children = std::move(content);
				item.children.push_back(std::move(p));
			}
			stack.back().node->children.push_back(std::move(item));
		}
	}

	std::vector<Entry> m_entries;
};

} // namespace

Node fromDocument(const QTextDocument *doc)
{
	std::vector<Entry> entries;
	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
	{
		QTextBlockFormat bf = block.blockFormat();
		Entry e;
		e.block = block;
		e.quote = std::max(0, quoteLevel(bf));
		if (isCodeBlock(bf))
			e.kind = Entry::Code;
		else if (isRule(bf) && block.text().isEmpty())
			e.kind = Entry::Rule;
		else if (block.textList())
			e.kind = Entry::Item;
		else if (bf.headingLevel() > 0)
			e.kind = Entry::Heading;
		else
			e.kind = Entry::Paragraph;
		entries.push_back(e);
	}

	Node document(NodeType::Document);
	document.children = TreeBuilder(std::move(entries)).build();
	return document;
}

} // namespace phonometrica::note_markdown
