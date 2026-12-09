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
 * Created: 09/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless part-of-speech tagging of one layer of an annotation, through the same code as the user           *
 * interface and the script function (Tagger). Development tool, for end-to-end checks and timing; not run by ctest    *
 * (it needs a model):                                                                                                 *
 *                                                                                                                     *
 *     tag_file MODEL.gguf ANNOTATION LAYER OUTPUT.TextGrid [--features]                                               *
 *                                                                                                                     *
 * LAYER is the 1-based index of the interval layer to tag. The pos and lemma layers (and morph with --features) are   *
 * appended and the result is written as a TextGrid. Prints the number of words, the time taken (loading the model     *
 * excluded) and the peak memory of the process.                                                                       *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/project.hpp>
#include <phon/application/tagger.hpp>
#include <phon/application/text_encoder.hpp>

#if defined(__linux__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

using namespace phonometrica;

static double peak_megabytes()
{
#if defined(__linux__)
	rusage ru{};
	getrusage(RUSAGE_SELF, &ru);
	return double(ru.ru_maxrss) / 1024.0;       // kilobytes
#elif defined(__APPLE__)
	rusage ru{};
	getrusage(RUSAGE_SELF, &ru);
	return double(ru.ru_maxrss) / 1048576.0;    // bytes
#else
	return 0;
#endif
}

int main(int argc, char **argv)
{
	if (argc < 5)
	{
		std::fprintf(stderr, "usage: tag_file MODEL.gguf ANNOTATION LAYER OUTPUT.TextGrid [--features]\n");
		return 2;
	}
	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	try
	{
		auto annot = Handle<Annotation>::make(nullptr, String(argv[2]));
		annot->open();
		const intptr_t layer = std::atol(argv[3]) - 1;
		if (layer < 0 || layer >= annot->layer_count())
		{
			std::fprintf(stderr, "no layer %s\n", argv[3]);
			return 2;
		}

		Tagger::Options opts;
		opts.model_path = argv[1];
		for (int i = 5; i < argc; i++)
			if (std::string(argv[i]) == "--features") opts.features = true;

		Tagger tagger;
		auto t0 = std::chrono::steady_clock::now();
		tagger.prepare(opts);
		auto t1 = std::chrono::steady_clock::now();
		auto result = tagger.tag(annot->layers()[layer], opts, [](int pct) { std::fprintf(stderr, "\r%3d%%", pct); });
		auto t2 = std::chrono::steady_clock::now();
		std::fprintf(stderr, "\n");

		for (auto &l : result.layers)
			annot->append_layer(l);
		annot->write_as_textgrid(String(argv[4]));

		std::printf("model %s (%s), loaded in %.2f s\n", tagger.encoder()->name().c_str(),
		            tagger.encoder()->weight_type().c_str(), std::chrono::duration<double>(t1 - t0).count());
		std::printf("tagged %d words in %.2f s; peak memory %.0f MB\n", result.words,
		            std::chrono::duration<double>(t2 - t1).count(), peak_megabytes());
	}
	catch (std::exception &e)
	{
		std::fprintf(stderr, "error: %s\n", e.what());
		return 1;
	}
	return 0;
}
