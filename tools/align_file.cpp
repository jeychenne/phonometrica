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
 * Purpose: headless forced alignment of one annotation, through the same code as the user interface                   *
 * (ForcedAligner). Development tool, not run by ctest (it needs a model):                                             *
 *                                                                                                                     *
 *     align_file MODEL.gguf SOUND ANNOTATION LAYER OUTPUT.TextGrid [DICTIONARY | --phones | --espeak] [--language=L]  *
 *                                                                                                                     *
 * LAYER is the 1-based index of the interval layer to align. The word, phone and check layers are appended and the    *
 * result is written as a TextGrid. --espeak pronounces the text with espeak-ng in language L (no dictionary); with a  *
 * dictionary, --language=L pronounces the words missing from it. The espeak-ng data is looked for in the directory    *
 * named by PHON_ESPEAK_DATA, then next to this program.                                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <cstdlib>
#include <string>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/forced_aligner.hpp>
#include <phon/application/g2p.hpp>
#include <phon/application/project.hpp>
#include <phon/application/sound.hpp>

using namespace phonometrica;

int main(int argc, char **argv)
{
	if (argc < 7)
	{
		std::fprintf(stderr, "usage: align_file MODEL.gguf SOUND ANNOTATION LAYER OUTPUT.TextGrid "
		                     "[DICTIONARY | --phones | --espeak] [--language=L] [--phone-map=FILE]\n");
		return 2;
	}
	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	try
	{
		auto sound = Handle<Sound>::make(nullptr, String(argv[2]));
		sound->open();
		auto annot = Handle<Annotation>::make(nullptr, String(argv[3]));
		annot->open();
		annot->set_sound(sound, false);
		const intptr_t layer = std::atol(argv[4]) - 1;
		if (layer < 0 || layer >= annot->layer_count())
		{
			std::fprintf(stderr, "no layer %s\n", argv[4]);
			return 2;
		}

		ForcedAligner::Options opts;
		opts.model_path = argv[1];
		if (std::string(argv[6]) == "--phones")
			opts.input = ForcedAligner::Input::Phones;
		else if (std::string(argv[6]) == "--espeak")
			opts.input = ForcedAligner::Input::Espeak;
		else
			opts.dictionary_path = argv[6];
		for (int i = 7; i < argc; i++)
			if (std::string(argv[i]).rfind("--language=", 0) == 0)
				opts.language = argv[i] + 11;
			else if (std::string(argv[i]).rfind("--phone-map=", 0) == 0)
				opts.phone_map_path = argv[i] + 12;
		if (g2p::data_directory().empty())
		{
			std::string dir = argv[0];
			auto slash = dir.find_last_of('/');
			g2p::set_data_directory(slash == std::string::npos ? std::string(".") : dir.substr(0, slash));
		}

		ForcedAligner aligner;
		auto result = aligner.align(*sound, annot->layers()[layer], opts, [](int pct, const String &) {
			std::fprintf(stderr, "\r%3d%%", pct);
			return true;
		});
		std::fprintf(stderr, "\n");

		annot->append_layer(result.words);
		annot->append_layer(result.phones);
		annot->append_layer(result.review);
		annot->write_as_textgrid(String(argv[5]));

		std::printf("aligned %d interval(s), %zu problem(s), %d phone(s) to check; %.1f s of speech in %.1f s\n",
		            result.aligned, result.problems.size(), result.low_confidence, result.audio_seconds,
		            result.compute_seconds);
		for (size_t i = 0; i < result.problems.size() && i < 10; i++)
		{
			auto &p = result.problems[i];
			std::printf("  [%.2f-%.2f] %s\n", p.start, p.end, p.message.data());
		}
	}
	catch (std::exception &e)
	{
		std::fprintf(stderr, "error: %s\n", e.what());
		return 1;
	}
	return 0;
}
