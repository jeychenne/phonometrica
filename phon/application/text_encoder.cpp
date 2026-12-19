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
 * Purpose: see header. The graph follows Hugging Face's BertModel/RobertaModel (post-layer-norm):                     *
 *   - embeddings: word + absolute position (starting at encoder.position_offset: 2 for RoBERTa models whose padding  *
 *     id is 1, 1 for CamemBERTv2 whose padding id is 0, 0 for BERT) + token type 0, then a layer norm;                *
 *   - transformer layers: self-attention, residual, layer norm; feed-forward with GELU (erf), residual, layer norm.  *
 * One window is one sequence, so there is no padding and no attention mask. Tensors are laid out hidden size first  *
 * (ne0 = hidden, ne1 = sequence).                                                                                     *
 *                                                                                                                     *
 * The tokeniser applies, in order, the normaliser's regular-expression replacements, the pre-tokeniser's regular-    *
 * expression splits ("isolated": matches become pieces of their own; "removed": matches are dropped) and WordPiece    *
 * (greedy longest match, continuation prefix, pieces longer than the maximum become the unknown token). The regular   *
 * expressions are those of tokenizer.json, compiled by PCRE2 with Unicode properties (the Hugging Face library uses   *
 * Oniguruma; tools/test_tagger_parity.cpp checks the ids on every token of the treebanks and on hard cases).          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <phon/application/text_encoder.hpp>
#include <phon/application/speech_cpu.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <unordered_map>

#if PHON_WITH_WHISPER
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>
#include <ggml.h>
#include <ggml-alloc.h>
#include <ggml-backend.h>
#include <ggml-cpu.h>
#include <gguf.h>
#endif

namespace phonometrica {

#if PHON_WITH_WHISPER

namespace {

struct Layer
{
	ggml_tensor *q_w, *q_b, *k_w, *k_b, *v_w, *v_b, *o_w, *o_b;
	ggml_tensor *norm1_w, *norm1_b, *norm2_w, *norm2_b;
	ggml_tensor *ff_in_w, *ff_in_b, *ff_out_w, *ff_out_b;
};

constexpr int graph_size = 4096;

// A compiled PCRE2 pattern.
class Pattern
{
public:

	explicit Pattern(const std::string &pattern)
	{
		int code = 0;
		PCRE2_SIZE offset = 0;
		m_code = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pattern.data()), pattern.size(), PCRE2_UTF | PCRE2_UCP,
		                       &code, &offset, nullptr);
		if (!m_code)
		{
			PCRE2_UCHAR msg[256];
			pcre2_get_error_message(code, msg, sizeof msg);
			throw std::runtime_error("invalid tokeniser pattern in the model file (" +
			                         std::string(reinterpret_cast<const char *>(msg)) + "): " + pattern);
		}
		m_data = pcre2_match_data_create_from_pattern(m_code, nullptr);
	}

	~Pattern()
	{
		if (m_data) pcre2_match_data_free(m_data);
		if (m_code) pcre2_code_free(m_code);
	}

	Pattern(const Pattern &) = delete;
	Pattern &operator=(const Pattern &) = delete;

	// Byte ranges [begin, end) of the successive non-overlapping matches in s. Throws on invalid UTF-8.
	std::vector<std::pair<size_t, size_t>> matches(const std::string &s) const
	{
		std::vector<std::pair<size_t, size_t>> out;
		size_t start = 0;
		while (start <= s.size())
		{
			int rc = pcre2_match(m_code, reinterpret_cast<PCRE2_SPTR>(s.data()), s.size(), start, 0, m_data, nullptr);
			if (rc == PCRE2_ERROR_NOMATCH) break;
			if (rc < 0) throw std::runtime_error("the text cannot be tokenised (invalid UTF-8?)");
			auto *ov = pcre2_get_ovector_pointer(m_data);
			size_t a = ov[0], b = ov[1];
			if (b == a)
			{
				// Empty match: skip one character.
				start = a + 1;
				while (start < s.size() && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) start++;
				continue;
			}
			out.emplace_back(a, b);
			start = b;
		}
		return out;
	}

private:

	pcre2_code *m_code = nullptr;
	pcre2_match_data *m_data = nullptr;
};

size_t count_chars(const std::string &s)
{
	size_t n = 0;
	for (unsigned char c : s) n += (c & 0xC0) != 0x80;
	return n;
}

} // namespace

struct TextEncoder::Impl
{
	gguf_context *gguf = nullptr;
	ggml_context *weights = nullptr;
	ggml_backend_t backend = nullptr;
	ggml_backend_buffer_t buffer = nullptr;
	ggml_gallocr_t galloc = nullptr;
	int threads = 4;

	std::string name, license, weight_type;
	int hidden = 0, heads = 0, layers_n = 0, max_positions = 0, position_offset = 0;
	float eps = 1e-12f;

	// Tokeniser.
	std::unordered_map<std::string, int> vocab;
	std::string unk_token, prefix;
	int unk_id = 0, cls_id = 0, sep_id = 0, max_chars = 100;
	std::vector<std::unique_ptr<Pattern>> norm_patterns;
	std::vector<std::string> norm_replacements;
	std::vector<std::unique_ptr<Pattern>> split_patterns;
	std::vector<bool> split_removed;

	ggml_tensor *word_emb, *pos_emb, *type_emb, *emb_norm_w, *emb_norm_b;
	std::vector<Layer> layers;

	~Impl()
	{
		if (galloc) ggml_gallocr_free(galloc);
		if (buffer) ggml_backend_buffer_free(buffer);
		if (backend) ggml_backend_free(backend);
		if (weights) ggml_free(weights);
		if (gguf) gguf_free(gguf);
	}

	ggml_tensor *tensor(const std::string &n) const
	{
		auto *t = ggml_get_tensor(weights, n.c_str());
		if (!t)
			throw std::runtime_error("the model file has no tensor '" + n + "'");
		return t;
	}

	int64_t key(const std::string &k, bool required = true) const
	{
		int64_t id = gguf_find_key(gguf, k.c_str());
		if (id < 0 && required)
			throw std::runtime_error("the model file has no key '" + k + "'");
		return id;
	}

	int64_t integer(const std::string &k) const
	{
		auto id = key(k);
		switch (gguf_get_kv_type(gguf, id))
		{
			case GGUF_TYPE_UINT8:  return gguf_get_val_u8(gguf, id);
			case GGUF_TYPE_INT8:   return gguf_get_val_i8(gguf, id);
			case GGUF_TYPE_UINT16: return gguf_get_val_u16(gguf, id);
			case GGUF_TYPE_INT16:  return gguf_get_val_i16(gguf, id);
			case GGUF_TYPE_UINT32: return gguf_get_val_u32(gguf, id);
			case GGUF_TYPE_INT32:  return gguf_get_val_i32(gguf, id);
			case GGUF_TYPE_UINT64: return int64_t(gguf_get_val_u64(gguf, id));
			case GGUF_TYPE_INT64:  return gguf_get_val_i64(gguf, id);
			default: throw std::runtime_error("the key '" + k + "' of the model file is not an integer");
		}
	}

	std::string str(const std::string &k, const std::string &fallback = std::string()) const
	{
		auto id = key(k, false);
		if (id < 0) return fallback;
		if (gguf_get_kv_type(gguf, id) != GGUF_TYPE_STRING)
			throw std::runtime_error("the key '" + k + "' of the model file is not a string");
		return gguf_get_val_str(gguf, id);
	}

	std::vector<std::string> strings(const std::string &k) const
	{
		std::vector<std::string> out;
		auto id = key(k, false);
		if (id < 0) return out;
		if (gguf_get_kv_type(gguf, id) != GGUF_TYPE_ARRAY || gguf_get_arr_type(gguf, id) != GGUF_TYPE_STRING)
			throw std::runtime_error("the key '" + k + "' of the model file is not a list of strings");
		for (size_t i = 0; i < gguf_get_arr_n(gguf, id); i++)
			out.emplace_back(gguf_get_arr_str(gguf, id, i));
		return out;
	}

	void load(const std::string &path)
	{
		gguf_init_params params = { /*no_alloc*/ true, /*ctx*/ &weights };
		gguf = gguf_init_from_file(path.c_str(), params);
		if (!gguf)
			throw std::runtime_error("cannot read the model '" + path + "' (not a GGUF file?)");

		auto arch = str("encoder.architecture");
		if (arch != "bert" && arch != "roberta")
			throw std::runtime_error("'" + path + "' is not a BERT or RoBERTa text encoder");

		name = str("general.name");
		license = str("general.license");
		hidden = int(integer("encoder.hidden_size"));
		heads = int(integer("encoder.num_heads"));
		layers_n = int(integer("encoder.num_layers"));
		max_positions = int(integer("encoder.max_positions"));
		position_offset = int(integer("encoder.position_offset"));
		eps = gguf_get_val_f32(gguf, key("encoder.layer_norm_eps"));
		if (hidden <= 0 || heads <= 0 || hidden % heads != 0 || layers_n <= 0 || max_positions <= 2)
			throw std::runtime_error("inconsistent model dimensions");
		if (str("encoder.hidden_act") != "gelu")
			throw std::runtime_error("unsupported activation in the model file: " + str("encoder.hidden_act"));

		// Tokeniser.
		auto tokens = strings("encoder.vocab");
		for (size_t i = 0; i < tokens.size(); i++)
			vocab.emplace(tokens[i], int(i));
		unk_token = str("wordpiece.unk_token");
		prefix = str("wordpiece.continuation_prefix", "##");
		max_chars = int(integer("wordpiece.max_input_chars_per_word"));
		unk_id = int(integer("wordpiece.unk_id"));
		cls_id = int(integer("wordpiece.cls_id"));
		sep_id = int(integer("wordpiece.sep_id"));
		auto np = strings("wordpiece.normalizer.patterns");
		norm_replacements = strings("wordpiece.normalizer.replacements");
		if (np.size() != norm_replacements.size())
			throw std::runtime_error("inconsistent normaliser in the model file");
		for (auto &p : np) norm_patterns.push_back(std::make_unique<Pattern>(p));
		auto sp = strings("wordpiece.pretokenizer.patterns");
		auto sb = strings("wordpiece.pretokenizer.behaviors");
		if (sp.size() != sb.size())
			throw std::runtime_error("inconsistent pre-tokeniser in the model file");
		for (size_t i = 0; i < sp.size(); i++)
		{
			if (sb[i] != "isolated" && sb[i] != "removed")
				throw std::runtime_error("unsupported pre-tokeniser behaviour in the model file: " + sb[i]);
			split_patterns.push_back(std::make_unique<Pattern>(sp[i]));
			split_removed.push_back(sb[i] == "removed");
		}
		int n_vocab = int(tokens.size());
		if (unk_id < 0 || unk_id >= n_vocab || cls_id < 0 || cls_id >= n_vocab || sep_id < 0 || sep_id >= n_vocab)
			throw std::runtime_error("inconsistent special tokens in the model file");

		word_emb = tensor("enc.word_emb");
		pos_emb = tensor("enc.pos_emb");
		type_emb = tensor("enc.type_emb");
		emb_norm_w = tensor("enc.emb_norm.weight");
		emb_norm_b = tensor("enc.emb_norm.bias");
		weight_type = ggml_type_name(word_emb->type);
		if (word_emb->ne[0] != hidden || word_emb->ne[1] != n_vocab || pos_emb->ne[1] < max_positions + position_offset)
			throw std::runtime_error("the embeddings do not match the model's dimensions");
		for (int i = 0; i < layers_n; i++)
		{
			auto p = "enc.layers." + std::to_string(i) + ".";
			Layer L;
			L.q_w = tensor(p + "attn.q.weight"); L.q_b = tensor(p + "attn.q.bias");
			L.k_w = tensor(p + "attn.k.weight"); L.k_b = tensor(p + "attn.k.bias");
			L.v_w = tensor(p + "attn.v.weight"); L.v_b = tensor(p + "attn.v.bias");
			L.o_w = tensor(p + "attn.o.weight"); L.o_b = tensor(p + "attn.o.bias");
			L.norm1_w = tensor(p + "norm1.weight"); L.norm1_b = tensor(p + "norm1.bias");
			L.norm2_w = tensor(p + "norm2.weight"); L.norm2_b = tensor(p + "norm2.bias");
			L.ff_in_w = tensor(p + "ff.in.weight"); L.ff_in_b = tensor(p + "ff.in.bias");
			L.ff_out_w = tensor(p + "ff.out.weight"); L.ff_out_b = tensor(p + "ff.out.bias");
			layers.push_back(L);
		}

		// Allocate the weights on the CPU backend and read them from the file.
		require_speech_cpu();
		backend = ggml_backend_cpu_init();
		if (!backend)
			throw std::runtime_error("cannot initialise the ggml CPU backend");
		buffer = ggml_backend_alloc_ctx_tensors(weights, backend);
		if (!buffer)
			throw std::runtime_error("not enough memory to load the model");

		// std::ifstream on a UTF-8 path: 64-bit offsets and non-ASCII file names on every platform.
		std::ifstream f(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
		if (!f)
			throw std::runtime_error("cannot open '" + path + "'");
		const size_t data_offset = gguf_get_data_offset(gguf);
		std::vector<char> tmp;
		for (int64_t i = 0; i < gguf_get_n_tensors(gguf); i++)
		{
			const char *n = gguf_get_tensor_name(gguf, i);
			ggml_tensor *t = ggml_get_tensor(weights, n);
			const size_t size = ggml_nbytes(t);
			const size_t offset = data_offset + gguf_get_tensor_offset(gguf, i);
			f.seekg(std::streamoff(offset));
			char *dst = static_cast<char *>(t->data);
			if (!ggml_backend_buffer_is_host(buffer))
			{
				tmp.resize(size);
				dst = tmp.data();
			}
			if (!f.read(dst, std::streamsize(size)))
				throw std::runtime_error("cannot read tensor '" + std::string(n) + "' from '" + path + "'");
			if (dst == tmp.data())
				ggml_backend_tensor_set(t, tmp.data(), 0, size);
		}

		galloc = ggml_gallocr_new(ggml_backend_get_default_buffer_type(backend));
	}

	// --- Tokeniser ---

	std::string normalize(std::string s) const
	{
		for (size_t i = 0; i < norm_patterns.size(); i++)
		{
			auto ms = norm_patterns[i]->matches(s);
			if (ms.empty()) continue;
			std::string out;
			size_t pos = 0;
			for (auto [a, b] : ms)
			{
				out.append(s, pos, a - pos);
				out += norm_replacements[i];
				pos = b;
			}
			out.append(s, pos, std::string::npos);
			s = std::move(out);
		}
		return s;
	}

	std::vector<std::string> pretokenize(const std::string &s) const
	{
		std::vector<std::string> pieces = { s };
		for (size_t i = 0; i < split_patterns.size(); i++)
		{
			std::vector<std::string> next;
			for (auto &p : pieces)
			{
				size_t pos = 0;
				for (auto [a, b] : split_patterns[i]->matches(p))
				{
					if (a > pos) next.push_back(p.substr(pos, a - pos));
					if (!split_removed[i]) next.push_back(p.substr(a, b - a));
					pos = b;
				}
				if (pos < p.size()) next.push_back(p.substr(pos));
			}
			pieces = std::move(next);
		}
		return pieces;
	}

	void wordpiece(const std::string &word, std::vector<int> &out) const
	{
		if (int(count_chars(word)) > max_chars)
		{
			out.push_back(unk_id);
			return;
		}
		std::vector<int> ids;
		size_t start = 0;
		while (start < word.size())
		{
			size_t end = word.size();
			int found = -1;
			while (end > start)
			{
				auto piece = word.substr(start, end - start);
				if (start > 0) piece = prefix + piece;
				if (auto it = vocab.find(piece); it != vocab.end())
				{
					found = it->second;
					break;
				}
				// Previous character boundary.
				do end--; while (end > start && (static_cast<unsigned char>(word[end]) & 0xC0) == 0x80);
			}
			if (found < 0)
			{
				out.push_back(unk_id);
				return;
			}
			ids.push_back(found);
			start = end;
		}
		out.insert(out.end(), ids.begin(), ids.end());
	}

	std::vector<int> subwords(const std::string &token) const
	{
		std::vector<int> out;
		try
		{
			for (auto &p : pretokenize(normalize(token)))
				if (!p.empty()) wordpiece(p, out);
		}
		catch (std::exception &)
		{
			out.assign(1, unk_id);   // invalid UTF-8
		}
		return out;
	}

	// --- Graph ---

	ggml_tensor *norm(ggml_context *ctx, ggml_tensor *x, ggml_tensor *w, ggml_tensor *b)
	{
		x = ggml_norm(ctx, x, eps);
		return ggml_add(ctx, ggml_mul(ctx, x, w), b);
	}

	ggml_tensor *linear(ggml_context *ctx, ggml_tensor *x, ggml_tensor *w, ggml_tensor *b)
	{
		return ggml_add(ctx, ggml_mul_mat(ctx, w, x), b);
	}

	// Graph for a sequence of T ids. Returns the hidden states [hidden, n] of the rows given by `select`.
	ggml_tensor *build(ggml_context *ctx, int T, int n, ggml_tensor **ids, ggml_tensor **positions,
	                   ggml_tensor **select)
	{
		*ids = ggml_new_tensor_1d(ctx, GGML_TYPE_I32, T);
		ggml_set_name(*ids, "ids");
		ggml_set_input(*ids);
		*positions = ggml_new_tensor_1d(ctx, GGML_TYPE_I32, T);
		ggml_set_name(*positions, "positions");
		ggml_set_input(*positions);
		*select = ggml_new_tensor_1d(ctx, GGML_TYPE_I32, n);
		ggml_set_name(*select, "select");
		ggml_set_input(*select);

		ggml_tensor *type0 = ggml_view_2d(ctx, type_emb, hidden, 1, type_emb->nb[1], 0);
		ggml_tensor *h = ggml_get_rows(ctx, word_emb, *ids);                                         // [D, T]
		h = ggml_add(ctx, h, ggml_get_rows(ctx, pos_emb, *positions));
		h = ggml_add(ctx, h, type0);
		h = norm(ctx, h, emb_norm_w, emb_norm_b);

		const int hd = hidden / heads;
		const float scale = 1.0f / std::sqrt(float(hd));
		for (auto &L : layers)
		{
			ggml_tensor *q = linear(ctx, h, L.q_w, L.q_b);
			ggml_tensor *k = linear(ctx, h, L.k_w, L.k_b);
			ggml_tensor *v = linear(ctx, h, L.v_w, L.v_b);
			q = ggml_cont(ctx, ggml_permute(ctx, ggml_reshape_3d(ctx, q, hd, heads, T), 0, 2, 1, 3));    // [hd, T, H]
			k = ggml_cont(ctx, ggml_permute(ctx, ggml_reshape_3d(ctx, k, hd, heads, T), 0, 2, 1, 3));    // [hd, T, H]
			v = ggml_cont(ctx, ggml_permute(ctx, ggml_reshape_3d(ctx, v, hd, heads, T), 1, 2, 0, 3));    // [T, hd, H]
			ggml_tensor *kq = ggml_soft_max_ext(ctx, ggml_mul_mat(ctx, k, q), nullptr, scale, 0.0f);     // [Tk, Tq, H]
			ggml_tensor *o = ggml_mul_mat(ctx, v, kq);                                                   // [hd, T, H]
			o = ggml_cont(ctx, ggml_permute(ctx, o, 0, 2, 1, 3));                                        // [hd, H, T]
			o = linear(ctx, ggml_reshape_2d(ctx, o, hidden, T), L.o_w, L.o_b);
			h = norm(ctx, ggml_add(ctx, h, o), L.norm1_w, L.norm1_b);
			ggml_tensor *f = linear(ctx, ggml_gelu_erf(ctx, linear(ctx, h, L.ff_in_w, L.ff_in_b)), L.ff_out_w, L.ff_out_b);
			h = norm(ctx, ggml_add(ctx, h, f), L.norm2_w, L.norm2_b);
		}
		ggml_tensor *out = ggml_get_rows(ctx, h, *select);                                            // [D, n]
		ggml_set_name(out, "hidden");
		ggml_set_output(out);
		return out;
	}

	std::vector<float> encode(const std::vector<std::vector<int>> &tokens, const std::function<bool()> &cancelled)
	{
		std::vector<int32_t> ids = { cls_id }, select;
		for (auto &t : tokens)
		{
			if (t.empty())
				throw std::runtime_error("a token has no subwords");
			select.push_back(int32_t(ids.size()));
			ids.insert(ids.end(), t.begin(), t.end());
		}
		ids.push_back(sep_id);
		const int T = int(ids.size()), n = int(select.size());
		if (T > max_positions)
			throw std::runtime_error("the window is too long for the model");
		if (n == 0) return {};
		std::vector<int32_t> positions(static_cast<size_t>(T));
		for (int i = 0; i < T; i++) positions[size_t(i)] = position_offset + i;

		ggml_init_params ip = { ggml_tensor_overhead() * graph_size + ggml_graph_overhead_custom(graph_size, false),
		                        nullptr, true };
		ggml_context *ctx = ggml_init(ip);
		if (!ctx) throw std::runtime_error("cannot allocate the computation graph");
		struct Guard { ggml_context *c; ~Guard() { ggml_free(c); } } guard{ ctx };

		ggml_cgraph *gf = ggml_new_graph_custom(ctx, graph_size, false);
		ggml_tensor *t_ids = nullptr, *t_pos = nullptr, *t_sel = nullptr;
		ggml_tensor *out = build(ctx, T, n, &t_ids, &t_pos, &t_sel);
		ggml_build_forward_expand(gf, out);

		if (!ggml_gallocr_alloc_graph(galloc, gf))
			throw std::runtime_error("not enough memory to run the model");
		ggml_backend_tensor_set(t_ids, ids.data(), 0, ids.size() * sizeof(int32_t));
		ggml_backend_tensor_set(t_pos, positions.data(), 0, positions.size() * sizeof(int32_t));
		ggml_backend_tensor_set(t_sel, select.data(), 0, select.size() * sizeof(int32_t));

		ggml_backend_cpu_set_n_threads(backend, threads);
		ggml_backend_cpu_set_abort_callback(backend, [](void *data) -> bool {
			auto *fn = static_cast<const std::function<bool()> *>(data);
			return fn && *fn && (*fn)();
		}, cancelled ? const_cast<std::function<bool()> *>(&cancelled) : nullptr);

		auto status = ggml_backend_graph_compute(backend, gf);
		ggml_backend_cpu_set_abort_callback(backend, nullptr, nullptr);
		if (status == GGML_STATUS_ABORTED)
			throw std::runtime_error("cancelled");
		if (status != GGML_STATUS_SUCCESS)
			throw std::runtime_error("the text encoder failed to run");

		std::vector<float> result(size_t(hidden) * size_t(n));
		ggml_backend_tensor_get(out, result.data(), 0, result.size() * sizeof(float));
		return result;
	}

	std::vector<float> matrix(const std::string &n, int *rows, int *cols) const
	{
		ggml_tensor *t = tensor(n);
		if (ggml_n_dims(t) > 2)
			throw std::runtime_error("the tensor '" + n + "' is not a matrix");
		const int64_t nc = t->ne[0], nr = t->ne[1];
		std::vector<float> out(size_t(nc * nr));
		if (t->type == GGML_TYPE_F32)
			ggml_backend_tensor_get(t, out.data(), 0, out.size() * sizeof(float));
		else if (t->type == GGML_TYPE_F16)
		{
			std::vector<ggml_fp16_t> tmp(out.size());
			ggml_backend_tensor_get(t, tmp.data(), 0, tmp.size() * sizeof(ggml_fp16_t));
			for (size_t i = 0; i < out.size(); i++) out[i] = ggml_fp16_to_fp32(tmp[i]);
		}
		else
			throw std::runtime_error("the tensor '" + n + "' must be stored in f32 or f16");
		*rows = int(nr);
		*cols = int(nc);
		return out;
	}
};

bool TextEncoder::available() { return true; }

TextEncoder::TextEncoder(const std::string &path, int threads) : m(std::make_unique<Impl>())
{
	if (threads <= 0)
	{
		threads = int(std::thread::hardware_concurrency());
		if (threads <= 0) threads = 4;
		threads = std::min(threads, 8);
	}
	m->threads = threads;
	m->load(path);
}

TextEncoder::~TextEncoder() = default;

std::vector<int> TextEncoder::subwords(const std::string &token) const { return m->subwords(token); }

std::vector<float> TextEncoder::encode(const std::vector<std::vector<int>> &tokens,
                                       const std::function<bool()> &cancelled)
{
	return m->encode(tokens, cancelled);
}

int TextEncoder::hidden_size() const { return m->hidden; }
int TextEncoder::max_positions() const { return m->max_positions; }
int TextEncoder::unknown_id() const { return m->unk_id; }
const std::string &TextEncoder::name() const { return m->name; }
const std::string &TextEncoder::license() const { return m->license; }
const std::string &TextEncoder::weight_type() const { return m->weight_type; }
std::string TextEncoder::string(const std::string &key, const std::string &fallback) const { return m->str(key, fallback); }
std::vector<std::string> TextEncoder::strings(const std::string &key) const { return m->strings(key); }
int64_t TextEncoder::integer(const std::string &key) const { return m->integer(key); }

int64_t TextEncoder::integer(const std::string &key, int64_t fallback) const
{
	return m->key(key, false) < 0 ? fallback : m->integer(key);
}

std::vector<float> TextEncoder::matrix(const std::string &name, int *rows, int *cols) const
{
	return m->matrix(name, rows, cols);
}

#else // !PHON_WITH_WHISPER

struct TextEncoder::Impl {};

bool TextEncoder::available() { return false; }

TextEncoder::TextEncoder(const std::string &, int)
{
	throw std::runtime_error("This build of Phonometrica does not include the ggml runtime needed for the "
	                         "part-of-speech tagger. Rebuild with -DWITH_WHISPER=ON.");
}

TextEncoder::~TextEncoder() = default;
std::vector<int> TextEncoder::subwords(const std::string &) const { return {}; }
std::vector<float> TextEncoder::encode(const std::vector<std::vector<int>> &, const std::function<bool()> &) { return {}; }
int TextEncoder::hidden_size() const { return 0; }
int TextEncoder::max_positions() const { return 0; }
int TextEncoder::unknown_id() const { return 0; }
const std::string &TextEncoder::name() const { static std::string s; return s; }
const std::string &TextEncoder::license() const { return name(); }
const std::string &TextEncoder::weight_type() const { return name(); }
std::string TextEncoder::string(const std::string &, const std::string &fallback) const { return fallback; }
std::vector<std::string> TextEncoder::strings(const std::string &) const { return {}; }
int64_t TextEncoder::integer(const std::string &) const { return 0; }
int64_t TextEncoder::integer(const std::string &, int64_t fallback) const { return fallback; }
std::vector<float> TextEncoder::matrix(const std::string &, int *rows, int *cols) const { *rows = *cols = 0; return {}; }

#endif // PHON_WITH_WHISPER

} // namespace phonometrica
