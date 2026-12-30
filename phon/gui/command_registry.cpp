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
#include <memory>
#include <QHash>
#include <QKeyEvent>
#include <QWidget>
#include <phon/application/settings.hpp>
#include <phon/gui/command_registry.hpp>

namespace phonometrica {

namespace {

const char *const ID_PROPERTY = "commandId";

QHash<QString, QList<QAction *>> &bound_actions()
{
	static QHash<QString, QList<QAction *>> actions;
	return actions;
}

CommandRegistry::Keys &chosen_keys()
{
	static CommandRegistry::Keys keys;
	return keys;
}

// The result of resolve() for these choices.
CommandRegistry::Keys &current_keys()
{
	static CommandRegistry::Keys keys = CommandRegistry::resolve(chosen_keys());
	return keys;
}

String to_string(const QString &s)
{
	return String(s.toUtf8().constData());
}

// Pointers, as find() returns them.
std::vector<std::unique_ptr<CommandRegistry::Command>> &plugin_commands()
{
	static std::vector<std::unique_ptr<CommandRegistry::Command>> commands;
	return commands;
}

QList<std::pair<QKeySequence, QString>> &reserved_keys()
{
	static QList<std::pair<QKeySequence, QString>> keys;
	return keys;
}

struct ToolTip
{
	QString text;
	const char *id;
	QString shown;
};

QHash<QObject *, ToolTip> &tooltips()
{
	static QHash<QObject *, ToolTip> tips;
	return tips;
}

QHash<QObject *, QList<std::function<void()>>> &followers()
{
	static QHash<QObject *, QList<std::function<void()>>> updates;
	return updates;
}

} // anonymous namespace

const std::vector<CommandRegistry::Command> &CommandRegistry::commands()
{
	// Built at the first call, once there is an application: the standard keys depend on the platform.
	static const std::vector<Command> commands = [] {
		std::vector<Command> list;
		auto scope = Scope::Window;
		QString group;
		auto add = [&](const char *id, const QString &label, const QKeySequence &key = {}) {
			list.push_back({ QString::fromLatin1(id), label, scope, key, group });
		};

		// File
		add("annotation.new", tr("New annotation..."));
		add("script.new", tr("New script"), QKeySequence::New);
		add("note.new", tr("New note"));
		add("project.open", tr("Open project..."), Qt::CTRL | Qt::Key_O);
		add("project.open_recent", tr("Open most recent project"), Qt::CTRL | Qt::SHIFT | Qt::Key_O);
		add("project.add_files", tr("Add files to project..."), Qt::CTRL | Qt::SHIFT | Qt::Key_A);
		add("project.add_folder", tr("Add content of directory to project..."));
		add("project.save", tr("Save project"), Qt::CTRL | Qt::SHIFT | Qt::Key_S);
		add("project.save_as", tr("Save project as..."));
		add("app.preferences", tr("Preferences..."));
		add("project.locate_missing_files", tr("Locate missing files..."));
		add("annotation.import_elan", tr("Import ELAN files (.eaf)..."));
		add("project.import_metadata", tr("Import metadata from file..."));
		add("annotation.export_text", tr("Export annotation(s) to plain text..."));
		add("annotation.export_elan", tr("Export annotation to ELAN..."));
		add("project.export_metadata", tr("Export project metadata to file..."));
		add("view.close", tr("Close current view"), Qt::CTRL | Qt::Key_W);
		add("view.close_all", tr("Close all views"), Qt::CTRL | Qt::SHIFT | Qt::Key_W);
		add("project.close", tr("Close project"));
		add("app.quit", tr("Quit"), QKeySequence::Quit);

		// Edit
		add("edit.undo", tr("Undo"), QKeySequence::Undo);
		add("edit.redo", tr("Redo"), QKeySequence::Redo);
		add("edit.find", tr("Find..."), QKeySequence::Find);
		add("edit.replace", tr("Replace..."), Qt::CTRL | Qt::Key_H);

		// Not in the menus: they act on the current view, as its own buttons do
		add("view.save", tr("Save current view"), QKeySequence::Save);
		add("view.run", tr("Run current view"), Qt::CTRL | Qt::Key_Return);

		// Speech
		add("sound.record", tr("Record sound..."));
		add("sound.resample", tr("Resample..."));
		add("sound.convert_to_mono", tr("Convert to mono..."));
		add("sound.remove_dc_offset_and_hum", tr("Remove DC offset and hum..."));
		add("sound.filter", tr("Filter..."));
		add("sound.change_amplitude", tr("Change amplitude..."));
		add("sound.convert_format", tr("Convert format..."));
		add("sound.anonymize", tr("Anonymize..."));
		add("speech.find_silences", tr("Find silences..."));
		add("speech.transcribe", tr("Transcribe audio..."));
		add("speech.tag", tr("Tag transcriptions..."));
		add("speech.phonetize", tr("Phonetize transcriptions..."));
		add("speech.align", tr("Align transcriptions..."));

		// Analysis
		add("query.find_in_annotations", tr("Find in annotations..."), Qt::CTRL | Qt::SHIFT | Qt::Key_F);
		add("query.measure_formants", tr("Measure formants..."));
		add("query.measure_pitch", tr("Measure pitch..."));
		add("query.measure_voice_quality", tr("Measure voice quality..."));
		add("query.measure_intensity", tr("Measure intensity..."));
		add("query.measure_spectral_shape", tr("Measure spectral shape..."));
		add("query.edit_last", tr("Edit last query..."), Qt::CTRL | Qt::Key_L);
		add("data.analyze", tr("Analyze data..."));
		add("data.visualize", tr("Visualize data..."));

		// Tools
		add("script.run_file", tr("Run script..."));
		add("protocol.build", tr("Build coding protocol..."));
		add("plugin_manager.manage", tr("Manage plugins..."));
		add("plugin_manager.install_from_github", tr("Install plugin from GitHub..."));
		add("plugin_manager.install_from_zip", tr("Install plugin from ZIP..."));
		add("plugin_manager.check_for_updates", tr("Check for plugin updates"));
		add("plugin_manager.reload_all", tr("Reload all plugins"));
		add("plugin_manager.new", tr("New plugin..."));
		add("plugin_manager.edit_files", tr("Edit plugin files..."));
		add("plugin_manager.build_zip", tr("Build plugin ZIP..."));
		add("plugin_manager.guide", tr("Plugin guide"));

		// Window
		add("window.command_palette", tr("Command palette..."), Qt::CTRL | Qt::Key_K);
		add("window.file_manager", tr("File manager"));
		add("window.utilities", tr("Utilities"));
		add("window.inspector", tr("Inspector"));
		add("window.maximize_viewer", tr("Maximize viewer"), Qt::CTRL | Qt::Key_Up);
		add("window.restore_layout", tr("Restore default layout"), Qt::CTRL | Qt::SHIFT | Qt::Key_Up);

		// Help
		add("help.documentation", tr("Documentation"), QKeySequence::HelpContents);
		add("help.scripting", tr("Scripting"));
		add("help.website", tr("Go to website"));
		add("help.acknowledgements", tr("Acknowledgements"));
		add("help.license", tr("License"));
		add("help.sound_information", tr("Sound information"));
		add("app.check_for_updates", tr("Check for Updates..."));
		add("app.about", tr("About Phonometrica"));

		// Sound and annotation views
		scope = Scope::Sound;
		add("sound.play_window", tr("Play current window"));
		add("sound.play_selection", tr("Play selection"));
		add("sound.slower", tr("Slower"), Qt::CTRL | Qt::Key_BracketLeft);
		add("sound.faster", tr("Faster"), Qt::CTRL | Qt::Key_BracketRight);
		add("sound.move_backward", tr("Shift window backward"));
		add("sound.move_forward", tr("Shift window forward"));
		add("sound.zoom_out", tr("Zoom out"));
		add("sound.zoom_in", tr("Zoom in"));
		add("sound.zoom_to_selection", tr("Zoom to selection"));
		add("sound.view_whole_file", tr("View whole file"));
		add("sound.track_mouse", tr("Track mouse position"));
		group = tr("Display");
		add("sound.show_waveform", tr("Waveform"));
		add("sound.show_spectrogram", tr("Spectrogram"));
		add("sound.show_formants", tr("Formants"));
		add("sound.show_pitch", tr("Pitch"));
		add("sound.show_intensity", tr("Intensity"));
		add("sound.show_glottal_pulses", tr("Glottal pulses"));
		group = tr("Waveform scaling");
		add("sound.local_scaling", tr("Local scaling"));
		add("sound.global_scaling", tr("Global scaling"));
		add("sound.fixed_scaling", tr("Fixed (-1..+1)"));
		group = tr("Pitch placement");
		add("sound.pitch_in_separate_track", tr("Separate track"));
		add("sound.pitch_over_spectrogram", tr("Over the spectrogram"));
		group = QString();
		add("sound.average_channels", tr("Average channels"));
		add("sound.signal_settings", tr("Signal settings..."));
		add("sound.spectrogram_settings", tr("Spectrogram settings"));
		add("sound.pitch_settings", tr("Pitch settings"));
		add("sound.formant_settings", tr("Formant settings"));
		add("sound.intensity_settings", tr("Intensity settings"));
		add("sound.view_fft_spectrum", tr("View FFT spectrum"), Qt::Key_F5);
		add("sound.view_lpc_spectrum", tr("View LPC spectrum"));
		add("sound.view_fft_and_lpc_spectrum", tr("View FFT && LPC spectrum"), Qt::SHIFT | Qt::Key_F5);
		add("sound.get_spectral_shape", tr("Get spectral shape"));
		add("sound.get_spectral_level", tr("Get spectral level..."));
		add("sound.get_formants", tr("Get formants"), Qt::Key_F6);
		add("sound.get_mean_formants", tr("Get mean formants"), Qt::SHIFT | Qt::Key_F6);
		add("sound.get_pitch", tr("Get pitch"), Qt::Key_F7);
		add("sound.get_mean_pitch", tr("Get mean pitch"), Qt::SHIFT | Qt::Key_F7);
		add("sound.get_intensity", tr("Get intensity"), Qt::Key_F8);
		add("sound.get_mean_intensity", tr("Get mean intensity"), Qt::SHIFT | Qt::Key_F8);
		add("sound.get_h1_h2", tr("Get H1–H2"));
		add("sound.get_mean_h1_h2", tr("Get mean H1–H2"));
		add("sound.get_voice_report", tr("Get voice report"), Qt::Key_F9);
		add("sound.go_to_time", tr("Go to time..."));
		add("sound.select_window", tr("Select window"));
		add("sound.move_to_zero_crossing", tr("Move to nearest zero crossing"), Qt::CTRL | Qt::Key_0);
		add("sound.export_figure", tr("Export figure..."), Qt::CTRL | Qt::SHIFT | Qt::Key_E);

		// Annotation views
		scope = Scope::Annotation;
		add("annotation.save_as", tr("Save annotation as..."));
		add("annotation.add_anchors", tr("Add anchors"));
		add("annotation.remove_anchors", tr("Remove anchors"));
		add("annotation.share_anchors", tr("Share/unshare anchors"));
		add("annotation.bookmark", tr("Bookmark"), Qt::CTRL | Qt::Key_B);
		add("layer.add", tr("Add new layer..."));
		add("layer.remove", tr("Remove selected layer"));
		add("layer.duplicate", tr("Duplicate selected layer"));
		add("layer.rename", tr("Rename selected layer"));
		add("layer.clear", tr("Clear selected layer"));
		add("layer.merge", tr("Merge layers..."));
		add("layer.extract", tr("Extract layers to a new annotation..."));
		add("layer.fill_from_text", tr("Fill intervals from text..."));
		add("layer.tag", tr("Tag parts of speech..."));
		add("layer.phonetize", tr("Phonetize transcription..."));
		add("layer.align", tr("Align transcription..."));
		add("layer.validate", tr("Validate labels with a coding protocol..."));
		add("layer.compare", tr("Compare layers..."));
		add("layer.select_visible", tr("Select visible layers..."));

		// Script views
		scope = Scope::Script;
		add("script.run_whole", tr("Run whole script"));
		add("script.run_selection", tr("Run selection"));
		add("script.run_section", tr("Run section"), Qt::CTRL | Qt::SHIFT | Qt::Key_Return);
		add("script.run_function", tr("Run function..."), Qt::CTRL | Qt::ALT | Qt::Key_Return);
		add("script.run_in_console", tr("Run in console"));
		add("script.debug", tr("Debug script"), Qt::Key_F5);
		add("script.toggle_breakpoint", tr("Toggle breakpoint"), Qt::Key_F9);
		add("script.remove_all_breakpoints", tr("Remove all breakpoints"));
		add("script.pause_on_errors", tr("Pause on errors"));
		add("script.step_over", tr("Step over"), Qt::Key_F10);
		add("script.step_into", tr("Step into"), Qt::Key_F11);
		add("script.step_out", tr("Step out"), Qt::SHIFT | Qt::Key_F11);
		add("script.indent", tr("Indent"));
		add("script.unindent", tr("Unindent"));
		add("script.reindent", tr("Reindent"), Qt::CTRL | Qt::SHIFT | Qt::Key_I);
		add("script.toggle_comment", tr("Toggle comment"), Qt::CTRL | Qt::Key_Slash);
		add("script.go_to_definition", tr("Go to definition"), Qt::Key_F12);
		add("script.go_back", tr("Go back"), Qt::ALT | Qt::Key_Left);
		add("script.find_uses", tr("Find uses"), Qt::SHIFT | Qt::Key_F12);
		add("script.rename", tr("Rename..."), Qt::Key_F2);
		add("script.write_init", tr("Create or complete init"));
		add("script.find_next", tr("Find next"), Qt::Key_F3);
		add("script.find_previous", tr("Find previous"), Qt::SHIFT | Qt::Key_F3);
		add("script.find_in_scripts", tr("Find in scripts..."), Qt::CTRL | Qt::ALT | Qt::Key_F);
		add("script.next_error", tr("Next error"), Qt::Key_F8);
		add("script.previous_error", tr("Previous error"), Qt::SHIFT | Qt::Key_F8);
		add("script.correct_error", tr("Correct error"), Qt::CTRL | Qt::Key_Period);
		add("script.go_to_line", tr("Go to line..."), Qt::CTRL | Qt::Key_G);
		add("script.auto_completion", tr("Auto-completion and call tips"));
		add("script.check_errors", tr("Check for errors as you type"));
		add("script.show_hints", tr("Show hints"));
		add("script.fold_block", tr("Fold or unfold block"), Qt::CTRL | Qt::Key_M);
		add("script.fold_all_functions", tr("Fold all functions"), Qt::CTRL | Qt::SHIFT | Qt::Key_M);
		add("script.unfold_all", tr("Unfold all"), Qt::CTRL | Qt::SHIFT | Qt::Key_U);
		add("script.view_bytecode", tr("View bytecode..."));

		// Concordance and dataset views
		scope = Scope::DataTable;
		add("data_table.export_csv", tr("Export data table"));  // XLSX or CSV: the identifier is that of the versions before 1.2
		group = tr("Export data table");
		add("data_table.export_as_xlsx", tr("Excel workbook (XLSX)..."));
		add("data_table.export_as_csv", tr("CSV file..."));
		group = QString();
		add("data_table.filter", tr("Filter"));
		group = tr("Filter");
		add("data_table.clear_filter", tr("Clear"));
		group = QString();
		add("data_table.subset", tr("Subset"));
		add("data_table.delete_rows", tr("Delete selected rows"));
		add("data_table.formula_column", tr("Formula column..."));
		add("data_table.metric_column", tr("Metric column..."));
		add("data_table.normalize_vowels", tr("Normalize vowels..."));
		add("data_table.convert_to_semitones", tr("Convert to semitones..."));
		add("data_table.union", tr("Union..."));
		add("data_table.intersection", tr("Intersection..."));
		add("data_table.complement", tr("Complement..."));
		add("data_table.merge_columns", tr("Merge columns from a table..."));
		add("data_table.analyze", tr("Analyze"));

		// Concordance views
		scope = Scope::Concordance;
		add("concordance.bookmark", tr("Bookmark"));
		add("concordance.edit_match_text", tr("Edit match text..."));
		add("concordance.rename", tr("Rename concordance..."));
		add("concordance.columns_from_script", tr("Columns from a script..."));
		group = tr("Import columns");
		add("concordance.import_columns_by_id", tr("Match by ID..."));
		add("concordance.import_columns_by_line", tr("Match by line..."));
		add("concordance.import_columns_by_key", tr("Look up by key..."));
		group = tr("Display");
		add("concordance.show_match_info", tr("Match info"));
		add("concordance.show_context", tr("Context"));
		add("concordance.show_measurement_time", tr("Measurement time"));
		add("concordance.show_metadata", tr("Metadata"));
		add("concordance.long_format", tr("Long format (one row per time point)"));
		add("concordance.show_parameter_values", tr("Parameter override values"));
		add("concordance.open_in_split_view", tr("Open matches in split view"));
		add("concordance.highlight_targets", tr("Highlight targets"));
		group = tr("Formants");
		add("concordance.formants_in_erb", tr("ERB values"));
		add("concordance.formants_in_bark", tr("Bark values"));
		group = tr("Pitch");
		add("concordance.pitch_in_semitones", tr("Semitones"));
		add("concordance.pitch_in_erb", tr("ERB rate"));
		group = QString();
		add("concordance.merged_pitch_in_semitones", tr("F0 \u2192 Semitones"));
		add("concordance.merged_pitch_in_erb", tr("F0 \u2192 ERB rate"));
		add("concordance.merged_formants_in_erb", tr("formants \u2192 ERB"));
		add("concordance.merged_formants_in_bark", tr("formants \u2192 Bark"));

		// Dataset views
		scope = Scope::Dataset;
		add("dataset.delete_columns", tr("Delete selected columns"));

		// Note views
		scope = Scope::Note;
		add("note.bold", tr("Bold"), QKeySequence::Bold);
		add("note.italic", tr("Italic"), QKeySequence::Italic);
		add("note.strikethrough", tr("Strikethrough"), Qt::CTRL | Qt::SHIFT | Qt::Key_X);
		add("note.code", tr("Code"), Qt::CTRL | Qt::Key_E);
		add("note.bulleted_list", tr("Bulleted list"), Qt::CTRL | Qt::SHIFT | Qt::Key_8);
		add("note.numbered_list", tr("Numbered list"), Qt::CTRL | Qt::SHIFT | Qt::Key_7);
		add("note.checklist", tr("Checklist"), Qt::CTRL | Qt::SHIFT | Qt::Key_9);
		add("note.link", tr("Link..."));
		add("note.clear_formatting", tr("Clear formatting"), Qt::CTRL | Qt::Key_Backslash);

		// Analysis views
		scope = Scope::Analysis;
		add("analysis.export_to_r", tr("Export to R…"));
		add("analysis.add_to_data", tr("Add to data…"));
		group = tr("Explore");
		add("analysis.refresh_plot", tr("Refresh"), QKeySequence::Refresh);
		return list;
	}();
	return commands;
}

const CommandRegistry::Command *CommandRegistry::find(const QString &id)
{
	for (auto &command : commands())
		if (command.id == id) return &command;
	for (auto &command : plugin_commands())
		if (command->id == id) return command.get();
	return nullptr;
}

std::vector<const CommandRegistry::Command *> CommandRegistry::pluginCommands()
{
	std::vector<const Command *> result;
	for (auto &command : plugin_commands()) result.push_back(command.get());
	return result;
}

QString CommandRegistry::Command::title() const
{
	auto text = group.isEmpty() || id.startsWith(QStringLiteral("plugin.")) ? label : group + QStringLiteral(": ") + label;
	return text.replace(QStringLiteral("&&"), QStringLiteral("&"));
}

// Gives the actions and the texts the keys that result from the choices.
static void update_keys()
{
	const auto keys = CommandRegistry::resolve(chosen_keys());
	if (keys == current_keys())
		return;
	current_keys() = keys;
	for (auto it = bound_actions().cbegin(); it != bound_actions().cend(); ++it)
	{
		const auto key = keys.value(it.key());
		for (auto *action : it.value())
			if (action->shortcut() != key) action->setShortcut(key);
	}
	for (auto it = tooltips().begin(); it != tooltips().end(); ++it)
	{
		auto text = CommandRegistry::withKey(it->text, it->id);
		// Unless it was replaced, by the reason why a command is disabled for example.
		if (it.key()->property("toolTip").toString() == it->shown)
			it.key()->setProperty("toolTip", text);
		it->shown = text;
	}
	const auto updates = followers();
	for (auto &list : updates)
		for (auto &update : list) update();
}

static const char *SHORTCUTS = "shortcuts"; // category of the settings: command -> key, or "" if it was removed

// The choice of the user in the settings, if there is a valid one.
static void load_key(const CommandRegistry::Command &command)
{
	const auto value = Settings::get_value(SHORTCUTS, to_string(command.id));
	if (!value.is<String>())
		return;
	const auto text = value.to<String>();
	const auto key = QKeySequence::fromString(QString::fromUtf8(text.data(), qsizetype(text.size())), QKeySequence::PortableText);
	if (text.empty() || CommandRegistry::fixedKeyProblem(key, command.scope).isEmpty())
		chosen_keys().insert(command.id, key);
}

void CommandRegistry::loadKeys()
{
	chosen_keys().clear();
	for (auto &command : commands()) load_key(command);
	for (auto &command : plugin_commands()) load_key(*command);
	update_keys();
}

void CommandRegistry::saveKeys()
{
	auto save = [](const Command &command) {
		const auto name = to_string(command.id);
		if (auto it = chosen_keys().constFind(command.id); it != chosen_keys().constEnd())
			Settings::set_value(SHORTCUTS, name, to_string(it->toString(QKeySequence::PortableText)));
		else
			Settings::remove_value(SHORTCUTS, name);
	};
	for (auto &command : commands()) save(command);
	for (auto &command : plugin_commands()) save(*command);
	Settings::save();
}

const CommandRegistry::Keys &CommandRegistry::chosenKeys()
{
	return chosen_keys();
}

void CommandRegistry::setChosenKeys(const Keys &chosen)
{
	chosen_keys() = chosen;
	update_keys();
}

CommandRegistry::Refusal CommandRegistry::addPluginCommand(const QString &id, const QString &label, const QKeySequence &key,
                                                           const QString &plugin)
{
	assert(id.startsWith(QStringLiteral("plugin.")) && !find(id));
	const auto fixed = key.isEmpty() ? QString() : fixedKeyProblem(key, Scope::Window);
	Command command{ id, label, Scope::Window, fixed.isEmpty() ? key : QKeySequence(), plugin };
	plugin_commands().push_back(std::make_unique<Command>(std::move(command)));
	if (!chosen_keys().contains(id))
		load_key(*plugin_commands().back());
	update_keys();

	const bool chosen = chosen_keys().contains(id);
	if (!chosen && !fixed.isEmpty())
		return { key, fixed };
	const auto wanted = chosen ? chosen_keys().value(id) : key;
	if (CommandRegistry::key(id) == wanted)
		return {};
	return { wanted, keyProblem(wanted, Scope::Window, id) };
}

void CommandRegistry::removePluginCommand(const QString &id)
{
	std::erase_if(plugin_commands(), [&id](auto &command) { return command->id == id; });
	update_keys();
}

void CommandRegistry::forgetPluginKeys(const QString &plugin)
{
	const auto prefix = QStringLiteral("plugin.%1.").arg(plugin.toLower());
	chosen_keys().removeIf([&prefix](auto it) { return it.key().startsWith(prefix); });
	for (auto &name : Settings::names(SHORTCUTS))
	{
		if (QString::fromUtf8(name.data(), qsizetype(name.size())).startsWith(prefix))
			Settings::remove_value(SHORTCUTS, name);
	}
	update_keys();
}

void CommandRegistry::reserveKey(const QKeySequence &key, const QString &use)
{
	if (!key.isEmpty())
		reserved_keys().append({ key, use });
}

QString CommandRegistry::fixedKeyProblem(const QKeySequence &key, Scope scope)
{
	if (key.isEmpty() || key[0].key() == Qt::Key_unknown)
		return tr("this key does not exist");
	if (key.count() > 1)
		return tr("a command has a single key");

	const auto code = key[0].key();
	const auto modifiers = key[0].keyboardModifiers();
	const bool plain = !(modifiers & ~(Qt::ShiftModifier | Qt::KeypadModifier));
	// Function keys, and the additional keys of some keyboards (Save, Exit...).
	const bool special = (code >= Qt::Key_F1 && code <= Qt::Key_F35) || (code >= Qt::Key_Back && code < Qt::Key_AltGr)
		|| code >= Qt::Key_Select;
	if (plain && !special)
		return tr("it is used to type or to move");
	static const QKeySequence::StandardKey editing[] = { QKeySequence::Copy, QKeySequence::Cut, QKeySequence::Paste,
		QKeySequence::SelectAll, QKeySequence::MoveToNextWord, QKeySequence::MoveToPreviousWord, QKeySequence::SelectNextWord,
		QKeySequence::SelectPreviousWord, QKeySequence::MoveToStartOfDocument, QKeySequence::MoveToEndOfDocument,
		QKeySequence::SelectStartOfDocument, QKeySequence::SelectEndOfDocument, QKeySequence::DeleteStartOfWord,
		QKeySequence::DeleteEndOfWord };
	for (auto standard : editing)
		if (QKeySequence::keyBindings(standard).contains(key)) return tr("it is used to edit text");
	for (auto &[reserved, use] : reserved_keys())
		if (reserved == key) return tr("it opens the menu \"%1\"").arg(use);
	const bool one_modifier = modifiers == Qt::ControlModifier || modifiers == Qt::MetaModifier;
	if (code == Qt::Key_Space && one_modifier && overlap(scope, Scope::Script))
		return tr("it displays the suggestions in scripts");
	// The key of the file manager, which is always there.
	if (key == QKeySequence(Qt::Key_F2) && scope == Scope::Window)
		return tr("it renames a file in the file manager");
	return {};
}

QString CommandRegistry::keyProblem(const QKeySequence &key, Scope scope, const QString &id)
{
	if (auto problem = fixedKeyProblem(key, scope); !problem.isEmpty())
		return problem;
	const auto others = holders(key, scope, id, current_keys());
	return others.isEmpty() ? QString() : tr("it is the key of the command \"%1\"").arg(others.first()->title());
}

static std::vector<const CommandRegistry::Command *> all_commands()
{
	std::vector<const CommandRegistry::Command *> result;
	for (auto &command : CommandRegistry::commands()) result.push_back(&command);
	for (auto &command : plugin_commands()) result.push_back(command.get());
	return result;
}

QList<const CommandRegistry::Command *> CommandRegistry::holders(const QKeySequence &key, Scope scope, const QString &id,
                                                                 const Keys &keys)
{
	QList<const Command *> result;
	if (key.isEmpty())
		return result;
	for (auto *command : all_commands())
		if (command->id != id && overlap(command->scope, scope) && keys.value(command->id) == key) result << command;
	return result;
}

CommandRegistry::Keys CommandRegistry::resolve(const Keys &chosen)
{
	Keys result;
	QMultiHash<QKeySequence, const Command *> users;
	auto give = [&](const Command *command, const QKeySequence &key) {
		if (key.isEmpty())
			return;
		for (auto [it, end] = users.equal_range(key); it != end; ++it)
			if (overlap(it.value()->scope, command->scope)) return;
		result.insert(command->id, key);
		users.insert(key, command);
	};
	const auto commands = all_commands();
	for (auto *command : commands)
		if (auto it = chosen.constFind(command->id); it != chosen.constEnd()) give(command, *it);
	for (auto *command : commands)
		if (!chosen.contains(command->id)) give(command, command->key);
	return result;
}

void CommandRegistry::choose(Keys &chosen, const QString &id, const QKeySequence &key)
{
	auto *command = find(id);
	if (!command)
		return;
	if (!key.isEmpty())
	{
		for (auto it = chosen.begin(); it != chosen.end(); ++it)
		{
			auto *other = find(it.key());
			if (other && other != command && *it == key && overlap(other->scope, command->scope)) *it = QKeySequence();
		}
	}
	// Only the differences are kept. The default key is one if another command would have it otherwise.
	chosen.remove(id);
	if (resolve(chosen).value(id) != key)
		chosen.insert(id, key);
}

bool CommandRegistry::overlap(Scope a, Scope b)
{
	auto covers = [](Scope outer, Scope inner) {
		switch (outer)
		{
			case Scope::Window:    return true;
			case Scope::Sound:     return inner == Scope::Annotation;
			case Scope::DataTable: return inner == Scope::Concordance || inner == Scope::Dataset;
			default:               return false;
		}
	};
	return a == b || covers(a, b) || covers(b, a);
}

QKeySequence CommandRegistry::key(const QString &id)
{
	return current_keys().value(id);
}

void CommandRegistry::setKey(const QString &id, const QKeySequence &key)
{
	auto chosen = chosen_keys();
	choose(chosen, id, key);
	setChosenKeys(chosen);
}

static bool is_key(const QKeyEvent *event, const QKeySequence &key)
{
	if (key.isEmpty())
		return false;
	const auto modifiers = event->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
	const auto code = Qt::Key(event->key());
	if (key == QKeySequence(QKeyCombination(modifiers, code)))
		return true;
	// Digits and signs such as `/` need Shift on some keyboards.
	const bool sign = code > Qt::Key_Space && code <= Qt::Key_AsciiTilde && !(code >= Qt::Key_A && code <= Qt::Key_Z);
	return sign && key == QKeySequence(QKeyCombination(modifiers & ~Qt::ShiftModifier, code));
}

bool CommandRegistry::matches(const QKeyEvent *event, const char *id)
{
	return is_key(event, key(QString::fromLatin1(id)));
}

const CommandRegistry::Command *CommandRegistry::pressed(const QKeyEvent *event, Scope view)
{
	for (auto &command : commands())
		if (overlap(command.scope, view) && is_key(event, key(command.id))) return &command;
	for (auto &command : plugin_commands())
		if (is_key(event, key(command->id))) return command.get();
	return nullptr;
}

void CommandRegistry::bind(QAction *action, const QString &id)
{
	auto *command = find(id);
	assert(command && "this command is missing from the table");
	if (!command)
		return;
	assert(CommandRegistry::id(action).isEmpty());
	action->setProperty(ID_PROPERTY, command->id);
	action->setShortcut(key(command->id));
	bound_actions()[command->id].append(action);
	QObject::connect(action, &QObject::destroyed, [action, id = command->id]() {
		bound_actions()[id].removeOne(action);
	});
}

QAction *CommandRegistry::add(QWidget *menu, const char *id)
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

QString CommandRegistry::keyText(const char *id)
{
	return key(QString::fromLatin1(id)).toString(QKeySequence::NativeText);
}

QString CommandRegistry::withKey(const QString &text, const char *id)
{
	const auto key = keyText(id);
	return key.isEmpty() ? text : QStringLiteral("%1 (%2)").arg(text, key);
}

void CommandRegistry::setToolTip(QObject *object, const QString &text, const char *id)
{
	assert(find(QString::fromLatin1(id)));
	const auto shown = withKey(text, id);
	if (!tooltips().contains(object))
		QObject::connect(object, &QObject::destroyed, [object]() { tooltips().remove(object); });
	tooltips().insert(object, { text, id, shown });
	object->setProperty("toolTip", shown);
}

void CommandRegistry::followKeys(QObject *context, const std::function<void()> &update)
{
	if (!followers().contains(context))
		QObject::connect(context, &QObject::destroyed, [context]() { followers().remove(context); });
	followers()[context].append(update);
	update();
}

} // namespace phonometrica
