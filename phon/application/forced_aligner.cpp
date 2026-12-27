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
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <phon/error.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/plugin_resources.hpp>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/g2p.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/application/wav2vec2.hpp>

#if PHON_WITH_QT
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#endif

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

static String join(const std::vector<std::string> &items)
{
	std::string s;
	for (auto &x : items) { if (!s.empty()) s += ", "; s += x; }
	return String(s);
}

bool ForcedAligner::available() { return Wav2Vec2::available(); }

// Find the espeak-ng language data deployed with Phonometrica (see the POST_BUILD copy in CMakeLists.txt) and give
// its directory to g2p, unless a directory was already set or the environment variable PHON_ESPEAK_DATA names one.
static bool espeak_data_directory()
{
	if (!g2p::available())
		return false;
	if (!g2p::data_directory().empty())
		return true;
#if PHON_WITH_QT
	// Without a QCoreApplication (scripts run with -r), the directory of the executable as given at startup.
	QString app_dir;
	if (QCoreApplication::instance())
		app_dir = QCoreApplication::applicationDirPath();
	else
	{
		auto dir = Settings::program_directory();
		app_dir = QString::fromUtf8(dir.data(), int(dir.size()));
	}
	if (app_dir.isEmpty())
		return false;
	QStringList candidates;
#if defined(Q_OS_MAC)
	// Phonometrica.app/Contents/MacOS -> Contents/Resources/espeak-ng-data
	candidates << app_dir + QStringLiteral("/../Resources");
#elif !defined(Q_OS_WIN)
	// Linux install: <prefix>/bin/phonometrica -> <prefix>/share/phonometrica/espeak-ng-data
	candidates << app_dir + QStringLiteral("/../share/phonometrica");
#endif
	// Windows install and build tree on every platform: <binary dir>/espeak-ng-data
	candidates << app_dir;
	for (auto &dir : candidates)
	{
		auto path = QDir(dir).canonicalPath();
		if (!path.isEmpty() && g2p::set_data_directory(path.toUtf8().toStdString()))
			return true;
	}
#endif
	return false;
}

bool ForcedAligner::espeak_available()
{
	return espeak_data_directory();
}

String ForcedAligner::default_phone_map(const String &dictionary_path)
{
	if (dictionary_path.empty()) return String();
	auto path = to_path(dictionary_path);
	path.replace_extension(".phonemap");
	std::error_code ec;
	if (!fs::is_regular_file(path, ec)) return String();
	auto u8 = path.u8string();
	return String(std::string(u8.begin(), u8.end()));
}

ForcedAligner::ForcedAligner() = default;
ForcedAligner::~ForcedAligner() = default;

void ForcedAligner::prepare(const Options &opts)
{
	if (opts.model_path.empty())
		throw error("No acoustic model was provided for forced alignment");

	if (!m_model || m_model_path != opts.model_path)
	{
		m_model.reset();
		m_mapper.reset();
		try
		{
			m_model = std::make_unique<Wav2Vec2>(to_std(opts.model_path), opts.threads);
		}
		catch (std::exception &e)
		{
			throw error("Cannot load the acoustic model: %", e.what());
		}
		m_mapper = std::make_unique<alignment::PhoneMapper>(m_model->vocabulary(), m_model->blank());
		m_model_path = opts.model_path;
		m_phone_map_path.clear();   // the new mapper has no phone map yet
	}

	if (opts.phone_map_path != m_phone_map_path || (!opts.phone_map_path.empty() && m_mapper->override_count() == 0))
	{
		m_mapper->clear_overrides();
		m_phone_map_path.clear();
		if (!opts.phone_map_path.empty())
		{
			if (!fs::exists(to_path(opts.phone_map_path)))
				throw error("The phone map '%' does not exist", opts.phone_map_path);
			std::vector<std::string> errors;
			if (!m_mapper->load_phone_map(read_file(opts.phone_map_path), errors))
			{
				m_mapper->clear_overrides();
				std::string msg;
				for (size_t i = 0; i < errors.size() && i < 10; i++) msg += "\n" + errors[i];
				if (errors.size() > 10) msg += "\n...";
				throw error("The phone map '%' cannot be used with this model:%", opts.phone_map_path, msg);
			}
			m_phone_map_path = opts.phone_map_path;
		}
	}

	m_input = opts.input;

	// espeak-ng: required for Input::Espeak, used for missing words with Input::Dictionary if a language is set.
	const bool g2p_used = opts.input == Input::Espeak || (opts.input == Input::Dictionary && !opts.language.empty());
	if (g2p_used)
	{
		if (opts.language.empty())
			throw error("No language was chosen for espeak-ng");
		if (!g2p::available())
			throw error("This version of Phonometrica was built without espeak-ng: please use a pronunciation dictionary");
		if (!espeak_data_directory())
			throw error("The espeak-ng language data (espeak-ng-data) could not be found");
		if (!g2p::has_language(to_std(opts.language)))
			throw error("espeak-ng has no language \"%\"", opts.language);
	}
	const std::string language = g2p_used ? to_std(opts.language) : std::string();
	if (language != m_language)
	{
		m_language = language;
		m_g2p_cache.clear();
	}
	if (m_language.empty())
		m_pronouncer = nullptr;
	else
		m_pronouncer = [this](const std::vector<std::string> &words) { return pronounce(words); };
	m_fallback = !m_language.empty() && (opts.input == Input::Espeak || opts.espeak_fallback);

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

	if (m_user_dictionary_path != opts.user_dictionary_path)
	{
		m_user_dictionary = alignment::PronunciationDictionary();
		m_user_dictionary_path = opts.user_dictionary_path;
		if (!opts.user_dictionary_path.empty() && fs::exists(to_path(opts.user_dictionary_path)))
			m_user_dictionary.load_text(read_file(opts.user_dictionary_path));
	}
}

const alignment::PronunciationDictionary &ForcedAligner::dictionary() const
{
	static const alignment::PronunciationDictionary empty;
	return m_input == Input::Dictionary ? m_dictionary : empty;
}

std::vector<std::vector<std::string>> ForcedAligner::pronounce(const std::vector<std::string> &words) const
{
	std::vector<std::vector<std::string>> result(words.size());
	if (m_language.empty() || !m_mapper || words.empty())
		return result;
	std::string key;
	for (auto &w : words) { key += w; key += '\n'; }
	if (auto it = m_g2p_cache.find(key); it != m_g2p_cache.end())
		return it->second;

	// espeak-ng's phones are, for the most part, symbols of the model (it was trained on espeak phonemizations).
	// Those it lacks are split into known pieces; a phone that cannot be mapped is kept as is, so that it is reported
	// as an unknown symbol.
	auto write = [this](const std::vector<std::string> &phones, const std::vector<bool> *optional) {
		std::string pron;
		for (size_t i = 0; i < phones.size(); i++)
		{
			std::vector<std::string> pieces;
			if (!m_mapper->segment(phones[i], pieces))
				pieces = { phones[i] };
			const bool opt = optional && i < optional->size() && (*optional)[i];
			for (auto &p : pieces)
			{
				if (!pron.empty()) pron += ' ';
				pron += opt ? "(" + p + ")" : p;
			}
		}
		return pron;
	};

	// The words are pronounced together, so that espeak-ng applies its rules across words. Variants of each word: its
	// form in context, with liaison consonants optional, and its form on its own if it differs (function words keep
	// their full form on their own: le, to, the...).
	auto phones = g2p::phonemize_in_context(words, m_language);
	for (size_t w = 0; w < words.size(); w++)
	{
		auto &p = phones[w];
		auto context = write(p.context, &p.sandhi);
		if (!context.empty())
			result[w].push_back(context);
		std::vector<std::string> core;
		for (size_t i = 0; i < p.context.size(); i++)
			if (!p.sandhi[i]) core.push_back(p.context[i]);
		if (!p.isolation.empty() && p.isolation != core)
			result[w].push_back(write(p.isolation, nullptr));
	}
	m_g2p_cache.emplace(key, result);
	return result;
}

String ForcedAligner::suggest_pronunciation(const String &word) const
{
	auto p = pronounce({ to_std(word) });
	return p.empty() || p[0].empty() ? String() : String(p[0][0]);
}

std::vector<alignment::WordEntry> ForcedAligner::words_for(const String &text, const Options &opts, String *err,
                                                           const std::vector<std::string> *labels) const
{
	std::vector<std::string> oov, unknown;
	std::vector<alignment::WordEntry> words;
	if (opts.input == Input::Phones)
		words = alignment::words_from_phones(to_std(text), *m_mapper, unknown, labels);
	else
		words = alignment::words_from_text(to_std(text), dictionary(), &m_user_dictionary, *m_mapper, oov, &unknown,
		                                   m_fallback ? &m_pronouncer : nullptr);

	if (err)
	{
		err->clear();
		if (!oov.empty())
			*err = String("Unknown words: ") + join(oov);
		if (!unknown.empty())
		{
			if (!err->empty()) err->append("; ");
			err->append(String("unknown phone symbols: ") + join(unknown));
		}
	}
	return words;
}

ForcedAligner::Missing ForcedAligner::find_missing(const std::vector<String> &texts) const
{
	Missing missing;
	if (!m_mapper)
		return missing;
	std::vector<std::string> oov, unknown;
	// When espeak-ng pronounces missing words, only those it cannot pronounce are listed. Otherwise, words missing
	// from the dictionaries are listed, with espeak-ng's suggestions if there is a language.
	// Suggestions are espeak-ng's pronunciation of the word in the first text where it is missing.
	const bool fallback = m_fallback;
	std::vector<std::string> suggestions;
	for (auto &text : texts)
	{
		if (m_input == Input::Phones)
		{
			alignment::words_from_phones(to_std(text), *m_mapper, unknown);
			continue;
		}
		const size_t known = oov.size();
		alignment::words_from_text(to_std(text), dictionary(), &m_user_dictionary, *m_mapper, oov, &unknown,
		                           fallback ? &m_pronouncer : nullptr);
		if (oov.size() == known)
			continue;
		suggestions.resize(oov.size());
		if (fallback || m_language.empty())
			continue;
		auto tokens = alignment::PronunciationDictionary::words(to_std(text));
		auto pron = pronounce(tokens);
		for (size_t k = known; k < oov.size(); k++)
			for (size_t t = 0; t < tokens.size(); t++)
				if (alignment::PronunciationDictionary::key(tokens[t]) == oov[k] && !pron[t].empty())
				{
					suggestions[k] = pron[t][0];
					break;
				}
	}
	suggestions.resize(oov.size());
	for (size_t k = 0; k < oov.size(); k++)
	{
		missing.words.emplace_back(oov[k]);
		missing.suggestions.emplace_back(suggestions[k]);
	}
	std::vector<std::string> seen;
	for (auto &s : unknown)
	{
		if (std::find(seen.begin(), seen.end(), s) != seen.end()) continue;
		seen.push_back(s);
		missing.symbols.emplace_back(s);
	}
	return missing;
}

bool ForcedAligner::add_pronunciation(const String &word, const String &pronunciation, bool save,
                                      std::vector<String> *unknown)
{
	if (!m_mapper)
		throw error("The acoustic model is not loaded");
	std::vector<alignment::Pronunciation> variants;
	std::vector<std::string> bad;
	if (!m_mapper->parse(to_std(pronunciation), variants, &bad) || variants.empty() || variants[0].empty())
	{
		if (unknown) for (auto &b : bad) unknown->emplace_back(b);
		return false;
	}
	// Stored as in an MFA dictionary: one line per variant, phones separated by spaces (dictionary entries are read
	// that way, so that "pəti" typed here stays four phones when the file is read again).
	std::vector<std::string> lines;
	for (auto &v : variants)
	{
		std::string pron;
		for (auto &p : v) { if (!pron.empty()) pron += ' '; pron += p.label; }
		if (std::find(lines.begin(), lines.end(), pron) == lines.end()) lines.push_back(pron);
	}
	for (auto &pron : lines)
		m_user_dictionary.add(to_std(word), pron);

	if (save && !m_user_dictionary_path.empty())
	{
		auto path = to_path(m_user_dictionary_path);
		std::error_code ec;
		if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
		std::ofstream out(path, std::ios::binary | std::ios::app);
		if (!out)
			throw error("Cannot write to the user dictionary '%'", m_user_dictionary_path);
		for (auto &pron : lines)
			out << alignment::PronunciationDictionary::format_line(to_std(word), pron) << '\n';
	}
	return true;
}

std::vector<String> ForcedAligner::inventory() const
{
	std::vector<String> out;
	if (!m_model) return out;
	for (auto &t : m_model->vocabulary())
		if (!t.empty() && !(t.front() == '<' && t.back() == '>')) out.emplace_back(t);
	return out;
}

alignment::Result ForcedAligner::align_chunk(std::span<const float> samples, const String &text, const Options &opts,
                                             const std::function<bool()> &cancelled,
                                             const std::vector<std::string> *labels,
                                             std::vector<std::pair<int, int>> *sources)
{
	String err;
	auto words = words_for(text, opts, &err, labels);
	if (words.empty())
		throw std::runtime_error(err.empty() ? std::string("nothing to align") : to_std(err));

	int frames = 0;
	auto logp = m_model->log_posteriors(samples, &frames, cancelled);
	if (frames <= 0)
		throw std::runtime_error("the stretch of speech is too short");

	auto lattice = alignment::Lattice::from_words(words, opts.pauses, opts.pauses);
	if (sources)
		*sources = lattice.word_sources();
	alignment::Posteriors post{ logp.data(), frames, int(m_model->vocabulary().size()) };
	return alignment::align(post, samples, lattice, m_model->blank(), opts.params);
}

// Append [start, end] to an interval layer that tiles the sound, filling any gap before it with `fill`.
static void append_tiled(Layer &layer, double &previous_end, double start, double end, const String &text,
                         const String &fill)
{
	if (start < previous_end) start = previous_end;
	if (end <= start) return;
	if (start > previous_end)
		layer.add_interval(previous_end, start, fill);
	layer.add_interval(start, end, text);
	previous_end = end;
}

std::vector<Layer> ForcedAligner::Result::layers(bool review_layer) const
{
	std::vector<Layer> out = { words };
	out.insert(out.end(), tags.begin(), tags.end());
	out.push_back(phones);
	if (review_layer) out.push_back(review);
	return out;
}

// Items (separated by spaces) of the events of `layer` whose midpoint lies in [start, end], in order.
static std::vector<String> items_within(const Layer &layer, double start, double end)
{
	std::vector<String> out;
	const double eps = 1e-4;
	for (auto &e : layer.events)
	{
		double mid = (e.start + e.end) / 2;
		if (mid < start - eps || mid > end + eps) continue;
		std::string text = to_std(e.text);
		size_t pos = 0;
		while (pos < text.size())
		{
			size_t a = text.find_first_not_of(" \t\r\n", pos);
			if (a == std::string::npos) break;
			size_t b = text.find_first_of(" \t\r\n", a);
			if (b == std::string::npos) b = text.size();
			out.push_back(String(text.substr(a, b - a)));
			pos = b;
		}
	}
	return out;
}

ForcedAligner::Result ForcedAligner::align(Sound &sound, const Layer &source, const Options &opts,
                                           ProgressCallback progress, const Layer *word_labels,
                                           const std::vector<const Layer *> &tags)
{
	if (opts.input != Input::Phones || (word_labels && word_labels->has_instants))
		word_labels = nullptr;
	if (source.has_instants)
		throw error("Forced alignment needs an interval layer with transcriptions");

	prepare(opts);
	auto t0 = std::chrono::steady_clock::now();

	if (progress && !progress(0, "Preparing the sound..."))
		throw error("Alignment canceled");
	auto samples = Transcriber::prepare_samples(sound);
	const double duration = sound.duration();
	const double sr = alignment::sample_rate;

	// Pauses are found relative to the noise floor and speech level of the whole recording, which are more reliable
	// than those of a single interval (which may contain no pause at all).
	Options chunk_opts = opts;
	if (opts.pauses && !samples.empty())
	{
		auto [floor_db, speech_db] = alignment::recording_levels(std::span<const float>(samples.data(), size_t(samples.size())));
		chunk_opts.params.noise_floor_db = floor_db;
		chunk_opts.params.speech_level_db = speech_db;
	}

	Result result;
	result.words = Layer(opts.word_layer, false);
	result.phones = Layer(opts.phone_layer, false);
	result.review = Layer(opts.review_layer, true);
	double words_end = 0, phones_end = 0;
	std::vector<const Layer *> tag_sources;
	for (auto *t : tags)
	{
		if (!t || t->has_instants) continue;
		tag_sources.push_back(t);
		result.tags.emplace_back(opts.word_layer + String("-") + t->label, false);
	}
	std::vector<double> tags_end(tag_sources.size(), 0.0);

	// Total duration to process, for progress.
	double todo = 0, done = 0;
	for (auto &ev : source.events)
	{
		String t = ev.text; t.trim();
		if (!t.empty()) todo += ev.duration();
	}

	std::atomic<bool> cancel{ false };
	std::function<bool()> cancelled = [&]() { return cancel.load(); };

	for (auto &ev : source.events)
	{
		String text = ev.text;
		text.trim();
		if (text.empty() || ev.end <= ev.start)
			continue;

		if (progress)
		{
			int pct = todo > 0 ? int(100.0 * done / todo) : 0;
			if (!progress(std::min(pct, 99), "Aligning..."))
				cancel = true;
		}
		if (cancel)
			throw error("Alignment canceled");
		done += ev.duration();

		const intptr_t i0 = std::clamp(intptr_t(std::llround(ev.start * sr)), intptr_t(0), intptr_t(samples.size()));
		const intptr_t i1 = std::clamp(intptr_t(std::llround(ev.end * sr)), i0, intptr_t(samples.size()));
		const double offset = double(i0) / sr;
		std::span<const float> chunk(samples.data() + i0, size_t(i1 - i0));

		// Orthographic words of the intervals of the label layer whose midpoint is in this interval.
		std::vector<std::string> labels;
		bool labelled = false;
		if (word_labels)
		{
			const double eps = 1e-4;
			for (auto &w : word_labels->events)
			{
				double mid = (w.start + w.end) / 2;
				if (mid < ev.start - eps || mid > ev.end + eps) continue;
				for (auto &x : alignment::PronunciationDictionary::words(to_std(w.text))) labels.push_back(x);
			}
			labelled = labels.size() == alignment::phonemic_words(to_std(text)).size();
		}

		alignment::Result r;
		std::vector<std::pair<int, int>> sources;   // words of the text each word of the lattice comes from
		try
		{
			r = align_chunk(chunk, text, chunk_opts, cancelled, labelled ? &labels : nullptr, &sources);
		}
		catch (std::exception &e)
		{
			if (cancel)
				throw error("Alignment canceled");
			if (!opts.skip_unknown)
				throw error("Cannot align the interval [%, %] (%): %", ev.start, ev.end, text, e.what());
			result.problems.push_back({ ev.start, ev.end, text, String(e.what()) });
			continue;
		}

		result.audio_seconds += double(chunk.size()) / sr;
		result.aligned++;
		if (labelled)
			result.labelled++;
		else if (word_labels)
			result.label_mismatches.push_back({ ev.start, ev.end, text,
				String::format("%d orthographic word(s) for %d IPA word(s)", int(labels.size()),
				               int(alignment::phonemic_words(to_std(text)).size())) });

		for (auto &seg : r.segments)
		{
			const double a = offset + seg.start, b = offset + seg.end;
			append_tiled(result.phones, phones_end, a, b, seg.pause ? opts.pause_label : String(seg.label),
			             opts.pause_label);
			if (!seg.pause && opts.mark_low_confidence && seg.confidence < opts.confidence_threshold)
			{
				char buf[32];
				std::snprintf(buf, sizeof buf, " (%.2g)", seg.confidence);
				result.review.add_instant((a + b) / 2, String(seg.label) + String(buf));
				result.low_confidence++;
			}
		}
		for (auto &w : r.words)
			append_tiled(result.words, words_end, offset + w.start, offset + w.end, String(w.label), opts.pause_label);

		// Tags of the words, from layers with one item per word of the transcription. An aligned word comes from a word
		// of the text, or from part of one when the dictionary splits it (j'ai -> j' ai): the parts get the parts of
		// the word's item if it has as many (PRON+AUX -> PRON, AUX), otherwise the whole item. A multi-word expression
		// aligned as one word (parce_que) gets the items of its words joined with "+".
		const size_t text_words = opts.input == Input::Phones ? alignment::phonemic_words(to_std(text)).size()
		                                                      : alignment::PronunciationDictionary::words(to_std(text)).size();
		std::vector<int> word_source(r.words.size(), -1), word_span(r.words.size(), 1);
		std::vector<int> part_count(text_words, 0), part_index(r.words.size(), 0);
		bool mapped = true;
		for (size_t i = 0; i < r.words.size(); i++)
		{
			const int e = r.words[i].word;
			const auto [src, span] = (e >= 0 && size_t(e) < sources.size()) ? sources[size_t(e)] : std::pair(-1, 1);
			if (src < 0 || span < 1 || size_t(src + span) > text_words) { mapped = false; break; }
			word_source[i] = src;
			word_span[i] = span;
			if (span == 1) part_index[i] = part_count[size_t(src)]++;
		}
		bool all_tagged = !tag_sources.empty();
		for (size_t k = 0; k < tag_sources.size(); k++)
		{
			auto items = items_within(*tag_sources[k], ev.start, ev.end);
			const bool match = mapped && items.size() == text_words;
			if (!match && all_tagged)
				result.tag_mismatches.push_back({ ev.start, ev.end, text,
					String::format("%d item(s) in layer \"%s\" for %d word(s)", int(items.size()),
					               tag_sources[k]->label.data(), int(text_words)) });
			all_tagged = all_tagged && match;
			for (size_t i = 0; i < r.words.size(); i++)
			{
				String label;
				if (match && word_span[i] > 1)
				{
					for (int j = 0; j < word_span[i]; j++)
					{
						if (j > 0) label.append("+");
						label.append(items[size_t(word_source[i] + j)]);
					}
				}
				else if (match)
				{
					label = items[size_t(word_source[i])];
					const int parts = part_count[size_t(word_source[i])];
					if (parts > 1)
					{
						auto pieces = label.split("+");
						if (intptr_t(pieces.size()) == intptr_t(parts)) label = pieces[part_index[i]];
					}
				}
				auto &w = r.words[i];
				append_tiled(result.tags[k], tags_end[k], offset + w.start, offset + w.end, label, opts.pause_label);
			}
		}
		if (all_tagged) result.tagged++;
	}

	if (words_end < duration) result.words.add_interval(words_end, duration, opts.pause_label);
	for (size_t k = 0; k < result.tags.size(); k++)
		if (tags_end[k] < duration) result.tags[k].add_interval(tags_end[k], duration, opts.pause_label);
	if (phones_end < duration) result.phones.add_interval(phones_end, duration, opts.pause_label);

	result.compute_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	if (progress) progress(100, "Done");
	return result;
}

ForcedAligner::Options ForcedAligner::saved_options()
{
	Options o;
	// Saved by AlignDialog (phon/gui/align_dialog.cpp).
	const String category("align");
	// An empty text stands for the default value.
	auto text = [&](const char *name, const String &fallback) {
		auto v = Settings::value_or(category, String(name), String());
		return v.empty() ? fallback : v;
	};
	auto flag = [&](const char *name, bool fallback) { return Settings::value_or(category, String(name), fallback); };
	o.model_path = text("model_path", o.model_path);
	auto input = text("input", String("dictionary"));
	o.input = input == "phones" ? Input::Phones : input == "espeak" ? Input::Espeak : Input::Dictionary;
	o.dictionary_path = text("dictionary", o.dictionary_path);
	// With a dictionary, the language is used only if missing words are suggested or pronounced by espeak-ng
	// ("missing_words": "type", the default, "suggest" or "espeak"). Scripts cannot ask for pronunciations, so for them
	// "suggest" amounts to "type".
	auto missing = text("missing_words", String("type"));
	if (o.input == Input::Espeak || (o.input == Input::Dictionary && missing != "type"))
		o.language = text("language", o.language);
	o.espeak_fallback = o.input == Input::Espeak || missing == "espeak";
	o.word_labels = text("word_labels", o.word_labels);
	if (flag("tags", false))
		for (auto &name : text("tag_layers", String()).split(" "))
			if (!name.empty()) o.tag_layers.push_back(name);
	o.user_dictionary_path = text("user_dictionary", o.user_dictionary_path);
	o.phone_map_path = text("phone_map", o.phone_map_path);
	o.word_layer = text("word_layer", o.word_layer);
	o.phone_layer = text("phone_layer", o.phone_layer);
	o.review_layer = text("review_layer", o.review_layer);
	o.pauses = flag("pauses", o.pauses);
	o.params.refine = flag("refine", o.params.refine);
	o.mark_low_confidence = flag("review", o.mark_low_confidence);
	o.confidence_threshold = Settings::value_or(category, String("threshold"), double(o.confidence_threshold));
	return o;
}

void ForcedAligner::initialize(Runtime &rt)
{
	using namespace bindings;

	// Layer whose words label the word layer, as given in the options: an index (> 0) or a name (in Options).
	// tags_given: the tag layers were named in the options (rather than taken from the dialog's settings).
	// dictionary_given: likewise.
	struct Labels { intptr_t index = 0; bool given = false; bool tags_given = false; bool dictionary_given = false; };

	// The dictionary saved by the dialogs is used unless the options name one. add_pronunciation() does not need it.
	auto check_saved = [&rt](Isolate &iso, const Options &o, const Labels &labels) {
		if (o.input == Input::Dictionary && !labels.dictionary_given)
			guarded(iso, [&] { check_saved_dictionary(rt, o.dictionary_path); return 0; });
	};

	auto parse = [&rt](Isolate &iso, const Table &tab, Labels &labels) -> Options {
		Options o = saved_options();
		bool input_given = false, language_given = false, phone_map_given = false;
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key;
			try { key = k.to<String>(); }
			catch (std::exception &) { iso.raise(String("[Type error] align options: keys must be strings"), 0); }
			Variant v = tab.get(k);
			if      (key == "model")           o.model_path = v.to<String>();
			else if (key == "dictionary")      { o.dictionary_path = guarded(iso, [&] { return find_dictionary(rt, v.to<String>()); }); o.input = Input::Dictionary; input_given = true; labels.dictionary_given = true; }
			else if (key == "phone_map")       { o.phone_map_path = v.to<String>(); phone_map_given = true; }
			else if (key == "user_dictionary") o.user_dictionary_path = v.to<String>();
			else if (key == "language")        { o.language = v.to<String>(); o.espeak_fallback = true; language_given = true; }
			else if (key == "input")
			{
				auto in = v.to<String>();
				input_given = true;
				if (in == "phones") o.input = Input::Phones;
				else if (in == "dictionary") o.input = Input::Dictionary;
				else if (in == "espeak") o.input = Input::Espeak;
				else iso.raise(String("[Value error] align options: \"input\" must be \"phones\", \"dictionary\" or \"espeak\""), 0);
			}
			else if (key == "words")           o.word_layer = v.to<String>();
			else if (key == "phones")          o.phone_layer = v.to<String>();
			else if (key == "check")           { o.review_layer = v.to<String>(); o.mark_low_confidence = !o.review_layer.empty(); }
			else if (key == "threshold")       o.confidence_threshold = v.to<double>();
			else if (key == "pauses")          o.pauses = v.to<bool>();
			else if (key == "refine")          o.params.refine = v.to<bool>();
			else if (key == "pause_label")     o.pause_label = v.to<String>();
			else if (key == "threads")         o.threads = int(v.to<double>());
			else if (key == "tags")
			{
				// A list of layer names, or one string with names separated by spaces.
				labels.tags_given = true;
				o.tag_layers.clear();
				auto add = [&](const String &names) {
					for (auto n : names.split(" ")) { n.trim(); if (!n.empty()) o.tag_layers.push_back(n); }
				};
				try { add(v.to<String>()); }
				catch (std::exception &)
				{
					List list;
					try { list = v.to<List>(); }
					catch (std::exception &) { iso.raise(String("[Type error] align options: \"tags\" must be a string or a list of layer names"), 0); }
					for (intptr_t i = 1; i <= list.size(); i++) add(list.get(i).to<String>());
				}
			}
			else if (key == "word_labels")
			{
				labels.given = true;
				try { o.word_labels = v.to<String>(); }
				catch (std::exception &) { labels.index = intptr_t(v.to<double>()); o.word_labels.clear(); }
			}
			else
				iso.raise(String::format("[Value error] align options: unknown key \"%s\". Supported keys: \"model\", "
				    "\"input\", \"dictionary\", \"phone_map\", \"user_dictionary\", \"language\", \"word_labels\", \"words\", "
				    "\"phones\", \"check\", \"threshold\", \"pauses\", \"refine\", \"pause_label\", \"threads\", \"tags\".",
				    key.data()), 0);
		}
		// A language with neither a dictionary nor an input mode: orthographic text pronounced by espeak-ng alone.
		if (language_given && !input_given && !o.language.empty())
			o.input = Input::Espeak;
		// A dictionary named in the options comes with its own phone map, if it has one, rather than the dialog's.
		if (labels.dictionary_given && !phone_map_given)
			o.phone_map_path = default_phone_map(o.dictionary_path);
		return o;
	};

	auto run = [check_saved](Isolate &iso, Annotation &annot, const Variant &layer, const Options &opts, const Labels &labels) -> Table {
		check_saved(iso, opts, labels);
		return guarded(iso, [&]() -> Table {
			annot.open();
			intptr_t index = script_layer_index(iso, annot, layer); // by number or label
			if (!annot.has_sound())
				throw error("The annotation is not bound to a sound file");

			// Orthographic layer for the word labels (phonemic input only). A name saved by the dialog that this
			// annotation lacks is ignored; one given in the options must exist.
			const Layer *word_labels = nullptr;
			if (opts.input == Input::Phones)
			{
				if (labels.index != 0)
				{
					intptr_t i;
					try { i = index_from_script(labels.index, annot.layer_count()); }
					catch (...) {
						throw error("align: layer % (\"word_labels\") does not exist (the annotation has % layers)",
						            labels.index, annot.layer_count());
					}
					word_labels = &annot.layers()[i];
				}
				else if (!opts.word_labels.empty())
				{
					for (intptr_t i = 0; i < annot.layer_count() && !word_labels; i++)
						if (!annot.layer_has_instants(i) && annot.get_layer_label(i) == opts.word_labels)
							word_labels = &annot.layers()[i];
					if (!word_labels && labels.given)
						throw error("No interval layer named \"%\" (word_labels)", opts.word_labels);
				}
				if (word_labels && word_labels->has_instants)
					throw error("The word_labels layer must be an interval layer");
			}

			// Layers with one item per word, whose items are copied onto the aligned words. A name saved by the dialog
			// that this annotation lacks is ignored; one given in the options must exist.
			std::vector<const Layer *> tags;
			for (auto &name : opts.tag_layers)
			{
				const Layer *found = nullptr;
				for (intptr_t i = 0; i < annot.layer_count() && !found; i++)
					if (!annot.layer_has_instants(i) && annot.get_layer_label(i) == name)
						found = &annot.layers()[i];
				if (found) tags.push_back(found);
				else if (labels.tags_given) throw error("No interval layer named \"%\" (tags)", name);
			}

			ForcedAligner aligner;
			auto result = aligner.align(*annot.sound(), annot.layers()[index], opts, {}, word_labels, tags);
			if (result.aligned > 0)
				for (auto &l : result.layers(opts.mark_low_confidence))
					annot.append_layer(l);

			Table out;
			auto key = [](const char *k) { return Variant::make(String(k)); };
			out.set(key("aligned"), Variant::make(intptr_t(result.aligned)));
			out.set(key("check"), Variant::make(intptr_t(result.low_confidence)));
			List problems;
			for (auto &p : result.problems)
				problems.append(Variant::make(String::format("%.3f-%.3f: %s", p.start, p.end, p.message.data())));
			out.set(key("problems"), Variant::make(problems));
			out.set(key("labeled"), Variant::make(intptr_t(result.labelled)));
			List mismatches;
			for (auto &p : result.label_mismatches)
				mismatches.append(Variant::make(String::format("%.3f-%.3f: %s", p.start, p.end, p.message.data())));
			out.set(key("label_mismatches"), Variant::make(mismatches));
			out.set(key("tagged"), Variant::make(intptr_t(result.tagged)));
			List tag_mismatches;
			for (auto &p : result.tag_mismatches)
				tag_mismatches.append(Variant::make(String::format("%.3f-%.3f: %s", p.start, p.end, p.message.data())));
			out.set(key("tag_mismatches"), Variant::make(tag_mismatches));
			return out;
		});
	};

	// get_missing_words(annot, layer [, options]): what align() could not align in a layer with these options, as the
	// review step of the Align dialog finds it. With a dictionary, the words missing from the dictionaries (and, with
	// a language, espeak-ng's suggestion for each, rather than espeak-ng pronouncing them unchecked); with espeak-ng
	// alone, the words it cannot pronounce; with phones, only the symbols. Returns a Table: "words" (in order of
	// appearance, lowercased), "suggestions" (word -> suggested pronunciation, "" if there is none) and "symbols"
	// (phone symbols the model does not know). Loads the model.
	auto missing_words = [check_saved](Isolate &iso, Annotation &annot, const Variant &layer, Options opts, const Labels &labels) -> Table {
		check_saved(iso, opts, labels);
		annot.open();
		intptr_t index = script_layer_index(iso, annot, layer);
		return guarded(iso, [&]() -> Table {
			if (annot.layer_has_instants(index)) throw error("get_missing_words: layer % contains instants, not intervals", index + 1);
			// The dialog's "suggest" mode: words missing from the dictionaries are listed, with espeak-ng's suggestions.
			if (opts.input == Input::Dictionary) opts.espeak_fallback = false;
			ForcedAligner aligner;
			aligner.prepare(opts);
			std::vector<String> texts;
			for (auto &ev : annot.layers()[index].events)
				if (!ev.text.empty()) texts.push_back(ev.text);
			auto missing = aligner.find_missing(texts);
			auto key = [](const char *k) { return Variant::make(String(k)); };
			List words, symbols;
			Table suggestions;
			for (size_t i = 0; i < missing.words.size(); i++)
			{
				words.append(Variant::make(missing.words[i]));
				suggestions.set(Variant::make(missing.words[i]), Variant::make(i < missing.suggestions.size() ? missing.suggestions[i] : String()));
			}
			for (auto &sym : missing.symbols) symbols.append(Variant::make(sym));
			Table out;
			out.set(key("words"), Variant::make(words));
			out.set(key("suggestions"), Variant::make(suggestions));
			out.set(key("symbols"), Variant::make(symbols));
			return out;
		});
	};
	rt.add_function("get_missing_words", [missing_words](Isolate &iso, Annotation &annot, const Variant &layer) -> Table {
		return missing_words(iso, annot, layer, saved_options(), Labels{});
	});
	rt.add_function("get_missing_words", [missing_words, parse](Isolate &iso, Annotation &annot, const Variant &layer, const Table &options) -> Table {
		Labels labels;
		auto opts = parse(iso, options, labels);
		return missing_words(iso, annot, layer, opts, labels);
	});

	// add_pronunciation(word, pronunciation [, options]): a pronunciation (phones of the model, separated by spaces or
	// not; an optional phone in parentheses, "p(ə)ti", as in the dialog) appended to the user dictionary, which align() and
	// get_missing_words() read. The phones are checked against the model ("model" option, or the dialog's). The user
	// dictionary is the option "user_dictionary", or the dialog's.
	auto add = [](Isolate &iso, const String &word, const String &pronunciation, const Options &opts) {
		guarded(iso, [&] {
			String w = word, p = pronunciation;
			w.trim(); p.trim();
			if (w.empty() || w.contains(" ")) throw error("add_pronunciation: the word must be one word, not \"%\"", word);
			if (p.empty()) throw error("add_pronunciation: the pronunciation is empty");
			if (opts.user_dictionary_path.empty()) throw error("add_pronunciation: no user dictionary (option \"user_dictionary\")");
			ForcedAligner aligner;
			aligner.prepare(opts);
			std::vector<String> unknown;
			if (!aligner.add_pronunciation(w, p, true, &unknown))
			{
				String list;
				for (auto &u : unknown) { if (!list.empty()) list.append(" "); list.append(u); }
				throw error("add_pronunciation: the model does not know these phone symbols: %", list.empty() ? String("?") : list);
			}
			return 0;
		});
	};
	rt.add_function("add_pronunciation", [add](Isolate &iso, const String &word, const String &pronunciation) {
		add(iso, word, pronunciation, saved_options());
	});
	rt.add_function("add_pronunciation", [add, parse](Isolate &iso, const String &word, const String &pronunciation, const Table &options) {
		Labels labels;
		add(iso, word, pronunciation, parse(iso, options, labels));
	});

	rt.add_function("align", [run](Isolate &iso, Annotation &annot, const Variant &layer) -> Table {
		return run(iso, annot, layer, saved_options(), Labels{});
	});
	rt.add_function("align", [run, parse](Isolate &iso, Annotation &annot, const Variant &layer, const Table &options) -> Table {
		Labels labels;
		auto opts = parse(iso, options, labels);
		return run(iso, annot, layer, opts, labels);
	});
}

} // namespace phonometrica
