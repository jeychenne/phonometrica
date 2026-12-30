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
 * Created: 21/03/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: main application window.                                                                                   *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#ifndef PHONOMETRICA_MAIN_WINDOW_HPP
#define PHONOMETRICA_MAIN_WINDOW_HPP

#include <optional>
#include <functional>
#include <memory>
#include <unordered_map>
#include <phon/gui/console.hpp>
#include <phon/gui/output_panel.hpp>
#include <phon/gui/ipa_panel.hpp>
#include <phon/gui/problems_panel.hpp>
#include <phon/application/script.hpp>
#include <phon/application/note.hpp>
#include <phon/application/dataset.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/plugin_builder.hpp>
#include <phon/application/plugin_manager.hpp>
#include <phon/application/plugin_sources.hpp>
#include <phon/gui/plugin_updater.hpp>
#include <phon/application/analysis.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/gui/conc/protocol_query_editor.hpp>
#include <QMainWindow>
#include <QTabWidget>
#include <QDockWidget>
#include <QProgressBar>
#include <QProgressDialog>
#include <QAction>
#include <QMenu>
#include <QPointer>
#include <QStringList>

class QDragEnterEvent;
class QDropEvent;

class QLabel;
class QStackedWidget;
class QToolButton;

namespace phonometrica {

class InspectorPanel;
class CommandPalette;
class RecoveryManager;
class TranscriptionStatus;
class TranscriptionWorker;
struct RecoveredSession;

class Runtime;
class Project;
class FileManager;
class Document;
class Directory;
class MissingFile;
class Annotation;
class View;
class ViewPanel;
class InfoPanel;
class ScriptView;
class SearchPanel;
class VariablesPanel;
struct ScriptLocation;
class ConcordanceView;
class AnnotationView;
class SoundView;
class AnalysisView;
struct ScriptPlot;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:

	explicit MainWindow(Runtime &rt, QWidget *parent = nullptr);

	~MainWindow() override;

	// Called after show() — loads plugins and startup scripts.
	void postInitialize();

	// Open one or more file paths. Project files (.phon-project) trigger a
	// project switch (with the usual "save before closing?" prompt); other
	// recognized files are imported into the current project. Folders are
	// imported via Project::import_directory(). Errors per-path are surfaced
	// via QMessageBox; the file manager refresh is batched at the end. Safe to
	// call from drag-drop handlers, the macOS file-open event filter, or
	// (indirectly, via queuePaths) from cold-start argv.
	void openPaths(const QStringList &paths);

	// Import ELAN files: each .eaf file is converted to a Phonometrica annotation saved next to it (same name, with
	// the .phon-annot extension), bound to the sound its media descriptor names, and added to the project (to `dir`
	// if given, otherwise to the corpus). The ELAN files are not modified.
	void importElanFiles(const QStringList &paths, Directory *dir = nullptr);

	// The same conversion, with the folder of the project that each file goes to (null for the corpus).
	void convertElanFiles(const QStringList &paths, const QList<Directory *> &dirs);

	// Add the content of a folder to the corpus (Project::import_directory), then convert the ELAN files that it
	// contains: each annotation goes to the folder of the project that matches the folder of its file. An ELAN file
	// that already has an annotation of the same name next to it was converted before and is left alone (File >
	// Import converts it again). Throws if the folder cannot be added.
	void importDirectory(const QString &path);

	// Queue file paths that come from outside the window (command line, macOS
	// file-open events): they are opened by a single openPaths() call on the next
	// turn of the event loop. Once paths have been queued, the most recent project
	// is not autoloaded any more.
	void queuePaths(const QStringList &paths);

	// Open the view of a file that is already in the project (used by the screenshot hook in main()). For an
	// annotation, a 0-based layer and a time span select and show that part of it.
	void openDocument(const QString &path, intptr_t layer = -1, double from = 0, double to = 0);

	// Open the view of a document of the project, or show it if it is already open.
	void openDocument(Document *doc) { onDocumentRequested(doc); }

	// A coding protocol the user can search with: one of the project (`protocol` is null until it is read from
	// `path`) or of a loaded plugin (`plugin` is the plugin's label).
	struct ProtocolEntry
	{
		String label;
		String path;
		String plugin;
		AutoProtocol protocol;
	};

	// The protocols of the project, sorted by path and named after the protocol (or the file, if it cannot be read),
	// then those of the loaded plugins.
	Array<ProtocolEntry> availableProtocols();

	// Search the corpus with a coding protocol: its query form, then the concordance it makes.
	void searchWithProtocol(AutoProtocol protocol);

	// The same with a protocol file, after telling the user if it is not a valid protocol.
	void searchWithProtocolFile(const String &path);

	// Open the protocol builder, which does not block the window, with the protocol of `path` if one is given.
	void openProtocolBuilder(const String &path = String());

	// Add to the project a file that the user has saved, but that has no view of its own to register it (such as a coding
	// protocol): it joins the project, as a script or a note does when it is first saved. A file that
	// the project cannot list (.txt, .tex) or that belongs to a plugin is left out. If the file is a dataset that is
	// already in the project, the dataset is read again, unless it has unsaved changes, and its view is replaced once the
	// event loop runs: a view must therefore call this last, after any dialog.
	static void addSavedFile(const String &path);

	// The same for a file that was exported: since it may be meant for another program, the user is asked whether to add
	// it. If there is nothing to ask (the project cannot list the file, or already does), `message` is displayed, unless
	// it is empty. A view must call this last too.
	static void addExportedFile(QWidget *parent, const QString &message, const String &path);

	// The file filter of dialogs that open coding protocols.
	static QString protocolFileFilter();

	// Open a file of a plugin in the editor for its kind, without adding it to the project: a script (at `line`, from 1,
	// if given), a coding protocol, or a Markdown page. A page with tables or images, which the notes editor would
	// simplify, is displayed instead (see PageView).
	void openPluginFile(const QString &path, int line = 0);

	// Display a Markdown page, read-only.
	void showPage(const QString &path);

	// Access to installed plugins, needed by dialogs that enumerate protocols (e.g. the
	// protocol builder's "Load" menu). Phonometrica is a single-MainWindow application, so the
	// static instance pointer is set in the constructor body and cleared in the destructor.
	const Array<AutoPlugin> &plugins() const;
	static MainWindow *instance() { return s_instance; }
	// Installs and updates plugins (null before the plugins are loaded).
	PluginUpdater *pluginUpdater() const { return m_plugin_updater; }

protected:

	void closeEvent(QCloseEvent *event) override;

	// Drag-and-drop of OS file URLs onto the window. Accepts any drag carrying
	// at least one local file URL; routes the drop to openPaths().
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;

	// Application-level event filter, installed on qApp in the constructor.
	// Catches QFileOpenEvent on macOS (Dock-icon drop, "Open With", or
	// double-click on an associated file) and routes the path to openPaths().
	bool eventFilter(QObject *watched, QEvent *event) override;

private slots:

	// File menu
	void onNewScript();
	void newScriptFromTemplate(Directory *folder, const QString &text);
	void onNewNote();
	void onNewAnnotation();
	void onOpenProject();
	void onAddFiles();
	void onAddFolder();
	void onCloseProject();
	void onSaveProject();
	void onSaveProjectAs();
	void onQuit();

	// Edit menu
	void onUndo();
	void onRedo();
	void onFind();
	void onReplace();

	// Analysis menu
	void onFindInAnnotations();
	void onMeasureFormants();
	void onMeasurePitch();
	void onMeasureIntensity();
	void onMeasureSpectralMoments();
	void onMeasureVoiceQuality();
	void onEditLastQuery();

	// Speech menu
	void onRecordSound();
	void onFindSilences();
	void onTranscribe();
	void onAlignTranscriptions();
	void onPhonetizeTranscriptions();
	void onTagTranscriptions();

	// The Speech commands with the files to preselect in their dialog (chosen in the file manager); with none, the
	// dialog offers every sound or annotation of the project.
	void findSilences(const Handle<Sound> &preset);
	void transcribe(const Handle<Sound> &preset);
	void alignTranscriptions(const QList<Annotation *> &preset);
	void phonetizeTranscriptions(const QList<Annotation *> &preset);
	void tagTranscriptions(const QList<Annotation *> &preset);

	// Analysis menu (data analysis / visualization)
	void onAnalyzeData();
	void onVisualizeData();

	// Start view: analyze data with file import fallback
	void onQuickAnalyzeData();

	// File menu (import/export)
	void onImportMetadata();
	void onImportElan();

	// The files of the project that were not found: the "Locate missing files" dialog, with `selected` selected.
	void showMissingFiles(MissingFile *selected = nullptr);

	// After a project is opened with missing files: say so once, and offer to locate them.
	void offerLocateMissing();

	// After a project saved by a version older than 0.9 is opened: say what could not be read.
	void warnLegacyProject();

	// Bind an annotation to a sound file chosen by the user (added to the project if needed). True if it was bound.
	bool bindSound(Annotation *annot);

	// The sound bound to `annot` changed: reopen its views that show another sound (or none), in the same place.
	void reopenWithSound(Annotation *annot);

	// Reopen the views of `doc`, in the same place, after a change that they only read when they open (the separator
	// of a CSV file, the sound of an annotation). Only the views for which `needs_reopening` is true, if it is given.
	void reopenViews(Document *doc, const std::function<bool(View *)> &needs_reopening = {});
	void onExportElan();
	void onExportMetadata();
	void onExportAnnotations();

	// File menu (other)
	void onEditPreferences();
	void onCloseCurrentView();
	void onCloseAllViews();

	// View actions (forwarded to active view in the current panel)
	void onSaveCurrentView();
	void onExecuteCurrentView();
	void onEscapeCurrentView();

	// Window menu
	void onMaximizeViewer();   // toggles between all panels hidden and the panels that were open
	void onRestoreDefaultLayout();
	void updateMaximizeAction();

	// Tab management
	void onActiveTabChanged(int index);
	void updateUndoRedoState();
	void updateFindReplaceState();

	// Plugins
	void onRunScript();
	void onInstallPlugin();
	void onManagePlugins();
	void onNewPlugin();
	void onEditPluginFiles();
	void onBuildPlugin();

	// File manager
	void onDocumentRequested(Document *doc);

	// Help menu
	void onCheckForUpdates();

private:

	void createMenus();
	void createDockWidgets();
	void createCentralWidget();
	void createPanelToggles();

	// Show the command palette (Ctrl+K).
	void showCommandPalette();

	// Show the current view's document in the inspector's File tab.
	void showCurrentDocumentInfo();

	// Show the current view's file in the project panel's Properties card.
	void showViewProperties();

	// Read the Properties card's file again (its properties were edited).
	void refreshPropertiesCard();

	// Metadata changed outside of the views: update the views whose text contains it (scripts).
	void refreshViewMetadata();

	// Metadata was edited in the inspector or imported.
	void onMetadataChanged();

	// Icon of each document tab (by type of view), in the accent colour on the current tab.
	void refreshTabIcons();

	// After a script run: let every annotation view show the layers the script appended to its annotation.
	void adoptScriptLayers();

	// File details of the current view in the status bar (e.g. sample rate and duration of a sound).
	void updateStatusDetails();

	void createStatusBar();

	QMenu *createFileMenu();
	QMenu *createEditMenu();
	QMenu *createSpeechMenu();
	QMenu *createAnalysisMenu();
	QMenu *createToolsMenu();
	QMenu *createWindowMenu();
	QMenu *createHelpMenu();

	void checkForUpdates(bool silent);

	void updateWindowTitle();
	void updateRecentProjects(const String &mostRecent = String());
	void updateSaveActions();
	void rebuildRecentMenu();
	QString lastDirectory() const;
	void setLastDirectory(const QString &path);

	// Add a view wrapped in a ViewPanel to the tab widget.
	// Without `activate`, the current tab remains the current one.
	ViewPanel *addViewTab(View *view, bool activate = true);

	// The transcription that runs in the background (see transcribe()). Its annotation is opened by
	// openTranscription(), as soon as the user is not in the middle of something else.
	void startTranscription(const Handle<Sound> &sound, const Transcriber::Options &opts);
	void cancelTranscription();
	void onTranscriptionFinished();
	void openTranscription();
	// The button of the status bar, once the transcription has ended: go to its annotation, or tell what went wrong.
	void showTranscription();
	// Before the project or the application is closed: true if no transcription is running, or if the user agrees to
	// cancel it. It is not stopped yet: the user may still change their mind.
	bool confirmStopTranscription(const QString &title);
	// Cancel the transcription and wait until it has stopped.
	void stopTranscription();
	// The status bar has nothing more to tell about the last transcription.
	void forgetTranscription();
	// Read the "whisper_log" setting (see s_whisper_log).
	static void updateWhisperLog();

	// Show `annot` in place of `old_view` (after "Save as"), in the same tab or split.
	void replaceAnnotationView(AnnotationView *old_view, const Handle<Annotation> &annot);

	void openScript(const Handle<Script> &script);

	// Show a line (1-based) of a script, opening the script if needed. `location` is its path, or the key of an unsaved
	// script (ScriptView::runKey).
	void showScriptLine(const QString &location, int line);

	// The same for a part of a script, which is selected.
	void showScriptLocation(const ScriptLocation &location);

	// The view of a script, brought to the front and opened if necessary, or null.
	ScriptView *showScript(const QString &location);

	void showSearchPanel();

	// Run a script that is not open in an editor. Its errors go to the console.
	void runScriptFile(const QString &path);
	void openNote(const Handle<Note> &note);

	void openDataset(Handle<Dataset> ds);

	// Open a concordance in a new tab and wire its signals.
	void openConcordance(Handle<Concordance> conc);

	// Remember the last query that was run, for Edit last query.
	void setLastQuery(Handle<Query> query);

	// Run the script attached to a query (if any) on the concordance that the query made (see runConcordanceScript).
	// Returns `conc`.
	Handle<Concordance> runQueryScript(const Handle<Query> &query, const Handle<Concordance> &conc);

	// Run a script on a concordance, which it gets in the variable `concordance`, with a progress dialog that can stop
	// it. If the script fails, the error is shown in the console and the concordance keeps the columns that it had.
	// Returns false in that case.
	bool runConcordanceScript(const String &path, const Handle<Concordance> &conc, const QString &failure);

	// The coding protocol a query was made with (Query::protocol_source): one of a loaded plugin, found by its file or
	// else by its name, or else read from its file. Null if the query was not made with a protocol, or if the
	// protocol cannot be found (its plugin was removed): the query is then edited as a plain text query.
	AutoProtocol findProtocol(const Query &query);

	// Edit `query` in the form of the protocol it was made with, if there is one. Returns false if there is none.
	bool editProtocolQuery(Handle<Query> query);

	// Run a protocol query editor, and open the concordance it makes.
	void runProtocolQueryEditor(ProtocolQueryEditor &editor);

	AnalysisView *openAnalysis(Handle<DataTable> source);
	AnalysisView *openAnalysis(Handle<Analysis> analysis);

	// view(plot) in scripts: show a data plot in the Explore tab of an analysis of its data (reusing one that has no
	// model and no file), or a model plot in a new analysis holding the model.
	void viewScriptPlot(const ScriptPlot &plot);

	// Bring the source data view to the front and select a specific row.
	// Used by AnalysisView's click-to-source on the EDA plot. If a view for
	// the source is already open, switches to its tab; otherwise opens a new
	// DatasetView/ConcordanceView (dispatched on the source's concrete type)
	// and then selects the row. If the row is hidden by an active filter in
	// the open view, displays an information dialog and makes no selection.
	// No-op for null sources or out-of-range rows.
	void revealSourceRow(Handle<DataTable> source, intptr_t source_row);

	// Show a dialog to pick a concordance or dataset from the project.
	// Returns a null handle if the user cancels or there are no data tables.
	Handle<DataTable> selectDataTable();

	// Connect the requests of a sound or annotation view to the main window. Called once, when the view is created:
	// a view can move between tabs and splits afterwards.
	void connectSoundView(SoundView *view);

	// Create an AnnotationView with progress feedback. Returns nullptr on failure.
	AnnotationView *createAnnotationView(const Handle<Annotation> &annot);

	// Find the ViewPanel that contains a given View, or nullptr.
	ViewPanel *findPanelForView(View *view) const;

	// Returns the ViewPanel in the current tab (or nullptr).
	ViewPanel *currentPanel() const;

	// Returns the active View in the current panel (or nullptr).
	View *currentView() const;

	// Prompt to save all modified tabs. Returns false if user cancelled.
	bool promptSaveUnsavedTabs();

	// Close one tab by index, prompting to save if modified. Returns false if cancelled.
	bool closeTab(int index);

	// Remove a tab and destroy its page (the view panel and its views), without prompting.
	void destroyTab(int index);

	// Close all views and clear project-specific state (for project switch/close).
	// Returns false if user cancelled.
	bool clearForProjectSwitch();

	// Crash recovery (see RecoveryManager): at startup, offer to restore the unsaved changes kept by a session that
	// did not end normally.
	void offerRecovery();

	// Restore a crashed session's copies: open its project if another one is open, then each document, with the
	// recovered content, unsaved. Returns the number of documents restored.
	int restoreSession(const RecoveredSession &session, QStringList &failed);

	// The project's document for a file, imported into the project if it is not in it; null if it cannot be found.
	Document *recoveryDocument(const QString &path);

	// Prompt to save the project if modified. Returns false if user cancelled.
	bool promptSaveProject();

	// Window geometry persistence (settings "mainwindow").
	void saveWindowState();
	void restoreWindowState();

	// Plugin support
	// Create the plugin manager for the plugin folders `dirs` (system, then user), with the callbacks that keep the
	// Tools menu in step with it.
	void createPluginManager(std::vector<String> dirs);
	void runStartupScripts(const String &root);
	QMenu *buildPluginMenu(Plugin *plugin);
	// Forget a command of a plugin that is about to be unloaded.
	void removePluginCommand(const String &id);
	// Whether a condition of the key "when" holds (see Plugin::known_conditions).
	bool pluginCondition(const String &name) const;
	// A message about a plugin that does not require any answer: in the tab Output.
	void notePluginMessage(const QString &msg);
	// A disabled entry in the Tools menu for a plugin that was not loaded (needs a newer version, or failed).
	void addPluginNotice(const String &path, const QString &text, const QString &tooltip);
	// Remove the entries of the plugins that were uninstalled, replaced or loaded since.
	void updatePluginNotices();
	void reportPluginError(const QString &msg);
	// Tools > Plugins > Reload all plugins.
	void onReloadPlugins();
	// Enable or disable the plugin in folder `path`.
	void setPluginEnabled(const String &path, bool enabled);
	// Load the plugin in folder `path` again, or for the first time if it had an error.
	void reloadPlugin(const String &path);
	// The plugin in folder `path` could not be enabled or loaded from the dialog.
	void reportUnloadedPlugin(const String &path, const QString &msg);
	// Uninstall the plugin in folder `path`, loaded or not.
	void uninstallPlugin(const String &path, const Plugin::Manifest &manifest);
	// Whether there is a plugin `id`, loaded or not.
	bool isPluginInstalled(const String &id) const;
	// Forget all that is remembered about a plugin that is not installed any more.
	void forgetPlugin(const String &id);
	// The same, for the plugins that versions before 1.2 did not forget completely when they were uninstalled.
	void forgetUninstalledPlugins();
	// Create the installer/updater of the user's plugins (in `user_plugin_dir`).
	void createPluginUpdater(const String &user_plugin_dir);
	// The button Edit of a page: edit its source (see PluginSources) in the notes editor or, if this editor cannot keep the
	// whole page, in the system's text editor.
	void editPage(const QString &path, bool keeps_everything);
	// Show the tab of the file `path`. Returns its view, or null if it is not open.
	View *showViewOf(const QString &path);
	// The modules that a script of a plugin runs with, whether it is the installed script or its source; no value for a
	// script that does not belong to a plugin.
	std::optional<std::vector<ModuleRef>> pluginContext(const String &path);
	// Whether the file belongs to a plugin that the user can edit.
	bool isPluginFile(const QString &path) const;
	// A loaded plugin, by id (case-insensitive) or display name; null if none.
	Plugin *findPlugin(const String &name);

	// Scripting shell functions (expose GUI dialogs to the scripting engine).
	void setShellFunctions();

	// Set up Praat integration callbacks based on the configured path.
	void setupPraat();

	Runtime &m_runtime;

	QMenu *m_recent_menu = nullptr;
	QAction *m_open_recent_action = nullptr;
	QAction *m_save_action = nullptr;
	QAction *m_save_as_action = nullptr;

	// Central area: tabbed panels (each panel contains one or more views).
	QTabWidget *m_viewer = nullptr;

	// Dock widgets
	QDockWidget *m_project_dock = nullptr;
	QDockWidget *m_console_dock = nullptr;
	QDockWidget *m_info_dock = nullptr;

	// Project file manager
	FileManager *m_file_manager = nullptr;

	// The Properties card shows a file picked in the project tree rather than the current view's file.
	bool m_card_shows_tree_pick = false;

	// Information panel (right dock)
	InfoPanel *m_info_panel = nullptr;

	// Interactive scripting console
	class Console *m_console = nullptr;

	// Output panel for measurement results
	OutputPanel *m_output = nullptr;

	// IPA symbol panel
	ProblemsPanel *m_problems_panel = nullptr;
	SearchPanel *m_search_panel = nullptr;
	VariablesPanel *m_variables_panel = nullptr;
	IpaPanel *m_ipa_panel = nullptr;

	// Edit actions (need references for enable/disable)
	QAction *m_undo_action = nullptr;
	QAction *m_redo_action = nullptr;
	QAction *m_find_action = nullptr;
	QAction *m_replace_action = nullptr;

	// Progress bar in the status bar (for loading sounds, etc.)
	QProgressBar *m_progress_bar = nullptr;

	QLabel *m_status_details = nullptr;

	// Transcription in the background: the worker, from the start until its result is opened (there is only one at a
	// time), and what the status bar tells about it. Once it has ended: the view that shows the result, and the
	// warning or error to show on demand.
	std::unique_ptr<TranscriptionWorker> m_transcription;
	TranscriptionStatus *m_transcription_status = nullptr;
	QPointer<View> m_transcription_view;
	QString m_transcription_message;

	InspectorPanel *m_inspector = nullptr;

	CommandPalette *m_palette = nullptr;

	RecoveryManager *m_recovery = nullptr;

	QStackedWidget *m_tools_stack = nullptr;

	// Progress dialog created by scripting functions (create_progress_dialog).
	std::unique_ptr<QProgressDialog> m_script_progress;

	// Last executed query (for "Edit last query" action).
	Handle<Query> m_last_query;

	// Plugin system
	QMenu *m_tools_menu = nullptr;          // Tools menu: plugin submenus, then the built-in actions
	QAction *m_plugin_separator = nullptr;   // separates plugin submenus from built-in actions
	std::unique_ptr<PluginManager> m_plugin_manager;
	PluginUpdater *m_plugin_updater = nullptr;     // child QObject
	std::unique_ptr<PluginSources> m_plugin_sources; // where the user's plugins are edited
	QToolButton *m_plugin_updates_button = nullptr; // status bar, while updates found in the background wait
	// Parallel tracking: maps Plugin* to the QAction* that owns its submenu in m_tools_menu.
	std::unordered_map<Plugin *, QAction *> m_plugin_actions;
	// Disabled menu entries for plugins that were not loaded (they need a newer Phonometrica, or failed to load).
	// The first item is the plugin's folder.
	std::vector<std::pair<String, QAction *>> m_plugin_notices;

	// Default dock layout state, captured at construction before restoreWindowState().
	QByteArray m_default_state;

	// Window > Maximize viewer (checked while every panel is hidden), and the panels it hid, shown again when the
	// viewer is restored.
	QAction *m_maximize_action = nullptr;
	QList<QDockWidget *> m_docks_before_maximize;

	// File paths waiting to be opened on the next turn of the event loop (see
	// queuePaths()).
	QStringList m_pending_paths;

	// Set once queuePaths() has received paths: the application was started to
	// open these files, not the project of the previous session.
	bool m_paths_queued = false;

	// Open the most recent project and its views, if the preferences say so and no
	// file was queued at startup.
	void autoloadRecentProject();

	// Single-instance pointer used by MainWindow::instance(). Set in the constructor body,
	// cleared in the destructor. Phonometrica is not designed to run multiple MainWindows.
	static MainWindow *s_instance;
};

} // namespace phonometrica

#endif // PHONOMETRICA_MAIN_WINDOW_HPP
