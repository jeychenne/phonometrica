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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: see header.                                                                                                *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <QCoreApplication>
#include <QMenu>
#include <phon/gui/script_templates.hpp>

namespace phonometrica {

static QString tr(const char *text)
{
	return QCoreApplication::translate("ScriptTemplates", text);
}

// The scripts themselves are in English, as the names of the functions.
static const char *const ANNOTATION_TEMPLATE = R"(# Measure the events of a layer in all the annotations of the project. The results are in a concordance: each row can be
# played, and opened in its annotation.

## Settings

const LAYER = 1

## Selection

# Return true for the events to keep. `get_previous(e)` and `get_next(e)` give the neighbors of an event.
local function is_selected(e)
	return not is_empty(e.text)
end

var events = []
for annot in get_annotations() do
	for e in get_events(annot, LAYER) do
		if is_selected(e) then
			append(events, e)
		end
	end
end

var concordance = create_concordance(events, label = "Measurements")

## Measurements

# Return a value for each column, or null to leave a cell empty. `m.target` is the event, and `m.sound` the sound of the
# annotation (null if there is none).
local function measure(m)
	var e = m.target
	var pitch = null
	if m.sound then
		pitch = get_mean_pitch(m.sound, 1, e.start_time, e.end_time)
	end
	return [e.end_time - e.start_time, pitch]
end

add_columns(concordance, ["Duration", "Mean pitch"], measure)
set_unit(concordance, "Duration", "s")
set_unit(concordance, "Mean pitch", "Hz")
view(concordance)
)";

static const char *const QUERY_TEMPLATE = R"(# Add measurements to the results of a query. To use this script, save it and choose it in the field Script of the
# query. The results are in the variable `concordance`.

# Return a value for each column, or null to leave a cell empty. `m.target` is the event that the query found, and
# `m.sound` the sound of the annotation.
local function measure(m)
	var e = m.target
	var next_event = get_next(e)
	var gap = null
	if next_event then
		gap = next_event.start_time - e.end_time
	end
	return [e.end_time - e.start_time, gap]
end

add_columns(concordance, ["Duration", "Time before the next event"], measure)
)";

static const char *const PLUGIN_TEMPLATE = R"(# Action of a plugin. Save this script in the folder Scripts of the plugin, and add it to the actions in the file
# description.phon: { "name": "Name of the command", "target": "name_of_this_file.phon" }

# The functions of a plugin are local, so that they are not visible in the other scripts.
local function run_action(annot as Annotation)
	var n = 0
	for e in get_events(annot, 1) do
		if is_empty(e.text) then
			n += 1
		end
	end
	info("{n} empty labels in the first layer")
end

var annot = get_current_annotation()
if annot then
	run_action(annot)
else
	alert("Open an annotation first")
end
)";

const std::vector<ScriptTemplate> &script_templates()
{
	static const std::vector<ScriptTemplate> templates = {
		{ tr("Process annotations"), tr("Measure events in all the annotations of the project, and put them in a concordance"),
		  QString::fromUtf8(ANNOTATION_TEMPLATE) },
		{ tr("Script for a query"), tr("Add measurements to the results of a query"), QString::fromUtf8(QUERY_TEMPLATE) },
		{ tr("Plugin action"), tr("Command of a plugin that works on the current annotation"), QString::fromUtf8(PLUGIN_TEMPLATE) },
	};
	return templates;
}

void add_template_menu(QMenu *menu, const std::function<void(const QString &text)> &create)
{
	auto *submenu = menu->addMenu(tr("New script from template"));
	submenu->setToolTipsVisible(true);
	for (const auto &t : script_templates())
	{
		auto *action = submenu->addAction(t.title);
		action->setToolTip(t.tooltip);
		QObject::connect(action, &QAction::triggered, submenu, [create, text = t.text]() { create(text); });
	}
}

} // namespace phonometrica
