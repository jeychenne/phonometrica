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
 * Purpose: headless test of projects saved by versions older than 0.9 (Project::is_legacy): their <VFolder>/<VFile>   *
 * nodes and paths written as text are read, a bookmark that can't be read is skipped instead of failing the whole     *
 * project, they are reported once, and saving them converts them to the current format.                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/sound.hpp>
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

static std::string slurp(const fs::path &p)
{
	std::ifstream in(p);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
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

static std::string bookmark(const std::string &title, const std::string &annotation)
{
	return "<Bookmark type=\"TimeStamp\"><Title>" + title + "</Title><Notes/><Match>hello</Match>"
	       "<Annotation>" + annotation + "</Annotation><Layer>1</Layer><Start>0</Start><End>0.1</End></Bookmark>";
}

int main()
{
	auto tmp = fs::temp_directory_path() / "phon_test_legacy_project";
	fs::remove_all(tmp);
	fs::create_directories(tmp / "corpus" / "speaker1");
	writeWav(tmp / "corpus" / "speaker1" / "rec.wav");
	writeTextGrid(tmp / "corpus" / "speaker1" / "rec.TextGrid");
	std::ofstream(tmp / "corpus" / "notes.phon") << "print(1)\n";

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	auto *project = Project::get();

	int legacy_signals = 0;
	std::vector<std::string> errors;
	project->legacy_project_loaded.connect([&]() { legacy_signals++; });
	project->notify_error.connect([&](const String &msg) { errors.push_back(str(msg)); });

	auto wav = S(tmp / "corpus" / "speaker1" / "rec.wav");
	auto textgrid = S(tmp / "corpus" / "speaker1" / "rec.TextGrid");

	// ── A project saved by 0.8: <VFolder>, <VFile> and paths as text ────────────────────────────────────────────────
	std::ofstream(tmp / "old.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata>
		<UUID>b8b6cc06-d69a-4206-84dc-c78ec41406ea</UUID>
		<ProgramVersion major="0" minor="8" micro="0" />
		<Changelog />
	</Metadata>
	<Corpus size="1">
		<VFolder label="Speaker 1">
			<VFile class="Annotation">$PHON_PROJECT/corpus/speaker1/rec.TextGrid</VFile>
			<VFile class="Sound">$PHON_PROJECT/corpus/speaker1/rec.wav</VFile>
		</VFolder>
	</Corpus>
	<Scripts>
		<VFile class="Script">$PHON_PROJECT/corpus/notes.phon</VFile>
	</Scripts>
	<Data />
	<Bookmarks>)" << bookmark("kept", "$PHON_PROJECT/corpus/speaker1/rec.TextGrid")
	               << bookmark("lost", "$PHON_PROJECT/corpus/elsewhere.TextGrid") << R"(</Bookmarks>
</Phonometrica>
)";
	auto old_path = S(tmp / "old.phon-project");

	bool opened = true;
	try { project->open(old_path); } catch (std::exception &) { opened = false; }
	check(opened, "0.8: the project opens");
	check(project->is_legacy() && str(project->program_version()) == "0.8.0", "0.8: it is recognized as legacy (0.8.0)");
	check(legacy_signals == 1, "0.8: reported once");

	auto annot = handle_cast<Annotation>(project->get(textgrid));
	auto sound = handle_cast<Sound>(project->get(wav));
	check(annot && sound, "0.8: its annotation and sound are loaded");
	check(annot && annot->parent() && str(annot->parent()->label()) == "Speaker 1", "0.8: in their folder");
	check(project->get(S(tmp / "corpus" / "notes.phon")) != nullptr, "0.8: its script is loaded");
	check(project->bookmarks()->size() == 1, "0.8: the readable bookmark is kept");
	check(errors.size() == 1 && errors[0].find("1 bookmark(s) could not be read") != std::string::npos,
	      "0.8: the other one is skipped, and reported once");

	// Saved: converted to the current format, no longer legacy.
	project->save();
	auto saved = slurp(tmp / "old.phon-project");
	check(saved.find("<VFile") == std::string::npos && saved.find("<Path>") != std::string::npos,
	      "save: written in the current format");
	legacy_signals = 0;
	errors.clear();
	project->open(old_path);
	check(!project->is_legacy() && legacy_signals == 0 && errors.empty(), "save: reopened, it is no longer legacy");
	check(project->get(textgrid) != nullptr && project->bookmarks()->size() == 1, "save: its content is kept");

	// ── The early 0.9 development format: <Document> nodes with paths as text, still marked 0.8.0 ──────────────────
	std::ofstream(tmp / "dev.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata><UUID>devformat</UUID><ProgramVersion major="0" minor="8" micro="0" /></Metadata>
	<Corpus>
		<Directory label="Speaker 1">
			<Document class="Sound">$PHON_PROJECT/corpus/speaker1/rec.wav</Document>
		</Directory>
	</Corpus>
	<Scripts><Document class="Script">$PHON_PROJECT/corpus/notes.phon</Document></Scripts>
</Phonometrica>
)";
	legacy_signals = 0;
	opened = true;
	try { project->open(S(tmp / "dev.phon-project")); } catch (std::exception &) { opened = false; }
	check(opened && project->get(wav) != nullptr && legacy_signals == 1, "0.9 development format: opens, reported");

	// ── Current projects ─────────────────────────────────────────────────────────────────────────────────────────────
	std::ofstream(tmp / "new.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata><UUID>newformat</UUID><ProgramVersion major="0" minor="9" micro="12" /></Metadata>
	<Corpus><Document class="Sound"><Path>$PHON_PROJECT/corpus/speaker1/rec.wav</Path></Document></Corpus>
	<Bookmarks>)" << bookmark("lost", "$PHON_PROJECT/corpus/elsewhere.TextGrid") << R"(</Bookmarks>
</Phonometrica>
)";
	legacy_signals = 0;
	opened = true;
	try { project->open(S(tmp / "new.phon-project")); } catch (std::exception &) { opened = false; }
	check(!opened && legacy_signals == 0, "0.9: not legacy, and a bad bookmark is still an error");

	std::ofstream(tmp / "unversioned.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata><UUID>unversioned</UUID></Metadata>
	<Corpus><Document class="Sound"><Path>$PHON_PROJECT/corpus/speaker1/rec.wav</Path></Document></Corpus>
</Phonometrica>
)";
	project->open(S(tmp / "unversioned.phon-project"));
	check(!project->is_legacy() && project->program_version().empty() && legacy_signals == 0,
	      "no version: read as a current project");

	project->close();
	fs::remove_all(tmp);
	std::printf("%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
