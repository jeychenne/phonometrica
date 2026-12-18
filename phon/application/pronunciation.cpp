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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <phon/application/pronunciation.hpp>

namespace phonometrica::alignment {

//----------------------------------------------------------------------------------------------------------------------
// UTF-8 helpers
//----------------------------------------------------------------------------------------------------------------------

namespace {

// Decode the code point at s[i], advancing i. Invalid bytes are returned as themselves.
char32_t next_cp(const std::string &s, size_t &i)
{
	auto c = static_cast<unsigned char>(s[i]);
	int n = (c < 0x80) ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
	if (i + size_t(n) > s.size()) n = 1;
	char32_t cp = (n == 1) ? c : (n == 2) ? (c & 0x1F) : (n == 3) ? (c & 0x0F) : (c & 0x07);
	for (int k = 1; k < n; k++) cp = (cp << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3F);
	i += size_t(n);
	return cp;
}

void append_cp(std::string &out, char32_t cp)
{
	if (cp < 0x80) out += char(cp);
	else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
	else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
	else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
}

std::vector<char32_t> decode(const std::string &s)
{
	std::vector<char32_t> v;
	for (size_t i = 0; i < s.size();) v.push_back(next_cp(s, i));
	return v;
}

std::string encode(const std::vector<char32_t> &v, size_t from = 0, size_t to = size_t(-1))
{
	std::string s;
	to = std::min(to, v.size());
	for (size_t i = from; i < to; i++) append_cp(s, v[i]);
	return s;
}

bool is_tie(char32_t c) { return c == 0x0361 || c == 0x035C; }

bool is_stress_or_syllable(char32_t c)
{
	return c == '.' || c == 0x02C8 || c == 0x02CC || c == 0x203F || c == '|' || c == '-' || c == '\'';
}

// Combining diacritics and modifier letters, which belong to the preceding phone (length mark, aspiration,
// palatalisation...). Stress marks are modifier letters too but are handled separately.
bool is_mark(char32_t c)
{
	if (c == 0x02C8 || c == 0x02CC) return false;
	return (c >= 0x0300 && c <= 0x036F) || (c >= 0x02B0 && c <= 0x02FF) || (c >= 0x1DC0 && c <= 0x1DFF) ||
	       (c >= 0x1D2C && c <= 0x1D6A);
}

bool is_space(char32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0xA0 || c == 0x202F; }

std::string trim(const std::string &s)
{
	size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return {};
	size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

std::vector<std::string> split_ws(const std::string &s)
{
	std::vector<std::string> out;
	auto v = decode(s);
	std::vector<char32_t> cur;
	for (char32_t c : v)
	{
		if (is_space(c)) { if (!cur.empty()) { out.push_back(encode(cur)); cur.clear(); } }
		else cur.push_back(c);
	}
	if (!cur.empty()) out.push_back(encode(cur));
	return out;
}

bool is_number(const std::string &s)
{
	if (s.empty()) return false;
	char *end = nullptr;
	std::strtod(s.c_str(), &end);
	return end && *end == '\0';
}

} // namespace


std::string canonical_symbol(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size();)
	{
		char32_t c = next_cp(s, i);
		char32_t base = 0;
		switch (c)
		{
			case 0x00E3: base = 'a'; break;     // ã
			case 0x00F5: base = 'o'; break;     // õ
			case 0x1EBD: base = 'e'; break;     // ẽ
			case 0x0129: base = 'i'; break;     // ĩ
			case 0x0169: base = 'u'; break;     // ũ
			case 0x1EF9: base = 'y'; break;     // ỹ
			default: break;
		}
		if (base) { append_cp(out, base); append_cp(out, 0x0303); continue; }
		if (c == 0x2019 || c == 0x2018 || c == 0x02BC) { out += '\''; continue; }
		if (c == ':') { append_cp(out, 0x02D0); continue; }
		if (is_tie(c)) continue;
		append_cp(out, c);
	}
	return out;
}

std::string utf8_lower(const std::string &s)
{
	std::string out;
	for (size_t i = 0; i < s.size();)
	{
		char32_t c = next_cp(s, i);
		if (c >= 'A' && c <= 'Z') c += 0x20;
		else if (c >= 0xC0 && c <= 0xDE && c != 0xD7) c += 0x20;
		else if (c >= 0x100 && c <= 0x137 && c % 2 == 0) c += 1;
		else if (c == 0x130) c = 'i';
		else if (c >= 0x139 && c <= 0x148 && c % 2 == 1) c += 1;
		else if (c >= 0x14A && c <= 0x177 && c % 2 == 0) c += 1;
		else if (c == 0x178) c = 0xFF;
		else if (c >= 0x179 && c <= 0x17E && c % 2 == 1) c += 1;
		else if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2) c += 0x20;
		else if (c >= 0x410 && c <= 0x42F) c += 0x20;
		else if (c >= 0x400 && c <= 0x40F) c += 0x50;
		append_cp(out, c);
	}
	return out;
}


//----------------------------------------------------------------------------------------------------------------------
// PhoneMapper
//----------------------------------------------------------------------------------------------------------------------

const std::vector<std::pair<std::string, std::string>> &PhoneMapper::default_substitutions()
{
	// Keep in step with SUBSTITUTIONS in tools/align_benchmark.py.
	static const std::vector<std::pair<std::string, std::string>> table = {
		{ "g", "ɡ" }, { "ʀ", "ʁ" }, { "ɥ", "y" }, { "ʏ", "y" }, { "ɐ̃", "ɑ̃" }, { "ã", "ɑ̃" }, { "õ", "ɔ̃" },
		{ "ẽ", "ɛ̃" }, { "ɜ̃", "œ̃" }, { "ʤ", "dʒ" }, { "ʧ", "tʃ" }, { "ʦ", "ts" }, { "ʣ", "d z" }, { "dz", "d z" },
		{ "ɝ", "ɜː" }, { "ʍ", "w" }, { "ɘ", "ə" }, { "ɞ", "œ" },
	};
	return table;
}

PhoneMapper::PhoneMapper(const std::vector<std::string> &vocabulary, int blank) :
	m_vocabulary(vocabulary), m_blank(blank)
{
	for (size_t i = 0; i < vocabulary.size(); i++)
	{
		const auto &t = vocabulary[i];
		if (t.empty() || (t.front() == '<' && t.back() == '>') || int(i) == blank)
			continue;
		m_index.emplace(canonical_symbol(t), int(i));
	}
	for (auto &[from, to] : default_substitutions())
		add_substitution(from, to);
}

void PhoneMapper::add_substitution(const std::string &from, const std::string &to)
{
	// Symbols the model knows are matched before substitutions are tried (see map_canonical()), so a substitution
	// never overrides them.
	m_substitutions[canonical_symbol(from)] = canonical_symbol(to);
}

std::vector<int> PhoneMapper::map_canonical(const std::string &s) const
{
	// A symbol is one phone: it is never split into letters (a dictionary's "fp", SPPAS's filled pause, is not f + p).
	// It maps to several tokens only through the substitution table (e.g. "dz" -> d z).
	if (s.empty()) return {};

	auto exact = [this](const std::string &t, std::vector<int> &out) -> bool {
		if (auto it = m_index.find(t); it != m_index.end()) { out.push_back(it->second); return true; }
		if (auto it = m_substitutions.find(t); it != m_substitutions.end())
		{
			for (auto &part : split_ws(it->second))
			{
				auto j = m_index.find(part);
				if (j == m_index.end()) return false;
				out.push_back(j->second);
			}
			return true;
		}
		return false;
	};

	std::vector<int> out;
	if (exact(s, out)) return out;

	// Substitute code point by code point (e.g. a plain g in a longer symbol).
	auto v = decode(s);
	std::string t;
	for (char32_t c : v)
	{
		std::string one;
		append_cp(one, c);
		auto it = m_substitutions.find(one);
		t += (it != m_substitutions.end() && split_ws(it->second).size() == 1) ? it->second : one;
	}
	out.clear();
	if (exact(t, out)) return out;

	// Drop the modifier letters the model does not know (length, aspiration...), then the combining diacritics.
	auto strip = [](const std::string &x, bool combining) {
		std::vector<char32_t> kept;
		for (char32_t c : decode(x))
		{
			bool modifier = c >= 0x02B0 && c <= 0x02FF;
			bool diacritic = (c >= 0x0300 && c <= 0x036F) || (c >= 0x1DC0 && c <= 0x1DFF);
			if (modifier || (combining && diacritic)) continue;
			kept.push_back(c);
		}
		return encode(kept);
	};
	for (bool combining : { false, true })
	{
		auto bare = strip(t, combining);
		out.clear();
		if (!bare.empty() && bare != t && exact(bare, out)) return out;
	}
	return {};
}

void PhoneMapper::set_override(const std::string &label, std::vector<std::vector<int>> sequences)
{
	sequences.erase(std::remove_if(sequences.begin(), sequences.end(), [](auto &q) { return q.empty(); }),
	                sequences.end());
	auto key = canonical_symbol(trim(label));
	if (sequences.empty()) m_overrides.erase(key);
	else m_overrides[key] = std::move(sequences);
}

bool PhoneMapper::load_phone_map(const std::string &text, std::vector<std::string> &errors)
{
	m_overrides.clear();
	std::istringstream in(text);
	std::string line;
	int n = 0;
	const size_t errors_before = errors.size();
	while (std::getline(in, line))
	{
		n++;
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (n == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);   // UTF-8 byte order mark
		auto t = trim(line);
		if (t.empty() || t[0] == '#') continue;
		auto sep = t.find_first_of(" \t");
		if (sep == std::string::npos)
		{
			errors.push_back("line " + std::to_string(n) + ": no tokens after \"" + t + "\"");
			continue;
		}
		auto label = t.substr(0, sep);
		std::vector<std::vector<int>> sequences;
		bool ok = true;
		std::string rest = t.substr(sep + 1);
		size_t start = 0;
		while (start <= rest.size())
		{
			auto bar = rest.find('|', start);
			auto part = trim(rest.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
			std::vector<int> seq;
			for (auto &symbol : split_ws(part))
			{
				auto tokens = map_canonical(canonical_symbol(symbol));
				if (tokens.empty())
				{
					errors.push_back("line " + std::to_string(n) + ": the model has no token \"" + symbol + "\"");
					ok = false;
				}
				seq.insert(seq.end(), tokens.begin(), tokens.end());
			}
			if (seq.empty() && ok)
			{
				errors.push_back("line " + std::to_string(n) + ": empty token sequence for \"" + label + "\"");
				ok = false;
			}
			if (ok && std::find(sequences.begin(), sequences.end(), seq) == sequences.end())
				sequences.push_back(std::move(seq));
			if (bar == std::string::npos) break;
			start = bar + 1;
		}
		if (ok) set_override(label, std::move(sequences));
	}
	return errors.size() == errors_before;
}

std::vector<std::vector<int>> PhoneMapper::map_all(const std::string &label) const
{
	if (!m_overrides.empty())
		if (auto it = m_overrides.find(canonical_symbol(trim(label))); it != m_overrides.end())
			return it->second;
	auto tokens = map(label);
	if (tokens.empty()) return {};
	return { std::move(tokens) };
}

bool PhoneMapper::assign(Phone &phone) const
{
	auto sequences = map_all(phone.label);
	phone.alternatives.clear();
	if (sequences.empty()) { phone.tokens.clear(); return false; }
	phone.tokens = std::move(sequences.front());
	phone.alternatives.assign(std::make_move_iterator(sequences.begin() + 1), std::make_move_iterator(sequences.end()));
	return true;
}

std::vector<int> PhoneMapper::map(const std::string &label) const
{
	auto t = trim(label);
	if (!m_overrides.empty())
		if (auto it = m_overrides.find(canonical_symbol(t)); it != m_overrides.end())
			return it->second.front();
	auto tokens = map_canonical(canonical_symbol(t));
	if (!tokens.empty())
		return tokens;

	// A phone written with tie bars (a͡ɪ, t͡s) that the model does not know as a whole: its parts in sequence.
	auto v = decode(t);
	if (std::none_of(v.begin(), v.end(), is_tie))
		return {};
	std::vector<char32_t> part;
	auto add = [&]() -> bool {
		if (part.empty()) return true;
		auto pt = map_canonical(canonical_symbol(encode(part)));
		part.clear();
		if (pt.empty()) return false;
		tokens.insert(tokens.end(), pt.begin(), pt.end());
		return true;
	};
	for (char32_t c : v)
	{
		if (is_tie(c)) { if (!add()) return {}; }
		else part.push_back(c);
	}
	if (!add()) return {};
	return tokens;
}

bool PhoneMapper::split(const std::string &text, Pronunciation &out, std::vector<std::string> *unknown) const
{
	auto v = decode(text);
	bool ok = true;
	size_t i = 0;
	while (i < v.size())
	{
		char32_t c = v[i];
		if (is_space(c) || is_stress_or_syllable(c) || is_mark(c) || is_tie(c))
		{
			// A stray mark at the start of a word is dropped.
			i++;
			continue;
		}
		size_t j = i + 1;
		// Marks after the base letter, and a tie bar that joins the next letter (t͡ʃ).
		while (j < v.size())
		{
			if (is_mark(v[j]) && !is_tie(v[j])) j++;
			else if (is_tie(v[j]) && j + 1 < v.size()) j += 2;
			else break;
		}
		Phone p;
		p.label = encode(v, i, j);
		if (!assign(p))
		{
			ok = false;
			if (unknown && std::find(unknown->begin(), unknown->end(), p.label) == unknown->end())
				unknown->push_back(p.label);
		}
		out.push_back(std::move(p));
		i = j;
	}
	return ok;
}

bool PhoneMapper::segment(const std::string &phone, std::vector<std::string> &pieces,
                          std::vector<std::string> *unknown) const
{
	if (phone.empty()) return true;
	if (!map(phone).empty())
	{
		pieces.push_back(phone);
		return true;
	}

	// Letters with the marks that follow them, as in split().
	auto v = decode(phone);
	std::vector<std::string> clusters;
	size_t i = 0;
	while (i < v.size())
	{
		size_t j = i + 1;
		while (j < v.size())
		{
			if (is_mark(v[j]) && !is_tie(v[j])) j++;
			else if (is_tie(v[j]) && j + 1 < v.size()) j += 2;
			else break;
		}
		clusters.push_back(encode(v, i, j));
		i = j;
	}

	bool ok = true;
	size_t k = 0;
	while (k < clusters.size())
	{
		size_t found = 0;
		for (size_t n = clusters.size() - k; n >= 1; n--)
		{
			std::string piece;
			for (size_t m = k; m < k + n; m++) piece += clusters[m];
			if (!map(piece).empty()) { pieces.push_back(piece); found = n; break; }
		}
		if (found == 0)
		{
			ok = false;
			if (unknown && std::find(unknown->begin(), unknown->end(), clusters[k]) == unknown->end())
				unknown->push_back(clusters[k]);
			found = 1;
		}
		k += found;
	}
	return ok;
}

bool PhoneMapper::parse(const std::string &text, std::vector<Pronunciation> &variants,
                        std::vector<std::string> *unknown, bool spaced_symbols, std::vector<int> *omitted) const
{
	// Groups of phones, each optional or not.
	struct Group { Pronunciation phones; bool optional; };
	std::vector<Group> groups;
	bool ok = true;

	auto add_phones = [&](const std::string &part, bool optional, bool spaced) {
		Pronunciation phones;
		if (spaced)
		{
			for (auto &item : split_ws(part))
			{
				Phone p;
				p.label = item;
				if (!assign(p))
				{
					ok = false;
					if (unknown && std::find(unknown->begin(), unknown->end(), item) == unknown->end())
						unknown->push_back(item);
				}
				phones.push_back(std::move(p));
			}
		}
		else if (!split(part, phones, unknown))
		{
			ok = false;
		}
		if (!phones.empty())
			groups.push_back({ std::move(phones), optional });
	};

	const std::string t = trim(text);
	const bool spaced = spaced_symbols || t.find_first_of(" \t") != std::string::npos;

	if (spaced)
	{
		for (auto &item : split_ws(t))
		{
			if (item.size() > 2 && item.front() == '(' && item.back() == ')')
				add_phones(item.substr(1, item.size() - 2), true, true);
			else
				add_phones(item, false, true);
		}
	}
	else
	{
		size_t pos = 0;
		while (pos < t.size())
		{
			size_t open = t.find('(', pos);
			if (open == std::string::npos) { add_phones(t.substr(pos), false, false); break; }
			if (open > pos) add_phones(t.substr(pos, open - pos), false, false);
			size_t close = t.find(')', open);
			if (close == std::string::npos) { add_phones(t.substr(open + 1), false, false); break; }
			add_phones(t.substr(open + 1, close - open - 1), true, false);
			pos = close + 1;
		}
	}

	if (!ok)
		return false;

	variants.clear();
	variants.emplace_back();
	std::vector<int> left_out(1, 0);
	for (auto &g : groups)
	{
		if (!g.optional || variants.size() >= 64)
		{
			for (auto &v : variants) v.insert(v.end(), g.phones.begin(), g.phones.end());
			continue;
		}
		const size_t n = variants.size();
		for (size_t k = 0; k < n; k++)
		{
			auto with = variants[k];
			with.insert(with.end(), g.phones.begin(), g.phones.end());
			variants.push_back(std::move(with));
			left_out.push_back(left_out[k]);
			left_out[k]++;
		}
	}
	if (omitted) *omitted = std::move(left_out);
	return true;
}


//----------------------------------------------------------------------------------------------------------------------
// PronunciationDictionary
//----------------------------------------------------------------------------------------------------------------------

std::string PronunciationDictionary::key(const std::string &word)
{
	return utf8_lower(canonical_symbol(trim(word)));
}

void PronunciationDictionary::add(const std::string &word, const std::string &pronunciation, double probability)
{
	auto k = key(word);
	auto p = trim(pronunciation);
	if (k.empty() || p.empty()) return;
	auto &list = m_entries[k];
	if (list.empty())
		m_max_words = std::max(m_max_words, 1 + int(std::count(k.begin(), k.end(), '_')));
	for (auto &e : list)
		if (e.pronunciation == p) { e.probability = std::max(e.probability, probability); return; }
	list.push_back({ p, probability });
}

void PronunciationDictionary::load_text(const std::string &text)
{
	std::istringstream in(text);
	std::string line;
	while (std::getline(in, line))
	{
		if (!line.empty() && line.back() == '\r') line.pop_back();
		auto t = trim(line);
		if (t.empty() || t[0] == '#' || t[0] == ';') continue;
		if (t.size() >= 3 && t.compare(0, 3, "\xEF\xBB\xBF") == 0) t = t.substr(3);

		std::string word;
		std::vector<std::string> rest;
		if (t.find('\t') != std::string::npos)
		{
			std::vector<std::string> fields;
			std::string f;
			std::istringstream fs(t);
			while (std::getline(fs, f, '\t')) fields.push_back(trim(f));
			word = fields[0];
			for (size_t i = 1; i < fields.size(); i++)
				for (auto &x : split_ws(fields[i])) rest.push_back(x);
		}
		else
		{
			auto items = split_ws(t);
			word = items[0];
			rest.assign(items.begin() + 1, items.end());
		}

		double prob = 1.0;
		size_t first = 0;
		if (first < rest.size() && is_number(rest[first]))
		{
			prob = std::strtod(rest[first].c_str(), nullptr);
			first++;
			while (first < rest.size() && is_number(rest[first])) first++;
		}
		std::string pron;
		for (size_t i = first; i < rest.size(); i++)
		{
			if (!pron.empty()) pron += ' ';
			pron += rest[i];
		}
		add(word, pron, prob);
	}
}

void PronunciationDictionary::load(const std::string &path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in)
		throw std::runtime_error("cannot read pronunciation dictionary '" + path + "'");
	std::ostringstream ss;
	ss << in.rdbuf();
	load_text(ss.str());
}

const std::vector<PronunciationDictionary::Entry> *PronunciationDictionary::find(const std::string &word) const
{
	auto it = m_entries.find(key(word));
	return (it == m_entries.end()) ? nullptr : &it->second;
}

std::vector<std::string> PronunciationDictionary::words(const std::string &text)
{
	// Punctuation separates words even without a space ("affaire,euh"). A full stop does too, except between two
	// digits. Apostrophes, hyphens and slashes stay inside words (l'homme, arc-en-ciel, truncated c'es/), and are
	// only dropped at the edges.
	static const std::u32string separators = U",;:!?\"()[]{}<>«»“”„…—–*\\";
	static const std::u32string edges = U"./-'";
	// Separators are replaced before canonical_symbol(), which turns ':' into a length mark.
	auto v = decode(text);
	for (auto &c : v)
		if (separators.find(c) != std::u32string::npos) c = ' ';
	v = decode(canonical_symbol(encode(v)));
	for (size_t i = 0; i < v.size(); i++)
	{
		if (v[i] == '.')
		{
			bool digits = i > 0 && i + 1 < v.size() && v[i - 1] >= '0' && v[i - 1] <= '9' && v[i + 1] >= '0' && v[i + 1] <= '9';
			if (!digits) v[i] = ' ';
		}
	}
	std::vector<std::string> out;
	for (auto &item : split_ws(encode(v)))
	{
		auto w = decode(item);
		size_t a = 0, b = w.size();
		while (a < b && edges.find(w[a]) != std::u32string::npos) a++;
		while (b > a && (edges.find(w[b - 1]) != std::u32string::npos && w[b - 1] != '\'')) b--;
		if (b > a) out.push_back(encode(w, a, b));
	}
	return out;
}

std::vector<std::pair<std::string, const std::vector<PronunciationDictionary::Entry> *>>
PronunciationDictionary::lookup(const std::string &word) const
{
	using Part = std::pair<std::string, const std::vector<Entry> *>;
	if (auto *e = find(word))
		return { Part(word, e) };

	auto try_parts = [&](const std::vector<std::string> &parts) -> std::vector<Part> {
		std::vector<Part> out;
		for (auto &p : parts)
		{
			if (p.empty()) continue;
			auto *e = find(p);
			if (!e)
			{
				// A part may itself contain hyphens (l'arc-en-ciel).
				auto sub = lookup_parts_hyphen(p);
				if (sub.empty()) return {};
				out.insert(out.end(), sub.begin(), sub.end());
				continue;
			}
			out.emplace_back(p, e);
		}
		return out;
	};

	// Split after apostrophes: l'homme -> l' homme.
	if (word.find('\'') != std::string::npos)
	{
		std::vector<std::string> parts;
		std::string cur;
		for (char c : word)
		{
			cur += c;
			if (c == '\'') { parts.push_back(cur); cur.clear(); }
		}
		if (!cur.empty()) parts.push_back(cur);
		auto r = try_parts(parts);
		if (!r.empty()) return r;
	}
	return lookup_parts_hyphen(word);
}

std::vector<std::pair<std::string, const std::vector<PronunciationDictionary::Entry> *>>
PronunciationDictionary::lookup_parts_hyphen(const std::string &word) const
{
	using Part = std::pair<std::string, const std::vector<Entry> *>;
	if (word.find('-') == std::string::npos)
	{
		if (auto *e = find(word)) return { Part(word, e) };
		return {};
	}
	std::vector<Part> out;
	std::string cur;
	std::istringstream in(word);
	while (std::getline(in, cur, '-'))
	{
		if (cur.empty()) continue;
		auto *e = find(cur);
		if (!e) return {};
		out.emplace_back(cur, e);
	}
	return out;
}

std::string PronunciationDictionary::format_line(const std::string &word, const std::string &pronunciation)
{
	return trim(word) + '\t' + trim(pronunciation);
}


//----------------------------------------------------------------------------------------------------------------------
// Text to words
//----------------------------------------------------------------------------------------------------------------------

// Add variants with a log prior, minus optional_phone_bias for each optional phone a variant leaves out.
static void add_variants(WordEntry &entry, const std::vector<Pronunciation> &variants, double log_prior,
                         const std::vector<int> &omitted)
{
	for (size_t n = 0; n < variants.size(); n++)
	{
		const auto &v = variants[n];
		const double prior = log_prior - (n < omitted.size() ? optional_phone_bias * omitted[n] : 0.0);
		bool dup = false;
		for (size_t k = 0; k < entry.pronunciations.size(); k++)
		{
			const auto &w = entry.pronunciations[k];
			if (w.size() != v.size()) continue;
			bool same = true;
			for (size_t i = 0; i < v.size() && same; i++)
				same = (w[i].tokens == v[i].tokens && w[i].alternatives == v[i].alternatives);
			if (same) { dup = true; entry.log_priors[k] = std::max(entry.log_priors[k], prior); break; }
		}
		if (!dup)
		{
			entry.pronunciations.push_back(v);
			entry.log_priors.push_back(prior);
		}
	}
}

// Whether `v` is a sequence of pronunciations of `parts`, one per part, in order.
static bool spells_parts(const Pronunciation &v, const std::vector<WordEntry> &parts)
{
	auto same = [](const Phone &a, const Phone &b) { return a.tokens == b.tokens && a.alternatives == b.alternatives; };
	std::vector<char> reach(v.size() + 1, 0);
	reach[0] = 1;
	for (auto &part : parts)
	{
		std::vector<char> next(v.size() + 1, 0);
		for (size_t i = 0; i <= v.size(); i++)
		{
			if (!reach[i]) continue;
			for (auto &p : part.pronunciations)
				if (i + p.size() <= v.size() && std::equal(p.begin(), p.end(), v.begin() + intptr_t(i), same))
					next[i + p.size()] = 1;
		}
		reach.swap(next);
	}
	return reach[v.size()] != 0;
}

std::vector<WordEntry> words_from_text(const std::string &text, const PronunciationDictionary &dict,
                                       const PronunciationDictionary *extra, const PhoneMapper &mapper,
                                       std::vector<std::string> &oov, std::vector<std::string> *unknown_symbols,
                                       const Pronouncer *fallback)
{
	using Entries = std::vector<PronunciationDictionary::Entry>;
	using Parts = std::vector<std::pair<std::string, const Entries *>>;
	std::vector<WordEntry> result;
	bool failed = false;

	// The fallback pronounces all the words of the text at once (in context), the first time it is needed.
	const auto tokens = PronunciationDictionary::words(text);
	std::vector<std::vector<std::string>> pronounced;
	bool asked = false;

	// Dictionary entries of a word, or of its parts (l'homme -> l' homme); user entries for the whole word first.
	auto lookup = [&](const std::string &token) -> Parts {
		Parts parts;
		if (extra)
			if (auto *e = extra->find(token)) parts.emplace_back(token, e);
		if (parts.empty())
			parts = dict.lookup(token);
		if (parts.empty() && extra)
			parts = extra->lookup(token);
		return parts;
	};

	// A word with the pronunciations of its dictionary entries. Returns false if some pronunciation has an unknown
	// symbol (the others are kept).
	auto make_entry = [&](const std::string &label, const Entries &entries, int source, int span,
	                      std::vector<std::string> *unknown, WordEntry &entry) -> bool {
		entry.label = label;
		entry.source = source;
		entry.span = span;
		bool ok = true;
		double max_p = 0;
		for (auto &e : entries) max_p = std::max(max_p, e.probability);
		for (auto &e : entries)
		{
			std::vector<Pronunciation> variants;
			std::vector<int> omitted;
			if (!mapper.parse(e.pronunciation, variants, unknown, true, &omitted)) { ok = false; continue; }
			double prior = (max_p > 0 && e.probability > 0) ? std::log(e.probability / max_p) : -10.0;
			add_variants(entry, variants, prior, omitted);
		}
		return ok;
	};

	// Multi-word expressions: the longest run of words from `t` that is an entry of a dictionary, the last word
	// possibly cut after its first apostrophe (parce qu'il -> parce_qu' + il). Returns the number of words of the
	// text consumed in full (the cut word is not, and keeps its rest in `rest`), or 0.
	const int max_words = std::max(dict.max_words(), extra ? extra->max_words() : 1);
	auto expression = [&](const std::vector<std::string> &toks, size_t t, std::string &rest) -> size_t {
		const size_t longest = std::min(size_t(max_words), toks.size() - t);
		for (size_t k = longest; k >= 1; k--)
		{
			for (int cut = 0; cut < 2; cut++)
			{
				std::string last = toks[t + k - 1];
				std::string tail;
				if (cut)
				{
					auto q = last.find('\'');
					if (q == std::string::npos || q + 1 >= last.size()) continue;
					tail = last.substr(q + 1);
					last.resize(q + 1);
					if (lookup(tail).empty()) continue;
				}

				// Words of the expression with the word of the text each comes from.
				std::vector<std::pair<std::string, int>> pieces;
				for (size_t i = 0; i < k; i++)
				{
					std::istringstream in(i + 1 == k ? last : toks[t + i]);
					std::string piece;
					while (std::getline(in, piece, '_'))
						if (!piece.empty()) pieces.emplace_back(piece, int(t + i));
				}
				if (pieces.size() < 2) continue;
				std::string label;
				for (auto &p : pieces) { if (!label.empty()) label += '_'; label += p.first; }
				const Entries *entries = extra ? extra->find(label) : nullptr;
				if (!entries) entries = dict.find(label);
				if (!entries) continue;

				WordEntry whole;
				if (!make_entry(label, *entries, int(t), int(k), unknown_symbols, whole)) failed = true;

				// Its words, if the dictionaries have them all.
				std::vector<WordEntry> parts;
				for (auto &[piece, src] : pieces)
				{
					auto found = lookup(piece);
					if (found.empty()) { parts.clear(); break; }
					bool ok = true;
					for (auto &[l, e] : found)
					{
						WordEntry part;
						std::vector<std::string> bad;
						if (!make_entry(l, *e, src, 1, &bad, part) || part.pronunciations.empty()) { ok = false; break; }
						parts.push_back(std::move(part));
					}
					if (!ok) { parts.clear(); break; }
				}

				if (!parts.empty())
				{
					// Pronunciations that are those of the words in sequence go to the words.
					WordEntry reduced = whole;
					reduced.pronunciations.clear();
					reduced.log_priors.clear();
					for (size_t n = 0; n < whole.pronunciations.size(); n++)
					{
						if (spells_parts(whole.pronunciations[n], parts)) continue;
						reduced.pronunciations.push_back(whole.pronunciations[n]);
						if (n < whole.log_priors.size()) reduced.log_priors.push_back(whole.log_priors[n]);
					}
					if (reduced.pronunciations.empty())
					{
						for (auto &p : parts) result.push_back(std::move(p));
					}
					else
					{
						reduced.parts = std::move(parts);
						result.push_back(std::move(reduced));
					}
				}
				else if (!whole.pronunciations.empty())
				{
					result.push_back(std::move(whole));
				}
				else
				{
					failed = true;
				}
				rest = tail;
				return cut ? k - 1 : k;
			}
			if (k == 1) break;
		}
		return 0;
	};

	// Words of the text, as far as they are left (the rest of a word cut by an expression).
	std::vector<std::string> toks = tokens;
	size_t t = 0;
	while (t < toks.size())
	{
		std::string rest;
		if (max_words > 1 || toks[t].find('_') != std::string::npos)
		{
			const size_t n = expression(toks, t, rest);
			if (n > 0 || !rest.empty())
			{
				t += n;
				if (!rest.empty()) toks[t] = rest;
				continue;
			}
		}

		const auto &token = toks[t];
		auto parts = lookup(token);

		// The fallback is not used for the rest of a cut word: expression() checks that the dictionaries have it.
		if (parts.empty() && fallback && *fallback && token == tokens[t])
		{
			if (!asked)
			{
				pronounced = (*fallback)(tokens);
				asked = true;
			}
			if (t < pronounced.size() && !pronounced[t].empty())
			{
				WordEntry entry;
				entry.label = token;
				entry.source = int(t);
				for (auto &pron : pronounced[t])
				{
					std::vector<Pronunciation> variants;
					std::vector<int> omitted;
					if (mapper.parse(pron, variants, unknown_symbols, true, &omitted) && !variants.empty() &&
					    !variants[0].empty())
						add_variants(entry, variants, 0.0, omitted);
					else
						failed = true;
				}
				if (!entry.pronunciations.empty())
					result.push_back(std::move(entry));
				t++;
				continue;
			}
		}

		if (parts.empty())
		{
			auto k = PronunciationDictionary::key(token);
			if (std::find(oov.begin(), oov.end(), k) == oov.end()) oov.push_back(k);
			failed = true;
			t++;
			continue;
		}

		for (auto &[label, entries] : parts)
		{
			WordEntry entry;
			if (!make_entry(label, *entries, int(t), 1, unknown_symbols, entry)) failed = true;
			if (entry.pronunciations.empty()) { failed = true; continue; }
			result.push_back(std::move(entry));
		}
		t++;
	}

	if (failed) result.clear();
	return result;
}

std::string join_phones(const std::vector<std::string> &phones)
{
	std::string out;
	for (auto &phone : phones)
	{
		auto v = decode(trim(phone));
		bool tied = std::any_of(v.begin(), v.end(), is_tie);
		for (size_t i = 0; i < v.size(); i++)
		{
			// A tie bar before each letter that follows another letter of the same phone.
			if (!tied && i > 0 && !is_mark(v[i]) && !is_space(v[i]))
				append_cp(out, 0x0361);
			if (!is_space(v[i]))
				append_cp(out, v[i]);
		}
	}
	return out;
}

std::vector<std::string> pronunciation_phones(const std::string &pronunciation)
{
	std::vector<std::string> phones;
	for (auto &item : split_ws(pronunciation))
	{
		auto p = item;
		if (p.size() > 2 && p.front() == '(' && p.back() == ')') p = p.substr(1, p.size() - 2);
		if (!p.empty()) phones.push_back(p);
	}
	return phones;
}

std::vector<std::string> phonemic_words(const std::string &text)
{
	return split_ws(text);
}

std::vector<WordEntry> words_from_phones(const std::string &text, const PhoneMapper &mapper,
                                         std::vector<std::string> &unknown_symbols,
                                         const std::vector<std::string> *labels)
{
	std::vector<WordEntry> result;
	bool failed = false;
	auto items = split_ws(text);
	if (labels && labels->size() != items.size()) labels = nullptr;
	for (size_t i = 0; i < items.size(); i++)
	{
		auto &item = items[i];
		WordEntry entry;
		entry.label = labels ? (*labels)[i] : item;
		entry.source = int(i);
		std::vector<Pronunciation> variants;
		std::vector<int> omitted;
		if (!mapper.parse(item, variants, &unknown_symbols, false, &omitted)) { failed = true; continue; }
		add_variants(entry, variants, 0.0, omitted);
		if (entry.pronunciations.empty() || entry.pronunciations[0].empty()) continue; // only marks
		result.push_back(std::move(entry));
	}
	if (failed) result.clear();
	return result;
}

} // namespace phonometrica::alignment
