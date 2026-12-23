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
 * Purpose: test of the names of scripts (ScriptWorkspace, script_hints, phon/gui): definition and uses in several     *
 * files, renaming, search, hints, and their use in the editor, offscreen. Usage: test_script_names [folder of the     *
 * repository [picture.png [dark]]]: with the folder, the hints given for all its scripts are listed.                  *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <functional>
#include <string>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/match_list.hpp>
#include <phon/gui/rename_dialog.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_hints.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/script_workspace.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/gui/search_panel.hpp>
#include <phon/gui/theme/theme.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static void check_text(const QString &actual, const QString &expected, const std::string &what)
{
	check(actual == expected, what);
	if (actual != expected)
		std::printf("--- got\n%s\n--- expected\n%s\n---\n", qPrintable(actual), qPrintable(expected));
}

static void wait_ms(int ms)
{
	QElapsedTimer t;
	t.start();
	while (t.elapsed() < ms)
		QApplication::processEvents(QEventLoop::AllEvents, 20);
}

static void press(QWidget *w, int key, const QString &text = QString(), Qt::KeyboardModifiers mods = Qt::NoModifier)
{
	QKeyEvent event(QEvent::KeyPress, key, mods, text);
	QApplication::sendEvent(w, &event);
}

static void write(const QString &path, const QByteArray &text)
{
	QFile file(path);
	if (file.open(QIODevice::WriteOnly))
		file.write(text);
}

static QString read(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// "main:3 tools:1? …": the file and the line (from 1) of each place, `*` for a declaration, `?` if it is uncertain, `@` for an alias.
static QString show(const QVector<ScriptLocation> &locations)
{
	QStringList out;
	for (auto &l : locations)
		out << QFileInfo(l.file).completeBaseName() + ":" + QString::number(l.line + 1) + (l.declaration ? "*" : "") + (l.uncertain ? "?" : "") + (l.alias ? "@" : "");
	return out.join(' ');
}

static const char *TOOLS = R"(var limit = 10
local var hidden = 1
function mean_of(values, trim = 0)
	return values.sum() / limit + trim
end
function mean_of(values, other)
	return mean_of(values)
end
class Vowel
	field f0
	method describe()
		return this.f0
	end
end
)";

static const char *MAIN = R"(import tools
import tools as t for Vowel, mean_of as average
var v = Vowel()
v.f0 = 120
print(mean_of([1, 2], trim = 1))
print(tools.limit, t.limit)
print(average([1]))
for x in list do
	print(x.f0)
end
function local_one(mean)
	return mean + get_event_text(mean)
end
)";

static const char *OTHER = R"(print(mean_of([3]))
print(get_event_text(1))
)";

static long position(const QString &text, const QString &what, int nth = 0)
{
	qsizetype pos = -1;
	for (int i = 0; i <= nth; i++)
		pos = text.indexOf(what, pos + 1);
	return (long) text.left(pos).toUtf8().size();
}

static void test_workspace(const QString &dir)
{
	auto &w = ScriptWorkspace::instance();
	const QString main = dir + "/main.phon", tools = dir + "/tools.phon", other = dir + "/other.phon";
	write(main, MAIN);
	write(tools, TOOLS);
	write(other, OTHER);

	auto definitions = [&](const QString &file, const char *text, const char *what, int nth = 0) { return show(w.definitions(file, position(text, what, nth))); };
	check_text(definitions(main, MAIN, "mean_of(["), "tools:3* tools:6*", "definition: all the versions of a function of a module");
	check_text(definitions(main, MAIN, "limit"), "tools:1*", "definition: variable of a module");
	check_text(definitions(main, MAIN, "average(["), "tools:3* tools:6*", "definition: under another name");
	check_text(definitions(main, MAIN, "Vowel()"), "tools:9*", "definition: class of a module");
	check_text(definitions(main, MAIN, "tools"), "tools:1", "definition: a module");
	check_text(definitions(main, MAIN, "t.limit"), "tools:1", "definition: the alias of a module");
	check_text(definitions(main, MAIN, "x.f0"), "main:8*", "definition: variable of a loop");
	check_text(definitions(main, MAIN, "f0", 1), "tools:10*", "definition: field of an object whose type is not known");
	check_text(definitions(main, MAIN, "trim = 1"), "tools:3*", "definition: option");
	check_text(definitions(main, MAIN, "print"), "", "definition: none for a function of the application");
	check_text(definitions(other, OTHER, "mean_of"), "tools:3* tools:6*", "definition: function of a script that is not imported");

	auto uses = [&](const QString &file, const char *text, const char *what, int nth = 0) { return show(w.uses(file, position(text, what, nth))); };
	const QString mean_uses = "main:2 main:2*@ main:5 main:7@ other:1? tools:3* tools:6* tools:7";
	check_text(uses(main, MAIN, "mean_of(["), mean_uses, "uses: function, from the script that calls it");
	QString from_tools = uses(tools, TOOLS, "mean_of");
	check(from_tools.startsWith("tools:3* tools:6* tools:7") && from_tools.split(' ').size() == mean_uses.split(' ').size(), "uses: the same from the module");
	check_text(uses(tools, TOOLS, "limit"), "tools:1* tools:4 main:6 main:6", "uses: variable of a module");
	check_text(uses(tools, TOOLS, "hidden"), "tools:2*", "uses: a local name stays in its script");
	check_text(uses(tools, TOOLS, "values"), "tools:3* tools:4", "uses: a parameter stays in its function");
	check_text(uses(tools, TOOLS, "trim"), "tools:3* tools:4 main:5", "uses: an option is used in the calls");
	check_text(uses(tools, TOOLS, "f0"), "tools:10* tools:12 main:4? main:9?", "uses: field");
	check_text(uses(main, MAIN, "get_event_text"), "main:12 other:2", "uses: function of the application");
	check_text(uses(main, MAIN, "mean)"), "main:11* main:12 main:12", "uses: parameter");

	// Renaming.
	auto plan = [&](const QString &file, const char *text, const char *what, int nth = 0) { return w.planRename(file, position(text, what, nth)); };
	check(!plan(main, MAIN, "get_event_text").problem.isEmpty(), "rename: not a function of the application");
	check(!plan(main, MAIN, "tools").problem.isEmpty(), "rename: not a module");
	RenamePlan p = plan(main, MAIN, "mean_of([");
	check_text(p.problem, "", "rename: a function of a module");
	check_text(show(p.locations), "main:2 main:5 other:1? tools:3* tools:6* tools:7", "rename: the name that another script chose is kept");
	check(p.severalFiles() && p.hasUncertain(), "rename: needs a confirmation");
	auto certain = p.locations;
	certain.removeIf([](const ScriptLocation &l) { return l.uncertain; });
	check(!w.rename(p, certain, "2x").isEmpty() && !w.rename(p, certain, "while").isEmpty() && !w.rename(p, certain, "a b").isEmpty(), "rename: a valid name");
	check(!w.rename(p, certain, "nan").isEmpty() && !w.rename(p, certain, "PI").isEmpty(), "rename: not the name of a constant");
	check(!w.rename(p, certain, "print").isEmpty(), "rename: not the name of a function of the application");
	check(!w.rename(p, certain, "average").isEmpty(), "rename: not a name that is taken in one of the scripts");
	check_text(read(main) + read(tools), QString(MAIN) + TOOLS, "rename: nothing has changed until then");
	check_text(w.rename(p, certain, QString::fromUtf8("médiane")), "", "rename: done");
	check_text(read(main), QString(MAIN).replace("mean_of", QString::fromUtf8("médiane")), "rename: script");
	check_text(read(tools), QString(TOOLS).replace("mean_of", QString::fromUtf8("médiane")), "rename: module");
	check_text(read(other), OTHER, "rename: the uncertain use was left out");
	write(main, MAIN);
	write(tools, TOOLS);

	// A field, from each of its places: its declaration, a method, and outside of the class.
	int count = 0;
	for (const char *declaration : { "field pitch", "field pitch = 0", "field pitch as Number", "field pitch as Number = 0", "local field pitch = 0" })
	{
		for (const char *head : { "class V", "ref class V" })
		{
			const QByteArray text = QByteArray(head) + "\n\tfield label = \"\"\n\t" + declaration + "\n\n\tmethod init(label as String, pitch as Number)\n"
			                        "\t\tthis.label = label\n\t\tthis.pitch = pitch\n\tend\n\n\tmethod to_string()\n\t\treturn \"{this.label}: {this.pitch}\"\n\tend\nend\n"
			                        "var v = V(\"a\", 100)\nv.pitch = 120\nv.pitch += 1\nfunction f(x as V, y)\n\treturn x.pitch + y.pitch\nend\n";
			const QString expected = QString(text).replace(QString("pitch as Number)"), "@1").replace("= pitch\n\tend", "@2").replace("pitch", "f0")
			                             .replace("@1", "pitch as Number)").replace("@2", "= pitch\n\tend");
			for (const char *place : { "pitch", "pitch}", "pitch = 120", "pitch + y" })
			{
				for (int shift : { 0, 3, 5 })
				{
					// A file of its own: one that is written twice in the same instant may look unchanged.
					const QString file = dir + "/field" + QString::number(count++) + ".phon";
					write(file, text);
					p = w.planRename(file, position(text, place) + shift);
					const std::string what = std::string("rename: ") + head + ", " + declaration + ", from " + place + " + " + std::to_string(shift);
					check_text(p.problem + w.rename(p, p.locations, "f0"), "", what);
					check_text(read(file), expected, what + ", text");
					QFile::remove(file);
				}
			}
		}
	}

	// A field that is given by name when an object is created, and an option of init.
	const char *shapes = "class A\n\tfield a as Number\nend\nclass B is A\n\tfield b\nend\nclass C\n\tfield a\n\tmethod init(size = 1)\n\t\tthis.a = size\n\tend\nend\n"
	                     "var a = 1\nprint(A(a = a), B(b = 2, a = 3), C(size = 4))\n";
	const char *shapes_user = "import shapes\nprint(shapes.B(a = 1), shapes.A(a = 2), shapes.C(size = 2))\n";
	const QString shapes_file = dir + "/shapes.phon", user_file = dir + "/shapes_user.phon";
	write(shapes_file, shapes);
	write(user_file, shapes_user);
	check_text(uses(shapes_file, shapes, "a as Number"), "shapes:2* shapes:14 shapes:14 shapes_user:2 shapes_user:2", "uses: field given by name");
	check_text(definitions(shapes_file, shapes, "a = 3"), "shapes:2*", "definition: field of the base class given by name");
	check_text(definitions(user_file, shapes_user, "a = 1"), "shapes:2*", "definition: field given by name, class of a module");
	check_text(definitions(user_file, shapes_user, "size"), "shapes:9*", "definition: option of init");
	p = plan(shapes_file, shapes, "a = 3");
	check_text(p.problem + w.rename(p, p.locations, "x"), "", "rename: field given by name");
	check_text(read(shapes_file), QString(shapes).replace("field a as", "field x as").replace("A(a = a)", "A(x = a)").replace("a = 3", "x = 3"), "rename: field given by name, text");
	check_text(read(user_file), QString(shapes_user).replace("a = ", "x = "), "rename: field given by name, in another script");
	write(shapes_file, QByteArray(shapes) + "\n");
	write(user_file, QByteArray(shapes_user) + "\n");
	p = plan(shapes_file, shapes, "size = 1");
	check_text(p.problem + w.rename(p, p.locations, "n"), "", "rename: option of init");
	check_text(read(shapes_file) + read(user_file), QString(shapes).replace("size", "n") + "\n" + QString(shapes_user).replace("size", "n") + "\n", "rename: option of init, text");
	// A field of a class that is based on one of another script.
	const QString third_file = dir + "/shapes_third.phon";
	const char *middle = "import shapes\nclass D is shapes.B\n\tfield d\nend\nprint(D(a = 1, d = 2))\n", *third = "import shapes_user\nprint(shapes_user.D(a = 1))\n";
	write(shapes_file, QByteArray(shapes) + "\n\n\n");
	write(user_file, middle);
	write(third_file, third);
	check_text(definitions(third_file, third, "a = 1"), "shapes:2*", "definition: field given by name, inherited through two modules");
	p = plan(shapes_file, shapes, "a as Number");
	check_text(p.problem + w.rename(p, p.locations, "x"), "", "rename: field given by name, inherited through two modules");
	check_text(read(user_file) + read(third_file), QString(middle).replace("a = ", "x = ") + QString(third).replace("a = ", "x = "), "rename: field given by name, inherited through two modules, text");
	QFile::remove(third_file);

	// A parameter of init.
	const char *inits = "class T\n\tfield a\n\tmethod init(label as String, n)\n\t\tthis.a = label & n\n\tend\n\tmethod init(label as List)\n\t\tthis.a = label\n\tend\nend\n"
	                    "class U is T\nend\nfunction f(label)\n\treturn T(label = label)\nend\nprint(U(n = 1, label = \"a\"))\n";
	const char *inits_user = "import shapes\nprint(shapes.T(label = [1]))\n";
	write(shapes_file, QByteArray(inits) + "\n\n");
	write(user_file, QByteArray(inits_user) + "\n\n");
	check_text(uses(shapes_file, inits, "label as"), "shapes:3* shapes:4 shapes:6* shapes:7 shapes:13 shapes:15 shapes_user:2", "uses: parameter of init given by name");
	check_text(definitions(shapes_file, inits, "n = 1"), "shapes:3*", "definition: parameter of an inherited init given by name");
	p = plan(user_file, inits_user, "label");
	check_text(p.problem + w.rename(p, p.locations, "x"), "", "rename: parameter of init");
	check_text(read(shapes_file), QString(inits).replace("(label as", "(x as").replace("= label", "= x").replace("T(label = x)", "T(x = label)").replace("1, label", "1, x") + "\n\n",
	           "rename: parameter of init, text");
	check_text(read(user_file), QString(inits_user).replace("label", "x") + "\n\n", "rename: parameter of init, in another script");
	QFile::remove(shapes_file);
	QFile::remove(user_file);

	// A name that another one would hide.
	const char *code = "var total = 1\nfunction f(x)\n\tvar y = total + x\n\treturn y\nend\n";
	write(other, code);
	p = plan(other, code, "total");
	check(!w.rename(p, p.locations, "x").isEmpty() && !w.rename(p, p.locations, "f").isEmpty(), "rename: not a name that would be hidden");
	check_text(w.rename(p, p.locations, "sum_of"), "", "rename: a variable");
	check_text(read(other), QString(code).replace("total", "sum_of"), "rename: all its uses");
	write(other, "var x = = 1\n");
	check(!w.planRename(other, 4).problem.isEmpty(), "rename: not in a script with errors");
	write(other, OTHER);

	QString error;
	check_text(show(w.search(main, "MEAN_of", false, false)), "main:2 main:5 other:1 tools:3 tools:6 tools:7", "search: all the scripts");
	check_text(show(w.search(main, "MEAN_of", true, false)), "", "search: case");
	check_text(show(w.search(main, "^function \\w+", true, true)), "main:11 tools:3 tools:6", "search: regular expression");
	w.search(main, "(", true, true, &error);
	check(!error.isEmpty(), "search: invalid expression");
}

static QString hints(const QString &file, const QByteArray &code)
{
	const TokenScan scan = scan_script(std::string_view(code.constData(), size_t(code.size())));
	const ScriptNames names = resolve_names(std::string_view(code.constData(), size_t(code.size())), scan);
	QStringList out;
	for (auto &h : script_hints(ScriptWorkspace::instance(), names, std::string_view(code.constData(), size_t(code.size())), file))
		out << QString::fromUtf8(code.mid(h.pos, h.length)) + ": " + h.message;
	return out.join('\n');
}

static void test_hints(const QString &dir)
{
	const QString file = dir + "/hints.phon";
	check_text(hints(file, "var a = to_upper(1, 2, 3)\n"), "to_upper: to_upper takes 1 argument, not 3", "hints: number of arguments");
	check_text(hints(file, "function f(x, y)\n\treturn x\nend\nfunction f(x, y, z, size = 1)\n\treturn x\nend\nf(1)\nf(1, 2)\nf(1, 2, 3, size = 1)\nf(1, 2, sise = 1)\nf(l...)\n"),
	           "f: f takes 2 or 3 arguments, not 1\nsise: f has no option called sise", "hints: functions of the script");
	check_text(hints(file, "function f(x as Object...)\nend\nvar a = f(1)\nf()\n"), "f: f does not return a value", "hints: result of a function that has none");
	check_text(hints(file, "class C\n\tmethod area(x)\n\t\treturn x\n\tend\nend\nvar c = C()\nprint(area(c, 1))\nprint(area(c))\n"),
	           "area: area takes 2 arguments, not 1", "hints: method");
	check_text(hints(file, "function f()\n\tvar a = 1\n\tvar b = 2\n\ta = 3\n\tfor i = 1 to 3 do\n\t\tprint(b)\n\tend\n\tif var c = b then\n\t\tprint(1)\n\tend\n\treturn b\n\tprint(1)\nend\n"),
	           "a: The variable a is never used\nprint(1): This code is never run", "hints: variable that is not used, code that is not run");
	check_text(hints(file, "function to_upper(s as String)\n\treturn s\nend\nfunction to_upper(s as Table)\n\treturn s\nend\n"),
	           "to_upper: This function replaces to_upper(string as String), also for the other scripts", "hints: function that replaces another one");
	check_text(hints(file, "import tools\nmean_of(1, 2, 3)\ntools.mean_of(1)\nmean_of(1, trimm = 2)\n"),
	           "mean_of: mean_of takes 1 or 2 arguments, not 3\ntrimm: mean_of has no option called trimm", "hints: functions of a module");
	check_text(hints(file, "class V\n\tfield a\n\tlocal field b\nend\nclass W is V\n\tfield c\nend\nprint(V(1), V(a = 1), V(b = 1), W(a = 1, c = 2, d = 3), V(l...))\n"),
	           "V: V has no method init: its fields are given by name\nb: The field b of V is private\nd: W has no field called d", "hints: fields given by name");
	check_text(hints(file, "class Oops is Error\n\tfield a\nend\nprint(Oops(\"x\"), Oops(message = \"x\", a = 1), Oops(b = 1))\nclass U is Unknown\nend\nprint(U(1), U(z = 1))\n"
	                       "class I\n\tmethod init(x)\n\tend\nend\nclass J is I\nend\nprint(I(1), J(1), J(x = 1), J(y = 1))\n"
	                       "class O\n\tmethod init(o as Table)\n\tend\nend\nprint(O(z = 1))\n"),
	           "b: Oops has no field called b\ny: The method init of J has no parameter called y", "hints: class of errors, unknown base class, init");
	write(dir + "/hint_segments.phon", "class Segment\n\tfield label\n\tlocal field cache = 1\nend\nclass Token\n\tmethod init(text, size = 1)\n\tend\nend\n");
	write(dir + "/hint_vowels.phon", "import hint_segments\nclass Vowel is hint_segments.Segment\n\tfield f1\nend\nclass Word is hint_segments.Token\nend\nclass Failure is Error\nend\nclass Lost is missing.Class\nend\n");
	check_text(hints(file, "import hint_vowels as v\nprint(v.Vowel(label = 1, f1 = 2), v.Vowel(1), v.Vowel(f2 = 1), v.Vowel(cache = 1), v.Word(text = 1, size = 2), v.Word(\"a\"), v.Word(txt = 1))\n"
	                       "print(v.Failure(\"a\"), v.Failure(message = \"a\"), v.Failure(\"a\", 1), v.Lost(a = 1))\n"),
	           "Vowel: Vowel has no method init: its fields are given by name\nf2: Vowel has no field called f2\ncache: The field cache of Vowel is private\n"
	           "txt: The method init of Word has no parameter called txt\nFailure: Failure has no method init: its fields are given by name", "hints: classes of a module");
	check_text(hints(file, "import hint_vowels for Vowel as V\nclass Nasal is V\n\tfield place\nend\nprint(V(f2 = 1), Nasal(label = 1, f1 = 2, place = 3), Nasal(f2 = 1))\n"),
	           "f2: V has no field called f2\nf2: Nasal has no field called f2", "hints: class of a module under another name, class based on it");
	check_text(hints(file, "import missing\nto_upper(1, 2, 3)\nunknown(1)\n"), "", "hints: none if a module is not known");
	check_text(hints(file, "to_upper(1, 2, 3)\nvar x = = 1\n"), "", "hints: none in a script with errors");
}

// The scripts of the repository run without error: a hint there would most likely be wrong.
static void test_repository(const QString &root)
{
	int count = 0, calls = 0;
	QStringList found;
	for (const char *folder : { "std", "test", "docs", "phon/engine/test", "phon/engine/examples" })
	{
		QDirIterator it(root + "/" + folder, { "*.phon" }, QDir::Files, QDirIterator::Subdirectories);
		while (it.hasNext())
		{
			const QString path = it.next();
			QFile file(path);
			if (!file.open(QIODevice::ReadOnly))
				continue;
			const QByteArray code = file.readAll();
			count++;
			calls += int(code.count('('));
			for (auto &line : hints(path, code).split('\n', Qt::SkipEmptyParts))
				found << path.mid(root.size() + 1) + ": " + line;
		}
	}
	std::printf("%d scripts, %d parentheses, %d hints\n", count, calls, int(found.size()));
	for (auto &line : found)
		std::printf("   %s\n", qPrintable(line));
}

static void test_editor(Runtime &rt, const QString &dir, const QString &picture)
{
	const QString main = dir + "/main.phon", tools = dir + "/tools.phon", other = dir + "/other.phon";
	write(other, OTHER);
	QWidget window;
	window.resize(900, 640);
	auto *layout = new QVBoxLayout(&window);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *view = new ScriptView(rt, Handle<Script>::make(Project::get()->scripts().get(), String(main.toUtf8().constData())), &window);
	layout->addWidget(view);
	auto *panel = new SearchPanel(&window);
	panel->setMaximumHeight(200);
	layout->addWidget(panel);
	window.show();
	window.activateWindow();
	auto &e = *view->editor();
	e.setFocus();
	wait_ms(300);

	auto indicator = [&e](int number) {
		// The parts of the text that have it.
		QStringList out;
		const QByteArray text = e.text().toUtf8();
		for (long pos = 0; pos < text.size();)
		{
			const long end = e.SendScintilla(QsciScintilla::SCI_INDICATOREND, (unsigned long) number, pos);
			if (e.SendScintilla(QsciScintilla::SCI_INDICATORVALUEAT, (unsigned long) number, pos))
				out << QString::fromUtf8(text.mid(pos, end - pos)) + "@" + QString::number(text.left(pos).count('\n') + 1);
			if (end <= pos)
				break;
			pos = end;
		}
		return out.join(' ');
	};
	auto go = [&](const QString &what, int nth = 0) { e.SendScintilla(QsciScintilla::SCI_GOTOPOS, (unsigned long) position(e.text(), what, nth)); };

	// --- Uses of the name at the caret ---
	go("mean)");
	wait_ms(200);
	check_text(indicator(10), "mean@11 mean@12 mean@12", "editor: the uses of the name at the caret are highlighted");
	go("local_one");
	wait_ms(200);
	check_text(indicator(10), "", "editor: not if there is only one");

	// --- Definition ---
	ScriptLocation requested;
	QObject::connect(&e, &ScriptEditor::locationRequested, [&](const ScriptLocation &l) { requested = l; });
	go("x.f0");
	const long start = e.caret();
	check(e.goToDefinition(e.caret()) && e.caret() == position(MAIN, "x in list"), "editor: go to definition");
	e.goBack();
	check(e.caret() == start, "editor: go back");
	check(e.goToDefinition(position(MAIN, "tools.limit") + 7), "editor: definition in another script");
	check_text(show({ requested }), "tools:1*", "editor: the other script is asked for");
	check(!e.goToDefinition(position(MAIN, "print"), true), "editor: nothing for a function of the application");
	QStringList choices;
	QTimer::singleShot(100, [&]() {
		if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget()))
		{
			for (auto *a : menu->actions())
				choices << a->text();
			menu->actions().last()->trigger();
			menu->close();
		}
	});
	e.goToDefinition(position(MAIN, "mean_of(["));
	check(choices.size() == 2 && choices[0].contains("function mean_of(values, trim = 0)") && choices[0].contains("tools.phon, line 3"), "editor: the versions of a function are listed");
	check_text(show({ requested }), "tools:6*", "editor: the version that was chosen");

	// --- Uses ---
	QObject::connect(&e, &ScriptEditor::usesFound, panel, &SearchPanel::showUses);
	e.findUses(position(MAIN, "limit"));
	check_text(panel->findChild<QLabel *>("searchSummary")->text(), "4 uses of limit in 2 scripts", "search page: uses");
	auto *list = panel->findChild<MatchList *>();
	ScriptLocation clicked;
	QObject::connect(panel, &SearchPanel::locationActivated, [&](const ScriptLocation &l) { clicked = l; });
	emit list->itemClicked(list->topLevelItem(1)->child(0), 0);
	check_text(show({ clicked }), "tools:1*", "search page: a click shows the place");
	panel->setScript(main);
	panel->startSearch("limit");
	check_text(panel->findChild<QLabel *>("searchSummary")->text(), "4 matches in 2 scripts", "search page: text");
	auto *search_field = panel->findChild<QLineEdit *>("scriptSearch");
	auto *search_summary = panel->findChild<QLabel *>("searchSummary");
	auto *search_hint = panel->findChild<QLabel *>("searchHint");
	search_field->setText("lim");
	check(list->topLevelItemCount() == 2, "search page: the matches stay while the text is edited");
	search_field->clear();
	check(list->topLevelItemCount() == 0 && list->isHidden() && search_summary->text().isEmpty() && search_hint->text().startsWith("Find a text"),
	      "search page: clearing the field clears the matches");
	panel->startSearch("<b>nowhere");
	check(search_hint->text().contains("&lt;b>nowhere") || search_hint->text().contains("&lt;b&gt;nowhere"), "search page: the text that was not found");
	bool annotations = false;
	QObject::connect(panel, &SearchPanel::annotationSearchRequested, [&]() { annotations = true; });
	emit search_hint->linkActivated("annotations");
	check(annotations, "search page: link to the search in annotations");
	e.findUses(position(MAIN, "limit"));
	search_field->setText("x");
	search_field->clear();
	check_text(search_summary->text(), "4 uses of limit in 2 scripts", "search page: the uses of a name stay when the field is cleared");

	// --- Renaming ---
	auto field = [&]() { return e.findChild<RenameField *>(); };
	auto rename = [&](const QString &name) {
		auto *edit = field()->findChild<QLineEdit *>();
		edit->setText(name);
		press(edit, Qt::Key_Return);
		wait_ms(50);
	};
	go("mean)");
	e.rename(e.caret());
	check(field() && field()->isVisible() && field()->findChild<QLineEdit *>()->text() == "mean", "rename: field");
	if (!picture.isEmpty())
	{
		wait_ms(200);
		window.grab().save(picture + ".field.png");
	}
	rename("get_event_text");
	check(field() && field()->isVisible() && e.text() == MAIN, "rename: a name that is taken is refused");
	rename("average_f0");
	check(!field(), "rename: the field goes away");
	check_text(e.text(), QString(MAIN).replace("(mean)", "(average_f0)").replace("return mean ", "return average_f0 "), "rename: done in the text");
	e.undo();
	check_text(e.text(), MAIN, "rename: undone at once");

	// The menu is about the name that was clicked, wherever it was clicked on its line.
	{
		const QString text = "class Point\n\tfield x\n\tfield y\n\n\tmethod init(name)\n\t\tthis.x = name\n\tend\nend\n";
		e.setText(text);
		wait_ms(50);
		const int height = (int) e.SendScintilla(QsciScintilla::SCI_TEXTHEIGHT, 0UL);
		for (const char *place : { "Point", "x\n", "y\n", "name)", "x =", "name\n" })
			for (int row : { 1, height / 2, height - 2 })
			{
				const long pos = position(text, place);
				const QPoint point((int) e.SendScintilla(QsciScintilla::SCI_POINTXFROMPOSITION, 0UL, pos) + 2,
				                   (int) e.SendScintilla(QsciScintilla::SCI_POINTYFROMPOSITION, 0UL, pos) + row);
				QTimer::singleShot(30, [&]() {
					auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
					if (!menu)
						return;
					for (auto *action : menu->actions())
						if (action->text().startsWith("Rename"))
							menu->setActiveAction(action);
					press(menu, Qt::Key_Return);
					menu->close();
				});
				QContextMenuEvent event(QContextMenuEvent::Mouse, point, e.viewport()->mapToGlobal(point));
				QApplication::sendEvent(e.viewport(), &event);
				wait_ms(20);
				const QString name = field() && field()->isVisible() ? field()->findChild<QLineEdit *>()->text() : QString();
				const QString word = QString(place).section(QRegularExpression("\\W"), 0, 0);
				check_text(name, word, "context menu: rename " + word.toStdString() + " at " + std::to_string(pos) + ", row " + std::to_string(row));
				if (field())
					press(field()->findChild<QLineEdit *>(), Qt::Key_Escape);
				wait_ms(20);
			}
		e.setText(MAIN);
		wait_ms(100);
	}

	QString labels;
	QTimer::singleShot(200, [&]() {
		auto *dialog = qobject_cast<RenameDialog *>(QApplication::activeModalWidget());
		if (!dialog)
			return;
		if (!picture.isEmpty())
			dialog->grab().save(picture + ".dialog.png");
		labels = show(dialog->findChild<MatchList *>()->checkedLocations());
		dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
	});
	e.rename(position(MAIN, "mean_of(["));
	rename("mean_value");
	check_text(labels, "main:2 main:5 tools:3* tools:6* tools:7", "rename: the uncertain uses are not checked");
	check_text(e.text(), QString(MAIN).replace("mean_of", "mean_value"), "rename: the script that is open");
	check_text(read(main), MAIN, "rename: which is not saved");
	check_text(read(tools), QString(TOOLS).replace("mean_of", "mean_value"), "rename: the module that is not");
	// The text of an open script is that of its editor.
	check_text(show(ScriptWorkspace::instance().uses(tools, position(TOOLS, "mean_of"))),
	           "tools:3* tools:6* tools:7 main:2 main:2*@ main:5 main:7@", "uses: in the text that is not saved");
	e.undo();
	write(tools, TOOLS);

	// --- Search bar ---
	auto *bar = view->findChild<SearchBar *>();
	auto *matches = bar->findChild<QLabel *>("searchMatches");
	auto *text = bar->findChildren<QLineEdit *>().first();
	e.setText(QString::fromUtf8("ə mean\nMean mean\nother\n"));
	e.setCursorPosition(0, 0);
	view->find();
	text->setText("mean");
	check_text(matches->text(), "3 matches", "search bar: number of matches");
	check_text(indicator(11), "mean@1 Mean@2 mean@2", "search bar: they are highlighted");
	press(text, Qt::Key_Return);
	check_text(matches->text(), "1 of 3", "search bar: the current one");
	press(text, Qt::Key_Return, {}, Qt::ShiftModifier);
	check_text(matches->text(), "3 of 3", "search bar: backwards, from the first to the last");
	check_text(e.selectedText(), "mean", "search bar: the match is selected");
	e.SendScintilla(QsciScintilla::SCI_INSERTTEXT, (unsigned long) e.text().toUtf8().indexOf("other"), "mean ");
	wait_ms(50);
	check_text(matches->text(), "4 matches", "search bar: follows the text"); // Scintilla drops the selection
	press(text, Qt::Key_Return, {}, Qt::ShiftModifier);
	check_text(matches->text(), "3 of 4", "search bar: from the caret");
	text->setText("absent");
	check_text(matches->text(), "Not found", "search bar: nothing");
	bar->findChildren<QCheckBox *>()[1]->setChecked(true);
	text->setText("(m)(ean)|(");
	check_text(matches->text(), "Invalid expression", "search bar: invalid expression");
	text->setText("(m)(ean)");
	check_text(matches->text(), "3 of 4", "search bar: regular expression");
	view->replace();
	bar->findChildren<QLineEdit *>()[1]->setText("$2$1");
	e.setCursorPosition(0, 0);
	press(bar->findChildren<QLineEdit *>()[1], Qt::Key_Return);
	press(bar->findChildren<QLineEdit *>()[1], Qt::Key_Return);
	check_text(e.text(), QString::fromUtf8("ə eanm\nMean mean\nmean other\n"), "search bar: replace");
	for (auto *b : bar->findChildren<QPushButton *>())
		if (b->text() == "Replace all")
			b->click();
	check_text(e.text(), QString::fromUtf8("ə eanm\neanM eanm\neanm other\n"), "search bar: replace all");
	check_text(matches->text(), "3 replaced", "search bar: number of replacements");
	e.undo();
	check_text(e.text(), QString::fromUtf8("ə eanm\nMean mean\nmean other\n"), "search bar: undone at once");
	view->escape();
	check_text(indicator(11), "", "search bar: closed");

	// --- Hints ---
	e.setText("function f()\n\tvar unused = 1\n\treturn to_upper(1, 2, 3)\nend\nprnt(1)\n");
	wait_ms(1300);
	check(e.errorCount() == 1 && e.hintCount() == 2, "hints: counted apart from the errors");
	check(view->findChild<QLabel *>("scriptProblems")->text() == "1 error" && view->findChild<QLabel *>("scriptHints")->text() == "2 hints", "hints: status strip");
	check_text(indicator(9), "unused@2 to_upper@3", "hints: underlined");
	check(e.errorLine() == 4, "hints: are not errors");
	if (!picture.isEmpty())
	{
		e.setText(MAIN + QByteArray("function extra()\n\tvar unused = 1\n\treturn to_upper(1, 2, 3)\nend\nprnt(1)\n"));
		go("mean)");
		view->find();
		text->setText("average");
		bar->findChildren<QCheckBox *>()[1]->setChecked(false);
		e.goToLine(1);
		go("mean_of([");
		wait_ms(1300);
		window.grab().save(picture);
	}
	const int errors = e.errorCount();
	e.activateScriptHints(false);
	check(e.hintCount() == 0 && e.errorCount() == errors && errors > 0, "hints: can be turned off");
	e.activateScriptHints(true);

	// Speed.
	QByteArray big;
	for (int i = 0; big.count('\n') < 5000; i++)
		big += QByteArray("function f") + QByteArray::number(i) + "(x, y)\n\tvar total = x + y\n\tfor i = 1 to 10 do\n\t\ttotal = total + i\n\tend\n\tprint(\"{total}\")\n\treturn total\nend\n";
	const TokenScan scan = scan_script(std::string_view(big.constData(), size_t(big.size())));
	QElapsedTimer timer;
	timer.start();
	const ScriptNames names = resolve_names(std::string_view(big.constData(), size_t(big.size())), scan);
	const double resolve = timer.nsecsElapsed() / 1e6;
	timer.restart();
	script_hints(ScriptWorkspace::instance(), names, std::string_view(big.constData(), size_t(big.size())), main);
	std::printf("5,000 lines: names %.1f ms, hints %.1f ms\n", resolve, timer.nsecsElapsed() / 1e6);
	delete view;
	check(!ScriptWorkspace::instance().editor(main), "editor: forgotten once it is closed");
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");
	std::setvbuf(stdout, nullptr, _IONBF, 0);

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));
	Settings::reset();
	Theme::instance().initialize(app);
	Theme::instance().setMode(argc > 3 ? ThemeMode::Dark : ThemeMode::Light);
	ScriptWorkspace::instance().setRuntime(&rt);

	QTemporaryDir temp;
	const QString dir = QFileInfo(temp.path()).canonicalFilePath();
	test_workspace(dir);
	test_hints(dir);
	if (argc > 1)
		test_repository(QString::fromLocal8Bit(argv[1]));
	test_editor(rt, dir, argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString());

	std::printf("\n%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
