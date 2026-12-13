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
 * Purpose: Markdown documents: a tree of nodes, a parser (CommonMark with the GitHub extensions) and a writer.        *
 *                                                                                                                     *
 * This header is the only place that knows the parser (cmark-gfm, in phon/third_party/cmark-gfm). Its users see a     *
 * tree of plain C++ nodes holding Phonometrica strings, so that the parser can be replaced without touching them. The  *
 * writer is ours and does not depend on the parser: it writes one canonical form, so that saving a document twice     *
 * gives the same text and diffs stay small:                                                                           *
 *                                                                                                                     *
 *  - ATX headings (`# Title`), `*emphasis*`, `**strong**`, `~~strikethrough~~`, `` `code` ``;                       *
 *  - `-` bullets and `1.` numbered lists (`*` and `)` for a list that directly follows another one of the same type,  *
 *    which would otherwise merge with it), `- [ ]` and `- [x]` task items;                                            *
 *  - fenced code blocks, `___` for thematic breaks, `>` block quotes, GitHub tables without padding;                  *
 *  - one line per paragraph, unless the document itself has line breaks; a blank line between blocks;                *
 *  - every character that would otherwise be read as Markdown syntax is escaped, but only where it would be (a        *
 *    bracket in a phonetic transcription such as [ʁ] is left alone).                                                 *
 *                                                                                                                     *
 * Strikethrough needs two tildes when parsing (`~~x~~`): a single tilde is common in linguistic notation (a~e for     *
 * free variation) and GitHub's single-tilde rule would strike text between two such tildes.                           *
 *                                                                                                                     *
 * Known limitation of Markdown itself: emphasis that starts or ends with punctuation in the middle of a word          *
 * (a**(b)**c) cannot be written so that it reads back as emphasis.                                                    *
 *                                                                                                                     *
 * Metadata (YAML front matter) is handled by phon/utils/front_matter.hpp: parse() skips it, write() does not write it.*
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_MARKDOWN_HPP
#define PHONOMETRICA_MARKDOWN_HPP

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <phon/string.hpp>
#include <phon/utils/front_matter.hpp>

#include <cmark-gfm.h>
#include <cmark-gfm-extension_api.h>
#include <cmark-gfm-core-extensions.h>

namespace phonometrica::markdown {

enum class NodeType : uint8_t
{
	// Blocks.
	Document,
	Paragraph,
	Heading,            // level: 1 to 6
	BlockQuote,
	List,               // list_type, start, tight; children are Items
	Item,               // task: whether it is a task item, and whether it is checked
	CodeBlock,          // text: the code, with a final new line; info: the info string (language)
	HtmlBlock,          // text: the raw HTML
	ThematicBreak,
	Table,              // alignments: one per column; children are TableRows
	TableRow,           // header: true for the first row; children are TableCells
	TableCell,
	// Inlines.
	Text,               // text
	SoftBreak,          // a new line in the source, inside a paragraph
	LineBreak,          // a hard line break
	Code,               // text
	HtmlInline,         // text: the raw HTML
	Emphasis,
	Strong,
	Strikethrough,
	Link,               // url, title; children are the text of the link
	Image,              // url, title; children are the alternative text
	Unknown             // anything else the parser produces (for instance a footnote): its text is kept
};

enum class ListType : uint8_t { Bullet, Ordered };

enum class TaskState : uint8_t { None, Unchecked, Checked };

enum class Alignment : uint8_t { None, Left, Center, Right };

// A position in the source, from 1. 0 means unknown (for instance in a document that was not parsed).
struct SourcePosition
{
	int line = 0;
	int column = 0;
};

struct Node
{
	NodeType type = NodeType::Text;
	String text;
	String url;
	String title;
	String info;
	int level = 0;
	int start = 1;
	ListType list_type = ListType::Bullet;
	bool tight = true;
	bool header = false;
	TaskState task = TaskState::None;
	std::vector<Alignment> alignments;
	SourcePosition begin, end;
	std::vector<Node> children;

	Node() = default;

	explicit Node(NodeType t) : type(t) { }

	static Node make_text(String s)
	{
		Node n(NodeType::Text);
		n.text = std::move(s);
		return n;
	}

	bool is_block() const { return type < NodeType::Text; }

	bool is_inline() const { return type >= NodeType::Text && type != NodeType::Unknown; }
};

struct ParseOptions
{
	bool tables = true;
	bool strikethrough = true;
	bool task_lists = true;
	bool autolinks = true;   // bare URLs (www.example.org, https://…) and e-mail addresses become links
};

namespace detail {

// ── Characters ──────────────────────────────────────────────────────────────────────────────────────────────────────

// Decode the code point that starts at s[i] (invalid bytes are returned as themselves, one at a time).
inline char32_t decode(std::string_view s, size_t i, size_t *len = nullptr)
{
	auto c = static_cast<unsigned char>(s[i]);
	size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
	if (i + n > s.size())
		n = 1;
	char32_t cp = n == 1 ? c : n == 2 ? (c & 0x1F) : n == 3 ? (c & 0x0F) : (c & 0x07);
	for (size_t k = 1; k < n; k++)
		cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
	if (len)
		*len = n;
	return cp;
}

// The last code point of s (or 0 if s is empty).
inline char32_t last_char(std::string_view s)
{
	if (s.empty())
		return 0;
	size_t i = s.size() - 1;
	while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80)
		i--;
	return decode(s, i);
}

// Whitespace as CommonMark sees it (Unicode Zs, tab, line feed, form feed, carriage return).
inline bool is_space(char32_t c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == 0x00A0 || c == 0x1680 ||
	       (c >= 0x2000 && c <= 0x200A) || c == 0x202F || c == 0x205F || c == 0x3000;
}

inline bool is_ascii_punct(char32_t c)
{
	return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

inline bool is_ascii_alnum(char32_t c)
{
	return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// A character inside a word: an underscore between two of them cannot open or close emphasis.
inline bool is_word_char(char32_t c)
{
	return is_ascii_alnum(c) || (c >= 0x80 && String::is_letter(c));
}

// ── Parsing ─────────────────────────────────────────────────────────────────────────────────────────────────────────

struct ParserDeleter { void operator()(cmark_parser *p) const { cmark_parser_free(p); } };
struct TreeDeleter { void operator()(cmark_node *n) const { cmark_node_free(n); } };

inline String to_string(const char *s)
{
	return s ? String(s) : String();
}

inline bool type_is(cmark_node *n, const char *name)
{
	const char *t = cmark_node_get_type_string(n);
	return t && std::strcmp(t, name) == 0;
}

inline Alignment to_alignment(uint8_t a)
{
	switch (a)
	{
		case 'l': return Alignment::Left;
		case 'c': return Alignment::Center;
		case 'r': return Alignment::Right;
		default:  return Alignment::None;
	}
}

// The text of a node and its descendants (for the nodes that are not converted, see convert()).
inline void collect_text(cmark_node *n, std::string &out)
{
	if (const char *lit = cmark_node_get_literal(n))
		out += lit;
	for (cmark_node *c = cmark_node_first_child(n); c; c = cmark_node_next(c))
		collect_text(c, out);
}

// Nesting deeper than this is not converted (its text is kept): it protects the stack against pathological input.
constexpr int max_depth = 200;

inline Node convert(cmark_node *n, int depth, int line_offset)
{
	Node node;
	node.begin = { cmark_node_get_start_line(n), cmark_node_get_start_column(n) };
	node.end = { cmark_node_get_end_line(n), cmark_node_get_end_column(n) };
	if (node.begin.line > 0)
		node.begin.line += line_offset;
	if (node.end.line > 0)
		node.end.line += line_offset;

	switch (cmark_node_get_type(n))
	{
		case CMARK_NODE_DOCUMENT:       node.type = NodeType::Document; break;
		case CMARK_NODE_PARAGRAPH:      node.type = NodeType::Paragraph; break;
		case CMARK_NODE_BLOCK_QUOTE:    node.type = NodeType::BlockQuote; break;
		case CMARK_NODE_THEMATIC_BREAK: node.type = NodeType::ThematicBreak; break;
		case CMARK_NODE_SOFTBREAK:      node.type = NodeType::SoftBreak; break;
		case CMARK_NODE_LINEBREAK:      node.type = NodeType::LineBreak; break;
		case CMARK_NODE_EMPH:           node.type = NodeType::Emphasis; break;
		case CMARK_NODE_STRONG:         node.type = NodeType::Strong; break;
		case CMARK_NODE_HEADING:
			node.type = NodeType::Heading;
			node.level = cmark_node_get_heading_level(n);
			break;
		case CMARK_NODE_LIST:
			node.type = NodeType::List;
			node.list_type = cmark_node_get_list_type(n) == CMARK_ORDERED_LIST ? ListType::Ordered : ListType::Bullet;
			node.start = node.list_type == ListType::Ordered ? cmark_node_get_list_start(n) : 1;
			node.tight = cmark_node_get_list_tight(n) != 0;
			break;
		case CMARK_NODE_ITEM:
			node.type = NodeType::Item;
			if (type_is(n, "tasklist"))
			{
				node.task = cmark_gfm_extensions_get_tasklist_item_checked(n) ? TaskState::Checked
				                                                             : TaskState::Unchecked;
			}
			break;
		case CMARK_NODE_CODE_BLOCK:
			node.type = NodeType::CodeBlock;
			node.text = to_string(cmark_node_get_literal(n));
			node.info = to_string(cmark_node_get_fence_info(n));
			return node;
		case CMARK_NODE_HTML_BLOCK:
			node.type = NodeType::HtmlBlock;
			node.text = to_string(cmark_node_get_literal(n));
			return node;
		case CMARK_NODE_TEXT:
			node.type = NodeType::Text;
			node.text = to_string(cmark_node_get_literal(n));
			return node;
		case CMARK_NODE_CODE:
			node.type = NodeType::Code;
			node.text = to_string(cmark_node_get_literal(n));
			return node;
		case CMARK_NODE_HTML_INLINE:
			node.type = NodeType::HtmlInline;
			node.text = to_string(cmark_node_get_literal(n));
			return node;
		case CMARK_NODE_LINK:
		case CMARK_NODE_IMAGE:
			node.type = cmark_node_get_type(n) == CMARK_NODE_LINK ? NodeType::Link : NodeType::Image;
			node.url = to_string(cmark_node_get_url(n));
			node.title = to_string(cmark_node_get_title(n));
			break;
		default:
			// The extensions register their node types at run time: they are recognised by name.
			if (type_is(n, "strikethrough"))
			{
				node.type = NodeType::Strikethrough;
			}
			else if (type_is(n, "table"))
			{
				node.type = NodeType::Table;
				auto ncol = cmark_gfm_extensions_get_table_columns(n);
				const uint8_t *align = cmark_gfm_extensions_get_table_alignments(n);
				for (uint16_t i = 0; i < ncol; i++)
					node.alignments.push_back(align ? to_alignment(align[i]) : Alignment::None);
			}
			else if (type_is(n, "table_header") || type_is(n, "table_row"))
			{
				node.type = NodeType::TableRow;
				node.header = cmark_gfm_extensions_get_table_row_is_header(n) != 0;
			}
			else if (type_is(n, "table_cell"))
			{
				node.type = NodeType::TableCell;
			}
			else
			{
				node.type = NodeType::Unknown;
				std::string text;
				collect_text(n, text);
				node.text = String(text);
				return node;
			}
	}

	if (depth >= max_depth)
	{
		std::string text;
		collect_text(n, text);
		node.children.push_back(Node::make_text(String(text)));
		return node;
	}

	for (cmark_node *c = cmark_node_first_child(n); c; c = cmark_node_next(c))
		node.children.push_back(convert(c, depth + 1, line_offset));

	return node;
}

inline void ensure_extensions_registered()
{
	static const bool registered = []() {
		cmark_gfm_core_extensions_ensure_registered();
		return true;
	}();
	(void) registered;
}


// ── Canonical form ──────────────────────────────────────────────────────────────────────────────────────────────────

inline bool is_span(NodeType t)
{
	return t == NodeType::Emphasis || t == NodeType::Strong || t == NodeType::Strikethrough;
}

inline bool is_break(NodeType t)
{
	return t == NodeType::SoftBreak || t == NodeType::LineBreak;
}

inline bool is_inline_space(char c)
{
	return c == ' ' || c == '\t';
}

inline bool holds_inlines(NodeType t)
{
	return t == NodeType::Paragraph || t == NodeType::Heading || t == NodeType::TableCell || is_span(t) ||
	       t == NodeType::Link || t == NodeType::Image;
}

// Bring a list of inlines to the form that the writer can write unambiguously:
// - adjacent texts are merged, empty texts are dropped, and so are spans and code without text;
// - spaces at the edges of a span go outside it (`** a**` would not be emphasis);
// - a span directly inside a span of the same kind is unwrapped (`**` + `**x**` + `**` is not strong);
// - adjacent spans of the same kind, and adjacent links to the same address, are merged;
// - a strong span that only holds emphasis becomes emphasis holding strong (`***x***` reads back that way).
inline void canonicalize_inlines(std::vector<Node> &nodes, NodeType parent)
{
	std::vector<Node> out;
	out.reserve(nodes.size());

	auto push_text = [&out](std::string_view s) {
		if (s.empty())
			return;
		if (!out.empty() && out.back().type == NodeType::Text)
		{
			out.back().text.append(s);
			return;
		}
		out.push_back(Node::make_text(String(s.data(), intptr_t(s.size()))));
	};

	for (auto &n : nodes)
	{
		if (holds_inlines(n.type))
			canonicalize_inlines(n.children, n.type);

		if (n.type == NodeType::Text)
		{
			push_text(n.text.view());
			continue;
		}
		if (n.type == NodeType::Code)
		{
			if (n.text.empty())
				continue;
			// Two adjacent code spans would read back as one.
			if (!out.empty() && out.back().type == NodeType::Code)
			{
				out.back().text.append(n.text.view());
				continue;
			}
		}

		if (is_span(n.type))
		{
			// Unwrap a span of the same kind as its parent, and spans with no content.
			if (n.type == parent || n.children.empty())
			{
				for (auto &c : n.children)
				{
					if (c.type == NodeType::Text)
						push_text(c.text.view());
					else
						out.push_back(std::move(c));
				}
				continue;
			}

			// Spaces at the edges go outside.
			std::string lead, trail;
			if (n.children.front().type == NodeType::Text)
			{
				auto s = n.children.front().text.view();
				size_t k = 0;
				while (k < s.size() && is_inline_space(s[k]))
					k++;
				lead.assign(s.substr(0, k));
				if (k > 0)
				{
					n.children.front().text = String(s.substr(k));
					if (n.children.front().text.empty())
						n.children.erase(n.children.begin());
				}
			}
			if (!n.children.empty() && n.children.back().type == NodeType::Text)
			{
				auto s = n.children.back().text.view();
				size_t k = s.size();
				while (k > 0 && is_inline_space(s[k - 1]))
					k--;
				trail.assign(s.substr(k));
				if (k < s.size())
				{
					n.children.back().text = String(s.substr(0, k));
					if (n.children.back().text.empty())
						n.children.pop_back();
				}
			}

			push_text(lead);
			if (!n.children.empty())
			{
				if (n.type == NodeType::Strong && n.children.size() == 1 && n.children[0].type == NodeType::Emphasis)
				{
					// strong(emphasis(x)) -> emphasis(strong(x))
					Node em = std::move(n.children[0]);
					Node strong(NodeType::Strong);
					strong.children = std::move(em.children);
					em.children.clear();
					em.children.push_back(std::move(strong));
					n = std::move(em);
				}

				if (!out.empty() && out.back().type == n.type)
				{
					for (auto &c : n.children)
						out.back().children.push_back(std::move(c));
					canonicalize_inlines(out.back().children, n.type);
				}
				else
				{
					out.push_back(std::move(n));
				}
			}
			push_text(trail);
			continue;
		}

		if (n.type == NodeType::Link && !out.empty() && out.back().type == NodeType::Link &&
		    out.back().url == n.url && out.back().title == n.title)
		{
			for (auto &c : n.children)
				out.back().children.push_back(std::move(c));
			canonicalize_inlines(out.back().children, NodeType::Link);
			continue;
		}

		out.push_back(std::move(n));
	}

	// Breaks at the edges of a paragraph, heading or cell would not read back, and spaces at the end of a line are
	// invisible (Markdown drops them, or reads two of them as a hard break): they go.
	if (parent == NodeType::Paragraph || parent == NodeType::Heading || parent == NodeType::TableCell)
	{
		while (!out.empty() && is_break(out.front().type))
			out.erase(out.begin());
		while (!out.empty() && is_break(out.back().type))
			out.pop_back();

		for (size_t i = 0; i < out.size(); i++)
		{
			bool line_end = i + 1 == out.size() || is_break(out[i + 1].type);
			if (!line_end || out[i].type != NodeType::Text)
				continue;
			auto t = out[i].text.view();
			size_t k = t.size();
			while (k > 0 && is_inline_space(t[k - 1]))
				k--;
			if (k < t.size())
				out[i].text = String(t.substr(0, k));
		}
		out.erase(std::remove_if(out.begin(), out.end(), [](const Node &n) {
			return n.type == NodeType::Text && n.text.empty();
		}), out.end());
		while (!out.empty() && is_break(out.front().type))
			out.erase(out.begin());
		while (!out.empty() && is_break(out.back().type))
			out.pop_back();
	}

	// The parser drops the spaces at the start of a heading or a cell.
	if ((parent == NodeType::Heading || parent == NodeType::TableCell) && !out.empty() &&
	    out.front().type == NodeType::Text)
	{
		auto t = out.front().text.view();
		size_t k = 0;
		while (k < t.size() && is_inline_space(t[k]))
			k++;
		if (k > 0)
		{
			out.front().text = String(t.substr(k));
			if (out.front().text.empty())
				out.erase(out.begin());
		}
	}

	nodes = std::move(out);
}

// Whether `next` must be separated from `previous` by a blank line (rather than a new line, in a tight list): a
// paragraph would continue the previous one, a table would take its last line as a header, an HTML block, an ordered
// list that does not start at 1 and a list whose first item is empty cannot interrupt a paragraph.
inline bool needs_blank_line(const Node &previous, const Node &next)
{
	switch (next.type)
	{
		case NodeType::Paragraph:
		case NodeType::Table:
			return true;
		case NodeType::HtmlBlock:
			return previous.type == NodeType::Paragraph;
		case NodeType::List:
			// An empty first item under a line of text would make it a heading (-) or continue it (1.).
			return previous.type == NodeType::List ||
			       (previous.type == NodeType::Paragraph &&
			        ((next.list_type == ListType::Ordered && next.start != 1) ||
			         (!next.children.empty() && next.children.front().children.empty())));
		default:
			return false;
	}
}

inline bool is_empty_paragraph(const Node &n)
{
	if (n.type != NodeType::Paragraph && n.type != NodeType::Heading)
		return false;
	for (auto &c : n.children)
	{
		if (c.type != NodeType::Text)
			return false;
		for (char ch : c.text.view())
		{
			if (!is_inline_space(ch))
				return false;
		}
	}
	return true;
}

inline void canonicalize(Node &node)
{
	if (holds_inlines(node.type))
	{
		canonicalize_inlines(node.children, node.type);
		return;
	}
	for (auto &c : node.children)
		canonicalize(c);

	// A tight list cannot have two blocks that need a blank line between them in an item: it is loose.
	if (node.type == NodeType::List && node.tight)
	{
		for (auto &item : node.children)
		{
			// A task item that does not start with a paragraph is written with an empty one (see Writer::list).
			if (item.task != TaskState::None && !item.children.empty() &&
			    item.children.front().type != NodeType::Paragraph &&
			    needs_blank_line(Node(NodeType::Paragraph), item.children.front()))
			{
				node.tight = false;
			}
			for (size_t i = 1; i < item.children.size(); i++)
			{
				if (needs_blank_line(item.children[i - 1], item.children[i]))
					node.tight = false;
			}
		}
	}

	// Empty paragraphs and headings cannot be written (a blank line is not a paragraph). An empty item is kept: it
	// is written as a marker alone.
	node.children.erase(std::remove_if(node.children.begin(), node.children.end(), is_empty_paragraph),
	                    node.children.end());
}


// ── Writing ─────────────────────────────────────────────────────────────────────────────────────────────────────────

class Writer
{
public:

	std::string document(const Node &doc)
	{
		std::string out = blocks(doc.children, false);
		if (!out.empty())
			out += '\n';
		return out;
	}

private:

	struct Context
	{
		bool heading = false;   // breaks become spaces; a final run of # is escaped
		bool table = false;     // breaks become spaces; | is escaped
		bool link_text = false; // brackets are escaped
	};

	// Blocks separated by a blank line (by a new line only in a tight list item, when that is unambiguous).
	std::string blocks(const std::vector<Node> &nodes, bool tight)
	{
		std::string out;
		const Node *previous = nullptr;
		bool alternate = false; // the marker of the previous list, if it was alternated
		for (auto &n : nodes)
		{
			bool alt = false;
			if (n.type == NodeType::List && previous && previous->type == NodeType::List &&
			    previous->list_type == n.list_type)
			{
				alt = !alternate;
			}
			std::string text = block(n, alt);
			if (previous)
			{
				bool blank = !tight || needs_blank_line(*previous, n);
				out += blank ? "\n\n" : "\n";
			}
			out += text;
			previous = &n;
			alternate = alt;
		}
		return out;
	}

	// Prefix every line of `text`: `first` for the first line, `rest` for the others. Blank lines get the prefix
	// without its trailing spaces.
	static std::string prefix_lines(std::string_view text, std::string_view first, std::string_view rest)
	{
		std::string out;
		size_t start = 0;
		bool is_first = true;
		while (true)
		{
			size_t nl = text.find('\n', start);
			std::string_view line = text.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start);
			std::string_view p = is_first ? first : rest;
			if (line.empty())
			{
				size_t k = p.size();
				while (k > 0 && p[k - 1] == ' ')
					k--;
				out.append(p.substr(0, k));
			}
			else
			{
				out.append(p);
				out.append(line);
			}
			if (nl == std::string_view::npos)
				break;
			out += '\n';
			start = nl + 1;
			is_first = false;
		}
		return out;
	}

	std::string block(const Node &n, bool alternate_marker)
	{
		switch (n.type)
		{
			case NodeType::Paragraph:
			{
				m_continuation = false;
				std::string out = inlines(n.children, Context{}, true);
				m_continuation = false;
				return out;
			}
			case NodeType::Heading:
			{
				Context ctx;
				ctx.heading = true;
				std::string content = inlines(n.children, ctx, false);
				std::string out(size_t(std::clamp(n.level, 1, 6)), '#');
				if (!content.empty())
					out += ' ' + content;
				return out;
			}
			case NodeType::ThematicBreak:
				// Not --- (under a line of text, that would make it a heading), nor *** (after a * bullet, the whole
				// line would be a thematic break).
				return "___";
			case NodeType::CodeBlock:
				return code_block(n);
			case NodeType::HtmlBlock:
			{
				std::string s(n.text.view());
				while (!s.empty() && s.back() == '\n')
					s.pop_back();
				return s;
			}
			case NodeType::BlockQuote:
				return prefix_lines(blocks(n.children, false), "> ", "> ");
			case NodeType::List:
				return list(n, alternate_marker);
			case NodeType::Table:
				return table(n);
			case NodeType::Item: // only inside a list
			case NodeType::TableRow:
			case NodeType::TableCell:
			case NodeType::Document:
				return blocks(n.children, false);
			case NodeType::Unknown:
				return escape_text(n.text.view(), 0, '\n', true, Context{});
			default:
				// An inline where a block is expected: write it as a paragraph.
				return inlines({ n }, Context{}, true);
		}
	}

	static size_t longest_run(std::string_view s, char c)
	{
		size_t best = 0, run = 0;
		for (char ch : s)
		{
			run = ch == c ? run + 1 : 0;
			best = std::max(best, run);
		}
		return best;
	}

	std::string code_block(const Node &n)
	{
		auto text = n.text.view();
		auto info = n.info.view();
		// The info string of a backtick fence cannot hold a backtick.
		char fence_char = info.find('`') == std::string_view::npos ? '`' : '~';
		std::string fence(std::max<size_t>(3, longest_run(text, fence_char) + 1), fence_char);
		std::string out = fence;
		out.append(info);
		out += '\n';
		out.append(text);
		if (!text.empty() && text.back() != '\n')
			out += '\n';
		out += fence;
		return out;
	}

	std::string list(const Node &n, bool alternate)
	{
		std::string out;
		int number = n.start;
		bool first = true;
		for (auto &item : n.children)
		{
			std::string marker;
			if (n.list_type == ListType::Bullet)
			{
				marker = alternate ? "*" : "-";
			}
			else
			{
				marker = std::to_string(number++);
				marker += alternate ? ')' : '.';
			}

			std::string content = blocks(item.children, n.tight);
			if (item.task != TaskState::None)
			{
				std::string box = item.task == TaskState::Checked ? "[x]" : "[ ]";
				bool paragraph_first = !item.children.empty() && item.children.front().type == NodeType::Paragraph;
				// An empty task item needs something after its box, or the box is read as text: an encoded space,
				// which reads back as an empty paragraph (a trailing space would be lost by many editors).
				if (paragraph_first)
					content = box + ' ' + content;
				else if (content.empty())
					content = box + " &#32;";
				else
					content = box + " &#32;" +
					          (needs_blank_line(Node(NodeType::Paragraph), item.children.front()) ? "\n\n" : "\n") +
					          content;
			}

			if (!first)
				out += n.tight ? "\n" : "\n\n";
			first = false;

			if (content.empty())
			{
				out += marker;
			}
			else
			{
				std::string indent(marker.size() + 1, ' ');
				out += prefix_lines(content, marker + ' ', indent);
			}
		}
		return out;
	}

	std::string table(const Node &n)
	{
		size_t ncol = n.alignments.size();
		for (auto &row : n.children)
			ncol = std::max(ncol, row.children.size());
		if (ncol == 0)
			return std::string();

		Context ctx;
		ctx.table = true;
		auto write_row = [&](const Node &row) {
			std::string line = "|";
			for (size_t i = 0; i < ncol; i++)
			{
				std::string cell = i < row.children.size() ? inlines(row.children[i].children, ctx, false) : "";
				line += cell.empty() ? " |" : ' ' + cell + " |";
			}
			return line;
		};

		std::string out;
		bool header_done = false;
		for (auto &row : n.children)
		{
			if (!out.empty())
				out += '\n';
			out += write_row(row);
			if (!header_done)
			{
				out += "\n|";
				for (size_t i = 0; i < ncol; i++)
				{
					Alignment a = i < n.alignments.size() ? n.alignments[i] : Alignment::None;
					switch (a)
					{
						case Alignment::Left:   out += " :-- |"; break;
						case Alignment::Center: out += " :-: |"; break;
						case Alignment::Right:  out += " --: |"; break;
						default:                out += " --- |"; break;
					}
				}
				header_done = true;
			}
		}
		return out;
	}

	// The first character that the output will have after node i of `nodes` (`after` past the last node).
	static char32_t next_char(const std::vector<Node> &nodes, size_t i, char32_t after)
	{
		if (i + 1 >= nodes.size())
			return after;
		const Node &n = nodes[i + 1];
		switch (n.type)
		{
			case NodeType::Text:
				return n.text.empty() ? next_char(nodes, i + 1, after) : decode(n.text.view(), 0);
			case NodeType::SoftBreak:
			case NodeType::LineBreak:
				return '\n';
			case NodeType::Emphasis:
			case NodeType::Strong:
				return '*';
			case NodeType::Strikethrough:
				return '~';
			case NodeType::Code:
				return '`';
			case NodeType::Link:
				return '[';
			case NodeType::Image:
				return '!';
			case NodeType::HtmlInline:
				return '<';
			default:
				return ' ';
		}
	}

	// `line_start`: whether the first node starts a line of a block (where block syntax could be recognised).
	// `after`: the character that follows the last node in the output ('\n' at the end of a line or block).
	std::string inlines(const std::vector<Node> &nodes, const Context &ctx, bool line_start, char32_t after = '\n')
	{
		std::string out;
		bool at_line_start = line_start;
		for (size_t i = 0; i < nodes.size(); i++)
		{
			const Node &n = nodes[i];
			char32_t before = out.empty() ? (at_line_start ? char32_t('\n') : m_before) : last_char(out);
			char32_t next = next_char(nodes, i, after);
			switch (n.type)
			{
				case NodeType::Text:
				case NodeType::Unknown:
					out += escape_text(n.text.view(), before, next, at_line_start, ctx);
					break;
				case NodeType::SoftBreak:
					out += (ctx.heading || ctx.table) ? " " : "\n";
					break;
				case NodeType::LineBreak:
					out += (ctx.heading || ctx.table) ? " " : "\\\n";
					break;
				case NodeType::Code:
					out += code_span(n.text.view(), ctx);
					break;
				case NodeType::HtmlInline:
					out.append(n.text.view());
					break;
				case NodeType::Emphasis:
					out += span(n, "*", ctx);
					break;
				case NodeType::Strong:
					out += span(n, "**", ctx);
					break;
				case NodeType::Strikethrough:
					out += span(n, "~~", ctx);
					break;
				case NodeType::Link:
					out += link(n, ctx);
					break;
				case NodeType::Image:
					out += '!' + link(n, ctx);
					break;
				default:
					// A block inside a paragraph: keep its text.
					out += escape_text(n.text.view(), before, next, at_line_start, ctx);
					break;
			}
			at_line_start = n.type == NodeType::SoftBreak || n.type == NodeType::LineBreak;
			if (at_line_start)
				m_continuation = true;
			if (at_line_start && (ctx.heading || ctx.table))
				at_line_start = false;
		}
		return out;
	}

	std::string span(const Node &n, const char *delim, const Context &ctx)
	{
		// Inside the span, the delimiters are the neighbours of its text.
		char32_t saved = m_before;
		m_before = static_cast<unsigned char>(delim[0]);
		std::string inner = inlines(n.children, ctx, false, static_cast<unsigned char>(delim[0]));
		m_before = saved;
		if (inner.empty())
			return inner;
		return delim + inner + delim;
	}

	static std::string code_span(std::string_view text, const Context &ctx)
	{
		std::string s;
		for (char c : text)
		{
			if (c == '\n' || c == '\r')
				s += ' ';
			else if (c == '|' && ctx.table)
				s += "\\|";
			else
				s += c;
		}
		std::string fence(longest_run(s, '`') + 1, '`');
		bool all_spaces = s.find_first_not_of(' ') == std::string::npos;
		bool pad = s.front() == '`' || s.back() == '`' || (!all_spaces && s.front() == ' ' && s.back() == ' ');
		if (pad)
			return fence + ' ' + s + ' ' + fence;
		return fence + s + fence;
	}

	static bool is_uri_autolink(std::string_view url)
	{
		// scheme:rest, the scheme being 2 to 32 characters, with no space, < or > in the rest.
		size_t colon = url.find(':');
		if (colon == std::string_view::npos || colon < 2 || colon > 32 ||
		    !((url[0] >= 'a' && url[0] <= 'z') || (url[0] >= 'A' && url[0] <= 'Z')))
		{
			return false;
		}
		for (size_t i = 1; i < colon; i++)
		{
			char c = url[i];
			if (!(is_ascii_alnum(static_cast<unsigned char>(c)) || c == '+' || c == '.' || c == '-'))
				return false;
		}
		for (size_t i = colon + 1; i < url.size(); i++)
		{
			auto c = static_cast<unsigned char>(url[i]);
			if (c <= ' ' || c == '<' || c == '>' || c == 0x7F)
				return false;
		}
		return true;
	}

	static bool is_email(std::string_view s)
	{
		size_t at = s.find('@');
		if (at == std::string_view::npos || at == 0 || at + 1 >= s.size())
			return false;
		for (size_t i = 0; i < s.size(); i++)
		{
			auto c = static_cast<unsigned char>(s[i]);
			if (i == at)
				continue;
			bool ok = is_ascii_alnum(c) || (i < at ? std::strchr(".!#$%&'*+/=?^_`{|}~-", c) != nullptr && c != 0
			                                       : (c == '.' || c == '-'));
			if (!ok)
				return false;
		}
		return true;
	}

	static std::string destination(std::string_view url)
	{
		bool angle = url.empty();
		int depth = 0;
		for (char c : url)
		{
			auto u = static_cast<unsigned char>(c);
			if (u <= ' ' || c == '<' || c == '>')
				angle = true;
			else if (c == '(')
				depth++;
			else if (c == ')' && --depth < 0)
				angle = true;
		}
		if (depth != 0)
			angle = true;

		std::string out;
		if (angle)
			out += '<';
		for (size_t i = 0; i < url.size(); i++)
		{
			char c = url[i];
			if (c == '\n' || c == '\r')
				continue; // not allowed in a destination
			if (angle && (c == '<' || c == '>'))
				out += '\\';
			else if (c == '\\' && i + 1 < url.size() && is_ascii_punct(static_cast<unsigned char>(url[i + 1])))
				out += '\\';
			else if (c == '\\' && i + 1 == url.size())
				out += '\\';
			else if (c == '&' && looks_like_entity(url, i))
			{
				// Entities are decoded in a destination before backslash escapes are: & itself must be an entity.
				out += "&amp;";
				continue;
			}
			out += c;
		}
		if (angle)
			out += '>';
		return out;
	}

	std::string link(const Node &n, const Context &ctx)
	{
		auto url = n.url.view();

		// <https://example.org> when the text is the address itself.
		if (n.type == NodeType::Link && n.title.empty() && n.children.size() == 1 &&
		    n.children[0].type == NodeType::Text)
		{
			auto text = n.children[0].text.view();
			if (text == url && is_uri_autolink(url))
				return '<' + std::string(url) + '>';
			if (url.size() > 7 && url.substr(0, 7) == "mailto:" && url.substr(7) == text && is_email(text))
				return '<' + std::string(text) + '>';
		}

		Context inner_ctx = ctx;
		inner_ctx.link_text = true;
		char32_t saved = m_before;
		m_before = '[';
		std::string text = inlines(n.children, inner_ctx, false, ']');
		m_before = saved;

		std::string out = '[' + text + "](" + destination(url);
		if (!n.title.empty())
		{
			out += " \"";
			for (char c : n.title.view())
			{
				if (c == '"' || c == '\\')
					out += '\\';
				out += c;
			}
			out += '"';
		}
		out += ')';
		return out;
	}

	// Whether s[i] (an ampersand) starts an entity or a numeric character reference.
	static bool looks_like_entity(std::string_view s, size_t i)
	{
		size_t k = i + 1;
		if (k < s.size() && s[k] == '#')
		{
			k++;
			bool hex = k < s.size() && (s[k] == 'x' || s[k] == 'X');
			if (hex)
				k++;
			size_t digits = 0;
			while (k < s.size() && digits < 8 &&
			       (hex ? std::isxdigit(static_cast<unsigned char>(s[k])) : std::isdigit(static_cast<unsigned char>(s[k]))))
			{
				k++;
				digits++;
			}
			return digits > 0 && k < s.size() && s[k] == ';';
		}
		size_t letters = 0;
		while (k < s.size() && letters < 32 && is_ascii_alnum(static_cast<unsigned char>(s[k])))
		{
			k++;
			letters++;
		}
		return letters > 0 && k < s.size() && s[k] == ';';
	}

	// Escape the characters of a text that would be read as syntax. `before` and `after` are the characters next to it
	// in the output ('\n' at the edge of a line), `line_start` says whether the text starts a line.
	std::string escape_text(std::string_view s, char32_t before, char32_t after, bool line_start, const Context &ctx)
	{
		std::string out;
		out.reserve(s.size() + 8);

		auto char_at = [&](size_t i) -> char32_t { return i < s.size() ? decode(s, i) : after; };

		// Block syntax at the start of a line.
		size_t i = 0;
		if (line_start && !s.empty())
		{
			char c = s[0];
			if (m_continuation && (c == '-' || c == ':') &&
			    s.find_first_not_of("-:| \t") == std::string_view::npos && s.find('-') != std::string_view::npos)
			{
				// A line such as ---: would be read as the delimiter row of a table whose header is the line before.
				out += '\\';
				out += c;
				i = 1;
			}
			else if (c == ' ' || c == '\t')
			{
				// Leading spaces would be dropped (or make a code block).
				out += c == ' ' ? "&#32;" : "&#9;";
				i = 1;
			}
			else if (c == '#')
			{
				size_t k = 0;
				while (k < s.size() && s[k] == '#')
					k++;
				char32_t next = char_at(k);
				if (k <= 6 && (next == ' ' || next == '\t' || next == '\n'))
				{
					out += "\\#";
					i = 1;
				}
			}
			else if (c == '-' || c == '+' || c == '=')
			{
				// A list item, a thematic break or a heading underline.
				char32_t next = char_at(1);
				bool only = s.find_first_not_of(std::string(1, c) + " \t") == std::string_view::npos;
				if ((c != '=' && (next == ' ' || next == '\t' || next == '\n')) || (only && after == '\n'))
				{
					out += '\\';
					out += c;
					i = 1;
				}
			}
			else if (c == '>')
			{
				out += "\\>";
				i = 1;
			}
			else if (c >= '0' && c <= '9')
			{
				size_t k = 0;
				while (k < s.size() && s[k] >= '0' && s[k] <= '9')
					k++;
				if (k <= 9 && k < s.size() && (s[k] == '.' || s[k] == ')'))
				{
					char32_t next = char_at(k + 1);
					if (next == ' ' || next == '\t' || next == '\n')
					{
						out.append(s.substr(0, k));
						out += '\\';
						out += s[k];
						i = k + 1;
					}
				}
			}
			else if (c == '[')
			{
				// A link reference definition, or a task marker in a list item.
				out += "\\[";
				i = 1;
			}
		}

		// The trailing spaces of a line would be dropped (or make a hard break).
		size_t end = s.size();
		size_t trailing = 0;
		if (after == '\n')
		{
			while (trailing < end && (s[end - 1 - trailing] == ' ' || s[end - 1 - trailing] == '\t'))
				trailing++;
			if (trailing > 0 && trailing == end && line_start)
				trailing = end > i ? end - i : 0; // the whole text is blank: its first space is already escaped
		}

		// In a heading, a final run of # preceded by a space (or alone) would be read as a closing sequence.
		size_t closing_hash = std::string_view::npos;
		if (ctx.heading && after == '\n')
		{
			size_t k = end - trailing;
			size_t run_end = k;
			while (k > 0 && s[k - 1] == '#')
				k--;
			if (k < run_end)
			{
				char32_t prev = k == 0 ? before : decode(s, k - 1);
				if (k == 0 ? (before == '\n' || is_space(prev)) : (s[k - 1] == ' ' || s[k - 1] == '\t'))
					closing_hash = k;
			}
		}

		char32_t prev = before;
		if (i > 0)
			prev = last_char(s.substr(0, i));
		while (i < end)
		{
			size_t len = 1;
			char32_t c = decode(s, i, &len);
			char32_t next = i + len < end ? decode(s, i + len) : (trailing > 0 ? char32_t(' ') : after);

			if (i >= end - trailing)
			{
				// Trailing spaces: escape the first one, so that none of them is at the end of the line.
				if (i == end - trailing)
					out += c == ' ' ? "&#32;" : "&#9;";
				else
					out += static_cast<char>(c);
				prev = c;
				i += len;
				continue;
			}

			switch (c)
			{
				case '\\':
					if (is_ascii_punct(next) || next == '\n')
						out += '\\';
					out += '\\';
					break;
				case '*':
				case '`':
					out += '\\';
					out += static_cast<char>(c);
					break;
				case '_':
					if (!(is_word_char(prev) && is_word_char(next)))
						out += '\\';
					out += '_';
					break;
				case '~':
					if (!((is_space(prev) || prev == 0) && is_space(next)))
						out += '\\';
					out += '~';
					break;
				case '[':
					if (ctx.link_text)
						out += '\\';
					out += '[';
					break;
				case ']':
					if (ctx.link_text || next == '(' || next == '[')
						out += '\\';
					out += ']';
					break;
				case '<':
					if ((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') || next == '/' || next == '!' ||
					    next == '?')
					{
						out += '\\';
					}
					out += '<';
					break;
				case '&':
					if (looks_like_entity(s, i))
						out += '\\';
					out += '&';
					break;
				case '|':
					// In a table cell, and on the second line of a paragraph and after (which could be read as the
					// delimiter row of a table whose header is the line before).
					if (ctx.table || m_continuation)
						out += '\\';
					out += '|';
					break;
				case '#':
					if (i == closing_hash)
						out += '\\';
					out += '#';
					break;
				case '!':
					// ! before a link would make it an image.
					if (next == '[')
						out += '\\';
					out += '!';
					break;
				case '\n':
					// A new line inside a text (not produced by the parser): a hard break, or a space where breaks are
					// not possible.
					out += (ctx.heading || ctx.table) ? " " : "\\\n";
					break;
				case '\r':
					break;
				default:
					out.append(s.substr(i, len));
					break;
			}
			prev = c;
			i += len;
		}

		return out;
	}

	char32_t m_before = '\n';
	bool m_continuation = false; // past the first line of a paragraph
};

} // namespace detail


// ── Interface ───────────────────────────────────────────────────────────────────────────────────────────────────────

// Parse a Markdown document (CommonMark with the GitHub extensions selected in `options`). Invalid UTF-8 is replaced.
// A front matter block is skipped (see front_matter.hpp); source positions still count the lines from the top of the
// text.
inline Node parse(Substring text, const ParseOptions &options = {})
{
	std::string_view markdown;
	split_front_matter(text, &markdown);
	int line_offset = 0;
	for (const char *p = text.data(); p < markdown.data(); p++)
		line_offset += *p == '\n';

	detail::ensure_extensions_registered();

	int flags = CMARK_OPT_VALIDATE_UTF8 | CMARK_OPT_STRIKETHROUGH_DOUBLE_TILDE;
	std::unique_ptr<cmark_parser, detail::ParserDeleter> parser(cmark_parser_new(flags));
	auto attach = [&parser](const char *name) {
		if (auto *ext = cmark_find_syntax_extension(name))
			cmark_parser_attach_syntax_extension(parser.get(), ext);
	};
	if (options.tables)
		attach("table");
	if (options.strikethrough)
		attach("strikethrough");
	if (options.task_lists)
		attach("tasklist");
	if (options.autolinks)
		attach("autolink");

	cmark_parser_feed(parser.get(), markdown.data(), markdown.size());
	std::unique_ptr<cmark_node, detail::TreeDeleter> root(cmark_parser_finish(parser.get()));
	if (!root)
		return Node(NodeType::Document);

	return detail::convert(root.get(), 0, line_offset);
}

// Bring a document to the form that write() produces (see canonicalize_inlines): writing it and parsing the result
// gives the same tree back. write() does this on a copy; it is exposed for tests and for code that compares trees.
inline void canonicalize(Node &document)
{
	detail::canonicalize(document);
}

// Write a document in canonical Markdown (see the top of this file). The text ends with a new line, unless the
// document is empty.
inline String write(const Node &document)
{
	Node copy = document;
	detail::canonicalize(copy);
	detail::Writer writer;
	return String(writer.document(copy));
}

// A readable dump of a tree, one node per line, for tests and debugging. Source positions are left out.
inline String dump(const Node &node, int indent = 0)
{
	static const char *names[] = {
		"document", "paragraph", "heading", "block_quote", "list", "item", "code_block", "html_block",
		"thematic_break", "table", "table_row", "table_cell", "text", "soft_break", "line_break", "code",
		"html_inline", "emphasis", "strong", "strikethrough", "link", "image", "unknown"
	};
	std::string out(size_t(indent) * 2, ' ');
	out += names[static_cast<int>(node.type)];
	switch (node.type)
	{
		case NodeType::Heading:
			out += ' ' + std::to_string(node.level);
			break;
		case NodeType::List:
			out += node.list_type == ListType::Ordered ? " ordered start=" + std::to_string(node.start) : " bullet";
			out += node.tight ? " tight" : " loose";
			break;
		case NodeType::Item:
			if (node.task != TaskState::None)
				out += node.task == TaskState::Checked ? " [x]" : " [ ]";
			break;
		case NodeType::CodeBlock:
			out += " info=\"" + std::string(node.info.view()) + '"';
			break;
		case NodeType::Link:
		case NodeType::Image:
			out += " url=\"" + std::string(node.url.view()) + '"';
			if (!node.title.empty())
				out += " title=\"" + std::string(node.title.view()) + '"';
			break;
		case NodeType::Table:
			for (auto a : node.alignments)
				out += a == Alignment::Left ? " l" : a == Alignment::Center ? " c" : a == Alignment::Right ? " r" : " -";
			break;
		case NodeType::TableRow:
			if (node.header)
				out += " header";
			break;
		default:
			break;
	}
	if (!node.text.empty())
	{
		out += " \"";
		for (char c : node.text.view())
		{
			if (c == '\n')
				out += "\\n";
			else if (c == '"' || c == '\\')
				out += std::string("\\") + c;
			else
				out += c;
		}
		out += '"';
	}
	out += '\n';
	String result(out);
	for (auto &c : node.children)
		result.append(dump(c, indent + 1).view());
	return result;
}

} // namespace phonometrica::markdown

#endif // PHONOMETRICA_MARKDOWN_HPP
