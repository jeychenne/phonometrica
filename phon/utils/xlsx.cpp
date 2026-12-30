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
 * Created: 30/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <exception>
#include <phon/error.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/xlsx.hpp>
#include <phon/third_party/fast_float/fast_float.h>
#include <phon/third_party/pugixml/pugixml.hpp>

#define MINIZ_HEADER_FILE_ONLY
#include <phon/third_party/zip/miniz.h>

#if PHON_WINDOWS
#	include <share.h>
#endif

namespace phonometrica::utils {

namespace {

// Limits against files made to exhaust the memory. They are far above the size of real files.
constexpr mz_uint64 MAX_SMALL_PART = mz_uint64(256) << 20;      // workbook, relationships, styles: loaded as a tree
constexpr mz_uint64 MAX_SHARED_STRINGS = mz_uint64(2) << 30;
constexpr size_t MAX_XML_TOKEN = size_t(64) << 20;              // a tag, or the text between two tags

std::string to_std(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

String to_string(std::string_view s)
{
	return String(s.data(), intptr_t(s.size()));
}

std::runtime_error damaged(const std::string &details)
{
	return error("the XLSX file is damaged: %", details);
}

// The name of an XML element or attribute without its namespace prefix. Prefixes are free: most programs write
// <row>, but <x:row> is as correct.
std::string_view local_name(std::string_view name)
{
	auto colon = name.find(':');
	return colon == std::string_view::npos ? name : name.substr(colon + 1);
}

bool parse_integer(std::string_view s, intptr_t &value)
{
	auto result = std::from_chars(s.data(), s.data() + s.size(), value);
	return result.ec == std::errc() && result.ptr == s.data() + s.size();
}

bool is_true(std::string_view s)
{
	return s == "1" || s == "true";
}

void append_utf8(std::string &out, char32_t c)
{
	if (c < 0x80) {
		out.push_back(char(c));
	}
	else if (c < 0x800)
	{
		out.push_back(char(0xC0 | (c >> 6)));
		out.push_back(char(0x80 | (c & 0x3F)));
	}
	else if (c < 0x10000)
	{
		out.push_back(char(0xE0 | (c >> 12)));
		out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
		out.push_back(char(0x80 | (c & 0x3F)));
	}
	else
	{
		out.push_back(char(0xF0 | (c >> 18)));
		out.push_back(char(0x80 | ((c >> 12) & 0x3F)));
		out.push_back(char(0x80 | ((c >> 6) & 0x3F)));
		out.push_back(char(0x80 | (c & 0x3F)));
	}
}

bool is_surrogate(char32_t c)
{
	return c >= 0xD800 && c <= 0xDFFF;
}

// Next code point of a UTF-8 text, which cannot be empty: its length in bytes, or 0 if the bytes are not valid.
size_t decode_utf8(std::string_view s, char32_t &c)
{
	auto byte = [&](size_t i) { return (unsigned char) s[i]; };
	unsigned char first = byte(0);
	size_t length;
	char32_t least;

	if (first < 0x80) { c = first; return 1; }
	else if ((first & 0xE0) == 0xC0) { length = 2; c = first & 0x1F; least = 0x80; }
	else if ((first & 0xF0) == 0xE0) { length = 3; c = first & 0x0F; least = 0x800; }
	else if ((first & 0xF8) == 0xF0) { length = 4; c = first & 0x07; least = 0x10000; }
	else return 0;

	if (s.size() < length) return 0;
	for (size_t i = 1; i < length; i++)
	{
		if ((byte(i) & 0xC0) != 0x80) return 0;
		c = (c << 6) | (byte(i) & 0x3F);
	}
	return (c < least || c > 0x10FFFF || is_surrogate(c)) ? 0 : length;
}

// Code of an escape sequence of Excel (_x000D_) at the beginning of `s`, or -1. It stands for a UTF-16 code unit that
// XML does not accept, or for the underscore of a text that looks like such a sequence.
int excel_escape(std::string_view s)
{
	if (s.size() < 7 || s[0] != '_' || s[1] != 'x' || s[6] != '_') return -1;
	int code = 0;
	auto result = std::from_chars(s.data() + 2, s.data() + 6, code, 16);
	return result.ec == std::errc() && result.ptr == s.data() + 6 ? code : -1;
}

// Replace the escape sequences of Excel.
void unescape_excel(std::string &text)
{
	if (text.find("_x") == std::string::npos) return;

	std::string_view in(text);
	std::string out;
	out.reserve(text.size());
	for (size_t i = 0; i < in.size(); )
	{
		int code = excel_escape(in.substr(i));
		if (code < 0)
		{
			out.push_back(in[i++]);
			continue;
		}
		i += 7;
		char32_t c = char32_t(code);
		if (is_surrogate(c))
		{
			// Two sequences for a character beyond U+FFFF.
			int low = excel_escape(in.substr(i));
			if (c < 0xDC00 && low >= 0xDC00 && low <= 0xDFFF)
			{
				c = 0x10000 + ((c - 0xD800) << 10) + (char32_t(low) - 0xDC00);
				i += 7;
			}
			else {
				c = 0xFFFD;
			}
		}
		append_utf8(out, c);
	}
	text = std::move(out);
}

// Add the text of an XML element or attribute, whose entities are replaced and line breaks normalized.
void append_xml_text(std::string &out, std::string_view raw)
{
	size_t start = 0;
	for (;;)
	{
		size_t i = raw.find_first_of("&\r", start);
		if (i == std::string_view::npos) break;
		out.append(raw.substr(start, i - start));

		if (raw[i] == '\r')
		{
			out.push_back('\n');
			start = i + 1;
			if (start < raw.size() && raw[start] == '\n') start++;
			continue;
		}

		size_t end = raw.find(';', i);
		if (end == std::string_view::npos) throw damaged("unfinished XML entity");
		auto name = raw.substr(i + 1, end - i - 1);
		if (name == "amp") out.push_back('&');
		else if (name == "lt") out.push_back('<');
		else if (name == "gt") out.push_back('>');
		else if (name == "quot") out.push_back('"');
		else if (name == "apos") out.push_back('\'');
		else
		{
			uint32_t code = 0;
			bool hexadecimal = name.starts_with("#x");
			auto digits = name.substr(std::min<size_t>(name.size(), hexadecimal ? 2 : 1));
			auto result = std::from_chars(digits.data(), digits.data() + digits.size(), code, hexadecimal ? 16 : 10);
			if (!name.starts_with('#') || result.ec != std::errc() || result.ptr != digits.data() + digits.size() ||
			    code == 0 || code > 0x10FFFF || is_surrogate(code)) {
				throw damaged("unknown XML entity");
			}
			append_utf8(out, code);
		}
		start = end + 1;
	}
	out.append(raw.substr(start));
}


// ── Archive ──────────────────────────────────────────────────────────────────────────────────────────────────────────

class InputArchive final
{
public:

	explicit InputArchive(const String &path)
	{
#if PHON_WINDOWS
		// The usual functions refuse a file that is open in Excel.
		m_file = _wfsopen(path.to_wide().c_str(), L"rb", _SH_DENYNO);
#else
		m_file = std::fopen(path.data(), "rb");
#endif
		if (!m_file) throw error("Cannot open file \"%\"", path);

		unsigned char signature[8] = { 0 };
		size_t n = std::fread(signature, 1, sizeof(signature), m_file);
		std::rewind(m_file);
		mz_zip_zero_struct(&m_zip);
		const unsigned char compound_file[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };

		std::string reason;
		if (n == sizeof(signature) && std::memcmp(signature, compound_file, sizeof(signature)) == 0)
		{
			reason = "it is protected by a password, or in the old format of Excel (.xls). Open it in a spreadsheet program "
			         "and save it as an .xlsx file without a password";
		}
		else if (!mz_zip_reader_init_cfile(&m_zip, m_file, 0, 0))
		{
			reason = signature[0] == 'P' && signature[1] == 'K' ? "the file is damaged or incomplete"
			                                                    : "it is not an XLSX file";
		}
		if (!reason.empty())
		{
			std::fclose(m_file);
			throw error("Cannot read \"%\": %", path, reason);
		}
	}

	InputArchive(const InputArchive &) = delete;
	InputArchive &operator=(const InputArchive &) = delete;

	~InputArchive()
	{
		mz_zip_reader_end(&m_zip);
		std::fclose(m_file);
	}

	// Index of a part of the workbook (the case of the names does not matter), or -1.
	int find(const std::string &part)
	{
		return mz_zip_reader_locate_file(&m_zip, part.c_str(), nullptr, 0);
	}

	mz_zip_archive *handle() { return &m_zip; }

private:

	std::FILE *m_file = nullptr;
	mz_zip_archive m_zip;
};

// Decompresses a part from beginning to end.
class PartStream final
{
public:

	PartStream(InputArchive &archive, const std::string &part, mz_uint64 max_size) :
		m_name(part)
	{
		int index = archive.find(part);
		if (index < 0) throw damaged("it does not contain " + part);

		mz_zip_archive_file_stat info;
		if (!mz_zip_reader_file_stat(archive.handle(), mz_uint(index), &info)) throw damaged("cannot read " + part);
		m_size = info.m_uncomp_size;
		if (m_size > max_size) throw error("the XLSX file cannot be read: % is too large", part);

		m_state = mz_zip_reader_extract_iter_new(archive.handle(), mz_uint(index), 0);
		if (!m_state) throw damaged("cannot read " + part);
	}

	PartStream(const PartStream &) = delete;
	PartStream &operator=(const PartStream &) = delete;

	~PartStream()
	{
		if (m_state) mz_zip_reader_extract_iter_free(m_state);
	}

	mz_uint64 size() const { return m_size; }

	// Read up to `n` bytes; 0 at the end of the part, once its checksum was verified.
	size_t read(char *buffer, size_t n)
	{
		if (!m_state) return 0;
		size_t count = mz_zip_reader_extract_iter_read(m_state, buffer, n);
		m_done += count;
		if (count == 0)
		{
			bool valid = mz_zip_reader_extract_iter_free(m_state);
			m_state = nullptr;
			if (!valid || m_done != m_size) throw damaged(m_name + " cannot be decompressed");
		}
		return count;
	}

private:

	std::string m_name;
	mz_uint64 m_size = 0, m_done = 0;
	mz_zip_reader_extract_iter_state *m_state = nullptr;
};


// ── XML ──────────────────────────────────────────────────────────────────────────────────────────────────────────────

// Small parts are loaded as a tree.
void load_xml(InputArchive &archive, const std::string &part, pugi::xml_document &doc)
{
	PartStream stream(archive, part, MAX_SMALL_PART);
	std::string content(size_t(stream.size()), '\0');
	size_t done = 0;
	while (size_t n = stream.read(content.data() + done, content.size() - done)) done += n;

	auto result = doc.load_buffer(content.data(), content.size());
	if (!result) throw damaged(part + ": " + result.description());
}

pugi::xml_node child(pugi::xml_node node, std::string_view name)
{
	for (auto c : node.children())
		if (local_name(c.name()) == name) return c;
	return pugi::xml_node();
}

// Large parts are read one tag at a time. The views it gives are valid until the next call to next().
class XmlScanner final
{
public:

	enum class Token { Start, End, Text, Finished };

	explicit XmlScanner(PartStream &stream) : m_stream(stream)
	{
		while (m_buffer.size() < 4 && fetch()) { }
		std::string_view head(m_buffer);
		if (head.starts_with("\xEF\xBB\xBF")) {
			m_pos = 3;
		}
		else if (head.starts_with("\xFF\xFE") || head.starts_with("\xFE\xFF")) {
			throw error("the XLSX file cannot be read: its text is encoded in UTF-16");
		}
	}

	// Name of the current tag, without its prefix.
	std::string_view name() const { return m_name; }

	// Text between two tags, to be decoded with append_text().
	void append_text(std::string &out) const
	{
		if (m_literal) out.append(m_text);
		else append_xml_text(out, m_text);
	}

	// Calls f(name, value) for each attribute of the current tag; entities are not replaced in the value.
	template<class F>
	void attributes(F f) const
	{
		auto s = m_attributes;
		for (;;)
		{
			size_t start = s.find_first_not_of(" \t\r\n");
			if (start == std::string_view::npos) return;
			size_t equal = s.find('=', start);
			if (equal == std::string_view::npos) throw damaged("invalid XML attribute");
			auto name = s.substr(start, equal - start);
			while (!name.empty() && std::strchr(" \t\r\n", name.back())) name.remove_suffix(1);
			size_t open = s.find_first_not_of(" \t\r\n", equal + 1);
			if (open == std::string_view::npos || (s[open] != '"' && s[open] != '\'')) throw damaged("invalid XML attribute");
			size_t close = s.find(s[open], open + 1);
			if (close == std::string_view::npos) throw damaged("invalid XML attribute");
			f(local_name(name), s.substr(open + 1, close - open - 1));
			s.remove_prefix(close + 1);
		}
	}

	// An element without content gives a start and an end, whether it is written <v/> or <v></v>.
	Token next()
	{
		if (m_pending_end)
		{
			m_pending_end = false;
			return Token::End;
		}

		for (;;)
		{
			if (m_pos == m_buffer.size() && !fetch())
			{
				if (m_depth != 0) throw damaged("unfinished XML document");
				return Token::Finished;
			}

			if (m_buffer[m_pos] != '<')
			{
				size_t end = find("<", 0);
				if (end == std::string::npos) end = m_buffer.size();
				m_text = view(m_pos, end);
				m_literal = false;
				m_pos = end;
				return Token::Text;
			}

			while (m_buffer.size() - m_pos < 9 && fetch()) { }
			auto rest = view(m_pos, m_buffer.size());

			if (rest.starts_with("<?")) {
				m_pos = close("?>", 2);
			}
			else if (rest.starts_with("<!--")) {
				m_pos = close("-->", 4);
			}
			else if (rest.starts_with("<![CDATA["))
			{
				size_t end = close("]]>", 9);
				m_text = view(m_pos + 9, end - 3);
				m_literal = true;
				m_pos = end;
				return Token::Text;
			}
			else if (rest.starts_with("<!")) {
				throw damaged("unexpected document type declaration");
			}
			else if (rest.starts_with("</"))
			{
				size_t end = close(">", 2);
				auto name = view(m_pos + 2, end - 1);
				m_name = local_name(name.substr(0, name.find_first_of(" \t\r\n")));
				m_pos = end;
				if (--m_depth < 0) throw damaged("unexpected closing tag");
				return Token::End;
			}
			else
			{
				size_t end = close_tag();
				auto tag = view(m_pos + 1, end - 1);
				m_pending_end = tag.ends_with('/');
				if (m_pending_end) tag.remove_suffix(1);
				else m_depth++;
				size_t length = std::min(tag.find_first_of(" \t\r\n"), tag.size());
				m_name = local_name(tag.substr(0, length));
				m_attributes = tag.substr(length);
				m_pos = end;
				return Token::Start;
			}
		}
	}

private:

	std::string_view view(size_t from, size_t to) const
	{
		return std::string_view(m_buffer).substr(from, to - from);
	}

	// Read more text after the current token, and drop what precedes it. The size of the blocks follows that of the
	// token, so that a long one is not searched too many times.
	bool fetch()
	{
		m_buffer.erase(0, m_pos);
		m_pos = 0;
		size_t old = m_buffer.size();
		if (old > MAX_XML_TOKEN) throw damaged("the text of a cell is too long");
		size_t count = std::max<size_t>(old, size_t(1) << 18);
		m_buffer.resize(old + count);
		size_t n = m_stream.read(m_buffer.data() + old, count);
		m_buffer.resize(old + n);
		return n > 0;
	}

	// Position of `what`, at least `offset` bytes after the start of the token, or npos.
	size_t find(std::string_view what, size_t offset)
	{
		for (;;)
		{
			size_t i = m_buffer.find(what, m_pos + offset);
			if (i != std::string::npos) return i;
			offset = std::max(offset, m_buffer.size() - m_pos - std::min(m_buffer.size() - m_pos, what.size() - 1));
			if (!fetch()) return std::string::npos;
		}
	}

	// Position after `what`.
	size_t close(std::string_view what, size_t offset)
	{
		size_t i = find(what, offset);
		if (i == std::string::npos) throw damaged("unfinished XML document");
		return i + what.size();
	}

	// Position after the end of an opening tag. Attributes may contain '>'.
	size_t close_tag()
	{
		char quote = 0;
		for (size_t offset = 1; ; offset++)
		{
			if (m_pos + offset == m_buffer.size() && !fetch()) throw damaged("unfinished XML document");
			char c = m_buffer[m_pos + offset];
			if (quote) {
				if (c == quote) quote = 0;
			}
			else if (c == '"' || c == '\'') {
				quote = c;
			}
			else if (c == '>') {
				return m_pos + offset + 1;
			}
		}
	}

	PartStream &m_stream;
	std::string m_buffer;
	size_t m_pos = 0;
	intptr_t m_depth = 0;
	std::string_view m_name, m_attributes, m_text;
	bool m_literal = false;
	bool m_pending_end = false;
};


// ── Dates ────────────────────────────────────────────────────────────────────────────────────────────────────────────

// Excel stores a date as a number of days, and only the format of the cell distinguishes it from other numbers.
enum class NumberFormat : unsigned char
{
	General,
	Date,
	Time,
	DateTime,
	Duration  // hours can exceed 24: [h]:mm
};

// Formats defined by the standard, which files do not describe. Some of them are only used in East Asian versions.
NumberFormat builtin_format(intptr_t id)
{
	if ((id >= 14 && id <= 17) || (id >= 27 && id <= 31) || id == 36 || (id >= 50 && id <= 54) || id == 57 || id == 58)
		return NumberFormat::Date;
	if ((id >= 18 && id <= 21) || (id >= 32 && id <= 35) || id == 45 || id == 47 || id == 55 || id == 56)
		return NumberFormat::Time;
	if (id == 22) return NumberFormat::DateTime;
	if (id == 46) return NumberFormat::Duration;
	return NumberFormat::General;
}

// Format of a cell from its code, such as "yyyy\-mm\-dd" or "0.00".
NumberFormat parse_format(std::string_view code)
{
	std::string letters;  // those that stand for a part of the date, in lower case
	bool elapsed = false;

	for (size_t i = 0; i < code.size(); i++)
	{
		char c = code[i];
		if (c == ';') break;  // the following formats are those of negative numbers, zero and text
		if (c == '\\' || c == '_' || c == '*') {
			i++;  // the next character is displayed as it is, or gives the width of a space
		}
		else if (c == '"')
		{
			i = code.find('"', i + 1);
			if (i == std::string_view::npos) break;
		}
		else if (c == '[')
		{
			// Color, condition, language, or elapsed time: [Red], [>=100], [$-409], [h].
			size_t end = code.find(']', i);
			if (end == std::string_view::npos) break;
			auto content = code.substr(i + 1, end - i - 1);
			if (!content.empty() && content.find_first_not_of("hH") == std::string_view::npos) { elapsed = true; letters += 'h'; }
			else if (!content.empty() && content.find_first_not_of("mM") == std::string_view::npos) { elapsed = true; letters += 'm'; }
			else if (!content.empty() && content.find_first_not_of("sS") == std::string_view::npos) { elapsed = true; letters += 's'; }
			i = end;
		}
		else if (String::iequals(code.substr(i, 5), "AM/PM")) {
			i += 4;
		}
		else if (String::iequals(code.substr(i, 3), "A/P")) {
			i += 2;
		}
		else if (String::iequals(code.substr(i, 7), "General")) {
			i += 6;
		}
		else if (std::strchr("yYmMdDhHsS", c))
		{
			c = char(c | 0x20);
			if (letters.empty() || letters.back() != c) letters += c;
		}
	}

	if (elapsed) return NumberFormat::Duration;

	// The letter m stands for minutes after hours or before seconds, and for months elsewhere.
	bool date = false, time = false;
	for (size_t i = 0; i < letters.size(); i++)
	{
		char c = letters[i];
		if (c == 'm')
		{
			bool minutes = (i > 0 && letters[i - 1] == 'h') || (i + 1 < letters.size() && letters[i + 1] == 's');
			(minutes ? time : date) = true;
		}
		else if (c == 'h' || c == 's') time = true;
		else date = true;
	}

	if (date) return time ? NumberFormat::DateTime : NumberFormat::Date;
	return time ? NumberFormat::Time : NumberFormat::General;
}

constexpr int64_t MS_PER_DAY = 86400000;

std::string format_time(int64_t ms)
{
	char buffer[40];
	int64_t seconds = ms / 1000;
	int n = std::snprintf(buffer, sizeof(buffer), "%02lld:%02d:%02d", (long long) (seconds / 3600), int(seconds / 60 % 60),
	                      int(seconds % 60));
	if (ms % 1000) std::snprintf(buffer + n, sizeof(buffer) - size_t(n), ".%03d", int(ms % 1000));
	return buffer;
}

// Text of a date, a time or a duration in ISO format; empty if the number is not a valid one.
std::string format_date(double value, NumberFormat format, bool calendar_1904)
{
	constexpr double LAST_DAY = 2958466;  // 31 December 9999
	if (!(std::abs(value) < LAST_DAY)) return std::string();

	const int64_t total = std::llround(value * double(MS_PER_DAY));
	if (format == NumberFormat::Duration) {
		return total < 0 ? "-" + format_time(-total) : format_time(total);
	}

	int64_t days = total / MS_PER_DAY, ms = total % MS_PER_DAY;
	if (ms < 0) { ms += MS_PER_DAY; days--; }

	// A time without a date has no days.
	if (days == 0 && (format == NumberFormat::Time || (ms != 0 && !calendar_1904))) return format_time(ms);

	std::string text;
	if (!calendar_1904 && days == 60)
	{
		// This day does not exist, but Excel counts it to imitate an error of Lotus 1-2-3.
		text = "1900-02-29";
	}
	else
	{
		using namespace std::chrono;
		// Before the false day, the dates of Excel are shifted by one. Negative numbers are not dates in Excel, but they are
		// in LibreOffice, whose calendar has no such shift.
		auto origin = calendar_1904 ? sys_days(year(1904) / January / 1)
		            : days >= 0 && days < 60 ? sys_days(year(1899) / December / 31) : sys_days(year(1899) / December / 30);
		year_month_day date(origin + std::chrono::days(days));
		if (int(date.year()) < 0 || int(date.year()) > 9999) return std::string();
		char buffer[40];
		std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02u", int(date.year()), unsigned(date.month()), unsigned(date.day()));
		text = buffer;
	}

	if (ms != 0 || format != NumberFormat::Date) text += " " + format_time(ms);
	return text;
}

// Date written as text, in files that follow the strict version of the standard: 2026-12-30T14:05:30.
std::string format_iso_date(std::string text, NumberFormat format)
{
	auto t = text.find('T');
	if (t != std::string::npos) text[t] = ' ';
	if (text.ends_with('Z')) text.pop_back();
	auto dot = text.find('.');
	if (dot != std::string::npos && text.find_first_not_of('0', dot + 1) == std::string::npos) text.resize(dot);
	if (t == 0) text.erase(0, 1);
	else if (format == NumberFormat::Date && text.ends_with(" 00:00:00")) text.resize(text.size() - 9);
	return text;
}


// ── Structure of a workbook ──────────────────────────────────────────────────────────────────────────────────────────

struct Relationship
{
	std::string id;
	std::string type;    // last part of the address that identifies it: "worksheet", "styles"...
	std::string target;  // name of the part
};

// Name of a part from the part that refers to it: xl/workbook.xml and worksheets/sheet1.xml give
// xl/worksheets/sheet1.xml.
std::string resolve_part(const std::string &source, std::string_view target)
{
	std::string path;
	if (target.starts_with('/')) target.remove_prefix(1);
	else path = source.substr(0, source.rfind('/') + 1);  // empty if there is no slash

	while (!target.empty())
	{
		size_t end = target.find('/');
		auto name = target.substr(0, end);
		target.remove_prefix(end == std::string_view::npos ? target.size() : end + 1);
		if (name == "..")
		{
			if (!path.empty()) path.pop_back();
			path.resize(path.rfind('/') + 1);
		}
		else if (name != "." && !name.empty())
		{
			path.append(name);
			if (end != std::string_view::npos) path.push_back('/');
		}
	}
	return path;
}

// The parts to which `source` refers; those of the whole file if it is empty.
std::vector<Relationship> read_relationships(InputArchive &archive, const std::string &source)
{
	std::vector<Relationship> result;
	size_t name = source.rfind('/') + 1;
	auto part = source.substr(0, name) + "_rels/" + source.substr(name) + ".rels";
	if (archive.find(part) < 0) return result;

	pugi::xml_document doc;
	load_xml(archive, part, doc);
	for (auto node : doc.document_element().children())
	{
		if (local_name(node.name()) != "Relationship") continue;
		if (std::string_view(node.attribute("TargetMode").value()) == "External") continue;
		std::string type = node.attribute("Type").value();
		result.push_back({node.attribute("Id").value(), type.substr(type.rfind('/') + 1),
		                  resolve_part(source, node.attribute("Target").value())});
	}
	return result;
}

const Relationship *find_relationship(const std::vector<Relationship> &relationships, std::string_view type)
{
	for (auto &r : relationships)
		if (r.type == type) return &r;
	return nullptr;
}

} // namespace


String xlsx_cell_name(intptr_t row, intptr_t column)
{
	std::string name;
	for (intptr_t k = column + 1; k > 0; k = (k - 1) / 26) {
		name.insert(name.begin(), char('A' + (k - 1) % 26));
	}
	return String(name + std::to_string(row));
}


// ── Reader ───────────────────────────────────────────────────────────────────────────────────────────────────────────

struct XlsxReader::Impl
{
	explicit Impl(const String &path) : archive(path) { }

	void read_workbook();
	void read_styles(const std::string &part);
	void read_shared_strings();

	InputArchive archive;
	std::vector<XlsxSheet> sheets;
	String application;
	std::string shared_strings_part;
	std::vector<String> shared_strings;
	bool shared_strings_loaded = false;
	std::vector<NumberFormat> formats;  // for each style of cell
	bool calendar_1904 = false;
};

void XlsxReader::Impl::read_workbook()
{
	auto relationships = read_relationships(archive, std::string());
	auto *main = find_relationship(relationships, "officeDocument");
	if (!main) throw error("it is not an XLSX file");
	if (main->target.ends_with(".bin")) {
		throw error("binary workbooks (.xlsb) are not supported. Save it as an .xlsx file");
	}

	if (auto *properties = find_relationship(relationships, "extended-properties"))
	{
		if (archive.find(properties->target) >= 0)
		{
			pugi::xml_document doc;
			load_xml(archive, properties->target, doc);
			application = String(child(doc.document_element(), "Application").text().get());
		}
	}

	pugi::xml_document doc;
	load_xml(archive, main->target, doc);
	auto workbook = doc.document_element();
	if (local_name(workbook.name()) != "workbook") throw error("it is not an XLSX file");
	calendar_1904 = is_true(child(workbook, "workbookPr").attribute("date1904").value());

	auto parts = read_relationships(archive, main->target);
	for (auto node : child(workbook, "sheets").children())
	{
		if (local_name(node.name()) != "sheet") continue;
		std::string id;
		for (auto attribute : node.attributes())
		{
			// The prefix distinguishes it from other identifiers.
			std::string_view name = attribute.name();
			if (name.ends_with(":id")) id = attribute.value();
		}
		for (auto &part : parts)
		{
			// Chart sheets and the dialogs of old versions have other types.
			if (part.id != id || part.type != "worksheet") continue;
			std::string_view state = node.attribute("state").value();
			sheets.push_back({String(node.attribute("name").value()), state == "hidden" || state == "veryHidden", part.target});
			break;
		}
	}
	if (sheets.empty()) throw error("it does not contain any sheet with cells");

	if (auto *strings = find_relationship(parts, "sharedStrings")) shared_strings_part = strings->target;
	if (auto *styles = find_relationship(parts, "styles"))
		if (archive.find(styles->target) >= 0) read_styles(styles->target);
}

void XlsxReader::Impl::read_styles(const std::string &part)
{
	pugi::xml_document doc;
	load_xml(archive, part, doc);
	auto root = doc.document_element();

	std::vector<std::pair<intptr_t, NumberFormat>> custom;
	for (auto node : child(root, "numFmts").children()) {
		custom.emplace_back(node.attribute("numFmtId").as_llong(-1), parse_format(node.attribute("formatCode").value()));
	}

	for (auto node : child(root, "cellXfs").children())
	{
		if (local_name(node.name()) != "xf") continue;
		intptr_t id = node.attribute("numFmtId").as_llong(0);
		auto it = std::find_if(custom.begin(), custom.end(), [id](auto &c) { return c.first == id; });
		formats.push_back(it != custom.end() ? it->second : builtin_format(id));
	}
}

void XlsxReader::Impl::read_shared_strings()
{
	if (shared_strings_loaded) return;
	shared_strings_loaded = true;
	// The part is declared but missing in some files that contain no text.
	if (shared_strings_part.empty() || archive.find(shared_strings_part) < 0) return;

	PartStream stream(archive, shared_strings_part, MAX_SHARED_STRINGS);
	XmlScanner xml(stream);
	std::string text;
	bool in_text = false;
	int phonetic = 0;  // inside a phonetic guide, which is not part of the text

	for (;;)
	{
		auto token = xml.next();
		if (token == XmlScanner::Token::Finished) break;
		if (token == XmlScanner::Token::Text)
		{
			if (in_text) xml.append_text(text);
			continue;
		}
		bool start = token == XmlScanner::Token::Start;
		auto name = xml.name();
		if (name == "t") in_text = start && phonetic == 0;
		else if (name == "rPh") phonetic += start ? 1 : -1;
		else if (name == "si")
		{
			if (!start)
			{
				unescape_excel(text);
				shared_strings.push_back(to_string(text));
			}
			text.clear();
		}
	}
}

XlsxReader::XlsxReader(const String &path)
{
	m_impl = std::make_unique<Impl>(path);
	try {
		m_impl->read_workbook();
	}
	catch (std::exception &e) {
		throw error("Cannot read \"%\": %", path, e.what());
	}
}

XlsxReader::~XlsxReader() = default;

const std::vector<XlsxSheet> &XlsxReader::sheets() const
{
	return m_impl->sheets;
}

intptr_t XlsxReader::default_sheet() const
{
	for (size_t i = 0; i < m_impl->sheets.size(); i++)
		if (!m_impl->sheets[i].hidden) return intptr_t(i);
	return 0;
}

intptr_t XlsxReader::find_sheet(const String &name) const
{
	auto wanted = name.to_lower();
	for (size_t i = 0; i < m_impl->sheets.size(); i++)
		if (m_impl->sheets[i].name.to_lower() == wanted) return intptr_t(i);
	return -1;
}

intptr_t XlsxReader::sheet_index(const String &name) const
{
	if (name.empty()) return default_sheet();
	auto index = find_sheet(name);
	if (index < 0)
	{
		String names;
		for (auto &sheet : sheets())
		{
			if (!names.empty()) names.append(", ");
			names.append(sheet.name);
		}
		throw error("the file has no sheet named \"%\". Its sheets are: %", name, names);
	}
	return index;
}

String describe_xlsx_notes(const XlsxReader &reader, intptr_t sheet, bool chosen, const XlsxNotes &notes)
{
	String text;
	auto note = [&text](const String &sentence) {
		if (!text.empty()) text.append("\n");
		text.append(sentence);
	};
	auto &sheets = reader.sheets();
	auto visible = std::count_if(sheets.begin(), sheets.end(), [](const XlsxSheet &s) { return !s.hidden; });
	if (!chosen && visible > 1)
		note(format("The file has % sheets: only \"%\" was read.", intptr_t(visible), sheets[size_t(sheet)].name));
	if (notes.uncalculated == 1)
		note(format("The formula in % has no value and is read as a missing value. Open and save the file in a spreadsheet "
		                   "program to calculate it.", notes.first_uncalculated));
	else if (notes.uncalculated > 1)
		note(format("% formulas have no value and are read as missing values (the first one is in %). Open and save the file "
		                   "in a spreadsheet program to calculate them.", notes.uncalculated, notes.first_uncalculated));
	if (notes.errors == 1)
		note(format("The cell % contains an error and is read as a missing value.", notes.first_error));
	else if (notes.errors > 1)
		note(format("% cells contain an error and are read as missing values (the first one is %).", notes.errors, notes.first_error));
	if (notes.merged == 1)
		note(format("The cells % are merged: only the first one has a value.", notes.first_merged));
	else if (notes.merged > 1)
		note(format("% groups of cells are merged: only the first cell of each group has a value (the first group is %).", notes.merged, notes.first_merged));
	if (notes.hidden_rows == 1)
		note("One row is hidden in the file. It is read like the others.");
	else if (notes.hidden_rows > 1)
		note(format("% rows are hidden in the file. They are read like the others.", notes.hidden_rows));
	return text;
}

const String &XlsxReader::application() const
{
	return m_impl->application;
}

namespace {

// Position of a cell from its name ("B12"). Returns false if it is not valid.
bool parse_cell_name(std::string_view name, intptr_t &row, intptr_t &column)
{
	size_t i = 0;
	intptr_t c = 0;
	for (; i < name.size() && name[i] >= 'A' && name[i] <= 'Z' && c <= XLSX_MAX_COLUMNS; i++) {
		c = c * 26 + (name[i] - 'A' + 1);
	}
	if (c < 1 || c > XLSX_MAX_COLUMNS || !parse_integer(name.substr(i), row) || row < 1 || row > XLSX_MAX_ROWS) return false;
	column = c - 1;
	return true;
}

} // namespace

XlsxNotes XlsxReader::read(intptr_t sheet, const std::function<void(XlsxRow &)> &receive)
{
	if (sheet < 0 || sheet >= intptr_t(m_impl->sheets.size())) throw error("the XLSX file has no sheet with this number");
	m_impl->read_shared_strings();

	PartStream stream(m_impl->archive, m_impl->sheets[size_t(sheet)].part, ~mz_uint64(0));
	XmlScanner xml(stream);
	XlsxNotes notes;
	XlsxRow row;

	// State of the current cell.
	XlsxCell cell;
	std::string type, value, text;  // `text` is that of an inline string
	intptr_t style = 0;
	bool in_data = false, in_row = false, in_cell = false, in_value = false, in_text = false, has_formula = false;
	int phonetic = 0;
	intptr_t previous_row = 0;

	auto finish_cell = [&]()
	{
		auto where = [&] { return xlsx_cell_name(row.number, cell.column); };
		auto invalid = [&] { return damaged("the value of the cell " + to_std(where()) + " is not valid"); };
		auto format = style >= 0 && style < intptr_t(m_impl->formats.size()) ? m_impl->formats[size_t(style)] : NumberFormat::General;
		cell.text = String();
		cell.number = 0;

		if (type == "s")
		{
			if (value.empty()) return;
			intptr_t index = 0;
			if (!parse_integer(value, index) || index < 0 || index >= intptr_t(m_impl->shared_strings.size())) throw invalid();
			cell.type = XlsxCell::Type::Text;
			cell.text = m_impl->shared_strings[size_t(index)];
			if (cell.text.empty()) return;
		}
		else if (type == "inlineStr" || type == "str")
		{
			auto &content = type == "str" ? value : text;
			if (content.empty()) return;
			unescape_excel(content);
			cell.type = XlsxCell::Type::Text;
			cell.text = to_string(content);
		}
		else if (value.empty())
		{
			if (!has_formula) return;  // only a format
			cell.type = XlsxCell::Type::Missing;
			if (notes.uncalculated++ == 0) notes.first_uncalculated = where();
		}
		else if (type == "b")
		{
			cell.type = XlsxCell::Type::Boolean;
			cell.number = is_true(value) ? 1 : 0;
			if (cell.number == 0 && value != "0" && value != "false") throw invalid();
		}
		else if (type == "e")
		{
			cell.type = XlsxCell::Type::Error;
			cell.text = to_string(value);
			if (value != "#N/A" && notes.errors++ == 0) notes.first_error = where();
		}
		else if (type == "d")
		{
			cell.type = XlsxCell::Type::Date;
			cell.text = to_string(format_iso_date(value, format));
		}
		else if (type.empty() || type == "n")
		{
			auto result = fast_float::from_chars(value.data(), value.data() + value.size(), cell.number);
			if (result.ptr != value.data() + value.size() || !std::isfinite(cell.number)) throw invalid();
			cell.type = XlsxCell::Type::Number;
			if (format != NumberFormat::General)
			{
				auto date = format_date(cell.number, format, m_impl->calendar_1904);
				if (!date.empty())
				{
					cell.type = XlsxCell::Type::Date;
					cell.text = to_string(date);
				}
			}
		}
		else {
			throw invalid();
		}
		row.cells.push_back(std::move(cell));
		cell.column = row.cells.back().column;
	};

	auto finish_row = [&]()
	{
		if (row.cells.empty()) return;
		auto before = [](const XlsxCell &a, const XlsxCell &b) { return a.column < b.column; };
		if (!std::is_sorted(row.cells.begin(), row.cells.end(), before)) {
			std::stable_sort(row.cells.begin(), row.cells.end(), before);
		}
		for (size_t i = 1; i < row.cells.size(); i++)
		{
			if (row.cells[i].column == row.cells[i - 1].column) {
				throw damaged("the cell " + to_std(xlsx_cell_name(row.number, row.cells[i].column)) + " is defined twice");
			}
		}
		if (row.hidden) notes.hidden_rows++;
		receive(row);
	};

	for (;;)
	{
		auto token = xml.next();
		if (token == XmlScanner::Token::Finished) break;
		auto name = xml.name();

		if (token == XmlScanner::Token::Text)
		{
			if (in_value) xml.append_text(value);
			else if (in_text) xml.append_text(text);
		}
		else if (token == XmlScanner::Token::Start)
		{
			if (!in_data)
			{
				if (name == "sheetData") {
					in_data = true;
				}
				else if (name == "mergeCell" && notes.merged++ == 0)
				{
					xml.attributes([&](std::string_view key, std::string_view v) {
						if (key == "ref") notes.first_merged = to_string(v);
					});
				}
			}
			else if (in_cell)
			{
				if (name == "v") in_value = true;
				else if (name == "f") has_formula = true;
				else if (name == "t") in_text = phonetic == 0;
				else if (name == "rPh") phonetic++;
			}
			else if (in_row && name == "c")
			{
				in_cell = true;
				has_formula = false;
				type.clear();
				value.clear();
				text.clear();
				style = 0;
				cell.column++;  // the position is optional: by default, the cell follows the previous one
				xml.attributes([&](std::string_view key, std::string_view v)
				{
					if (key == "r")
					{
						intptr_t number = 0;
						if (!parse_cell_name(v, number, cell.column) || number != row.number) {
							throw damaged("invalid position of a cell in row " + std::to_string(row.number));
						}
					}
					else if (key == "t") type = v;
					else if (key == "s" && !parse_integer(v, style)) style = 0;
				});
				if (cell.column >= XLSX_MAX_COLUMNS) throw damaged("a row has too many cells");
			}
			else if (!in_row && name == "row")
			{
				in_row = true;
				row.number = previous_row + 1;
				row.hidden = false;
				row.cells.clear();
				cell.column = -1;
				xml.attributes([&](std::string_view key, std::string_view v)
				{
					if (key == "r" && !parse_integer(v, row.number)) throw damaged("invalid number of a row");
					if (key == "hidden") row.hidden = is_true(v);
				});
				if (row.number <= previous_row || row.number > XLSX_MAX_ROWS) throw damaged("the rows are not in order");
				previous_row = row.number;
			}
		}
		else // end of an element
		{
			if (in_cell)
			{
				if (name == "v") in_value = false;
				else if (name == "t") in_text = false;
				else if (name == "rPh") phonetic--;
				else if (name == "c")
				{
					finish_cell();
					in_cell = false;
				}
			}
			else if (in_row && name == "row")
			{
				finish_row();
				in_row = false;
			}
			else if (in_data && name == "sheetData") {
				in_data = false;
			}
		}
	}

	return notes;
}


// ── Writer ───────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// Text of a cell in XML. Returns its length in UTF-16 code units, which is how Excel counts characters.
intptr_t append_cell_text(std::string &out, std::string_view text)
{
	intptr_t length = 0;
	auto escape = [&out](unsigned code)
	{
		char buffer[8];
		std::snprintf(buffer, sizeof(buffer), "_x%04X_", code);
		out.append(buffer);
	};

	for (size_t i = 0; i < text.size(); )
	{
		char32_t c = 0;
		size_t n = decode_utf8(text.substr(i), c);
		length += c >= 0x10000 && n ? 2 : 1;
		if (n == 0)
		{
			append_utf8(out, 0xFFFD);  // an invalid byte would make the whole file unreadable
			i++;
			continue;
		}

		if (c == '&') out.append("&amp;");
		else if (c == '<') out.append("&lt;");
		else if (c == '>') out.append("&gt;");
		else if ((c < 0x20 && c != '\t' && c != '\n') || c == 0xFFFE || c == 0xFFFF) escape(unsigned(c));
		else if (c == '_' && excel_escape(text.substr(i)) >= 0) escape('_');
		else out.append(text.substr(i, n));
		i += n;
	}
	return length;
}

void append_attribute_text(std::string &out, std::string_view text)
{
	for (char c : text)
	{
		if (c == '&') out.append("&amp;");
		else if (c == '<') out.append("&lt;");
		else if (c == '>') out.append("&gt;");
		else if (c == '"') out.append("&quot;");
		else out.push_back(c);
	}
}

intptr_t utf16_length(std::string_view text)
{
	intptr_t length = 0;
	for (unsigned char c : text) {
		length += (c & 0xC0) == 0x80 ? 0 : c >= 0xF0 ? 2 : 1;
	}
	return length;
}

} // namespace

XlsxRowWriter::XlsxRowWriter(std::string &xml, intptr_t ncol) : m_xml(xml)
{
	m_letters.reserve(size_t(ncol));
	for (intptr_t j = 0; j < ncol; j++)
	{
		auto name = to_std(xlsx_cell_name(0, j));
		name.pop_back();
		m_letters.push_back(std::move(name));
	}
}

void XlsxRowWriter::start_row(intptr_t number, bool header)
{
	m_number = std::to_string(number);
	m_column = 0;
	m_header = header;
	m_xml.append("<row r=\"").append(m_number).append("\">");
}

void XlsxRowWriter::end_row()
{
	m_xml.append("</row>");
}

void XlsxRowWriter::open_cell(const char *type)
{
	if (m_column >= m_letters.size()) throw error("Cannot write the XLSX file: row % has more cells than the header", m_number);
	m_xml.append("<c r=\"").append(m_letters[m_column]).append(m_number).append("\"");
	if (m_header) m_xml.append(" s=\"1\"");
	if (type) m_xml.append(" t=\"").append(type).append("\"");
	m_xml.push_back('>');
}

void XlsxRowWriter::close_cell(std::string_view end)
{
	m_xml.append(end);
	m_column++;
}

void XlsxRowWriter::number(double value)
{
	if (std::isnan(value)) return skip();
	if (std::isinf(value)) return text(value > 0 ? "inf" : "-inf");

	char buffer[40];
	auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
	open_cell(nullptr);
	m_xml.append("<v>").append(buffer, size_t(result.ptr - buffer));
	close_cell("</v></c>");
}

void XlsxRowWriter::text(std::string_view value)
{
	if (value.empty()) return skip();
	open_cell("inlineStr");
	m_xml.append("<is><t xml:space=\"preserve\">");
	if (append_cell_text(m_xml, value) > XLSX_MAX_TEXT)
	{
		throw error("Cannot write the XLSX file: the text of the cell % has more than % characters, which is the limit of "
		            "Excel. Use a CSV file instead", m_letters[m_column] + m_number, XLSX_MAX_TEXT);
	}
	close_cell("</t></is></c>");
}

void XlsxRowWriter::boolean(bool value)
{
	open_cell("b");
	m_xml.append(value ? "<v>1" : "<v>0");
	close_cell("</v></c>");
}

void XlsxRowWriter::skip()
{
	if (m_column >= m_letters.size()) throw error("Cannot write the XLSX file: row % has more cells than the header", m_number);
	m_column++;
}

// Gives the XML of the sheet by blocks to the compressor, which asks for them.
class XlsxSheetSource final
{
public:

	XlsxSheetSource(const std::vector<String> &header, intptr_t row_count,
	                const std::function<void(intptr_t, XlsxRowWriter &)> &fill) :
		m_row_count(row_count), m_fill(fill), m_row(m_xml, intptr_t(header.size()))
	{
		m_xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		        "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
		        "<sheetViews><sheetView tabSelected=\"1\" workbookViewId=\"0\">"
		        "<pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/>"
		        "<selection pane=\"bottomLeft\" activeCell=\"A2\" sqref=\"A2\"/></sheetView></sheetViews><sheetData>";
		m_row.start_row(1, true);
		for (auto &name : header) m_row.text(name.view());
		m_row.end_row();
	}

	// Called by miniz, which exceptions must not cross: they are kept, and thrown again by the caller.
	static size_t read(void *self, mz_uint64, void *buffer, size_t n)
	{
		auto *source = static_cast<XlsxSheetSource *>(self);
		try {
			return source->copy(static_cast<char *>(buffer), n);
		}
		catch (...) {
			source->m_exception = std::current_exception();
			return size_t(-1);  // stops the compression
		}
	}

	std::exception_ptr exception() const { return m_exception; }

private:

	size_t copy(char *buffer, size_t n)
	{
		if (m_xml.size() - m_pos < n)
		{
			m_xml.erase(0, m_pos);
			m_pos = 0;
			while (m_xml.size() < std::max<size_t>(n, 1 << 18) && m_next < m_row_count)
			{
				m_row.start_row(m_next + 2, false);
				m_fill(m_next, m_row);
				m_row.end_row();
				m_next++;
			}
			if (m_next == m_row_count && !m_finished)
			{
				m_xml.append("</sheetData></worksheet>");
				m_finished = true;
			}
		}
		n = std::min(n, m_xml.size() - m_pos);
		std::memcpy(buffer, m_xml.data() + m_pos, n);
		m_pos += n;
		return n;
	}

	intptr_t m_row_count;
	const std::function<void(intptr_t, XlsxRowWriter &)> &m_fill;
	std::string m_xml;
	size_t m_pos = 0;
	XlsxRowWriter m_row;
	intptr_t m_next = 0;
	bool m_finished = false;
	std::exception_ptr m_exception;
};

void check_xlsx_sheet_name(const String &name)
{
	const char *problem = nullptr;
	if (name.empty()) problem = "it is empty";
	else if (utf16_length(name.view()) > XLSX_MAX_SHEET_NAME) problem = "it has more than 31 characters";
	else if (name.view().find_first_of("[]:*?/\\") != std::string_view::npos) problem = "it contains one of the characters [ ] : * ? / \\";
	else if (name.starts_with('\'') || name.ends_with('\'')) problem = "it starts or ends with an apostrophe";
	else if (String::iequals(name.view(), "History")) problem = "Excel reserves it";
	else if (std::any_of(name.data(), name.data() + name.size(), [](char c) { return (unsigned char) c < 0x20; }))
		problem = "it contains a control character";
	if (problem) throw error("Invalid name of a sheet: \"%\" (%)", name, problem);
}

void write_xlsx(const String &path, const String &sheet_name, const std::vector<String> &header, intptr_t row_count,
                const std::function<void(intptr_t, XlsxRowWriter &)> &fill)
{
	check_xlsx_sheet_name(sheet_name);
	const intptr_t ncol = intptr_t(header.size());
	if (row_count > XLSX_MAX_ROWS - 1)
	{
		throw error("Cannot write the XLSX file: the table has % rows, and a sheet can only have %, in addition to the header. "
		            "Use a CSV file instead", row_count, XLSX_MAX_ROWS - 1);
	}
	if (ncol > XLSX_MAX_COLUMNS)
	{
		throw error("Cannot write the XLSX file: the table has % columns, and a sheet can only have %. Use a CSV file instead",
		            ncol, XLSX_MAX_COLUMNS);
	}

	std::string workbook =
		"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		"<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
		"xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
		"<bookViews><workbookView/></bookViews><sheets><sheet name=\"";
	append_attribute_text(workbook, sheet_name.view());
	workbook += "\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";

	const std::pair<const char *, std::string> parts[] = {
		{ "[Content_Types].xml",
		  "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		  "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
		  "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
		  "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
		  "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
		  "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>"
		  "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
		  "<Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>"
		  "</Types>" },
		{ "_rels/.rels",
		  "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		  "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
		  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
		  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" Target=\"docProps/app.xml\"/>"
		  "</Relationships>" },
		{ "docProps/app.xml",
		  std::string("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		  "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\"><Application>") +
		  XLSX_APPLICATION + "</Application></Properties>" },
		{ "xl/workbook.xml", workbook },
		{ "xl/_rels/workbook.xml.rels",
		  "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		  "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
		  "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
		  "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
		  "</Relationships>" },
		{ "xl/styles.xml",
		  // Excel expects two fills, one border and the style "Normal". The second format of cells is that of the header.
		  "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		  "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
		  "<fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/><family val=\"2\"/></font>"
		  "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/><family val=\"2\"/></font></fonts>"
		  "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills>"
		  "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
		  "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs>"
		  "<cellXfs count=\"2\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
		  "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/></cellXfs>"
		  "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>" },
	};

	XlsxSheetSource source(header, row_count, fill);
	AtomicFile file(path);

	// The functions of zip.cpp are not used: LibreOffice refuses the archives they write, and they store no permissions.
	mz_zip_archive zip;
	mz_zip_zero_struct(&zip);
	auto fail = [&]() -> std::runtime_error {
		return SaveError(to_std(utils::format("Cannot write \"%\": %", path, mz_zip_get_error_string(mz_zip_get_last_error(&zip)))));
	};
	if (!mz_zip_writer_init_cfile(&zip, file.handle(), 0)) throw fail();
	std::unique_ptr<mz_zip_archive, void (*)(mz_zip_archive *)> guard(&zip, [](mz_zip_archive *z) { mz_zip_writer_end(z); });

	// The sizes are written in the header of each part, and below 4 GB, the archive does not need the ZIP64 extension: other
	// programs accept such files most easily.
	constexpr mz_uint64 MAX_PART = MZ_UINT32_MAX - 1;
	constexpr mz_uint FLAGS = 6 | MZ_ZIP_FLAG_WRITE_HEADER_SET_SIZE;
	constexpr mz_uint32 PERMISSIONS = mz_uint32(0100644) << 16;
	const MZ_TIME_T now = std::time(nullptr);
	auto add = [&](const char *name, mz_file_read_func read, void *data) {
		return mz_zip_writer_add_read_buf_callback(&zip, name, read, data, MAX_PART, &now, nullptr, 0, FLAGS, PERMISSIONS,
		                                           nullptr, 0, nullptr, 0);
	};

	for (auto &part : parts)
	{
		auto read = [](void *data, mz_uint64 offset, void *buffer, size_t n) -> size_t
		{
			auto &content = *static_cast<const std::string *>(data);
			n = std::min(n, content.size() - size_t(offset));
			std::memcpy(buffer, content.data() + offset, n);
			return n;
		};
		if (!add(part.first, read, const_cast<std::string *>(&part.second))) throw fail();
	}

	if (!add("xl/worksheets/sheet1.xml", XlsxSheetSource::read, &source))
	{
		if (source.exception()) std::rethrow_exception(source.exception());
		if (mz_zip_peek_last_error(&zip) == MZ_ZIP_FILE_READ_FAILED) {
			throw error("Cannot write the XLSX file: the table is too large. Use a CSV file instead");
		}
		throw fail();
	}
	if (!mz_zip_writer_finalize_archive(&zip)) throw fail();
	guard.reset();
	file.commit();
}

} // namespace phonometrica::utils
