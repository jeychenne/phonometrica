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

#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <phon/gui/file_dialog.hpp>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTime>
#include <QShortcut>
#include <QApplication>
#include <QToolButton>
#include <QDialog>
#include <QPointer>
#include <QInputDialog>
#include <QMenu>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QFileInfo>
#include <QRegularExpression>
#include <phon/gui/script_view.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_outline.hpp>
#include <phon/gui/search_bar.hpp>
#include <phon/gui/console.hpp>
#include <phon/gui/font_helpers.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/project.hpp>
#include <phon/application/macros.hpp>
#include <phon/file.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/error.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/toolbar_kit.hpp>
#include <phon/gui/theme/signal_painter.hpp>

namespace phonometrica {

ScriptView::ScriptView(Runtime &rt, const Handle<Script> &script, QWidget *parent) :
	View(parent), m_runtime(rt), m_script(script)
{
	setupUi();

	if (script->has_path())
	{
		if (!filesystem::is_file(script->path()))
		{
			QMessageBox::critical(this, tr("Invalid script"),
				tr("This file doesn't exist: %1").arg(
					QString::fromUtf8(script->path().data(), (int) script->path().size())));
			return;
		}

		auto content = File::read_all(script->path());
		m_editor->setText(QString::fromUtf8(content.data(), (int) content.size()));
		// Start at the top of the script.
		m_editor->setCursorPosition(0, 0);
		updateCursorStatus();
	}

	connect(m_editor, &ScriptEditor::contentModified, this, &ScriptView::onModification);
}

ScriptView::~ScriptView()
{
	// It may belong to the inspector.
	delete m_outline;
}

QWidget *ScriptView::inspectorPage()
{
	if (!m_outline)
		m_outline = new ScriptOutline(m_editor, this);
	return m_outline;
}

QString ScriptView::inspectorPageTitle() const
{
	return tr("Outline");
}

void ScriptView::setupUi()
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	// ── Toolbar ────────────────────────────────────

	m_toolbar = new QToolBar(this);
	ToolbarKit::setupViewToolbar(m_toolbar);

	m_save_action = m_toolbar->addAction(Theme::icon(":/icons/save.svg"),
		tr("Save script (" CTRL_KEY "S)"));
	m_save_action->setEnabled(false);
	connect(m_save_action, &QAction::triggered, this, [this]() { save(); });

	ToolbarKit::addGap(m_toolbar);

	// Run, the view's main command, next to Save so that it is close at hand. While the script runs it becomes a Stop
	// button (see setRunning).
	m_run_action = new QAction(this);
	auto *run_button = ToolbarKit::addPrimary(m_toolbar, m_run_action, QStringLiteral(":/icons/play-filled.svg"));
	connect(m_run_action, &QAction::triggered, this, [this]() {
		if (m_running)
			stop();
		else
			execute();
	});
	// Same width for both labels: the menus on its right must not move when a run starts or ends.
	if (run_button)
	{
		run_button->ensurePolished();
		setRunning(true);
		int width = run_button->sizeHint().width();
		setRunning(false);
		run_button->setMinimumWidth(std::max(width, run_button->sizeHint().width()));
	}
	setRunning(false);

	ToolbarKit::addGap(m_toolbar);

	// The shortcuts work wherever the focus is in the view (see also eventFilter).
	auto add_shortcut = [this](QAction *action, const QKeySequence &shortcut) {
		action->setShortcut(shortcut);
		action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		addAction(action);
		m_shortcut_actions << action;
	};

	// -- Edit menu: indentation and comments of the current line or the selected lines --
	auto *edit_menu = new QMenu(this);
	edit_menu->setToolTipsVisible(true);
	auto *indent_action = edit_menu->addAction(Theme::icon(":/icons/arrow-right-to-line.svg"), tr("Indent"));
	indent_action->setToolTip(tr("Indent the current line or the selected lines"));
	connect(indent_action, &QAction::triggered, this, &ScriptView::onIndentSelection);
	auto *unindent_action = edit_menu->addAction(Theme::icon(":/icons/arrow-left-to-line.svg"), tr("Unindent"));
	unindent_action->setToolTip(tr("Unindent the current line or the selected lines"));
	connect(unindent_action, &QAction::triggered, this, &ScriptView::onUnindentSelection);
	auto *reindent_action = edit_menu->addAction(tr("Reindent"));
	reindent_action->setToolTip(tr("Indent the selected lines, or the whole script, according to its blocks"));
	add_shortcut(reindent_action, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
	connect(reindent_action, &QAction::triggered, this, [this]() { m_editor->reindent(); });
	edit_menu->addSeparator();
	auto *comment_action = edit_menu->addAction(Theme::icon(":/icons/hash.svg"), tr("Toggle comment"));
	comment_action->setToolTip(tr("Turn the current line or the selected lines into comments, or back into code"));
	add_shortcut(comment_action, QKeySequence(Qt::CTRL | Qt::Key_Slash));
	connect(comment_action, &QAction::triggered, this, [this]() { m_editor->toggleComment(); });
	edit_menu->addSeparator();
	auto *definition_action = edit_menu->addAction(tr("Go to definition"));
	definition_action->setToolTip(tr("Show the place where the name at the caret is declared, in this script or another one"));
	add_shortcut(definition_action, QKeySequence(Qt::Key_F12));
	connect(definition_action, &QAction::triggered, this, [this]() { m_editor->goToDefinition(m_editor->caret()); });
	auto *back_action = edit_menu->addAction(tr("Go back"));
	back_action->setToolTip(tr("Return to the place where you were before going to a definition or a use"));
	add_shortcut(back_action, QKeySequence(Qt::ALT | Qt::Key_Left));
	connect(back_action, &QAction::triggered, this, [this]() { m_editor->goBack(); });
	auto *uses_action = edit_menu->addAction(tr("Find uses"));
	uses_action->setToolTip(tr("List the places where the name at the caret is used, in all the scripts of the project or the plugin"));
	add_shortcut(uses_action, QKeySequence(Qt::SHIFT | Qt::Key_F12));
	connect(uses_action, &QAction::triggered, this, [this]() { m_editor->findUses(m_editor->caret()); });
	auto *rename_action = edit_menu->addAction(tr("Rename..."));
	rename_action->setToolTip(tr("Change the name at the caret in all the places where it is used"));
	add_shortcut(rename_action, QKeySequence(Qt::Key_F2));
	connect(rename_action, &QAction::triggered, this, [this]() { m_editor->rename(m_editor->caret()); });
	edit_menu->addSeparator();
	auto *find_action = edit_menu->addAction(Theme::icon(":/icons/search.svg"), tr("Find next"));
	add_shortcut(find_action, QKeySequence(Qt::Key_F3));
	connect(find_action, &QAction::triggered, this, [this]() { onFind(true); });
	auto *find_previous_action = edit_menu->addAction(tr("Find previous"));
	add_shortcut(find_previous_action, QKeySequence(Qt::SHIFT | Qt::Key_F3));
	connect(find_previous_action, &QAction::triggered, this, [this]() { onFind(false); });
	auto *find_scripts_action = edit_menu->addAction(tr("Find in scripts..."));
	find_scripts_action->setToolTip(tr("Find a text in all the scripts of the project or the plugin"));
	add_shortcut(find_scripts_action, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_F));
	connect(find_scripts_action, &QAction::triggered, this, [this]() {
		const QString text = m_editor->selectedText();
		emit scriptSearchRequested(text.contains(QLatin1Char('\n')) ? QString() : text);
	});
	edit_menu->addSeparator();
	auto *next_action = edit_menu->addAction(tr("Next error"));
	add_shortcut(next_action, QKeySequence(Qt::Key_F8));
	connect(next_action, &QAction::triggered, this, [this]() { m_editor->goToNextProblem(true); });
	auto *previous_action = edit_menu->addAction(tr("Previous error"));
	add_shortcut(previous_action, QKeySequence(Qt::SHIFT | Qt::Key_F8));
	connect(previous_action, &QAction::triggered, this, [this]() { m_editor->goToNextProblem(false); });
	auto *correct_action = edit_menu->addAction(tr("Correct error"));
	correct_action->setToolTip(tr("Apply the correction suggested for the error on the current line"));
	add_shortcut(correct_action, QKeySequence(Qt::CTRL | Qt::Key_Period));
	connect(correct_action, &QAction::triggered, this, [this]() { m_editor->correctAtCaret(); });
	edit_menu->addSeparator();
	auto *line_action = edit_menu->addAction(tr("Go to line..."));
	add_shortcut(line_action, QKeySequence(Qt::CTRL | Qt::Key_G));
	connect(line_action, &QAction::triggered, this, &ScriptView::onGoToLine);
	ToolbarKit::addMenuButton(m_toolbar, QStringLiteral(":/icons/pencil-line.svg"), tr("Edit"),
	                          tr("Indent or comment out lines, rename, go to a definition, an error or a line"), edit_menu);

	// -- View menu: help while typing, and the compiled code --
	auto *view_menu = new QMenu(this);
	view_menu->setToolTipsVisible(true);
	m_hint_action = view_menu->addAction(tr("Auto-completion and call tips"));
	m_hint_action->setToolTip(tr("Suggest names as you type, and show the parameters of the function you call"));
	m_hint_action->setCheckable(true);
	bool autohints = false;
	try { autohints = Settings::get_boolean("autohints"); } catch (...) { }
	m_hint_action->setChecked(autohints);
	connect(m_hint_action, &QAction::toggled, this, &ScriptView::onToggleHints);

	m_error_action = view_menu->addAction(tr("Check for errors as you type"));
	m_error_action->setToolTip(tr("Underline the errors of the script, such as an unknown name or a missing parenthesis"));
	m_error_action->setCheckable(true);
	bool error_checking = true;
	try { error_checking = Settings::get_boolean("error_checking"); } catch (...) { }
	m_error_action->setChecked(error_checking);
	connect(m_error_action, &QAction::toggled, this, &ScriptView::onToggleErrorChecking);

	m_script_hint_action = view_menu->addAction(tr("Show hints"));
	m_script_hint_action->setToolTip(tr("Underline what is probably a mistake, such as a variable that is never used"));
	m_script_hint_action->setCheckable(true);
	bool script_hints = true;
	try { script_hints = Settings::get_boolean("script_hints"); } catch (...) { }
	m_script_hint_action->setChecked(script_hints);
	m_script_hint_action->setEnabled(error_checking);
	connect(m_script_hint_action, &QAction::toggled, this, [this](bool checked) {
		m_editor->activateScriptHints(checked);
		Settings::set_value("script_hints", Variant::make(checked));
	});

	view_menu->addSeparator();
	auto *fold_action = view_menu->addAction(tr("Fold or unfold block"));
	fold_action->setToolTip(tr("Hide or show the lines of the block that contains the caret"));
	add_shortcut(fold_action, QKeySequence(Qt::CTRL | Qt::Key_M));
	connect(fold_action, &QAction::triggered, this, [this]() { m_editor->toggleFoldAtCaret(); });
	auto *fold_functions_action = view_menu->addAction(Theme::icon(":/icons/chevrons-down-up.svg"), tr("Fold all functions"));
	fold_functions_action->setToolTip(tr("Hide the lines of all functions and methods"));
	add_shortcut(fold_functions_action, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
	connect(fold_functions_action, &QAction::triggered, this, [this]() { m_editor->foldFunctions(); });
	auto *unfold_action = view_menu->addAction(Theme::icon(":/icons/chevrons-up-down.svg"), tr("Unfold all"));
	add_shortcut(unfold_action, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U));
	connect(unfold_action, &QAction::triggered, this, [this]() { m_editor->unfoldAll(); });

	view_menu->addSeparator();
	auto *bytecode_action = view_menu->addAction(Theme::icon(":/icons/binary.svg"), tr("View bytecode..."));
	bytecode_action->setToolTip(tr("Show the instructions the script compiles to"));
	connect(bytecode_action, &QAction::triggered, this, &ScriptView::onViewBytecode);
	ToolbarKit::addMenuButton(m_toolbar, QStringLiteral(":/icons/display.svg"), tr("View"),
	                          tr("Editor options, folding and bytecode"), view_menu);

	// ── Right: Help ───────────────────────────────────
	ToolbarKit::addSpacer(m_toolbar);

	auto *help_action = m_toolbar->addAction(Theme::icon(":/icons/circle-help.svg"),
		tr("Help"));
	connect(help_action, &QAction::triggered, this, [this]() {
		HelpBrowser::showPage(helpAnchor(), this);
	});

	layout->addWidget(m_toolbar);

	// ── Editor ─────────────────────────────────────

	m_editor = new ScriptEditor(this);
	m_editor->setRuntime(&m_runtime);
	m_editor->setChecker([this](const String &text) { return check(text); });
	m_editor->setCompletionSources([this]() {
		// The same names as in check().
		ScriptCompleter::Sources sources;
		sources.variables = { { "concordance", "Concordance" } };
		sources.file = runKey().toStdString();
		if (m_script->has_path())
		{
			const String path = m_script->path();
			sources.directory = QFileInfo(QString(path)).absolutePath().toStdString();
			if (m_context_provider)
				if (auto context = m_context_provider(path))
					for (const auto &module : *context)
						sources.modules.emplace_back(Runtime::module_path(module).data());
		}
		return sources;
	});
	m_editor->activateHints(autohints);
	m_editor->activateErrorChecking(error_checking);
	m_editor->activateScriptHints(script_hints);
	layout->addWidget(m_editor, 1);

	// ── Search bar ─────────────────────────────────

	m_searchbar = new SearchBar(this);
	layout->addWidget(m_searchbar);

	m_searchbar->setLive();
	connect(m_searchbar, &SearchBar::searchChanged, this, &ScriptView::updateSearch);
	connect(m_searchbar, &SearchBar::findRequested, this, [this]() { onFind(true); });
	connect(m_searchbar, &SearchBar::previousRequested, this, [this]() { onFind(false); });
	connect(m_editor, &ScriptEditor::searchChanged, this, &ScriptView::showMatches);
	connect(m_searchbar, &SearchBar::replaceRequested, this, &ScriptView::onReplace);
	connect(m_searchbar, &SearchBar::replaceAllRequested, this, &ScriptView::onReplaceAll);

	// ── Status strip ───────────────────────────────

	auto *status = new QWidget(this);
	status->setObjectName(QStringLiteral("scriptStatus"));
	status->setAttribute(Qt::WA_StyledBackground);
	auto *status_layout = new QHBoxLayout(status);
	status_layout->setContentsMargins(12, 4, 12, 4);
	status_layout->setSpacing(12);
	m_position_label = new QLabel(status);
	m_position_label->setFont(SignalPainter::monoFont(11.5));
	Theme::setTone(m_position_label, TextTone::Hint);
	m_problem_label = new QLabel(status);
	m_problem_label->setObjectName(QStringLiteral("scriptProblems"));
	m_problem_label->setCursor(Qt::PointingHandCursor);
	m_problem_label->setToolTip(tr("Click to list the errors. F8 goes to the next one."));
	m_problem_label->installEventFilter(this);
	Theme::setTone(m_problem_label, TextTone::Error);
	m_hint_label = new QLabel(status);
	m_hint_label->setObjectName(QStringLiteral("scriptHints"));
	m_hint_label->setCursor(Qt::PointingHandCursor);
	m_hint_label->setToolTip(tr("Click to list the hints. F8 goes to the next one."));
	m_hint_label->installEventFilter(this);
	Theme::setTone(m_hint_label, TextTone::Hint);
	m_run_label = new QLabel(status);
	m_run_label->installEventFilter(this);
	status_layout->addWidget(m_position_label);
	status_layout->addWidget(m_problem_label);
	status_layout->addWidget(m_hint_label);
	status_layout->addStretch();
	status_layout->addWidget(m_run_label);
	layout->addWidget(status);

	m_run_status_timer = new QTimer(this);
	m_run_status_timer->setSingleShot(true);
	m_run_status_timer->setInterval(10000);
	connect(m_run_status_timer, &QTimer::timeout, this, &ScriptView::clearFinishedStatus);
	// Not in onModification(), which is only about the script's modified state.
	connect(m_editor, &ScriptEditor::contentModified, this, &ScriptView::clearFinishedStatus);

	connect(m_editor, &QsciScintilla::cursorPositionChanged, this, &ScriptView::updateCursorStatus);
	connect(m_editor, &QsciScintilla::selectionChanged, this, &ScriptView::updateCursorStatus);
	updateCursorStatus();
	connect(m_editor, &ScriptEditor::problemsChanged, this, &ScriptView::updateProblemStatus);
	updateProblemStatus();

	// Intercept keyboard shortcuts before QScintilla swallows them.
	m_editor->installEventFilter(this);

	// QShortcuts handle Ctrl+F / Ctrl+H when a non-QScintilla child (e.g. the
	// search bar) has focus.  The event filter above handles the QScintilla case.
	auto *findShortcut = new QShortcut(QKeySequence::Find, this);
	findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(findShortcut, &QShortcut::activated, this, &ScriptView::find);

	auto *replaceShortcut = new QShortcut(QKeySequence(tr("Ctrl+H")), this);
	replaceShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(replaceShortcut, &QShortcut::activated, this, &ScriptView::replace);

	// Defer focus: setFocus() during construction is ignored because the widget
	// is not yet visible. Posting to the next event-loop tick lets Qt process
	// the show event first, so Scintilla can accept the focus.
	QTimer::singleShot(0, m_editor, [this]() { m_editor->setFocus(); });
}


// ─────────────────────────────────────────────────
//  Save
// ─────────────────────────────────────────────────

bool ScriptView::save()
{
	bool firstSave = !m_script->has_path();

	if (firstSave)
	{
		auto path = getSaveFileName(this, tr("Save script as..."),
			tr("Phonometrica script (*.phon)"),
			defaultSaveName(m_script->label(), QStringLiteral(".phon")));

		if (path.isEmpty())
			return false;

		auto bytes = path.toUtf8();
		m_script->set_path(String(bytes.constData(), bytes.size()), false);
	}

	auto text = m_editor->text().toUtf8();
	m_script->set_content(String(text.constData(), text.size()), true);
	try
	{
		m_script->save();
	}
	catch (std::exception &e)
	{
		if (firstSave)
			m_script->set_path(String(), false);
		return reportSaveError(e);
	}

	if (firstSave)
	{
		// Register the script with the project so it appears in the file manager.
		auto *project = Project::get();
		m_script->parent()->append(handle_cast<Element>(m_script), false);
		project->register_file(m_script->path(), handle_cast<Document>(m_script));
		project->modify();
		emit addedToProject();
	}

	m_save_action->setEnabled(false);
	m_script->discard_changes();
	emit titleChanged(label());
	return true;
}


// ─────────────────────────────────────────────────
//  Execute
// ─────────────────────────────────────────────────

// While a script runs: let the Stop button and the windows of the script's own dialogs receive input, stop the script
// on Escape, and ignore every other input to the application's windows (see ScriptView::execute).
class ScriptRunFilter final : public QObject
{
public:

	ScriptRunFilter(ScriptView *view, QToolButton *stop_button) : m_view(view), m_stop_button(stop_button) { }

	bool yielding = false;

protected:

	bool eventFilter(QObject *obj, QEvent *event) override
	{
		switch (event->type())
		{
			case QEvent::MouseButtonPress:
			case QEvent::MouseButtonRelease:
			case QEvent::MouseButtonDblClick:
			case QEvent::KeyPress:
			case QEvent::KeyRelease:
			case QEvent::ShortcutOverride:
			case QEvent::Shortcut:
			case QEvent::ContextMenu:
			case QEvent::Drop:
			case QEvent::DragEnter:
			case QEvent::DragMove:
			case QEvent::TouchBegin:
			case QEvent::TouchUpdate:
			case QEvent::TouchEnd:
			case QEvent::TabletPress:
			case QEvent::TabletRelease:
			case QEvent::Close:
				break;
			default:
				return false;
		}

		// Escape is a shortcut of the window: Qt turns the key press into a ShortcutOverride for the focus widget, then
		// a Shortcut for the action. Shortcuts of the window's actions (Ctrl+Q, Ctrl+K...) go to QAction objects.
		bool escape = false;
		if (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)
			escape = static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape;
		else if (event->type() == QEvent::Shortcut)
			escape = static_cast<QShortcutEvent *>(event)->key() == QKeySequence(Qt::Key_Escape);

		if (!obj->isWidgetType())
		{
			if (event->type() != QEvent::Shortcut)
				return false;
			if (escape)
				m_view->stop();
			return true;
		}

		auto *widget = static_cast<QWidget *>(obj);
		if (widget == m_stop_button)
			return false;

		// Only the user closes windows; other widgets get Close when code closes them.
		if (event->type() == QEvent::Close && !widget->isWindow())
			return false;

		// Dialogs and message boxes the script opened.
		auto *window = widget->window();
		if (qobject_cast<QDialog *>(window))
			return false;

		if (escape)
		{
			m_view->stop();
			// Claim the key so that no shortcut runs: the key press then arrives here and is dropped.
			if (event->type() == QEvent::ShortcutOverride)
				event->accept();
		}

		// A Close on a window (the main window's close button) is refused rather than dropped.
		if (event->type() == QEvent::Close)
			event->ignore();

		return true;
	}

private:

	ScriptView *m_view;
	QPointer<QToolButton> m_stop_button;
};

void ScriptView::execute()
{
	QString code;
	if (m_editor->hasSelectedText())
	{
		// Blank lines and spaces stand for the text before the selection, so that an error is reported at its line and
		// column in the script.
		int line_from, index_from, line_to, index_to;
		m_editor->getSelection(&line_from, &index_from, &line_to, &index_to);
		int column = (int) m_editor->text(line_from).left(index_from).toUtf8().size();
		code = QString(line_from, QLatin1Char('\n')) + QString(column, QLatin1Char(' ')) + m_editor->selectedText();
	}
	else
		code = m_editor->text();

	// A second Run while a script is running (from code: the run blocks user input) stops it instead.
	if (m_running)
	{
		stop();
		return;
	}

	m_editor->clearRunError();
	m_editor->clearStartErrors();
	setRunStatus(RunStatus::Running);
	m_run_timer.start();

	// The script runs on the GUI thread, but the interpreter yields to Qt every 50 ms or so (at loop iterations): the
	// window repaints, output appears as it is printed, and the Run button, now a Stop button, stays clickable. Any
	// other input to the main window and its docks is ignored until the run ends, so the user cannot close a document,
	// edit the project or start another script while this one uses them; dialogs opened by the script still work.
	// Native calls (a model fit, for instance) do not yield: the window waits until they return. RAII restores
	// everything, whatever way the run ends.
	struct RunGuard
	{
		ScriptView *view;
		Runtime &rt;
		ScriptRunFilter filter;

		RunGuard(ScriptView *v, Runtime &r, QToolButton *stop_button) : view(v), rt(r), filter(v, stop_button)
		{
			view->setRunning(true);
			QApplication::setOverrideCursor(Qt::BusyCursor);
			qApp->installEventFilter(&filter);
			rt.set_yield_hook([this]() {
				if (filter.yielding)
					return;
				filter.yielding = true;
				QApplication::processEvents(QEventLoop::AllEvents, 30);
				filter.yielding = false;
			}, 50);
			// Show the Stop button and the cursor before the run starts.
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		}

		~RunGuard()
		{
			rt.set_yield_hook(nullptr);
			qApp->removeEventFilter(&filter);
			QApplication::restoreOverrideCursor();
			view->setRunning(false);
			view->checkAgain();
			emit view->scriptFinished();
		}
	} run_guard(this, m_runtime, qobject_cast<QToolButton *>(m_toolbar->widgetForAction(m_run_action)));

	// While the script runs, the texts that it prints, the errors and the warnings go to the Output panel, and `clear()`
	// empties it. The console, which has its own hooks, is only for the commands that are typed there. The hooks are
	// restored whatever way the run ends, so that the runtime is not left with a pointer to the panel.
	auto old_print = m_runtime.output_hook();
	auto old_error = m_runtime.error_output_hook();
	auto old_clear = m_runtime.clear_output_hook();

	struct Restore
	{
		Runtime &rt;
		decltype(old_print) &print;
		decltype(old_error) &error;
		decltype(old_clear) &clear;
		~Restore()
		{
			rt.set_output_hook(std::move(print));
			rt.set_error_output_hook(std::move(error));
			rt.set_clear_output_hook(std::move(clear));
		}
	} restore{ m_runtime, old_print, old_error, old_clear };

	auto *output = OutputPanel::instance();
	if (output)
	{
		m_runtime.set_output_hook([output](std::string_view s) {
			auto qs = QString::fromUtf8(s.data(), (int) s.size());
			output->appendText(qs);
		});
		m_runtime.set_error_output_hook([output](std::string_view s) {
			auto qs = QString::fromUtf8(s.data(), (int) s.size());
			while (qs.endsWith(QLatin1Char('\n')))
				qs.chop(1);
			output->appendError(qs);
		});
		m_runtime.set_clear_output_hook([output] {
			output->clear();
		});
	}

	auto bytes = code.toUtf8();

	// If the script has a saved path, pass it through so get_script_path()
	// inside the chunk returns the file's location and import-relative
	// resolution works. For an unsaved buffer we pass an empty path, which
	// matches the legacy do_string(code) behaviour.
	String chunk_path = m_script->has_path() ? m_script->path() : String();

	try
	{
		// The two-argument do_string attributes the in-memory buffer to its
		// saved file: get_script_path() returns it, imports resolve relative
		// to it, and error frames carry it. Empty path (unsaved buffer)
		// behaves like plain do_string.
		String text(bytes.constData(), bytes.size());
		std::optional<std::vector<ModuleRef>> context;
		if (m_context_provider && !chunk_path.empty())
			context = m_context_provider(chunk_path);
		if (context)
			m_runtime.run_file_text(text, chunk_path, *context);
		else
			m_runtime.do_string(text, chunk_path);
		setRunStatus(RunStatus::Finished);
	}
	catch (RuntimeError &e)
	{
		// Pick the deepest frame whose file is this editor's buffer: the line to show in the editor. Frames of the
		// buffer carry its saved path, or no file at all for an unsaved script; frames of imported modules carry
		// their own path. If no frame is in this buffer, the error is in another file: the trace says where
		// (in the Output panel), and nothing is marked here rather than a random line of this script.
		std::vector<TraceEntry> trace;
		trace.reserve(e.frames.size());
		for (const auto &fr : e.frames) {
			trace.push_back({fr.file, fr.line, fr.function});
		}
		std::string this_file(chunk_path.data(), size_t(chunk_path.size()));
		int line = 0;
		for (const auto &entry : trace)
		{
			if (entry.file.empty() || entry.file == this_file)
			{
				line = int(entry.line);
				break;
			}
		}
		// Pre-trace fallback: nothing better to go on than the recorded line.
		if (line == 0 && trace.empty())
			line = int(e.line);

		// Stopped by the user: not an error. Say where it stopped, next to the script's output.
		if (QString::fromUtf8(e.what()).startsWith(QStringLiteral("[Interrupt]")))
		{
			if (auto *panel = OutputPanel::instance())
				panel->appendText(tr("Script stopped at line %1.\n").arg(e.line));
			setRunStatus(RunStatus::Stopped, line);
			return;
		}

		QString message = QString::fromUtf8(e.what());
		if (line > 0)
			m_editor->markRunError(line, message);
		// No line in this script: the error is in another file (an imported module).
		setRunStatus(RunStatus::Failed, line > 0 ? line : -1, message);

		if (output)
		{
			// Without a trace, the message alone would not say where the error is.
			if (trace.empty() && e.line > 0)
				trace.push_back({std::string(), e.line, std::string()});
			output->appendError(message, trace, runKey(), traceName());
		}
	}
	catch (SyntaxError &e)
	{
		// The script (or a module it imports) does not compile. The message of a syntax error is
		// [Syntax error] File "<name>" at line <n>, then the line with a caret under the error, then what is wrong.
		// The other errors found by the compiler ([Name error], [Type error]...) only say what is wrong.
		QString message = QString::fromUtf8(e.what());
		const bool is_syntax = message.startsWith(QStringLiteral("[Syntax error]"));
		// An unsaved script has no path, and neither has the error.
		const bool here = e.file == std::string(chunk_path.data(), size_t(chunk_path.size()));
		int line = here ? int(e.line) : 0;

		// What is wrong, without the header and the caret lines: the last line of the message.
		QString reason = is_syntax ? message.section(QLatin1Char('\n'), -1).trimmed() : message;
		if (line > 0)
			m_editor->markRunError(line, reason);
		setRunStatus(is_syntax ? RunStatus::SyntaxFailed : RunStatus::Failed, here ? line : -1, reason);

		// The script did not start: this error is one of those that the user can see and correct in the Problems page.
		auto error = make_diagnostic(e);
		if (!here)
		{
			error.module_file = e.file;
			error.module_line = e.line;
		}
		if (m_editor->showStartErrors(error))
		{
			emit startFailed();
		}
		else if (output)
		{
			std::vector<TraceEntry> where;
			if (e.line > 0)
				where.push_back({e.file, e.line, std::string()});
			output->appendError(message, where, runKey(), traceName());
		}
	}
	catch (std::exception &e)
	{
		setRunStatus(RunStatus::Failed, 0, QString::fromUtf8(e.what()));
		if (output)
			output->appendError(QString::fromUtf8(e.what()));
	}

	// `restore` and `run_guard` destructors put the output callbacks, the yield hook, the event filter, the cursor
	// and the Run button back in place.
}


void ScriptView::stop()
{
	if (m_running)
		m_runtime.request_interrupt();
}

QString ScriptView::runKey() const
{
	if (m_script->has_path())
		return QString::fromUtf8(m_script->path().data(), (int) m_script->path().size());
	return QStringLiteral("untitled:%1").arg(quintptr(this));
}

QString ScriptView::traceName() const
{
	// The file's name, as in the trace rows of other files; an unsaved script's label.
	if (m_script->has_path())
		return QFileInfo(runKey()).fileName();
	auto label = m_script->label();
	return QString::fromUtf8(label.data(), (int) label.size());
}

QString ScriptView::text() const
{
	return m_editor->text();
}

void ScriptView::restoreText(const QString &text)
{
	// setText() goes through contentModified, which marks the script as modified.
	m_editor->setText(text);
	m_editor->setCursorPosition(0, 0);
	if (!m_script->modified())
		onModification();
}

void ScriptView::goToLine(int line)
{
	m_editor->goToLine(line);
}

void ScriptView::updateCursorStatus()
{
	int line, index;
	m_editor->getCursorPosition(&line, &index);
	// The column as displayed, tabs expanded.
	long pos = m_editor->positionFromLineIndex(line, index);
	int column = (int) m_editor->SendScintilla(QsciScintilla::SCI_GETCOLUMN, (unsigned long) pos) + 1;
	QString text = tr("Ln %1, Col %2").arg(line + 1).arg(column);

	if (m_editor->hasSelectedText())
	{
		int line_from, index_from, line_to, index_to;
		m_editor->getSelection(&line_from, &index_from, &line_to, &index_to);
		int count = (int) m_editor->selectedText().size();
		text += QStringLiteral("  \u00B7  ");
		if (line_to > line_from)
			text += tr("%n lines", nullptr, line_to - line_from + 1) + QStringLiteral(", ");
		text += tr("%n selected", nullptr, count);
	}
	m_position_label->setText(text);
}

void ScriptView::updateProblemStatus()
{
	const int count = m_editor->errorCount(), hints = m_editor->hintCount();
	m_problem_label->setVisible(count > 0);
	m_problem_label->setText(count == 1 ? tr("1 error") : tr("%1 errors").arg(count));
	m_hint_label->setVisible(hints > 0);
	m_hint_label->setText(hints == 1 ? tr("1 hint") : tr("%1 hints").arg(hints));
}

void ScriptView::setContextProvider(ContextProvider provider)
{
	m_context_provider = std::move(provider);
	checkAgain();
}

void ScriptView::checkAgain()
{
	m_editor->scheduleCheck();
}

void ScriptView::showEvent(QShowEvent *event)
{
	View::showEvent(event);
	// Another script may have been run in the meantime, or a module that this one imports edited.
	checkAgain();
}

std::vector<ScriptDiagnostic> ScriptView::check(const String &text) const
{
	// As in execute().
	String path = m_script->has_path() ? m_script->path() : String();
	std::optional<std::vector<ModuleRef>> context;
	if (m_context_provider && !path.empty())
		context = m_context_provider(path);
	// A script that is run on a concordance gets it in this variable (see script_events.cpp). Nothing in the script says
	// that it is one, so that the name is always known.
	return m_runtime.check(text, path, context ? &*context : nullptr, { String("concordance") });
}

static QString formatDuration(qint64 ms)
{
	QLocale locale;
	if (ms < 1000)
		return QCoreApplication::translate("ScriptView", "%1 ms").arg(ms);
	double seconds = ms / 1000.0;
	if (seconds < 60)
		return QCoreApplication::translate("ScriptView", "%1 s").arg(locale.toString(seconds, 'f', seconds < 10 ? 2 : 1));
	qint64 s = ms / 1000;
	return QCoreApplication::translate("ScriptView", "%1 min %2 s").arg(s / 60).arg(s % 60);
}

void ScriptView::setRunStatus(RunStatus status, int line, const QString &details)
{
	QString text;
	TextTone tone = TextTone::Hint;
	switch (status)
	{
		case RunStatus::Running:
			text = tr("Running\u2026");
			break;
		case RunStatus::Finished:
			text = tr("Finished in %1").arg(formatDuration(m_run_timer.elapsed()));
			tone = TextTone::Success;
			break;
		case RunStatus::Stopped:
			text = line > 0 ? tr("Stopped at line %1").arg(line) : tr("Stopped");
			tone = TextTone::Warning;
			break;
		case RunStatus::Failed:
			if (line > 0)
				text = tr("Error at line %1").arg(line);
			else
				text = line < 0 ? tr("Error in another file") : tr("Error");
			tone = TextTone::Error;
			break;
		case RunStatus::SyntaxFailed:
			if (line > 0)
				text = tr("Syntax error at line %1").arg(line);
			else
				text = tr("Syntax error in another file");
			tone = TextTone::Error;
			break;
	}

	// A successful run is only reported for a while (see clearFinishedStatus).
	m_run_finished = status == RunStatus::Finished;
	if (m_run_finished)
		m_run_status_timer->start();
	else
		m_run_status_timer->stop();

	line = std::max(line, 0);
	m_run_status_line = line;
	m_run_label->setText(text);
	Theme::setTone(m_run_label, tone);

	QString tip = details;
	if (status != RunStatus::Running)
	{
		QString when = tr("Ran at %1").arg(QLocale().toString(QTime::currentTime(), QLocale::ShortFormat));
		tip = tip.isEmpty() ? when : tip + QStringLiteral("\n\n") + when;
	}
	if (line > 0)
		tip += QStringLiteral("\n") + tr("Click to go to line %1.").arg(line);
	m_run_label->setToolTip(tip);
	m_run_label->setCursor(line > 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void ScriptView::clearFinishedStatus()
{
	if (!m_run_finished)
		return;
	m_run_finished = false;
	m_run_status_timer->stop();
	m_run_label->clear();
	m_run_label->setToolTip(QString());
}

void ScriptView::setRunning(bool running)
{
	m_running = running;
	if (running)
	{
		m_run_action->setIcon(Theme::icon(QStringLiteral(":/icons/stop-filled.svg"), ThemeRole::OnAccent));
		m_run_action->setText(tr("Stop script"));
		m_run_action->setIconText(tr("Stop"));
		m_run_action->setToolTip(tr("Stop script (Esc)"));
		m_run_action->setProperty("paletteIcon", QVariant::fromValue(Theme::icon(QStringLiteral(":/icons/square.svg"))));
	}
	else
	{
		m_run_action->setIcon(Theme::icon(QStringLiteral(":/icons/play-filled.svg"), ThemeRole::OnAccent));
		m_run_action->setText(tr("Run script"));
		m_run_action->setIconText(tr("Run"));
		m_run_action->setToolTip(tr("Run script or selection (" CTRL_KEY RETURN_KEY ")"));
		m_run_action->setProperty("paletteIcon", QVariant::fromValue(Theme::icon(QStringLiteral(":/icons/play.svg"))));
	}
}


// ─────────────────────────────────────────────────
//  Modification tracking
// ─────────────────────────────────────────────────

void ScriptView::onModification()
{
	if (!m_script->modified())
	{
		m_script->set_pending_modifications();
		m_save_action->setEnabled(true);
		emit titleChanged(label());
		emit modificationChanged(true);
	}
}

bool ScriptView::isModified() const
{
	return m_script->modified();
}

void ScriptView::discardChanges()
{
	if (m_script->has_path())
		m_script->reload();
	else
		m_script->discard_changes();
}

QString ScriptView::label() const
{
	auto lbl = m_script->label();
	auto qlbl = tabLabel(QString::fromUtf8(lbl.data(), (int) lbl.size()));
	if (m_script->modified())
		qlbl += QStringLiteral(" *");
	return qlbl;
}

String ScriptView::path() const
{
	return m_script->path();
}


// ─────────────────────────────────────────────────
//  Toolbar actions
// ─────────────────────────────────────────────────

void ScriptView::onGoToLine()
{
	int line, index;
	m_editor->getCursorPosition(&line, &index);
	bool ok = false;
	int target = QInputDialog::getInt(this, tr("Go to line"), tr("Line (1 to %1):").arg(m_editor->lines()), line + 1, 1,
	                                  m_editor->lines(), 1, &ok);
	if (ok)
		m_editor->goToLine(target);
}

void ScriptView::onIndentSelection()
{
	m_editor->addStartCharacter(QStringLiteral("\t"));
}

void ScriptView::onUnindentSelection()
{
	m_editor->removeStartCharacter(QStringLiteral("\t"));
}

void ScriptView::onToggleHints(bool checked)
{
	m_editor->activateHints(checked);
}

void ScriptView::onToggleErrorChecking(bool checked)
{
	m_editor->activateErrorChecking(checked);
	m_script_hint_action->setEnabled(checked);
}

void ScriptView::onViewBytecode()
{
	try
	{
		// Runtime::disassemble compiles the buffer against the live session
		// (so names registered by the app resolve) and returns the listing
		// without running the chunk.
		auto code = m_editor->text().toUtf8();
		auto listing = m_runtime.disassemble(String(code.constData(), code.size()));
		auto text = QString::fromUtf8(listing.data(), (int) listing.size());

		// Show in a simple dialog.
		QDialog dlg(this);
		dlg.setWindowTitle(tr("Bytecode viewer"));
		dlg.resize(700, 400);
		auto *layout = new QVBoxLayout(&dlg);
		auto *view = new QPlainTextEdit(&dlg);
		view->setReadOnly(true);
		view->setPlainText(text);
		view->setFont(codeFont());
		layout->addWidget(view);
		dlg.exec();
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Syntax error"), e.what());
	}
}


// ─────────────────────────────────────────────────
//  Find / Replace
// ─────────────────────────────────────────────────

bool ScriptView::eventFilter(QObject *obj, QEvent *event)
{
	// The run status is a link to the line where the run failed or stopped.
	if (obj == m_run_label && event->type() == QEvent::MouseButtonRelease && m_run_status_line > 0)
	{
		if (static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
		{
			m_editor->goToLine(m_run_status_line);
			return true;
		}
	}

	if ((obj == m_problem_label || obj == m_hint_label) && event->type() == QEvent::MouseButtonRelease &&
	    static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
	{
		emit problemsRequested();
		return true;
	}

	if (obj == m_editor)
	{
		if (event->type() == QEvent::ShortcutOverride)
		{
			// QScintilla accepts ShortcutOverride for many key combos,
			// preventing Qt from dispatching them as shortcuts. We claim
			// Ctrl+F and Ctrl+H here so QScintilla never sees them; they
			// will arrive as a normal KeyPress which we handle below.
			auto *ke = static_cast<QKeyEvent *>(event);
			if (ke->matches(QKeySequence::Find) ||
				(ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_H))
			{
				event->accept();
				return true;
			}
			// The shortcuts of the menus: refused here, the key goes to the action.
			QKeySequence pressed(ke->keyCombination());
			QKeySequence unshifted(QKeyCombination(ke->modifiers() & ~Qt::ShiftModifier, Qt::Key(ke->key())));
			for (auto *action : m_shortcut_actions)
			{
				// `/` and `.` need Shift on some keyboards.
				const bool shifted = ke->key() == Qt::Key_Slash || ke->key() == Qt::Key_Period;
				if (action->shortcut() == pressed || (shifted && action->shortcut() == unshifted))
				{
					event->ignore();
					return true;
				}
			}
		}
		else if (event->type() == QEvent::KeyPress)
		{
			auto *ke = static_cast<QKeyEvent *>(event);
			if (ke->matches(QKeySequence::Find))
			{
				find();
				return true;
			}
			if (ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_H)
			{
				replace();
				return true;
			}
		}
	}
	return QWidget::eventFilter(obj, event);
}

void ScriptView::find()
{
	startSearch();
	m_searchbar->setSearch();
	updateSearch();
}

void ScriptView::replace()
{
	startSearch();
	m_searchbar->setSearchAndReplace();
	updateSearch();
}

void ScriptView::escape()
{
	m_searchbar->hide();
	m_editor->setFocus();
}

void ScriptView::undo()
{
	m_editor->undo();
}

void ScriptView::redo()
{
	m_editor->redo();
}

void ScriptView::startSearch()
{
	// The word or the part of a line that is selected is what the user looks for.
	if (const QString text = m_editor->selectedText(); !text.isEmpty() && !text.contains(QLatin1Char('\n')) && text != m_searchbar->searchText()
	    && !(m_searchbar->isVisible() && m_editor->currentMatch() >= 0))
		m_searchbar->setSearchText(m_searchbar->usesRegex() ? QRegularExpression::escape(text) : text);
}

void ScriptView::updateSearch()
{
	const QString text = m_searchbar->isHidden() ? QString() : m_searchbar->searchText();
	m_editor->setSearch(text, m_searchbar->isCaseSensitive(), m_searchbar->usesRegex());
}

void ScriptView::showMatches()
{
	if (m_searchbar->isHidden())
		return;
	m_searchbar->showMatches(m_editor->currentMatch(), m_editor->matchCount());
	if (m_searchbar->usesRegex() && !QRegularExpression(m_searchbar->searchText()).isValid())
		m_searchbar->showMessage(tr("Invalid expression"), true);
}

void ScriptView::onFind(bool forward)
{
	if (m_searchbar->isHidden() || m_searchbar->searchText().isEmpty())
	{
		find();
		return;
	}
	m_editor->findMatch(forward);
}

// The text that replaces `matched`. With a regular expression, $1...$9, ${n}, $0 and $$ are expanded
// (SearchBar::expandReplacement). False, after a message, if it cannot be made.
bool ScriptView::replacementFor(const QString &matched, QString &result)
{
	auto replacement = m_searchbar->replacementText();
	if (!m_searchbar->usesRegex())
	{
		result = replacement;
		return true;
	}
	QString error;
	if (!SearchBar::expandReplacement(m_searchbar->searchText(), m_searchbar->isCaseSensitive(), matched, replacement, result, error))
	{
		QMessageBox::warning(this, tr("Replace"), error);
		return false;
	}
	return true;
}

void ScriptView::onReplace()
{
	// The current match, if there is one, then on to the next.
	if (int current = m_editor->currentMatch(); current >= 0)
	{
		QString text;
		if (!replacementFor(m_editor->selectedText(), text))
			return;
		m_editor->replaceRanges({ m_editor->matches()[size_t(current)] }, text);
		updateSearch();
	}
	onFind(true);
}

void ScriptView::onReplaceAll()
{
	const auto matches = m_editor->matches();
	const QByteArray content = m_editor->text().toUtf8();
	m_editor->beginUndoAction();
	bool done = true;
	for (auto it = matches.rbegin(); it != matches.rend() && done; ++it)
	{
		// The groups depend on the pattern only: a replacement that cannot be made fails on the first match.
		QString text;
		done = replacementFor(QString::fromUtf8(content.mid(it->first, it->second)), text);
		if (done)
			m_editor->replaceRanges({ *it }, text);
	}
	m_editor->endUndoAction();
	if (!done || matches.empty())
		return;
	updateSearch();
	m_searchbar->showMessage(matches.size() == 1 ? tr("1 replaced") : tr("%1 replaced").arg(matches.size()));
}

} // namespace phonometrica
