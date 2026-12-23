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
 * Purpose: Script editing widget based on QScintilla. This is a direct port of the wxWidgets ScriptControl, which     *
 * was itself based on wxStyledTextCtrl (Scintilla). Since QScintilla wraps the same Scintilla library, the mapping    *
 * is nearly 1:1: auto-completion, call tips, indicators and line numbering are provided by Scintilla natively.        *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_SCRIPT_EDITOR_HPP
#define PHONOMETRICA_SCRIPT_EDITOR_HPP

#include <functional>
#include <optional>
#include <set>
#include <vector>
#include <QPointer>
#include <Qsci/qsciscintilla.h>
#include <phon/engine/language/name_resolver.hpp>
#include <phon/engine/language/token_scan.hpp>
#include <phon/gui/class_init.hpp>
#include <phon/gui/script_completion.hpp>
#include <phon/gui/script_problem.hpp>
#include <phon/gui/script_workspace.hpp>

class QTimer;
class QLabel;
class QMouseEvent;
class QContextMenuEvent;

namespace phonometrica {

class CompletionPopup;
class PhonLexer;
class RenameField;
class Runtime;
struct ScriptDiagnostic;

class ScriptEditor : public QsciScintilla
{
	Q_OBJECT

public:

	explicit ScriptEditor(QWidget *parent = nullptr);

	~ScriptEditor() override;

	// Set the runtime used by the checks of the text. Must be called once after construction.
	void setRuntime(Runtime *rt);

	// The function that finds the errors of a script (Runtime::check, with the names that the script sees when it is run
	// from this view). By default, those of a script that is run in the session.
	using Checker = std::function<std::vector<ScriptDiagnostic>(const String &text)>;
	void setChecker(Checker checker);

	// Where completion finds the names that the script does not declare.
	using SourceProvider = std::function<ScriptCompleter::Sources()>;
	void setCompletionSources(SourceProvider provider) { m_source_provider = std::move(provider); }

	// The list of the names that can be written at the caret, as when Ctrl+Space is pressed.
	void showCompletion();

	// The list of names, or nullptr if it was never shown.
	CompletionPopup *completionPopup() const { return m_popup; }

	// The name at the caret or, failing that, the function whose call contains it.
	NameHelp helpAtCaret();

	// Open the manual at the page that describes the name at the caret.
	void showManual();

	// Look for errors again soon: the names known to the script may have changed.
	void scheduleCheck();

	// The errors and the hints that are shown in the script, in the order of the text. Those that appear while a line is being typed
	// are only shown when the caret leaves the line, or after a pause.
	const QVector<ScriptProblem> &problems() const { return m_problems; }

	int errorCount() const;
	int hintCount() const { return int(m_problems.size()) - errorCount(); }

	// Move the caret to the next (or previous) error or hint, from the last to the first. Returns false if there is none.
	bool goToNextProblem(bool forward = true);

	void goToProblem(const ScriptProblem &problem);

	static QVector<ScriptCorrection> corrections(const ScriptProblem &problem);

	// Returns false if the text has changed since the error was found.
	bool correct(const ScriptProblem &problem, const ScriptCorrection &correction);

	// Correct the error at the caret, or the first one that can be on its line, with a menu if there are several ways.
	void correctAtCaret();

	// The script could not start because of `error`. Show all its errors, even if they are not checked as the user types:
	// in that case, they stay until the text is modified or the script is run again. The check may not find this one, if
	// only a part of the script was run. Returns false if the error has no place in the list: it is in another file, and
	// no import of this script accounts for it.
	bool showStartErrors(const ScriptDiagnostic &error);

	void clearStartErrors();

	// Mark the line (1-based) where a run failed and move the caret to it: its number is drawn in the error colour
	// and the line is tinted. The mark follows the line as the text is edited, and `message` is its tooltip. It stays
	// until clearRunError() (at the next run) or until the line is edited.
	void markRunError(int lineNumber, const QString &message);

	void clearRunError();

	// The breakpoints: the lines (1-based) where the script pauses when it is debugged. They follow the changes of the text.
	std::set<int> breakpoints() const;
	void setBreakpoints(const std::set<int> &breakpoints);

	// Add a breakpoint, or remove it. If no statement starts on this line, the breakpoint is on the next one that does.
	void toggleBreakpoint(int lineNumber);

	// Move the breakpoints that are on a line where no statement starts.
	void adjustBreakpoints();

	// The lines (1-based) on which a statement starts, or no value if they are not known, because the script has errors.
	using StatementLines = std::function<std::optional<std::set<int>>()>;
	void setStatementLines(StatementLines lines) { m_statement_lines = std::move(lines); }

	// Mark the line (1-based) that is being executed during a pause and go to it, or remove the mark if it is 0.
	// `innermost`: false for the line of a function that has called another one.
	void showPausedLine(int lineNumber, bool innermost = true);
	int pausedLine() const;

	// During a pause, the text that shows the value of a name when the mouse is over it, or an empty text.
	using ValueProvider = std::function<QString(const QString &name)>;
	void setValueProvider(ValueProvider provider) { m_value_provider = std::move(provider); }

	// Move the caret to the start of a line (1-based), scroll to it and focus the editor.
	void goToLine(int lineNumber);

	// Get the pair of (first, last) selected line numbers (0-based).
	std::pair<int,int> selectedLines() const;

	// The blocks, the indentation and the outline of the script, for its current text.
	const TokenScan &scan();

	// The names of the script for its current text (see resolve_names).
	const ScriptNames &names();

	// It changes with the text.
	long revision() const { return m_revision; }

	// The script (see ScriptView::runKey), or an empty text.
	QString file() const;

	// The position of the caret, in bytes.
	long caret() const { return SendScintilla(SCI_GETCURRENTPOS); }

	// Select a part of the script and scroll to it. Positions and lengths are in bytes.
	void showRange(long pos, long length);

	// Write `text` in place of several parts (position and length), which can be undone at once.
	void replaceRanges(std::vector<std::pair<long, long>> ranges, const QString &text);

	// Go to the place where the name at `pos` is declared, in this script or another one; if there are several, they are
	// listed in a menu. `quiet`: do nothing if there is none. Returns true if there is one.
	bool goToDefinition(long pos, bool quiet = false);

	// Go back to the place that the last goToDefinition() left (or another jump, see rememberPlace).
	void goBack();
	void rememberPlace();

	// List all the uses of the name at `pos` (see usesFound).
	void findUses(long pos);

	// Let the user type another name for the thing at `pos`, then change all its uses.
	void rename(long pos);

	// What writeInit() would do for the class that contains `pos`, and the name of this command.
	ClassInit classInit(long pos);
	static QString initCommand(const ClassInit &plan);

	// Write the method init of the class that contains `pos` from its fields, or add those that it does not set.
	void writeInit(long pos);

	// The search of a text: all the matches are highlighted until the text is empty.
	void setSearch(const QString &text, bool case_sensitive, bool regex);
	int matchCount() const { return int(m_matches.size()); }

	// The number of the match that is selected, from 0, or -1.
	int currentMatch() const;

	// Select the next or previous match, from the last to the first. Returns false if there is none.
	bool findMatch(bool forward);

	// The matches, as positions and lengths in bytes.
	const std::vector<std::pair<long, long>> &matches() const { return m_matches; }

	// Line (0-based) where the last run failed or, failing that, of the first error that is shown in the script, or -1.
	int errorLine() const;

	// All these lines.
	QVector<int> errorLines() const;

	// Turn the selected lines into comments, or back into code if they all are comments.
	void toggleComment();

	// Indent the selected lines, or the whole script, according to the blocks they are in.
	void reindent();

	// Folding: lines are 0-based.
	bool isFolded(int line) const;
	bool canFold(int line);
	void setFolded(int line, bool folded);

	// Fold or unfold the innermost block that contains the caret.
	void toggleFoldAtCaret();

	void foldFunctions();
	void unfoldAll();

	// Insert text at the beginning of each selected line.
	void addStartCharacter(const QString &s);

	// Remove text from the beginning of each selected line.
	void removeStartCharacter(const QString &s);

	// Enable or disable the list of names that opens as the user types, the signatures and the tooltips on names.
	void activateHints(bool value);

	bool hintsActive() const { return m_hints_active; }

	// Enable or disable the search for errors as the user types. Background parsing for
	// autocompletion is unaffected. Defaults to enabled; users who find live underlines
	// distracting can switch them off from the toolbar.
	void activateErrorChecking(bool value);

	bool errorCheckingActive() const { return m_error_checking_active; }

	// Show the hints (see script_hints.hpp) with the errors. On by default.
	void activateScriptHints(bool value);

	bool scriptHintsActive() const { return m_script_hints_active; }

	// Show the signatures of the function whose call the caret is in. QScintilla calls this when '(' is typed. It
	// replaces Scintilla's call tip, whose bevelled box cannot be styled, with a themed popup (see updateCallTip).
	void callTip() override;

signals:

	void contentModified();

	// The text has changed and has been scanned again. Sent once for a series of changes.
	void scanChanged();

	void breakpointsChanged();

	// The lines given by errorLines() may have changed.
	void errorLineChanged();

	// The list given by problems() has changed.
	void problemsChanged();

	void errorCheckingChanged(bool active);

	// Another script must be shown.
	void locationRequested(const ScriptLocation &location);

	void usesFound(const QString &name, const QVector<ScriptLocation> &uses);

	// The matches of the search, or the current one, may have changed.
	void searchChanged();

protected:

	bool event(QEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;
	void focusOutEvent(QFocusEvent *e) override;
	void hideEvent(QHideEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseDoubleClickEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	bool viewportEvent(QEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;

private slots:

	// Read the current text again, a moment after a change: update the names it declares, and look for errors.
	void runBackgroundParse();

private:

	// Space above the first line, in pixels.
	static constexpr int TOP_PADDING = 6;

	// The gutter: the breakpoints in GUTTER_PADDING, the line numbers, and the signs of the folds in FOLD_WIDTH (margin 0,
	// painted by paintEvent), a one-pixel line (margin 1), then TEXT_PADDING before the text.
	static constexpr int NUMBER_MARGIN = 0;
	static constexpr int SEPARATOR_MARGIN = 1;
	static constexpr int GUTTER_PADDING = 20;
	static constexpr int FOLD_WIDTH = 18;
	static constexpr int TEXT_PADDING = 8;

	// Width of the line numbers' margin for the current number of lines.
	void updateGutterWidth();

	// Line (0-based) marked by markRunError(), or -1.
	int runErrorLine() const;

	// Repaint the line numbers (the current line's number is highlighted).
	void updateGutter();

	// Fill and place the call tip for the call the caret is in, its current argument highlighted. With `show` false,
	// only a call tip already shown is updated (as the caret moves or the text changes); it is hidden when the caret
	// is no longer in a call that has one.
	void updateCallTip(bool show);

	void hideCallTip();

	ScriptCompleter completer();

	// Show, update or hide the list of names once a key has been typed.
	void updatePopup();
	void showPopup(const Completion &completion);
	void hidePopup();

	void acceptCompletion(const CompletionItem &item);

	// Insert a template (see CompletionItem::insert) in place of a part of the text, and select its first field. Tab then
	// goes from one field to the next.
	void insertTemplate(long start, long end, const QString &text);

	// Select the next or previous field that is not a copy of another one. The template is over when its last part is
	// reached, or when the caret leaves it: Tab indents again.
	void goToNextField(bool forward);
	void selectField(int index);
	void endTemplate();

	// Write the text of the current field in the fields that have the same label.
	void copyField();

	// The fields follow the changes of the text.
	void moveFields(long pos, long length, bool inserted);

	// The call tip: a label in a tooltip window, styled like tooltips (QLabel#callTip).
	QLabel *m_call_tip = nullptr;

	void setupEditor();

	// Margin, caret, selection, brace and indicator colours from the active theme.
	void applyTheme();

	// The text of the document in UTF-8, valid until it is modified.
	std::string_view documentText() const;

	// Bring the folds up to date with the scan, and tell the outline.
	void refreshScan();

	void updateFoldLevels();

	// The line of the text at the height of a point of the viewport, or -1 below the last one.
	int lineAt(const QPoint &pos) const;

	// The line of the gutter's fold sign under a point of the viewport, or -1.
	int foldSignAt(const QPoint &pos);

	// The line whose breakpoint is under a point of the viewport, or would be there, or -1.
	int breakpointAt(const QPoint &pos) const;

	// The breakpoints may have moved with the text.
	void followBreakpoints();

	// The block that a new line opens is closed, and the new line indented.
	void insertNewLine();

	// Align a line with its block when its first word closes or continues it (`end`, `else`, `]`…), and undo that if the
	// word turns out to be another one (`endpoint`).
	void alignTypedLine();

	// The white space at the start of a line.
	QString indentation(int line) const;

	void setIndentation(int line, const QString &space);

	// One step of indentation: a tab, or four spaces in a script that is indented with spaces.
	QString indentationUnit(const QString &reference = QString()) const;

	// `space` with `steps` more steps of indentation, or fewer if it is negative.
	QString shifted(const QString &space, int steps) const;

	// The indentation that suits a line, given that of the lines above it.
	QString expectedIndentation(int line);

	void updateProblems();

	// Highlight the uses of the name at the caret.
	void updateOccurrences();

	// Find the matches of the search again.
	void updateMatches();

	// Tint the parts of the text that have an indicator.
	void highlight(int indicator, const std::vector<std::pair<long, long>> &ranges);

	// A point of the viewport under the line of a position.
	QPoint pointBelow(long pos) const;

	ScriptProblem makeProblem(const ScriptDiagnostic &d) const;

	// Show the errors that were found, those that have just appeared included if `all` is true.
	void showProblems(bool all);

	// The caret has left the line that was being typed, or the user has stopped typing.
	void endTyping();

	// Range of the text that an error covers (at least a word, if there is one), as positions in the document.
	std::pair<long, long> problemRange(const ScriptProblem &problem) const;

	void clearIndicators();
	void underline(long from, long to, bool hint);

	// The errors under a position of the document, as the text of a tooltip.
	QString problemsAt(long pos) const;

	PhonLexer *m_lexer = nullptr;

	// See scan(). It is computed when it is needed, and at the latest when the control returns to the event loop.
	TokenScan m_scan;
	bool m_scan_outdated = true;
	bool m_levels_outdated = true;
	QTimer *m_scan_timer = nullptr;

	// The line whose fold sign is under the mouse, and whether the mouse is over the gutter.
	int m_hovered_fold = -1;
	int m_hovered_breakpoint = -1; // the same for the breakpoints
	bool m_gutter_hovered = false;

	// The last line that alignTypedLine() has aligned, and its former indentation.
	int m_aligned_line = -1;
	QString m_former_indentation;

	// See setCompletionSources(). A completer refers to m_sources.
	SourceProvider m_source_provider;
	ScriptCompleter::Sources m_sources;
	CompletionPopup *m_popup = nullptr;
	bool m_in_key = false;          // the changes come from a key: the list is updated after them
	long m_popup_caret = -1;        // the caret when the list was last updated
	bool m_popup_on_demand = false; // the list was opened by the user

	// The fields of the template that is being filled in, as ranges of the document.
	struct TemplateField
	{
		QString label;
		long start = 0;
		long end = 0;
	};
	std::vector<TemplateField> m_fields;
	int m_field = -1;

	// Runtime used by the background indexer. Borrowed; never owned.
	Runtime *m_runtime = nullptr;

	// Debounce timer that drives runBackgroundParse. Single-shot, restarted
	// on every textChanged signal.
	QTimer *m_parse_timer = nullptr;

	// See names().
	ScriptNames m_names;
	bool m_names_outdated = true;
	long m_revision = 0;

	QTimer *m_occurrence_timer = nullptr;
	std::vector<std::pair<long, long>> m_occurrences;

	QString m_search;
	bool m_search_case = false, m_search_regex = false;
	std::vector<std::pair<long, long>> m_matches;

	QPointer<RenameField> m_rename_field;

	std::set<int> m_breakpoints; // as they were last announced
	StatementLines m_statement_lines;
	ValueProvider m_value_provider;

	Checker m_checker;
	bool m_start_check = false;            // see showStartErrors()
	std::optional<ScriptProblem> m_start_error; // that of the last run, if the check does not find it
	QVector<ScriptProblem> m_found;    // the errors of the text when it was last checked
	QVector<ScriptProblem> m_problems; // those that are shown
	int m_typed_line = -1;             // the line that is being typed: new errors are not shown yet
	QTimer *m_typing_timer = nullptr;

	// Message of the line marked by markRunError().
	QString m_run_error_message;

	bool m_hints_active = false;
	bool m_error_checking_active = true;
	bool m_script_hints_active = true;

	static constexpr int ERROR_INDICATOR = 8;
	static constexpr int HINT_INDICATOR = 9;
	static constexpr int OCCURRENCE_INDICATOR = 10;
	static constexpr int MATCH_INDICATOR = 11;
	static constexpr int RUN_ERROR_MARKER = 1;
	static constexpr int BREAKPOINT_MARKER = 2;
	static constexpr int PAUSED_MARKER = 3; // the line that is executed
	static constexpr int CALLER_MARKER = 4; // that of a function that has called another one
	static constexpr int TAB_WIDTH = 4;
	static constexpr int PARSE_DEBOUNCE_MS = 150;
	static constexpr int TYPING_MS = 1000;
	static constexpr int OCCURRENCE_MS = 120;
	static constexpr int MAX_MATCHES = 20000;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_EDITOR_HPP
