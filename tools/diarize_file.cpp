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
 * Purpose: headless speaker separation of one sound file, through the same code as the user interface. Development   *
 * tool, not run by ctest (it needs models). Two modes:                                                                *
 *                                                                                                                     *
 *     diarize_file SPEAKER.gguf SOUND K OUT.tsv --regions REGIONS [--crop START END] [--threads N]                     *
 *                                                                                                                     *
 * Speaker turns (find_speaker_turns) in the speech regions of REGIONS (float64 pairs, seconds, relative to the start   *
 * of the crop, as written by `tools/diarize_spike.py dump`), written to OUT.tsv as start, end, speaker (relative       *
 * times), which `diarize_spike.py eval --cpp-turns` scores. The samples come from Transcriber::prepare_samples.        *
 *                                                                                                                     *
 *     diarize_file SPEAKER.gguf SOUND K OUT.TextGrid --whisper MODEL --vad VAD [--language L] [--threads N]           *
 *                  [--no-hesitations]                                                                                 *
 *                                                                                                                     *
 * Full transcription with K speakers (Transcriber, Silero pause detection): writes the speaker layers and the pause   *
 * layer as a TextGrid and reports the time of the transcription and of the speaker separation.                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/project.hpp>
#include <phon/application/sound.hpp>
#include <phon/application/speaker_embedder.hpp>
#include <phon/application/transcriber.hpp>

using namespace phonometrica;

static std::vector<double> read_doubles(const std::string &path)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	if (!in)
		throw std::runtime_error("cannot read " + path);
	std::vector<double> out(size_t(in.tellg()) / sizeof(double));
	in.seekg(0);
	in.read(reinterpret_cast<char *>(out.data()), std::streamsize(out.size() * sizeof(double)));
	return out;
}

static double seconds_since(std::chrono::steady_clock::time_point t0)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

int main(int argc, char **argv)
{
	if (argc < 7)
	{
		std::fprintf(stderr, "usage: diarize_file SPEAKER.gguf SOUND K OUT.tsv --regions REGIONS [--crop START END] "
		                     "[--threads N]\n"
		                     "       diarize_file SPEAKER.gguf SOUND K OUT.TextGrid --whisper MODEL --vad VAD "
		                     "[--language L] [--threads N] [--no-hesitations]\n");
		return 2;
	}
	const std::string speaker_model = argv[1], sound_path = argv[2], out_path = argv[4];
	const int k = std::atoi(argv[3]);
	std::string regions_path, whisper_model, vad_model, language = "fr";
	double crop_start = 0, crop_end = -1;
	int threads = 0;
	bool hesitations = true;
	for (int i = 5; i < argc; i++)
	{
		std::string a = argv[i];
		if (a == "--regions" && i + 1 < argc) regions_path = argv[++i];
		else if (a == "--crop" && i + 2 < argc) { crop_start = std::atof(argv[++i]); crop_end = std::atof(argv[++i]); }
		else if (a == "--threads" && i + 1 < argc) threads = std::atoi(argv[++i]);
		else if (a == "--whisper" && i + 1 < argc) whisper_model = argv[++i];
		else if (a == "--vad" && i + 1 < argc) vad_model = argv[++i];
		else if (a == "--language" && i + 1 < argc) language = argv[++i];
		else if (a == "--no-hesitations") hesitations = false;
		else { std::fprintf(stderr, "unknown argument %s\n", a.c_str()); return 2; }
	}

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	try
	{
		auto sound = Handle<Sound>::make(nullptr, String(sound_path));
		sound->open();

		if (!regions_path.empty())
		{
			auto t0 = std::chrono::steady_clock::now();
			auto all = Transcriber::prepare_samples(*sound);
			const auto first = size_t(std::max(0.0, crop_start) * 16000.0);
			const auto last = crop_end < 0 ? size_t(all.size()) : std::min(size_t(all.size()), size_t(crop_end * 16000.0));
			std::span<const float> samples(all.data() + first, last - first);
			auto raw = read_doubles(regions_path);
			std::vector<SpeechDetector::Region> regions;
			for (size_t i = 0; i + 1 < raw.size(); i += 2)
				regions.push_back({ raw[i], raw[i + 1] });
			const double prep = seconds_since(t0);

			t0 = std::chrono::steady_clock::now();
			SpeakerEmbedder embedder(speaker_model, threads);
			auto turns = find_speaker_turns(embedder, samples, regions, k);
			const double sep = seconds_since(t0);

			std::ofstream out(out_path);
			for (auto &t : turns)
				out << t.start << '\t' << t.end << '\t' << t.speaker << '\n';
			std::printf("%s: %.0f s of audio, %zu regions, %zu turns; samples %.1f s, speakers %.1f s\n",
			            sound_path.c_str(), double(samples.size()) / 16000.0, regions.size(), turns.size(), prep, sep);
			return 0;
		}

		if (whisper_model.empty() || vad_model.empty())
		{
			std::fprintf(stderr, "give --regions, or --whisper and --vad\n");
			return 2;
		}
		Transcriber::Options opts;
		opts.model_path = String(whisper_model);
		opts.language = String(language);
		opts.keep_hesitations = hesitations;
		opts.n_threads = threads;
		opts.detect_pauses = true;
		opts.pauses.method = SpeechDetector::Method::Silero;
		opts.pauses.vad_model_path = String(vad_model);
		opts.pause_layer = true;
		opts.n_speakers = k;
		opts.speaker_model_path = String(speaker_model);

		Transcriber transcriber;
		auto t0 = std::chrono::steady_clock::now();
		double separation_start = -1;
		transcriber.transcribe(*sound, opts, [&](int percent, const String &) {
			if (percent >= 90 && separation_start < 0)
				separation_start = seconds_since(t0);
			return true;
		});
		const double total = seconds_since(t0);

		auto annot = Handle<Annotation>::make();
		annot->set_sound(sound, false);
		for (auto &layer : transcriber.speaker_layers())
			annot->append_layer(layer);
		if (transcriber.has_pause_layer())
			annot->append_layer(transcriber.pause_layer());
		annot->write_as_textgrid(String(out_path));

		auto &st = transcriber.last_stats();
		std::printf("%s: %.0f s of audio, %d speech regions (%.0f s); speech per speaker:", sound_path.c_str(),
		            sound->duration(), st.speech_regions, st.speech_duration);
		for (double d : st.speaker_durations)
			std::printf(" %.0f s", d);
		std::printf("\ntime: %.1f s in all, of which speaker separation %.1f s (%.1f %% of the transcription)\n", total,
		            total - separation_start, 100 * (total - separation_start) / std::max(1e-9, separation_start));
	}
	catch (std::exception &e)
	{
		std::fprintf(stderr, "error: %s\n", e.what());
		return 1;
	}
	return 0;
}
