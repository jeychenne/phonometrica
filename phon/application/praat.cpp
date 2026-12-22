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
 * Created: 28/02/2019                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <charconv>
#include <cmath>
#include <phon/application/praat.hpp>
#include <phon/error.hpp>
#include <phon/file.hpp>
#include <phon/third_party/fast_float/fast_float.h>
#include <phon/utils/file_system.hpp>

namespace phonometrica { namespace praat {

// ── Callbacks ─────────────────────────────────────────────

std::function<void(const String &)> send_script;
std::function<void(const std::vector<String> &)> open_files;

bool available()
{
	return send_script && open_files;
}

// ── TextGrid parsing ──────────────────────────────────────
//
// Praat's text formats are a stream of tokens: numbers, strings in double quotes (a doubled quote stands for a quote)
// and flags in angle brackets (<exists>, <absent>). The long format puts a label before each token ("xmin = 0") and
// adds item headers ("intervals [1]:"); the short format has the same tokens in the same order without them. Like
// Praat, we read tokens and skip everything else (labels, bracketed indices and comments starting with '!'), so both
// formats are read by the same code.

namespace {

enum class TokenType { Number, String, Flag, End };

struct Token
{
	TokenType type = TokenType::End;
	double number = 0;
	std::string text;
	int line = 0;
};

const char *describe(TokenType type)
{
	switch (type)
	{
		case TokenType::Number: return "a number";
		case TokenType::String: return "a string";
		case TokenType::Flag:   return "a flag";
		default:                return "the end of the file";
	}
}

class Tokenizer
{
public:

	Tokenizer(std::string_view text, const String &path) : m_text(text), m_path(path) { }

	[[noreturn]] void fail(int line, const std::string &msg) const
	{
		throw error("Invalid TextGrid file \"%\" (line %): %", m_path, line, msg);
	}

	Token next()
	{
		Token tok;

		while (m_pos < m_text.size())
		{
			char c = m_text[m_pos];
			tok.line = m_line;

			if (c == '\n')
			{
				++m_line;
				++m_pos;
			}
			else if (c == '!')
			{
				// Comment: skip to the end of the line.
				while (m_pos < m_text.size() && m_text[m_pos] != '\n') ++m_pos;
			}
			else if (c == '"')
			{
				read_string(tok);
				return tok;
			}
			else if (c == '<')
			{
				auto end = m_text.find_first_of(">\n", m_pos + 1);
				if (end == std::string_view::npos || m_text[end] != '>') {
					fail(m_line, "unterminated flag (missing '>')");
				}
				tok.type = TokenType::Flag;
				tok.text = std::string(m_text.substr(m_pos + 1, end - m_pos - 1));
				m_pos = end + 1;
				return tok;
			}
			else if (c == '[')
			{
				// Index of an item in the long format ("intervals [3]:").
				while (m_pos < m_text.size() && m_text[m_pos] != ']' && m_text[m_pos] != '\n') ++m_pos;
			}
			else if (starts_number(c))
			{
				read_number(tok);
				return tok;
			}
			else
			{
				// Part of a label ("xmin =", "tiers?", "intervals: size =").
				++m_pos;
			}
		}

		tok.type = TokenType::End;
		tok.line = m_line;
		return tok;
	}

	Token expect(TokenType type, const std::string &what)
	{
		auto tok = next();
		if (tok.type != type)
		{
			std::string found = describe(tok.type);
			if (tok.type == TokenType::String || tok.type == TokenType::Flag) {
				found.append(" (").append(abbreviate(tok.text)).append(")");
			}
			std::string msg = "expected " + what + ", found " + found;
			if (tok.type == TokenType::End) {
				msg.append(": the file may be truncated");
			}
			else if (!m_hint.empty()) {
				msg.append(": ").append(m_hint);
			}
			fail(tok.line, msg);
		}
		return tok;
	}

	// Likely cause of a wrong token, added to the error message.
	void set_hint(std::string hint) { m_hint = std::move(hint); }

	double number(const std::string &what, int *line = nullptr)
	{
		auto tok = expect(TokenType::Number, what);
		if (line) *line = tok.line;
		return tok.number;
	}

	intptr_t count(const std::string &what)
	{
		auto tok = expect(TokenType::Number, what);
		double n = tok.number;
		if (n < 0 || n != std::floor(n) || n > double(m_text.size())) {
			fail(tok.line, "invalid " + what + ": " + format_number(n));
		}
		return intptr_t(n);
	}

	String string(const std::string &what)
	{
		auto tok = expect(TokenType::String, what);
		return String(tok.text);
	}

	int line() const { return m_line; }

private:

	bool starts_number(char c) const
	{
		if ((c >= '0' && c <= '9') || c == '-' || c == '+') return true;
		return c == '.' && m_pos + 1 < m_text.size() && m_text[m_pos + 1] >= '0' && m_text[m_pos + 1] <= '9';
	}

	static std::string abbreviate(const std::string &s)
	{
		std::string result = "\"";
		if (s.size() > 40) {
			result.append(s.substr(0, 40)).append("...");
		}
		else {
			result.append(s);
		}
		result.append("\"");
		return result;
	}

	void read_string(Token &tok)
	{
		tok.type = TokenType::String;
		int start_line = m_line;
		++m_pos;

		while (true)
		{
			if (m_pos >= m_text.size()) {
				fail(start_line, "unterminated string (missing closing quote)");
			}
			char c = m_text[m_pos++];

			if (c == '"')
			{
				if (m_pos < m_text.size() && m_text[m_pos] == '"')
				{
					tok.text.push_back('"');
					++m_pos;
				}
				else
				{
					return;
				}
			}
			else
			{
				if (c == '\n') ++m_line;
				tok.text.push_back(c);
			}
		}
	}

	void read_number(Token &tok)
	{
		tok.type = TokenType::Number;
		auto start = m_pos;
		auto end = m_text.find_first_of(" \t\n!", start);
		if (end == std::string_view::npos) end = m_text.size();
		auto word = m_text.substr(start, end - start);
		m_pos = end;

		auto first = word.data(), last = word.data() + word.size();
		if (first != last && *first == '+') ++first;
		auto result = fast_float::from_chars(first, last, tok.number);

		if (result.ec != std::errc() || result.ptr != last || !std::isfinite(tok.number)) {
			fail(tok.line, "invalid number \"" + std::string(word) + "\"");
		}
	}

	std::string_view m_text;
	const String &m_path;
	std::string m_hint;
	size_t m_pos = 0;
	int m_line = 1;
};

bool is_valid_utf8(std::string_view s)
{
	size_t i = 0, n = s.size();

	while (i < n)
	{
		auto c = static_cast<unsigned char>(s[i]);
		int len;
		if (c < 0x80) { ++i; continue; }
		else if ((c & 0xE0) == 0xC0 && c >= 0xC2) len = 2;
		else if ((c & 0xF0) == 0xE0) len = 3;
		else if ((c & 0xF8) == 0xF0 && c <= 0xF4) len = 4;
		else return false;

		if (i + len > n) return false;
		for (int k = 1; k < len; ++k)
		{
			if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
		}
		i += len;
	}

	return true;
}

std::string latin1_to_utf8(std::string_view s)
{
	std::string result;
	result.reserve(s.size() * 2);

	for (char ch : s)
	{
		auto c = static_cast<unsigned char>(ch);
		if (c < 0x80)
		{
			result.push_back(ch);
		}
		else
		{
			result.push_back(char(0xC0 | (c >> 6)));
			result.push_back(char(0x80 | (c & 0x3F)));
		}
	}

	return result;
}

std::string ordinal_of(const char *kind, intptr_t index, intptr_t tier, const String &name)
{
	return std::string(kind) + " " + std::to_string(index + 1) + " of layer " + std::to_string(tier + 1) +
	       " (\"" + std::string(name.data(), size_t(name.size())) + "\")";
}

} // namespace

std::string format_number(double value)
{
	// Like Praat: the shortest of 15, 16 or 17 significant digits that reads back as the same double. to_chars and
	// from_chars ignore the locale, so the decimal separator is always a dot. fast_float is used instead of
	// std::from_chars, which older versions of macOS don't have for floating-point numbers.
	char buf[64];

	if (value == 0) {
		return "0"; // also turns -0 into 0
	}

	for (int precision : {15, 16, 17})
	{
		auto res = std::to_chars(buf, buf + sizeof buf, value, std::chars_format::general, precision);
		double check = 0;
		fast_float::from_chars(buf, res.ptr, check);

		if (check == value || precision == 17) {
			return std::string(buf, res.ptr);
		}
	}

	return std::string(); // not reached
}

TextGrid parse_textgrid(std::string_view text, const String &path)
{
	if (text.substr(0, 12) == "ooBinaryFile") {
		throw error("Cannot read TextGrid file \"%\": Praat's binary format is not supported. Save it as a text "
		            "file in Praat.", path);
	}

	// Normalize line endings so that line numbers are right and multi-line labels use '\n'.
	std::string buffer;
	if (text.find('\r') != std::string_view::npos)
	{
		buffer.reserve(text.size());
		for (size_t i = 0; i < text.size(); ++i)
		{
			if (text[i] == '\r')
			{
				buffer.push_back('\n');
				if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
			}
			else
			{
				buffer.push_back(text[i]);
			}
		}
		text = buffer;
	}

	Tokenizer tokens(text, path);
	TextGrid grid;

	auto file_type = tokens.expect(TokenType::String, "the file type (\"ooTextFile\")");

	if (file_type.text.find("chronological") != std::string::npos) {
		tokens.fail(file_type.line, "Praat's chronological TextGrid format is not supported");
	}
	if (file_type.text.compare(0, 10, "ooTextFile") != 0) {
		tokens.fail(file_type.line, "this is not a Praat text file (the file type should be \"ooTextFile\")");
	}

	auto object_class = tokens.expect(TokenType::String, "the object class (\"TextGrid\")");
	if (object_class.text != "TextGrid") {
		tokens.fail(object_class.line, "this is not a TextGrid (object class: \"" + object_class.text + "\")");
	}

	int line;
	grid.xmin = tokens.number("the start time of the TextGrid");
	grid.xmax = tokens.number("the end time of the TextGrid", &line);
	if (grid.xmax < grid.xmin) {
		tokens.fail(line, "the TextGrid ends before it starts");
	}

	auto flag = tokens.expect(TokenType::Flag, "<exists> or <absent>");
	if (flag.text != "exists" && flag.text != "absent") {
		tokens.fail(flag.line, "expected <exists> or <absent>, found <" + flag.text + ">");
	}

	intptr_t tier_count = (flag.text == "exists") ? tokens.count("the number of layers") : 0;

	for (intptr_t t = 0; t < tier_count; ++t)
	{
		auto tier_name = "layer " + std::to_string(t + 1);
		tokens.set_hint(t == 0 ? std::string() : "the number of events in layer " + std::to_string(t) + " may be wrong");
		auto kind = tokens.expect(TokenType::String, "the class of " + tier_name + " (\"IntervalTier\" or \"TextTier\")");
		Tier tier;

		if (kind.text == "IntervalTier") {
			tier.is_point_tier = false;
		}
		else if (kind.text == "TextTier") {
			tier.is_point_tier = true;
		}
		else {
			tokens.fail(kind.line, "unknown class \"" + kind.text + "\" for " + tier_name +
			                       " (expected \"IntervalTier\" or \"TextTier\")");
		}

		tier.name = tokens.string("the name of " + tier_name);
		tier_name.append(" (\"").append(tier.name.data(), size_t(tier.name.size())).append("\")");
		tier.xmin = tokens.number("the start time of " + tier_name);
		tier.xmax = tokens.number("the end time of " + tier_name, &line);
		if (tier.xmax < tier.xmin) {
			tokens.fail(line, tier_name + " ends before it starts");
		}

		intptr_t size = tokens.count("the number of events in " + tier_name);
		tokens.set_hint("the number of events in " + tier_name + " may be wrong");

		if (tier.is_point_tier)
		{
			tier.points.reserve(size_t(size));

			for (intptr_t i = 0; i < size; ++i)
			{
				Point p;
				p.time = tokens.number("the time of " + ordinal_of("event", i, t, tier.name), &line);
				p.text = tokens.string("the text of " + ordinal_of("event", i, t, tier.name));

				if (!tier.points.empty() && p.time < tier.points.back().time) {
					tokens.fail(line, ordinal_of("event", i, t, tier.name) + " is earlier than the previous one");
				}
				tier.points.push_back(std::move(p));
			}
		}
		else
		{
			tier.intervals.reserve(size_t(size));

			for (intptr_t i = 0; i < size; ++i)
			{
				Interval iv;
				int start_line;
				iv.xmin = tokens.number("the start time of " + ordinal_of("event", i, t, tier.name), &start_line);
				iv.xmax = tokens.number("the end time of " + ordinal_of("event", i, t, tier.name), &line);
				iv.text = tokens.string("the text of " + ordinal_of("event", i, t, tier.name));

				if (iv.xmax < iv.xmin) {
					tokens.fail(line, ordinal_of("event", i, t, tier.name) + " ends before it starts");
				}
				if (!tier.intervals.empty() && iv.xmin < tier.intervals.back().xmax) {
					tokens.fail(start_line, ordinal_of("event", i, t, tier.name) +
					                        " starts before the end of the previous one");
				}
				tier.intervals.push_back(std::move(iv));
			}
		}

		grid.tiers.push_back(std::move(tier));
	}

	auto rest = tokens.next();
	if (rest.type != TokenType::End)
	{
		tokens.fail(rest.line, "unexpected data after the last layer (found " + std::string(describe(rest.type)) +
		                       "): the number of layers or events may be wrong");
	}

	return grid;
}

TextGrid read_textgrid(const String &path)
{
	String content;
	Encoding encoding;
	{
		File infile(path);
		encoding = infile.encoding;
		content = infile.read_all();
	}
	std::string_view text(content.data(), size_t(content.size()));

	if (encoding == Encoding::Utf8)
	{
		// UTF-16 without a byte order mark: detect it from the zero bytes of ASCII characters.
		if (text.size() >= 2 && text.find('\0') != std::string_view::npos)
		{
			auto enc = (text[0] == '\0') ? Encoding::Utf16be : Encoding::Utf16le;
			content = File::read_all(path, enc);
			text = std::string_view(content.data(), size_t(content.size()));
		}
		else if (!is_valid_utf8(text))
		{
			// Praat can write ISO Latin-1 files (older versions did so by default).
			auto utf8 = latin1_to_utf8(text);
			return parse_textgrid(utf8, path);
		}
	}

	return parse_textgrid(text, path);
}

// ── Script execution ──────────────────────────────────────

static void execute_script(const String &script)
{
	if (!send_script)
		throw error("Praat integration is not available. Set the path to Praat in Preferences.");

	using namespace filesystem;
	auto path = join(temp_directory(), "phonometrica_temp.praat");

	File outfile(path, File::Write);
	outfile.write(script);
	outfile.close();

	send_script(path);
}

void open_textgrid(const String &tgd, const String &snd)
{
	String script;

	if (snd.empty())
	{
		script = String(
				"! Automatically generated by Phonometrica\n"
				"Read from file: \"%1\"\n"
				"Edit\n"
		).arg(tgd);
	}
	else
	{
		script = String(
				"! Automatically generated by Phonometrica\n"
				"Read from file: \"%1\"\n"
				"sound$ = selected$(\"Sound\", -1)\n"
				"Read from file: \"%2\"\n"
				"textgrid$ = selected$(\"TextGrid\", -1)\n"
				"select Sound 'sound$'\n"
				"plus TextGrid 'textgrid$'\n"
				"Edit\n"
		).arg(snd, tgd);
	}

	execute_script(script);
}

void open_sound(const String &path)
{
	String script = utils::format(R"__(
			! Automatically generated by Phonometrica
			Read from file: "%"
			Edit
	)__", path);

	execute_script(script);
}

void open_interval(intptr_t tier, intptr_t interval, const String &textgrid, const String &sound)
{
	String script;

	if (sound.empty())
	{
		script = utils::format(R"__(
				! Automatically generated by Phonometrica
				tier = %
				Read from file: "%"
				textgrid$ = selected$("TextGrid", -1)
				interval = %
				begin = Get starting point: tier, interval
				begin = begin + 0.0001
				end = Get end point: tier, interval
				select TextGrid 'textgrid$'
				Edit
				editor TextGrid 'textgrid$'
					for z from 1 to tier-1
						Select next tier
					endfor
					Zoom: begin, end
					Move cursor to: begin
					Move cursor to begin of selection
				endeditor
		)__", tier, textgrid, interval);
	}
	else
	{
		script = utils::format(R"__(
				! Automatically generated by Phonometrica
				tier = %
				interval = %
				Read from file: "%"
				sound$ = selected$("Sound", -1)
				Read from file: "%"
				textgrid$ = selected$("TextGrid", -1)
				begin = Get starting point: tier, interval
				end = Get end point: tier, interval
				select Sound 'sound$'
				plus TextGrid 'textgrid$'
				Edit
				editor TextGrid 'textgrid$'
					for z from 1 to tier-1
						Select next tier
					endfor
					Zoom: begin, end
					Move cursor to: begin
					Move cursor to begin of selection
				endeditor
		)__", tier, interval, sound, textgrid);
	}

	execute_script(script);
}

void open_at_time(intptr_t tier, double start, double end, const String &textgrid, const String &sound)
{
	String script;

	if (sound.empty())
	{
		script = utils::format(R"__(
				! Automatically generated by Phonometrica
				Read from file: "%"
				textgrid$ = selected$("TextGrid", -1)
				select TextGrid 'textgrid$'
				Edit
				editor TextGrid 'textgrid$'
					for z from 1 to %-1
						Select next tier
					endfor
					Zoom: %, %
					Move cursor to: %
				endeditor
		)__", textgrid, tier, start, end, start);
	}
	else
	{
		script = utils::format(R"__(
				! Automatically generated by Phonometrica
				Read from file: "%"
				sound$ = selected$("Sound", -1)
				Read from file: "%"
				textgrid$ = selected$("TextGrid", -1)
				select Sound 'sound$'
				plus TextGrid 'textgrid$'
				Edit
				editor TextGrid 'textgrid$'
					for z from 1 to %-1
						Select next tier
					endfor
					Zoom: %, %
					Move cursor to: %
				endeditor
		)__", sound, textgrid, tier, start, end, start);
	}

	execute_script(script);
}


}} // namespace phonometrica::praat
