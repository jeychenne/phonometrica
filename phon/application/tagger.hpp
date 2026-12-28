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
 * Purpose: part-of-speech tagging of orthographic transcriptions of speech. The words of an interval layer (as        *
 * PronunciationDictionary::words() splits its text, so that the result can label the words of an aligned layer) are  *
 * split into tokens (l'homme -> l' homme, est-ce -> est -ce), tagged by a fine-tuned text encoder (TextEncoder) with  *
 * three outputs per token: universal part of speech (UPOS), morphological features (UD FEATS) and lemma, and written *
 * to new layers with the same events as the source. The labels of the tokens of a word are joined with '+', as are  *
 * the parts of a contraction (du -> ADP+DET, de+le), so that an item never contains a space. Everything specific to a *
 * language (tokenisation rules, label inventories, lemma rules) is read from the model file, written by              *
 * tools/convert_tagger.py.                                                                                            *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TAGGER_HPP
#define PHONOMETRICA_TAGGER_HPP

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <phon/string.hpp>
#include <phon/runtime.hpp>
#include <phon/application/annotation_data.hpp>

namespace phonometrica {

class TextEncoder;

class Tagger final
{
public:

	struct Options
	{
		// Model file (GGUF).
		String model_path;

		// Layers to create.
		bool pos = true, lemma = true, features = false;
		String pos_layer = "pos", lemma_layer = "lemma", features_layer = "morph";
	};

	struct Result
	{
		std::vector<Layer> layers;   // in the order pos, lemma, features, those that were asked for
		int words = 0;               // words tagged
	};

	// Labels of one token.
	struct Labels
	{
		std::string upos, lemma, feats;
	};

	// How words are split into tokens (all strings in lower case): elided forms split after the apostrophe ("l'"),
	// enclitics split before the hyphen ("-ce", "-t-il"), and words with a split of their own (word -> tokens). With
	// split_hyphens (English), the other words are split after each hyphen ("twenty-" "five"), except after the
	// prefixes ("co-") and in words with digits.
	struct Rules
	{
		std::unordered_set<std::string> elisions, enclitics;
		std::unordered_map<std::string, std::vector<std::string>> exceptions;
		bool split_hyphens = false;
		std::unordered_set<std::string> prefixes;
	};

	// Lemma rules of the forms of the training data, keyed by "<lowercased form>\t<UPOS>": the most frequent first.
	// A token whose form and predicted UPOS are in the lexicon takes the most frequent rule (ties: the highest score of
	// the lemma output layer); the others are looked up in the same way in the fallback lexicon (from written French),
	// and only then take the rule predicted by the model.
	struct LexiconRule
	{
		std::string rule;
		int count = 0;
		int index = -1;   // in lemma_rules(), -1 if the model does not have this rule
	};
	using Lexicon = std::unordered_map<std::string, std::vector<LexiconRule>>;

	// Replaces the model in tests: labels for a stream of tokens.
	using Labeler = std::function<std::vector<Labels>(const std::vector<std::string> &tokens)>;

	Tagger();
	~Tagger();

	// Whether this build can run a model (requires WITH_WHISPER).
	static bool available();

	// Script function tag_layer(annot, layer[, options]).
	static void initialize(Runtime &rt);

	// Options saved by the "Tag parts of speech" dialog, used as defaults by scripts.
	static Options saved_options();

	// Load the model if it is not loaded yet. Throws if it cannot.
	void prepare(const Options &opts);

	// Tokens of a word (an item of PronunciationDictionary::words()), with the rules of the model (or those given by
	// set_rules()). The tokens spell the word.
	std::vector<std::string> tokenize(const std::string &word) const;
	static std::vector<std::string> tokenize(const std::string &word, const Rules &rules);

	// Tag every event of `source` (an interval layer). Calls prepare() itself. `progress` receives a percentage;
	// when `cancelled` returns true, the function throws.
	Result tag(const Layer &source, const Options &opts, const std::function<void(int)> &progress = {},
	           const std::function<bool()> &cancelled = {});

	// Labels of a stream of tokens. With `logits`, also returns the output of the model for each token: the UPOS,
	// feature and lemma-rule scores, one after the other.
	std::vector<Labels> label(const std::vector<std::string> &tokens, const std::function<void(int)> &progress = {},
	                          const std::function<bool()> &cancelled = {}, std::vector<std::vector<float>> *logits = nullptr);

	// Apply a lemma rule "<case><k>:<suffix>" to a form: lowercase it (case L) or keep it (K), remove its k last
	// characters and append the suffix.
	static std::string apply_lemma_rule(const std::string &rule, const std::string &form);

	// Lexicon from the lines of the model file ("form<TAB>UPOS<TAB>rule<TAB>count[<TAB>rule<TAB>count...]"); `rules`
	// are the model's lemma rules. Malformed lines are skipped.
	static Lexicon parse_lexicon(const std::vector<std::string> &lines, const std::vector<std::string> &rules);

	// Lemma rule of a token whose UPOS is `upos`: from the lexicon if it has (token, upos), else from the fallback
	// lexicon if it has it, else `predicted`.
	// `score(index)` gives the score of a lemma rule of the model, to break ties in the lexicon.
	std::string lemma_rule(const std::string &token, const std::string &upos, const std::string &predicted,
	                       const std::function<float(int)> &score = {}) const;

	// Join the labels of the tokens of a word with '+'.
	static std::string join(const std::vector<std::string> &parts);

	// Windows [begin, end) over a stream of tokens with `subwords[i]` subwords each: `length` tokens every `stride`
	// tokens, a window with more than `max_subwords` subwords ([CLS] and [SEP] included) being cut in two,
	// recursively. owners() gives, for each token, the window in which it is furthest from the edges.
	struct Window { size_t begin, end; };
	static std::vector<Window> windows(const std::vector<int> &subwords, int length, int stride, int max_subwords);
	static std::vector<size_t> owners(size_t n, const std::vector<Window> &windows);

	const Rules &rules() const { return m_rules; }
	void set_rules(Rules rules) { m_rules = std::move(rules); }
	void set_labeler(Labeler labeler) { m_labeler = std::move(labeler); }
	const Lexicon &lexicon() const { return m_lexicon; }
	void set_lexicon(Lexicon lexicon) { m_lexicon = std::move(lexicon); }
	const Lexicon &fallback_lexicon() const { return m_fallback; }
	void set_fallback_lexicon(Lexicon lexicon) { m_fallback = std::move(lexicon); }

	// Label inventories and metadata of the loaded model.
	const std::vector<std::string> &upos_labels() const { return m_upos; }
	const std::vector<std::string> &feature_labels() const { return m_feats; }
	const std::vector<std::string> &lemma_rules() const { return m_lemma_rules; }
	const TextEncoder *encoder() const { return m_encoder.get(); }

private:

	std::unique_ptr<TextEncoder> m_encoder;
	String m_model_path;
	Rules m_rules;
	Lexicon m_lexicon, m_fallback;
	Labeler m_labeler;
	std::vector<std::string> m_upos, m_feats, m_lemma_rules;
	std::vector<float> m_upos_w, m_upos_b, m_feats_w, m_feats_b, m_lemma_w, m_lemma_b;
	int m_window_length = 96, m_window_stride = 64, m_max_subwords = 256;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TAGGER_HPP
