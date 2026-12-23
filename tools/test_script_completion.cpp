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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the completion and of the help of the script editor, without the interface: which names are        *
 * proposed at a place of a script and in which order, the types of the values, the names of the modules, and the      *
 * description of a name.                                                                                              *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <chrono>
#include <cstdio>
#include <string>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/gui/class_init.hpp>
#include <phon/gui/script_completion.hpp>

using namespace phonometrica;

static int g_failures = 0;
static const Runtime *g_runtime = nullptr;
static std::string g_directory;
static bool g_console = false;
static std::vector<std::pair<std::string, std::string>> g_plugins;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

// Calls `f` with a completer for `code` and the position of the caret, which is marked with `|`.
template<class F>
static auto at_caret(std::string code, F &&f)
{
	const long pos = (long) code.find('|');
	code.erase(size_t(pos), 1);
	const TokenScan scan = scan_script(code);
	ScriptCompleter::Sources sources;
	sources.runtime = g_runtime;
	sources.directory = g_directory;
	sources.console = g_console;
	sources.plugins = g_plugins;
	sources.variables = { { "concordance", "Concordance" } };
	ScriptCompleter completer(scan, code, sources);
	return f(completer, pos);
}

static QStringList names(const std::string &code, bool on_demand = false)
{
	return at_caret(code, [&](const ScriptCompleter &c, long pos) {
		QStringList result;
		for (const auto &item : c.complete(pos, on_demand).items)
			result << item.name;
		return result;
	});
}

static CompletionItem item(const std::string &code, const QString &name)
{
	return at_caret(code, [&](const ScriptCompleter &c, long pos) {
		for (const auto &i : c.complete(pos, true).items)
			if (i.name == name)
				return i;
		return CompletionItem();
	});
}

static NameHelp help(const std::string &code)
{
	return at_caret(code, [&](const ScriptCompleter &c, long pos) { return c.help(pos); });
}

static QStringList signatures(const std::string &code)
{
	return at_caret(code, [&](const ScriptCompleter &c, long pos) {
		long open = -1;
		return c.enclosingCall(pos, &open).empty() ? QStringList() : c.signatures(open);
	});
}

static void show(const QStringList &list)
{
	std::printf("    %s\n", qPrintable(list.mid(0, 12).join(QStringLiteral(", "))));
}

static void check_first(const std::string &code, const QStringList &expected, const std::string &what)
{
	auto list = names(code);
	const bool ok = list.mid(0, expected.size()) == expected;
	check(ok, what);
	if (!ok) show(list);
}

static void check_has(const std::string &code, const QString &name, bool expected, const std::string &what)
{
	auto list = names(code, true);
	const bool ok = list.contains(name) == expected;
	check(ok, what);
	if (!ok) show(list);
}

static void check_type(const std::string &expression, const std::string &expected)
{
	// The type of `x`, seen through its description.
	auto h = help("var x = " + expression + "\nx|");
	const std::string actual = h.isEmpty() ? "nothing" : h.versions[0].result.toStdString();
	check(actual == expected, "type of " + expression + (actual == expected ? "" : ": " + actual));
}

static void test_order()
{
	check_first("get_event_te|", { "get_event_text" }, "prefix");
	auto list = names("text|");
	check(list.contains("get_event_text") && list.contains("view_text"), "match inside a name");
	check(names("GET_EVENT_T|").contains("get_event_text"), "the case does not matter");
	check(names("g|").isEmpty(), "no list after one letter");
	check(names("g|", true).contains("get_event_text"), "the list on demand");
	check(names("|", true).size() > 300, "all the names on demand");
	check_first("var get_everything = 1\nfunction f()\n\tvar get_eval = 2\n\tget_ev|\nend\n", { "get_eval", "get_everything", "get_event" },
	            "local names, then those of the file, then the functions of the application");
	check_first("function len(x)\n\treturn 1\nend\nlen|", { "len" }, "a name of the script hides the function of the same name");
	check(names("function len(x)\n\treturn 1\nend\nlen|").count("len") == 1, "only once");
	check(!names("__ph|", true).contains("__phon_get_version"), "the internal functions are not listed");
}

static void test_scope()
{
	const std::string code = "var total = 1\n"
	                         "function first(alpha_one)\n\tvar alpha_two = 1\n\t{1}\nend\n"
	                         "function second(alpha_three)\n\tfor alpha_four in alpha_three do\n\t\t{2}\n\tend\n\t{3}\nend\n{4}\n";
	auto at = [&](int n) {
		std::string s = code;
		for (int i = 1; i <= 4; i++)
		{
			std::string mark = "{" + std::to_string(i) + "}";
			s.replace(s.find(mark), 3, i == n ? "alpha|" : "");
		}
		auto list = names(s);
		list.sort();
		return list.join(QStringLiteral(" "));
	};
	check(at(1) == "alpha_one alpha_two", "names of the function");
	check(at(2) == "alpha_four alpha_three", "names of a loop");
	check(at(3) == "alpha_three", "the variable of the loop is not visible after it");
	check(at(4) == "", "local names are not visible outside the function");
	check_has("function f(alpha)\n\tal|", "alpha", true, "a function that is not finished");
	check_has("try\n\tprint(1)\ncatch problem\n\tpr|\nend", "problem", true, "the error of a catch");
	check(names("var alp|").isEmpty() && names("for alp|").isEmpty() && names("function alp|").isEmpty(), "no list for a new name");
}

static void test_context()
{
	check(names("# get_ev|").isEmpty(), "no list in a comment");
	check(names("print(\"get_ev|\")").isEmpty(), "no list in a text");
	check(names("print(\"get_ev|").isEmpty(), "no list in a text that is not finished");
	check(names("print(\"a {get_ev|} b\")").contains("get_event_text"), "a list between the braces of a text");
	check(names("var x = 12|", true).isEmpty(), "no list after a number");
	check_first("function f(x as Str|", { "String" }, "types after `as`");
	check(!names("function f(x as Str|").contains("strip_extension"), "only types after `as`");
	check_has("class Segment\nend\nif x is Seg|", "Segment", true, "classes of the script after `is`");
	check_first("var m = fit(\"a ~ b\", data, refe|", { "reference_levels" }, "options of a function");
	check(item("fit(\"a ~ b\", data, refe|", "reference_levels").insert == "reference_levels = ", "an option is inserted with its equal sign");
	check(!names("fit(\"a ~ b\", data, max_iter = 3, max_|").contains("max_iter"), "an option that is already given");
	check(!names("fit(\"a ~ b\", data, max_iter = refe|").contains("reference_levels"), "no option after an equal sign");
	check_has("function show(x, unit as String = \"ms\")\nend\nshow(1, un|", "unit", true, "options of a function of the script");
	check(item("fo|", "for").kind == CompletionKind::Keyword, "keywords");
	check(item("na|", "nan").kind == CompletionKind::Constant && item("in|", "inf").kind == CompletionKind::Constant, "nan and inf");
	auto list = names("fo|");
	check(list.count("for") == 3, "templates at the start of a statement");
	check(names("var x = fo|").count("for") == 1, "no template inside a statement");
}

static void test_fields()
{
	check_has("var s = get_sound(\"a.wav\")\ns.|", "sample_rate", true, "fields after a function");
	check(names("var s = get_sound(\"a.wav\")\ns.|").contains("duration"), "the list opens after the period");
	check_has("for s in get_sounds() do\n\ts.|\nend", "sample_rate", true, "fields of the variable of a loop");
	check_has("function f(a as Sound)\n\ta.|\nend", "sample_rate", true, "fields before the end of a function");
	check(names("function f(a as Sound)\n\ta.|\nend").contains("sample_rate"), "also without asking");
	check_has("get_sounds()[1].|", "sample_rate", true, "fields of an element");
	check_has("function f(a as Annotation)\n\ta.sound.|\nend", "sample_rate", true, "fields of a field");
	check_has("function f(a as Annotation)\n\ta.so|und.duration\nend", "sound", true, "in the middle of an expression");
	check(!names("function f(a as Annotation)\n\ta.|\nend", true).contains("sample_rate"), "only the fields of the type");
	check(names("function f(a)\n\ta.|\nend").isEmpty(), "no list if the type is not known");
	check_has("function f(a)\n\ta.|\nend", "sample_rate", true, "all the fields on demand if the type is not known");
	const std::string code = "class Base\n\tfield origin as String\nend\nclass Vowel is Base\n\t# First formant\n\tfield f1 = 0.0\n\tmethod show()\n\t\tthis.|\n\tend\nend\n";
	auto list = names(code);
	list.sort();
	check(list == QStringList({ "f1", "origin" }), "fields of a class of the script");
	check(item(code, "f1").description == "First formant", "the comment above a field");
	check(names("var t = { \"a\": 1 }\nt.|").isEmpty(), "a table has no fields");
	check(names("var x = 3.|").isEmpty(), "a number that is not finished");
}

static void test_types()
{
	check_type("12", "Integer");
	check_type("1.5", "Float");
	check_type("\"a {1 + 2} b\"", "String");
	check_type("[1, 2]", "List");
	check_type("{ \"a\": 1 }", "Table");
	check_type("{ 1, 2 }", "Set");
	check_type("@[1, 2]", "Array");
	check_type("get_annotation(\"a\").sound", "Sound");
	check_type("get_annotations()", "List");
	check_type("get_annotations()[1]", "Annotation");
	check_type("[1, 2][1]", "Integer");
	check_type("cast y as Sound", "Sound");
	check_type("true", "Boolean");
	check_type("(12)", "Integer");
	check_type("1 + 2", "");
	check_type("len([1])", "Integer");
	check_type("pop([1])", "");
	check_type("x", "");
	check(help("function f() as Sound\nend\nvar s = f()\ns|").versions[0].result == "Sound", "type of the result of a function of the script");
	check(help("var a = b\nvar b = a\na|").versions[0].result.isEmpty(), "names defined by each other");
}

static void test_modules()
{
	QTemporaryDir dir;
	auto write = [&dir](const char *name, const char *text) {
		QFile file(dir.filePath(QString::fromLatin1(name)));
		(void) file.open(QIODevice::WriteOnly);
		file.write(text);
	};
	write("vowel_tools.phon", "# Returns the duration in milliseconds.\nfunction to_ms(x as Number)\n\treturn x * 1000\nend\nlocal var hidden = 1\nconst VERSION = 2\n");
	write("other.phon", "var x = 1\n");
	write("options_module.phon", "# - factor: multiplier\nfunction scale(x, factor = 2)\nend\nfunction to_string(v as Set)\nend\n");
	write("not a module.phon", "var x = 1\n");
	QDir(dir.path()).mkdir("folder_module");
	write("folder_module/initialize.phon", "var x = 1\n");
	g_directory = dir.path().toStdString();

	auto list = names("import |");
	check(list.contains("vowel_tools") && list.contains("folder_module") && !list.contains("not a module"), "modules after import");
	check_first("import vow|", { "vowel_tools" }, "name of a module");
	list = names("import vowel_tools as vt\nvt.|");
	list.sort();
	check(list == QStringList({ "VERSION", "to_ms" }), "names of a module");
	check(item("import vowel_tools\nvowel_tools.to|", "to_ms").description == "Returns the duration in milliseconds.", "comment in the module");
	check_first("import vowel_tools for to|", { "to_ms" }, "names to import");
	check_has("import vowel_tools for *\nto_m|", "to_ms", true, "all the names of a module");
	check_has("import vowel_tools for to_ms as ms\nm|", "ms", true, "a name with an alias");
	check(help("import vowel_tools as vt\nvt.to_|ms(1)").versions.value(0).signature == "to_ms(x as Number)", "help on a function of a module");
	check(item("import options_module as om\nom.scale(1, fac|)", "factor").description == "multiplier (2 by default)", "option of a function of a module");
	check(help("import vowel_tools\nto_|ms(1)").versions.value(0).description == "Returns the duration in milliseconds.", "function of a module without the name of the module");
	check(item("import vowel_tools\nto_m|", "to_ms").detail == "(x as Number)" && !names("import vowel_tools\nVERS|").contains("VERSION"), "only its functions");
	check(item("import vowel_tools for VERSION\nto_m|", "to_ms").detail == "(x as Number)" && names("import vowel_tools for VERSION\nVERS|").contains("VERSION"), "after the import of another name");
	check(signatures("import vowel_tools\nto_ms(|") == QStringList({ "to_ms(x as Number)" }), "signature without the name of the module");
	check(help("import options_module\nto_str|ing(1)").versions.size() > 2 && signatures("import options_module\nto_string(|").last() == "to_string(v as Set)",
	      "version that a module adds to a function of Phonometrica");
	// Classes of a module, one of which is based on a class of another module.
	write("segments.phon", "class Segment\n\t# The symbol.\n\tfield label as String\n\tlocal field cache = 1\nend\nclass Token\n\t# - text: the word\n\tmethod init(text as String, size = 1)\n\tend\nend\nlocal class Hidden\n\tfield zz\nend\n");
	write("vowels.phon", "import segments\nclass Formants\n\tfield f1 as Number\nend\nclass Vowel is segments.Segment\n\tfield formants as Formants\n\tfield rounded = false\nend\nclass Word is segments.Token\nend\n");
	const std::string v = "import vowels, segments as s\n", w = "import vowels for Vowel, Word as W\n";
	auto options = [](const std::string &code) {
		QStringList result;
		for (const auto &i : at_caret(code, [](const ScriptCompleter &c, long pos) { return c.complete(pos, true); }).items)
			if (i.kind == CompletionKind::Option)
				result << i.name;
		return result;
	};
	const QStringList fields = { "formants", "label", "rounded" };
	check(options(v + "vowels.Vowel(|)") == fields && options(w + "Vowel(|)") == fields && options("import vowels for *\nVowel(|)") == fields, "class of a module: fields by name");
	check(options(v + "s.Segment(|)") == QStringList({ "label" }), "class of a module: under another name, without the private fields");
	check(options(v + "vowels.Vowel(label = \"i\", |)") == QStringList({ "formants", "rounded" }), "class of a module: without the fields that are given");
	check(options(v + "vowels.Word(|)") == QStringList({ "size", "text" }) && options(w + "W(\"a\", |)") == QStringList({ "size" }), "class of a module: parameters of init, inherited from another module");
	check(options(v + "Vowel(|)").isEmpty() && options(v + "s.Hidden(|)").isEmpty(), "class of a module: neither without the name of the module nor private");
	check(options("import vowels\nclass Nasal is vowels.Vowel\n\tfield place\nend\nNasal(|)") == QStringList({ "formants", "label", "place", "rounded" }), "class based on a class of a module");
	check(item(v + "vowels.Vowel(la|)", "label").description == "String. The symbol.", "class of a module: description of a field");
	check(signatures(v + "vowels.Vowel(|)") == QStringList({ "Vowel(label as String = \"\", formants as Formants = null, rounded = false)" }), "class of a module: signature");
	check(signatures(v + "vowels.Word(|)") == QStringList({ "Word(text as String, size = 1)" }) && signatures(w + "W(|)") == QStringList({ "W(text as String, size = 1)" }), "class of a module: signature of init");
	check(help(v + "vowels.Vowel(la|bel = 1)").kind == "Field of Vowel" && help(v + "vowels.Word(te|xt = 1)").versions.value(0).description == "the word", "class of a module: help on an argument");
	check(help(v + "vowels.Vow|el()").kind == "Class", "class of a module: help on the class");
	// The fields of its objects.
	const QStringList members = { "formants", "label", "rounded" };
	check(names(v + "var x = vowels.Vowel(label = \"i\")\nx.|") == members, "object of a class of a module: fields");
	check(names(w + "var x = Vowel()\nx.|") == members && names(v + "function f(x as vowels.Vowel, y)\n\tx.|\nend\n") == members, "object of a class of a module: imported name, type of a parameter");
	check(names(v + "vowels.Vowel().|") == members, "object of a class of a module: without a variable");
	check(names(v + "var x = vowels.Vowel()\nx.formants.|") == QStringList({ "f1" }), "object of a class of a module: field whose type is another class of the module");
	check(help(v + "var x = vowels.Vowel()\nx.formants.f|1").kind == "Field of Formants" && help(v + "var x = vowels.Vowel()\nvar y = x.formants\nprint(|y)").versions.value(0).signature == "y", "object of a class of a module: help");
	check(item(v + "var yy = vowels.Vowel().formants\ny|", "yy").detail == "Formants", "object of a class of a module: type of a variable");
	check(names(v + "x.cac|").isEmpty() && names(v + "x.round|").contains("rounded"), "object whose type is not known: public fields of the modules");
	check_has(w + "function f(x as Vo|", "Vowel", true, "class of a module as a type");
	check_has(v + "function f(x as vow|", "vowels", true, "module before a type");
	std::string many = v;
	for (int i = 0; i < 1000; i++)
		many += "var x" + std::to_string(i) + " = vowels.Vowel(label = \"i\").formants\n";
	QElapsedTimer timer;
	timer.start();
	check(item(many + "x99|", "x999").detail == "Formants", "object of a class of a module: in a long script");
	std::printf("1000 objects of a class of a module: %d ms\n", int(timer.elapsed()));
	check(timer.elapsed() < 500, "object of a class of a module: time");
	check(signatures("import vowel_tools for *\nto_ms(|") == QStringList({ "to_ms(x as Number)" }), "signature of a function of a module");
	g_directory.clear();
}

static void test_help()
{
	auto h = help("get_ev|ent_text(a, 1, 1)");
	check(h.kind == "Function" && h.versions[0].result == "String" && h.versions[0].page == "scripting/api/annotation#get_event_text", "help on a function");
	check(help("|get_event_text").name == "get_event_text" && help("get_event_text|").name == "get_event_text", "at both ends of the name");
	check(help("print( | )").isEmpty(), "nothing under the caret");
	check(help("whi|le true do end").kind == "Keyword", "help on a keyword");
	check(!help("var x = na|n").isEmpty() && !help("var x = -in|f").isEmpty(), "help on nan and inf");
	check_type("nan", "Float");
	check_type("inf", "Float");
	check(help("# Speaks.\n# Loudly.\nfunction speak(x)\nend\nspe|ak(1)").versions[0].description == "Speaks. Loudly.", "the comment above a function");
	check(help("fit(\"a\", b, max_|iter = 3)").kind == "Option of fit()", "help on an option");
	check(help("var s = get_sound(\"a\")\ns.sample|_rate").kind == "Field of Sound", "help on a field");
	check(help("var data = {}\nlen(data|)").versions[0].result == "Table", "help on a variable");
	check(help("var data = {}\nle|n(data)").versions[0].signature == "len(table as Table)", "the version that accepts the argument comes first");
	check(signatures("len(\"a\"|)").value(0).startsWith("len(string as String)"), "signature for a text");
	check(signatures("len(|)").size() >= 4, "all the signatures");
	check(signatures("get_sound(|").value(0) == QString::fromUtf8("get_sound(path as String) \u2192 Sound, or null"), "type of the result in the signature");
	check(signatures("class V\n\tmethod init(a, b)\n\tend\nend\nV(|") == QStringList({ "V(a, b)" }), "signature of a class");
	auto call = at_caret("print(len([1, |2]), 3)", [](const ScriptCompleter &c, long pos) { return c.enclosingCall(pos); });
	check(call.empty(), "a list is not a call");
	int argument = -1;
	call = at_caret("left(trim(\"a, b\"), |2)", [&](const ScriptCompleter &c, long pos) { return c.enclosingCall(pos, nullptr, &argument); });
	check(call == "left" && argument == 1, "number of the argument");
}

// The comments of the user's functions.
static void test_comments()
{
	const std::string function = "function convert(x as Number, ref list as List, unit as String = \"a, b\", digits as Integer = 0) as String\nend\n";
	const std::string comment = "# Formats a duration\n# for `display`.\n#\n# Notes:\n# - rounded\n#   to the nearest value\n# - never negative\n#\n"
	                            "# Parameters:\n# - x: value in\n#   seconds\n# - `unit`: \"ms\" or \"s\"\n";
	auto v = help(comment + function + "con|vert(1)").versions.value(0);
	check(v.description == "Formats a duration for `display`.\nNotes:\n- rounded to the nearest value\n- never negative", "paragraphs and lists");
	check(v.parameters == QVector<QPair<QString, QString>>({ { "x", "value in seconds" }, { "unit", "\"ms\" or \"s\"" } }), "description of the parameters");
	check(item(comment + function + "convert(1, un|)", "unit").description == "\"ms\" or \"s\" (\"a, b\" by default)", "description of an option in the list");
	check(item(comment + function + "convert(1, di|)", "digits").description == "0 by default", "option without description, before the type of the result");
	check(names(comment + function + "convert(1, |)", true).count("unit") == 1 && !names(comment + function + "convert(1, |)", true).contains("b"), "comma in a default value");
	check(help(comment + function + "convert(1, un|it = \"s\")").kind == "Option of convert()", "help on an option of the script");
	check(help(comment + "function convert(x, unit)\n\treturn un|it\nend").versions.value(0).description == "\"ms\" or \"s\"", "help on a parameter in its function");

	check(help("#* Speaks.\n\n   - x: text\n*#\nfunction speak(x)\nend\nspe|ak(1)").versions.value(0).parameters.value(0).second == "text", "block comment");
	check(help("#* Speaks. *#\nfunction speak(x)\nend\nspe|ak(1)").versions.value(0).description == "Speaks.", "block comment on one line");
	auto none = [](const char *before) {
		return help(std::string(before) + "function speak(x)\nend\nspe|ak(1)").versions.value(0).description.isEmpty();
	};
	check(none("# Speaks.\n\n") && none("#* Speaks. *#\n\n"), "a comment that does not touch the function");
	check(none("var a = 1 # one\n") && none("## Section\n") && none("#########\n") && none("var a = \"\"\"\n# text\n\"\"\"\n"), "what is not the comment of the function");
	check(help("# Speaks.\nlocal function speak(x)\nend\nspe|ak(1)").versions.value(0).description == "Speaks.", "local function");
	check(help("# One.\nfunction f(x)\nend\n# Two.\nfunction f(x, y)\nend\nf|(1)").versions.value(1).description == "Two.", "each version has its comment");
	check(help(comment + "|").isEmpty() && help("# Unfinished\nfunction |").isEmpty(), "unfinished scripts");
}

static void test_plugins(Runtime &rt)
{
	QTemporaryDir dir;
	auto write = [&dir](const char *name, const char *text) {
		QFile file(dir.filePath(QString::fromLatin1(name)));
		(void) file.open(QIODevice::WriteOnly);
		file.write(text);
	};
	write("initialize.phon", "# Codes a schwa.\n# - scale: number of levels\nfunction zz_code(x as String, scale as Integer = 2)\nend\n"
	                         "local function zz_hidden()\nend\nfunction __zz_internal()\nend\n"
	                         "# Text of a code.\nfunction to_string(code as String, extra as Set)\n\treturn code\nend\n");
	const QString folder = QFileInfo(dir.path()).canonicalFilePath();
	const auto module = rt.load_module(String((folder + "/initialize.phon").toStdString()), {});

	check(help("zz_co|de(1)").isEmpty() && !names("zz_|").contains("zz_code"), "function of a file that is not in a plugin");
	g_plugins = { { "PFC", folder.toStdString() } };
	auto v = help("zz_co|de(1)").versions.value(0);
	check(v.plugin == "PFC" && v.description == "Codes a schwa." && v.parameters.size() == 1, "help on a function of a plugin");
	check(names("zz_|") == QStringList({ "zz_code" }), "only the public functions of a plugin");
	check(item("zz_c|", "zz_code").description == "Codes a schwa. (plugin PFC)", "function of a plugin in the list");
	check(signatures("zz_code(|") == QStringList({ "zz_code(x as String, scale as Integer = 2)" }), "signature of a function of a plugin");
	check(item("zz_code(\"a\", sc|)", "scale").description == "number of levels (2 by default)", "option of a function of a plugin");
	auto h = help("to_str|ing(1)");
	check(h.versions.size() > 1 && h.versions[0].plugin.isEmpty() && h.versions.last().plugin == "PFC", "version added to a function of Phonometrica");
	check(signatures("to_string(|").last() == "to_string(code as String, extra as Set)", "its signature comes last");
	check(help("function zz_code()\nend\nzz_co|de()").versions.value(0).plugin.isEmpty(), "the function of the script hides that of the plugin");
	g_console = true;
	check(item("zz_c|", "zz_code").description == "Codes a schwa. (plugin PFC)", "function of a plugin in the console");
	g_console = false;
	rt.unload_directory(String(folder.toStdString()));
	check(help("zz_co|de(1)").isEmpty(), "the plugin is not loaded anymore");
	g_plugins.clear();
}

static void test_templates()
{
	bool balanced = true;
	for (auto &t : ScriptCompleter::templates())
	{
		QString text = t.insert;
		text.replace("${}", "print(1)");
		text.remove("${");
		// The closing braces of the fields.
		text.remove('}');
		auto diagnostics = const_cast<Runtime *>(g_runtime)->check(String(text.toStdString()), String());
		for (auto &d : diagnostics)
		{
			std::string message(d.message.data(), size_t(d.message.size()));
			if (message.find("yntax") != std::string::npos)
			{
				balanced = false;
				std::printf("    %s: %s\n", qPrintable(t.name), message.c_str());
			}
		}
	}
	check(balanced, "the templates are correct");
}

// The script after the command, with the caret; `|` is also the caret before.
static QString with_init(const std::string &code, ClassInit::Status expected, const std::string &what)
{
	std::string text = code;
	const size_t pos = text.find('|');
	text.erase(pos, 1);
	const int line = int(std::count(text.begin(), text.begin() + long(pos), '\n'));
	const TokenScan scan = scan_script(text);
	const ClassInit plan = plan_class_init(scan, text, line, "\t");
	check(plan.status == expected, what + ": status");
	QByteArray result = QByteArray::fromStdString(text);
	long shift = 0;
	for (const auto &e : plan.edits)
	{
		QString s = e.text;
		if (&e == &plan.edits.last())
			s.insert(plan.caret, "|");
		result.insert(e.pos + shift, s.toUtf8());
		shift += s.toUtf8().size();
	}
	if (plan.canApply())
	{
		// The result is correct, and there is nothing left to do.
		QByteArray final = result;
		final.replace("|", "");
		const std::string done = final.toStdString();
		for (auto &d : const_cast<Runtime *>(g_runtime)->check(String(done), String()))
		{
			check(false, what + ": " + std::string(d.message.data(), size_t(d.message.size())));
			std::printf("%s\n", done.c_str());
		}
		const TokenScan again = scan_script(done);
		check(plan_class_init(again, done, line, "\t").status == ClassInit::Complete, what + ": complete");
		check(!plan.fields.isEmpty(), what + ": fields");
	}
	return QString::fromUtf8(result);
}

static void check_init(const std::string &code, ClassInit::Status status, const std::string &expected, const std::string &what)
{
	const QString actual = with_init(code, status, what), wanted = QString::fromStdString(expected);
	check(actual == wanted, what);
	if (actual != wanted)
		std::printf("--- got\n%s\n--- expected\n%s\n---\n", qPrintable(actual), qPrintable(wanted));
}

static void test_init()
{
	check_init("class V\n\tfield label as String\n\tfield f1 as Number # Hz\n\tfield xs = []\n\tlocal field cache\n|end\n", ClassInit::Create,
	           "class V\n\tfield label as String\n\tfield f1 as Number # Hz\n\tfield xs = []\n\tlocal field cache\n\n"
	           "\tmethod init(label as String, f1 as Number)\n\t\tthis.label = label\n\t\tthis.f1 = f1|\n\tend\nend\n", "init: created");
	check_init("|class V\n\tfield a\n\tmethod to_string()\n\t\treturn this.a\n\tend\nend", ClassInit::Create,
	           "class V\n\tfield a\n\n\tmethod init(a)\n\t\tthis.a = a|\n\tend\n\n\tmethod to_string()\n\t\treturn this.a\n\tend\nend", "init: before another method");
	check_init("class V\n\tfield a\n\tfield xs = [1,\n\t\t2]\n\tfield p\n\t\tget\n\t\t\treturn 1\n\t\tend\n\tend\n\n\tmethod to_string()\n\t\treturn \"|\"\n\tend\nend\n", ClassInit::Create,
	           "class V\n\tfield a\n\tfield xs = [1,\n\t\t2]\n\tfield p\n\t\tget\n\t\t\treturn 1\n\t\tend\n\tend\n\n\tmethod init(a)\n\t\tthis.a = a|\n\tend\n\n\tmethod to_string()\n\t\treturn \"\"\n\tend\nend\n",
	           "init: after a field with accessors, which is calculated");
	check_init("class V\n\tfield a\n\tfield xs = [1,\n\t\t2]\n|end\n", ClassInit::Create,
	           "class V\n\tfield a\n\tfield xs = [1,\n\t\t2]\n\n\tmethod init(a)\n\t\tthis.a = a|\n\tend\nend\n", "init: after a value on several lines");
	check_init("class A\n\tfield a as Number\n\tfield b\nend\nclass B is A\n\tfield b = 1\n\tfield c as List|\nend\n", ClassInit::Create,
	           "class A\n\tfield a as Number\n\tfield b\nend\nclass B is A\n\tfield b = 1\n\tfield c as List\n\n\tmethod init(a as Number, c as List)\n\t\tthis.a = a\n\t\tthis.c = c|\n\tend\nend\n",
	           "init: fields of the base class, one of which has a default value here");
	check_init("class A\n\tfield a\nend\nclass B is A|\nend\n", ClassInit::Create,
	           "class A\n\tfield a\nend\nclass B is A\n\tmethod init(a)\n\t\tthis.a = a|\n\tend\nend\n", "init: only the fields of the base class");
	check_init("class Failure is Error\n\tfield file as String|\nend\n", ClassInit::Create,
	           "class Failure is Error\n\tfield file as String\n\n\tmethod init(message as String, file as String)\n\t\tthis.message = message\n\t\tthis.file = file|\n\tend\nend\n", "init: class of errors");
	check_init("class V\r\n\tfield é\r\n|end\r\n", ClassInit::Create,
	           "class V\r\n\tfield é\n\n\tmethod init(é)\n\t\tthis.é = é|\n\tend\r\nend\r\n", "init: end-of-line characters of Windows");

	// Completed.
	check_init("class V\n\tfield a\n\tfield b as Number\n\n\tmethod init(a)\n\t\tassert(a != 1)\n\t\tthis.a = a\n\tend\n|end\n", ClassInit::Extend,
	           "class V\n\tfield a\n\tfield b as Number\n\n\tmethod init(a, b as Number)\n\t\tassert(a != 1)\n\t\tthis.a = a\n\t\tthis.b = b|\n\tend\nend\n", "init: field added");
	check_init("class V\n\tfield a\n\tfield b\n\tmethod init(a, unit = max(1, 2), n = 3)|\n\t\tthis.a = a\n\tend\nend\n", ClassInit::Extend,
	           "class V\n\tfield a\n\tfield b\n\tmethod init(a, b, unit = max(1, 2), n = 3)\n\t\tthis.a = a\n\t\tthis.b = b|\n\tend\nend\n", "init: before the options");
	check_init("class V\n\tfield a\n\tfield b\n\tmethod init(rest...)|\n\t\tthis.a = rest\n\tend\nend\n", ClassInit::Extend,
	           "class V\n\tfield a\n\tfield b\n\tmethod init(b, rest...)\n\t\tthis.a = rest\n\t\tthis.b = b|\n\tend\nend\n", "init: before the variadic parameter");
	check_init("class V\n\tfield a\n\tfield b\n\tmethod init()\n\tend\n|end\n", ClassInit::Extend,
	           "class V\n\tfield a\n\tfield b\n\tmethod init(a, b)\n\t\tthis.a = a\n\t\tthis.b = b|\n\tend\nend\n", "init: no parameter so far");
	check_init("class V\n\tfield a\n\tfield b\n\tmethod init(a, b)\n\t\tthis.a = a\n\t\tif b == 1 then\n\t\t\tprint(b)\n\t\tend\n\tend\n|end\n", ClassInit::Extend,
	           "class V\n\tfield a\n\tfield b\n\tmethod init(a, b)\n\t\tthis.a = a\n\t\tif b == 1 then\n\t\t\tprint(b)\n\t\tend\n\t\tthis.b = b|\n\tend\nend\n", "init: a parameter that is not used");
	check_init("class V\n\tfield a\n\tfield b\n\tmethod init(a) this.a = a end\n|end\n", ClassInit::Extend,
	           "class V\n\tfield a\n\tfield b\n\tmethod init(a, b) this.a = a \n\t\tthis.b = b|\n\tend\nend\n", "init: on one line");

	// Nothing to do.
	with_init("var a = 1|\nclass V\n\tfield a\nend\n", ClassInit::NoClass, "init: not in a class");
	with_init("class V\n\tfield a = 1|\nend\n", ClassInit::NoField, "init: default values");
	with_init("class V\n\tfield a|\n\tmethod init(x)\n\t\tthis.a = x\n\tend\nend\n", ClassInit::Complete, "init: complete");
	with_init("class V\n\tfield a|\n\tfield b\n\tmethod init()\n\tend\n\tmethod init(x)\n\t\tthis.a = x\n\tend\nend\n", ClassInit::Several, "init: several");
	with_init("class V\n\tfield a|\n\tfield b\n\tmethod init(a\nend\n", ClassInit::Unfinished, "init: unfinished");
	const std::string other = "import m\nclass V is m.Base\n\tfield a\nend\n";
	check(plan_class_init(scan_script(other), other, 2, "\t").unknown_base == "m.Base", "init: base class of a module");

	// In the list.
	const std::string start = "class V\n\tfield a as Number\n\tfield b = 1\n\n\t";
	const QString body = "init(a as Number)\n\tthis.a = a${}\nend";
	check(item(start + "in|\nend\n", "init").insert == "method " + body, "init: in the list");
	check(item(start + "init|\nend\n", "init").insert == "method " + body, "init: the whole word");
	check(names(start + "method |\nend\n") == QStringList({ "init" }) && item(start + "method |\nend\n", "init").insert == body, "init: after method");
	check(item(start + "method init|\nend\n", "init").insert == body, "init: after method, the whole word");
	check(names(start + "method to|\nend\n").isEmpty(), "init: not for another method");
	check(item("class V\n\tfield a\n\tmethod init(a)\n\t\tthis.a = a\n\tend\n\tin|\nend\n", "init").insert.isEmpty(), "init: not if there is one");
	check(item("class V\n\tfield a\n\tmethod to_string()\n\t\tin|\n\tend\nend\n", "init").insert.isEmpty(), "init: not in a method");
	check(item("class V\n\tfield a\nend\nin|", "init").insert.isEmpty(), "init: not out of the class");
}

// A class without init: its fields are the options.
static void test_fields_by_name()
{
	auto first = [](const std::string &code, const QStringList &expected, const std::string &what) {
		const auto list = names(code, true);
		check(list.mid(0, expected.size()) == expected, what);
		if (list.mid(0, expected.size()) != expected) show(list);
	};
	const std::string v = "class V\n\t# The vowel.\n\tfield label as String\n\tfield f1 as Number\n\tfield notes = [1,\n\t\t2]\n\tlocal field cache = 1\n"
	                      "\tfield r\n\t\tget\n\t\t\treturn 1\n\t\tend\n\tend\n\tfield s\n\t\tget\n\t\t\treturn 1\n\t\tend\n\t\tset(x)\n\t\t\tprint(x)\n\t\tend\n\tend\nend\n";
	first(v + "V(|)", { "f1", "label", "notes", "s" }, "fields by name: in the list");
	check(!names(v + "V(|)", true).contains("cache") && !names(v + "V(|)", true).contains("r"), "fields by name: neither private nor read-only");
	first(v + "V(label = 1, |)", { "f1", "notes", "s" }, "fields by name: without those that are given");
	check(item(v + "V(la|)", "label").insert == "label = " && item(v + "V(la|)", "label").description == "String. The vowel.", "fields by name: item");
	check(signatures(v + "V(|)") == QStringList({ "V(label as String = \"\", f1 as Number = 0.0, notes = [1, 2], s = null)" }), "fields by name: signature");
	check(signatures("class V\n\tfield a as Boolean\n\tfield b as Integer\n\tfield c as Float\n\tfield d as List\n\tfield e as Table\n\tfield f as Set\n"
	                 "\tfield g as Array\n\tfield h as Sound\n\tfield i\nend\nV(|)")
	          == QStringList({ "V(a as Boolean = false, b as Integer = 0, c as Float = 0.0, d as List = [], e as Table = {}, f as Set = Set(), "
	                           "g as Array = @[], h as Sound = null, i = null)" }), "fields by name: values given by the types");
	check(signatures("class V\n\tfield a as Number = 1\nend\nclass W is V\n\tfield a as Number\nend\nW(|)") == QStringList({ "W(a as Number = 1)" }),
	      "fields by name: declared again without a default value");
	check(signatures("class Set\nend\nclass V\n\tfield a as Set\nend\nV(|)") == QStringList({ "V(a as Set = null)" }), "fields by name: class with the name of a basic type");
	const auto h = help(v + "V(la|bel = 1)");
	check(h.kind == "Field of V" && h.versions.size() == 1 && h.versions[0].description == "The vowel.", "fields by name: help");
	first(v + "class W is V\n\tfield n = 0\nend\nW(|)", { "f1", "label", "n", "notes", "s" }, "fields by name: base class");
	first("class Failure is Error\n\tfield path\nend\nFailure(|)", { "message", "path" }, "fields by name: class of errors");
	const std::string c = "class C\n\tfield zz\n\tmethod init(x)\n\tend\nend\nclass D is C\nend\n";
	check(!names(c + "C(|)", true).contains("zz") && !names(c + "D(|)", true).contains("zz"), "fields by name: not with init");
	const std::string t = "class T\n\t# - label: the vowel\n\tmethod init(label as String, n, size = 1)\n\tend\n\tmethod init(x as List, others...)\n\tend\nend\nclass U is T\nend\n";
	first(t + "T(|)", { "label", "n", "size", "x" }, "parameters of init by name: in the list");
	check(!names(t + "T(|)", true).contains("others"), "parameters of init by name: not the variadic one");
	first(t + "U(\"a\", |)", { "n", "size" }, "parameters of init by name: without those given by position");
	first(t + "U(n = 1, |)", { "label", "size" }, "parameters of init by name: without those given by name");
	check(item(t + "T(lab|)", "label").insert == "label = " && item(t + "T(lab|)", "label").description == "String. the vowel", "parameters of init by name: item");
	check(help(t + "T(lab|el = 1)").kind == "Parameter of T", "parameters of init by name: help");
	check(signatures(t + "U(|)") == QStringList({ "U(label as String, n, size = 1)", "U(x as List, others...)" }), "parameters of init by name: signature, inherited");
	auto name = [](const std::string &code) { return at_caret(code, [](const ScriptCompleter &c, long pos) { return QString::fromStdString(c.argumentName(pos)); }); };
	check(name("f(1, size = g(2)|)") == "size" && name("f(1, size = 2, |)").isEmpty() && name("f(si|ze = 1)") == "size" && name("f(1|)").isEmpty(), "name of an argument");
}

static void test_console(Runtime &rt)
{
	g_console = true;
	rt.set_interactive(true);
	rt.do_string("var my_value = \"abc\"\nfunction my_function(x) return x end");
	check(item("my|", "my_value").detail == "String", "variables of the console");
	check(item("my|", "my_function").kind == CompletionKind::Function, "functions of the console");
	check(names("fo|").count("for") == 1, "no template in the console");
	g_console = false;
	check_has("my|", "my_value", false, "the script does not list the names of the console");
}

static void test_speed()
{
	std::string code;
	for (int i = 0; i < 1000; i++)
	{
		const std::string n = std::to_string(i);
		code += "# Comment\nfunction function_" + n + "(a as Sound, b)\n\tvar value = a.duration\n\treturn value\nend\n";
	}
	code += "func|";
	const auto start = std::chrono::steady_clock::now();
	const int found = (int) names(code).size();
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
	std::printf("5000 lines, %d names: %d ms\n", found, (int) ms);
	check(found > 1000 && ms < 500, "a long script");
}

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);
	Runtime rt;
	rt.add_global("phon", Variant::make(Table()));
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	g_runtime = &rt;

	test_order();
	test_scope();
	test_context();
	test_fields();
	test_types();
	test_modules();
	test_help();
	test_comments();
	test_plugins(rt);
	test_templates();
	test_init();
	test_fields_by_name();
	test_console(rt);
	test_speed();
	Project::destroy();

	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d test(s) failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
