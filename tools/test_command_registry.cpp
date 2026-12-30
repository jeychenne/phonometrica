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
#include <QFileInfo>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QTemporaryDir>
#include <QToolBar>
#include <QTreeWidget>
#include <phon/runtime.hpp>
#include <phon/application/project.hpp>
#include <phon/application/settings.hpp>
#include <phon/definitions.hpp>
#include <phon/gui/command_registry.hpp>
#include <phon/gui/main_window.hpp>
#include <phon/gui/note_view.hpp>
#include <phon/gui/plugin_commands.hpp>
#include <phon/gui/script_view.hpp>
#include <phon/gui/shortcuts_page.hpp>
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

static void check_plugins()
{
	using Scope = CommandRegistry::Scope;
	auto add = [](const char *name, const QKeySequence &key) {
		return CommandRegistry::addPluginCommand(QStringLiteral("plugin.test.") + QString::fromLatin1(name), QStringLiteral("Test"), key, QStringLiteral("Test tools")).reason;
	};
	auto key_of = [](const char *name) { return CommandRegistry::key(QStringLiteral("plugin.test.") + QString::fromLatin1(name)); };
	const QKeySequence free(Qt::CTRL | Qt::SHIFT | Qt::Key_L);

	check(add("free", free).isEmpty() && key_of("free") == free, QStringLiteral("a plugin can have a key that is free"));
	auto *pressed = press(Qt::Key_L, Qt::ControlModifier | Qt::ShiftModifier, Scope::Script);
	check(pressed && pressed->id == QStringLiteral("plugin.test.free"), QStringLiteral("it works in every view"));
	auto problem = add("other", free);
	check(problem.contains(QStringLiteral("Test")) && key_of("other").isEmpty(), QStringLiteral("but not that of another plugin"));
	problem = add("window", QKeySequence::Save);
	check(problem.contains(QStringLiteral("Save")) && key_of("window").isEmpty(), QStringLiteral("nor that of a command of the window"));
	problem = add("view", Qt::Key_F6);
	check(problem.contains(QStringLiteral("Get formants")) && key_of("view").isEmpty(), QStringLiteral("nor that of a command of a view"));
	check(!add("space", Qt::Key_Space).isEmpty() && !add("letter", Qt::Key_K).isEmpty() && !add("copy", QKeySequence::Copy).isEmpty()
	      && !add("chord", QKeySequence(QStringLiteral("Ctrl+D, D"))).isEmpty(), QStringLiteral("nor a key used to type or to edit, nor two keys"));
	CommandRegistry::reserveKey(Qt::ALT | Qt::Key_J, QStringLiteral("Test menu"));
	check(add("menu", Qt::ALT | Qt::Key_J).contains(QStringLiteral("Test menu")), QStringLiteral("nor that of a menu"));
	check(add("function", Qt::Key_F4).isEmpty(), QStringLiteral("a function key needs no modifier"));

	// The choice of the user comes first, and survives the plugin.
	const QKeySequence chosen(Qt::CTRL | Qt::ALT | Qt::Key_L);
	QMenu menu;
	auto *action = menu.addAction(QStringLiteral("Test"));
	const auto id = QStringLiteral("plugin.test.free");
	CommandRegistry::bind(action, id);
	CommandRegistry::setKey(id, chosen);
	check(action->shortcut() == chosen, QStringLiteral("the user can give another key to a command of a plugin"));
	CommandRegistry::removePluginCommand(id);
	delete action;
	check(!CommandRegistry::find(id) && key_of("other") == free, QStringLiteral("a command that is removed gives its key to the next one that asks for it"));
	check(add("free", free).isEmpty() && key_of("free") == chosen, QStringLiteral("and the choice of the user is remembered"));
	const auto taken = QKeySequence(Qt::CTRL | Qt::Key_K);
	CommandRegistry::setKey(id, taken);
	const auto palette = QStringLiteral("window.command_palette");
	check(key_of("free") == taken && CommandRegistry::key(palette).isEmpty(), QStringLiteral("the user can give it the key of the application"));
	CommandRegistry::removePluginCommand(id);
	check(CommandRegistry::key(palette) == taken, QStringLiteral("which gets it back without the plugin"));
	CommandRegistry::setKey(id, {});
	for (auto *command : CommandRegistry::pluginCommands())
		CommandRegistry::removePluginCommand(QString(command->id));
	check(CommandRegistry::pluginCommands().empty(), QStringLiteral("no command of a plugin is left"));

	QStringList wrong;
	for (auto &command : CommandRegistry::commands())
		if (!command.key.isEmpty() && !CommandRegistry::keyProblem(command.key, command.scope, command.id).isEmpty())
			wrong << command.id + QStringLiteral(" (") + command.key.toString() + QStringLiteral(": ")
			         + CommandRegistry::keyProblem(command.key, command.scope, command.id) + QLatin1Char(')');
	check(wrong.isEmpty(), QStringLiteral("the keys of the application follow the same rules %1").arg(wrong.join(QStringLiteral(", "))));
}

static void check_choices()
{
	const auto palette = QStringLiteral("window.command_palette"), zoom = QStringLiteral("sound.zoom_in");
	const auto formants = QStringLiteral("sound.get_formants"), script = QStringLiteral("script.debug");
	const QKeySequence key(Qt::CTRL | Qt::Key_K);
	CommandRegistry::Keys chosen;
	auto key_of = [&](const QString &id) { return CommandRegistry::resolve(chosen).value(id); };

	CommandRegistry::choose(chosen, zoom, key);
	check(key_of(zoom) == key && key_of(palette).isEmpty() && chosen.size() == 1, QStringLiteral("a choice comes before a default key"));
	check(CommandRegistry::key(palette) == key, QStringLiteral("nothing changes until the choices are applied"));
	CommandRegistry::choose(chosen, palette, key);
	check(key_of(palette) == key && key_of(zoom).isEmpty(), QStringLiteral("a default key can be taken back"));
	check(!chosen.contains(palette), QStringLiteral("only the differences are kept"));
	chosen.clear();
	CommandRegistry::choose(chosen, zoom, Qt::Key_F9);
	check(key_of(QStringLiteral("sound.get_voice_report")).isEmpty() && key_of(QStringLiteral("script.toggle_breakpoint")) == QKeySequence(Qt::Key_F9),
	      QStringLiteral("only the commands of the same place lose it"));
	CommandRegistry::choose(chosen, palette, Qt::Key_F6);
	check(key_of(formants).isEmpty(), QStringLiteral("a key of the window is taken from the views"));
	chosen = { { zoom, key }, { formants, key }, { script, {} } };
	check(key_of(zoom) == key && key_of(formants).isEmpty() && key_of(script).isEmpty(), QStringLiteral("two choices never give the same key"));

	// In the settings.
	chosen.clear();
	CommandRegistry::choose(chosen, zoom, key);
	CommandRegistry::choose(chosen, script, {});
	CommandRegistry::setChosenKeys(chosen);
	Settings::set_value("shortcuts", "plugin.absent.command", "Ctrl+J");
	CommandRegistry::saveKeys();
	auto saved = [](const QString &id) { return Settings::get_value("shortcuts", String(id.toUtf8().constData())); };
	check(saved(zoom).is<String>() && saved(zoom).to<String>() == "Ctrl+K" && saved(script).is<String>() && saved(script).to<String>().empty() && saved(palette).is_null(),
	      QStringLiteral("the settings have the choices only"));
	CommandRegistry::setChosenKeys({});
	check(CommandRegistry::key(palette) == key, QStringLiteral("without choices, the default keys are back"));
	CommandRegistry::loadKeys();
	check(CommandRegistry::key(zoom) == key && CommandRegistry::key(script).isEmpty() && CommandRegistry::key(palette).isEmpty(),
	      QStringLiteral("the choices are read"));
	CommandRegistry::addPluginCommand(QStringLiteral("plugin.absent.command"), QStringLiteral("Test"), {}, QStringLiteral("Test"));
	check(CommandRegistry::key(QStringLiteral("plugin.absent.command")) == QKeySequence(Qt::CTRL | Qt::Key_J), QStringLiteral("including those of a plugin that is loaded later"));
	CommandRegistry::removePluginCommand(QStringLiteral("plugin.absent.command"));
	Settings::set_value("shortcuts", "plugin.absent-too.command", "Ctrl+J");
	CommandRegistry::forgetPluginKeys(QStringLiteral("Absent"));
	check(saved(QStringLiteral("plugin.absent.command")).is_null() && !CommandRegistry::chosenKeys().contains(QStringLiteral("plugin.absent.command")),
	      QStringLiteral("the keys of a plugin that is uninstalled are forgotten"));
	check(saved(QStringLiteral("plugin.absent-too.command")).is<String>() && CommandRegistry::key(zoom) == key, QStringLiteral("not those of the others"));
	Settings::remove_value("shortcuts", "plugin.absent-too.command");
	Settings::set_value("shortcuts", "sound.zoom_out", "Space");
	Settings::set_value("shortcuts", "sound.zoom_in", intptr_t(3));
	CommandRegistry::loadKeys();
	check(CommandRegistry::key(QStringLiteral("sound.zoom_out")).isEmpty() && CommandRegistry::key(zoom).isEmpty(), QStringLiteral("a value that is not valid is ignored"));
	for (auto *id : { "sound.zoom_out", "sound.zoom_in", "script.debug", "plugin.absent.command" })
		Settings::remove_value("shortcuts", id);
	CommandRegistry::loadKeys();

	std::set<std::pair<int, QString>> titles;
	bool unique = true;
	for (auto &command : CommandRegistry::commands())
	{
		const bool added = titles.insert({ int(command.scope), command.title() }).second;
		if (!added) std::printf("same title: %s\n", command.id.toUtf8().constData());
		unique = unique && added;
	}
	check(unique, QStringLiteral("two commands of a view do not have the same title in the list"));
}

static void check_page()
{
	ShortcutsPage page;
	auto *tree = page.findChild<QTreeWidget *>();
	auto *edit = page.findChild<QKeySequenceEdit *>();
	auto *search = page.findChild<QLineEdit *>(QStringLiteral("shortcutSearch"));
	auto *message = page.findChild<QLabel *>(QStringLiteral("shortcutMessage"));
	auto button = [&page](const char *text) {
		for (auto *b : page.findChildren<QPushButton *>())
			if (b->text() == QString::fromLatin1(text)) return b;
		return (QPushButton *) nullptr;
	};
	auto row = [tree](const char *title) {
		for (auto *item : tree->findItems(QString::fromLatin1(title), Qt::MatchExactly | Qt::MatchRecursive))
			if (item->parent()) return item;
		return (QTreeWidgetItem *) nullptr;
	};
	auto press_key = [edit](int key, Qt::KeyboardModifiers modifiers) {
		QKeyEvent down(QEvent::KeyPress, key, modifiers), up(QEvent::KeyRelease, key, modifiers);
		QApplication::sendEvent(edit, &down);
		QApplication::sendEvent(edit, &up);
	};
	auto shown = [](const QKeySequence &key) { return key.toString(QKeySequence::NativeText); };
	const auto palette = QStringLiteral("window.command_palette"), zoom = QStringLiteral("sound.zoom_in");
	const QKeySequence taken(Qt::CTRL | Qt::Key_K), free(Qt::CTRL | Qt::Key_J);

	int rows = 0;
	for (int i = 0; i < tree->topLevelItemCount(); i++) rows += tree->topLevelItem(i)->childCount();
	check(rows == int(CommandRegistry::commands().size()), QStringLiteral("the page has every command"));
	check(!edit->isEnabled(), QStringLiteral("nothing can be changed without a command"));
	tree->setCurrentItem(row("Zoom in"));
	press_key(Qt::Key_J, Qt::ControlModifier);
	check(row("Zoom in")->text(1) == shown(free) && CommandRegistry::key(zoom).isEmpty(), QStringLiteral("a free key is given in the list"));
	press_key(Qt::Key_L, Qt::NoModifier);
	check(row("Zoom in")->text(1) == shown(free) && message->text().contains(QStringLiteral("cannot")) && button("Reassign")->isHidden(), QStringLiteral("a letter is refused"));
	press_key(Qt::Key_K, Qt::ControlModifier);
	check(row("Zoom in")->text(1) == shown(free) && message->text().contains(QStringLiteral("Command palette")) && !button("Reassign")->isHidden(),
	      QStringLiteral("the key of another command needs a confirmation"));
	button("Reassign")->click();
	check(row("Zoom in")->text(1) == shown(taken) && row("Command palette...")->text(1).isEmpty() && button("Reassign")->isHidden(), QStringLiteral("which gives it"));
	search->setText(QStringLiteral("formants"));
	check(row("Get formants")->isHidden() == false && row("Zoom in")->isHidden() && !tree->currentItem(), QStringLiteral("the search hides the other commands"));
	search->setText(shown(taken));
	check(!row("Zoom in")->isHidden() && row("Get formants")->isHidden(), QStringLiteral("and finds a key"));
	page.apply();
	check(CommandRegistry::key(zoom) == taken && CommandRegistry::key(palette).isEmpty(), QStringLiteral("the keys change when the page is applied"));
	search->clear();
	tree->setCurrentItem(row("Command palette..."));
	button("Default")->click();
	check(!button("Reassign")->isHidden(), QStringLiteral("a default key that was given to another command needs a confirmation too"));
	button("Default shortcuts")->click();
	check(row("Zoom in")->text(1).isEmpty() && row("Command palette...")->text(1) == shown(taken), QStringLiteral("all the default keys can be given back"));
	tree->setCurrentItem(row("Command palette..."));
	button("Remove")->click();
	check(row("Command palette...")->text(1).isEmpty() && button("Default")->isEnabled(), QStringLiteral("a key can be removed in the list"));
	page.reset();
	page.apply();
	check(CommandRegistry::chosenKeys().isEmpty() && Settings::get_value("shortcuts", "sound.zoom_in").is_null(), QStringLiteral("no choice is left"));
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

// A plugin with a command in several places, in the settings folder of the test.
static void write_plugin()
{
	const auto folder = QString::fromUtf8(Settings::plugin_directory().data()) + QStringLiteral("/test-tools");
	auto write = [&folder](const char *name, const char *text) {
		QFile file(folder + QLatin1Char('/') + QString::fromLatin1(name));
		QDir().mkpath(QFileInfo(file).path());
		(void) file.open(QIODevice::WriteOnly);
		file.write(text);
	};
	write("description.phon", R"({ "name": "Test tools", "actions": [
		{ "name": "Import test", "target": "import.phon", "where": "file.import", "shortcut": "Ctrl+Shift+L" },
		{ "name": "Check event", "target": "check.phon", "where": ["annotation.toolbar", "annotation.layer", "sound.measure"],
		  "when": ["annotation", "event"], "shortcut": "Ctrl+S" },
		{ "name": "Odd", "target": "check.phon", "id": "odd", "where": "nowhere", "when": "never", "shortcut": "Ctrl+Nokey" } ] })");
	write("Scripts/import.phon", "print(1)\n");
	write("Scripts/check.phon", "print(1)\n");
}

static void check_plugin_menus(MainWindow &window)
{
	auto action = [](const char *id) {
		auto actions = CommandRegistry::actions(QStringLiteral("plugin.test-tools.") + QString::fromLatin1(id));
		return actions.size() == 1 ? actions[0] : nullptr;
	};
	auto *import = action("import"), *check_event = action("check"), *odd = action("odd");
	check(import && check_event && odd, QStringLiteral("the commands of a plugin are in the table"));
	if (!import || !check_event || !odd)
		return;
	check(import->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L), QStringLiteral("one has its key"));
	check(check_event->shortcut().isEmpty() && odd->shortcut().isEmpty(), QStringLiteral("a key that is taken or does not exist is left out"));

	QMenu *import_menu = nullptr;
	for (auto *menu : window.findChildren<QMenu *>())
		if (menu->title() == QStringLiteral("Import")) import_menu = menu;
	emit import_menu->aboutToShow();
	emit import_menu->aboutToHide();
	emit import_menu->aboutToShow();
	check(import_menu->actions().count(import) == 1 && import_menu->actions().last() == import, QStringLiteral("\"where\" adds it at the end of a menu, once"));
	check(import->isEnabled(), QStringLiteral("without \"when\", it is available"));

	SoundView sound(Handle<Sound>::make(nullptr, String(qgetenv("TEST_SOUND").constData())));
	QMenu *measure = nullptr;
	for (auto *menu : sound.findChildren<QMenu *>())
		if (menu->actions().contains(CommandRegistry::actions(QStringLiteral("sound.get_pitch")).value(0))) measure = menu;
	check(measure != nullptr, QStringLiteral("(the menu Measure)"));
	emit measure->aboutToShow();
	check(measure->actions().last() == check_event && !check_event->isEnabled(), QStringLiteral("a command whose conditions do not hold is grayed out"));
	emit measure->aboutToHide();
	check(check_event->isEnabled(), QStringLiteral("only while the menu is open, so that its key works later"));
	check(PluginCommands::instance().isUsed("annotation.toolbar") && !PluginCommands::instance().isUsed("speech"), QStringLiteral("the places that are used are known"));

	QPointer<QAction> old(check_event);
	CommandRegistry::actions(QStringLiteral("plugin_manager.reload_all")).value(0)->trigger();
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	check(old.isNull() && action("check") && action("import")->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L),
	      QStringLiteral("once the plugin is reloaded, its commands exist once, with their keys"));
	emit measure->aboutToShow();
	check(measure->actions().count(action("check")) == 1, QStringLiteral("and the views that are open have the new ones"));
	emit measure->aboutToHide();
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
	check_plugins();
	check_choices();
	check_page();
	{
		qputenv("TEST_SOUND", argv[2]);
		write_plugin();
		MainWindow window(rt);
		Settings::post_initialize();
		window.postInitialize();

		check_window(window);
		check_plugin_menus(window);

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
	check(CommandRegistry::actions(QStringLiteral("project.open")).isEmpty() && CommandRegistry::pluginCommands().empty(),
	      QStringLiteral("nothing is left once the window is closed"));

	Project::destroy();
	if (g_failures == 0) std::printf("\nAll tests passed\n");
	else std::printf("\n%d test(s) failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
