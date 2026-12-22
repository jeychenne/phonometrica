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
#include <QFile>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QToolButton>
#include <QTreeWidget>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/script.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/completion_popup.hpp>
#include <phon/gui/console.hpp>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/phon_lexer.hpp>
#include <phon/gui/problems_panel.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_help.hpp>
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

// The errors that are shown: "line:name" (from 1), with the suggestion after a slash.
static QString problems(ScriptEditor &e)
{
	QStringList out;
	for (auto &p : e.problems())
		out << QString::number(p.line + 1) + ':' + p.name + (p.suggestion.isEmpty() ? QString() : '/' + p.suggestion);
	return out.join(' ');
}

// The underlined text, in brackets.
static QString underlined(ScriptEditor &e)
{
	QByteArray text = e.text().toUtf8();
	QString out;
	QByteArray part;
	for (int i = 0; i < text.size(); i++)
	{
		if (e.SendScintilla(QsciScintilla::SCI_INDICATORVALUEAT, 8ul, (long) i))
			part += text[i];
		else if (!part.isEmpty())
		{
			out += '[' + QString::fromUtf8(part) + ']';
			part.clear();
		}
	}
	return part.isEmpty() ? out : out + '[' + QString::fromUtf8(part) + ']';
}

static void type(ScriptEditor &e, const QString &keys)
{
	for (QChar c : keys)
		c == '\n' ? press(&e, Qt::Key_Return, "\r") : press(&e, 0, QString(c));
}

static void test_problems(ScriptView *view, ScriptEditor &e, ProblemsPanel *panel, Runtime &rt)
{
	auto *label = view->findChild<QLabel *>("scriptProblems");
	auto *list = panel->findChild<QTreeWidget *>("problemsList");
	int count = -1;
	QObject scope; // the connections end with this function
	QObject::connect(panel, &ProblemsPanel::countChanged, &scope, [&count](int n) { count = n; });
	auto caret = [&e]() {
		int line, index;
		e.getCursorPosition(&line, &index);
		return QString("%1:%2").arg(line + 1).arg(index);
	};

	e.setText(QString::fromUtf8("var é = 1\npritn(é)\nfoo(1 2)\ntotal = 3\nvar b = é + )\nprint(b, zzz)\n"));
	wait_ms(1300);
	check_text(problems(e), "2:pritn/print 3:2 4:total 5:) 6:zzz", "errors: all of them");
	check_text(underlined(e), "[pritn][2][total][)][zzz]", "errors: underlined text");
	check(label->isVisible() && label->text() == "5 errors", "errors: number in the status strip");
	check(count == 5 && list->topLevelItemCount() == 5, "errors: list");
	check_text(list->topLevelItem(0)->text(0), "Line 2", "errors: line in the list");

	// From one to the next.
	e.setCursorPosition(0, 0);
	QStringList places;
	for (int i = 0; i < 6; i++)
	{
		e.goToNextProblem();
		places << caret();
	}
	check_text(places.join(' '), "2:0 3:6 4:0 5:12 6:9 2:0", "errors: next one");
	e.goToNextProblem(false);
	check_text(caret(), "6:9", "errors: previous one");
	emit list->itemClicked(list->topLevelItem(2), 0);
	check_text(caret(), "4:0", "errors: click in the list");

	// Corrections.
	auto choices = ScriptEditor::corrections(e.problems().value(2));
	check(choices.size() == 1 && choices.value(0).insert, "errors: correction of an assignment without a declaration");
	e.correct(ScriptProblem(e.problems().value(2)), choices.value(0));
	check_text(e.text(3), "var total = 3\n", "errors: declared with var");
	e.setCursorPosition(1, 7);
	e.correctAtCaret();
	check_text(e.text(1), QString::fromUtf8("print(é)\n"), "errors: name corrected");
	check_text(problems(e), "3:2 5:) 6:zzz", "errors: updated at once");
	e.undo();
	wait_ms(1300);
	check_text(e.text(1), QString::fromUtf8("pritn(é)\n"), "errors: a correction can be undone");
	ScriptProblem outdated = e.problems().value(0);
	e.insertAt("  ", 1, 0);
	check(!e.correct(outdated, ScriptEditor::corrections(outdated).value(0)), "errors: no correction if the text has changed");

	// While a line is typed, it is not underlined.
	e.setText("var a = 1\n\n");
	wait_ms(1300);
	e.setFocus();
	QApplication::processEvents();
	check(e.hasFocus(), "errors: the editor has the focus");
	e.setCursorPosition(1, 0);
	type(e, "prin");
	wait_ms(300);
	check_text(problems(e), "", "errors: not those of the line that is typed");
	e.setCursorPosition(0, 0);
	QApplication::processEvents();
	check_text(problems(e), "2:prin/print", "errors: shown when the caret leaves the line");
	e.setCursorPosition(1, 4);
	type(e, "t");
	wait_ms(300);
	check_text(problems(e), "", "errors: a corrected error goes away without delay");
	type(e, "(b");
	wait_ms(1500);
	check(!e.problems().isEmpty(), "errors: shown after a pause");

	// The errors of the other lines stay when lines are added.
	e.setText("var a = 1\n\npritn(a)\n");
	wait_ms(1300);
	e.setCursorPosition(1, 0);
	type(e, "a = 2 ");
	wait_ms(300);
	check_text(problems(e), "3:pritn/print", "errors: kept while another line is typed");
	type(e, "\n");
	wait_ms(300);
	check_text(problems(e), "4:pritn/print", "errors: kept when a line is added");

	// The names of the session.
	e.setText("from_console += 1\nconcordance\n");
	wait_ms(1300);
	check_text(problems(e), "1:from_console", "errors: unknown name of the session, name given to query scripts");
	rt.do_string(String("var from_console = 1"));
	view->checkAgain();
	wait_ms(300);
	check_text(problems(e), "", "errors: name declared in the console");

	// Switched off.
	e.setText("pritn(1)\n");
	e.activateErrorChecking(false);
	check(e.problems().isEmpty() && underlined(e).isEmpty() && !label->isVisible() && count == 0, "errors: switched off");
	view->execute();
	view->checkAgain();
	wait_ms(300);
	check_text(underlined(e), "[pritn]", "errors: the error of a run is underlined");
	e.insertAt("\n", 0, 0);
	check(underlined(e).isEmpty(), "errors: until the text is modified");
	e.clearRunError();
	e.activateErrorChecking(true);
	check(e.problems().size() == 1, "errors: switched on again");

	// A long script.
	QString text;
	for (int i = 0; i < 1000; i++)
		text += QString("function f%1(a, b)\n\tvar c = a + b\n\tif c > 1 then print(c) end\n\treturn undefined%1\nend\n").arg(i);
	e.setText(text);
	wait_ms(1300);
	QElapsedTimer timer;
	timer.start();
	e.activateErrorChecking(true);
	std::printf("5000 lines, %d errors: %lld ms\n", (int) e.problems().size(), (long long) timer.elapsed());
	check(e.problems().size() == 1000, "errors: long script");
	e.activateErrorChecking(false);
	timer.start();
	e.activateErrorChecking(true);
	std::printf("the same with the list and the outline: %lld ms\n", (long long) timer.elapsed());
	e.setText("");
	wait_ms(1300);
}

// Click the row of a trace that contains `text`.
static void click_text(QPlainTextEdit *output, const QString &text)
{
	QTextCursor cursor = output->document()->find(text);
	output->setTextCursor(QTextCursor(output->document()));
	cursor.setPosition(cursor.selectionStart() + 1);
	QPointF pos = output->cursorRect(cursor).center() + QPointF(2, 0);
	auto global = output->viewport()->mapToGlobal(pos);
	QMouseEvent down(QEvent::MouseButtonPress, pos, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
	QMouseEvent up(QEvent::MouseButtonRelease, pos, global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(output->viewport(), &down);
	QApplication::sendEvent(output->viewport(), &up);
	QApplication::processEvents();
}

// The errors of a run: those that prevent it from starting are in the list of problems, the others in the output.
static void test_run_errors(ScriptView *view, ScriptEditor &e, ProblemsPanel *panel, Runtime &rt, const Handle<Script> &script)
{
	OutputPanel output;
	output.resize(700, 300);
	output.show();
	auto *text = output.findChild<QPlainTextEdit *>("outputText");
	int failed = 0;
	QObject::connect(view, &ScriptView::startFailed, &output, [&failed]() { failed++; });
	QStringList places;
	auto note = [&places](const QString &file, int line) { places << QFileInfo(file).fileName() + ':' + QString::number(line); };
	QObject::connect(&output, &OutputPanel::locationActivated, &output, note);
	QObject::connect(panel, &ProblemsPanel::locationActivated, &output, note);

	// During the run.
	e.setText("function half(x)\n\treturn x / no_such_field.z\nend\nvar no_such_field = null\nprint(\"before\")\nhalf(1)\n");
	view->execute();
	QString shown = text->toPlainText();
	check(shown.startsWith("before\n["), "run: the error comes after the printed text, on a new line");
	check(shown.count("  at ") == 2 && shown.contains(":2 in half"), "run: list of the functions");
	if (!shown.contains(":2 in half"))
		std::printf("%s\n", qPrintable(shown));
	check(failed == 0 && e.problems().isEmpty(), "run: it is not a problem of the text");
	click_text(text, "in half");
	check(places.size() == 1 && places[0].endsWith(":2"), "run: click in the list of functions");
	places.clear();
	e.setText("print(\"after\")\n");
	view->execute();
	auto end = text->textCursor();
	end.movePosition(QTextCursor::End);
	end.movePosition(QTextCursor::Left);
	check(text->toPlainText().trimmed().endsWith("after") && end.charFormat().foreground() == QTextCharFormat().foreground(),
	      "run: the text that follows is not in red");

	// Before the run.
	output.clear();
	e.setText("print(1)\npritn(2)\nvar x = )\n");
	view->execute();
	check(text->toPlainText().isEmpty() && failed == 1, "start: nothing in the output");
	check_text(problems(e), "2:pritn/print 3:)", "start: the errors are listed at once");

	// A part of the script, which needs a name that is declared outside it.
	e.setText("var apples = 3\n\nprint(apples)\n");
	wait_ms(300);
	e.setSelection(2, 0, 2, 13);
	view->execute();
	check_text(problems(e), "3:apples", "start: an error that is only that of the selection");
	wait_ms(400);
	check_text(problems(e), "3:apples", "start: it stays after the next check");
	e.insertAt("\n", 0, 0);
	wait_ms(400);
	check_text(problems(e), "", "start: until the text is modified");

	// Errors are not checked as the user types.
	e.activateErrorChecking(false);
	e.setText("pritn(1)\nvar x = )\n");
	wait_ms(300);
	check_text(problems(e), "", "start, no live check: nothing before the run");
	view->execute();
	wait_ms(300);
	check_text(problems(e), "1:pritn/print 2:)", "start, no live check: errors listed by the run");
	e.setText("print(1)\n");
	check_text(problems(e), "", "start, no live check: until the text is modified");
	e.activateErrorChecking(true);

	// A module that does not compile.
	QTemporaryDir dir;
	auto write = [&dir](const char *name, const char *code) {
		QFile file(dir.filePath(name));
		if (file.open(QIODevice::WriteOnly))
			file.write(code);
	};
	write("brokenmod.phon", "var a = 1\nvar b = )\n");
	write("failingmod.phon", "var a = null\nprint(a.b)\n");
	auto path = dir.filePath("main.phon").toUtf8();
	script->set_path(String(path.constData(), path.size()), false);
	output.clear();
	failed = 0;
	e.setText("var z = 1\nimport brokenmod\n");
	view->execute();
	check(failed == 1 && text->toPlainText().isEmpty() && e.problems().size() == 1 && e.problems()[0].line == 1,
	      "module: listed once, at the line of the import");
	check(QFileInfo(e.problems().value(0).module_file).fileName() == "brokenmod.phon" && e.problems()[0].module_line == 2,
	      "module: place of the error");
	auto *list = panel->findChild<QTreeWidget *>("problemsList");
	auto *link = qobject_cast<QLabel *>(list->itemWidget(list->topLevelItem(0), 2));
	check(link && link->text().contains("Open brokenmod.phon"), "module: link in the list");
	if (link)
		emit link->linkActivated("module");
	QApplication::processEvents();
	check_text(places.join(' '), "brokenmod.phon:2", "module: the link opens it");
	places.clear();

	e.setText("import failingmod\n");
	view->execute();
	check(text->toPlainText().contains("failingmod.phon:2") && failed == 1, "module: an error while it runs is in the output");
	click_text(text, "failingmod.phon");
	check_text(places.join(' '), "failingmod.phon:2", "module: click in the output");
	script->set_path(String(), false);

	check(!rt.output_hook() && !rt.error_output_hook(), "run: the runtime no longer writes to the panel");
	e.clearRunError();
	e.setText("");
	wait_ms(400);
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

// The names of the list, or "" if it is not shown.
static QString listed(const CompletionPopup *popup, int most = 3)
{
	if (!popup || !popup->isVisible())
		return {};
	QStringList names;
	for (int i = 0; i < std::min(most, popup->count()); i++)
		names << popup->completion().items[i].name;
	return names.join(' ');
}

static QLabel *call_tip(ScriptEditor &e)
{
	auto *label = e.findChild<QLabel *>("callTip");
	return label && label->isVisible() ? label : nullptr;
}

static void test_completion(ScriptEditor &e)
{
	e.activateHints(true);
	auto text = [&e]() {
		int line, index;
		e.getCursorPosition(&line, &index);
		QStringList lines = e.text().split('\n');
		lines[line].insert(index, '|');
		return lines.join('\n');
	};

	typed(e, "|", "g");
	check(!e.completionPopup() || !e.completionPopup()->isVisible(), "completion: nothing after one letter");
	typed(e, "|", "get_event_t");
	check_text(listed(e.completionPopup()), "get_event_text", "completion: list as a name is typed");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "get_event_text|", "completion: Tab writes the name");
	check_text(listed(e.completionPopup()), "", "completion: the list is closed");
	typed(e, "|", "get_event_t\n");
	check_text(text(), "get_event_text|", "completion: Enter writes the name");
	typed(e, "x = |foo", "get_event_t");
	check_text(listed(e.completionPopup()), "", "completion: no name corresponds");

	typed(e, "|", "get_ev");
	const QString first = e.completionPopup()->current()->name;
	wait_ms(50);
	check(e.completionPopup()->isVisible(), "completion: the list stays once the moves of the caret are announced");
	press(&e, Qt::Key_Down);
	const QString second = e.completionPopup()->current()->name;
	check(first != second, "completion: Down goes to the next name");
	press(&e, 0, "e");
	check(e.completionPopup()->current()->name == second, "completion: the chosen name stays chosen as the word is typed");
	press(&e, Qt::Key_Backspace);
	check(e.completionPopup()->isVisible() && e.completionPopup()->completion().prefix == "get_ev", "completion: Backspace updates the list");
	press(&e, Qt::Key_Up);
	press(&e, Qt::Key_Up);
	check(e.completionPopup()->current() == &e.completionPopup()->completion().items.last(), "completion: Up from the first name goes to the last");
	press(&e, Qt::Key_Escape);
	check(!e.completionPopup()->isVisible() && text() == "get_ev|", "completion: Escape closes the list");
	typed(e, "|", "get_ev");
	press(&e, Qt::Key_Left);
	check(!e.completionPopup()->isVisible(), "completion: the list goes away when the caret moves");
	typed(e, "|", "get_ev");
	e.undo();
	check(!e.completionPopup()->isVisible(), "completion: and when the text changes otherwise");

	check_text(typed(e, "for x in y do\n\tprint(x)\n|", "end\n"), "for x in y do\n\tprint(x)\nend\n|", "completion: Enter after a complete word");
	check_text(typed(e, "var endpoint = 1\nif x then\n\tprint(x)\n|", "end\n"), "var endpoint = 1\nif x then\n\tprint(x)\nend\n|",
	           "completion: Enter after a complete word that begins another name");
	check_text(typed(e, "function f(a as Sound)\n\ta|\nend", "."), "function f(a as Sound)\n\ta.|\nend", "completion: after a period");
	check(e.completionPopup()->isVisible() && listed(e.completionPopup(), 50).contains("sample_rate"), "completion: the fields after a period");
	press(&e, Qt::Key_Escape);

	typed(e, "|", "");
	e.showCompletion();
	check(e.completionPopup()->count() > 300, "completion: on demand");
	press(&e, 0, "g");
	check(e.completionPopup()->isVisible() && e.completionPopup()->completion().prefix == "g", "completion: the list on demand follows the word from its first letter");
	press(&e, Qt::Key_Escape);
	press(&e, Qt::Key_Space, " ", Qt::ControlModifier);
	check(e.completionPopup()->isVisible() && !e.text().contains(' '), "completion: Ctrl+Space");
	press(&e, Qt::Key_Escape);

	typed(e, "é = get_event_t|", "e");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "é = get_event_text|", "completion: after characters of several bytes");
	typed(e, "fit(\"a ~ b\", data, |)", "max_i\t");
	press(&e, Qt::Key_Escape);

	e.setText("");
	typed(e, "|", "get_ev");
	e.clearFocus();
	wait_ms(20);
	check(!e.completionPopup()->isVisible(), "completion: the list goes away with the focus");
	e.setFocus();

	// Templates.
	auto choose = [&e](const QString &detail) {
		auto &items = e.completionPopup()->completion().items;
		for (int i = 0; i < items.size(); i++)
			if (items[i].kind == CompletionKind::Template && items[i].detail == detail)
				e.completionPopup()->setCurrent(i);
		press(&e, Qt::Key_Return, "\r");
	};
	typed(e, "\t|", "for");
	choose("each element");
	check(e.selectedText() == "item", "templates: the first part is selected");
	for (QChar c : QStringLiteral("snd"))
		press(&e, 0, QString(c));
	check(e.text().startsWith("\tfor snd in "), "templates: typing replaces the part");
	typed(e, "\t|", "for");
	press(&e, Qt::Key_Tab, "\t");
	check(e.selectedText() == "item", "templates: Tab after the word inserts the first one");
	for (QChar c : QStringLiteral("q"))
		press(&e, 0, QString(c));
	press(&e, Qt::Key_Tab, "\t");
	check(e.selectedText() == "list", "templates: Tab goes to the next part");
	press(&e, Qt::Key_Backtab, QString(), Qt::ShiftModifier);
	check(e.selectedText() == "q", "templates: Shift+Tab goes back");
	press(&e, Qt::Key_Tab, "\t");
	press(&e, 0, "z");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "\tfor q in z do\n\t\t|\n\tend", "templates: the last part is the body");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "\tfor q in z do\n\t\t\t|\n\tend", "templates: Tab then indents again");

	typed(e, "|", "class");
	choose("definition");
	press(&e, 0, "V");
	press(&e, Qt::Key_Tab, "\t");
	check(e.selectedText() == "name", "templates: name of a field");
	press(&e, 0, "f");
	press(&e, 0, "1");
	check_text(e.text(), "class V\n\tfield f1\n\n\tmethod init(f1)\n\t\tthis.f1 = f1\n\tend\nend", "templates: a name that is repeated is changed everywhere");
	press(&e, Qt::Key_Backspace);
	press(&e, Qt::Key_Backspace);
	press(&e, 0, "g");
	check(e.text().contains("this.g = g") && e.text().contains("init(g)"), "templates: also once it has been empty");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "class V\n\tfield g|\n\n\tmethod init(g)\n\t\tthis.g = g\n\tend\nend", "templates: nothing is left to fill in");
	e.undo();
	e.undo();
	check(!e.text().contains("this.g"), "templates: a change of all the copies is undone at once");

	typed(e, "|", "repeat");
	press(&e, Qt::Key_Tab, "\t");
	press(&e, Qt::Key_Tab, "\t");
	check(e.selectedText() == "condition", "templates: the condition after the body");
	e.setCursorPosition(0, 0);
	e.setText("a\n");
	e.setCursorPosition(1, 0);
	press(&e, Qt::Key_Tab, "\t");
	check_text(e.text(), "a\n\t", "templates: over when the text is replaced");

	// Signatures.
	typed(e, "\n\n|", "get_sound(");
	auto *tip = call_tip(e);
	check(tip && tip->text().contains("path as String") && tip->text().contains("Sound, or null"), "signatures: shown after the parenthesis");
	typed(e, "function speak(what, times as Integer)\nend\n|", "speak(1, ");
	tip = call_tip(e);
	check(tip && tip->text().contains(">times as Integer</span>"), "signatures: a function of the script, with the current argument");
	press(&e, 0, "2");
	press(&e, 0, ")");
	check(!call_tip(e), "signatures: hidden after the call");
	typed(e, "\n\n\n\n|", "len(get_so");
	tip = call_tip(e);
	check(tip && e.completionPopup()->isVisible() && !tip->geometry().intersects(e.completionPopup()->geometry()), "signatures: do not cover the list");
	press(&e, Qt::Key_Escape);

	// Hints that are switched off.
	e.activateHints(false);
	typed(e, "|", "get_ev");
	check(!e.completionPopup()->isVisible(), "hints off: no list");
	typed(e, "|", "len(");
	check(!call_tip(e), "hints off: no signature");
	typed(e, "|", "get_ev");
	press(&e, Qt::Key_Space, " ", Qt::ControlModifier);
	check(e.completionPopup()->isVisible(), "hints off: the list on demand");
	press(&e, 0, "e");
	check(e.completionPopup()->isVisible() && e.completionPopup()->completion().prefix == "get_eve", "hints off: it follows the word");
	press(&e, Qt::Key_Escape);
	press(&e, 0, "n");
	check(!e.completionPopup()->isVisible(), "hints off: until it is closed");
	e.activateHints(true);

	QKeyEvent f1(QEvent::ShortcutOverride, Qt::Key_F1, Qt::NoModifier);
	f1.ignore();
	QApplication::sendEvent(&e, &f1);
	check(f1.isAccepted(), "F1 is for the editor");
	e.setText("get_event_text(a, 1)");
	e.setCursorPosition(0, 3);
	check(e.helpAtCaret().name == "get_event_text", "help: name at the caret");
	e.setCursorPosition(0, 18);
	check(e.helpAtCaret().name == "get_event_text", "help: function of the call");
	check(helpToolTip(e.helpAtCaret()).contains("String"), "help: tooltip");
}

static void test_console(Runtime &rt)
{
	Console console(rt);
	console.resize(800, 300);
	console.show();
	console.activateWindow();
	console.setFocus();
	auto popup = [&console]() { return console.findChild<CompletionPopup *>(); };
	auto line = [&console]() { return console.document()->lastBlock().text().mid(2); };
	auto type_in = [&console](const QString &text) { for (QChar c : text) press(&console, 0, QString(c)); };
	Settings::set_value("autohints", true);

	console.runCode("var measured_values = [1, 2]");
	type_in("print(meas");
	check_text(listed(popup()), "measured_values", "console: names declared in the console");
	press(&console, Qt::Key_Return, "\r");
	check_text(line(), "print(measured_values", "console: Enter writes the name, without running the line");
	type_in(")");
	press(&console, Qt::Key_Return, "\r");
	check_text(line(), "", "console: Enter runs the line once the list is closed");
	check(console.toPlainText().contains("[1, 2]"), "console: result of the line");
	press(&console, Qt::Key_Up);
	check_text(line(), "print(measured_values)", "console: the history without a list");
	press(&console, Qt::Key_Down);
	type_in("get_ev");
	press(&console, Qt::Key_Down);
	check(line() == "get_ev" && popup()->isVisible(), "console: the arrow keys are for the list when it is shown");
	press(&console, Qt::Key_Escape);
	check(!popup()->isVisible() && line() == "get_ev", "console: Escape closes the list");
	type_in("ent_te");
	press(&console, Qt::Key_Escape);
	press(&console, Qt::Key_Tab, "\t");
	check_text(line(), "get_event_text", "console: Tab writes a name directly if there is only one");
	console.reset();
	type_in("get_");
	press(&console, Qt::Key_Escape);
	press(&console, Qt::Key_Tab, "\t");
	check(popup()->isVisible() && line() == "get_", "console: Tab shows the list");
	console.reset();
	Settings::set_value("autohints", false);
	type_in("get_ev");
	check(!popup()->isVisible(), "console: no list if the hints are off");
	press(&console, Qt::Key_Space, " ", Qt::ControlModifier);
	check(popup()->isVisible(), "console: Ctrl+Space");
	Settings::set_value("autohints", true);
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
	Project::initialize(rt); // the functions of the application
	Settings::initialize(&rt, String(argv[0]));
	Settings::reset(); // the defaults, in memory only
	Theme::instance().initialize(app);
	Theme::instance().setMode(argc > 2 ? ThemeMode::Dark : ThemeMode::Light);

	QWidget window;
	auto *layout = new QHBoxLayout(&window);
	layout->setContentsMargins(0, 0, 0, 0);
	auto script = Handle<Script>::make(Project::get()->scripts().get());
	auto *view = new ScriptView(rt, script, &window);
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
	window.activateWindow();
	editor.setFocus();
	test_completion(editor);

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

	// --- Errors ---
	auto *problem_list = new ProblemsPanel;
	problem_list->resize(900, 170);
	problem_list->setEditor(&editor);
	problem_list->show();
	window.activateWindow();
	test_problems(view, editor, problem_list, rt);
	test_run_errors(view, editor, problem_list, rt, script);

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

	// The card.
	auto *card = panel->findChild<ScriptHelpCard *>();
	check(card && card->isVisible(), "help card: in the inspector");
	const QString before_card = editor.text();
	editor.insertAt("get_event_text(x, 1, 2)\n", 0, 0);
	editor.setCursorPosition(0, 4);
	wait_ms(300);
	check(card->toPlainText().contains("get_event_text(") && card->toPlainText().contains("Open"), "help card: the function at the caret");
	check(card->toHtml().contains("scripting/api/annotation#get_event_text"), "help card: link to the manual");
	editor.setCursorPosition(1, 0);
	wait_ms(300);
	check(!card->help().isEmpty(), "help card: keeps the last name");
	editor.setText(before_card);
	wait_ms(250);
	item("helper");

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
	wait_ms(300);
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

		QString text = QString::fromUtf8(SAMPLE);
		text.replace("print(mean_of", "pritn(mean_fo").replace("var total", "totl").replace("import stats", "var x = (1 +").replace("describe", "to_string");
		editor.setText(text);
		wait_ms(1300);
		view->execute();
		wait_ms(400);
		window.grab().save(QString::fromLocal8Bit(argv[1]) + ".errors.png");
		problem_list->grab().save(QString::fromLocal8Bit(argv[1]) + ".list.png");
	}

	// The inspector goes back to its usual tabs, and the view takes its page away with it.
	panel->setView(nullptr);
	check(tabs_outline->text() == "Selection", "inspector: usual tabs for another view");
	panel->setView(view);
	delete view;
	check(problem_list->count() == 0, "errors: the list is emptied with its view");
	check(!panel->findChild<QTreeWidget *>("scriptOutline"), "inspector: the outline is deleted with its view");
	panel->setView(nullptr);

	test_console(rt);

	std::printf("\n%s\n", g_failures ? "SOME TESTS FAILED" : "All tests passed");
	return g_failures ? 1 : 0;
}
