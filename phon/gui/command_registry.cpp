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
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 **********************************************************************************************************************/

#include <cassert>
#include <QHash>
#include <phon/gui/command_registry.hpp>

namespace phonometrica {

namespace {

const char *const ID_PROPERTY = "commandId";

QHash<QString, QList<QAction *>> &bound_actions()
{
	static QHash<QString, QList<QAction *>> actions;
	return actions;
}

} // anonymous namespace

const std::vector<CommandRegistry::Command> &CommandRegistry::commands()
{
	// Built at the first call, once there is an application: the standard keys depend on the platform.
	static const std::vector<Command> commands = [] {
		std::vector<Command> list;
		auto window = [&list](const char *id, const QString &label, const QKeySequence &key = {}) {
			list.push_back({ QString::fromLatin1(id), label, Scope::Window, key });
		};
		// File
		window("annotation.new", tr("New annotation..."));
		window("script.new", tr("New script"), QKeySequence::New);
		window("note.new", tr("New note"));
		window("project.open", tr("Open project..."), Qt::CTRL | Qt::Key_O);
		window("project.open_recent", tr("Open most recent project"), Qt::CTRL | Qt::SHIFT | Qt::Key_O);
		window("project.add_files", tr("Add files to project..."), Qt::CTRL | Qt::SHIFT | Qt::Key_A);
		window("project.add_folder", tr("Add content of directory to project..."));
		window("project.save", tr("Save project"), Qt::CTRL | Qt::SHIFT | Qt::Key_S);
		window("project.save_as", tr("Save project as..."));
		window("app.preferences", tr("Preferences..."));
		window("project.locate_missing_files", tr("Locate missing files..."));
		window("annotation.import_elan", tr("Import ELAN files (.eaf)..."));
		window("project.import_metadata", tr("Import metadata from CSV file..."));
		window("annotation.export_text", tr("Export annotation(s) to plain text..."));
		window("annotation.export_elan", tr("Export annotation to ELAN..."));
		window("project.export_metadata", tr("Export project metadata to CSV file..."));
		window("view.close", tr("Close current view"), Qt::CTRL | Qt::Key_W);
		window("view.close_all", tr("Close all views"), Qt::CTRL | Qt::SHIFT | Qt::Key_W);
		window("project.close", tr("Close project"));
		window("app.quit", tr("Quit"), QKeySequence::Quit);

		// Edit
		window("edit.undo", tr("Undo"), QKeySequence::Undo);
		window("edit.redo", tr("Redo"), QKeySequence::Redo);
		window("edit.find", tr("Find..."), QKeySequence::Find);
		window("edit.replace", tr("Replace..."), Qt::CTRL | Qt::Key_H);

		// Not in the menus: they act on the current view, as its own buttons do
		window("view.save", tr("Save current view"), QKeySequence::Save);
		window("view.run", tr("Run current view"), Qt::CTRL | Qt::Key_Return);

		// Speech
		window("sound.record", tr("Record sound..."));
		window("sound.resample", tr("Resample..."));
		window("sound.convert_to_mono", tr("Convert to mono..."));
		window("sound.remove_dc_offset_and_hum", tr("Remove DC offset and hum..."));
		window("sound.filter", tr("Filter..."));
		window("sound.change_amplitude", tr("Change amplitude..."));
		window("sound.convert_format", tr("Convert format..."));
		window("sound.anonymize", tr("Anonymize..."));
		window("speech.find_silences", tr("Find silences..."));
		window("speech.transcribe", tr("Transcribe audio..."));
		window("speech.tag", tr("Tag transcriptions..."));
		window("speech.phonetize", tr("Phonetize transcriptions..."));
		window("speech.align", tr("Align transcriptions..."));

		// Analysis
		window("query.find_in_annotations", tr("Find in annotations..."), Qt::CTRL | Qt::SHIFT | Qt::Key_F);
		window("query.measure_formants", tr("Measure formants..."));
		window("query.measure_pitch", tr("Measure pitch..."));
		window("query.measure_voice_quality", tr("Measure voice quality..."));
		window("query.measure_intensity", tr("Measure intensity..."));
		window("query.measure_spectral_shape", tr("Measure spectral shape..."));
		window("query.edit_last", tr("Edit last query..."), Qt::CTRL | Qt::Key_L);
		window("data.analyze", tr("Analyze data..."));
		window("data.visualize", tr("Visualize data..."));

		// Tools
		window("script.run_file", tr("Run script..."));
		window("protocol.build", tr("Build coding protocol..."));
		window("plugins.manage", tr("Manage plugins..."));
		window("plugins.install_from_github", tr("Install plugin from GitHub..."));
		window("plugins.install_from_zip", tr("Install plugin from ZIP..."));
		window("plugins.check_for_updates", tr("Check for plugin updates"));
		window("plugins.reload_all", tr("Reload all plugins"));
		window("plugins.new", tr("New plugin..."));
		window("plugins.edit_files", tr("Edit plugin files..."));
		window("plugins.build_zip", tr("Build plugin ZIP..."));
		window("plugins.guide", tr("Plugin guide"));

		// Window
		window("window.command_palette", tr("Command palette..."), Qt::CTRL | Qt::Key_K);
		window("window.file_manager", tr("File manager"));
		window("window.utilities", tr("Utilities"));
		window("window.inspector", tr("Inspector"));
		window("window.maximize_viewer", tr("Maximize viewer"), Qt::CTRL | Qt::Key_Up);
		window("window.restore_layout", tr("Restore default layout"), Qt::CTRL | Qt::SHIFT | Qt::Key_Up);

		// Help
		window("help.documentation", tr("Documentation"), QKeySequence::HelpContents);
		window("help.scripting", tr("Scripting"));
		window("help.website", tr("Go to website"));
		window("help.acknowledgements", tr("Acknowledgements"));
		window("help.license", tr("License"));
		window("help.sound_information", tr("Sound information"));
		window("app.check_for_updates", tr("Check for Updates..."));
		window("app.about", tr("About Phonometrica"));
		return list;
	}();
	return commands;
}

const CommandRegistry::Command *CommandRegistry::find(const QString &id)
{
	for (auto &command : commands())
		if (command.id == id) return &command;
	return nullptr;
}

void CommandRegistry::bind(QAction *action, const char *id)
{
	auto *command = find(QString::fromLatin1(id));
	assert(command && "this command is missing from the table");
	if (!command)
		return;
	assert(CommandRegistry::id(action).isEmpty());
	action->setProperty(ID_PROPERTY, command->id);
	action->setShortcut(command->key);
	bound_actions()[command->id].append(action);
	QObject::connect(action, &QObject::destroyed, [action, id = command->id]() {
		bound_actions()[id].removeOne(action);
	});
}

QAction *CommandRegistry::add(QMenu *menu, const char *id)
{
	auto *command = find(QString::fromLatin1(id));
	auto *action = menu->addAction(command ? command->label : QString::fromLatin1(id));
	bind(action, id);
	return action;
}

QString CommandRegistry::id(const QAction *action)
{
	return action->property(ID_PROPERTY).toString();
}

QList<QAction *> CommandRegistry::actions(const QString &id)
{
	return bound_actions().value(id);
}

} // namespace phonometrica
