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
 * Created: 14/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: speaker separation with a known number of speakers, after the speaker embeddings (speaker_embedder.hpp):   *
 * the speech regions are cut into windows, the embeddings of the windows are clustered into k speakers, and the       *
 * labels of the windows are turned into speaker turns. Independent of ggml and of the model, so it is compiled in     *
 * every build and tested without a model (tools/test_speaker_clustering.cpp).                                         *
 *                                                                                                                     *
 * The algorithms and their settings were chosen on the PFC conversations by tools/diarize_spike.py (functions          *
 * make_windows, capped, spectral, kmeans_pp and make_turns), which is the reference implementation; see                *
 * PLAN-diarization.md, sections 4.1, 6.3 and 6.4.                                                                     *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SPEAKER_CLUSTERING_HPP
#define PHONOMETRICA_SPEAKER_CLUSTERING_HPP

#include <span>
#include <utility>
#include <vector>
#include <phon/application/speech_detector.hpp>

namespace phonometrica {

struct SpeakerTurn
{
	double start;
	double end;
	int speaker;   // from 0
};

// Windows (start, end) in seconds, `window` long every `step` inside each speech region, the last one ending at the end
// of the region; a region no longer than `window` is one window, and regions shorter than `min_region` get none.
// Regions must be sorted and must not overlap.
std::vector<std::pair<double, double>> make_speaker_windows(const std::vector<SpeechDetector::Region> &regions,
                                                            double window, double step, double min_region = 0.4);

// Assign each of n embeddings (row-major, n x dim, L2-normalised) to one of k speakers, 0..k-1, numbered by first
// appearance. k >= n gives each embedding its own speaker; k <= 1 gives them all speaker 0. Spectral clustering of at
// most 1,000 evenly spaced embeddings (binarised p-nearest-neighbour affinity, p chosen by the eigengap at k, k-means
// on the eigenvectors), then every other embedding goes to the nearest centroid. Deterministic: the same input gives
// the same output on every platform.
std::vector<int> cluster_speakers(std::span<const float> embeddings, int dim, int k);

// Speaker turns covering the speech regions. Each 10 ms frame of a region takes the speaker with the most windows
// covering it (ties, and frames that no window covers, go to the speaker of the nearest window centre); runs shorter
// than `min_turn` are merged into the longer of their neighbours within the region; a region that no window overlaps
// takes the speaker of the window whose centre is nearest to its own. `labels` gives the speaker of each window. Turns
// are sorted, do not overlap, and may touch (a change of speaker without a pause); every region is covered exactly.
std::vector<SpeakerTurn> make_turns(const std::vector<SpeechDetector::Region> &regions,
                                    std::span<const std::pair<double, double>> windows, std::span<const int> labels,
                                    double min_turn = 0.5);

} // namespace phonometrica

#endif // PHONOMETRICA_SPEAKER_CLUSTERING_HPP
