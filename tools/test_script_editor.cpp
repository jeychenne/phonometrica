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
 * Purpose: test of the script editor (ScriptEditor, ScriptView, phon/gui) and of its outline in the inspector,        *
 * offscreen: syntax colours, new lines and alignment of blocks as they are typed, comments, folding, the lines of the *
 * errors when a selection is run, and the outline (contents, caret, filter, errors, folded items kept while typing).  *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_script_editor [picture.png [dark]]                                            *
 * With a file name, a picture of the editor and its outline is saved as well.                                         *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cstdio>
#include <string>
#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QToolButton>
#include <QTreeWidget>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/phon_lexer.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_view.hpp>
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

// Type `keys` where the text has a `|`: `\n` is Enter. Returns the text, with a `|` at the caret.
static QString typed(ScriptEditor &editor, const QString &text, const QString &keys)
{
	int caret = text.indexOf('|');
	QString before = text.left(caret);
	editor.setText(before + text.mid(caret + 1));
	editor.setCursorPosition(before.count('\n'), caret - (before.lastIndexOf('\n') + 1));
	for (QChar c : keys)
	{
		if (c == '\n')
			press(&editor, Qt::Key_Return, "\r");
		else
			press(&editor, 0, QString(c));
	}
	int line, index;
	editor.getCursorPosition(&line, &index);
	QStringList lines = editor.text().split('\n');
	lines[line].insert(index, '|');
	return lines.join('\n');
}

static QString styles(ScriptEditor &editor, const QString &code)
{
	editor.setText(code);
	editor.recolor();
	QString out;
	static const char LETTERS[] = ".c#kinsexoT";
	int length = (int) editor.SendScintilla(QsciScintilla::SCI_GETLENGTH);
	for (int i = 0; i < length; i++)
		out += QLatin1Char(LETTERS[editor.SendScintilla(QsciScintilla::SCI_GETSTYLEAT, (unsigned long) i)]);
	return out;
}

static QString outline(QTreeWidget *tree, bool visible_only = false)
{
	QString out;
	std::function<void(QTreeWidgetItem *, int)> walk = [&](QTreeWidgetItem *node, int depth) {
		if (visible_only && node->isHidden())
			return;
		out += QString(depth, '>') + node->text(0) + ' ';
		for (int i = 0; i < node->childCount(); i++)
			walk(node->child(i), depth + 1);
	};
	for (int i = 0; i < tree->topLevelItemCount(); i++)
		walk(tree->topLevelItem(i), 0);
	return out.trimmed();
}

static bool visible(ScriptEditor &editor, int line)
{
	return editor.SendScintilla(QsciScintilla::SCI_GETLINEVISIBLE, (unsigned long) line) != 0;
}

static void test_typing(ScriptEditor &e)
{
	auto check_typed = [&e](const char *text, const char *keys, const char *expected) {
		check_text(typed(e, QString::fromUtf8(text), QString::fromUtf8(keys)), QString::fromUtf8(expected),
		           "typing: " + QString::fromUtf8(expected).replace('\n', QStringLiteral("~")).replace('\t', QStringLiteral("->")).toStdString());
	};
	// One case for each kind of block.
	check_typed("|", "function f(x)\n", "function f(x)\n\t|\nend");
	check_typed("|", "local function f(x) as Integer\n", "local function f(x) as Integer\n\t|\nend");
	check_typed("|", "if a then\n", "if a then\n\t|\nend");
	check_typed("|", "for i = 1 to 3 do\n", "for i = 1 to 3 do\n\t|\nend");
	check_typed("|", "while a do\n", "while a do\n\t|\nend");
	check_typed("|", "repeat\n", "repeat\n\t|\nuntil ");
	check_typed("|", "try\n", "try\n\t|\nend");
	check_typed("|", "class C is B\n", "class C is B\n\t|\nend");
	check_typed("class C\n\t|\nend", "method m()\n", "class C\n\tmethod m()\n\t\t|\n\tend\nend");
	check_typed("|", "debug\n", "debug\n\t|\nend");
	check_typed("|", "var x = [\n", "var x = [\n\t|\n]");
	check_typed("|", "var x = {\n", "var x = {\n\t|\n}");
	check_typed("|", "apply(function(x)\n", "apply(function(x)\n\t|\nend)");
	// A comment after the word that opens the block.
	check_typed("|", "if a then # why\n", "if a then # why\n\t|\nend");
	// Nothing to close.
	check_typed("|", "if a then b() end\n", "if a then b() end\n|");
	check_typed("|", "print(1)\n", "print(1)\n|");
	check_typed("|", "# if a then\n", "# if a then\n|");
	check_typed("|", "x = \"if a then\"\n", "x = \"if a then\"\n|");
	check_typed("if a then|\n\tb()\nend", "\n", "if a then\n\t|\n\tb()\nend");
	check_typed("function f()|\n\tif a then\n\t\tb()\n\tend\nend\n\nfunction g()\nend", "\n",
	            "function f()\n\t|\n\tif a then\n\t\tb()\n\tend\nend\n\nfunction g()\nend");
	// A new block in the middle of complete ones.
	check_typed("function f()\n\t|\n\tg()\nend\n\nfunction h()\nend", "if a then\n",
	            "function f()\n\tif a then\n\t\t|\n\tend\n\tg()\nend\n\nfunction h()\nend");
	check_typed("|\n\nfunction h()\nend", "function f()\n", "function f()\n\t|\nend\n\nfunction h()\nend");
	// The new line keeps the indentation of the line above, and that of a script with spaces.
	check_typed("function f()\n\tg()|\nend", "\n", "function f()\n\tg()\n\t|\nend");
	check_typed("function f()\n    if a then|\nend", "\n", "function f()\n    if a then\n        |\n    end\nend");
	// Statements that go on on the next line, and their end.
	check_typed("|", "x = a +\n", "x = a +\n\t|");
	check_typed("|", "x = a +\nb\n", "x = a +\n\tb\n|");
	check_typed("|", "if a and\nb then\n", "if a and\n\tb then\n\t|\nend");
	// Enter between brackets, before `end`, in the middle and at the start of a line.
	check_typed("var x = [|]", "\n", "var x = [\n\t|\n]");
	check_typed("if a then |end", "\n", "if a then \n\t|\nend");
	check_typed("\tif a then|b()\n\tend", "\n", "\tif a then\n\t\t|b()\n\tend");
	check_typed("function f()\n|\tg()\nend", "\n", "function f()\n\n|\tg()\nend");
	// Several lines of text are not code.
	check_typed("s = \"\"\"\n  a|\n\"\"\"", "\nif b then\n", "s = \"\"\"\n  a\n  if b then\n  |\n\"\"\"");
	// Two empty lines leave no white space behind.
	check_typed("function f()\n\tg()|\nend", "\n\n", "function f()\n\tg()\n\n\t|\nend");
	// Words that close or continue a block are aligned with it.
	check_typed("if a then\n\tb()\n\t|\nend", "else", "if a then\n\tb()\nelse|\nend");
	check_typed("if a then\n\tb()\n\t|\nend", "else\nc()", "if a then\n\tb()\nelse\n\tc()|\nend");
	check_typed("if a then\n\tb()\n\t|", "end", "if a then\n\tb()\nend|");
	check_typed("repeat\n\tb()\n\t|", "until c", "repeat\n\tb()\nuntil c|");
	check_typed("try\n\tb()\n\t|\nend", "catch e", "try\n\tb()\ncatch e|\nend");
	check_typed("var x = [\n\t1\n\t|", "]", "var x = [\n\t1\n]|");
	// … unless they are the start of another word.
	check_typed("if a then\n\tb()\n\t|\nend", "endpoint = 1", "if a then\n\tb()\n\tendpoint = 1|\nend");
	check_typed("if a then\n\tb()\n\t|\nend", "else_ = 1", "if a then\n\tb()\n\telse_ = 1|\nend");
	// Enter is undone at once.
	typed(e, "function f()|", "\n");
	e.undo();
	check_text(e.text(), "function f()", "typing: a new line and the end of its block are undone together");
}

static void test_editing(ScriptEditor &e)
{
	e.setText("function f()\n\tg()\n\n\t\th()\nend");
	e.setSelection(1, 0, 4, 0);
	e.toggleComment();
	check_text(e.text(), "function f()\n\t# g()\n\n\t# \th()\nend", "comment: lines of the selection, at their common indentation");
	e.setSelection(1, 0, 4, 0);
	e.toggleComment();
	check_text(e.text(), "function f()\n\tg()\n\n\t\th()\nend", "comment: removed again");

	e.setText("function f()\nif a then\n   g(1,\n2)\nelse\n\t\t\th()\nend\nvar s = \"\"\"a\n  b\"\"\"\n\t\nend");
	e.reindent();
	check_text(e.text(), "function f()\n\tif a then\n\t\tg(1,\n\t\t\t2)\n\telse\n\t\th()\n\tend\n\tvar s = \"\"\"a\n  b\"\"\"\n\nend",
	           "reindent: the whole script, except the text of strings");
}

static void test_folding(ScriptEditor &e)
{
	e.setText("function f()\n\tif a then\n\t\tb()\n\telse\n\t\tc()\n\tend\nend\n\nfunction g()\n\td()\nend\nprint(1)");
	e.setCursorPosition(2, 0);
	e.setFolded(0, true);
	check(e.isFolded(0) && !visible(e, 1) && !visible(e, 6) && visible(e, 7), "folding: a function with its `end`");
	int line, index;
	e.getCursorPosition(&line, &index);
	check(line == 0, "folding: the caret leaves the hidden lines");
	e.insertAt("x", 11, 0);
	QApplication::processEvents();
	check(e.isFolded(0) && !visible(e, 1), "folding: still folded after a change elsewhere");
	e.goToLine(5);
	check(!e.isFolded(0) && visible(e, 4), "folding: going to a hidden line shows it");
	e.toggleFoldAtCaret();
	check(visible(e, 3) && !visible(e, 4) && visible(e, 1), "folding: the branch of the caret");
	e.unfoldAll();
	e.foldFunctions();
	check(e.isFolded(0) && e.isFolded(8) && visible(e, 11), "folding: all functions");
	e.unfoldAll();
	check(visible(e, 4) && visible(e, 9), "folding: unfold all");
	e.setCursorPosition(11, 0);
	e.setFolded(0, true);
	check(e.findFirst("c()", false, false, false, true, true, 0, 0) && visible(e, 4), "folding: a search shows the lines it finds");

	// The sign in the gutter.
	e.unfoldAll();
	e.setFirstVisibleLine(0);
	QApplication::processEvents();
	QPointF pos(e.marginWidth(0) - 9, e.textHeight(0) / 2.0);
	QMouseEvent click(QEvent::MouseButtonPress, pos, e.viewport()->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
	QApplication::sendEvent(e.viewport(), &click);
	check(e.isFolded(0), "folding: click on the sign");
	QMouseEvent release(QEvent::MouseButtonRelease, pos, e.viewport()->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(e.viewport(), &release);

	// A fold that disappears does not leave hidden lines behind.
	e.setSelection(0, 0, 0, 12);
	e.removeSelectedText();
	QApplication::processEvents();
	bool all = true;
	for (int i = 0; i < e.lines(); i++)
		all = all && visible(e, i);
	check(all, "folding: no line stays hidden when the function is removed");
}

static const char *SAMPLE = R"(import stats

## Settings
const MIN_PITCH = 75
var speakers = []

## Measurements
# Mean of a list, without its missing values.
function mean_of(values as List, digits = 2) as Real
	var total = 0
	for v in values do
		if v != null then
			total += v
		else
			print("missing value in {len(values)} items\n")
		end
	end
	return round(total / len(values), digits)
end

local function helper(x)
	return x * 2
end

class Speaker is Object
	field name as String = ""
	field age as Integer = 0

	method describe()
		return "{this.name}, {this.age}"
	end
end

## Main
var s = Speaker()
print(mean_of([1, 2, null, 4]))
)";

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(Table()));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));
	Settings::reset(); // the defaults, in memory only
	Theme::instance().initialize(app);
	Theme::instance().setMode(argc > 2 ? ThemeMode::Dark : ThemeMode::Light);

	QWidget window;
	auto *layout = new QHBoxLayout(&window);
	layout->setContentsMargins(0, 0, 0, 0);
	auto script = Handle<Script>::make(Project::get()->scripts().get());
	auto *view = new ScriptView(rt, nullptr, script, &window);
	InspectorPanel *panel = new InspectorPanel(new QWidget, &window);
	panel->setFixedWidth(320);
	layout->addWidget(view, 1);
	layout->addWidget(panel);
	window.resize(1150, 820);
	window.show();
	auto &editor = *view->findChild<ScriptEditor *>();
	QApplication::processEvents();

	// --- Colours ---
	check_text(styles(editor, "var s = \"a {x + 1}\\n\" # c"), "kkk.i.o.sssxi.o.nxees.cc" "c", "colours: expression in a string");
	check_text(styles(editor, "#* a\nb *#\nSound Foo f"), "ccccccccc" "." "TTTTT.iii.i", "colours: block comment, class names");
	editor.setText("x = Foo\nclass Foo\nend");
	QApplication::processEvents();
	check((char) editor.SendScintilla(QsciScintilla::SCI_GETSTYLEAT, 4ul) == PhonLexer::Type, "colours: class of the script, used before its declaration");
	check_text(styles(editor, QString::fromUtf8("é = 'ə'")), "ii.o.ssss", "colours: characters of several bytes");

	test_typing(editor);
	test_editing(editor);
	test_folding(editor);

	// --- Lines of the errors when a selection is run ---
	editor.setText("var a = 1\nvar b = 2\n\tnot_declared()\n");
	editor.setSelection(2, 1, 2, 15);
	view->execute();
	check(editor.errorLine() == 2, "run: a syntax error in a selection is at its line in the script");
	editor.setText("var a = 1\nvar b = 2\nthrow \"oops\"\n");
	editor.setSelection(2, 0, 2, 12);
	view->execute();
	check(editor.errorLine() == 2, "run: so is an error at run time");
	editor.clearRunError();

	// --- Shortcuts ---
	for (auto *action : view->actions())
		if (!action->shortcut().isEmpty())
		{
			auto combination = action->shortcut()[0];
			QKeyEvent event(QEvent::ShortcutOverride, combination.key(), combination.keyboardModifiers());
			event.ignore(); // as Qt sends it: a widget that uses the key itself accepts it
			QApplication::sendEvent(&editor, &event);
			check(!event.isAccepted(), "shortcut left to its action: " + action->shortcut().toString().toStdString());
		}

	// --- Outline ---
	editor.setText(QString::fromUtf8(SAMPLE));
	panel->setView(view);
	auto *tree = panel->findChild<QTreeWidget *>("scriptOutline");
	check(tree && tree->isVisible(), "outline: shown in the inspector");
	if (!tree)
		return 1;
	auto *tabs_outline = [&]() -> QToolButton * {
		for (auto *b : panel->findChildren<QToolButton *>())
			if (b->text() == "Outline")
				return b;
		return nullptr;
	}();
	check(tabs_outline && tabs_outline->isChecked(), "outline: the tab has its name");
	wait_ms(250);
	check_text(outline(tree), "stats Settings >MIN_PITCH >speakers Measurements >mean_of >helper >Speaker >>name >>age >>describe Main >s",
	           "outline: contents");

	auto current = [tree]() { QApplication::processEvents(); return tree->currentItem() ? tree->currentItem()->text(0) : QString(); };
	editor.setCursorPosition(11, 0);
	check_text(current(), "mean_of", "outline: the function that contains the caret");
	editor.setCursorPosition(28, 0);
	check_text(current(), "describe", "outline: a method");
	editor.setCursorPosition(19, 0);
	check_text(current(), "Measurements", "outline: between two functions");

	auto item = [tree](const char *name) { return tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).value(0); };
	emit tree->itemClicked(item("helper"), 0);
	int line, index;
	editor.getCursorPosition(&line, &index);
	check(line == 20, "outline: click goes to the item");

	// Folded items stay folded while the script changes.
	item("Speaker")->setExpanded(false);
	editor.setCursorPosition(28, 0);
	check_text(current(), "Speaker", "outline: a closed item stands for those it contains");
	editor.insertAt("function added()\nend\n", 19, 0);
	wait_ms(250);
	check(item("added") && !item("Speaker")->isExpanded() && item("Measurements")->isExpanded(), "outline: closed items stay closed");

	// An unfinished function does not remove the next ones.
	QString before = outline(tree);
	editor.insertAt("if a then\n", 9, 0);
	wait_ms(250);
	check_text(outline(tree), before, "outline: unchanged by an unfinished block");
	editor.undo();

	auto *filter = tree->parentWidget()->findChild<QLineEdit *>();
	filter->setText("ame");
	check_text(outline(tree, true), "Measurements >Speaker >>name", "outline: filter");
	filter->clear();
	check(!item("Speaker")->isExpanded(), "outline: the filter does not open items for good");
	QToolButton *sort = nullptr;
	for (auto *b : tree->parentWidget()->findChildren<QToolButton *>())
		if (b->isCheckable())
			sort = b;
	sort->setChecked(true);
	check_text(outline(tree), "stats Settings >MIN_PITCH >speakers Measurements >added >helper >mean_of >Speaker >>age >>describe >>name Main >s",
	           "outline: sorted by name within the sections");
	sort->setChecked(false);

	editor.insertAt("\tvar 1\n", 9, 0);
	wait_ms(1300);
	check(item("mean_of")->data(0, Qt::UserRole + 4).toBool(), "outline: the function with a syntax error is marked");
	editor.undo();
	wait_ms(50);
	check(!item("mean_of")->data(0, Qt::UserRole + 4).toBool(), "outline: the mark goes away");

	if (argc > 1)
	{
		editor.setText(QString::fromUtf8(SAMPLE));
		item("Speaker")->setExpanded(true);
		editor.setFolded(20, true);
		editor.setCursorPosition(11, 4);
		QPointF pos(20, 100);
		QMouseEvent move(QEvent::MouseMove, pos, editor.viewport()->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
		QApplication::sendEvent(editor.viewport(), &move);
		wait_ms(300);
		window.grab().save(QString::fromLocal8Bit(argv[1]));
	}

	// The inspector goes back to its usual tabs, and the view takes its page away with it.
	panel->setView(nullptr);
	check(tabs_outline->text() == "Selection", "inspector: usual tabs for another view");
	panel->setView(view);
	delete view;
	check(!panel->findChild<QTreeWidget *>("scriptOutline"), "inspector: the outline is deleted with its view");
	panel->setView(nullptr);

	std::printf("\n%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
