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
	m_scan_timer = new QTimer(this);
	m_scan_timer->setSingleShot(true);
	m_scan_timer->setInterval(0);
	connect(m_scan_timer, &QTimer::timeout, this, &ScriptEditor::refreshScan);
	// Connected first: whatever else a change triggers can rely on scan().
	connect(this, &QsciScintilla::textChanged, this, [this]() {
		m_scan_outdated = true;
		m_scan_timer->start();
	});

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
	m_lexer = new PhonLexer([this](std::string_view &text) -> const TokenScan & {
		const TokenScan &result = scan();
		text = documentText();
		return result;
	}, this);

	// Set the editor font on the lexer so all styles inherit it.
	auto editorFont = codeFont();

	m_lexer->setDefaultFont(editorFont);
	setLexer(m_lexer);

	for (int style = 0; style < PhonLexer::StyleCount; style++)
		m_lexer->setFont(editorFont, style);

	// Keywords, class names and section titles are bold.
	auto boldFont = editorFont;
	boldFont.setBold(true);
	m_lexer->setFont(boldFont, PhonLexer::Keyword);
	m_lexer->setFont(boldFont, PhonLexer::Type);
	m_lexer->setFont(boldFont, PhonLexer::Section);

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

	// Folding. QScintilla's own is left off: it would need a lexer of Scintilla and a margin of its own. The levels come
	// from the scan (updateFoldLevels). Lines that are hidden are shown again when something needs them (the caret, a
	// search, a change of the blocks).
	SendScintilla(SCI_SETAUTOMATICFOLD, (unsigned long) (SC_AUTOMATICFOLD_SHOW | SC_AUTOMATICFOLD_CHANGE));
	SendScintilla(SCI_FOLDDISPLAYTEXTSETSTYLE, (unsigned long) SC_FOLDDISPLAYTEXT_STANDARD);
	SendScintilla(SCI_SETFOLDFLAGS, (unsigned long) 0);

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

	// The number of hidden lines after a closed fold.
	SendScintilla(SCI_STYLESETFORE, (unsigned long) STYLE_FOLDDISPLAYTEXT, Theme::color(ThemeRole::Text3));
	SendScintilla(SCI_STYLESETBACK, (unsigned long) STYLE_FOLDDISPLAYTEXT, surface);
	{
		QFont font = codeFont();
		SendScintilla(SCI_STYLESETFONT, (unsigned long) STYLE_FOLDDISPLAYTEXT, font.family().toUtf8().constData());
		SendScintilla(SCI_STYLESETSIZEFRACTIONAL, (unsigned long) STYLE_FOLDDISPLAYTEXT, (long) (font.pointSizeF() * 100));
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

	struct Notify { ScriptEditor *editor; ~Notify() { emit editor->errorLineChanged(); } } notify{ this };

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
	emit errorLineChanged();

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
	emit errorLineChanged();
	goToLine(lineNumber);
	updateGutter();
}

void ScriptEditor::clearRunError()
{
	if (runErrorLine() < 0)
		return;

	SendScintilla(SCI_MARKERDELETEALL, (unsigned long) RUN_ERROR_MARKER);
	m_run_error_message.clear();
	emit errorLineChanged();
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
	int width = GUTTER_PADDING + FOLD_WIDTH + digits * metrics.horizontalAdvance(QLatin1Char('0'));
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
		int x = width - FOLD_WIDTH - painter.fontMetrics().horizontalAdvance(number);
		painter.drawText(x, baseline, number);

		// The fold sign, when the mouse is over the gutter, and always for a closed fold.
		const bool folded = isFolded(line);
		if ((folded || m_gutter_hovered) && canFold(line))
		{
			painter.save();
			painter.setRenderHint(QPainter::Antialiasing);
			painter.setPen(QPen(line == m_hovered_fold ? Theme::color(ThemeRole::Text) : folded ? current : quiet, 1.4,
			                    Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			const qreal cx = width - FOLD_WIDTH / 2.0, cy = top + height / 2.0;
			if (folded)
				painter.drawPolyline(QPolygonF({ { cx - 1.7, cy - 3.5 }, { cx + 1.8, cy }, { cx - 1.7, cy + 3.5 } }));
			else
				painter.drawPolyline(QPolygonF({ { cx - 3.5, cy - 1.7 }, { cx, cy + 1.8 }, { cx + 3.5, cy - 1.7 } }));
			painter.restore();
		}
	}
}


// ─────────────────────────────────────────────────
//  Structure of the script and folding
// ─────────────────────────────────────────────────

std::string_view ScriptEditor::documentText() const
{
	auto length = (size_t) SendScintilla(SCI_GETLENGTH);
	auto *data = static_cast<const char *>(SendScintillaPtrResult(SCI_GETCHARACTERPOINTER));
	return data ? std::string_view(data, length) : std::string_view();
}

const TokenScan &ScriptEditor::scan()
{
	if (m_scan_outdated)
	{
		m_scan = scan_script(documentText());
		m_scan_outdated = false;
		m_levels_outdated = true;
	}
	return m_scan;
}

void ScriptEditor::refreshScan()
{
	m_scan_timer->stop();
	updateFoldLevels();
	// A class that is new or has been renamed: its name may appear anywhere.
	if (m_lexer->setDeclaredClasses(scan()))
		recolor();
	updateGutter();
	emit scanChanged();
}

void ScriptEditor::updateFoldLevels()
{
	const auto &lines = scan().lines;
	if (!m_levels_outdated)
		return;
	m_levels_outdated = false;
	int count = std::min((int) lines.size(), this->lines());
	for (int i = 0; i < count; i++)
	{
		long level = SC_FOLDLEVELBASE + std::min(lines[size_t(i)].level, 1000);
		if (lines[size_t(i)].header)
			level |= SC_FOLDLEVELHEADERFLAG;
		if (SendScintilla(SCI_GETFOLDLEVEL, (unsigned long) i) != level)
			SendScintilla(SCI_SETFOLDLEVEL, (unsigned long) i, level);
	}
}

int ScriptEditor::errorLine() const
{
	int line = runErrorLine();
	return line >= 0 ? line : m_error_line - 1;
}

bool ScriptEditor::canFold(int line)
{
	const auto &lines = scan().lines;
	return line >= 0 && line < (int) lines.size() && lines[size_t(line)].header;
}

bool ScriptEditor::isFolded(int line) const
{
	return !SendScintilla(SCI_GETFOLDEXPANDED, (unsigned long) line);
}

void ScriptEditor::setFolded(int line, bool folded)
{
	updateFoldLevels();
	if (!canFold(line) || isFolded(line) == folded)
		return;
	if (folded)
	{
		int last = (int) SendScintilla(SCI_GETLASTCHILD, (unsigned long) line, (long) -1);
		// The caret does not stay in lines that cannot be seen.
		int caret_line, caret_index;
		getCursorPosition(&caret_line, &caret_index);
		if (caret_line > line && caret_line <= last)
			SendScintilla(SCI_GOTOPOS, (unsigned long) SendScintilla(SCI_GETLINEENDPOSITION, (unsigned long) line));
		int count = last - line;
		QByteArray label = (count == 1 ? tr("\u2026 1 line") : tr("\u2026 %1 lines").arg(count)).toUtf8();
		SendScintilla(SCI_TOGGLEFOLDSHOWTEXT, (unsigned long) line, label.constData());
	}
	else
	{
		SendScintilla(SCI_FOLDLINE, (unsigned long) line, (long) SC_FOLDACTION_EXPAND);
	}
	updateGutter();
}

void ScriptEditor::toggleFoldAtCaret()
{
	updateFoldLevels();
	int line, index;
	getCursorPosition(&line, &index);
	if (!canFold(line))
		line = (int) SendScintilla(SCI_GETFOLDPARENT, (unsigned long) line);
	if (line >= 0)
		setFolded(line, !isFolded(line));
}

void ScriptEditor::foldFunctions()
{
	// The methods too, but not the classes, whose methods would be hidden.
	const TokenScan current = scan();
	for (const auto &item : current.outline)
	{
		if (item.kind == OutlineKind::Function || item.kind == OutlineKind::Method)
			setFolded(item.line, true);
	}
	SendScintilla(SCI_SCROLLCARET);
}

void ScriptEditor::unfoldAll()
{
	SendScintilla(SCI_FOLDALL, (unsigned long) SC_FOLDACTION_EXPAND);
	SendScintilla(SCI_SCROLLCARET);
	updateGutter();
}

int ScriptEditor::foldSignAt(const QPoint &pos)
{
	const int width = marginWidth(NUMBER_MARGIN);
	if (pos.x() < width - FOLD_WIDTH || pos.x() >= width || pos.y() < 0)
		return -1;
	int height = std::max(1, (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) 0));
	long visible = SendScintilla(SCI_GETFIRSTVISIBLELINE) + pos.y() / height;
	int line = (int) SendScintilla(SCI_DOCLINEFROMVISIBLE, (unsigned long) visible);
	// Below the last line, Scintilla gives the last one.
	if (SendScintilla(SCI_VISIBLEFROMDOCLINE, (unsigned long) line) != visible)
		return -1;
	return canFold(line) ? line : -1;
}

void ScriptEditor::mouseMoveEvent(QMouseEvent *e)
{
	QPoint pos = e->position().toPoint();
	bool hovered = pos.x() < marginWidth(NUMBER_MARGIN) && !(e->buttons() & Qt::LeftButton);
	int fold = hovered ? foldSignAt(pos) : -1;
	if (hovered != m_gutter_hovered || fold != m_hovered_fold)
	{
		m_gutter_hovered = hovered;
		m_hovered_fold = fold;
		updateGutter();
	}
	QsciScintilla::mouseMoveEvent(e);
}

bool ScriptEditor::viewportEvent(QEvent *e)
{
	if (e->type() == QEvent::Leave && m_gutter_hovered)
	{
		m_gutter_hovered = false;
		m_hovered_fold = -1;
		updateGutter();
	}
	return QsciScintilla::viewportEvent(e);
}

void ScriptEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
	// Two quick clicks on a fold sign are two clicks.
	if (e->button() == Qt::LeftButton && foldSignAt(e->position().toPoint()) >= 0)
	{
		mousePressEvent(e);
		return;
	}
	QsciScintilla::mouseDoubleClickEvent(e);
}


// ─────────────────────────────────────────────────
//  Comments and indentation
// ─────────────────────────────────────────────────

QString ScriptEditor::indentation(int line) const
{
	QString s = text(line);
	int n = 0;
	while (n < s.size() && (s[n] == QLatin1Char('\t') || s[n] == QLatin1Char(' ')))
		n++;
	return s.left(n);
}

void ScriptEditor::setIndentation(int line, const QString &space)
{
	QString current = indentation(line);
	if (current == space)
		return;
	// Replacing the target leaves the caret where it is in the text.
	long start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) line);
	SendScintilla(SCI_SETTARGETSTART, (unsigned long) start);
	SendScintilla(SCI_SETTARGETEND, (unsigned long) (start + current.size()));
	QByteArray bytes = space.toLatin1();
	SendScintilla(SCI_REPLACETARGET, (unsigned long) bytes.size(), bytes.constData());
}

QString ScriptEditor::indentationUnit(const QString &reference) const
{
	// The sign that starts the line of reference or, if it is not indented, most lines of the script.
	int spaces = reference.startsWith(QLatin1Char(' ')) ? 1 : 0;
	if (reference.isEmpty())
	{
		for (int i = 0; i < lines() && i < (int) m_scan.lines.size(); i++)
		{
			if (m_scan.lines[size_t(i)].verbatim)
				continue;
			char first = (char) SendScintilla(SCI_GETCHARAT, SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) i));
			spaces += first == ' ' ? 1 : first == '\t' ? -1 : 0;
		}
	}
	return spaces > 0 ? QString(TAB_WIDTH, QLatin1Char(' ')) : QStringLiteral("\t");
}

QString ScriptEditor::shifted(const QString &space, int steps) const
{
	QString result = space;
	for (; steps > 0; steps--)
		result += indentationUnit(space);
	for (; steps < 0 && !result.isEmpty(); steps++)
	{
		if (result.endsWith(QLatin1Char('\t')))
			result.chop(1);
		else
			for (int i = 0; i < TAB_WIDTH && result.endsWith(QLatin1Char(' ')); i++)
				result.chop(1);
	}
	return result;
}

QString ScriptEditor::expectedIndentation(int line)
{
	const auto &current = scan().lines;
	// Aligned with the line where its block starts.
	int block = current[size_t(line)].closes;
	if (block >= 0)
		return indentation(m_scan.blocks[size_t(block)].first_line);
	// Otherwise relative to the line above, so that a script that is indented differently stays as it is.
	for (int i = line - 1; i >= 0; i--)
	{
		if (!current[size_t(i)].verbatim && !text(i).trimmed().isEmpty())
			return shifted(indentation(i), current[size_t(line)].indent - current[size_t(i)].indent);
	}
	return shifted(QString(), current[size_t(line)].indent);
}

void ScriptEditor::reindent()
{
	auto [first, last] = selectedLines();
	if (!hasSelectedText())
	{
		first = 0;
		last = lines() - 1;
	}
	const TokenScan current = scan();
	const QString unit = indentationUnit();
	beginUndoAction();
	for (int i = first; i <= last && i < (int) current.lines.size(); i++)
	{
		const auto &line = current.lines[size_t(i)];
		if (!line.verbatim)
			setIndentation(i, text(i).trimmed().isEmpty() ? QString() : unit.repeated(line.indent));
	}
	endUndoAction();
}

void ScriptEditor::toggleComment()
{
	auto [first, last] = selectedLines();
	int line_from, index_from, line_to, index_to;
	getSelection(&line_from, &index_from, &line_to, &index_to);
	// A selection of whole lines ends at the start of the next one.
	if (last > first && index_to == 0)
		last--;

	bool all_comments = true, blank = true;
	QString common;
	for (int i = first; i <= last; i++)
	{
		QString s = text(i).trimmed();
		if (s.isEmpty())
			continue;
		all_comments = all_comments && s.startsWith(QLatin1Char('#'));
		QString space = indentation(i);
		if (blank)
			common = space;
		int n = 0;
		while (n < common.size() && n < space.size() && common[n] == space[n])
			n++;
		common.truncate(n);
		blank = false;
	}
	if (blank)
		return;

	beginUndoAction();
	for (int i = first; i <= last; i++)
	{
		QString s = text(i);
		if (s.trimmed().isEmpty())
			continue;
		long start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) i);
		if (all_comments)
		{
			int n = (int) indentation(i).size();
			SendScintilla(SCI_DELETERANGE, (unsigned long) (start + n), (long) (s.mid(n).startsWith(QLatin1String("# ")) ? 2 : 1));
		}
		else
		{
			SendScintilla(SCI_INSERTTEXT, (unsigned long) (start + common.size()), "# ");
		}
	}
	endUndoAction();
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
	if (e->button() == Qt::LeftButton)
	{
		int line = foldSignAt(e->position().toPoint());
		if (line >= 0)
		{
			setFolded(line, !isFolded(line));
			e->accept();
			return;
		}
	}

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
		// The word is already complete (`then`): there is nothing to accept, and Enter starts a new line.
		if (isListActive())
		{
			QByteArray choice((int) SendScintilla(SCI_AUTOCGETCURRENTTEXT, (unsigned long) 0, (const char *) nullptr) + 1, '\0');
			SendScintilla(SCI_AUTOCGETCURRENTTEXT, (unsigned long) 0, choice.data());
			long caret = SendScintilla(SCI_GETCURRENTPOS);
			long start = SendScintilla(SCI_WORDSTARTPOSITION, (unsigned long) caret, (long) 1);
			std::string_view typed = documentText().substr(size_t(start), size_t(caret - start));
			if (typed == choice.constData())
				SendScintilla(SCI_AUTOCCANCEL);
		}
		// If the autocompletion popup is visible, let Scintilla accept the selection.
		if (isListActive())
		{
			QsciScintilla::keyPressEvent(e);
			return;
		}

		if (!(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && !isReadOnly())
		{
			insertNewLine();
			e->accept();
			return;
		}
	}

	QsciScintilla::keyPressEvent(e);

	if (!e->text().isEmpty() && e->text().at(0).isPrint() && !isReadOnly())
		alignTypedLine();
}

void ScriptEditor::insertNewLine()
{
	m_aligned_line = -1;
	beginUndoAction();
	if (hasSelectedText())
		removeSelectedText();

	int line, index;
	getCursorPosition(&line, &index);
	const QString before = text(line).left(index);
	const QString after = text(line).mid(index).trimmed();

	// At the start of a line, the line moves down as it is.
	if (before.trimmed().isEmpty() && !after.isEmpty())
	{
		insertAt(QStringLiteral("\n"), line, 0);
		setCursorPosition(line + 1, index);
		ensureCursorVisible();
		endUndoAction();
		return;
	}

	SendScintilla(SCI_NEWLINE);
	const int next = line + 1;
	scan();
	if (m_scan.lines[size_t(next)].verbatim)
	{
		// In a string or a comment that spans several lines.
		if (after.isEmpty() || !before.trimmed().isEmpty())
			setIndentation(next, indentation(line));
		SendScintilla(SCI_GOTOPOS, (unsigned long) (SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) next)
		                                            + indentation(next).size()));
		endUndoAction();
		return;
	}

	// White space alone on a line is of no use.
	if (before.trimmed().isEmpty())
	{
		QString expected = expectedIndentation(next);
		setIndentation(line, QString());
		setIndentation(next, expected);
		setCursorPosition(next, (int) expected.size());
		ensureCursorVisible();
		endUndoAction();
		return;
	}

	const int opened = m_scan.lines[size_t(line)].opens;
	QString closing; // the lines to add after the new one
	bool split = false;
	if (opened >= 0)
	{
		const auto &blocks = m_scan.blocks;
		const ScanBlock &block = blocks[size_t(opened)];
		const QString space = indentation(block.first_line);
		if (after.isEmpty() && !block.closed)
		{
			auto closer = [](char bracket) { return QString(QLatin1Char(bracket == '(' ? ')' : bracket == '[' ? ']' : '}')); };
			// `until` is followed by a condition, which is left to write.
			QString word = block.kind == BlockKind::Bracket ? closer(block.bracket)
			             : block.kind == BlockKind::Repeat ? QStringLiteral("until ") : QStringLiteral("end");
			// The brackets that contain the block: `apply(function(x)` is closed by `end)`.
			for (int i = opened - 1; i >= 0 && blocks[size_t(i)].line == block.line; i--)
			{
				if (blocks[size_t(i)].kind == BlockKind::Bracket && !blocks[size_t(i)].closed)
					word += closer(blocks[size_t(i)].bracket);
			}
			// A bracket that is not the last sign of the line is more likely to be closed on it later.
			if (block.kind != BlockKind::Bracket || before.trimmed().endsWith(QLatin1Char(block.bracket)))
				closing = space + word;
		}
		else if (!after.isEmpty() && m_scan.lines[size_t(next)].closes == opened)
		{
			split = true;
		}
	}

	if (split)
	{
		// Enter between `[` and `]`, or before `end`: the closing sign goes on a line of its own.
		QString closing_space = indentation(m_scan.blocks[size_t(opened)].first_line);
		setIndentation(next, closing_space);
		insertAt(QStringLiteral("\n"), next, 0);
		scan();
	}

	QString space = expectedIndentation(next);
	setIndentation(next, space);
	if (!closing.isEmpty())
		insertAt(QStringLiteral("\n") + closing, next, (int) space.size());
	setCursorPosition(next, (int) space.size());
	ensureCursorVisible();
	endUndoAction();
}

void ScriptEditor::alignTypedLine()
{
	int line, index;
	getCursorPosition(&line, &index);
	const QString before = text(line).left(index);
	const QString word = before.trimmed();

	// The word goes on: it did not close anything.
	if (line == m_aligned_line && !word.isEmpty())
	{
		if (word.back().isLetterOrNumber() || word.back() == QLatin1Char('_'))
		{
			m_aligned_line = -1;
			if (scan().lines[size_t(line)].closes < 0)
			{
				setIndentation(line, m_former_indentation);
				return;
			}
		}
	}

	static const QStringList WORDS = { QStringLiteral("end"), QStringLiteral("else"), QStringLiteral("elsif"),
		QStringLiteral("catch"), QStringLiteral("finally"), QStringLiteral("until"), QStringLiteral(")"), QStringLiteral("]"),
		QStringLiteral("}") };
	if (!WORDS.contains(word) || !before.endsWith(word))
		return;
	const auto &lines = scan().lines;
	if (line >= (int) lines.size() || lines[size_t(line)].closes < 0 || lines[size_t(line)].verbatim)
		return;
	QString space = expectedIndentation(line);
	if (space != indentation(line))
	{
		// The list of completions would complete the word from its former place.
		SendScintilla(SCI_AUTOCCANCEL);
		m_former_indentation = indentation(line);
		m_aligned_line = line;
		setIndentation(line, space);
	}
}

} // namespace phonometrica
