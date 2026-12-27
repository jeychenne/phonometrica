/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more        *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 27/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the commands of the interface: identifiers and keys of the table, and entries of the main menus.   *
 *                                                                                                                     *
 * Usage: test_command_registry <folder std>                                                                           *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cstdio>
#include <set>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMenuBar>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/definitions.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const QString &description)
{
	std::printf("%-100s %s\n", description.toUtf8().constData(), condition ? "ok" : "FAILED");
	if (!condition) ++g_failures;
}

static void check_table()
{
	static const QRegularExpression form(QStringLiteral("^[a-z]+\\.[a-z0-9]+(_[a-z0-9]+)*$"));
	std::set<QString> ids, keys;
	bool well_formed = true, unique = true, labelled = true, keys_unique = true;
	for (auto &command : CommandRegistry::commands())
	{
		well_formed = well_formed && form.match(command.id).hasMatch() && !command.id.startsWith(QStringLiteral("plugin."));
		unique = ids.insert(command.id).second && unique;
		labelled = labelled && !command.label.isEmpty();
		if (!command.key.isEmpty() && !keys.insert(command.key.toString()).second)
		{
			std::printf("used twice: %s\n", command.key.toString().toUtf8().constData());
			keys_unique = false;
		}
	}
	check(ids.size() > 60, QStringLiteral("the table has the commands of the main window"));
	check(well_formed, QStringLiteral("identifiers read <subject>.<name>, and leave plugin. to plugins"));
	check(unique, QStringLiteral("no identifier is used twice"));
	check(labelled, QStringLiteral("every command has a label"));
	check(keys_unique, QStringLiteral("no key is used twice in the window"));
	check(!keys.count(QKeySequence(Qt::Key_Escape).toString()), QStringLiteral("Escape is not the key of a command"));
	check(!CommandRegistry::find(QStringLiteral("project.unknown")), QStringLiteral("an unknown command is not found"));
}

static void check_binding()
{
	QMenu menu;
	int count = 0;
	auto *action = CommandRegistry::add(&menu, "project.open", &menu, [&count]() { count++; });
	auto id = QStringLiteral("project.open");
	auto *command = CommandRegistry::find(id);
	check(action->text() == command->label && action->shortcut() == command->key, QStringLiteral("an entry has the label and the key of its command"));
	check(CommandRegistry::id(action) == id && CommandRegistry::actions(id) == QList<QAction *>{ action }, QStringLiteral("and is bound to it"));
	action->trigger();
	check(count == 1, QStringLiteral("it runs its slot once"));
	delete action;
	check(CommandRegistry::actions(id).isEmpty(), QStringLiteral("an action that is deleted is forgotten"));
}

// The entries that depend on the data have no command.
static void collect_unbound(QMenu *menu, QStringList &result)
{
	static const QStringList data = { QStringLiteral("Recent projects"), QStringLiteral("New script from template"),
		QStringLiteral("Find with coding protocol") };
	for (auto *action : menu->actions())
	{
		if (action->isSeparator() || data.contains(action->text()))
			continue;
		if (action->menu())
			collect_unbound(action->menu(), result);
		else if (CommandRegistry::id(action).isEmpty())
			result.append(action->text());
	}
}

static void check_window(MainWindow &window)
{
	QStringList unbound;
	for (auto *action : window.menuBar()->actions())
		if (action->menu()) collect_unbound(action->menu(), unbound);
	check(unbound.isEmpty(), QStringLiteral("every entry of the main menus is a command %1").arg(unbound.join(QStringLiteral(", "))));

	QStringList wrong;
	for (auto &command : CommandRegistry::commands())
	{
		auto actions = CommandRegistry::actions(command.id);
		if (actions.size() != 1 || actions[0]->shortcut() != command.key
		    || (!actions[0]->text().isEmpty() && actions[0]->text() != command.label))
			wrong.append(command.id);
	}
	check(wrong.isEmpty(), QStringLiteral("every command has one action, with its label and its key %1").arg(wrong.join(QStringLiteral(", "))));
}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::printf("Usage: test_command_registry <folder std>\n");
		return 2;
	}

	// Settings of its own.
	QTemporaryDir home;
	QDir(home.path()).mkpath(QStringLiteral(".config"));
	QDir(home.path()).mkpath(QStringLiteral(".local/share"));
	qputenv("HOME", home.path().toLocal8Bit());
	qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral(".config")).toLocal8Bit());
	qputenv("XDG_DATA_HOME", home.filePath(QStringLiteral(".local/share")).toLocal8Bit());
	qputenv("PHON_GUI_SMOKE", "1");

	QApplication app(argc, argv);
	// As in phon/phonometrica.cpp, but the scripts of the application are read from their folder.
	const QString scripts = QString::fromLocal8Bit(argv[1]);
	Settings::load_script = [scripts](const String &name) -> String {
		QFile file(QStringLiteral("%1/%2.phon").arg(scripts, QString::fromUtf8(name.data(), (int) name.size())));
		(void) file.open(QIODevice::ReadOnly);
		auto bytes = file.readAll();
		return String(bytes.constData(), bytes.size());
	};
	Runtime rt;
	rt.add_global("phon", Variant::make(Table()));
	Project::preinitialize(rt);
	Project::create(rt);
	Project::initialize(rt);
	Settings::initialize(&rt, String(argv[0]));
	Settings::read();
	// The folder that contains the settings folder does not exist in the new home (Library/Application Support on macOS).
	QDir().mkpath(QString::fromUtf8(filesystem::application_directory().data()));
	run_script(rt, initialize);
	run_script(rt, signal);
	Theme::instance().initialize(app);
	check_table();
	check_binding();
	{
		MainWindow window(rt);
		Settings::post_initialize();
		window.postInitialize();

		check_window(window);
	}
	check(CommandRegistry::actions(QStringLiteral("project.open")).isEmpty(), QStringLiteral("nothing is left once the window is closed"));

	Project::destroy();
	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d test(s) failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
