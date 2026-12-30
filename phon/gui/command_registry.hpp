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
 * Purpose: the commands of the interface, under identifiers that do not change, with their label, their default key   *
 * and the actions that run them.                                                                                      *
 *                                                                                                                     *
 **********************************************************************************************************************/

#ifndef PHONOMETRICA_COMMAND_REGISTRY_HPP
#define PHONOMETRICA_COMMAND_REGISTRY_HPP

#include <functional>
#include <vector>
#include <QAction>
#include <QCoreApplication>
#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QMenu>
#include <QString>

class QKeyEvent;

namespace phonometrica {

// The registry names the commands, it does not run them: an action keeps its slot, its icon and its enabled state. It is
// bound to its command when it is created, which gives it the key of the command. The entries of the main menus are made
// with add(), those of a view with View::addCommand().
//
// The identifiers are permanent, as the settings of the users refer to them: a command can change its label, its key or
// its menu, but not its identifier. They read `<subject>.<name>`; those that start with `plugin.` are kept for the
// commands of plugins.
//
// Not commands: the entries that depend on the data (recent projects, templates, coding protocols of a project...), the
// context menus, which concern the item under the mouse, and the commands whose key cannot be changed (Space, Escape...).
class CommandRegistry final
{
	Q_DECLARE_TR_FUNCTIONS(CommandRegistry)

public:

	// Where the key of a command works: anywhere in the main window, or in the views of some type.
	enum class Scope
	{
		Window,
		Sound,       // annotations too
		Annotation,
		Script,
		DataTable,   // concordances and datasets
		Concordance,
		Dataset,
		Note,
		Analysis
	};

	struct Command
	{
		QString id;
		QString label;
		Scope scope;
		QKeySequence key; // by default; may be empty
		QString group;    // the menu that makes the label clear when the command is shown elsewhere, or the name of the plugin

		// The label, with its menu: "Waveform scaling: Local scaling".
		QString title() const;
	};

	// The keys that the user chose, by command. An empty one means that the user removed the default key.
	using Keys = QHash<QString, QKeySequence>;

	// The commands of the application, in the order of the menus.
	static const std::vector<Command> &commands();

	// The commands of the plugins that are loaded. They work anywhere in the main window.
	static std::vector<const Command *> pluginCommands();

	// A key that a command of a plugin does not get, and the reason. Both are empty if all is well.
	struct Refusal
	{
		QKeySequence key;
		QString reason;
	};

	// `key` is the key by default. A plugin cannot take the key of another command, unless the user chose it.
	static Refusal addPluginCommand(const QString &id, const QString &label, const QKeySequence &key, const QString &plugin);

	// Its actions are deleted by their owner. A key that the user chose is remembered.
	static void removePluginCommand(const QString &id);

	// Forgets the keys that the user chose for the commands of `plugin`, given by its id (after it was uninstalled).
	static void forgetPluginKeys(const QString &plugin);

	// The reason why no command with this scope can have `key`: it does not exist, or it is needed to type or to move. Empty
	// if there is none.
	static QString fixedKeyProblem(const QKeySequence &key, Scope scope);

	// The same, or the command that already has `key` in the same place as the command `id`, which has this scope.
	static QString keyProblem(const QKeySequence &key, Scope scope, const QString &id);

	// A key that no command can have, and its use (the menus of the menu bar: Alt+F...).
	static void reserveKey(const QKeySequence &key, const QString &use);

	// The commands other than `id` that have `key` in the same place as a command with this scope, according to `keys`,
	// which comes from resolve().
	static QList<const Command *> holders(const QKeySequence &key, Scope scope, const QString &id, const Keys &keys);

	// The key of each command that has one. Two commands never have the same key in the same place, since Qt would then run
	// neither of them: the choices of the user come first, then the default keys of the application, then those of plugins.
	static Keys resolve(const Keys &chosen);

	// Adds a choice to `chosen`: the commands that have this key lose it.
	static void choose(Keys &chosen, const QString &id, const QKeySequence &key);

	// The choices of the user. When they change, the actions, the tooltips and the labels that show a key follow.
	static const Keys &chosenKeys();
	static void setChosenKeys(const Keys &chosen);

	// Reads them from the settings, or writes them there. Those of the plugins that are not loaded stay in the settings.
	static void loadKeys();
	static void saveKeys();

	// Null if there is no such command.
	static const Command *find(const QString &id);

	// Whether the keys of two commands with these scopes work in the same place, so that they must be different.
	static bool overlap(Scope a, Scope b);

	// The key of a command, empty if it has none.
	static QKeySequence key(const QString &id);

	// Changes the key of a command for as long as the application runs (see choose() and setChosenKeys()).
	static void setKey(const QString &id, const QKeySequence &key);

	// Whether a key press is the key of the command `id`.
	static bool matches(const QKeyEvent *event, const char *id);

	// The command that a key press runs in a view with this scope: a command of the window or of the view. Null if there
	// is none.
	static const Command *pressed(const QKeyEvent *event, Scope view);

	// Binds `action`, which keeps its text, to the command `id`, and gives it its key.
	static void bind(QAction *action, const QString &id);
	static void bind(QAction *action, const char *id) { bind(action, QString::fromLatin1(id)); }

	// Adds an entry for the command `id` to a menu or a toolbar, with its label and its key.
	static QAction *add(QWidget *menu, const char *id);

	template<class Receiver, class Slot>
	static QAction *add(QWidget *menu, const char *id, Receiver *receiver, Slot slot)
	{
		auto *action = add(menu, id);
		QObject::connect(action, &QAction::triggered, receiver, slot);
		return action;
	}

	// The command an action is bound to; empty if there is none.
	static QString id(const QAction *action);

	// The actions bound to a command, as long as they exist.
	static QList<QAction *> actions(const QString &id);

	// `text`, followed by the key of the command in parentheses if it has one.
	static QString withKey(const QString &text, const char *id);

	// The key of the command, as it is written on this platform.
	static QString keyText(const char *id);

	// Gives an action or a widget a tooltip that ends with the key of the command, and follows it.
	static void setToolTip(QObject *object, const QString &text, const char *id);

	// For the other texts that show a key: runs `update` now, and each time a key changes, as long as `context` exists.
	static void followKeys(QObject *context, const std::function<void()> &update);
};

} // namespace phonometrica

#endif // PHONOMETRICA_COMMAND_REGISTRY_HPP
