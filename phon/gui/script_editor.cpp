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
 * Created: 22/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QKeyEvent>
#include <QApplication>
#include <QTimer>
#include <QMenu>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QToolTip>
#include <QHelpEvent>
#include <QCursor>
#include <Qsci/qsciapis.h>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/phon_lexer.hpp>
#include <QPainter>
#include <QPaintEvent>
#include <QLabel>
#include <QScreen>
#include <QScrollBar>
#include <algorithm>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/script_index.hpp>
#include <phon/include/autocompletion_list.hpp>
#include <phon/include/function_declarations.hpp>
#include <phon/gui/theme/theme.hpp>

namespace phonometrica {

ScriptEditor::ScriptEditor(QWidget *parent) :
	QsciScintilla(parent)
{
	setupEditor();
	setupApis();

	// Debounce timer driving the single background parse that feeds both
	// user-symbol autocompletion and live syntax-error squiggles. Restarted
	// on every text change, so the parse runs only once the typing settles.
	m_parse_timer = new QTimer(this);
	m_parse_timer->setSingleShot(true);
	m_parse_timer->setInterval(PARSE_DEBOUNCE_MS);
	connect(m_parse_timer, &QTimer::timeout, this, &ScriptEditor::runBackgroundParse);

	// Notify the view on text changes.
	connect(this, &QsciScintilla::textChanged, this, &ScriptEditor::contentModified);

	// Clear error indicators whenever the text is modified (keyboard, paste, undo, etc.).
	// The next debounced parse will repaint them if the error is still present.
	connect(this, &QsciScintilla::textChanged, this, &ScriptEditor::clearErrors);

	// Restart the debounce on every text change.
	connect(this, &QsciScintilla::textChanged, this,
	        [this]() { m_parse_timer->start(); });

	// The mark of a failed run goes away when its line is edited.
	connect(this, &QsciScintilla::textChanged, this, [this]() {
		int line, index;
		getCursorPosition(&line, &index);
		if (line == runErrorLine())
			clearRunError();
	});

	// The current line's number is highlighted; the margin grows with the number of digits.
	connect(this, &QsciScintilla::cursorPositionChanged, this, [this]() { updateGutter(); });

	// The call tip follows the caret: its current argument changes, and it goes away outside the call.
	connect(this, &QsciScintilla::cursorPositionChanged, this, [this]() { updateCallTip(false); });
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() { updateCallTip(false); });
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this]() { updateCallTip(false); });
	connect(this, &QsciScintilla::linesChanged, this, [this]() { updateGutterWidth(); });
}

void ScriptEditor::setRuntime(Runtime *rt)
{
	m_runtime = rt;
	// Trigger one immediate parse so symbols declared in a freshly-loaded
	// script are available without waiting for the first edit, and any
	// pre-existing syntax error is surfaced right away.
	if (m_runtime) {
		runBackgroundParse();
	}
}


// ─────────────────────────────────────────────────
//  Editor setup
// ─────────────────────────────────────────────────

void ScriptEditor::setupEditor()
{
	// Lexer (must be set before configuring styles).
	m_lexer = new PhonLexer(this);

	// Set the editor font on the lexer so all styles inherit it.
	auto editorFont = codeFont();

	m_lexer->setDefaultFont(editorFont);
	setLexer(m_lexer);

	// QsciLexerPython defines per-style fonts that override setDefaultFont().
	// We must explicitly set our font on every style so the editor looks uniform.
	for (int style = 0; style < 128; style++)
		m_lexer->setFont(editorFont, style);

	// Now make keywords and type names bold.
	auto boldFont = editorFont;
	boldFont.setBold(true);
	m_lexer->setFont(boldFont, QsciLexerPython::Keyword);
	m_lexer->setFont(boldFont, QsciLexerPython::HighlightedIdentifier);

	// Tabs.
	setTabWidth(TAB_WIDTH);
	setIndentationsUseTabs(true);

	// We handle indentation ourselves in keyPressEvent.
	setAutoIndent(false);

	// The gutter. Scintilla's number margin cannot highlight a line's number, so margin 0 is a plain coloured margin
	// and paintEvent() draws the numbers. Margin 1 is the line between the gutter and the text. Neither shows markers:
	// the mark of a failed run (RUN_ERROR_MARKER) is drawn as the line's background, which Scintilla only does for
	// markers that no margin displays.
	setMarginsFont(editorFont);
	SendScintilla(SCI_SETMARGINTYPEN, (unsigned long) NUMBER_MARGIN, (long) SC_MARGIN_COLOUR);
	SendScintilla(SCI_SETMARGINTYPEN, (unsigned long) SEPARATOR_MARGIN, (long) SC_MARGIN_COLOUR);
	for (int margin = 0; margin < 5; margin++)
	{
		SendScintilla(SCI_SETMARGINMASKN, (unsigned long) margin, (long) 0);
		SendScintilla(SCI_SETMARGINCURSORN, (unsigned long) margin, (long) SC_CURSORARROW);
	}
	setMarginWidth(SEPARATOR_MARGIN, 1);
	setMarginWidth(2, 0);
	SendScintilla(SCI_SETMARGINLEFT, (unsigned long) 0, (long) TEXT_PADDING);
	SendScintilla(SCI_MARKERDEFINE, (unsigned long) RUN_ERROR_MARKER, (long) SC_MARK_BACKGROUND);
	updateGutterWidth();

	// Some room between the toolbar and the first line. Scintilla has no top padding: the text area (the viewport) is
	// moved down instead, and event() paints the strip above it like the gutter and the page.
	setViewportMargins(0, TOP_PADDING, 0, 0);

	// Error indicator (squiggly red underline, same as the wx version).
	SendScintilla(SCI_INDICSETSTYLE, (unsigned long)ERROR_INDICATOR, (unsigned long)INDIC_SQUIGGLE);

	// A horizontal scroll bar only when a line is wider than the editor.
	SendScintilla(SCI_SETSCROLLWIDTH, (unsigned long) 1);
	SendScintilla(SCI_SETSCROLLWIDTHTRACKING, (unsigned long) 1);

	// Caret line and brace matching (colours in applyTheme()).
	setCaretLineVisible(true);
	setBraceMatching(SloppyBraceMatch);

	applyTheme();
	connect(&Theme::instance(), &Theme::themeChanged, this, [this]() {
		m_lexer->applyTheme();
		applyTheme();
	});
}

void ScriptEditor::applyTheme()
{
	const QColor surface = Theme::color(ThemeRole::Surface);
	const QColor text = Theme::color(ThemeRole::Text);

	setPaper(surface);
	setColor(text);

	// Gutter (the numbers are drawn by paintEvent).
	setMarginsBackgroundColor(Theme::color(ThemeRole::Chrome));
	setMarginsForegroundColor(Theme::color(ThemeRole::Text3));
	SendScintilla(SCI_SETMARGINBACKN, (unsigned long) NUMBER_MARGIN, Theme::color(ThemeRole::Chrome));
	SendScintilla(SCI_SETMARGINBACKN, (unsigned long) SEPARATOR_MARGIN, Theme::color(ThemeRole::Border));

	// The line where a run failed: the error colour, faint, over the page.
	{
		QColor error = Theme::color(ThemeRole::Error);
		const double t = Theme::isDark() ? 0.20 : 0.12;
		QColor tint(int(surface.red() * (1 - t) + error.red() * t),
		            int(surface.green() * (1 - t) + error.green() * t),
		            int(surface.blue() * (1 - t) + error.blue() * t));
		SendScintilla(SCI_MARKERSETBACK, (unsigned long) RUN_ERROR_MARKER, tint);
	}

	// Caret and current line.
	setCaretForegroundColor(Theme::color(ThemeRole::Accent));
	// The current line: a faint veil of the text colour, translucent so that the mark of a failed run (a line
	// background) shows through it.
	SendScintilla(SCI_SETCARETLINEBACK, Theme::color(ThemeRole::Text));
	SendScintilla(SCI_SETCARETLINEBACKALPHA, (unsigned long) (Theme::isDark() ? 14 : 10));

	// Selection: the accent blended into the background, so syntax colours stay readable on top of it.
	QColor accent = Theme::color(ThemeRole::Accent);
	const double a = Theme::isDark() ? 0.28 : 0.30;
	QColor selection(int(surface.red() * (1 - a) + accent.red() * a),
	                 int(surface.green() * (1 - a) + accent.green() * a),
	                 int(surface.blue() * (1 - a) + accent.blue() * a));
	setSelectionBackgroundColor(selection);
	resetSelectionForegroundColor();

	// Braces.
	setMatchedBraceBackgroundColor(Theme::color(ThemeRole::Raised2));
	setMatchedBraceForegroundColor(Theme::color(ThemeRole::AccentInk));
	setUnmatchedBraceBackgroundColor(surface);
	setUnmatchedBraceForegroundColor(Theme::color(ThemeRole::Error));

	// Call tips.
	setCallTipsBackgroundColor(Theme::color(ThemeRole::Raised2));
	setCallTipsForegroundColor(text);
	setCallTipsHighlightColor(Theme::color(ThemeRole::AccentInk));

	// Error indicator (squiggly underline).
	SendScintilla(SCI_INDICSETFORE, (unsigned long)ERROR_INDICATOR, Theme::color(ThemeRole::Error));
}

// Populate the QsciAPIs table with the built-in identifiers. Used both at
// initial setup and on every debounced rebuild — m_apis is cleared first by
// the caller in the rebuild path.
static void populate_builtins(QsciAPIs *apis)
{
	// Add all autocompletion words.
	QStringList words = QString(autocompletion_list).split(' ', Qt::SkipEmptyParts);
	for (const auto &w : words)
		apis->add(w);

	// Add function signatures (these also provide call tips).
	// Entries like "clear(ref table as Table)" serve as both a completion for "clear"
	// and a call tip shown when the user types "clear(".
	for (auto &def : function_declarations)
	{
		for (auto &sig : def.second)
		{
			// The wx version stored entries like:
			//   "clear(ref table as Table)\nRemoves all the elements in the table.\002"
			// We strip the description after \n and the navigation chars \001 \002.
			auto clean = sig;
			int nl = clean.indexOf('\n');
			if (nl >= 0)
				clean = clean.left(nl);
			clean.remove(QChar('\001'));
			clean.remove(QChar('\002'));

			if (!clean.isEmpty())
				apis->add(clean);
		}
	}
}

void ScriptEditor::setupApis()
{
	m_apis = new QsciAPIs(m_lexer);
	populate_builtins(m_apis);
	m_apis->prepare();

	// Autocompletion settings.
	setAutoCompletionSource(AcsAPIs);
	setAutoCompletionThreshold(2);           // show popup after 2 characters
	setAutoCompletionCaseSensitivity(false);
	setAutoCompletionReplaceWord(true);

	// Call tips.
	setCallTipsStyle(CallTipsNoContext);
	setCallTipsVisible(0);                   // show all matching tips
}

void ScriptEditor::runBackgroundParse()
{
	// Cheap no-op when no runtime is available yet (the editor can be
	// instantiated before ScriptView wires the runtime in).
	if (!m_runtime || !m_apis) return;

	auto utf8 = text().toUtf8();
	String source(utf8.constData(), intptr_t(utf8.size()));
	ScriptIndex index = index_script(source);

	// (1) Rebuild the autocompletion table. A script is usually invalid for a
	// moment while it is being typed (e.g. after "print(x"), so on a syntax
	// error we keep the symbols of the last successful parse: otherwise the
	// user's own names would vanish from the popup exactly when they are needed.
	if (!index.has_error)
		m_last_index = index;
	m_apis->clear();
	populate_builtins(m_apis);
	for (auto &name : m_last_index.distinct_names()) {
		QString qname = QString::fromUtf8(name.data(), int(name.size()));
		if (!qname.isEmpty())
			m_apis->add(qname);
	}
	// Emit one entry per user-declared routine carrying the formatted parameter
	// list. QsciAPIs treats entries of the form "name(args)" as both completion
	// candidates *and* call tips — the same shape built-ins use (see
	// populate_builtins above). Each RoutineDefinition contributes its own entry,
	// so overloads (multiple dispatch) naturally stack in the call tip the way
	// they do for overloaded built-ins.
	for (auto &sym : m_last_index.symbols()) {
		if (sym.signature.empty()) continue;
		QString qsig = QString::fromUtf8(sym.signature.data(), int(sym.signature.size()));
		if (!qsig.isEmpty())
			m_apis->add(qsig);
	}
	m_apis->prepare();

	// (2) Paint or clear the live-error squiggle. The toggle gates only the
	// painting; the parse runs either way (autocompletion needs it).
	if (m_error_checking_active && index.has_error && index.error_line > 0) {
		// Cache the error range and message so the hover tooltip in
		// event(QHelpEvent::ToolTip) can recognise positions inside it
		// without re-parsing.
		m_error_line    = index.error_line;
		m_error_column  = index.error_column;
		m_error_length  = index.error_length;
		m_error_message = QString::fromUtf8(index.error_message.data(),
		                                    int(index.error_message.size()));

		if (m_error_column >= 0 && m_error_length > 0) {
			showError(m_error_line, m_error_column, m_error_length);
		} else {
			// Parse-time error with no precise column (defensive fallback):
			// highlight the whole line. Use paintLineError, NOT showError(int),
			// because this path fires on every keystroke-after-pause during
			// live editing — transient syntax errors are normal while typing,
			// and the user must keep their caret where it is.
			paintLineError(m_error_line);
		}
	} else {
		clearErrors();
	}
}


// ─────────────────────────────────────────────────
//  Error highlighting
// ─────────────────────────────────────────────────

void ScriptEditor::paintLineError(int lineNumber)
{
	// Pure paint: indicator only, no caret movement, no ensureLineVisible.
	// lineNumber is 1-based to match the showError() public API; convert here
	// so callers can keep using the parser's 1-based line numbers directly.
	int line = lineNumber - 1;

	// Use raw Scintilla messages — QScintilla wrapper signatures vary across versions.
	long start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long)line);
	long end = SendScintilla(SCI_GETLINEENDPOSITION, (unsigned long)line);
	long len = end - start;

	if (len > 0)
	{
		// Wipe any previous indicator paint without touching the cached
		// error state — that's runBackgroundParse's responsibility, and it
		// has typically just populated it for us.
		long total = SendScintilla(SCI_GETTEXTLENGTH);
		SendScintilla(SCI_SETINDICATORCURRENT, (unsigned long)ERROR_INDICATOR);
		if (total > 0) {
			SendScintilla(SCI_INDICATORCLEARRANGE, (unsigned long)0, (unsigned long)total);
		}
		SendScintilla(SCI_INDICATORFILLRANGE, (unsigned long)start, (unsigned long)len);
	}
}

void ScriptEditor::showError(int lineNumber)
{
	// Paint then jump-to-error. This overload is the "explicit user action"
	// path — it's called from ScriptView::execute() after a script run has
	// failed, where taking the user to the offending line is exactly the
	// helpful behaviour. The live-parse pipeline must NOT use this overload;
	// it calls paintLineError directly to avoid stealing the caret while the
	// user is typing.
	paintLineError(lineNumber);

	int line = lineNumber - 1;
	setCursorPosition(line, 0);
	ensureLineVisible(line);
}

void ScriptEditor::showError(int lineNumber, int column, int length)
{
	// (line, column) come from the parser: line is 1-based, column is a
	// 0-based byte offset from the start of the line. Scintilla addresses
	// positions in document bytes, which is what we have.
	if (lineNumber <= 0 || column < 0 || length <= 0) {
		// Defensive fallback — should not happen given the caller's checks.
		// Use paintLineError, NOT showError(int): this three-arg overload
		// is exclusively the live-parse path (see comment near the end of
		// this function), and live parse must never steal the caret.
		paintLineError(lineNumber);
		return;
	}
	int line = lineNumber - 1;

	long line_start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long)line);
	long line_end = SendScintilla(SCI_GETLINEENDPOSITION, (unsigned long)line);
	long start = line_start + column;
	long end = start + length;
	if (start > line_end) start = line_end;
	if (end   > line_end) end   = line_end;
	long len = end - start;

	// Wipe any previous indicator paint without touching the cached error
	// state — that's runBackgroundParse's responsibility.
	long total = SendScintilla(SCI_GETTEXTLENGTH);
	SendScintilla(SCI_SETINDICATORCURRENT, (unsigned long)ERROR_INDICATOR);
	if (total > 0) {
		SendScintilla(SCI_INDICATORCLEARRANGE, (unsigned long)0, (unsigned long)total);
	}

	// If the resulting range is empty (e.g. the error position is past the
	// end of the line's actual content, or the line is blank), the narrow
	// indicator wouldn't paint anything visible. Fall back to a whole-line
	// indicator so the user still sees that *something* is wrong — better an
	// imprecise underline than a silent failure.
	if (len <= 0) {
		long whole_len = line_end - line_start;
		if (whole_len > 0) {
			SendScintilla(SCI_INDICATORFILLRANGE, (unsigned long)line_start, (unsigned long)whole_len);
		}
		// Note: unlike the whole-line variant we still do NOT scroll the
		// view here. See comment below.
		return;
	}

	SendScintilla(SCI_INDICATORFILLRANGE, (unsigned long)start, (unsigned long)len);
	// Note: unlike the whole-line variant we do NOT scroll the view here.
	// This overload is called from the debounced background parse on every
	// keystroke-after-pause; auto-scrolling would steal the caret from the
	// user mid-edit. The whole-line variant is still called from execute()
	// where scrolling-to-error is the desired behaviour.
}

void ScriptEditor::clearErrors()
{
	// Wipe the cached error state so the hover tooltip stops claiming the
	// (now stale) error range. The next background parse will repopulate
	// these if the error is still present after the user's edit.
	m_error_line = 0;
	m_error_column = -1;
	m_error_length = 0;
	m_error_message.clear();

	long total = SendScintilla(SCI_GETTEXTLENGTH);
	if (total > 0)
	{
		SendScintilla(SCI_SETINDICATORCURRENT, (unsigned long)ERROR_INDICATOR);
		SendScintilla(SCI_INDICATORCLEARRANGE, (unsigned long)0, (unsigned long)total);
	}
}


void ScriptEditor::markRunError(int lineNumber, const QString &message)
{
	clearRunError();
	if (lineNumber <= 0 || lineNumber > lines())
		return;

	SendScintilla(SCI_MARKERADD, (unsigned long) (lineNumber - 1), (long) RUN_ERROR_MARKER);
	m_run_error_message = message;
	goToLine(lineNumber);
	updateGutter();
}

void ScriptEditor::clearRunError()
{
	if (runErrorLine() < 0)
		return;

	SendScintilla(SCI_MARKERDELETEALL, (unsigned long) RUN_ERROR_MARKER);
	m_run_error_message.clear();
	updateGutter();
}

int ScriptEditor::runErrorLine() const
{
	return (int) SendScintilla(SCI_MARKERNEXT, (unsigned long) 0, (long) (1 << RUN_ERROR_MARKER));
}

void ScriptEditor::goToLine(int lineNumber)
{
	int line = std::clamp(lineNumber - 1, 0, std::max(0, lines() - 1));
	setCursorPosition(line, 0);
	ensureLineVisible(line);
	setFocus();
}


// ─────────────────────────────────────────────────
//  Gutter
// ─────────────────────────────────────────────────

void ScriptEditor::updateGutterWidth()
{
	int digits = std::max(3, (int) QString::number(std::max(1, lines())).size());
	QFontMetrics metrics(codeFont());
	int width = 2 * GUTTER_PADDING + digits * metrics.horizontalAdvance(QLatin1Char('0'));
	if (marginWidth(NUMBER_MARGIN) != width)
		setMarginWidth(NUMBER_MARGIN, width);
}

void ScriptEditor::updateGutter()
{
	viewport()->update(QRect(0, 0, marginWidth(NUMBER_MARGIN), viewport()->height()));
}

void ScriptEditor::paintEvent(QPaintEvent *e)
{
	QsciScintilla::paintEvent(e);

	const int width = marginWidth(NUMBER_MARGIN);
	if (width <= 0 || !e->rect().intersects(QRect(0, 0, width, viewport()->height())))
		return;

	// The numbers: quiet, the current line's in the secondary text colour, and the line of a failed run's in the error
	// colour, with a bar on the left.
	QPainter painter(viewport());
	QFont font = codeFont();
	QFont bold = font;
	bold.setBold(true);
	QFontMetrics metrics(font);

	int caret_line, caret_index;
	getCursorPosition(&caret_line, &caret_index);
	const int error_line = runErrorLine();
	const int line_count = lines();
	const int first = (int) SendScintilla(SCI_GETFIRSTVISIBLELINE);
	const int visible = (int) SendScintilla(SCI_LINESONSCREEN) + 2;
	const QColor quiet = Theme::color(ThemeRole::Text3);
	const QColor current = Theme::color(ThemeRole::Text2);
	const QColor error = Theme::color(ThemeRole::Error);

	int previous = -1;
	for (int v = first; v < first + visible; v++)
	{
		int line = (int) SendScintilla(SCI_DOCLINEFROMVISIBLE, (unsigned long) v);
		if (line >= line_count)
			break;
		if (line == previous) // a wrapped line: one number
			continue;
		previous = line;

		long pos = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) line);
		int top = (int) SendScintilla(SCI_POINTYFROMPOSITION, (unsigned long) 0, pos);
		int height = (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) line);
		if (top > viewport()->height())
			break;

		if (line == error_line)
		{
			painter.fillRect(QRect(0, top, 3, height), error);
			painter.setPen(error);
			painter.setFont(bold);
		}
		else
		{
			painter.setPen(line == caret_line ? current : quiet);
			painter.setFont(font);
		}
		int baseline = top + (height - metrics.height()) / 2 + metrics.ascent();
		QString number = QString::number(line + 1);
		int x = width - GUTTER_PADDING - painter.fontMetrics().horizontalAdvance(number);
		painter.drawText(x, baseline, number);
	}
}


// ─────────────────────────────────────────────────
//  Selection helpers
// ─────────────────────────────────────────────────

std::pair<int, int> ScriptEditor::selectedLines() const
{
	int lineFrom, indexFrom, lineTo, indexTo;
	getSelection(&lineFrom, &indexFrom, &lineTo, &indexTo);

	if (lineFrom < 0)
	{
		int line, index;
		getCursorPosition(&line, &index);
		return {line, line};
	}

	return {lineFrom, lineTo};
}

void ScriptEditor::addStartCharacter(const QString &s)
{
	auto [first, last] = selectedLines();

	beginUndoAction();
	for (int i = first; i <= last; i++)
		insertAt(s, i, 0);
	endUndoAction();
}

void ScriptEditor::removeStartCharacter(const QString &s)
{
	auto [first, last] = selectedLines();

	beginUndoAction();
	for (int i = first; i <= last; i++)
	{
		auto line = text(i);
		if (line.startsWith(s))
		{
			setSelection(i, 0, i, s.length());
			replaceSelectedText(QString());
		}
	}
	endUndoAction();
}


// ─────────────────────────────────────────────────
//  Hints toggle
// ─────────────────────────────────────────────────

void ScriptEditor::activateHints(bool value)
{
	m_hints_active = value;

	if (m_hints_active)
	{
		setAutoCompletionSource(AcsAPIs);
		setCallTipsStyle(CallTipsNoContext);
	}
	else
	{
		setAutoCompletionSource(AcsNone);
		setCallTipsStyle(CallTipsNone);
		SendScintilla(SCI_AUTOCCANCEL);
		SendScintilla(SCI_CALLTIPCANCEL);
		hideCallTip();
	}
}

void ScriptEditor::activateErrorChecking(bool value)
{
	m_error_checking_active = value;

	if (!m_error_checking_active) {
		// Wipe any squiggle currently on screen. The next background parse
		// will keep refreshing the index but won't repaint the indicator
		// until the user turns checking back on.
		clearErrors();
	}
	else {
		// Trigger an immediate parse so the squiggle reappears right away if
		// the script is still broken — otherwise the user would wait for the
		// next debounced timer fire after the next keystroke.
		runBackgroundParse();
	}
}


// ─────────────────────────────────────────────────
//  Key handling & smart auto-indentation
// ─────────────────────────────────────────────────

bool ScriptEditor::event(QEvent *e)
{
	// QScintilla accepts ShortcutOverride for many key combos, preventing
	// Qt's shortcut system from dispatching them to MainWindow actions.
	// We explicitly ignore the combos we handle at application level.
	if (e->type() == QEvent::ShortcutOverride)
	{
		auto *ke = static_cast<QKeyEvent *>(e);
		if (ke->matches(QKeySequence::Find) ||
			(ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_H))
		{
			e->ignore();
			return false;
		}
	}

	// Hover tooltip for live-error squiggles: when the user lets the mouse
	// rest over text, Qt fires a QHelpEvent::ToolTip and we get to decide
	// whether (and what) to show. We show the cached parse-error message
	// only when the mouse is inside the squiggle range — outside it we
	// suppress the tooltip so QScintilla's defaults still apply.
	if (e->type() == QEvent::Paint)
	{
		// The strip above the viewport (see TOP_PADDING): the gutter's colour over the margins, the paper elsewhere.
		bool result = QsciScintilla::event(e);
		QRect area = viewport()->geometry();
		QRect strip(area.left(), area.top() - TOP_PADDING, area.width(), TOP_PADDING);
		int numbers = marginWidth(NUMBER_MARGIN);
		int separator = marginWidth(SEPARATOR_MARGIN);
		QPainter painter(this);
		painter.fillRect(strip, paper());
		painter.fillRect(QRect(strip.left(), strip.top(), std::min(numbers, strip.width()), strip.height()),
		                 Theme::color(ThemeRole::Chrome));
		painter.fillRect(QRect(strip.left() + numbers, strip.top(), separator, strip.height()),
		                 Theme::color(ThemeRole::Border));
		return result;
	}

	if (e->type() == QEvent::ToolTip && m_error_line > 0 && !m_error_message.isEmpty())
	{
		auto *he = static_cast<QHelpEvent *>(e);
		// Scintilla positions are relative to the viewport, which sits below the top padding.
		QPoint pt = viewport()->mapFrom(this, he->pos());
		long doc_pos = SendScintilla(SCI_POSITIONFROMPOINT,
		                             (unsigned long)pt.x(),
		                             (unsigned long)pt.y());
		if (doc_pos >= 0)
		{
			long mouse_line = SendScintilla(SCI_LINEFROMPOSITION, (unsigned long)doc_pos);
			int  err_line   = m_error_line - 1;  // -> 0-based

			bool over_error = false;
			if ((int)mouse_line == err_line)
			{
				long line_start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long)err_line);
				long line_end   = SendScintilla(SCI_GETLINEENDPOSITION, (unsigned long)err_line);
				long range_start, range_end;
				if (m_error_column >= 0 && m_error_length > 0)
				{
					range_start = line_start + m_error_column;
					range_end   = range_start + m_error_length;
					if (range_end > line_end) range_end = line_end;
				}
				else
				{
					// Whole-line fallback: any hover on the line counts.
					range_start = line_start;
					range_end   = line_end;
				}
				over_error = (doc_pos >= range_start && doc_pos < range_end);
			}

			if (over_error)
			{
				QToolTip::showText(he->globalPos(), m_error_message, this);
				return true;
			}
		}
		QToolTip::hideText();
		// Fall through to let QScintilla provide its own tooltips if any.
	}

	// The message of a failed run, over its line (the number or the text).
	if (e->type() == QEvent::ToolTip && !m_run_error_message.isEmpty())
	{
		auto *he = static_cast<QHelpEvent *>(e);
		QPoint pt = viewport()->mapFrom(this, he->pos());
		long doc_pos = SendScintilla(SCI_POSITIONFROMPOINT, (unsigned long) std::max(0, pt.x()), (long) pt.y());
		int line_height = (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) 0);
		long line = doc_pos >= 0 ? SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) doc_pos) : -1;
		if (line >= 0 && line == runErrorLine())
		{
			// POSITIONFROMPOINT gives the nearest position: check that the mouse is on the line itself.
			int top = (int) SendScintilla(SCI_POINTYFROMPOSITION, (unsigned long) 0,
			                              SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) line));
			if (pt.y() >= top && pt.y() < top + line_height)
			{
				QToolTip::showText(he->globalPos(), m_run_error_message, this);
				return true;
			}
		}
	}

	return QsciScintilla::event(e);
}

void ScriptEditor::mousePressEvent(QMouseEvent *e)
{
	// Ctrl+left-click on a USER-DEFINED identifier jumps to its definition.
	// We intentionally do NOT also move the caret to the click position
	// first: the act of Ctrl-clicking is unambiguously "I want to go there",
	// and a brief caret stop at the click site would be jarring.
	//
	// For built-in names (or anything else the script index doesn't know
	// about) we fall through to the default click handler — there is
	// nothing in the user's script to navigate to, and silently leaving the
	// click acting as a normal click is preferable to popping a "Definition
	// not found" tooltip on every Ctrl+click of `print`, `assert`, etc.
	if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier))
	{
		QString word = wordAtPoint(e->pos());
		if (hasUserDefinition(word))
		{
			goToDefinition(word);
			e->accept();
			return;
		}
	}
	QsciScintilla::mousePressEvent(e);
}

void ScriptEditor::contextMenuEvent(QContextMenuEvent *e)
{
	// Build on top of QScintilla's standard context menu (Cut, Copy, Paste,
	// Select All, etc.) rather than replacing it — users expect those to
	// remain available.
	QMenu *menu = createStandardContextMenu();
	if (!menu) {
		// Defensive: some QScintilla versions can return null in unusual
		// states; fall back to the parent implementation.
		QsciScintilla::contextMenuEvent(e);
		return;
	}

	QString word = wordAtPoint(e->pos());

	// Mouse-modifier hint sits inline as a parenthetical rather than using
	// the `\t`-as-right-aligned-shortcut trick: that idiom is Qt's rendering
	// of QAction::shortcut(), and Ctrl+Click is not a QKeySequence-shaped
	// keyboard shortcut. The parenthetical form is portable across styles
	// and doesn't masquerade as a real keyboard binding.
	auto *goto_action = new QAction(tr("Go to definition (Ctrl+Click)"), menu);
	// Disable rather than hide when there's nothing to navigate to — keeps
	// the feature discoverable. We additionally gate on
	// hasUserDefinition() so the action is greyed out for built-ins and
	// undeclared names; goToDefinition can only navigate to symbols in the
	// user's script, and exposing the entry only when it would succeed
	// avoids the misleading "Definition not found" toast.
	goto_action->setEnabled(hasUserDefinition(word));
	connect(goto_action, &QAction::triggered, this, [this, word]() {
		goToDefinition(word);
	});

	// Insert at the top so it's the most-prominent action.
	auto existing = menu->actions();
	QAction *anchor = existing.isEmpty() ? nullptr : existing.first();
	menu->insertAction(anchor, goto_action);
	menu->insertSeparator(anchor);

	menu->exec(e->globalPos());
	delete menu;
}

bool ScriptEditor::hasUserDefinition(const QString &word) const
{
	if (word.isEmpty()) return false;
	QByteArray utf8 = word.toUtf8();
	String name(utf8.constData(), intptr_t(utf8.size()));
	return m_last_index.find(name) != nullptr;
}

void ScriptEditor::goToDefinition(const QString &word)
{
	if (word.isEmpty()) return;

	QByteArray utf8 = word.toUtf8();
	String name(utf8.constData(), intptr_t(utf8.size()));
	const ScriptSymbol *sym = m_last_index.find(name);
	if (!sym)
	{
		// Entry points (Ctrl+click, context menu) already gate on
		// hasUserDefinition, so we expect to reach this branch only when
		// the index changed between the check and the navigation — e.g.
		// the user deleted the declaration in the milliseconds between
		// opening the context menu and selecting the item. The toast is
		// the safety net for that race; in steady state it should not be
		// reachable.
		QToolTip::showText(QCursor::pos(), tr("Definition not found"), this);
		return;
	}

	int target_line = sym->line - 1;        // -> 0-based for Scintilla
	long line_start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long)target_line);
	long target_pos = line_start + sym->column;

	SendScintilla(SCI_GOTOPOS, (unsigned long)target_pos);
	ensureLineVisible(target_line);
	setFocus();
}

// ─────────────────────────────────────────────────
//  Call tips
// ─────────────────────────────────────────────────

void ScriptEditor::callTip()
{
	updateCallTip(true);
}

void ScriptEditor::hideCallTip()
{
	if (m_call_tip)
		m_call_tip->hide();
}

void ScriptEditor::updateCallTip(bool show)
{
	if (!show && !(m_call_tip && m_call_tip->isVisible()))
		return;
	if (!m_hints_active || !m_apis || !isVisible())
	{
		hideCallTip();
		return;
	}

	// Walk back from the caret to the '(' of the call it is in, counting the commas of that call (the argument the
	// caret is in). Nested calls and brackets are skipped; an unmatched '[' or '{' means the caret is in a list or a
	// table, not directly in a call. The walk stops after a few lines' worth of text.
	long pos = SendScintilla(SCI_GETCURRENTPOS);
	long limit = std::max(0L, pos - 2000);
	int commas = 0;
	bool found = false;
	while (pos > limit)
	{
		char ch = (char) SendScintilla(SCI_GETCHARAT, (unsigned long) --pos);
		if (ch == ',')
			commas++;
		else if (ch == ')' || ch == ']' || ch == '}')
		{
			int depth = 1;
			while (pos > limit && depth > 0)
			{
				char c = (char) SendScintilla(SCI_GETCHARAT, (unsigned long) --pos);
				if (c == ')' || c == ']' || c == '}')
					depth++;
				else if (c == '(' || c == '[' || c == '{')
					depth--;
			}
		}
		else if (ch == '(')
		{
			found = true;
			break;
		}
		else if (ch == '[' || ch == '{')
			break;
	}

	QStringList entries;
	int context_start = -1;
	if (found)
	{
		int last_word_start;
		QStringList context = apiContext((int) pos, context_start, last_word_start);
		if (!context.isEmpty())
		{
			// The last word (the function's name) is complete, not partial.
			context << QString();
			QList<int> shifts;
			entries = m_apis->callTips(context, commas, CallTipsNoContext, shifts);
		}
	}
	if (entries.isEmpty())
	{
		hideCallTip();
		return;
	}

	// One signature per line, the current argument of each in the accent colour.
	const QString accent = Theme::color(ThemeRole::AccentInk).name();
	QStringList rows;
	for (const auto &entry : entries)
	{
		int open = entry.indexOf(QLatin1Char('('));
		int start = -1, end = -1;
		if (open >= 0)
		{
			// The bounds of argument number `commas` (0-based): after the matching comma, up to the next comma or
			// the closing parenthesis.
			int arg = 0;
			int depth = 0;
			start = open + 1;
			for (int i = open + 1; i < entry.size(); i++)
			{
				QChar c = entry[i];
				if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
					depth++;
				else if ((c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}')) && depth > 0)
					depth--;
				else if (depth == 0 && (c == QLatin1Char(',') || c == QLatin1Char(')')))
				{
					if (arg == commas)
					{
						end = i;
						break;
					}
					if (c == QLatin1Char(')'))
						break;
					arg++;
					start = i + 1;
				}
			}
			// Skip the space after the comma.
			while (end > start && entry[start].isSpace())
				start++;
		}

		if (start >= 0 && end > start)
		{
			rows << entry.left(start).toHtmlEscaped()
			        + QStringLiteral("<span style=\"color:%1; font-weight:600;\">").arg(accent)
			        + entry.mid(start, end - start).toHtmlEscaped() + QStringLiteral("</span>")
			        + entry.mid(end).toHtmlEscaped();
		}
		else
		{
			rows << entry.toHtmlEscaped();
		}
	}

	if (!m_call_tip)
	{
		m_call_tip = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint);
		m_call_tip->setObjectName(QStringLiteral("callTip"));
		m_call_tip->setTextFormat(Qt::RichText);
		m_call_tip->setAttribute(Qt::WA_ShowWithoutActivating);
	}
	m_call_tip->setFont(codeFont());
	m_call_tip->setText(QStringLiteral("<span style=\"white-space:pre;\">") + rows.join(QStringLiteral("<br>"))
	                    + QStringLiteral("</span>"));
	m_call_tip->adjustSize();

	// Under the line of the call, aligned with the function's name; above it if there is no room below.
	long anchor = context_start >= 0 ? context_start : pos;
	int x = (int) SendScintilla(SCI_POINTXFROMPOSITION, (unsigned long) 0, anchor);
	int top = (int) SendScintilla(SCI_POINTYFROMPOSITION, (unsigned long) 0, SendScintilla(SCI_GETCURRENTPOS));
	int height = (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) 0);
	if (top < 0 || top > viewport()->height())
	{
		hideCallTip();
		return;
	}
	QPoint below = viewport()->mapToGlobal(QPoint(x - 8, top + height + 3));
	QPoint above = viewport()->mapToGlobal(QPoint(x - 8, top - 3 - m_call_tip->height()));
	QPoint where = below;
	if (auto *screen = this->screen())
	{
		QRect area = screen->availableGeometry();
		if (below.y() + m_call_tip->height() > area.bottom() && above.y() >= area.top())
			where = above;
		where.setX(std::clamp(where.x(), area.left(), std::max(area.left(), area.right() - m_call_tip->width())));
	}
	m_call_tip->move(where);
	m_call_tip->show();
}

void ScriptEditor::focusOutEvent(QFocusEvent *e)
{
	hideCallTip();
	QsciScintilla::focusOutEvent(e);
}

void ScriptEditor::hideEvent(QHideEvent *e)
{
	hideCallTip();
	QsciScintilla::hideEvent(e);
}

void ScriptEditor::keyPressEvent(QKeyEvent *e)
{
	// Escape closes the call tip first.
	if (e->key() == Qt::Key_Escape && m_call_tip && m_call_tip->isVisible())
	{
		hideCallTip();
		e->accept();
		return;
	}

	if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
	{
		// If the autocompletion popup is visible, let Scintilla accept the selection.
		if (isListActive())
		{
			QsciScintilla::keyPressEvent(e);
			return;
		}

		// Get the current line BEFORE inserting the newline.
		int line, index;
		getCursorPosition(&line, &index);

		// Insert the newline.
		QsciScintilla::keyPressEvent(e);

		// Smart indent based on the previous line.
		handleSmartIndent();
		return;
	}

	QsciScintilla::keyPressEvent(e);
}

void ScriptEditor::handleSmartIndent()
{
	int curLine, curIndex;
	getCursorPosition(&curLine, &curIndex);

	if (curLine == 0)
		return;

	// Get the previous line's text.
	auto prevText = text(curLine - 1);
	// Remove trailing newline if present.
	if (prevText.endsWith('\n'))
		prevText.chop(1);
	if (prevText.endsWith('\r'))
		prevText.chop(1);

	// Count leading tabs.
	int indent = 0;
	for (auto c : prevText)
	{
		if (c == '\t')
			indent++;
		else
			break;
	}

	auto trimmed = prevText.trimmed();

	// Declaration modifiers may be combined, in the order 'local'/'global', 'open', 'ref'
	// (see Parser::parse_modified_declaration). Strip them so the block test below only
	// has to look at the head keyword, instead of enumerating every combination.
	auto head = trimmed;
	for (auto mod : {QStringLiteral("local "), QStringLiteral("global "),
	                 QStringLiteral("open "), QStringLiteral("ref ")})
	{
		if (head.startsWith(mod))
			head = head.mid(mod.size()).trimmed();
	}

	bool needsBlock = false;
	bool needsExtraIndent = false;

	// Patterns that open a block (need "end" / "until" / "}" / "]" inserted).
	if ((head.startsWith("if ") && head.endsWith(" then")) ||
		head.endsWith(" do") ||
		head == "try" || head == "repeat" ||
		head.startsWith("class ") ||
		head.startsWith("method ") ||
		head.startsWith("function "))
	{
		needsBlock = true;
		needsExtraIndent = true;
	}
	// Clauses that continue an open block: they indent, but the block's terminator has
	// already been inserted by the line that opened it.
	else if (head == "else" || (head.startsWith("elsif ") && head.endsWith(" then")) ||
		head == "catch" || head.startsWith("catch ") || head == "finally")
	{
		needsExtraIndent = true;
	}
	else if (trimmed.endsWith("{"))
	{
		needsBlock = true;
		needsExtraIndent = true;
	}
	else if (trimmed.endsWith("[") || trimmed.endsWith("@["))
	{
		needsBlock = true;
		needsExtraIndent = true;
	}

	beginUndoAction();

	// Insert base indentation (+ extra indent if needed).
	QString tabs;
	for (int i = 0; i < indent; i++)
		tabs += '\t';
	if (needsExtraIndent)
		tabs += '\t';

	insert(tabs);
	setCursorPosition(curLine, tabs.length());

	if (needsBlock)
	{
		// Determine the closing construct.
		QString closing;
		if (trimmed.endsWith("{"))
			closing = "}";
		else if (trimmed.endsWith("[") || trimmed.endsWith("@["))
			closing = "]";
		else if (head == "repeat")
			// 'repeat' is closed by 'until <condition>', so this one is a scaffold: the
			// trailing space is where the user types the condition.
			closing = "until ";
		else
			closing = "end";

		// Build the closing line.
		QString closingLine = "\n";
		for (int i = 0; i < indent; i++)
			closingLine += '\t';
		closingLine += closing;

		// Insert after the current cursor position.
		int posAfterTabs = tabs.length();
		insertAt(closingLine, curLine, posAfterTabs);

		// Keep cursor on the current line at the indentation point.
		setCursorPosition(curLine, posAfterTabs);
	}

	endUndoAction();
}

} // namespace phonometrica
