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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <phon/error.hpp>
#include <phon/application/speech_detector.hpp>
#include <phon/application/transcriber.hpp>

#if PHON_WITH_WHISPER
#include <whisper.h>
#include <phon/application/speech_cpu.hpp>
#endif

namespace phonometrica {

bool SpeechDetector::silero_available()
{
#if PHON_WITH_WHISPER
	return true;
#else
	return false;
#endif
}

#if PHON_WITH_WHISPER
static std::vector<SpeechDetector::Region> find_silero_regions(Sound &sound, const SpeechDetector::Options &opts)
{
	if (opts.vad_model_path.empty())
		throw error("No voice activity detection model was provided");

	require_speech_cpu();
	auto samples = Transcriber::prepare_samples(sound);

	whisper_vad_context_params cparams = whisper_vad_default_context_params();
	cparams.use_gpu = false;
	cparams.n_threads = 4;

	auto *vctx = whisper_vad_init_from_file_with_params(opts.vad_model_path.data(), cparams);
	if (!vctx)
		throw error("Could not load the voice activity detection model from '%'", opts.vad_model_path);

	whisper_vad_params vparams = whisper_vad_default_params();
	vparams.threshold               = opts.vad_threshold;
	vparams.min_speech_duration_ms  = opts.vad_min_speech_ms;
	vparams.min_silence_duration_ms = opts.vad_min_silence_ms;
	vparams.speech_pad_ms           = opts.vad_padding_ms;

	auto *segments = whisper_vad_segments_from_samples(vctx, vparams, samples.data(), int(samples.size()));
	if (!segments)
	{
		whisper_vad_free(vctx);
		throw error("Voice activity detection failed");
	}

	// Segment times are in units of 10 ms.
	std::vector<SpeechDetector::Region> regions;
	const int n = whisper_vad_segments_n_segments(segments);
	regions.reserve(n);
	for (int i = 0; i < n; i++)
	{
		double start = whisper_vad_segments_get_segment_t0(segments, i) / 100.0;
		double end   = whisper_vad_segments_get_segment_t1(segments, i) / 100.0;
		regions.push_back({ start, end });
	}

	whisper_vad_free_segments(segments);
	whisper_vad_free(vctx);

	return regions;
}
#endif

std::vector<SpeechDetector::Region> SpeechDetector::find_speech_regions(Sound &sound, const Options &opts)
{
	sound.open();
	std::vector<Region> regions;

	if (opts.method == Method::Intensity)
	{
		regions = SilenceDetector::find_speech_regions(sound, opts.intensity);
	}
	else
	{
#if PHON_WITH_WHISPER
		regions = find_silero_regions(sound, opts);
#else
		throw error("This build of Phonometrica does not include the Silero speech detector. "
		            "Use the intensity method instead.");
#endif
	}

	return normalize(std::move(regions), sound.duration());
}

std::vector<SpeechDetector::Region> SpeechDetector::normalize(std::vector<Region> regions, double duration)
{
	std::sort(regions.begin(), regions.end(),
	          [](const Region &a, const Region &b) { return a.start < b.start; });

	std::vector<Region> result;
	result.reserve(regions.size());

	for (auto r : regions)
	{
		r.start = std::max(r.start, 0.0);
		r.end   = std::min(r.end, duration);
		if (r.end <= r.start)
			continue;

		if (!result.empty() && r.start <= result.back().end)
			result.back().end = std::max(result.back().end, r.end);
		else
			result.push_back(r);
	}

	return result;
}

double SpeechDetector::total_duration(const std::vector<Region> &regions)
{
	double total = 0.0;
	for (auto &r : regions)
		total += r.duration();
	return total;
}

Layer SpeechDetector::make_layer(const std::vector<Region> &regions, double duration, const String &layer_label,
                                 const String &speech_label, const String &silence_label,
                                 const Array<String> *region_texts)
{
	Layer layer(layer_label, false);
	double previous_end = 0.0;

	for (size_t i = 0; i < regions.size(); i++)
	{
		const auto &r = regions[i];
		if (r.start > previous_end)
			layer.add_interval(previous_end, r.start, silence_label);

		layer.add_interval(r.start, r.end, region_texts ? (*region_texts)[intptr_t(i)] : speech_label);
		previous_end = r.end;
	}

	if (previous_end < duration)
		layer.add_interval(previous_end, duration, silence_label);

	return layer;
}

} // namespace phonometrica
