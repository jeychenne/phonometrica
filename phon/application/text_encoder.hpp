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
 * Purpose: pretrained text encoder (BERT/RoBERTa architecture, e.g. CamemBERTv2) run on the CPU through ggml, the     *
 * runtime vendored with whisper.cpp, with its WordPiece tokeniser. Reads GGUF files written by                        *
 * tools/convert_tagger.py: the file holds the weights, the vocabulary and the tokeniser's normalisation and           *
 * pre-tokenisation rules (as the regular expressions of the Hugging Face tokenizer.json, run with PCRE2), so that     *
 * nothing here is specific to a language or a checkpoint. The tagger (phon/application/tagger.hpp) reads its own      *
 * metadata and output layers from the same file through metadata() and matrix(). Only functional when built with      *
 * WITH_WHISPER (PHON_WITH_WHISPER=1); otherwise the constructor throws.                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TEXT_ENCODER_HPP
#define PHONOMETRICA_TEXT_ENCODER_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace phonometrica {

class TextEncoder final
{
public:

	// Whether this build can run the model (requires WITH_WHISPER).
	static bool available();

	// Load a model. `threads` <= 0 uses the number of cores (at most 8). Throws std::runtime_error on failure.
	explicit TextEncoder(const std::string &path, int threads = 0);
	~TextEncoder();

	TextEncoder(const TextEncoder &) = delete;
	TextEncoder &operator=(const TextEncoder &) = delete;

	// Subword ids of one token (a word or part of a word, without spaces), without [CLS] and [SEP]: normalisation,
	// pre-tokenisation and WordPiece, as the Hugging Face tokenizer does it. Empty if the token has nothing but
	// spaces or removed characters.
	std::vector<int> subwords(const std::string &token) const;

	// Final hidden states (row-major, tokens x hidden_size()) of the first subword of each token of a window. Each
	// token is given as its subword ids; the sequence is [CLS] subwords [SEP] and must not have more than
	// max_positions() ids. `cancelled`, if given, is polled during computation; when it returns true the function
	// throws.
	std::vector<float> encode(const std::vector<std::vector<int>> &tokens, const std::function<bool()> &cancelled = {});

	int hidden_size() const;
	int max_positions() const;
	int unknown_id() const;

	// Model name and licence, as stored in the file (may be empty).
	const std::string &name() const;
	const std::string &license() const;

	// Storage type of the large matrices (e.g. "f16").
	const std::string &weight_type() const;

	// Metadata of the file. string() returns `fallback` for a missing key; strings() returns an empty list;
	// integer() throws for a missing key unless a fallback is given.
	std::string string(const std::string &key, const std::string &fallback = std::string()) const;
	std::vector<std::string> strings(const std::string &key) const;
	int64_t integer(const std::string &key) const;
	int64_t integer(const std::string &key, int64_t fallback) const;

	// A tensor of the file as 32-bit floats, row-major: `rows` vectors of `cols` values (a vector has rows = 1).
	// Throws if the tensor does not exist.
	std::vector<float> matrix(const std::string &name, int *rows, int *cols) const;

private:

	struct Impl;
	std::unique_ptr<Impl> m;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TEXT_ENCODER_HPP
