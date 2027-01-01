// Phonometrica — test of the script editor (ScriptEditor, ScriptView, phon/gui) and of its outline in the inspector,
// offscreen: syntax colours, new lines and alignment of blocks as they are typed, comments, folding, the lines of the
// errors when a selection is run, and the outline (contents, caret, filter, errors, folded items kept while typing).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// Usage: QT_QPA_PLATFORM=offscreen test_script_editor [picture.png [dark]]
// With a file name, a picture of the editor and its outline is saved as well.

#include <clocale>
#include <cstdio>
#include <string>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QFile>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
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
#include <phon/gui/script_debugger.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_help.hpp>
#include <phon/gui/run_function_dialog.hpp>
#include <phon/gui/script_templates.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/variables_panel.hpp>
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

// Wait until `done` returns true, 5 s at most.
static void wait_until(const std::function<bool()> &done)
{
	QElapsedTimer t;
	t.start();
	while (!done() && t.elapsed() < 5000)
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
	static const char LETTERS[] = ".c#kinsexoTN";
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
	// Enter in a call whose parenthesis is already closed.
	check_typed("apply(function(x)|)", "\n", "apply(function(x)\n\t|\nend)");
	check_typed("function f()\n\tapply(function(x)|)\nend", "\n", "function f()\n\tapply(function(x)\n\t\t|\n\tend)\nend");
	check_typed("f(a,|)", "\n", "f(a,\n\t|)");
	check_typed("\tf(a, g(b,|))", "\n", "\tf(a, g(b,\n\t\t|))");
	check_typed("f(|)", "\n", "f(\n\t|\n)");
	check_typed("\tf(g([|]))", "\n", "\tf(g([\n\t\t|\n\t]))");
	check_typed("|", "f(g([\n", "f(g([\n\t|\n]))");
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
	check_text(problems(e), "1:from_console", "errors: unknown name, name given to query scripts");
	rt.do_string(String("var from_console = 1\nfunction function_of_console() end"));
	view->checkAgain();
	wait_ms(300);
	check_text(problems(e), "1:from_console", "errors: a script does not see the variables of the console");
	e.setText("function_of_console()\n");
	wait_ms(1300);
	check_text(problems(e), "", "errors: but it sees its functions");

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

// Brackets and quotation marks that are closed automatically.
static void test_pairs(ScriptView *view, ScriptEditor &e, Runtime &rt)
{
	auto check_typed = [&e](const char *text, const char *keys, const char *expected) {
		check_text(typed(e, QString::fromUtf8(text), QString::fromUtf8(keys)), QString::fromUtf8(expected),
		           "pairs: " + QString::fromUtf8(expected).replace('\n', QStringLiteral("~")).toStdString());
	};
	auto text = [&e]() {
		int line, index;
		e.getCursorPosition(&line, &index);
		QStringList lines = e.text().split('\n');
		lines[line].insert(index, '|');
		return lines.join('\n');
	};

	check_typed("|", "f(", "f(|)");
	check_typed("|", "x = [", "x = [|]");
	check_typed("|", "x = {", "x = {|}");
	check_typed("|", "x = \"", "x = \"|\"");
	check_typed("|", "x = '", "x = '|'");
	check_typed("|", "f([{\"a", "f([{\"a|\"}])");
	check_typed("|", "f([{\"a\"}])", "f([{\"a\"}])|");
	check_typed("é = |", "f(\"é\")", "é = f(\"é\")|");
	check_typed("f(|, 2)", "[", "f([|], 2)");
	check_typed("|", "f({ \"a\": [1,\n2]})\n", "f({ \"a\": [1,\n\t2]})\n|");
	// A closing sign that the editor did not add is written.
	check_typed("f(g(x|)", ")", "f(g(x)|)");
	check_typed("f(|)", ")", "f()|)");
	check_typed("x = \"a|\"", "\"", "x = \"a\"|\"");
	// Nothing in front of a word or of a string.
	check_typed("|x", "(", "(|x");
	check_typed("|\"a\"", "[", "[|\"a\"");
	check_typed("x = |a\"", "\"", "x = \"|a\"");
	// Strings and comments.
	check_typed("|", "x = \"l'ami (a [", "x = \"l'ami (a [|\"");
	check_typed("|", "x = 'a {\"", "x = 'a {\"|'");
	check_typed("|", "# l'ami (\"", "# l'ami (\"|");
	check_typed("#* |\n*#", "(", "#* (|\n*#");
	check_typed("|", "x = \"a\\\"b\"", "x = \"a\\\"b\"|");
	check_typed("|", "x = \"a\\{", "x = \"a\\{|\"");
	check_typed("|", "x = \"a {", "x = \"a {|}\"");
	check_typed("|", "x = \"a {f(b)} c\"", "x = \"a {f(b)} c\"|");
	check_typed("|", "x = \"{a[\"b\"]}\"", "x = \"{a[\"b\"]}\"|");
	check_typed("x = \"{a}|", "\"", "x = \"{a}\"|");
	check_typed("x = \"{|}\"", "'", "x = \"{'|'}\"");
	check_typed("x = a|", "'", "x = a'|");
	// Strings of several lines.
	check_typed("|", "x = \"\"\"", "x = \"\"\"|\"\"\"");
	check_typed("|", "x = \"\"\"a\"\"\"", "x = \"\"\"a\"\"\"|");
	check_typed("|", "x = '''a\nb'''", "x = '''a\nb'''|");
	check_typed("|", "x = \"\"", "x = \"\"|");

	// Backspace deletes an empty pair, but only one that was added.
	typed(e, "|", "f([");
	press(&e, Qt::Key_Backspace);
	check_text(text(), "f(|)", "pairs: Backspace deletes both signs");
	press(&e, Qt::Key_Backspace);
	check_text(text(), "f|", "pairs: Backspace deletes the outer pair");
	typed(e, "|", "x = \"\"\"");
	for (int i = 0; i < 3; i++)
		press(&e, Qt::Key_Backspace);
	check_text(text(), "x = |", "pairs: Backspace deletes three quotation marks");
	typed(e, "|", "f(a");
	press(&e, Qt::Key_Backspace);
	check_text(text(), "f(|)", "pairs: Backspace deletes a letter");
	typed(e, "f(|)", "");
	press(&e, Qt::Key_Backspace);
	check_text(text(), "f|)", "pairs: Backspace with a sign that was not added");

	// Undo.
	typed(e, "f|", "(");
	e.undo();
	check_text(e.text(), "f", "pairs: both signs are undone together");
	e.redo();
	check_text(e.text(), "f()", "pairs: redone together");

	// Once the caret has left the brackets, they are like any others.
	typed(e, "|", "f(a");
	QApplication::processEvents();
	e.setCursorPosition(0, 0);
	QApplication::processEvents();
	e.setCursorPosition(0, 3);
	press(&e, 0, ")");
	check_text(text(), "f(a)|)", "pairs: forgotten when the caret leaves them");

	// Selected text is replaced.
	e.setText("x = abc");
	e.setSelection(0, 4, 0, 7);
	press(&e, 0, "[");
	check_text(text(), "x = [|]", "pairs: selected text is replaced");

	// The list of names and the signatures.
	typed(e, "|", "print(get_event_t");
	check_text(listed(e.completionPopup()), "get_event_text", "pairs: names before a closing sign");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "print(get_event_text|)", "pairs: the name is completed inside");
	press(&e, 0, "(");
	check_text(text(), "print(get_event_text(|))", "pairs: one pair of parentheses after the name");
	check(call_tip(e) && call_tip(e)->text().contains("get_event_text"), "pairs: signature");
	typed(e, "|", "x = \"{get_event_t");
	check_text(listed(e.completionPopup()), "get_event_text", "pairs: names in an expression of a string");
	press(&e, Qt::Key_Escape);

	// Fields of a template.
	typed(e, "|", "for");
	press(&e, Qt::Key_Tab, "\t");
	press(&e, Qt::Key_Tab, "\t");
	check(e.selectedText() == "list", "pairs: field of a template");
	for (QChar c : QStringLiteral("f(a"))
		press(&e, 0, QString(c));
	check_text(e.text().section('\n', 0, 0), "for item in f(a) do", "pairs: closed in a field");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "for item in f(a) do\n\t|\nend", "pairs: Tab leaves the field");

	// Switched off in the menu Edit, for this view only.
	auto option = [](ScriptView *v) -> QAction * {
		for (auto *action : v->findChildren<QAction *>())
			if (action->text() == "Close brackets and quotation marks")
				return action;
		return nullptr;
	};
	auto *action = option(view);
	check(action && action->isCheckable() && action->isChecked(), "pairs: option of the view, on by default");
	if (!action)
		return;
	typed(e, "|", "f(");
	action->trigger();
	press(&e, Qt::Key_Backspace);
	check_text(text(), "f|)", "pairs: off: Backspace deletes one sign");
	check_typed("|", "f(\"", "f(\"|");
	test_typing(e);
	check(Settings::value_or(String(CLOSE_PAIRS_SETTING[0]), String(CLOSE_PAIRS_SETTING[1]), true), "pairs: the preference stays as it is");
	action->trigger();
	check_typed("|", "f(", "f(|)");

	// The preference is for new views.
	Settings::set_value(CLOSE_PAIRS_SETTING[0], CLOSE_PAIRS_SETTING[1], false);
	{
		ScriptView other(rt, Handle<Script>::make(Project::get()->scripts().get()));
		check(option(&other) && !option(&other)->isChecked() && !other.findChild<ScriptEditor *>()->pairClosingActive(), "pairs: a new view follows the preference");
	}
	check(e.pairClosingActive(), "pairs: an open view does not");
	Settings::set_value(CLOSE_PAIRS_SETTING[0], CLOSE_PAIRS_SETTING[1], true);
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

	// The fields of a class, then its method init.
	auto type_text = [&e](const QString &s) {
		for (QChar c : s)
			press(&e, 0, QString(c));
	};
	typed(e, "|", "class");
	choose("definition");
	type_text("V");
	press(&e, Qt::Key_Tab, "\t");
	type_text("a");
	press(&e, Qt::Key_Tab, "\t");
	check(e.selectedText() == "Type", "init: type of the field in the template");
	type_text("Number");
	press(&e, Qt::Key_Tab, "\t");
	check_text(text(), "class V\n\tfield a as Number|\nend", "init: class");
	press(&e, Qt::Key_Return, "\r");
	type_text("field b");
	press(&e, Qt::Key_Return, "\r");
	type_text("init");
	check(e.completionPopup()->isVisible(), "init: in the list");
	choose("from the fields");
	const QString class_v = "class V\n\tfield a as Number\n\tfield b\n\tmethod init(a as Number, b)\n\t\tthis.a = a\n\t\tthis.b = b|\n\tend\nend";
	check_text(text(), class_v, "init: inserted from the list");
	typed(e, "class V\n\tfield a\n\t|\nend\n", "method ");
	choose("from the fields");
	check_text(text(), "class V\n\tfield a\n\tmethod init(a)\n\t\tthis.a = a|\n\tend\nend\n", "init: inserted after method");
	e.setText("class V\n    field a\n    field b\nend\n");
	QApplication::processEvents();
	e.writeInit(3);
	check_text(text(), "class V\n    field a\n    field b\n\n    method init(a, b)\n        this.a = a\n        this.b = b|\n    end\nend\n", "init: command, with spaces");
	e.insertAt("    field c as List\n", 3, 0);
	check(ScriptEditor::initCommand(e.classInit(3)) == "Add missing fields to init", "init: name of the command");
	e.writeInit(3);
	check_text(text(), "class V\n    field a\n    field b\n    field c as List\n\n    method init(a, b, c as List)\n        this.a = a\n        this.b = b\n        this.c = c|\n    end\nend\n",
	           "init: field added by the command");
	e.undo();
	check(!e.text().contains("this.c") && !e.text().contains("b, c"), "init: undone at once");

	// A part of a template that is repeated.
	typed(e, "|", "class");
	{
		CompletionItem item;
		item.kind = CompletionKind::Template;
		item.insert = "class ${Name}\n\tfield ${name}\n\n\tmethod init(${name})\n\t\tthis.${name} = ${name}\n\tend\nend";
		emit e.completionPopup()->accepted(item);
		e.completionPopup()->hide();
	}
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

// A row of the page Variables: its name, its type and its value.
static QString row_text(QTreeWidgetItem *item)
{
	return item->text(0) + ' ' + item->text(1) + ' ' + item->text(2);
}

static QString rows(QTreeWidget *tree)
{
	QStringList result;
	for (int i = 0; i < tree->topLevelItemCount(); i++)
		result << row_text(tree->topLevelItem(i));
	return result.join('|');
}

static QTreeWidgetItem *row_of(QTreeWidget *tree, const QString &name)
{
	auto found = tree->findItems(name, Qt::MatchExactly, 0);
	return found.isEmpty() ? nullptr : found.first();
}

static QAction *action_of(ScriptView *view, const QString &text)
{
	for (auto *action : view->findChildren<QAction *>())
		if (action->text() == text)
			return action;
	return nullptr;
}

// Answer the next dialog: fill its fields and press the button `button`, or close it if the text is empty.
static void answer(const QStringList &values, const QString &button, QString *seen = nullptr, int tries = 40)
{
	QTimer::singleShot(100, qApp, [=]() {
		auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
		if (!dialog)
		{
			if (tries > 0)
				answer(values, button, seen, tries - 1);
			else
				check(false, "dialog expected");
			return;
		}
		if (seen)
			for (auto *label : dialog->findChildren<QLabel *>())
				*seen += label->text() + '\n';
		auto edits = dialog->findChildren<QLineEdit *>();
		for (int i = 0; i < values.size() && i < edits.size(); i++)
			edits[i]->setText(values[i]);
		for (auto *b : dialog->findChildren<QAbstractButton *>())
		{
			if (b->text().remove('&') == button)
			{
				if (!b->isEnabled() && seen)
					*seen += "(disabled)";
				b->click();
				if (dialog->isVisible())
					dialog->reject();
				return;
			}
		}
		check(false, "button expected");
		dialog->reject();
	});
}

static void test_runs(ScriptView *view, ScriptEditor &e, Runtime &rt)
{
	OutputPanel output;
	output.show();
	auto *text = output.findChild<QPlainTextEdit *>("outputText");
	auto printed = [&]() {
		QString s = text->toPlainText().trimmed();
		output.clear();
		return s;
	};
	VariablesPanel panel(rt);
	panel.resize(800, 300);
	panel.show();
	auto *tree = panel.findChild<QTreeWidget *>("variablesTree");
	panel.setScript(view);
	view->setContextProvider({});

	// A run starts afresh.
	e.setText("var a = 1\nprint(a)\n");
	view->execute();
	check_text(printed(), "1", "runs: output");
	check_text(rows(tree), "a Integer 1|Console  1 variable", "variables: after a run");
	check(!tree->topLevelItem(1)->isExpanded(), "variables: those of the console are folded");
	e.setText("print(a)\n");
	view->execute();
	check(printed().isEmpty() && e.errorLine() == 0, "runs: a variable whose declaration was removed is an error");
	e.setText("print(from_console)\n");
	view->execute();
	check(printed().isEmpty() && e.errorLine() == 0, "runs: a script does not see the variables of the console");

	e.setText(script_templates()[1].text);
	view->execute();
	check(e.problems().size() == 1 && e.problems()[0].text().contains("only exists when the script is run by a query"), "runs: script for a query");

	// The selection, a section.
	const QString sections = "var a = 1\n## First\nvar b = a + 1\nprint(b)\n## Second ##\nb += 10\nprint(b)\nthrow \"oops\"\n";
	e.setText(sections);
	view->execute();
	check_text(printed().left(5), "2\n12\n", "runs: whole script");
	e.setCursorPosition(6, 0);
	check(view->sectionAt(0) == std::make_pair(0, 0) && view->sectionAt(1) == std::make_pair(1, 3) && view->sectionAt(6) == std::make_pair(4, 8),
	      "runs: sections");
	action_of(view, "Run section")->trigger();
	check(printed().startsWith("22\n") && e.errorLine() == 7, "runs: a section continues the last run, its errors are at their lines");
	e.setSelection(2, 0, 3, 8);
	view->execute();
	check_text(printed(), "2", "runs: selection");
	action_of(view, "Run whole script")->trigger();
	check_text(printed().left(5), "2\n12\n", "runs: whole script in spite of the selection");
	e.setSelection(2, 4, 2, 5);
	view->execute();
	wait_ms(1300);
	check_text(printed() + QString::number(e.errorLine()), "-1", "runs: a selected name");
	auto *other_script = new ScriptView(rt, Handle<Script>::make(Project::get()->scripts().get()));
	auto *other = other_script->findChild<ScriptEditor *>();
	other->setText(sections);
	other->setCursorPosition(3, 0);
	other_script->runSection();
	auto problems_now = other->problems();
	check(problems_now.size() == 1 && problems_now[0].line == 2 && problems_now[0].text().contains("run the part of the script that declares it first"),
	      "runs: a section that needs an earlier one");
	delete other_script;
	e.setText("var a = 1\n");
	view->runSection();
	check(printed().isEmpty(), "runs: no section");

	// A function.
	e.setText("var factor = 3 # not a section\nfunction scale(x as Number, unit as String = \"s\", add = [1, 2])\n\treturn \"{x * factor} {unit} {len(add)}\"\nend\n\nlocal function broken(x)\n\treturn x.no_such_field\nend\n");
	view->execute();
	e.setCursorPosition(2, 3);
	QString seen;
	answer({ "2.5" }, "Run", &seen);
	view->runFunction();
	check(seen.contains("scale(x as Number, unit as String = \"s\", add = [1, 2])"), "function: its declaration in the dialog");
	check_text(printed(), "scale(2.5) = 7.5 s 2", "function: result");
	answer({ "1 + 1", "\"ms\"", "[]" }, "Run");
	view->runFunction();
	check_text(printed(), "scale(1 + 1, unit = \"ms\", add = []) = 6 ms 0", "function: options");
	seen.clear();
	answer({ "" }, "Run", &seen);
	view->runFunction();
	check(seen.endsWith("(disabled)") && printed().isEmpty(), "function: an argument is missing");
	e.setCursorPosition(6, 3);
	answer({ "{}" }, "Run");
	view->runFunction();
	check(printed().contains("no_such_field") && e.errorLine() == 6, "function: error at its line");
	e.setCursorPosition(4, 0);
	view->runFunction();
	check(printed().isEmpty(), "function: none at the caret");
	e.setText("## Section\nfunction in_section()\n\tfunction inner() return 1 end\n\treturn 5\nend\n");
	e.setCursorPosition(2, 12);
	answer({}, "Run");
	view->runFunction();
	check_text(printed(), "in_section() = 5", "function: in a section, with a function inside");
	const auto parameters = script_parameters("(a, ref b as List, c = f(1, \",)\"), d as String = \"x = y\") as Float");
	check(parameters.size() == 4 && parameters[1].name == "b" && parameters[1].type == "List" && parameters[2].default_value == "f(1, \",)\")"
	      && parameters[3].type == "String" && parameters[3].default_value == "\"x = y\"", "function: parameters");

	// In the console.
	e.setText("var kept = from_console + 1\n");
	action_of(view, "Run in console")->trigger();
	check(printed().isEmpty() && rt.do_string(String("kept")).value().as_int() == 2, "console: the variables remain there");
	auto *console = row_of(tree, "Console");
	check(console->isExpanded() && console->childCount() == 2 && row_text(console->child(1)) == "kept Integer 2", "variables: those of the console");
	e.setText("var own = 1\n");
	view->execute();
	check_text(rows(tree), "own Integer 1|Console  2 variables", "variables: those of the script again");
	rt.do_string(String("var list_of_console = [[1, 2]]"));
	panel.refresh();
	auto *nested_list = row_of(tree, "Console")->child(2);
	nested_list->setExpanded(true);
	nested_list->child(0)->setExpanded(true);
	panel.refresh();
	nested_list = row_of(tree, "Console")->child(2);
	check(nested_list->isExpanded() && nested_list->child(0)->isExpanded() && row_text(nested_list->child(0)->child(1)) == "[2] Integer 2",
	      "variables: values of the console");

	// The values.
	e.setText(QString::fromUtf8(
		"class PointOfTest\n\tfield x = 1.5\n\tfield name = \"p\"\n\tmethod to_string() return \"never\" end\nend\n"
		"local function unlisted() end\n"
		"var text = \"a\\n\\\"é\\\"\"\nvar numbers = [1, 2.5, null, true]\nvar long = []\nfor i = 1 to 250 do append(long, i) end\n"
		"var info = { \"b\": [1, [2, [3, [4]]]], \"a\": 2, 3: \"c\" }\nvar empty = []\nvar p = PointOfTest()\n"
		"var nested = [p]\nvar f = unlisted\nvar vector = Array([1, 2, 3])\nvar matrix = Array([[1, 2], [3, 4]])\nvar pattern = Regex(\"a+\")\n"
		"var found = match(pattern, \"baac\")\nvar patterns = [pattern]\nvar file = File(\"" + QDir::tempPath().toUtf8() + "/phon-variables.txt\", \"w\")\n"
		"var data = create_dataset([\"V\", \"F1\"], [[\"a\", \"i\"], [750, null]], label = \"Means\")\n"));
	view->execute();
	auto expected = [&](const char *name, const QString &value) {
		auto *row = row_of(tree, name);
		check_text(row ? row_text(row) : QString(), QString(name) + ' ' + value, (std::string("variables: ") + name).c_str());
	};
	check_text(printed(), "", "variables: the script runs");
	check(!row_of(tree, "PointOfTest") && !row_of(tree, "unlisted"), "variables: neither classes nor functions");
	expected("text", QString::fromUtf8("String \"a\\n\\\"é\\\"\""));
	expected("numbers", "List 4 items  [1, 2.5, null, true]");
	expected("empty", "List 0 items  []");
	expected("info", QString::fromUtf8("Table 3 items  {3: \"c\", \"a\": 2, \"b\": [1, [2, […]]]}"));
	expected("p", "PointOfTest (x: 1.5, name: \"p\")");
	expected("nested", QString::fromUtf8("List 1 item  [PointOfTest(…)]"));
	expected("f", "Function function");
	expected("vector", "Array 3 items  [1, 2, 3]");
	expected("matrix", QString::fromUtf8("Array 2 × 2"));
	expected("data", "Dataset Means (2 rows, 2 columns)");
	// Objects of the application, whose fields are functions.
	expected("pattern", "Regex \"a+\"");
	expected("found", "Match \"aa\"");
	expected("patterns", "List 1 item  [\"a+\"]");
	expected("file", "File <File>");
	for (const char *name : { "pattern", "found", "file" })
		check(row_of(tree, name) && row_of(tree, name)->childIndicatorPolicy() != QTreeWidgetItem::ShowIndicator, "variables: no stored fields");
	check(row_of(tree, "long") && row_of(tree, "long")->text(2).startsWith("250 items  [1, 2, 3") && row_of(tree, "long")->text(2).endsWith(QString::fromUtf8("…]")),
	      "variables: long list");
	auto children = [](QTreeWidgetItem *item) {
		QStringList result;
		for (int i = 0; i < item->childCount(); i++)
			result << row_text(item->child(i)).trimmed();
		return result.join('|');
	};
	auto open = [&](const char *name) {
		auto *row = row_of(tree, name);
		row->setExpanded(true);
		return children(row);
	};
	check_text(open("numbers"), "[1] Integer 1|[2] Float 2.5|[3] Null null|[4] Boolean true", "variables: elements of a list");
	check_text(open("p"), "x Float 1.5|name String \"p\"", "variables: fields");
	check_text(open("matrix"), "Row 1  [1, 2]|Row 2  [3, 4]", "variables: rows of an array");
	check_text(open("data"), "V Column [a, i]|F1 Column [750, null]", "variables: columns");
	open("info");
	auto *b = row_of(tree, "info")->child(2);
	b->setExpanded(true);
	check_text(children(b), QString::fromUtf8("[1] Integer 1|[2] List 2 items  [2, [3, [4]]]"), "variables: nested values");
	open("long");
	auto *list = row_of(tree, "long");
	check(list->childCount() == 101 && list->child(100)->text(0) == "150 more...", "variables: first elements of a long list");
	emit tree->itemActivated(list->child(100), 0);
	check(list->childCount() == 201 && list->child(200)->text(0) == "50 more..." && row_text(list->child(199)) == "[200] Integer 200", "variables: the following ones");
	view->execute();
	check(row_of(tree, "info")->isExpanded() && row_of(tree, "info")->child(2)->isExpanded() && !row_of(tree, "nested")->isExpanded(),
	      "variables: what was open stays open after a run");
	Document *opened = nullptr;
	QObject::connect(&panel, &VariablesPanel::documentActivated, &panel, [&opened](Document *d) { opened = d; });
	emit tree->itemActivated(row_of(tree, "data"), 0);
	check(opened && opened->label() == String("Means"), "variables: a table is opened");

	// The types of the values help the completion.
	e.setText("class WithFields\n\tfield alpha_field = 1\nend\nfunction make_unknown(x) return x end\nvar w = make_unknown(WithFields())\n\n");
	auto fields_of_w = [&]() {
		ScriptCompleter::Sources sources;
		sources.runtime = &rt;
		for (const auto &v : rt.scope_variables(view->scope()))
			sources.values.emplace_back(v.first.data(), class_of_desc(v.second.value())->name);
		const std::string code = (e.text() + "w.").toStdString();
		const TokenScan scan = scan_script(code);
		return ScriptCompleter(scan, code, sources).complete(long(code.size()), true).items;
	};
	view->execute();
	const auto fields = fields_of_w();
	check(fields.size() == 1 && fields[0].name == "alpha_field", "completion: fields of a variable after a run");
	printed();
	panel.setScript(nullptr);
	check_text(rows(tree), "from_console Integer 1|kept Integer 2|list_of_console List 1 item  [[1, 2]]", "variables: no script");

	// The variables of the console can be removed, one by one or all at once.
	auto menu_of = [&](QTreeWidgetItem *item, const QString &chosen, QMessageBox::StandardButton answer = QMessageBox::NoButton) {
		QStringList actions;
		QTimer::singleShot(30, [&]() {
			auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			check(menu != nullptr, "variables: menu");
			if (!menu)
				return;
			for (auto *action : menu->actions())
				if (!action->isSeparator())
				{
					actions << action->text() + (action->isEnabled() ? "" : " (disabled)");
					if (action->text() == chosen)
						menu->setActiveAction(action);
				}
			if (answer != QMessageBox::NoButton)
				QTimer::singleShot(50, [answer]() {
					auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
					check(box != nullptr, "variables: confirmation");
					if (box)
						box->button(answer)->click();
				});
			QKeyEvent key(QEvent::KeyPress, chosen.isEmpty() ? Qt::Key_Escape : Qt::Key_Return, Qt::NoModifier);
			QApplication::sendEvent(menu, &key);
		});
		tree->scrollToItem(item);
		emit tree->customContextMenuRequested(tree->visualItemRect(item).center());
		return actions.join('|');
	};
	int removals = 0;
	QObject::connect(&panel, &VariablesPanel::consoleVariablesRemoved, &panel, [&removals]() { removals++; });
	const QString console_menu = "Copy name|Copy value|Remove|Remove all variables...";
	check_text(menu_of(row_of(tree, "kept"), "Remove"), console_menu, "variables: menu of a variable of the console");
	check_text(rows(tree), "from_console Integer 1|list_of_console List 1 item  [[1, 2]]", "variables: removed");
	row_of(tree, "list_of_console")->setExpanded(true);
	check_text(menu_of(row_of(tree, "list_of_console")->child(0), ""), "Copy name|Copy value", "variables: an element cannot be removed");
	e.setText("var own = 1\n");
	view->execute();
	panel.setScript(view);
	check_text(menu_of(row_of(tree, "own"), ""), "Copy name|Copy value", "variables: nor can a variable of a script");
	auto *group = tree->topLevelItem(1);
	group->setExpanded(true);
	check_text(menu_of(group->child(0), "Remove"), console_menu, "variables: menu under Console");
	check_text(rows(tree), "own Integer 1|Console  1 variable", "variables: removed under Console");
	check_text(menu_of(tree->topLevelItem(1), "Remove all variables...", QMessageBox::No), "Remove all variables...", "variables: menu of Console");
	check_text(rows(tree), "own Integer 1|Console  1 variable", "variables: not removed without confirmation");
	menu_of(tree->topLevelItem(1), "Remove all variables...", QMessageBox::Yes);
	check_text(rows(tree), "own Integer 1", "variables: all removed");
	check(removals == 3, "variables: signal");
	e.setText("");
}

static void write_file(const QString &path, const QByteArray &text)
{
	QFile file(path);
	check(file.open(QIODevice::WriteOnly) && file.write(text) == text.size(), "file written");
}

// The file of the script is modified by another program.
// Run the script with the debugger, and call one of the functions at each pause. A function returns how to go on.
using Step = std::function<ScriptDebugger::Action()>;

static void debug_with(ScriptView *view, const std::vector<Step> &steps, const std::string &what)
{
	auto &debugger = ScriptDebugger::instance();
	size_t next = 0;
	QObject context;
	QObject::connect(&debugger, &ScriptDebugger::paused, &context, [&]() {
		// From the loop of the pause, as for a click.
		QTimer::singleShot(0, &context, [&]() {
			const auto action = next < steps.size() ? steps[next]() : ScriptDebugger::Action::Continue;
			next++;
			debugger.resume(action);
		});
	});
	view->debug();
	check(next == steps.size(), what + ": " + std::to_string(next) + " pauses");
	check(!debugger.isActive() && !debugger.isPaused() && !view->isRunning(), what + ": the run has ended");
}

static void test_debugger(ScriptView *view, ScriptEditor &e, Runtime &rt)
{
	using Action = ScriptDebugger::Action;
	auto &debugger = ScriptDebugger::instance();
	using Lines = std::set<int>;

	OutputPanel output;
	auto *text = output.findChild<QPlainTextEdit *>("outputText");
	auto printed = [&]() {
		QString s = text->toPlainText().trimmed();
		output.clear();
		return s;
	};
	VariablesPanel panel(rt);
	panel.resize(800, 300);
	panel.show();
	panel.setScript(view);
	auto *tree = panel.findChild<QTreeWidget *>("variablesTree");
	auto *stack = panel.findChild<QListWidget *>("callStack");
	auto stack_rows = [&]() {
		QStringList rows;
		for (int i = 0; i < stack->count(); i++)
			rows << stack->item(i)->text();
		return rows.join('|');
	};
	auto action_named = [&](const QString &name) -> QAction * {
		for (auto *action : view->findChildren<QAction *>())
			if (action->text() == name)
				return action;
		return nullptr;
	};

	const QString code = "# comment\n\nfunction twice(n)\n\tvar result = n * 2\n\treturn result\nend\n\nvar total = 0\nfor i = 1 to 3 do\n\ttotal = total + twice(i)\nend\nprint(total)\n";
	e.setText(code);
	QApplication::processEvents();

	// Places of the breakpoints.
	e.toggleBreakpoint(1);
	check(e.breakpoints() == Lines{ 4 } || e.breakpoints() == Lines{ 3 }, "breakpoints: on the next line that has a statement");
	debugger.removeAllBreakpoints();
	check(e.breakpoints().empty(), "breakpoints: all removed");
	e.toggleBreakpoint(5);
	check(e.breakpoints() == Lines{ 5 } && debugger.breakpoints(view->runKey()) == Lines{ 5 }, "breakpoints: added");
	e.insertAt("\n\n", 0, 0);
	check(e.breakpoints() == Lines{ 7 } && debugger.breakpoints(view->runKey()) == Lines{ 7 }, "breakpoints: they follow the text");
	e.undo();
	check(e.breakpoints() == Lines{ 5 }, "breakpoints: they follow it back");
	e.toggleBreakpoint(5);
	check(e.breakpoints().empty() && !debugger.hasBreakpoints(), "breakpoints: removed");
	e.toggleBreakpoint(200 > e.lines() ? e.lines() : 200);
	check(e.breakpoints().empty(), "breakpoints: none after the last statement");
	{
		// A click at the left of a line number.
		const int height = (int) e.SendScintilla(QsciScintilla::SCI_TEXTHEIGHT, 0ul);
		e.goToLine(1);
		e.SendScintilla(QsciScintilla::SCI_SETFIRSTVISIBLELINE, 0ul);
		const QPointF pos(6, height * 4.5);
		QMouseEvent click(QEvent::MouseButtonPress, pos, e.viewport()->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(e.viewport(), &click);
		check(e.breakpoints() == Lines{ 5 }, "breakpoints: a click in the gutter adds one");
		QApplication::sendEvent(e.viewport(), &click);
		check(e.breakpoints().empty(), "breakpoints: another click removes it");
	}

	// No breakpoint: the script pauses at its first statement.
	printed();
	std::vector<int> lines;
	auto here = [&](Action action) { return [&lines, &debugger, action]() { lines.push_back(debugger.frames()[debugger.frame()].line); return action; }; };
	debug_with(view, { here(Action::StepOver), here(Action::StepOver), here(Action::StepOver), here(Action::Continue) }, "debug without a breakpoint");
	check(lines.size() == 4 && lines[0] <= 8 && lines[1] > lines[0], "debug: it pauses at the first statement, then at the next ones");
	check_text(printed(), "12", "debug: the script runs to its end");
	check(e.pausedLine() == 0 && !e.isReadOnly(), "debug: the mark is removed and the script can be edited again");

	// Breakpoint in a function.
	e.toggleBreakpoint(5);
	debug_with(view, {
		[&]() {
			check(e.pausedLine() == 5 && e.isReadOnly(), "pause: the line is marked and the script is read-only");
			check_text(stack_rows(), "twice(), line 5|Script, line 10", "pause: call stack");
			check_text(rows(tree), "n Integer 1|result Integer 2|Script  1 variable", "pause: variables");
			check(tree->topLevelItem(2)->isExpanded(), "pause: the variables of the script are visible");
			check_text(debugger.describe("result", view->runKey()), "result = 2", "pause: value of a local variable");
			check_text(debugger.describe("total", view->runKey()), "total = 0", "pause: value of a variable of the script");
			check(debugger.describe("nothing", view->runKey()).isEmpty(), "pause: no value for another name");
			auto *step = action_named("Step over"), *resume = action_named("Continue"), *stop = action_named("Stop");
			check(step && step->isVisible() && step->isEnabled() && resume && resume->isVisible() && stop && !stop->isVisible(), "pause: commands in the toolbar");
			stack->setCurrentRow(1);
			check(e.pausedLine() == 10, "pause: the line of the caller is marked");
			check(rows(tree).startsWith("i Integer 1"), "pause: variables of the caller: " + rows(tree).toStdString());
			// The rest of the window does not react, and the script does not change.
			const QString before = e.text();
			press(&e, 0, "x");
			check(e.text() == before, "pause: the script cannot be changed");
			view->runScript();
			return Action::StepOut;
		},
	}, "a second run is a stop");
	check_text(printed(), "Script stopped at line 5.", "pause: running the script again stops it");

	debug_with(view, {
		[&]() { return Action::StepOut; },
		[&]() { check(debugger.frames().size() == 1 && e.pausedLine() >= 9, "step out: back in the caller, line " + std::to_string(e.pausedLine())); return Action::Continue; },
		[&]() { check_text(debugger.describe("total", view->runKey()), "total = 2", "continue: next pause at the breakpoint"); return Action::Continue; },
		[&]() {
			// Breakpoints can be changed during a pause.
			debugger.removeAllBreakpoints();
			e.toggleBreakpoint(12);
			return Action::Continue;
		},
		[&]() { check(e.pausedLine() == 12, "breakpoints: added during a pause"); return Action::StepInto; },
	}, "steps");
	check_text(printed(), "12", "steps: output");
	check(!stack->isVisible() && rows(tree).contains("total Integer 12"), "end: the variables of the script");

	// Keys, wherever the focus is; Escape stops the script.
	debugger.removeAllBreakpoints();
	{
		QObject context;
		int pauses = 0;
		std::vector<int> at;
		QObject::connect(&debugger, &ScriptDebugger::paused, &context, [&]() {
			at.push_back(debugger.frames()[debugger.frame()].line);
			const int n = pauses++;
			QTimer::singleShot(0, &context, [&, n]() {
				QWidget other; // of the window, but not one that the debugger allows
				if (n < 2)
					press(n == 0 ? static_cast<QWidget *>(tree) : &other, Qt::Key_F10);
				else
					press(&e, Qt::Key_Escape);
			});
		});
		view->debug();
		check(at.size() == 3 && at[2] > at[1] && at[1] > at[0], "keys: F10 goes to the next line");
		check(!view->isRunning(), "keys: Escape stops the script");
		check_text(printed(), "Script stopped at line 10.", "keys: where it stopped");
	}

	// Errors.
	e.setText("function f(x)\n\tvar y = x\n\treturn y.missing\nend\nvar a = 1\nf(a)\n");
	QApplication::processEvents();
	e.toggleBreakpoint(6);
	debug_with(view, {
		[&]() { return Action::Continue; },
		[&]() {
			check(debugger.reason() == ScriptDebugger::Reason::Error && !debugger.message().isEmpty(), "errors: pause, " + debugger.message().toStdString());
			check(e.pausedLine() == 3, "errors: at the line");
			check_text(debugger.describe("y", view->runKey()), "y = 1", "errors: the variables are still there");
			check(!action_named("Step over")->isEnabled(), "errors: no steps after an error");
			return Action::Continue;
		},
	}, "errors");
	check(e.errorLine() == 2, "errors: the line is marked after the run");
	debugger.setPauseOnErrors(false);
	debug_with(view, { [&]() { return Action::Continue; } }, "errors without a pause");
	debugger.setPauseOnErrors(true);
	e.clearRunError();
	debugger.removeAllBreakpoints();

	// Debug statements are only executed in debug mode.
	e.setText("var n = 1\ndebug n = 2\ndebug\n\tprint(\"debugging\")\nend\nprint(n)\n");
	QApplication::processEvents();
	printed();
	view->runScript();
	check_text(printed(), "1", "debug statements: ignored by a run");
	e.toggleBreakpoint(4);
	debug_with(view, { [&]() { check(e.pausedLine() == 4, "debug statements: a breakpoint inside"); return Action::Continue; } }, "debug statements");
	check_text(printed(), "debugging\n2", "debug statements: executed when the script is debugged");
	check(!rt.debug(), "debug statements: the mode ends with the run");
	view->runScript();
	check_text(printed(), "1", "debug statements: ignored again");
	debugger.removeAllBreakpoints();

	// A script with an error keeps its breakpoints where they are.
	e.setText("var a = 1\n\nvar b = = 2\n");
	QApplication::processEvents();
	e.toggleBreakpoint(2);
	check(e.breakpoints() == Lines{ 2 }, "breakpoints: in a script that has an error");
	e.setText("var a = 1\n\nvar b = 2\nprint(b)\n");
	debugger.removeAllBreakpoints();
	e.toggleBreakpoint(3);
	debug_with(view, { [&]() { check(e.pausedLine() == 3, "breakpoints: adjusted"); return Action::Continue; } }, "adjusted");
	debugger.removeAllBreakpoints();

	// Another script, imported by this one.
	QTemporaryDir folder;
	auto write = [&](const QString &name, const QByteArray &content) {
		QFile file(folder.filePath(name));
		(void) file.open(QIODevice::WriteOnly);
		file.write(content);
		return file.fileName();
	};
	const QString module = write("helper.phon", "var factor = 10\nfunction scale(v)\n\tvar w = v * factor\n\treturn w\nend\n");
	const QString main_file = write("main.phon", "import helper\nvar r = scale(4)\nprint(r)\n");
	QWidget window;
	auto *layout = new QHBoxLayout(&window);
	auto open = [&](const QString &path) {
		auto script = Handle<Script>::make(Project::get()->scripts().get(), String(path.toUtf8().constData()));
		script->open();
		auto *v = new ScriptView(rt, script, &window);
		layout->addWidget(v);
		return v;
	};
	auto *main_view = open(main_file), *module_view = open(module);
	window.show();
	QApplication::processEvents();
	auto &main_editor = *main_view->findChild<ScriptEditor *>(), &module_editor = *module_view->findChild<ScriptEditor *>();
	module_editor.toggleBreakpoint(4);
	printed();
	debug_with(main_view, {
		[&]() {
			check(module_editor.pausedLine() == 4 && main_editor.pausedLine() == 0, "module: pause in an imported script");
			check(module_editor.isReadOnly() && main_editor.isReadOnly(), "module: both are read-only");
			check_text(stack_rows(), "scale(), line 4 (helper.phon)|Script, line 2", "module: call stack");
			check(rows(tree).startsWith("v Integer 4|w Integer 40|Script") && tree->topLevelItem(2)->child(0)->text(0) == "factor" && tree->topLevelItem(2)->child(0)->text(2) == "10", "module: variables: " + rows(tree).toStdString());
			check_text(debugger.describe("w", module_view->runKey()), "w = 40", "module: value");
			check(debugger.describe("w", main_view->runKey()).isEmpty(), "module: no value in the other script");
			stack->setCurrentRow(1);
			check(module_editor.pausedLine() == 0 && main_editor.pausedLine() == 2, "module: line of the caller");
			return Action::Continue;
		},
	}, "module");
	check_text(printed(), "40", "module: output");

	// The breakpoints stay when the script is closed.
	delete module_view;
	module_view = open(module);
	check(module_view->findChild<ScriptEditor *>()->breakpoints() == Lines{ 4 }, "breakpoints: kept when the script is closed and opened again");
	debugger.removeAllBreakpoints();

	// The button that pauses a script that is running, and a script that ends without a pause.
	e.setText("var n = 0\nwhile n < 100000000 do\n\tn = n + 1\nend\n");
	QApplication::processEvents();
	e.toggleBreakpoint(1);
	QTimer pause_timer;
	pause_timer.setInterval(100);
	QObject::connect(&pause_timer, &QTimer::timeout, [&]() {
		auto *button = action_named("Pause");
		if (button && !debugger.isPaused())
			button->trigger();
	});
	debug_with(view, {
		[&]() { pause_timer.start(); return Action::Continue; },
		[&]() {
			pause_timer.stop();
			check(debugger.reason() == ScriptDebugger::Reason::Request && (e.pausedLine() == 2 || e.pausedLine() == 3), "Pause: the script pauses while it runs");
			debugger.stop();
			return Action::Continue;
		},
	}, "Pause");
	debugger.removeAllBreakpoints();
	e.setText("var n = 0\nif n > 1 then\n\tprint(n)\nend\n");
	QApplication::processEvents();
	e.toggleBreakpoint(3);
	printed();
	debug_with(view, {}, "no pause");
	check(printed().contains("without reaching a breakpoint"), "no pause: a message in the Output");
	debugger.removeAllBreakpoints();
}

static QString str_of(const String &s)
{
	return QString::fromUtf8(s.data(), (int) s.size());
}

static void test_external_changes(Runtime &rt)
{
	// Long enough for a change to be noticed, to check that nothing happens: on macOS, Qt reports the changes every 500 ms,
	// and the view then waits for 200 ms.
	const int noticed = 1000;
	QTemporaryDir dir;
	const QString path = dir.filePath("external.phon");
	write_file(path, "var a = 1\nvar b = 2\nvar c = 3\n");
	auto script = Handle<Script>::make(Project::get()->scripts().get(), String(path.toUtf8().constData()));
	ScriptView view(rt, script);
	view.resize(700, 400);
	view.show();
	auto &e = *view.editor();
	wait_ms(400);
	e.setCursorPosition(2, 4);
	write_file(path, "var a = 1\nvar inserted = 0\nvar b = 2\nvar c = 3\n");
	wait_until([&]() { return view.text().contains("inserted"); });
	int line, index;
	e.getCursorPosition(&line, &index);
	check(view.text().contains("inserted") && !view.isModified() && line == 3 && index == 4, "external: new version loaded, the caret stays on its line");
	e.undo();
	check(!view.text().contains("inserted") && view.isModified(), "external: undo");
	e.redo();
	view.save();
	wait_ms(noticed);
	check(!view.isModified(), "external: its own file is not a change");

	// The file is replaced, as many editors do.
	write_file(path + ".new", QByteArray("var é = 1\n"));
	QFile::remove(path);
	QFile::rename(path + ".new", path);
	wait_until([&]() { return view.text() == QString::fromUtf8("var é = 1\n"); });
	check_text(view.text(), QString::fromUtf8("var é = 1\n"), "external: file replaced");
	write_file(path, QByteArray("var è = 1\n"));
	wait_until([&]() { return view.text() == QString::fromUtf8("var è = 1\n"); });
	check_text(view.text(), QString::fromUtf8("var è = 1\n"), "external: it is still watched, characters are not cut");

	// With changes that are not saved.
	e.append("# mine\n");
	QString seen;
	answer({}, "Keep my changes", &seen);
	write_file(path, "var theirs = 1\n");
	wait_until([&]() { return !seen.isEmpty() && !QApplication::activeModalWidget(); });
	if (!seen.contains("external"))
		std::printf("%s\n", qPrintable(seen));
	check(seen.contains("\"external") && view.text().contains("# mine") && view.isModified(), "external: changes kept");
	view.hide();
	view.show();
	wait_ms(noticed);
	check(!QApplication::activeModalWidget() && view.text().contains("# mine"), "external: the question is only asked once");
	answer({}, "Load");
	write_file(path, "var theirs = 2\n");
	wait_until([&]() { return view.text() == "var theirs = 2\n" && !view.isModified(); });
	check(view.text() == "var theirs = 2\n" && !view.isModified(), "external: new version loaded");
	view.hide();
	e.append("# mine again\n");
	write_file(path, "var theirs = 3\n");
	wait_ms(noticed);
	check(view.text().contains("# mine again"), "external: nothing is asked while the script is not visible");
	answer({}, "Load");
	view.show();
	wait_until([&]() { return view.text() == "var theirs = 3\n"; });
	check_text(view.text(), "var theirs = 3\n", "external: but when it is shown");
	QFile::remove(path);
	wait_ms(noticed);
	check_text(view.text(), "var theirs = 3\n", "external: file removed");
}

static void test_metadata(Runtime &rt)
{
	using Lines = std::set<int>;
	QTemporaryDir dir;
	const QString path = dir.filePath("metadata.phon");
	auto on_disk = [&]() { QFile f(path); (void) f.open(QIODevice::ReadOnly); return QString::fromUtf8(f.readAll()); };
	write_file(path, "var a = 1\nprint(a)\n");
	auto script = Handle<Script>::make(Project::get()->scripts().get(), String(path.toUtf8().constData()));
	script->set_description(String("Before"));
	ScriptView view(rt, script);
	view.show();
	auto &e = *view.editor();
	check_text(view.text(), "# ---\n# description: Before\n# ---\n\nvar a = 1\nprint(a)\n", "metadata: changes made before the script is opened are shown");
	check(view.isModified(), "metadata: they are not saved yet");
	view.save();
	check(!view.isModified() && on_disk() == view.text(), "metadata: saved");

	// In the inspector, while the text has changes of its own.
	e.setCursorPosition(5, 3); // from 0
	e.toggleBreakpoint(6); // from 1
	e.append("print(2)\n");
	script->add_property(Property(String("Style"), String("formal")));
	view.refreshMetadata();
	int line, index;
	e.getCursorPosition(&line, &index);
	check_text(view.text(), "# ---\n# description: Before\n# Style: formal\n# ---\n\nvar a = 1\nprint(a)\nprint(2)\n", "metadata: a property is added to the text");
	check(line == 6 && index == 3 && e.breakpoints() == Lines{ 7 }, "metadata: the caret and the breakpoints follow");
	e.undo();
	check(!view.text().contains("Style"), "metadata: undo");
	view.save();
	check(!script->has_category("Style") && !view.text().contains("Style"), "metadata: the text wins when it is saved");

	// Only the metadata changes: the script can be saved.
	script->set_description(String("After"));
	view.refreshMetadata();
	check(view.isModified() && view.text().contains("# description: After"), "metadata: a new description");
	QAction *save = nullptr;
	for (auto *action : view.findChildren<QAction *>())
	{
		if (action->text().contains("Save"))
			save = action;
	}
	check(!save || save->isEnabled(), "metadata: the save button is enabled");
	view.discardChanges();
	check(str_of(script->description()) == "Before" && !script->modified(), "metadata: discarded");

	// By another program.
	write_file(path, "# ---\n# Style: theirs\n# ---\n");
	wait_until([&]() { return view.text().contains("theirs"); });
	check(str_of(script->get_property_value("Style")) == "theirs" && script->description().empty() && !view.isModified(), "metadata: read again when the file changes");
}

static void test_templates(Runtime &rt)
{
	// Functions of the main window.
	rt.add_function("view", [](Document &) { });
	rt.add_function("get_current_annotation", []() { return Variant(); });
	rt.add_function("info", [](const String &) { });
	rt.add_function("alert", [](const String &) { });
	for (const auto &t : script_templates())
	{
		const auto text = t.text.toUtf8();
		const std::vector<ModuleRef> none;
		auto errors = rt.check(String(text.constData(), text.size()), String(), &none, { String("concordance") });
		check(errors.empty() && !t.text.isEmpty(), qPrintable("template: " + t.title));
		for (const auto &error : errors)
			std::printf("line %d: %s\n", (int) error.line, error.message.c_str());
	}
	ScriptScope scope;
	const auto text = script_templates()[0].text.toUtf8();
	try
	{
		rt.run_scoped(scope, String(text.constData(), text.size()), String());
	}
	catch (std::exception &e)
	{
		check(false, e.what());
	}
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
	check_text(styles(editor, "x = -inf + nan"), "i.o.oNNN.o.NNN", "colours: nan and inf");
	check_text(styles(editor, "t.nan"), "ioiii", "colours: field called nan");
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
	test_pairs(view, editor, rt);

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
	test_runs(view, editor, rt);
	test_debugger(view, editor, rt);
	test_external_changes(rt);
	test_metadata(rt);
	test_templates(rt);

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
	editor.insertAt("# Adds <two> numbers.\n#\n# - exact, always\n#\n# - a: the `first` one\nfunction zz_add(a, b)\nend\n", 0, 0);
	editor.setCursorPosition(5, 12);
	wait_ms(300);
	check(card->toPlainText() == QString::fromUtf8("Function\nzz_add(a, b)\nAdds <two> numbers.\n\u2022 exact, always\nParameters\na  the first one"),
	      "help card: comment of a function of the script");
	if (qEnvironmentVariableIsSet("PHON_TEST_IMAGES"))
		panel->grab().save(qEnvironmentVariable("PHON_TEST_IMAGES") + "/help_card.png");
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
