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
 * Purpose: headless test of atomic file saves (phon/utils/atomic_file.hpp) and of the writers built on them: XML      *
 * documents (write_xml), TextGrids, CSV files, annotations and projects. A normal save replaces the file; a save into *
 * a read-only directory or over a read-only file throws and leaves the original untouched; a failure in the middle of *
 * writing (an exception, or a real write error caused by a file size limit) leaves the original intact; no temporary *
 * file is left behind; a document that could not be saved stays modified.                                             *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <phon/runtime.hpp>
#include <phon/utils/atomic_file.hpp>
#include <phon/utils/text.hpp>
#include <phon/utils/xml.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/annotation_data.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>

#ifndef _WIN32
#	include <csignal>
#	include <sys/resource.h>
#	include <sys/stat.h>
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

// Names of the files in `dir`, sorted.
static std::vector<std::string> listing(const fs::path &dir)
{
	std::vector<std::string> names;
	for (auto &entry : fs::directory_iterator(dir))
		names.push_back(entry.path().filename().string());
	std::sort(names.begin(), names.end());
	return names;
}

static bool only(const fs::path &dir, std::vector<std::string> expected)
{
	std::sort(expected.begin(), expected.end());
	auto names = listing(dir);
	if (names == expected)
		return true;
	std::printf("    directory contains:");
	for (auto &name : names)
		std::printf(" %s", name.c_str());
	std::printf("\n");
	return false;
}

// Run `f`, which must throw a SaveError whose message names `name`.
template<class F>
static bool throws_save_error(F &&f, const std::string &name)
{
	try
	{
		f();
	}
	catch (SaveError &e)
	{
		std::string msg = e.what();
		if (msg.find(name) == std::string::npos)
		{
			std::printf("    unexpected message: %s\n", msg.c_str());
			return false;
		}
		return true;
	}
	catch (std::exception &e)
	{
		std::printf("    unexpected exception type: %s\n", e.what());
		return false;
	}
	return false;
}

static void make_writable(const fs::path &p)
{
	std::error_code ec;
	fs::permissions(p, fs::perms::owner_all, fs::perm_options::add, ec);
}

static void make_read_only(const fs::path &p)
{
	fs::permissions(p, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
	                fs::perm_options::remove);
}

// Permission checks do not apply to the superuser: the read-only tests are meaningless then.
static bool can_test_permissions()
{
#ifdef _WIN32
	return true;
#else
	return geteuid() != 0;
#endif
}

static xml_document make_xml(const char *value)
{
	xml_document doc;
	auto root = doc.append_child("Phonometrica");
	add_data_node(root, "Value", value);
	return doc;
}

static Array<Layer> make_layers(const char *text)
{
	Array<Layer> layers;
	Layer layer("words", false);
	layer.add_interval(0.0, 0.5, text);
	layer.add_interval(0.5, 1.0, "end");
	layers.append(std::move(layer));
	return layers;
}

static void test_helper(const fs::path &dir)
{
	auto file = dir / "plain.txt";
	auto name = file.filename().string();

	// A new file.
	write_file_atomically(str(file), "first version\n");
	check(slurp(file) == "first version\n", "a new file is created with the content");
	check(only(dir, {name}), "no temporary file remains after creating a file");

	// Replacing it.
	write_file_atomically(str(file), "second version\n");
	check(slurp(file) == "second version\n", "an existing file is replaced");
	check(only(dir, {name}), "no temporary file remains after replacing a file");

	// The temporary file lives next to the destination until commit().
	{
		AtomicFile atomic(str(file));
		atomic.write("third version\n");
		check(fs::exists(atomic.temp_path()) && fs::path(atomic.temp_path()).parent_path() == dir,
		      "the temporary file is created in the destination directory");
		check(slurp(file) == "second version\n", "the destination is untouched before commit()");
		atomic.commit();
		check(atomic.temp_path().empty(), "commit() consumes the temporary file");
	}
	check(slurp(file) == "third version\n", "commit() replaces the destination");

	// Destroyed without commit: nothing happens.
	{
		AtomicFile atomic(str(file));
		atomic.write("abandoned\n");
	}
	check(slurp(file) == "third version\n", "an uncommitted save leaves the original intact");
	check(only(dir, {name}), "an uncommitted save leaves no temporary file");

	// A failure in the middle of writing.
	bool thrown = false;
	try
	{
		write_atomically(str(file), [](File &f) {
			f.write(String("partial content that must never reach the disk"));
			throw std::runtime_error("simulated failure");
		});
	}
	catch (std::runtime_error &e)
	{
		thrown = std::string(e.what()) == "simulated failure";
	}
	check(thrown, "an exception thrown while writing propagates");
	check(slurp(file) == "third version\n", "a failure in the middle of writing leaves the original intact");
	check(only(dir, {name}), "a failure in the middle of writing leaves no temporary file");

	// Saving over a directory.
	fs::create_directory(dir / "folder");
	check(throws_save_error([&] { write_file_atomically(str(dir / "folder"), "x"); }, "folder"),
	      "saving over a directory throws a SaveError naming it");
	fs::remove(dir / "folder");

	// Saving into a directory that does not exist.
	check(throws_save_error([&] { write_file_atomically(str(dir / "missing" / "file.txt"), "x"); }, "file.txt"),
	      "saving into a missing directory throws a SaveError naming the file");

#ifndef _WIN32
	// Permissions of the original are kept.
	fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read);
	write_file_atomically(str(file), "fourth version\n");
	check(fs::status(file).permissions() == (fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read),
	      "the permissions of the original file are kept");

	// A symbolic link stays a link: the file it points to is replaced.
	auto link = dir / "link.txt";
	fs::create_symlink(file.filename(), link);
	write_file_atomically(str(link), "through the link\n");
	check(fs::is_symlink(link), "saving through a symbolic link keeps the link");
	check(slurp(file) == "through the link\n", "saving through a symbolic link replaces its target");
	check(only(dir, {name, "link.txt"}), "no temporary file remains after saving through a link");
	fs::remove(link);
#endif

	fs::remove(file);
}

static void test_read_only(const fs::path &dir)
{
	if (!can_test_permissions())
	{
		std::printf("running as the superuser: read-only tests skipped\n");
		return;
	}

	// A read-only file in a writable directory: it must not be replaced (as with QSaveFile).
	auto file = dir / "locked.txt";
	spit(file, "original\n");
	make_read_only(file);

	check(throws_save_error([&] { write_file_atomically(str(file), "new content\n"); }, "locked.txt"),
	      "saving over a read-only file throws a SaveError naming it");
	check(slurp(file) == "original\n", "a read-only file is left untouched");
	check(only(dir, {"locked.txt"}), "no temporary file remains after failing on a read-only file");

	check(throws_save_error([&] { write_xml(make_xml("new"), str(file)); }, "locked.txt"),
	      "write_xml over a read-only file throws a SaveError");
	check(throws_save_error([&] { write_textgrid(str(file), make_layers("new")); }, "locked.txt"),
	      "write_textgrid over a read-only file throws a SaveError");
	check(slurp(file) == "original\n" && only(dir, {"locked.txt"}),
	      "after the failed XML and TextGrid saves, the file is intact and no temporary file remains");
	make_writable(file);
	fs::remove(file);

#ifndef _WIN32
	// A writable file in a read-only directory: the temporary file cannot be created.
	auto sub = dir / "read_only_dir";
	fs::create_directory(sub);
	auto inner = sub / "doc.xml";
	write_xml(make_xml("before"), str(inner));
	std::string before = slurp(inner);
	fs::permissions(sub, fs::perms::owner_read | fs::perms::owner_exec);

	check(throws_save_error([&] { write_xml(make_xml("after"), str(inner)); }, "doc.xml"),
	      "saving into a read-only directory throws a SaveError naming the file");
	check(slurp(inner) == before, "a file in a read-only directory is left untouched");
	check(throws_save_error([&] { write_file_atomically(str(sub / "new.txt"), "x"); }, "new.txt"),
	      "creating a file in a read-only directory throws a SaveError");
	check(only(sub, {"doc.xml"}), "no temporary file remains in a read-only directory");

	fs::permissions(sub, fs::perms::owner_all);
	fs::remove_all(sub);
#endif
}

#ifndef _WIN32
// A real write error in the middle of a save: a file size limit makes write(2) fail with EFBIG once the temporary file
// reaches it, as a full disk would with ENOSPC.
static void test_write_error(const fs::path &dir)
{
	auto file = dir / "big.txt";
	spit(file, "small original\n");

	struct rlimit old_limit;
	getrlimit(RLIMIT_FSIZE, &old_limit);
	auto old_handler = std::signal(SIGXFSZ, SIG_IGN);
	struct rlimit limit = old_limit;
	limit.rlim_cur = 64 * 1024;
	if (setrlimit(RLIMIT_FSIZE, &limit) != 0)
	{
		std::printf("cannot set a file size limit: write error test skipped\n");
		std::signal(SIGXFSZ, old_handler);
		return;
	}

	std::string content(1024 * 1024, 'x');
	bool thrown = throws_save_error([&] { write_file_atomically(str(file), content); }, "big.txt");

	Array<Layer> layers;
	Layer layer("words", false);
	for (int i = 0; i < 5000; i++)
		layer.add_interval(i, i + 1, "a reasonably long label so that the TextGrid exceeds the limit");
	layers.append(std::move(layer));
	bool thrown_tg = throws_save_error([&] { write_textgrid(str(file), layers); }, "big.txt");

	setrlimit(RLIMIT_FSIZE, &old_limit);
	std::signal(SIGXFSZ, old_handler);

	check(thrown, "a write error in the middle of a save throws a SaveError");
	check(thrown_tg, "a write error in the middle of a TextGrid export throws a SaveError");
	check(slurp(file) == "small original\n", "a write error in the middle of a save leaves the original intact");
	check(only(dir, {"big.txt"}), "a write error leaves no temporary file");
	fs::remove(file);
}
#endif

static void test_writers(const fs::path &dir)
{
	// XML
	auto xml = dir / "doc.xml";
	write_xml(make_xml("one"), str(xml));
	write_xml(make_xml("two"), str(xml));
	{
		xml_document doc;
		auto root = read_xml(doc, str(xml));
		check(std::string(root.child("Value").text().as_string()) == "two", "write_xml replaces an XML document");
	}

	// TextGrid
	auto tg = dir / "words.TextGrid";
	write_textgrid(str(tg), make_layers("hello"));
	write_textgrid(str(tg), make_layers("world"));
	{
		Array<Layer> layers;
		read_textgrid(str(tg), layers);
		check(layers.size() == 1 && layers[0].count() == 2 && layers[0].events[0].text == "world",
		      "write_textgrid replaces a TextGrid");
	}

	// CSV
	auto csv = dir / "table.csv";
	Array<Array<String>> rows;
	Array<String> row;
	row.append("a");
	row.append("b");
	rows.append(row);
	utils::write_csv(str(csv), rows, ",");
	check(slurp(csv) == "a,b\n", "write_csv writes a CSV file");
	rows[0][0] = "a, \"b\"";
	utils::write_csv(str(csv), rows, ",");
	check(slurp(csv) == "\"a, \"\"b\"\"\",b\n", "write_csv puts in quotes the cells that need it");

	check(only(dir, {"doc.xml", "table.csv", "words.TextGrid"}), "the writers leave no temporary file");
	fs::remove(xml);
	fs::remove(tg);
	fs::remove(csv);
}

// A document or project that could not be saved stays modified, so that the user is asked again before losing it.
static void test_documents(const fs::path &dir)
{
	if (!can_test_permissions())
		return;

	auto path = dir / "speech.phon-annot";
	auto annot = Handle<Annotation>::make();
	annot->open();
	annot->append_layer(make_layers("first")[0]);
	annot->set_path(str(path), true);
	annot->save();
	check(!annot->modified() && fs::exists(path), "an annotation is saved and no longer modified");
	std::string saved = slurp(path);

	annot->append_layer(make_layers("second")[0]);
	check(annot->content_modified(), "the annotation is modified again");
	make_read_only(path);
	check(throws_save_error([&] { annot->save(); }, "speech.phon-annot"),
	      "saving an annotation over a read-only file throws a SaveError naming it");
	check(annot->content_modified() && annot->modified(), "an annotation that could not be saved stays modified");
	check(slurp(path) == saved, "the annotation file is intact after the failed save");
	make_writable(path);
	annot->save();
	check(!annot->modified() && slurp(path) != saved, "the annotation is saved once the file is writable again");

	// The project file.
	auto *project = Project::get();
	auto project_path = dir / "corpus.phon-project";
	project->save(str(project_path));
	check(!project->modified() && fs::exists(project_path), "a project is saved and no longer modified");
	std::string project_saved = slurp(project_path);

	project->modify();
	make_read_only(project_path);
	check(throws_save_error([&] { project->save(); }, "corpus.phon-project"),
	      "saving a project over a read-only file throws a SaveError naming it");
	check(project->modified(), "a project that could not be saved stays modified");
	check(slurp(project_path) == project_saved, "the project file is intact after the failed save");

	// Save as: if the new location cannot be written, the project keeps its old path.
	auto other = dir / "elsewhere" / "copy.phon-project";
	check(throws_save_error([&] { project->save(str(other)); }, "copy.phon-project"),
	      "saving a project as a file in a missing directory throws a SaveError");
	check(project->path() == str(project_path), "a project that could not be saved as keeps its old path");

	make_writable(project_path);
	project->save();
	check(!project->modified(), "the project is saved once the file is writable again");

	fs::remove(path);
	fs::remove(project_path);
	check(only(dir, {}), "no temporary file remains after the document tests");
}

// Documents that exist only in memory, such as the datasets that predict() and filter() add to the project in scripts,
// have no file: saving the project must neither fail because of them nor write them into the project file, which
// could not load them again. They stay in the project until it is closed.
static void test_in_memory_documents(const fs::path &dir)
{
	auto *project = Project::get();
	auto ds = Dataset::create_empty(2);
	ds->add_numeric_column(String("x"), { 1.0, 2.0 });
	ds->set_label(String("predict(model)"), false);
	project->data()->append(ds, false);
	check(project->modified() || ds->modified(), "a dataset in memory is unsaved");

	auto project_path = dir / "memory.phon-project";
	std::string error;
	try { project->save(str(project_path)); }
	catch (std::exception &e) { error = e.what(); }
	check(error.empty() && fs::exists(project_path),
	      "a project holding a dataset in memory only is saved" + (error.empty() ? "" : " (" + error + ")"));
	std::string saved = fs::exists(project_path) ? slurp(project_path) : std::string();
	check(saved.find("Dataset") == std::string::npos, "the dataset in memory is not written into the project file");
	check(project->get_datasets().size() == 1, "the dataset in memory stays in the project");

	ds->detach(false);
	fs::remove(project_path);
}

int main(int argc, char **argv)
{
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

	auto dir = fs::temp_directory_path() / ("phon_test_atomic_save_" + std::to_string(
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
		test_helper(dir);
		test_read_only(dir);
#ifndef _WIN32
		test_write_error(dir);
#endif
		test_writers(dir);
		test_documents(dir);
		test_in_memory_documents(dir);
	}
	catch (std::exception &e)
	{
		std::printf("unexpected exception: %s\n", e.what());
		++g_failures;
	}

	// Clean up, restoring write permissions first.
	std::error_code ec;
	for (auto &entry : fs::recursive_directory_iterator(dir, ec))
		make_writable(entry.path());
	fs::remove_all(dir, ec);

	Project::destroy();

	if (g_failures)
		std::printf("\n%d check(s) FAILED\n", g_failures);
	else
		std::printf("\nall checks passed\n");
	return g_failures ? 1 : 0;
}
