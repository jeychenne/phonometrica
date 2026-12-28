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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header. tokenize(), windows(), owners(), apply_lemma_rule() and lemma_rule() mirror                    *
 * tools/train_tagger.py (lemma_rule(): class Lexicon); keep them in step.                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <stdexcept>
#include <phon/error.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/plugin_resources.hpp>
#include <phon/application/bindings.hpp>
#include <phon/application/pronunciation.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/tagger.hpp>
#include <phon/application/text_encoder.hpp>

namespace phonometrica {

static std::string to_std(const String &s) { return std::string(s.data(), size_t(s.size())); }

namespace {

std::u32string decode(const std::string &s)
{
	std::u32string v;
	for (size_t i = 0; i < s.size();)
	{
		auto c = static_cast<unsigned char>(s[i]);
		int n = (c < 0x80) ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
		if (i + size_t(n) > s.size()) n = 1;
		char32_t cp = (n == 1) ? c : (n == 2) ? (c & 0x1F) : (n == 3) ? (c & 0x0F) : (c & 0x07);
		for (int k = 1; k < n; k++) cp = (cp << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3F);
		i += size_t(n);
		v.push_back(cp);
	}
	return v;
}

std::string encode(const std::u32string &v, size_t from = 0, size_t to = std::u32string::npos)
{
	std::string out;
	to = std::min(to, v.size());
	for (size_t i = from; i < to; i++)
	{
		char32_t cp = v[i];
		if (cp < 0x80) out += char(cp);
		else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
		else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
		else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
	}
	return out;
}

void tokenize_into(const std::u32string &word, const Tagger::Rules &rules, std::vector<std::string> &out)
{
	// utf8_lower() maps code points one to one, so the lower-case form has the same indices as the word.
	const auto lw = decode(alignment::utf8_lower(encode(word)));
	if (auto it = rules.exceptions.find(encode(lw)); it != rules.exceptions.end())
	{
		size_t i = 0;
		for (auto &part : it->second)
		{
			auto n = decode(part).size();
			out.push_back(encode(word, i, i + n));
			i += n;
		}
		if (i < word.size()) out.back() += encode(word, i);   // only if the exception does not spell the word
		return;
	}
	const size_t n = word.size();
	if (auto i = word.find(U'\''); i != std::u32string::npos && i > 0 && i + 1 < n &&
	    rules.elisions.count(encode(lw, 0, i + 1)))
	{
		out.push_back(encode(word, 0, i + 1));
		tokenize_into(word.substr(i + 1), rules, out);
		return;
	}
	for (size_t h = 1; h + 1 < n; h++)
	{
		if (word[h] == U'-' && rules.enclitics.count(encode(lw, h)))
		{
			tokenize_into(word.substr(0, h), rules, out);
			out.push_back(encode(word, h));
			return;
		}
	}
	size_t start = 0;
	if (rules.split_hyphens && std::none_of(word.begin(), word.end(), [](char32_t c) { return c >= U'0' && c <= U'9'; }))
	{
		for (size_t h = 1; h + 1 < n; h++)
		{
			if (word[h] == U'-' && word[h - 1] != U'-' && !rules.prefixes.count(encode(lw, start, h + 1)))
			{
				out.push_back(encode(word, start, h + 1));
				start = h + 1;
			}
		}
	}
	out.push_back(encode(word, start));
}

size_t argmax(const std::vector<float> &w, const std::vector<float> &b, const float *x, int dim, float *scores)
{
	const size_t rows = b.size();
	size_t best = 0;
	float best_score = 0;
	for (size_t r = 0; r < rows; r++)
	{
		const float *row = w.data() + r * size_t(dim);
		double s = b[r];
		for (int k = 0; k < dim; k++) s += double(row[k]) * double(x[k]);
		if (scores) scores[r] = float(s);
		if (r == 0 || float(s) > best_score) { best = r; best_score = float(s); }
	}
	return best;
}

} // namespace


Tagger::Tagger() = default;
Tagger::~Tagger() = default;

bool Tagger::available() { return TextEncoder::available(); }

std::vector<std::string> Tagger::tokenize(const std::string &word, const Rules &rules)
{
	std::vector<std::string> out;
	auto w = decode(word);
	if (!w.empty()) tokenize_into(w, rules, out);
	return out;
}

std::vector<std::string> Tagger::tokenize(const std::string &word) const
{
	return tokenize(word, m_rules);
}

std::string Tagger::apply_lemma_rule(const std::string &rule, const std::string &form)
{
	auto colon = rule.find(':');
	if (rule.size() < 3 || colon == std::string::npos || (rule[0] != 'L' && rule[0] != 'K'))
		return form;
	size_t k = 0;
	try { k = size_t(std::stoul(rule.substr(1, colon - 1))); }
	catch (...) { return form; }
	auto f = decode(rule[0] == 'L' ? alignment::utf8_lower(form) : form);
	f.resize(k <= f.size() ? f.size() - k : 0);
	return encode(f) + rule.substr(colon + 1);
}

Tagger::Lexicon Tagger::parse_lexicon(const std::vector<std::string> &lines, const std::vector<std::string> &rules)
{
	std::unordered_map<std::string, int> index;
	for (size_t i = 0; i < rules.size(); i++) index.emplace(rules[i], int(i));
	Lexicon lexicon;
	for (auto &line : lines)
	{
		std::vector<std::string> fields;
		size_t pos = 0;
		while (true)
		{
			auto tab = line.find('\t', pos);
			fields.push_back(line.substr(pos, tab == std::string::npos ? std::string::npos : tab - pos));
			if (tab == std::string::npos) break;
			pos = tab + 1;
		}
		if (fields.size() < 4 || fields.size() % 2 != 0 || fields[0].empty() || fields[1].empty())
			continue;
		std::vector<LexiconRule> entry;
		for (size_t i = 2; i + 1 < fields.size(); i += 2)
		{
			LexiconRule r;
			r.rule = fields[i];
			try { r.count = std::stoi(fields[i + 1]); }
			catch (...) { entry.clear(); break; }
			auto it = index.find(r.rule);
			r.index = it == index.end() ? -1 : it->second;
			entry.push_back(std::move(r));
		}
		if (entry.empty()) continue;
		std::stable_sort(entry.begin(), entry.end(), [](const LexiconRule &a, const LexiconRule &b) { return a.count > b.count; });
		lexicon[fields[0] + '\t' + fields[1]] = std::move(entry);
	}
	return lexicon;
}

std::string Tagger::lemma_rule(const std::string &token, const std::string &upos, const std::string &predicted,
                               const std::function<float(int)> &score) const
{
	if (m_lexicon.empty() && m_fallback.empty())
		return predicted;
	auto key = alignment::utf8_lower(token) + '\t' + upos;
	auto it = m_lexicon.find(key);
	if (it == m_lexicon.end())
	{
		it = m_fallback.find(key);
		if (it == m_fallback.end())
			return predicted;
	}
	auto &rules = it->second;
	const LexiconRule *best = &rules.front();
	if (score)
	{
		bool scored = false;
		float best_score = 0;
		for (auto &r : rules)
		{
			if (r.count < rules.front().count) break;
			if (r.index < 0) continue;
			float s = score(r.index);
			if (!scored || s > best_score) { best = &r; best_score = s; scored = true; }
		}
	}
	return best->rule;
}

std::string Tagger::join(const std::vector<std::string> &parts)
{
	std::string out;
	for (size_t i = 0; i < parts.size(); i++)
	{
		if (i > 0) out += '+';
		out += parts[i];
	}
	return out;
}

std::vector<Tagger::Window> Tagger::windows(const std::vector<int> &subwords, int length, int stride, int max_subwords)
{
	std::vector<Window> out;
	const size_t n = subwords.size();
	std::function<void(size_t, size_t)> add = [&](size_t a, size_t b) {
		long total = 2;
		for (size_t i = a; i < b; i++) total += subwords[i];
		if (b - a > 1 && total > max_subwords)
		{
			size_t m = (a + b) / 2;
			add(a, m);
			add(m, b);
		}
		else
			out.push_back({ a, b });
	};
	length = std::max(1, length);
	stride = std::max(1, std::min(stride, length));
	for (size_t start = 0; start < n; start += size_t(stride))
	{
		size_t b = std::min(n, start + size_t(length));
		add(start, b);
		if (b == n) break;
	}
	return out;
}

std::vector<size_t> Tagger::owners(size_t n, const std::vector<Window> &windows)
{
	std::vector<size_t> owner(n, 0);
	std::vector<long> best(n, -1);
	for (size_t w = 0; w < windows.size(); w++)
	{
		auto [a, b] = windows[w];
		for (size_t i = a; i < b && i < n; i++)
		{
			long d = long(std::min(i - a, b - 1 - i));
			if (d > best[i]) { best[i] = d; owner[i] = w; }
		}
	}
	return owner;
}

void Tagger::prepare(const Options &opts)
{
	if (m_labeler)
		return;
	if (opts.model_path.empty())
		throw error("No model was provided for part-of-speech tagging");
	if (m_encoder && m_model_path == opts.model_path)
		return;

	m_encoder.reset();
	std::unique_ptr<TextEncoder> enc;
	try
	{
		enc = std::make_unique<TextEncoder>(to_std(opts.model_path));
		if (enc->string("general.architecture") != "tagger")
			throw std::runtime_error("this file is not a part-of-speech tagging model");

		m_upos = enc->strings("tagger.upos");
		m_feats = enc->strings("tagger.feats");
		m_lemma_rules = enc->strings("tagger.lemma_rules");
		m_lexicon = parse_lexicon(enc->strings("tagger.lexicon"), m_lemma_rules);
		m_fallback = parse_lexicon(enc->strings("tagger.lexicon.fallback"), m_lemma_rules);
		int rows = 0, cols = 0;
		auto load = [&](const char *name, std::vector<float> &w, std::vector<float> &b, size_t n) {
			w = enc->matrix(std::string("head.") + name + ".weight", &rows, &cols);
			if (size_t(rows) != n || cols != enc->hidden_size())
				throw std::runtime_error(std::string("the output layer '") + name + "' does not match its labels");
			b = enc->matrix(std::string("head.") + name + ".bias", &rows, &cols);
			if (size_t(rows) * size_t(cols) != n)
				throw std::runtime_error(std::string("the output layer '") + name + "' does not match its labels");
		};
		load("upos", m_upos_w, m_upos_b, m_upos.size());
		load("feats", m_feats_w, m_feats_b, m_feats.size());
		load("lemma", m_lemma_w, m_lemma_b, m_lemma_rules.size());
		if (m_upos.empty() || m_feats.empty() || m_lemma_rules.empty())
			throw std::runtime_error("the model has no labels");

		m_window_length = int(enc->integer("tagger.window_length", 96));
		m_window_stride = int(enc->integer("tagger.window_stride", 64));
		m_max_subwords = int(std::min<int64_t>(enc->integer("tagger.max_subwords", 256), enc->max_positions()));

		Rules rules;
		for (auto &s : enc->strings("tagger.tokenizer.elisions")) rules.elisions.insert(s);
		for (auto &s : enc->strings("tagger.tokenizer.enclitics")) rules.enclitics.insert(s);
		for (auto &line : enc->strings("tagger.tokenizer.exceptions"))
		{
			auto tab = line.find('\t');
			if (tab == std::string::npos) continue;
			std::vector<std::string> parts;
			size_t pos = tab + 1;
			while (pos <= line.size())
			{
				auto sp = line.find(' ', pos);
				if (sp == std::string::npos) sp = line.size();
				if (sp > pos) parts.push_back(line.substr(pos, sp - pos));
				pos = sp + 1;
			}
			rules.exceptions[line.substr(0, tab)] = std::move(parts);
		}
		rules.split_hyphens = enc->integer("tagger.tokenizer.split_hyphens", 0) != 0;
		for (auto &s : enc->strings("tagger.tokenizer.prefixes")) rules.prefixes.insert(s);
		m_rules = std::move(rules);
	}
	catch (std::exception &e)
	{
		throw error("Cannot load the tagging model: %", e.what());
	}
	m_encoder = std::move(enc);
	m_model_path = opts.model_path;
}

std::vector<Tagger::Labels> Tagger::label(const std::vector<std::string> &tokens, const std::function<void(int)> &progress,
                                          const std::function<bool()> &cancelled,
                                          std::vector<std::vector<float>> *logits)
{
	if (m_labeler)
		return m_labeler(tokens);
	if (!m_encoder)
		throw error("No tagging model is loaded");

	std::vector<Labels> out(tokens.size());
	if (logits) logits->assign(tokens.size(), {});
	if (tokens.empty()) return out;

	std::unordered_map<std::string, std::vector<int>> cache;
	std::vector<const std::vector<int> *> subwords(tokens.size());
	std::vector<int> counts(tokens.size());
	const size_t max_token = size_t(std::max(1, m_max_subwords - 2));
	for (size_t i = 0; i < tokens.size(); i++)
	{
		auto it = cache.find(tokens[i]);
		if (it == cache.end())
		{
			// A token without subwords (only spaces or removed characters) is read as the unknown token, as in
			// training (SubwordCache in tools/train_tagger.py).
			auto ids = m_encoder->subwords(tokens[i]);
			if (ids.empty()) ids.push_back(m_encoder->unknown_id());
			if (ids.size() > max_token) ids.resize(max_token);
			it = cache.emplace(tokens[i], std::move(ids)).first;
		}
		subwords[i] = &it->second;
		counts[i] = int(it->second.size());
	}

	auto wins = windows(counts, m_window_length, m_window_stride, m_max_subwords);
	auto owner = owners(tokens.size(), wins);
	const int dim = m_encoder->hidden_size();
	std::vector<float> scores(m_upos.size() + m_feats.size() + m_lemma_rules.size());
	for (size_t w = 0; w < wins.size(); w++)
	{
		if (cancelled && cancelled())
			throw error("canceled");
		auto [a, b] = wins[w];
		std::vector<std::vector<int>> input;
		for (size_t i = a; i < b; i++) input.push_back(*subwords[i]);
		auto hidden = m_encoder->encode(input, cancelled);
		for (size_t i = a; i < b; i++)
		{
			if (owner[i] != w) continue;
			const float *x = hidden.data() + (i - a) * size_t(dim);
			float *s = logits ? scores.data() : nullptr;
			auto u = argmax(m_upos_w, m_upos_b, x, dim, s);
			auto f = argmax(m_feats_w, m_feats_b, x, dim, s ? s + m_upos.size() : nullptr);
			auto l = argmax(m_lemma_w, m_lemma_b, x, dim, s ? s + m_upos.size() + m_feats.size() : nullptr);
			out[i].upos = m_upos[u];
			out[i].feats = m_feats[f];
			auto score = [&](int r) {
				const float *row = m_lemma_w.data() + size_t(r) * size_t(dim);
				double v = m_lemma_b[size_t(r)];
				for (int k = 0; k < dim; k++) v += double(row[k]) * double(x[k]);
				return float(v);
			};
			out[i].lemma = apply_lemma_rule(lemma_rule(tokens[i], out[i].upos, m_lemma_rules[l], score), tokens[i]);
			if (logits) (*logits)[i] = scores;
		}
		if (progress) progress(int(100 * (w + 1) / wins.size()));
	}
	return out;
}

Tagger::Result Tagger::tag(const Layer &source, const Options &opts, const std::function<void(int)> &progress,
                           const std::function<bool()> &cancelled)
{
	if (source.has_instants)
		throw error("Part-of-speech tagging needs an interval layer with transcriptions, not an instant layer");
	if (!opts.pos && !opts.lemma && !opts.features)
		throw error("Nothing to do: choose at least one of part of speech, lemma and morphological features");
	prepare(opts);

	// The words of all the events form one stream, in time order (events are sorted by start time).
	struct WordSpan { size_t first, last; };                 // tokens [first, last)
	std::vector<std::vector<WordSpan>> event_words(size_t(source.events.size()));
	std::vector<std::string> tokens;
	int nwords = 0;
	for (intptr_t e = 0; e < source.events.size(); e++)
	{
		String text = source.events[e].text;
		text.trim();
		if (text.empty()) continue;
		for (auto &w : alignment::PronunciationDictionary::words(to_std(text)))
		{
			auto parts = tokenize(w);
			if (parts.empty()) continue;
			WordSpan span{ tokens.size(), tokens.size() + parts.size() };
			tokens.insert(tokens.end(), parts.begin(), parts.end());
			event_words[size_t(e)].push_back(span);
			nwords++;
		}
	}

	auto labels = label(tokens, progress, cancelled);

	// Items must not contain spaces: they separate words.
	auto clean = [](std::string s) {
		std::replace(s.begin(), s.end(), ' ', '_');
		return s.empty() ? std::string("_") : s;
	};
	auto make = [&](const String &name, auto field) {
		Layer layer = source;
		layer.label = name;
		for (intptr_t e = 0; e < layer.events.size(); e++)
		{
			std::string text;
			for (auto &span : event_words[size_t(e)])
			{
				std::vector<std::string> parts;
				for (size_t t = span.first; t < span.last; t++) parts.push_back(clean(field(labels[t])));
				if (!text.empty()) text += ' ';
				text += join(parts);
			}
			layer.events[e].text = String(text);
		}
		return layer;
	};

	Result result;
	result.words = nwords;
	if (opts.pos) result.layers.push_back(make(opts.pos_layer, [](const Labels &l) { return l.upos; }));
	if (opts.lemma) result.layers.push_back(make(opts.lemma_layer, [](const Labels &l) { return l.lemma; }));
	if (opts.features) result.layers.push_back(make(opts.features_layer, [](const Labels &l) { return l.feats; }));
	return result;
}

Tagger::Options Tagger::saved_options()
{
	Options o;
	// Saved by TagDialog (phon/gui/tag_dialog.cpp).
	const String category("tag");
	// An empty text stands for the default value.
	auto text = [&](const char *name, const String &fallback) {
		auto v = Settings::value_or(category, String(name), String());
		return v.empty() ? fallback : v;
	};
	auto flag = [&](const char *name, bool fallback) { return Settings::value_or(category, String(name), fallback); };
	o.model_path = text("model_path", o.model_path);
	o.pos = flag("pos", o.pos);
	o.lemma = flag("lemma", o.lemma);
	o.features = flag("features", o.features);
	o.pos_layer = text("pos_layer", o.pos_layer);
	o.lemma_layer = text("lemma_layer", o.lemma_layer);
	o.features_layer = text("features_layer", o.features_layer);
	return o;
}

void Tagger::initialize(Runtime &rt)
{
	using namespace bindings;

	// The model saved by the dialog, which is used unless the options name one.
	auto check_saved = [&rt](Isolate &iso, const Options &o) {
		guarded(iso, [&] { check_saved_tagging_model(rt, o.model_path); return 0; });
	};

	auto parse = [&rt, check_saved](Isolate &iso, const Table &tab) -> Options {
		Options o = saved_options();
		bool model_given = false;
		List keys = tab.keys();
		for (intptr_t n = 1; n <= keys.size(); n++)
		{
			Variant k = keys.get(n);
			String key;
			try { key = k.to<String>(); }
			catch (std::exception &) { iso.raise(String("[Type error] tag_layer options: keys must be strings"), 0); }
			Variant v = tab.get(k);
			if      (key == "model")          { o.model_path = guarded(iso, [&] { return find_tagging_model(rt, v.to<String>()); }); model_given = true; }
			else if (key == "pos")            o.pos = v.to<bool>();
			else if (key == "lemma")          o.lemma = v.to<bool>();
			else if (key == "features")       o.features = v.to<bool>();
			else if (key == "pos_layer")      o.pos_layer = v.to<String>();
			else if (key == "lemma_layer")    o.lemma_layer = v.to<String>();
			else if (key == "features_layer") o.features_layer = v.to<String>();
			else
				iso.raise(String::format("[Value error] tag_layer options: unknown key \"%s\". Supported keys: "
				    "\"model\", \"pos\", \"lemma\", \"features\", \"pos_layer\", \"lemma_layer\", \"features_layer\".",
				    key.data()), 0);
		}
		if (!model_given)
			check_saved(iso, o);
		return o;
	};

	auto run = [](Isolate &iso, Annotation &annot, const Variant &layer, const Options &opts) -> Table {
		return guarded(iso, [&]() -> Table {
			annot.open();
			intptr_t index = script_layer_index(iso, annot, layer); // by number or label

			Tagger tagger;
			auto result = tagger.tag(annot.layers()[index], opts);
			for (auto &l : result.layers)
				annot.append_layer(l);

			Table out;
			out.set(Variant::make(String("words")), Variant::make(intptr_t(result.words)));
			return out;
		});
	};

	rt.add_function("tag_layer", [run, check_saved](Isolate &iso, Annotation &annot, const Variant &layer) -> Table {
		auto opts = saved_options();
		check_saved(iso, opts);
		return run(iso, annot, layer, opts);
	});
	rt.add_function("tag_layer", [run, parse](Isolate &iso, Annotation &annot, const Variant &layer, const Table &options) -> Table {
		return run(iso, annot, layer, parse(iso, options));
	});
}

} // namespace phonometrica
