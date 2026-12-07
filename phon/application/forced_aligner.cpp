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
#include <phon/application/annotation.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/application/wav2vec2.hpp>

#if PHON_WITH_QT
#include <QSettings>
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
	}

	m_input = opts.input;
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

std::vector<alignment::WordEntry> ForcedAligner::words_for(const String &text, const Options &opts, String *err) const
{
	std::vector<std::string> oov, unknown;
	std::vector<alignment::WordEntry> words;
	if (opts.input == Input::Phones)
		words = alignment::words_from_phones(to_std(text), *m_mapper, unknown);
	else
		words = alignment::words_from_text(to_std(text), m_dictionary, &m_user_dictionary, *m_mapper, oov, &unknown);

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
	for (auto &text : texts)
	{
		if (m_input == Input::Phones)
			alignment::words_from_phones(to_std(text), *m_mapper, unknown);
		else
			alignment::words_from_text(to_std(text), m_dictionary, &m_user_dictionary, *m_mapper, oov, &unknown);
	}
	for (auto &w : oov) missing.words.emplace_back(w);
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
                                             const std::function<bool()> &cancelled)
{
	String err;
	auto words = words_for(text, opts, &err);
	if (words.empty())
		throw std::runtime_error(err.empty() ? std::string("nothing to align") : to_std(err));

	int frames = 0;
	auto logp = m_model->log_posteriors(samples, &frames, cancelled);
	if (frames <= 0)
		throw std::runtime_error("the stretch of speech is too short");

	auto lattice = alignment::Lattice::from_words(words, opts.pauses, opts.pauses);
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

ForcedAligner::Result ForcedAligner::align(Sound &sound, const Layer &source, const Options &opts,
                                           ProgressCallback progress)
{
	if (source.has_instants)
		throw error("Forced alignment needs an interval layer with transcriptions");

	prepare(opts);
	auto t0 = std::chrono::steady_clock::now();

	if (progress && !progress(0, "Preparing the sound..."))
		throw error("Alignment cancelled");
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
			throw error("Alignment cancelled");
		done += ev.duration();

		const intptr_t i0 = std::clamp(intptr_t(std::llround(ev.start * sr)), intptr_t(0), intptr_t(samples.size()));
		const intptr_t i1 = std::clamp(intptr_t(std::llround(ev.end * sr)), i0, intptr_t(samples.size()));
		const double offset = double(i0) / sr;
		std::span<const float> chunk(samples.data() + i0, size_t(i1 - i0));

		alignment::Result r;
		try
		{
			r = align_chunk(chunk, text, chunk_opts, cancelled);
		}
		catch (std::exception &e)
		{
			if (cancel)
				throw error("Alignment cancelled");
			if (!opts.skip_unknown)
				throw error("Cannot align the interval [%, %] (%): %", ev.start, ev.end, text, e.what());
			result.problems.push_back({ ev.start, ev.end, text, String(e.what()) });
			continue;
		}

		result.audio_seconds += double(chunk.size()) / sr;
		result.aligned++;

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
	}

	if (words_end < duration) result.words.add_interval(words_end, duration, opts.pause_label);
	if (phones_end < duration) result.phones.add_interval(phones_end, duration, opts.pause_label);

	result.compute_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
	if (progress) progress(100, "Done");
	return result;
}

ForcedAligner::Options ForcedAligner::saved_options()
{
	Options o;
#if PHON_WITH_QT
	// Keys written by AlignDialog (phon/gui/align_dialog.cpp).
	QSettings s;
	auto str = [&](const char *key, const String &fallback) {
		auto v = s.value(key).toString();
		return v.isEmpty() ? fallback : String(v.toUtf8().constData());
	};
	o.model_path = str("align/model_path", o.model_path);
	o.input = s.value("align/input", "dictionary").toString() == "phones" ? Input::Phones : Input::Dictionary;
	o.dictionary_path = str("align/dictionary", o.dictionary_path);
	o.user_dictionary_path = str("align/user_dictionary", o.user_dictionary_path);
	o.word_layer = str("align/word_layer", o.word_layer);
	o.phone_layer = str("align/phone_layer", o.phone_layer);
	o.review_layer = str("align/review_layer", o.review_layer);
	o.pauses = s.value("align/pauses", o.pauses).toBool();
	o.params.refine = s.value("align/refine", o.params.refine).toBool();
	o.mark_low_confidence = s.value("align/review", o.mark_low_confidence).toBool();
	o.confidence_threshold = s.value("align/threshold", o.confidence_threshold).toDouble();
#endif
	return o;
}

void ForcedAligner::initialize(Runtime &rt)
{
	using namespace bindings;

	auto parse = [](Isolate &iso, const Table &tab) -> Options {
		Options o = saved_options();
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key;
			try { key = k.to<String>(); }
			catch (std::exception &) { iso.raise(String("[Type error] align options: keys must be strings"), 0); }
			Variant v = tab.get(k);
			if      (key == "model")           o.model_path = v.to<String>();
			else if (key == "dictionary")      { o.dictionary_path = v.to<String>(); o.input = Input::Dictionary; }
			else if (key == "user_dictionary") o.user_dictionary_path = v.to<String>();
			else if (key == "input")
			{
				auto in = v.to<String>();
				if (in == "phones") o.input = Input::Phones;
				else if (in == "dictionary") o.input = Input::Dictionary;
				else iso.raise(String("[Value error] align options: \"input\" must be \"phones\" or \"dictionary\""), 0);
			}
			else if (key == "words")           o.word_layer = v.to<String>();
			else if (key == "phones")          o.phone_layer = v.to<String>();
			else if (key == "check")           { o.review_layer = v.to<String>(); o.mark_low_confidence = !o.review_layer.empty(); }
			else if (key == "threshold")       o.confidence_threshold = v.to<double>();
			else if (key == "pauses")          o.pauses = v.to<bool>();
			else if (key == "refine")          o.params.refine = v.to<bool>();
			else if (key == "pause_label")     o.pause_label = v.to<String>();
			else if (key == "threads")         o.threads = int(v.to<double>());
			else
				iso.raise(String::format("[Value error] align options: unknown key \"%s\". Supported keys: \"model\", "
				    "\"input\", \"dictionary\", \"user_dictionary\", \"words\", \"phones\", \"check\", "
				    "\"threshold\", \"pauses\", \"refine\", \"pause_label\", \"threads\".", key.data()), 0);
		}
		return o;
	};

	auto run = [](Isolate &iso, Annotation &annot, intptr_t layer, const Options &opts) -> Table {
		return guarded(iso, [&]() -> Table {
			annot.open();
			intptr_t index;
			try { index = index_from_script(layer, annot.layer_count()); }
			catch (...) { throw error("Couldn't find layer %", layer); }
			if (!annot.has_sound())
				throw error("The annotation is not bound to a sound file");

			ForcedAligner aligner;
			auto result = aligner.align(*annot.sound(), annot.layers()[index], opts);
			if (result.aligned > 0)
			{
				annot.append_layer(result.words);
				annot.append_layer(result.phones);
				if (opts.mark_low_confidence)
					annot.append_layer(result.review);
			}

			Table out;
			auto key = [](const char *k) { return Variant::make(String(k)); };
			out.set(key("aligned"), Variant::make(intptr_t(result.aligned)));
			out.set(key("check"), Variant::make(intptr_t(result.low_confidence)));
			List problems;
			for (auto &p : result.problems)
				problems.append(Variant::make(String::format("%.3f-%.3f: %s", p.start, p.end, p.message.data())));
			out.set(key("problems"), Variant::make(problems));
			return out;
		});
	};

	rt.add_function("align", [run](Isolate &iso, Annotation &annot, intptr_t layer) -> Table {
		return run(iso, annot, layer, saved_options());
	});
	rt.add_function("align", [run, parse](Isolate &iso, Annotation &annot, intptr_t layer, const Table &options) -> Table {
		return run(iso, annot, layer, parse(iso, options));
	});
}

} // namespace phonometrica
