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
 * Purpose: the front matter of a Markdown document: a block of YAML between two lines of three dashes at the very     *
 * top of the file, which holds its metadata. This is the convention of Pandoc, Quarto, R Markdown, Jekyll, Hugo and   *
 * Obsidian (whose "properties" it stores); GitHub shows it as a table. CommonMark itself has no metadata: a parser    *
 * would read the block as a thematic break followed by a heading, so it is split off before parsing.                 *
 *                                                                                                                     *
 *     ---                                                                                                             *
 *     description: Outliers found in the second session                                                               *
 *     speaker: F03                                                                                                    *
 *     age: 34                                                                                                         *
 *     tags: [vowels, outliers]                                                                                        *
 *     ---                                                                                                             *
 *                                                                                                                     *
 * Only the YAML that metadata needs is understood: one entry per line, `key: value`, the value a plain, single-quoted *
 * or double-quoted scalar. Anything else (lists, maps, block scalars, anchors, comments) is kept verbatim, attached   *
 * to its entry, and written back as it was: a document written by another program loses nothing. An entry whose     *
 * value did not change is also written back exactly as it was read.                                                  *
 *                                                                                                                     *
 * No dependency on the Markdown parser: the application layer (phon/application/note.cpp) uses this header without   *
 * linking cmark-gfm.                                                                                                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_FRONT_MATTER_HPP
#define PHONOMETRICA_FRONT_MATTER_HPP

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
#include <phon/string.hpp>

namespace phonometrica::markdown {

struct FrontMatterEntry
{
	enum class Kind : uint8_t
	{
		Plain,   // key: value, the value unquoted (it may be a number or a boolean)
		Quoted,  // key: "value" or key: 'value' (always text)
		Raw      // anything else (a list, a map, a block scalar, a comment...): only `source` is meaningful
	};

	Kind kind = Kind::Raw;
	String key;     // empty for a comment
	String value;   // the value, unquoted and unescaped
	String source;  // the lines of the entry as they were read, without the final new line

	bool is_scalar() const { return kind != Kind::Raw; }
};

struct FrontMatter
{
	bool present = false;
	std::vector<FrontMatterEntry> entries;

	// The first scalar entry with this key, or null.
	const FrontMatterEntry *find(std::string_view key) const
	{
		for (auto &e : entries)
		{
			if (e.is_scalar() && e.key.view() == key)
				return &e;
		}
		return nullptr;
	}
};

namespace detail {

inline std::string_view trim_view(std::string_view s)
{
	size_t a = 0, b = s.size();
	while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r'))
		a++;
	while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r'))
		b--;
	return s.substr(a, b - a);
}

inline void append_utf8(std::string &out, uint32_t cp)
{
	if (cp < 0x80)
	{
		out += char(cp);
	}
	else if (cp < 0x800)
	{
		out += char(0xC0 | (cp >> 6));
		out += char(0x80 | (cp & 0x3F));
	}
	else if (cp < 0x10000)
	{
		out += char(0xE0 | (cp >> 12));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	}
	else
	{
		out += char(0xF0 | (cp >> 18));
		out += char(0x80 | ((cp >> 12) & 0x3F));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	}
}

// Parse a quoted scalar that starts at s[0] (a quote) and must end the string (comments aside). Returns false if it
// is not a complete one-line quoted scalar.
inline bool parse_quoted(std::string_view s, std::string &out)
{
	char q = s[0];
	size_t i = 1;
	out.clear();
	while (i < s.size())
	{
		char c = s[i];
		if (q == '\'' && c == '\'')
		{
			if (i + 1 < s.size() && s[i + 1] == '\'')
			{
				out += '\'';
				i += 2;
				continue;
			}
			break;
		}
		if (q == '"' && c == '"')
			break;
		if (q == '"' && c == '\\' && i + 1 < s.size())
		{
			char e = s[i + 1];
			i += 2;
			switch (e)
			{
				case 'n': out += '\n'; break;
				case 't': out += '\t'; break;
				case 'r': out += '\r'; break;
				case '0': out += '\0'; break;
				case '"': out += '"'; break;
				case '\\': out += '\\'; break;
				case '/': out += '/'; break;
				case ' ': out += ' '; break;
				case 'x':
				case 'u':
				case 'U':
				{
					size_t n = e == 'x' ? 2 : e == 'u' ? 4 : 8;
					if (i + n > s.size())
						return false;
					uint32_t cp = 0;
					for (size_t k = 0; k < n; k++)
					{
						char h = s[i + k];
						cp <<= 4;
						if (h >= '0' && h <= '9') cp |= uint32_t(h - '0');
						else if (h >= 'a' && h <= 'f') cp |= uint32_t(h - 'a' + 10);
						else if (h >= 'A' && h <= 'F') cp |= uint32_t(h - 'A' + 10);
						else return false;
					}
					append_utf8(out, cp);
					i += n;
					break;
				}
				default:
					return false;
			}
			continue;
		}
		out += c;
		i++;
	}
	if (i >= s.size())
		return false; // no closing quote on this line
	std::string_view rest = trim_view(s.substr(i + 1));
	return rest.empty() || rest[0] == '#';
}

// Split `line` into a key and the rest after the colon. Returns false if the line is not `key: ...`.
inline bool split_key(std::string_view line, std::string &key, std::string_view &rest)
{
	if (line.empty())
		return false;
	if (line[0] == '"' || line[0] == '\'')
	{
		// A quoted key: find its end, then the colon.
		char q = line[0];
		size_t i = 1;
		while (i < line.size() && line[i] != q)
			i += (q == '"' && line[i] == '\\') ? 2 : 1;
		if (i >= line.size())
			return false;
		std::string unquoted;
		if (!parse_quoted(line.substr(0, i + 1), unquoted))
			return false;
		std::string_view after = line.substr(i + 1);
		size_t k = 0;
		while (k < after.size() && after[k] == ' ')
			k++;
		if (k >= after.size() || after[k] != ':')
			return false;
		if (k + 1 < after.size() && after[k + 1] != ' ' && after[k + 1] != '\t')
			return false;
		key = unquoted;
		rest = after.substr(k + 1);
		return true;
	}
	// A plain key: up to the first colon followed by a space or the end of the line.
	for (size_t i = 0; i < line.size(); i++)
	{
		if (line[i] == ':' && (i + 1 == line.size() || line[i + 1] == ' ' || line[i + 1] == '\t'))
		{
			key = std::string(trim_view(line.substr(0, i)));
			if (key.empty() || key[0] == '-' || key[0] == '?' || key[0] == '[' || key[0] == '{' || key[0] == '&' ||
			    key[0] == '*' || key[0] == '!' || key[0] == '|' || key[0] == '>' || key[0] == '%' || key[0] == '@' ||
			    key[0] == '`')
			{
				return false;
			}
			rest = line.substr(i + 1);
			return true;
		}
	}
	return false;
}

// Read the value of a `key: value` line into `entry`. Values that are not a one-line scalar make the entry raw.
inline void read_value(std::string_view rest, FrontMatterEntry &entry)
{
	std::string_view v = trim_view(rest);
	if (v.empty())
	{
		// key: with nothing after it (a list or a map may follow on the next lines; or a null value).
		entry.kind = FrontMatterEntry::Kind::Raw;
		return;
	}
	char c = v[0];
	if (c == '"' || c == '\'')
	{
		std::string out;
		if (parse_quoted(v, out))
		{
			entry.kind = FrontMatterEntry::Kind::Quoted;
			entry.value = String(out);
		}
		else
		{
			entry.kind = FrontMatterEntry::Kind::Raw;
		}
		return;
	}
	if (c == '[' || c == '{' || c == '|' || c == '>' || c == '&' || c == '*' || c == '!' || c == '%' || c == '@' ||
	    c == '`' || c == '#')
	{
		entry.kind = FrontMatterEntry::Kind::Raw;
		return;
	}
	// A plain scalar, without a trailing comment.
	size_t hash = std::string_view::npos;
	for (size_t i = 1; i < v.size(); i++)
	{
		if (v[i] == '#' && (v[i - 1] == ' ' || v[i - 1] == '\t'))
		{
			hash = i;
			break;
		}
	}
	if (hash != std::string_view::npos)
		v = trim_view(v.substr(0, hash));
	if (v == "~" || v == "null" || v == "Null" || v == "NULL")
	{
		entry.kind = FrontMatterEntry::Kind::Raw;
		return;
	}
	entry.kind = FrontMatterEntry::Kind::Plain;
	entry.value = String(v.data(), intptr_t(v.size()));
}

// Whether a line closes the front matter.
inline bool is_closing(std::string_view line)
{
	line = trim_view(line);
	return line == "---" || line == "...";
}

inline bool looks_like_number(std::string_view s)
{
	size_t i = 0;
	if (i < s.size() && (s[i] == '+' || s[i] == '-'))
		i++;
	size_t digits = 0;
	while (i < s.size() && s[i] >= '0' && s[i] <= '9')
	{
		i++;
		digits++;
	}
	if (i < s.size() && s[i] == '.')
	{
		i++;
		while (i < s.size() && s[i] >= '0' && s[i] <= '9')
		{
			i++;
			digits++;
		}
	}
	if (digits == 0)
		return false;
	if (i < s.size() && (s[i] == 'e' || s[i] == 'E'))
	{
		i++;
		if (i < s.size() && (s[i] == '+' || s[i] == '-'))
			i++;
		size_t exp = 0;
		while (i < s.size() && s[i] >= '0' && s[i] <= '9')
		{
			i++;
			exp++;
		}
		if (exp == 0)
			return false;
	}
	return i == s.size();
}

// Words that YAML reads as something other than text when they are not quoted.
inline bool is_special_word(std::string_view s)
{
	static const char *words[] = {
		"true", "True", "TRUE", "false", "False", "FALSE", "yes", "Yes", "YES", "no", "No", "NO", "on", "On", "ON",
		"off", "Off", "OFF", "y", "Y", "n", "N", "null", "Null", "NULL", "~", ".inf", ".Inf", ".INF", "-.inf",
		"-.Inf", "-.INF", ".nan", ".NaN", ".NAN"
	};
	for (auto *w : words)
	{
		if (s == w)
			return true;
	}
	return false;
}

// Whether a text can be written without quotes and read back as the same text.
inline bool is_plain_safe(std::string_view s)
{
	if (s.empty() || s.front() == ' ' || s.back() == ' ' || s.front() == '\t' || s.back() == '\t')
		return false;
	if (is_special_word(s) || looks_like_number(s))
		return false;
	if (std::string_view("-?:,[]{}#&*!|>'\"%@`").find(s.front()) != std::string_view::npos)
		return false;
	for (size_t i = 0; i < s.size(); i++)
	{
		auto c = static_cast<unsigned char>(s[i]);
		if (c < 0x20 || c == 0x7F)
			return false;
		if (c == ':' && (i + 1 == s.size() || s[i + 1] == ' '))
			return false;
		if (c == '#' && i > 0 && s[i - 1] == ' ')
			return false;
	}
	// Strings such as 0x1F, 1_000 or 2026-12-13 are read as numbers or dates by some YAML readers.
	if (s.front() >= '0' && s.front() <= '9')
	{
		bool other = false;
		for (char c : s)
		{
			if (!((c >= '0' && c <= '9') || c == '-' || c == '_' || c == ':' || c == '.' || c == 'x' || c == 'o' ||
			      c == 'b' || c == 'T' || c == 'Z' || c == '+'))
			{
				other = true;
			}
		}
		if (!other)
			return false;
	}
	return true;
}

inline std::string double_quoted(std::string_view s)
{
	std::string out = "\"";
	for (char ch : s)
	{
		auto c = static_cast<unsigned char>(ch);
		switch (ch)
		{
			case '"': out += "\\\""; break;
			case '\\': out += "\\\\"; break;
			case '\n': out += "\\n"; break;
			case '\t': out += "\\t"; break;
			case '\r': out += "\\r"; break;
			default:
				if (c < 0x20 || c == 0x7F)
				{
					char buf[8];
					std::snprintf(buf, sizeof buf, "\\x%02X", c);
					out += buf;
				}
				else
				{
					out += ch;
				}
		}
	}
	out += '"';
	return out;
}

} // namespace detail

// Whether a plain (unquoted) value reads as a boolean or a number in YAML (the ones Phonometrica uses: true and false,
// and decimal numbers).
inline bool is_yaml_boolean(std::string_view s, bool *value = nullptr)
{
	if (s == "true" || s == "True" || s == "TRUE")
	{
		if (value) *value = true;
		return true;
	}
	if (s == "false" || s == "False" || s == "FALSE")
	{
		if (value) *value = false;
		return true;
	}
	return false;
}

inline bool is_yaml_number(std::string_view s)
{
	return detail::looks_like_number(s);
}

// A key or a text value written as YAML: plain if that reads back as the same text, double-quoted otherwise.
inline String yaml_text(std::string_view s)
{
	if (detail::is_plain_safe(s))
		return String(s.data(), intptr_t(s.size()));
	return String(detail::double_quoted(s));
}

// The line of an entry: `key: value`, `value` being already written as YAML (see yaml_text).
inline String yaml_line(std::string_view key, std::string_view yaml_value)
{
	std::string line(yaml_text(key).view());
	line += ": ";
	line += yaml_value;
	return String(line);
}

// Split a document into its front matter and its body. Without front matter (no line of three dashes at the very
// top, or no closing line), the body is the whole text. A byte order mark at the start is skipped.
inline FrontMatter split_front_matter(std::string_view text, std::string_view *body = nullptr)
{
	FrontMatter fm;
	std::string_view s = text;
	if (s.substr(0, 3) == "\xEF\xBB\xBF")
		s.remove_prefix(3);

	auto next_line = [](std::string_view s, size_t pos, std::string_view &line) -> size_t {
		size_t nl = s.find('\n', pos);
		if (nl == std::string_view::npos)
		{
			line = s.substr(pos);
			return s.size();
		}
		line = s.substr(pos, nl - pos);
		return nl + 1;
	};

	std::string_view first;
	size_t pos = next_line(s, 0, first);
	if (detail::trim_view(first) != "---" || first.substr(0, 3) != "---")
	{
		if (body)
			*body = text;
		return fm;
	}

	// Find the closing line first: without one, there is no front matter.
	size_t end_pos = std::string_view::npos, after = 0;
	for (size_t p = pos; p < s.size();)
	{
		std::string_view line;
		size_t q = next_line(s, p, line);
		if (detail::is_closing(line) && (line.substr(0, 3) == "---" || line.substr(0, 3) == "..."))
		{
			end_pos = p;
			after = q;
			break;
		}
		p = q;
	}
	if (end_pos == std::string_view::npos)
	{
		if (body)
			*body = text;
		return fm;
	}

	fm.present = true;
	for (size_t p = pos; p < end_pos;)
	{
		std::string_view line;
		p = next_line(s, p, line);
		if (!line.empty() && line.back() == '\r')
			line.remove_suffix(1);
		std::string_view trimmed = detail::trim_view(line);

		bool continuation = !line.empty() && (line[0] == ' ' || line[0] == '\t' || line[0] == '-');
		if (trimmed.empty())
		{
			// Blank lines belong to a raw entry (a block scalar may hold them); elsewhere they are dropped.
			if (!fm.entries.empty() && fm.entries.back().kind == FrontMatterEntry::Kind::Raw &&
			    !fm.entries.back().key.empty())
			{
				fm.entries.back().source.append("\n");
			}
			continue;
		}
		if (continuation && !fm.entries.empty() && !fm.entries.back().key.empty())
		{
			auto &e = fm.entries.back();
			e.kind = FrontMatterEntry::Kind::Raw;
			e.source.append("\n");
			e.source.append(line);
			continue;
		}

		FrontMatterEntry entry;
		entry.source = String(line.data(), intptr_t(line.size()));
		std::string key;
		std::string_view rest;
		if (trimmed[0] != '#' && detail::split_key(line, key, rest))
		{
			entry.key = String(key);
			detail::read_value(rest, entry);
		}
		else
		{
			entry.kind = FrontMatterEntry::Kind::Raw; // a comment, or something we do not understand
		}
		fm.entries.push_back(std::move(entry));
	}

	// Blank lines kept at the end of a raw entry are not part of it.
	for (auto &e : fm.entries)
	{
		auto v = e.source.view();
		size_t k = v.size();
		while (k > 0 && v[k - 1] == '\n')
			k--;
		if (k < v.size())
			e.source = String(v.substr(0, k));
	}

	if (body)
	{
		std::string_view b = s.substr(after);
		// The blank line that usually separates the front matter from the text is not part of the text.
		while (!b.empty() && (b.front() == '\n' || b.front() == '\r'))
			b.remove_prefix(1);
		*body = b;
	}
	return fm;
}

// Write a front matter block (with its final new line), from the source lines of its entries. Empty if there are no
// entries.
inline String write_front_matter(const std::vector<String> &lines)
{
	if (lines.empty())
		return String();
	std::string out = "---\n";
	for (auto &line : lines)
	{
		out.append(line.view());
		out += '\n';
	}
	out += "---\n";
	return String(out);
}

// The metadata of a script: the same block, at the very top of the file (after a `#!` line, if there is one), in lines
// of comments:
//
//     # ---
//     # description: Formants of the stressed vowels
//     # Project: PFC
//     # ---
//
// Without a closing line, or if a line in between is not a comment, there is no block: a header made of ordinary
// comments is left alone.
struct CommentBlock
{
	FrontMatter front_matter;
	size_t begin = 0; // where the block is, or where it would be inserted
	size_t end = 0;   // after its final new line
};

inline CommentBlock find_comment_block(std::string_view text)
{
	CommentBlock block;
	auto line_end = [&](size_t pos) {
		size_t nl = text.find('\n', pos);
		return nl == std::string_view::npos ? text.size() : nl + 1;
	};
	// The text of a line of comment, without the `#` and the space that follows it.
	auto comment = [&](size_t from, size_t to, std::string_view &content) {
		std::string_view line = text.substr(from, to - from);
		while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
			line.remove_suffix(1);
		if (line.empty() || line[0] != '#')
			return false;
		line.remove_prefix(1);
		if (!line.empty() && line[0] == ' ')
			line.remove_prefix(1);
		content = line;
		return true;
	};

	size_t pos = text.substr(0, 3) == "\xEF\xBB\xBF" ? 3 : 0;
	if (text.substr(pos, 2) == "#!")
		pos = line_end(pos);
	block.begin = block.end = pos;

	std::string_view content;
	size_t next = line_end(pos);
	if (!comment(pos, next, content) || detail::trim_view(content) != "---" || content[0] != '-')
		return block;

	std::string yaml = "---\n";
	for (pos = next; pos < text.size(); pos = next)
	{
		next = line_end(pos);
		if (!comment(pos, next, content))
			return block;
		yaml += content;
		yaml += '\n';
		if (content.substr(0, 3) == "---" && detail::is_closing(content))
		{
			block.front_matter = split_front_matter(yaml);
			block.end = next;
			return block;
		}
	}
	return block;
}

// The text of a script with these entries (see write_front_matter) in place of `block`, which comes from
// find_comment_block(text). Without entries, the block is removed.
inline String replace_comment_block(std::string_view text, const CommentBlock &block, const std::vector<String> &lines)
{
	std::string_view before = text.substr(0, block.begin), after = text.substr(block.end);
	size_t nl = text.find('\n');
	std::string_view eol = (nl != std::string_view::npos && nl > 0 && text[nl - 1] == '\r') ? "\r\n" : "\n";
	std::string out(before);

	auto starts_with_blank_line = [&]() { return after.substr(0, 1) == "\n" || after.substr(0, 2) == "\r\n"; };

	if (lines.empty())
	{
		if (block.front_matter.present && starts_with_blank_line())
			after.remove_prefix(after[0] == '\r' ? 2 : 1);
		out += after;
		return String(out);
	}

	if (!before.empty() && before.back() != '\n' && before.substr(0, 3) != "\xEF\xBB\xBF")
		out += eol; // a `#!` line alone
	out += "# ---";
	out += eol;
	for (auto &entry : lines)
	{
		// An entry that was kept as it was may have several lines.
		std::string_view s = entry.view();
		for (;;)
		{
			size_t end = s.find('\n');
			std::string_view line = s.substr(0, end);
			out += line.empty() ? "#" : "# ";
			out += line;
			out += eol;
			if (end == std::string_view::npos)
				break;
			s.remove_prefix(end + 1);
		}
	}
	out += "# ---";
	out += eol;
	// Set apart from the code: a comment right above a function is its documentation.
	if (!block.front_matter.present && !after.empty() && !starts_with_blank_line())
		out += eol;
	out += after;
	return String(out);
}

} // namespace phonometrica::markdown

#endif // PHONOMETRICA_FRONT_MATTER_HPP
