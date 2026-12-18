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
#include <complex>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <phon/application/alignment.hpp>
#include <phon/third_party/pocketfft-cpp/pocketfft_hdronly.h>

namespace phonometrica::alignment {

//----------------------------------------------------------------------------------------------------------------------
// Lattice
//----------------------------------------------------------------------------------------------------------------------

int Lattice::add_word(std::string label, int source, int span)
{
	m_words.push_back(std::move(label));
	m_sources.emplace_back(source, span);
	return int(m_words.size()) - 1;
}

void Lattice::add_arc(Arc arc)
{
	if (arc.src < 0 || arc.dst >= m_nodes || arc.src >= arc.dst)
		throw std::invalid_argument("lattice arcs must go from a lower to a higher node");
	m_arcs.push_back(std::move(arc));
}

void Lattice::add_phone(int src, int dst, Phone phone, int word, double weight)
{
	if (phone.tokens.empty())
		throw std::invalid_argument("a phone must have at least one token");
	auto alternatives = std::move(phone.alternatives);
	phone.alternatives.clear();
	for (auto &alt : alternatives)
	{
		if (alt.empty() || alt == phone.tokens) continue;
		Arc a;
		a.src = src; a.dst = dst; a.kind = Kind::Phone; a.phone = { phone.label, std::move(alt), {} };
		a.word = word; a.weight = weight;
		add_arc(std::move(a));
	}
	Arc a;
	a.src = src; a.dst = dst; a.kind = Kind::Phone; a.phone = std::move(phone); a.word = word; a.weight = weight;
	add_arc(std::move(a));
}

void Lattice::add_pause(int src, int dst)
{
	Arc a;
	a.src = src; a.dst = dst; a.kind = Kind::Pause;
	add_arc(std::move(a));
}

void Lattice::add_epsilon(int src, int dst)
{
	Arc a;
	a.src = src; a.dst = dst; a.kind = Kind::Epsilon;
	add_arc(std::move(a));
}

Lattice Lattice::from_words(const std::vector<WordEntry> &words, bool pauses_between_words, bool pauses_at_edges)
{
	Lattice lat;
	int node = lat.add_node();

	auto optional_pause = [&]() {
		int next = lat.add_node();
		lat.add_pause(node, next);
		lat.add_epsilon(node, next);
		node = next;
	};

	// The pronunciations of one word from `start`; returns the word's end node.
	auto add_entry = [&](const WordEntry &entry, int start) -> int {
		if (entry.pronunciations.empty())
			throw std::invalid_argument("word '" + entry.label + "' has no pronunciation");
		const int word = lat.add_word(entry.label, entry.source, entry.span);

		// Intermediate nodes of every variant come before the word's end node, so that node numbers stay in
		// topological order. Arcs into the end node are added once it exists.
		struct Pending { int src; Phone phone; bool epsilon; double weight; };
		std::vector<Pending> pending;

		for (size_t v = 0; v < entry.pronunciations.size(); v++)
		{
			const auto &pron = entry.pronunciations[v];
			const double prior = (v < entry.log_priors.size()) ? entry.log_priors[v] : 0.0;
			if (pron.empty())
			{
				pending.push_back({ start, {}, true, 0.0 });
				continue;
			}
			int prev = start;
			for (size_t i = 0; i + 1 < pron.size(); i++)
			{
				int next = lat.add_node();
				lat.add_phone(prev, next, pron[i], word, i == 0 ? prior : 0.0);
				prev = next;
			}
			pending.push_back({ prev, pron.back(), false, pron.size() == 1 ? prior : 0.0 });
		}

		const int end = lat.add_node();
		for (auto &p : pending)
		{
			if (p.epsilon)
				lat.add_epsilon(p.src, end);
			else
				lat.add_phone(p.src, end, std::move(p.phone), word, p.weight);
		}
		return end;
	};

	if (pauses_at_edges)
		optional_pause();

	for (size_t w = 0; w < words.size(); w++)
	{
		const auto &entry = words[w];
		if (w > 0 && pauses_between_words)
			optional_pause();

		if (entry.parts.empty())
		{
			node = add_entry(entry, node);
			continue;
		}

		// A multi-word expression: the expression as one word, or its words one by one.
		const int start = node;
		const int whole = add_entry(entry, start);
		for (size_t k = 0; k < entry.parts.size(); k++)
		{
			if (k > 0 && pauses_between_words)
				optional_pause();
			node = add_entry(entry.parts[k], node);
		}
		const int end = lat.add_node();
		lat.add_epsilon(whole, end);
		lat.add_epsilon(node, end);
		node = end;
	}

	if (pauses_at_edges)
		optional_pause();

	return lat;
}

int Lattice::min_frames() const
{
	const int inf = std::numeric_limits<int>::max() / 2;
	std::vector<int> best(size_t(m_nodes), inf);
	if (m_nodes == 0) return 0;
	best[0] = 0;
	// Arcs may be stored in any order, but nodes are topologically numbered: relax by source node.
	std::vector<std::vector<const Arc *>> out(static_cast<size_t>(m_nodes));
	for (auto &a : m_arcs) out[size_t(a.src)].push_back(&a);
	for (int n = 0; n < m_nodes; n++)
	{
		if (best[size_t(n)] >= inf) continue;
		for (auto *a : out[size_t(n)])
		{
			int cost = (a->kind == Kind::Phone) ? int(a->phone.tokens.size()) : 0;
			best[size_t(a->dst)] = std::min(best[size_t(a->dst)], best[size_t(n)] + cost);
		}
	}
	return best.back();
}


//----------------------------------------------------------------------------------------------------------------------
// Viterbi
//----------------------------------------------------------------------------------------------------------------------

namespace {

enum class StateKind : uint8_t { Token, Blank, Pause, Init };

struct State
{
	StateKind kind;
	int arc;
	int token;
};

struct Link
{
	int from;
	double weight;
};

// End point of an arc that can lead into another arc: the state, and the token it emits if it is a token state
// (two identical tokens in a row must be separated by a blank, as in CTC).
struct Exit
{
	int state;
	int token;   // -1 unless a token state
};

} // namespace

std::vector<PathUnit> viterbi(const Posteriors &logp, std::span<const double> silence, const Lattice &lattice,
                              int blank, const Params &params, double *score)
{
	const int T = logp.frames;
	const auto &arcs = lattice.arcs();
	const int nnodes = lattice.node_count();
	if (T <= 0 || nnodes == 0)
		return {};

	std::vector<State> states;
	std::vector<std::vector<Link>> preds;

	auto add_state = [&](StateKind kind, int arc, int token) {
		states.push_back({ kind, arc, token });
		preds.emplace_back();
		return int(states.size()) - 1;
	};
	auto link = [&](int from, int to, double w = 0.0) { preds[size_t(to)].push_back({ from, w }); };

	const int init = add_state(StateKind::Init, -1, blank);
	link(init, init);

	std::vector<std::vector<Exit>> entries(arcs.size()), exits(arcs.size());

	for (size_t ai = 0; ai < arcs.size(); ai++)
	{
		const auto &a = arcs[ai];
		if (a.kind == Lattice::Kind::Phone)
		{
			int prev_tok = -1, prev_blk = -1;
			const auto &tokens = a.phone.tokens;
			for (size_t j = 0; j < tokens.size(); j++)
			{
				int tok = add_state(StateKind::Token, int(ai), tokens[j]);
				int blk = add_state(StateKind::Blank, int(ai), blank);
				link(tok, tok);
				link(blk, blk);
				link(tok, blk);
				if (j > 0)
				{
					link(prev_blk, tok);
					if (tokens[j - 1] != tokens[j])
						link(prev_tok, tok);
				}
				prev_tok = tok; prev_blk = blk;
			}
			entries[ai].push_back({ prev_tok - 2 * (int(tokens.size()) - 1), tokens.front() });
			exits[ai].push_back({ prev_tok, tokens.back() });
			exits[ai].push_back({ prev_blk, -1 });
		}
		else if (a.kind == Lattice::Kind::Pause)
		{
			const int n = std::clamp(params.pause_min_frames, 1, 1000);
			int first = -1, prev = -1;
			for (int j = 0; j < n; j++)
			{
				int s = add_state(StateKind::Pause, int(ai), blank);
				if (prev >= 0) link(prev, s); else first = s;
				prev = s;
			}
			link(prev, prev);
			entries[ai].push_back({ first, -1 });
			exits[ai].push_back({ prev, -1 });
		}
	}

	// Connect arcs through the nodes. node_in[n] lists the states a path can be in just before leaving node n;
	// epsilon arcs carry these sets forward. at_start[n] is true if node n can be reached without consuming any frame.
	std::vector<std::vector<Exit>> node_in(static_cast<size_t>(nnodes));
	std::vector<char> at_start(size_t(nnodes), 0);
	node_in[0].push_back({ init, -1 });
	at_start[0] = 1;

	std::vector<std::vector<int>> out(static_cast<size_t>(nnodes));
	for (size_t ai = 0; ai < arcs.size(); ai++)
		out[size_t(arcs[ai].src)].push_back(int(ai));

	std::vector<char> is_start(states.size(), 0);
	is_start[size_t(init)] = 1;

	for (int n = 0; n < nnodes; n++)
	{
		for (int ai : out[size_t(n)])
		{
			const auto &a = arcs[size_t(ai)];
			auto &dst = node_in[size_t(a.dst)];
			if (a.kind == Lattice::Kind::Epsilon)
			{
				dst.insert(dst.end(), node_in[size_t(n)].begin(), node_in[size_t(n)].end());
				if (at_start[size_t(n)]) at_start[size_t(a.dst)] = 1;
				continue;
			}
			dst.insert(dst.end(), exits[size_t(ai)].begin(), exits[size_t(ai)].end());
			const double w = (a.kind == Lattice::Kind::Pause) ? -params.pause_penalty : a.weight;
			for (auto &e : entries[size_t(ai)])
			{
				if (at_start[size_t(n)]) is_start[size_t(e.state)] = 1;
				for (auto &p : node_in[size_t(n)])
				{
					if (e.token >= 0 && p.token == e.token)
						continue;
					link(p.state, e.state, w);
				}
			}
		}
	}

	std::vector<char> is_final(states.size(), 0);
	bool any_final = false;
	for (auto &p : node_in.back())
	{
		if (p.state != init || at_start.back()) { is_final[size_t(p.state)] = 1; any_final = true; }
	}
	if (!any_final)
		return {};

	// Flatten predecessor lists.
	const int S = int(states.size());
	std::vector<int> pred_offset(size_t(S) + 1, 0);
	for (int s = 0; s < S; s++) pred_offset[size_t(s) + 1] = pred_offset[size_t(s)] + int(preds[size_t(s)].size());
	std::vector<Link> pred_list;
	pred_list.reserve(size_t(pred_offset.back()));
	for (auto &p : preds) pred_list.insert(pred_list.end(), p.begin(), p.end());
	preds.clear();

	const bool use_silence = !silence.empty();
	auto emission = [&](int t, int s) -> double {
		const auto &st = states[size_t(s)];
		double e = logp(t, st.token);
		if (st.kind == StateKind::Pause && use_silence)
			e += params.pause_weight * silence[size_t(t)];
		return e;
	};

	const double NEG = -1e30;
	std::vector<double> delta(size_t(S), NEG), next(size_t(S), NEG);
	std::vector<int32_t> back(size_t(T) * size_t(S), -1);

	for (int s = 0; s < S; s++)
		if (is_start[size_t(s)]) delta[size_t(s)] = emission(0, s);

	for (int t = 1; t < T; t++)
	{
		int32_t *bt = back.data() + size_t(t) * size_t(S);
		for (int s = 0; s < S; s++)
		{
			double best = NEG;
			int arg = -1;
			for (int k = pred_offset[size_t(s)]; k < pred_offset[size_t(s) + 1]; k++)
			{
				const auto &l = pred_list[size_t(k)];
				double v = delta[size_t(l.from)] + l.weight;
				if (v > best) { best = v; arg = l.from; }
			}
			if (arg < 0 || best <= NEG / 2)
			{
				next[size_t(s)] = NEG;
				continue;
			}
			next[size_t(s)] = best + emission(t, s);
			bt[s] = arg;
		}
		std::swap(delta, next);
	}

	int s_best = -1;
	double best = NEG;
	for (int s = 0; s < S; s++)
	{
		if (is_final[size_t(s)] && delta[size_t(s)] > best) { best = delta[size_t(s)]; s_best = s; }
	}
	if (s_best < 0 || best <= NEG / 2)
		return {};
	if (score) *score = best;

	std::vector<int> path(static_cast<size_t>(T));
	for (int t = T - 1, s = s_best; t >= 0; t--)
	{
		path[size_t(t)] = s;
		if (t > 0) s = back[size_t(t) * size_t(S) + size_t(s)];
	}

	// Group frames into units (each arc is visited at most once since the lattice is acyclic).
	std::vector<PathUnit> units;
	std::vector<double> sum_lp;
	std::vector<int> n_tok;
	for (int t = 0; t < T; t++)
	{
		const auto &st = states[size_t(path[size_t(t)])];
		if (units.empty() || units.back().arc != st.arc)
		{
			PathUnit u;
			u.arc = st.arc;
			u.first = -1;
			u.last = t;
			units.push_back(u);
			sum_lp.push_back(0);
			n_tok.push_back(0);
		}
		auto &u = units.back();
		u.end = t + 1;
		if (st.kind == StateKind::Token)
		{
			if (u.first < 0) u.first = t;
			u.last = t;
			sum_lp.back() += logp(t, st.token);
			n_tok.back()++;
		}
		else if (st.kind != StateKind::Blank)
		{
			if (u.first < 0) u.first = t;
			u.last = t;
		}
	}
	for (size_t i = 0; i < units.size(); i++)
	{
		if (units[i].first < 0) units[i].first = units[i].last;
		units[i].confidence = n_tok[i] > 0 ? std::exp(sum_lp[i] / n_tok[i]) : 1.0;
	}

	return units;
}


//----------------------------------------------------------------------------------------------------------------------
// Pause evidence
//----------------------------------------------------------------------------------------------------------------------

std::vector<double> frame_intensity(std::span<const float> samples, int frames, int hop, int win, bool center)
{
	std::vector<double> db(size_t(std::max(frames, 0)));
	for (int i = 0; i < frames; i++)
	{
		long start = long(i) * hop - (center ? win / 2 : 0);
		size_t a = size_t(std::max(0L, start));
		size_t b = std::min(samples.size(), a + size_t(win));
		double sum = 0;
		for (size_t k = a; k < b; k++) sum += double(samples[k]) * double(samples[k]);
		db[size_t(i)] = (b > a) ? 10.0 * std::log10(sum / double(b - a) + 1e-10) : -100.0;
	}
	return db;
}

double percentile(std::vector<double> values, double q)
{
	if (values.empty()) return 0.0;
	std::sort(values.begin(), values.end());
	double pos = q / 100.0 * double(values.size() - 1);
	size_t lo = size_t(std::floor(pos));
	size_t hi = std::min(lo + 1, values.size() - 1);
	return values[lo] + (pos - double(lo)) * (values[hi] - values[lo]);
}

std::pair<double, double> recording_levels(std::span<const float> samples)
{
	auto db = frame_intensity(samples, int(samples.size() / 320), 320, 400, false);
	if (db.empty()) db = frame_intensity(samples, 1, 320, 400, false);
	return { percentile(db, 10), percentile(db, 95) };
}

std::vector<double> silence_evidence(std::span<const float> samples, int frames, double threshold_db)
{
	auto db = frame_intensity(samples, frames, 320, 400, false);
	for (auto &v : db)
		v = std::tanh(0.5 * std::clamp((threshold_db - v) / 3.0, -10.0, 10.0));
	return db;
}


//----------------------------------------------------------------------------------------------------------------------
// Spectral change and boundary refinement
//----------------------------------------------------------------------------------------------------------------------

std::vector<double> mfcc(std::span<const float> samples, int *nframes)
{
	constexpr int hop = 80, win = 400, nfft = 512, nfilt = 26, ncep = 12;
	const size_t n = samples.size();
	const int nfr = int(n / hop) + 1;
	if (nframes) *nframes = nfr;

	// Pre-emphasis, padded with win/2 zeros before (so that frame i is centred on sample i * hop) and win after.
	std::vector<double> pad(size_t(win / 2) + n + size_t(win), 0.0);
	for (size_t i = 0; i < n; i++)
		pad[size_t(win / 2) + i] = (i == 0) ? samples[0] : double(samples[i]) - 0.97 * double(samples[i - 1]);

	std::vector<double> window(win);
	for (int i = 0; i < win; i++)
		window[size_t(i)] = 0.54 - 0.46 * std::cos(2.0 * M_PI * i / (win - 1));

	// Mel filterbank.
	auto hz2mel = [](double f) { return 2595.0 * std::log10(1.0 + f / 700.0); };
	auto mel2hz = [](double m) { return 700.0 * (std::pow(10.0, m / 2595.0) - 1.0); };
	const int nbins = nfft / 2 + 1;
	std::vector<double> bins(nfilt + 2);
	const double mel_max = hz2mel(sample_rate / 2.0);
	for (int i = 0; i < nfilt + 2; i++)
		bins[size_t(i)] = mel2hz(mel_max * i / (nfilt + 1)) / (sample_rate / 2.0) * (nfft / 2);
	std::vector<double> fb(size_t(nfilt) * nbins, 0.0);
	for (int m = 1; m <= nfilt; m++)
	{
		double l = bins[size_t(m - 1)], c = bins[size_t(m)], r = bins[size_t(m + 1)];
		for (int k = 0; k < nbins; k++)
		{
			double up = (k - l) / (c - l), down = (r - k) / (r - c);
			fb[size_t(m - 1) * nbins + size_t(k)] = std::max(0.0, std::min(up, down));
		}
	}
	std::vector<double> dct(size_t(ncep) * nfilt);
	for (int c = 0; c < ncep; c++)
		for (int j = 0; j < nfilt; j++)
			dct[size_t(c) * nfilt + size_t(j)] = std::cos(M_PI / nfilt * (j + 0.5) * (c + 1));

	std::vector<double> cep(size_t(nfr) * ncep);
	std::vector<double> frame(nfft);
	std::vector<std::complex<double>> spec(static_cast<size_t>(nbins));
	std::vector<double> energies(nfilt);
	const pocketfft::shape_t shape{ size_t(nfft) };
	const pocketfft::stride_t stride_in{ sizeof(double) }, stride_out{ sizeof(std::complex<double>) };

	for (int f = 0; f < nfr; f++)
	{
		std::fill(frame.begin(), frame.end(), 0.0);
		const size_t a = size_t(f) * hop;
		for (int i = 0; i < win; i++)
			frame[size_t(i)] = pad[a + size_t(i)] * window[size_t(i)];
		pocketfft::r2c(shape, stride_in, stride_out, 0, pocketfft::FORWARD, frame.data(), spec.data(), 1.0);
		for (int m = 0; m < nfilt; m++)
		{
			double e = 0;
			const double *w = fb.data() + size_t(m) * nbins;
			for (int k = 0; k < nbins; k++)
				if (w[k] > 0) e += w[k] * std::norm(spec[size_t(k)]);
			energies[size_t(m)] = std::log(e + 1e-10);
		}
		for (int c = 0; c < ncep; c++)
		{
			double v = 0;
			for (int j = 0; j < nfilt; j++) v += energies[size_t(j)] * dct[size_t(c) * nfilt + size_t(j)];
			cep[size_t(f) * ncep + size_t(c)] = v;
		}
	}
	return cep;
}

std::vector<double> spectral_change(const std::vector<double> &cep, int nframes, int context_frames)
{
	if (nframes <= 0) return {};
	const int dim = int(cep.size() / size_t(nframes));
	std::vector<double> cs((size_t(nframes) + 1) * dim, 0.0);
	for (int i = 0; i < nframes; i++)
		for (int d = 0; d < dim; d++)
			cs[(size_t(i) + 1) * dim + d] = cs[size_t(i) * dim + d] + cep[size_t(i) * dim + d];

	std::vector<double> D(size_t(nframes), 0.0);
	const int c = std::max(1, context_frames);
	for (int i = 0; i < nframes; i++)
	{
		int a0 = std::max(0, i - c), a1 = i, b0 = i, b1 = std::min(nframes, i + c);
		if (a1 - a0 < 1 || b1 - b0 < 1) continue;
		double sum = 0;
		for (int d = 0; d < dim; d++)
		{
			double ma = (cs[size_t(a1) * dim + d] - cs[size_t(a0) * dim + d]) / (a1 - a0);
			double mb = (cs[size_t(b1) * dim + d] - cs[size_t(b0) * dim + d]) / (b1 - b0);
			sum += (ma - mb) * (ma - mb);
		}
		D[size_t(i)] = std::sqrt(sum);
	}
	return D;
}

std::vector<double> refine_boundaries(const std::vector<double> &bounds, const std::vector<double> &change,
                                      double hop, const Params &params, double lo, double hi)
{
	std::vector<double> out = bounds;
	for (size_t i = 0; i < bounds.size(); i++)
	{
		const double b = bounds[i];
		double left = (i > 0) ? out[i - 1] + params.min_duration : lo;
		double right = (i + 1 < bounds.size()) ? bounds[i + 1] - params.min_duration : hi;
		double a = std::max(left, b - params.refine_window);
		double z = std::min(right, b + params.refine_window);
		if (z <= a) continue;
		long i0 = long(std::ceil(a / hop + 0.5 - 1e-9)), i1 = long(std::floor(z / hop + 0.5 + 1e-9));
		double best = -1.0, bt = b;
		for (long j = i0; j <= i1; j++)
		{
			if (j < 0 || j >= long(change.size())) continue;
			// change[j] compares the frames before frame j with frame j and those after it: the change lies
			// half a frame before frame j's centre.
			double t = (double(j) - 0.5) * hop;
			double u = (t - b) / params.refine_sigma;
			double w = change[size_t(j)] * std::exp(-0.5 * u * u);
			if (w > best) { best = w; bt = t; }
		}
		out[i] = bt;
	}
	return out;
}


//----------------------------------------------------------------------------------------------------------------------
// Alignment of a chunk
//----------------------------------------------------------------------------------------------------------------------

Result align(const Posteriors &logp, std::span<const float> samples, const Lattice &lattice, int blank,
             const Params &params)
{
	const int T = logp.frames;
	if (lattice.min_frames() > T)
		throw std::runtime_error("the stretch of speech is too short for its transcription");

	bool has_pause = false;
	for (auto &a : lattice.arcs())
		if (a.kind == Lattice::Kind::Pause) { has_pause = true; break; }

	// Silence threshold, from the levels of the whole recording when the caller gives them.
	double floor_db = params.noise_floor_db, speech_db = params.speech_level_db;
	if (std::isnan(floor_db) || std::isnan(speech_db))
		std::tie(floor_db, speech_db) = recording_levels(samples);
	const double threshold = floor_db + params.pause_alpha * (speech_db - floor_db);

	std::vector<double> silence;
	if (has_pause)
		silence = silence_evidence(samples, T, threshold);

	Result result;
	auto units = viterbi(logp, silence, lattice, blank, params, &result.score);
	if (units.empty())
		throw std::runtime_error("no alignment was found for this transcription");

	const auto &arcs = lattice.arcs();
	auto is_phone = [&](const PathUnit &u) { return u.arc >= 0 && arcs[size_t(u.arc)].kind == Lattice::Kind::Phone; };

	// Boundary before each unit, in frames (fractional).
	std::vector<double> bounds(units.size(), 0.0);
	for (size_t i = 1; i < units.size(); i++)
	{
		const auto &p = units[i - 1];
		const auto &u = units[i];
		if (p.arc < 0)                        // leading blank stretch
			bounds[i] = params.split * u.first;
		else if (is_phone(p))
		{
			double gap_start = p.last + 1, gap_end = u.first;
			bounds[i] = gap_start + params.split * (gap_end - gap_start);
		}
		else                                  // pause
			bounds[i] = u.first;
	}

	const double duration = double(samples.size()) / sample_rate;
	auto to_time = [&](double frame) { return std::clamp(frame * frame_shift + params.offset, 0.0, duration); };

	auto &segs = result.segments;
	for (size_t i = 0; i < units.size(); i++)
	{
		const auto &u = units[i];
		if (u.arc < 0) continue;
		double end;
		if (i + 1 < units.size())
			end = bounds[i + 1];
		else if (is_phone(u))
			end = u.last + 1 + params.split * (T - u.last - 1);
		else
			end = T;

		Segment s;
		s.start = to_time(bounds[i]);
		s.end = to_time(end);
		s.arc = u.arc;
		if (is_phone(u))
		{
			const auto &a = arcs[size_t(u.arc)];
			s.label = a.phone.label;
			s.word = a.word;
			s.confidence = u.confidence;
		}
		else
		{
			s.pause = true;
		}
		segs.push_back(std::move(s));
	}

	// Tile [0, duration]: stretches before the first unit and after the last one are pauses, unless they are
	// shorter than a frame, in which case the neighbouring unit absorbs them.
	if (segs.empty())
		throw std::runtime_error("no alignment was found for this transcription");
	if (segs.front().start > 0)
	{
		if (segs.front().start < frame_shift) segs.front().start = 0;
		else { Segment p; p.pause = true; p.end = segs.front().start; segs.insert(segs.begin(), p); }
	}
	if (segs.back().end < duration)
	{
		if (duration - segs.back().end < frame_shift) segs.back().end = duration;
		else { Segment p; p.pause = true; p.start = segs.back().end; p.end = duration; segs.push_back(p); }
	}
	for (size_t i = 0; i + 1 < segs.size(); i++)
	{
		double b = std::max(segs[i].start, segs[i].end);
		segs[i].end = b;
		segs[i + 1].start = b;
	}
	segs.back().end = duration;

	// Merge adjacent pauses (e.g. the stretch before the first token and an optional pause at the start).
	for (size_t i = 1; i < segs.size();)
	{
		if (segs[i].pause && segs[i - 1].pause) { segs[i - 1].end = segs[i].end; segs.erase(segs.begin() + long(i)); }
		else i++;
	}

	// Pauses between words shorter than min_pause go back to their neighbours (split in the middle).
	if (params.min_pause > 0)
	{
		for (size_t i = 1; i + 1 < segs.size();)
		{
			if (segs[i].pause && segs[i].end - segs[i].start < params.min_pause)
			{
				const double mid = (segs[i].start + segs[i].end) / 2;
				segs[i - 1].end = mid;
				segs[i + 1].start = mid;
				segs.erase(segs.begin() + long(i));
			}
			else i++;
		}
	}

	std::vector<double> inner;
	for (size_t i = 0; i + 1 < segs.size(); i++) inner.push_back(segs[i].end);
	std::vector<double> moved = inner;

	if (params.refine && !inner.empty())
	{
		int nfr = 0;
		auto cep = mfcc(samples, &nfr);
		int ctx = std::max(1, int(std::lround(params.refine_context / 0.005)));
		auto change = spectral_change(cep, nfr, ctx);
		moved = refine_boundaries(inner, change, 0.005, params, 0.0, duration);
	}

	bool any_pause = false;
	for (auto &s : segs) any_pause = any_pause || s.pause;

	if (params.pause_energy_edges && any_pause && !inner.empty())
	{
		// Each edge of a pause goes where the intensity crosses the silence threshold (downwards at the start of a
		// pause, upwards at its end), nearest to the boundary of the Viterbi pass and within refine_window of it;
		// without a crossing, that boundary is kept.
		const double hop = 0.005;
		const int n5 = int(samples.size() / 80) + 1;
		auto db5 = frame_intensity(samples, n5, 80, 240, true);
		for (size_t i = 0; i < inner.size(); i++)
		{
			const bool left_pause = segs[i].pause, right_pause = segs[i + 1].pause;
			if (!left_pause && !right_pause) continue;
			const double b = inner[i];
			const double lo = std::max(0.0, b - params.refine_window), hi = std::min(duration, b + params.refine_window);
			const int j0 = std::max(1, int(std::ceil(lo / hop - 1e-9)));
			const int j1 = std::min(n5 - 1, int(std::floor(hi / hop + 1e-9)));
			bool found = false;
			double best = b;
			for (int j = j0; j <= j1; j++)
			{
				const double prev = db5[size_t(j - 1)], cur = db5[size_t(j)];
				const bool crossing = (right_pause && prev >= threshold && threshold > cur) ||
				                      (left_pause && !right_pause && prev < threshold && threshold <= cur);
				if (!crossing) continue;
				const double c = j * hop;
				if (!found || std::fabs(c - b) < std::fabs(best - b)) { best = c; found = true; }
			}
			moved[i] = found ? best : b;
		}
		for (size_t i = 0; i < moved.size(); i++)
		{
			const double lo = (i > 0) ? moved[i - 1] + params.min_duration : 0.0;
			const double hi = ((i + 1 < inner.size()) ? inner[i + 1] : duration) - params.min_duration;
			moved[i] = std::min(std::max(moved[i], lo), std::max(lo, hi));
		}
	}

	for (size_t i = 0; i < moved.size(); i++)
	{
		segs[i].end = moved[i];
		segs[i + 1].start = moved[i];
	}

	// Words: from the start of their first phone to the end of their last one.
	for (auto &s : segs)
	{
		if (s.pause || s.word < 0) continue;
		auto &words = result.words;
		if (words.empty() || words.back().word != s.word)
		{
			WordSegment w;
			w.word = s.word;
			w.label = lattice.words()[size_t(s.word)];
			w.start = s.start;
			w.confidence = s.confidence;
			words.push_back(std::move(w));
		}
		words.back().end = s.end;
		words.back().confidence = std::min(words.back().confidence, s.confidence);
	}

	return result;
}

} // namespace phonometrica::alignment
