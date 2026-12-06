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
 * Created: 06/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: headless test of the relinking of missing files (phon/application/relink.cpp, Project::relink): inferring  *
 * a folder move, finding files by name, and a project whose corpus was moved: its files are kept as missing files,    *
 * also through a save, then found again with their metadata and the annotation's sound.                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/relink.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-80s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static std::string str(const String &s)
{
	return std::string(s.data(), size_t(s.size()));
}

static String S(const fs::path &p)
{
	return filesystem::nativize(String(p.string().c_str()));
}

// A short silent 16-bit mono WAV file.
static void writeWav(const fs::path &path)
{
	const uint32_t rate = 16000, samples = 1600, data_size = samples * 2;
	std::ofstream out(path, std::ios::binary);
	auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char *>(&v), 4); };
	auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char *>(&v), 2); };
	out << "RIFF"; u32(36 + data_size); out << "WAVE";
	out << "fmt "; u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
	out << "data"; u32(data_size);
	for (uint32_t i = 0; i < samples; i++) u16(0);
}

static void writeTextGrid(const fs::path &path)
{
	std::ofstream(path) << "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 0.1\n"
		"tiers? <exists>\nsize = 1\nitem []:\n    item [1]:\n        class = \"IntervalTier\"\n        name = \"words\"\n"
		"        xmin = 0\n        xmax = 0.1\n        intervals: size = 1\n        intervals [1]:\n"
		"            xmin = 0\n            xmax = 0.1\n            text = \"hello\"\n";
}

int main()
{
	// ── Folder moves ─────────────────────────────────────────────────────────────────────────────────────────────────
	{
		auto move = infer_folder_move(String("/data/corpus/speaker1/a.wav"), String("/mnt/disk/corpus/speaker1/a.wav"));
		check(str(move.from) == "/data" && str(move.to) == "/mnt/disk", "move: common ending folders are part of what moved");
		check(str(apply_folder_move(move, String("/data/corpus/speaker2/b.TextGrid"))) == "/mnt/disk/corpus/speaker2/b.TextGrid",
		      "move: applied to another file");
		check(apply_folder_move(move, String("/database/x.wav")).empty(), "move: not applied outside the folder");
		auto renamed = infer_folder_move(String("/data/old/a.wav"), String("/data/new/a.wav"));
		check(str(renamed.from) == "/data/old" && str(renamed.to) == "/data/new", "move: a renamed folder");
		auto file = infer_folder_move(String("/x/a.wav"), String("/y/b.wav"));
		check(str(file.from) == "/x" && str(file.to) == "/y", "move: a renamed file still gives its folder's move");
	}

	auto tmp = fs::temp_directory_path() / "phon_test_relink";
	fs::remove_all(tmp);

	// ── Finding files by name ────────────────────────────────────────────────────────────────────────────────────────
	{
		fs::create_directories(tmp / "index" / "s1");
		fs::create_directories(tmp / "index" / "s2");
		std::ofstream(tmp / "index" / "s1" / "a.wav") << "x";
		std::ofstream(tmp / "index" / "s2" / "a.wav") << "x";
		std::ofstream(tmp / "index" / "s2" / "b.wav") << "x";
		FileIndex index(S(tmp / "index"));
		check(index.size() == 3, "index: files of the folder and its subfolders");
		check(str(index.find(String("/old/s2/b.wav"))) == str(S(tmp / "index" / "s2" / "b.wav")), "index: a unique name");
		check(str(index.find(String("/old/s1/a.wav"))) == str(S(tmp / "index" / "s1" / "a.wav")),
		      "index: among files of the same name, the one in the matching folder");
		check(index.find(String("/old/s3/a.wav")).empty(), "index: no choice when several match equally");
		check(index.find(String("/old/c.wav")).empty(), "index: a name that is not there");
	}

	// ── A project whose corpus was moved ─────────────────────────────────────────────────────────────────────────────
	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	auto *project = Project::get();

	auto dir = tmp / "project";
	fs::create_directories(dir / "corpus" / "speaker1");
	writeWav(dir / "corpus" / "speaker1" / "rec.wav");
	writeTextGrid(dir / "corpus" / "speaker1" / "rec.TextGrid");
	std::ofstream(dir / "corpus" / "notes.phon") << "print(1)\n";
	std::ofstream(dir / "test.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata><UUID>relinktest</UUID></Metadata>
	<Corpus>
		<Directory label="Speaker 1">
			<Document class="Sound"><Path>$PHON_PROJECT/corpus/speaker1/rec.wav</Path></Document>
			<Document class="Annotation">
				<Path>$PHON_PROJECT/corpus/speaker1/rec.TextGrid</Path>
				<Metadata>
					<Properties><Property type="text"><Category>Speaker</Category><Value>A</Value></Property></Properties>
					<Sound>$PHON_PROJECT/corpus/speaker1/rec.wav</Sound>
				</Metadata>
			</Document>
		</Directory>
	</Corpus>
	<Scripts>
		<Document class="Script"><Path>$PHON_PROJECT/corpus/notes.phon</Path></Document>
	</Scripts>
</Phonometrica>
)";
	auto project_path = S(dir / "test.phon-project");

	project->open(project_path);
	check(project->missing_files().empty(), "project: nothing missing at first");

	// The corpus is moved: its files are kept as missing files, in their folders.
	fs::rename(dir / "corpus", dir / "moved corpus");
	int found_signal = 0;
	project->missing_files_found.connect([&]() { found_signal++; });
	project->open(project_path);
	auto missing = project->missing_files();
	check(missing.size() == 3 && found_signal == 1, "missing: three files kept, and reported once");
	check(missing.size() == 3 && str(missing[0]->kind()) == "Sound" && str(missing[1]->kind()) == "Annotation"
	      && str(missing[2]->kind()) == "Script", "missing: their kinds");
	check(missing.size() == 3 && missing[0]->parent() && str(missing[0]->parent()->label()) == "Speaker 1",
	      "missing: they keep their folder");

	// Saving keeps them: the entries are written back.
	project->save();
	project->open(project_path);
	check(project->missing_files().size() == 3, "save: missing files are not dropped from the project");

	// One file located: the others are found by the same folder move.
	auto old_wav = str(project->missing_files()[0]->path());
	auto move = infer_folder_move(String(old_wav.c_str()), S(dir / "moved corpus" / "speaker1" / "rec.wav"));
	auto count = project->relink([&](const String &path) { return apply_folder_move(move, path); });
	check(count == 3 && project->missing_files().empty(), "relink: the three files are found");

	auto annot = handle_cast<Annotation>(project->get(S(dir / "moved corpus" / "speaker1" / "rec.TextGrid")));
	check(annot && annot->parent() && str(annot->parent()->label()) == "Speaker 1", "relink: the annotation is in its folder");
	check(annot && annot->has_sound() && str(annot->sound()->path()) == str(S(dir / "moved corpus" / "speaker1" / "rec.wav")),
	      "relink: the annotation is bound to its sound");
	check(annot && str(annot->get_property_value("Speaker")) == "A", "relink: its properties are kept");
	check(project->modified(), "relink: the project needs to be saved");

	// Saved and reopened: nothing is missing any more, and the paths are the new ones.
	project->save();
	project->open(project_path);
	annot = handle_cast<Annotation>(project->get(S(dir / "moved corpus" / "speaker1" / "rec.TextGrid")));
	check(project->missing_files().empty() && annot && annot->has_sound(), "reopened: everything found, bound to its sound");
	auto by_old_path = project->get(S(dir / "corpus" / "speaker1" / "rec.TextGrid"));
	check(by_old_path && by_old_path.get() == annot.get(),
	      "reopened: the old path still leads to the file (for concordances and analyses that refer to it)");

	fs::remove_all(tmp);
	std::printf("%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
