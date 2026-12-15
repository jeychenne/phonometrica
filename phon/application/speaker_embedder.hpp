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
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: speaker embeddings for speaker separation in transcription. A speaker embedding model in GGUF format       *
 * (tools/convert_speaker_model.py) is run on ggml's CPU backend: for each window of speech, a log mel filterbank      *
 * (fbank.hpp) with its mean over the window subtracted goes through the network, and the output is L2-normalised, so  *
 * that the dot product of two embeddings is their cosine similarity. The class is named after the task rather than   *
 * the model, so that a change of model stays internal.                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SPEAKER_EMBEDDER_HPP
#define PHONOMETRICA_SPEAKER_EMBEDDER_HPP

#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include <phon/application/speaker_clustering.hpp>

namespace phonometrica {

class SpeakerEmbedder final
{
public:

	// Whether this build can run the model (requires WITH_WHISPER).
	static bool available();

	// Load a model. `threads` <= 0 uses the number of cores (at most 8). Throws std::runtime_error on failure.
	explicit SpeakerEmbedder(const std::string &path, int threads = 0);
	~SpeakerEmbedder();

	SpeakerEmbedder(const SpeakerEmbedder &) = delete;
	SpeakerEmbedder &operator=(const SpeakerEmbedder &) = delete;

	// Length of an embedding.
	int dimension() const;

	// Sample rate of the input (16 kHz).
	int sample_rate() const;

	// Window length and step for speaker separation, in seconds (from the model file).
	double window() const;
	double step() const;

	// Shortest window accepted by embed(), in samples (about 0.1 s).
	size_t min_window() const;

	// One L2-normalised embedding per window (row-major, windows.size() x dimension()). Windows are [start, end) in
	// samples of 16 kHz mono audio, with values in [-1, 1]. Windows of the same length are batched. `cancelled`, if
	// given, is polled during computation; when it returns true the function throws std::runtime_error. Throws
	// std::invalid_argument if a window is outside the samples or shorter than min_window().
	std::vector<float> embed(std::span<const float> samples, std::span<const std::pair<size_t, size_t>> windows,
	                         const std::function<bool()> &cancelled = {});

	// Model name and licence, as stored in the file (may be empty).
	const std::string &name() const;
	const std::string &license() const;

private:

	struct Impl;
	std::unique_ptr<Impl> m;
};

// Speaker turns of `k` speakers in the speech regions of 16 kHz mono samples: windows (make_speaker_windows, with the
// window and step of the model), embeddings, clustering and turns (speaker_clustering.hpp), speakers numbered by first
// appearance. Regions too short for a window take the speaker of the nearest window; if no region is long enough, all
// speech goes to speaker 0. `progress`, if given, receives the fraction done and returns false to cancel, in which case
// the function throws std::runtime_error.
std::vector<SpeakerTurn> find_speaker_turns(SpeakerEmbedder &embedder, std::span<const float> samples,
                                            const std::vector<SpeechDetector::Region> &regions, int k,
                                            double min_turn = 0.5,
                                            const std::function<bool(double)> &progress = {});

} // namespace phonometrica

#endif // PHONOMETRICA_SPEAKER_EMBEDDER_HPP
