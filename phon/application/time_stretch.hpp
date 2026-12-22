/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: playback at another speed without changing the pitch (slower playback for transcription), by WSOLA        *
 * (waveform-similarity overlap-add; Verhelst & Roelands 1993). The output is made of 30 ms Hann-windowed frames of    *
 * the source, overlap-added every 15 ms; at speed s, consecutive frames are taken 15 × s ms apart in the source,      *
 * each one moved by up to ±10 ms to where its waveform best continues the previous frame, so that pitch periods line  *
 * up and the voice keeps its pitch and quality. Both channels use the alignment found on their mix.                   *
 *                                                                                                                     *
 * The stretcher works block by block in the audio callback: prepare() allocates everything on the GUI thread, and    *
 * start() and render() never allocate. The speed can change at any time (it applies from the next frame).             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_TIME_STRETCH_HPP
#define PHONOMETRICA_TIME_STRETCH_HPP

#include <atomic>
#include <cstdint>
#include <vector>

namespace phonometrica {

class Sound;

class TimeStretcher final
{
public:

	// Slowest and fastest speeds.
	static constexpr double MinSpeed = 0.25;
	static constexpr double MaxSpeed = 2.0;

	// Allocate the buffers for a sound (its sample rate and channels). To be called before playback starts.
	void prepare(const Sound *sound);

	// Start stretching the source frames [start, end) from `start`. The frames are numbered from 1, as in Sound.
	void start(int64_t start, int64_t end);

	// Speed of playback: below 1 is slower, above 1 is faster.
	void set_speed(double speed);

	double speed() const { return m_speed.load(std::memory_order_relaxed); }

	// Write up to `count` stretched frames into `left` and `right` (the same for a mono sound). Returns the number of
	// frames written, which is less than `count` only at the end of the source range.
	intptr_t render(double *left, double *right, intptr_t count);

	// Whether all of the source range has been played.
	bool finished() const { return m_finished && m_ready_begin == m_ready_end; }

	// The source frame that the next rendered frame corresponds to (where the playhead is).
	int64_t position() const;

private:

	// Read source frames [from, from + count) of the mix (and channels) into the buffers, with zeros outside the
	// source range.
	void read(int64_t from, intptr_t count, double *mix, double *left, double *right) const;

	// Add one frame to the output: the next Hs frames become ready.
	void synthesize();

	const Sound *m_sound = nullptr;
	bool m_stereo = false;

	intptr_t m_frame = 0;      // N: frame length (30 ms)
	intptr_t m_hop = 0;        // Hs: synthesis hop (N / 2)
	intptr_t m_tolerance = 0;  // Δ: largest shift of a frame (10 ms)

	std::atomic<double> m_speed { 1.0 };

	int64_t m_start = 0, m_end = 0;
	double m_nominal = 0;      // where the next frame is due in the source
	int64_t m_previous = -1;   // where the previous frame was taken
	bool m_finished = false;

	std::vector<double> m_window;
	std::vector<double> m_acc_left, m_acc_right;      // overlap-add accumulators (N frames)
	std::vector<double> m_ready_left, m_ready_right;  // output ready to be rendered (Hs frames)
	intptr_t m_ready_begin = 0, m_ready_end = 0;
	double m_ready_position = 0;                       // source position of the first ready frame
	double m_ready_step = 1;                           // source frames per ready frame

	// Work buffers: the continuation of the previous frame, the search region, the frame's channels.
	std::vector<double> m_target, m_region, m_frame_mix, m_frame_left, m_frame_right;
};

} // namespace phonometrica

#endif // PHONOMETRICA_TIME_STRETCH_HPP
