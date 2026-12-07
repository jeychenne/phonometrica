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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <phon/application/g2p.hpp>

#if PHON_WITH_ESPEAK
#include <espeak-ng/espeak_ng.h>
#include <espeak-ng/speak_lib.h>
#endif

namespace phonometrica::g2p {

namespace fs = std::filesystem;

static fs::path to_path(const std::string &s)
{
	return fs::path(std::u8string(s.begin(), s.end()));
}

bool is_data_directory(const std::string &dir)
{
	if (dir.empty()) return false;
	std::error_code ec;
	return fs::is_regular_file(to_path(dir) / "espeak-ng-data" / "phontab", ec);
}

#if PHON_WITH_ESPEAK

namespace {

// Everything below is protected by mutex().
struct State
{
	std::string data_dir;           // set by set_data_directory()
	std::string initialised_dir;    // directory espeak-ng was initialised with (empty: not initialised)
	std::string voice;              // language code of the current voice
	std::vector<Language> languages;
	std::vector<std::string> identifiers;   // voice file of each language, in the same order
	std::vector<std::vector<std::pair<std::string, int>>> aliases;  // other codes of each language, with priority
};

std::string lower(std::string s)
{
	for (auto &c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
	return s;
}

std::mutex &mutex()
{
	static std::mutex m;
	return m;
}

State &state()
{
	static State s;
	return s;
}

std::string env_data_directory()
{
	const char *env = std::getenv("PHON_ESPEAK_DATA");
	return (env && is_data_directory(env)) ? std::string(env) : std::string();
}

std::string current_directory(const State &s)
{
	return s.data_dir.empty() ? env_data_directory() : s.data_dir;
}

std::string status_message(espeak_ng_STATUS status)
{
	char buf[512];
	espeak_ng_GetStatusCodeMessage(status, buf, sizeof buf);
	return buf;
}

// Initialise espeak-ng with the current data directory if needed. Caller holds the mutex.
void ensure_initialised(State &s)
{
	auto dir = current_directory(s);
	if (dir.empty())
		throw std::runtime_error("the espeak-ng language data (espeak-ng-data) could not be found");
	if (s.initialised_dir == dir)
		return;

	if (!s.initialised_dir.empty())
	{
		espeak_ng_Terminate();
		s.initialised_dir.clear();
	}
	s.voice.clear();
	s.languages.clear();
	s.identifiers.clear();
	s.aliases.clear();

	espeak_ng_InitializePath(dir.c_str());
	espeak_ng_ERROR_CONTEXT context = nullptr;
	espeak_ng_STATUS status = espeak_ng_Initialize(&context);
	if (status != ENS_OK)
	{
		espeak_ng_ClearErrorContext(&context);
		throw std::runtime_error("cannot initialise espeak-ng: " + status_message(status));
	}
	// No audio is produced; synchronous mode allocates nothing beyond a small buffer.
	status = espeak_ng_InitializeOutput(ENOUTPUT_MODE_SYNCHRONOUS, 0, nullptr);
	if (status != ENS_OK)
	{
		espeak_ng_Terminate();
		throw std::runtime_error("cannot initialise espeak-ng: " + status_message(status));
	}
	s.initialised_dir = dir;

	// Voices: each one lists its languages as (priority byte, null-terminated name) pairs; the first is its code.
	// Other codes follow (e.g. French (France) is "fr-fr", then "fr" with priority 5).
	struct Voice { Language lang; std::string id; std::vector<std::pair<std::string, int>> aliases; };
	const espeak_VOICE **voices = espeak_ListVoices(nullptr);
	std::vector<Voice> list;
	for (auto v = voices; v && *v; v++)
	{
		const espeak_VOICE *voice = *v;
		if (!voice->languages || !voice->languages[0] || !voice->identifier) continue;
		std::string code = lower(voice->languages + 1);
		if (code.empty()) continue;
		// Voice variants and MBROLA voices are not shipped, but skip them in case the data comes from elsewhere.
		std::string id = voice->identifier;
		if (id.compare(0, 3, "mb/") == 0 || id.find('!') != std::string::npos) continue;
		bool dup = std::any_of(list.begin(), list.end(), [&](auto &x) { return x.lang.code == code; });
		if (dup) continue;
		std::string name = voice->name ? voice->name : code;
		std::replace(name.begin(), name.end(), '_', ' ');
		Voice entry{ Language{ code, name }, id, {} };
		const char *p = voice->languages + 1 + code.size() + 1;
		while (*p)
		{
			int priority = static_cast<unsigned char>(*p++);
			std::string alias = lower(p);
			p += alias.size() + 1;
			if (!alias.empty() && alias != code) entry.aliases.emplace_back(alias, priority);
		}
		list.push_back(std::move(entry));
	}
	std::sort(list.begin(), list.end(), [](auto &a, auto &b) {
		return a.lang.name != b.lang.name ? a.lang.name < b.lang.name : a.lang.code < b.lang.code;
	});
	for (auto &v : list)
	{
		s.languages.push_back(v.lang);
		s.identifiers.push_back(v.id);
		s.aliases.push_back(v.aliases);
	}
}

// Index of a language code in s.languages, or of the voice that lists it as another code with the best priority
// ("fr" -> French (France), "en" -> English (Great Britain)); -1 if there is none. Caller holds the mutex.
int find_language(const State &s, const std::string &code)
{
	auto c = lower(code);
	int best = -1, best_priority = 1 << 30;
	for (size_t i = 0; i < s.languages.size(); i++)
	{
		if (s.languages[i].code == c) return int(i);
		for (auto &[alias, priority] : s.aliases[i])
			if (alias == c && priority < best_priority) { best = int(i); best_priority = priority; }
	}
	return best;
}

// Select the voice of a language. Caller holds the mutex and has initialised espeak-ng.
void select_language(State &s, const std::string &code)
{
	if (s.voice == code)
		return;
	int index = find_language(s, code);
	if (index < 0)
		throw std::runtime_error("espeak-ng has no language \"" + code + "\"");
	auto &id = s.identifiers[size_t(index)];
	espeak_ng_STATUS status = espeak_ng_SetVoiceByName(id.c_str());
	if (status != ENS_OK)
	{
		espeak_VOICE spec{};
		spec.languages = code.c_str();
		status = espeak_ng_SetVoiceByProperties(&spec);
	}
	if (status != ENS_OK)
	{
		s.voice.clear();
		throw std::runtime_error("cannot select the espeak-ng language \"" + code + "\": " + status_message(status));
	}
	s.voice = code;
}

// Phones are separated by this character in espeak-ng's output (it does not occur in IPA).
constexpr char separator = '_';

// Turn espeak-ng's IPA output (phones separated by `separator`, words by spaces) into phones grouped by word. Stress
// marks, the linking hyphen of French liaison and language switches such as "(en)" are removed.
std::vector<std::vector<std::string>> parse_output(const std::string &out)
{
	std::vector<std::vector<std::string>> words;
	std::vector<std::string> word;
	std::string phone;

	auto end_phone = [&]() {
		if (!phone.empty()) word.push_back(std::move(phone));
		phone.clear();
	};
	auto end_word = [&]() {
		end_phone();
		if (!word.empty()) words.push_back(std::move(word));
		word.clear();
	};

	size_t i = 0;
	while (i < out.size())
	{
		char c = out[i];
		if (c == '(')
		{
			// Language switch, e.g. "(en)" before an English word in French text and "(fr)" after it.
			size_t close = out.find(')', i);
			if (close != std::string::npos && close - i <= 12)
			{
				i = close + 1;
				continue;
			}
		}
		if (c == ' ' || c == '\n' || c == '\t' || c == '\r') { end_word(); i++; continue; }
		if (c == separator) { end_phone(); i++; continue; }
		if (c == '-' || c == '\'' || c == ')') { i++; continue; }
		// Primary and secondary stress (U+02C8, U+02CC: CB 88, CB 8C), undertie (U+203F: E2 80 BF).
		if (static_cast<unsigned char>(c) == 0xCB && i + 1 < out.size() &&
		    (static_cast<unsigned char>(out[i + 1]) == 0x88 || static_cast<unsigned char>(out[i + 1]) == 0x8C))
		{
			i += 2;
			continue;
		}
		if (out.compare(i, 3, "\xE2\x80\xBF") == 0) { end_phone(); i += 3; continue; }
		phone += c;
		i++;
	}
	end_word();
	return words;
}

// Caller holds the mutex and has selected the voice.
std::vector<std::vector<std::string>> convert(const std::string &text)
{
	std::vector<std::vector<std::string>> result;
	if (text.empty()) return result;
	const int mode = espeakPHONEMES_IPA | (int(separator) << 8);
	const void *ptr = text.c_str();
	std::string out;
	while (ptr)
	{
		const char *ph = espeak_TextToPhonemes(&ptr, espeakCHARS_UTF8, mode);
		if (!ph) break;
		if (!out.empty()) out += ' ';
		out += ph;
	}
	return parse_output(out);
}

std::vector<std::string> word_phones(const std::string &word)
{
	std::vector<std::string> phones;
	for (auto &w : convert(word))
		phones.insert(phones.end(), w.begin(), w.end());
	return phones;
}

} // namespace

bool available() { return true; }

bool set_data_directory(const std::string &dir)
{
	if (!is_data_directory(dir)) return false;
	std::lock_guard<std::mutex> lock(mutex());
	state().data_dir = dir;
	return true;
}

std::string data_directory()
{
	std::lock_guard<std::mutex> lock(mutex());
	return current_directory(state());
}

std::vector<Language> languages()
{
	std::lock_guard<std::mutex> lock(mutex());
	auto &s = state();
	ensure_initialised(s);
	return s.languages;
}

bool has_language(const std::string &code)
{
	std::lock_guard<std::mutex> lock(mutex());
	auto &s = state();
	ensure_initialised(s);
	return find_language(s, code) >= 0;
}

std::string language_name(const std::string &code)
{
	try
	{
		std::lock_guard<std::mutex> lock(mutex());
		auto &s = state();
		ensure_initialised(s);
		int i = find_language(s, code);
		if (i >= 0) return s.languages[size_t(i)].name;
	}
	catch (std::exception &) { }
	return code;
}

std::vector<std::string> phonemize(const std::string &word, const std::string &language)
{
	std::lock_guard<std::mutex> lock(mutex());
	auto &s = state();
	ensure_initialised(s);
	select_language(s, language);
	return word_phones(word);
}

std::vector<std::vector<std::string>> phonemize(const std::vector<std::string> &words, const std::string &language)
{
	std::lock_guard<std::mutex> lock(mutex());
	auto &s = state();
	ensure_initialised(s);
	select_language(s, language);
	std::vector<std::vector<std::string>> result;
	result.reserve(words.size());
	for (auto &w : words)
		result.push_back(word_phones(w));
	return result;
}

// Number of code points of a UTF-8 string.
static size_t code_points(const std::string &s)
{
	size_t n = 0;
	for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
	return n;
}

std::vector<WordPhones> phonemize_in_context(const std::vector<std::string> &words, const std::string &language)
{
	std::vector<WordPhones> result(words.size());
	if (words.empty()) return result;

	std::vector<std::string> context;           // the text in context, as one sequence of phones
	std::vector<std::string> iso;               // the words one by one, as one sequence...
	std::vector<size_t> iso_word;               // ...with the word of each phone
	std::vector<size_t> word_end(words.size()); // index in `iso` after the last phone of each word
	{
		std::lock_guard<std::mutex> lock(mutex());
		auto &s = state();
		ensure_initialised(s);
		select_language(s, language);
		std::string text;
		for (size_t w = 0; w < words.size(); w++)
		{
			result[w].isolation = word_phones(words[w]);
			for (auto &p : result[w].isolation) { iso.push_back(p); iso_word.push_back(w); }
			word_end[w] = iso.size();
			if (!text.empty()) text += ' ';
			text += words[w];
		}
		for (auto &w : convert(text))
			context.insert(context.end(), w.begin(), w.end());
	}

	// Levenshtein alignment of the phones in context with the isolated ones.
	const size_t n = context.size(), m = iso.size();
	std::vector<int> D((n + 1) * (m + 1));
	auto at = [m](size_t i, size_t j) { return i * (m + 1) + j; };
	for (size_t i = 0; i <= n; i++) D[at(i, 0)] = int(i);
	for (size_t j = 0; j <= m; j++) D[at(0, j)] = int(j);
	for (size_t i = 1; i <= n; i++)
		for (size_t j = 1; j <= m; j++)
			D[at(i, j)] = std::min({ D[at(i - 1, j)] + 1, D[at(i, j - 1)] + 1,
			                         D[at(i - 1, j - 1)] + (context[i - 1] == iso[j - 1] ? 0 : 1) });

	// Walk back: each phone in context gets the word of the isolated phone it is aligned with; an inserted phone goes
	// to the word of the isolated phone before it (or of the first one).
	std::vector<long> owner(n, -1);       // word of each phone in context
	std::vector<bool> inserted(n, false);
	std::vector<long> prev_iso(n, -1);    // isolated phone just before an inserted phone
	size_t i = n, j = m;
	while (i > 0 || j > 0)
	{
		if (i > 0 && j > 0 && D[at(i, j)] == D[at(i - 1, j - 1)] + (context[i - 1] == iso[j - 1] ? 0 : 1))
		{
			owner[i - 1] = long(iso_word[j - 1]);
			i--; j--;
		}
		else if (j > 0 && D[at(i, j)] == D[at(i, j - 1)] + 1)
		{
			j--;
		}
		else
		{
			inserted[i - 1] = true;
			prev_iso[i - 1] = long(j) - 1;
			owner[i - 1] = j > 0 ? long(iso_word[j - 1]) : 0;
			i--;
		}
	}

	for (size_t k = 0; k < n; k++)
	{
		auto w = size_t(owner[k]);
		// Inserted after the last phone of a word that has a successor: a sandhi phone (liaison).
		bool sandhi = inserted[k] && prev_iso[k] >= 0 && size_t(prev_iso[k]) + 1 == word_end[w] && w + 1 < words.size();
		result[w].context.push_back(context[k]);
		result[w].sandhi.push_back(sandhi);
	}
	for (size_t w = 0; w < words.size(); w++)
	{
		auto &r = result[w];
		if (r.context.empty())
		{
			r.context = r.isolation;
			r.sandhi.assign(r.context.size(), false);
		}
		else if (code_points(words[w]) == 1)
		{
			r.isolation.clear();
		}
	}
	return result;
}

std::vector<std::vector<std::string>> phonemize_text(const std::string &text, const std::string &language)
{
	std::lock_guard<std::mutex> lock(mutex());
	auto &s = state();
	ensure_initialised(s);
	select_language(s, language);
	return convert(text);
}

std::string version()
{
	std::lock_guard<std::mutex> lock(mutex());
	const char *path = nullptr;
	const char *v = espeak_Info(&path);
	return v ? std::string(v) : std::string();
}

#else // PHON_WITH_ESPEAK

static std::runtime_error unavailable()
{
	return std::runtime_error("Phonometrica was built without espeak-ng (WITH_ESPEAK)");
}

bool available() { return false; }
bool set_data_directory(const std::string &) { return false; }
std::string data_directory() { return {}; }
std::vector<Language> languages() { throw unavailable(); }
bool has_language(const std::string &) { return false; }
std::string language_name(const std::string &code) { return code; }
std::vector<std::string> phonemize(const std::string &, const std::string &) { throw unavailable(); }
std::vector<std::vector<std::string>> phonemize(const std::vector<std::string> &, const std::string &) { throw unavailable(); }
std::vector<std::vector<std::string>> phonemize_text(const std::string &, const std::string &) { throw unavailable(); }
std::vector<WordPhones> phonemize_in_context(const std::vector<std::string> &, const std::string &) { throw unavailable(); }
std::string version() { return {}; }

#endif // PHON_WITH_ESPEAK

} // namespace phonometrica::g2p
