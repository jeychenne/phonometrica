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
#include <filesystem>
#include <fstream>
#include <sstream>
#include <phon/error.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/plugin_resources.hpp>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/g2p.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/phonetizer.hpp>

namespace phonometrica {

namespace fs = std::filesystem;

static std::string to_std(const String &s) { return std::string(s.data(), size_t(s.size())); }

static fs::path to_path(const String &s)
{
	auto u8 = to_std(s);
	return fs::path(std::u8string(u8.begin(), u8.end()));
}

static std::string read_file(const String &path)
{
	std::ifstream in(to_path(path), std::ios::binary);
	if (!in)
		throw error("Cannot read the file '%'", path);
	std::ostringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

void Phonetizer::prepare(const Options &opts)
{
	m_input = opts.input;

	const bool espeak = opts.input == Input::Espeak || !opts.language.empty();
	if (espeak)
	{
		if (opts.language.empty())
			throw error("No language was chosen for espeak-ng");
		if (!g2p::available())
			throw error("This version of Phonometrica was built without espeak-ng: please use a pronunciation dictionary");
		if (!ForcedAligner::espeak_available())
			throw error("The espeak-ng language data (espeak-ng-data) could not be found");
		if (!g2p::has_language(to_std(opts.language)))
			throw error("espeak-ng has no language \"%\"", opts.language);
	}
	const std::string language = espeak ? to_std(opts.language) : std::string();
	if (language != m_language)
	{
		m_language = language;
		m_espeak_cache.clear();
	}

	if (opts.input == Input::Dictionary)
	{
		if (opts.dictionary_path.empty())
			throw error("No pronunciation dictionary was provided");
		if (m_dictionary_path != opts.dictionary_path || m_dictionary.empty())
		{
			alignment::PronunciationDictionary dict;
			dict.load_text(read_file(opts.dictionary_path));
			if (dict.empty())
				throw error("The pronunciation dictionary '%' has no entries", opts.dictionary_path);
			m_dictionary = std::move(dict);
			m_dictionary_path = opts.dictionary_path;
		}
	}

	// Always re-read: the user may have added entries (in the unknown-words dialog of the aligner, or by hand).
	m_user_dictionary = alignment::PronunciationDictionary();
	m_user_dictionary_path = opts.user_dictionary_path;
	if (!opts.user_dictionary_path.empty() && fs::exists(to_path(opts.user_dictionary_path)))
		m_user_dictionary.load_text(read_file(opts.user_dictionary_path));
}

// The most likely pronunciation among a word's entries (the first one if they are equally likely).
static std::string best(const std::vector<alignment::PronunciationDictionary::Entry> &entries)
{
	const alignment::PronunciationDictionary::Entry *e = nullptr;
	for (auto &x : entries)
		if (!e || x.probability > e->probability) e = &x;
	return e ? alignment::join_phones(alignment::pronunciation_phones(e->pronunciation)) : std::string();
}

std::string Phonetizer::dictionary_phones(const std::string &word) const
{
	// Same precedence as for alignment (words_from_text): the user's entries, the dictionary (with words split after
	// apostrophes and at hyphens), then the user's entries split. The parts of a split word are written as one word
	// (l'homme -> lɔm), so that the words of the result match those of the orthographic text one to one.
	std::vector<std::pair<std::string, const std::vector<alignment::PronunciationDictionary::Entry> *>> parts;
	if (auto *e = m_user_dictionary.find(word)) parts.emplace_back(word, e);
	if (parts.empty() && m_input == Input::Dictionary) parts = m_dictionary.lookup(word);
	if (parts.empty()) parts = m_user_dictionary.lookup(word);
	std::string out;
	for (auto &[label, entries] : parts)
		out += best(*entries);
	return out;
}

std::vector<std::string> Phonetizer::espeak_phones(const std::vector<std::string> &words) const
{
	std::string key;
	for (auto &w : words) { key += w; key += '\n'; }
	if (auto it = m_espeak_cache.find(key); it != m_espeak_cache.end())
		return it->second;

	// The words are pronounced together, so that espeak-ng applies its rules across words (elision, reduced function
	// words...). Liaison consonants are variable in speech: they are written in parentheses, as optional phones.
	std::vector<std::string> out;
	for (auto &w : g2p::phonemize_in_context(words, m_language))
	{
		std::string p;
		for (size_t i = 0; i < w.context.size(); i++)
		{
			auto phone = alignment::join_phones({ w.context[i] });
			p += w.sandhi[i] ? "(" + phone + ")" : phone;
		}
		out.push_back(std::move(p));
	}
	m_espeak_cache.emplace(key, out);
	return out;
}

String Phonetizer::convert(const String &text, std::vector<String> *unknown) const
{
	const auto words = alignment::PronunciationDictionary::words(to_std(text));
	std::vector<std::string> espeak;   // pronounced when needed, all the words together
	std::string out;
	for (size_t i = 0; i < words.size(); i++)
	{
		const auto &word = words[i];
		auto p = dictionary_phones(word);
		if (p.empty() && !m_language.empty())
		{
			if (espeak.empty()) espeak = espeak_phones(words);
			if (i < espeak.size()) p = espeak[i];
		}
		if (p.empty())
		{
			p = std::string(unknown_mark) + word + unknown_mark;
			if (unknown)
			{
				String key(alignment::PronunciationDictionary::key(word));
				if (std::find(unknown->begin(), unknown->end(), key) == unknown->end()) unknown->push_back(key);
			}
		}
		if (!out.empty()) out += ' ';
		out += p;
	}
	return String(out);
}

Phonetizer::Result Phonetizer::convert(const Layer &source, const Options &opts)
{
	if (source.has_instants)
		throw error("Phonetization needs an interval layer with transcriptions");
	prepare(opts);

	Result result;
	result.layer = source;
	result.layer.label = opts.layer;
	for (auto &ev : result.layer.events)
	{
		String text = ev.text;
		text.trim();
		if (text.empty())
		{
			ev.text = String();
			continue;
		}
		ev.text = convert(text, &result.unknown);
		result.converted++;
	}
	return result;
}

Phonetizer::Options Phonetizer::saved_options()
{
	Options o;
	// Saved by PhonetizeDialog (phon/gui/phonetize_dialog.cpp); the dictionaries and the language are shared with the
	// "Align transcription" dialog. An empty text stands for the default value.
	auto text = [&](const char *category, const char *name, const String &fallback) {
		auto v = Settings::value_or(String(category), String(name), String());
		return v.empty() ? fallback : v;
	};
	o.input = text("phonetize", "input", String("dictionary")) == "espeak" ? Input::Espeak : Input::Dictionary;
	o.dictionary_path = text("align", "dictionary", o.dictionary_path);
	o.user_dictionary_path = text("align", "user_dictionary", o.user_dictionary_path);
	if (o.input == Input::Espeak || Settings::value_or(String("phonetize"), String("espeak_missing"), false))
		o.language = text("align", "language", o.language);
	o.layer = text("phonetize", "layer", o.layer);
	return o;
}

void Phonetizer::initialize(Runtime &rt)
{
	using namespace bindings;

	// The dictionary saved by the dialogs, which is used unless the options name one.
	auto check_saved = [&rt](Isolate &iso, const Options &o) {
		if (o.input == Input::Dictionary)
			guarded(iso, [&] { check_saved_dictionary(rt, o.dictionary_path); return 0; });
	};
	auto defaults = [check_saved](Isolate &iso) -> Options {
		Options o = saved_options();
		check_saved(iso, o);
		return o;
	};

	auto parse = [&rt, check_saved](Isolate &iso, const Table &tab) -> Options {
		Options o = saved_options();
		bool input_given = false, language_given = false, dictionary_given = false;
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key;
			try { key = k.to<String>(); }
			catch (std::exception &) { iso.raise(String("[Type error] phonetize options: keys must be strings"), 0); }
			Variant v = tab.get(k);
			if      (key == "dictionary")      { o.dictionary_path = guarded(iso, [&] { return find_dictionary(rt, v.to<String>()); }); o.input = Input::Dictionary; input_given = true; dictionary_given = true; }
			else if (key == "user_dictionary") o.user_dictionary_path = v.to<String>();
			else if (key == "language")        { o.language = v.to<String>(); language_given = true; }
			else if (key == "layer")           o.layer = v.to<String>();
			else if (key == "input")
			{
				auto in = v.to<String>();
				input_given = true;
				if (in == "dictionary") o.input = Input::Dictionary;
				else if (in == "espeak") o.input = Input::Espeak;
				else iso.raise(String("[Value error] phonetize options: \"input\" must be \"dictionary\" or \"espeak\""), 0);
			}
			else
				iso.raise(String::format("[Value error] phonetize options: unknown key \"%s\". Supported keys: "
				    "\"input\", \"dictionary\", \"user_dictionary\", \"language\", \"layer\".", key.data()), 0);
		}
		// A language with neither a dictionary nor an input mode: espeak-ng alone.
		if (language_given && !input_given && !o.language.empty())
			o.input = Input::Espeak;
		if (!dictionary_given)
			check_saved(iso, o);
		return o;
	};

	auto run = [](Isolate &iso, Annotation &annot, const Variant &layer, const Options &opts) -> Table {
		return guarded(iso, [&]() -> Table {
			annot.open();
			intptr_t index = script_layer_index(iso, annot, layer); // by number or label

			Phonetizer phonetizer;
			auto result = phonetizer.convert(annot.layers()[index], opts);
			annot.append_layer(result.layer);

			Table out;
			auto key = [](const char *k) { return Variant::make(String(k)); };
			out.set(key("converted"), Variant::make(intptr_t(result.converted)));
			List unknown;
			for (auto &w : result.unknown) unknown.append(Variant::make(w));
			out.set(key("unknown"), Variant::make(unknown));
			return out;
		});
	};

	// phonetize(text [, options]): the phonemic transcription of a text, as a string, with the same options except
	// "layer". Words that cannot be converted are written between asterisks (*word*).
	auto run_text = [](Isolate &iso, const String &text, const Options &opts) -> String {
		return guarded(iso, [&]() -> String {
			Phonetizer phonetizer;
			phonetizer.prepare(opts);
			String t = text;
			t.trim();
			return t.empty() ? String() : phonetizer.convert(t);
		});
	};
	rt.add_function("phonetize", [run_text, defaults](Isolate &iso, const String &text) -> String {
		return run_text(iso, text, defaults(iso));
	});
	rt.add_function("phonetize", [run_text, parse](Isolate &iso, const String &text, const Table &options) -> String {
		if (options.contains(Variant::make(String("layer"))))
			iso.raise(String("[Value error] phonetize: \"layer\" applies to an annotation, not to a text"), 0);
		return run_text(iso, text, parse(iso, options));
	});
	rt.add_function("phonetize", [run, defaults](Isolate &iso, Annotation &annot, const Variant &layer) -> Table {
		return run(iso, annot, layer, defaults(iso));
	});
	rt.add_function("phonetize", [run, parse](Isolate &iso, Annotation &annot, const Variant &layer, const Table &options) -> Table {
		return run(iso, annot, layer, parse(iso, options));
	});
}

} // namespace phonometrica
