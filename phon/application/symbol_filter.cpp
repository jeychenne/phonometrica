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

// Numbers other than decimal digits (½, ², Roman numeral characters), symbols of any script, and the punctuation that
// stands for words: % ‰ ‱ # & @ * § ¶ / \ _ † ‡ • ′ ″. Written with escapes so that the source stays ASCII. \p{...}
// uses Unicode properties in PCRE2's UTF mode.
static const char *blocked_pattern =
	R"([\p{Nl}\p{No}\p{S}%#&@*/\\_\x{A7}\x{B6}\x{2020}-\x{2022}\x{2030}-\x{2033}])";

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
	m_vocabulary(std::move(vocabulary)), m_regex(String(blocked_pattern))
{
	const Regex digits{ String(R"(\p{Nd})") };
	for (int id = 0; id < int(m_vocabulary.size()); id++)
	{
		const auto &token = m_vocabulary[size_t(id)];
		if (!is_valid_utf8(token))
			m_fragments.push_back(id);
		else if (has_blocked_char(token))
			m_blocked.push_back(id);
		else if (digits.match(String(token.data(), intptr_t(token.size()))).has_match())
			m_digits.push_back(id);
	}
}

bool SymbolFilter::has_blocked_char(std::string_view text) const
{
	auto chars = complete_chars(text);
	if (chars.empty()) return false;
	return m_regex.match(String(chars.data(), intptr_t(chars.size()))).has_match();
}

std::string SymbolFilter::pending(std::span<const int> previous) const
{
	// A character has at most 4 bytes, so the incomplete one at the end is within the last 3 bytes written, and every
	// token has at least one byte: the last 3 text tokens are enough.
	std::string bytes;
	int count = 0;
	for (size_t i = previous.size(); i-- > 0 && count < 3;)
	{
		int id = previous[i];
		if (id < 0 || id >= int(m_vocabulary.size())) continue;  // timestamps and other special tokens write nothing
		bytes.insert(0, m_vocabulary[size_t(id)]);
		count++;
	}

	std::string tail;
	complete_chars(bytes, &tail);
	return tail;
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
	for (int id : m_blocked)
		logits[id] = minus_inf;
	for (int id : blocked_fragments(pending(previous)))
		logits[id] = minus_inf;
}

bool SymbolFilter::blocks(std::span<const int> previous, int token)
{
	if (token < 0 || token >= int(m_vocabulary.size()))
		return false;
	const auto &bytes = m_vocabulary[size_t(token)];
	if (is_valid_utf8(bytes))
		return has_blocked_char(bytes);
	return has_blocked_char(pending(previous) + bytes);
}

} // namespace phonometrica
