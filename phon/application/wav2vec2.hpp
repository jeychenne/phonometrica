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
 * Purpose: wav2vec2 CTC acoustic model (wav2vec2, XLS-R and HuBERT-style fine-tunes) run on the CPU through ggml,     *
 * the runtime vendored with whisper.cpp. Reads GGUF files written by tools/convert_wav2vec2.py and produces one       *
 * vector of log posteriors per 20 ms frame. Only functional when built with WITH_WHISPER (PHON_WITH_WHISPER=1);      *
 * otherwise the constructor throws.                                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_WAV2VEC2_HPP
#define PHONOMETRICA_WAV2VEC2_HPP

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace phonometrica {

class Wav2Vec2 final
{
public:

	// Whether this build can run the model (requires WITH_WHISPER).
	static bool available();

	// Load a model. `threads` <= 0 uses the number of cores (at most 8). Throws std::runtime_error on failure.
	explicit Wav2Vec2(const std::string &path, int threads = 0);
	~Wav2Vec2();

	Wav2Vec2(const Wav2Vec2 &) = delete;
	Wav2Vec2 &operator=(const Wav2Vec2 &) = delete;

	// Log posteriors (row-major, frames x vocabulary) for 16 kHz mono samples. The input is normalised to zero mean
	// and unit variance as a whole. Inputs longer than max_window() seconds are processed in overlapping windows.
	// `cancelled`, if given, is polled during computation; when it returns true the function throws.
	std::vector<float> log_posteriors(std::span<const float> samples, int *frames,
	                                  const std::function<bool()> &cancelled = {});

	// Number of output frames for an input of `n` samples.
	int frame_count(size_t n) const;

	const std::vector<std::string> &vocabulary() const;
	int blank() const;
	int sample_rate() const;

	// Model name and licence, as stored in the file (may be empty).
	const std::string &name() const;
	const std::string &license() const;

	// Storage type of the large matrices (e.g. "q8_0").
	const std::string &weight_type() const;

	double max_window() const { return m_max_window; }
	void set_max_window(double seconds) { m_max_window = seconds; }

private:

	struct Impl;
	std::unique_ptr<Impl> m;
	double m_max_window = 30.0;
};

} // namespace phonometrica

#endif // PHONOMETRICA_WAV2VEC2_HPP
