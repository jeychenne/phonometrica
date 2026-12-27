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
 * Usage: test_command_registry <folder std> <sound file>                                                                           *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cstdio>
#include <set>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QLabel>
#include <QMenuBar>
#include <QRegularExpression>
#include <QShortcut>
#include <QTemporaryDir>
#include <QToolBar>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/definitions.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/note_view.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/sound_view.hpp>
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
	static const QRegularExpression form(QStringLiteral("^[a-z]+(_[a-z]+)*\\.[a-z0-9]+(_[a-z0-9]+)*$"));
	std::set<QString> ids;
	bool well_formed = true, unique = true, labelled = true, keys_unique = true, escape = false;
	for (auto &command : CommandRegistry::commands())
	{
		well_formed = well_formed && form.match(command.id).hasMatch() && !command.id.startsWith(QStringLiteral("plugin."));
		unique = ids.insert(command.id).second && unique;
		labelled = labelled && !command.label.isEmpty();
		escape = escape || command.key == QKeySequence(Qt::Key_Escape);
		for (auto &other : CommandRegistry::commands())
		{
			if (&other == &command)
				break;
			if (!command.key.isEmpty() && command.key == other.key && CommandRegistry::overlap(command.scope, other.scope))
			{
				std::printf("same key: %s, %s\n", command.id.toUtf8().constData(), other.id.toUtf8().constData());
				keys_unique = false;
			}
		}
	}
	check(ids.size() > 200, QStringLiteral("the table has the commands of the main window and of the views"));
	check(well_formed, QStringLiteral("identifiers read <subject>.<name>, and leave plugin. to plugins"));
	check(unique, QStringLiteral("no identifier is used twice"));
	check(labelled, QStringLiteral("every command has a label"));
	check(keys_unique, QStringLiteral("no key is used twice in the same place"));
	check(!escape, QStringLiteral("Escape is not the key of a command"));
	check(!CommandRegistry::find(QStringLiteral("project.unknown")), QStringLiteral("an unknown command is not found"));
}

static void check_scopes()
{
	using Scope = CommandRegistry::Scope;
	auto overlap = &CommandRegistry::overlap;
	check(overlap(Scope::Window, Scope::Note) && overlap(Scope::Script, Scope::Window), QStringLiteral("the keys of the window work in every view"));
	check(overlap(Scope::Sound, Scope::Annotation) && overlap(Scope::Annotation, Scope::Sound), QStringLiteral("those of sounds work in annotations"));
	check(overlap(Scope::DataTable, Scope::Dataset) && !overlap(Scope::Concordance, Scope::Dataset), QStringLiteral("those of data tables, in both types"));
	check(!overlap(Scope::Sound, Scope::Script) && !overlap(Scope::Note, Scope::Annotation), QStringLiteral("two views can have the same key"));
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

// A view with a button, a menu and a key of the window.
class TestView final : public View
{
public:

	QString label() const override { return QStringLiteral("test"); }
};

static const CommandRegistry::Command *press(int key, Qt::KeyboardModifiers modifiers, CommandRegistry::Scope scope)
{
	QKeyEvent event(QEvent::KeyPress, key, modifiers);
	return CommandRegistry::pressed(&event, scope);
}

static void check_keys()
{
	using Scope = CommandRegistry::Scope;
	const auto id = QStringLiteral("sound.zoom_in");
	const QKeySequence key(Qt::CTRL | Qt::ALT | Qt::Key_Z);
	auto *view = new TestView;
	auto *bar = new QToolBar(view);
	auto *button = view->addCommand(bar, "sound.zoom_in");
	auto *label = new QLabel(view);
	auto update = [label]() { label->setText(CommandRegistry::keyText("sound.zoom_in")); };
	CommandRegistry::followKeys(label, update);
	auto *find = view->addCommandKey("edit.find");
	auto *menu = new QMenu(view);
	auto *replaced = view->addCommand(bar, "sound.zoom_out");
	replaced->setToolTip(QStringLiteral("No sound"));

	check(view->actions().contains(button) && button->shortcutContext() == Qt::WidgetWithChildrenShortcut, QStringLiteral("the command of a view works wherever the focus is in the view"));
	check(button->toolTip() == QStringLiteral("Zoom in"), QStringLiteral("the tooltip of a command without a key is its label"));
	check(find->shortcut() == QKeySequence(QKeySequence::Find) && find->text().isEmpty(), QStringLiteral("a view has the key of a command of the window"));

	CommandRegistry::setKey(id, key);
	CommandRegistry::setKey(QStringLiteral("sound.zoom_out"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Y));
	const auto shown = key.toString(QKeySequence::NativeText);
	check(button->shortcut() == key && button->toolTip() == QStringLiteral("Zoom in (%1)").arg(shown) && label->text() == shown,
	      QStringLiteral("a new key reaches the action, its tooltip and the other texts"));
	check(replaced->toolTip() == QStringLiteral("No sound"), QStringLiteral("but not a tooltip that says something else"));
	auto *later = view->addCommand(menu, "sound.zoom_in");
	check(later->shortcut() == key, QStringLiteral("an action created later has the new key"));
	auto *pressed = press(Qt::Key_Z, Qt::ControlModifier | Qt::AltModifier, Scope::Annotation);
	check(pressed && pressed->id == id, QStringLiteral("the new key is recognized"));
	check(!press(Qt::Key_Z, Qt::ControlModifier | Qt::AltModifier, Scope::Script), QStringLiteral("only where the command works"));

	CommandRegistry::setKey(id, {});
	check(button->shortcut().isEmpty() && button->toolTip() == QStringLiteral("Zoom in") && label->text().isEmpty(), QStringLiteral("a key can be removed"));
	CommandRegistry::setKey(QStringLiteral("edit.find"), {});
	check(find->shortcut().isEmpty() && !press(Qt::Key_F, Qt::ControlModifier, Scope::Script), QStringLiteral("even if the command has one by default"));
	for (auto *name : { "edit.find", "sound.zoom_in", "sound.zoom_out" })
		CommandRegistry::setKey(QString::fromLatin1(name), CommandRegistry::find(QString::fromLatin1(name))->key);
	check(find->shortcut() == QKeySequence(QKeySequence::Find), QStringLiteral("and given back"));

	auto *comment = press(Qt::Key_Slash, Qt::ControlModifier | Qt::ShiftModifier, Scope::Script);
	check(comment && comment->id == QStringLiteral("script.toggle_comment"), QStringLiteral("a sign can be typed with Shift"));
	check(!press(Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier, Scope::Script), QStringLiteral("but not a letter"));
	delete view;
	CommandRegistry::setKey(id, key);
	CommandRegistry::setKey(id, {});
	check(CommandRegistry::actions(id).isEmpty(), QStringLiteral("a view that is closed is forgotten"));
}

// Every command with this scope has one action in the view, with its key, and its label unless `free_labels` has it.
static void check_view(View &view, CommandRegistry::Scope scope, const QString &name, const QStringList &free_labels = {})
{
	QStringList wrong;
	for (auto &command : CommandRegistry::commands())
	{
		if (command.scope != scope)
			continue;
		QList<QAction *> actions;
		for (auto *action : CommandRegistry::actions(command.id))
			if (view.actions().contains(action)) actions << action;
		if (actions.size() != 1 || actions[0]->shortcut() != command.key
		    || (actions[0]->text() != command.label && !free_labels.contains(command.id)))
			wrong << command.id;
	}
	check(wrong.isEmpty(), QStringLiteral("every command of %1 has one action, with its label and its key %2").arg(name, wrong.join(QStringLiteral(", "))));

	QStringList by_hand;
	for (auto *action : view.findChildren<QAction *>())
		if (!action->shortcut().isEmpty() && CommandRegistry::id(action).isEmpty() && !qobject_cast<QLineEdit *>(action->parent()))
			by_hand << action->text();
	check(by_hand.isEmpty(), QStringLiteral("no key of %1 is written by hand %2").arg(name, by_hand.join(QStringLiteral(", "))));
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
		if (command.scope != CommandRegistry::Scope::Window)
			continue;
		auto actions = CommandRegistry::actions(command.id);
		if (actions.size() != 1 || actions[0]->shortcut() != command.key
		    || (!actions[0]->text().isEmpty() && actions[0]->text() != command.label))
			wrong.append(command.id);
	}
	check(wrong.isEmpty(), QStringLiteral("every command has one action, with its label and its key %1").arg(wrong.join(QStringLiteral(", "))));
}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::printf("Usage: test_command_registry <folder std> <sound file>\n");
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
	check_scopes();
	check_binding();
	check_keys();
	{
		MainWindow window(rt);
		Settings::post_initialize();
		window.postInitialize();

		check_window(window);

		// The search of the file manager has the key of the command Find.
		const auto find = QStringLiteral("edit.find");
		const auto default_key = CommandRegistry::key(find);
		auto count = [&window](const QKeySequence &key) {
			int n = 0;
			for (auto *shortcut : window.findChildren<QShortcut *>()) n += shortcut->key() == key;
			return n;
		};
		const QKeySequence other(Qt::CTRL | Qt::ALT | Qt::Key_Z);
		const int before = count(default_key);
		CommandRegistry::setKey(find, other);
		check(before == 1 && count(default_key) == 0 && count(other) == 1, QStringLiteral("the file manager follows the key of Find"));
		CommandRegistry::setKey(find, default_key);

		using Scope = CommandRegistry::Scope;
		ScriptView script(rt, Handle<Script>::make(Project::get()->scripts().get()));
		check_view(script, Scope::Script, QStringLiteral("scripts"), { QStringLiteral("script.write_init") });
		NoteView note(Handle<Note>::make(Project::get()->data().get()));
		check_view(note, Scope::Note, QStringLiteral("notes"));
		SoundView sound(Handle<Sound>::make(nullptr, String(argv[2])));
		check_view(sound, Scope::Sound, QStringLiteral("sounds"));
	}
	check(CommandRegistry::actions(QStringLiteral("project.open")).isEmpty(), QStringLiteral("nothing is left once the window is closed"));

	Project::destroy();
	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d test(s) failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
