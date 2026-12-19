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
 * Created: 04/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Pause detection with a choice of method, shared by "Find silences" and "Transcribe":                       *
 *   - Silero: the Silero VAD neural model run through whisper.cpp (only with WITH_WHISPER). Accurate on clean         *
 *     recordings with default settings, but can miss most of the speech in heavily processed (e.g. denoised) audio.   *
 *   - Intensity: Praat-style intensity threshold (SilenceDetector). Needs tuning per recording, but is robust to      *
 *     processed audio and always available.                                                                           *
 * Also builds interval layers that tile the whole sound from a list of speech regions.                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SPEECH_DETECTOR_HPP
#define PHONOMETRICA_SPEECH_DETECTOR_HPP

#include <vector>
#include <phon/string.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/silence_detector.hpp>

namespace phonometrica {

class SpeechDetector final
{
public:

	enum class Method
	{
		Silero,
		Intensity
	};

	using Region = SilenceDetector::Region;

	struct Options
	{
		Method method = Method::Silero;

		// --- Silero ---

		// Path to a ggml Silero VAD model (e.g. ggml-silero-v6.2.0.bin). Required for Silero.
		String vad_model_path;

		// Speech probability above which a frame counts as speech (0..1).
		float vad_threshold = 0.5f;

		// Speech regions shorter than this (in milliseconds) are discarded.
		int vad_min_speech_ms = 250;

		// Silences shorter than this (in milliseconds) do not end a speech region.
		int vad_min_silence_ms = 100;

		// Padding added before and after each speech region (in milliseconds).
		int vad_padding_ms = 30;

		// --- Intensity ---

		SilenceDetector::Options intensity;

		// --- Labels for the speech/silence layer ---

		String speech_label = "speech";
		String silence_label;
	};

	// Whether the Silero method is available in this build (requires WITH_WHISPER).
	static bool silero_available();

	// Detect speech regions in `sound` with the method in `opts`. Regions are sorted, merged
	// when they touch or overlap, and clamped to [0, sound.duration()]. The sound is loaded
	// if needed. Throws if the method is unavailable or the VAD model cannot be loaded.
	static std::vector<Region> find_speech_regions(Sound &sound, const Options &opts);

	// Sort, clamp to [0, duration], drop empty regions and merge touching/overlapping ones.
	static std::vector<Region> normalize(std::vector<Region> regions, double duration);

	// Total duration of the regions, in seconds.
	static double total_duration(const std::vector<Region> &regions);

	// Interval layer tiling [0, duration]: one interval per region, labelled with
	// `speech_label` (or with region_texts[i] when `region_texts` is not null), and one
	// interval labelled `silence_label` for each stretch between regions. `regions` must be
	// normalized.
	static Layer make_layer(const std::vector<Region> &regions, double duration, const String &layer_label,
	                        const String &speech_label, const String &silence_label,
	                        const Array<String> *region_texts = nullptr);

	// The rest is defined in speech_tools.cpp, shared by Speech > Find silences and the script function find_silences.

	// The Silero model of the installation (ggml-silero-v6.2.0.bin), or an empty string if it cannot be found.
	static String default_vad_model();

	// The settings the pause detection widget last saved ("pause_detection/..."), with its defaults, and the Silero
	// model of the installation.
	static Options saved_options();

	// The layer name Find silences last used ("silences" by default).
	static String saved_layer_name();

	// A new annotation bound to `sound`, with one layer of speech and silence intervals (make_layer).
	static Handle<Annotation> make_annotation(const Handle<Sound> &sound, const std::vector<Region> &regions,
	                                          const Options &opts, const String &layer_name);
};

} // namespace phonometrica

#endif // PHONOMETRICA_SPEECH_DETECTOR_HPP
