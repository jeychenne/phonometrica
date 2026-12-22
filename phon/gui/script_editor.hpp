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

#include <Qsci/qsciscintilla.h>
#include <phon/engine/language/token_scan.hpp>
#include <phon/gui/script_index.hpp>

class QTimer;
class QLabel;
class QsciAPIs;
class QMouseEvent;
class QContextMenuEvent;

namespace phonometrica {

class PhonLexer;
class Runtime;

class ScriptEditor : public QsciScintilla
{
	Q_OBJECT

public:

	explicit ScriptEditor(QWidget *parent = nullptr);

	// Set the runtime used for background parses that feed the symbol index.
	// Must be called once after construction; until it is, user-symbol
	// autocompletion is disabled (the built-in completion list still works).
	void setRuntime(Runtime *rt);

	// Highlight a line that contains an error (1-based line number from the runtime).
	void showError(int lineNumber);

	// Paint a narrow squiggle indicator at (line, column) spanning `length`
	// bytes. Used by the live-error pipeline so the user sees a precise
	// underline on the offending token rather than the entire line.
	void showError(int line, int column, int length);

	// Clear all error highlights.
	void clearErrors();

	// Mark the line (1-based) where a run failed and move the caret to it: its number is drawn in the error colour
	// and the line is tinted. The mark follows the line as the text is edited, and `message` is its tooltip. It stays
	// until clearRunError() (at the next run) or until the line is edited.
	void markRunError(int lineNumber, const QString &message);

	void clearRunError();

	// Move the caret to the start of a line (1-based), scroll to it and focus the editor.
	void goToLine(int lineNumber);

	// Get the pair of (first, last) selected line numbers (0-based).
	std::pair<int,int> selectedLines() const;

	// The blocks, the indentation and the outline of the script, for its current text.
	const TokenScan &scan();

	// Line (0-based) of the error that is shown in the script, or -1: that of the last run or a syntax error.
	int errorLine() const;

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

	// Enable or disable auto-completion and call tips.
	void activateHints(bool value);

	bool hintsActive() const { return m_hints_active; }

	// Enable or disable live syntax-error squiggles. Background parsing for
	// autocompletion is unaffected by this toggle — only the painting of
	// squiggles. Defaults to enabled; users who find live underlines
	// distracting can switch them off from the toolbar.
	void activateErrorChecking(bool value);

	bool errorCheckingActive() const { return m_error_checking_active; }

	// Jump the caret to the first declaration of `word` in the most recent
	// script index. If `word` is empty or no declaration is recorded, shows
	// a brief "Definition not found" tooltip near the cursor and does
	// nothing. Used by the Ctrl+click handler and the context-menu action.
	void goToDefinition(const QString &word);

	// Show the signatures of the function whose call the caret is in. QScintilla calls this when '(' is typed. It
	// replaces Scintilla's call tip, whose bevelled box cannot be styled, with a themed popup (see updateCallTip).
	void callTip() override;

signals:

	void contentModified();

	// The text has changed and has been scanned again. Sent once for a series of changes.
	void scanChanged();

	// The line given by errorLine() may have changed.
	void errorLineChanged();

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

	// Re-parse the current text and (a) rebuild autocompletion from the
	// resulting user symbols, (b) paint or clear the live syntax-error
	// squiggle. Single parse drives both. Triggered on a debounced timer.
	void runBackgroundParse();

private:

	// Space above the first line, in pixels.
	static constexpr int TOP_PADDING = 6;

	// The gutter: the line numbers after GUTTER_PADDING, and the signs of the folds in FOLD_WIDTH (margin 0, painted by
	// paintEvent), a one-pixel line (margin 1), then TEXT_PADDING before the text.
	static constexpr int NUMBER_MARGIN = 0;
	static constexpr int SEPARATOR_MARGIN = 1;
	static constexpr int GUTTER_PADDING = 10;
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

	// The call tip: a label in a tooltip window, styled like tooltips (QLabel#callTip).
	QLabel *m_call_tip = nullptr;

	void setupEditor();

	// Margin, caret, selection, brace and indicator colours from the active theme.
	void applyTheme();
	void setupApis();

	// The text of the document in UTF-8, valid until it is modified.
	std::string_view documentText() const;

	// Bring the folds up to date with the scan, and tell the outline.
	void refreshScan();

	void updateFoldLevels();

	// The line of the gutter's fold sign under a point of the viewport, or -1.
	int foldSignAt(const QPoint &pos);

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

	// Paint the whole-line error indicator without moving the caret or
	// scrolling. Shared between the public showError(int) overload (which
	// adds the caret jump on top, for execute()-style flows where taking
	// the user to the error site is desired) and runBackgroundParse() (which
	// must NOT steal focus from the user — that fires on every
	// keystroke-after-pause and a transient parse error during typing is
	// normal). `lineNumber` is 1-based, matching the public showError API.
	void paintLineError(int lineNumber);

	// True iff `word` names a symbol declared in the user's script (as
	// opposed to a built-in name, an unknown name, or empty). Backs the
	// Ctrl+click and "Go to definition" context-menu entry-point checks:
	// goToDefinition itself can only navigate to user symbols, so the entry
	// points should not even offer the action for anything else. Consults
	// the most recent successful background-parse index. Const + lightweight
	// (one hash lookup) so it is safe to call from event handlers and from
	// the context-menu builder.
	bool hasUserDefinition(const QString &word) const;

	PhonLexer *m_lexer = nullptr;

	// See scan(). It is computed when it is needed, and at the latest when the control returns to the event loop.
	TokenScan m_scan;
	bool m_scan_outdated = true;
	bool m_levels_outdated = true;
	QTimer *m_scan_timer = nullptr;

	// The line whose fold sign is under the mouse, and whether the mouse is over the gutter.
	int m_hovered_fold = -1;
	bool m_gutter_hovered = false;

	// The last line that alignTypedLine() has aligned, and its former indentation.
	int m_aligned_line = -1;
	QString m_former_indentation;

	// QsciAPIs is owned by the lexer (parent pointer); we keep a non-owning
	// handle so we can clear and repopulate it on each background parse.
	QsciAPIs *m_apis = nullptr;

	// Runtime used by the background indexer. Borrowed; never owned.
	Runtime *m_runtime = nullptr;

	// Debounce timer that drives runBackgroundParse. Single-shot, restarted
	// on every textChanged signal.
	QTimer *m_parse_timer = nullptr;

	// The latest successfully-built symbol index. Used by goToDefinition for
	// click-on-symbol navigation and by rebuildApis for completion. Kept as
	// a member rather than a stack local so click handlers can query it
	// without re-parsing.
	ScriptIndex m_last_index;

	// Last live-parse error state. Populated by runBackgroundParse when a
	// parse fails; cleared by clearErrors. The hover tooltip consults these
	// to decide whether (and what) to show when the mouse dwells inside the
	// squiggle range.
	int     m_error_line = 0;        // 1-based; 0 means "no error"
	int     m_error_column = -1;     // 0-based byte column
	int     m_error_length = 0;
	QString m_error_message;

	// Message of the line marked by markRunError().
	QString m_run_error_message;

	bool m_hints_active = false;
	bool m_error_checking_active = true;

	static constexpr int ERROR_INDICATOR = 8;
	static constexpr int RUN_ERROR_MARKER = 1;
	static constexpr int TAB_WIDTH = 4;
	static constexpr int PARSE_DEBOUNCE_MS = 1000;
};

} // namespace phonometrica

#endif // PHONOMETRICA_SCRIPT_EDITOR_HPP
