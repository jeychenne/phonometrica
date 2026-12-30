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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <utility>
#include <vector>
#include <QApplication>
#include <QHBoxLayout>
#include <QToolButton>
#include <QTabBar>
#include <QStackedWidget>
#include <QMenuBar>
#include <QStatusBar>
#include <phon/gui/dialog_settings.hpp>
#include <phon/gui/file_dialog.hpp>
#include <QMessageBox>
#include <QProgressDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QDesktopServices>
#include <QUrl>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QCloseEvent>
#include <QLabel>
#include <QProcess>
#include <QThread>
#include <QMetaObject>
#include <QTimer>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileOpenEvent>
#include <QFileInfo>
#include <phon/gui/properties_card.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/script_templates.hpp>
#include <phon/gui/variables_panel.hpp>
#include <phon/application/script_events.hpp>
#include <phon/application/plugin_resources.hpp>
#include <phon/application/bindings.hpp>
#include <QCoreApplication>
#include <phon/application/audio_player.hpp>
#include <phon/application/script_layers.hpp>
#include <phon/gui/signal_figure.hpp>
#include <phon/gui/start_view.hpp>
#include <phon/gui/file_manager.hpp>
#include <phon/gui/view.hpp>
#include <phon/gui/view_panel.hpp>
#include <phon/gui/script_editor.hpp>
#include <phon/gui/script_debugger.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/script_workspace.hpp>
#include <phon/gui/search_panel.hpp>
#include <phon/gui/recovery_manager.hpp>
#include <phon/application/elan.hpp>
#include <phon/gui/missing_files_dialog.hpp>
#include <phon/gui/note_view.hpp>
#include <phon/gui/note_markdown.hpp>
#include <phon/gui/page_view.hpp>
#include <phon/gui/build_plugin_dialog.hpp>
#include <phon/gui/new_plugin_dialog.hpp>
#include <phon/gui/manage_plugins_dialog.hpp>
#include <phon/gui/plugin_files_dialog.hpp>
#include <phon/utils/front_matter.hpp>
#include <QDir>
#include <QGridLayout>
#include <QSpacerItem>
#include <QLocale>
#include <phon/application/sound.hpp>
#include <phon/gui/sound_view.hpp>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/dataset_view.hpp>
#include <phon/gui/info_panel.hpp>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/command_palette.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/plugin_commands.hpp>
#include <phon/gui/theme/signal_painter.hpp>
#include <phon/gui/help_browser.hpp>
#include <phon/gui/user_dialog.hpp>
#include <phon/gui/preferences_dialog.hpp>
#include <phon/gui/conc/query_editor.hpp>
#include <phon/gui/conc/formant_query_editor.hpp>
#include <phon/gui/conc/pitch_query_editor.hpp>
#include <phon/gui/conc/intensity_query_editor.hpp>
#include <phon/gui/conc/spectral_moments_query_editor.hpp>
#include <phon/gui/conc/voice_quality_query_editor.hpp>
#include <phon/gui/conc/concordance_view.hpp>
#include <phon/gui/analysis_view.hpp>
#include <phon/gui/plot_script.hpp>
#include <phon/gui/batch_save_dialog.hpp>
#include <phon/gui/conc/protocol_query_editor.hpp>
#include <phon/gui/conc/protocol_builder_dialog.hpp>
#include <phon/gui/transcribe_dialog.hpp>
#include <phon/gui/align_dialog.hpp>
#include <phon/gui/phonetize_dialog.hpp>
#include <phon/gui/tag_dialog.hpp>
#include <phon/gui/tagging_worker.hpp>
#include <phon/gui/alignment_worker.hpp>
#include <phon/gui/find_silences_dialog.hpp>
#include <phon/gui/process_sound_dialog.hpp>
#include <phon/gui/anonymize_dialog.hpp>
#include <phon/gui/record_sound_dialog.hpp>
#include <phon/gui/transcription_status.hpp>
#include <phon/gui/transcription_worker.hpp>
#include <phon/application/bookmark.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/application/constants.hpp>
#include <phon/application/protocol_file.hpp>
#include <phon/application/praat.hpp>
#include <phon/application/transcriber.hpp>
#include <phon/application/speech_detector.hpp>
#include <phon/application/layer_fill.hpp>
#include <phon/gui/pause_detection_widget.hpp>
#include <phon/utils/file_system.hpp>
#include <phon/utils/zip.hpp>
#include <phon/utils/helpers.hpp>
#include <phon/utils/version.hpp>
#include <phon/file.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/theme/dock_title_bar.hpp>

namespace phonometrica {

static constexpr int MAX_RECENT = 10;

MainWindow *MainWindow::s_instance = nullptr;

// The "whisper_log" setting, for the thread of a transcription: the settings can only be read on the GUI thread.
static std::atomic<bool> s_whisper_log{false};


MainWindow::MainWindow(Runtime &rt, QWidget *parent) :
	QMainWindow(parent), m_runtime(rt)
{
	s_instance = this;
	CommandRegistry::loadKeys();
	resize(1200, 800);

	// Make the left and right docks span the full height of the window.
	// The bottom dock (console/output) will only occupy the space between them,
	// underneath the central widget — matching the wx version's layout.
	setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
	setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

	createCentralWidget();
	createDockWidgets();
	createMenus();
	createPanelToggles();
	createStatusBar();

	auto *project = Project::get();
	if (project)
	{
		project->notify_update.connect([this]() {
			updateWindowTitle();
			m_file_manager->refresh();
			updateSaveActions();
			refreshPropertiesCard();
		});
		// Files not found when a project is opened: offered once the project is shown.
		project->missing_files_found.connect([this]() {
			QTimer::singleShot(0, this, &MainWindow::offerLocateMissing);
		});
		project->legacy_project_loaded.connect([this]() { warnLegacyProject(); });
		project->notify_closed.connect([this]() {
			updateWindowTitle();
			updateSaveActions();
			showViewProperties();
		});
		// Imported metadata may change the shown file's properties.
		project->metadata_updated.connect([this]() { onMetadataChanged(); });
		project->notify_error.connect([this](const String &msg) {
			// In smoke mode a modal box would hang the run forever:
			// QApplication::quit() cannot break a nested dialog event loop,
			// and offscreen there is nobody to dismiss it. Report on stderr
			// so the harness sees the failure instead.
			if (std::getenv("PHON_GUI_SMOKE"))
			{
				std::fprintf(stderr, "[project error] %s\n", msg.data());
				return;
			}
			auto qmsg = QString::fromUtf8(msg.data(), (int) msg.size());
			QMessageBox::warning(this, tr("Warning"), qmsg);
		});
		project->modification_changed.connect([this]() {
			updateSaveActions();
			updateWindowTitle();
		});
	}

	// When any document is modified, update the save actions and refresh
	// the file manager so that the modification star appears immediately.
	Document::file_modified.connect([this]() {
		refreshViewMetadata(); // a script may have changed the metadata of a document
		updateSaveActions();
		updateWindowTitle();
		m_file_manager->refresh();
		// Also refresh every open tab's title so its modified-state asterisk
		// stays in sync. This catches modification paths (e.g. cell edits in
		// concordance, undo/redo of cell edits) that fire the broadcast but
		// do not emit View::titleChanged themselves.
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (panel)
				m_viewer->setTabText(i, panel->label());
		}
	});

	updateWindowTitle();

	// Capture the default dock layout before any user customization is applied.
	m_default_state = QMainWindow::saveState();
	restoreWindowState();

	// Accept file drops on the window. Drops over child widgets that don't
	// claim them (file manager tree, viewer tabs, status bar) propagate up to
	// MainWindow::dropEvent(). Drops over the Scintilla script editor are
	// consumed by the editor (it inserts the URL as text), which matches user
	// expectations.
	setAcceptDrops(true);

	// Application-level filter so we catch QFileOpenEvent on macOS regardless
	// of which widget has focus. Uses qApp because QFileOpenEvent is delivered
	// to the QApplication object, not to any widget.
	qApp->installEventFilter(this);
}

void MainWindow::createMenus()
{
	auto *bar = menuBar();
	bar->addMenu(createFileMenu());
	bar->addMenu(createEditMenu());
	bar->addMenu(createSpeechMenu());
	bar->addMenu(createAnalysisMenu());
	bar->addMenu(createToolsMenu());
	bar->addMenu(createWindowMenu());
	bar->addMenu(createHelpMenu());

	// Alt+F... open the menus.
	for (auto *action : bar->actions())
		CommandRegistry::reserveKey(QKeySequence::mnemonic(action->text()), QString(action->text()).remove(QLatin1Char('&')));
}

QMenu *MainWindow::createFileMenu()
{
	auto *menu = new QMenu(tr("&File"), this);

	auto *new_menu = menu->addMenu(tr("New"));
	CommandRegistry::add(new_menu, "annotation.new", this, &MainWindow::onNewAnnotation);
	new_menu->addSeparator();
	CommandRegistry::add(new_menu, "script.new", this, &MainWindow::onNewScript);
	add_template_menu(new_menu, [this](const QString &text) { newScriptFromTemplate(Project::get()->scripts().get(), text); });
	CommandRegistry::add(new_menu, "note.new", this, &MainWindow::onNewNote);
	menu->addSeparator();

	CommandRegistry::add(menu, "project.open", this, &MainWindow::onOpenProject);

	m_recent_menu = menu->addMenu(tr("Recent projects"));
	rebuildRecentMenu();

	m_open_recent_action = CommandRegistry::add(menu, "project.open_recent", this, [this]() {
		try
		{
			auto lst = Settings::get_list("recent_projects");
			if (lst.empty()) return;
			if (!clearForProjectSwitch()) return;
			auto path = lst.get(1).to<String>();
			Project::get()->open(path);
			m_file_manager->refresh();
			updateRecentProjects(path);
			updateWindowTitle();
		}
		catch (std::exception &e)
		{
			QMessageBox::warning(this, tr("Error"),
				tr("Could not open project: %1").arg(e.what()));
		}
	});
	m_open_recent_action->setEnabled(m_recent_menu && !m_recent_menu->isEmpty());
	menu->addSeparator();
	CommandRegistry::add(menu, "project.add_files", this, &MainWindow::onAddFiles);
	CommandRegistry::add(menu, "project.add_folder", this, &MainWindow::onAddFolder);
	menu->addSeparator();

	m_save_action = CommandRegistry::add(menu, "project.save", this, &MainWindow::onSaveProject);
	m_save_as_action = CommandRegistry::add(menu, "project.save_as", this, &MainWindow::onSaveProjectAs);
	// Always enable save actions
	// m_save_action->setEnabled(false);
	// m_save_as_action->setEnabled(false);
	menu->addSeparator();

	CommandRegistry::add(menu, "app.preferences", this, &MainWindow::onEditPreferences);
	menu->addSeparator();

	auto *locate_action = CommandRegistry::add(menu, "project.locate_missing_files", this, [this]() { showMissingFiles(); });
	// Only disabled while the menu is open: a disabled command would ignore the key that a user may give it.
	connect(menu, &QMenu::aboutToShow, locate_action, [locate_action]() {
		locate_action->setEnabled(!Project::get()->missing_files().empty());
	});
	connect(menu, &QMenu::aboutToHide, locate_action, [locate_action]() { locate_action->setEnabled(true); });
	menu->addSeparator();
	auto *import_menu = menu->addMenu(tr("Import"));
	CommandRegistry::add(import_menu, "annotation.import_elan", this, &MainWindow::onImportElan);
	CommandRegistry::add(import_menu, "project.import_metadata", this, &MainWindow::onImportMetadata);
	PluginCommands::instance().attach(import_menu, "file.import");

	auto *export_menu = menu->addMenu(tr("Export"));
	CommandRegistry::add(export_menu, "annotation.export_text", this, &MainWindow::onExportAnnotations);
	CommandRegistry::add(export_menu, "annotation.export_elan", this, &MainWindow::onExportElan);
	CommandRegistry::add(export_menu, "project.export_metadata", this, &MainWindow::onExportMetadata);
	PluginCommands::instance().attach(export_menu, "file.export");

	menu->addSeparator();
	CommandRegistry::add(menu, "view.close", this, &MainWindow::onCloseCurrentView);
	CommandRegistry::add(menu, "view.close_all", this, &MainWindow::onCloseAllViews);
	menu->addSeparator();
	CommandRegistry::add(menu, "project.close", this, &MainWindow::onCloseProject);
	menu->addSeparator();
	CommandRegistry::add(menu, "app.quit", this, &MainWindow::onQuit);

	return menu;
}

QMenu *MainWindow::createEditMenu()
{
	auto *menu = new QMenu(tr("&Edit"), this);

	m_undo_action = CommandRegistry::add(menu, "edit.undo", this, &MainWindow::onUndo);
	m_redo_action = CommandRegistry::add(menu, "edit.redo", this, &MainWindow::onRedo);
	m_undo_action->setEnabled(false);
	m_redo_action->setEnabled(false);

	menu->addSeparator();

	m_find_action = CommandRegistry::add(menu, "edit.find", this, &MainWindow::onFind);
	m_find_action->setShortcutContext(Qt::WidgetShortcut); // display only; keyboard handled by view
	m_find_action->setEnabled(false);

	m_replace_action = CommandRegistry::add(menu, "edit.replace", this, &MainWindow::onReplace);
	m_replace_action->setShortcutContext(Qt::WidgetShortcut); // display only; keyboard handled by view
	m_replace_action->setEnabled(false);

	// Save current view (Ctrl+S)
	auto *saveView = new QAction(this);
	CommandRegistry::bind(saveView, "view.save");
	connect(saveView, &QAction::triggered, this, &MainWindow::onSaveCurrentView);
	addAction(saveView);

	// Execute script (Ctrl+Return)
	auto *execView = new QAction(this);
	CommandRegistry::bind(execView, "view.run");
	connect(execView, &QAction::triggered, this, &MainWindow::onExecuteCurrentView);
	addAction(execView);

	// Escape: not a command, as this key cannot be changed
	auto *escapeAction = new QAction(this);
	escapeAction->setShortcut(QKeySequence(Qt::Key_Escape));
	connect(escapeAction, &QAction::triggered, this, &MainWindow::onEscapeCurrentView);
	addAction(escapeAction);

	return menu;
}

QMenu *MainWindow::createAnalysisMenu()
{
	auto *menu = new QMenu(tr("&Analysis"), this);

	CommandRegistry::add(menu, "query.find_in_annotations", this, &MainWindow::onFindInAnnotations);

	// The coding protocols of the project and of the plugins, listed afresh each time the menu opens.
	auto *protocols = menu->addMenu(tr("Find with coding protocol"));
	connect(protocols, &QMenu::aboutToShow, this, [this, protocols]() {
		protocols->clear();
		bool plugin_part = false;
		for (auto &entry : availableProtocols())
		{
			if (!entry.plugin.empty() && !plugin_part && !protocols->isEmpty())
				protocols->addSeparator();
			plugin_part = !entry.plugin.empty();
			auto label = QString::fromUtf8(entry.label.data(), (int) entry.label.size());
			if (plugin_part)
				label = tr("%1 — %2").arg(QString::fromUtf8(entry.plugin.data(), (int) entry.plugin.size()), label);
			protocols->addAction(label, this, [this, entry]() {
				if (entry.protocol)
					searchWithProtocol(entry.protocol);
				else
					searchWithProtocolFile(entry.path);
			});
		}
		if (!protocols->isEmpty())
			protocols->addSeparator();
		protocols->addAction(tr("Browse..."), this, [this]() {
			auto path = getOpenFileName(this, tr("Search with coding protocol"), protocolFileFilter());
			if (!path.isEmpty())
				searchWithProtocolFile(String(path.toUtf8().constData()));
		});
	});

	menu->addSeparator();

	// Acoustic query types
	CommandRegistry::add(menu, "query.measure_formants", this, &MainWindow::onMeasureFormants);

	CommandRegistry::add(menu, "query.measure_pitch", this, &MainWindow::onMeasurePitch);

	CommandRegistry::add(menu, "query.measure_voice_quality", this, &MainWindow::onMeasureVoiceQuality);

	CommandRegistry::add(menu, "query.measure_intensity", this, &MainWindow::onMeasureIntensity);

	CommandRegistry::add(menu, "query.measure_spectral_shape", this, &MainWindow::onMeasureSpectralMoments);

	menu->addSeparator();

	CommandRegistry::add(menu, "query.edit_last", this, &MainWindow::onEditLastQuery);

	menu->addSeparator();

	CommandRegistry::add(menu, "data.analyze", this, &MainWindow::onAnalyzeData);
	CommandRegistry::add(menu, "data.visualize", this, &MainWindow::onVisualizeData);
	PluginCommands::instance().attach(menu, "analysis");

	return menu;
}

QMenu *MainWindow::createSpeechMenu()
{
	auto *menu = new QMenu(tr("&Speech"), this);

	CommandRegistry::add(menu, "sound.record", this, &MainWindow::onRecordSound);

	menu->addSeparator();

	// Process sound: the sound of the current view, or one chosen in the dialog. Sound views (in their "…" menu) and
	// the project tree offer the same submenu.
	auto *process_menu = menu->addMenu(tr("Process sound"));
	fillProcessMenu(process_menu, this, [this]() {
		std::vector<Handle<Sound>> sounds;
		if (auto *view = dynamic_cast<SoundView *>(currentView()); view && view->hasSound() && view->sound()->has_path())
			sounds.push_back(view->sound());
		return sounds;
	}, {}, true);

	// Anonymize: the sound of the current view (with its selection), or a batch of the project's annotations.
	CommandRegistry::add(menu, "sound.anonymize", this, [this]() {
		if (auto *view = dynamic_cast<SoundView *>(currentView()); view && view->hasSound() && view->sound()->has_path())
			view->anonymize();
		else
			anonymizeAnnotations(this, {});
	});

	menu->addSeparator();

	CommandRegistry::add(menu, "speech.find_silences", this, &MainWindow::onFindSilences);

	menu->addSeparator();

	CommandRegistry::add(menu, "speech.transcribe", this, &MainWindow::onTranscribe);
	// In the order of the workflow: alignment can copy the tags onto the aligned words.
	CommandRegistry::add(menu, "speech.tag", this, &MainWindow::onTagTranscriptions);
	CommandRegistry::add(menu, "speech.phonetize", this, &MainWindow::onPhonetizeTranscriptions);
	CommandRegistry::add(menu, "speech.align", this, &MainWindow::onAlignTranscriptions);
	PluginCommands::instance().attach(menu, "speech");

	return menu;
}

QMenu *MainWindow::createToolsMenu()
{
	auto *menu = new QMenu(tr("&Tools"), this);
	m_tools_menu = menu;

	// Plugin submenus will be inserted before this separator.
	m_plugin_separator = menu->addSeparator();

	CommandRegistry::add(menu, "script.run_file", this, &MainWindow::onRunScript);
	menu->addSeparator();
	CommandRegistry::add(menu, "protocol.build", this, [this]() { openProtocolBuilder(); });
	menu->addSeparator();

	// Installing and maintaining plugins.
	auto *plugins = menu->addMenu(tr("Plugins"));
	CommandRegistry::add(plugins, "plugin_manager.manage", this, &MainWindow::onManagePlugins);
	CommandRegistry::add(plugins, "plugin_manager.install_from_github", this, [this]() {
		if (m_plugin_updater) m_plugin_updater->installFromGitHub();
	});
	CommandRegistry::add(plugins, "plugin_manager.install_from_zip", this, &MainWindow::onInstallPlugin);
	CommandRegistry::add(plugins, "plugin_manager.check_for_updates", this, [this]() {
		if (m_plugin_updater) m_plugin_updater->checkForUpdates(true);
	});
	CommandRegistry::add(plugins, "plugin_manager.reload_all", this, &MainWindow::onReloadPlugins);
	plugins->addSeparator();
	// Developing plugins.
	CommandRegistry::add(plugins, "plugin_manager.new", this, &MainWindow::onNewPlugin);
	CommandRegistry::add(plugins, "plugin_manager.edit_files", this, &MainWindow::onEditPluginFiles);
	CommandRegistry::add(plugins, "plugin_manager.build_zip", this, &MainWindow::onBuildPlugin);
	plugins->addSeparator();
	CommandRegistry::add(plugins, "plugin_manager.guide", this, [this]() {
		HelpBrowser::showPage(QStringLiteral("scripting/plugins"), this);
	});

	return menu;
}

QMenu *MainWindow::createWindowMenu()
{
	auto *menu = new QMenu(tr("&Window"), this);

	// Command palette: search every command and file (also reachable from the button in the menu bar).
	auto *palette_action = CommandRegistry::add(menu, "window.command_palette", this, &MainWindow::showCommandPalette);
	palette_action->setIcon(Theme::icon(QStringLiteral(":/icons/search.svg")));
	palette_action->setShortcutContext(Qt::ApplicationShortcut);
	palette_action->setProperty("noPalette", true);
	menu->addSeparator();

	// Use a custom action for the project dock so the menu always says
	// "File manager" instead of inheriting the dock title (which shows
	// the project name).
	auto *fm_action = CommandRegistry::add(menu, "window.file_manager");
	fm_action->setCheckable(true);
	fm_action->setChecked(!m_project_dock->isHidden());
	connect(fm_action, &QAction::toggled, m_project_dock, &QDockWidget::setVisible);
	// visibilityChanged(false) is also emitted when the window is minimized, or when a tabbed dock is merely covered:
	// ticking from its argument would uncheck the action, whose toggled() would then really hide the dock. Use the
	// real state, as toggleViewAction() does.
	connect(m_project_dock, &QDockWidget::visibilityChanged, fm_action, [this, fm_action](bool) {
		fm_action->setChecked(!m_project_dock->isHidden());
	});

	menu->addAction(m_console_dock->toggleViewAction());
	menu->addAction(m_info_dock->toggleViewAction());
	CommandRegistry::bind(m_console_dock->toggleViewAction(), "window.utilities");
	CommandRegistry::bind(m_info_dock->toggleViewAction(), "window.inspector");

	menu->addSeparator();
	// Checkable: ticked while every panel is hidden, whichever way they were hidden.
	m_maximize_action = CommandRegistry::add(menu, "window.maximize_viewer", this, &MainWindow::onMaximizeViewer);
	m_maximize_action->setCheckable(true);
	for (auto *dock : {m_project_dock, m_console_dock, m_info_dock})
		connect(dock, &QDockWidget::visibilityChanged, this, &MainWindow::updateMaximizeAction);
	updateMaximizeAction();
	menu->addSeparator();
	CommandRegistry::add(menu, "window.restore_layout", this, &MainWindow::onRestoreDefaultLayout);

	return menu;
}

QMenu *MainWindow::createHelpMenu()
{
	auto *menu = new QMenu(tr("&Help"), this);

	CommandRegistry::add(menu, "help.documentation", this, [this]() {
		HelpBrowser::showPage({}, this);
	});

	CommandRegistry::add(menu, "help.scripting", this, [this]() {
		HelpBrowser::showPage(QStringLiteral("scripting/index"), this);
	});

	menu->addSeparator();

	CommandRegistry::add(menu, "help.website", this, []() {
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.phonometrica-ling.org")));
	});

	CommandRegistry::add(menu, "help.acknowledgements", this, [this]() {
		HelpBrowser::showPage(QStringLiteral("about/acknowledgements"), this);
	});

	CommandRegistry::add(menu, "help.license", this, [this]() {
		HelpBrowser::showPage(QStringLiteral("about/license"), this);
	});

	menu->addSeparator();

	CommandRegistry::add(menu, "help.sound_information", this, [this]() {
		auto formats = Sound::supported_sound_format_names();
		auto joined = String::join(formats, ", ");
		auto msg = tr("Supported sound formats on this platform:\n%1\n\n"
		              "libsndfile: version %2\n\n"
		              "RTAudio: version %3")
			.arg(QString::fromUtf8(joined.data(), (int) joined.size()))
			.arg(QString::fromUtf8(Sound::libsndfile_version().data()))
			.arg(QString::fromUtf8(Sound::rtaudio_version().data()));
		QMessageBox::information(this, tr("Sound information"), msg);
	});

	menu->addSeparator();

	CommandRegistry::add(menu, "app.check_for_updates", this, &MainWindow::onCheckForUpdates);

	CommandRegistry::add(menu, "app.about", this, [this]() {
		auto version = QString::fromStdString(utils::get_version());
		auto date = QString::fromStdString(utils::get_date());
		QMessageBox::about(this, tr("About Phonometrica"),
			tr("<h3>Phonometrica %1</h3>"
			   "<p>Release date: %2</p>"
			   "<p>An open-source platform for the annotation "
			   "and analysis of speech corpora.</p>"
			   "<p>&copy; 2019-2027 Julien Eychenne</p>"
			   "<p>&copy; 2019-2025 Léa Courdès-Murphy</p>"
			   "<p>Phonometrica is free software, distributed under the terms of the GNU General Public License, "
			   "version 3 or later. It comes with no warranty. The license and those of the components that "
			   "Phonometrica includes are in the menu Help (License, Acknowledgements).</p>")
			.arg(version, date));
	});

	return menu;
}

void MainWindow::onCheckForUpdates()
{
	checkForUpdates(false);
}

void MainWindow::checkForUpdates(bool silent)
{
	static const QString releases_url = QStringLiteral("https://api.github.com/repos/jeychenne/phonometrica/releases/latest");
	static const QString download_url = QStringLiteral("https://www.phonometrica-ling.org/download.html");

	auto *manager = new QNetworkAccessManager(this);
	QNetworkRequest request{QUrl(releases_url)};
	request.setHeader(QNetworkRequest::UserAgentHeader,
	                  QStringLiteral("Phonometrica/") + QString::fromStdString(utils::get_version()));
	request.setTransferTimeout(10000);

	auto *reply = manager->get(request);

	connect(reply, &QNetworkReply::finished, this, [this, reply, manager, silent]() {
		manager->deleteLater();

		if (reply->error() != QNetworkReply::NoError) {
			if (!silent) {
				QMessageBox::warning(this, tr("Check for Updates"),
				    tr("Could not check for updates:\n%1").arg(reply->errorString()));
			}
			reply->deleteLater();
			return;
		}

		auto doc = QJsonDocument::fromJson(reply->readAll());
		reply->deleteLater();

		if (!doc.isObject()) {
			if (!silent)
				QMessageBox::warning(this, tr("Check for Updates"), tr("Unexpected response from server."));
			return;
		}

		QString latest = doc.object().value(QStringLiteral("tag_name")).toString().trimmed();
		if (latest.startsWith('v') || latest.startsWith('V'))
			latest.remove(0, 1);

		// Compare version numbers rather than strings. A tag that is not a plain version number is never
		// reported as an update.
		auto published = utils::parse_version(latest.toStdString());
		if (!published) {
			if (!silent)
				QMessageBox::warning(this, tr("Check for Updates"), tr("Could not determine the latest version."));
			return;
		}

		QString current = QString::fromStdString(utils::get_version());

		if (*published > utils::current_version()) {
			QMessageBox msgBox(this);
			msgBox.setWindowTitle(tr("Check for Updates"));
			msgBox.setIcon(QMessageBox::Information);
			msgBox.setText(tr("A new version of Phonometrica is available: <b>%1</b>").arg(latest));
			msgBox.setInformativeText(tr("You are currently running version %1.").arg(current));
			auto *download = msgBox.addButton(tr("Download"), QMessageBox::AcceptRole);
			msgBox.addButton(QMessageBox::Close);
			msgBox.exec();
			if (msgBox.clickedButton() == download)
				QDesktopServices::openUrl(QUrl(download_url));
		} else if (!silent) {
			QMessageBox::information(this, tr("Check for Updates"),
			    tr("Phonometrica %1 is up to date.").arg(current));
		}
	});
}

void MainWindow::createCentralWidget()
{
	m_viewer = new QTabWidget(this);
	m_viewer->setObjectName(QStringLiteral("viewer"));
	m_viewer->setTabsClosable(true);
	m_viewer->setMovable(true);
	m_viewer->setDocumentMode(true);

	connect(m_viewer, &QTabWidget::tabCloseRequested, [this](int index) {
		closeTab(index);
	});

	connect(m_viewer, &QTabWidget::currentChanged, this, &MainWindow::onActiveTabChanged);

	// Double-clicking a tab (or the empty part of the tab bar) maximizes the viewer or restores the panels.
	connect(m_viewer, &QTabWidget::tabBarDoubleClicked, this, [this](int) { onMaximizeViewer(); });

	auto *start_view = new StartView(this);
	m_viewer->addTab(start_view, tr("Start"));

	connect(start_view, &StartView::openProjectRequested,    this, &MainWindow::onOpenProject);
	connect(start_view, &StartView::addFilesRequested,       this, &MainWindow::onAddFiles);
	connect(start_view, &StartView::newAnnotationRequested,  this, &MainWindow::onNewAnnotation);
	connect(start_view, &StartView::analyzeDataRequested,    this, &MainWindow::onQuickAnalyzeData);
	connect(start_view, &StartView::documentationRequested,  this, [this]() {
		HelpBrowser::showPage({}, this);
	});
	connect(start_view, &StartView::recentProjectsChanged,   this, &MainWindow::rebuildRecentMenu);
	connect(start_view, &StartView::recentProjectRequested,  this, [this](const String &path) {
		try
		{
			if (!clearForProjectSwitch()) return;
			Project::get()->open(path);
			m_file_manager->refresh();
			updateRecentProjects(path);
			updateWindowTitle();
		}
		catch (std::exception &e)
		{
			QMessageBox::warning(this, tr("Error"),
				tr("Could not open project: %1").arg(e.what()));
		}
	});

	setCentralWidget(m_viewer);
}

void MainWindow::createDockWidgets()
{
	// Project manager dock (left)
	m_project_dock = new QDockWidget(tr("Project"), this);
	m_project_dock->setObjectName(QStringLiteral("ProjectDock"));
	m_project_dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

	m_file_manager = new FileManager(Project::get(), m_project_dock);
	connect(m_file_manager, &FileManager::documentRequested, this, &MainWindow::onDocumentRequested);
	connect(m_file_manager, &FileManager::documentReloadRequested, this, [this](Document *doc) { reopenViews(doc); });
	connect(m_file_manager, &FileManager::soundBound, this, &MainWindow::reopenWithSound);

	connect(m_file_manager, &FileManager::noteRequested, this, [this](Directory *dir) {
		auto note = Handle<Note>::make(dir);
		openNote(note);
		statusBar()->showMessage(tr("New note"), 2000);
	});
	connect(m_file_manager, &FileManager::scriptRequested, this, [this](Directory *dir) {
		auto script = Handle<Script>::make(dir);
		openScript(script);
		statusBar()->showMessage(tr("New script"), 2000);
	});
	connect(m_file_manager, &FileManager::scriptTemplateRequested, this, &MainWindow::newScriptFromTemplate);
	connect(m_file_manager, &FileManager::analysisRequested, this, [this](DataTable *dt) {
		openAnalysis(Handle<DataTable>(dt));
	});
	connect(m_file_manager, &FileManager::bookmarkRequested, this, [this](TimeStamp *ts) {
		if (!ts || !ts->annotation()) return;
		onDocumentRequested(ts->annotation().get());
		// Navigate to the bookmarked location in the annotation view.
		if (auto *panel = currentPanel())
		{
			for (auto *v : panel->views())
			{
				if (auto *av = qobject_cast<AnnotationView *>(v))
				{
					av->openSelection(ts->layer(), ts->start(), ts->end());
					break;
				}
			}
		}
	});

	connect(m_file_manager, &FileManager::elanImportRequested, this, &MainWindow::importElanFiles);
	connect(m_file_manager, &FileManager::locateMissingRequested, this, &MainWindow::showMissingFiles);
	connect(m_file_manager, &FileManager::transcribeRequested, this, [this](Sound *sound) {
		transcribe(Handle<Sound>(sound));
	});
	connect(m_file_manager, &FileManager::findSilencesRequested, this, [this](Sound *sound) {
		findSilences(Handle<Sound>(sound));
	});
	connect(m_file_manager, &FileManager::tagRequested, this, &MainWindow::tagTranscriptions);
	connect(m_file_manager, &FileManager::phonetizeRequested, this, &MainWindow::phonetizeTranscriptions);
	connect(m_file_manager, &FileManager::alignRequested, this, &MainWindow::alignTranscriptions);
	connect(m_file_manager, &FileManager::scriptRunRequested, this, [this](const QString &path) {
		runScriptFile(path);
	});
	connect(m_file_manager, &FileManager::protocolEditRequested, this, [this](const QString &path) {
		openProtocolBuilder(String(path.toUtf8().constData()));
	});

	m_project_dock->setWidget(m_file_manager);
	addDockWidget(Qt::LeftDockWidgetArea, m_project_dock);
	{
		auto *bar = new DockTitleBar(m_project_dock);
		bar->addWidget(m_file_manager->headerButtons());
		m_project_dock->setTitleBarWidget(bar);
	}

	// Console & Output dock (bottom)
	m_console_dock = new QDockWidget(tr("Utilities"), this);
	m_console_dock->setObjectName(QStringLiteral("ToolsDock")); // kept: saved window layouts refer to it
	m_console_dock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::TopDockWidgetArea);

	// The panels are stacked under a row of pill tabs that doubles as the dock's title bar.
	auto *tools_stack = new QStackedWidget(m_console_dock);
	m_tools_stack = tools_stack;
	m_console = new Console(m_runtime, tools_stack);
	m_output = new OutputPanel(tools_stack);

	// Code run from the console, the Run script menu or a plugin action may have added layers to an open annotation.
	connect(m_console, &Console::codeExecuted, this, &MainWindow::adoptScriptLayers);

	// A line of an error trace was clicked: show it in its script.
	connect(m_console, &Console::locationActivated, this, &MainWindow::showScriptLine);
	connect(m_output, &OutputPanel::locationActivated, this, &MainWindow::showScriptLine);
	m_problems_panel = new ProblemsPanel(tools_stack);
	connect(m_problems_panel, &ProblemsPanel::locationActivated, this, &MainWindow::showScriptLine);
	m_search_panel = new SearchPanel(tools_stack);
	connect(m_search_panel, &SearchPanel::annotationSearchRequested, this, &MainWindow::onFindInAnnotations);
	connect(m_search_panel, &SearchPanel::locationActivated, this, [this](const ScriptLocation &location) {
		if (auto *view = qobject_cast<ScriptView *>(currentView()))
			view->editor()->rememberPlace();
		showScriptLocation(location);
	});
	m_variables_panel = new VariablesPanel(m_runtime, tools_stack);
	connect(m_variables_panel, &VariablesPanel::documentActivated, this, [this](Document *doc) {
		if (doc->parent())
			onDocumentRequested(doc);
		else
			statusBar()->showMessage(tr("This document is not in the project, so it cannot be opened"), 4000);
	});
	connect(m_console, &Console::codeExecuted, m_variables_panel, &VariablesPanel::refresh);
	// During a pause of the debugger, the call stack, the variables, and the line in its script.
	auto show_paused_line = [this]() {
		const auto &debugger = ScriptDebugger::instance();
		showScript(debugger.frames()[debugger.frame()].script);
	};
	connect(&ScriptDebugger::instance(), &ScriptDebugger::paused, this, [this, show_paused_line]() {
		// Only once: the user may prefer to follow the Output.
		if (ScriptDebugger::instance().pauseCount() == 1)
		{
			m_console_dock->show();
			m_console_dock->raise();
			m_tools_stack->setCurrentWidget(m_variables_panel);
		}
		show_paused_line();
	});
	connect(&ScriptDebugger::instance(), &ScriptDebugger::frameSelected, this, show_paused_line);
	connect(&ScriptDebugger::instance(), &ScriptDebugger::notified, m_output, [this](const QString &message) {
		m_output->appendText(message + QLatin1Char('\n'));
	});
	ScriptDebugger::allowInput(m_variables_panel);
	ScriptDebugger::allowInput(m_output);
	m_ipa_panel = new IpaPanel(tools_stack);
	tools_stack->addWidget(m_console);
	tools_stack->addWidget(m_output);
	tools_stack->addWidget(m_variables_panel);
	tools_stack->addWidget(m_problems_panel);
	tools_stack->addWidget(m_search_panel);
	tools_stack->addWidget(m_ipa_panel);

	auto *tools_tabs = new QTabBar;
	tools_tabs->setObjectName(QStringLiteral("toolsTabBar"));
	ScriptDebugger::allowInput(tools_tabs);
	tools_tabs->setDrawBase(false);
	tools_tabs->setExpanding(false);
	tools_tabs->setIconSize(QSize(14, 14));
	tools_tabs->addTab(Theme::icon(QStringLiteral(":/icons/square-terminal.svg")), tr("Console"));
	tools_tabs->addTab(Theme::icon(QStringLiteral(":/icons/list.svg")), tr("Output"));
	tools_tabs->addTab(Theme::icon(QStringLiteral(":/icons/braces.svg")), tr("Variables"));
	const int problems_tab = tools_tabs->addTab(Theme::icon(QStringLiteral(":/icons/list-x.svg")), tr("Problems"));
	tools_tabs->addTab(Theme::icon(QStringLiteral(":/icons/search.svg")), tr("Script search"));
	tools_tabs->addTab(Theme::icon(QStringLiteral(":/icons/keyboard.svg")), tr("IPA"));
	connect(m_problems_panel, &ProblemsPanel::countChanged, tools_tabs, [tools_tabs, problems_tab](int count) {
		tools_tabs->setTabText(problems_tab, count ? tr("Problems (%1)").arg(count) : tr("Problems"));
	});
	connect(tools_tabs, &QTabBar::currentChanged, tools_stack, &QStackedWidget::setCurrentIndex);
	connect(tools_stack, &QStackedWidget::currentChanged, tools_tabs, &QTabBar::setCurrentIndex);

	auto *tools_bar = new DockTitleBar(m_console_dock, false);
	tools_bar->addWidget(tools_tabs);
	tools_bar->addStretch();
	// The current page's own buttons (only the Output panel has some) sit in the strip, right of the tabs.
	auto *output_tools = m_output->headerTools();
	ScriptDebugger::allowInput(output_tools);
	tools_bar->addWidget(output_tools);
	auto update_page_tools = [=](int) { output_tools->setVisible(tools_stack->currentWidget() == m_output); };
	connect(tools_stack, &QStackedWidget::currentChanged, output_tools, update_page_tools);
	update_page_tools(0);
	m_console_dock->setTitleBarWidget(tools_bar);

	m_console_dock->setWidget(tools_stack);
	addDockWidget(Qt::BottomDockWidgetArea, m_console_dock);
	// Constrain the utilities panel to a reasonable initial height.
	resizeDocks({m_console_dock}, {150}, Qt::Vertical);

	// Information panel dock (right)
	m_info_dock = new QDockWidget(tr("Inspector"), this);
	m_info_dock->setObjectName(QStringLiteral("InfoDock"));
	m_info_dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

	m_info_panel = new InfoPanel(Project::get(), m_info_dock);
	// The information panel becomes the File tab of the inspector.
	m_inspector = new InspectorPanel(m_info_panel, m_info_dock);
	connect(m_inspector, &InspectorPanel::returnedToView, this, &MainWindow::showCurrentDocumentInfo);
	connect(m_inspector, &InspectorPanel::ipaKeyboardRequested, this, [this]() {
		m_console_dock->show();
		m_console_dock->raise();
		m_tools_stack->setCurrentWidget(m_ipa_panel);
	});
	m_info_dock->setWidget(m_inspector);
	addDockWidget(Qt::RightDockWidgetArea, m_info_dock);
	m_info_dock->setTitleBarWidget(new DockTitleBar(m_info_dock));

	// The project panel's Properties card, like the inspector, shows the file picked in the project tree, and the current
	// view's file again once the user works in the view (see eventFilter). Clicking it edits the properties in the File
	// tab, and edits made there show in the card.
	connect(m_file_manager->propertiesCard(), &PropertiesCard::activated, this, [this]() {
		if (auto doc = m_file_manager->propertiesCard()->document())
			m_info_panel->onSelectionChanged({doc.get()});
		m_info_dock->show();
		m_info_dock->raise();
		m_inspector->showFileForSelection();
	});
	connect(m_info_panel, &InfoPanel::propertiesChanged, this, &MainWindow::onMetadataChanged);
	connect(m_info_panel, &InfoPanel::soundBound, this, &MainWindow::reopenWithSound);
	connect(m_file_manager, &FileManager::selectionChanged, this, [this](QList<Document *> docs) {
		if (docs.isEmpty())
		{
			showViewProperties();
			return;
		}
		// One file: its properties; several: none (the File tab lists what they share).
		m_card_shows_tree_pick = true;
		m_file_manager->propertiesCard()->setDocument(docs.size() == 1 ? Handle<Document>(docs.first()) : Handle<Document>());
	});

	// Wire file manager selection to info panel.
	connect(m_file_manager, &FileManager::selectionChanged, m_info_panel, &InfoPanel::onSelectionChanged);
	// Picking a file in the project tree shows its properties in the inspector's File tab.
	connect(m_file_manager, &FileManager::selectionChanged, this, [this](QList<Document *> docs) {
		if (!docs.isEmpty() && m_inspector)
			m_inspector->showFileForSelection();
	});
}

void MainWindow::showCommandPalette()
{
	if (!m_palette)
	{
		m_palette = new CommandPalette(this);
		connect(m_palette, &CommandPalette::documentRequested, this, &MainWindow::onDocumentRequested);
	}
	m_palette->popup(currentView());
}

void MainWindow::createPanelToggles()
{
	// Right end of the menu bar: command palette field, record button and three buttons that show or hide the side
	// panels.
	// With a native menu bar (macOS), the buttons go to the right end of the viewer's tab bar instead, without the
	// search field (see below).
	auto *corner = new QWidget(this);
	auto *layout = new QHBoxLayout(corner);
	layout->setContentsMargins(0, 0, 6, 0);
	layout->setSpacing(2);

	// Search field look-alike that opens the command palette. With a native menu bar it is left out: the palette is
	// reached from the Window menu or with Ctrl+K (Cmd+K on macOS), as is customary there.
	const bool native_menu_bar = menuBar()->isNativeMenuBar();
	if (!native_menu_bar)
	{
		auto *search = new QPushButton(corner);
		search->setObjectName(QStringLiteral("paletteButton"));
		search->setFocusPolicy(Qt::NoFocus);
		search->setCursor(Qt::PointingHandCursor);
		CommandRegistry::setToolTip(search, tr("Search commands and files"), "window.command_palette");
		{
			auto *row = new QHBoxLayout(search);
			row->setContentsMargins(8, 0, 6, 0);
			row->setSpacing(6);
			auto *icon = new QLabel(search);
			icon->setPixmap(Theme::icon(QStringLiteral(":/icons/search.svg")).pixmap(QSize(13, 13), devicePixelRatioF()));
			auto *text = new QLabel(tr("Search commands and files"), search);
			Theme::setTone(text, TextTone::Hint);
			auto *key = new QLabel(search);
			CommandRegistry::followKeys(key, [key]() {
				key->setText(CommandRegistry::keyText("window.command_palette"));
				key->setVisible(!key->text().isEmpty());
			});
			key->setObjectName(QStringLiteral("kbd"));
			key->setFont(SignalPainter::monoFont(10.5));
			row->addWidget(icon);
			row->addWidget(text);
			row->addStretch();
			row->addWidget(key);
			// The labels let clicks through to the button.
			for (auto *label : {icon, text, key})
				label->setAttribute(Qt::WA_TransparentForMouseEvents);
		}
		search->setFixedSize(280, 26);
		connect(search, &QPushButton::clicked, this, &MainWindow::showCommandPalette);
		layout->addWidget(search);
		layout->addSpacing(10);
	}

	// Record a sound (same as File > Record sound...).
	{
		auto *button = new QToolButton(corner);
		button->setIcon(Theme::icon(QStringLiteral(":/icons/mic.svg")));
		button->setToolTip(tr("Record sound"));
		button->setIconSize(QSize(16, 16));
		button->setAutoRaise(true);
		button->setFocusPolicy(Qt::NoFocus);
		button->setProperty("panelToggle", true);
		connect(button, &QToolButton::clicked, this, &MainWindow::onRecordSound);
		layout->addWidget(button);
		layout->addSpacing(6);
	}

	auto addToggle = [this, corner, layout](QDockWidget *dock, const QString &icon, const QString &tip) {
		auto *action = new QAction(Theme::icon(icon), tip, corner);
		action->setCheckable(true);
		action->setChecked(!dock->isHidden());
		connect(action, &QAction::toggled, dock, &QDockWidget::setVisible);
		connect(dock, &QDockWidget::visibilityChanged, action, [action, dock](bool) {
			// visibilityChanged is also emitted when a tabbed dock is merely covered: use the real state.
			action->setChecked(!dock->isHidden());
		});

		auto *button = new QToolButton(corner);
		button->setDefaultAction(action);
		button->setIconSize(QSize(16, 16));
		button->setAutoRaise(true);
		button->setProperty("panelToggle", true);
		layout->addWidget(button);
	};

	addToggle(m_project_dock, QStringLiteral(":/icons/panel-left.svg"), tr("Show or hide the project panel"));
	addToggle(m_console_dock, QStringLiteral(":/icons/panel-bottom.svg"), tr("Show or hide the utilities panel"));
	addToggle(m_info_dock, QStringLiteral(":/icons/panel-right.svg"), tr("Show or hide the information panel"));

	// A native menu bar (macOS, or a global menu on Linux) does not show corner widgets: put them at the right end of
	// the viewer's tab bar instead. The top margin matches the tabs' (see QTabWidget#viewer QTabBar::tab), so that the
	// buttons are centred on them.
	if (native_menu_bar)
	{
		layout->setContentsMargins(8, 6, 8, 0);
		m_viewer->setCornerWidget(corner, Qt::TopRightCorner);
	}
	else
	{
		menuBar()->setCornerWidget(corner, Qt::TopRightCorner);
	}
}

void MainWindow::createStatusBar()
{
	m_progress_bar = new QProgressBar(this);
	m_progress_bar->setObjectName(QStringLiteral("taskProgress")); // found by this name in AnalysisView
	m_progress_bar->setMaximumWidth(200);
	m_progress_bar->setMaximumHeight(16);
	m_progress_bar->setTextVisible(false);
	m_progress_bar->setVisible(false);
	statusBar()->addPermanentWidget(m_progress_bar);

	m_transcription_status = new TranscriptionStatus(this);
	statusBar()->addPermanentWidget(m_transcription_status);
	m_transcription_status->dismiss(); // addPermanentWidget() shows it
	connect(m_transcription_status, &TranscriptionStatus::cancelRequested, this, &MainWindow::cancelTranscription);
	connect(m_transcription_status, &TranscriptionStatus::detailsRequested, this, &MainWindow::showTranscription);

	m_status_details = new QLabel(this);
	Theme::setTone(m_status_details, TextTone::Hint);
	statusBar()->addPermanentWidget(m_status_details);
	statusBar()->showMessage(tr("Ready"));
}


// ---------------------------------------------------------
//  Window title
// ---------------------------------------------------------

void MainWindow::updateWindowTitle()
{
	auto *project = Project::get();

	// Window title is always just "Phonometrica"
	setWindowTitle(tr("Phonometrica"));

	// Project name goes in the dock widget title
	if (project && m_project_dock)
	{
		auto label = project->label();
		auto title = QString::fromUtf8(label.data(), (int) label.size());
		if (project->modified())
			title += tr(" *");
		m_project_dock->setWindowTitle(title);

		// Show full project path as a tooltip on the dock title bar.
		if (project->has_path()) {
			auto &pp = project->path();
			m_project_dock->setToolTip(QString::fromUtf8(pp.data(), (int) pp.size()));
		} else {
			m_project_dock->setToolTip(tr("Not saved yet"));
		}
	}
	else if (m_project_dock)
	{
		m_project_dock->setWindowTitle(tr("Project"));
	}
}


// ---------------------------------------------------------
//  Recent projects
// ---------------------------------------------------------

void MainWindow::updateRecentProjects(const String &mostRecent)
{
	try
	{
		auto lst = Settings::get_list("recent_projects");

		if (!mostRecent.empty())
		{
			auto entry = Variant::make(mostRecent);
			auto pos = lst.index_of(entry);
			if (pos != 0)
				lst.remove_at(pos);
			lst.prepend(entry);

			while (lst.size() > MAX_RECENT)
				lst.pop();

			// The list is CoW: persist the mutation.
			Settings::set_value("recent_projects", Variant::make(lst));
		}
	}
	catch (...)
	{
	}

	rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
	if (!m_recent_menu)
		return;

	m_recent_menu->clear();

	try
	{
		auto lst = Settings::get_list("recent_projects");

		for (intptr_t i = 1; i <= lst.size() && i <= MAX_RECENT; i++)
		{
			auto path = lst.get(i).to<String>();
			auto qpath = QString::fromUtf8(path.data(), (int) path.size());
			m_recent_menu->addAction(qpath, [this, path]() {
				try
				{
					if (!clearForProjectSwitch()) return;
					Project::get()->open(path);
					m_file_manager->refresh();
					updateRecentProjects(path);
					updateWindowTitle();
				}
				catch (std::exception &e)
				{
					QMessageBox::warning(this, tr("Error"),
						tr("Could not open project: %1").arg(e.what()));
				}
			});
		}

		if (!lst.empty())
		{
			m_recent_menu->addSeparator();
			m_recent_menu->addAction(tr("Clear recent projects"), [this]() {
				Settings::reset_recent_projects();
				rebuildRecentMenu();
			});
		}
	}
	catch (...)
	{
	}

	m_recent_menu->setEnabled(!m_recent_menu->isEmpty());

	if (m_open_recent_action)
		m_open_recent_action->setEnabled(!m_recent_menu->isEmpty());

	// The Start page lists them too. Queued: this can run while one of its rows handles a click, and refreshing the
	// list deletes the rows.
	if (auto *start = findChild<StartView *>())
		QMetaObject::invokeMethod(start, &StartView::refreshRecentProjects, Qt::QueuedConnection);
}


// ---------------------------------------------------------
//  File dialog helpers
// ---------------------------------------------------------

QString MainWindow::lastDirectory() const
{
	return phonometrica::lastDirectory();
}

void MainWindow::setLastDirectory(const QString &path)
{
	phonometrica::setLastDirectory(path);
}


// ---------------------------------------------------------
//  Slots
// ---------------------------------------------------------

void MainWindow::onNewScript()
{
	auto script = Handle<Script>::make(Project::get()->scripts().get());
	openScript(script);
	statusBar()->showMessage(tr("New script"), 2000);
}

void MainWindow::newScriptFromTemplate(Directory *folder, const QString &text)
{
	openScript(Handle<Script>::make(folder));
	if (auto *view = qobject_cast<ScriptView *>(currentView()))
		view->restoreText(text);
	statusBar()->showMessage(tr("New script"), 2000);
}

void MainWindow::onNewNote()
{
	auto note = Handle<Note>::make(Project::get()->notes().get());
	openNote(note);
	statusBar()->showMessage(tr("New note"), 2000);
}

void MainWindow::onNewAnnotation()
{
	auto sounds = Project::get()->get_sounds();
	if (sounds.empty())
	{
		QMessageBox::warning(this, tr("New annotation"),
			tr("There are no sound files in the project. Please add a sound file first."));
		return;
	}

	QStringList items;
	for (auto &snd : sounds)
	{
		auto lbl = snd->browser_label();
		items << QString::fromUtf8(lbl.data(), (int) lbl.size());
	}

	bool ok = false;
	auto chosen = QInputDialog::getItem(this, tr("New annotation"),
		tr("Select a sound file:"), items, 0, false, &ok);

	if (!ok || chosen.isEmpty())
		return;

	int index = items.indexOf(chosen);
	if (index < 0)
		return;

	auto &sound = sounds[index];

	auto annot = Handle<Annotation>::make();
	annot->set_sound(sound);
	annot->create_layer(0, "default", false);

	auto *view = createAnnotationView(annot);
	if (view)
		addViewTab(view);

	statusBar()->showMessage(tr("New annotation"), 2000);
}

void MainWindow::onOpenProject()
{
	auto path = QFileDialog::getOpenFileName(this, tr("Open project"),
		lastDirectory(), tr("Phonometrica project (*.phon-project)"));

	if (path.isEmpty())
		return;

	setLastDirectory(path);

	// Close all existing views and clear state before switching projects.
	if (!clearForProjectSwitch())
		return;

	try
	{
		Project::get()->open(String(path.toUtf8().constData()));
		m_file_manager->refresh();
		updateRecentProjects(String(path.toUtf8().constData()));
		updateWindowTitle();
		statusBar()->showMessage(tr("Opened project: %1").arg(path), 3000);
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Error"),
			tr("Could not open project: %1").arg(e.what()));
	}
}

void MainWindow::onAddFiles()
{
	auto files = QFileDialog::getOpenFileNames(this, tr("Add files to project"),
		lastDirectory());

	if (files.isEmpty())
		return;

	setLastDirectory(files.first());

	auto *project = Project::get();
	int added = 0;
	QStringList elan_files; // converted to annotations (importElanFiles)

	for (auto &f : files)
	{
		if (f.endsWith(QLatin1String(".eaf"), Qt::CaseInsensitive))
		{
			elan_files << f;
			continue;
		}

		try
		{
			auto path = project->import_file(String(f.toUtf8().constData()));
			if (files.size() == 1) FileManager::chooseSheet(this, path);
			added++;
		}
		catch (std::exception &e)
		{
			QMessageBox::warning(this, tr("Import error"),
				tr("Could not import \"%1\": %2").arg(f, e.what()));
		}
	}

	m_file_manager->refresh();
	updateWindowTitle();
	if (added > 0 || elan_files.isEmpty())
		statusBar()->showMessage(tr("Added %1 file(s)").arg(added), 3000);

	if (!elan_files.isEmpty())
		importElanFiles(elan_files);
}

void MainWindow::onAddFolder()
{
	auto dir = QFileDialog::getExistingDirectory(this, tr("Add directory to project"),
		lastDirectory());

	if (dir.isEmpty())
		return;

	setLastDirectory(dir);

	try
	{
		importDirectory(dir);
		statusBar()->showMessage(tr("Added directory: %1").arg(dir), 3000);
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Import error"),
			tr("Could not import directory: %1").arg(e.what()));
	}
}

void MainWindow::onCloseProject()
{
	auto *project = Project::get();
	if (project->modified())
	{
		auto answer = QMessageBox::question(this, tr("Close project"),
			tr("The project has unsaved changes. Save before closing?"),
			QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

		if (answer == QMessageBox::Cancel)
			return;
		if (answer == QMessageBox::Save)
		{
			if (!project->has_path())
			{
				onSaveProjectAs();
				// Cancelled, or the save failed (and was reported): keep the project open.
				if (!project->has_path() || project->modified())
					return;
			}
			else
			{
				try
				{
					project->save();
				}
				catch (std::exception &e)
				{
					QMessageBox::critical(this, tr("Close project"),
						tr("Could not save the project, so it was not closed:\n%1").arg(QString::fromUtf8(e.what())));
					updateWindowTitle();
					return;
				}
			}
		}
	}

	if (!clearForProjectSwitch())
		return;

	Project::close();

	// Closing is explicit: clear the console and the output panel even if the project was empty and unsaved
	// (clearForProjectSwitch() leaves them alone in that case).
	m_console->reset();
	m_output->clear();

	m_file_manager->refresh();
	updateWindowTitle();
	statusBar()->showMessage(tr("Project closed"), 2000);
}

void MainWindow::onSaveProject()
{
	auto *project = Project::get();
	if (!project->has_path())
	{
		onSaveProjectAs();
		return;
	}

	try
	{
		// Save all modified views (annotations, scripts, etc.) first.
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (panel)
				panel->saveAll();
		}

		project->save();
		updateWindowTitle();
		m_file_manager->refresh();
		statusBar()->showMessage(tr("Project saved"), 2000);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"),
			tr("Could not save project: %1").arg(QString::fromUtf8(e.what())));
		updateWindowTitle();
		m_file_manager->refresh();
	}
}

void MainWindow::onSaveProjectAs()
{
	auto path = QFileDialog::getSaveFileName(this, tr("Save project as"),
		lastDirectory(), tr("Phonometrica project (*.phon-project)"));

	if (path.isEmpty())
		return;

	setLastDirectory(path);

	try
	{
		// Save all modified views first.
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (panel)
				panel->saveAll();
		}

		Project::get()->save(String(path.toUtf8().constData()));
		updateRecentProjects(String(path.toUtf8().constData()));
		updateWindowTitle();
		m_file_manager->refresh();
		statusBar()->showMessage(tr("Project saved as: %1").arg(path), 3000);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"),
			tr("Could not save project: %1").arg(QString::fromUtf8(e.what())));
		updateWindowTitle();
		m_file_manager->refresh();
	}
}

bool MainWindow::bindSound(Annotation *annot)
{
	auto path = getOpenFileName(this, tr("Bind annotation to sound file..."),
		tr("Sound files (*.wav *.aiff *.flac *.ogg *.mp3);;All files (*)"));
	if (path.isEmpty())
		return false;

	try
	{
		auto native = String(QFileInfo(path).absoluteFilePath().toUtf8().constData());
		auto *project = Project::get();
		project->import_file(native);
		auto sound = handle_cast<Sound>(project->get(native));
		if (!sound)
		{
			QMessageBox::warning(this, tr("Error"), tr("Could not find the sound file in the project."));
			return false;
		}
		annot->set_sound(sound);
		m_file_manager->refresh();
		return true;
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Error"), QString::fromUtf8(e.what()));
		return false;
	}
}

void MainWindow::reopenWithSound(Annotation *annot)
{
	if (!annot)
		return;
	// The views that show another sound than the one bound now, or none.
	reopenViews(annot, [annot](View *v) {
		auto *av = qobject_cast<AnnotationView *>(v);
		return av && av->sound().get() != annot->sound().get();
	});
}

void MainWindow::reopenViews(Document *doc, const std::function<bool(View *)> &needs_reopening)
{
	if (!doc)
		return;

	const int current = m_viewer->currentIndex();
	for (int i = m_viewer->count() - 1; i >= 0; i--)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;
		View *old_view = nullptr;
		for (auto *v : panel->views())
		{
			auto *av = qobject_cast<AnnotationView *>(v);
			const bool shows = av ? av->annotation().get() == doc : v->document() == doc;
			if (shows && (!needs_reopening || needs_reopening(v)))
				old_view = v;
		}
		if (!old_view)
			continue;

		// In a split (an annotation next to a concordance), the new view takes the old one's place in the split.
		if (panel->isSplit())
		{
			if (auto *annot = dynamic_cast<Annotation *>(doc))
			{
				if (auto *view = createAnnotationView(Handle<Annotation>(annot)))
				{
					panel->removeView(old_view);
					panel->addView(view);
				}
			}
			continue;
		}

		// On its own in a tab: close the tab and open the document again at the same position. An annotation keeps
		// its changes (they are in the annotation, not in the view).
		const int count = m_viewer->count();
		destroyTab(i);
		// Opened directly: onDocumentRequested would only bring forward another view of the document, if there is one.
		try
		{
			if (auto *annot = dynamic_cast<Annotation *>(doc))
			{
				if (auto *view = createAnnotationView(Handle<Annotation>(annot)))
					addViewTab(view);
			}
			else if (auto *ds = dynamic_cast<Dataset *>(doc))
			{
				openDataset(Handle<Dataset>(ds));
			}
		}
		catch (std::exception &e)
		{
			auto label = doc->label();
			QMessageBox::critical(this, tr("Cannot open file"), tr("Could not open \"%1\" again:\n%2")
				.arg(QString::fromUtf8(label.data(), (int) label.size()), QString::fromUtf8(e.what())));
		}
		if (m_viewer->count() != count)
			continue; // could not be opened again: the error was reported
		int last = m_viewer->count() - 1;
		if (last != i)
			m_viewer->tabBar()->moveTab(last, i);
	}
	if (current >= 0 && current < m_viewer->count())
		m_viewer->setCurrentIndex(current);
	updateWindowTitle();
}

void MainWindow::replaceAnnotationView(AnnotationView *old_view, const Handle<Annotation> &annot)
{
	ViewPanel *panel = nullptr;
	int index = -1;
	for (int i = 0; i < m_viewer->count() && !panel; i++)
	{
		auto *p = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (p && p->views().contains(old_view)) { panel = p; index = i; }
	}
	if (!panel)
		return;   // the view is gone already

	auto *view = createAnnotationView(annot);
	if (!view)
		return;

	// The original annotation, whose unsaved changes are now in `annot`. It is reverted once its view is gone.
	Handle<Annotation> original = old_view->annotation();

	if (panel->isSplit())
	{
		// In a split (e.g. next to a concordance), the new view takes the old one's place in the split.
		panel->removeView(old_view);
		panel->addView(view);
	}
	else
	{
		destroyTab(index);
		addViewTab(view);
		int last = m_viewer->count() - 1;
		if (last != index && index < m_viewer->count())
			m_viewer->tabBar()->moveTab(last, index);
		m_viewer->setCurrentIndex(index);
	}

	try
	{
		if (original->has_path())
			original->reload();
		else
			original->discard_changes();
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Save annotation as"),
			tr("The new file was saved, but the original annotation could not be reloaded:\n%1").arg(e.what()));
	}
	updateWindowTitle();
}

void MainWindow::offerLocateMissing()
{
	auto count = Project::get()->missing_files().size();
	if (count == 0)
		return;

	if (std::getenv("PHON_GUI_SMOKE"))
	{
		std::fprintf(stderr, "[project] %ld missing file(s)\n", (long) count);
		return;
	}

	QMessageBox box(this);
	box.setIcon(QMessageBox::Warning);
	box.setWindowTitle(tr("Missing files"));
	box.setText(tr("%n file(s) of this project were not found.", nullptr, int(count)));
	box.setInformativeText(tr("They may have been moved or renamed, or be on a drive that is not connected. They are "
	                          "kept in the project, in gray, until you locate them."));
	auto *locate = box.addButton(tr("Locate..."), QMessageBox::AcceptRole);
	box.addButton(tr("Not now"), QMessageBox::RejectRole);
	box.setDefaultButton(locate);
	box.exec();
	if (box.clickedButton() == locate)
		showMissingFiles();
}

void MainWindow::warnLegacyProject()
{
	auto version = Project::get()->program_version();
	auto from = version.empty() ? tr("an older version of Phonometrica")
	                            : tr("Phonometrica %1").arg(QString::fromUtf8(version.data(), (int) version.size()));

	if (std::getenv("PHON_GUI_SMOKE"))
	{
		std::fprintf(stderr, "[project] saved by %s\n", from.toUtf8().constData());
		return;
	}

	QMessageBox box(this);
	box.setIcon(QMessageBox::Warning);
	box.setWindowTitle(tr("Project from an older version"));
	box.setTextFormat(Qt::RichText);
	box.setText(tr("This project was saved by %1. The project format has changed in version 0.9, so it may not be "
	               "complete.").arg(from.toHtmlEscaped()));
	box.setInformativeText(tr("<p>The files were loaded, but their properties and descriptions were stored in a "
	                          "separate database, which is no longer read. Please check the project. When you save it, "
	                          "it will be converted to the new format, which older versions cannot open.</p>"
	                          "<p>If you need help porting this project, please contact Julien Eychenne at "
	                          "<a href=\"mailto:julien.eychenne@usherbrooke.ca\">julien.eychenne@usherbrooke.ca</a>.</p>"));
	box.setTextInteractionFlags(Qt::TextBrowserInteraction);
	box.exec();
}

void MainWindow::showMissingFiles(MissingFile *selected)
{
	if (Project::get()->missing_files().empty())
	{
		statusBar()->showMessage(tr("No file is missing"), 3000);
		return;
	}
	MissingFilesDialog dialog(this, selected);
	dialog.exec();
	if (dialog.foundCount() > 0)
	{
		m_file_manager->refresh();
		updateWindowTitle();
		statusBar()->showMessage(tr("Found %n file(s): save the project to keep their new location", nullptr,
		                            int(dialog.foundCount())), 6000);
	}
}

void MainWindow::onImportElan()
{
	auto paths = QFileDialog::getOpenFileNames(this, tr("Import ELAN files"), lastDirectory(),
		tr("ELAN annotation (*.eaf)"));
	if (paths.isEmpty())
		return;
	setLastDirectory(paths.first());
	importElanFiles(paths);
}

void MainWindow::onExportElan()
{
	// The annotation of the current view; otherwise, the one selected in the project.
	Annotation *annot = nullptr;
	if (auto *view = qobject_cast<AnnotationView *>(currentView()))
		annot = view->annotation().get();
	if (!annot)
	{
		QMessageBox::information(this, tr("Export to ELAN"),
			tr("Open the annotation to export, or right-click it in the project and choose \"Export to ELAN...\"."));
		return;
	}
	FileManager::exportToElan(this, annot);
}

// The ELAN files of a folder that was added to the project, with the folder of the project that each one belongs to:
// Project::add_folder() made one folder of the project for each subfolder, with the same name.
static void collect_elan_files(const QString &path, Directory *dir, QStringList &paths, QList<Directory *> &dirs)
{
	QDir folder(path);

	for (const auto &info : folder.entryInfoList(QDir::Files, QDir::Name))
	{
		if (info.suffix().compare(QLatin1String("eaf"), Qt::CaseInsensitive) != 0)
			continue;
		// Already converted: the annotation was added with the folder, and may have been edited since.
		if (QFileInfo::exists(folder.filePath(info.completeBaseName() + QStringLiteral(PHON_EXT_ANNOTATION))))
			continue;
		paths << info.absoluteFilePath();
		dirs << dir;
	}

	for (const auto &info : folder.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
	{
		// The last folder of that name is the one that was just added.
		Directory *subdir = dir;
		auto name = String(info.fileName().toUtf8().constData());
		for (intptr_t i = dir->size() - 1; i >= 0; i--)
		{
			auto *child = dynamic_cast<Directory *>(dir->get(i).get());
			if (child && child->label() == name)
			{
				subdir = child;
				break;
			}
		}
		collect_elan_files(info.absoluteFilePath(), subdir, paths, dirs);
	}
}

void MainWindow::importDirectory(const QString &path)
{
	auto *project = Project::get();
	project->import_directory(String(path.toUtf8().constData()));
	m_file_manager->refresh();
	updateWindowTitle();

	QStringList elan_files;
	QList<Directory *> dirs;
	collect_elan_files(path, project->corpus().get(), elan_files, dirs);
	if (!elan_files.isEmpty())
		convertElanFiles(elan_files, dirs);
}

void MainWindow::importElanFiles(const QStringList &paths, Directory *dir)
{
	convertElanFiles(paths, QList<Directory *>(paths.size(), dir));
}

void MainWindow::convertElanFiles(const QStringList &paths, const QList<Directory *> &dirs)
{
	auto *project = Project::get();
	int imported = 0;
	intptr_t placed = 0, skipped = 0;
	QStringList failed, shifted;
	Document *last = nullptr;
	bool replace_all = false;

	for (qsizetype file_index = 0; file_index < paths.size(); file_index++)
	{
		const auto &eaf = paths[file_index];
		Directory *dir = dirs.value(file_index, nullptr);
		QFileInfo info(eaf);
		try
		{
			auto native_eaf = String(info.absoluteFilePath().toUtf8().constData());
			auto elan = read_eaf(native_eaf);

			// Next to the .eaf file, with the same name.
			QString target = QDir(info.absolutePath()).filePath(info.completeBaseName() + QStringLiteral(PHON_EXT_ANNOTATION));
			if (QFileInfo::exists(target) && !replace_all)
			{
				QMessageBox box(this);
				box.setIcon(QMessageBox::Question);
				box.setWindowTitle(tr("Import ELAN files"));
				box.setText(tr("\"%1\" already exists.").arg(QFileInfo(target).fileName()));
				box.setInformativeText(tr("Replace it with the annotation imported from \"%1\", or keep both (the new "
				                          "annotation gets a numbered name)?").arg(info.fileName()));
				auto *replace = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
				auto *replace_all_button = paths.size() > 1 ? box.addButton(tr("Replace all"), QMessageBox::DestructiveRole) : nullptr;
				auto *keep = box.addButton(tr("Keep both"), QMessageBox::AcceptRole);
				box.addButton(tr("Skip"), QMessageBox::RejectRole);
				box.setDefaultButton(keep);
				box.exec();
				if (box.clickedButton() == keep)
				{
					for (int n = 2; QFileInfo::exists(target); n++)
						target = QDir(info.absolutePath()).filePath(QStringLiteral("%1 (%2)%3")
						             .arg(info.completeBaseName()).arg(n).arg(QStringLiteral(PHON_EXT_ANNOTATION)));
				}
				else if (box.clickedButton() == replace_all_button)
				{
					replace_all = true;
				}
				else if (box.clickedButton() != replace)
				{
					continue;
				}
			}
			auto native_target = String(QFileInfo(target).absoluteFilePath().toUtf8().constData());

			// A replaced annotation: its tab is closed (left alone if it has unsaved changes).
			Handle<Document> existing;
			try { existing = project->get(native_target); } catch (std::exception &) { }
			if (existing)
			{
				for (int i = 0; i < m_viewer->count(); i++)
				{
					auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
					if (!panel)
						continue;
					bool shows = false;
					for (auto *v : panel->views())
						shows |= v->path() == native_target;
					if (!shows)
						continue;
					if (panel->isModified())
						throw std::runtime_error("the annotation it would replace has unsaved changes");
					destroyTab(i);
					break;
				}
			}

			// The sound, added to the project if needed. The layers reach the end of the sound.
			Handle<Sound> sound;
			if (!elan.media.empty())
			{
				Handle<Document> doc;
				try { doc = project->get(elan.media); } catch (std::exception &) { }
				if (!doc)
				{
					try
					{
						project->import_file(elan.media);
						doc = project->get(elan.media);
					}
					catch (std::exception &) { }
				}
				if (doc && doc->is<Sound>())
				{
					sound = handle_cast<Sound>(doc);
					double duration = sound->duration();
					for (auto &layer : elan.layers)
					{
						if (layer.has_instants)
							continue;
						if (layer.events.empty())
							layer.events.append(Event { 0.0, duration, String() });
						else if (layer.events.last().end < duration)
							layer.events.append(Event { layer.events.last().end, duration, String() });
					}
				}
			}

			auto annot = Handle<Annotation>::make();
			for (auto &layer : elan.layers)
				annot->append_layer(std::move(layer));
			if (sound)
				annot->set_sound(sound, false);
			annot->write_as_native(native_target);

			// Add it to the project, or reload the one it replaces.
			if (existing)
			{
				existing->reload();
			}
			else if (dir)
			{
				String path = native_target;
				project->add_file(std::move(path), Handle<Directory>(dir), FileType::CorpusFile, true);
			}
			else
			{
				project->import_file(native_target);
			}
			Handle<Document> doc;
			try { doc = project->get(native_target); } catch (std::exception &) { }
			if (auto *added = doc ? dynamic_cast<Annotation *>(doc.get()) : nullptr)
			{
				if (sound && !added->has_sound())
					added->set_sound(sound, false);
				last = added;
			}

			imported++;
			placed += elan.placed;
			if (elan.offset != 0)
				shifted << tr("%1: %2 s").arg(info.fileName()).arg(elan.offset);
			skipped += elan.skipped;
		}
		catch (std::exception &e)
		{
			failed << QStringLiteral("%1: %2").arg(info.fileName(), QString::fromUtf8(e.what()));
		}
	}

	project->modify();
	m_file_manager->refresh();
	updateWindowTitle();

	// One file: open it.
	if (imported == 1 && paths.size() == 1 && last)
		onDocumentRequested(last);

	QStringList notes;
	if (placed > 0)
		notes << tr("%n annotation(s) had no time of their own (subdivisions or symbolic annotations): they were "
		            "placed as ELAN shows them, within their parent annotation.", nullptr, int(placed));
	if (skipped > 0)
		notes << tr("%n annotation(s) could not be placed in time and were left out.", nullptr, int(skipped));
	if (!shifted.isEmpty())
		notes << tr("The sound was synchronized with an offset in ELAN. The labels of these files were shifted to match "
		            "it:\n%1").arg(shifted.join(QLatin1Char('\n')));
	if (!failed.isEmpty())
		notes << tr("These files could not be imported:\n%1").arg(failed.join(QLatin1Char('\n')));

	statusBar()->showMessage(tr("Imported %n ELAN file(s)", nullptr, imported), 5000);
	if (!notes.isEmpty())
	{
		if (std::getenv("PHON_GUI_SMOKE"))
			std::fprintf(stderr, "[elan] %s\n", notes.join(QLatin1Char(' ')).toUtf8().constData());
		else
			QMessageBox::information(this, tr("Import ELAN files"), notes.join(QStringLiteral("\n\n")));
	}
}

void MainWindow::onImportMetadata()
{
	m_info_panel->onImportMetadata();
}

void MainWindow::onExportMetadata()
{
	m_info_panel->onExportMetadata();
}

void MainWindow::onExportAnnotations()
{
	try
	{
		run_script(m_runtime, transphon);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Export error"), QString::fromUtf8(e.what()));
	}
}

void MainWindow::onEditPreferences()
{
	PreferencesDialog dlg(this);
	if (dlg.exec() != QDialog::Accepted)
		return;

	updateWhisperLog();

	if (dlg.praatPathChanged())
		setupPraat();
}

void MainWindow::onCloseCurrentView()
{
	int idx = m_viewer->currentIndex();
	if (idx < 0)
		return;

	// If the current tab is split, Ctrl+W closes the rightmost non-primary
	// pane first (unwinding the split) and only closes the whole tab on a
	// subsequent press. In concordance split view, that secondary pane is
	// the annotation; the concordance itself anchors the tab and stays put.
	auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(idx));
	if (panel && panel->isSplit())
	{
		panel->closeSecondaryView();
		return;
	}

	closeTab(idx);
}

void MainWindow::onCloseAllViews()
{
	// ── Collect all unsaved tabs ──
	struct TabInfo { QWidget *widget; QString label; bool preCheck; };
	QList<TabInfo> unsaved;

	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel || !panel->isModified()) continue;

		bool pre = true;
		unsaved.append({m_viewer->widget(i), panel->label(), pre});
	}

	// ── Batch dialog for 2+ unsaved tabs ──
	QSet<QWidget *> handled;
	if (unsaved.size() >= 2)
	{
		QStringList labels;
		QList<bool> preChecked;
		for (auto &t : unsaved) {
			labels << t.label;
			preChecked << t.preCheck;
		}

		BatchSaveDialog dlg(labels, preChecked, this);
		if (dlg.exec() == QDialog::Rejected) return;

		auto checked = dlg.checkedItems();
		for (int k = 0; k < unsaved.size(); k++)
		{
			auto *panel = qobject_cast<ViewPanel *>(unsaved[k].widget);
			if (!panel) continue;

			if (dlg.action() == BatchSaveDialog::SaveSelected && checked[k]) {
				// A tab that could not be saved (cancelled, or the error was reported) stays open.
				if (!panel->saveAll())
					continue;
			}
			else {
				for (auto *v : panel->views())
					v->discardChanges();
			}
			handled.insert(unsaved[k].widget);
		}
	}

	// ── Close from last to first ──
	// Tabs handled above are closed without prompting.
	while (m_viewer->count() > 0)
	{
		int idx = m_viewer->count() - 1;
		auto *w = m_viewer->widget(idx);
		if (handled.contains(w))
		{
			destroyTab(idx);
			updateWindowTitle();
			m_file_manager->refresh();
		}
		else
		{
			if (!closeTab(idx))
				break;
		}
	}
}

bool MainWindow::closeTab(int index)
{
	auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(index));

	if (panel && panel->isModified())
	{
		// Bring the tab into view so the user knows which one we're asking about.
		m_viewer->setCurrentIndex(index);

		auto answer = QMessageBox::question(this, tr("Unsaved changes"),
			tr("The tab \"%1\" has unsaved changes. Save before closing?").arg(panel->label()),
			QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

		if (answer == QMessageBox::Cancel)
			return false;
		if (answer == QMessageBox::Save)
		{
			// Cancelled, or the save failed (the view reported it): keep the tab open.
			if (!panel->saveAll())
				return false;
		}
		else
		{
			for (auto *v : panel->views())
				v->discardChanges();
		}
	}

	destroyTab(index);
	updateWindowTitle();
	m_file_manager->refresh();
	return true;
}

void MainWindow::destroyTab(int index)
{
	// QTabWidget::removeTab() only takes the page out of the tab widget: left at that, a closed view would stay
	// alive, hidden, until the application exits, along with everything it holds (cached images, analyses, its
	// handles on the documents it shows).
	QWidget *page = m_viewer->widget(index);
	m_viewer->removeTab(index);

	// Deleted once control is back in the event loop rather than on the spot: the request to close a tab may come
	// from the view itself (a script closing its own tab, for instance), which must not be destroyed under its feet.
	if (page)
		page->deleteLater();
}

bool MainWindow::clearForProjectSwitch()
{
	// The result of a transcription would end up in the other project.
	if (!confirmStopTranscription(tr("Close project")))
		return false;

	// Handle all unsaved tabs in one batch dialog (or single prompt).
	if (!promptSaveUnsavedTabs())
		return false; // user cancelled

	stopTranscription();

	// Close all tabs from last to first (changes already saved/discarded above).
	for (int i = m_viewer->count() - 1; i >= 0; i--)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue; // keep non-ViewPanel tabs (Welcome)

		destroyTab(i);
	}

	// Clear project-specific state. What the console and the output panel show belongs to the project that is being
	// left; with no project open (the empty one that exists at startup), it is kept, so that what startup scripts
	// printed survives opening a project.
	auto *project = Project::get();
	if (project->has_path() || !project->empty())
	{
		m_console->reset();
		m_output->clear();
	}
	setLastQuery({});
	m_info_panel->onSelectionChanged({});
	updateWindowTitle();
	m_file_manager->refresh();

	return true;
}

// ---------------------------------------------------------------------------
//  External file opening: drag-drop, macOS QFileOpenEvent, cold-start argv.
// ---------------------------------------------------------------------------

void MainWindow::openPaths(const QStringList &paths)
{
	if (paths.isEmpty())
		return;

	// Partition into a single project file (if any) and the rest. We only act
	// on at most one project per call: if the drop contains multiple .phon-project
	// files, we open the first and treat the others as plain files (which will
	// fail import — but that's a clearer signal than silently picking one).
	QString project_path;
	QStringList elan_paths;  // ELAN files are converted (importElanFiles)
	QStringList other_paths;
	other_paths.reserve(paths.size());

	for (const auto &p : paths)
	{
		QFileInfo info(p);
		// Detect project files by extension. PHON_EXT_PROJECT includes the leading dot.
		if (p.endsWith(QLatin1String(".eaf"), Qt::CaseInsensitive))
		{
			elan_paths.append(info.absoluteFilePath());
		}
		else if (p.endsWith(QLatin1String(PHON_EXT_PROJECT), Qt::CaseInsensitive))
		{
			if (project_path.isEmpty())
				project_path = info.absoluteFilePath();
			else
				other_paths.append(p); // multiple projects: keep only the first
		}
		else
		{
			other_paths.append(p);
		}
	}

	// 1. Project switch first, if a project was dropped. clearForProjectSwitch()
	//    handles the "save unsaved tabs?" prompt and bails on cancel.
	if (!project_path.isEmpty())
	{
		if (!clearForProjectSwitch())
			return;

		try
		{
			auto native = String(project_path.toUtf8().constData());
			Project::get()->open(native);
			m_file_manager->refresh();
			updateRecentProjects(native);
			updateWindowTitle();
			statusBar()->showMessage(tr("Opened project: %1").arg(project_path), 3000);
		}
		catch (std::exception &e)
		{
			QMessageBox::warning(this, tr("Error"),
				tr("Could not open project: %1").arg(e.what()));
			return;
		}
	}

	if (!elan_paths.isEmpty())
		importElanFiles(elan_paths);

	// 2. Import any non-project paths into the current project. This includes
	//    the case where no project was dropped — files just go into whatever
	//    project is currently open (which may be the empty default project
	//    that exists at startup).
	if (other_paths.isEmpty())
		return;

	auto *project = Project::get();
	int added = 0;
	int failed = 0;

	for (const auto &p : other_paths)
	{
		try
		{
			auto native = String(QFileInfo(p).absoluteFilePath().toUtf8().constData());

			if (filesystem::is_directory(native))
				importDirectory(QFileInfo(p).absoluteFilePath());
			else
			{
				auto path = project->import_file(native);
				if (other_paths.size() == 1) FileManager::chooseSheet(this, path);
			}

			added++;
		}
		catch (std::exception &e)
		{
			failed++;
			QMessageBox::warning(this, tr("Import error"),
				tr("Could not import \"%1\": %2").arg(p, e.what()));
		}
	}

	m_file_manager->refresh();
	updateWindowTitle();
	if (added > 0)
		statusBar()->showMessage(tr("Added %1 file(s)").arg(added), 3000);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
	const auto *mime = event->mimeData();
	if (!mime || !mime->hasUrls())
		return; // default: ignore — Qt will not deliver dropEvent.

	// Accept if at least one URL is a local file. We don't probe the file system
	// here (drag-enter must be cheap); per-path validation happens in openPaths().
	for (const auto &url : mime->urls())
	{
		if (url.isLocalFile())
		{
			event->acceptProposedAction();
			return;
		}
	}
}

void MainWindow::dropEvent(QDropEvent *event)
{
	const auto *mime = event->mimeData();
	if (!mime || !mime->hasUrls())
		return;

	QStringList paths;
	paths.reserve(mime->urls().size());
	for (const auto &url : mime->urls())
	{
		if (url.isLocalFile())
			paths.append(url.toLocalFile());
	}

	if (paths.isEmpty())
		return;

	event->acceptProposedAction();

	// Defer the actual work: dropEvent runs inside the OS drag-drop loop, and
	// modal dialogs (the "save unsaved tabs?" prompt from clearForProjectSwitch,
	// or per-file error boxes) opened from inside that loop misbehave on macOS.
	// Posting through the event loop is also more consistent with how
	// QFileOpenEvent and the argv path arrive.
	QTimer::singleShot(0, this, [this, paths]() { openPaths(paths); });
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
	// Working in the viewer again (a click, or the keyboard focus coming back) after picking a file in the project tree:
	// the Properties card shows the current view's file again, as the inspector does.
	if (m_card_shows_tree_pick && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn))
	{
		auto *widget = qobject_cast<QWidget *>(watched);
		if (widget && m_viewer && m_viewer->isAncestorOf(widget))
			showViewProperties();
	}

	if (event->type() == QEvent::FileOpen)
	{
		// macOS-only in practice. Fired on Dock-icon drop, "Open With ->
		// Phonometrica", or double-click on a file with a registered association
		// (CFBundleDocumentTypes in Info.plist). Delivered to qApp, hence the
		// app-level filter. There is one event per file: queuePaths() groups them,
		// so that files dropped together are opened together. It also defers the
		// work, for the same reason as dropEvent.
		auto *fe = static_cast<QFileOpenEvent *>(event);
		QString path = fe->file();
		if (!path.isEmpty())
		{
			queuePaths({path});
			return true;
		}
	}
	return QMainWindow::eventFilter(watched, event);
}

// Defined here, where TranscriptionWorker is complete: a transcription that is still running is cancelled, and waited for.
MainWindow::~MainWindow()
{
	// The plugins are unloaded with the window, which no longer needs to be told.
	for (auto *command : CommandRegistry::pluginCommands())
		CommandRegistry::removePluginCommand(QString(command->id));
}

void MainWindow::queuePaths(const QStringList &paths)
{
	if (paths.isEmpty())
		return;

	m_paths_queued = true;
	const bool scheduled = !m_pending_paths.isEmpty();
	m_pending_paths.append(paths);
	if (scheduled)
		return;

	// Wait for the next turn of the event loop: at startup, the window is then
	// initialized and the plugins are loaded.
	QTimer::singleShot(0, this, [this]() {
		auto pending = std::move(m_pending_paths);
		m_pending_paths.clear();
		openPaths(pending);
	});
}

void MainWindow::onMaximizeViewer()
{
	// If any panel is open (including one opened by hand while the viewer was maximized), hide them all and remember
	// which ones were open. Otherwise, show the remembered panels again, or all of them if the panels were hidden by
	// hand rather than by maximizing.
	const QList<QDockWidget *> docks{m_project_dock, m_console_dock, m_info_dock};
	QList<QDockWidget *> visible;
	for (auto *dock : docks)
	{
		if (!dock->isHidden())
			visible.append(dock);
	}

	if (!visible.isEmpty())
	{
		m_docks_before_maximize = visible;
		for (auto *dock : visible)
			dock->hide();
	}
	else
	{
		const auto to_show = m_docks_before_maximize.isEmpty() ? docks : m_docks_before_maximize;
		m_docks_before_maximize.clear();
		for (auto *dock : to_show)
			dock->show();
	}
	updateMaximizeAction();
}

void MainWindow::updateMaximizeAction()
{
	if (!m_maximize_action)
		return;
	// visibilityChanged is also emitted when a tabbed dock is merely covered: use the real state.
	m_maximize_action->setChecked(m_project_dock->isHidden() && m_console_dock->isHidden() && m_info_dock->isHidden());
}

void MainWindow::onRestoreDefaultLayout()
{
	// Show all docks and restore to the layout captured at construction.
	m_docks_before_maximize.clear();
	m_project_dock->show();
	m_console_dock->show();
	m_info_dock->show();
	QMainWindow::restoreState(m_default_state);
	updateMaximizeAction();
}

void MainWindow::onQuit()
{
	close(); // This triggers closeEvent().
}

// ─────────────────────────────────────────────────
//  Crash recovery
// ─────────────────────────────────────────────────

void MainWindow::offerRecovery()
{
	if (!m_recovery)
		return;
	auto sessions = m_recovery->takeCrashedSessions();
	if (sessions.isEmpty())
		return;

	int count = 0;
	QString list;
	QLocale locale;
	for (const auto &session : sessions)
	{
		for (const auto &file : session.files)
		{
			// The folder, home shortened to ~ and long paths cut in the middle; the time of the copy, with its date
			// unless it is today.
			QString where = tr("never saved");
			if (!file.path.isEmpty())
			{
				where = QFileInfo(file.path).absolutePath();
				QString home = QDir::homePath();
				if (where.startsWith(home))
					where = QStringLiteral("~") + where.mid(home.size());
				where = fontMetrics().elidedText(QDir::toNativeSeparators(where), Qt::ElideMiddle, 300);
			}
			QDateTime saved = file.saved.toLocalTime();
			QString when = saved.date() == QDate::currentDate() ? locale.toString(saved.time(), QLocale::ShortFormat)
			                                                    : locale.toString(saved, QLocale::ShortFormat);
			list += QStringLiteral("<li><b>%1</b> <span style=\"color:%2\">— %3 · %4</span></li>")
			            .arg(file.label.toHtmlEscaped(), Theme::color(ThemeRole::Text3).name(), where.toHtmlEscaped(),
			                 when.toHtmlEscaped());
			count++;
		}
	}

	// Headless smoke tests cannot answer a dialog: PHON_GUI_RECOVER=restore restores without asking, anything else
	// leaves the copies for the next start.
	bool restore = false, discard = false;
	if (std::getenv("PHON_GUI_SMOKE"))
	{
		const char *answer = std::getenv("PHON_GUI_RECOVER");
		restore = answer && std::string_view(answer) == "restore";
		std::fprintf(stderr, "[recovery] %d file(s) from a crashed session%s\n", count, restore ? ", restoring" : "");
	}
	else
	{
		QMessageBox box(this);
		box.setIcon(QMessageBox::Warning);
		box.setWindowTitle(tr("Recover unsaved changes"));
		box.setTextFormat(Qt::RichText);
		box.setText(tr("Phonometrica did not close properly. Unsaved changes to these files were kept:")
		            + QStringLiteral("<ul>") + list + QStringLiteral("</ul>"));
		box.setInformativeText(tr("Restore them to review and save them. Restored files are not saved until you "
		                          "save them; the files on disk are left as they are."));
		auto *restore_button = box.addButton(tr("Restore"), QMessageBox::AcceptRole);
		auto *discard_button = box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
		box.addButton(tr("Not now"), QMessageBox::RejectRole);
		box.setDefaultButton(restore_button);
		// QMessageBox sizes itself to its text: a spacer gives the list room, so that paths do not wrap.
		if (auto *grid = qobject_cast<QGridLayout *>(box.layout()))
			grid->addItem(new QSpacerItem(520, 0, QSizePolicy::Minimum, QSizePolicy::Fixed), grid->rowCount(), 0, 1,
			              grid->columnCount());
		box.exec();
		restore = box.clickedButton() == restore_button;
		discard = box.clickedButton() == discard_button;

		if (discard && QMessageBox::question(this, tr("Discard unsaved changes"),
		        tr("The kept changes will be deleted. This cannot be undone. Discard them?"),
		        QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Discard)
		{
			discard = false;
		}
	}

	int restored = 0;
	QStringList failed;
	for (const auto &session : sessions)
	{
		if (restore)
		{
			int n = restoreSession(session, failed);
			restored += n;
			// Keep the copies if nothing could be restored (the project could not be opened...).
			m_recovery->release(session, n > 0);
		}
		else
		{
			m_recovery->release(session, discard);
		}
	}

	if (restore)
	{
		if (!failed.isEmpty())
		{
			QMessageBox::warning(this, tr("Recover unsaved changes"),
				tr("These files could not be restored:\n%1").arg(failed.join(QLatin1Char('\n'))));
		}
		statusBar()->showMessage(tr("Restored %n file(s): review and save them", nullptr, restored), 8000);
		// Copies of the restored (unsaved) documents for this session.
		m_recovery->scheduleUpdate();
	}
}

Document *MainWindow::recoveryDocument(const QString &path)
{
	auto native = String(QFileInfo(path).absoluteFilePath().toUtf8().constData());
	auto *project = Project::get();
	Handle<Document> doc;
	try { doc = project->get(native); } catch (std::exception &) { }
	if (!doc && filesystem::is_file(native))
	{
		try
		{
			project->import_file(native);
			m_file_manager->refresh();
			doc = project->get(native);
		}
		catch (std::exception &) { }
	}
	return doc ? doc.get() : nullptr;
}

int MainWindow::restoreSession(const RecoveredSession &session, QStringList &failed)
{
	auto *project = Project::get();

	// The project that was open, if another one is open now.
	if (!session.project.isEmpty())
	{
		QString current = project->has_path() ? QString::fromUtf8(project->path().data(), (int) project->path().size())
		                                      : QString();
		if (QFileInfo(session.project) != QFileInfo(current) && QFileInfo::exists(session.project))
		{
			if (!clearForProjectSwitch())
				return 0;
			try
			{
				auto native = String(session.project.toUtf8().constData());
				project->open(native);
				m_file_manager->refresh();
				updateRecentProjects(native);
				updateWindowTitle();
			}
			catch (std::exception &e)
			{
				QMessageBox::warning(this, tr("Error"), tr("Could not open project: %1").arg(e.what()));
				return 0;
			}
		}
	}

	// The tab of a document's path, if one is open.
	auto findTab = [this](const QString &path) -> std::pair<int, View *> {
		auto native = String(QFileInfo(path).absoluteFilePath().toUtf8().constData());
		for (int i = 0; i < m_viewer->count(); i++)
		{
			if (auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i)))
			{
				for (auto *v : panel->views())
				{
					if (!v->path().empty() && v->path() == native)
						return { i, v };
				}
			}
		}
		return { -1, nullptr };
	};

	// Restore a document of the project that has a file: close a tab already showing it (a modified one is left
	// alone), restore its content, then open it. Its view is built from the restored content.
	auto restoreInPlace = [&](const RecoveredFile &file, const String &copy) {
		auto *doc = recoveryDocument(file.path);
		if (!doc)
			throw std::runtime_error("the file is not in the project");
		auto [index, view] = findTab(file.path);
		if (view && view->isModified())
			throw std::runtime_error("the file has unsaved changes in an open tab");
		if (index >= 0)
			destroyTab(index);
		doc->restore_content(copy);
		onDocumentRequested(doc);
	};

	// Concordances that were never saved (the results of a query), restored from their copy, unsaved, by copy:
	// analyses of these data are restored with them.
	std::map<QString, Handle<Concordance>> concordances;
	auto restoreUnsavedConcordance = [&](const QString &copy_path) -> Handle<Concordance> {
		auto it = concordances.find(copy_path);
		if (it != concordances.end())
			return it->second;
		auto copy = String(copy_path.toUtf8().constData());
		auto conc = Handle<Concordance>::make(nullptr, copy);
		conc->open();
		conc->set_path(String(), false);
		conc->set_content_modified(true);
		project->add_temp_concordance(conc);
		concordances[copy_path] = conc;
		return conc;
	};

	// Analyses last, once their data are restored.
	QList<RecoveredFile> files;
	for (const auto &file : session.files)
		if (file.kind != QLatin1String("analysis"))
			files << file;
	for (const auto &file : session.files)
		if (file.kind == QLatin1String("analysis"))
			files << file;

	int restored = 0;
	for (const auto &file : files)
	{
		auto copy = String(file.copy.toUtf8().constData());
		try
		{
			if (file.kind == QLatin1String("concordance"))
			{
				if (!file.path.isEmpty())
					restoreInPlace(file, copy);
				else
					openConcordance(restoreUnsavedConcordance(file.copy));
			}
			else if (file.kind == QLatin1String("analysis"))
			{
				if (!file.path.isEmpty())
				{
					restoreInPlace(file, copy);
				}
				else
				{
					// Never saved: a new analysis, of data that are in the project (found from their path, in the
					// copy) or that were never saved either (restored with it).
					Handle<Analysis> analysis;
					if (!file.source.isEmpty())
						analysis = Handle<Analysis>::make(nullptr, Handle<DataTable>(restoreUnsavedConcordance(file.source)));
					else
						analysis = Handle<Analysis>::make(nullptr, String());
					analysis->restore_content(copy);
					openAnalysis(analysis);
				}
			}
			else if (file.kind == QLatin1String("annotation"))
			{
				if (!file.path.isEmpty())
				{
					auto *doc = recoveryDocument(file.path);
					auto *annot = doc ? dynamic_cast<Annotation *>(doc) : nullptr;
					if (!annot)
						throw std::runtime_error("the file is not in the project");

					// The view is built from the annotation's layers: restore them before it is opened, closing a
					// tab already showing the file (a modified one is left alone).
					auto [index, view] = findTab(file.path);
					if (view && view->isModified())
						throw std::runtime_error("the file has unsaved changes in an open tab");
					if (index >= 0)
						destroyTab(index);
					annot->restore_layers(copy);
					onDocumentRequested(doc);
				}
				else
				{
					// Never saved: a new annotation, bound to its sound.
					auto annot = Handle<Annotation>::make();
					if (!file.sound.isEmpty())
					{
						if (auto *doc = recoveryDocument(file.sound))
						{
							if (auto *sound = dynamic_cast<Sound *>(doc))
								annot->set_sound(Handle<Sound>(sound));
						}
					}
					annot->restore_layers(copy);
					if (auto *view = createAnnotationView(annot))
						addViewTab(view);
				}
			}
			else if (file.kind == QLatin1String("script") || file.kind == QLatin1String("note"))
			{
				QFile in(file.copy);
				if (!in.open(QIODevice::ReadOnly))
					throw std::runtime_error("the copy cannot be read");
				QString text = QString::fromUtf8(in.readAll());
				bool script = file.kind == QLatin1String("script");

				if (!file.path.isEmpty() && isPluginFile(file.path))
				{
					openPluginFile(file.path);
				}
				else if (!file.path.isEmpty())
				{
					auto *doc = recoveryDocument(file.path);
					if (!doc)
						throw std::runtime_error("the file is not in the project");
					onDocumentRequested(doc);
				}
				else if (script)
				{
					openScript(Handle<Script>::make(project->scripts().get()));
				}
				else
				{
					openNote(Handle<Note>::make(project->notes().get()));
				}

				auto *view = currentView();
				if (view && view->isModified())
					throw std::runtime_error("the file has unsaved changes in an open tab");
				if (auto *sv = script ? qobject_cast<ScriptView *>(view) : nullptr)
					sv->restoreText(text);
				else if (auto *nv = script ? nullptr : qobject_cast<NoteView *>(view))
					nv->restoreContent(text);
				else
					throw std::runtime_error("the file could not be opened");
			}
			else
			{
				continue;
			}
			restored++;
		}
		catch (std::exception &e)
		{
			failed << QStringLiteral("%1: %2").arg(file.label, QString::fromUtf8(e.what()));
		}
	}

	updateWindowTitle();
	m_file_manager->refresh();
	return restored;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
	if (!confirmStopTranscription(tr("Quit")))
	{
		event->ignore();
		return;
	}

	bool autosave = Settings::get_boolean("autosave");

	// ── Save open view paths for "Restore views" ──
	if (Settings::get_boolean("restore_views"))
	{
		List views;
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (!panel) continue;
			for (auto *v : panel->views())
			{
				auto p = v->path();
				if (!p.empty())
					views.append(Variant::make(p));
			}
		}
		Settings::set_value("selected_view", intptr_t(m_viewer->currentIndex()));
		Settings::set_value("recent_views", Variant::make(views));
	}

	// When an automatic save fails, the user decides whether to quit anyway (and lose those changes) or to stay.
	auto quitAfterFailedSave = [this](const QString &what) {
		auto answer = QMessageBox::warning(this, tr("Quit"),
			what + QStringLiteral("\n\n") + tr("Quit anyway? The unsaved changes will be lost."),
			QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
		return answer == QMessageBox::Discard;
	};

	// ── Handle unsaved tabs ──
	if (autosave)
	{
		// Save all modified tabs without asking. A view reports its own save errors.
		bool saved = true;
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (panel && panel->isModified() && !panel->saveAll())
				saved = false;
		}
		if (!saved && !quitAfterFailedSave(tr("Some files could not be saved.")))
		{
			event->ignore();
			return;
		}
	}
	else
	{
		if (!promptSaveUnsavedTabs())
		{
			event->ignore();
			return;
		}
	}

	// ── Handle unsaved project ──
	auto *project = Project::get();
	if (project && project->modified())
	{
		if (autosave)
		{
			if (project->has_path())
			{
				try
				{
					project->save();
				}
				catch (std::exception &e)
				{
					updateWindowTitle();
					if (!quitAfterFailedSave(tr("Could not save the project:\n%1").arg(QString::fromUtf8(e.what()))))
					{
						event->ignore();
						return;
					}
				}
			}
			else
			{
				// Can't silently save a project that has never been saved — need Save As.
				if (!promptSaveProject())
				{
					event->ignore();
					return;
				}
			}
		}
		else
		{
			if (!promptSaveProject())
			{
				event->ignore();
				return;
			}
		}
	}

	stopTranscription();
	saveWindowState();
	event->accept();

	// A normal exit: the recovery copies are no longer needed.
	if (m_recovery)
		m_recovery->finish();
}

bool MainWindow::promptSaveUnsavedTabs()
{
	// ── Collect all unsaved tabs ──
	struct TabInfo { int index; QString label; bool preCheck; };
	QList<TabInfo> unsaved;

	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel || !panel->isModified())
			continue;

		// Pre-check all items by default.
		bool pre = true;
		unsaved.append({i, panel->label(), pre});
	}

	if (unsaved.isEmpty())
		return true;

	// ── Batch dialog for 2+ unsaved tabs ──
	if (unsaved.size() >= 2)
	{
		QStringList labels;
		QList<bool> preChecked;
		for (auto &t : unsaved) {
			labels << t.label;
			preChecked << t.preCheck;
		}

		BatchSaveDialog dlg(labels, preChecked, this);
		if (dlg.exec() == QDialog::Rejected) return false;

		auto checked = dlg.checkedItems();
		for (int k = 0; k < unsaved.size(); k++)
		{
			int idx = unsaved[k].index;
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(idx));
			if (!panel) continue;

			if (dlg.action() == BatchSaveDialog::SaveSelected && checked[k]) {
				if (!panel->saveAll())
					return false; // Save was cancelled (e.g. user dismissed the file dialog).
			}
			else {
				for (auto *v : panel->views())
					v->discardChanges();
			}
		}
		return true;
	}

	// ── Single unsaved tab: prompt individually ──
	int i = unsaved.first().index;
	auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
	if (!panel)
		return true;

	m_viewer->setCurrentIndex(i);

	auto answer = QMessageBox::question(this, tr("Unsaved changes"),
		tr("The tab \"%1\" has unsaved changes. Save before closing?").arg(panel->label()),
		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

	if (answer == QMessageBox::Cancel)
		return false;

	if (answer == QMessageBox::Save)
	{
		if (!panel->saveAll())
			return false;
	}
	else
	{
		for (auto *v : panel->views())
			v->discardChanges();
	}

	return true;
}

bool MainWindow::promptSaveProject()
{
	auto *project = Project::get();
	if (!project || !project->modified())
		return true;

	auto answer = QMessageBox::question(this, tr("Quit"),
		tr("The project has unsaved changes. Save before quitting?"),
		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

	if (answer == QMessageBox::Cancel)
		return false;

	if (answer == QMessageBox::Save)
	{
		if (!project->has_path())
		{
			onSaveProjectAs();
			// The user cancelled the "save as" dialog, or the save failed (onSaveProjectAs reported it).
			if (!project->has_path() || project->modified())
				return false;
		}
		else
		{
			try
			{
				project->save();
			}
			catch (std::exception &e)
			{
				QMessageBox::critical(this, tr("Quit"),
					tr("Could not save the project:\n%1").arg(QString::fromUtf8(e.what())));
				updateWindowTitle();
				return false;
			}
		}
	}

	return true;
}

void MainWindow::onUndo()
{
	if (auto *view = currentView())
		view->undo();
}

void MainWindow::onRedo()
{
	if (auto *view = currentView())
		view->redo();
}

void MainWindow::onActiveTabChanged(int /*index*/)
{
	updateUndoRedoState();
	updateFindReplaceState();
	refreshTabIcons();
	updateStatusDetails();
	if (m_inspector)
		m_inspector->setView(currentView());
	if (m_problems_panel)
	{
		auto *script = qobject_cast<ScriptView *>(currentView());
		m_problems_panel->setEditor(script ? script->editor() : nullptr);
		m_variables_panel->setScript(script);
		if (script)
			m_search_panel->setScript(script->runKey());
	}

	// The user has come to the annotation by themselves: no need to point to it any longer, unless there is a warning.
	if (m_transcription_view && m_transcription_message.isEmpty() && currentPanel()
		&& currentPanel()->views().contains(m_transcription_view.data()))
		m_transcription_status->dismiss();

	showCurrentDocumentInfo();
	showViewProperties();
	// Hover values and the like belong to the previous view.
	statusBar()->clearMessage();
}

void MainWindow::refreshPropertiesCard()
{
	if (m_file_manager)
		m_file_manager->propertiesCard()->refresh();
}

void MainWindow::refreshViewMetadata()
{
	for (int i = 0; i < m_viewer->count(); i++)
	{
		if (auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i)))
		{
			for (auto *view : panel->views())
				view->refreshMetadata();
		}
	}
}

void MainWindow::onMetadataChanged()
{
	refreshPropertiesCard();
	refreshViewMetadata();
}

void MainWindow::showViewProperties()
{
	auto *card = m_file_manager ? m_file_manager->propertiesCard() : nullptr;
	if (!card)
		return;
	m_card_shows_tree_pick = false;

	// The file of the current view; none for the start page or a document that is not in the project yet.
	Handle<Document> doc;
	if (auto *view = currentView())
	{
		auto path = view->path();
		if (!path.empty())
		{
			try { doc = Project::get()->get(path); }
			catch (std::exception &) { }
		}
	}
	card->setDocument(doc);
}

void MainWindow::showCurrentDocumentInfo()
{
	// The File tab of the inspector shows the document of the current tab.
	auto *view = currentView();
	if (!view)
		return;
	auto path = view->path();
	if (path.empty())
		return;
	try
	{
		if (auto doc = Project::get()->get(path))
			m_info_panel->onSelectionChanged({doc.get()});
	}
	catch (std::exception &)
	{
		// Not a project file (e.g. a new, unsaved document): leave the panel as it is.
	}
}

void MainWindow::adoptScriptLayers()
{
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;
		for (auto *v : panel->views())
		{
			if (auto *av = qobject_cast<AnnotationView *>(v))
			{
				auto count = av->adoptNewLayers();
				if (count > 0 && std::getenv("PHON_GUI_SMOKE"))
					std::fprintf(stderr, "[script] %ld layer(s) added to the view of %s\n", long(count),
					             av->annotation()->path().data());
			}
		}
	}
}

void MainWindow::refreshTabIcons()
{
	auto iconPath = [](QWidget *page) -> QString {
		auto *panel = qobject_cast<ViewPanel *>(page);
		if (!panel)
			return qobject_cast<StartView *>(page) ? QString() : QStringLiteral(":/icons/file-text.svg");
		auto views = panel->views();
		QObject *view = views.empty() ? nullptr : views.front();
		// An annotation view (a waveform over a tier) is told apart from a plain sound view.
		if (qobject_cast<AnnotationView *>(view))
			return QStringLiteral(":/icons/annotation.svg");
		if (qobject_cast<SoundView *>(view))
			return QStringLiteral(":/icons/waveform.svg");
		if (qobject_cast<ScriptView *>(view))
			return QStringLiteral(":/icons/file-terminal.svg");
		if (qobject_cast<DatasetView *>(view))
			return QStringLiteral(":/icons/sheet.svg");
		if (qobject_cast<ConcordanceView *>(view))
			return QStringLiteral(":/icons/concordance.svg");
		if (qobject_cast<AnalysisView *>(view))
			return QStringLiteral(":/icons/statistics.svg");
		if (qobject_cast<NoteView *>(view))
			return QStringLiteral(":/icons/notebook-pen.svg");
		if (qobject_cast<PageView *>(view))
			return QStringLiteral(":/icons/book-marked.svg");
		return QStringLiteral(":/icons/file-text.svg");
	};

	const int current = m_viewer->currentIndex();
	for (int i = 0; i < m_viewer->count(); i++)
	{
		QString path = iconPath(m_viewer->widget(i));
		if (path.isEmpty())
			m_viewer->setTabIcon(i, QIcon());
		else
			m_viewer->setTabIcon(i, i == current ? Theme::icon(path, ThemeRole::Accent) : Theme::icon(path));
	}
}

void MainWindow::updateStatusDetails()
{
	if (!m_status_details)
		return;

	QString text;
	if (auto *panel = currentPanel())
	{
		for (auto *v : panel->views())
		{
			if (auto *sv = qobject_cast<SoundView *>(v))
			{
				text = sv->soundSummary();
				break;
			}
		}
	}
	m_status_details->setText(text);
}

void MainWindow::updateUndoRedoState()
{
	if (!m_undo_action || !m_redo_action)
		return;
	auto *view = currentView();
	m_undo_action->setEnabled(view && view->canUndo());
	m_redo_action->setEnabled(view && view->canRedo());
}

void MainWindow::updateFindReplaceState()
{
	if (!m_find_action || !m_replace_action)
		return;
	auto *view = currentView();
	bool supported = view && view->supportsFind();
	m_find_action->setEnabled(supported);
	m_replace_action->setEnabled(supported);
}

void MainWindow::updateSaveActions()
{
	// auto *project = Project::get();
	// bool empty = !project || project->empty();
	// Always enable save actions
	// m_save_action->setEnabled(!empty && project->modified());
	// m_save_as_action->setEnabled(!empty);
}


// ---------------------------------------------------------
//  Analysis menu slots
// ---------------------------------------------------------

void MainWindow::onFindInAnnotations()
{
	QueryEditor editor(this);

	if (editor.exec() == QDialog::Accepted)
	{
		setLastQuery(editor.query());
		auto conc = runQueryScript(editor.query(), editor.concordance());

		if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
		{
			openConcordance(conc);
			statusBar()->showMessage(
				tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
		}
		else
		{
			QMessageBox::information(this, tr("Search"), tr("No matches found."));
		}
	}
}

void MainWindow::onMeasureFormants()
{
	FormantQueryEditor editor(this);

	if (editor.exec() == QDialog::Accepted)
	{
		setLastQuery(editor.query());
		auto conc = runQueryScript(editor.query(), editor.concordance());

		if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
		{
			openConcordance(conc);
			statusBar()->showMessage(
				tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
		}
		else
		{
			QMessageBox::information(this, tr("Search"), tr("No matches found."));
		}
	}
}

void MainWindow::onMeasurePitch()
{
	PitchQueryEditor editor(this);

	if (editor.exec() == QDialog::Accepted)
	{
		setLastQuery(editor.query());
		auto conc = runQueryScript(editor.query(), editor.concordance());

		if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
		{
			openConcordance(conc);
			statusBar()->showMessage(
				tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
		}
		else
		{
			QMessageBox::information(this, tr("Search"), tr("No matches found."));
		}
	}
}

void MainWindow::onMeasureIntensity()
{
	IntensityQueryEditor editor(this);

	if (editor.exec() == QDialog::Accepted)
	{
		setLastQuery(editor.query());
		auto conc = runQueryScript(editor.query(), editor.concordance());

		if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
		{
			openConcordance(conc);
			statusBar()->showMessage(
				tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
		}
		else
		{
			QMessageBox::information(this, tr("Search"), tr("No matches found."));
		}
	}
}

void MainWindow::onMeasureSpectralMoments()
{
	SpectralMomentsQueryEditor editor(this);

	if (editor.exec() == QDialog::Accepted)
	{
		setLastQuery(editor.query());
		auto conc = runQueryScript(editor.query(), editor.concordance());

		if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
		{
			openConcordance(conc);
			statusBar()->showMessage(
				tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
		}
		else
		{
			QMessageBox::information(this, tr("Search"), tr("No matches found."));
		}
	}
}

void MainWindow::onMeasureVoiceQuality()
{
	VoiceQualityQueryEditor editor(this);

	if (editor.exec() == QDialog::Accepted)
	{
		setLastQuery(editor.query());
		auto conc = runQueryScript(editor.query(), editor.concordance());

		// Voice quality is undefined on instants — the kernel needs a span of
		// samples to detect pulses. Surface a single aggregate warning if any
		// match's reference target was an instant; the offending rows show NaN.
		if (auto vq = handle_cast<VoiceQualityQuery>(m_last_query)) {
			intptr_t n_instants = vq->instant_target_count();
			if (n_instants > 0) {
				QMessageBox::warning(this, tr("Voice quality"),
					tr("%1 match(es) had an instant target and could not be measured "
					   "(voice quality requires an interval). The corresponding cells are blank.")
					.arg((qlonglong) n_instants));
			}
		}

		if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
		{
			openConcordance(conc);
			statusBar()->showMessage(
				tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
		}
		else
		{
			QMessageBox::information(this, tr("Search"), tr("No matches found."));
		}
	}
}

void MainWindow::onRecordSound()
{
	RecordSoundDialog dlg(this);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto path = dlg.savedPath();
	if (path.empty())
		return;

	// Update the last directory so the next dialog (whatever it is) starts
	// from where the recording was just saved.
	{
		QFileInfo fi(QString::fromUtf8(path.data(), int(path.size())));
		setLastDirectory(fi.absolutePath());
	}

	if (dlg.addToProject())
	{
		try
		{
			Project::get()->import_file(path);
			m_file_manager->refresh();
			updateWindowTitle();
		}
		catch (std::exception &e)
		{
			QMessageBox::warning(this, tr("Record sound"),
				tr("Recording was saved, but could not be added to the project:\n%1").arg(e.what()));
			return;
		}
	}

	statusBar()->showMessage(
		tr("Recording saved: %1").arg(QString::fromUtf8(path.data(), int(path.size()))), 5000);
}

void MainWindow::onFindSilences()
{
	findSilences({});
}

void MainWindow::findSilences(const Handle<Sound> &preset)
{
	if (!preset && Project::get()->get_sounds().empty())
	{
		QMessageBox::warning(this, tr("Find silences"),
			tr("There are no sound files in the project. Please add a sound file first."));
		return;
	}

	FindSilencesDialog dlg(this);
	if (preset) dlg.setSound(preset);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto sound = dlg.sound();
	if (!sound)
		return;

	auto det_opts   = dlg.options();
	auto layer_name = dlg.layerName();

	// Detection runs synchronously. With the intensity method the dominant cost is loading
	// the audio; Silero takes about a second per 5 minutes of audio. We show a wait cursor
	// and report the outcome via the status bar.
	std::vector<SpeechDetector::Region> regions;
	QString error_msg;

	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		regions = SpeechDetector::find_speech_regions(*sound, det_opts);
	}
	catch (std::exception &e)
	{
		error_msg = QString::fromUtf8(e.what());
	}
	QApplication::restoreOverrideCursor();

	if (!error_msg.isEmpty())
	{
		QMessageBox::warning(this, tr("Find silences"),
			tr("Silence detection failed:\n%1").arg(error_msg));
		return;
	}

	// One interval layer covering the whole sound, with alternating silence/speech
	// intervals (Praat's "To TextGrid (silences)" model). When no speech is detected, the
	// whole timeline becomes a single silence interval.
	const double duration = sound->duration();
	// Built by the application, as find_silences() in scripts.
	auto annot = SpeechDetector::make_annotation(sound, regions, det_opts, String(layer_name.toUtf8().constData()));
	const Layer &layer = annot->layers()[0];

	auto *view = createAnnotationView(annot);
	if (view)
		addViewTab(view);

	statusBar()->showMessage(
		tr("Silence detection complete: %1 speech region(s)").arg(int(regions.size())), 5000);

	// Optionally fill the speech intervals with the lines of a text file. The fill goes
	// through the editor, so it can be undone. On a count mismatch, nothing is filled: the
	// user reviews the alignment in the fill dialog (which shows where the lines stop fitting)
	// and can fix boundaries before filling.
	auto fill_file = dlg.fillTextFile();
	if (view && !fill_file.isEmpty())
	{
		DialogSettings settings;
		settings.setValue("fill_layer/text_file", fill_file);

		Array<String> lines;
		try
		{
			lines = layer_fill::read_lines(String(fill_file.toUtf8().constData()),
			                               settings.value("fill_layer/skip_empty", true).toBool());
		}
		catch (std::exception &e)
		{
			QMessageBox::warning(this, tr("Find silences"),
				tr("Could not read the text file:\n%1").arg(e.what()));
			return;
		}

		// Speech intervals are the ones starting where a detected region starts.
		Array<intptr_t> speech_indices;
		size_t k = 0;
		for (intptr_t i = 0; i < layer.events.size() && k < regions.size(); i++)
		{
			if (layer.events[i].start == regions[k].start)
			{
				speech_indices.append(i);
				k++;
			}
		}

		if (speech_indices.size() == lines.size())
		{
			view->fillLayer(0, speech_indices, lines);
			statusBar()->showMessage(
				tr("Silence detection complete: %1 speech interval(s) filled").arg(int(lines.size())), 5000);
		}
		else
		{
			auto answer = QMessageBox::question(this, tr("Find silences"),
				tr("Found %1 speech interval(s), but the text file has %2 line(s), so the layer was not "
				   "filled. Some intervals were probably missed or wrongly detected.\n\n"
				   "Review the alignment now? You can also fix anchors in the editor first, then use "
				   "Manage layers > Fill intervals from text.")
					.arg(int(speech_indices.size())).arg(int(lines.size())),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);

			if (answer == QMessageBox::Yes)
				view->showFillLayerDialog(0, fill_file);
		}
	}

	PauseDetectionWidget::warnIfLittleSpeech(this, tr("Find silences"), det_opts.method,
	                                         SpeechDetector::total_duration(regions), duration);
}

void MainWindow::onTranscribe()
{
	transcribe({});
}

void MainWindow::transcribe(const Handle<Sound> &preset)
{
	if (m_transcription)
	{
		QMessageBox::information(this, tr("Transcribe audio"),
			tr("\"%1\" is being transcribed, and only one sound can be transcribed at a time. Wait until the "
			   "transcription is complete, or cancel it in the status bar.").arg(QString(m_transcription->sound()->label())));
		return;
	}

	if (!preset && Project::get()->get_sounds().empty())
	{
		QMessageBox::warning(this, tr("Transcribe audio"),
			tr("There are no sound files in the project. Please add a sound file first."));
		return;
	}

	TranscribeDialog dlg(this);
	if (preset) dlg.setSound(preset);
	if (dlg.exec() != QDialog::Accepted)
		return;

	if (auto sound = dlg.sound())
		startTranscription(sound, dlg.options());
}

void MainWindow::startTranscription(const Handle<Sound> &sound, const Transcriber::Options &options)
{
	auto opts = options;
	if (opts.n_threads <= 0)
	{
		// The default (all processors, 8 at most), but leave one to the interface: the user keeps working.
		opts.n_threads = std::clamp(int(std::thread::hardware_concurrency()) - 1, 1, 8);
	}
	updateWhisperLog();

	// The worker loads the sound here, on the GUI thread, if no view has done so yet. User input waits meanwhile.
	{
		struct LoadingGuard
		{
			QProgressBar *bar;
			LoadingGuard(QProgressBar *b) : bar(b) { QApplication::setOverrideCursor(Qt::WaitCursor); }
			~LoadingGuard() { bar->setVisible(false); QApplication::restoreOverrideCursor(); }
		} guard(m_progress_bar);

		ScopedConnection conn1 = Sound::start_loading.connect([this](const String &, const String &, int max) {
			m_progress_bar->setMaximum(max);
			m_progress_bar->setValue(0);
			m_progress_bar->setVisible(true);
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		});
		ScopedConnection conn2 = Sound::update_loading.connect([this](int value) {
			m_progress_bar->setValue(value);
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
		});

		try
		{
			m_transcription = std::make_unique<TranscriptionWorker>(sound, opts);
		}
		catch (std::exception &e)
		{
			QApplication::restoreOverrideCursor();
			QMessageBox::warning(this, tr("Transcribe audio"), QString::fromUtf8(e.what()));
			QApplication::setOverrideCursor(Qt::WaitCursor); // restored by the guard
			return;
		}
	}

	connect(m_transcription.get(), &TranscriptionWorker::progress,
	        m_transcription_status, &TranscriptionStatus::setProgress);
	connect(m_transcription.get(), &TranscriptionWorker::finished, this, &MainWindow::onTranscriptionFinished);

	forgetTranscription();
	m_transcription_status->showRunning(QString(sound->label()));
	m_transcription->start();
}

void MainWindow::cancelTranscription()
{
	if (!m_transcription)
		return;
	m_transcription->cancel();
	m_transcription_status->showCancelling();
}

void MainWindow::onTranscriptionFinished()
{
	if (!m_transcription)
		return;

	if (m_transcription->cancelled())
	{
		// Not deleted on the spot: it is the one that emitted the signal.
		m_transcription.release()->deleteLater();
		m_transcription_status->dismiss();
		statusBar()->showMessage(tr("Transcription canceled"), 5000);
	}
	else if (m_transcription->succeeded())
	{
		// Queued, also because openTranscription() deletes the worker, which emitted the signal.
		QTimer::singleShot(0, this, &MainWindow::openTranscription);
	}
	else
	{
		m_transcription_message = tr("Transcription failed:\n%1").arg(m_transcription->errorMessage());
		m_transcription_status->showFailed(QString(m_transcription->sound()->label()));
		m_transcription.release()->deleteLater();
	}
}

void MainWindow::openTranscription()
{
	if (!m_transcription) // the project was closed meanwhile
		return;

	// This can run in the middle of something else, whatever processes events: a script, a query, a model that is
	// fitted (they all show a busy cursor or a modal dialog), or a drag. The annotation would be added to the project,
	// and a tab opened, under their feet: wait until they are done.
	if (QApplication::activeModalWidget() || QApplication::activePopupWidget() || QApplication::overrideCursor()
		|| QApplication::mouseButtons() != Qt::NoButton)
	{
		QTimer::singleShot(200, this, &MainWindow::openTranscription);
		return;
	}

	const auto worker = std::move(m_transcription);
	const QString sound = QString(worker->sound()->label());

	// The user may have pressed Cancel while the result was waiting.
	if (worker->cancelled())
	{
		m_transcription_status->dismiss();
		return;
	}

	// One transcription layer, or one per speaker (speaker 1 first), then the speech/silence layer: built by the
	// application, as transcribe() in scripts.
	int n_segments = 0;
	AnnotationView *view = nullptr;
	try
	{
		auto annot = Transcriber::make_annotation(worker->sound(), worker->result(), worker->speakerLayers(),
		                                          worker->hasPauseLayer() ? &worker->pauseLayer() : nullptr,
		                                          worker->options(), &n_segments);
		view = createAnnotationView(annot);
	}
	catch (std::exception &e)
	{
		m_transcription_message = tr("Transcription failed:\n%1").arg(QString::fromUtf8(e.what()));
		m_transcription_status->showFailed(sound);
		return;
	}
	if (!view) // reported by createAnnotationView()
	{
		m_transcription_status->dismiss();
		return;
	}

	// The current tab remains the current one: the user is working there. The status bar leads to the new one.
	addViewTab(view, false);

	QString message = tr("Transcription complete: %1 interval(s)").arg(n_segments);
	const auto &speech = worker->stats().speaker_durations;
	if (!speech.empty())
	{
		// Speech time of each speaker, so that the user can tell who is who (speaker 1 speaks most).
		QStringList parts;
		for (size_t i = 0; i < speech.size(); i++)
		{
			const int seconds = int(std::lround(speech[i]));
			parts.append(tr("speaker %1: %2:%3").arg(i + 1).arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0')));
		}
		message += QStringLiteral("; ") + tr("speech time of %1").arg(parts.join(QStringLiteral(", ")));
	}
	statusBar()->showMessage(message, speech.empty() ? 5000 : 15000);

	// Silero can miss most of the speech on some recordings (e.g. heavily denoised ones). Told in full when the user
	// asks to see the annotation.
	if (worker->options().detect_pauses)
	{
		m_transcription_message = PauseDetectionWidget::littleSpeechWarning(worker->options().pauses.method,
			worker->stats().speech_duration, worker->sound()->duration());
	}

	m_transcription_view = view;
	m_transcription_status->showDone(sound, message, !m_transcription_message.isEmpty());
	// Closed without using the button: there is nothing to show any longer. The status widget is the receiver, so that
	// this does not run while the main window is being destroyed.
	connect(view, &QObject::destroyed, m_transcription_status, &TranscriptionStatus::dismiss);
}

void MainWindow::showTranscription()
{
	const bool failed = m_transcription_status->state() == TranscriptionStatus::State::Failed;
	const QString message = std::exchange(m_transcription_message, QString());
	m_transcription_status->dismiss();

	if (m_transcription_view)
	{
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (panel && panel->views().contains(m_transcription_view.data()))
			{
				m_viewer->setCurrentIndex(i);
				break;
			}
		}
	}

	if (!message.isEmpty())
		QMessageBox::warning(this, failed ? tr("Transcription failed") : tr("Transcribe audio"), message);
}

bool MainWindow::confirmStopTranscription(const QString &title)
{
	if (!m_transcription || m_transcription->cancelled())
		return true;

	auto answer = QMessageBox::question(this, title,
		tr("\"%1\" is still being transcribed. Cancel the transcription?")
			.arg(QString(m_transcription->sound()->label())),
		QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	return answer == QMessageBox::Yes;
}

void MainWindow::stopTranscription()
{
	if (m_transcription)
	{
		QApplication::setOverrideCursor(Qt::WaitCursor);
		statusBar()->showMessage(tr("Canceling transcription..."));
		statusBar()->repaint();
		m_transcription.reset(); // waits for the thread
		statusBar()->clearMessage();
		QApplication::restoreOverrideCursor();
	}
	forgetTranscription();
}

void MainWindow::forgetTranscription()
{
	if (m_transcription_view)
		disconnect(m_transcription_view, &QObject::destroyed, m_transcription_status, nullptr);
	m_transcription_view.clear();
	m_transcription_message.clear();
	m_transcription_status->dismiss();
}

void MainWindow::updateWhisperLog()
{
	bool enabled = false;
	try { enabled = Settings::get_boolean("whisper_log"); } catch (...) { }
	s_whisper_log.store(enabled, std::memory_order_relaxed);
}

void MainWindow::onPhonetizeTranscriptions()
{
	phonetizeTranscriptions({});
}

void MainWindow::phonetizeTranscriptions(const QList<Annotation *> &preset)
{
	const QString title = tr("Phonetize transcriptions");
	// Annotations chosen in the file manager are loaded first, so that the dialog lists their layers.
	Array<Handle<Annotation>> preselected;
	for (auto *a : preset)
	{
		try { a->open(); } catch (...) { }
		preselected.append(Handle<Annotation>(a));
	}
	PhonetizeDialog dlg(this);
	if (!preselected.empty()) dlg.preselectAnnotations(preselected);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto opts = dlg.options();
	auto layer_name = dlg.sourceLayerName();
	Phonetizer phonetizer;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	try
	{
		phonetizer.prepare(opts);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		QMessageBox::critical(this, title, QString::fromUtf8(e.what()));
		return;
	}

	int converted = 0, done = 0, saved = 0;
	std::vector<String> unknown;
	QStringList skipped;
	for (auto &annot : dlg.selectedAnnotations())
	{
		auto label = QString::fromUtf8(annot->label().data(), int(annot->label().size()));
		try
		{
			annot->open();
			intptr_t index = -1;
			for (intptr_t i = 0; i < annot->layer_count() && index < 0; i++)
				if (!annot->layer_has_instants(i) && annot->get_layer_label(i) == layer_name) index = i;
			if (index < 0)
			{
				skipped << tr("%1: no interval layer named \"%2\"").arg(label, QString::fromUtf8(layer_name.data(), int(layer_name.size())));
				continue;
			}
			auto result = phonetizer.convert(annot->layers()[index], opts);
			converted += result.converted;
			for (auto &w : result.unknown)
				if (std::find(unknown.begin(), unknown.end(), w) == unknown.end()) unknown.push_back(w);
			done++;

			// Annotations open in a view are updated there (as an undoable step) rather than on disk.
			AnnotationView *view = nullptr;
			for (int i = 0; i < m_viewer->count() && !view; i++)
				if (auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i)))
					for (auto *v : panel->views())
						if (auto *av = qobject_cast<AnnotationView *>(v); av && av->annotation().get() == annot.get())
							view = av;
			if (view)
			{
				view->appendLayers({ result.layer });
				continue;
			}
			annot->append_layer(result.layer);
			if (dlg.saveAnnotations())
			{
				annot->save();
				saved++;
			}
		}
		catch (std::exception &e)
		{
			skipped << QString("%1: %2").arg(label, QString::fromUtf8(e.what()));
		}
	}
	QApplication::restoreOverrideCursor();

	auto summary = tr("%n annotation(s) phonetized. ", nullptr, done) + phonetizeSummary(converted, unknown);
	if (saved > 0)
		summary += tr("\n%n annotation(s) saved.", nullptr, saved);
	if (!skipped.isEmpty())
		summary += tr("\n\nNot phonetized:\n%1").arg(skipped.join('\n'));
	if (unknown.empty() && skipped.isEmpty())
		QMessageBox::information(this, title, summary);
	else
		QMessageBox::warning(this, title, summary);
	m_file_manager->refresh();
}

void MainWindow::onTagTranscriptions()
{
	tagTranscriptions({});
}

void MainWindow::tagTranscriptions(const QList<Annotation *> &preset)
{
	const QString title = tr("Tag transcriptions");
	// Annotations chosen in the file manager are loaded first, so that the dialog lists their layers.
	Array<Handle<Annotation>> preselected;
	for (auto *a : preset)
	{
		try { a->open(); } catch (...) { }
		preselected.append(Handle<Annotation>(a));
	}
	TagDialog dlg(this);
	if (!preselected.empty()) dlg.preselectAnnotations(preselected);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto opts = dlg.options();
	auto layer_name = dlg.sourceLayerName();

	// Annotations open in a view are updated there (as an undoable step) rather than on disk.
	auto open_view = [this](const Handle<Annotation> &annot) -> AnnotationView * {
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (!panel) continue;
			for (auto *v : panel->views())
				if (auto *av = qobject_cast<AnnotationView *>(v); av && av->annotation().get() == annot.get())
					return av;
		}
		return nullptr;
	};

	std::vector<TaggingJob> jobs;
	std::vector<Handle<Annotation>> job_annots;
	QStringList skipped;
	for (auto &annot : dlg.selectedAnnotations())
	{
		auto label = QString::fromUtf8(annot->label().data(), int(annot->label().size()));
		try
		{
			annot->open();
		}
		catch (std::exception &e)
		{
			skipped << QString("%1: %2").arg(label, QString::fromUtf8(e.what()));
			continue;
		}
		intptr_t index = -1;
		for (intptr_t i = 0; i < annot->layer_count() && index < 0; i++)
			if (!annot->layer_has_instants(i) && annot->get_layer_label(i) == layer_name) index = i;
		if (index < 0)
		{
			skipped << tr("%1: no interval layer named \"%2\"").arg(label, QString::fromUtf8(layer_name.data(), int(layer_name.size())));
			continue;
		}
		TaggingJob job;
		job.source = annot->layers()[index];
		job.label = label;
		jobs.push_back(std::move(job));
		job_annots.push_back(annot);
	}

	if (jobs.empty())
	{
		QMessageBox::warning(this, title, tr("Nothing to tag.\n\n%1").arg(skipped.join('\n')));
		return;
	}

	Tagger tagger;
	if (!runTagging(this, title, tagger, opts, jobs))
		return;

	int saved = 0;
	for (size_t k = 0; k < jobs.size(); k++)
	{
		auto &job = jobs[k];
		if (!job.done) continue;
		auto &annot = job_annots[k];
		if (auto *view = open_view(annot))
		{
			view->appendLayers(std::move(job.result.layers));
			continue;
		}
		for (auto &l : job.result.layers) annot->append_layer(l);
		if (dlg.saveAnnotations())
		{
			try { annot->save(); saved++; }
			catch (std::exception &e) { skipped << QString("%1: %2").arg(job.label, QString::fromUtf8(e.what())); }
		}
	}

	auto summary = taggingSummary(jobs);
	if (saved > 0)
		summary += tr("\n%n annotation(s) saved.", nullptr, saved);
	if (!skipped.isEmpty())
		summary += tr("\n\nNot tagged:\n%1").arg(skipped.join('\n'));
	if (skipped.isEmpty())
		QMessageBox::information(this, title, summary);
	else
		QMessageBox::warning(this, title, summary);
	m_file_manager->refresh();
}

void MainWindow::onAlignTranscriptions()
{
	alignTranscriptions({});
}

void MainWindow::alignTranscriptions(const QList<Annotation *> &preset)
{
	const QString title = tr("Align transcriptions");
	// Annotations chosen in the file manager are loaded first, so that the dialog lists their layers.
	Array<Handle<Annotation>> preselected;
	for (auto *a : preset)
	{
		try { a->open(); } catch (...) { }
		preselected.append(Handle<Annotation>(a));
	}
	AlignDialog dlg(this);
	if (!preselected.empty()) dlg.preselectAnnotations(preselected);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto opts = dlg.options();
	auto annotations = dlg.selectedAnnotations();
	auto layer_name = dlg.sourceLayerName();

	// Open annotations in a view, which are updated there (as an undoable step) rather than on disk.
	auto open_view = [this](const Handle<Annotation> &annot) -> AnnotationView * {
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (!panel) continue;
			for (auto *v : panel->views())
				if (auto *av = qobject_cast<AnnotationView *>(v); av && av->annotation().get() == annot.get())
					return av;
		}
		return nullptr;
	};

	QStringList notes;   // aligned, with a remark
	std::vector<AlignmentJob> jobs;
	std::vector<Handle<Annotation>> job_annots;
	QStringList skipped;
	for (auto &annot : annotations)
	{
		auto label = QString::fromUtf8(annot->label().data(), int(annot->label().size()));
		try
		{
			annot->open();
		}
		catch (std::exception &e)
		{
			skipped << QString("%1: %2").arg(label, QString::fromUtf8(e.what()));
			continue;
		}
		intptr_t index = -1;
		for (intptr_t i = 0; i < annot->layer_count() && index < 0; i++)
			if (!annot->layer_has_instants(i) && annot->get_layer_label(i) == layer_name) index = i;
		if (index < 0 || !annot->has_sound())
		{
			skipped << tr("%1: no interval layer named \"%2\"").arg(label, QString::fromUtf8(layer_name.data(), int(layer_name.size())));
			continue;
		}
		AlignmentJob job;
		job.sound = annot->sound();
		job.source = annot->layers()[index];
		job.label = label;
		if (auto name = dlg.wordLabelsLayer(); !name.isEmpty())
		{
			auto wl = String(name.toUtf8().constData());
			for (intptr_t i = 0; i < annot->layer_count() && !job.has_word_labels; i++)
				if (!annot->layer_has_instants(i) && annot->get_layer_label(i) == wl)
				{
					job.word_labels = annot->layers()[i];
					job.has_word_labels = true;
				}
			if (!job.has_word_labels)
				notes << tr("%1: no interval layer named \"%2\": IPA words used").arg(label, name);
		}
		QStringList missing_tags;
		job.tags = findTagLayers(*annot, opts.tag_layers, &missing_tags);
		if (!missing_tags.isEmpty())
			notes << tr("%1: no layer to tag the words with: %2").arg(label, missing_tags.join(", "));
		jobs.push_back(std::move(job));
		job_annots.push_back(annot);
	}

	if (jobs.empty())
	{
		QMessageBox::warning(this, title, tr("Nothing to align.\n\n%1").arg(skipped.join('\n')));
		return;
	}

	ForcedAligner aligner;
	if (!runForcedAlignment(this, aligner, opts, jobs))
		return;

	int saved = 0;
	for (size_t k = 0; k < jobs.size(); k++)
	{
		auto &job = jobs[k];
		if (!job.done || job.result.aligned == 0) continue;
		auto layers = job.result.layers(opts.mark_low_confidence);

		auto &annot = job_annots[k];
		if (auto *view = open_view(annot))
		{
			view->appendLayers(std::move(layers));
			continue;
		}
		for (auto &l : layers) annot->append_layer(l);
		if (dlg.saveAnnotations())
		{
			try { annot->save(); saved++; }
			catch (std::exception &e) { skipped << QString("%1: %2").arg(job.label, QString::fromUtf8(e.what())); }
		}
	}

	auto summary = alignmentSummary(jobs);
	if (saved > 0)
		summary += tr("\n%n annotation(s) saved.", nullptr, saved);
	if (!notes.isEmpty())
		summary += "\n\n" + notes.join('\n');
	if (!skipped.isEmpty())
		summary += tr("\n\nNot aligned:\n%1").arg(skipped.join('\n'));
	if (notes.isEmpty() && skipped.isEmpty())
		QMessageBox::information(this, title, summary);
	else
		QMessageBox::warning(this, title, summary);
	m_file_manager->refresh();
}

Handle<Concordance> MainWindow::runQueryScript(const Handle<Query> &query, const Handle<Concordance> &conc)
{
	if (query && conc && !query->script_path().empty())
	{
		runConcordanceScript(query->script_path(), conc,
			tr("The script of the query did not finish: see the console. The concordance only has the columns of the query."));
	}

	return conc;
}

bool MainWindow::runConcordanceScript(const String &path, const Handle<Concordance> &conc, const QString &failure)
{
	QProgressDialog progress(tr("Running the script..."), tr("Stop"), 0, 0, this);
	progress.setWindowTitle(tr("Script"));
	progress.setWindowModality(Qt::WindowModal);
	progress.setMinimumDuration(400);
	progress.setAutoClose(false);
	progress.setAutoReset(false);
	connect(&progress, &QProgressDialog::canceled, this, [this]() { m_runtime.request_interrupt(); });

	// add_columns() shows the rows done; other statements keep the dialog alive through the yield hook.
	ColumnProgressScope column_progress([&progress](intptr_t done, intptr_t total) {
		if (progress.maximum() != (int) total) {
			progress.setLabelText(tr("Adding columns..."));
			progress.setMaximum((int) total);
		}
		progress.setValue((int) done);
	});
	bool yielding = false;
	m_runtime.set_yield_hook([&yielding]() {
		if (yielding) return;
		yielding = true;
		QApplication::processEvents(QEventLoop::AllEvents, 30);
		yielding = false;
	}, 50);

	bool ok = m_console->runTask([&]() { run_concordance_script(m_runtime, path, conc); }, path);

	m_runtime.set_yield_hook(nullptr);
	progress.close();

	if (!ok) {
		QMessageBox::warning(this, tr("Script"), failure);
	}

	return ok;
}

void MainWindow::setLastQuery(Handle<Query> query)
{
	m_last_query = std::move(query);
}

AutoProtocol MainWindow::findProtocol(const Query &query)
{
	auto &source = query.protocol_source();
	if (source.empty())
		return nullptr;

	// A protocol of a loaded plugin or of the project: by its file, or by its name if the plugin or the project has
	// moved (another computer).
	auto readProtocol = [this](const String &path) -> AutoProtocol {
		try {
			return std::make_shared<Protocol>(m_runtime, path);
		}
		catch (...) {
			return nullptr;
		}
	};
	auto project_protocols = Project::get()->protocols();
	if (!source.path.empty())
	{
		for (auto &plugin : plugins())
			for (auto &protocol : plugin->protocols())
				if (protocol->path() == source.path)
					return protocol;
		for (auto &file : project_protocols)
			if (file->path() == source.path)
				if (auto protocol = readProtocol(file->path()))
					return protocol;
	}
	for (auto &plugin : plugins())
		for (auto &protocol : plugin->protocols())
			if (protocol->name() == source.name)
				return protocol;
	for (auto &file : project_protocols)
		if (auto protocol = readProtocol(file->path()); protocol && protocol->name() == source.name)
			return protocol;

	// Otherwise its file, if it is still there.
	if (!source.path.empty() && filesystem::exists(source.path))
	{
		try {
			return std::make_shared<Protocol>(m_runtime, source.path);
		}
		catch (...) {
		}
	}
	return nullptr;
}

bool MainWindow::editProtocolQuery(Handle<Query> query)
{
	auto &source = query->protocol_source();
	if (source.empty())
		return false;

	auto protocol = findProtocol(*query);
	if (!protocol)
	{
		auto name = QString::fromUtf8(source.name.data(), (int) source.name.size());
		statusBar()->showMessage(tr("The coding protocol \"%1\" was not found: the query is edited as a text query.")
		                         .arg(name), 5000);
		return false;
	}

	ProtocolQueryEditor editor(protocol, std::move(query), this);
	runProtocolQueryEditor(editor);
	return true;
}

void MainWindow::runProtocolQueryEditor(ProtocolQueryEditor &editor)
{
	if (editor.exec() != QDialog::Accepted)
		return;

	setLastQuery(editor.query());
	auto conc = runQueryScript(editor.query(), editor.concordance());
	if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
	{
		openConcordance(conc);
		statusBar()->showMessage(tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
	}
	else
	{
		QMessageBox::information(this, tr("Search"), tr("No matches found."));
	}
}

Array<MainWindow::ProtocolEntry> MainWindow::availableProtocols()
{
	Array<ProtocolEntry> result;

	for (auto &file : Project::get()->protocols())
	{
		ProtocolEntry entry;
		entry.path = file->path();
		try {
			entry.protocol = std::make_shared<Protocol>(m_runtime, entry.path);
			entry.label = entry.protocol->name();
		}
		catch (...) {
			// Listed all the same: choosing it tells the user what is wrong with the file.
			entry.label = file->label();
		}
		result.append(std::move(entry));
	}

	for (auto &plugin : plugins())
	{
		for (auto &protocol : plugin->protocols())
		{
			ProtocolEntry entry;
			entry.label = protocol->name();
			entry.path = protocol->path();
			entry.plugin = plugin->label();
			entry.protocol = protocol;
			result.append(std::move(entry));
		}
	}

	return result;
}

void MainWindow::searchWithProtocol(AutoProtocol protocol)
{
	if (!protocol)
		return;
	ProtocolQueryEditor editor(std::move(protocol), this);
	runProtocolQueryEditor(editor);
}

void MainWindow::searchWithProtocolFile(const String &path)
{
	AutoProtocol protocol;
	try
	{
		protocol = std::make_shared<Protocol>(m_runtime, path);
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Search with coding protocol"),
			tr("Could not read the coding protocol:\n%1").arg(QString::fromUtf8(e.what())));
		return;
	}
	searchWithProtocol(std::move(protocol));
}

void MainWindow::openProtocolBuilder(const String &path)
{
	// Not modal: the user can look at the corpus, and at the concordances the Search button makes, while building
	// the protocol.
	auto *dlg = new ProtocolBuilderDialog(m_runtime, this);
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	connect(dlg, &ProtocolBuilderDialog::searchRequested, this, [this](AutoProtocol protocol) {
		searchWithProtocol(std::move(protocol));
	});
	if (!path.empty() && !dlg->loadFromPath(path))
	{
		dlg->deleteLater();
		return;
	}
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
}

// Whether a file that was saved or exported can join the project with MainWindow::addSavedFile().
static bool canJoinProject(const String &path)
{
	auto ext = filesystem::ext(path, true);
	if (ext != ".csv" && ext != ".tsv" && ext != ".xlsx" && ext != PHON_EXT_PROTOCOL)
		return false;

	// A file written into a plugin is the plugin's.
	auto inside = [](const String &file, const String &dir) {
		auto prefix = dir;
		if (!prefix.ends_with('/') && !prefix.ends_with('\\')) prefix.append(filesystem::separator());
		return file.starts_with(prefix);
	};
	if (auto *window = MainWindow::instance())
	{
		for (auto &plugin : window->plugins())
			if (inside(path, plugin->path()))
				return false;
	}
	return true;
}

void MainWindow::addExportedFile(QWidget *parent, const QString &message, const String &path)
{
	auto native = filesystem::nativize(path);
	if (canJoinProject(native) && !Project::get()->get(native))
	{
		auto question = tr("Do you want to add \"%1\" to the project?")
		                .arg(QFileInfo(QString::fromUtf8(path.data(), (int) path.size())).fileName());
		if (!message.isEmpty())
			question = message + QStringLiteral("\n\n") + question;
		if (QMessageBox::question(parent, tr("Export"), question) != QMessageBox::Yes)
			return;
	}
	else if (!message.isEmpty())
	{
		QMessageBox::information(parent, tr("Export"), message);
	}
	addSavedFile(path);
}

void MainWindow::addSavedFile(const String &saved_path)
{
	auto path = filesystem::nativize(saved_path);
	if (!canJoinProject(path))
		return;

	auto *window = instance();
	auto report = [window](const std::exception &e) {
		QMessageBox::warning(window, tr("Add file to project"),
			tr("The file was saved, but it could not be added to the project:\n%1").arg(QString::fromUtf8(e.what())));
	};

	auto *project = Project::get();
	try
	{
		if (auto doc = project->get(path))
		{
			if (!doc->is<Dataset>())
				return;
			auto ds = handle_cast<Dataset>(doc);
			auto read_again = [ds, window, report]() mutable {
				if (ds->data_modified())
					return;
				try
				{
					ds->file_replaced();
					if (window) window->reopenViews(ds.get());
				}
				catch (std::exception &e) { report(e); }
			};
			// Later, since the view that is exporting may be the one to open again.
			if (window) QTimer::singleShot(0, window, read_again);
			else read_again();
		}
		else if (project->add_file(path, project->corpus(), FileType::Any, false))
		{
			project->modify();
			Project::updated();
		}
	}
	catch (std::exception &e)
	{
		report(e);
	}
}

QString MainWindow::protocolFileFilter()
{
	return tr("Coding protocols (*%1 *.json);;All files (*)").arg(QStringLiteral(PHON_EXT_PROTOCOL));
}

void MainWindow::onEditLastQuery()
{
	if (!m_last_query)
	{
		QMessageBox::information(this, tr("No query"),
			tr("You must first run a query."));
		return;
	}

	auto copy = m_last_query->copy();

	// Made with a coding protocol: its form, with the values the user checked.
	if (editProtocolQuery(copy))
		return;

	if (m_last_query->is_formant_query())
	{
		auto fq = handle_cast<FormantQuery>(copy);
		FormantQueryEditor editor(fq, this);

		if (editor.exec() == QDialog::Accepted)
		{
			setLastQuery(editor.query());
			auto conc = runQueryScript(editor.query(), editor.concordance());

			if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
			{
				openConcordance(conc);
				statusBar()->showMessage(
					tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
			}
			else
			{
				QMessageBox::information(this, tr("Search"), tr("No matches found."));
			}
		}
	}
	else if (m_last_query->is_pitch_query())
	{
		auto pq = handle_cast<PitchQuery>(copy);
		PitchQueryEditor editor(pq, this);

		if (editor.exec() == QDialog::Accepted)
		{
			setLastQuery(editor.query());
			auto conc = runQueryScript(editor.query(), editor.concordance());

			if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
			{
				openConcordance(conc);
				statusBar()->showMessage(
					tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
			}
			else
			{
				QMessageBox::information(this, tr("Search"), tr("No matches found."));
			}
		}
	}
	else if (m_last_query->is_intensity_query())
	{
		auto iq = handle_cast<IntensityQuery>(copy);
		IntensityQueryEditor editor(iq, this);

		if (editor.exec() == QDialog::Accepted)
		{
			setLastQuery(editor.query());
			auto conc = runQueryScript(editor.query(), editor.concordance());

			if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
			{
				openConcordance(conc);
				statusBar()->showMessage(
					tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
			}
			else
			{
				QMessageBox::information(this, tr("Search"), tr("No matches found."));
			}
		}
	}
	else if (m_last_query->is_spectral_moments_query())
	{
		auto sq = handle_cast<SpectralMomentsQuery>(copy);
		SpectralMomentsQueryEditor editor(sq, this);

		if (editor.exec() == QDialog::Accepted)
		{
			setLastQuery(editor.query());
			auto conc = runQueryScript(editor.query(), editor.concordance());

			if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
			{
				openConcordance(conc);
				statusBar()->showMessage(
					tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
			}
			else
			{
				QMessageBox::information(this, tr("Search"), tr("No matches found."));
			}
		}
	}
	else if (m_last_query->is_voice_quality_query())
	{
		auto vq = handle_cast<VoiceQualityQuery>(copy);
		VoiceQualityQueryEditor editor(vq, this);

		if (editor.exec() == QDialog::Accepted)
		{
			setLastQuery(editor.query());
			auto conc = runQueryScript(editor.query(), editor.concordance());

			if (auto vqr = handle_cast<VoiceQualityQuery>(m_last_query)) {
				intptr_t n_instants = vqr->instant_target_count();
				if (n_instants > 0) {
					QMessageBox::warning(this, tr("Voice quality"),
						tr("%1 match(es) had an instant target and could not be measured "
						   "(voice quality requires an interval). The corresponding cells are blank.")
						.arg((qlonglong) n_instants));
				}
			}

			if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
			{
				openConcordance(conc);
				statusBar()->showMessage(
					tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
			}
			else
			{
				QMessageBox::information(this, tr("Search"), tr("No matches found."));
			}
		}
	}
	else
	{
		QueryEditor editor(copy, this);

		if (editor.exec() == QDialog::Accepted)
		{
			setLastQuery(editor.query());
			auto conc = runQueryScript(editor.query(), editor.concordance());

			if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
			{
				openConcordance(conc);
				statusBar()->showMessage(
					tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
			}
			else
			{
				QMessageBox::information(this, tr("Search"), tr("No matches found."));
			}
		}
	}
}


Handle<DataTable> MainWindow::selectDataTable()
{
	auto concordances = Project::get()->get_concordances();
	auto datasets = Project::get()->get_datasets();

	if (concordances.empty() && datasets.empty())
	{
		QMessageBox::warning(this, tr("No data"),
			tr("There are no data tables in the project. You must first create a concordance or import a dataset (XLSX or CSV)."));
		return {};
	}

	QStringList items;
	// Collect all data tables in order: concordances first, then datasets.
	Array<Handle<DataTable>> tables;

	for (auto &c : concordances)
	{
		tables.append(handle_cast<DataTable>(c));
		auto lbl = c->browser_label();
		items << QString::fromUtf8(lbl.data(), (int) lbl.size());
	}
	for (auto &d : datasets)
	{
		tables.append(handle_cast<DataTable>(d));
		auto lbl = d->browser_label();
		items << QString::fromUtf8(lbl.data(), (int) lbl.size());
	}

	bool ok = false;
	auto chosen = QInputDialog::getItem(this, tr("Select data"),
		tr("Select a data table:"), items, 0, false, &ok);

	if (!ok || chosen.isEmpty())
		return {};

	int index = items.indexOf(chosen);
	if (index < 0)
		return {};

	return tables[index];
}

void MainWindow::onAnalyzeData()
{
	auto dt = selectDataTable();
	if (!dt)
		return;

	auto analysis = Handle<Analysis>::make(nullptr, std::move(dt));
	auto *view = new AnalysisView(std::move(analysis));
	view->setActiveTab(AnalysisView::Page::Summary);
	addViewTab(view);
	statusBar()->showMessage(tr("Analyze data"), 2000);
}

void MainWindow::onQuickAnalyzeData()
{
	auto *project = Project::get();
	auto concordances = project->get_concordances();
	auto datasets = project->get_datasets();

	// If the project already has data tables, use the normal flow.
	if (!concordances.empty() || !datasets.empty())
	{
		onAnalyzeData();
		return;
	}

	// No data tables: offer to open an XLSX, CSV or TSV file directly.
	auto path = getOpenFileName(this, tr("Open a data file to analyze"),
		tr("Data files (*.xlsx *.csv *.tsv);;All files (*)"));
	if (path.isEmpty())
		return;

	try
	{
		auto phon_path = String(path.toUtf8().constData());
		FileManager::chooseSheet(this, project->import_file(phon_path));
		m_file_manager->refresh();

		// Retrieve the freshly imported dataset and open it for analysis.
		auto new_datasets = project->get_datasets();
		if (!new_datasets.empty())
		{
			auto dt = handle_cast<DataTable>(new_datasets[new_datasets.size()]);
			openAnalysis(std::move(dt));
			statusBar()->showMessage(tr("Analyze data"), 2000);
		}
	}
	catch (std::exception &e)
	{
		QMessageBox::critical(this, tr("Error"), e.what());
	}
}

void MainWindow::onVisualizeData()
{
	auto dt = selectDataTable();
	if (!dt)
		return;

	auto analysis = Handle<Analysis>::make(nullptr, std::move(dt));
	auto *view = new AnalysisView(std::move(analysis));
	view->setActiveTab(AnalysisView::Page::Exploration);
	addViewTab(view);
	statusBar()->showMessage(tr("Visualize data"), 2000);
}


// ---------------------------------------------------------
//  Opening documents
// ---------------------------------------------------------

void MainWindow::openDocument(const QString &path, intptr_t layer, double from, double to)
{
	try
	{
		auto native = String(QFileInfo(path).absoluteFilePath().toUtf8().constData());
		Handle<Document> doc;
		try
		{
			doc = Project::get()->get(native);
		}
		catch (std::exception &)
		{
		}
		// The files of plugins are edited without being added to the project.
		if (!doc && isPluginFile(path))
		{
			openPluginFile(path);
			return;
		}
		if (!doc)
		{
			// Not in the project yet (e.g. a script, which the command line would run rather than open): add it.
			openPaths({path});
			doc = Project::get()->get(native);
		}
		if (!doc)
			return;
		onDocumentRequested(doc.get());

		if (layer >= 0)
		{
			if (auto *panel = currentPanel())
			{
				for (auto *v : panel->views())
				{
					if (auto *av = qobject_cast<AnnotationView *>(v))
					{
						av->openSelection(layer, from, to);
						break;
					}
				}
			}
		}
	}
	catch (std::exception &)
	{
		// Not in the project: nothing to open.
	}
}

void MainWindow::onDocumentRequested(Document *doc)
{
	if (!doc)
		return;

	auto label = doc->label();
	auto qlabel = QString::fromUtf8(label.data(), (int) label.size());

	// Check if this document is already open in a tab.
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;

		// Check all views in the panel for a matching document.
		for (auto *v : panel->views())
		{
			if (doc->has_path()) {
				// Path-based identity for file-backed documents.
				if (v->path() == doc->path()) {
					m_viewer->setCurrentIndex(i);
					return;
				}
			} else {
				// Pointer-based identity for in-memory documents.
				if (v->document() == doc) {
					m_viewer->setCurrentIndex(i);
					return;
				}
			}
		}
	}

	try
	{

	// Handle scripts with a proper editor
	if (doc->is<Script>())
	{
		auto *script = static_cast<Script *>(doc);
		openScript(Handle<Script>(script));
		statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);
		return;
	}

	// A coding protocol: search the corpus with it.
	if (doc->is<ProtocolFile>())
	{
		searchWithProtocolFile(doc->path());
		return;
	}

	// Handle research notes
	if (doc->is<Note>())
	{
		auto *note = static_cast<Note *>(doc);
		openNote(Handle<Note>(note));
		statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);
		return;
	}

	// Handle annotation files
	if (doc->is<Annotation>())
	{
		auto *annot = static_cast<Annotation *>(doc);

		// An annotation without a sound opens too: its view shows the layers only (see SoundView::hasSound).
		auto *view = createAnnotationView(Handle<Annotation>(annot));
		if (view)
			addViewTab(view);
		return;
	}

	// Handle sound files
	if (doc->is<Sound>())
	{
		auto *sound = static_cast<Sound *>(doc);

		// Connect to the Sound loading signals for progress feedback.
		statusBar()->showMessage(tr("Loading %1...").arg(qlabel));
		m_progress_bar->setValue(0);
		m_progress_bar->setVisible(true);
		QApplication::setOverrideCursor(Qt::WaitCursor);
		QApplication::processEvents();

		ScopedConnection conn1 = Sound::start_loading.connect([this](const String &, const String &, int max) {
			m_progress_bar->setMaximum(max);
			QApplication::processEvents();
		});

		ScopedConnection conn2 = Sound::update_loading.connect([this](int value) {
			m_progress_bar->setValue(value);
			QApplication::processEvents();
		});

		// As for annotations: a sound that cannot be read must be reported, not crash the application.
		// conn1/conn2 disconnect automatically when they leave scope.
		SoundView *view = nullptr;
		try
		{
			view = new SoundView(Handle<Sound>(sound));
		}
		catch (std::exception &e)
		{
			QApplication::restoreOverrideCursor();
			m_progress_bar->setVisible(false);
			statusBar()->clearMessage();
			auto &path = sound->path();
			QMessageBox::critical(this, tr("Cannot open sound"),
				tr("Could not open \"%1\":\n%2").arg(QString::fromUtf8(path.data(), (int) path.size()),
				                                       QString::fromUtf8(e.what())));
			return;
		}
		connectSoundView(view);
		addViewTab(view);

		QApplication::restoreOverrideCursor();
		m_progress_bar->setVisible(false);
		statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);
		return;
	}

	// Handle query files: open in the query editor dialog, not as a tab.
	if (doc->is<Query>())
	{
		auto *query_doc = static_cast<Query *>(doc);

		if (query_doc->is_formant_query())
		{
			auto fq = handle_cast<FormantQuery>(Handle<Query>(query_doc));
			FormantQueryEditor editor(fq, this);

			if (editor.exec() == QDialog::Accepted)
			{
				setLastQuery(editor.query());
				auto conc = runQueryScript(editor.query(), editor.concordance());

				if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
				{
					openConcordance(conc);
					statusBar()->showMessage(
						tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
				}
				else
				{
					QMessageBox::information(this, tr("Search"), tr("No matches found."));
				}
			}
		}
		else if (query_doc->is_pitch_query())
		{
			auto pq = handle_cast<PitchQuery>(Handle<Query>(query_doc));
			PitchQueryEditor editor(pq, this);

			if (editor.exec() == QDialog::Accepted)
			{
				setLastQuery(editor.query());
				auto conc = runQueryScript(editor.query(), editor.concordance());

				if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
				{
					openConcordance(conc);
					statusBar()->showMessage(
						tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
				}
				else
				{
					QMessageBox::information(this, tr("Search"), tr("No matches found."));
				}
			}
		}
		else if (query_doc->is_intensity_query())
		{
			auto iq = handle_cast<IntensityQuery>(Handle<Query>(query_doc));
			IntensityQueryEditor editor(iq, this);

			if (editor.exec() == QDialog::Accepted)
			{
				setLastQuery(editor.query());
				auto conc = runQueryScript(editor.query(), editor.concordance());

				if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
				{
					openConcordance(conc);
					statusBar()->showMessage(
						tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
				}
				else
				{
					QMessageBox::information(this, tr("Search"), tr("No matches found."));
				}
			}
		}
		else if (query_doc->is_spectral_moments_query())
		{
			auto sq = handle_cast<SpectralMomentsQuery>(Handle<Query>(query_doc));
			SpectralMomentsQueryEditor editor(sq, this);

			if (editor.exec() == QDialog::Accepted)
			{
				setLastQuery(editor.query());
				auto conc = runQueryScript(editor.query(), editor.concordance());

				if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
				{
					openConcordance(conc);
					statusBar()->showMessage(
						tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
				}
				else
				{
					QMessageBox::information(this, tr("Search"), tr("No matches found."));
				}
			}
		}
		else if (query_doc->is_voice_quality_query())
		{
			auto vq = handle_cast<VoiceQualityQuery>(Handle<Query>(query_doc));
			VoiceQualityQueryEditor editor(vq, this);

			if (editor.exec() == QDialog::Accepted)
			{
				setLastQuery(editor.query());
				auto conc = runQueryScript(editor.query(), editor.concordance());

				if (auto vqr = handle_cast<VoiceQualityQuery>(m_last_query)) {
					intptr_t n_instants = vqr->instant_target_count();
					if (n_instants > 0) {
						QMessageBox::warning(this, tr("Voice quality"),
							tr("%1 match(es) had an instant target and could not be measured "
							   "(voice quality requires an interval). The corresponding cells are blank.")
							.arg((qlonglong) n_instants));
					}
				}

				if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
				{
					openConcordance(conc);
					statusBar()->showMessage(
						tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
				}
				else
				{
					QMessageBox::information(this, tr("Search"), tr("No matches found."));
				}
			}
		}
		else if (editProtocolQuery(Handle<Query>(query_doc)))
		{
			// Made with a coding protocol: edited in the protocol's form.
		}
		else
		{
			QueryEditor editor(Handle<Query>(query_doc), this);

			if (editor.exec() == QDialog::Accepted)
			{
				setLastQuery(editor.query());
				auto conc = runQueryScript(editor.query(), editor.concordance());

				if (conc && (!conc->empty() || !Settings::get_boolean("concordance", "discard_empty")))
				{
					openConcordance(conc);
					statusBar()->showMessage(
						tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
				}
				else
				{
					QMessageBox::information(this, tr("Search"), tr("No matches found."));
				}
			}
		}
		return;
	}

	// Handle concordance files
	if (doc->is<Concordance>())
	{
		auto *conc_doc = static_cast<Concordance *>(doc);
		openConcordance(Handle<Concordance>(conc_doc));
		statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);
		return;
	}

	// Handle analysis files
	if (doc->is<Analysis>())
	{
		auto *analysis = static_cast<Analysis *>(doc);
		openAnalysis(Handle<Analysis>(analysis));
		statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);
		return;
	}
	// Handle dataset files
	if (doc->is<Dataset>())
	{
		auto *ds = static_cast<Dataset *>(doc);
		openDataset(Handle<Dataset>(ds));
		statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);
		return;
	}

	// Fallback placeholder for other document types
	auto &path = doc->path();
	auto qpath = QString::fromUtf8(path.data(), (int) path.size());
	auto *placeholder = new QLabel(tr("<h3>%1</h3><p>%2</p>").arg(qlabel, qpath));
	placeholder->setAlignment(Qt::AlignCenter);

	int tabIndex = m_viewer->addTab(placeholder, qlabel);
	m_viewer->setCurrentIndex(tabIndex);
	refreshTabIcons();

	statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);

	} // try
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		m_progress_bar->setVisible(false);
		QMessageBox::critical(this, tr("Error opening file"),
			tr("Could not open \"%1\":\n%2").arg(qlabel, QString::fromUtf8(e.what())));
	}
	catch (...)
	{
		QApplication::restoreOverrideCursor();
		m_progress_bar->setVisible(false);
		QMessageBox::critical(this, tr("Error opening file"),
			tr("Could not open \"%1\": an unexpected error occurred.").arg(qlabel));
	}
}


// ---------------------------------------------------------
//  Tab / View helpers
// ---------------------------------------------------------

void MainWindow::connectSoundView(SoundView *view)
{
	// Display › Signal settings: the inspector's Signal tab, shown if the inspector is hidden.
	connect(view, &SoundView::signalSettingsRequested, this, [this](int section) {
		m_info_dock->show();
		m_info_dock->raise();
		m_inspector->showSignalSettings(section);
	});
	connect(view, &SoundView::findSilencesRequested, this, &MainWindow::findSilences);
	connect(view, &SoundView::transcribeRequested, this, &MainWindow::transcribe);
}

ViewPanel *MainWindow::addViewTab(View *view, bool activate)
{
	auto *panel = new ViewPanel(view, m_viewer);

	connect(panel, &ViewPanel::titleChanged, [this, panel](const QString &title) {
		int index = m_viewer->indexOf(panel);
		if (index >= 0)
			m_viewer->setTabText(index, title);
		// Update the project dock title (shows * when project is modified)
		// and refresh the file manager (shows * on modified files).
		updateWindowTitle();
		m_file_manager->refresh();
		// A document was modified or saved: update the recovery copies soon.
		if (m_recovery)
			m_recovery->scheduleUpdate();
	});

	// When a view is detached from a split, wrap it in its own tab.
	connect(panel, &ViewPanel::viewDetached, this, [this](View *detached) {
		addViewTab(detached);
	});

	// If the last view is removed from a split, close the (now empty) tab.
	connect(panel, &ViewPanel::lastViewClosed, this, [this, panel]() {
		int index = m_viewer->indexOf(panel);
		if (index >= 0)
			m_viewer->removeTab(index);
		panel->deleteLater();
	});

	// Keep undo/redo actions in sync with the view's command processor.
	connect(view, &View::undoRedoChanged, this, &MainWindow::updateUndoRedoState);

	// Refresh the file manager when a view registers a new file with the project.
	connect(view, &View::addedToProject, this, [this]() {
		m_file_manager->refresh();
	});

	int tabIndex = m_viewer->addTab(panel, panel->label());
	if (activate)
		m_viewer->setCurrentIndex(tabIndex);
	refreshTabIcons();

	return panel;
}

ScriptView *MainWindow::showScript(const QString &location)
{
	// A script of a plugin that is developed in another folder: its source, not the installed copy.
	QString file = location;
	if (m_plugin_sources && QFileInfo::exists(location))
	{
		auto source = m_plugin_sources->source_of(String(location.toUtf8().constData()));
		file = QString::fromUtf8(source.data(), (int) source.size());
	}
	auto findView = [this, &file]() -> std::pair<int, ScriptView *> {
		QFileInfo info(file);
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (!panel)
				continue;
			for (auto *v : panel->views())
			{
				auto *sv = qobject_cast<ScriptView *>(v);
				if (!sv)
					continue;
				QString key = sv->runKey();
				if (key == file || (info.exists() && QFileInfo(key) == info))
					return {i, sv};
			}
		}
		return {-1, nullptr};
	};

	auto [index, view] = findView();
	if (!view && QFileInfo::exists(file))
	{
		openDocument(file);
		std::tie(index, view) = findView();
	}
	if (view)
		m_viewer->setCurrentIndex(index);
	return view;
}

void MainWindow::showScriptLine(const QString &location, int line)
{
	if (auto *view = showScript(location))
		view->goToLine(line);
}

void MainWindow::showScriptLocation(const ScriptLocation &location)
{
	if (auto *view = showScript(location.file))
		view->editor()->showRange(location.pos, location.length);
}

void MainWindow::showSearchPanel()
{
	m_console_dock->show();
	m_console_dock->raise();
	m_tools_stack->setCurrentWidget(m_search_panel);
}

void MainWindow::openScript(const Handle<Script> &script)
{
	auto *view = new ScriptView(m_runtime, script);
	view->setContextProvider([this](const String &path) { return pluginContext(path); });
	// A progress dialog the script opened must not outlive the run (a stopped script never closes it).
	connect(view, &ScriptView::scriptFinished, this, [this]() {
		m_script_progress.reset();
		adoptScriptLayers();
	});
	// The functions defined in the console can be called in the scripts.
	auto check_again = [view]() {
		if (view->isVisible())
			view->checkAgain();
	};
	connect(m_console, &Console::codeExecuted, view, check_again);
	connect(m_variables_panel, &VariablesPanel::consoleVariablesRemoved, view, check_again);
	connect(view, &ScriptView::startFailed, this, [this]() { m_tools_stack->setCurrentWidget(m_problems_panel); });
	connect(view, &ScriptView::problemsRequested, this, [this]() {
		m_console_dock->show();
		m_console_dock->raise();
		m_tools_stack->setCurrentWidget(m_problems_panel);
	});
	connect(view->editor(), &ScriptEditor::locationRequested, this, &MainWindow::showScriptLocation);
	connect(view->editor(), &ScriptEditor::usesFound, this, [this](const QString &name, const QVector<ScriptLocation> &uses) {
		m_search_panel->showUses(name, uses);
		showSearchPanel();
	});
	// The block of metadata was edited in the text of the script.
	connect(view, &ScriptView::metadataChanged, this, [this]() {
		refreshPropertiesCard();
		m_info_panel->refreshMetadata();
	});
	connect(view, &ScriptView::scriptSearchRequested, this, [this](const QString &text) {
		showSearchPanel();
		m_search_panel->startSearch(text);
	});
	addViewTab(view);
}

void MainWindow::openNote(const Handle<Note> &note)
{
	auto *view = new NoteView(note);
	addViewTab(view);
}

void MainWindow::openDataset(Handle<Dataset> ds)
{
	auto *view = new DatasetView(ds);

	connect(view, &DatasetView::requestAnalysis,
		this, static_cast<AnalysisView *(MainWindow::*)(Handle<DataTable>)>(&MainWindow::openAnalysis));

	connect(view, &DatasetView::datasetCreated,
		this, &MainWindow::openDataset);

	connect(view, &DatasetView::concordanceCreated,
		this, &MainWindow::openConcordance);

	addViewTab(view);
}

void MainWindow::openConcordance(Handle<Concordance> conc)
{
	auto *view = new ConcordanceView(conc);

	connect(view, &ConcordanceView::scriptRequested, this, [this, view, conc](const QString &path) {
		auto bytes = path.toUtf8();
		auto before = conc->aux_stored_count();
		if (runConcordanceScript(String(bytes.constData(), bytes.size()), conc,
		                         tr("The script did not finish: see the console. No column was added."))) {
			view->addScriptColumns((int) (conc->aux_stored_count() - before));
		}
	});

	connect(view, &ConcordanceView::openAnnotation,
		this, [this, view](const Handle<Annotation> &annot, intptr_t layer, double start, double end, bool split)
	{
		if (split)
		{
			// ── Split view: open annotation beside the concordance ──
			// The panel holds at most two views: the concordance (primary, on
			// the left) and a single annotation (on the right). Opening a match
			// updates the annotation on the right instead of ever adding a
			// third panel, even when the match comes from a different file.
			auto *panel = findPanelForView(view);
			if (!panel)
				return;

			// If the requested annotation is already the one shown on the
			// right, just navigate to the match.
			AnnotationView *av = nullptr;
			for (auto *v : panel->views())
			{
				auto *candidate = qobject_cast<AnnotationView *>(v);
				if (candidate && candidate->path() == annot->path())
				{
					av = candidate;
					break;
				}
			}

			if (!av)
			{
				// A different annotation (or none) is on the right. Close any
				// secondary view(s) first so we never exceed two panels,
				// honouring unsaved-changes prompts. Abort if the user cancels.
				while (panel->isSplit())
				{
					if (!panel->closeSecondaryView())
						return;
				}

				// Reuse the annotation if it is already open in another tab,
				// moving it into the concordance panel.
				for (int i = 0; i < m_viewer->count(); i++)
				{
					auto *other = qobject_cast<ViewPanel *>(m_viewer->widget(i));
					if (!other || other == panel)
						continue;

					for (auto *v : other->views())
					{
						auto *candidate = qobject_cast<AnnotationView *>(v);
						if (candidate && candidate->path() == annot->path())
						{
							// Detach from the other panel and move here.
							other->detachView(candidate);
							panel->addView(candidate, Qt::Horizontal);
							av = candidate;
							break;
						}
					}
					if (av) break;
				}

				if (!av)
				{
					// Otherwise create a new AnnotationView on the right.
					av = createAnnotationView(annot);
					if (av)
					{
						connect(av, &View::undoRedoChanged, this, &MainWindow::updateUndoRedoState);
						panel->addView(av, Qt::Horizontal);
					}
				}
			}

			if (av)
			{
				av->openSelection(layer, start, end);
				m_viewer->setCurrentWidget(panel);
			}
		}
		else
		{
			// ── New tab: open annotation in its own tab ──
			onDocumentRequested(annot.get());

			// Find the AnnotationView in the current tab and navigate to the match.
			if (auto *panel = currentPanel())
			{
				for (auto *v : panel->views())
				{
					if (auto *av = qobject_cast<AnnotationView *>(v))
					{
						av->openSelection(layer, start, end);
						break;
					}
				}
			}
		}
	});

	connect(view, &ConcordanceView::requestAnalysis,
		this, static_cast<AnalysisView *(MainWindow::*)(Handle<DataTable>)>(&MainWindow::openAnalysis));

	connect(view, &ConcordanceView::concordanceCreated,
		this, &MainWindow::openConcordance);

	addViewTab(view);

	// A new concordance (the result of a query, which may have taken long to run) exists only in memory: copy it for
	// crash recovery now rather than at the next tick of the recovery timer. Only unsaved changes are copied, so a
	// concordance opened from its file is left alone.
	if (m_recovery && conc->modified())
		m_recovery->update();
}

AnalysisView *MainWindow::openAnalysis(Handle<DataTable> source)
{
	auto analysis = Handle<Analysis>::make(nullptr, std::move(source));
	return openAnalysis(std::move(analysis));
}

AnalysisView *MainWindow::openAnalysis(Handle<Analysis> analysis)
{
	auto *view = new AnalysisView(std::move(analysis));
	connect(view, &AnalysisView::requestOpenSourceRow,
	        this, &MainWindow::revealSourceRow);
	connect(view, &AnalysisView::sourceColumnsAdded, this, [this](const Handle<DataTable> &source, int count) {
		for (int i = 0; i < m_viewer->count(); i++)
		{
			auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
			if (!panel) continue;
			for (auto *v : panel->views())
				if (v->document() == source.get()) { v->columnsAdded(count); return; }
		}
	});
	addViewTab(view);
	return view;
}

void MainWindow::viewScriptPlot(const ScriptPlot &plot)
{
	if (!plot.data)
		throw std::runtime_error("view(): the plot has no data");

	if (plot.is_model_plot)
	{
		// A new analysis holding the model, opened on the plot's tab. It only shows a model fitted by the script, so
		// closing it asks nothing until the user changes it.
		auto analysis = Handle<Analysis>::make(nullptr, plot.data);
		analysis->add_model(*plot.model);
		analysis->set_unmodified();
		auto *view = openAnalysis(analysis);
		QString message = view->setModelPlotSpec(0, plot.model_spec);
		if (!message.isEmpty())
			throw std::runtime_error("view(): " + message.toStdString());
		auto *w = view->modelPlotWidget(plot.model_spec.kind);
		const auto &c = plot.model_spec.custom;
		if (!c.title.isEmpty()) w->setTitle(c.title);
		if (!c.x_label.isEmpty()) w->setXLabel(c.x_label);
		if (!c.y_label.isEmpty()) w->setYLabel(c.y_label);
		if (c.x_min && c.x_max) w->setForcedXRange(*c.x_min, *c.x_max);
		if (c.y_min && c.y_max) w->setForcedYRange(*c.y_min, *c.y_max);
		view->setActiveTab(plot.model_spec.isEffects() ? AnalysisView::Page::Effects : AnalysisView::Page::Diagnostics);
		return;
	}

	// Reuse an analysis of the same data that has no model and no file (such as one opened by an earlier view()), so
	// that a script that shows several plots does not open a tab for each.
	AnalysisView *target = nullptr;
	for (int i = 0; i < m_viewer->count() && !target; i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel) continue;
		for (auto *v : panel->views())
		{
			auto *av = qobject_cast<AnalysisView *>(v);
			if (av && av->analysis()->source().get() == plot.data.get() && av->analysis()->model_count() == 0
			    && !av->analysis()->has_path())
			{
				target = av;
				m_viewer->setCurrentIndex(i);
				break;
			}
		}
	}
	if (!target)
	{
		auto analysis = Handle<Analysis>::make(nullptr, plot.data);
		analysis->set_unmodified();
		target = openAnalysis(analysis);
	}
	target->setActiveTab(AnalysisView::Page::Exploration);
	target->setExploreSpec(plot.spec);
}

void MainWindow::revealSourceRow(Handle<DataTable> source, intptr_t source_row)
{
	if (!source || source_row < 0)
		return;

	Document *doc = source.get();

	// Search every panel/view for an existing view of this DataTable. We use
	// pointer-based identity (matches onDocumentRequested's in-memory path)
	// because the source is always a live Handle.
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;

		for (auto *v : panel->views())
		{
			if (v->document() != doc)
				continue;

			m_viewer->setCurrentIndex(i);

			bool ok = false;
			if (auto *dv = qobject_cast<DatasetView *>(v))
				ok = dv->selectSourceRow((int) source_row);
			else if (auto *cv = qobject_cast<ConcordanceView *>(v))
				ok = cv->selectSourceRow((int) source_row);

			if (!ok) {
				QMessageBox::information(this, tr("Row not visible"),
					tr("The selected observation is hidden by the current filter "
					   "in the data view. Clear the filter to inspect this row."));
			}
			return;
		}
	}

	// No existing view — open a new one keyed on the concrete source type,
	// then select the row. openDataset / openConcordance schedule the new
	// tab as the current widget; the new view is the most recently added.
	if (doc->is<Dataset>()) {
		auto *ds = static_cast<Dataset *>(doc);
		openDataset(Handle<Dataset>(ds));
	}
	else if (doc->is<Concordance>()) {
		auto *conc = static_cast<Concordance *>(doc);
		openConcordance(Handle<Concordance>(conc));
	}
	else {
		return;  // Unknown source type — nothing to open.
	}

	auto *panel = qobject_cast<ViewPanel *>(m_viewer->currentWidget());
	if (!panel) return;
	for (auto *v : panel->views()) {
		if (auto *dv = qobject_cast<DatasetView *>(v))
			dv->selectSourceRow((int) source_row);
		else if (auto *cv = qobject_cast<ConcordanceView *>(v))
			cv->selectSourceRow((int) source_row);
	}
}

AnnotationView *MainWindow::createAnnotationView(const Handle<Annotation> &annot)
{
	auto label = annot->label();
	auto qlabel = QString::fromUtf8(label.data(), (int) label.size());

	statusBar()->showMessage(tr("Loading %1...").arg(qlabel));
	m_progress_bar->setValue(0);
	m_progress_bar->setVisible(true);
	QApplication::setOverrideCursor(Qt::WaitCursor);
	QApplication::processEvents();

	ScopedConnection conn1 = Sound::start_loading.connect([this](const String &, const String &, int max) {
		m_progress_bar->setMaximum(max);
		QApplication::processEvents();
	});

	ScopedConnection conn2 = Sound::update_loading.connect([this](int value) {
		m_progress_bar->setValue(value);
		QApplication::processEvents();
	});

	// The view reads the annotation (and its sound) when it is created, which fails if a file is missing or cannot be
	// read. Report the error instead of letting the exception escape into Qt's event loop, which would terminate the
	// application. conn1/conn2 disconnect automatically when they leave scope.
	AnnotationView *view = nullptr;
	try
	{
		view = new AnnotationView(annot);
	}
	catch (std::exception &e)
	{
		QApplication::restoreOverrideCursor();
		m_progress_bar->setVisible(false);
		statusBar()->clearMessage();
		auto &path = annot->path();
		QMessageBox::critical(this, tr("Cannot open annotation"),
			tr("Could not open \"%1\":\n%2").arg(QString::fromUtf8(path.data(), (int) path.size()),
			                                       QString::fromUtf8(e.what())));
		return nullptr;
	}

	QApplication::restoreOverrideCursor();
	m_progress_bar->setVisible(false);
	statusBar()->showMessage(tr("Opened: %1").arg(qlabel), 2000);

	connectSoundView(view);

	// "Save as": show the new annotation in place of this view. Deferred, because the view is still running saveAs()
	// when it emits the signal.
	connect(view, &AnnotationView::extractLayersRequested, this, [this](Annotation *annot, intptr_t layer) {
		std::vector<intptr_t> preselect;
		if (layer >= 0) preselect.push_back(layer);
		m_file_manager->extractLayers(annot, preselect);
	});
	connect(view, &AnnotationView::savedAs, this, [this, view](const Handle<Annotation> &copy) {
		QTimer::singleShot(0, this, [this, view, copy]() { replaceAnnotationView(view, copy); });
	});

	// A concordance the view made (the labels of a layer that do not follow a coding protocol).
	connect(view, &AnnotationView::concordanceBuilt, this,
	        [this](const Handle<Query> &query, const Handle<Concordance> &conc) {
		// The comparison of two layers has no query: the last query of the user stays available.
		if (query) setLastQuery(query);
		openConcordance(conc);
		statusBar()->showMessage(tr("Found %1 match(es)").arg((int) conc->row_count()), 3000);
	});

	// Opened without a sound: the view offers to bind one, and is reopened with it.
	if (!view->hasSound())
	{
		connect(view, &SoundView::bindSoundRequested, this, [this, view]() {
			auto annot = view->annotation();
			if (annot && bindSound(annot.get()))
				reopenWithSound(annot.get());
		});
	}

	return view;
}

ViewPanel *MainWindow::findPanelForView(View *view) const
{
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;

		for (auto *v : panel->views())
		{
			if (v == view)
				return panel;
		}
	}
	return nullptr;
}

ViewPanel *MainWindow::currentPanel() const
{
	return qobject_cast<ViewPanel *>(m_viewer->currentWidget());
}

View *MainWindow::currentView() const
{
	auto *panel = currentPanel();
	return panel ? panel->activeView() : nullptr;
}


// ---------------------------------------------------------
//  View-level actions (forwarded to active view)
// ---------------------------------------------------------

void MainWindow::onSaveCurrentView()
{
	if (auto *v = currentView())
		v->save();
}

void MainWindow::onExecuteCurrentView()
{
	if (auto *v = currentView())
		v->execute();
}

void MainWindow::onEscapeCurrentView()
{
	if (auto *v = currentView())
		v->escape();
}

void MainWindow::onFind()
{
	if (auto *v = currentView())
		v->find();
}

void MainWindow::onReplace()
{
	if (auto *v = currentView())
		v->replace();
}


// ---------------------------------------------------------
//  Window geometry persistence
// ---------------------------------------------------------

void MainWindow::saveWindowState()
{
	auto save = [](const char *name, const QByteArray &value) {
		Settings::set_value(String("mainwindow"), String(name), String(value.toBase64().constData()));
	};
	save("geometry", QMainWindow::saveGeometry());
	save("state", QMainWindow::saveState());
}

void MainWindow::restoreWindowState()
{
	auto load = [](const char *name) {
		auto value = Settings::value_or(String("mainwindow"), String(name), String());
		return QByteArray::fromBase64(QByteArray(value.data(), qsizetype(value.size())));
	};
	auto geometry = load("geometry");
	auto state = load("state");

	if (!geometry.isEmpty())
		QMainWindow::restoreGeometry(geometry);
	if (!state.isEmpty())
		QMainWindow::restoreState(state);
}


// ---------------------------------------------------------
//  Scripting shell functions
// ---------------------------------------------------------

void MainWindow::setShellFunctions()
{
	using namespace bindings;
	auto &rt = m_runtime;

	auto qstr = [](const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); };

	// ── Figures of sounds and annotations ──
	registerSignalFigureFunctions(rt);

	// ── Plots of data and models: plot(), view(), export_figure() ──
	registerPlotFunctions(rt, [this](const ScriptPlot &plot) { viewScriptPlot(plot); });

	// ── Message dialogs ──

	rt.add_function("warning", [this, qstr](const String &msg) {
		QMessageBox::warning(this, tr("Warning"), qstr(msg));
	});
	rt.add_function("warning", [this, qstr](const String &msg, const String &title) {
		QMessageBox::warning(this, qstr(title), qstr(msg));
	});
	rt.add_function("alert", [this, qstr](const String &msg) {
		QMessageBox::critical(this, tr("Error"), qstr(msg));
	});
	rt.add_function("alert", [this, qstr](const String &msg, const String &title) {
		QMessageBox::critical(this, qstr(title), qstr(msg));
	});
	rt.add_function("info", [this, qstr](const String &msg) {
		QMessageBox::information(this, tr("Information"), qstr(msg));
	});
	rt.add_function("info", [this, qstr](const String &msg, const String &title) {
		QMessageBox::information(this, qstr(title), qstr(msg));
	});
	rt.add_function("ask", [this, qstr](const String &msg) -> bool {
		auto answer = QMessageBox::question(this, tr("Question"), qstr(msg),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		return (answer == QMessageBox::Yes);
	});
	rt.add_function("ask", [this, qstr](const String &msg, const String &title) -> bool {
		auto answer = QMessageBox::question(this, qstr(title), qstr(msg),
			QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
		return (answer == QMessageBox::Yes);
	});

	// ── File dialogs ──

	rt.add_function("open_file_dialog", [this, qstr](const String &msg) -> Variant {
		auto path = getOpenFileName(this, qstr(msg));
		if (path.isEmpty()) return Variant();
		return Variant::make(String(path.toUtf8().constData()));
	});
	rt.add_function("open_files_dialog", [this, qstr](const String &msg) -> Variant {
		auto paths = getOpenFileNames(this, qstr(msg));
		if (paths.isEmpty()) return Variant();
		paths.sort();
		List result;
		for (auto &p : paths) {
			result.append(Variant::make(String(p.toUtf8().constData())));
		}
		return Variant::make(result);
	});
	rt.add_function("open_directory_dialog", [this, qstr](const String &msg) -> Variant {
		auto path = getExistingDirectory(this, qstr(msg));
		if (path.isEmpty()) return Variant();
		return Variant::make(String(path.toUtf8().constData()));
	});
	rt.add_function("save_file_dialog", [this, qstr](const String &msg) -> Variant {
		auto path = getSaveFileName(this, qstr(msg));
		if (path.isEmpty()) return Variant();
		return Variant::make(String(path.toUtf8().constData()));
	});
	rt.add_function("get_input",
	                [this, qstr](const String &label, const String &title, const String &value) -> Variant {
		bool ok;
		auto result = QInputDialog::getText(this, qstr(title), qstr(label),
			QLineEdit::Normal, qstr(value), &ok);
		if (!ok) return Variant();
		return Variant::make(String(result.toUtf8().constData()));
	});

	// ── Progress dialog ──

	rt.add_function("create_progress_dialog",
	                [this, qstr](const String &msg, const String &title, intptr_t count) {
		if (count <= 0) {
			QMessageBox::warning(this, tr("Invalid value"),
				tr("Count value must be positive in progress dialog"));
		}
		else
		{
			m_script_progress = std::make_unique<QProgressDialog>(
				qstr(msg), tr("Cancel"), 0, (int) count, this);
			m_script_progress->setWindowTitle(qstr(title));
			m_script_progress->setWindowModality(Qt::ApplicationModal);
		}
	});
	rt.add_function("update_progress_dialog", [this](intptr_t value) -> Variant {
		if (!m_script_progress) return Variant();
		if (value <= 0 || value > m_script_progress->maximum())
		{
			QMessageBox::warning(this, tr("Invalid value"),
				tr("Value out of range in progress dialog"));
			m_script_progress.reset();
			return Variant();
		}
		m_script_progress->setValue((int) value);
		if (m_script_progress->wasCanceled() || value >= m_script_progress->maximum()) {
			m_script_progress.reset();
			return Variant::make(false);
		}
		return Variant::make(true);
	});

	// ── View text ──

	rt.add_function("view_text", [this, qstr](Isolate &iso, const String &path, const String &title) {
		auto content = guarded(iso, [&] { return File::read_all(path); });

		// Smoke mode: a modal dialog would hang the run, since nobody can close it offscreen.
		if (std::getenv("PHON_GUI_SMOKE"))
		{
			std::fprintf(stderr, "[view_text] %s\n%s\n", title.data(), content.data());
			return;
		}

		auto *dlg = new QDialog(this);
		dlg->setWindowTitle(qstr(title));
		dlg->resize(600, 400);
		auto *layout = new QVBoxLayout(dlg);
		auto *text_edit = new QPlainTextEdit(dlg);
		text_edit->setReadOnly(true);
		text_edit->setPlainText(qstr(content));
		layout->addWidget(text_edit);
		auto *close_btn = new QPushButton(tr("Close"), dlg);
		layout->addWidget(close_btn, 0, Qt::AlignRight);
		connect(close_btn, &QPushButton::clicked, dlg, &QDialog::accept);
		dlg->exec();
		delete dlg;
	});

	// ── Browser ──

	rt.add_function("launch_browser", [qstr](const String &url) {
		QDesktopServices::openUrl(QUrl(qstr(url)));
	});

	// ── Plugin queries ──

	// A plugin is named by its id or its display name, whether it is a system or a user plugin.
	Plugin::initialize(rt);
	rt.add_function("get_plugin_version", [this](const String &name) -> Variant {
		auto *plugin = findPlugin(name);
		if (plugin) return Variant::make(plugin->version());
		return Variant();
	});
	rt.add_function("get_plugin_resource", [this](const String &plugin_name, const String &name) -> String {
		auto *plugin = findPlugin(plugin_name);
		if (!plugin) throw error("No plugin named \"%\" is loaded", plugin_name);
		return plugin->get_resource(name);
	});
	rt.add_function("get_plugin_directory", [this](const String &plugin_name) -> String {
		auto *plugin = findPlugin(plugin_name);
		if (!plugin) throw error("No plugin named \"%\" is loaded", plugin_name);
		return plugin->path();
	});

	// ── View-level queries ──

	rt.add_function("get_current_sound", [this]() -> Variant {
		auto *view = currentView();
		if (auto *sv = qobject_cast<SoundView *>(view); sv && sv->hasSound()) {
			return Variant::make(sv->sound());
		}
		return Variant();
	});
	rt.add_function("get_current_annotation", [this]() -> Variant {
		auto *view = currentView();
		if (auto *av = qobject_cast<AnnotationView *>(view)) {
			return Variant::make(av->annotation());
		}
		return Variant();
	});
	rt.add_function("get_visible_channels", [this]() -> List {
		List result;
		auto *view = currentView();
		if (auto *sv = qobject_cast<SoundView *>(view)) {
			for (int ch : sv->visibleChannels()) {
				result.append(Variant::make<int64_t>(ch));
			}
		}
		return result;
	});
	rt.add_function("get_window_duration", [this]() -> double {
		auto *view = currentView();
		if (auto *sv = qobject_cast<SoundView *>(view)) {
			return sv->timeModel()->windowDuration();
		}
		return 0.0;
	});
	rt.add_function("get_selection_duration", [this]() -> double {
		auto *view = currentView();
		if (auto *sv = qobject_cast<SoundView *>(view)) {
			auto *model = sv->timeModel();
			if (model->hasSpanSelection()) {
				return model->selectionEnd() - model->selectionStart();
			}
		}
		return 0.0;
	});

	// play(snd [, t1, t2] [, options]): play a sound, or the stretch from t1 to t2. A new call stops the sound that is
	// playing. It returns at once, unless the option "wait" is true: it then returns when the sound ends (the window
	// stays responsive).
	auto script_player = std::make_shared<std::unique_ptr<AudioPlayer>>();
	auto play = [script_player](Isolate &iso, Sound &sound, double t1, double t2, const Table *options) {
		bool wait = false;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String name = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (name == "wait")
				{
					if (!v.is_bool()) iso.raise(String("[Type error] play: \"wait\" must be true or false"), 0);
					wait = v.to<bool>();
				}
				else iso.raise(String::format("[Value error] play options: unknown key \"%s\". Supported key: \"wait\".", name.data()), 0);
			}
		}
		bindings::guarded(iso, [&] {
			sound.open();
			if (t2 < 0) t2 = sound.duration();
			if (!(t1 >= 0 && t2 >= t1 && t2 <= sound.duration()))
				throw error("play: the times must satisfy 0 <= t1 <= t2 <= % (the duration)", sound.duration());
			auto &player = *script_player;
			if (player) player->stop();
			player = std::make_unique<AudioPlayer>(Handle<Sound>(&sound));
			player->play(t1, t2);
			if (player->has_error()) player->raise_error();
			while (wait && player->running())
			{
				QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
				QThread::msleep(10);
			}
			return 0;
		});
	};
	rt.add_function("play", [play](Isolate &iso, Sound &sound) { play(iso, sound, 0, -1, nullptr); });
	rt.add_function("play", [play](Isolate &iso, Sound &sound, const Table &options) { play(iso, sound, 0, -1, &options); });
	rt.add_function("play", [play](Isolate &iso, Sound &sound, double t1, double t2) { play(iso, sound, t1, t2, nullptr); });
	rt.add_function("play", [play](Isolate &iso, Sound &sound, double t1, double t2, const Table &options) {
		play(iso, sound, t1, t2, &options);
	});

	// get_selection(): the selection of the current sound or annotation view, as [start, end] (the same time twice
	// for a click), or null if there is none. get_window(): the visible stretch, as [start, end], or null.
	auto time_pair = [](double a, double b) {
		List l;
		l.append(Variant::make(a));
		l.append(Variant::make(b));
		return Variant::make(l);
	};
	rt.add_function("get_selection", [this, time_pair]() -> Variant {
		if (auto *sv = qobject_cast<SoundView *>(currentView())) {
			auto *model = sv->timeModel();
			if (model->hasSelection()) return time_pair(model->selectionStart(), model->selectionEnd());
		}
		return Variant();
	});
	rt.add_function("get_window", [this, time_pair]() -> Variant {
		if (auto *sv = qobject_cast<SoundView *>(currentView())) {
			auto *model = sv->timeModel();
			return time_pair(model->windowStart(), model->windowEnd());
		}
		return Variant();
	});
	// set_selection(t1, t2): select a stretch in the current view, and show it if it is outside the window.
	rt.add_function("set_selection", [this](Isolate &iso, double t1, double t2) {
		bindings::guarded(iso, [&] {
			auto *sv = qobject_cast<SoundView *>(currentView());
			if (!sv) throw error("set_selection: the current view does not show a sound or an annotation");
			auto *model = sv->timeModel();
			if (!(t1 >= 0 && t2 >= t1 && t2 <= model->duration()))
				throw error("set_selection: the times must satisfy 0 <= t1 <= t2 <= % (the duration)", model->duration());
			if (t1 < model->windowStart() || t2 > model->windowEnd())
			{
				double win = std::min(model->duration(), std::max(model->windowDuration(), (t2 - t1) * 1.5));
				double start = std::clamp((t1 + t2) / 2 - win / 2, 0.0, model->duration() - win);
				model->setViewport(start, start + win);
			}
			model->setSelection(t1, t2);
			return 0;
		});
	});
	// get_current_layer(): the number of the layer that has the focus in the current annotation view, or null.
	rt.add_function("get_current_layer", [this]() -> Variant {
		if (auto *av = qobject_cast<AnnotationView *>(currentView())) {
			int k = av->focusedLayerIndex();
			if (k >= 0) return Variant::make(intptr_t(k + 1));
		}
		return Variant();
	});
	// get_selected_event(): the event selected in the focused layer of the current annotation view, as a Table with
	// "layer" and "event" (numbers from 1), "start", "end" and "text", or null.
	rt.add_function("get_selected_event", [this]() -> Variant {
		auto *av = qobject_cast<AnnotationView *>(currentView());
		AnnotationView::SelectedEvent e;
		if (!av || !av->selectedEvent(e)) return Variant();
		auto key = [](const char *k) { return Variant::make(String(k)); };
		auto bytes = e.text.toUtf8();
		Table t;
		t.set(key("layer"), Variant::make(intptr_t(e.layer + 1)));
		t.set(key("event"), Variant::make(intptr_t(e.index + 1)));
		t.set(key("start"), Variant::make(e.start));
		t.set(key("end"), Variant::make(e.end));
		t.set(key("text"), Variant::make(String(bytes.constData(), bytes.size())));
		return Variant::make(t);
	});
	// view(doc [, options]): open a document in a view, as a double click in the file manager.
	// Options for a sound or an annotation: "t1" and "t2" (the stretch to show and select) and, for an annotation,
	// "layer" (by number or name: the layer to focus).
	auto view_document = [this](Isolate &iso, Document &doc, const Table *options) {
		Variant layer;
		double t1 = -1, t2 = -1;
		if (options)
		{
			List keys = options->keys();
			for (intptr_t n = 1; n <= keys.size(); n++)
			{
				auto k = keys.get(n);
				String name = k.is<String>() ? k.to<String>() : String("?");
				auto v = options->get(k);
				if (name == "layer") layer = v;
				else if (name == "t1" || name == "t2")
				{
					if (!v.is_number()) iso.raise(String::format("[Type error] view: \"%s\" must be a number", name.data()), 0);
					(name == "t1" ? t1 : t2) = v.to<double>();
				}
				else iso.raise(String::format("[Value error] view options: unknown key \"%s\". Supported keys: \"layer\", \"t1\", \"t2\".", name.data()), 0);
			}
		}
		if ((t1 < 0) != (t2 < 0)) iso.raise(String("[Value error] view: give both \"t1\" and \"t2\""), 0);
		// The result of a query or of create_concordance() is in no folder until it is saved.
		if (!doc.parent() && !Project::get()->is_temp_concordance(doc))
			iso.raise(String("[Value error] view: the document is not in the project (see phon.project.add_file)"), 0);
		intptr_t k = -1;
		if (!layer.is_null())
		{
			auto *annot = dynamic_cast<Annotation *>(&doc);
			if (!annot) iso.raise(String("[Value error] view: \"layer\" applies to an annotation"), 0);
			annot->open();
			k = script_layer_index(iso, *annot, layer);
		}
		onDocumentRequested(&doc);
		if (t1 < 0 && k < 0) return;
		auto *sv = qobject_cast<SoundView *>(currentView());
		if (!sv) return;
		auto *model = sv->timeModel();
		if (t1 < 0) { t1 = model->windowStart(); t2 = model->windowEnd(); }
		if (!(t2 >= t1 && t2 <= model->duration()))
			iso.raise(String::format("[Value error] view: the times must satisfy 0 <= t1 <= t2 <= %g (the duration)", model->duration()), 0);
		if (auto *av = qobject_cast<AnnotationView *>(sv); av && k >= 0)
		{
			av->openSelection(k, t1, t2);
		}
		else
		{
			double win = std::min(model->duration(), std::max(t2 - t1, 1.0) * 1.5);
			double start = std::clamp((t1 + t2) / 2 - win / 2, 0.0, model->duration() - win);
			model->setViewport(start, start + win);
			model->setSelection(t1, t2);
		}
	};
	rt.add_function("view", [view_document](Isolate &iso, Document &doc) { view_document(iso, doc, nullptr); });
	rt.add_function("view", [view_document](Isolate &iso, Document &doc, const Table &options) { view_document(iso, doc, &options); });

	// ── User dialog ──
	//
	// Returns a Table of the named widget values if the user accepted, null
	// otherwise. The String overload evaluates the script string to a Table
	// specification first (legacy JSON-string call style).

	rt.add_function("create_dialog", [this](Isolate &iso, const String &spec) -> Variant {
		return guarded(iso, [&]() -> Variant {
			UserDialog dlg(this, m_runtime, spec);
			// Smoke mode: accept immediately with the defaults — a modal
			// event loop cannot be driven (or broken) offscreen, except by steps (ui_steps.hpp).
			if (std::getenv("PHON_GUI_SMOKE") && !std::getenv("PHON_GUI_STEPS")) {
				return dlg.getResult();
			}
			if (dlg.exec() == QDialog::Accepted) {
				return dlg.getResult();
			}
			return Variant();
		});
	});
	rt.add_function("create_dialog", [this](Isolate &iso, const Table &spec) -> Variant {
		return guarded(iso, [&]() -> Variant {
			UserDialog dlg(this, m_runtime, spec);
			if (std::getenv("PHON_GUI_SMOKE") && !std::getenv("PHON_GUI_STEPS")) {
				return dlg.getResult();
			}
			if (dlg.exec() == QDialog::Accepted) {
				return dlg.getResult();
			}
			return Variant();
		});
	});

	// ── phon members ──
	//
	// The `phon` namespace is a Table (roadmap E2): members are first-class
	// function values registered under internal generic names.

	rt.add_function("__phon_get_version", []() -> String {
		return String(utils::get_version());
	});
	rt.add_function("__phon_get_date", []() -> String {
		return String(utils::get_date());
	});
	rt.add_function("__phon_get_supported_sound_formats", []() -> List {
		List sounds;
		for (auto &s : Sound::supported_sound_format_names()) {
			sounds.append(Variant::make(s));
		}
		return sounds;
	});
	rt.add_function("__phon_close_current_view", [this]() {
		int idx = m_viewer->currentIndex();
		if (idx >= 0) {
			destroyTab(idx);
		}
	});

	auto key = [](const char *k) { return Variant::make(String(k)); };
	auto phon = rt.get_global("phon").to<Table>();
	phon.set(key("get_version"), rt.get_function("__phon_get_version"));
	phon.set(key("get_date"), rt.get_function("__phon_get_date"));
	phon.set(key("get_supported_sound_formats"), rt.get_function("__phon_get_supported_sound_formats"));
	phon.set(key("close_current_view"), rt.get_function("__phon_close_current_view"));
	rt.add_global("phon", Variant::make(phon));
}


// ---------------------------------------------------------
//  Praat integration
// ---------------------------------------------------------

void MainWindow::setupPraat()
{
	String praat_path;
	try {
		praat_path = Settings::get_string("praat_path");
	} catch (...) {}

	// If no path is configured, try the platform default.
	if (praat_path.empty())
	{
#if defined(Q_OS_WIN)
		String default_path("C:\\Program Files\\Praat.exe");
#elif defined(Q_OS_MAC)
		String default_path("/Applications/Praat.app/Contents/MacOS/Praat");
#else
		String default_path("/usr/bin/praat");
#endif
		if (filesystem::exists(default_path))
		{
			praat_path = default_path;
			Settings::set_value("praat_path", praat_path);
		}
	}

	if (praat_path.empty())
	{
		praat::send_script = nullptr;
		praat::open_files = nullptr;
		return;
	}

	auto qpath = QString::fromUtf8(praat_path.data(), (int) praat_path.size());

#if defined(Q_OS_MAC)
	// On macOS, send_script must route Praat's --send invocation through
	// /usr/bin/open rather than calling the binary inside
	// Praat.app/Contents/MacOS/ directly.
	//
	// --send is Praat's documented IPC mechanism — the in-binary replacement
	// for the sendpraat tool, needed because sendpraat's X11 implementation
	// does not work under Wayland. On macOS, --send forwards the script to
	// a running Praat instance via Apple Events.
	//
	// Invoking the raw binary bypasses Launch Services. The spawned Praat
	// process is not properly registered, and the --send Apple-Event
	// forwarding silently fails: the running Praat still receives enough
	// activation traffic to come to the front, but the script payload never
	// reaches it. The unregistered helper process flashes briefly in the
	// Dock and exits. This matches the reported symptom ("another instance
	// is briefly opened and closed in the Finder, files are not sent").
	//
	// Routing through `open -n -a <bundle> --args --send <script>` fixes
	// this:
	//
	//   * -n forces Launch Services to spawn a new Praat process even when
	//     one is already running. This is required: without -n, `open`
	//     would silently activate the existing instance and drop --args, so
	//     --send would never be seen on a command line.
	//
	//   * The newly spawned process is properly LS-registered, so its
	//     --send handler can forward the script via Apple Events to the
	//     running Praat, then exit.
	//
	//   * When Praat is not running, the new process simply becomes the
	//     primary instance and executes the script itself, with Launch
	//     Services giving it correct window-server focus (also fixing the
	//     reported "Praat doesn't get focused" symptom on first launch).
	//
	// The helper process still flashes briefly in the Dock when Praat is
	// already running — that is Praat's own --send design, not something we
	// can eliminate from this side without abandoning --send entirely.
	QString bundle;
	{
		// Derive the .app bundle from the configured binary path. The
		// preferences dialog asks the user for the Praat executable, which on
		// a standard install is .../Praat.app/Contents/MacOS/Praat — strip
		// from /Contents/MacOS/ onward and keep the ".app" suffix.
		const QString marker = QStringLiteral(".app/Contents/MacOS/");
		int idx = qpath.indexOf(marker);
		if (idx >= 0)
			bundle = qpath.left(idx + 4);
	}

	if (!bundle.isEmpty())
	{
		praat::send_script = [bundle](const String &script_path) {
			auto qscript = QString::fromUtf8(script_path.data(), (int) script_path.size());
			QStringList args;
			args << QStringLiteral("-n")
			     << QStringLiteral("-a") << bundle
			     << QStringLiteral("--args")
			     << QStringLiteral("--send") << qscript;
			QProcess::startDetached(QStringLiteral("/usr/bin/open"), args);
		};
	}
	else
	{
		// Fallback for non-bundle configurations (e.g. a locally built
		// praat binary not installed as an .app). Direct invocation is the
		// only option; users on this path will still see the original
		// behaviour, but it is an uncommon configuration.
		praat::send_script = [qpath](const String &script_path) {
			auto qscript = QString::fromUtf8(script_path.data(), (int) script_path.size());
			QProcess::startDetached(qpath, {QStringLiteral("--send"), qscript});
		};
	}
#else
	praat::send_script = [qpath](const String &script_path) {
		auto qscript = QString::fromUtf8(script_path.data(), (int) script_path.size());
		QProcess::startDetached(qpath, {QStringLiteral("--send"), qscript});
	};
#endif

	// open_files is currently a legacy callback that is wired but never called
	// — all three "Open in Praat" context menus (sound, annotation, concordance)
	// go through the high-level commands open_sound / open_textgrid / open_at_time,
	// which build a Praat script and route it through send_script above. The
	// callback is kept for now for API stability; if it ever becomes live, its
	// implementation should be migrated to a script + send_script, matching the
	// pattern of the high-level commands (and sharing the macOS Launch-Services
	// fix above for free).
	praat::open_files = [qpath](const std::vector<String> &paths) {
		QStringList args;
		args << QStringLiteral("--open");
		for (auto &p : paths)
			args << QString::fromUtf8(p.data(), (int) p.size());
		QProcess::startDetached(qpath, args);
	};
}


// ---------------------------------------------------------
//  Plugin support
// ---------------------------------------------------------

void MainWindow::postInitialize()
{
	// Keep copies of unsaved work from now on (crash recovery).
	m_recovery = new RecoveryManager(this);

	// Register scripting functions before loading plugins, so plugin
	// scripts can call GUI functions like info(), warning(), etc.
	setShellFunctions();

	// speech_analysis.phon calls natives registered by setShellFunctions()
	// (get_current_sound & co.); the engine resolves names at compile time,
	// so it can only be loaded once the window's natives exist.
	run_script(m_runtime, speech_analysis);

	// Set up Praat integration (praat --send / praat --open).
	setupPraat();

	// Install the whisper/ggml log sink. Routes all diagnostic output to the OutputPanel
	// when the "whisper_log" setting is true; drops silently otherwise. Installed here
	// (not in the worker) so that whisper is silent from the first model load onward,
	// without a startup window where logs could leak to stderr. The sink lambda runs on
	// the worker thread when whisper is in flight, so the QWidget update is marshaled to
	// the GUI thread via a queued invokeMethod.
	updateWhisperLog();
	Transcriber::set_log_sink([](const String &msg) {
		if (!s_whisper_log.load(std::memory_order_relaxed)) return;

		auto *panel = OutputPanel::instance();
		if (!panel) return;

		QString qs = QString::fromUtf8(msg.data(), (int) msg.size());
		QMetaObject::invokeMethod(panel, [panel, qs]() {
			panel->appendText(qs);
		}, Qt::QueuedConnection);
	});

	// Load plugins (a user plugin replaces a system plugin with the same id), then run the startup scripts: system
	// ones first, then the user's.
	auto resources_dir = Settings::resources_directory();
	auto user_dir = Settings::settings_directory();
	createPluginManager({ filesystem::join(resources_dir, "Plugins"), filesystem::join(user_dir, "Plugins") });
	m_plugin_sources = std::make_unique<PluginSources>(m_runtime, filesystem::join(user_dir, "Plugins"));
	m_plugin_manager->load_all();
	statusBar()->showMessage(tr("Ready"), 2000);
	createPluginUpdater(filesystem::join(user_dir, "Plugins"));
	forgetUninstalledPlugins();
	runStartupScripts(resources_dir);
	runStartupScripts(user_dir);
	m_variables_panel->ignoreConsoleVariables();

	// Open the most recent project, then offer the unsaved changes kept by a session that crashed, once the window is
	// shown.
#if PHON_MACOS
	// The files dropped on the icon to start the application arrive as events shortly after the event loop starts: wait
	// for them, so that they are not added to the project of the previous session.
	QTimer::singleShot(200, this, [this]() {
		autoloadRecentProject();
		offerRecovery();
	});
#else
	autoloadRecentProject();
	QTimer::singleShot(0, this, &MainWindow::offerRecovery);
#endif

	// New versions of the installed plugins, at most once a day per plugin, in the background. Never in the offscreen
	// smoke tests, which must not reach the network.
	if (Settings::get_boolean("check_plugin_updates") && !std::getenv("PHON_GUI_SMOKE")) {
		QTimer::singleShot(5000, this, [this]() {
			if (m_plugin_updater) m_plugin_updater->checkForUpdates(false);
		});
	}

	if (Settings::get_boolean("check_for_updates")) {
		// Delay the check so the window finishes painting before the network request starts.
		QTimer::singleShot(3000, this, [this]() { checkForUpdates(true); });
	}
}

void MainWindow::autoloadRecentProject()
{
	// Files given at startup (command line, "Open with", drop on the icon) should not land in the project of the
	// previous session.
	if (m_paths_queued || !Settings::get_boolean("autoload"))
		return;

	try
	{
		auto lst = Settings::get_list("recent_projects");
		if (!lst.empty())
		{
			auto path = lst.get(1).to<String>();
			Project::get()->open(path);
			m_file_manager->refresh();
			updateRecentProjects(path);
			updateWindowTitle();
			statusBar()->showMessage(tr("Loaded recent project"), 3000);
		}
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Error"),
			tr("Could not open most recent project: %1").arg(e.what()));
	}

	// Restore views that were open in the previous session.
	if (Settings::get_boolean("restore_views"))
	{
		try
		{
			auto views = Settings::get_list("recent_views");
			for (intptr_t vi = 1; vi <= views.size(); vi++)
			{
				auto path = views.get(vi).to<String>();
				auto vfile = Project::get()->get(path);
				if (vfile)
					onDocumentRequested(vfile.get());
			}
			auto sel = Settings::get_int("selected_view");
			if (sel >= 0 && sel < m_viewer->count())
				m_viewer->setCurrentIndex(sel);
		}
		catch (...)
		{
			// No saved views or stale paths — silently ignore.
		}
	}
}

void MainWindow::notePluginMessage(const QString &msg)
{
	if (auto *panel = OutputPanel::instance())
		panel->appendText(msg + QLatin1Char('\n'));
	std::fprintf(stderr, "[plugin] %s\n", msg.toUtf8().constData());
}

void MainWindow::reportPluginError(const QString &msg)
{
	// Modal dialogs hang the offscreen smoke (nested event loop); report on stderr there instead.
	if (std::getenv("PHON_GUI_SMOKE"))
	{
		std::fprintf(stderr, "[plugin error] %s\n", msg.toUtf8().constData());
		return;
	}
	QMessageBox::critical(this, tr("Plugin initialization failed"), msg);
}

void MainWindow::createPluginManager(std::vector<String> dirs)
{
	PluginManager::Callbacks callbacks;

	callbacks.loaded = [this](Plugin &plugin) {
		updatePluginNotices();
		if (!plugin.has_entries())
			return;
		auto *menu = buildPluginMenu(&plugin);
		// Insert the plugin submenu before the separator that divides
		// plugins from the built-in actions (Run script, Install, etc.).
		m_plugin_actions[&plugin] = m_tools_menu->insertMenu(m_plugin_separator, menu);
	};

	callbacks.unloading = [this](Plugin &plugin) {
		for (auto &entry : plugin.actions())
			removePluginCommand(plugin.command_id(entry));
		for (size_t i = 0; i < size_t(plugin.protocols().size()); i++)
			removePluginCommand(plugin.protocol_command_id(i));
		auto it = m_plugin_actions.find(&plugin);
		if (it != m_plugin_actions.end())
		{
			m_tools_menu->removeAction(it->second);
			if (auto *menu = it->second->menu())
				menu->deleteLater();
			m_plugin_actions.erase(it);
		}
	};

	// A plugin written for a newer Phonometrica: say so without a dialog, so that a plugin can never block startup,
	// and leave a disabled entry in the menu so that the user can see why it is missing.
	callbacks.refused = [this](const String &path, const Plugin::Manifest &manifest, const String &msg) {
		auto qmsg = QString::fromUtf8(msg.data(), (int) msg.size());
		if (auto *panel = OutputPanel::instance())
			panel->appendText(qmsg + QLatin1Char('\n'));
		std::fprintf(stderr, "[plugin] %s\n", msg.data());
		auto label = QString::fromUtf8(manifest.name.data(), (int) manifest.name.size());
		auto required = QString::fromUtf8(manifest.min_version.data(), (int) manifest.min_version.size());
		addPluginNotice(path, tr("%1 (needs Phonometrica %2)").arg(label, required), qmsg);
	};

	// A plugin that failed to load: the error, and a disabled entry, so that it can be fixed and reloaded.
	callbacks.failed = [this](const String &path, const String &name, const String &msg) {
		auto qmsg = QString::fromUtf8(msg.data(), (int) msg.size());
		auto label = QString::fromUtf8(name.data(), (int) name.size());
		addPluginNotice(path, tr("%1 (failed to load)").arg(label), qmsg);
		reportPluginError(qmsg);
	};

	// Two plugins define the same function: the user cannot do much about it, so a message in the tab Output is enough.
	callbacks.conflict = [this](const String &msg) {
		notePluginMessage(QString::fromUtf8(msg.data(), (int) msg.size()));
	};

	PluginCommands::instance().setConditions([window = QPointer<MainWindow>(this)](const String &name) {
		return !window || window->pluginCondition(name);
	});

	m_plugin_manager = std::make_unique<PluginManager>(m_runtime, std::move(callbacks));
	m_plugin_manager->set_directories(std::move(dirs));

	ScriptWorkspace::instance().setPlugins([window = QPointer<MainWindow>(this)]() {
		ScriptWorkspace::Plugins result;
		if (!window)
			return result;
		for (auto &plugin : window->plugins())
		{
			const String path = plugin->path(), label = plugin->label();
			const QString folder = QFileInfo(QString::fromUtf8(path.data(), (int) path.size())).canonicalFilePath();
			if (!folder.isEmpty())
				result.emplace_back(std::string(label.data(), size_t(label.size())), folder.toStdString());
		}
		return result;
	});
}

void MainWindow::addPluginNotice(const String &path, const QString &text, const QString &tooltip)
{
	auto *action = new QAction(text, m_tools_menu);
	action->setEnabled(false);
	action->setToolTip(tooltip);
	m_tools_menu->insertAction(m_plugin_separator, action);
	m_plugin_notices.emplace_back(path, action);
}

void MainWindow::updatePluginNotices()
{
	auto unloaded = m_plugin_manager->unloaded();
	std::erase_if(m_plugin_notices, [&](auto &notice) {
		if (std::any_of(unloaded.begin(), unloaded.end(), [&](auto &u) { return u.path == notice.first; }))
			return false;
		m_tools_menu->removeAction(notice.second);
		notice.second->deleteLater();
		return true;
	});
}

void MainWindow::onReloadPlugins()
{
	if (!m_plugin_manager)
		return;

	for (auto &[path, action] : m_plugin_notices)
	{
		m_tools_menu->removeAction(action);
		action->deleteLater();
	}
	m_plugin_notices.clear();

	statusBar()->showMessage(tr("Reloading plugins..."));
	m_plugin_manager->reload_all();

	auto count = (int) m_plugin_manager->plugins().size();
	auto msg = tr("Reloaded %n plugin(s)", nullptr, count);
	if (auto *panel = OutputPanel::instance())
		panel->appendText(msg + QLatin1Char('\n'));
	if (std::getenv("PHON_GUI_SMOKE"))
		std::fprintf(stderr, "[plugin] %s\n", msg.toUtf8().constData());
	statusBar()->showMessage(msg, 3000);
}

const Array<AutoPlugin> &MainWindow::plugins() const
{
	static const Array<AutoPlugin> none;
	return m_plugin_manager ? m_plugin_manager->plugins() : none;
}

void MainWindow::runStartupScripts(const String &root)
{
	String scripts_dir = filesystem::join(root, "Scripts");

	if (filesystem::exists(scripts_dir))
	{
		auto files = filesystem::list_directory(scripts_dir);
		std::sort(files.begin(), files.end());

		for (auto &name : files)
		{
			String path = filesystem::join(scripts_dir, name);
			if (filesystem::is_file(path))
			{
				try
				{
					m_runtime.do_file(path);
				}
				catch (std::exception &e)
				{
					auto msg = utils::format("Error in script %: %", path, e.what());
					if (std::getenv("PHON_GUI_SMOKE"))
					{
						std::fprintf(stderr, "[startup script error] %s\n", msg.data());
						continue;
					}
					QMessageBox::critical(this, tr("Startup script error"),
						QString::fromUtf8(msg.data(), (int) msg.size()));
				}
			}
		}
	}
}

void MainWindow::removePluginCommand(const String &id)
{
	// The menus only forget the actions once they are deleted, which may be later.
	const auto command = QString::fromUtf8(id.data(), (int) id.size());
	for (auto *action : CommandRegistry::actions(command))
	{
		action->setShortcut({});
		PluginCommands::instance().remove(action);
	}
	CommandRegistry::removePluginCommand(command);
}

bool MainWindow::pluginCondition(const String &name) const
{
	auto *view = currentView();
	auto *sound_view = qobject_cast<SoundView *>(view);
	auto *annotation_view = qobject_cast<AnnotationView *>(view);
	if (name == "project")
		return !Project::get()->empty();
	if (name == "sound")
		return sound_view && sound_view->hasSound();
	if (name == "annotation")
		return annotation_view != nullptr;
	if (name == "selection")
		return sound_view && sound_view->timeModel()->hasSelection();
	if (name == "event")
	{
		AnnotationView::SelectedEvent event;
		return annotation_view && annotation_view->selectedEvent(event);
	}
	if (name == "concordance")
		return qobject_cast<ConcordanceView *>(view) != nullptr;
	return true; // from a later version
}

QMenu *MainWindow::buildPluginMenu(Plugin *plugin)
{
	auto label = plugin->label();
	auto qlabel = QString::fromUtf8(label.data(), (int) label.size());
	auto *menu = new QMenu(qlabel, this);
	auto id = plugin->id();
	auto &plugin_commands = PluginCommands::instance();

	// A command of the table, whose key is only used if it is free.
	auto addCommand = [&](const String &command_id, const String &name, const String &shortcut) {
		auto text = QString::fromUtf8(name.data(), (int) name.size());
		auto command = QString::fromUtf8(command_id.data(), (int) command_id.size());
		auto key_text = QString::fromUtf8(shortcut.data(), (int) shortcut.size());
		QKeySequence key(key_text);
		auto [refused, problem] = CommandRegistry::addPluginCommand(command, text, key, qlabel);
		if (key.isEmpty() && !key_text.isEmpty())
			problem = tr("this key does not exist");
		auto shown_key = refused.toString(QKeySequence::NativeText);
		if (!problem.isEmpty())
		{
			notePluginMessage(tr("Plugin %1: the command \"%2\" cannot have the key %3: %4.")
				.arg(qlabel, text, shown_key.isEmpty() ? key_text : shown_key, problem));
		}
		auto *action = new QAction(text, menu);
		CommandRegistry::bind(action, command);
		menu->addAction(action);
		return action;
	};

	for (auto &entry : plugin->actions())
	{
		auto *action = addCommand(plugin->command_id(entry), entry.name, entry.shortcut);
		plugin_commands.add(action, entry);
		for (auto &msg : Plugin::unknown_values(entry))
			notePluginMessage(tr("Plugin %1: %2.").arg(qlabel, QString::fromUtf8(msg.data(), (int) msg.size())));

		// The script runs as a file of its own, with the plugin's module imported. The plugin is looked up when the action
		// is triggered, so that the action never outlives it.
		auto target = plugin->function(entry).is_null() ? plugin->target_path(entry) : String();
		connect(action, &QAction::triggered, this, [this, id, entry, target]() {
			if (auto problem = PluginCommands::instance().problem(entry); !problem.isEmpty())
			{
				auto name = QString::fromUtf8(entry.name.data(), (int) entry.name.size());
				auto msg = tr("\"%1\" is not available: %2").arg(name, problem);
				statusBar()->showMessage(msg, 5000);
				if (std::getenv("PHON_GUI_SMOKE"))
					std::fprintf(stderr, "[plugin] %s\n", msg.toUtf8().constData());
			}
			else if (Plugin::is_page(entry))
				showPage(QString::fromUtf8(target.data(), (int) target.size()));
			else if (auto *p = findPlugin(id); p && target.empty())
			{
				// A command of add_command(). The errors are shown with the file of the function.
				auto function = p->function(entry);
				m_console->runTask([&]() { m_runtime.call(function); }, filesystem::join(p->path(), "initialize.phon"));
			}
			else if (p)
				m_console->runFile(QString::fromUtf8(target.data(), (int) target.size()), p->context());
		});
	}
	plugin_commands.watch(menu);

	bool has_separator = false;
	size_t protocol_index = 0;
	for (auto &protocol : plugin->protocols())
	{
		if (!has_separator)
		{
			menu->addSeparator();
			has_separator = true;
		}
		auto *action = addCommand(plugin->protocol_command_id(protocol_index++), protocol->name(), String());
		connect(action, &QAction::triggered, [protocol, this](bool) {
			ProtocolQueryEditor editor(protocol, this);
			runProtocolQueryEditor(editor);
		});
	}

	auto desc = plugin->description();
	if (!desc.empty())
	{
		menu->addSeparator();
		auto title = tr("About %1").arg(qlabel);
		auto qdesc = QString::fromUtf8(desc.data(), (int) desc.size());
		auto *about_action = new QAction(title, menu);
		menu->addAction(about_action);

		connect(about_action, &QAction::triggered, [this, title, qdesc](bool) {
			QMessageBox::about(this, title, qdesc);
		});
	}

	return menu;
}

void MainWindow::onRunScript()
{
	auto path = QFileDialog::getOpenFileName(this, tr("Run script..."),
		lastDirectory(), tr("Phonometrica scripts (*.phon)"));

	if (path.isEmpty())
		return;

	setLastDirectory(path);
	runScriptFile(path);
}

void MainWindow::runScriptFile(const QString &path)
{
	auto bytes = path.toUtf8();
	auto context = pluginContext(String(bytes.constData(), bytes.size()));
	m_console->runFile(path, context ? *context : std::vector<ModuleRef>());
}

void MainWindow::onInstallPlugin()
{
	auto path = QFileDialog::getOpenFileName(this, tr("Select plugin..."),
		lastDirectory(), tr("ZIP files (*.zip)"));

	if (path.isEmpty() || !m_plugin_updater)
		return;

	setLastDirectory(path);
	m_plugin_updater->installFromZip(path);
}

void MainWindow::createPluginUpdater(const String &user_plugin_dir)
{
	m_plugin_updater = new PluginUpdater(m_runtime, *m_plugin_manager, user_plugin_dir, this);

	// Updates found in the background: a button in the status bar, until they are reviewed.
	connect(m_plugin_updater, &PluginUpdater::updatesAvailable, this, [this](int count) {
		if (count == 0)
		{
			if (m_plugin_updates_button)
			{
				statusBar()->removeWidget(m_plugin_updates_button);
				m_plugin_updates_button->deleteLater();
				m_plugin_updates_button = nullptr;
			}
			return;
		}
		if (!m_plugin_updates_button)
		{
			m_plugin_updates_button = new QToolButton(statusBar());
			m_plugin_updates_button->setAutoRaise(true);
			connect(m_plugin_updates_button, &QToolButton::clicked, this, [this]() {
				m_plugin_updater->showUpdates();
			});
			statusBar()->addPermanentWidget(m_plugin_updates_button);
		}
		m_plugin_updates_button->setText(tr("Plugin updates available (%1)").arg(count));
		m_plugin_updates_button->setToolTip(tr("Review the new versions of your plugins"));
		m_plugin_updates_button->show();
	});
}

void MainWindow::onManagePlugins()
{
	if (!m_plugin_manager || !m_plugin_updater)
		return;
	using Dialog = ManagePluginsDialog;
	Dialog::Commands commands;
	commands.list = [this]() {
		std::vector<Dialog::Item> result;
		auto add = [&](Dialog::Status status, const String &path, Plugin::Manifest manifest) -> Dialog::Item & {
			Dialog::Item item;
			item.status = status;
			item.path = path;
			item.manifest = std::move(manifest);
			item.commands = qsizetype(item.manifest.actions.size());
			item.protocols = qsizetype(Plugin::protocol_files(path).size());
			item.system = !m_plugin_updater->installer().is_user_plugin(path);
			result.push_back(std::move(item));
			return result.back();
		};
		for (auto &p : plugins())
			add(Dialog::Status::Loaded, p->path(), p->manifest()).commands = qsizetype(p->actions().size());
		// Plugins that could not be loaded must not be stuck there.
		for (auto &u : m_plugin_manager->unloaded())
		{
			Plugin::Manifest manifest;
			try
			{
				manifest = Plugin::read_manifest(m_runtime, u.path);
			}
			catch (std::exception &)
			{
				manifest = Plugin::Manifest();
				manifest.id = u.id;
				manifest.name = u.name;
				manifest.version = u.version;
			}
			add(Dialog::Status::Failed, u.path, std::move(manifest)).problem = u.reason;
		}
		for (auto &d : m_plugin_manager->disabled())
			add(Dialog::Status::Disabled, d.path, d.manifest).ignored = d.ignored;
		return result;
	};
	commands.set_enabled = [this](const Dialog::Item &item, bool enabled) { setPluginEnabled(item.path, enabled); };
	commands.reload = [this](const Dialog::Item &item) { reloadPlugin(item.path); };
	commands.uninstall = [this](const Dialog::Item &item) { uninstallPlugin(item.path, item.manifest); };
	commands.source = [this](const String &id) {
		auto folder = m_plugin_sources ? m_plugin_sources->source_folder(id) : String();
		return QString::fromUtf8(folder.data(), (int) folder.size());
	};
	Dialog dialog(std::move(commands), this);
	dialog.exec();
}

void MainWindow::setPluginEnabled(const String &path, bool enabled)
{
	try
	{
		if (enabled)
			m_plugin_manager->enable(path);
		else
			m_plugin_manager->disable(path);
	}
	catch (std::exception &e)
	{
		reportUnloadedPlugin(path, QString::fromUtf8(e.what()));
	}
	updatePluginNotices();
	m_plugin_updater->refreshPending();
}

void MainWindow::reloadPlugin(const String &path)
{
	for (auto &p : plugins())
	{
		if (p->path() == path)
		{
			m_plugin_manager->unload(p.get());
			break;
		}
	}
	try
	{
		m_plugin_manager->load(path);
	}
	catch (std::exception &e)
	{
		reportUnloadedPlugin(path, QString::fromUtf8(e.what()));
	}
	updatePluginNotices();
}

void MainWindow::reportUnloadedPlugin(const String &path, const QString &msg)
{
	if (std::getenv("PHON_GUI_SMOKE"))
		std::fprintf(stderr, "[plugin error] %s\n", msg.toUtf8().constData());
	auto unloaded = m_plugin_manager->unloaded();
	auto it = std::find_if(unloaded.begin(), unloaded.end(), [&](auto &u) { return u.path == path; });
	if (it == unloaded.end())
	{
		// It is still disabled: its file ignore.txt could not be deleted.
		if (!std::getenv("PHON_GUI_SMOKE"))
			QMessageBox::warning(this, tr("Manage plugins"), msg);
		return;
	}
	// The dialog displays the error, so that only the entry in the menu is needed.
	if (std::none_of(m_plugin_notices.begin(), m_plugin_notices.end(), [&](auto &notice) { return notice.first == path; }))
		addPluginNotice(path, tr("%1 (failed to load)").arg(QString::fromUtf8(it->name.data(), (int) it->name.size())), msg);
}

void MainWindow::uninstallPlugin(const String &path, const Plugin::Manifest &manifest)
{
	// Unloading runs finalize.phon, so the plugin's files must still be there: remove them afterwards.
	for (auto &p : plugins())
	{
		if (p->path() == path)
		{
			m_plugin_manager->unload(p.get());
			break;
		}
	}
	try
	{
		filesystem::remove(path, true);
	}
	catch (std::exception &e)
	{
		// It stays in the list, so that the user can try again.
		m_plugin_manager->set_unloaded(path, String(e.what()));
		QMessageBox::warning(this, tr("Uninstall plugin"), tr("The folder of the plugin could not be deleted: %1")
			.arg(QString::fromUtf8(e.what())));
		return;
	}
	updatePluginNotices();
	// The dictionary, the protocol, etc. that were selected last.
	Settings::forget_folder(path);
	// There may be another copy of the plugin, in another folder.
	if (!isPluginInstalled(manifest.id))
	{
		forget_tagging_models(manifest.models);
		forgetPlugin(manifest.id);
	}
	Settings::save();
	if (m_plugin_updater)
		m_plugin_updater->refreshPending();
}

bool MainWindow::isPluginInstalled(const String &id) const
{
	auto is_same = [&id](const String &other) { return Plugin::same_id(other, id); };
	auto &loaded = m_plugin_manager->plugins();
	auto unloaded = m_plugin_manager->unloaded();
	auto disabled = m_plugin_manager->disabled();
	return std::any_of(loaded.begin(), loaded.end(), [&](auto &p) { return is_same(p->id()); })
		|| std::any_of(unloaded.begin(), unloaded.end(), [&](auto &u) { return is_same(u.id); })
		|| std::any_of(disabled.begin(), disabled.end(), [&](auto &d) { return is_same(d.manifest.id); });
}

void MainWindow::forgetPlugin(const String &id)
{
	if (m_plugin_updater)
		m_plugin_updater->forget(id);
	if (m_plugin_sources)
		m_plugin_sources->forget_plugin(id);
	CommandRegistry::forgetPluginKeys(QString::fromUtf8(id.data(), (int) id.size()));
}

void MainWindow::forgetUninstalledPlugins()
{
	// These versions replaced what they stored about the plugin by null.
	for (auto &id : Settings::names("plugins"))
	{
		if (!Settings::get_value("plugins", id).is_null())
			continue;
		if (isPluginInstalled(id))
			Settings::remove_value("plugins", id);
		else
			forgetPlugin(id);
	}
}

void MainWindow::onNewPlugin()
{
	if (!m_plugin_manager || !m_plugin_sources)
		return;
	PluginBuilder builder(m_runtime);
	NewPluginDialog dlg(builder, m_plugin_sources->plugin_directory(), this);
	if (dlg.exec() != QDialog::Accepted)
		return;

	auto folder = dlg.folder();
	try
	{
		if (m_plugin_sources->is_installed(folder))
			m_plugin_manager->load(folder);
		else
			m_plugin_sources->remember(folder);
	}
	catch (std::exception &e)
	{
		reportPluginError(QString::fromUtf8(e.what()));
	}
	for (auto &file : { filesystem::join(folder, "description.phon"), filesystem::join(folder, "Scripts", "example.phon") })
		openPluginFile(QString::fromUtf8(file.data(), (int) file.size()));
	statusBar()->showMessage(tr("Created the plugin in %1").arg(QString::fromUtf8(folder.data(), (int) folder.size())), 5000);
}

void MainWindow::onEditPluginFiles()
{
	if (!m_plugin_sources)
		return;
	PluginFilesDialog dlg(*m_plugin_sources, this);
	if (dlg.exec() == QDialog::Accepted)
		openPluginFile(dlg.selectedFile());
}

void MainWindow::onBuildPlugin()
{
	if (!m_plugin_sources || !m_plugin_updater)
		return;

	// The archive is made from the files on disk: save the ones that are open.
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;
		for (auto *view : panel->views())
		{
			auto path = view->path();
			auto name = QString::fromUtf8(path.data(), (int) path.size());
			if (!view->isModified() || path.empty() || !isPluginFile(name))
				continue;
			auto reply = QMessageBox::question(this, tr("Build plugin ZIP"), tr("Save the changes to %1 first?").arg(QFileInfo(name).fileName()),
				QMessageBox::Save | QMessageBox::Ignore | QMessageBox::Cancel, QMessageBox::Save);
			if (reply == QMessageBox::Cancel || (reply == QMessageBox::Save && !view->save()))
				return;
		}
	}

	PluginBuilder builder(m_runtime);
	BuildPluginDialog dlg(builder, *m_plugin_sources, this);
	if (dlg.exec() != QDialog::Accepted)
	{
		if (!dlg.problemFile().isEmpty())
			openPluginFile(dlg.problemFile(), dlg.problemLine());
		return;
	}
	auto archive = QDir::toNativeSeparators(dlg.archive());
	auto msg = tr("Wrote %1 (%n file(s))", nullptr, (int) dlg.fileCount()).arg(archive);
	if (auto *panel = OutputPanel::instance())
		panel->appendText(msg + QLatin1Char('\n'));
	statusBar()->showMessage(msg, 8000);
	if (dlg.installs())
		m_plugin_updater->installFromZip(dlg.archive(), true);
}

bool MainWindow::isPluginFile(const QString &path) const
{
	return m_plugin_sources && !m_plugin_sources->owner(String(QFileInfo(path).absoluteFilePath().toUtf8().constData())).path.empty();
}

std::optional<std::vector<ModuleRef>> MainWindow::pluginContext(const String &path)
{
	// A loaded plugin, which may be one that comes with Phonometrica.
	QFileInfo file(QString::fromUtf8(path.data(), (int) path.size()));
	for (auto &plugin : plugins())
	{
		auto dir = plugin->path();
		auto folder = QFileInfo(QString::fromUtf8(dir.data(), (int) dir.size())).canonicalFilePath();
		if (!folder.isEmpty() && file.canonicalFilePath().startsWith(folder + QLatin1Char('/')))
			return plugin->context();
	}
	// The source of a plugin: the script runs with the module of the installed copy, if there is one.
	if (m_plugin_sources)
	{
		if (auto folder = m_plugin_sources->owner(path); !folder.path.empty())
		{
			auto *plugin = m_plugin_manager ? m_plugin_manager->find(folder.id) : nullptr;
			return plugin ? plugin->context() : std::vector<ModuleRef>();
		}
	}
	return std::nullopt;
}

View *MainWindow::showViewOf(const QString &path)
{
	QFileInfo file(path);
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;
		for (auto *view : panel->views())
		{
			auto name = view->path();
			if (!name.empty() && QFileInfo(QString::fromUtf8(name.data(), (int) name.size())) == file)
			{
				m_viewer->setCurrentIndex(i);
				return view;
			}
		}
	}
	return nullptr;
}

void MainWindow::openPluginFile(const QString &path, int line)
{
	auto full = QFileInfo(path).absoluteFilePath();
	auto native = String(full.toUtf8().constData());
	auto ext = filesystem::ext(native, true);
	try
	{
		if (!QFileInfo(full).isFile())
			throw error("This file does not exist: %", native);

		// A file that the user added to the project: its document, so that there is only one.
		Handle<Document> doc;
		try { doc = Project::get()->get(native); } catch (std::exception &) { }
		if (doc && !showViewOf(full))
		{
			onDocumentRequested(doc.get());
			if (auto *script = qobject_cast<ScriptView *>(currentView()); script && line > 0)
				script->goToLine(line);
			return;
		}

		if (ext == PHON_EXT_PROTOCOL || ext == ".json")
		{
			openProtocolBuilder(native);
		}
		else if (ext == PHON_EXT_MARKDOWN)
		{
			if (showViewOf(full))
				return;
			auto text = File::read_all(native);
			std::string_view body;
			markdown::split_front_matter(text.view(), &body);
			if (note_markdown::unsupportedFeatures(markdown::parse(body)).isEmpty())
				openNote(Handle<Note>::make(Project::get()->notes().get(), native));
			else
				showPage(full);
		}
		else
		{
			auto *view = showViewOf(full);
			if (!view)
			{
				openScript(Handle<Script>::make(Project::get()->scripts().get(), native));
				view = currentView();
			}
			if (auto *script = qobject_cast<ScriptView *>(view); script && line > 0)
				script->goToLine(line);
		}
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Open file"), QString::fromUtf8(e.what()));
	}
}

void MainWindow::showPage(const QString &path)
{
	for (int i = 0; i < m_viewer->count(); i++)
	{
		auto *panel = qobject_cast<ViewPanel *>(m_viewer->widget(i));
		if (!panel)
			continue;
		for (auto *view : panel->views())
		{
			auto *page = qobject_cast<PageView *>(view);
			if (page && QFileInfo(page->pagePath()) == QFileInfo(path))
			{
				m_viewer->setCurrentIndex(i);
				return;
			}
		}
	}
	try
	{
		auto *view = new PageView(path, isPluginFile(path));
		connect(view, &PageView::editRequested, this, &MainWindow::editPage);
		addViewTab(view);
	}
	catch (std::exception &e)
	{
		QMessageBox::warning(this, tr("Open page"), QString::fromUtf8(e.what()));
	}
}

void MainWindow::editPage(const QString &path, bool keeps_everything)
{
	if (!m_plugin_sources)
		return;
	auto source = m_plugin_sources->source_of(String(path.toUtf8().constData()));
	auto file = QString::fromUtf8(source.data(), (int) source.size());
	if (keeps_everything)
	{
		openPluginFile(file);
		return;
	}
	// The page shows the changes when they are saved (see PageView).
	if (QDesktopServices::openUrl(QUrl::fromLocalFile(file)))
		statusBar()->showMessage(tr("Opened in another application, because the notes editor does not support tables and images"), 8000);
	else
		QMessageBox::warning(this, tr("Edit page"), tr("No application could open the file %1").arg(QDir::toNativeSeparators(file)));
}

Plugin *MainWindow::findPlugin(const String &name)
{
	if (auto *plugin = m_plugin_manager ? m_plugin_manager->find(name) : nullptr)
		return plugin;
	// The initialize.phon of a plugin can look for its own files.
	auto *plugin = Plugin::loading();
	return plugin && (Plugin::same_id(plugin->id(), name) || plugin->label() == name) ? plugin : nullptr;
}

} // namespace phonometrica