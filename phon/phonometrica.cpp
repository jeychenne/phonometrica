/***********************************************************************************************************************
*                                                                                                                      *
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
 * Purpose: main application.                                                                                          *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <iostream>
#include <vector>
#include <phon/file.hpp>
#include <phon/engine/lib/lib.hpp>
#include <phon/engine/compile/diagnostic.hpp>

#ifdef PHON_GUI
#include <clocale>
#include <cstdlib>
#include <QFile>
#include <QTimer>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QFileInfo>
#include <QDir>
#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <phon/gui/main_window.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/gui/preferences_dialog.hpp>
#include <phon/gui/ipa_panel.hpp>
#include <phon/gui/inspector_panel.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/settings_import.hpp>
#include <phon/gui/ui_steps.hpp>
#include <phon/gui/conc/voice_quality_query_editor.hpp>
#include <QPushButton>
#include <QTabWidget>
#include <QStackedWidget>
#include <QTreeView>
#include <QLineEdit>
#include <QAction>
#include <QMenu>
#include <QDockWidget>
#include <phon/application/settings.hpp>
#include <phon/application/plugin_manager.hpp>
#include <phon/application/project.hpp>
#include <phon/application/constants.hpp>
#include <phon/utils/file_system.hpp>
#else
#include <phon/runtime.hpp>
#include <phon/utils/print.hpp>
#endif

using namespace phonometrica;

static void show_usage()
{
	std::cout << "Usage: phonometrica [option] file [arguments]" << std::endl;
	std::cout << "Options: " << std::endl;
	std::cout << " -l\t(list)\tlist bytecode (disassemble) file" << std::endl;
	std::cout << " -r\t(run)\texecute file; the arguments are those of the script (get_arguments())" << std::endl;
	std::cout << " -a\t(all)\tdisassemble and execute file" << std::endl;
	std::cout << "The exit code is 0, 1 if the script ends with an error, or the code given to exit()." << std::endl;
}

#ifdef PHON_GUI
// Decide whether the argv invocation is a script-interpreter call (handled in
// text mode) or a "open these files in the GUI" call. Script-interpreter mode
// is restricted to:
//   * `phonometrica -l|-r|-a <script>`  (explicit switches)
//   * `phonometrica <script.phon>`      (bare .phon file, no other args)
// Everything else — including any .phon-project, .phon-annot, .wav, .csv,
// directories, or multiple paths — goes to the GUI.
static bool argv_is_script_invocation(int argc, char **argv)
{
	if (argc <= 1)
		return false;

	String first(argv[1]);
	if (first == "-l" || first == "-r" || first == "-a")
		return true;

	// Bare single argument: only treat as a script if it actually has the
	// .phon extension. A .phon-project, .phon-annot, etc. is NOT a script —
	// those are project assets that should open in the GUI.
	if (argc == 2)
	{
		auto qpath = QString::fromUtf8(argv[1]);
		QFileInfo info(qpath);
		// QFileInfo::suffix() is the chars after the LAST dot. For "foo.phon"
		// → "phon"; for "foo.phon-project" → "phon-project". So a strict equality
		// check on "phon" naturally excludes the compound extensions.
		if (info.suffix().compare(QLatin1String("phon"), Qt::CaseInsensitive) == 0)
			return true;
	}

	return false;
}
#endif

// register_script_api — subset of initialize() that is safe to call
// without QApplication. Registers the scripting type system and global
// functions (load, fit, compare, ...) so script-interpreter mode can
// run scripts that use the full data/stats API. Does NOT touch:
//   - Settings I/O (no config file read/write)
//   - Audio device probing (no RtAudio sound-format setup)
//   - Bundled .phon initialization scripts (signal, speech_analysis, ...)
// All Qt resource access through QResource works without QApplication
// because compiled-in resources are registered automatically at static
// init time.
static void register_script_api(Runtime &rt)
{
#ifdef PHON_GUI
	// The `phon` namespace is a Table held as an isolate global (engine roadmap E2).
	// It is CoW: C++-side writers must re-fetch it via get_global and write back
	// through add_global (see Settings).
	rt.add_global("phon", Variant::make(Table()));
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
#endif
}

#ifdef PHON_GUI
// Load the bundled scripts (such as the default settings) from the Qt resources.
static void set_script_loader()
{
    Settings::load_script = [](const String &name) -> String {
        auto qname = QString::fromUtf8(name.data(), (int) name.size());
        QFile file(QString(":/std/%1.phon").arg(qname));
        if (!file.open(QIODevice::ReadOnly))
        {
            throw error("Cannot load bundled script \"%\"", name);
        }
        auto bytes = file.readAll();
        return {bytes.constData(), bytes.size()};
    };
}
#endif

static void initialize(Runtime &rt, const String &program_path)
{
#ifdef PHON_GUI
	set_script_loader();
	register_script_api(rt);
	Settings::initialize(&rt, program_path);
	Settings::read();
	import_old_settings();
	Settings::enable_saving();

	Sound::set_sound_formats();

	// The folder that contains the settings folder (~/.config on Linux) is missing from an account that has never
	// started a desktop session, or after the user deleted it: initialize.phon creates one level of folders only.
	QDir().mkpath(QString::fromUtf8(filesystem::application_directory().data()));

	run_script(rt, initialize);
	run_script(rt, signal);
	// NOTE: speech_analysis.phon is loaded in MainWindow::postInitialize(), not
	// here: it calls natives registered by setShellFunctions() (get_current_sound
	// & co.), and the new engine resolves names at compile time — running it
	// before the window exists is a compile error.
#endif // PHON_GUI
}

static void finalize(Runtime &)
{
#ifdef PHON_GUI
	try
	{
		Settings::write();
	}
	catch (std::exception &e)
	{
		// The window is gone, but the application object is still alive: tell the user that their preferences
		// were not saved (the previous settings file is left untouched).
		std::cerr << "Could not save the settings: " << e.what() << std::endl;
		if (!std::getenv("PHON_GUI_SMOKE"))
			QMessageBox::warning(nullptr, QObject::tr("Settings not saved"),
				QObject::tr("Your preferences could not be saved:\n%1").arg(QString::fromUtf8(e.what())));
	}
#endif
}

#if defined(PHON_GUI) && PHON_LINUX
// Cinnamon's Wayland session does not draw the title bars of Wayland windows, and Qt's own fallback frame looks dated and
// leaves a see-through line along the window's edges when the display scale is fractional. Through XWayland, Cinnamon draws
// the same frame as around its other windows. Other desktops keep Qt's choice: KDE draws the frames itself, and Qt has a
// proper frame for GNOME (Ubuntu). An explicit choice (QT_QPA_PLATFORM) is respected.
static bool prefers_xwayland()
{
	if (qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
		return false;
	if (qEnvironmentVariable("XDG_SESSION_TYPE") != QLatin1String("wayland") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
		return false;
	return qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':')).contains(QLatin1String("X-Cinnamon"), Qt::CaseInsensitive);
}
#endif

#if defined(PHON_GUI) && !PHON_MACOS
// Window icon: pixel-aligned PNGs where pixels are scarce (16-32 px), the SVG
// master rendered above that. QIcon picks the closest size for the requested
// size times the device pixel ratio. Regenerate the assets with
// tools/make_app_icon.py.
static QIcon app_window_icon()
{
	QIcon icon;
	for (int n : {16, 24, 32})
		icon.addFile(QStringLiteral(":/icons/phonometrica-%1.png").arg(n), QSize(n, n));

	QIcon master(QStringLiteral(":/icons/phonometrica.svg"));
	for (int n : {48, 64, 128, 256})
		icon.addPixmap(master.pixmap(QSize(n, n), 1.0));

	return icon;
}
#endif

int main(int argc, char **argv)
{
#ifdef PHON_GUI
	// Decide upfront: text mode (script interpreter) vs GUI mode (with
	// optional argv file paths). The GUI is the default when arguments are
	// passed; only -l/-r/-a switches and bare .phon scripts opt into text mode.
	bool text_mode = argv_is_script_invocation(argc, argv);
#else
	bool text_mode = (argc > 1);
#endif

	if (text_mode)
	{
		Runtime runtime;

		// Register the scripting API (data/stats/document) so scripts run
		// from the command line have access to load(), fit(), compare(),
		// and the full type system. This is a subset of the full GUI
		// initialize() that omits audio device probing and bundled .phon
		// scripts (none of which a script-runner needs).
		register_script_api(runtime);

		int error_code = 0;

		try
		{
#ifdef PHON_GUI
			// The analysis functions (get_intensity, get_formants, ...) take their default parameters from the
			// settings, as in the GUI: the user's preferences, or the defaults if there are none. They are only read:
			// a script run from the command line never writes the settings file.
			set_script_loader();
			Settings::initialize(&runtime, String(argv[0]));
			Settings::read();
			import_old_settings();
			Settings::post_initialize();
			Sound::set_sound_formats();
			// Plugins are not loaded, but their modules can be imported.
			PluginManager::add_import_paths(runtime, { filesystem::join(Settings::resources_directory(), "Plugins"),
			                                           Settings::plugin_directory() });
#endif
			if (argc > 2)
			{
				String option(argv[1]), path(argv[2]);
				// The arguments after the path of the script are those of the script (get_arguments()).
				std::vector<String> script_args;
				for (int i = 3; i < argc; i++) script_args.emplace_back(argv[i]);
				set_script_arguments(std::move(script_args));

				if (option == "-l")
				{
					auto listing = runtime.disassemble(File::read_all(path));
					utils::print(stdout, listing.c_str());
				}
				else if (option == "-r")
				{
					runtime.do_file(path);
				}
				else if (option == "-a")
				{
					auto listing = runtime.disassemble(File::read_all(path));
					utils::print(stdout, listing.c_str());
					runtime.do_file(path);
				}
				else
				{
					show_usage();
					error_code = 1;
				}
			}
			else
			{
				String path(argv[1]);
				runtime.do_file(path);
			}
		}
		catch (RuntimeError &e)
		{
			if (auto code = runtime.exit_requested())
			{
				// The script called exit([code]): its code is that of the process.
				error_code = *code;
			}
			else
			{
				utils::fprintf(stderr, "Error on line %:\n", e.line);
				utils::print(stderr, e.what());
				utils::print(stderr, "\n");
				// Structured backtrace (innermost first), copied off the script
				// Error value at the do_string/do_file boundary.
				for (const auto &fr : e.frames)
				{
					utils::fprintf(stderr, "  at % (line %)", fr.function.c_str(), fr.line);
					if (!fr.file.empty())
						utils::fprintf(stderr, " in %", fr.file.c_str());
					utils::print(stderr, "\n");
				}
				error_code = 1;
			}
		}
		catch (SyntaxError &e)
		{
			// The code was not run. Like an error at run time, it tells the line, and the file of an imported module.
			utils::fprintf(stderr, "Error on line %", e.line);
			if (!e.file.empty())
				utils::fprintf(stderr, " in %", e.file.c_str());
			utils::print(stderr, ":\n");
			utils::print(stderr, e.what());
			utils::print(stderr, "\n");
			error_code = 1;
		}
		catch (std::bad_alloc &)
		{
			utils::print(stderr, "out of memory error\n");
			error_code = 1;
		}
		catch (std::exception &e)
		{
			utils::print(stderr, e.what());
			utils::print(stderr, "\n");
			error_code = 1;
		}

#ifdef PHON_GUI
		// The project holds engine handles: it must die before the Runtime.
		// Left to its static destructor, it would be destroyed in atexit
		// handlers, after the Runtime — a use-after-free.
		Project::destroy();
#endif
		return error_code;
	}

	// GUI mode (with or without argv file paths).
#ifdef PHON_GUI
#if PHON_LINUX
	// The platform is chosen when the application object is created: the variable is only needed until then, and must not
	// reach the programs started from the application (R, Praat...). Wayland remains the fallback if X11 is not available.
	const bool use_xwayland = prefers_xwayland();
	if (use_xwayland)
		qputenv("QT_QPA_PLATFORM", "xcb;wayland");
#endif
	QApplication app(argc, argv);
#if PHON_LINUX
	if (use_xwayland)
		qunsetenv("QT_QPA_PLATFORM");
#endif

	// QApplication sets LC_ALL to the system locale, which breaks strtod/sscanf
	// parsing of numbers with '.' as decimal separator (e.g. French locale uses ',').
	// Force LC_NUMERIC back to "C" so that pugixml's as_double(), strtod(), sscanf("%lf")
	// and all other C-level numeric parsing use '.' consistently.
	std::setlocale(LC_NUMERIC, "C");

	// The interface is in English: numbers, dates and times are shown the English way too (0.75, 1,409 rows, 2:26 PM),
	// and number fields read '.' as the decimal separator, as scripts and CSV files do. Without this, Qt would follow
	// the system's locale and mix French numbers (0,75, 1 409) into an English interface. When the interface is
	// translated, this should follow the language of the interface instead.
	QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));

	QApplication::setApplicationName("Phonometrica");
	QApplication::setOrganizationName("Phonometrica");
	QGuiApplication::setDesktopFileName("Phonometrica");

#if !PHON_MACOS
	app.setWindowIcon(app_window_icon());
#endif

	// Collect any file paths from argv. argv_is_script_invocation() returned
	// false, so anything from argv[1] onward is a path to open. On macOS, file
	// associations are dispatched as QFileOpenEvents (handled by MainWindow's
	// event filter), not via argv — but if someone runs the binary from the
	// shell with a path, we still pick it up here. On Windows, argv is in the
	// system's code page, which cannot represent all paths: Qt's arguments come
	// from the Unicode command line.
	QStringList argv_paths;
	const QStringList arguments = QCoreApplication::arguments();
	for (qsizetype i = 1; i < arguments.size(); i++)
	{
		const QString &p = arguments[i];
		if (p.isEmpty())
			continue;
		// Skip any leftover -psn_* args macOS sometimes passes to launched
		// bundles. Defensive — current macOS versions don't, but old ones did.
		if (p.startsWith(QLatin1String("-psn_")))
			continue;
		argv_paths.append(p);
	}

	Runtime runtime;
	// argv[0] is how Windows and macOS locate their bundled resources. POSIX permits
	// a null argv[0]; the empty string keeps the failure mode a missing resources
	// directory rather than a crash before the window exists.
	// A failure here (settings folder that cannot be created, in a home folder that is read-only or full) is reported,
	// instead of ending the application with an uncaught exception.
	try
	{
		initialize(runtime, String((argc > 0 && argv[0]) ? argv[0] : ""));
	}
	catch (std::exception &e)
	{
		std::cerr << "Phonometrica could not start: " << e.what() << std::endl;
		if (!std::getenv("PHON_GUI_SMOKE"))
		{
			QMessageBox::critical(nullptr, QStringLiteral("Phonometrica"),
				QObject::tr("Phonometrica could not start:\n%1").arg(QString::fromUtf8(e.what())));
		}
		// The runtime is half initialized, and cannot be destroyed in this state: leave without running destructors.
		std::_Exit(1);
	}

	// Style, palette, stylesheet and fonts. Needs the settings (read above) and must run before any widget exists.
	Theme::instance().initialize(app);

	int result;
	{
		// Scoped so the window (whose views hold engine handles and reference
		// the project) is destroyed before Project::destroy() below, which in
		// turn must run before the Runtime dies at the end of main.
		MainWindow window(runtime);
		window.show();

		// Queue argv paths BEFORE postInitialize() so the autoload-recent-project
		// logic can see them and skip itself.
		if (!argv_paths.isEmpty())
			window.queuePaths(argv_paths);

		Settings::post_initialize();
		window.postInitialize();

		// Headless smoke-test hook: PHON_GUI_SMOKE=<seconds> quits the event loop
		// after the given delay so the full startup/shutdown cycle (including the
		// settings write in finalize()) can run unattended, e.g. under
		// QT_QPA_PLATFORM=offscreen in CI.
		if (const char *smoke = std::getenv("PHON_GUI_SMOKE"))
		{
			int seconds = std::max(1, atoi(smoke));
			// PHON_GUI_SIZE=<width>x<height> resizes the window first, to check layouts at a given size.
			if (const char *size = std::getenv("PHON_GUI_SIZE"))
			{
				auto parts = QString::fromLocal8Bit(size).split(QLatin1Char('x'));
				if (parts.size() == 2)
					window.resize(parts[0].toInt(), parts[1].toInt());
			}
			// PHON_GUI_INSPECTOR_WIDTH=<width> then sets the width of the inspector.
			if (const char *width = std::getenv("PHON_GUI_INSPECTOR_WIDTH"))
			{
				if (auto *dock = window.findChild<QDockWidget*>(QStringLiteral("InfoDock")))
					window.resizeDocks({dock}, {atoi(width)}, Qt::Horizontal);
			}
			// PHON_GUI_OPEN=<file> opens the view of a file given on the command line (e.g. an annotation), so
			// that the screenshot shows it.
			if (const char *open = std::getenv("PHON_GUI_OPEN"))
			{
				QString path = QString::fromLocal8Bit(open);
				// PHON_GUI_SELECT=<layer>,<start>,<end> (0-based layer, seconds) then selects an event and zooms on it.
				intptr_t layer = -1;
				double from = 0, to = 0;
				if (const char *sel = std::getenv("PHON_GUI_SELECT"))
				{
					auto parts = QString::fromLocal8Bit(sel).split(QLatin1Char(','));
					if (parts.size() == 3)
					{
						layer = parts[0].toLongLong();
						from = parts[1].toDouble();
						to = parts[2].toDouble();
					}
				}
				QTimer::singleShot(1500, &window, [&window, path, layer, from, to]() {
					window.openDocument(path, layer, from, to);
				});
			}
			// PHON_GUI_TREE_SELECT=1 selects the first file of the project tree (to check how selection looks).
			if (std::getenv("PHON_GUI_TREE_SELECT"))
			{
				QTimer::singleShot(3000, &window, [&window]() {
					if (auto *tree = window.findChild<QTreeView *>(QStringLiteral("projectTree")))
					{
						auto root = tree->model()->index(0, 0);
						tree->expand(root);
						auto first = tree->model()->index(0, 0, root);
						if (first.isValid())
						{
							tree->setFocus();
							tree->setCurrentIndex(first);
						}
					}
				});
			}
			// PHON_GUI_RUN_SCRIPT=1 presses the Run button of the script view opened with PHON_GUI_OPEN (its print()
			// output goes to the Output panel).
			if (std::getenv("PHON_GUI_RUN_SCRIPT"))
			{
				QTimer::singleShot(2500, &window, [&window]() {
					if (auto *view = window.findChild<ScriptView *>())
						view->execute();
				});
			}
			// Plugin installation and updates, against the addresses in PHON_GITHUB_API, PHON_GITHUB_RAW and
			// PHON_GITHUB_WEB (a local server): PHON_GUI_PLUGIN_ZIP=<archive> installs from a ZIP file,
			// PHON_GUI_PLUGIN_INSTALL=<address> from a GitHub repository, and PHON_GUI_PLUGIN_UPDATE=1 checks for updates
			// (as Tools > Plugins > Check for plugin updates) and applies them. They run before PHON_GUI_ACTION.
			if (const char *zip = std::getenv("PHON_GUI_PLUGIN_ZIP"))
			{
				QString path = QString::fromLocal8Bit(zip);
				QTimer::singleShot(1500, &window, [&window, path]() {
					if (auto *updater = window.pluginUpdater()) updater->installFromZip(path);
				});
			}
			if (const char *address = std::getenv("PHON_GUI_PLUGIN_INSTALL"))
			{
				QString text = QString::fromLocal8Bit(address);
				QTimer::singleShot(1500, &window, [&window, text]() {
					if (auto *updater = window.pluginUpdater()) updater->installFromGitHub(text);
				});
			}
			// PHON_GUI_PLUGIN_CHECK=1 runs the background check that startup runs (once a day per plugin).
			if (std::getenv("PHON_GUI_PLUGIN_CHECK"))
			{
				QTimer::singleShot(1500, &window, [&window]() {
					if (auto *updater = window.pluginUpdater()) updater->checkForUpdates(false);
				});
			}
			if (std::getenv("PHON_GUI_PLUGIN_UPDATE"))
			{
				QTimer::singleShot(1500, &window, [&window]() {
					if (auto *updater = window.pluginUpdater()) updater->checkForUpdates(true);
				});
			}
			// PHON_GUI_ACTION=<text> triggers the menu action with that text, such as a plugin's action (after
			// PHON_GUI_OPEN has opened its file). Several actions separated by '|' are triggered in that order.
			if (const char *name = std::getenv("PHON_GUI_ACTION"))
			{
				QStringList texts = QString::fromLocal8Bit(name).split(QLatin1Char('|'));
				QTimer::singleShot(3000, &window, [&window, texts]() {
					for (auto &text : texts)
					{
						// Plugin menus may have no parent widget: look in every menu, not only in the window's
						// children.
						QList<QAction *> actions = window.findChildren<QAction *>();
						for (auto *widget : QApplication::allWidgets())
						{
							if (auto *menu = qobject_cast<QMenu *>(widget))
								actions += menu->actions();
						}
						bool found = false;
						for (auto *action : actions)
						{
							if (action->text() == text && action->isEnabled())
							{
								action->trigger();
								found = true;
								break;
							}
						}
						if (!found)
							std::fprintf(stderr, "[smoke] no action called \"%s\"\n", text.toUtf8().constData());
						// Delete the menus an action removed (Reload all plugins), as the event loop would between
						// two clicks, so that the next action is looked up in the current menus only.
						QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
					}
				});
			}
			// PHON_GUI_STEPS=<file> runs a list of steps (choose a tab, click a button, take a picture...) from the
			// third second on: see ui_steps.hpp.
			if (const char *steps = std::getenv("PHON_GUI_STEPS"))
			{
				QString path = QString::fromLocal8Bit(steps);
				QTimer::singleShot(3000, &window, [&window, path]() { runUiSteps(&window, path); });
			}
			// PHON_GUI_PALETTE=<text> opens the command palette and types <text> into it.
			if (const char *query = std::getenv("PHON_GUI_PALETTE"))
			{
				QString text = QString::fromLocal8Bit(query);
				QTimer::singleShot(seconds * 1000 - 1200, &window, [&window, text]() {
					for (auto *action : window.findChildren<QAction *>())
					{
						if (action->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_K))
						{
							action->trigger();
							break;
						}
					}
					if (auto *input = window.findChild<QLineEdit *>(QStringLiteral("paletteInput")))
						input->setText(text);
				});
			}
			// PHON_GUI_INSPECTOR=<0|1|2> shows the Selection, File or Signal tab of the inspector.
			if (const char *tab = std::getenv("PHON_GUI_INSPECTOR"))
			{
				int page = atoi(tab);
				QTimer::singleShot(2500, &window, [&window, page]() {
					if (auto *inspector = window.findChild<InspectorPanel *>())
						inspector->showPage(page);
				});
			}
			// PHON_GUI_SCREENSHOT=<file.png> saves the main window just before quitting, to check the
			// look of a theme unattended (combine with PHON_THEME=dark|light).
			if (const char *shot = std::getenv("PHON_GUI_SCREENSHOT"))
			{
				QString path = QString::fromLocal8Bit(shot);
				QTimer::singleShot(seconds * 1000 - 300, &window, [&window, path]() {
					window.grab().save(path);
				});
			}
			// PHON_GUI_SCREENSHOT_IPA=<prefix> saves each tab of the IPA panel as <prefix>-<n>.png, at the size the
			// Utilities dock gives it.
			if (const char *shot = std::getenv("PHON_GUI_SCREENSHOT_IPA"))
			{
				QString prefix = QString::fromLocal8Bit(shot);
				QTimer::singleShot(seconds * 1000 - 900, &window, [&window, prefix]() {
					auto *panel = window.findChild<IpaPanel *>();
					auto *tabs = panel ? panel->findChild<QTabWidget *>() : nullptr;
					if (!tabs)
						return;
					// The panel is a page of the Utilities dock's stacked widget.
					if (auto *stack = qobject_cast<QStackedWidget *>(panel->parentWidget()))
						stack->setCurrentWidget(panel);
					for (int i = 0; i < tabs->count(); i++)
					{
						tabs->setCurrentIndex(i);
						QCoreApplication::processEvents();
						panel->grab().save(QStringLiteral("%1-%2.png").arg(prefix).arg(i));
					}
				});
			}
			// PHON_GUI_SCREENSHOT_QUERY=<file.png> saves the voice-quality query editor (constraint list, buttons,
			// tables), with keyboard focus on its "Select all" button so that the focus ring shows.
			if (const char *shot = std::getenv("PHON_GUI_SCREENSHOT_QUERY"))
			{
				QString path = QString::fromLocal8Bit(shot);
				QTimer::singleShot(seconds * 1000 - 1500, &window, [&window, path]() {
					auto *dlg = new VoiceQualityQueryEditor(&window);
					dlg->setAttribute(Qt::WA_DeleteOnClose);
					dlg->show();
					QTimer::singleShot(300, dlg, [dlg, path]() {
						for (auto *btn : dlg->findChildren<::QPushButton *>())
						{
							if (btn->text() == QObject::tr("Select all"))
								btn->setFocus(Qt::TabFocusReason);
						}
						QTimer::singleShot(200, dlg, [dlg, path]() { dlg->grab().save(path); });
					});
				});
			}
			// PHON_GUI_SCREENSHOT_PREFS=<file.png> does the same for the Preferences dialog, which shows most of the
			// standard controls (combo boxes, spin boxes, check boxes, tabs, buttons).
			if (const char *shot = std::getenv("PHON_GUI_SCREENSHOT_PREFS"))
			{
				QString path = QString::fromLocal8Bit(shot);
				QTimer::singleShot(seconds * 1000 - 600, &window, [&window, path]() {
					auto *dlg = new PreferencesDialog(&window);
					dlg->setAttribute(Qt::WA_DeleteOnClose);
					dlg->show();
					QTimer::singleShot(200, dlg, [dlg, path]() { dlg->grab().save(path); });
				});
			}
			QTimer::singleShot(seconds * 1000, &app, &QApplication::quit);
		}

		result = app.exec();
		finalize(runtime);
	}
	// The project holds engine handles: destroy it while the Runtime is alive
	// (its static singleton would otherwise die in atexit handlers, after the
	// Runtime — a use-after-free).
	Project::destroy();
	return result;
#else
	show_usage();
	return 1;
#endif
}
