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
 * Purpose: research notes in Markdown, through the note editor (headless):                                            *
 *  1. Markdown that the editor supports is saved back unchanged;                                                      *
 *  2. notes written by Phonometrica 0.9 (Qt HTML) are saved as the expected Markdown;                                 *
 *  3. Markdown that the editor cannot keep is reported (the view opens such a note read-only);                        *
 *  4. editing: lists, headings and code blocks made with the editor's commands and keys are saved as Markdown;        *
 *  5. display: tables and images are shown as such in a read-only note and in a page of a plugin, whose links work.    *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <functional>
#include <cstdio>
#include <string>
#include <QApplication>
#include <QFile>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QAction>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QAbstractTextDocumentLayout>
#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextList>
#include <QTextTable>
#include <QTimer>
#include <phon/application/note.hpp>
#include <phon/gui/note_view.hpp>
#include <phon/gui/page_view.hpp>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/note_editor.hpp>
#include <phon/gui/note_markdown.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-90s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition)
		++g_failures;
}

static std::string show(const QString &s)
{
	return s.toStdString();
}

static void expect(const std::string &what, const QString &got, const QString &expected)
{
	check(got == expected, what);
	if (got != expected)
		std::printf("    expected:\n%s\n    got:\n%s\n", show(expected).c_str(), show(got).c_str());
}

// Load a note in the editor and save it again.
static QString through_editor(NoteEditor &editor, const QString &text)
{
	editor.load(text);
	return editor.saveMarkdown();
}


// ── 1. Markdown saved back unchanged ───────────────────────────────────────────────────────────────────────────────

static void test_supported(NoteEditor &editor)
{
	std::printf("\n== Markdown that the editor supports\n");
	const char *corpus[] = {
		"# Heading 1\n\n## Heading 2\n\n### Heading 3\n\n#### Heading 4\n\n##### Heading 5\n\n###### Heading 6\n",
		"Text with **bold**, *italic*, ~~strike~~, `code` and a [link](https://example.org \"Title\").\n",
		"A [link to a file](<my notes/a b.md>) and <https://example.org>.\n",
		"- a\n- b\n  - nested\n    1. deep\n- c\n",
		"1. one\n2. two\n\n- other\n",
		"3. three\n4. four\n",
		"- [ ] to do\n- [x] done\n  - [ ] nested\n",
		"- [ ] &#32;\n- [x] x\n",
		"- a\n-\n- b\n",
		"```phon\nx = 1\n\nprint(x)\n```\n",
		"> A quote with\\\n> a break\n>\n> - item\n\n___\n\nafter\n",
		"Line one\\\nline two\n",
		"2\\*3 = 6, snake_case, \\_x\\_, a\\~e, the [ʁ] of Paris, \\<b>, \\&amp; and AT&T\n",
		"\\# not a heading\n\n1\\. not a list\n\n\\- not a list\n\n&#32; indented\n",
		"***both*** and **bold *both* bold**\n",
		"[**bold link**](u) and [*emphasis in a link*](u)\n",
		"# Heading with `code` and *emphasis*\n",
	};
	int n = 0;
	for (const char *text : corpus)
	{
		QString input = QString::fromUtf8(text);
		expect("supported " + std::to_string(++n) + " is saved unchanged", through_editor(editor, input), input);
		check(editor.unsupportedFeatures().isEmpty(), "supported " + std::to_string(n) + " is editable");
	}

	expect("soft breaks become spaces", through_editor(editor, "one\ntwo\n"), "one two\n");
	expect("loose lists become tight", through_editor(editor, "- a\n\n- b\n"), "- a\n- b\n");
	expect("bold around a link goes inside it", through_editor(editor, "**[bold link](u)**\n"), "[**bold link**](u)\n");
	expect("setext headings, * bullets", through_editor(editor, "Title\n=====\n\n* a\n"), "# Title\n\n- a\n");
	expect("an empty note", through_editor(editor, ""), "");
}


// ── 2. Notes written by Phonometrica 0.9 ───────────────────────────────────────────────────────────────────────────

// The HTML of a note as Phonometrica 0.9 saved it: QTextDocument::toHtml() of the editor's document.
static QString legacy_note()
{
	QTextDocument doc;
	QTextCursor c(&doc);
	auto run = [&c](const QString &text, auto setup) {
		QTextCharFormat fmt;
		setup(fmt);
		c.insertText(text, fmt);
	};
	auto plain = [](QTextCharFormat &) {};

	QTextBlockFormat h;
	h.setHeadingLevel(1);
	c.setBlockFormat(h);
	run("Outliers in /a/", [](QTextCharFormat &f) { f.setFontWeight(QFont::DemiBold); f.setProperty(QTextFormat::FontSizeAdjustment, 3); });

	c.insertBlock(QTextBlockFormat(), QTextCharFormat());
	run("Plain, ", plain);
	run("bold", [](QTextCharFormat &f) { f.setFontWeight(QFont::DemiBold); });
	run(", ", plain);
	run("italic", [](QTextCharFormat &f) { f.setFontItalic(true); });
	run(", ", plain);
	run("underlined", [](QTextCharFormat &f) { f.setFontUnderline(true); });
	run(", ", plain);
	run("struck", [](QTextCharFormat &f) { f.setFontStrikeOut(true); });
	run(", ", plain);
	run("code_name", [](QTextCharFormat &f) { f.setFontFamilies({ QStringLiteral("JetBrains Mono NL") }); f.setFontFixedPitch(true); });
	run(" and a ", plain);
	run("link", [](QTextCharFormat &f) {
		f.setAnchor(true);
		f.setAnchorHref(QStringLiteral("https://example.org/a_b"));
		f.setForeground(QColor(200, 120, 0));
		f.setFontUnderline(true);
	});
	run(QStringLiteral(". [ʁ] 2*3") + QChar::LineSeparator + QStringLiteral("next line"), plain);

	QTextBlockFormat h2;
	h2.setHeadingLevel(2);
	c.insertBlock(h2, QTextCharFormat());
	run("Lists", [](QTextCharFormat &f) { f.setFontWeight(QFont::DemiBold); });

	QTextListFormat bullets;
	bullets.setStyle(QTextListFormat::ListDisc);
	bullets.setIndent(1);
	c.insertBlock(QTextBlockFormat(), QTextCharFormat());
	c.createList(bullets);
	run("first", plain);
	c.insertBlock();
	run("second", plain);
	QTextListFormat nested;
	nested.setStyle(QTextListFormat::ListCircle);
	nested.setIndent(2);
	c.insertBlock();
	c.createList(nested);
	run("nested", plain);

	QTextListFormat numbers;
	numbers.setStyle(QTextListFormat::ListDecimal);
	numbers.setIndent(1);
	c.insertBlock(QTextBlockFormat(), QTextCharFormat());
	c.createList(numbers);
	run("one", plain);
	c.insertBlock();
	run("two", plain);

	QTextListFormat checks;
	checks.setStyle(QTextListFormat::ListDisc);
	checks.setIndent(1);
	QTextBlockFormat checked;
	checked.setMarker(QTextBlockFormat::MarkerType::Checked);
	c.insertBlock(checked, QTextCharFormat());
	c.createList(checks);
	run("done", plain);
	c.insertBlock(); // stays in the list
	QTextBlockFormat unchecked = c.blockFormat();
	unchecked.setMarker(QTextBlockFormat::MarkerType::Unchecked);
	c.setBlockFormat(unchecked);
	run("to do", plain);

	c.insertBlock(QTextBlockFormat(), QTextCharFormat());
	if (auto *list = c.currentList())
		list->remove(c.block());
	run("The end.", plain);

	return doc.toHtml();
}

static void test_legacy(NoteEditor &editor)
{
	std::printf("\n== Notes written by Phonometrica 0.9\n");
	QString html = legacy_note();
	check(note_markdown::isLegacyHtml(html), "0.9 HTML is recognised");
	check(!note_markdown::isLegacyHtml(QStringLiteral("# Title\n\n<b>bold</b>\n")), "Markdown is not");

	expect("a 0.9 note is saved as Markdown", through_editor(editor, html),
	       "# Outliers in /a/\n"
	       "\n"
	       "Plain, **bold**, *italic*, underlined, ~~struck~~, `code_name` and a [link](https://example.org/a_b). [ʁ] "
	       "2\\*3\\\n"
	       "next line\n"
	       "\n"
	       "## Lists\n"
	       "\n"
	       "- first\n"
	       "- second\n"
	       "  - nested\n"
	       "\n"
	       "1. one\n"
	       "2. two\n"
	       "\n"
	       "- [x] done\n"
	       "- [ ] to do\n"
	       "\n"
	       "The end.\n");

	// The simplest note 0.9 could write (one paragraph).
	QString minimal = QStringLiteral(
		"<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.0//EN\" \"http://www.w3.org/TR/REC-html40/strict.dtd\">\n"
		"<html><head><meta name=\"qrichtext\" content=\"1\" /><meta charset=\"utf-8\" /><style type=\"text/css\">\n"
		"p, li { white-space: pre-wrap; }\n"
		"hr { height: 1px; border-width: 0; }\n"
		"li.unchecked::marker { content: \"\\2610\"; }\n"
		"li.checked::marker { content: \"\\2612\"; }\n"
		"</style></head><body style=\" font-weight:400; font-style:normal;\">\n"
		"<p style=\" margin-top:0px; margin-bottom:0px; margin-left:0px; margin-right:0px; -qt-block-indent:0; "
		"text-indent:0px;\">A short note.</p></body></html>");
	expect("the simplest 0.9 note", through_editor(editor, minimal), "A short note.\n");
}


// ── 3. Markdown that the editor cannot keep ────────────────────────────────────────────────────────────────────────

static void test_unsupported(NoteEditor &editor)
{
	std::printf("\n== Markdown that the editor cannot keep\n");
	auto features = [&editor](const char *text) {
		editor.load(QString::fromUtf8(text));
		return editor.unsupportedFeatures().join(QStringLiteral(", ")).toStdString();
	};
	check(features("| a | b |\n| - | - |\n| 1 | 2 |\n") == "tables", "a table");
	check(features("An ![image](a.png).\n") == "images", "an image");
	check(features("<div>\nx\n</div>\n") == "HTML", "an HTML block");
	check(features("Some <u>HTML</u>.\n") == "HTML", "inline HTML");
	check(features("- a\n\n  b\n") == "list items with several paragraphs or other blocks", "an item with two paragraphs");
	check(features("- a\n\n  ```\n  x\n  ```\n") == "list items with several paragraphs or other blocks", "code in an item");
	check(features("| a |\n| - |\n\n![i](x)\n") == "tables, images", "several");
	check(features("- a\n  - b\n").empty(), "a nested list is fine");
}


// ── 4. Editing ─────────────────────────────────────────────────────────────────────────────────────────────────────

static void press(NoteEditor &editor, int key, const QString &text = QString())
{
	QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
	QApplication::sendEvent(&editor, &press);
	QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, text);
	QApplication::sendEvent(&editor, &release);
}

static void type(NoteEditor &editor, const QString &text)
{
	for (QChar c : text)
		press(editor, 0, QString(c));
}

static void test_editing(NoteEditor &editor)
{
	std::printf("\n== Editing\n");

	editor.load(QStringLiteral("a\n\nb\n"));
	editor.selectAll();
	editor.toggleList(NoteEditor::ListKind::Checklist);
	expect("a checklist made with the toolbar", editor.saveMarkdown(), "- [ ] a\n- [ ] b\n");

	editor.load(QStringLiteral("a\n"));
	editor.setHeading(2);
	expect("a heading made with the toolbar", editor.saveMarkdown(), "## a\n");

	editor.load(QStringLiteral("```\nx\n```\n"));
	editor.moveCursor(QTextCursor::End);
	press(editor, Qt::Key_Return, QStringLiteral("\r"));
	type(editor, QStringLiteral("y"));
	press(editor, Qt::Key_Return, QStringLiteral("\r"));
	press(editor, Qt::Key_Return, QStringLiteral("\r"));
	type(editor, QStringLiteral("after"));
	expect("Enter in a code block adds a line; on an empty line it ends the block", editor.saveMarkdown(),
	       "```\nx\ny\n```\n\nafter\n");

	editor.load(QStringLiteral("- [x] done\n"));
	editor.moveCursor(QTextCursor::End);
	press(editor, Qt::Key_Return, QStringLiteral("\r"));
	type(editor, QStringLiteral("new"));
	expect("a new checklist item is not ticked", editor.saveMarkdown(), "- [x] done\n- [ ] new\n");

	editor.load(QStringLiteral("text\n"));
	editor.selectAll();
	QTextCharFormat fmt;
	fmt.setFontUnderline(true);
	editor.mergeCurrentCharFormat(fmt);
	expect("underline (pasted, say) is not saved", editor.saveMarkdown(), "text\n");

	editor.load(QStringLiteral("x\n"));
	editor.moveCursor(QTextCursor::End);
	type(editor, QStringLiteral(" *not emphasis* and [ʁ]"));
	expect("typed syntax characters are escaped", editor.saveMarkdown(), "x \\*not emphasis\\* and [ʁ]\n");
}


// ── 5. Display ─────────────────────────────────────────────────────────────────────────────────────────────────────

static void write_file(const QString &path, const QString &text)
{
	QFile file(path);
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		file.write(text.toUtf8());
}

static QList<QTextTable *> tables(const QTextDocument *doc)
{
	QList<QTextTable *> result;
	for (auto *frame : doc->rootFrame()->childFrames())
		if (auto *table = qobject_cast<QTextTable *>(frame)) result << table;
	return result;
}

static QString cell(QTextTable *table, int row, int column)
{
	auto c = table->cellAt(row, column);
	QTextCursor cursor = c.firstCursorPosition();
	cursor.setPosition(c.lastPosition(), QTextCursor::KeepAnchor);
	return cursor.selectedText();
}

// The sizes at which the images of a document are laid out.
static QList<QSizeF> images(const QTextDocument *doc)
{
	QList<QSizeF> result;
	doc->documentLayout()->documentSize();
	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next())
		for (auto it = block.begin(); !it.atEnd(); ++it)
			if (it.fragment().charFormat().objectType() == note_markdown::ImageObject)
			{
				auto *handler = doc->documentLayout()->handlerForObject(note_markdown::ImageObject);
				result << handler->intrinsicSize(const_cast<QTextDocument *>(doc), it.fragment().position(), it.fragment().charFormat());
			}
	return result;
}

static bool wait_for(const std::function<bool()> &done)
{
	QElapsedTimer timer;
	timer.start();
	while (!done() && timer.elapsed() < 5000)
		QApplication::processEvents(QEventLoop::AllEvents, 20);
	return done();
}

static void click_link(NoteEditor *editor, const QString &href)
{
	for (QTextBlock block = editor->document()->begin(); block.isValid(); block = block.next())
		for (auto it = block.begin(); !it.atEnd(); ++it)
		{
			if (it.fragment().charFormat().anchorHref() != href)
				continue;
			QTextCursor cursor(editor->document());
			cursor.setPosition(it.fragment().position() + 1);
			editor->setTextCursor(cursor);
			editor->ensureCursorVisible();
			QPointF pos = editor->cursorRect(cursor).center();
			for (auto type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
			{
				QMouseEvent e(type, pos, editor->viewport()->mapToGlobal(pos), Qt::LeftButton,
				              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(editor->viewport(), &e);
			}
			return;
		}
	check(false, "link " + href.toStdString() + " found");
}

static const char *PAGE =
	"# Help page\n\n<!-- a comment -->\n\nSee the [other page](other.md#second-part), [below](#a-table) or <https://example.org>.\n\n"
	"## A table\n\n| Code | Meaning | N |\n| :-- | :-: | --: |\n| `0` | **Absent** | 1 |\n| `1` | two<br>lines | 22 |\n| short |\n\n"
	"Text after the table, with a small ![icon](small.png) image.\n\n"
	"![A wide figure](img/wide%20one.png \"Title\")\n\n- item ![wide](img/wide%20one.png)\n\n"
	"| a |\n| - |\n| ![wide](img/wide%20one.png) |\n\n"
	"![Missing](none.png) and ![Remote](https://example.org/a.png)\n\n> quote\n\nEnd.\n";

static void test_display(NoteEditor &editor)
{
	std::printf("\n== Display\n");
	QTemporaryDir dir;
	QDir folder(dir.path());
	folder.mkpath(QStringLiteral("img"));
	QImage small(20, 10, QImage::Format_RGB32), wide(1600, 400, QImage::Format_RGB32);
	small.fill(Qt::red);
	for (int y = 0; y < wide.height(); y++)
		for (int x = 0; x < wide.width(); x++)
			wide.setPixel(x, y, ((x / 40 + y / 40) % 2) ? qRgb(40, 90, 160) : qRgb(220, 230, 245));
	small.save(folder.filePath(QStringLiteral("small.png")));
	wide.save(folder.filePath(QStringLiteral("img/wide one.png")));

	// The editor (900 px wide: the column has its full width).
	editor.show();
	editor.setReadOnly(true);
	editor.display(QString::fromUtf8(PAGE), dir.path());
	QApplication::processEvents();
	auto found = tables(editor.document());
	check(found.size() == 2, "two tables");
	if (found.size() != 2)
		return;
	auto *table = found[0];
	check(table->rows() == 4 && table->columns() == 3, "4 rows and 3 columns");
	check(cell(table, 0, 1) == QLatin1String("Meaning") && cell(table, 1, 0) == QLatin1String("0"), "the text of the cells");
	check(cell(table, 2, 1) == QStringLiteral("two") + QChar(QChar::LineSeparator) + QStringLiteral("lines"), "<br> breaks a line in a cell");
	check(cell(table, 3, 0) == QLatin1String("short") && cell(table, 3, 2).isEmpty(), "a row with missing cells");
	check(table->cellAt(0, 0).firstCursorPosition().block().begin().fragment().charFormat().fontWeight() > QFont::Medium, "the header is bold");
	check(table->cellAt(1, 2).firstCursorPosition().blockFormat().alignment() & Qt::AlignRight, "a column aligned to the right");
	check(table->cellAt(1, 1).firstCursorPosition().blockFormat().alignment() & Qt::AlignHCenter, "a centred column");
	QString text = editor.toPlainText();
	check(!text.contains(QLatin1String("comment")), "comments are left out");
	check(text.contains(QLatin1String("\nText after the table")), "the text after a table");
	check(text.contains(QLatin1String("[Missing] and [Remote]")), "an image that is missing or on the web is described");
	check(editor.unsupportedFeatures().join(QLatin1String(", ")) == QLatin1String("HTML, tables, images"), "the page cannot be edited as a note");

	auto sizes = images(editor.document());
	check(sizes.size() == 4, "four images (" + std::to_string(sizes.size()) + ")");
	if (sizes.size() == 4)
	{
		check(sizes[0] == QSizeF(20, 10), "a small image keeps its size");
		// The scroll bar may take some of the column.
		check(sizes[1].width() > NoteEditor::TextWidth - 25 && sizes[1].width() <= NoteEditor::TextWidth &&
		      std::abs(sizes[1].height() - sizes[1].width() / 4) < 0.01, "a wide image fits the column");
		check(sizes[2].width() < sizes[1].width() && sizes[3].width() < sizes[1].width(), "also in a list and in a table");
	}
	check(editor.horizontalScrollBar()->maximum() == 0, "nothing is wider than the column");
	if (qEnvironmentVariableIsSet("PHON_TEST_PICTURES"))
		editor.grab().save(qEnvironmentVariable("PHON_TEST_PICTURES") + QStringLiteral("/display.png"));
	editor.resize(500, 700);
	QApplication::processEvents();
	check(editor.horizontalScrollBar()->maximum() == 0, "nor in a narrow window");
	editor.resize(900, 700);
	editor.setReadOnly(false);
	editor.load(QStringLiteral("a\n"));
	expect("the editor still edits after a page was displayed", editor.saveMarkdown(), QStringLiteral("a\n"));

	// A page.
	QString page = folder.filePath(QStringLiteral("help.md")), other = folder.filePath(QStringLiteral("other.md"));
	write_file(page, QStringLiteral("---\nkey: value\n---\n") + QString::fromUtf8(PAGE));
	write_file(other, QStringLiteral("Intro.\n\n# Other\n\n") + QStringLiteral("Long.\n\n").repeated(80) +
	                  QStringLiteral("## Second part\n\nx\n\n## Second part\n\n[Back](help.md)\n\n") + QStringLiteral("Long.\n\n").repeated(80));
	PageView view(page, true);
	view.resize(900, 700);
	view.show();
	QApplication::processEvents();
	auto *shown = view.findChild<NoteEditor *>();
	check(view.label() == QLatin1String("Help page") && view.path().empty() && !view.document(), "a page has a title and is not a document");
	check(!shown->toPlainText().contains(QLatin1String("value")), "the front matter is not shown");
	check(shown->isReadOnly() && !view.isModified(), "a page is read-only");

	click_link(shown, QStringLiteral("other.md#second-part"));
	check(view.pagePath() == QFileInfo(other).absoluteFilePath() && view.label() == QLatin1String("Other"), "a link opens another page in the same view");
	check(shown->textCursor().block().text() == QLatin1String("Second part") && shown->verticalScrollBar()->value() > 0, "at the right heading");
	check(shown->scrollToHeading(QStringLiteral("second-part-1")), "a repeated heading has a number");
	check(!shown->scrollToHeading(QStringLiteral("nowhere")), "an unknown heading");
	QMetaObject::invokeMethod(&view, [&view]() {
		for (auto *action : view.findChildren<QAction *>())
			if (action->text() == QLatin1String("Back")) action->trigger();
	});
	check(view.pagePath() == QFileInfo(page).absoluteFilePath(), "Back returns to the first page");

	bool everything = true;
	QString to_edit;
	QObject::connect(&view, &PageView::editRequested, &view, [&](const QString &path, bool keeps) { to_edit = path; everything = keeps; });
	for (auto *action : view.findChildren<QAction *>())
		if (action->text() == QLatin1String("Edit")) action->trigger();
	check(to_edit == view.pagePath() && !everything, "Edit says that the page has tables");

	write_file(page, QStringLiteral("# New title\n"));
	check(wait_for([&] { return view.label() == QLatin1String("New title"); }), "the page is read again when its file changes");
	// A file replaced by another one, as atomic saves do, twice: it is still watched afterwards.
	for (const char *title : { "Replaced", "Replaced again" })
	{
		write_file(page + QStringLiteral(".tmp"), QStringLiteral("# %1\n").arg(QLatin1String(title)));
		QFile::remove(page);
		QFile::rename(page + QStringLiteral(".tmp"), page);
		check(wait_for([&] { return view.label() == QLatin1String(title); }), std::string("a replaced file: ") + title);
	}

	// A note with tables is shown read-only with its tables, and is simplified only if the user wants to edit it.
	QString note_path = folder.filePath(QStringLiteral("note.md"));
	QString note_text = QStringLiteral("Before\n\n| a | b |\n| - | - |\n| 1 | 2 |\n\n![wide](img/wide%20one.png)\n");
	write_file(note_path, note_text);
	auto bytes = note_path.toUtf8();
	auto note = Handle<Note>::make(nullptr, String(bytes.constData(), bytes.size()));
	NoteView note_view(note);
	note_view.resize(900, 700);
	note_view.show();
	QApplication::processEvents();
	auto *note_editor = note_view.findChild<NoteEditor *>();
	check(tables(note_editor->document()).size() == 1 && images(note_editor->document()).size() == 1, "a note with a table and an image shows them");
	check(note_editor->isReadOnly() && !note_view.isModified() && !note->modified(), "it is read-only and unmodified");
	expect("its content is intact", note_view.content(), note_text);
	if (qEnvironmentVariableIsSet("PHON_TEST_PICTURES"))
		note_view.grab().save(qEnvironmentVariable("PHON_TEST_PICTURES") + QStringLiteral("/note.png"));
	QTimer::singleShot(100, &note_view, []() {
		if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->button(QMessageBox::Yes)->click();
	});
	for (auto *button : note_view.findChildren<QPushButton *>())
		if (button->text().startsWith(QLatin1String("Edit anyway"))) button->click();
	check(tables(note_editor->document()).isEmpty() && !note_editor->isReadOnly(), "Edit anyway: the simplified note can be edited");
	check(!note_view.isModified() && !note->modified(), "and is not modified yet");
	expect("what would be saved", note_view.content(), QStringLiteral("Before\n\na | b\n\n1 | 2\n\nwide\n"));
}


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

	NoteEditor editor;
	editor.resize(900, 700);

	// test_note_markdown FILE...: show what notes become in Markdown (the files are not changed).
	if (argc > 1)
	{
		for (int i = 1; i < argc; i++)
		{
			QFile file(QString::fromLocal8Bit(argv[i]));
			if (!file.open(QIODevice::ReadOnly))
				continue;
			editor.load(QString::fromUtf8(file.readAll()));
			std::printf("── %s%s\n%s\n", argv[i],
			            editor.unsupportedFeatures().isEmpty() ? "" : " (read-only)", show(editor.saveMarkdown()).c_str());
		}
		return 0;
	}

	test_supported(editor);
	test_legacy(editor);
	test_unsupported(editor);
	test_editing(editor);
	test_display(editor);

	std::printf("\n%s: %d failure(s)\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
	return g_failures == 0 ? 0 : 1;
}
