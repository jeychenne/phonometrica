/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Purpose: check the ggml port of wav2vec2 (phon/application/wav2vec2.cpp) against PyTorch, frame by frame.           *
 *                                                                                                                     *
 *     test_wav2vec2 MODEL.gguf REFDIR [max_window_seconds]                                                            *
 *                                                                                                                     *
 * REFDIR is written by tools/wav2vec2_reference.py. For each sound, prints the largest absolute difference of the     *
 * log posteriors (over all entries, and over entries whose reference log posterior is above -5, i.e. tokens with a    *
 * posterior above 0.7%), the largest difference of the posteriors themselves, the share of frames whose most likely   *
 * token agrees, and the speed. Not run by ctest: it needs the model and the reference files.                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#include <phon/application/wav2vec2.hpp>

using namespace phonometrica;

template<class T>
static std::vector<T> read_raw(const std::string &path)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	if (!in) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); std::exit(2); }
	auto size = size_t(in.tellg());
	in.seekg(0);
	std::vector<T> v(size / sizeof(T));
	in.read(reinterpret_cast<char *>(v.data()), std::streamsize(v.size() * sizeof(T)));
	return v;
}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: test_wav2vec2 MODEL.gguf REFDIR [max_window_seconds]\n");
		return 2;
	}
	auto t0 = std::chrono::steady_clock::now();
	Wav2Vec2 model(argv[1]);
	auto t1 = std::chrono::steady_clock::now();
	if (argc > 3) model.set_max_window(std::atof(argv[3]));
	std::printf("model: %s, weights %s, %zu tokens, loaded in %.2f s\n", model.name().c_str(),
	            model.weight_type().c_str(), model.vocabulary().size(),
	            std::chrono::duration<double>(t1 - t0).count());

	std::ifstream index(std::string(argv[2]) + "/index.txt");
	std::string name;
	int frames = 0, vocab = 0;
	double worst_all = 0, worst_likely = 0, worst_prob = 0, total_audio = 0, total_time = 0;
	long agree = 0, total_frames = 0;
	bool shape_ok = true;

	while (index >> name >> frames >> vocab)
	{
		auto pcm = read_raw<float>(std::string(argv[2]) + "/" + name + ".pcm");
		auto ref = read_raw<float>(std::string(argv[2]) + "/" + name + ".logp");
		int T = 0;
		auto s0 = std::chrono::steady_clock::now();
		auto out = model.log_posteriors(pcm, &T);
		auto s1 = std::chrono::steady_clock::now();
		double secs = std::chrono::duration<double>(s1 - s0).count();
		double audio = double(pcm.size()) / 16000.0;
		total_audio += audio; total_time += secs;

		if (T != frames || int(model.vocabulary().size()) != vocab)
		{
			std::printf("%-24s shape mismatch: %d frames (reference %d)\n", name.c_str(), T, frames);
			shape_ok = false;
			continue;
		}
		double d_all = 0, d_likely = 0, d_prob = 0;
		long same = 0;
		for (int t = 0; t < T; t++)
		{
			int a = 0, b = 0;
			for (int v = 0; v < vocab; v++)
			{
				float r = ref[size_t(t) * vocab + v], o = out[size_t(t) * vocab + v];
				double d = std::fabs(double(r) - double(o));
				d_all = std::max(d_all, d);
				if (r > -5) d_likely = std::max(d_likely, d);
				d_prob = std::max(d_prob, std::fabs(std::exp(double(r)) - std::exp(double(o))));
				if (r > ref[size_t(t) * vocab + a]) a = v;
				if (o > out[size_t(t) * vocab + b]) b = v;
			}
			if (a == b) same++;
		}
		agree += same; total_frames += T;
		worst_all = std::max(worst_all, d_all);
		worst_likely = std::max(worst_likely, d_likely);
		worst_prob = std::max(worst_prob, d_prob);
		std::printf("%-24s %5d frames  max|dlogp| %.4g (likely tokens %.4g)  max|dp| %.4g  argmax %.2f%%  "
		            "%.2f s for %.1f s (RTF %.3f)\n", name.c_str(), T, d_all, d_likely, d_prob,
		            100.0 * same / T, secs, audio, secs / audio);
	}
	std::printf("overall: max|dlogp| %.4g (likely tokens %.4g)  max|dp| %.4g  argmax %.2f%%  RTF %.3f\n",
	            worst_all, worst_likely, worst_prob, 100.0 * agree / std::max(1L, total_frames),
	            total_time / std::max(1e-9, total_audio));
	return shape_ok ? 0 : 1;
}
