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
#include <phon/application/plugin_resources.hpp>
#include <phon/application/plugin_builder.hpp>
#include <phon/application/plugin_installer.hpp>
#include <phon/application/plugin_manager.hpp>
#include <phon/application/plugin_sources.hpp>
#include <phon/application/project.hpp>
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
#ifndef _WIN32
	// The user's folder, where plugins are installed.
	setenv("HOME", (root / "home").string().c_str(), 1);
	setenv("XDG_CONFIG_HOME", (root / "home/.config").string().c_str(), 1);
	fs::create_directories(root / "home/.config");
#endif
#ifdef __APPLE__
	// The models folder: macOS ignores HOME and XDG_DATA_HOME for it.
	setenv("CFFIXED_USER_HOME", (root / "home").string().c_str(), 1);
#endif

	Runtime rt;
	// The settings, which the application reads from the user's profile: an empty table here.
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt); // the script functions
	Settings::initialize(&rt, String(argv[0]));
	PluginBuilder builder(rt);

	// ── Creation ────────────────────────────────────────────────────────────────────────────────────────────────────
	PluginBuilder::Template t;
	t.id = "my-tools";
	t.name = "My \"tools\" {v1} \\ étude";
	t.version = "0.1";
	t.description = "First line\nSecond {line} \"quoted\"";
	t.repository = "https://github.com/someone/my-tools";
	t.protocols = t.dictionaries = t.documentation = t.resources = t.initialize = true;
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

	// ── Commands ───────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		auto p = root / "commands/My-Tools";
		auto describe = [&](const std::string &actions) {
			write(p / "description.phon", "{ \"name\": \"Tools\", \"actions\": [ " + actions + " ] }");
		};
		for (auto *name : { "Add metadata.phon", "add-metadata.phon", "étiquettes.phon", "x.phon" })
			write(p / "Scripts" / fs::u8path(name), "print(1)\n");
		write(p / "Protocols/Schwa codes.json", R"({ "type": "coding_protocol", "version": "1.0", "name": "Schwa", "fields": [] })");
		describe(R"({ "name": "A", "target": "Add metadata.phon", "where": "speech" },
			{ "name": "B", "target": "add-metadata.phon", "where": ["file.import", "sound.measure"], "when": ["annotation", "event"] },
			{ "name": "C", "target": "étiquettes.phon" }, { "name": "D", "target": "x.phon", "id": "add_metadata" })");
		auto m = Plugin::read_manifest(rt, S(p));
		check(str(m.actions[3].id) == "add_metadata" && str(m.actions[0].id) == "add_metadata_2" && str(m.actions[1].id) == "add_metadata_3",
		      "the id of a command is the name of its script, unless it is taken");
		check(str(m.actions[2].id) == "tiquettes", "an id only has plain letters");
		check(m.actions[0].places.size() == 1 && m.actions[1].places.size() == 2 && m.actions[1].conditions.size() == 2 && m.actions[2].places.empty(),
		      "\"where\" and \"when\" hold a string or a list");
		check(builder.check(S(p)).empty(), "commands with known places and conditions have no problem");
		{
			PluginManager manager(rt, {});
			auto *plugin = manager.load(S(p));
			check(str(plugin->command_id(plugin->actions()[3])) == "plugin.my-tools.add_metadata", "the permanent id of a command");
			check(str(plugin->protocol_command_id(0)) == "plugin.my-tools.protocol.schwa_codes", "the permanent id of a protocol");
			write(p / "Protocols/.hidden", "");
			check(Plugin::protocol_files(S(p)).size() == 1 && plugin->protocols().size() == 1, "protocols are counted without loading the plugin");
			fs::remove(p / "Protocols/.hidden");
		}
		describe(R"({ "name": "A", "target": "x.phon", "where": "speach", "when": ["sound", "moon"] })");
		auto found = builder.check(S(p));
		check(found.size() == 2 && has_problem(found, "description.phon", "\"speach\" in \"where\"") && has_problem(found, "description.phon", "\"moon\" in \"when\""),
		      "unknown places and conditions are reported");
		check(error_of([&] { PluginManager manager(rt, {}); manager.load(S(p)); }).empty(), "but the plugin loads");
		for (auto &[text, message] : std::vector<std::pair<std::string, std::string>>{
			{ R"({ "name": "A", "target": "x.phon", "id": "Add" })", "invalid id" }, { R"({ "name": "A", "target": "x.phon", "where": 1 })", "must be a string or a list" },
			{ R"({ "name": "A", "target": "x.phon", "when": [1] })", "must contain strings" },
			{ R"({ "name": "A", "target": "x.phon", "id": "a" }, { "name": "B", "target": "x.phon", "id": "a" })", "two actions have the id" } })
		{
			describe(text);
			check(contains(error_of([&] { Plugin::read_manifest(rt, S(p)); }), message), "refused: " + message);
		}
	}

	// ── Dictionaries ────────────────────────────────────────────────────────────────────────────────────────────────
	{
		auto p = root / "dicts/lexicons";
		auto describe = [&](const std::string &dictionaries) {
			write(p / "description.phon", "{ \"name\": \"Lexicons\", \"version\": \"1.2\", \"dictionaries\": " + dictionaries + " }");
		};
		const std::string one = R"({ "id": "lex-one", "name": "One", "file": "one/one.dict", "language": "fr-fr", "license": "CC BY-SA 4.0", "citation": "Ref A" })";
		const std::string two = R"({ "id": "lex-two", "file": "two.dict", "license": "CC0", "citation": ["Ref B", "Ref C"] })";
		write(p / "Dictionaries/one/one.dict", "chat\tʃ a\n");
		write(p / "Dictionaries/one/one.phonemap", "a\ta\n");
		write(p / "Dictionaries/two.dict", "chien\tʃ j ɛ̃\n");
		describe("[" + one + ", " + two + "]");
		auto m = Plugin::read_manifest(rt, S(p));
		check(m.dictionaries.size() == 2, "a plugin with two dictionaries");
		check(str(m.dictionaries[0].name) == "One" && str(m.dictionaries[1].name) == "lex-two", "the name of a dictionary is its id by default");
		check(str(m.dictionaries[0].license) == "CC BY-SA 4.0" && str(m.dictionaries[1].license) == "CC0", "each dictionary has its license");
		check(m.dictionaries[0].citation.size() == 1 && m.dictionaries[1].citation.size() == 2, "each dictionary has its references");
		check(builder.check(S(p)).empty(), "a plugin with only dictionaries has no problem");
		{
			PluginManager manager(rt, {});
			auto *plugin = manager.load(S(p));
			check(plugin && !plugin->has_entries(), "it loads, and has no menu");
		}

#ifndef _WIN32 // elsewhere, the folder of the user's plugins cannot be redirected
		// Installed in the user's folder, they are found by id.
		PluginInstaller user(rt, Settings::plugin_directory());
		auto lexicons = root / "lexicons.zip";
		check(builder.build(S(p), S(lexicons)) == 4, "the archive holds the dictionaries and the phone map");
		auto at = fs::path(str(user.commit(user.stage(S(lexicons)))));
		auto found = installed_dictionaries(rt);
		check(found.size() == 2 && str(found[0].info.name) == "One" && str(found[0].plugin_version) == "1.2", "the installed dictionaries are listed");
		check(fs::path(str(find_dictionary(rt, "LEX-ONE"))) == at / "Dictionaries/one/one.dict", "a dictionary is found by its id");
		check(str(find_dictionary(rt, "/some/where/x.dict")) == "/some/where/x.dict", "a path is left alone");
		check(contains(error_of([&] { find_dictionary(rt, "nope"); }), "installed: lex-one, lex-two"), "an unknown name is an error");
		check(contains(error_of([&] { rt.do_string("phonetize(\"chat\", { \"dictionary\": \"nope\" })"); }), "No dictionary named"), "a script gets this error");
		check(str(rt.do_string("phonetize(\"chat\", { \"dictionary\": \"lex-one\" })").to<String>()) == "ʃa", "a script names a dictionary");
		check(rt.do_string("len(get_dictionaries())").to<intptr_t>() == 2, "get_dictionaries()");
		check(str(rt.do_string("get_dictionaries()[2][\"citation\"][2]").to<String>()) == "Ref C", "get_dictionaries() gives the references");
		write(at.parent_path() / "other/description.phon", R"({ "name": "Other", "dictionaries": [ { "id": "lex-one", "file": "x.dict" } ] })");
		write(at.parent_path() / "other/Dictionaries/x.dict", "a\ta\n");
		check(contains(error_of([&] { find_dictionary(rt, "lex-one"); }), "both have a dictionary"), "the same name in two plugins is ambiguous");
		write(at.parent_path() / "other/ignore.txt", "");
		check(error_of([&] { find_dictionary(rt, "lex-one"); }).empty(), "a disabled plugin does not count");
		check(installed_dictionaries(rt).size() == 2, "its dictionaries are not offered");
		auto off = disabled_dictionaries(rt);
		check(off.size() == 1 && str(off[0].plugin) == "Other" && fs::path(str(off[0].path)) == at.parent_path() / "other/Dictionaries/x.dict",
		      "they are known as those of a disabled plugin");

#endif

		// Problems.
		describe(R"([ { "id": "a", "file": "no.dict" } ])");
		auto found_problems = builder.check(S(p));
		check(has_problem(found_problems, "description.phon", "no \"license\" key"), "a dictionary without a license");
		check(has_problem(found_problems, "description.phon", "Dictionaries/no.dict"), "a missing dictionary");
		check(contains(error_of([&] { PluginManager manager(rt, {}); manager.load(S(p)); }), "cannot find dictionary"), "a plugin without its dictionary does not load");
		write(p / "Dictionaries/empty.dict", "# nothing\n");
		describe(R"([ { "id": "a", "file": "empty.dict", "license": "CC0" } ])");
		check(has_problem(builder.check(S(p)), "Dictionaries/empty.dict", "no entries"), "an empty dictionary");
		for (auto &[text, message] : std::vector<std::pair<std::string, std::string>>{
			{ "[" + one + ", " + one + "]", "two dictionaries" }, { R"([ { "file": "x" } ])", "has the id" },
			{ R"([ { "id": "a" } ])", "no \"file\" key" }, { R"([ { "id": "a", "file": "../x" } ])", "in the folder Dictionaries" },
			{ R"([ { "id": "a", "file": "x", "citation": 1 } ])", "must be a string or a list" }, { "1", "must be a list" } })
		{
			describe(text);
			check(contains(error_of([&] { Plugin::read_manifest(rt, S(p)); }), message), "refused: " + message);
		}
	}

	// ── Modules ──────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		// The modules of a plugin can be imported by any script, and by the other plugins whatever their order.
		auto dirs = root / "modules";
		write(dirs / "a-first/description.phon", "{ \"name\": \"First\" }");
		write(dirs / "a-first/initialize.phon", "import pbt_late\nfunction pbt_first()\n\treturn pbt_late_value() + 1\nend\n");
		write(dirs / "b-late/description.phon", "{ \"name\": \"Late\" }");
		write(dirs / "b-late/Scripts/pbt_late.phon", "function pbt_late_value()\n\treturn 41\nend\n");
		write(dirs / "c-new/description.phon", "{ \"name\": \"New\", \"requires\": \"99.0\" }");
		write(dirs / "c-new/Scripts/pbt_new.phon", "const X = 1\n");
		write(dirs / "d-broken/description.phon", "{ \"name\": \"Broken\" }");
		write(dirs / "d-broken/initialize.phon", "throw Error(\"no\")\n");
		write(dirs / "d-broken/Scripts/pbt_broken.phon", "const X = 1\n");
		write(dirs / "e-disabled/description.phon", "{ \"name\": \"Disabled\" }");
		write(dirs / "e-disabled/ignore.txt", "");
		write(dirs / "e-disabled/Scripts/pbt_disabled.phon", "const X = 1\n");
		auto missing = [&](const std::string &name) {
			return contains(error_of([&] { rt.do_string(String(("import " + name).c_str())); }), "not found");
		};
		check(missing("pbt_late"), "the module of a plugin that is not loaded is unknown");
		{
			PluginManager manager(rt, {});
			manager.set_directories({ S(dirs) });
			manager.load_all();
			check(manager.plugins().size() == 2, "a plugin imports a module of a plugin that is loaded after it");
			check(rt.do_string("pbt_first()").to<intptr_t>() == 42, "it calls its functions");
			check(rt.do_string("import pbt_late\npbt_late_value()").to<intptr_t>() == 41, "a script imports the module of a plugin");
			check(missing("pbt_new") && missing("pbt_broken") && missing("pbt_disabled"), "a plugin that is not loaded has no modules");
			manager.reload_all();
			check(rt.do_string("pbt_first()").to<intptr_t>() == 42, "the same after a reload");
			manager.unload(manager.find("b-late"));
			check(missing("pbt_late"), "the module of a plugin that was unloaded is unknown");
			manager.load(S(dirs / "b-late"));
			check(!missing("pbt_late"), "and known again when it is loaded");
		}
		check(missing("pbt_late"), "nothing is left when the plugins are closed");
		PluginManager::add_import_paths(rt, { S(dirs) });
		check(!missing("pbt_late") && missing("pbt_new") && missing("pbt_disabled"), "the modules without loading the plugins");
	}

	// ── Disabled plugins ────────────────────────────────────────────────────────────────────────────────────────────
	{
		// Plugins of the system and of the user, as in the application.
		auto sys = root / "disabled/system", user = root / "disabled/user";
		auto plugin = [&](const fs::path &dir, const std::string &id, const std::string &version) {
			write(dir / "description.phon", "{ \"id\": \"" + id + "\", \"name\": \"" + id + "\", \"version\": \"" + version + "\" }");
			write(dir / "initialize.phon", "function pbd_" + id + "()\n\treturn \"" + version + "\"\nend\n");
			write(dir / ("Scripts/pbd_module_" + id + ".phon"), "const X = 1\n");
		};
		plugin(sys / "both", "both", "1");
		plugin(user / "both", "both", "2");
		plugin(user / "one", "One", "1");
		write(user / "broken/description.phon", "{ \"name\": ");
		auto works = [&](const std::string &name) { return error_of([&] { rt.do_string(String(("pbd_" + name + "()").c_str())); }).empty(); };
		auto version = [&](const std::string &name) { return str(rt.do_string(String(("pbd_" + name + "()").c_str())).to<String>()); };
		auto missing = [&](const std::string &name) {
			return contains(error_of([&] { rt.do_string(String(("import pbd_module_" + name).c_str())); }), "not found");
		};
		int failures = 0;
		PluginManager::Callbacks callbacks;
		callbacks.failed = [&](const String &, const String &, const String &) { failures++; };
		std::vector<String> dirs = { S(sys), S(user) };
		{
			PluginManager manager(rt, callbacks);
			manager.set_directories(dirs);
			manager.load_all();
			check(manager.plugins().size() == 2 && manager.disabled().empty() && failures == 1, "nothing is disabled at first");

			manager.disable(manager.find("one")->path());
			check(!manager.find("one") && !works("One") && missing("One"), "a plugin that is disabled is unloaded, with its modules");
			check(PluginManager::is_disabled("ONE") && manager.disabled().size() == 1 && str(manager.disabled()[0].manifest.version) == "1", "it is listed, and its id has no case");
			manager.disable(manager.unloaded()[0].path);
			check(manager.unloaded().empty() && manager.disabled().size() == 2, "a plugin with an error can be disabled");
			manager.disable(manager.find("both")->path());
			failures = 0;
			manager.reload_all();
			check(manager.plugins().empty() && manager.disabled().size() == 3 && failures == 0, "they are still disabled after a reload, and so is the system plugin with the same id");
			check(PluginManager::find_candidates(rt, dirs, nullptr).empty(), "their dictionaries and models are not available either");

			manager.enable(S(user / "both"));
			check(version("both") == "2" && !PluginManager::is_disabled("both") && manager.disabled().size() == 2, "a plugin that is enabled is loaded");
			check(!error_of([&] { manager.enable(S(user / "broken")); }).empty(), "a plugin with an error is enabled");
			check(manager.unloaded().size() == 1 && manager.disabled().size() == 1 && !PluginManager::is_disabled("broken"), "and listed with its error");
			manager.load(S(user / "one"));
			check(works("One") && !PluginManager::is_disabled("one") && manager.disabled().empty(), "loading a plugin enables it");

			// ignore.txt only concerns its folder.
			write(user / "both/ignore.txt", "");
			manager.reload_all();
			check(version("both") == "1" && manager.disabled().size() == 1 && manager.disabled()[0].ignored, "ignore.txt reveals the system plugin");
			manager.enable(S(user / "both"));
			check(version("both") == "2" && !fs::exists(user / "both/ignore.txt") && manager.disabled().empty(), "enabling the plugin deletes the file and replaces the system plugin");
			manager.disable(S(user / "one"));
		}
		PluginManager::add_import_paths(rt, dirs);
		check(missing("One") && !missing("both"), "scripts that are run without loading the plugins cannot import the modules of a disabled one");

		// The dictionary of a disabled plugin
		auto p = fs::path(str(Settings::plugin_directory())) / "pbd-dictionary";
		write(p / "description.phon", R"({ "name": "Lexicon", "dictionaries": [ { "id": "pbd-french", "file": "f.dict", "license": "CC0" } ],
			"models": [ { "id": "pbd-tagger", "type": "tagging", "url": "https://example.org/pbd.gguf", "size": 1, "sha256": ")" + std::string(64, 'a') + R"(" } ] })");
		write(p / "Dictionaries/f.dict", "a a\n");
		auto model = installed_tagging_models(rt).at(0).path;
		check(error_of([&] { check_saved_tagging_model(rt, model); }).empty(), "the model of an enabled plugin");
		check(contains(str(find_dictionary(rt, "pbd-french")), "f.dict"), "the dictionary of an enabled plugin");
		{
			PluginManager manager(rt, {});
			manager.load(S(p));
			manager.disable(S(p));
		}
		check(contains(error_of([&] { find_dictionary(rt, "pbd-french"); }), "belongs to the plugin \"Lexicon\", which is disabled"), "the message names the disabled plugin");

		// It was selected in a dialog before: scripts that name no dictionary do not use it either.
		auto dictionary = S(p / "Dictionaries/../Dictionaries/f.dict");
		Settings::set_value(String("align"), String("dictionary"), dictionary);
		const std::string refused = "\"pbd-french\", which was selected last, belongs to the plugin \"Lexicon\"";
		check(contains(error_of([&] { rt.do_string("phonetize(\"a\")"); }), refused), "a script does not use the saved dictionary of a disabled plugin");
		check(contains(error_of([&] { rt.do_string("phonetize(\"a\", { \"layer\": \"x\" })"); }), "applies to an annotation"), "other errors come first");
		check(contains(error_of([&] { rt.do_string("phonetize(\"a\", { \"input\": \"dictionary\" })"); }), refused), "nor with other options");
		check(str(rt.do_string(String(("phonetize(\"a\", { \"dictionary\": \"" + (p / "Dictionaries/f.dict").string() + "\" })").c_str())).to<String>()) == "a",
		      "a script may still give the path of the file");
		check(contains(error_of([&] { check_saved_tagging_model(rt, model); }), "\"pbd-tagger\", which was selected last, belongs to the plugin \"Lexicon\""),
		      "nor its tagging model");
		check(error_of([&] { check_saved_tagging_model(rt, "/some/where/pbd.gguf"); }).empty(), "another file is accepted");
		{
			PluginManager manager(rt, {});
			manager.enable(S(p));
			check(str(rt.do_string("phonetize(\"a\")").to<String>()) == "a", "the dictionary is used again when the plugin is enabled");
			manager.disable(S(p));
		}
		Settings::set_value(String("align"), String("dictionary"), String());

		// A disabled plugin is replaced by an installation, even in a folder that does not have its name.
		{
			PluginManager manager(rt, {});
			manager.set_directories({ Settings::plugin_directory() });
			manager.load_all();
			PluginInstaller installer(rt, Settings::plugin_directory());
			check(fs::equivalent(str(installer.find_unloaded(manager, "pbd-dictionary")), p), "the installer finds a disabled plugin");
		}
		fs::remove_all(p);
	}

	// ── Two plugins that define the same function ───────────────────────────────────────────────────────────────────
	{
		auto dirs = root / "conflicts";
		auto f = [](const std::string &name, const std::string &value) { return "function " + name + "(x as String)\n\treturn " + value + "\nend\n"; };
		write(dirs / "a/description.phon", "{ \"name\": \"Alpha\" }");
		write(dirs / "a/initialize.phon", f("pbc_shared", "1") + f("pbc_alpha", "1") + f("pbc_command", "1") + f("pbc_broken", "1"));
		write(dirs / "b/description.phon", "{ \"name\": \"Beta\" }");
		write(dirs / "b/initialize.phon", "import pbc_module\n" + f("pbc_beta", "2") + "local " + f("pbc_alpha", "2"));
		write(dirs / "b/Scripts/pbc_module.phon", f("pbc_shared", "2"));
		write(dirs / "b/Scripts/command.phon", f("pbc_command", "2"));
		write(dirs / "c/description.phon", "{ \"name\": \"Crash\" }");
		write(dirs / "c/initialize.phon", f("pbc_broken", "3") + "throw Error(\"no\")\n");

		std::vector<std::string> messages;
		PluginManager::Callbacks callbacks;
		callbacks.conflict = [&](const String &msg) { messages.push_back(str(msg)); };
		auto value = [&](const std::string &name) { return rt.do_string(String((name + "(\"\")").c_str())).to<intptr_t>(); };
		{
			PluginManager manager(rt, callbacks);
			manager.set_directories({ S(dirs) });
			manager.load_all();
			check(manager.plugins().size() == 2 && messages.size() == 1, "one message for two plugins that define the same function");
			check(!messages.empty() && messages[0] == "Warning: the plugins \"Alpha\" and \"Beta\" both define the function "
			      "pbc_shared(String). Only the version of \"Beta\" can be used.", messages.empty() ? "no message" : messages[0]);
			check(value("pbc_shared") == 2 && value("pbc_alpha") == 1 && value("pbc_broken") == 1, "the message is right; a plugin that fails to load replaces nothing");

			// A command that defines a public function, executed twice.
			auto *beta = manager.find("Beta");
			rt.run_file(S(dirs / "b/Scripts/command.phon"), beta->context());
			rt.run_file(S(dirs / "b/Scripts/command.phon"), beta->context());
			check(messages.size() == 2 && contains(messages.back(), "pbc_command(String)"), "a command is reported once");

			// A script of the user, outside the plugins.
			write(root / "mine.phon", f("pbc_alpha", "4"));
			rt.run_file(S(root / "mine.phon"));
			check(messages.size() == 2 && value("pbc_alpha") == 4, "a script of the user can redefine a function");

			messages.clear();
			manager.reload_all();
			check(messages.size() == 1, "a reload reports the conflict again");
			messages.clear();
			manager.unload(manager.find("Alpha"));
			manager.load(S(dirs / "a"));
			check(messages.size() == 1 && contains(messages[0], "Only the version of \"Alpha\""), "the last plugin loaded wins");

			std::string many_a, many_b;
			for (int i = 1; i <= 7; i++)
			{
				many_a += f("pbc_many" + std::to_string(i), "1");
				many_b += f("pbc_many" + std::to_string(i), "2");
			}
			write(dirs / "a/initialize.phon", many_a);
			write(dirs / "b/initialize.phon", many_b);
			messages.clear();
			manager.reload_all();
			check(messages.size() == 1 && contains(messages[0], "functions pbc_many1(String), pbc_many2(String)") &&
			      contains(messages[0], "pbc_many5(String) and 2 more. Only the versions of"), "several functions in one message: " +
			      (messages.empty() ? std::string() : messages[0]));
		}
		messages.clear();
		rt.run_file(S(dirs / "a/initialize.phon"));
		rt.run_file(S(dirs / "b/initialize.phon"));
		check(messages.empty(), "nothing is reported once the plugins are closed");
	}

	// ── Models ──────────────────────────────────────────────────────────────────────────────────────────────────────
	{
		auto p = root / "models/tagger";
		auto describe = [&](const std::string &models) {
			write(p / "description.phon", "{ \"name\": \"Tagger\", \"version\": \"2.0\", \"models\": " + models + " }");
		};
		const std::string sha(64, 'A');
		// A model with one key replaced.
		auto model = [&](const std::string &key = "", const std::string &value = "") {
			std::string text = "[ {";
			for (auto &[k, v] : std::vector<std::pair<std::string, std::string>>{ { "id", "\"tag-one\"" }, { "type", "\"tagging\"" },
				{ "url", "\"https://example.org/v1/tag-one.gguf\"" }, { "size", "4" }, { "sha256", "\"" + sha + "\"" }, { "license", "\"CC0\"" } })
				if (auto &text_value = k == key ? value : v; !text_value.empty())
					text += (text.back() == '{' ? " \"" : ", \"") + k + "\": " + text_value;
			return text + " } ]";
		};
		describe(model());
		auto m = Plugin::read_manifest(rt, S(p));
		check(m.models.size() == 1 && str(m.models[0].file_name) == "tag-one.gguf" && m.models[0].size == 4, "a plugin with a model");
		check(str(m.models[0].sha256) == std::string(64, 'a'), "the checksum is in lower case");
		check(builder.check(S(p)).empty(), "a plugin with only a model has no problem");

#ifndef _WIN32
		setenv("XDG_DATA_HOME", (root / "home/.local/share").string().c_str(), 1);
		PluginInstaller user(rt, Settings::plugin_directory());
		auto zip = root / "tagger.zip";
		builder.build(S(p), S(zip));
		user.commit(user.stage(S(zip)));
		auto found = installed_tagging_models(rt);
		// The test writes the file of the model: never in the user's own folder.
		if (found.empty() || !contains(fs::weakly_canonical(str(found[0].path)).string(), fs::canonical(root).string() + "/"))
		{
			std::printf("Stopped: the test would write to %s\n", found.empty() ? "?" : found[0].path.data());
			return 1;
		}
		check(found.size() == 1 && !is_downloaded(found[0]), "the model is listed before its file is downloaded");
		check(contains(error_of([&] { find_tagging_model(rt, "tag-one"); }), "has not been downloaded"), "its name is an error until then");
		check(rt.do_string("get_tagging_models()[1][\"path\"]").to<String>().empty(), "get_tagging_models(): no path until then");
		write(str(found[0].path), "123");
		check(!is_downloaded(found[0]), "an incomplete file does not count");
		write(str(found[0].path), "1234");
		check(str(find_tagging_model(rt, "Tag-One")) == str(found[0].path), "a model is found by its id");
		check(!rt.do_string("get_tagging_models()[1][\"path\"]").to<String>().empty(), "get_tagging_models(): the path");
		check(contains(error_of([&] { find_tagging_model(rt, "nope"); }), "installed: tag-one"), "an unknown model is an error");
		check(str(find_tagging_model(rt, "/a/b.gguf")) == "/a/b.gguf", "the path of a model is left alone");
#endif

		// Problems.
		describe(model("license"));
		check(has_problem(builder.check(S(p)), "description.phon", "The model \"tag-one\" has no \"license\""), "a model without a license");
		describe(model("type", "\"dancing\""));
		check(has_problem(builder.check(S(p)), "description.phon", "has the type"), "a model of an unknown type");
		{
			PluginManager manager(rt, {});
			check(manager.load(S(p)) != nullptr, "a plugin with a model of an unknown type loads");
		}
		for (auto &[key, value, message] : std::vector<std::tuple<std::string, std::string, std::string>>{
			{ "type", "", "no \"type\" key" }, { "url", "", "must be the https address" },
			{ "url", "\"http://example.org/a.gguf\"", "must be the https address" }, { "url", "\"https://example.org/a.gguf?x=1\"", "must be the https address" },
			{ "url", "\"https://example.org/a%2Fb.gguf\"", "must be the https address" }, { "url", "\"https://example.org/..\\\\a.gguf\"", "must be the https address" },
			{ "size", "", "number of bytes" }, { "size", "\"4\"", "number of bytes" }, { "size", "0", "number of bytes" },
			{ "sha256", "", "checksum" }, { "sha256", "\"12\"", "checksum" } })
		{
			describe(model(key, value));
			check(contains(error_of([&] { Plugin::read_manifest(rt, S(p)); }), message), "refused model: " + key + " = " + value);
		}
	}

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

	// ── Plugins that could not be loaded ────────────────────────────────────────────────────────────────────────────
	{
		auto dir = root / "unloaded";
		auto good = [](const std::string &name) { return "{ \"name\": \"" + name + "\", \"version\": \"0.1\" }"; };
		write(dir / "good/description.phon", good("Good"));
		write(dir / "syntax/description.phon", "{ oops");
		write(dir / "crash/description.phon", good("Crash"));
		write(dir / "crash/initialize.phon", "var broken = (\n");
		write(dir / "future/description.phon", "{ \"name\": \"Future\", \"requires\": \"99.0\" }");
		write(dir / "moved-0.1/description.phon", "{ \"name\": \"Moved\", \"id\": \"moved\", \"actions\": 1 }");
		write(dir / "moved-0.2/description.phon", "{ \"name\": \"Moved\", \"id\": \"moved\" }");
		write(dir / "moved-0.2/initialize.phon", "var broken = (\n");
		int notified = 0;
		PluginManager::Callbacks callbacks;
		callbacks.failed = [&](const String &, const String &, const String &) { notified++; };
		callbacks.refused = [&](const String &, const Plugin::Manifest &, const String &) { notified++; };
		PluginManager manager(rt, callbacks);
		manager.set_directories({ S(dir) });
		manager.load_all();
		auto find = [&](const std::string &folder) {
			for (auto &u : manager.unloaded())
				if (str(u.path) == str(S(dir / folder))) return u;
			return PluginManager::Unloaded{};
		};
		check(manager.plugins().size() == 1 && manager.unloaded().size() == 5 && notified == 5, "the plugins that are not loaded are known");
		check(str(find("syntax").id) == "syntax" && !find("syntax").reason.empty(), "without a manifest, the folder's name is the id");
		check(str(find("crash").name) == "Crash" && str(find("crash").version) == "0.1", "with a manifest, its name and version");

		PluginInstaller installer(rt, S(dir));
		check(str(installer.find_unloaded(manager, "crash")) == str(S(dir / "crash")), "a plugin that is not loaded can be replaced");
		check(str(installer.find_unloaded(manager, "Moved")) == str(S(dir / "moved-0.2")), "also in a folder with another name");
		check(installer.find_unloaded(manager, "good").empty(), "the folder of a loaded plugin is not offered");
		check(installer.find_unloaded(manager, "nope").empty(), "nor one that does not exist");

		write(dir / "crash/initialize.phon", "var fixed = 1\n");
		manager.load(S(dir / "crash"));
		fs::remove_all(dir / "syntax");
		check(find("crash").path.empty() && find("syntax").path.empty() && manager.unloaded().size() == 3,
		      "a plugin leaves the list when it is loaded or deleted");
		write(dir / "good/initialize.phon", "var broken = (\n");
		manager.reload_all();
		check(manager.unloaded().size() == 4 && !find("good").path.empty(), "reloading makes the list anew");
	}

	// ── Uninstalled plugins ─────────────────────────────────────────────────────────────────────────────────────────
	{
		auto dir = root / "uninstall";
		write(dir / ".backup/Gone/description.phon", "{}");
		write(dir / ".backup/other/description.phon", "{}");
		PluginInstaller installer(rt, S(dir));
		installer.remove_backup("gone");
		check(!fs::exists(dir / ".backup/Gone") && fs::exists(dir / ".backup/other"), "the backup of a plugin is deleted, not the others");
		installer.remove_backup("other");
		installer.remove_backup("other");
		check(!fs::exists(dir / ".backup") && fs::exists(dir), "no empty folder is left");

		auto gone = dir / "gone", near = dir / "gone-too";
		Settings::set_value("pbu", "inside", S(gone / "Dictionaries/a.dict"));
		Settings::set_value("pbu", "near", S(near / "a.dict"));
		Settings::set_value("pbu", "text", "gone");
		Settings::set_value("pbu", "number", intptr_t(3));
		List files;
		files.append(Variant::make(S(gone / "x.dict")));
		files.append(Variant::make(S(near / "x.dict")));
		Settings::set_value("pbu", "files", files);
		Settings::set_value("pbu_folder", S(gone));
		Settings::forget_folder(S(gone));
		auto value = [](const char *name) { return Settings::get_value("pbu", name); };
		check(value("inside").to<String>().empty() && Settings::get_string("pbu_folder").empty(), "the files of a deleted folder are forgotten");
		check(value("files").to<List>().size() == 1 && str(value("files").to<List>().get(1).to<String>()) == str(S(near / "x.dict")), "in lists too");
		check(str(value("near").to<String>()) == str(S(near / "a.dict")) && str(value("text").to<String>()) == "gone" && value("number").to<intptr_t>() == 3,
		      "other settings are not modified");
		check(Settings::names("pbu").size() == 5 && Settings::names("pbu_absent").empty(), "the names in a category");

		auto old_id = Settings::get_value("tag", "model_id"), old_path = Settings::get_value("tag", "model_path");
		Settings::set_value("tag", "model_id", "pbu-model");
		Settings::set_value("tag", "model_path", "/models/m.gguf");
		Plugin::Model model;
		model.id = "pbu-other";
		forget_tagging_models({ model });
		check(Settings::contains("tag", "model_path"), "the model of another plugin is still selected");
		model.id = "PBU-model";
		forget_tagging_models({ model });
		check(!Settings::contains("tag", "model_id") && !Settings::contains("tag", "model_path"), "the model of an uninstalled plugin is not");
		Settings::set_value("tag", "model_id", old_id);
		Settings::set_value("tag", "model_path", old_path);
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
		auto clone = [&] {
			for (auto &f : sources.folders())
				if (!f.in_place) return f;
			return PluginSources::Folder{};
		};
		check(clone().installed && fs::equivalent(str(sources.source_folder("my-tools")), clones / "my-tools"), "the source of an installed plugin");
		check(sources.source_folder("runner").empty(), "a plugin that is edited in place has no other source");
		auto aside = root / "my-tools-aside";
		fs::rename(plugin_dir / "my-tools", aside);
		check(sources.folders().size() == 3 && !clone().installed, "a source whose plugin is not installed is in the list, marked as such");
		sources.forget(S(clones / "my-tools/"));
		check(sources.folders().size() == 2 && fs::exists(clones / "my-tools/description.phon"), "a source can be removed from the list, its files are kept");
		fs::rename(aside, plugin_dir / "my-tools");
		check(sources.folders().size() == 3 && clone().path.empty(), "the installed copy is edited again");
		sources.remember(S(clones / "my-tools"));
		sources.forget_plugin("runner");
		check(!clone().path.empty(), "a plugin that is uninstalled takes no other source with it");
		sources.forget_plugin("My-Tools");
		check(clone().path.empty() && Settings::get_list("plugin_sources").empty() && fs::exists(clones / "my-tools/description.phon"),
		      "the source of a plugin that is uninstalled is forgotten, its files are kept");
		sources.remember(S(clones / "my-tools"));
		fs::remove_all(clones);
		check(sources.folders().size() == 3 && str(sources.source_of(S(file))) == file.string(), "a source that was deleted is ignored");
	}

	// ── Commands added by initialize.phon ─────────────────────────────────────────────────────────────────────────────
	{
		Plugin::initialize(rt);
		auto p = root / "dynamic";
		auto write = [&p](const char *name, const std::string &text) { std::ofstream(p / name) << text; };
		fs::create_directories(p / "Scripts");
		write("description.phon", "{ \"name\": \"Dynamic\", \"actions\": [ { \"name\": \"Fixed\", \"target\": \"fixed.phon\" } ] }\n");
		write("Scripts/fixed.phon", "print(1)\n");
		write("initialize.phon",
			"var last = \"\"\n"
			"local function add_run(name)\n"
			"	add_command(\"run_\" & name, \"Run {name}\", function() last = name end, where = \"speech\", when = [\"sound\", \"selection\"], shortcut = \"Ctrl+Alt+1\")\n"
			"end\n"
			"for name in [\"one\", \"two\"] do\n	add_run(name)\nend\n"
			"local function reset()\n	last = \"none\"\nend\n"
			"add_command(\"reset\", \"Reset\", reset)\n"
			"function dynamic_last()\n	return last\nend\n");
		PluginManager manager(rt, {});
		auto *plugin = manager.load(S(p));
		auto &actions = plugin->actions();
		check(actions.size() == 4 && plugin->manifest().actions.size() == 1, "commands are added after those of the description");
		if (actions.size() == 4)
		{
			auto last = [&] { return str(rt.do_string("dynamic_last()").to<String>()); };
			check(str(plugin->command_id(actions[1])) == "plugin.dynamic.run_one" && str(actions[2].name) == "Run two", "their id and their name");
			check(actions[1].places.size() == 1 && actions[1].conditions.size() == 2 && str(actions[1].shortcut) == "Ctrl+Alt+1", "their options");
			check(plugin->function(actions[0]).is_null(), "a command of the description has no function");
			rt.call(plugin->function(actions[1]));
			check(last() == "one", "each function keeps the argument with which it was created");
			rt.call(plugin->function(actions[2]));
			check(last() == "two", "a function changes the variables of the plugin");
			rt.call(plugin->function(actions[3]));
			check(last() == "none", "a named function");
		}
		manager.unload(plugin);
		check(manager.load(S(p))->actions().size() == 4, "a plugin that is reloaded has its commands once");
		manager.unload_all();

		auto problem = [&](const std::string &code) {
			write("initialize.phon", code + "\n");
			return error_of([&] { manager.load(S(p)); });
		};
		check(contains(problem("add_command(\"Bad id\", \"x\", function() end)"), "invalid id"), "an invalid id is refused");
		check(contains(problem("add_command(\"fixed\", \"x\", function() end)"), "already has"), "an id of the description is refused");
		check(contains(problem("add_command(\"x\", \"\", function() end)"), "no name"), "an empty name is refused");
		check(contains(problem("add_command(\"x\", \"x\", \"fixed.phon\")"), "must be a function"), "anything but a function is refused");
		check(contains(problem("add_command(\"x\", \"x\", function() end, wher = \"speech\")"), "unknown option"), "an unknown option is refused");
		check(contains(problem("add_command(\"x\", \"x\", function() end, when = 1)"), "must be a string or a list"), "the type of an option is checked");
		check(contains(error_of([&] { rt.do_string("add_command(\"x\", \"x\", function() end)"); }), "only be called by the initialize.phon"),
		      "a command cannot be added after a plugin was loaded, even if its loading failed");
	}

	fs::remove_all(root);
	std::printf("\n%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
