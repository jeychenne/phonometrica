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
 * Created: 13/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: where metadata (description and properties) is stored. Notes keep it in their YAML front matter and       *
 * native annotations in their own file; the project file stores it only for the other files (TextGrids, sounds...).  *
 *  1. notes: front matter read, written back in place, entries that are not metadata kept as they were;               *
 *  2. a project: files keep their metadata across a save and a reopening, and a change of metadata alone is saved     *
 *     in the file (a property removed does not come back);                                                            *
 *  3. projects written before 1.0, which stored that metadata in the project file: it moves to the files;             *
 *  4. native annotations in an unsupported format: they are refused, and a change of metadata leaves them as they are. *
 *  5. scripts: the same as notes, in a block of comments at the top of the file.                                      *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/note.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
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

static std::string read(const fs::path &path)
{
	std::ifstream in(path, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

static void expect(const std::string &what, const std::string &got, const std::string &expected)
{
	check(got == expected, what);
	if (got != expected)
		std::printf("    expected:\n%s\n    got:\n%s\n", expected.c_str(), got.c_str());
}

static bool contains(const std::string &s, const std::string &part)
{
	return s.find(part) != std::string::npos;
}

// The <Document> entry of a file in a project file, or an empty string.
static std::string entry(const std::string &project, const std::string &file_name)
{
	size_t at = project.find(file_name);
	if (at == std::string::npos)
		return {};
	size_t start = project.rfind("<Document", at);
	size_t end = project.find("</Document>", at);
	return project.substr(start, end - start);
}


// ── 1. Notes ───────────────────────────────────────────────────────────────────────────────────────────────────────

static void test_notes(const fs::path &dir)
{
	std::printf("\n== Notes\n");
	auto path = dir / "note.md";
	std::ofstream(path) <<
		"---\n"
		"description: Outliers of the second session\n"
		"Speaker: F03\n"
		"Age: 34\n"
		"Native: true\n"
		"Task: \"reading 1\"\n"
		"Count: '12'\n"
		"# a comment\n"
		"tags: [vowels, outliers]\n"
		"aliases:\n"
		"  - outliers\n"
		"---\n"
		"\n"
		"# Outliers\n"
		"\n"
		"Text.\n";

	{
		auto note = Handle<Note>::make(nullptr, S(path));
		check(str(note->description()) == "Outliers of the second session", "the description is read without opening the note");
		check(str(note->get_property_value("Speaker")) == "F03" && note->get_property("Speaker").is_text(), "a text property");
		check(note->get_property("Age").is_numeric() && note->get_property("Age").numeric_value() == 34, "a number");
		check(note->get_property("Native").is_boolean() && note->get_property("Native").boolean_value(), "a boolean");
		check(note->get_property("Task").is_text() && str(note->get_property_value("Task")) == "reading 1", "a quoted text");
		check(note->get_property("Count").is_text() && str(note->get_property_value("Count")) == "12",
		      "a quoted number is a text");
		check(!note->has_category("tags") && !note->has_category("aliases") && note->properties().size() == 5,
		      "lists are not properties");

		note->open();
		expect("the text of the note has no front matter", str(note->content()), "# Outliers\n\nText.\n");

		// Change the metadata only.
		note->add_property(Property(String("Speaker"), String("F04")));
		note->remove_property(String("Native"));
		note->add_property(Property(String("Session"), 2.0));
		note->save();
	}
	expect("the front matter is written in place; what did not change is as it was", read(path),
		"---\n"
		"description: Outliers of the second session\n"
		"Speaker: F04\n"
		"Age: 34\n"
		"Task: \"reading 1\"\n"
		"Count: '12'\n"
		"# a comment\n"
		"tags: [vowels, outliers]\n"
		"aliases:\n"
		"  - outliers\n"
		"Session: 2\n"
		"---\n"
		"\n"
		"# Outliers\n"
		"\n"
		"Text.\n");

	// A change of metadata in a note that was never opened keeps its text.
	{
		auto note = Handle<Note>::make(nullptr, S(path));
		note->set_description(String("Needs: \"checking\""));
		note->save();
		std::string text = read(path);
		check(contains(text, "description: \"Needs: \\\"checking\\\"\"\n") && contains(text, "\n# Outliers\n\nText.\n"),
		      "a note saved without being opened keeps its text; values are quoted when needed");
		auto again = Handle<Note>::make(nullptr, S(path));
		check(str(again->description()) == "Needs: \"checking\"", "and the quoted description reads back");
	}

	// A value whose type does not match its category (Age is a number in this project) is kept, not a property.
	{
		auto clash = dir / "clash.md";
		std::ofstream(clash) << "---\nAge: unknown\n---\n\nText.\n";
		auto note = Handle<Note>::make(nullptr, S(clash));
		check(!note->has_category("Age"), "a value of the wrong type is not a property");
		note->add_property(Property(String("Speaker"), String("F05")));
		note->save();
		expect("and it is written back as it was", read(clash), "---\nAge: unknown\nSpeaker: F05\n---\n\nText.\n");
	}

	// No metadata: no front matter.
	{
		auto plain = dir / "plain.md";
		std::ofstream(plain) << "Text.\n";
		auto note = Handle<Note>::make(nullptr, S(plain));
		note->open();
		note->set_content(String("Other text.\n"));
		note->save();
		expect("a note without metadata has no front matter", read(plain), "Other text.\n");
	}

	// A note written by Phonometrica 0.9 (HTML) gets its metadata before its HTML, until the editor converts it.
	{
		auto legacy = dir / "legacy.phon-note";
		std::string html = "<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\">\n<html><body><p>Old.</p></body></html>";
		std::ofstream(legacy) << html;
		auto note = Handle<Note>::make(nullptr, S(legacy));
		note->add_property(Property(String("Speaker"), String("F06")));
		note->save();
		expect("an HTML note gets a front matter", read(legacy), "---\nSpeaker: F06\n---\n\n" + html);
		auto again = Handle<Note>::make(nullptr, S(legacy));
		again->open();
		check(str(again->get_property_value("Speaker")) == "F06" && str(again->content()) == html,
		      "and its HTML is still its text");
	}
}


// ── 2 and 3. Projects ──────────────────────────────────────────────────────────────────────────────────────────────

static void writeTextGrid(const fs::path &path)
{
	std::ofstream(path) << "File type = \"ooTextFile\"\nObject class = \"TextGrid\"\n\nxmin = 0\nxmax = 0.1\n"
		"tiers? <exists>\nsize = 1\nitem []:\n    item [1]:\n        class = \"IntervalTier\"\n        name = \"words\"\n"
		"        xmin = 0\n        xmax = 0.1\n        intervals: size = 1\n        intervals [1]:\n"
		"            xmin = 0\n            xmax = 0.1\n            text = \"hello\"\n";
}

static void test_project(const fs::path &dir)
{
	std::printf("\n== Projects\n");
	auto *project = Project::get();
	fs::create_directories(dir / "corpus");
	fs::create_directories(dir / "notes");

	// A native annotation with a property in its file.
	auto native = dir / "corpus" / "rec.phon-annot";
	{
		auto annot = Handle<Annotation>::make(nullptr, String());
		annot->open();
		annot->add_property(Property(String("Corpus"), String("PFC")));
		annot->write_as_native(S(native));
	}
	writeTextGrid(dir / "corpus" / "other.TextGrid");
	std::ofstream(dir / "notes" / "n.md") << "---\nCorpus: PFC\n---\n\nText.\n";

	// A project written before 1.0: it stores metadata for every file, including some that the files do not have.
	std::ofstream(dir / "test.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata><UUID>metadatatest</UUID></Metadata>
	<Corpus>
		<Document class="Annotation">
			<Path>$PHON_PROJECT/corpus/rec.phon-annot</Path>
			<Metadata>
				<Description>Only in the project</Description>
				<Properties>
					<Property type="text"><Category>Corpus</Category><Value>PFC</Value></Property>
					<Property type="text"><Category>Region</Category><Value>Lyon</Value></Property>
				</Properties>
				<Sound></Sound>
			</Metadata>
		</Document>
		<Document class="Annotation">
			<Path>$PHON_PROJECT/corpus/other.TextGrid</Path>
			<Metadata>
				<Properties><Property type="text"><Category>Corpus</Category><Value>Other</Value></Property></Properties>
				<Sound></Sound>
			</Metadata>
		</Document>
	</Corpus>
	<Notes>
		<Document class="Note">
			<Path>$PHON_PROJECT/notes/n.md</Path>
			<Metadata>
				<Properties><Property type="text"><Category>Region</Category><Value>Lyon</Value></Property></Properties>
			</Metadata>
		</Document>
	</Notes>
</Phonometrica>
)";
	auto project_path = S(dir / "test.phon-project");
	auto annot_path = S(native);
	auto textgrid_path = S(dir / "corpus" / "other.TextGrid");
	auto note_path = S(dir / "notes" / "n.md");

	project->open(project_path);
	auto annot = handle_cast<Annotation>(project->get(annot_path));
	auto note = handle_cast<Note>(project->get(note_path));
	check(annot && str(annot->get_property_value("Corpus")) == "PFC" && str(annot->get_property_value("Region")) == "Lyon"
	      && str(annot->description()) == "Only in the project",
	      "1.0 reads the metadata that an old project stored for a native annotation");
	check(annot && annot->modified(), "and marks the annotation modified, to move it into its file");
	check(note && str(note->get_property_value("Corpus")) == "PFC" && str(note->get_property_value("Region")) == "Lyon",
	      "the same for a note");

	project->save();
	std::string xml = read(dir / "test.phon-project");
	check(!contains(entry(xml, "rec.phon-annot"), "<Metadata"), "the project file no longer stores a native annotation's metadata");
	check(!contains(entry(xml, "n.md"), "<Metadata"), "nor a note's");
	check(contains(entry(xml, "other.TextGrid"), "<Category>Corpus</Category>"), "but still a TextGrid's");
	std::string annot_file = read(native);
	check(contains(annot_file, "<Category>Region</Category>") && contains(annot_file, "Only in the project"),
	      "the metadata is now in the annotation file");
	check(contains(read(dir / "notes" / "n.md"), "Region: Lyon\n"), "and in the note's front matter");

	// Reopened: everything is there, read from the files.
	project->open(project_path);
	annot = handle_cast<Annotation>(project->get(annot_path));
	note = handle_cast<Note>(project->get(note_path));
	auto textgrid = handle_cast<Annotation>(project->get(textgrid_path));
	check(annot && str(annot->get_property_value("Region")) == "Lyon" && !annot->modified(), "reopened: the annotation's metadata");
	check(note && str(note->get_property_value("Region")) == "Lyon" && !note->modified(), "reopened: the note's metadata");
	check(textgrid && str(textgrid->get_property_value("Corpus")) == "Other", "reopened: the TextGrid's metadata");

	// A change of metadata alone is saved in the files; a property removed does not come back.
	annot->remove_property(String("Region"));
	annot->add_property(Property(String("Speaker"), String("A")));
	note->remove_property(String("Region"));
	project->save();
	project->open(project_path);
	annot = handle_cast<Annotation>(project->get(annot_path));
	note = handle_cast<Note>(project->get(note_path));
	check(annot && !annot->has_category("Region") && str(annot->get_property_value("Speaker")) == "A",
	      "a property removed from a native annotation stays removed, one added is kept");
	check(note && !note->has_category("Region") && str(note->get_property_value("Corpus")) == "PFC",
	      "a property removed from a note stays removed");
	check(contains(read(native), "<Category>Speaker</Category>"), "the change is in the annotation file");
}


// ── 5. Scripts ─────────────────────────────────────────────────────────────────────────────────────────────────────

static void test_scripts(Project *project, const fs::path &dir)
{
	std::printf("\n== Scripts\n");
	auto script_of = [](const fs::path &path) { return Handle<Script>::make(nullptr, S(path)); };
	auto path = dir / "script.phon";
	const std::string code = "# Help of f\nfunction f()\nend\n";
	const std::string text =
		"# ---\n"
		"# description: Formants of the vowels\n"
		"# Task: reading\n"
		"# Pass: 2\n"
		"# tags: [a, b]\n"
		"# list:\n"
		"#   - one\n"
		"# ---\n"
		"\n" + code;
	std::ofstream(path) << text;
	{
		auto s = script_of(path);
		check(str(s->description()) == "Formants of the vowels" && str(s->get_property_value("Task")) == "reading"
		      && s->get_property("Pass").is_numeric() && s->properties().size() == 2 && !s->modified(),
		      "the metadata is read from the comments at the top");
		s->open();
		expect("the text contains the block", str(s->content()), text);
		s->add_property(Property(String("Pass"), 3.0));
		s->add_property(Property(String("Style"), String("yes")));
		s->remove_property(String("Task"));
		check(s->modified(), "a change of metadata modifies the script");
		s->save();
		expect("it is written in place, the other entries are kept", read(path),
			"# ---\n# description: Formants of the vowels\n# Pass: 3\n# tags: [a, b]\n# list:\n#   - one\n"
			"# Style: \"yes\"\n# ---\n\n" + code);
		check(!s->modified(), "the script is saved");
	}

	std::ofstream(path) << code;
	{
		auto s = script_of(path);
		s->set_description(String("First line\nsecond: line"));
		// Another program changes the file in the meantime.
		std::ofstream(path) << code << "print(1)\n";
		s->save();
		expect("a block is added, apart from the code, to the current text of the file", read(path),
			"# ---\n# description: \"First line\\nsecond: line\"\n# ---\n\n" + code + "print(1)\n");
		check(str(script_of(path)->description()) == "First line\nsecond: line", "it is read back");
		s->set_description(String());
		s->save();
		expect("without metadata, the block is removed", read(path), code + "print(1)\n");
		s->set_description(String("Discarded"));
		s->discard_changes();
		check(s->description().empty() && !s->modified(), "changes can be discarded");
	}

	for (std::string header : { "# ----------\n# Title: a script\n# ----------\n", "# ---\n# Title: a script\nprint(1)\n# ---\n",
	                            "# ---\n# Title: a script\n", "\n# ---\n# Title: a script\n# ---\n", "#---x\n# Title: a\n# ---\n", "" })
	{
		std::ofstream(path) << header;
		auto s = script_of(path);
		check(s->properties().empty() && s->description().empty(), "not a block of metadata: " + header.substr(0, header.find('\n')));
	}

	// Line endings of Windows, a `#!` line and a byte order mark (which is dropped when a file is read).
	std::ofstream(path, std::ios::binary) << "\xEF\xBB\xBF#!/usr/bin/env phonometrica\r\nprint(1)\r\n";
	{
		auto s = script_of(path);
		s->add_property(Property(String("Style"), String("été")));
		s->save();
		expect("the line endings are kept, and the `#!` line is still the first one", read(path),
			"#!/usr/bin/env phonometrica\r\n# ---\r\n# Style: été\r\n# ---\r\n\r\nprint(1)\r\n");
		check(str(script_of(path)->get_property_value("Style")) == "été", "and it is read back");
	}

	// Edited in the text and in the inspector at the same time.
	std::ofstream(path) << "# ---\n# Style: a\n# Task: b\n# ---\n";
	{
		auto s = script_of(path);
		s->add_property(Property(String("Task"), String("inspector")));
		expect("changes on both sides are merged", str(s->merge_metadata("# ---\n# Style: text\n# Task: b\n# New: c\n# ---\nx = 1\n")),
			"# ---\n# Style: text\n# Task: inspector\n# New: c\n# ---\nx = 1\n");
		check(str(s->get_property_value("Style")) == "text" && str(s->get_property_value("New")) == "c" && s->modified(),
		      "the script takes the metadata of its text");
	}

	// Saving fails: the changes are not lost.
	std::ofstream(path) << "x = 1\n";
	{
		auto s = script_of(path);
		s->set_description(String("Kept"));
		auto good = s->path();
		s->set_path(S(dir / "no such folder" / "a.phon"), false);
		bool failed = false;
		try { s->save(); } catch (std::exception &) { failed = true; }
		s->set_path(good, false);
		check(failed && s->modified(), "a script that cannot be saved stays modified");
		s->save();
		expect("and is saved later", read(path), "# ---\n# description: Kept\n# ---\n\nx = 1\n");
	}

	// A project saved by version 1.0.0 stored the metadata of the scripts.
	std::ofstream(path) << "# ---\n# Style: file\n# ---\n";
	std::ofstream(dir / "scripts.phon-project") << R"(<?xml version="1.0"?>
<Phonometrica class="Project">
	<Metadata><UUID>scriptmetadata</UUID></Metadata>
	<Scripts>
		<Document class="Script">
			<Path>$PHON_PROJECT/script.phon</Path>
			<Metadata>
				<Description>From the project</Description>
				<Properties>
					<Property type="text"><Category>Style</Category><Value>project</Value></Property>
					<Property type="text"><Category>Task</Category><Value>project</Value></Property>
				</Properties>
			</Metadata>
		</Document>
	</Scripts>
</Phonometrica>
)";
	project->open(S(dir / "scripts.phon-project"));
	auto s = handle_cast<Script>(project->get(S(path)));
	check(s && str(s->get_property_value("Style")) == "file" && str(s->get_property_value("Task")) == "project" && s->modified(),
	      "the metadata of a 1.0.0 project completes that of the file");
	project->save();
	expect("it moves to the file", read(path), "# ---\n# description: From the project\n# Style: file\n# Task: project\n# ---\n");
	check(!contains(read(dir / "scripts.phon-project"), "<Category>"), "and the project no longer stores it");
	project->open(S(dir / "scripts.phon-project"));
	s = handle_cast<Script>(project->get(S(path)));
	check(s && s->properties().size() == 2 && !s->modified(), "reopened: nothing to save");
}


// ── 4. Annotation formats ──────────────────────────────────────────────────────────────────────────────────────────

static std::string annotation_text(const std::string &format)
{
	return "<?xml version=\"1.0\"?>\n"
		"<Phonometrica class=\"Annotation\">\n"
		"\t<Metadata><Description /><Properties /></Metadata>\n"
		"\t<Graph format=\"" + format + "\"><Layers>\n"
		"\t\t<Layer index=\"1\" label=\"words\" instants=\"false\">\n"
		"\t\t\t<Event start=\"0\" end=\"1\" confidence=\"0.5\"><Text>a</Text></Event>\n"
		"\t\t</Layer>\n"
		"\t</Layers></Graph>\n"
		"</Phonometrica>\n";
}

// The message of the error raised by a function, or an empty string.
template<typename F>
static std::string error_of(F f)
{
	try { f(); }
	catch (std::exception &e) { return e.what(); }
	return {};
}

static void test_annotation_formats(const fs::path &dir)
{
	std::printf("\n== Annotation formats\n");
	auto path = dir / "current.phon-annot";
	std::ofstream(path) << annotation_text("2");
	auto annot = Handle<Annotation>::make(nullptr, S(path));
	check(error_of([&] { annot->open(); }).empty() && annot->loaded(), "format 2 is read");

	path = dir / "older.phon-annot";
	std::ofstream(path) << annotation_text("1");
	annot = Handle<Annotation>::make(nullptr, S(path));
	check(contains(error_of([&] { annot->open(); }), "older format (version 1)"), "an older format is refused");

	path = dir / "newer.phon-annot";
	auto newer = annotation_text("3");
	std::ofstream(path) << newer;
	annot = Handle<Annotation>::make(nullptr, S(path));
	check(contains(error_of([&] { annot->open(); }), "more recent version of Phonometrica (annotation format 3)")
	      && !annot->loaded(), "a newer format is refused");
	annot->add_property(Property(String("Speaker"), String("A")));
	check(!error_of([&] { annot->save(); }).empty(), "a change of metadata cannot be saved in it");
	expect("the file is left as it was", read(path), newer);
}


int main()
{
	auto tmp = fs::temp_directory_path() / "phon_test_file_metadata";
	fs::remove_all(tmp);
	fs::create_directories(tmp);

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);

	test_notes(tmp);
	test_project(tmp / "project");
	test_annotation_formats(tmp);
	test_scripts(Project::get(), tmp);

	fs::remove_all(tmp);
	std::printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
	return g_failures == 0 ? 0 : 1;
}
