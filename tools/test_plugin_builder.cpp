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
 * Created: 20/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: what plugin authors need: create a plugin from a template, list its files, check it, and write the ZIP     *
 * Purpose: test of plugin authoring: a plugin created from the template is valid and loads; its problems are found;   *
 * the ZIP archive holds the right files in the right folder and installs; the source of a plugin is found.            *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <phon/runtime.hpp>
#include <phon/application/plugin_builder.hpp>
#include <phon/application/plugin_installer.hpp>
#include <phon/application/plugin_manager.hpp>
#include <phon/application/plugin_sources.hpp>
#include <phon/application/settings.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/zip.hpp>

using namespace phonometrica;
namespace fs = std::filesystem;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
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

static void write(const fs::path &path, const std::string &text)
{
	fs::create_directories(path.parent_path());
	std::ofstream(path, std::ios::binary) << text;
}

static std::string read(const fs::path &path)
{
	std::ifstream in(path, std::ios::binary);
	return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The message of the error that `f` throws, or an empty string.
template<class F>
static std::string error_of(F f)
{
	try { f(); }
	catch (std::exception &e) { return e.what(); }
	return {};
}

static bool contains(const std::string &s, const std::string &part)
{
	return s.find(part) != std::string::npos;
}

static bool has_problem(const std::vector<PluginBuilder::Problem> &problems, const std::string &file, const std::string &part,
                        intptr_t line = -1)
{
	for (auto &p : problems)
		if (str(p.file) == file && contains(str(p.message), part) && (line < 0 || p.line == line))
			return true;
	return false;
}

int main(int, char **argv)
{
	auto root = fs::temp_directory_path() / "phon_test_plugin_builder";
	fs::remove_all(root);
	fs::create_directories(root);

	Runtime rt;
	// The settings, which the application reads from the user's profile: an empty table here.
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));
	PluginBuilder builder(rt);

	// ── Creation ────────────────────────────────────────────────────────────────────────────────────────────────────
	PluginBuilder::Template t;
	t.id = "my-tools";
	t.name = "My \"tools\" {v1} \\ étude";
	t.version = "0.1";
	t.description = "First line\nSecond {line} \"quoted\"";
	t.repository = "https://github.com/someone/my-tools";
	t.protocols = t.documentation = t.resources = t.initialize = true;
	auto work = root / "work";
	auto folder = fs::path(str(builder.create(t, S(work))));
	check(folder == work / "my-tools", "the folder is named after the id");
	auto manifest = Plugin::read_manifest(rt, S(folder));
	check(manifest.id == t.id && manifest.name == t.name && manifest.version == t.version, "id, name and version are read back");
	check(manifest.description == t.description && manifest.repository == t.repository, "description and repository are read back");
	check(manifest.actions.size() == 2, "two actions: the example and the help page");
	check(Plugin::check_requirement(manifest).empty(), "the plugin works with this version");
	for (auto *name : { "README.md", "initialize.phon", "Scripts/example.phon", "Documentation/help.md" })
		check(fs::is_regular_file(folder / name), std::string("created: ") + name);
	check(fs::is_directory(folder / "Protocols") && fs::is_directory(folder / "Resources"), "created: the empty folders");
	check(builder.check(S(folder)).empty(), "the new plugin has no problem");
	for (auto &p : builder.check(S(folder)))
		std::printf("    %s:%d: %s\n", p.file.data(), int(p.line), p.message.data());
	check(contains(error_of([&] { builder.create(t, S(work)); }), "already exists"), "an existing folder is not overwritten");
	t.id = "2bad id";
	check(contains(error_of([&] { builder.create(t, S(work)); }), "not a valid identifier"), "an invalid id is refused");

	PluginBuilder::Template minimal;
	minimal.id = minimal.name = "bare";
	auto bare = fs::path(str(builder.create(minimal, S(work))));
	check(builder.check(S(bare)).empty() && !fs::exists(bare / "Documentation"), "a minimal plugin is valid");

	// It loads, without an error.
	{
		PluginManager manager(rt, {});
		check(error_of([&] { manager.load(S(folder)); }).empty(), "the new plugin loads");
		check(manager.find("MY-TOOLS") != nullptr, "the new plugin is found");
	}

	// ── Files ───────────────────────────────────────────────────────────────────────────────────────────────────────
	write(folder / "Protocols/code.phon-protocol",
	      R"({ "type": "coding_protocol", "name": "P", "layer_index": 1, "fields": [ { "name": "F", "match_all": "[0-1]", "values": [ { "match": "0", "text": "no" } ] } ] })");
	write(folder / "Scripts/sub/module.phon", "function my_f()\n    return 1\nend\n");
	write(folder / "Resources/data.csv", "a,b\n");
	std::string listed;
	for (auto &file : PluginBuilder::files(S(folder)))
		listed += str(file.name) + "|";
	check(listed == "description.phon|Scripts/example.phon|Scripts/sub/module.phon|initialize.phon|"
	                "Protocols/code.phon-protocol|Documentation/help.md|README.md|", "the files to edit are listed in order");
	if (builder.check(S(folder)).size() != 0)
		for (auto &p : builder.check(S(folder)))
			std::printf("    %s:%d: %s\n", p.file.data(), int(p.line), p.message.data());
	check(builder.check(S(folder)).empty(), "a protocol and a module are fine");

	// ── Archive ─────────────────────────────────────────────────────────────────────────────────────────────────────
	write(folder / ".git/config", "x");
	write(folder / ".DS_Store", "x");
	write(folder / "Scripts/.DS_Store", "x");
	write(folder / "__MACOSX/Scripts/._example.phon", "x");
	write(folder / "Thumbs.db", "x");
	write(folder / "ignore.txt", "");
	write(folder / "Resources/ignore.txt", "kept");
	write(folder / "old-0.0.ZIP", "x");
	write(folder / "Scripts/example.phon~", "x");
	write(folder / "Resources/étude.txt", std::string("\0\1\r\n\xff", 5));
	write(folder / "Resources/empty.txt", "");
	fs::permissions(folder / "Scripts/example.phon", fs::perms(0400)); // read-only on the author's computer
	std::string big;
	for (unsigned i = 0; i < 300000; i++) big += char((i * 7919u) >> 3);
	write(folder / "Resources/big.bin", big);

	check(str(PluginBuilder::archive_name(manifest)) == "my-tools-0.1.zip", "the archive is named after the id and the version");
	auto archive = root / "my-tools-0.1.zip";
	auto count = builder.build(S(folder), S(archive));
	check(count == 12, "12 files in the archive (" + std::to_string(count) + ")");
	check(!fs::exists(root / "my-tools-0.1.zip.part"), "no temporary archive is left");

	auto out = root / "out";
	fs::create_directories(out);
	utils::unzip(S(archive), S(out));
	int top = 0;
	for (auto &entry : fs::directory_iterator(out)) { (void) entry; top++; }
	check(top == 1 && fs::is_directory(out / "my-tools"), "the archive holds a single folder named after the id");
	for (auto *name : { ".git", ".DS_Store", "Scripts/.DS_Store", "__MACOSX", "Thumbs.db", "ignore.txt", "old-0.0.ZIP",
	                    "Scripts/example.phon~" })
		check(!fs::exists(out / "my-tools" / name), std::string("left out: ") + name);
	check(read(out / "my-tools/Resources/big.bin") == big, "a large file is unchanged");
	check(read(out / "my-tools/Resources/étude.txt") == read(folder / "Resources/étude.txt"), "a name with an accent and binary content");
	check(fs::exists(out / "my-tools/Resources/empty.txt"), "an empty file");
#ifndef _WIN32
	check((fs::status(out / "my-tools/Scripts/example.phon").permissions() & fs::perms(0700)) == fs::perms(0600), "the files can be edited once unpacked");
#endif

	// It installs, and building again replaces the archive.
	auto plugin_dir = root / "Plugins";
	PluginInstaller installer(rt, S(plugin_dir));
	auto installed = fs::path(str(installer.commit(installer.stage(S(archive)))));
	check(installed == plugin_dir / "my-tools" && fs::exists(installed / "description.phon"), "the archive installs");
	check(builder.build(S(folder), S(archive)) == count, "an existing archive is replaced");
	auto before = read(archive);
	write(folder / "description.phon", "{ \"name\": get_name() }");
	check(!error_of([&] { builder.build(S(folder), S(archive)); }).empty() && read(archive) == before,
	      "a plugin with an invalid description is refused and the archive is left as it was");

	// ── Problems ────────────────────────────────────────────────────────────────────────────────────────────────────
	check(has_problem(builder.check(S(folder)), "description.phon", "literal", 1), "code in the description, with its line");
	write(folder / "description.phon", "{ \"name\": \"X\", \"requires\": \"99.0\", \"actions\": [ { \"name\": \"A\", \"target\": \"no.phon\" },"
	      " { \"name\": \"B\", \"target\": \"no.md\" } ] }");
	write(folder / "Scripts/broken.phon", "var x = 1\nvar y = (\n");
	write(folder / "Protocols/broken.json", "{ \"type\": ");
	auto problems = builder.check(S(folder));
	check(has_problem(problems, "description.phon", "needs Phonometrica 99.0"), "a plugin that needs a newer version");
	check(has_problem(problems, "description.phon", "Scripts/no.phon"), "the missing script of an action");
	check(has_problem(problems, "description.phon", "Documentation/no.md"), "the missing page of an action");
	check(has_problem(problems, "Scripts/broken.phon", "") && !has_problem(problems, "Scripts/broken.phon", "", 0), "a syntax error, with its line");
	check(has_problem(problems, "Protocols/broken.json", ""), "an invalid protocol");
	write(folder / "description.phon", "{ \"name\": \"X\", \"actions\": [ { \"name\": \"A\", \"target\": \"help.html\" } ] }");
	check(has_problem(builder.check(S(folder)), "description.phon", "Markdown"), "an HTML page is refused");
#ifndef _WIN32
	fs::create_symlink(root, folder / "link");
	check(has_problem(builder.check(S(folder)), "link", "symbolic link"), "a symbolic link is reported");
	auto names = PluginBuilder::packaged_files(S(folder));
	check(std::none_of(names.begin(), names.end(), [](const String &n) { return n.starts_with("link"); }), "a symbolic link is not followed");
#endif
	check(!builder.check(S(root / "nowhere")).empty(), "a missing folder is a problem, not a crash");

	write(root / "damaged.zip", before.substr(0, before.size() / 2));
	check(contains(error_of([&] { installer.stage(S(root / "damaged.zip")); }), "Cannot unpack"), "a damaged archive is reported as such");

	// ── Running the text of an editor with the plugin's module ──────────────────────────────────────────────────────
	{
		auto p = plugin_dir / "runner";
		write(p / "description.phon", "{ \"name\": \"Runner\" }");
		write(p / "initialize.phon", "var counter = 41\n");
		write(p / "Scripts/run.phon", "this file is not read\n");
		PluginManager manager(rt, {});
		auto *plugin = manager.load(S(p));
		auto v = rt.run_file_text("counter += 1\ncounter", S(p / "Scripts/run.phon"), plugin->context());
		check(v.to<intptr_t>() == 42, "the text of an editor runs with the plugin's module");
		check(!error_of([&] { rt.do_string("counter"); }).empty(), "its names do not reach the console");
		check(!error_of([&] { rt.run_file_text("counter", S(p / "Scripts/run.phon")); }).empty(), "without the module, the name is unknown");
	}

	// ── Sources ─────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		Settings::set_value("plugin_sources", Array<Variant>());
		auto clones = root / "clones";
		write(clones / "my-tools/description.phon", "{ \"name\": \"Clone\" }");
		write(clones / "my-tools/Scripts/example.phon", "");
		write(plugin_dir / "broken/description.phon", "{ oops");
		write(plugin_dir / ".backup/old/description.phon", "{ \"name\": \"Old\" }");
		PluginSources sources(rt, S(plugin_dir));
		auto all = sources.folders();
		check(all.size() == 3, "installed plugins are listed, broken ones too, hidden folders are not (" + std::to_string(all.size()) + ")");
		auto file = plugin_dir / "my-tools/Scripts/example.phon";
		check(str(sources.source_of(S(file))) == file.string(), "without a source elsewhere, the installed file is edited");
		sources.remember(S(clones / "my-tools"));
		sources.remember(S(clones / "my-tools/"));
		sources.remember(S(plugin_dir / "runner"));
		all = sources.folders();
		check(all.size() == 3 && std::count_if(all.begin(), all.end(), [](auto &f) { return !f.in_place; }) == 1,
		      "the source replaces the installed copy in the list, once");
		check(fs::equivalent(str(sources.source_of(S(file))), clones / "my-tools/Scripts/example.phon"), "the source is edited, not the copy");
		auto only_here = plugin_dir / "my-tools/README.md";
		check(str(sources.source_of(S(only_here))) == only_here.string(), "a file that the source does not have is left alone");
		check(str(sources.owner(S(clones / "my-tools/Scripts/example.phon")).id) == "my-tools", "the plugin of a source file");
		check(str(sources.owner(S(file)).id) == "my-tools", "the plugin of an installed file");
		check(sources.owner(S(root / "my-tools-0.1.zip")).path.empty(), "a file outside any plugin");
		check(sources.owner(S(clones / "my-tools-2/x.phon")).path.empty(), "a folder whose name starts the same");
		check(contains(error_of([&] { sources.remember(S(root)); }), "not a plugin"), "a folder without a description is refused");
		fs::remove_all(clones);
		check(sources.folders().size() == 3 && str(sources.source_of(S(file))) == file.string(), "a source that was deleted is ignored");
	}

	fs::remove_all(root);
	std::printf("\n%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
