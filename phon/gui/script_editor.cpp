// Phonometrica — implementation of script_editor.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <QKeyEvent>
#include <QApplication>
#include <QTimer>
#include <QMenu>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QToolTip>
#include <QHelpEvent>
#include <QRegularExpression>
#include <phon/application/settings.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/completion_popup.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/rename_dialog.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_help.hpp>
#include <phon/gui/script_hints.hpp>
#include <phon/gui/phon_lexer.hpp>
#include <QPainter>
#include <QPaintEvent>
#include <QLabel>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
#include <algorithm>
#include <cctype>
#include <string>
#include <phon/gui/font_helpers.hpp>
#include <phon/runtime.hpp>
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
		m_names_outdated = true;
		m_revision++;
		m_scan_timer->start();
		followBreakpoints();
	});

	setupEditor();

	// Restarted on every text change, so that the script is only checked once the typing settles.
	m_parse_timer = new QTimer(this);
	m_parse_timer->setSingleShot(true);
	m_parse_timer->setInterval(PARSE_DEBOUNCE_MS);
	connect(m_parse_timer, &QTimer::timeout, this, &ScriptEditor::runBackgroundParse);

	m_occurrence_timer = new QTimer(this);
	m_occurrence_timer->setSingleShot(true);
	m_occurrence_timer->setInterval(OCCURRENCE_MS);
	connect(m_occurrence_timer, &QTimer::timeout, this, &ScriptEditor::updateOccurrences);
	connect(this, &QsciScintilla::cursorPositionChanged, m_occurrence_timer, qOverload<>(&QTimer::start));
	connect(this, &QsciScintilla::selectionChanged, this, [this]() {
		if (!m_matches.empty())
			emit searchChanged();
	});

	// Notify the view on text changes.
	connect(this, &QsciScintilla::textChanged, this, &ScriptEditor::contentModified);

	m_typing_timer = new QTimer(this);
	m_typing_timer->setSingleShot(true);
	m_typing_timer->setInterval(TYPING_MS);
	connect(m_typing_timer, &QTimer::timeout, this, &ScriptEditor::endTyping);

	// Restart the debounce on every text change. The underlined parts move with the text in the meantime.
	connect(this, &QsciScintilla::textChanged, this, [this]() {
		m_parse_timer->start();
		m_start_error.reset();
		if (m_start_check)
		{
			m_start_check = false;
			if (!m_error_checking_active)
				updateProblems();
		}
		if (hasFocus())
		{
			int index;
			getCursorPosition(&m_typed_line, &index);
			m_typing_timer->start();
		}
	});
	connect(this, &QsciScintilla::cursorPositionChanged, this, [this](int line, int) {
		if (m_typed_line >= 0 && line != m_typed_line)
			endTyping();
	});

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

	// The list of names only follows the keys that are typed: it goes away when anything else moves the caret or the text.
	connect(this, &QsciScintilla::textChanged, this, [this]() {
		if (!m_in_key)
			hidePopup();
	});
	// Scintilla announces the moves of the caret later, those of the keys included.
	connect(this, &QsciScintilla::cursorPositionChanged, this, [this]() {
		if (SendScintilla(SCI_GETCURRENTPOS) != m_popup_caret)
			hidePopup();
	});
	auto follow = [this]() {
		if (!m_in_key && m_popup && m_popup->isVisible())
			showPopup(Completion(m_popup->completion()));
	};
	connect(verticalScrollBar(), &QScrollBar::valueChanged, this, follow);
	connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, follow);

	connect(this, &QsciScintillaBase::SCN_MODIFIED, this,
	        [this](int pos, int type, const char *, int length, int, int, int, int, int, int) {
		if (type & (SC_MOD_INSERTTEXT | SC_MOD_DELETETEXT))
		{
			moveFields(pos, length, type & SC_MOD_INSERTTEXT);
			movePairs(pos, length, type & SC_MOD_INSERTTEXT);
		}
	});
	connect(this, &QsciScintilla::cursorPositionChanged, this, [this]() {
		if (!m_in_key)
			leavePairs();
	});
	connect(this, &QsciScintilla::cursorPositionChanged, this, [this](int line, int) {
		if (m_field < 0)
			return;
		auto line_of = [this](long pos) { return (int) SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) pos); };
		if (line < line_of(m_fields.front().start) || line > line_of(m_fields.back().end))
			endTemplate();
	});
}

ScriptEditor::~ScriptEditor()
{
	ScriptWorkspace::instance().remove(this);
}

void ScriptEditor::setRuntime(Runtime *rt)
{
	m_runtime = rt;
	ScriptWorkspace::instance().setRuntime(rt);
	ScriptWorkspace::instance().add(this);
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
	for (int marker : { RUN_ERROR_MARKER, PAUSED_MARKER, CALLER_MARKER })
		SendScintilla(SCI_MARKERDEFINE, (unsigned long) marker, (long) SC_MARK_BACKGROUND);
	SendScintilla(SCI_MARKERDEFINE, (unsigned long) BREAKPOINT_MARKER, (long) SC_MARK_EMPTY);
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
	SendScintilla(SCI_INDICSETSTYLE, (unsigned long) HINT_INDICATOR, (unsigned long) INDIC_DOTS);
	for (int indicator : { OCCURRENCE_INDICATOR, MATCH_INDICATOR })
	{
		SendScintilla(SCI_INDICSETSTYLE, (unsigned long) indicator, (unsigned long) INDIC_STRAIGHTBOX);
		SendScintilla(SCI_INDICSETUNDER, (unsigned long) indicator, 1l);
	}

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

	// The line where a run failed, and those of a script that is paused: a colour, faint, over the page.
	auto set_tint = [&](int marker, ThemeRole role, double t) {
		const QColor c = Theme::color(role);
		SendScintilla(SCI_MARKERSETBACK, (unsigned long) marker, QColor(int(surface.red() * (1 - t) + c.red() * t),
		                                                              int(surface.green() * (1 - t) + c.green() * t),
		                                                              int(surface.blue() * (1 - t) + c.blue() * t)));
	};
	set_tint(RUN_ERROR_MARKER, ThemeRole::Error, Theme::isDark() ? 0.20 : 0.12);
	set_tint(PAUSED_MARKER, ThemeRole::Accent, Theme::isDark() ? 0.26 : 0.24);
	set_tint(CALLER_MARKER, ThemeRole::Text2, Theme::isDark() ? 0.20 : 0.13);

	// The number of hidden lines after a closed fold.
	SendScintilla(SCI_STYLESETFORE, (unsigned long) STYLE_FOLDDISPLAYTEXT, Theme::color(ThemeRole::Text3));
	SendScintilla(SCI_STYLESETBACK, (unsigned long) STYLE_FOLDDISPLAYTEXT, surface);
	{
		QFont font = codeFont();
		// With a text, the first argument must be an uintptr_t: on Windows, an unsigned long is shorter and the call is ambiguous.
		SendScintilla(SCI_STYLESETFONT, (uintptr_t) STYLE_FOLDDISPLAYTEXT, font.family().toUtf8().constData());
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
	SendScintilla(SCI_INDICSETFORE, (unsigned long) HINT_INDICATOR, Theme::color(ThemeRole::Text2));

	// The uses of the name at the caret, and the matches of a search.
	SendScintilla(SCI_INDICSETFORE, (unsigned long) OCCURRENCE_INDICATOR, text);
	SendScintilla(SCI_INDICSETALPHA, (unsigned long) OCCURRENCE_INDICATOR, Theme::isDark() ? 34l : 22l);
	SendScintilla(SCI_INDICSETOUTLINEALPHA, (unsigned long) OCCURRENCE_INDICATOR, Theme::isDark() ? 60l : 45l);
	SendScintilla(SCI_INDICSETFORE, (unsigned long) MATCH_INDICATOR, Theme::color(ThemeRole::Warning));
	SendScintilla(SCI_INDICSETALPHA, (unsigned long) MATCH_INDICATOR, 60l);
	SendScintilla(SCI_INDICSETOUTLINEALPHA, (unsigned long) MATCH_INDICATOR, 130l);
}

void ScriptEditor::runBackgroundParse()
{
	// Cheap no-op when no runtime is available yet (the editor can be
	// instantiated before ScriptView wires the runtime in).
	if (!m_runtime) return;

	// A script that runs processes the events of the interface now and then.
	if (m_runtime->is_running())
	{
		m_parse_timer->start();
		return;
	}
	updateProblems();
}


// ─────────────────────────────────────────────────
//  Errors
// ─────────────────────────────────────────────────

void ScriptEditor::setChecker(Checker checker)
{
	m_checker = std::move(checker);
	scheduleCheck();
}

void ScriptEditor::scheduleCheck()
{
	m_parse_timer->start();
}

void ScriptEditor::updateProblems()
{
	m_found.clear();
	if (m_error_checking_active || m_start_check)
	{
		auto utf8 = text().toUtf8();
		String source(utf8.constData(), intptr_t(utf8.size()));
		for (auto &d : m_checker ? m_checker(source) : m_runtime->check(source))
			m_found << makeProblem(d);
		if (m_start_error)
		{
			auto next = std::find_if(m_found.begin(), m_found.end(), [this](const ScriptProblem &p) {
				return p.line > m_start_error->line || (p.line == m_start_error->line && p.column > m_start_error->column);
			});
			m_found.insert(next, *m_start_error);
		}
	}
	if (m_error_checking_active && m_script_hints_active)
	{
		QVector<ScriptProblem> hints;
		for (auto &h : script_hints(ScriptWorkspace::instance(), names(), documentText(), file()))
		{
			ScriptProblem p;
			p.hint = true;
			p.line = (int) SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) h.pos);
			p.column = int(h.pos - SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) p.line));
			p.length = int(h.length);
			p.message = h.message;
			// A line that has an error may not be what the author meant.
			if (std::none_of(m_found.begin(), m_found.end(), [&p](const ScriptProblem &e) { return e.line == p.line; }))
				hints << p;
		}
		m_found << hints;
		std::stable_sort(m_found.begin(), m_found.end(), [](const ScriptProblem &a, const ScriptProblem &b) {
			return a.line != b.line ? a.line < b.line : a.column < b.column;
		});
	}
	showProblems(m_typed_line < 0);
}

ScriptProblem ScriptEditor::makeProblem(const ScriptDiagnostic &d) const
{
	auto toQString = [](const std::string &s) { return QString::fromUtf8(s.data(), (qsizetype) s.size()); };
	ScriptProblem p;
	p.line = std::max(0, int(d.line) - 1);
	p.column = std::max(0, int(d.column));
	p.length = int(d.length);
	p.category = toQString(d.category);
	p.message = toQString(d.message);
	p.suggestion = toQString(d.suggestion);
	p.undeclared = d.undeclared;
	p.module_file = toQString(d.module_file);
	p.module_line = int(d.module_line);
	auto text = documentText();
	long from = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) p.line) + p.column;
	if (from >= 0 && p.length > 0 && size_t(from + p.length) <= text.size())
		p.name = QString::fromUtf8(text.data() + from, p.length);
	return p;
}

bool ScriptEditor::showStartErrors(const ScriptDiagnostic &error)
{
	m_typed_line = -1;
	m_typing_timer->stop();
	m_start_check = true;
	m_start_error.reset();
	updateProblems();

	const ScriptProblem problem = makeProblem(error);
	const bool found = std::any_of(m_problems.begin(), m_problems.end(), [&problem](const ScriptProblem &p) {
		if (problem.module_file.isEmpty())
			return !p.hint && p.line == problem.line && p.column == problem.column;
		return p.module_file == problem.module_file && p.module_line == problem.module_line;
	});
	if (found)
		return true;
	if (!problem.module_file.isEmpty() || error.line <= 0)
		return false;
	m_start_error = problem;
	updateProblems();
	return true;
}

void ScriptEditor::clearStartErrors()
{
	if (!m_start_check)
		return;
	m_start_check = false;
	m_start_error.reset();
	updateProblems();
}

void ScriptEditor::endTyping()
{
	m_typed_line = -1;
	m_typing_timer->stop();
	// Otherwise, the text will be checked in a moment.
	if (!m_parse_timer->isActive())
		showProblems(true);
}

void ScriptEditor::showProblems(bool all)
{
	QVector<ScriptProblem> shown;
	for (auto &p : m_found)
	{
		// The errors that were shown stay, even if lines are added above them.
		bool known = std::any_of(m_problems.begin(), m_problems.end(), [this, &p](const ScriptProblem &q) {
			return q.message == p.message && (q.line == p.line || p.line != m_typed_line);
		});
		if (all || known)
			shown << p;
	}

	// The text may have been replaced: the underlined parts are drawn again even if the errors are the same.
	clearIndicators();
	for (auto &p : shown)
	{
		auto [from, to] = problemRange(p);
		underline(from, to, p.hint);
	}

	if (shown == m_problems)
		return;
	m_problems = shown;
	updateGutter();
	emit errorLineChanged();
	emit problemsChanged();
}

std::pair<long, long> ScriptEditor::problemRange(const ScriptProblem &problem) const
{
	const long start = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) problem.line);
	const long end = SendScintilla(SCI_GETLINEENDPOSITION, (unsigned long) problem.line);
	long from = std::min(start + problem.column, end);
	long to = std::min(from + std::max(problem.length, 1), end);
	if (problem.length <= 1 && from < end)
		to = std::max(to, std::min(end, (long) SendScintilla(SCI_WORDENDPOSITION, (unsigned long) from, 1L)));
	// At the end of a line, or in the space after its text: the last word of the line.
	auto blank = [this](long pos) { long c = SendScintilla(SCI_GETCHARAT, (unsigned long) pos); return c == ' ' || c == '\t' || c == '\r'; };
	if (from >= end)
	{
		to = end;
		while (to > start && blank(to - 1))
			to--;
		if (to > start)
			from = std::min(to - 1, (long) SendScintilla(SCI_WORDSTARTPOSITION, (unsigned long) to, 1L));
		else
			from = to;
	}
	return { from, to };
}

void ScriptEditor::clearIndicators()
{
	long total = SendScintilla(SCI_GETTEXTLENGTH);
	if (total > 0)
	{
		for (int indicator : { ERROR_INDICATOR, HINT_INDICATOR })
		{
			SendScintilla(SCI_SETINDICATORCURRENT, (unsigned long) indicator);
			SendScintilla(SCI_INDICATORCLEARRANGE, (unsigned long) 0, total);
		}
	}
}

void ScriptEditor::underline(long from, long to, bool hint)
{
	if (to <= from)
		return;
	SendScintilla(SCI_SETINDICATORCURRENT, (unsigned long) (hint ? HINT_INDICATOR : ERROR_INDICATOR));
	SendScintilla(SCI_INDICATORFILLRANGE, (unsigned long) from, to - from);
}

QString ScriptEditor::problemsAt(long pos) const
{
	QStringList texts;
	for (auto &p : m_problems)
	{
		auto [from, to] = problemRange(p);
		if (pos < from || pos >= to)
			continue;
		QString text = p.text();
		if (!p.suggestion.isEmpty())
			text += QLatin1Char('\n') + tr("Did you mean \u201C%1\u201D?").arg(p.suggestion);
		if (const auto key = CommandRegistry::keyText("script.correct_error"); !key.isEmpty() && !corrections(p).isEmpty())
			text += QLatin1Char('\n') + tr("%1 to correct it").arg(key);
		texts << text;
	}
	return texts.join(QStringLiteral("\n\n"));
}

bool ScriptEditor::goToNextProblem(bool forward)
{
	// Those that have just appeared are included: the user asks for them.
	if (m_typed_line >= 0)
		endTyping();
	if (m_problems.isEmpty())
		return false;

	const long caret = SendScintilla(SCI_GETCURRENTPOS);
	const ScriptProblem *target = nullptr;
	if (forward)
	{
		for (auto &p : m_problems)
			if (!target && problemRange(p).first > caret)
				target = &p;
	}
	else
	{
		for (auto &p : m_problems)
			if (problemRange(p).first < caret)
				target = &p;
	}
	goToProblem(target ? *target : forward ? m_problems.first() : m_problems.last());
	return true;
}

void ScriptEditor::goToProblem(const ScriptProblem &problem)
{
	const long from = problemRange(problem).first;
	ensureLineVisible(problem.line); // and unfold it
	SendScintilla(SCI_GOTOPOS, (unsigned long) from);
	ensureCursorVisible();
	setFocus();
}

QVector<ScriptCorrection> ScriptEditor::corrections(const ScriptProblem &problem)
{
	QVector<ScriptCorrection> result;
	if (!problem.suggestion.isEmpty() && !problem.name.isEmpty())
		result << ScriptCorrection{ tr("Change to %1").arg(problem.suggestion), problem.suggestion, false };
	if (problem.undeclared && !problem.name.isEmpty())
		result << ScriptCorrection{ tr("Declare with var"), QStringLiteral("var "), true };
	return result;
}

bool ScriptEditor::correct(const ScriptProblem &problem, const ScriptCorrection &correction)
{
	const QByteArray name = problem.name.toUtf8();
	const long from = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) problem.line) + problem.column;
	auto text = documentText();
	if (name.isEmpty() || from < 0 || size_t(from + name.size()) > text.size() ||
	    text.substr(size_t(from), size_t(name.size())) != std::string_view(name.constData(), size_t(name.size())))
		return false;

	const QByteArray replacement = correction.text.toUtf8();
	hidePopup();
	ensureLineVisible(problem.line);
	SendScintilla(SCI_SETTARGETSTART, (unsigned long) from);
	SendScintilla(SCI_SETTARGETEND, (unsigned long) (from + (correction.insert ? 0 : name.size())));
	SendScintilla(SCI_REPLACETARGET, (uintptr_t) replacement.size(), replacement.constData());
	SendScintilla(SCI_GOTOPOS, (unsigned long) (from + replacement.size() + (correction.insert ? name.size() : 0)));
	setFocus();
	// Show the effect at once.
	m_typed_line = -1;
	m_typing_timer->stop();
	runBackgroundParse();
	return true;
}

void ScriptEditor::correctAtCaret()
{
	if (m_parse_timer->isActive())
	{
		m_parse_timer->stop();
		runBackgroundParse();
	}
	if (m_typed_line >= 0)
		endTyping();

	int line, index;
	getCursorPosition(&line, &index);
	const long caret = SendScintilla(SCI_GETCURRENTPOS);
	const ScriptProblem *target = nullptr;
	for (auto &p : m_problems)
	{
		if (p.line != line || corrections(p).isEmpty())
			continue;
		auto [from, to] = problemRange(p);
		if (!target || (caret >= from && caret <= to))
			target = &p;
	}
	const QPoint below((int) SendScintilla(SCI_POINTXFROMPOSITION, (unsigned long) 0, caret),
	                   (int) SendScintilla(SCI_POINTYFROMPOSITION, (unsigned long) 0, caret) +
	                       (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) line));
	if (!target)
	{
		QToolTip::showText(viewport()->mapToGlobal(below), tr("No correction to suggest on this line"), this);
		return;
	}

	const ScriptProblem problem = *target;
	const auto choices = corrections(problem);
	if (choices.size() == 1)
	{
		correct(problem, choices.first());
		return;
	}
	QMenu menu(this);
	for (auto &choice : choices)
		menu.addAction(choice.label, this, [this, problem, choice]() { correct(problem, choice); });
	menu.setActiveAction(menu.actions().first());
	menu.exec(viewport()->mapToGlobal(below));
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

std::set<int> ScriptEditor::breakpoints() const
{
	std::set<int> result;
	for (long line = 0;; line++)
	{
		line = SendScintilla(SCI_MARKERNEXT, (unsigned long) line, (long) (1 << BREAKPOINT_MARKER));
		if (line < 0)
			return result;
		result.insert(int(line) + 1);
	}
}

void ScriptEditor::setBreakpoints(const std::set<int> &breakpoints)
{
	if (breakpoints != this->breakpoints())
	{
		SendScintilla(SCI_MARKERDELETEALL, (unsigned long) BREAKPOINT_MARKER);
		for (int line : breakpoints)
			if (line >= 1 && line <= lines())
				SendScintilla(SCI_MARKERADD, (unsigned long) (line - 1), (long) BREAKPOINT_MARKER);
	}
	followBreakpoints();
}

void ScriptEditor::followBreakpoints()
{
	auto current = breakpoints();
	if (current == m_breakpoints)
		return;
	m_breakpoints = std::move(current);
	updateGutter();
	emit breakpointsChanged();
}

void ScriptEditor::toggleBreakpoint(int lineNumber)
{
	auto points = breakpoints();
	if (points.erase(lineNumber) == 0)
	{
		if (const auto statements = m_statement_lines ? m_statement_lines() : std::nullopt)
		{
			auto next = statements->lower_bound(lineNumber);
			if (next == statements->end())
			{
				const long pos = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) (lineNumber - 1));
				QToolTip::showText(viewport()->mapToGlobal(pointBelow(pos)), tr("There is no statement at this line or after it"), this);
				return;
			}
			lineNumber = *next;
		}
		// The next statement may already have one.
		points.insert(lineNumber);
	}
	setBreakpoints(points);
}

void ScriptEditor::adjustBreakpoints()
{
	const auto points = breakpoints();
	const auto statements = !points.empty() && m_statement_lines ? m_statement_lines() : std::nullopt;
	if (!statements)
		return;
	std::set<int> result;
	for (int line : points)
		if (auto next = statements->lower_bound(line); next != statements->end())
			result.insert(*next);
	setBreakpoints(result);
}

void ScriptEditor::showPausedLine(int lineNumber, bool innermost)
{
	SendScintilla(SCI_MARKERDELETEALL, (unsigned long) PAUSED_MARKER);
	SendScintilla(SCI_MARKERDELETEALL, (unsigned long) CALLER_MARKER);
	if (lineNumber >= 1 && lineNumber <= lines())
	{
		SendScintilla(SCI_MARKERADD, (unsigned long) (lineNumber - 1), (long) (innermost ? PAUSED_MARKER : CALLER_MARKER));
		goToLine(lineNumber);
	}
	updateGutter();
}

int ScriptEditor::pausedLine() const
{
	return (int) SendScintilla(SCI_MARKERNEXT, (unsigned long) 0, (long) (1 << PAUSED_MARKER | 1 << CALLER_MARKER)) + 1;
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
	// If the scale of the display is not an integer, Scintilla leaves gaps of a fraction of a pixel between the lines.
	{
		QPainter background(viewport());
		background.fillRect(e->rect(), paper());
	}
	QsciScintilla::paintEvent(e);

	const int width = marginWidth(NUMBER_MARGIN);
	if (width <= 0 || !e->rect().intersects(QRect(0, 0, width, viewport()->height())))
		return;

	// The numbers: quiet, the current line's in the secondary text colour, and those of the lines that have an error in
	// the error colour, with a bar on the left for the line where a run failed.
	QPainter painter(viewport());
	QFont font = codeFont();
	QFont bold = font;
	bold.setBold(true);
	QFontMetrics metrics(font);

	int caret_line, caret_index;
	getCursorPosition(&caret_line, &caret_index);
	const int error_line = runErrorLine();
	QSet<int> problem_lines;
	for (auto &p : m_problems)
		if (!p.hint)
			problem_lines << p.line;
	const int line_count = lines();
	const int first = (int) SendScintilla(SCI_GETFIRSTVISIBLELINE);
	const int visible = (int) SendScintilla(SCI_LINESONSCREEN) + 2;
	const QColor quiet = Theme::color(ThemeRole::Text3);
	const QColor current = Theme::color(ThemeRole::Text2);
	const QColor error = Theme::color(ThemeRole::Error);
	const int paused_line = pausedLine() - 1;
	const bool innermost = paused_line >= 0 && SendScintilla(SCI_MARKERGET, (unsigned long) paused_line) & (1 << PAUSED_MARKER);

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
			painter.setPen(problem_lines.contains(line) ? error : line == caret_line ? current : quiet);
			painter.setFont(font);
		}
		int baseline = top + (height - metrics.height()) / 2 + metrics.ascent();
		QString number = QString::number(line + 1);
		int x = width - FOLD_WIDTH - painter.fontMetrics().horizontalAdvance(number);
		painter.drawText(x, baseline, number);

		// The breakpoint, or a pale one under the mouse, and the arrow of the line that is executed.
		const bool breakpoint = SendScintilla(SCI_MARKERGET, (unsigned long) line) & (1 << BREAKPOINT_MARKER);
		if (breakpoint || line == m_hovered_breakpoint || line == paused_line)
		{
			painter.save();
			painter.setRenderHint(QPainter::Antialiasing);
			painter.setPen(Qt::NoPen);
			const qreal cx = 4 + (GUTTER_PADDING - 4) / 2.0, cy = top + height / 2.0;
			if (breakpoint || line == m_hovered_breakpoint)
			{
				QColor dot = error;
				dot.setAlphaF(breakpoint ? 1.0f : 0.35f);
				painter.setBrush(dot);
				painter.drawEllipse(QPointF(cx, cy), 5, 5);
			}
			if (line == paused_line)
			{
				const QPolygonF arrow({ { cx - 6, cy - 2.2 }, { cx, cy - 2.2 }, { cx, cy - 5.5 }, { cx + 7, cy },
				                        { cx, cy + 5.5 }, { cx, cy + 2.2 }, { cx - 6, cy + 2.2 } });
				painter.setPen(QPen(Theme::color(ThemeRole::Chrome), 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				painter.setBrush(innermost ? Theme::color(ThemeRole::AccentInk) : current);
				painter.drawPolygon(arrow);
			}
			painter.restore();
		}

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
	if (!m_search.isEmpty())
		updateMatches();
	m_occurrence_timer->start();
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
	const auto lines = errorLines();
	return lines.isEmpty() ? -1 : lines.first();
}

QVector<int> ScriptEditor::errorLines() const
{
	QVector<int> lines;
	if (int line = runErrorLine(); line >= 0)
		lines << line;
	for (auto &p : m_problems)
		if (!p.hint)
			lines << p.line;
	return lines;
}

int ScriptEditor::errorCount() const
{
	return int(std::count_if(m_problems.begin(), m_problems.end(), [](const ScriptProblem &p) { return !p.hint; }));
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
		SendScintilla(SCI_TOGGLEFOLDSHOWTEXT, (uintptr_t) line, label.constData());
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

int ScriptEditor::lineAt(const QPoint &pos) const
{
	if (pos.y() < 0)
		return -1;
	int height = std::max(1, (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) 0));
	long visible = SendScintilla(SCI_GETFIRSTVISIBLELINE) + pos.y() / height;
	int line = (int) SendScintilla(SCI_DOCLINEFROMVISIBLE, (unsigned long) visible);
	// Below the last line, Scintilla gives the last one.
	return SendScintilla(SCI_VISIBLEFROMDOCLINE, (unsigned long) line) == visible ? line : -1;
}

int ScriptEditor::foldSignAt(const QPoint &pos)
{
	const int width = marginWidth(NUMBER_MARGIN);
	if (pos.x() < width - FOLD_WIDTH || pos.x() >= width)
		return -1;
	const int line = lineAt(pos);
	return canFold(line) ? line : -1;
}

int ScriptEditor::breakpointAt(const QPoint &pos) const
{
	return pos.x() >= 0 && pos.x() < GUTTER_PADDING ? lineAt(pos) : -1;
}

void ScriptEditor::mouseMoveEvent(QMouseEvent *e)
{
	QPoint pos = e->position().toPoint();
	bool hovered = pos.x() < marginWidth(NUMBER_MARGIN) && !(e->buttons() & Qt::LeftButton);
	int fold = hovered ? foldSignAt(pos) : -1;
	int breakpoint = hovered ? breakpointAt(pos) : -1;
	if (hovered != m_gutter_hovered || fold != m_hovered_fold || breakpoint != m_hovered_breakpoint)
	{
		m_gutter_hovered = hovered;
		m_hovered_fold = fold;
		m_hovered_breakpoint = breakpoint;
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
		m_hovered_breakpoint = -1;
		updateGutter();
	}
	return QsciScintilla::viewportEvent(e);
}

void ScriptEditor::mouseDoubleClickEvent(QMouseEvent *e)
{
	// Two quick clicks on a fold sign or a breakpoint are two clicks.
	const QPoint pos = e->position().toPoint();
	if (e->button() == Qt::LeftButton && (foldSignAt(pos) >= 0 || breakpointAt(pos) >= 0))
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
	SendScintilla(SCI_REPLACETARGET, (uintptr_t) bytes.size(), bytes.constData());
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
			SendScintilla(SCI_INSERTTEXT, (uintptr_t) (start + common.size()), "# ");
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
		setCallTipsStyle(CallTipsNoContext);
	}
	else
	{
		setCallTipsStyle(CallTipsNone);
		hidePopup();
		hideCallTip();
	}
}

void ScriptEditor::activateErrorChecking(bool value)
{
	m_error_checking_active = value;

	m_typed_line = -1;
	m_start_check = false;
	m_start_error.reset();
	if (m_runtime)
		runBackgroundParse();
	emit errorCheckingChanged(value);
}


// ─────────────────────────────────────────────────
//  Key handling & smart auto-indentation
// ─────────────────────────────────────────────────

// The key of the manual, or F1 (on macOS, they are different) unless a command has it.
static bool isManualKey(const QKeyEvent *e)
{
	return CommandRegistry::matches(e, "help.documentation")
	       || (e->key() == Qt::Key_F1 && e->modifiers() == Qt::NoModifier
	           && !CommandRegistry::pressed(e, CommandRegistry::Scope::Script));
}

bool ScriptEditor::event(QEvent *e)
{
	if (e->type() == QEvent::ShortcutOverride)
	{
		auto *ke = static_cast<QKeyEvent *>(e);
		// F1 is the manual at the name at the caret, and Escape closes the list of names.
		if (isManualKey(ke)
		    || (ke->key() == Qt::Key_Escape && m_popup && m_popup->isVisible()))
		{
			e->accept();
			return true;
		}
	}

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

	// The place of the breakpoints, and during a pause, the value of the variable under the mouse.
	if (e->type() == QEvent::ToolTip)
	{
		auto *he = static_cast<QHelpEvent *>(e);
		const QPoint pt = viewport()->mapFrom(this, he->pos());
		if (breakpointAt(pt) >= 0)
		{
			QToolTip::showText(he->globalPos(), tr("Click to add or remove a breakpoint: the script pauses at this line when it is debugged"), this);
			return true;
		}
		const long pos = SendScintilla(SCI_POSITIONFROMPOINTCLOSE, (unsigned long) pt.x(), (long) pt.y());
		if (m_value_provider && pos >= 0)
		{
			const long start = SendScintilla(SCI_WORDSTARTPOSITION, (unsigned long) pos, 1l);
			const long end = SendScintilla(SCI_WORDENDPOSITION, (unsigned long) pos, 1l);
			const auto text = documentText();
			// The field of an object is not a variable.
			if (start < end && (start == 0 || text[size_t(start) - 1] != '.'))
			{
				const QString value = m_value_provider(QString::fromUtf8(text.data() + start, end - start));
				if (!value.isEmpty())
				{
					QToolTip::showText(he->globalPos(), QStringLiteral("<qt>%1</qt>").arg(value.toHtmlEscaped()), this);
					return true;
				}
			}
		}
	}

	// The errors, over the underlined text.
	if (e->type() == QEvent::ToolTip && !m_problems.isEmpty())
	{
		auto *he = static_cast<QHelpEvent *>(e);
		// Scintilla positions are relative to the viewport, which sits below the top padding.
		QPoint pt = viewport()->mapFrom(this, he->pos());
		long pos = SendScintilla(SCI_POSITIONFROMPOINTCLOSE, (unsigned long) pt.x(), (long) pt.y());
		QString text = pos >= 0 ? problemsAt(pos) : QString();
		if (!text.isEmpty())
		{
			QToolTip::showText(he->globalPos(), text, this);
			return true;
		}
		QToolTip::hideText();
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

	// The description of the name under the mouse.
	if (e->type() == QEvent::ToolTip && m_hints_active)
	{
		auto *he = static_cast<QHelpEvent *>(e);
		QPoint pt = viewport()->mapFrom(this, he->pos());
		long pos = SendScintilla(SCI_POSITIONFROMPOINTCLOSE, (unsigned long) pt.x(), (long) pt.y());
		QString text = pos >= 0 ? helpToolTip(completer().help(pos)) : QString();
		if (text.isEmpty())
			QToolTip::hideText();
		else
			QToolTip::showText(he->globalPos(), text, this);
		return true;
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
		line = breakpointAt(e->position().toPoint());
		if (line >= 0)
		{
			toggleBreakpoint(line + 1);
			e->accept();
			return;
		}
	}

	// Ctrl+click goes to the definition of a name. It is an ordinary click on a name that has none in a script, such as `print`.
	if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier))
	{
		const QPoint pt = e->position().toPoint();
		const long pos = SendScintilla(SCI_POSITIONFROMPOINTCLOSE, (unsigned long) pt.x(), (long) pt.y());
		if (pos >= 0 && goToDefinition(pos, true))
		{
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

	// With the keyboard, at the caret.
	const QPoint pt = e->pos(); // in the viewport, like that of the other mouse events
	long pos = SendScintilla(SCI_POSITIONFROMPOINTCLOSE, (unsigned long) pt.x(), (long) pt.y());
	if (e->reason() == QContextMenuEvent::Keyboard)
		pos = caret();
	const NameUse *use = pos >= 0 ? names().at(pos) : nullptr;

	// Insert at the top so it's the most-prominent action.
	auto existing = menu->actions();
	QAction *anchor = existing.isEmpty() ? nullptr : existing.first();

	// The corrections of the error under the mouse come first.
	for (auto &p : m_problems)
	{
		auto [from, to] = problemRange(p);
		if (pos < from || pos >= to)
			continue;
		for (auto &choice : corrections(p))
		{
			auto *action = new QAction(choice.label, menu);
			connect(action, &QAction::triggered, this, [this, p, choice]() { correct(p, choice); });
			menu->insertAction(anchor, action);
		}
	}
	auto add = [&](const QString &text, void (ScriptEditor::*slot)(long)) {
		auto *action = new QAction(text, menu);
		action->setEnabled(use != nullptr);
		connect(action, &QAction::triggered, this, [this, pos, slot]() { (this->*slot)(pos); });
		menu->insertAction(anchor, action);
	};
	auto *goto_action = new QAction(CommandRegistry::withKey(tr("Go to definition"), "script.go_to_definition"), menu);
	goto_action->setEnabled(use != nullptr);
	connect(goto_action, &QAction::triggered, this, [this, pos]() { goToDefinition(pos); });
	menu->insertAction(anchor, goto_action);
	add(CommandRegistry::withKey(tr("Find uses"), "script.find_uses"), &ScriptEditor::findUses);
	add(CommandRegistry::withKey(tr("Rename..."), "script.rename"), &ScriptEditor::rename);
	if (const ClassInit plan = pos >= 0 ? classInit(pos) : ClassInit(); plan.canApply())
	{
		auto *action = new QAction(initCommand(plan), menu);
		connect(action, &QAction::triggered, this, [this, pos]() { writeInit(pos); });
		menu->insertAction(anchor, action);
	}

	const NameHelp help = pos >= 0 ? completer().help(pos) : NameHelp();
	const QString page = help.isEmpty() ? QString() : help.versions[0].page;
	auto *manual_action = new QAction(CommandRegistry::withKey(tr("Open manual"), "help.documentation"), menu);
	manual_action->setEnabled(!page.isEmpty());
	connect(manual_action, &QAction::triggered, this, [this, page]() { HelpBrowser::showPage(page, window()); });
	menu->insertAction(anchor, manual_action);
	menu->insertSeparator(anchor);

	menu->exec(e->globalPos());
	delete menu;
}


// ─────────────────────────────────────────────────
//  Names: definition, uses, renaming
// ─────────────────────────────────────────────────

QString ScriptEditor::file() const
{
	return m_source_provider ? QString::fromStdString(m_source_provider().file) : QString();
}

const ScriptNames &ScriptEditor::names()
{
	if (m_names_outdated)
	{
		m_names = resolve_names(documentText(), scan());
		m_names_outdated = false;
	}
	return m_names;
}

QPoint ScriptEditor::pointBelow(long pos) const
{
	const long line = SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) pos);
	return { (int) SendScintilla(SCI_POINTXFROMPOSITION, (unsigned long) 0, pos),
	         (int) SendScintilla(SCI_POINTYFROMPOSITION, (unsigned long) 0, pos) + (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) line) };
}

void ScriptEditor::showRange(long pos, long length)
{
	pos = std::min(pos, (long) SendScintilla(SCI_GETLENGTH));
	ensureLineVisible((int) SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) pos)); // and unfold it
	SendScintilla(SCI_GOTOPOS, (unsigned long) pos);
	SendScintilla(SCI_SETSEL, (unsigned long) pos, pos + length);
	ensureCursorVisible();
	setFocus();
}

void ScriptEditor::replaceRanges(std::vector<std::pair<long, long>> ranges, const QString &text)
{
	const QByteArray utf8 = text.toUtf8();
	std::sort(ranges.begin(), ranges.end());
	const long position = caret();
	long shift = 0; // of the caret
	beginUndoAction();
	for (auto it = ranges.rbegin(); it != ranges.rend(); ++it)
	{
		SendScintilla(SCI_SETTARGETSTART, (unsigned long) it->first);
		SendScintilla(SCI_SETTARGETEND, (unsigned long) (it->first + it->second));
		SendScintilla(SCI_REPLACETARGET, (uintptr_t) utf8.size(), utf8.constData());
		if (it->first + it->second <= position)
			shift += utf8.size() - it->second;
		else if (it->first < position)
			shift += it->first + std::min(position - it->first, (long) utf8.size()) - position;
	}
	endUndoAction();
	SendScintilla(SCI_GOTOPOS, (unsigned long) (position + shift));
}

bool ScriptEditor::goToDefinition(long pos, bool quiet)
{
	auto &workspace = ScriptWorkspace::instance();
	const NameUse *use = names().at(pos);
	auto locations = workspace.definitions(file(), pos);
	const int count = int(locations.size());
	// From one version of a function, the others.
	if (use && count > 1)
		locations.erase(std::remove_if(locations.begin(), locations.end(), [&](const ScriptLocation &l) {
			return l.pos == long(use->pos) && workspace.editor(l.file) == this;
		}), locations.end());

	auto go = [this](const ScriptLocation &l) {
		rememberPlace();
		if (ScriptWorkspace::instance().editor(l.file) == this)
			showRange(l.pos, 0);
		else
			emit locationRequested(l);
	};
	if (locations.isEmpty())
	{
		if (quiet)
			return false;
		QString message = tr("There is no name at the caret");
		if (!names().complete)
			message = tr("The end of a block is missing");
		else if (use)
		{
			const QString name = QString::fromStdString(names().names[size_t(use->name)].name);
			const NameHelp help = completer().help(pos);
			if (help.isEmpty())
				message = tr("The declaration of %1 was not found").arg(name);
			else if (!help.versions[0].plugin.isEmpty())
				message = tr("%1 is declared in the plugin %2").arg(name, help.versions[0].plugin);
			else
				message = tr("%1 is part of Phonometrica: F1 opens its description").arg(name);
		}
		QToolTip::showText(viewport()->mapToGlobal(pointBelow(pos)), message, this);
		return false;
	}
	if (locations.size() == 1)
	{
		go(locations.first());
		return true;
	}

	QMenu menu(this);
	menu.setObjectName(QStringLiteral("definitions"));
	for (auto &l : locations)
	{
		QString text = l.text.simplified();
		if (text.size() > 80)
			text = text.left(79) + QChar(0x2026);
		text.replace(QLatin1Char('&'), QStringLiteral("&&"));
		const QString where = workspace.editor(l.file) == this ? tr("line %1").arg(l.line + 1)
		                                                       : tr("%1, line %2").arg(ScriptWorkspace::label(l.file)).arg(l.line + 1);
		menu.addAction(text + QStringLiteral("   \u2013   ") + where, this, [go, l]() { go(l); });
	}
	menu.setActiveAction(menu.actions().first());
	menu.exec(viewport()->mapToGlobal(pointBelow(pos)));
	return true;
}

void ScriptEditor::rememberPlace()
{
	ScriptLocation here;
	here.file = file();
	here.pos = caret();
	here.line = (int) SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) here.pos);
	here.column = int(here.pos - SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) here.line));
	auto &history = ScriptWorkspace::instance().history();
	history.push_back(here);
	if (history.size() > 100)
		history.erase(history.begin());
}

void ScriptEditor::goBack()
{
	auto &history = ScriptWorkspace::instance().history();
	if (history.empty())
	{
		QToolTip::showText(viewport()->mapToGlobal(pointBelow(caret())), tr("There is no earlier place to go back to"), this);
		return;
	}
	const ScriptLocation place = history.back();
	history.pop_back();
	if (place.file == file())
		showRange(place.pos, 0);
	else
		emit locationRequested(place);
}

void ScriptEditor::findUses(long pos)
{
	QString name;
	const auto uses = ScriptWorkspace::instance().uses(file(), pos, &name);
	if (uses.isEmpty())
		QToolTip::showText(viewport()->mapToGlobal(pointBelow(pos)),
		                   names().complete ? tr("There is no name at the caret") : tr("The end of a block is missing"), this);
	else
		emit usesFound(name, uses);
}

void ScriptEditor::rename(long pos)
{
	auto &workspace = ScriptWorkspace::instance();
	const RenamePlan plan = workspace.planRename(file(), pos);
	if (!plan.problem.isEmpty() || plan.locations.isEmpty())
	{
		QToolTip::showText(viewport()->mapToGlobal(pointBelow(pos)), plan.problem.isEmpty() ? tr("There is no name at the caret") : plan.problem, this);
		return;
	}
	hidePopup();
	hideCallTip();
	const NameUse *use = names().at(pos);
	if (m_rename_field)
		m_rename_field->deleteLater();
	m_rename_field = new RenameField(plan.name, this);
	m_rename_field->setFont(font());
	m_rename_field->show(viewport()->mapTo(this, pointBelow(use ? long(use->pos) : pos)));
	connect(m_rename_field, &RenameField::accepted, this, [this, plan](const QString &name) {
		QString error;
		if (plan.severalFiles() || plan.hasUncertain())
		{
			RenameDialog dialog(plan, name, window());
			if (dialog.exec() != QDialog::Accepted)
				return;
		}
		else
			error = ScriptWorkspace::instance().rename(plan, plan.locations, name);
		if (!m_rename_field)
			return;
		if (!error.isEmpty())
		{
			m_rename_field->showError(error);
			return;
		}
		m_rename_field->hide();
		m_rename_field->deleteLater();
		m_rename_field = nullptr;
		setFocus();
	});
}

void ScriptEditor::highlight(int indicator, const std::vector<std::pair<long, long>> &ranges)
{
	SendScintilla(SCI_SETINDICATORCURRENT, (unsigned long) indicator);
	SendScintilla(SCI_INDICATORCLEARRANGE, 0ul, SendScintilla(SCI_GETLENGTH));
	for (auto [pos, length] : ranges)
		SendScintilla(SCI_INDICATORFILLRANGE, (unsigned long) pos, length);
}

void ScriptEditor::updateOccurrences()
{
	std::vector<std::pair<long, long>> ranges;
	const NameUse *use = names().at(caret());
	const bool selection = hasSelectedText() && !(use && selectedText() == QString::fromStdString(m_names.names[size_t(use->name)].name));
	if (use && !selection)
		for (auto &u : m_names.uses)
			if (u.name == use->name)
				ranges.emplace_back(long(u.pos), long(u.length));
	if (ranges.size() < 2)
		ranges.clear();
	// They are drawn again even if they are the same: the text may have been replaced.
	if (ranges.empty() && m_occurrences.empty())
		return;
	m_occurrences = ranges;
	highlight(OCCURRENCE_INDICATOR, m_occurrences);
}


// ─────────────────────────────────────────────────
//  Search
// ─────────────────────────────────────────────────

void ScriptEditor::setSearch(const QString &text, bool case_sensitive, bool regex)
{
	m_search = text;
	m_search_case = case_sensitive;
	m_search_regex = regex;
	updateMatches();
}

void ScriptEditor::updateMatches()
{
	std::vector<std::pair<long, long>> ranges;
	if (!m_search.isEmpty())
	{
		QRegularExpression::PatternOptions options = QRegularExpression::MultilineOption | QRegularExpression::UseUnicodePropertiesOption;
		if (!m_search_case)
			options |= QRegularExpression::CaseInsensitiveOption;
		const QRegularExpression pattern(m_search_regex ? m_search : QRegularExpression::escape(m_search), options);
		const QString content = text();
		// Positions are in characters there, and in bytes here.
		qsizetype read = 0;
		long bytes = 0;
		auto position = [&](qsizetype index) {
			bytes += (long) QStringView(content).mid(read, index - read).toUtf8().size();
			read = index;
			return bytes;
		};
		if (pattern.isValid())
			for (auto it = pattern.globalMatch(content); it.hasNext() && ranges.size() < size_t(MAX_MATCHES);)
			{
				const auto match = it.next();
				if (match.capturedLength() == 0)
					continue;
				const long start = position(match.capturedStart());
				ranges.emplace_back(start, position(match.capturedEnd()) - start);
			}
	}
	if (!ranges.empty() || !m_matches.empty())
		highlight(MATCH_INDICATOR, ranges);
	m_matches = std::move(ranges);
	emit searchChanged();
}

int ScriptEditor::currentMatch() const
{
	const std::pair<long, long> selection(SendScintilla(SCI_GETSELECTIONSTART),
	                                      SendScintilla(SCI_GETSELECTIONEND) - SendScintilla(SCI_GETSELECTIONSTART));
	auto it = std::lower_bound(m_matches.begin(), m_matches.end(), selection);
	return it != m_matches.end() && *it == selection ? int(it - m_matches.begin()) : -1;
}

bool ScriptEditor::findMatch(bool forward)
{
	if (m_matches.empty())
		return false;
	const long start = SendScintilla(SCI_GETSELECTIONSTART);
	const int current = currentMatch(), count = matchCount();
	int target = 0;
	if (current >= 0)
		target = (current + (forward ? 1 : count - 1)) % count;
	else
	{
		auto it = std::lower_bound(m_matches.begin(), m_matches.end(), std::pair<long, long>(start, 0));
		target = int(it - m_matches.begin());
		target = forward ? target % count : (target + count - 1) % count;
	}
	auto *focused = QApplication::focusWidget();
	showRange(m_matches[size_t(target)].first, m_matches[size_t(target)].second);
	if (focused) // the search field, most of the time
		focused->setFocus();
	return true;
}

void ScriptEditor::activateScriptHints(bool value)
{
	m_script_hints_active = value;
	if (m_runtime)
		runBackgroundParse();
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
	if (!m_hints_active || !isVisible())
	{
		hideCallTip();
		return;
	}

	long open = -1;
	int argument = 0;
	const ScriptCompleter script = completer();
	const std::string name = script.enclosingCall(SendScintilla(SCI_GETCURRENTPOS), &open, &argument);
	QStringList entries = name.empty() ? QStringList() : script.signatures(open);
	if (entries.isEmpty())
	{
		hideCallTip();
		return;
	}

	// One signature per line, the current argument of each in the accent colour.
	const QString accent = Theme::color(ThemeRole::AccentInk).name();
	constexpr int MAX_SIGNATURES = 6;
	const int others = (int) entries.size() - MAX_SIGNATURES;
	if (others > 0)
		entries.resize(MAX_SIGNATURES);
	// An argument that is given by name can be at any place.
	const QString given = QString::fromStdString(script.argumentName(SendScintilla(SCI_GETCURRENTPOS)));
	QStringList rows;
	for (const auto &entry : entries)
	{
		int open = entry.indexOf(QLatin1Char('('));
		int start = -1, end = -1;
		if (open >= 0)
		{
			// The bounds of number `argument` (0-based): after the matching comma, up to the next comma or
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
					const QStringView part = QStringView(entry).mid(start, i - start).trimmed();
					const bool option = part.contains(QLatin1String(" = ")); // which only has a name, not a place
					const bool named = part.left(part.contains(QLatin1Char(' ')) ? part.indexOf(QLatin1Char(' ')) : part.size()) == given;
					if (given.isEmpty() ? arg == argument && !option : named)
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

	if (others > 0)
		rows << QStringLiteral("<span style=\"color:%1;\">%2</span>")
		            .arg(Theme::color(ThemeRole::Text3).name(), others == 1 ? tr("1 other version") : tr("%1 other versions").arg(others));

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

	// Above the line, aligned with the function's name, since the list of names is below; under it if there is no room.
	long anchor = open - (long) name.size();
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
	QPoint where = above;
	if (auto *screen = this->screen())
	{
		QRect area = screen->availableGeometry();
		if (above.y() < area.top() || (m_popup && m_popup->isVisible() && m_popup->isAbove()))
			where = below;
		where.setX(std::clamp(where.x(), area.left(), std::max(area.left(), area.right() - m_call_tip->width())));
	}
	m_call_tip->move(where);
	m_call_tip->show();
}

void ScriptEditor::focusOutEvent(QFocusEvent *e)
{
	hideCallTip();
	hidePopup();
	QsciScintilla::focusOutEvent(e);
}

void ScriptEditor::hideEvent(QHideEvent *e)
{
	hideCallTip();
	hidePopup();
	QsciScintilla::hideEvent(e);
}

void ScriptEditor::keyPressEvent(QKeyEvent *e)
{
	if (m_popup && m_popup->handleKey(e))
	{
		e->accept();
		return;
	}
	const auto modifiers = e->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);

	if (e->key() == Qt::Key_Space && (modifiers == Qt::ControlModifier || modifiers == Qt::MetaModifier))
	{
		showCompletion();
		e->accept();
		return;
	}
	if (isManualKey(e))
	{
		showManual();
		e->accept();
		return;
	}

	// Escape closes the call tip first.
	if (e->key() == Qt::Key_Escape && m_call_tip && m_call_tip->isVisible())
	{
		hideCallTip();
		e->accept();
		return;
	}

	if (m_field >= 0)
	{
		if (e->key() == Qt::Key_Escape)
		{
			endTemplate();
			e->accept();
			return;
		}
		if ((e->key() == Qt::Key_Tab && modifiers == Qt::NoModifier) || e->key() == Qt::Key_Backtab)
		{
			goToNextField(e->key() == Qt::Key_Tab);
			e->accept();
			return;
		}
	}

	if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(modifiers & (Qt::ControlModifier | Qt::AltModifier))
	    && !isReadOnly())
	{
		hidePopup();
		insertNewLine();
		e->accept();
		return;
	}

	const bool typed = !e->text().isEmpty() && e->text().at(0).isPrint() && !isReadOnly();
	const bool erased = e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete;

	m_in_key = typed || erased;
	const bool in_field = m_field >= 0 && m_in_key;
	const char sign = typed && e->text().size() == 1 ? e->text().at(0).toLatin1() : 0;
	const bool paired = sign && std::string_view("()[]{}\"'").find(sign) != std::string_view::npos
	                    && Settings::value_or(String(CLOSE_PAIRS_SETTING[0]), String(CLOSE_PAIRS_SETTING[1]), true);
	const bool empty_pair = e->key() == Qt::Key_Backspace && !(modifiers & ~Qt::ShiftModifier) && !isReadOnly() && inEmptyPair();
	const bool grouped = in_field || paired || empty_pair;
	if (grouped)
		beginUndoAction();
	const long length = SendScintilla(SCI_GETLENGTH);
	QsciScintilla::keyPressEvent(e);
	if (paired)
		closeTypedPair(sign);
	else if (empty_pair && SendScintilla(SCI_GETLENGTH) == length - 1)
		SendScintilla(SCI_DELETERANGE, (unsigned long) SendScintilla(SCI_GETCURRENTPOS), 1L);
	if (typed)
		alignTypedLine();
	if (in_field)
		copyField();
	if (grouped)
		endUndoAction();
	m_in_key = false;

	if (typed)
		updatePopup();
	else if (erased && m_popup && m_popup->isVisible())
		updatePopup();
	else if (e->key() != Qt::Key_Shift && e->key() != Qt::Key_Control && e->key() != Qt::Key_Alt && e->key() != Qt::Key_AltGr
	         && e->key() != Qt::Key_Meta)
		hidePopup();
}

void ScriptEditor::closeTypedPair(char c)
{
	const long caret = SendScintilla(SCI_GETCURRENTPOS);
	const std::string_view text = documentText();
	// The key may have been a shortcut.
	if (SendScintilla(SCI_GETSELECTIONS) != 1 || !SendScintilla(SCI_GETSELECTIONEMPTY) || caret < 1 || text[size_t(caret) - 1] != c)
		return;
	const bool quote = c == '"' || c == '\'';
	const std::string before(text.substr(0, size_t(caret) - 1));
	const char next = size_t(caret) < text.size() ? text[size_t(caret)] : '\n';
	// The text before the caret decides if a sign that follows it is code, a comment or a part of a string.
	auto style = [&before](char sign) {
		const TokenScan tokens = scan_script(before + sign);
		return tokens.tokens.empty() ? ScanStyle::Default : tokens.tokens.back().style;
	};
	const ScanStyle typed = style(c);

	leavePairs();
	if (next == c && std::any_of(m_pairs.begin(), m_pairs.end(), [caret](const Pair &p) { return p.close == caret; })
	    && (quote ? typed == ScanStyle::String : typed == ScanStyle::Operator || typed == ScanStyle::Interpolation))
	{
		SendScintilla(SCI_DELETERANGE, (unsigned long) caret, 1L);
		return;
	}

	const bool expression = c == '{' && typed == ScanStyle::Interpolation; // in a string
	const bool free = std::string_view(" \t\r\n)]},").find(next) != std::string_view::npos || (expression && next == '"');
	if (!free)
		return;
	std::string closing;
	if (quote)
	{
		const ScanStyle inside = style('a');
		if (inside == ScanStyle::String || inside == ScanStyle::Escape || inside == ScanStyle::Comment || inside == ScanStyle::Section)
			return;
		const size_t n = before.size();
		if (n >= 2 && before[n - 1] == c && before[n - 2] == c && (n == 2 || before[n - 3] != c))
			closing.assign(3, c); // a string of several lines
		else if (n == 0 || !(std::isalnum((unsigned char) before[n - 1]) || before[n - 1] == '_' || before[n - 1] == c
		                     || (unsigned char) before[n - 1] >= 0x80))
			closing.assign(1, c);
	}
	else if (expression || typed == ScanStyle::Operator)
	{
		if (c == '(' || c == '[' || c == '{')
			closing.assign(1, c == '(' ? ')' : c == '[' ? ']' : '}');
	}
	if (closing.empty())
		return;
	SendScintilla(SCI_INSERTTEXT, (uintptr_t) caret, closing.c_str());
	// The last pair is the innermost one.
	for (long i = (long) closing.size() - 1; i >= 0; i--)
		m_pairs.push_back({ caret - 1 - i, caret + i });
}

bool ScriptEditor::inEmptyPair() const
{
	const long caret = SendScintilla(SCI_GETCURRENTPOS);
	return SendScintilla(SCI_GETSELECTIONEMPTY) && std::any_of(m_pairs.begin(), m_pairs.end(), [caret](const Pair &p) {
		return p.open == caret - 1 && p.close == caret;
	});
}

void ScriptEditor::movePairs(long pos, long length, bool inserted)
{
	if (inserted)
	{
		for (auto &p : m_pairs)
		{
			if (pos <= p.open)
				p.open += length;
			if (pos <= p.close)
				p.close += length;
		}
		return;
	}
	auto deleted = [&](long sign) { return sign >= pos && sign < pos + length; };
	std::erase_if(m_pairs, [&](const Pair &p) { return deleted(p.open) || deleted(p.close); });
	for (auto &p : m_pairs)
	{
		if (pos < p.open)
			p.open -= length;
		if (pos < p.close)
			p.close -= length;
	}
}

void ScriptEditor::leavePairs()
{
	const long caret = SendScintilla(SCI_GETCURRENTPOS);
	std::erase_if(m_pairs, [caret](const Pair &p) { return caret <= p.open || caret > p.close; });
}


// ─────────────────────────────────────────────────
//  Completion and help
// ─────────────────────────────────────────────────

ScriptCompleter ScriptEditor::completer()
{
	if (m_source_provider)
		m_sources = m_source_provider();
	m_sources.runtime = m_runtime;
	m_sources.plugins = ScriptWorkspace::instance().plugins();
	const TokenScan &tokens = scan();
	return ScriptCompleter(tokens, documentText(), m_sources);
}

void ScriptEditor::hidePopup()
{
	m_popup_on_demand = false;
	if (m_popup)
		m_popup->hide();
}

void ScriptEditor::updatePopup()
{
	const bool visible = m_popup && m_popup->isVisible();
	if (!m_hints_active && !(visible && m_popup_on_demand))
		return;
	Completion found = completer().complete(SendScintilla(SCI_GETCURRENTPOS), visible && m_popup_on_demand);
	// The word is complete.
	if (found.items.isEmpty() || (found.items.size() == 1 && found.items[0].name == found.prefix && found.items[0].insert.isEmpty()))
	{
		hidePopup();
		return;
	}
	showPopup(found);
}

void ScriptEditor::showCompletion()
{
	if (isReadOnly())
		return;
	const Completion found = completer().complete(SendScintilla(SCI_GETCURRENTPOS), true);
	hidePopup();
	if (found.items.isEmpty())
		return;
	showPopup(found);
	m_popup_on_demand = true;
}

void ScriptEditor::showPopup(const Completion &completion)
{
	if (!m_popup)
	{
		m_popup = new CompletionPopup(this);
		connect(m_popup, &CompletionPopup::accepted, this, &ScriptEditor::acceptCompletion);
	}
	const int x = (int) SendScintilla(SCI_POINTXFROMPOSITION, (unsigned long) 0, completion.start);
	const int y = (int) SendScintilla(SCI_POINTYFROMPOSITION, (unsigned long) 0, completion.start);
	const int height = (int) SendScintilla(SCI_TEXTHEIGHT, (unsigned long) 0);
	if (y < 0 || y > viewport()->height())
	{
		hidePopup();
		return;
	}
	m_popup_caret = SendScintilla(SCI_GETCURRENTPOS);
	m_popup->showItems(completion, QRect(viewport()->mapToGlobal(QPoint(x, y)), QSize(1, height)));
	updateCallTip(false); // on the other side of the line
}

void ScriptEditor::acceptCompletion(const CompletionItem &item)
{
	const long start = m_popup->completion().start, end = m_popup->completion().end;
	m_popup_on_demand = false;
	if (item.kind == CompletionKind::Template)
	{
		insertTemplate(start, end, item.insert);
		return;
	}
	const QByteArray text = (item.insert.isEmpty() ? item.name : item.insert).toUtf8();
	beginUndoAction();
	SendScintilla(SCI_SETTARGETRANGE, (unsigned long) start, end);
	SendScintilla(SCI_REPLACETARGET, (uintptr_t) text.size(), text.constData());
	SendScintilla(SCI_GOTOPOS, (unsigned long) (start + text.size()));
	if (m_field >= 0)
		copyField();
	endUndoAction();
	alignTypedLine();
}

void ScriptEditor::insertTemplate(long start, long end, const QString &text)
{
	endTemplate();
	const int line = (int) SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) start);
	const QString space = indentation(line);
	QString source = text;
	source.replace(QLatin1Char('\t'), indentationUnit());
	source.replace(QLatin1Char('\n'), QLatin1Char('\n') + space);

	QByteArray inserted;
	std::vector<TemplateField> fields;
	for (int i = 0; i < source.size();)
	{
		const int open = (int) source.indexOf(QLatin1String("${"), i);
		inserted += source.mid(i, open < 0 ? -1 : open - i).toUtf8();
		if (open < 0)
			break;
		const int close = (int) source.indexOf(QLatin1Char('}'), open);
		TemplateField field;
		field.label = source.mid(open + 2, close - open - 2);
		field.start = start + inserted.size();
		inserted += field.label.toUtf8();
		field.end = start + inserted.size();
		fields.push_back(std::move(field));
		i = close + 1;
	}

	beginUndoAction();
	SendScintilla(SCI_SETTARGETRANGE, (unsigned long) start, end);
	SendScintilla(SCI_REPLACETARGET, (uintptr_t) inserted.size(), inserted.constData());
	endUndoAction();
	m_fields = std::move(fields);
	if (!m_fields.empty())
		selectField(0);
}

ClassInit ScriptEditor::classInit(long pos)
{
	const TokenScan &tokens = scan();
	return plan_class_init(tokens, documentText(), (int) SendScintilla(SCI_LINEFROMPOSITION, (unsigned long) pos), indentationUnit());
}

QString ScriptEditor::initCommand(const ClassInit &plan)
{
	return plan.status == ClassInit::Extend ? tr("Add missing fields to init") : tr("Create init from the fields");
}

void ScriptEditor::writeInit(long pos)
{
	if (isReadOnly())
		return;
	const ClassInit plan = classInit(pos);
	auto tell = [this](long where, const QString &message) {
		QToolTip::showText(viewport()->mapToGlobal(pointBelow(where)), message, this);
	};
	switch (plan.status)
	{
	case ClassInit::Create:
	case ClassInit::Extend:
		break;
	case ClassInit::NoClass:
		tell(pos, tr("The caret is not in a class"));
		return;
	case ClassInit::NoField:
		tell(pos, tr("All the fields of %1 have a default value or are private: there is nothing to initialize").arg(plan.class_name));
		return;
	case ClassInit::Complete:
		tell(pos, tr("The method init of %1 already sets all the fields that have no default value").arg(plan.class_name));
		return;
	case ClassInit::Several:
		tell(pos, tr("%1 has several methods init").arg(plan.class_name));
		return;
	case ClassInit::Unfinished:
		tell(pos, tr("The method init of %1 is not finished").arg(plan.class_name));
		return;
	}
	hidePopup();
	hideCallTip();
	endTemplate();
	long shift = 0;
	beginUndoAction();
	for (const auto &e : plan.edits)
	{
		const QByteArray text = e.text.toUtf8();
		SendScintilla(SCI_SETTARGETRANGE, (unsigned long) (e.pos + shift), e.pos + shift);
		SendScintilla(SCI_REPLACETARGET, (uintptr_t) text.size(), text.constData());
		if (&e == &plan.edits.last())
			SendScintilla(SCI_GOTOPOS, (unsigned long) (e.pos + shift + e.text.left(plan.caret).toUtf8().size()));
		shift += text.size();
	}
	endUndoAction();
	ensureCursorVisible();
	if (!plan.unknown_base.isEmpty())
		tell(caret(), tr("The fields of %1 are not included, since this script does not declare it").arg(plan.unknown_base));
}

void ScriptEditor::selectField(int index)
{
	const TemplateField field = m_fields[size_t(index)];
	m_field = index;
	SendScintilla(SCI_SETSEL, (unsigned long) field.start, field.end);
	ensureCursorVisible();
	// The last part to write is the body: it is written like any other text.
	if (m_field >= 0 && field.label.isEmpty() && index + 1 == (int) m_fields.size())
		endTemplate();
}

void ScriptEditor::goToNextField(bool forward)
{
	const int step = forward ? 1 : -1;
	for (int i = m_field + step; i >= 0 && i < (int) m_fields.size(); i += step)
	{
		bool copy = false;
		for (int k = 0; k < i; k++)
			copy = copy || (!m_fields[size_t(i)].label.isEmpty() && m_fields[size_t(k)].label == m_fields[size_t(i)].label);
		if (!copy)
		{
			selectField(i);
			return;
		}
	}
	if (forward)
	{
		// There is nothing left to fill in.
		const long end = m_fields[size_t(m_field)].end;
		endTemplate();
		SendScintilla(SCI_GOTOPOS, (unsigned long) end);
	}
}

void ScriptEditor::endTemplate()
{
	m_field = -1;
	m_fields.clear();
}

void ScriptEditor::copyField()
{
	if (m_field < 0 || m_fields[size_t(m_field)].label.isEmpty())
		return;
	const TemplateField current = m_fields[size_t(m_field)];
	const std::string text(documentText().substr(size_t(current.start), size_t(current.end - current.start)));
	for (int i = 0; i < (int) m_fields.size(); i++)
	{
		if (i == m_field || m_fields[size_t(i)].label != current.label)
			continue;
		// The replacement moves the fields that follow. The bounds of this one are set afterwards, since it may be empty.
		const long start = m_fields[size_t(i)].start;
		SendScintilla(SCI_SETTARGETRANGE, (unsigned long) start, m_fields[size_t(i)].end);
		SendScintilla(SCI_REPLACETARGET, (uintptr_t) text.size(), text.c_str());
		m_fields[size_t(i)].start = start;
		m_fields[size_t(i)].end = start + (long) text.size();
	}
}

void ScriptEditor::moveFields(long pos, long length, bool inserted)
{
	if (!inserted && !m_fields.empty() && pos <= m_fields.front().start && pos + length >= m_fields.back().end)
	{
		endTemplate(); // it was deleted
		return;
	}
	for (int i = 0; i < (int) m_fields.size(); i++)
	{
		auto &f = m_fields[size_t(i)];
		if (inserted)
		{
			const bool current = i == m_field;
			if (pos < f.start || (pos == f.start && !current))
			{
				f.start += length;
				f.end += length;
			}
			else if (pos < f.end || (pos == f.end && current))
				f.end += length;
		}
		else
		{
			auto move = [&](long &bound) { bound = bound >= pos + length ? bound - length : std::min(bound, pos); };
			move(f.start);
			move(f.end);
		}
	}
}

NameHelp ScriptEditor::helpAtCaret()
{
	const long pos = SendScintilla(SCI_GETCURRENTPOS);
	const ScriptCompleter script = completer();
	NameHelp help = script.help(pos);
	return help.isEmpty() ? script.helpOnCall(pos) : help;
}

void ScriptEditor::showManual()
{
	const NameHelp help = helpAtCaret();
	HelpBrowser::showPage(help.isEmpty() ? QString() : help.versions[0].page, window());
}


// ─────────────────────────────────────────────────
//  Indentation
// ─────────────────────────────────────────────────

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
	bool inside = false; // the closing bracket stays after the caret
	if (opened >= 0)
	{
		const auto &blocks = m_scan.blocks;
		const ScanBlock &block = blocks[size_t(opened)];
		const QString space = indentation(block.first_line);
		auto closer = [](char bracket) { return QString(QLatin1Char(bracket == '(' ? ')' : bracket == '[' ? ']' : '}')); };
		// The new line may also close brackets that contain this one: `f([|])`.
		const bool closed_next = m_scan.lines[size_t(next)].closes == opened
		                         || (block.kind == BlockKind::Bracket && block.closed && block.end_line == next && after.startsWith(closer(block.bracket)));
		if (after.isEmpty() && !block.closed)
		{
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
		else if (!after.isEmpty() && closed_next)
		{
			// As above, after `f(a,` the rest of the arguments goes on the new line, with the bracket.
			inside = block.kind == BlockKind::Bracket && !before.trimmed().endsWith(QLatin1Char(block.bracket));
			split = true;
		}
		else if (block.kind != BlockKind::Bracket && !block.closed && QStringLiteral(")]}").contains(after[0]))
		{
			// A function in a call whose parenthesis is already closed: `apply(function(x)|)`.
			closing = space + (block.kind == BlockKind::Repeat ? QStringLiteral("until ") : QStringLiteral("end"));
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
	if (inside)
	{
		const long end = SendScintilla(SCI_GETLINEENDPOSITION, (unsigned long) next);
		const long bracket = SendScintilla(SCI_POSITIONFROMLINE, (unsigned long) (next + 1)) + indentation(next + 1).size();
		SendScintilla(SCI_DELETERANGE, (unsigned long) end, bracket - end);
	}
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
		hidePopup();
		m_former_indentation = indentation(line);
		m_aligned_line = line;
		setIndentation(line, space);
	}
}

} // namespace phonometrica
