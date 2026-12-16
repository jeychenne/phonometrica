/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 15/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <limits>
#include <phon/application/symbol_filter.hpp>

namespace phonometrica {

// Characters of punctuation that are allowed, with conditions (see the header). Written with escapes so that the
// source stays ASCII. \p{...} uses Unicode properties in PCRE2's UTF mode.
#define PHON_JOINERS R"(\-\x{2010}\x{2011}\x{B7})"   // hyphen-minus, hyphen, non-breaking hyphen, middle dot
#define PHON_APOSTROPHES R"('\x{2019}\x{2BC})"       // apostrophe, right single quotation mark, modifier apostrophe
// Comma, full stop, question mark and semicolon (Greek question mark), and their forms in other scripts: ideographic
// comma and full stop, fullwidth comma, full stop and question mark, Arabic comma, question mark and full stop,
// Devanagari danda and double danda, Ethiopic full stop, Myanmar little section and section, Armenian full stop.
#define PHON_STOPS R"(,.?;\x{3001}\x{3002}\x{FF0C}\x{FF0E}\x{FF1F}\x{60C}\x{61F}\x{6D4}\x{964}\x{965}\x{1362}\x{104A}\x{104B}\x{589})"

// Numbers other than decimal digits (½, ², Roman numeral characters), symbols of any script, and punctuation other
// than the characters above.
static const char *blocked_pattern =
	R"([\p{Nl}\p{No}\p{S}]|(?![)" PHON_JOINERS PHON_APOSTROPHES PHON_STOPS R"(])\p{P})";

// Punctuation in the wrong place within a token: a hyphen or middle dot after or before something other than a
// letter, an apostrophe after something other than a letter, two stops in a row (spaces aside).
static const char *sequence_pattern =
	R"((?<=[^\p{L}\p{M}])[)" PHON_JOINERS R"(]|[)" PHON_JOINERS R"(](?=[^\p{L}\p{M}])|(?<=[^\p{L}\p{M}])[)"
	PHON_APOSTROPHES R"(]|[)" PHON_STOPS R"(]\s*[)" PHON_STOPS R"(])";

// Length of the UTF-8 character at the start of `s` (n > 0 bytes): its length if it is complete and well-formed, 0 if
// it is invalid, -1 if it is a valid beginning cut off by the end of `s`.
static int utf8_char(const unsigned char *s, size_t n)
{
	const unsigned char b = s[0];
	if (b < 0x80) return 1;

	int len;
	unsigned char lo = 0x80, hi = 0xBF;  // allowed range of the second byte
	if (b >= 0xC2 && b <= 0xDF)      len = 2;
	else if (b == 0xE0)              { len = 3; lo = 0xA0; }
	else if (b == 0xED)              { len = 3; hi = 0x9F; }  // no surrogates
	else if (b >= 0xE1 && b <= 0xEF) len = 3;
	else if (b == 0xF0)              { len = 4; lo = 0x90; }
	else if (b >= 0xF1 && b <= 0xF3) len = 4;
	else if (b == 0xF4)              { len = 4; hi = 0x8F; }
	else return 0;

	for (int i = 1; i < len; i++)
	{
		if (size_t(i) >= n) return -1;
		const unsigned char c = s[i];
		if (i == 1 ? (c < lo || c > hi) : (c < 0x80 || c > 0xBF))
			return 0;
	}

	return len;
}

// The complete, well-formed characters of `bytes`, in order. Invalid bytes are skipped; the bytes of an incomplete
// character at the end are dropped, or returned in `*tail` if it is not null. The result is always valid UTF-8, which
// matters because the regex is matched with PCRE2's JIT, which does not check its subject.
static std::string complete_chars(std::string_view bytes, std::string *tail = nullptr)
{
	std::string out;
	auto s = reinterpret_cast<const unsigned char *>(bytes.data());
	size_t i = 0, n = bytes.size();
	if (tail) tail->clear();

	while (i < n)
	{
		int len = utf8_char(s + i, n - i);
		if (len > 0)
		{
			out.append(bytes.data() + i, size_t(len));
			i += size_t(len);
		}
		else if (len < 0)
		{
			if (tail) tail->assign(bytes.data() + i, n - i);
			break;
		}
		else
		{
			i++;
		}
	}

	return out;
}

static bool is_valid_utf8(std::string_view bytes)
{
	auto s = reinterpret_cast<const unsigned char *>(bytes.data());
	size_t i = 0, n = bytes.size();
	while (i < n)
	{
		int len = utf8_char(s + i, n - i);
		if (len <= 0) return false;
		i += size_t(len);
	}
	return true;
}

SymbolFilter::SymbolFilter(std::vector<std::string> vocabulary) :
	m_vocabulary(std::move(vocabulary)), m_regex(String(blocked_pattern)), m_sequence(String(sequence_pattern))
{
	const Regex digits{ String(R"(\p{Nd})") };
	const Regex semicolon{ String(";") };
	const Regex starts_joiner{ String(R"(^[)" PHON_JOINERS R"(])") };
	const Regex starts_apos{ String(R"(^[)" PHON_APOSTROPHES R"(])") };
	const Regex starts_stop{ String(R"(^\s*[)" PHON_STOPS R"(])") };
	const Regex starts_letter{ String(R"(^[\p{L}\p{M}])") };
	auto matches = [](const Regex &re, const std::string &text) {
		return re.match(String(text.data(), intptr_t(text.size()))).has_match();
	};

	m_kinds.assign(m_vocabulary.size(), 0);
	for (int id = 0; id < int(m_vocabulary.size()); id++)
	{
		const auto &token = m_vocabulary[size_t(id)];
		auto &kind = m_kinds[size_t(id)];
		if (!is_valid_utf8(token))
		{
			kind = Fragment;
			m_fragments.push_back(id);
			continue;
		}
		if (has_blocked_char(token) || matches(m_sequence, token))
		{
			kind = Blocked;
			m_blocked.push_back(id);
			continue;
		}
		if (matches(digits, token))
			m_digits.push_back(id);
		if (matches(semicolon, token))         { kind |= Semicolon; m_semicolons.push_back(id); }
		if (matches(starts_joiner, token))     { kind |= StartsJoiner; m_starts_joiner.push_back(id); }
		if (matches(starts_apos, token))       { kind |= StartsApos; m_starts_apos.push_back(id); }
		if (matches(starts_stop, token))       { kind |= StartsStop; m_starts_stop.push_back(id); }
		if (!matches(starts_letter, token))    { kind |= StartsOther; m_starts_other.push_back(id); }
	}
}

bool SymbolFilter::has_blocked_char(std::string_view text) const
{
	auto chars = complete_chars(text);
	if (chars.empty()) return false;
	return m_regex.match(String(chars.data(), intptr_t(chars.size()))).has_match();
}

SymbolFilter::Context SymbolFilter::context(std::span<const int> previous) const
{
	// The last 8 text tokens are enough to find the incomplete character at the end (at most 3 bytes) and, nearly
	// always, the last character other than a space.
	std::string bytes;
	int count = 0;
	for (size_t i = previous.size(); i-- > 0 && count < 8;)
	{
		int id = previous[i];
		if (id < 0 || id >= int(m_vocabulary.size())) continue;  // timestamps and other special tokens write nothing
		bytes.insert(0, m_vocabulary[size_t(id)]);
		count++;
	}

	Context ctx;
	auto chars = complete_chars(bytes, &ctx.pending);

	// The last character, and the last one that is not a space.
	auto last_char = [](std::string_view s) {
		size_t i = s.size();
		while (i > 0 && (static_cast<unsigned char>(s[i - 1]) & 0xC0) == 0x80) i--;
		return i > 0 ? s.substr(i - 1) : s;
	};
	std::string_view text = chars;
	auto last = last_char(text);
	while (!text.empty() && (text.back() == ' ' || text.back() == '\n' || text.back() == '\t'))
		text.remove_suffix(1);
	auto last_visible = last_char(text);

	static const Regex letter{ String(R"(^[\p{L}\p{M}]$)") };
	static const Regex joiner{ String(R"(^[)" PHON_JOINERS R"(]$)") };
	static const Regex stop{ String(R"(^[)" PHON_STOPS R"(]$)") };
	auto is = [](const Regex &re, std::string_view c) {
		return !c.empty() && re.match(String(c.data(), intptr_t(c.size()))).has_match();
	};

	ctx.after_letter = is(letter, last);
	ctx.after_joiner = is(joiner, last);
	ctx.stop_forbidden = last_visible.empty() || is(stop, last_visible) || is(joiner, last_visible);
	return ctx;
}

const std::vector<int> &SymbolFilter::blocked_fragments(const std::string &pending)
{
	auto it = m_fragment_cache.find(pending);
	if (it != m_fragment_cache.end())
		return it->second;

	std::vector<int> blocked;
	for (int id : m_fragments)
	{
		if (has_blocked_char(pending + m_vocabulary[size_t(id)]))
			blocked.push_back(id);
	}

	return m_fragment_cache.emplace(pending, std::move(blocked)).first->second;
}

void SymbolFilter::apply(std::span<const int> previous, float *logits)
{
	constexpr float minus_inf = -std::numeric_limits<float>::infinity();
	auto block = [logits](const std::vector<int> &ids) {
		for (int id : ids) logits[id] = minus_inf;
	};

	block(m_blocked);
	if (!m_greek) block(m_semicolons);

	auto ctx = context(previous);
	block(blocked_fragments(ctx.pending));
	if (!ctx.pending.empty()) return;  // in the middle of a character: only fragments can follow

	if (!ctx.after_letter)
	{
		block(m_starts_joiner);
		block(m_starts_apos);
	}
	if (ctx.after_joiner) block(m_starts_other);
	if (ctx.stop_forbidden) block(m_starts_stop);
}

bool SymbolFilter::blocks(std::span<const int> previous, int token)
{
	if (token < 0 || token >= int(m_vocabulary.size()))
		return false;

	auto ctx = context(previous);
	const auto kind = m_kinds[size_t(token)];
	if (kind & Fragment)
		return has_blocked_char(ctx.pending + m_vocabulary[size_t(token)]);
	if ((kind & Blocked) || ((kind & Semicolon) && !m_greek))
		return true;
	if (!ctx.pending.empty())
		return false;

	return (!ctx.after_letter && (kind & (StartsJoiner | StartsApos))) || (ctx.after_joiner && (kind & StartsOther)) ||
	       (ctx.stop_forbidden && (kind & StartsStop));
}

} // namespace phonometrica
