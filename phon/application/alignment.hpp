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
 * Purpose: core of forced alignment, independent of Qt, ggml and the acoustic model. Given per-frame CTC log          *
 * posteriors for a chunk of speech (one row per 20 ms frame) and a pronunciation lattice (words with alternative      *
 * pronunciations, optional pauses), find the best path with the Viterbi algorithm and turn it into phone, pause and   *
 * word segments, then optionally move each boundary to the point of maximum spectral change nearby.                   *
 *                                                                                                                     *
 * tools/align_benchmark.py is the reference implementation of the same algorithm; keep the two in step.               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_ALIGNMENT_HPP
#define PHONOMETRICA_ALIGNMENT_HPP

#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace phonometrica::alignment {

// Frame shift of the acoustic model, and the sample rate it expects.
constexpr double frame_shift = 0.02;
constexpr int sample_rate = 16000;

// One phone of a pronunciation: its label as the user wrote it, and the model tokens that make it up (usually one,
// sometimes several, e.g. an affricate the model only knows as two tokens).
struct Phone
{
	std::string label;
	std::vector<int> tokens;

	// Other token sequences the phone may be aligned with, from a phone map (see PhoneMapper::set_override()): for
	// each occurrence, the aligner keeps whichever of `tokens` and these fits the audio best. The label stays the same.
	std::vector<std::vector<int>> alternatives;

	bool operator==(const Phone &) const = default;
};

using Pronunciation = std::vector<Phone>;

// A word to align, with one or more alternative pronunciations. An empty pronunciation makes the word optional.
struct WordEntry
{
	std::string label;

	// Index of the word of the text this entry comes from (an item of PronunciationDictionary::words() or of
	// phonemic_words()); the parts of a word that the dictionary splits (j'ai -> j' ai) share it. -1 if unknown.
	int source = -1;

	// Number of words of the text the entry covers, from `source` on: more than 1 for a multi-word expression of the
	// dictionary (parce_que for "parce que").
	int span = 1;

	std::vector<Pronunciation> pronunciations;

	// Optional log prior of each pronunciation (same length as `pronunciations`, or empty for uniform priors).
	std::vector<double> log_priors;

	// Words of a multi-word expression, if they can be aligned one by one: the lattice then offers either the
	// expression as one word, with its own pronunciations (often reduced: tout_à_fait t a f ɛ), or these words in
	// sequence, with optional pauses between them. They have no parts of their own.
	std::vector<WordEntry> parts;
};

// Directed acyclic graph whose arcs are phones, pauses or epsilon (skip) arcs. Nodes must be numbered in topological
// order: every arc goes from a lower to a higher node. Node 0 is the start, the last node the end.
class Lattice final
{
public:

	enum class Kind { Phone, Pause, Epsilon };

	struct Arc
	{
		int src = 0;
		int dst = 0;
		Kind kind = Kind::Epsilon;
		Phone phone;          // for Kind::Phone
		int word = -1;        // index in words() of the word this phone belongs to
		double weight = 0;    // log weight added when a path enters the arc (pronunciation prior)
	};

	// Build the lattice for a sequence of words, with optional pauses between words and, if `edges` is true, at the
	// start and end of the chunk. A word with parts (a multi-word expression) adds a word for the expression and one
	// for each part, so the lattice may have more words than `words`.
	static Lattice from_words(const std::vector<WordEntry> &words, bool pauses_between_words, bool pauses_at_edges);

	int add_node() { return m_nodes++; }
	// A word of the lattice, coming from words [source, source + span) of the text (-1: unknown).
	int add_word(std::string label, int source = -1, int span = 1);
	// A phone with alternatives becomes one arc per token sequence, all with the phone's label.
	void add_phone(int src, int dst, Phone phone, int word, double weight = 0);
	void add_pause(int src, int dst);
	void add_epsilon(int src, int dst);

	int node_count() const { return m_nodes; }
	const std::vector<Arc> &arcs() const { return m_arcs; }
	const std::vector<std::string> &words() const { return m_words; }

	// For each word of the lattice, the first word of the text it comes from and the number of words it covers.
	const std::vector<std::pair<int, int>> &word_sources() const { return m_sources; }

	// Smallest number of frames a path through the lattice needs (one per token).
	int min_frames() const;

private:

	void add_arc(Arc arc);

	int m_nodes = 0;
	std::vector<Arc> m_arcs;
	std::vector<std::string> m_words;
	std::vector<std::pair<int, int>> m_sources;
};


struct Params
{
	// Share of the blank stretch between the last token frame of a phone and the first token frame of the next unit
	// that goes to the phone (0: phones end right after their last token frame; 1: they run up to the next one).
	// 0.7 gave the best boundaries on the ALEC benchmark (tools/align_benchmark.py).
	double split = 0.7;

	// Constant added to every boundary, in seconds.
	double offset = 0.0;

	// Minimum duration of a pause in the Viterbi pass, in frames, and its insertion penalty (log scale).
	int pause_min_frames = 5;
	double pause_penalty = 0.0;

	// Pauses are found from the intensity of the sound, since the model's posteriors cannot tell a pause from the
	// blank frames inside a phone. A 20 ms frame is silent when its intensity is below
	//     noise floor + pause_alpha * (speech level - noise floor),
	// where the noise floor and speech level are the 10th and 95th percentiles of the frame intensities of the whole
	// recording (noise_floor_db and speech_level_db; if they are NaN, those of the chunk are used). This copes with
	// noisy recordings, in which pauses are only a few dB quieter than speech. The silence evidence s(t), in [-1, 1],
	// gives pause frames the score log P(blank) + pause_weight * s(t).
	double pause_alpha = 0.2;
	double pause_weight = 0.5;
	double noise_floor_db = std::numeric_limits<double>::quiet_NaN();
	double speech_level_db = std::numeric_limits<double>::quiet_NaN();

	// Pauses between words shorter than this (seconds) are given back to the neighbouring phones.
	double min_pause = 0.12;

	// Place the edges of pauses where the intensity (15 ms window, 5 ms steps) crosses the silence threshold, within
	// refine_window of the boundary found by the Viterbi pass, rather than at a spectral change.
	bool pause_energy_edges = true;

	// Boundary refinement: search +/- refine_window seconds around each boundary for the maximum of the spectral
	// change, weighted by a Gaussian of width refine_sigma centred on the initial boundary. The spectral change at
	// time t is the distance between the mean MFCC vectors over refine_context seconds before and after t.
	bool refine = true;
	double refine_window = 0.05;
	double refine_sigma = 0.03;
	double refine_context = 0.02;

	// Shortest phone or pause that refinement may leave, in seconds.
	double min_duration = 0.01;
};


struct Segment
{
	double start = 0;      // seconds from the start of the chunk
	double end = 0;
	bool pause = false;    // pause (or stretch before/after the speech) rather than a phone
	std::string label;     // phone label, empty for pauses
	int word = -1;         // index in Lattice::words(), or -1
	int arc = -1;          // index in Lattice::arcs(), or -1
	double confidence = 1; // geometric mean of the posterior of the phone's tokens over their frames (0..1)
};

struct WordSegment
{
	double start = 0;
	double end = 0;
	int word = -1;
	std::string label;
	double confidence = 1; // lowest confidence of the word's phones
};

struct Result
{
	// Phones and pauses, tiling [0, duration] without gaps.
	std::vector<Segment> segments;

	// Words in order (pauses are not words).
	std::vector<WordSegment> words;

	// Log score of the best path.
	double score = 0;
};


// Row-major view of log posteriors: frames x vocabulary.
struct Posteriors
{
	const float *data = nullptr;
	int frames = 0;
	int vocab = 0;

	float operator()(int t, int v) const { return data[size_t(t) * size_t(vocab) + size_t(v)]; }
};


// Align a chunk. `samples` is the chunk's audio at 16 kHz (used for pause evidence and refinement); `duration` is
// the length of the chunk in seconds. Throws std::runtime_error if the lattice cannot fit in the chunk.
Result align(const Posteriors &logp, std::span<const float> samples, const Lattice &lattice, int blank,
             const Params &params);


// --- Building blocks, exposed for testing --------------------------------------------------------------------------

// One unit on the best path: a phone arc, a pause arc, or the leading blank stretch (arc == -1).
struct PathUnit
{
	int arc = -1;
	int first = 0;        // first frame of the unit (for phones: first frame of a token state)
	int last = 0;         // last frame of the unit (for phones: last frame of a token state)
	int end = 0;          // one past the last frame of the unit, trailing blanks included
	double confidence = 1;
};

// Best path through the lattice. `silence` holds the per-frame silence evidence (see silence_evidence(); may be
// empty if the lattice has no pauses). Returns an empty vector if no path exists.
std::vector<PathUnit> viterbi(const Posteriors &logp, std::span<const double> silence, const Lattice &lattice,
                              int blank, const Params &params, double *score = nullptr);

// Intensity in dB of `frames` frames of `win` samples every `hop` samples. Frame i starts at i * hop, or, with
// `center`, is centred on it (frames are cut at the edges of the signal).
std::vector<double> frame_intensity(std::span<const float> samples, int frames, int hop, int win, bool center);

// Percentile with linear interpolation between order statistics (numpy's default), q in [0, 100].
double percentile(std::vector<double> values, double q);

// Noise floor and speech level of a recording (16 kHz samples), in dB: 10th and 95th percentiles of the intensity
// of its 20 ms frames.
std::pair<double, double> recording_levels(std::span<const float> samples);

// Per-frame silence evidence of 20 ms frames, in [-1, 1] (1: clearly below `threshold_db`).
std::vector<double> silence_evidence(std::span<const float> samples, int frames, double threshold_db);

// MFCCs c1..c12 every 5 ms (frame i is centred on i * 5 ms): pre-emphasis 0.97, 25 ms Hamming window, 512-point
// FFT, 26 mel filters from 0 to 8 kHz, log, DCT-II. Returned row-major, 12 values per frame.
std::vector<double> mfcc(std::span<const float> samples, int *nframes);

// Spectral change curve at the MFCC frame rate (see Params::refine_context).
std::vector<double> spectral_change(const std::vector<double> &cep, int nframes, int context_frames);

// Move each boundary (seconds, increasing) to the maximum of the weighted spectral change. `lo` and `hi` bound the
// result. Boundaries stay ordered and at least params.min_duration apart.
std::vector<double> refine_boundaries(const std::vector<double> &bounds, const std::vector<double> &change,
                                      double hop, const Params &params, double lo, double hi);

} // namespace phonometrica::alignment

#endif // PHONOMETRICA_ALIGNMENT_HPP
