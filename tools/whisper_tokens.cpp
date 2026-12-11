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
 * Created: 11/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: speaker separation spike (PLAN-diarization.md, section 4). Runs whisper.cpp on a 16 kHz mono float32 .npy  *
 * file with the settings of Transcriber (greedy, no context, Silero VAD, token timestamps) and prints the text        *
 * tokens as tab-separated lines: segment, start, end (seconds), text. Built by hand against the vendored whisper:     *
 *                                                                                                                     *
 *   g++ -O2 -std=c++20 tools/whisper_tokens.cpp -Iphon/third_party/whisper/include                                    *
 *       -Iphon/third_party/whisper/ggml/include -L<build> -lwhisper -lggml -lggml-cpu -lggml-base -lpthread           *
 *                                                                                                                     *
 * Usage: whisper_tokens <model> <vad model> <language> <samples.npy> [threads]                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <whisper.h>

static std::vector<float> read_npy(const char *path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) { std::fprintf(stderr, "cannot open %s\n", path); std::exit(1); }
	char magic[8];
	in.read(magic, 8);
	uint32_t header_len = 0;
	if (magic[6] == 1) { uint16_t n; in.read(reinterpret_cast<char *>(&n), 2); header_len = n; }
	else in.read(reinterpret_cast<char *>(&header_len), 4);
	std::string header(header_len, '\0');
	in.read(header.data(), header_len);
	if (header.find("'<f4'") == std::string::npos) { std::fprintf(stderr, "expected float32 samples\n"); std::exit(1); }
	std::vector<float> x;
	float v;
	while (in.read(reinterpret_cast<char *>(&v), sizeof v)) x.push_back(v);
	return x;
}

static void quiet(ggml_log_level, const char *, void *) { }

int main(int argc, char **argv)
{
	if (argc < 5) { std::fprintf(stderr, "usage: whisper_tokens <model> <vad model> <language> <samples.npy> [threads]\n"); return 2; }
	whisper_log_set(quiet, nullptr);
	auto samples = read_npy(argv[4]);

	auto cparams = whisper_context_default_params();
	cparams.use_gpu = false;
	auto *ctx = whisper_init_from_file_with_params(argv[1], cparams);
	if (!ctx) { std::fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }

	auto p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
	p.n_threads = argc > 5 ? std::atoi(argv[5]) : 8;
	p.print_realtime = p.print_progress = p.print_timestamps = p.print_special = false;
	p.translate = false;
	p.single_segment = false;
	p.no_context = true;
	p.suppress_blank = true;
	p.language = argv[3];
	p.token_timestamps = true;
	p.vad = true;
	p.vad_model_path = argv[2];
	p.vad_params = whisper_vad_default_params();
	p.vad_params.threshold = 0.5f;
	p.vad_params.min_speech_duration_ms = 250;
	p.vad_params.min_silence_duration_ms = 100;
	p.vad_params.speech_pad_ms = 30;

	if (whisper_full(ctx, p, samples.data(), int(samples.size())) != 0) { std::fprintf(stderr, "whisper failed\n"); return 1; }

	const whisper_token eot = whisper_token_eot(ctx);
	for (int i = 0; i < whisper_full_n_segments(ctx); i++)
	{
		for (int j = 0; j < whisper_full_n_tokens(ctx, i); j++)
		{
			if (whisper_full_get_token_id(ctx, i, j) >= eot) continue;
			const char *txt = whisper_full_get_token_text(ctx, i, j);
			if (!txt || !*txt) continue;
			std::string t(txt);
			for (auto &c : t) if (c == '\t' || c == '\n') c = ' ';
			std::printf("%d\t%.2f\t%.2f\t%s\n", i, whisper_full_get_token_t0(ctx, i, j) / 100.0,
			            whisper_full_get_token_t1(ctx, i, j) / 100.0, t.c_str());
		}
	}
	whisper_free(ctx);
	return 0;
}
