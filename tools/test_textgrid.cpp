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
 * Created: 07/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of Praat TextGrid reading and writing (phon/application/praat.cpp, annotation_data.cpp).     *
 * Files saved by Praat in the long and short text formats, in UTF-8, UTF-16 and ISO Latin-1 (test/data/textgrid),     *
 * give the same annotation; times in scientific notation, quoted labels with doubled quotes, newlines and non-ASCII   *
 * text are read exactly; malformed, truncated or inconsistent files raise an error naming the file and the line; a    *
 * read/write/read round trip keeps every time bit for bit and writes Praat's own long format.                         *
 *                                                                                                                     *
 * Usage: test_textgrid <path-to-test/data>                                                                            *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/praat.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>

#ifndef _WIN32
#	include <unistd.h>
#endif

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static String str(const fs::path &p)
{
	return String(p.string().c_str());
}

static std::string slurp(const fs::path &p)
{
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

static void spit(const fs::path &p, const std::string &content)
{
	std::ofstream out(p, std::ios::binary | std::ios::trunc);
	out << content;
}

static std::string text(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

struct Grid
{
	Array<Layer> layers;
	double xmin = 0, xmax = 0;
};

static Grid read(const fs::path &p)
{
	Grid g;
	read_textgrid(str(p), g.layers, &g.xmin, &g.xmax);
	return g;
}

// Exact comparison: labels, kinds, texts, and times compared with ==.
static bool same(const Grid &a, const Grid &b, std::string *why = nullptr)
{
	auto fail = [&](const std::string &msg) { if (why) *why = msg; return false; };

	if (a.xmin != b.xmin || a.xmax != b.xmax) return fail("time range");
	if (a.layers.size() != b.layers.size()) return fail("layer count");

	for (intptr_t i = 0; i < a.layers.size(); ++i)
	{
		auto &la = a.layers[i];
		auto &lb = b.layers[i];
		if (la.label != lb.label || la.has_instants != lb.has_instants || la.count() != lb.count())
			return fail("layer " + std::to_string(i + 1));

		for (intptr_t j = 0; j < la.count(); ++j)
		{
			auto &ea = la.events[j];
			auto &eb = lb.events[j];
			if (ea.start != eb.start || ea.end != eb.end || ea.text != eb.text)
				return fail("event " + std::to_string(j + 1) + " of layer " + std::to_string(i + 1));
		}
	}

	return true;
}

// Returns the error message, or an empty string if reading did not throw.
static std::string read_error(const fs::path &p)
{
	try
	{
		Array<Layer> layers;
		read_textgrid(str(p), layers);
	}
	catch (std::exception &e)
	{
		return e.what();
	}
	return std::string();
}

static bool contains(const std::string &s, const std::string &what)
{
	return s.find(what) != std::string::npos;
}

// Files saved by Praat 6.4 in all its text formats give the same annotation, with the expected content.
static void test_praat_files(const fs::path &data)
{
	auto long_utf8 = read(data / "praat_long.TextGrid");

	check(long_utf8.xmin == 0 && long_utf8.xmax == 2.3, "time range of a long TextGrid");
	check(long_utf8.layers.size() == 2, "two layers in a long TextGrid");
	if (long_utf8.layers.size() != 2) return;

	auto &words = long_utf8.layers[0];
	auto &tones = long_utf8.layers[1];
	check(words.label == "words" && !words.has_instants && words.count() == 5, "interval layer");
	check(tones.label == "tones" && tones.has_instants && tones.count() == 3, "instant layer");
	if (words.count() != 5 || tones.count() != 3) return;

	check(words.events[0].end == 1.5e-05 && words.events[1].start == 1.5e-05,
	      "a time written as 1.5e-05 is read as 1.5e-05");
	check(words.events[2].end == 1.0 / 3 && tones.events[1].start == 1.0 / 3,
	      "a time written with 16 digits (1/3) is read exactly");
	check(words.events[0].text.empty() && tones.events[1].text.empty(), "empty texts");
	check(text(words.events[1].text) == "say \"hi\" here", "a doubled quote in a label is read as a quote");
	check(text(words.events[2].text) == "first line\ncaf\xC3\xA9 \xC5\x8B", "a label with a newline and non-ASCII text");
	check(text(words.events[3].text) == "!not a comment [1] <absent> = 3",
	      "a label with characters that are special outside strings");
	check(text(tones.events[0].text) == "H*" && text(tones.events[2].text) == "L%", "instant labels");
	check(tones.events[2].start == 2.2 && tones.events[2].end == 2.2, "an instant has start == end");

	std::string why;
	check(same(long_utf8, read(data / "praat_short.TextGrid"), &why), "short format == long format " + why);
	check(same(long_utf8, read(data / "praat_long_utf16.TextGrid"), &why), "long UTF-16 == long UTF-8 " + why);
	check(same(long_utf8, read(data / "praat_short_utf16.TextGrid"), &why), "short UTF-16 == long UTF-8 " + why);

	auto latin1 = read(data / "praat_long_latin1.TextGrid");
	check(latin1.layers.size() == 2 && latin1.layers[0].count() == 5 &&
	      text(latin1.layers[0].events[2].text) == "first line\ncaf\xC3\xA9", "an ISO Latin-1 TextGrid is decoded");
}

// Formats that Praat does not write but accepts: old "ooTextFile short" header, CRLF line endings, comments,
// UTF-16 little endian without a byte order mark, other spellings of numbers.
static void test_other_files(const fs::path &dir)
{
	auto path = dir / "other.TextGrid";
	spit(path,
	     "File type = \"ooTextFile short\"\r\n"
	     "\"TextGrid\"\r\n"
	     "\r\n"
	     "0 ! start\r\n"
	     "+3.0E+00 ! end\r\n"
	     "<exists>\r\n"
	     "1\r\n"
	     "\"IntervalTier\" \"a \"\"b\"\"\"\r\n"
	     "0 3 2\r\n"
	     "0 .5 \"two\r\nlines\"\r\n"
	     "0.5 3 \"\"\r\n");
	try
	{
		auto g = read(path);
		check(g.xmin == 0 && g.xmax == 3 && g.layers.size() == 1 && text(g.layers[0].label) == "a \"b\"",
		      "old short format with CRLF and comments: header");
		check(g.layers.size() == 1 && g.layers[0].count() == 2 && g.layers[0].events[0].end == 0.5 &&
		      text(g.layers[0].events[0].text) == "two\nlines", "old short format with CRLF and comments: events");
	}
	catch (std::exception &e)
	{
		check(false, std::string("old short format with CRLF and comments: ") + e.what());
	}

	// UTF-16 little endian without a byte order mark.
	std::string ascii = "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n0\n1\n<exists>\n1\n"
	                    "\"TextTier\"\n\"t\"\n0\n1\n1\n1e-300\n\"x\"\n";
	std::string utf16;
	for (char c : ascii) { utf16.push_back(c); utf16.push_back('\0'); }
	spit(path, utf16);
	try
	{
		auto g = read(path);
		check(g.layers.size() == 1 && g.layers[0].count() == 1 && g.layers[0].events[0].start == 1e-300,
		      "UTF-16 without a byte order mark");
	}
	catch (std::exception &e)
	{
		check(false, std::string("UTF-16 without a byte order mark: ") + e.what());
	}

	// No layers.
	spit(path, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 1\ntiers? <absent>\n");
	try
	{
		auto g = read(path);
		check(g.layers.empty() && g.xmax == 1, "a TextGrid without layers");
	}
	catch (std::exception &e)
	{
		check(false, std::string("a TextGrid without layers: ") + e.what());
	}

	fs::remove(path);
}

// Broken files raise an error that names the file and the line.
static void test_errors(const fs::path &data, const fs::path &dir)
{
	auto good = slurp(data / "praat_long.TextGrid");
	auto path = dir / "broken.TextGrid";

	struct Case { const char *what; std::string content; const char *line; };
	std::vector<Case> cases;

	cases.push_back({ "an empty file", "", "line 1" });
	cases.push_back({ "a file that is not a TextGrid", "hello world\n", "line 2" });
	cases.push_back({ "another Praat object", "File type = \"ooTextFile\"\nObject class = \"Pitch 1\"\n", "line 2" });
	cases.push_back({ "a truncated file", good.substr(0, good.find("intervals [4]")), "line 28" });
	cases.push_back({ "a file truncated inside a string", good.substr(0, good.find("first line") + 5), "line 26" });

	auto wrong_count = good;
	wrong_count.replace(wrong_count.find("intervals: size = 5"), 19, "intervals: size = 4");
	cases.push_back({ "an interval count that is too small", wrong_count, "line 33" });

	auto too_many = good;
	too_many.replace(too_many.find("intervals: size = 5"), 19, "intervals: size = 6");
	cases.push_back({ "an interval count that is too large", too_many, "line 37" });

	auto layers = good;
	layers.replace(layers.find("size = 2"), 8, "size = 3");
	cases.push_back({ "a layer count that is too large", layers, "line 51" });

	auto order = good;
	order.replace(order.find("xmin = 2 "), 9, "xmin = 1.9 ");
	cases.push_back({ "intervals that overlap", order, "line 33" });

	auto backwards = good;
	backwards.replace(backwards.find("number = 2.2"), 12, "number = 0.2");
	cases.push_back({ "instants out of order", backwards, "line 49" });

	auto number = good;
	number.replace(number.find("xmax = 1.5e-05"), 14, "xmax = 1.5e-0x");
	cases.push_back({ "an invalid number", number, "line 17" });

	auto kind = good;
	kind.replace(kind.find("TextTier"), 8, "TextLayer");
	cases.push_back({ "an unknown layer class", kind, "line 37" });

	cases.push_back({ "a binary TextGrid", std::string("ooBinaryFile\x08TextGrid", 21) + std::string(16, '\0'), "" });

	for (auto &c : cases)
	{
		spit(path, c.content);
		auto msg = read_error(path);
		bool ok = !msg.empty() && contains(msg, "broken.TextGrid") && contains(msg, c.line);
		check(ok, std::string(c.what) + " raises an error");
		if (!ok) std::printf("    message: %s\n", msg.c_str());
	}

	fs::remove(path);
}

// Read -> write -> read keeps every time and text, and writes Praat's own long format.
static void test_round_trip(const fs::path &data, const fs::path &dir)
{
	auto path = dir / "copy.TextGrid";

	for (auto name : { "praat_long.TextGrid", "praat_short.TextGrid", "praat_short_utf16.TextGrid" })
	{
		auto original = read(data / name);
		write_textgrid(str(path), original.layers, original.xmin, original.xmax);
		std::string why;
		check(same(original, read(path), &why), std::string("round trip of ") + name + " " + why);
		check(slurp(path) == slurp(data / "praat_long.TextGrid"),
		      std::string(name) + " is written exactly as Praat writes it (long format)");
	}

	// Random times, with boundaries shared between layers, written and read back exactly.
	std::mt19937_64 rng(42);
	std::uniform_real_distribution<double> unif(0.0, 1.0);
	std::vector<double> times = { 0, 1e-300 };
	for (int i = 0; i < 500; ++i) {
		times.push_back(times.back() + unif(rng) * std::pow(10.0, -int(rng() % 8)));
	}
	times.push_back(std::nextafter(times.back(), HUGE_VAL)); // the smallest step after the last time

	Array<Layer> layers;
	Layer fine("fine", false), coarse("coarse", false), points("points", true);
	for (size_t i = 0; i + 1 < times.size(); ++i)
	{
		fine.add_interval(times[i], times[i + 1], String(std::to_string(i).c_str()));
		points.add_instant(times[i], String());
	}
	for (size_t i = 0; i + 1 < times.size(); i += 7)
	{
		coarse.add_interval(times[i], times[(std::min)(i + 7, times.size() - 1)], String("c"));
	}
	layers.append(fine);
	layers.append(coarse);
	layers.append(points);

	write_textgrid(str(path), layers);
	auto back = read(path);
	Grid expected;
	expected.layers = layers;
	expected.xmin = times.front();
	expected.xmax = times.back();
	std::string why;
	check(same(expected, back, &why), "random times (shared between layers) are read back exactly " + why);

	// Shared boundaries are still shared.
	bool shared = back.layers.size() == 3;
	for (intptr_t j = 0; shared && j < back.layers[1].count(); ++j)
	{
		auto t = back.layers[1].events[j].start;
		shared = back.layers[0].find_event_starting_at(t) != nullptr;
	}
	check(shared, "boundaries shared between layers are still shared");

	// The decimal separator does not depend on the locale.
	const char *locales[] = { "fr_FR.UTF-8", "de_DE.UTF-8", "fr_FR.utf8", "de_DE.utf8", "fr_CA.utf8" };
	const char *found = nullptr;
	for (auto loc : locales)
		if ((found = std::setlocale(LC_NUMERIC, loc)) != nullptr) break;
	if (found)
	{
		write_textgrid(str(path), layers);
		std::setlocale(LC_NUMERIC, "C");
		check(same(expected, read(path)), "times are written with a dot in a locale that uses a comma");
	}
	else
	{
		std::printf("(no French or German locale: locale check skipped)\n");
	}

	// Gaps in an interval layer are filled with empty intervals, and every layer spans the TextGrid.
	Array<Layer> gaps;
	Layer g("gaps", false);
	g.add_interval(1, 2, String("a"));
	g.add_interval(3, 4, String("b"));
	Layer p("instants", true);
	p.add_instant(0.5, String("x"));
	gaps.append(g);
	gaps.append(p);
	gaps.append(Layer("empty", false));
	write_textgrid(str(path), gaps);
	auto filled = read(path);
	check(filled.xmin == 0.5 && filled.xmax == 4, "time range covers all the events");
	check(filled.layers.size() == 3 && filled.layers[0].count() == 4 && filled.layers[0].events[0].start == 0.5 &&
	      filled.layers[0].events[1].text == "a" && filled.layers[0].events[2].start == 2 &&
	      filled.layers[0].events[2].text.empty() && filled.layers[0].events[3].end == 4,
	      "gaps in an interval layer are written as empty intervals");
	check(filled.layers.size() == 3 && filled.layers[2].count() == 1 && filled.layers[2].events[0].start == 0.5 &&
	      filled.layers[2].events[0].end == 4, "an empty interval layer is written as one empty interval");

	fs::remove(path);
}

// An annotation read from a TextGrid keeps the time range of the TextGrid when it is saved, even when it is wider than
// its events.
static void test_annotation(const fs::path &dir)
{
	auto path = dir / "instants.TextGrid";
	spit(path, "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\n0\n10\n<exists>\n1\n"
	           "\"TextTier\"\n\"t\"\n0\n10\n2\n2\n\"a\"\n3\n\"b\"\n");

	auto annot = Handle<Annotation>::make(nullptr, str(path));
	annot->open();
	check(annot->is_textgrid() && annot->size() == 1 && annot->layers()[0].count() == 2, "annotation from a TextGrid");
	annot->add_instant(0, 5, String("c"));
	annot->save();
	auto g = read(path);
	check(g.xmin == 0 && g.xmax == 10 && g.layers.size() == 1 && g.layers[0].count() == 3,
	      "saving a TextGrid annotation keeps its time range");

	fs::remove(path);
}

int main(int argc, char **argv)
{
	if (argc < 2) {
		std::fprintf(stderr, "usage: %s <path-to-test/data>\n", argv[0]);
		return 2;
	}
	fs::path data = fs::path(argv[1]) / "textgrid";

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	// Seed an empty settings table rather than reading the user's profile (see tools/test_query.cpp).
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argc > 0 ? argv[0] : ""));
	Settings::reset();

	auto dir = fs::temp_directory_path() / ("phon_test_textgrid_" + std::to_string(
#ifdef _WIN32
		0
#else
		getpid()
#endif
	));
	fs::remove_all(dir);
	fs::create_directories(dir);

	try
	{
		test_praat_files(data);
		test_other_files(dir);
		test_errors(data, dir);
		test_round_trip(data, dir);
		test_annotation(dir);
	}
	catch (std::exception &e)
	{
		std::printf("unexpected exception: %s\n", e.what());
		++g_failures;
	}

	std::error_code ec;
	fs::remove_all(dir, ec);
	Project::destroy();

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nall checks passed\n");
	return g_failures ? 1 : 0;
}
