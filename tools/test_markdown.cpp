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
 * Purpose: tests of the Markdown layer (phon/utils/markdown.hpp):                                                     *
 *  1. the canonical form written for Markdown read from elsewhere;                                                    *
 *  2. escaping: text full of syntax characters is written so that it reads back unchanged;                            *
 *  3. idempotence: writing what was written gives the same text, and the same tree;                                   *
 *  4. random documents: writing and parsing any tree gives the same tree back (the parser checks the writer);        *
 *  5. front matter (YAML metadata at the top of a document): reading, keeping what is not understood, quoting.        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <random>
#include <string>
#include <vector>
#include <phon/utils/markdown.hpp>

using namespace phonometrica;
namespace md = phonometrica::markdown;
using md::Node;
using md::NodeType;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static std::string str(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

static std::string show(std::string_view s)
{
	std::string out;
	for (char c : s)
		out += c == '\n' ? std::string("\\n\n    ") : std::string(1, c);
	return out;
}

static std::string canonical_dump(Node n)
{
	md::canonicalize(n);
	return str(md::dump(n));
}

static std::string roundtrip(std::string_view markdown)
{
	return str(md::write(md::parse(markdown)));
}

static void expect(const std::string &what, const std::string &got, std::string_view expected)
{
	check(got == expected, what);
	if (got != expected)
		std::printf("    expected: %s\n    got:      %s\n", show(expected).c_str(), show(got).c_str());
}

// ── Building trees ─────────────────────────────────────────────────────────────────────────────────────────────────

static Node text(const char *s) { return Node::make_text(String(s)); }

static Node node(NodeType type, std::vector<Node> children = {})
{
	Node n(type);
	n.children = std::move(children);
	return n;
}

static Node doc(std::vector<Node> children) { return node(NodeType::Document, std::move(children)); }

static Node para(std::vector<Node> children) { return node(NodeType::Paragraph, std::move(children)); }

static Node para(const char *s) { return para({ text(s) }); }

static Node heading(int level, const char *s)
{
	Node n = node(NodeType::Heading, { text(s) });
	n.level = level;
	return n;
}

static Node link(const char *url, std::vector<Node> children)
{
	Node n = node(NodeType::Link, std::move(children));
	n.url = String(url);
	return n;
}

static Node code(const char *s)
{
	Node n(NodeType::Code);
	n.text = String(s);
	return n;
}

static Node item(std::vector<Node> children, md::TaskState task = md::TaskState::None)
{
	Node n = node(NodeType::Item, std::move(children));
	n.task = task;
	return n;
}

static Node list(md::ListType type, std::vector<Node> items, bool tight = true)
{
	Node n = node(NodeType::List, std::move(items));
	n.list_type = type;
	n.tight = tight;
	return n;
}

static std::string to_markdown(const Node &n)
{
	return str(md::write(n));
}

// The tree survives writing and parsing.
static void expect_stable(const std::string &what, const Node &d)
{
	std::string markdown = to_markdown(d);
	std::string before = canonical_dump(d);
	std::string after = canonical_dump(md::parse(markdown));
	check(before == after, what);
	if (before != after)
		std::printf("    markdown: %s\n    tree written:\n%s    tree read back:\n%s", show(markdown).c_str(),
		            before.c_str(), after.c_str());
}


// ── 1. Canonical form ──────────────────────────────────────────────────────────────────────────────────────────────

static void test_canonical_form()
{
	std::printf("\n== Canonical form\n");
	expect("setext headings become ATX headings", roundtrip("Title\n=====\n\nSection\n-------\n"),
	       "# Title\n\n## Section\n");
	expect("closing # of ATX headings are dropped", roundtrip("## Section ##\n"), "## Section\n");
	expect("__strong__ and _emphasis_", roundtrip("__strong__ and _emphasis_\n"), "**strong** and *emphasis*\n");
	expect("* bullets become -", roundtrip("* a\n* b\n"), "- a\n- b\n");
	expect("a list after another one keeps its own marker", roundtrip("- a\n- b\n\n+ c\n"), "- a\n- b\n\n* c\n");
	expect("1) becomes 1.", roundtrip("1) one\n2) two\n"), "1. one\n2. two\n");
	expect("the start of an ordered list is kept", roundtrip("3. three\n4. four\n"), "3. three\n4. four\n");
	expect("task items", roundtrip("- [ ] to do\n- [x] done\n"), "- [ ] to do\n- [x] done\n");
	expect("a task item mentioning [x] stays unchecked", roundtrip("- [ ] compare with [x]\n"),
	       "- [ ] compare with [x]\n");
	expect("task items in a block quote", roundtrip("> - [x] done\n> - [ ] to do\n"), "> - [x] done\n> - [ ] to do\n");
	expect("[X] is checked", roundtrip("- [X] done\n"), "- [x] done\n");
	expect("a box later in an item is text", roundtrip("- a\n\n  [ ] b\n"), "- a\n\n  \\[ ] b\n");
	expect("nested lists", roundtrip("- a\n    - b\n- c\n"), "- a\n  - b\n- c\n");
	expect("loose lists stay loose", roundtrip("- a\n\n- b\n"), "- a\n\n- b\n");
	expect("soft breaks are kept", roundtrip("one\ntwo\n"), "one\ntwo\n");
	expect("two trailing spaces become a backslash break", roundtrip("one  \ntwo\n"), "one\\\ntwo\n");
	expect("thematic breaks are written ___", roundtrip("a\n\n---\n\nb\n"), "a\n\n___\n\nb\n");
	expect("indented code becomes fenced", roundtrip("    x = 1\n"), "```\nx = 1\n```\n");
	expect("info string of a code block", roundtrip("~~~phon\nprint 1\n~~~\n"), "```phon\nprint 1\n```\n");
	expect("block quotes", roundtrip("> a\nb\n\n> c\n"), "> a\n> b\n\n> c\n");
	expect("block quote with two paragraphs", roundtrip("> a\n>\n> b\n"), "> a\n>\n> b\n");
	expect("tables", roundtrip("a|b\n:-|-:\n1|2\n"), "| a | b |\n| :-- | --: |\n| 1 | 2 |\n");
	expect("reference links become inline links", roundtrip("[a][r]\n\n[r]: /url \"T\"\n"), "[a](/url \"T\")\n");
	expect("autolinks", roundtrip("<https://example.org>\n"), "<https://example.org>\n");
	expect("bare URLs become links", roundtrip("see www.example.org\n"), "see [www.example.org](http://www.example.org)\n");
	expect("single tildes are not strikethrough", roundtrip("a~e and i~o\n"), "a\\~e and i\\~o\n");
	expect("double tildes are", roundtrip("~~gone~~\n"), "~~gone~~\n");
	expect("trailing spaces are dropped", roundtrip("text   \n"), "text\n");
	expect("an empty document", roundtrip(""), "");
	expect("HTML blocks are kept", roundtrip("<div>\nx\n</div>\n"), "<div>\nx\n</div>\n");
}


// ── 2. Escaping ────────────────────────────────────────────────────────────────────────────────────────────────────

static void test_escaping()
{
	std::printf("\n== Escaping\n");
	auto one = [](const char *s) { return to_markdown(doc({ para(s) })); };

	expect("asterisks", one("2*3 = 6"), "2\\*3 = 6\n");
	expect("an underscore inside a word is left alone", one("snake_case"), "snake_case\n");
	expect("underscores at the edge of a word", one("_x_ and x_"), "\\_x\\_ and x\\_\n");
	expect("brackets of a transcription are left alone", one("the [ʁ] of Paris"), "the [ʁ] of Paris\n");
	expect("a bracket starting a line", one("[ʁ] is uvular"), "\\[ʁ] is uvular\n");
	expect("] before ( would make a link", one("f[a](b)"), "f[a\\](b)\n");
	expect("< before a letter would make HTML", one("<b> but a < b"), "\\<b> but a < b\n");
	expect("tildes, unless they stand alone", one("a~e but a ~ b"), "a\\~e but a ~ b\n");
	expect("# starting a line", one("# not a heading"), "\\# not a heading\n");
	expect("#tag is not a heading", one("#tag"), "#tag\n");
	expect("a number starting a line", one("1. not a list"), "1\\. not a list\n");
	expect("a dash starting a line", one("- not a list"), "\\- not a list\n");
	expect("but not -5 dB", one("-5 dB"), "-5 dB\n");
	expect("> starting a line", one("> not a quote"), "\\> not a quote\n");
	expect("an entity", one("&amp; but AT&T"), "\\&amp; but AT&T\n");
	expect("leading spaces", one("  indented"), "&#32; indented\n");
	expect("backslashes before punctuation", one("C:\\Users and a\\*"), "C:\\Users and a\\\\\\*\n");
	expect("backticks", one("a`b"), "a\\`b\n");
	expect("a line of dashes", one("---"), "\\---\n");
	expect("a line of equals signs", one("==="), "\\===\n");
	expect("a heading ending with a lone #", to_markdown(doc({ heading(1, "C #") })), "# C \\#\n");
	expect("a heading ending with C#", to_markdown(doc({ heading(1, "C#") })), "# C#\n");

	expect("code span with a backtick", to_markdown(doc({ para({ code("a`b") }) })), "``a`b``\n");
	expect("code span starting with a backtick", to_markdown(doc({ para({ code("`x") }) })), "`` `x ``\n");
	expect("link to a file with spaces", to_markdown(doc({ para({ link("my file.txt", { text("f") }) }) })),
	       "[f](<my file.txt>)\n");
	expect("link whose text is its address", to_markdown(doc({ para({ link("https://a.org", { text("https://a.org") }) }) })),
	       "<https://a.org>\n");
	expect("link to a Windows path", to_markdown(doc({ para({ link("C:\\data\\x.wav", { text("x") }) }) })),
	       "[x](C:\\data\\x.wav)\n");
	expect("brackets inside the text of a link", to_markdown(doc({ para({ link("u", { text("[a]") }) }) })),
	       "[\\[a\\]](u)\n");

	Node bullets1 = list(md::ListType::Bullet, { item({ para("a") }) });
	Node bullets2 = list(md::ListType::Bullet, { item({ para("b") }) });
	expect("two adjacent bullet lists", to_markdown(doc({ bullets1, bullets2 })), "- a\n\n* b\n");
	expect_stable("two adjacent bullet lists read back as two lists", doc({ bullets1, bullets2 }));

	Node tasks = list(md::ListType::Bullet, { item({}, md::TaskState::Unchecked), item({ para("x") }, md::TaskState::Checked) });
	expect_stable("an empty task item", doc({ tasks }));

	Node spaced = doc({ para({ text("a"), node(NodeType::Strong, { text(" b ") }), text("c") }) });
	expect("spaces at the edges of strong go outside", to_markdown(spaced), "a **b** c\n");

	Node nested = doc({ para({ node(NodeType::Emphasis, { node(NodeType::Emphasis, { text("x") }) }) }) });
	expect("emphasis inside emphasis is unwrapped", to_markdown(nested), "*x*\n");

	Node empty = doc({ para(""), para("a"), heading(2, "  "), para("b") });
	expect("empty paragraphs and headings are dropped", to_markdown(empty), "a\n\nb\n");

	Node breaks = doc({ para({ node(NodeType::LineBreak), text("a"), node(NodeType::LineBreak), text("b"),
	                           node(NodeType::LineBreak) }) });
	expect("breaks at the edges of a paragraph are dropped", to_markdown(breaks), "a\\\nb\n");
}


// ── 3. Idempotence ─────────────────────────────────────────────────────────────────────────────────────────────────

static void test_idempotence()
{
	std::printf("\n== Idempotence\n");
	const char *corpus[] = {
		"# Notes on /a/\n\nThe *F1* of **[a]** is ~~high~~ `low`.\n",
		"Paragraph with a [link](https://example.org \"title\") and an ![image](a.png).\n",
		"- one\n- two\n  1. nested\n  2. list\n- three\n\n> quote\n> - in a list\n",
		"1. a\n\n   continued paragraph\n\n2. b\n",
		"- [ ] one\n- [x] two\n  - [ ] nested\n",
		"```\ncode with ``` inside\n```\n\n````\n```\n````\n",
		"| a | b |\n|---|:-:|\n| `x|y` | **z** |\n",
		"Line one\\\nline two\nline three\n",
		"***strong emphasis*** and **strong *with* emphasis**\n",
		"Text with <span>inline HTML</span> and &copy; and &#169;.\n",
		"- a\n- b\n\n\n- c\n",
		"Setext\n===\n\n* * *\n\n+ x\n+ y\n",
		"[ʁ] ~ [χ] / _#\n\nC:\\Users\\phon\\data\n",
		"5) five\n6) six\n",
		"# Heading with `code` and *emphasis*\n",
		"> > nested quote\n> back\n",
		"a\n\n<!-- comment -->\n\nb\n",
		"Footnote[^1].\n\n[^1]: Not enabled.\n",
	};
	int n = 0;
	for (const char *input : corpus)
	{
		std::string once = roundtrip(input);
		std::string twice = roundtrip(once);
		std::string label = "corpus " + std::to_string(++n);
		check(once == twice, label + ": writing twice gives the same text");
		if (once != twice)
			std::printf("    once:  %s\n    twice: %s\n", show(once).c_str(), show(twice).c_str());
		std::string tree_in = canonical_dump(md::parse(input));
		std::string tree_out = canonical_dump(md::parse(once));
		check(tree_in == tree_out, label + ": the text written reads back as the same tree");
		if (tree_in != tree_out)
			std::printf("    markdown: %s\n    read:\n%s    written and read back:\n%s", show(once).c_str(),
			            tree_in.c_str(), tree_out.c_str());
	}
}


// ── 5. Front matter ────────────────────────────────────────────────────────────────────────────────────────────────

static void test_front_matter()
{
	std::printf("\n== Front matter\n");
	using md::FrontMatterEntry;
	std::string_view body;

	auto fm = md::split_front_matter("---\ntitle: A note\nage: 34\nq: \"x: y\"\ntags: [a, b]\nlist:\n  - a\n  - b\n"
	                                 "# comment\n---\n\n# Text\n", &body);
	check(fm.present && fm.entries.size() == 6, "entries are read");
	check(fm.entries.size() == 6 && fm.entries[0].kind == FrontMatterEntry::Kind::Plain && str(fm.entries[0].key) == "title"
	      && str(fm.entries[0].value) == "A note", "a plain value");
	check(fm.entries.size() == 6 && fm.entries[2].kind == FrontMatterEntry::Kind::Quoted && str(fm.entries[2].value) == "x: y",
	      "a quoted value");
	check(fm.entries.size() == 6 && fm.entries[3].kind == FrontMatterEntry::Kind::Raw && str(fm.entries[3].key) == "tags",
	      "a flow list is kept raw");
	check(fm.entries.size() == 6 && fm.entries[4].kind == FrontMatterEntry::Kind::Raw &&
	      str(fm.entries[4].source) == "list:\n  - a\n  - b", "a block list is kept raw, with its lines");
	check(fm.entries.size() == 6 && fm.entries[5].key.empty() && str(fm.entries[5].source) == "# comment", "a comment is kept");
	check(body == "# Text\n", "the body starts after the front matter and its blank line");

	md::split_front_matter("---\nnot closed\n", &body);
	check(body == "---\nnot closed\n", "without a closing line, there is no front matter");
	check(!md::split_front_matter("\n---\na: 1\n---\n").present, "not at the very top: no front matter");
	auto crlf = md::split_front_matter("\xEF\xBB\xBF---\r\na: 1\r\n...\r\nText\r\n", &body);
	check(crlf.present && crlf.entries.size() == 1 && str(crlf.entries[0].value) == "1" && body == "Text\r\n",
	      "a byte order mark, CRLF and ... as the closing line");
	auto escapes = md::split_front_matter("---\na: \"tab\\there\\nline \\u00E9\"\nb: 'it''s'\n---\n");
	check(escapes.entries.size() == 2 && str(escapes.entries[0].value) == "tab\there\nline \xC3\xA9"
	      && str(escapes.entries[1].value) == "it's", "escapes in quoted values");

	auto yaml = [](const char *s) { return str(md::yaml_text(s)); };
	check(yaml("F03") == "F03" && yaml("ɛ̃ et ʁ") == "ɛ̃ et ʁ" && yaml("a b") == "a b", "plain texts stay plain");
	check(yaml("34") == "\"34\"" && yaml("true") == "\"true\"" && yaml("no") == "\"no\"" && yaml("null") == "\"null\"",
	      "texts that YAML would read as something else are quoted");
	check(yaml("a: b") == "\"a: b\"" && yaml("#x") == "\"#x\"" && yaml("") == "\"\"" && yaml(" x") == "\" x\"" &&
	      yaml("2026-12-13") == "\"2026-12-13\"" && yaml("- x") == "\"- x\"", "and texts with YAML syntax");
	check(yaml("a\"b\nc") == "\"a\\\"b\\nc\"", "quotes and new lines are escaped");
	for (const char *s : { "34", "a: b", "a\"b\nc", "it's", "\\", "  ", "x #y", "[a]" })
	{
		auto back = md::split_front_matter("---\nk: " + std::string(md::yaml_text(s).view()) + "\n---\n");
		check(back.entries.size() == 1 && back.entries[0].is_scalar() && str(back.entries[0].value) == s,
		      std::string("\"") + s + "\" reads back");
	}

	Node d = md::parse("---\ntitle: x\n---\n\n# Heading\n");
	check(d.children.size() == 1 && d.children[0].type == NodeType::Heading, "parse() skips the front matter");
	check(d.children.size() == 1 && d.children[0].begin.line == 5, "source lines count from the top of the file");
}


// ── 4. Random documents ────────────────────────────────────────────────────────────────────────────────────────────

class Generator
{
public:

	explicit Generator(unsigned seed) : m_rng(seed) { }

	Node document()
	{
		Node d(NodeType::Document);
		int n = pick(1, 5);
		for (int i = 0; i < n; i++)
			d.children.push_back(block(0));
		return d;
	}

private:

	int pick(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(m_rng); }

	bool chance(int percent) { return pick(1, 100) <= percent; }

	// Pieces of text full of syntax characters (no URLs or e-mail addresses: the autolinks would read them as links).
	std::string piece()
	{
		static const char *pieces[] = {
			"a", "word", "é", "ɛ̃", "ʁ", " ", "  ", "\t", "*", "**", "_", "__", "a_b", "[", "]", "[ʁ]", "](", "(", ")",
			"<", ">", "<b>", "</i>", "<!--", "&", "&amp;", "&#32;", "&x", "#", "##", "# ", "1.", "1. ", "2)", "- ",
			"-", "+ ", "+", "=", "===", "---", "***", "~", "~~", "a~e", "`", "``", "\\", "\\*", "|", "!", "![",
			"[ ]", "[x]", ":", "C:\\Users", "\"", "'", "{", "}", "^", "$", "%", "?", "0", "9.", "x.",
		};
		return pieces[pick(0, int(std::size(pieces)) - 1)];
	}

	std::string words(int lo, int hi)
	{
		std::string s;
		int n = pick(lo, hi);
		for (int i = 0; i < n; i++)
			s += piece();
		return s;
	}

	// Text that starts and ends with a letter: emphasis next to punctuation cannot always be written (see
	// markdown.hpp), so spans and links get letters at their edges.
	Node lettered()
	{
		return Node::make_text(String("x" + words(0, 3) + "y"));
	}

	std::vector<Node> inlines(int depth, bool breaks)
	{
		std::vector<Node> out;
		int n = pick(1, 4);
		for (int i = 0; i < n; i++)
		{
			int kind = depth >= 2 ? 0 : pick(0, 9);
			switch (kind)
			{
				case 1:
				case 2:
				case 3:
				{
					static const NodeType spans[] = { NodeType::Emphasis, NodeType::Strong, NodeType::Strikethrough };
					Node span(spans[kind - 1]);
					span.children.push_back(lettered());
					if (chance(40))
					{
						for (auto &c : inlines(depth + 1, false))
							span.children.push_back(std::move(c));
						span.children.push_back(lettered());
					}
					out.push_back(std::move(span));
					// Something between two spans: `**a***b*` and the like are a different problem.
					out.push_back(Node::make_text(String(" ")));
					break;
				}
				case 4:
				{
					Node c(NodeType::Code);
					c.text = String(words(1, 3));
					out.push_back(std::move(c));
					break;
				}
				case 5:
				{
					static const char *urls[] = { "https://example.org/a_b?x=1&y=2", "my file.txt", "a(b)c", "a)b",
					                              "<x>", "../notes/x.md", "C:\\data\\x.wav", "&amp;", "" };
					Node l(NodeType::Link);
					l.url = String(urls[pick(0, int(std::size(urls)) - 1)]);
					l.children.push_back(lettered());
					if (chance(20))
						l.title = String("a \"title\" \\ here");
					out.push_back(std::move(l));
					out.push_back(Node::make_text(String(" ")));
					break;
				}
				case 6:
					if (breaks && !out.empty())
					{
						out.push_back(Node(NodeType::LineBreak));
						break;
					}
					[[fallthrough]];
				default:
					out.push_back(Node::make_text(String(words(1, 4))));
					break;
			}
		}
		return out;
	}

	Node block(int depth)
	{
		int kind = depth >= 2 ? pick(0, 1) : pick(0, 7);
		switch (kind)
		{
			case 1:
			{
				Node h(NodeType::Heading);
				h.level = pick(1, 6);
				h.children = inlines(0, false);
				return h;
			}
			case 2:
			case 3:
			{
				Node l(NodeType::List);
				l.list_type = kind == 2 ? md::ListType::Bullet : md::ListType::Ordered;
				l.start = pick(1, 12);
				int n = pick(1, 3);
				bool tasks = l.list_type == md::ListType::Bullet && chance(40);
				for (int i = 0; i < n; i++)
				{
					Node it(NodeType::Item);
					if (tasks)
						it.task = chance(50) ? md::TaskState::Checked : md::TaskState::Unchecked;
					Node p(NodeType::Paragraph);
					p.children = inlines(0, true);
					it.children.push_back(std::move(p));
					if (chance(25))
						it.children.push_back(block(depth + 1));
					l.children.push_back(std::move(it));
				}
				return l;
			}
			case 4:
			{
				Node q(NodeType::BlockQuote);
				q.children.push_back(block(depth + 1));
				if (chance(30))
					q.children.push_back(block(depth + 1));
				return q;
			}
			case 5:
			{
				Node c(NodeType::CodeBlock);
				c.info = String(chance(50) ? "phon" : "");
				std::string code;
				int n = pick(1, 3);
				for (int i = 0; i < n; i++)
					code += words(0, 4) + "\n";
				if (chance(30))
					code += "```\n";
				c.text = String(code);
				return c;
			}
			case 6:
				return Node(NodeType::ThematicBreak);
			default:
			{
				Node p(NodeType::Paragraph);
				p.children = inlines(0, true);
				return p;
			}
		}
	}

	std::mt19937 m_rng;
};

// The first lines where two dumps differ, with some context.
static std::string diff(const std::string &a, const std::string &b)
{
	auto lines = [](const std::string &s) {
		std::vector<std::string> v;
		size_t start = 0;
		for (size_t nl; (nl = s.find('\n', start)) != std::string::npos; start = nl + 1)
			v.push_back(s.substr(start, nl - start));
		return v;
	};
	auto la = lines(a), lb = lines(b);
	size_t i = 0;
	while (i < la.size() && i < lb.size() && la[i] == lb[i])
		i++;
	std::string out;
	size_t from = i >= 3 ? i - 3 : 0;
	for (size_t k = from; k < i; k++)
		out += "      " + la[k] + "\n";
	for (size_t k = i; k < std::min(la.size(), i + 4); k++)
		out += "    - " + la[k] + "\n";
	for (size_t k = i; k < std::min(lb.size(), i + 4); k++)
		out += "    + " + lb[k] + "\n";
	return out;
}

static void test_random_documents()
{
	std::printf("\n== Random documents\n");
	const int count = 20000;
	int failures = 0;
	for (int i = 0; i < count; i++)
	{
		Generator gen(unsigned(i) + 1);
		Node d = gen.document();
		std::string markdown = to_markdown(d);
		std::string before = canonical_dump(d);
		std::string after = canonical_dump(md::parse(markdown));
		if (before != after)
		{
			if (++failures <= 8)
				std::printf("    seed %d\n    markdown: %s\n%s\n", i + 1, show(markdown).c_str(), diff(before, after).c_str());
		}
		else if (to_markdown(md::parse(markdown)) != markdown)
		{
			if (++failures <= 5)
				std::printf("    seed %d: not idempotent\n    markdown: %s\n", i + 1, show(markdown).c_str());
		}
	}
	check(failures == 0, std::to_string(count) + " random documents read back as written (" +
	                     std::to_string(failures) + " failures)");
}


int main(int argc, char **argv)
{
	// test_markdown SEED: show one random document in full.
	if (argc > 1)
	{
		Generator gen(unsigned(std::stoul(argv[1])));
		Node d = gen.document();
		std::string markdown = to_markdown(d);
		std::printf("markdown:\n%s\ntree:\n%s\ncanonical tree:\n%s\nread back:\n%s", markdown.c_str(),
		            str(md::dump(d)).c_str(), canonical_dump(d).c_str(), canonical_dump(md::parse(markdown)).c_str());
		return 0;
	}

	test_canonical_form();
	test_escaping();
	test_idempotence();
	test_front_matter();
	test_random_documents();

	std::printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
	return g_failures == 0 ? 0 : 1;
}
