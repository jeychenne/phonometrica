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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of Phonetizer (orthographic layer -> phonemic layer) with a small dictionary, and with espeak-ng if   *
 * the build has it and its data is in the directory given as argument (or PHON_ESPEAK_DATA).                          *
 *                                                                                                                     *
 *     test_phonetizer [ESPEAK_DATA_DIR]                                                                               *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <phon/application/g2p.hpp>
#include <phon/application/phonetizer.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static std::string str(const String &s) { return std::string(s.data(), size_t(s.size())); }

int main(int argc, char **argv)
{
	auto dir = fs::temp_directory_path() / "phon_test_phonetizer";
	fs::create_directories(dir);
	auto dict = dir / "test.dict";
	auto user = dir / "user.dict";
	std::ofstream(dict) << "le\t0.9\tl ə\nle\t0.1\tl\npetit\tp (ə) t i\nchat\tʃ a\nl'\tl\nhomme\tɔ m\n"
	                       "jeune\tʒ œ n\ngens\tʒ ɑ̃\naujourd'hui\to ʒ u ʁ d ɥ i\n";
	std::ofstream(user) << "chat\tt ʃ a t\n";

	Layer source("ortho", false);
	source.add_interval(0.0, 1.0, "");
	source.add_interval(1.0, 2.5, "Le petit chat, l'homme");
	source.add_interval(2.5, 3.0, "  ");
	source.add_interval(3.0, 4.0, "jeunes gens xx2");

	Phonetizer::Options opts;
	opts.dictionary_path = String(dict.string().c_str());
	opts.layer = "ipa";
	Phonetizer p;
	auto r = p.convert(source, opts);
	check(r.layer.label == "ipa" && !r.layer.has_instants && r.layer.count() == 4, "same intervals, new label");
	bool same = true;
	for (intptr_t i = 0; i < 4; i++)
		same = same && r.layer.events[i].start == source.events[i].start && r.layer.events[i].end == source.events[i].end;
	check(same, "boundaries copied");
	check(r.converted == 2, "two non-empty intervals converted");
	check(str(r.layer.events[1].text) == "lə pəti ʃa lɔm", "most likely pronunciation, optional phone kept, l'homme one word: " + str(r.layer.events[1].text));
	check(str(r.layer.events[2].text).empty(), "blank interval stays empty");
	check(str(r.layer.events[3].text) == "*jeunes* ʒɑ̃ *xx2*", "unknown words between asterisks: " + str(r.layer.events[3].text));
	check(r.unknown.size() == 2 && str(r.unknown[0]) == "jeunes" && str(r.unknown[1]) == "xx2", "unknown words listed");

	opts.user_dictionary_path = String(user.string().c_str());
	r = p.convert(source, opts);
	check(str(r.layer.events[1].text) == "lə pəti tʃat lɔm", "user entries take precedence: " + str(r.layer.events[1].text));
	check(str(r.layer.events[3].text).find("*") != std::string::npos, "still unknown without a language");

	std::ofstream(dict, std::ios::app) << "tchao\tt͡ʃ a o\n";
	opts.user_dictionary_path = String();
	Layer tie("ortho", false);
	tie.add_interval(0, 1, "tchao");
	opts.dictionary_path = String(dict.string().c_str());
	Phonetizer p2;
	r = p2.convert(tie, opts);
	check(str(r.layer.events[0].text) == "t͡ʃao", "phone already tied kept as is: " + str(r.layer.events[0].text));

	// espeak-ng
	std::string data = argc > 1 ? argv[1] : "";
	if (g2p::available() && (g2p::set_data_directory(data) || !g2p::data_directory().empty()))
	{
		opts.language = "fr-fr";
		Phonetizer p3;
		r = p3.convert(source, opts);
		check(str(r.layer.events[3].text).find("*jeunes*") == std::string::npos && str(r.layer.events[3].text).rfind("ʒøn ʒɑ̃ ", 0) == 0,
		      "dictionary + espeak-ng for missing words: " + str(r.layer.events[3].text));
		check(str(r.layer.events[1].text).rfind("lə pəti", 0) == 0, "dictionary still takes precedence over espeak-ng");
		opts.input = Phonetizer::Input::Espeak;
		opts.dictionary_path = String();
		r = p3.convert(source, opts);
		check(r.unknown.empty() && str(r.layer.events[1].text).find("ʃa") != std::string::npos,
		      "espeak-ng only: " + str(r.layer.events[1].text));
		Layer ctx("ortho", false);
		ctx.add_interval(0, 1, "il y a des amis");
		r = p3.convert(ctx, opts);
		check(str(r.layer.events[0].text) == "il i a de(z) ami", "in context, liaison optional: " + str(r.layer.events[0].text));
		opts.language = "en-us";
		Layer en("ortho", false);
		en.add_interval(0, 1, "judge my eyes");
		r = p3.convert(en, opts);
		check(str(r.layer.events[0].text) == "d͡ʒʌd͡ʒ ma͡ɪ a͡ɪz", "English with tie bars: " + str(r.layer.events[0].text));
		bool thrown = false;
		opts.language = "xx-nope";
		try { p3.convert(en, opts); } catch (std::exception &) { thrown = true; }
		check(thrown, "unknown language throws");
	}
	else
	{
		std::printf("espeak-ng not available: its tests are skipped\n");
		bool thrown = false;
		opts.input = Phonetizer::Input::Espeak;
		opts.language = "fr-fr";
		try { p.convert(source, opts); } catch (std::exception &) { thrown = true; }
		check(thrown, "espeak-ng input throws without espeak-ng");
	}

	fs::remove_all(dir);
	std::printf(g_failures ? "\n%d test(s) FAILED\n" : "\nall tests passed\n", g_failures);
	return g_failures ? 1 : 0;
}
